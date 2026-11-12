import io
import struct
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import synth  # noqa: E402
from synth import S  # noqa: E402


class Parse(unittest.TestCase):
    def setUp(self):
        self.cps = synth.session(12)
        self.data = synth.dump(self.cps)

    def test_valid(self):
        d = S.parse(self.data)
        self.assertEqual(d.version, 1)
        self.assertEqual(len(d.checkpoints), 12)
        self.assertEqual([c.kind for c in d.checkpoints], [1] + [0] * 9 + [1, 3])
        cp = d.checkpoints[10]
        self.assertEqual([s.tag for s in cp.sections], list(S.TAGS))
        self.assertEqual(len(cp.section('SCR').data), S.SCR_LEN)
        self.assertEqual(len(d.checkpoints[3].section('SCR').data), 0)
        self.assertEqual(cp.game_ms, 11000)
        for c in d.checkpoints:
            for s in c.sections:
                self.assertIsNone(S.check_lengths(s.tag, s.data), (c.index, s.tag))

    def test_empty_dump(self):
        self.assertEqual(S.parse(synth.dump([])).checkpoints, [])

    def test_absent_subsystems(self):
        cp = synth.checkpoint(0, kind=0, SEED=b'', TIME=b'', ITEM=b'', PROC=b'', UCOD=b'',
                              CAM=b'', MAP=b'', CALL=b'', FLAG=b'', NPC=b'')
        d = S.parse(synth.dump([cp]))
        self.assertTrue(all(len(s.data) == 0 for s in d.checkpoints[0].sections))

    def err(self, data, offset=None, text=None):
        with self.assertRaises(S.DumpError) as e:
            S.parse(data)
        if offset is not None:
            self.assertEqual(e.exception.offset, offset, str(e.exception))
        if text is not None:
            self.assertIn(text, str(e.exception))
        return e.exception

    def test_bad_magic(self):
        self.err(b'U8SX' + self.data[4:], 0, 'bad magic')

    def test_bad_version(self):
        self.err(self.data[:4] + struct.pack('<H', 2) + self.data[6:], 4, 'version')

    def test_reserved(self):
        self.err(self.data[:6] + struct.pack('<H', 1) + self.data[8:], 6, 'reserved')

    def test_truncated_section(self):
        # Cut inside checkpoint 1's ITEM section.
        d = S.parse(self.data)
        item = d.checkpoints[1].section('ITEM')
        cut = item.offset + 8 + 100
        e = self.err(self.data[:cut], text='truncated')
        self.assertEqual(e.offset, item.offset + 8)
        self.assertIn('ITEM', str(e))

    def test_truncated_header(self):
        self.err(self.data[:8 + 6], 8 + 4, 'truncated')

    def test_missing_end(self):
        one = synth.dump(self.cps[:1])
        self.err(one[:-8], len(one) - 8, 'truncated')

    def test_wrong_order(self):
        cp = synth.checkpoint(0)
        order = list(S.TAGS)
        order[3], order[4] = order[4], order[3]           # FLAG before NPC
        data = b'U8ST' + struct.pack('<HH', 1, 0) + synth.pack_checkpoint(cp, order)
        self.err(data, text="'NPC ' missing")
        order = list(S.TAGS)
        order.insert(2, 'SEED')                           # SEED twice
        data = b'U8ST' + struct.pack('<HH', 1, 0) + synth.pack_checkpoint(cp, order)
        self.err(data, text='out of order')

    def test_missing_section(self):
        cp = synth.checkpoint(0)
        order = [t for t in S.TAGS if t != 'CALL']
        data = b'U8ST' + struct.pack('<HH', 1, 0) + synth.pack_checkpoint(cp, order)
        self.err(data, text="'CALL' missing")

    def test_unknown_tag(self):
        cp = synth.checkpoint(0)
        cp['sections'] = {('XXXX' if k == 'FLAG' else k): v for k, v in cp['sections'].items()}
        data = synth.dump([cp])
        off = data.index(b'XXXX')
        self.err(data, off, 'unknown section tag')

    def test_index_sequence(self):
        cps = [synth.checkpoint(0), synth.checkpoint(2)]
        data = synth.dump(cps)
        self.err(data, text='index 2, expected 1')

    def test_unknown_kind(self):
        self.err(synth.dump([synth.checkpoint(0, kind=4, SCR=b'')]), text='unknown checkpoint kind')

    def test_scr_kind(self):
        self.err(synth.dump([synth.checkpoint(0, kind=0, SCR=b'x' * S.SCR_LEN)]), text='SCR is')
        self.err(synth.dump([synth.checkpoint(0, kind=2, SCR=b'')]), text='SCR is 0 bytes in a save')

    def test_end_field(self):
        data = b'U8ST' + struct.pack('<HH', 1, 0) + synth.pack_checkpoint(synth.checkpoint(0), end=5)
        self.err(data, len(data) - 4, 'END field')

    def test_trailing_garbage(self):
        self.err(self.data + b'JUNK', len(self.data), "expected b'CHK '")


class Decode(unittest.TestCase):
    def test_fixed(self):
        self.assertEqual(dict(S.decode('SEED', synth.seed(5, 6))), {'random_seed': 5, 'rand_state': 6})
        t = dict(S.decode('TIME', synth.time_(1, 2)))
        self.assertEqual((t['systemTimer.ticks'], t['GameTime.pause'], t['Animation.f_44']), (1, -1, -4))
        self.assertEqual(len(S.decode('TIME', synth.time_(gametime=False))), 2 + 7)
        self.assertEqual(len(S.decode('TIME', synth.time_(anim=False))), 2 + 3)
        self.assertEqual(dict(S.decode('CAM ', synth.cam(321)))['_x'], 321)
        self.assertEqual(dict(S.decode('CAM ', synth.cam()))['_roof'], -1)
        self.assertEqual(dict(S.decode('MAP', synth.map_(4)))['avatar.mapNum'], 4)
        c = dict(S.decode('CALL', synth.call(77, 3, 9)))
        self.assertEqual((c['pumps'], c['events'], c['values.tag5'], c['checkpoints']), (77, 3, 5, 9))
        p = dict(S.decode('PROC', synth.proc()))
        self.assertEqual((p['totalProcesses'], p['slot3.pid'], p['slot9.notifyList.count']), (2, 7, 1))
        self.assertEqual(p['slot3.result'], -5)
        u = dict(S.decode('UCOD', synth.ucod()))
        self.assertEqual(u['pid12.ip'], 0x40)
        self.assertIsNone(S.decode('FLAG', b'\0' * 1024))

    def test_bad_lengths(self):
        with self.assertRaises(S.LayoutError):
            S.decode('CAM ', b'\0' * 18)
        with self.assertRaises(S.LayoutError):
            S.decode('TIME', b'\0' * 9)
        with self.assertRaises(S.LayoutError):
            S.decode('PROC', synth.proc()[:-1])
        self.assertIsNotNone(S.check_lengths('FLAG', b'\0' * 10))
        self.assertIsNotNone(S.check_lengths('ITEM', b'\1'))


class Diff(unittest.TestCase):
    def test_fields(self):
        lines = S.section_diff('CAM ', synth.cam(1), synth.cam(2), names=('dos', 'port'))
        self.assertEqual(lines, ['_x: 1 (dos) != 2 (port)'])
        a = synth.proc()
        b = synth.proc(((3, 7, 0, 1, 2, 0), (9, 13, 0, 4, 1, 1)))
        self.assertIn('slot9.pid: 12 (a) != 13 (b)', S.section_diff('PROC', a, b))
        self.assertEqual(S.section_diff('SEED', synth.seed(), synth.seed()), [])

    def test_bytes(self):
        a = bytes(1024)
        b = bytearray(a)
        b[300] = 1
        self.assertIn('offset 300', S.section_diff('FLAG', a, bytes(b))[0])
        n = b'\1' + bytes(S.NPC_RECORDS * S.NPC_RECORD)
        m = bytearray(n)
        m[1 + 49 * 5 + 3] = 9
        self.assertIn('npc 5, byte 3', S.section_diff('NPC ', n, bytes(m))[0])

    def test_items(self):
        import random
        a = synth.item(random.Random(1))
        b = bytearray(a)
        # typeArray starts after x (2), y (2), z (1) arrays.
        b[1 + S.MAX_ITEMS * 5 + 2 * 10] ^= 1
        self.assertTrue(any(line.startswith('typeArray[10]') for line in S.section_diff('ITEM', a, bytes(b))))


class Screen(unittest.TestCase):
    def test_palette(self):
        self.assertEqual([S.vga8(v) for v in (0, 1, 32, 63)], [0, 4, 130, 255])

    def test_png(self):
        import random
        data = synth.scr(random.Random(3), 5)
        img = S.scr_image(data)
        self.assertEqual(img.size, (320, 200))
        self.assertEqual(img.getpixel((1, 0)), 6)
        pal = img.getpalette()
        self.assertEqual(pal[:3], [S.vga8(v) for v in data[S.SCR_PIXELS:S.SCR_PIXELS + 3]])
        diff = S.scr_diff_image(data, data[:10] + bytes([data[10] ^ 1]) + data[11:])
        self.assertEqual(diff.getpixel((10, 0)), (255, 0, 0))
        self.assertNotEqual(diff.getpixel((11, 0)), (255, 0, 0))


class Cli(unittest.TestCase):
    def test_dump_and_png(self):
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / 'STATE.OUT'
            p.write_bytes(synth.dump(synth.session(3)))
            buf = io.StringIO()
            with redirect_stdout(buf):
                self.assertEqual(S.main(['dump', str(p), '--fields']), 0)
            text = buf.getvalue()
            self.assertIn('3 checkpoints', text)
            self.assertIn('SCR=64768', text)
            self.assertIn('CAM: _x=100', text)
            with redirect_stdout(io.StringIO()):
                self.assertEqual(S.main(['png', str(p), '0', str(Path(t) / 's.png')]), 0)
            self.assertTrue((Path(t) / 's.png').exists())
            p.write_bytes(b'nope')
            import contextlib
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(S.main(['dump', str(p)]), 2)


if __name__ == '__main__':
    unittest.main()

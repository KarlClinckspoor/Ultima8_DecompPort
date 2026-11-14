import contextlib
import io
import random
import struct
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import synth  # noqa: E402
from synth import S  # noqa: E402

HEAD = b'U8ST' + struct.pack('<HH', 1, 0)


class Rejects(unittest.TestCase):
    """Helpers: a dump must be rejected, with the rule named and the offset given."""

    def rejected(self, data, rule, offset=None, text=None, complete=True):
        with self.assertRaises(S.DumpError) as e:
            S.parse(data, complete)
        hits = [p for p in e.exception.problems if p.rule == rule and not p.warning]
        self.assertTrue(hits, f'no {rule!r} problem in {[str(p) for p in e.exception.problems]}')
        p = hits[0]
        self.assertIn(f'[{rule}]', str(p))
        self.assertIn(f'byte {p.offset} ', str(p))
        if offset is not None:
            self.assertEqual(p.offset, offset, str(p))
        if text is not None:
            self.assertIn(text, str(p))
        return p

    def accepted(self, data, complete=True):
        d = S.parse(data, complete)
        self.assertFalse([p for p in d.problems if not p.warning])
        return d

    @staticmethod
    def offset(data, index, tag, plus=0):
        """File offset of a section's tag (plus=8: of its data)."""
        return S.frame(data).checkpoints[index].section(tag).offset + plus


class Framing(Rejects):
    def setUp(self):
        self.cps = synth.session(12)
        self.data = synth.dump(self.cps)

    def test_valid(self):
        d = self.accepted(self.data)
        self.assertEqual(d.version, 1)
        self.assertEqual(len(d.checkpoints), 12)
        self.assertEqual([c.kind for c in d.checkpoints], [1] + [0] * 9 + [1, 3])
        cp = d.checkpoints[10]
        self.assertEqual([s.tag for s in cp.sections], list(S.TAGS))
        self.assertEqual(len(cp.section('SCR').data), S.SCR_LEN)
        self.assertEqual(len(d.checkpoints[3].section('SCR').data), 0)
        self.assertTrue(d.complete)

    def test_saves_shift_periodic_numbers(self):
        # Two saves: the periodic counter and the index part, the full checkpoint follows the
        # periodic counter (index 11 is periodic number 10).
        d = self.accepted(synth.dump(synth.series('pppsppppppppps' + 'f')))
        self.assertEqual([c.kind for c in d.checkpoints][:13], [1, 0, 0, 2] + [0] * 7 + [1, 0])

    def test_bad_magic(self):
        self.rejected(b'U8SX' + self.data[4:], 'magic', 0)

    def test_bad_version(self):
        self.rejected(self.data[:4] + struct.pack('<H', 2) + self.data[6:], 'version', 4)

    def test_reserved(self):
        self.rejected(self.data[:6] + struct.pack('<H', 1) + self.data[8:], 'reserved', 6)

    def test_truncated_section(self):
        item = self.offset(self.data, 1, 'ITEM')
        p = self.rejected(self.data[:item + 8 + 100], 'truncated', item + 8)
        self.assertIn('ITEM', str(p))

    def test_truncated_header(self):
        self.rejected(self.data[:8 + 6], 'truncated', 12)

    def test_missing_end(self):
        one = synth.dump(self.cps[:1])
        self.rejected(one[:-8], 'truncated', len(one) - 8)

    def test_wrong_order(self):
        cp = synth.checkpoint(0)
        order = list(S.TAGS)
        order[3], order[4] = order[4], order[3]           # FLAG before NPC
        self.rejected(HEAD + synth.pack_checkpoint(cp, order), 'section-order', text="'NPC ' missing")
        order = list(S.TAGS)
        order.insert(2, 'SEED')                           # SEED twice
        self.rejected(HEAD + synth.pack_checkpoint(cp, order), 'section-order', text='out of order')

    def test_missing_section(self):
        order = [t for t in S.TAGS if t != 'CALL']
        self.rejected(HEAD + synth.pack_checkpoint(synth.checkpoint(0), order), 'section-order',
                      text="'CALL' missing")

    def test_unknown_tag(self):
        cp = synth.checkpoint(0)
        cp['sections'] = {('XXXX' if k == 'FLAG' else k): v for k, v in cp['sections'].items()}
        data = synth.dump([cp])
        self.rejected(data, 'unknown-tag', data.index(b'XXXX'))

    def test_index_sequence(self):
        self.rejected(synth.dump([synth.checkpoint(0), synth.checkpoint(2)]), 'index',
                      text='index 2, expected 1')

    def test_unknown_kind(self):
        self.rejected(synth.dump([synth.checkpoint(0, kind=4, SCR=b'')]), 'kind')

    def test_end_field(self):
        data = HEAD + synth.pack_checkpoint(synth.checkpoint(0), end=5)
        self.rejected(data, 'end-field', len(data) - 4)

    def test_trailing_garbage(self):
        self.rejected(self.data + b'JUNK', 'framing', len(self.data))


class Lengths(Rejects):
    """Each section's length rule, on a light checkpoint between valid ones."""

    def with_section(self, tag, data, index=3, n=6):
        cps = synth.session(n)
        cps[index]['sections'][tag] = data
        return synth.dump(cps)

    def check(self, tag, bad, good=(), rule=None):
        rule = rule or f'{S.name_of(tag)}-length'
        for b in bad:
            data = self.with_section(tag, b)
            self.rejected(data, rule, self.offset(data, 3, tag))
        for g in good:
            self.accepted(self.with_section(tag, g))

    def test_seed(self):
        self.check('SEED', [b'', b'\0' * 4, b'\0' * 9])

    def test_time(self):
        self.check('TIME', [b'', b'\0' * 9, b'\0' * 36],
                   [synth.time_(gametime=False, anim=False), synth.time_(anim=False),
                    synth.time_(gametime=False)])

    def test_item(self):
        # (ITEM absent, length 1, is accepted with MAP empty: test_map.)
        self.check('ITEM', [b'', b'\0' * 2, synth.item(random.Random(1))[:-1]], rule='ITEM-length')

    def test_npc(self):
        self.check('NPC ', [b'', synth.npc(random.Random(1)) + b'\0'], [b'\0'])

    def test_flag(self):
        self.check('FLAG', [b'\0', b'\0' * 1023], [b''])

    def test_cam(self):
        self.check('CAM ', [b'\0' * 18, b'\0' * 20], [b''])

    def test_call(self):
        cps = synth.session(6)
        cps[3]['sections']['CALL'] = synth.call(180, 2, 3) + b'\0'
        data = synth.dump(cps)
        self.rejected(data, 'CALL-length', self.offset(data, 3, 'CALL'))

    def test_map(self):
        self.check('MAP ', [b'\0' * 7, b'\0' * 9])
        # MAP is 8 bytes exactly when ITEM is present.
        data = self.with_section('MAP ', b'')
        self.rejected(data, 'MAP-item', self.offset(data, 3, 'MAP '), text='ITEM is present')
        cps = synth.session(6)
        cps[3]['sections']['ITEM'] = b'\0'
        data = synth.dump(cps)
        self.rejected(data, 'MAP-item', self.offset(data, 3, 'MAP '), text='ITEM is absent')
        cps[3]['sections']['MAP '] = b''
        self.accepted(synth.dump(cps))

    def test_present_bytes(self):
        data = self.with_section('ITEM', b'\1')
        self.rejected(data, 'ITEM-present', self.offset(data, 3, 'ITEM', 8))
        item = bytearray(synth.item(random.Random(1)))
        item[0] = 0
        data = self.with_section('ITEM', bytes(item))
        self.rejected(data, 'ITEM-present', self.offset(data, 3, 'ITEM', 8))
        data = self.with_section('NPC ', b'\2')
        self.rejected(data, 'NPC-present', self.offset(data, 3, 'NPC ', 8))

    def test_not_set_up(self):
        # Every subsystem absent: the shortest legal checkpoint (a final before the kernel).
        cp = synth.checkpoint(0, kind=3, ITEM=b'\0', NPC=b'\0', FLAG=b'', PROC=b'', UCOD=b'',
                              CAM=b'', MAP=b'', SCR=b'', TIME=synth.time_(gametime=False, anim=False),
                              CALL=synth.call(0, 0, 0))
        self.accepted(synth.dump([cp]))


class Screens(Rejects):
    def test_kinds_0_1_2(self):
        light = synth.session(6)
        light[3]['sections']['SCR '] = synth.scr(random.Random(1))
        data = synth.dump(light)
        self.rejected(data, 'SCR-length', self.offset(data, 3, 'SCR '), text='expected 0')
        full = synth.session(6)
        full[0]['sections']['SCR '] = b''
        data = synth.dump(full)
        self.rejected(data, 'SCR-length', self.offset(data, 0, 'SCR '), text='expected 64768')
        save = synth.series('ppsf')
        save[2]['sections']['SCR '] = b''
        data = synth.dump(save)
        self.rejected(data, 'SCR-length', self.offset(data, 2, 'SCR '))
        save[2]['sections']['SCR '] = b'\0' * 100
        self.rejected(synth.dump(save), 'SCR-length')

    def final(self, scr, proc, kernel_before=True):
        cps = synth.series('pppf')
        if not kernel_before:
            for c in cps[:3]:
                c['sections']['PROC'] = b''
                c['sections']['UCOD'] = b''
        cps[3]['sections']['SCR '] = scr
        cps[3]['sections']['PROC'] = proc
        cps[3]['sections']['UCOD'] = synth.ucod() if proc else b''
        return synth.dump(cps)

    def test_final_while_running(self):
        screen = synth.scr(random.Random(2))
        self.accepted(self.final(screen, synth.proc()))
        data = self.final(b'', synth.proc())
        self.rejected(data, 'SCR-final', self.offset(data, 3, 'SCR '), text='still runs')
        self.rejected(self.final(b'\0' * 64000, synth.proc()), 'SCR-length')

    def test_final_after_exit(self):
        self.accepted(self.final(b'', b''))
        data = self.final(synth.scr(random.Random(2)), b'')
        self.rejected(data, 'SCR-final', self.offset(data, 3, 'SCR '), text='own exit')

    def test_final_before_any_kernel(self):
        # PROC empty and never seen: the file cannot tell which kind of final; both are legal.
        self.accepted(self.final(b'', b'', kernel_before=False))
        self.accepted(self.final(synth.scr(random.Random(2)), b'', kernel_before=False))


class Processes(Rejects):
    def dump_with(self, proc=None, ucod=None):
        cps = synth.session(6)
        if proc is not None:
            cps[3]['sections']['PROC'] = proc
        if ucod is not None:
            cps[3]['sections']['UCOD'] = ucod
        return synth.dump(cps)

    def test_header_only(self):
        self.accepted(self.dump_with(synth.proc(()), b''))

    def test_short_header(self):
        data = self.dump_with(b'\0' * 4, b'')
        self.rejected(data, 'PROC-structure', self.offset(data, 3, 'PROC', 8))

    def test_rows_must_fill_exactly(self):
        p = synth.proc()
        data = self.dump_with(p + b'\0' * 3)
        self.rejected(data, 'PROC-structure', self.offset(data, 3, 'PROC', 8) + len(p),
                      text='row truncated')
        data = self.dump_with(p[:-1])
        self.rejected(data, 'PROC-structure', text='runs past the section end')

    def test_slots(self):
        data = self.dump_with(synth.proc(((9, 12, 0, 4, 1, 1), (3, 7, 0, 1, 2, 0))), synth.ucod((12,)))
        p = self.rejected(data, 'PROC-structure', text='strictly increasing')
        # The second row: after the header (5) and the first row (slot, 17 bytes, 1 + 1 words).
        self.assertEqual(p.offset, self.offset(data, 3, 'PROC', 8) + 5 + 2 + 17 + 4 + 4)
        data = self.dump_with(synth.proc(((3, 7, 0, 1, 0, 0), (3, 12, 0, 4, 0, 0))))
        self.rejected(data, 'PROC-structure', text='strictly increasing')
        data = self.dump_with(synth.proc(((3, 7, 0, 1, 0, 0), (64, 12, 0, 4, 0, 0))))
        self.rejected(data, 'PROC-structure', text='not below maxProcesses 64')

    def test_ucod_length(self):
        data = self.dump_with(ucod=synth.ucod() + b'\0')
        self.rejected(data, 'UCOD-length', self.offset(data, 3, 'UCOD'))

    def test_ucod_pid(self):
        data = self.dump_with(ucod=synth.ucod((7, 13)))
        self.rejected(data, 'UCOD-pid', self.offset(data, 3, 'UCOD', 8) + 12, text='pid 13')
        data = self.dump_with(proc=b'', ucod=synth.ucod((7,)))
        self.rejected(data, 'UCOD-pid')

    def test_ucod_phantom(self):
        proc = synth.proc(((3, 7, 0, 1, 2, 0), (9, 12, 0, 4, 1, 1, 0x0018)))
        data = self.dump_with(proc, synth.ucod((7, 12)))
        self.rejected(data, 'UCOD-phantom', self.offset(data, 3, 'UCOD', 8) + 12, text='PROC_PHANTOM')
        self.accepted(self.dump_with(proc, synth.ucod((7,))))

    def test_ucod_order(self):
        data = self.dump_with(ucod=synth.ucod((12, 7)))
        self.rejected(data, 'UCOD-order', self.offset(data, 3, 'UCOD', 8) + 12)
        self.rejected(self.dump_with(ucod=synth.ucod((7, 7))), 'UCOD-order')


class Sequence(Rejects):
    def test_game_ms(self):
        cps = synth.session(6)
        cps[3]['game_ms'] = 2500
        data = synth.dump(cps)
        self.rejected(data, 'game_ms', S.frame(data).checkpoints[3].offset + 8)
        cps = synth.series('ppsppf')
        self.assertEqual(cps[2]['game_ms'], cps[1]['game_ms'])
        self.accepted(synth.dump(cps))

    def test_call_decrease(self):
        cps = synth.session(6)
        cps[3]['sections']['CALL'] = synth.call(pumps=10, checks=3)
        data = synth.dump(cps)
        self.rejected(data, 'CALL-decrease', self.offset(data, 3, 'CALL', 8), text='pumps 10')
        cps = synth.session(6)
        cps[3]['sections']['CALL'] = struct.pack('<8I', 180, 2, 1, 2, 0, 4, 5, 3)
        self.rejected(synth.dump(cps), 'CALL-decrease', text='values.tag3 0')

    def test_call_periodic(self):
        cps = synth.session(6)
        cps[3]['sections']['CALL'] = synth.call(pumps=180, checks=4)
        data = synth.dump(cps)
        self.rejected(data, 'CALL-periodic', self.offset(data, 3, 'CALL', 8 + 28),
                      text='3 periodic checkpoints come before')
        # A save does not count: the periodic counter after it stays.
        cps = synth.series('ppspf')
        cps[3]['sections']['CALL'] = synth.call(pumps=180, checks=3)
        self.rejected(synth.dump(cps), 'CALL-periodic')

    def test_full_periodic(self):
        cps = synth.session(6)
        cps[2]['kind'] = 1
        cps[2]['sections']['SCR '] = synth.scr(random.Random(1))
        data = synth.dump(cps)
        self.rejected(data, 'full-periodic', S.frame(data).checkpoints[2].offset + 12)
        cps = synth.session(14)
        cps[10]['kind'] = 0
        cps[10]['sections']['SCR '] = b''
        self.rejected(synth.dump(cps), 'full-periodic', text='periodic checkpoint number 10')
        cps = synth.series('ppspppppppppf')           # index 10 is periodic number 9
        cps[10]['kind'] = 1
        cps[10]['sections']['SCR '] = synth.scr(random.Random(1))
        self.rejected(synth.dump(cps), 'full-periodic', text='number 9')

    def test_final_last_and_once(self):
        cps = synth.series('ppfp')
        data = synth.dump(cps)
        self.rejected(data, 'final', S.frame(data).checkpoints[2].offset + 12, text='not the last')
        cps = synth.series('ppff')
        self.rejected(synth.dump(cps), 'final')

    def test_incomplete(self):
        data = synth.dump(synth.series('pppp'))
        p = self.rejected(data, 'incomplete', text='no final checkpoint')
        self.assertEqual(p.offset, S.frame(data).checkpoints[3].offset)
        d = S.parse(data, complete=False)
        self.assertEqual([(x.rule, x.warning) for x in d.problems], [('incomplete', True)])
        self.assertFalse(d.complete)
        self.rejected(synth.dump([]), 'incomplete', 8)

    def test_all_problems_reported(self):
        cps = synth.session(6)
        cps[1]['sections']['SEED'] = b''
        cps[4]['sections']['FLAG'] = b'\0'
        _, problems = S.examine(synth.dump(cps))
        self.assertEqual([p.rule for p in problems], ['SEED-length', 'FLAG-length'])


class Decode(unittest.TestCase):
    def test_fixed(self):
        self.assertEqual(dict(S.decode('SEED', synth.seed(5, 6))), {'random_seed': 5, 'rand_state': 6})
        t = dict(S.decode('TIME', synth.time_(1, 2)))
        self.assertEqual((t['systemTimer.ticks'], t['GameTime.pause'], t['Animation.f_44']), (1, -1, -4))
        self.assertEqual(len(S.decode('TIME', synth.time_(gametime=False))), 2 + 7)
        self.assertEqual(len(S.decode('TIME', synth.time_(anim=False))), 2 + 3)
        self.assertEqual(dict(S.decode('CAM ', synth.cam(321)))['_x'], 321)
        self.assertEqual(dict(S.decode('CAM ', synth.cam()))['_roof'], -1)
        self.assertEqual(S.decode('CAM ', b''), [])
        self.assertEqual(dict(S.decode('MAP', synth.map_(4)))['avatar.mapNum'], 4)
        c = dict(S.decode('CALL', synth.call(77, 3, 9)))
        self.assertEqual((c['pumps'], c['events'], c['values.tag5'], c['checkpoints']), (77, 3, 5, 9))
        p = dict(S.decode('PROC', synth.proc()))
        self.assertEqual((p['totalProcesses'], p['slot3.pid'], p['slot9.notifyList.count']), (2, 7, 1))
        self.assertEqual(p['slot3.result'], -5)
        self.assertEqual(p['slot3.flags'], 0x10)
        u = dict(S.decode('UCOD', synth.ucod()))
        self.assertEqual(u['pid12.ip'], 0x40)
        self.assertIsNone(S.decode('FLAG', b'\0' * 1024))

    def test_proc_rows_flags(self):
        rows = S.proc_rows(synth.proc(((3, 7, 0, 1, 2, 0, 0x0008),)), 100)
        self.assertEqual(rows, [(3, 7, 0x0008, 105)])

    def test_bad_lengths(self):
        for tag, data in (('CAM ', b'\0' * 18), ('TIME', b'\0' * 9), ('TIME', b''), ('SEED', b''),
                          ('CALL', b''), ('PROC', synth.proc()[:-1])):
            with self.assertRaises(S.LayoutError, msg=tag):
                S.decode(tag, data)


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
        a = synth.item(random.Random(1))
        b = bytearray(a)
        # typeArray starts after x (2), y (2), z (1) arrays.
        b[1 + S.MAX_ITEMS * 5 + 2 * 10] ^= 1
        self.assertTrue(any(line.startswith('typeArray[10]') for line in S.section_diff('ITEM', a, bytes(b))))


class Screen(unittest.TestCase):
    def test_palette(self):
        self.assertEqual([S.vga8(v) for v in (0, 1, 32, 63)], [0, 4, 130, 255])

    def test_png(self):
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
    def run_dump(self, *args):
        buf = io.StringIO()
        with redirect_stdout(buf), contextlib.redirect_stderr(io.StringIO()):
            rc = S.main(['dump', *args])
        return rc, buf.getvalue()

    def test_dump_and_png(self):
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / 'STATE.OUT'
            p.write_bytes(synth.dump(synth.session(3)))
            rc, text = self.run_dump(str(p), '--fields')
            self.assertEqual(rc, 0)
            self.assertIn('3 checkpoints', text)
            self.assertIn('SCR=64768', text)
            self.assertIn('CAM: _x=100', text)
            self.assertIn('valid', text)
            with redirect_stdout(io.StringIO()):
                self.assertEqual(S.main(['png', str(p), '0', str(Path(t) / 's.png')]), 0)
            self.assertTrue((Path(t) / 's.png').exists())

    def test_dump_problems(self):
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / 'STATE.OUT'
            p.write_bytes(synth.dump(synth.series('ppp')))
            rc, text = self.run_dump(str(p), '-q')
            self.assertEqual(rc, 0)                        # incomplete: a warning for dump
            self.assertIn('warning [incomplete]', text)
            cps = synth.session(4)
            cps[1]['sections']['CAM '] = b'\0'
            p.write_bytes(synth.dump(cps))
            rc, text = self.run_dump(str(p), '-q')
            self.assertEqual(rc, 1)
            self.assertIn('error [CAM-length]: 1 time', text)
            p.write_bytes(b'nope')
            rc, text = self.run_dump(str(p))
            self.assertEqual(rc, 1)
            self.assertIn('[magic]', text)


if __name__ == '__main__':
    unittest.main()

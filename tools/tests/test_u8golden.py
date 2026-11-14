import argparse
import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import synth  # noqa: E402
from synth import S  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import u8golden as G  # noqa: E402
import run as R  # noqa: E402  (tools/dos, put on the path by u8golden)


def fake_dos(blobs, rpcalls=None, codes=(0, 0), status='exited'):
    """A DOS runner that 'replays' by writing blobs[0] in run1's folder and blobs[1] in run2's."""
    calls = []

    def go(exe, game, session, work):
        i = 0 if Path(work).name == 'run1' else 1
        calls.append((Path(exe), session))
        c = Path(work) / 'c'
        c.mkdir(parents=True, exist_ok=True)
        files = {}
        if blobs[i] is not None:
            (c / G.STATE).write_bytes(blobs[i])
            files[G.STATE] = c / G.STATE
        if rpcalls:
            (c / G.RPCALLS).write_bytes(rpcalls[i])
            files[G.RPCALLS] = c / G.RPCALLS
        return R.RunResult(status, codes[i], 0.01, Path(work), files)
    go.calls = calls
    return go


def fake_port(blob, code=0):
    def go(session, home, dumpdir):
        if blob is None:
            return 3, 'u8: something went wrong\n', None
        (Path(dumpdir) / G.STATE).write_bytes(blob)
        return code, 'u8: replay finished\n', Path(dumpdir) / G.STATE
    return go


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.goldens = self.root / 'goldens'
        self.sessions = self.root / 'sessions'
        self.session = synth.write_recording(self.sessions / 'intro')
        self.exe = self.root / 'U8RP.EXE'
        self.exe.write_bytes(b'MZ fake replay build')
        self.cps = synth.session(12)
        self.good = synth.dump(self.cps)

    def tearDown(self):
        self.tmp.cleanup()

    def make_args(self, **kw):
        a = dict(session=str(self.session), name='intro', exe=str(self.exe), game=None,
                 replace=False, cycles=R.DEFAULT_CYCLES, timeout=60, stall=0, dosbox=None,
                 keep=None, goldens=str(self.goldens))
        a.update(kw)
        return argparse.Namespace(**a)

    def verify_args(self, **kw):
        a = dict(names=[], port_exe=None, data=None, sessions=str(self.sessions), jobs=2,
                 out=None, goldens=str(self.goldens))
        a.update(kw)
        return argparse.Namespace(**a)

    def run_make(self, runner, **kw):
        lines = []
        rc = G.make(self.make_args(**kw), {}, runner=runner, dosbox_version='DOSBox-X test',
                    out=lines.append)
        return rc, '\n'.join(lines)

    def run_verify(self, runner, **kw):
        lines = []
        rc = G.verify(self.verify_args(**kw), {}, runner=runner, out=lines.append)
        return rc, '\n'.join(lines)

    def variant(self, index, tag, data):
        cps = synth.session(12)
        cps[index]['sections'][tag] = data
        return synth.dump(cps)


class Make(Base):
    def test_identical_runs(self):
        runner = fake_dos([self.good, self.good])
        rc, text = self.run_make(runner)
        self.assertEqual(rc, 0, text)
        self.assertIn('G5 PASS', text)
        self.assertEqual(len(runner.calls), 2)
        g = json.loads((self.goldens / 'intro' / 'golden.json').read_text())
        self.assertEqual(len(g['checkpoints']), 12)
        cp = g['checkpoints'][3]
        self.assertEqual((cp['index'], cp['game_ms'], cp['kind'], cp['screen']), (3, 4000, 0, None))
        self.assertEqual(list(cp['sections']), [S.name_of(t) for t in S.TAGS])
        cam = self.cps[3]['sections']['CAM ']
        self.assertEqual(cp['sections']['CAM'], {'blake2b': G.blake(cam), 'length': len(cam)})
        self.assertEqual(len(cp['sections']['CAM']['blake2b']), 64)          # BLAKE2b-256
        self.assertEqual(g['session']['sha256'], G.sha256_file(self.session / 'SESSION.U8R'))
        self.assertEqual(g['session']['stage_sha256'], G.stage_sha256(self.session / 'stage'))
        self.assertEqual(g['session']['data_fingerprint'], '0123456789abcdef')
        self.assertEqual(g['session']['args'], ['-n'])
        self.assertEqual(g['replay_exe']['sha256'], G.sha256_file(self.exe))
        self.assertEqual(g['dosbox'], {'version': 'DOSBox-X test', 'cycles': 'fixed 60000'})
        self.assertEqual(g['tool_version'], G.TOOL_VERSION)
        self.assertIsNone(g['rpcalls'])
        pngs = sorted(p.name for p in (self.goldens / 'intro').iterdir())
        self.assertEqual(pngs, ['golden.json', 'scr-0.png', 'scr-10.png', 'scr-11.png'])
        # Nothing but digests and PNGs.
        self.assertLess((self.goldens / 'intro' / 'golden.json').stat().st_size, 40000)

    def test_rpcalls(self):
        rc, _ = self.run_make(fake_dos([self.good, self.good], rpcalls=[b'calls', b'calls']))
        self.assertEqual(rc, 0)
        g = json.loads((self.goldens / 'intro' / 'golden.json').read_text())
        self.assertEqual(g['rpcalls'], {'blake2b': G.blake(b'calls'), 'length': 5})

    def test_differing_runs_fail_g5(self):
        other = self.variant(5, 'FLAG', bytes(1024))
        rc, text = self.run_make(fake_dos([self.good, other]))
        self.assertEqual(rc, 1)
        self.assertIn('G5 FAIL', text)
        self.assertIn('checkpoint 5', text)
        self.assertIn('section FLAG', text)
        self.assertIn('nothing written', text)
        self.assertFalse((self.goldens / 'intro').exists())

    def test_differing_fields_shown(self):
        other = self.variant(2, 'CAM ', synth.cam(101))
        rc, text = self.run_make(fake_dos([self.good, other]))
        self.assertEqual(rc, 1)
        self.assertIn('_x: 100 (run 1) != 101 (run 2)', text)

    def test_differing_rpcalls_fail(self):
        rc, text = self.run_make(fake_dos([self.good, self.good], rpcalls=[b'a', b'b']))
        self.assertEqual(rc, 1)
        self.assertIn('RPCALLS.OUT differs', text)
        self.assertFalse((self.goldens / 'intro').exists())

    def test_run_failures(self):
        rc, text = self.run_make(fake_dos([self.good, None]))
        self.assertEqual(rc, 1)
        self.assertIn('wrote no STATE.OUT', text)
        rc, text = self.run_make(fake_dos([self.good, self.good], status='timeout'))
        self.assertEqual(rc, 1)
        self.assertIn('did not end cleanly', text)
        rc, text = self.run_make(fake_dos([b'garbage', b'garbage']))
        self.assertEqual(rc, 1)
        self.assertIn('not a valid dump', text)
        self.assertFalse((self.goldens / 'intro').exists())

    def test_identical_invalid_runs_fail(self):
        # Two identical runs still fail when the dump breaks a rule, and nothing is written.
        cps = synth.session(12)
        cps[3]['sections']['CAM '] = b'\0' * 18
        bad = synth.dump(cps)
        rc, text = self.run_make(fake_dos([bad, bad]))
        self.assertEqual(rc, 1)
        self.assertIn('[CAM-length]', text)
        self.assertFalse((self.goldens / 'intro').exists())
        part = synth.dump(self.cps[:5])
        rc, text = self.run_make(fake_dos([part, part]))
        self.assertEqual(rc, 1)
        self.assertIn('[incomplete]', text)

    def test_final_without_screen(self):
        # A final written after the game's exit has no screen, so no PNG.
        cps = synth.session(12)
        for tag in ('PROC', 'UCOD', 'SCR '):
            cps[11]['sections'][tag] = b''
        data = synth.dump(cps)
        rc, text = self.run_make(fake_dos([data, data]))
        self.assertEqual(rc, 0, text)
        g = json.loads((self.goldens / 'intro' / 'golden.json').read_text())
        self.assertIsNone(g['checkpoints'][11]['screen'])
        self.assertFalse((self.goldens / 'intro' / 'scr-11.png').exists())

    def test_replace_protection(self):
        self.assertEqual(self.run_make(fake_dos([self.good, self.good]))[0], 0)
        before = (self.goldens / 'intro' / 'golden.json').read_text()
        other = self.variant(4, 'SEED', synth.seed(1, 2))
        rc, text = self.run_make(fake_dos([other, other]))
        self.assertEqual(rc, 2)
        self.assertIn('never regenerated silently', text)
        self.assertEqual((self.goldens / 'intro' / 'golden.json').read_text(), before)
        rc, text = self.run_make(fake_dos([other, other]), replace=True)
        self.assertEqual(rc, 0, text)
        self.assertIn('what changed', text)
        self.assertIn('checkpoint 4', text)
        self.assertIn('section SEED', text)
        self.assertNotEqual((self.goldens / 'intro' / 'golden.json').read_text(), before)
        rc, text = self.run_make(fake_dos([other, other]), replace=True)
        self.assertIn('nothing changed', text)

    def test_missing_inputs(self):
        rc, text = self.run_make(fake_dos([self.good] * 2), exe=str(self.root / 'nope.exe'))
        self.assertEqual(rc, 2)
        rc, text = self.run_make(fake_dos([self.good] * 2), session=str(self.root))
        self.assertEqual(rc, 2)


class Verify(Base):
    def setUp(self):
        super().setUp()
        self.assertEqual(self.run_make(fake_dos([self.good, self.good]))[0], 0)

    def test_match(self):
        rc, text = self.run_verify(fake_port(self.good))
        self.assertEqual(rc, 0, text)
        self.assertIn('ok   intro: 12 checkpoints match', text)
        self.assertIn('G6 PASS', text)

    def test_one_section_differs(self):
        rc, text = self.run_verify(fake_port(self.variant(7, 'PROC', synth.proc(((3, 7, 5, 1, 2, 0),
                                                                                 (9, 12, 0, 4, 1, 1))))))
        self.assertEqual(rc, 1)
        self.assertIn('FAIL intro: checkpoint 7 (game 8000 ms), section PROC', text)
        self.assertIn('G6 FAIL', text)

    def test_screen_differs_writes_pngs(self):
        import random
        cps = synth.session(12)
        cps[10]['sections']['SCR '] = synth.scr(random.Random(5), 77)
        out = self.root / 'vout'
        rc, text = self.run_verify(fake_port(synth.dump(cps)), out=str(out))
        self.assertEqual(rc, 1)
        self.assertIn('section SCR', text)
        self.assertEqual(sorted(p.name for p in (out / 'intro').iterdir()),
                         ['scr-10-diff.png', 'scr-10-dos.png', 'scr-10-port.png'])

    def test_later_screen_written(self):
        import random
        cps = synth.session(12)
        cps[4]['sections']['CAM '] = synth.cam(7)
        cps[11]['sections']['SCR '] = synth.scr(random.Random(5), 9)
        out = self.root / 'vout'
        rc, text = self.run_verify(fake_port(synth.dump(cps)), out=str(out))
        self.assertEqual(rc, 1)
        self.assertIn('checkpoint 4', text)
        self.assertIn('screen of checkpoint 11 differs', text)
        self.assertTrue((out / 'intro' / 'scr-11-diff.png').exists())

    def test_fewer_checkpoints(self):
        # Without its final checkpoint the port's dump is incomplete: an error for verify.
        rc, text = self.run_verify(fake_port(synth.dump(self.cps[:8])))
        self.assertEqual(rc, 1)
        self.assertIn('not a valid dump', text)
        self.assertIn('[incomplete]', text)
        # A complete dump that ends early.
        rc, text = self.run_verify(fake_port(synth.dump(synth.series('ppppppp' + 'f'))))
        self.assertEqual(rc, 1)
        self.assertIn('checkpoint 7', text)

    def test_invalid_port_dump(self):
        cps = synth.session(12)
        cps[5]['sections']['UCOD'] = synth.ucod((7, 99))
        rc, text = self.run_verify(fake_port(synth.dump(cps)))
        self.assertEqual(rc, 1)
        self.assertIn('[UCOD-pid]', text)
        self.assertIn('byte ', text)

    def test_no_dump(self):
        rc, text = self.run_verify(fake_port(None))
        self.assertEqual(rc, 1)
        self.assertIn('wrote no STATE.OUT', text)

    def test_stale_recording(self):
        (self.session / 'SESSION.U8R').write_bytes(b'U8REC 1\nend\n\x05\x00\x02')
        rc, text = self.run_verify(fake_port(self.good))
        self.assertEqual(rc, 1)
        self.assertIn('not the recording the golden was made from', text)

    def test_stale_stage(self):
        (self.session / 'stage' / 'SAVEGAME' / 'U8SAVE.002').write_bytes(b'x')
        rc, text = self.run_verify(fake_port(self.good))
        self.assertEqual(rc, 1)
        self.assertIn('not the stage', text)

    def test_session_from_paths(self):
        lines = []
        args = self.verify_args(sessions=None, names=['intro'])
        rc = G.verify(args, {'sessions': {'intro': str(self.session)}}, runner=fake_port(self.good),
                      out=lines.append)
        self.assertEqual(rc, 0, lines)
        rc = G.verify(args, {}, runner=fake_port(self.good), out=lines.append)
        self.assertEqual(rc, 1)
        self.assertIn('no session folder', lines[-2])

    def test_golden_screen_roundtrip(self):
        g = json.loads((self.goldens / 'intro' / 'golden.json').read_text())
        for entry in g['checkpoints']:
            if entry['screen']:
                b = G.golden_screen(self.goldens / 'intro', entry)
                self.assertEqual(G.blake(b), entry['sections']['SCR']['blake2b'])


class Compare(Base):
    def files(self, a, b):
        pa, pb = self.root / 'dos.out', self.root / 'port.out'
        pa.write_bytes(a)
        pb.write_bytes(b)
        return argparse.Namespace(dos=str(pa), port=str(pb), out=str(self.root / 'cmp'))

    def compare(self, a, b):
        lines = []
        return G.compare(self.files(a, b), out=lines.append), '\n'.join(lines)

    def test_identical(self):
        rc, text = self.compare(self.good, self.good)
        self.assertEqual(rc, 0)
        self.assertIn('identical: 12 checkpoints', text)

    def test_fields(self):
        cps = synth.session(12)
        cps[6]['sections']['TIME'] = synth.time_(6 * 18, 999)
        cps[6]['sections']['CALL'] = synth.call(pumps=6 * 60 + 1, checks=6)
        rc, text = self.compare(self.good, synth.dump(cps))
        self.assertEqual(rc, 1)
        self.assertIn('checkpoint 6 (game 7000 ms), section TIME: digest differs', text)
        self.assertIn('Kernel.theCurrentTick: 180 (dos) != 999 (port)', text)
        self.assertIn('sections differing at checkpoint 6: TIME CALL', text)

    def test_bytes_and_screens(self):
        import random
        cps = synth.session(12)
        flag = bytearray(cps[10]['sections']['FLAG'])
        flag[17] ^= 0xFF
        cps[10]['sections']['FLAG'] = bytes(flag)
        cps[10]['sections']['SCR '] = synth.scr(random.Random(1), 3)
        rc, text = self.compare(self.good, synth.dump(cps))
        self.assertEqual(rc, 1)
        self.assertIn('section FLAG', text)
        self.assertIn('first differing byte at offset 17', text)
        self.assertEqual(sorted(p.name for p in (self.root / 'cmp').iterdir()),
                         ['scr-10-diff.png', 'scr-10-dos.png', 'scr-10-port.png'])

    def test_header_difference(self):
        cps = synth.session(12)
        cps[3]['game_ms'] = 4001
        rc, text = self.compare(self.good, synth.dump(cps))
        self.assertIn('checkpoint 3: game_ms 4000 (dos) != 4001 (port)', text)

    def test_bad_file(self):
        rc, text = self.compare(self.good, b'U8ST\x01\x00\x00\x00CHK ')
        self.assertEqual(rc, 2)
        self.assertIn('truncated', text)

    def test_identical_broken_files_fail(self):
        cut = self.good[:len(self.good) // 2]
        rc, text = self.compare(cut, cut)
        self.assertEqual(rc, 2)
        self.assertIn('dos', text)
        self.assertIn('port', text)
        self.assertIn('[truncated]', text)
        cps = synth.session(12)
        proc = synth.proc(((3, 7, 0, 1, 2, 0, 0x0008), (9, 12, 0, 4, 1, 1)))
        cps[4]['sections']['PROC'] = proc
        bad = synth.dump(cps)
        rc, text = self.compare(bad, bad)
        self.assertEqual(rc, 2)
        self.assertEqual(text.count('[UCOD-phantom]'), 2)

    def test_incomplete_is_a_warning(self):
        part = synth.dump(self.cps[:6])
        rc, text = self.compare(part, part)
        self.assertEqual(rc, 0)
        self.assertIn('warning', text)
        self.assertIn('[incomplete]', text)
        self.assertIn('identical: 6 checkpoints', text)

    def test_cli(self):
        a = self.files(self.good, self.good)
        with redirect_stdout(io.StringIO()) as buf:
            rc = G.main(['--paths', str(self.root / 'none.toml'), 'compare', a.dos, a.port])
        self.assertEqual(rc, 0)
        self.assertIn('identical', buf.getvalue())


class Hashes(unittest.TestCase):
    def test_stage_hash_stable(self):
        with tempfile.TemporaryDirectory() as t:
            a = synth.write_recording(Path(t) / 'a')
            b = synth.write_recording(Path(t) / 'b')
            self.assertEqual(G.stage_sha256(a / 'stage'), G.stage_sha256(b / 'stage'))
            (b / 'stage' / 'SAVEGAME' / 'U8SAVE.001').write_bytes(b'save two')
            self.assertNotEqual(G.stage_sha256(a / 'stage'), G.stage_sha256(b / 'stage'))
            # A rename is a change too, even with the same bytes.
            (a / 'stage' / 'SAVEGAME' / 'U8SAVE.001').rename(a / 'stage' / 'SAVEGAME' / 'U8SAVE.009')
            c = synth.write_recording(Path(t) / 'c')
            self.assertNotEqual(G.stage_sha256(a / 'stage'), G.stage_sha256(c / 'stage'))
            self.assertIsNone(G.stage_sha256(Path(t) / 'missing'))

    def test_header(self):
        with tempfile.TemporaryDirectory() as t:
            s = synth.write_recording(Path(t) / 's')
            h = G.read_header(s / 'SESSION.U8R')
            self.assertEqual((h['quantum'], h['data'], h['arg']), ('1000', '0123456789abcdef', ['-n']))


if __name__ == '__main__':
    unittest.main()

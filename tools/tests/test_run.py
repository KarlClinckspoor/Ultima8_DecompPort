import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'dos'))
import run as R  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
import synth  # noqa: E402


def hello_com(exit_code: int, fname=b'OUT.TXT', msg=b'hello from dos\r\n') -> bytes:
    """A .COM program: creates fname, writes msg, closes it, exits with exit_code (int 21h)."""
    fail, fn = 0x120, 0x125
    ms = fn + len(fname) + 1
    code = (bytes([0xB4, 0x3C, 0x31, 0xC9, 0xBA]) + struct.pack('<H', fn)         # create
            + bytes([0xCD, 0x21, 0x72, fail - 0x10B])                              # jc fail
            + bytes([0x89, 0xC3, 0xB4, 0x40, 0xB9]) + struct.pack('<H', len(msg))  # write
            + bytes([0xBA]) + struct.pack('<H', ms) + bytes([0xCD, 0x21])
            + bytes([0xB4, 0x3E, 0xCD, 0x21])                                      # close
            + bytes([0xB8, exit_code, 0x4C, 0xCD, 0x21])                           # exit code
            + bytes([0xB8, 0x01, 0x4C, 0xCD, 0x21]))                               # fail: exit 1
    assert len(code) == fn - 0x100
    return code + fname + b'\0' + msg


class Unit(unittest.TestCase):
    def test_cycles(self):
        self.assertEqual(R.cycles_setting(30000), 'fixed 30000')
        self.assertEqual(R.cycles_setting('fixed 45000'), 'fixed 45000')
        self.assertEqual(R.cycles_setting('MAX'), 'max')
        for bad in ('0', 'auto', '-5', 'fixed'):
            with self.assertRaises(ValueError):
                R.cycles_setting(bad)

    def test_batch(self):
        b = R.batch_text('U8RP.EXE -n')
        lines = b.split('\r\n')
        self.assertEqual(lines[1], 'U8RP.EXE -n >> C:\\RUN.LOG')
        self.assertEqual(lines[2], 'if errorlevel 255 goto rc255')
        self.assertIn('if errorlevel 1 goto rc1', lines)
        self.assertIn('echo 0 >C:\\RC.TXT', lines)
        self.assertIn(':rc37', lines)
        self.assertEqual(lines[lines.index(':rc37') + 1], 'echo 37 >C:\\RC.TXT')

    def test_conf(self):
        c = R.conf_text(Path('/x/c'), 'fixed 60000', 16)
        for want in ('machine=svga_s3', 'memsize=16', 'cycles=fixed 60000', 'turbo=true',
                     'sbtype=sbpro1', 'ems=true', 'xms=true', 'synchronize time=false', 'call RUN.BAT'):
            self.assertIn(want, c.splitlines())
        self.assertIn('turbo=false', R.conf_text(Path('/x/c'), 'max', 16).splitlines())

    def test_prepare(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            game = t / 'game'
            (game / 'SAVEGAME').mkdir(parents=True)
            (game / 'STATIC').mkdir()
            (game / 'SAVEGAME' / 'U8SAVE.000').write_bytes(b'retail save')
            (game / 'STATIC' / 'X.FLX').write_bytes(b'data')
            sess = synth.write_recording(t / 'sess')
            exe = t / 'u8rp.exe'
            exe.write_bytes(b'MZ')
            drive = R.prepare(t / 'work', game, sess, exe)
            self.assertEqual((drive / 'U8RP.EXE').read_bytes(), b'MZ')
            self.assertTrue((drive / 'SESSION.U8R').exists())
            self.assertEqual(sorted(p.name for p in (drive / 'SAVEGAME').iterdir()), ['U8SAVE.001'])
            self.assertTrue((drive / 'GAMEDAT').is_dir())
            self.assertEqual((drive / 'STATIC' / 'X.FLX').read_bytes(), b'data')
            # The game folder itself is untouched.
            self.assertEqual(sorted(p.name for p in (game / 'SAVEGAME').iterdir()), ['U8SAVE.000'])
            (game / 'RC.TXT').write_text('x')
            with self.assertRaises(SystemExit):
                R.prepare(t / 'work2', game)


@unittest.skipUnless(R.find_dosbox(None, R.load_paths()), 'dosbox-x not configured')
class RealDosbox(unittest.TestCase):
    def test_com_program(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            com = t / 'HELLO.COM'
            com.write_bytes(hello_com(42))
            r = R.run(com, None, collect=('OUT.TXT', 'NOPE.TXT'), work=t / 'work', out=t / 'out',
                      timeout=120, stall=60)
            self.assertEqual(r.status, 'exited')
            self.assertEqual(r.exit_code, 42)
            self.assertTrue(r.ok)
            self.assertEqual(r.files['OUT.TXT'].read_bytes(), b'hello from dos\r\n')
            self.assertEqual(r.files['OUT.TXT'].parent, t / 'out')
            self.assertNotIn('NOPE.TXT', r.files)

    def test_exit_zero(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / 'ZERO.COM').write_bytes(hello_com(0))
            r = R.run(t / 'ZERO.COM', None, work=t / 'work', timeout=120)
            self.assertEqual((r.status, r.exit_code), ('exited', 0))

    def test_timeout(self):
        with tempfile.TemporaryDirectory() as t:
            t = Path(t)
            (t / 'SPIN.COM').write_bytes(b'\xEB\xFE')          # jmp $
            r = R.run(t / 'SPIN.COM', None, work=t / 'work', timeout=4, stall=0)
            self.assertEqual(r.status, 'timeout')
            self.assertIsNone(r.exit_code)
            self.assertFalse(r.ok)

    def test_version(self):
        v = R.dosbox_version(R.find_dosbox(None, R.load_paths()))
        self.assertTrue(v.startswith('DOSBox-X'), v)


if __name__ == '__main__':
    unittest.main()

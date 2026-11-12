#!/usr/bin/env python3
r"""Run a DOS program headless in DOSBox-X, in a prepared copy of a game folder.

    uv run python tools/dos/run.py EXE [ARG ...] [--game DIR] [--session DIR] [--collect NAME ...]
        [--cycles N|max] [--timeout S] [--stall S] [--memsize MB] [--work DIR] [--out DIR]
        [--dosbox PATH] [--paths tools/dos/paths.toml]

The work folder holds `c/` (mounted as C: and made the current drive), the generated
`dosbox.conf` and DOSBox-X's own log `dosbox.log` (its lines from the emulated machine carry
the emulated cycle count, so two runs' logs show where they part). `c/` is a copy of the game folder (the original is never written); with a session
folder, its `SESSION.U8R` is copied in and its `stage/GAMEDAT` and `stage/SAVEGAME` replace the
copy's folders of those names, so the game starts from the saved games the port's replay starts
from. EXE (a host file: .EXE, .COM or .BAT) is copied into `c/` and run from `C:\RUN.BAT`, its
standard output going to `C:\RUN.LOG`. DOS's exit code cannot be seen from outside DOSBox-X, so
the batch file walks an `if errorlevel` ladder and writes the code to `C:\RC.TXT`, which is read
back.

Speed: `cycles=fixed N` with turbo on and the turbo stops off (`--cycles`, default
DEFAULT_CYCLES). With a fixed count every emulated millisecond runs exactly N cycles, so the
emulated machine is the same from run to run; turbo only stops DOSBox-X waiting for the host
clock between emulated milliseconds, so the wall time is short and does not leak into the
emulated time. `--cycles max` is accepted for experiments: DOSBox-X then sizes the slices from
the host's speed, which is not deterministic. The BIOS date and time are set to a fixed value
and the host time sync is off.

The machine matches the GOG release's dosboxULTIMA8.conf: svga_s3, 16 MB, EMS, XMS and UMB on,
a Sound Blaster Pro 1 at 220/5/1/5, an intelligent-mode MPU-401 (no MIDI output device),
PC speaker and Disney on. Video and audio go to SDL's dummy drivers.

The run is killed when it passes --timeout, or when none of the watched files (RUN.LOG and the
files to collect) has changed size for --stall seconds (0: never). Exit status of this script:
0 if the program ran to its end (whatever its own exit code), 1 otherwise; the result line
gives DOS's exit code.
"""
from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
import tempfile
import time
import tomllib
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
DEFAULT_PATHS = HERE / 'paths.toml'
DEFAULT_CYCLES = 'fixed 60000'
DEFAULT_TIMEOUT = 600
DEFAULT_STALL = 120
RESERVED = ('RUN.BAT', 'RUN.LOG', 'RC.TXT')


def load_paths(path=None) -> dict:
    """paths.toml as a dict; {} if the file is missing."""
    p = Path(path) if path else DEFAULT_PATHS
    if not p.exists():
        return {}
    with open(p, 'rb') as f:
        return tomllib.load(f)


def find_dosbox(given=None, paths=None) -> str | None:
    """The DOSBox-X executable: --dosbox, then paths.toml's `dosbox`, then the PATH."""
    for c in [given, (paths or {}).get('dosbox'), 'dosbox-x']:
        if not c:
            continue
        if os.sep in c or '/' in c:
            if Path(c).exists():
                return str(c)
        else:
            w = shutil.which(c)
            if w:
                return w
    return None


def dosbox_version(exe: str) -> str:
    """'DOSBox-X <version>': from the Windows version resource, else `-version`'s output."""
    if sys.platform == 'win32':
        try:
            import ctypes
            from ctypes import wintypes
            v = ctypes.windll.version
            n = v.GetFileVersionInfoSizeW(str(exe), None)
            buf = ctypes.create_string_buffer(n)
            if n and v.GetFileVersionInfoW(str(exe), 0, n, buf):
                ptr, size = ctypes.c_void_p(), wintypes.UINT()
                v.VerQueryValueW(buf, r'\VarFileInfo\Translation', ctypes.byref(ptr), ctypes.byref(size))
                lang = ctypes.cast(ptr, ctypes.POINTER(ctypes.c_ushort * 2)).contents
                key = r'\StringFileInfo\%04x%04x\ProductVersion' % (lang[0], lang[1])
                if v.VerQueryValueW(buf, key, ctypes.byref(ptr), ctypes.byref(size)) and size.value:
                    return 'DOSBox-X ' + ctypes.wstring_at(ptr, size.value).rstrip('\0').strip()
        except (OSError, AttributeError, ValueError):
            pass
    try:
        p = subprocess.run([exe, '-version'], capture_output=True, text=True, timeout=30,
                           env=dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy'))
        line = (p.stdout + p.stderr).strip().splitlines()
        if line:
            return line[0].strip()
    except (OSError, subprocess.TimeoutExpired):
        pass
    return 'DOSBox-X (version unknown)'


def cycles_setting(cycles) -> str:
    """'max', or 'fixed N' from N or 'fixed N'."""
    s = str(cycles).strip().lower()
    if s == 'max':
        return 'max'
    if s.startswith('fixed'):
        s = s[5:].strip()
    if not s.isdigit() or int(s) <= 0:
        raise ValueError(f'cycles must be a positive number or max, not {cycles!r}')
    return f'fixed {int(s)}'


@dataclass
class RunResult:
    status: str                    # 'exited', 'timeout', 'stalled'
    exit_code: int | None          # DOS's errorlevel, None when RC.TXT was not written
    wall: float
    work: Path
    files: dict[str, Path] = field(default_factory=dict)   # collected name -> host path
    log: str = ''

    @property
    def ok(self) -> bool:
        return self.status == 'exited' and self.exit_code is not None


def _copy_dir(src: Path, dst: Path):
    shutil.copytree(src, dst, dirs_exist_ok=True)


def _find(root: Path, name: str) -> Path | None:
    """A file or folder in root by its DOS (case-blind) name."""
    for p in root.iterdir():
        if p.name.upper() == name.upper():
            return p
    return None


def prepare(work: Path, game, session=None, exe=None) -> Path:
    """Lay out work/c from the game folder, the session and the program; return work/c."""
    drive = work / 'c'
    if drive.exists():
        shutil.rmtree(drive)
    if game:
        shutil.copytree(game, drive)
    else:
        drive.mkdir(parents=True)
    for name in RESERVED:
        if _find(drive, name):
            raise SystemExit(f'the game folder already has {name}, which the runner writes')
    if session:
        session = Path(session)
        rec = session / 'SESSION.U8R'
        if not rec.exists():
            raise SystemExit(f'no SESSION.U8R in {session}')
        shutil.copyfile(rec, drive / 'SESSION.U8R')
        stage = session / 'stage'
        for sub in ('GAMEDAT', 'SAVEGAME'):
            src = _find(stage, sub) if stage.is_dir() else None
            if src is None:
                continue
            old = _find(drive, sub)
            if old is not None:
                shutil.rmtree(old)
            _copy_dir(src, drive / sub)
    if exe:
        exe = Path(exe)
        shutil.copyfile(exe, drive / exe.name.upper())
    return drive


def batch_text(command: str) -> str:
    """RUN.BAT: the command, then its errorlevel into RC.TXT (highest first, so each test is
    made before anything else can touch the errorlevel)."""
    lines = ['@echo off', f'{command} >> C:\\RUN.LOG']
    lines += [f'if errorlevel {n} goto rc{n}' for n in range(255, 0, -1)]
    lines += ['echo 0 >C:\\RC.TXT', 'goto done']
    for n in range(255, 0, -1):
        lines += [f':rc{n}', f'echo {n} >C:\\RC.TXT', 'goto done']
    lines += [':done']
    return '\r\n'.join(lines) + '\r\n'


def conf_text(drive: Path, cycles: str, memsize: int, logfile: Path | None = None) -> str:
    return '\n'.join([
        '[sdl]', 'autolock=false', 'waitonerror=false', 'priority=normal,normal',
        '[log]', f'logfile={logfile or ""}',
        '[dosbox]', 'machine=svga_s3', f'memsize={memsize}', 'quit warning=false',
        'synchronize time=false', 'working directory option=noprompt',
        '[render]', 'frameskip=0',
        '[cpu]', 'core=normal', 'cputype=auto', f'cycles={cycles}',
        f'turbo={"true" if cycles != "max" else "false"}',
        'stop turbo on key=false', 'stop turbo after second=0',
        '[mixer]', 'nosound=false', 'rate=44100', 'blocksize=1024', 'prebuffer=25',
        '[midi]', 'mpu401=intelligent', 'mididevice=none',
        '[sblaster]', 'sbtype=sbpro1', 'sbbase=220', 'irq=5', 'dma=1', 'hdma=5', 'sbmixer=true',
        'oplmode=auto', 'oplemu=default', 'oplrate=44100',
        '[gus]', 'gus=false',
        '[speaker]', 'pcspeaker=true', 'pcrate=44100', 'tandy=auto', 'disney=true',
        '[joystick]', 'joysticktype=none',
        '[serial]', 'serial1=dummy', 'serial2=dummy', 'serial3=disabled', 'serial4=disabled',
        '[dos]', 'xms=true', 'ems=true', 'umb=true', 'keyboardlayout=us',
        '[autoexec]', f'mount c "{drive}"', 'c:', 'date 01/01/1996', 'time 00:00:00',
        'call RUN.BAT', 'exit']) + '\n'


def run(exe, game=None, *, session=None, args=(), collect=(), work=None, out=None,
        cycles=DEFAULT_CYCLES, timeout=DEFAULT_TIMEOUT, stall=DEFAULT_STALL, memsize=16,
        dosbox=None, paths=None) -> RunResult:
    """Run EXE once. work: the folder to build in (a new temporary one if None; it is left in
    place for the caller). out: where collected files are copied (default: they stay in
    work/c). Returns a RunResult; files lists the collected files that exist."""
    paths = paths if paths is not None else load_paths()
    box = find_dosbox(dosbox, paths)
    if not box:
        raise SystemExit('dosbox-x not found; pass --dosbox or set dosbox in paths.toml')
    cyc = cycles_setting(cycles)
    work = Path(work) if work else Path(tempfile.mkdtemp(prefix='u8dos-'))
    work.mkdir(parents=True, exist_ok=True)
    drive = prepare(work.resolve(), game, session, exe)
    command = ' '.join([('call ' if Path(exe).suffix.upper() == '.BAT' else '') + Path(exe).name.upper(),
                        *map(str, args)])
    (drive / 'RUN.BAT').write_bytes(batch_text(command).encode('ascii'))
    conf = work / 'dosbox.conf'
    conf.write_text(conf_text(drive.resolve(), cyc, memsize, (work / 'dosbox.log').resolve()))
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
    watched = ['RUN.LOG', *collect]
    start = time.monotonic()
    proc = subprocess.Popen([box, '-conf', str(conf), '-exit', '-silent', '-nogui', '-nomenu',
                             '-fastlaunch'], cwd=str(work), stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL, env=env)
    status = 'exited'
    last, sizes = start, None
    while proc.poll() is None:
        time.sleep(0.2)
        now = time.monotonic()
        s = tuple((drive / n).stat().st_size if (drive / n).exists() else -1 for n in watched)
        if s != sizes:
            sizes, last = s, now
        if now - start > timeout:
            status = 'timeout'
        elif stall and now - last > stall:
            status = 'stalled'
        if status != 'exited':
            proc.kill()
            proc.wait()
            break
    wall = time.monotonic() - start
    code = None
    rc = drive / 'RC.TXT'
    if status == 'exited' and rc.exists():
        txt = rc.read_text(errors='replace').strip()
        code = int(txt) if txt.isdigit() else None
    files = {}
    if out:
        out = Path(out)
        out.mkdir(parents=True, exist_ok=True)
    for name in collect:
        p = _find(drive, name)
        if p is None or not p.is_file():
            continue
        if out:
            dst = out / name
            shutil.copyfile(p, dst)
            p = dst
        files[name] = p
    log = drive / 'RUN.LOG'
    return RunResult(status, code, wall, work, files,
                     log.read_text(errors='replace') if log.exists() else '')


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('exe', help='the DOS program (host path)')
    ap.add_argument('args', nargs='*', help="the program's arguments")
    ap.add_argument('--paths', default=str(DEFAULT_PATHS))
    ap.add_argument('--game', help="game folder to copy (default: paths.toml's game_english); "
                                   "'none' for an empty drive")
    ap.add_argument('--session', help='session folder (SESSION.U8R, stage/)')
    ap.add_argument('--collect', nargs='*', default=[], help='files to collect from C:\\ afterwards')
    ap.add_argument('--cycles', default=DEFAULT_CYCLES, help=f'fixed N or max (default {DEFAULT_CYCLES!r})')
    ap.add_argument('--timeout', type=float, default=DEFAULT_TIMEOUT)
    ap.add_argument('--stall', type=float, default=DEFAULT_STALL,
                    help='kill when no watched file grows for this long (0: never)')
    ap.add_argument('--memsize', type=int, default=16)
    ap.add_argument('--work', help='work folder (default: a new temporary folder, kept)')
    ap.add_argument('--out', help='copy the collected files here')
    ap.add_argument('--dosbox', help='dosbox-x executable')
    a = ap.parse_args(argv)
    paths = load_paths(a.paths)
    game = None if a.game == 'none' else (a.game or paths.get('game_english'))
    r = run(a.exe, game, session=a.session, args=a.args, collect=a.collect, work=a.work, out=a.out,
            cycles=a.cycles, timeout=a.timeout, stall=a.stall, memsize=a.memsize,
            dosbox=a.dosbox, paths=paths)
    print(f'{r.status}: exit code {r.exit_code if r.exit_code is not None else "unknown"}, '
          f'{r.wall:.1f} s wall, work {r.work}')
    for name in a.collect:
        p = r.files.get(name)
        print(f'  {name}: {f"{p.stat().st_size} bytes at {p}" if p else "not written"}')
    return 0 if r.ok else 1


if __name__ == '__main__':
    sys.exit(main())

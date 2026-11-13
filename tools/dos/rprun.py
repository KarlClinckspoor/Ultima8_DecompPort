#!/usr/bin/env python3
"""Run the replay build (U8RP.EXE) on one port recording in a headless DOSBox-X.

    python tools/dos/rprun.py U8RP.EXE GAME SESSION WORK [TIMEOUT] [--dosbox EXE] [--lenient]
                              [--max-pumps N] [--keep STATIC/I81B4U83.ICU] [--no-stage]
                              [--core normal] [--cputype 386]

GAME is a game folder (copied, never changed), SESSION a recording folder (SESSION.U8R and
stage/ with GAMEDAT and SAVEGAME), WORK a folder this script empties and fills: GAME/ is the
copy of the game with the recording's saves over it, U8RP.EXE and SESSION.U8R put in, and the
DOSBox-X configuration. The game's arguments are the recording's (its arg= header lines).
DOSBox-X is killed after TIMEOUT seconds (default 600). Prints RPCALLS.OUT and the exit code.

The copy loses STATIC/I81B4U83.ICU unless --keep names it (the kept recordings' data folder has
that file, which the recording sessions did not). --lenient sets RPLENIENT=1 (pumps skip the
VALUE and CHECK operations nothing asked for: for builds whose value hooks are not in yet);
--max-pumps sets RPMAXPUMPS. --no-stage leaves the game folder's own GAMEDAT and SAVEGAME
(diagnostics: the port's KERNEL.DAT from a recording's stage makes DOS's Kernel::load fault).
--core/--cputype: DOSBox-X's CPU (default normal/386, as build.py; with the dynamic core that
faulting start ran on with no message and never reached a pump). The extender's own messages go to
RPSTDOUT.TXT and are printed. Standard library only; this is the minimal runner of package W2
(tools/dos/run.py is the general one).
"""
import argparse, os, shutil, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
DROPPED = ['STATIC/I81B4U83.ICU']


def find_dosbox(given):
	if given:
		return given
	toml = HERE / 'paths.toml'
	if toml.exists():
		for line in toml.read_text().splitlines():
			key, _, value = line.partition('=')
			if key.strip() == 'dosbox':
				return value.split('#')[0].strip().strip('"')
	found = shutil.which('dosbox-x')
	if not found:
		raise SystemExit('dosbox-x not found; pass --dosbox')
	return found


def header_args(session):
	"""The arg= lines of SESSION.U8R's header, in order."""
	args = []
	with open(session, 'rb') as f:
		if f.readline().rstrip(b'\r\n') != b'U8REC 1':
			raise SystemExit(f'{session}: not a recording')
		for raw in f:
			line = raw.rstrip(b'\r\n').decode('latin1')
			if line == 'end':
				return args
			if line.startswith('arg='):
				args.append(line[4:])
	raise SystemExit(f'{session}: no complete header')


def prepare(args, work):
	if work.exists():
		shutil.rmtree(work)
	game = work / 'GAME'
	shutil.copytree(args.game, game)
	for rel in DROPPED:
		if rel not in args.keep:
			(game / rel).unlink(missing_ok=True)
	stage = Path(args.session) / 'stage'
	for name in () if args.no_stage else ('GAMEDAT', 'SAVEGAME'):
		if (stage / name).is_dir():
			# Whatever case the game folder spells it in.
			for old in [p for p in game.iterdir() if p.name.upper() == name]:
				shutil.rmtree(old)
			shutil.copytree(stage / name, game / name)
	shutil.copyfile(args.exe, game / 'U8RP.EXE')
	shutil.copyfile(Path(args.session) / 'SESSION.U8R', game / 'SESSION.U8R')
	for stale in ('RPCALLS.OUT', 'RPEXIT.TXT', 'RPSTDOUT.TXT'):
		(game / stale).unlink(missing_ok=True)
	return game


def write_conf(args, work, game, game_args):
	env = []
	if args.lenient:
		env.append('set RPLENIENT=1')
	if args.max_pumps:
		env.append(f'set RPMAXPUMPS={args.max_pumps}')
	# The exit code, highest first, as DOS batch files test it.
	codes = [f'if errorlevel {n} goto e{n}' for n in range(5, 0, -1)] + ['echo 0>RPEXIT.TXT', 'goto done']
	for n in range(5, 0, -1):
		codes += [f':e{n}', f'echo {n}>RPEXIT.TXT', 'goto done']
	# The extender's messages (a fault, a bad image) go to standard output: RPSTDOUT.TXT.
	batch = ['@echo off', 'c:'] + env + [' '.join(['U8RP.EXE'] + game_args + ['> RPSTDOUT.TXT'])] + codes + [':done']
	(game / 'RPRUN.BAT').write_bytes(('\r\n'.join(batch) + '\r\n').encode('latin1'))
	conf = '\n'.join([
		'[sdl]', 'autolock=false', 'waitonerror=false',
		'[dosbox]', 'machine=svga_s3', 'memsize=16', 'quit warning=false',
		'working directory option=noprompt', f'working directory default={work}',
		'[cpu]', f'core={args.core}', f'cputype={args.cputype}', 'cycles=max',
		'[dos]', 'ems=true', 'xms=true',
		'[sblaster]', 'sbtype=sbpro1',
		'[autoexec]', f'mount c "{game}"', 'c:', 'call rprun.bat', 'exit']) + '\n'
	path = work / 'dosbox.conf'
	path.write_text(conf)
	return path


def main():
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument('exe')
	ap.add_argument('game')
	ap.add_argument('session')
	ap.add_argument('work')
	ap.add_argument('timeout', nargs='?', type=float, default=600)
	ap.add_argument('--dosbox')
	ap.add_argument('--lenient', action='store_true')
	ap.add_argument('--max-pumps', type=int, default=0)
	ap.add_argument('--keep', action='append', default=[])
	ap.add_argument('--no-stage', action='store_true', help="leave the game folder's own saves (diagnostics)")
	ap.add_argument('--core', default='normal')
	ap.add_argument('--cputype', default='386')
	args = ap.parse_args()

	work = Path(args.work).resolve()
	game_args = header_args(Path(args.session) / 'SESSION.U8R')
	game = prepare(args, work)
	conf = write_conf(args, work, game, game_args)
	env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
	start = time.monotonic()
	proc = subprocess.Popen([find_dosbox(args.dosbox), '-conf', str(conf), '-exit', '-silent', '-nogui', '-nomenu',
	                         '-fastlaunch'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env)
	try:
		proc.wait(timeout=args.timeout)
		timed_out = False
	except subprocess.TimeoutExpired:
		proc.kill()
		proc.wait()
		timed_out = True
	seconds = time.monotonic() - start

	calls = game / 'RPCALLS.OUT'
	code = game / 'RPEXIT.TXT'
	print(f'DOSBox-X {"killed after" if timed_out else "ended after"} {seconds:.0f} s')
	print(calls.read_text(errors='replace').rstrip() if calls.exists() else 'no RPCALLS.OUT')
	print('exit code ' + (code.read_text().strip() if code.exists() else 'unknown (no RPEXIT.TXT)'))
	out = game / 'RPSTDOUT.TXT'
	text = ''.join(c for c in out.read_text(errors='replace') if c.isprintable() or c == '\n').strip() if out.exists() else ''
	if text:
		print('standard output:\n' + text)
	return 1 if timed_out or not calls.exists() else 0


if __name__ == '__main__':
	sys.exit(main())

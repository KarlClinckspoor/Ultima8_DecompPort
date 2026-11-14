#!/usr/bin/env python3
"""Run the replay build (U8RP.EXE) on one port recording and time it (package W3).

    python tools/dos/rpbench.py U8RP.EXE GAME SESSION WORK [--timeout S] [--core normal|dynamic]
                                [--cycles max|N] [--max-pumps N] [--dosbox EXE] [--split MS]

As tools/dos/rprun.py (which prepares the folder: the game copy, the recording's stage over it,
U8RP.EXE and SESSION.U8R), with two additions:

- the copy's U8.INI gets the music card the port uses for this recording (the port's
  getSoundStuff in game/sound/dsfxman.cpp: the MT-32 at 330h for the recording's music=r, else
  the AdLib at 388h; IRQ and DMA -1; the sound card as the file has it, or a Sound Blaster at
  220h, IRQ 5, DMA 1 when the file has none), so the DOS game takes the port's path;
- the DOSBox-X speed settings are options (--cycles N runs `cycles=fixed N` with turbo on and
  its stops off, as tools/dos/run.py; --cycles max as rprun.py), and RPCALLS.OUT, which the
  replay rewrites every ten game seconds and every 2^20 pumps, is sampled every 0.2 s of wall
  time, so the run's pace can be given per million pumps and per game second.

Prints RPCALLS.OUT, the exit code and the pace: over the whole run, and before and after
--split MS of game time (e.g. where the intro ends). Standard library only.
"""
import argparse, os, struct, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import rprun  # noqa: E402


def header(session):
	keys = {}
	with open(session, 'rb') as f:
		f.readline()
		for raw in f:
			line = raw.rstrip(b'\r\n').decode('latin1')
			if line == 'end':
				break
			k, _, v = line.partition('=')
			keys.setdefault(k, v)
	return keys


def port_ini(game, music):
	"""U8.INI as the port's getSoundStuff ends up with it: scard (8 bytes), mcard (8 bytes)."""
	ini = next((p for p in game.iterdir() if p.name.upper() == 'U8.INI'), game / 'U8.INI')
	data = bytearray(ini.read_bytes() if ini.exists() else bytes(16))
	data += bytes(max(0, 16 - len(data)))
	stype, sport, sirq, sdma = struct.unpack_from('<hhhh', data, 0)
	if stype == 0 or sport <= 0:
		struct.pack_into('<hhhh', data, 0, 1, 0x220, 5, 1)
	if music == 'r':
		struct.pack_into('<hhhh', data, 8, 6, 0x330, -1, -1)
	else:
		struct.pack_into('<hhhh', data, 8, 1, 0x388, -1, -1)
	ini.write_bytes(bytes(data))
	# The installer copies the chosen music driver to AILXMI.DLL (the GOG folder has the MT-32's).
	# The game finds the driver type there (AMUSIC.CPP Music::init: "MPU" at 315Dh), so the copy
	# must hold the one the port plays: SOUND\A16MT32.DLL for music=r, else SOUND\A16SBFM.DLL.
	sound = next((p for p in game.iterdir() if p.name.upper() == 'SOUND'), None)
	want = 'A16MT32.DLL' if music == 'r' else 'A16SBFM.DLL'
	src = next((p for p in sound.iterdir() if p.name.upper() == want), None) if sound else None
	if src is None:
		raise SystemExit(f'{game}: no SOUND/{want} for music={music}')
	dll = next((p for p in game.iterdir() if p.name.upper() == 'AILXMI.DLL'), game / 'AILXMI.DLL')
	dll.write_bytes(src.read_bytes())


def write_conf(args, work, game, game_args):
	env = []
	if args.max_pumps:
		env.append(f'set RPMAXPUMPS={args.max_pumps}')
	codes = [f'if errorlevel {n} goto e{n}' for n in range(5, 0, -1)] + ['echo 0>RPEXIT.TXT', 'goto done']
	for n in range(5, 0, -1):
		codes += [f':e{n}', f'echo {n}>RPEXIT.TXT', 'goto done']
	batch = ['@echo off', 'c:'] + env + [' '.join(['U8RP.EXE'] + game_args + ['> RPSTDOUT.TXT'])] + codes + [':done']
	(game / 'RPRUN.BAT').write_bytes(('\r\n'.join(batch) + '\r\n').encode('latin1'))
	fixed = args.cycles != 'max'
	conf = '\n'.join([
		'[sdl]', 'autolock=false', 'waitonerror=false',
		'[dosbox]', 'machine=svga_s3', 'memsize=16', 'quit warning=false',
		'working directory option=noprompt', f'working directory default={work}',
		'[cpu]', f'core={args.core}', 'cputype=386', f'cycles={"fixed " + args.cycles if fixed else "max"}',
		f'turbo={"true" if fixed else "false"}', 'stop turbo on key=false', 'stop turbo after second=0',
		'[dos]', 'ems=true', 'xms=true',
		'[sblaster]', 'sbtype=sbpro1',
		'[autoexec]', f'mount c "{game}"', 'c:', 'call rprun.bat', 'exit']) + '\n'
	path = work / 'dosbox.conf'
	path.write_text(conf)
	return path


def read_calls(path):
	try:
		text = path.read_text(errors='replace')
	except OSError:
		return None
	out = {}
	for line in text.splitlines():
		k, _, v = line.partition(' ')
		out[k] = v
	return out if 'pumps' in out and 'ms' in out else None


def pace(samples, lo, hi):
	"""Wall seconds per million pumps and per game second between game ms lo and hi."""
	pts = [s for s in samples if lo <= s[2] <= hi]
	if len(pts) < 2:
		return None
	(t0, p0, m0), (t1, p1, m1) = pts[0], pts[-1]
	if p1 == p0 or m1 == m0:
		return None
	return (t1 - t0) / ((p1 - p0) / 1e6), (t1 - t0) / ((m1 - m0) / 1000), m0, m1, p1 - p0


def main():
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument('exe')
	ap.add_argument('game')
	ap.add_argument('session')
	ap.add_argument('work')
	ap.add_argument('--timeout', type=float, default=1800)
	ap.add_argument('--core', default='normal')
	ap.add_argument('--cycles', default='max')
	ap.add_argument('--max-pumps', type=int, default=0)
	ap.add_argument('--dosbox')
	ap.add_argument('--split', type=int, default=0, help='game ms that divides the run (e.g. the end of the intro)')
	args = ap.parse_args()
	# rprun.prepare's options.
	args.keep, args.no_stage = [], False

	work = Path(args.work).resolve()
	session = Path(args.session) / 'SESSION.U8R'
	game_args = rprun.header_args(session)
	keys = header(session)
	game = rprun.prepare(args, work)
	port_ini(game, keys.get('music', '-'))
	conf = write_conf(args, work, game, game_args)
	env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy')
	calls = game / 'RPCALLS.OUT'
	samples = []
	start = time.monotonic()
	proc = subprocess.Popen([rprun.find_dosbox(args.dosbox), '-conf', str(conf), '-exit', '-silent', '-nogui',
	                         '-nomenu', '-fastlaunch'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env)
	last = None
	ended = False
	timed_out = False
	while proc.poll() is None:
		time.sleep(0.2)
		now = time.monotonic() - start
		c = read_calls(calls)
		# Every running report, and the first final one (the time the replay stopped, to 0.2 s).
		if c and (c.get('end') == 'running' or not ended):
			key = (int(c['pumps']), int(c['ms']))
			if key != last:
				samples.append((now, key[0], key[1]))
				last = key
			ended = c.get('end') != 'running'
		if now > args.timeout:
			proc.kill()
			proc.wait()
			timed_out = True
	seconds = time.monotonic() - start
	print(f'DOSBox-X {"killed after" if timed_out else "ended after"} {seconds:.1f} s '
	      f'(core={args.core}, cycles={args.cycles}{" turbo" if args.cycles != "max" else ""})')
	print(calls.read_text(errors='replace').rstrip() if calls.exists() else 'no RPCALLS.OUT')
	code = game / 'RPEXIT.TXT'
	print('exit code ' + (code.read_text().strip() if code.exists() else 'unknown (no RPEXIT.TXT)'))
	out = game / 'RPSTDOUT.TXT'
	text = ''.join(ch for ch in out.read_text(errors='replace') if ch.isprintable() or ch == '\n').strip() if out.exists() else ''
	if text:
		print('standard output:\n' + text)
	print(f'{len(samples)} samples of RPCALLS.OUT (the running reports and the final one)')
	spans = [('all', 0, 1 << 62)]
	if args.split:
		spans += [('before split', 0, args.split), ('after split', args.split, 1 << 62)]
	for name, lo, hi in spans:
		p = pace(samples, lo, hi)
		if p:
			print(f'pace {name}: {p[0]:.2f} wall s per million pumps, {p[1]:.2f} wall s per game s '
			      f'(game ms {p[2]}-{p[3]}, {p[4]} pumps)')
		else:
			print(f'pace {name}: too few samples')
	return 1 if timed_out or not calls.exists() else 0


if __name__ == '__main__':
	sys.exit(main())

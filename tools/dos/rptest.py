#!/usr/bin/env python3
"""Build and run the host test of source/U8/REPLAY.C (tools/dos/rptest.cpp).

    python tools/dos/rptest.py [--gxx g++] [--session SESSION.U8R or folder]

Compiles the port's events.c (included by rptest_port.c), excerpts of audio.c and u8port.cpp
(cut out here into rptest_excerpts.c) and REPLAY.C (included by rptest.cpp) with a host
compiler, and runs the test. With --session it also replays that recording through REPLAY.C
and compares the counts with this script's own decoding of the file. Standard library only.
"""
import argparse, os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
PORT = ROOT / 'ultima8-portable'
DEFAULT_GXX = 'C:/msys64/ucrt64/bin/g++.exe'


def excerpt(path, start, end_after):
	"""The lines of path from the one matching start to the end of the function end_after."""
	lines = path.read_text().splitlines()
	first = next(i for i, x in enumerate(lines) if re.search(start, x))
	sig = next(i for i in range(first, len(lines)) if re.search(end_after, lines[i]))
	last = next(i for i in range(sig, len(lines)) if lines[i] == '}')
	return '\n'.join(lines[first:last + 1]) + '\n'


def function(path, signature):
	lines = path.read_text().splitlines()
	first = next(i for i, x in enumerate(lines) if x.startswith(signature))
	last = next(i for i in range(first, len(lines)) if lines[i] == '}')
	return '\n'.join(lines[first:last + 1]) + '\n'


def write_excerpts(out):
	audio = PORT / 'platform/matoya/audio.c'
	port = PORT / 'game/port/u8port.cpp'
	text = ['/* Cut from the port\'s sources by rptest.py; not edited. */',
	        f'/* {audio.relative_to(ROOT)}: the game side of digitised sound */',
	        excerpt(audio, r'^/\* ---- Speech ---- \*/', r'^void plat_pcm_stop\(void\)'),
	        f'/* {port.relative_to(ROOT)}: the keyboard and delay */']
	for sig in ('int16_t u8_getch(void)', 'int16_t u8_kbhit(void)', 'char *u8_gets(char *buffer)',
	            'void u8_delay(uint16_t milliseconds)'):
		text.append(function(port, sig))
	(out / 'rptest_excerpts.c').write_text('\n'.join(text))


def decode(path):
	"""Counts from SESSION.U8R, read independently of REPLAY.C (record.c's format)."""
	d = Path(path).read_bytes()
	at = d.index(b'\nend\n') + 5 if b'\nend\n' in d else d.index(b'\nend\r\n') + 6
	head = d[:at].decode('latin1')
	quantum = int(re.search(r'quantum=(\d+)', head).group(1))

	def number():
		nonlocal at
		v = shift = 0
		while True:
			b = d[at]
			at += 1
			v |= (b & 0x7F) << shift
			if not b & 0x80:
				return v & 0xFFFFFFFF
			shift += 7

	pumps = events = checks = steps = 0
	values = [0] * 6
	while at < len(d):
		op = d[at]
		at += 1
		pumps += number()
		if op in (1, 2):
			pumps += 1
			steps += number()
			if op == 2:
				n = number()
				events += n
				for _ in range(n):
					kind = d[at] & 0x7F
					at += 1
					for _ in range({0: 2, 1: 2, 2: 1, 3: 0}[kind]):
						number()
		elif op == 3:
			tag = number()
			number()
			values[tag] += 1
		elif op == 4:
			number()
			at += 8
			checks += 1
		elif op == 5:
			number()
			pumps += 1      # the pump that meets END
			break
	return dict(pumps=pumps, events=events, v1=values[1], v2=values[2], v3=values[3], v4=values[4],
	            v5=values[5], checks=checks, ms=steps * quantum // 1000, bytes=at)


def main():
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument('--gxx', default=DEFAULT_GXX if Path(DEFAULT_GXX).exists() else 'g++')
	ap.add_argument('--session', help='a SESSION.U8R (or its folder) to replay through REPLAY.C')
	args = ap.parse_args()
	gxx = Path(args.gxx)
	gcc = str(gxx.with_name(gxx.name.replace('g++', 'gcc')))
	env = dict(os.environ, PATH=str(gxx.parent) + os.pathsep + os.environ.get('PATH', ''))

	build = Path(tempfile.mkdtemp(prefix='rptest-'))
	try:
		write_excerpts(build)
		port_inc = ['-I', str(PORT / 'platform'), '-I', str(PORT / 'platform/matoya'),
		            '-I', str(PORT / 'third_party/libmatoya/src'), '-I', str(build)]
		steps = [
			[gcc, '-std=gnu11', '-O2', '-w', '-c', str(HERE / 'rptest_port.c'), '-o', str(build / 'port.o')] + port_inc,
			[str(gxx), '-std=gnu++11', '-O2', '-Wall', '-Wno-unused-function', '-Wno-conditionally-supported',
			 '-iquote', str(ROOT / 'source/U8'), '-c', str(HERE / 'rptest.cpp'), '-o', str(build / 'rptest.o')],
			[str(gxx), str(build / 'rptest.o'), str(build / 'port.o'), '-o', str(build / 'rptest.exe')],
		]
		for cmd in steps:
			r = subprocess.run(cmd, env=env, capture_output=True, text=True)
			if r.returncode != 0 or r.stderr.strip():
				print(' '.join(cmd))
				print(r.stdout + r.stderr)
			if r.returncode != 0:
				return 1
		cmd = [str(build / 'rptest.exe')]
		session = None
		if args.session:
			session = Path(args.session)
			if session.is_dir():
				session = session / 'SESSION.U8R'
			cmd.append(str(session))
		r = subprocess.run(cmd, env=env, capture_output=True, text=True)
		print(r.stdout.rstrip())
		failed = r.returncode != 0
		if session:
			want = decode(session)
			line = next((x for x in r.stdout.splitlines() if x.startswith('RESULT ')), '')
			got = dict(kv.split('=') for kv in line.split()[1:])
			got = {k: int(v) for k, v in got.items()}
			same = got == want
			print(f'decoder: {" ".join(f"{k}={v}" for k, v in want.items())} -> {"same" if same else "DIFFERENT"}')
			failed |= not same
		print('rptest.py: ' + ('FAILED' if failed else 'passed'))
		return 1 if failed else 0
	finally:
		shutil.rmtree(build, ignore_errors=True)


if __name__ == '__main__':
	sys.exit(main())

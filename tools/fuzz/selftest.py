#!/usr/bin/env python3
"""Proves that u8fuzz.py catches differences: runs it on the original with bytes deliberately
changed (--patch) and requires each run to fail with the expected report, and the unpatched
run of the same targets to pass.

    uv run python tools/fuzz/selftest.py [--port-variants] [-v]

--port-variants also builds the host library from altered copies of the port's randint.cpp
(in a scratch folder; the port's tree is not touched) and checks how the harness treats a
port with RandInt fixed, and one with a third, wrong formula. That takes a CMake configure
(about a minute on Windows) per variant.

Exit status 0 when every check behaves as expected.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
U8FUZZ = HERE.parent / 'u8fuzz.py'
PORT_RANDINT = HERE.parent.parent / 'ultima8-portable' / 'game' / 'u8' / 'randint.cpp'

PSEUDO = '''
[[target]]
name = "PseudoRandom"
module = "RANDINT"
entry = "_PseudoRandom"
port = "fz_PseudoRandom"
ret = "i16"
args = [{ name = "n", type = "i16" }]
inputs = [{ name = "seed", type = "u32" }]
globals = [{ name = "seed", at = "RANDINT._DATA+0", size = 4, port = "randint_seed", init = "seed" }]
port_init = { seed = "randint_preimage" }
port_init_if = "randint_port=old"
'''
ACCEPT_FAULTS = PSEUDO + 'faults = "selftest: the patched routine divides by zero for n = 0"\n'

# (what, u8fuzz arguments, expected exit status, texts the output must contain, texts it must not)
CHECKS = [
	('unpatched', ['--only', 'SetRandomSeed,RandInt,PutPixel'], 0, ['u8fuzz: 900 cases, 0 failing'], []),
	('SetRandomSeed: `or ax, 1` made `or ax, 3` (a constant)', ['--only', 'SetRandomSeed', '--patch', '0003:036A=03'],
	 1, ['DIFFERS: SetRandomSeed'], []),
	('RandInt: `adc ax, 0` made `adc ax, 1` (not the known difference)', ['--only', 'RandInt', '--patch', '0003:0337=01'],
	 1, ['DIFFERS: RandInt'], []),
	('PutPixel: `add di, cx` made `add di, dx` (wrong pixel: memory comparison)',
	 ['--only', 'PutPixel', '--patch', '002A:043E=FA'], 1, ['buf:pixels: +'], []),
	('PutPixel: `push [bx]; pop ds` made nops (writes through the Vport selector)',
	 ['--only', 'PutPixel', '--patch', '002A:043F=909090'], 1, ['DOS side:'], []),
	('PseudoRandom: `jcxz` made nops: divide errors case after case, each reported as #DE',
	 ['--only', 'PseudoRandom', '--patch', '0003:038B=9090', '--max-reports', '6'], 1,
	 ['exception 0 (#DE divide error)'], ['#DF', 'stopped before returning']),
	('PseudoRandom, same patch, the target accepts faults: every fault, first or later, accepted',
	 ['--patch', '0003:038B=9090', '--targets', '{accept}'], 0, ['0 failing'], []),
]


# ---- mouse and misc family (tools/fuzz/gen_misc.py): one patch per kind of comparison, and one
# that a known check must refuse (a known difference's check accepts only its exact model).
CHECKS_MISC = [
	('misc, unpatched', ['--only', 'MoveScreenUp,DCMP8,DAC_Output,disableInterrupt'], 0,
	 ['u8fuzz: 1200 cases, 0 failing'], ['DIFFERS']),
	('MoveScreenUp: `and cx, 1` made `and cx, 0` (the odd byte is not moved: pixel comparison)',
	 ['--only', 'MoveScreenUp', '--patch', '0040:06B6=00'], 1, ['DIFFERS: MoveScreenUp', 'buf:pixels: +'], []),
	('DCMP8: checksum constant 0ACEDh made 0ACEEh (every block refused: return value)',
	 ['--only', 'DCMP8', '--patch', '004B:0395=EE'], 1, ['DIFFERS: DCMP8', 'ret: DOS FFFFh'], []),
	('DAC_Output: clipTable + 512 made + 513 (in-range sums off by one: the known check must refuse)',
	 ['--only', 'DAC_Output', '--patch', '0001:1DAC=19'], 1, ['DIFFERS: DAC_Output', 'buf:dma: +'], []),
]


def check_misc(verbose):
	ok = True
	for what, args, want, texts, absent in CHECKS_MISC:
		ok &= check(what, args, want, texts, absent, verbose)
	return ok


def draw_checks():
	"""The draw family's deliberate differences (targets under `# ---- draw family`)."""
	return [
		("SkipDraw: the compressed fill's odd pixel `rep stosb` made `rep movsb` (a frame byte, not the fill colour)",
		 ['--only', 'SkipDraw', '--patch', '0043:05A4=F3A4'], 1, ['DIFFERS: SkipDraw', 'buf:pixels: +'], []),
	]


def run(args):
	cmd = [sys.executable, str(U8FUZZ), '--cases', '300', '--seed', '5'] + args
	r = subprocess.run(cmd, capture_output=True, text=True)
	return r.returncode, r.stdout + r.stderr


def check(what, args, want, texts, absent, verbose):
	code, out = run(args)
	missing = [t for t in texts if t not in out]
	present = [t for t in absent if t in out]
	if 'jcxz' in what and 'accepts' not in what and out.count('exception 0 (#DE divide error)') < 2:
		missing.append('at least two #DE reports')
	good = code == want and not missing and not present
	print(f'{"ok  " if good else "FAIL"} {what}: exit {code} (expected {want})'
	      + (f', output lacks {missing}' if missing else '') + (f', output has {present}' if present else ''))
	if not good or verbose:
		print('\n'.join('     ' + line for line in out.splitlines()[-40:]))
	return good


def build_variant(work, name, old, new):
	"""The host library built with randint.cpp's step replaced (a copy in `work`)."""
	src = work / f'host-{name}'
	shutil.copytree(HERE / 'host', src)
	text = PORT_RANDINT.read_text()
	if old not in text:
		sys.exit(f'selftest: randint.cpp no longer has {old!r}')
	(src / 'randint.cpp').write_text(text.replace(old, new))      # found first: glue includes "randint.cpp"
	cm = (src / 'CMakeLists.txt').read_text().replace(
		'"${CMAKE_CURRENT_SOURCE_DIR}/../../../ultima8-portable"', f'"{(HERE.parent.parent / "ultima8-portable").as_posix()}"')
	(src / 'CMakeLists.txt').write_text(cm)
	sys.path.insert(0, str(HERE.parent))
	from fuzz import porthost
	porthost.HOST_SRC = src
	return porthost.build(work / f'build-{name}').parent


def main():
	verbose = '-v' in sys.argv
	ok = True
	with tempfile.TemporaryDirectory() as tmp:
		tmp = Path(tmp)
		accept = tmp / 'accept.toml'
		accept.write_text(ACCEPT_FAULTS)
		for what, args, want, texts, absent in CHECKS + draw_checks():
			args = [a.replace('{accept}', str(accept)) for a in args]
			ok &= check(what, args, want, texts, absent, verbose)
		ok &= check_misc(verbose)
		if '--port-variants' in sys.argv:
			old = 'seed = seed * 0x10003UL + 1;'
			fixed = ('uint32_t t = seed * 3; uint32_t h = (t >> 16) + (uint16_t)seed; '
			         'seed = ((uint32_t)(uint16_t)(h + (h >> 16)) << 16) | (uint16_t)(t + 1);')
			fixed_dir = build_variant(tmp, 'fixed', old, fixed)
			other_dir = build_variant(tmp, 'other', old, 'seed = seed * 0x10003UL + 3;')
			stale = tmp / 'stale.toml'
			stale.write_text((HERE / 'targets.toml').read_text().replace('known_if = "randint_port=old"\n', ''))
			for what, d, args, want, texts in [
				('port with RandInt fixed: probe says fixed, no known difference, no transform, all pass',
				 fixed_dir, ['--only', 'RandInt,Ultima5Random,PseudoRandom'], 0, ['randint_port = fixed', '0 failing']),
				('port with RandInt fixed, `known` made unconditional: reported stale, fails',
				 fixed_dir, ['--only', 'RandInt', '--targets', str(stale)], 1, ['remove `known`']),
				('port with another RandInt formula: probe says other, nothing accepted, fails',
				 other_dir, ['--only', 'RandInt,Ultima5Random'], 1,
				 ['randint_port = other', 'DIFFERS: RandInt', 'DIFFERS: Ultima5Random']),
			]:
				ok &= check(what, args + ['--build-dir', str(d), '--no-build'], want, texts, [], verbose)
	print('selftest: ' + ('all checks behaved as expected' if ok else 'FAILED'))
	return 0 if ok else 1


if __name__ == '__main__':
	sys.exit(main())

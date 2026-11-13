#!/usr/bin/env python3
"""Proves that u8fuzz.py catches differences: runs it on the original with bytes deliberately
changed (--patch) and requires each run to fail with the expected report, and the unpatched
run of the same targets to pass.

    uv run python tools/fuzz/selftest.py

Exit status 0 when every check behaves as expected.
"""
import subprocess
import sys
from pathlib import Path

U8FUZZ = Path(__file__).resolve().parent.parent / 'u8fuzz.py'

# (what, targets, patch or None, expected exit status, text the output must contain)
CHECKS = [
	('unpatched', 'SetRandomSeed,RandInt,PutPixel', None, 0, 'u8fuzz: 900 cases, 0 failing'),
	('SetRandomSeed: `or ax, 1` made `or ax, 3` (a constant)', 'SetRandomSeed', '0003:036A=03', 1,
	 'DIFFERS: SetRandomSeed'),
	('RandInt: `adc ax, 0` made `adc ax, 1` (not the known difference)', 'RandInt', '0003:0337=01', 1,
	 'DIFFERS: RandInt'),
	('PutPixel: `add di, cx` made `add di, dx` (wrong pixel: memory comparison)', 'PutPixel', '002A:043E=FA', 1,
	 'buf:pixels: +'),
	('PutPixel: `push [bx]; pop ds` made nops (writes through the Vport selector)', 'PutPixel', '002A:043F=909090',
	 1, 'DOS side:'),
]


def main():
	ok = True
	for what, only, patch, want, text in CHECKS:
		cmd = [sys.executable, str(U8FUZZ), '--cases', '300', '--seed', '5', '--only', only]
		if patch:
			cmd += ['--patch', patch]
		r = subprocess.run(cmd, capture_output=True, text=True)
		out = r.stdout + r.stderr
		good = r.returncode == want and text in out
		ok &= good
		print(f'{"ok  " if good else "FAIL"} {what}: exit {r.returncode} (expected {want})'
		      + ('' if text in out else f', output lacks {text!r}'))
		if not good or '-v' in sys.argv:
			print('\n'.join('     ' + line for line in out.splitlines()[-40:]))
	print('selftest: ' + ('all checks behaved as expected' if ok else 'FAILED'))
	return 0 if ok else 1


if __name__ == '__main__':
	sys.exit(main())

#!/usr/bin/env python3
"""Differential fuzzing of U8.EXE's hand-written assembly routines against the port's C++.

    uv run python tools/u8fuzz.py [--quick | --cases N] [--seed S] [--only NAME[,NAME...]]
                                  [--list] [--patch SEG:OFF=HEX ...] [--exe U8.EXE] [-v]

For each target in tools/fuzz/targets.toml, the routine's own bytes from the reference
U8.EXE (key `original` in tools/dos/paths.toml, or --exe) run in Unicorn in 16-bit protected
mode, and the port's code for the same routine runs in a host library built from the port's
sources (tools/fuzz/host), on the same inputs: edge values first, then seeded random. Return
values, declared globals and buffers are compared; on the DOS side the calling convention and
stray writes are checked too. Every differing case is printed with its inputs, both results
and a disassembly of the original around the last instruction it executed. Exit status 1 if
any case differs. See tools/fuzz/README.md.
"""
import argparse
import re
import sys
import time
import tomllib
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent
sys.path.insert(0, str(HERE))

from fuzz import porthost                                  # noqa: E402
from fuzz.harness import load_targets, run_target          # noqa: E402
from fuzz import machine                                    # noqa: E402
from fuzz.mapfile import MapFile                           # noqa: E402
from fuzz.ne import NEImage                                # noqa: E402

QUICK_CASES = 2000
QUICK_SEED = 8


def reference_exe(arg):
	if arg:
		return Path(arg)
	paths = REPO / 'tools' / 'dos' / 'paths.toml'
	if paths.exists():
		with open(paths, 'rb') as f:
			p = tomllib.load(f)
		if p.get('original'):
			return Path(p['original'])
	sys.exit('u8fuzz: no reference U8.EXE: give --exe, or set `original` in tools/dos/paths.toml')


def parse_patch(s):
	m = re.fullmatch(r'([0-9A-Fa-f]{1,4}):([0-9A-Fa-f]{1,4})=([0-9A-Fa-f]{2}(?:[0-9A-Fa-f]{2})*)', s)
	if not m:
		raise argparse.ArgumentTypeError(f'bad --patch {s!r} (SEG:OFF=HEXBYTES, e.g. 0003:036A=03)')
	return int(m[1], 16), int(m[2], 16), bytes.fromhex(m[3])


def main():
	ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
	ap.add_argument('--quick', action='store_true', help=f'{QUICK_CASES} cases per target, seed {QUICK_SEED} (gate G7)')
	ap.add_argument('--cases', type=int, help=f'cases per target (default: the --quick budget)')
	ap.add_argument('--seed', type=int, help='random seed (default: fixed for --quick, else from the clock)')
	ap.add_argument('--only', help='comma-separated target names')
	ap.add_argument('--list', action='store_true', help='list the targets and exit')
	ap.add_argument('--targets', default=str(HERE / 'fuzz' / 'targets.toml'))
	ap.add_argument('--exe', help='reference U8.EXE (default: `original` in tools/dos/paths.toml)')
	ap.add_argument('--map', default=str(REPO / 'out' / 'U8.MAP'))
	ap.add_argument('--patch', type=parse_patch, action='append', default=[],
	                help='change bytes of the loaded original, SEG:OFF=HEX (to prove a difference is caught)')
	ap.add_argument('--build-dir', default=None, help='host library build folder (default: U8FUZZ_BUILD, '
	                'else build-w9/<checkout> beside the checkout)')
	ap.add_argument('--no-build', action='store_true', help='use the host library as built')
	ap.add_argument('--max-reports', type=int, default=3, help='differing cases printed per target')
	ap.add_argument('--strict', action='store_true', help='known differences (targets with `known`) fail too')
	ap.add_argument('-v', '--verbose', action='store_true', help='print every case before running it')
	ap.add_argument('--coverage', action='store_true', help='trace every case and list the routine instructions '
	                'never executed (slower)')
	args = ap.parse_args()
	sys.stdout.reconfigure(line_buffering=True)

	with open(args.targets, 'rb') as f:
		targets = load_targets(tomllib.load(f))
	if args.only:
		want = set(args.only.split(','))
		unknown = want - {t.name for t in targets}
		if unknown:
			sys.exit(f'u8fuzz: no target {", ".join(sorted(unknown))}')
		targets = [t for t in targets if t.name in want]
	if args.list:
		for t in targets:
			print(f'{t.name:<20} {t.module:<10} {t.entry:<24} -> {t.port}')
		return 0

	cases = args.cases if args.cases and not args.quick else QUICK_CASES
	seed = args.seed if args.seed is not None else (QUICK_SEED if args.cases is None else int(time.time()) & 0xFFFFFF)

	exe = reference_exe(args.exe)
	ne = NEImage(exe)
	mapfile = MapFile(args.map)
	machine.selftest()
	build_dir = Path(args.build_dir) if args.build_dir else porthost.default_build_dir()
	lib = build_dir / porthost.LIBNAME if args.no_build else porthost.build(build_dir)
	host = porthost.PortHost(lib)

	print(f'u8fuzz: {len(targets)} targets, {cases} cases each, seed {seed}; original {exe}; host {lib}')
	if args.patch:
		print('u8fuzz: original patched at ' + ', '.join(f'{s:04X}:{o:04X}={b.hex()}' for s, o, b in args.patch))
	total, bad, known = 0, 0, []
	probes_seen = {}
	t0 = time.perf_counter()
	for t in targets:
		n, failures, nknown, secs, info = run_target(t, ne, mapfile, host, cases, seed, args.patch, args.max_reports, args.verbose,
		                                                  coverage=args.coverage)
		total += n
		probes_seen.update(info['probes'])
		calls = n * t.repeat
		status = 'ok' if not failures else f'{failures} DIFFER'
		bad += failures
		if nknown:
			status += f', {nknown} known differences'
			known.append((t.name, nknown))
			bad += nknown if args.strict else 0
		elif info['known_active'] and not failures:
			# A known difference that no longer shows: the entry is stale (the port was fixed?).
			status += '; marked `known` but none seen: remove `known` and `known_check`'
			bad += 1
		print(f'{t.name:<20} {n:>8} cases {calls:>8} calls {secs:7.2f}s  {status}')
		if info.get('coverage'):
			done, ninstr, missed = info['coverage']
			print(f'    coverage: {done} of {ninstr} instructions executed' + (', never executed:' if missed else ''))
			for m in missed[:60]:
				print('      ' + m)
		if info['stats']:
			st = info['stats']
			print('    ' + ', '.join(f'{k}: {st[k]}' for k in st))
	if probes_seen:
		print('u8fuzz: port probes: ' + ', '.join(f'{k} = {v}' for k, v in sorted(probes_seen.items())))
	summary = f'u8fuzz: {total} cases, {bad} failing'
	if known:
		summary += ', known differences in ' + ', '.join(f'{name} ({k})' for name, k in known) 		           + (' (failing: --strict)' if args.strict else ' (not failing; --strict to fail)')
	print(f'{summary}, {time.perf_counter() - t0:.1f}s')
	return 1 if bad else 0


if __name__ == '__main__':
	sys.exit(main())

#!/usr/bin/env python3
"""Build and run the tests of the port's own C++ (port/tests/), with Exhume's protected-mode layer.
They need no game files.

    python3 tools/porttest.py [--cxx CLANG++] [--sanitize]

--sanitize adds the address and undefined behaviour sanitizers (the compiler has to have them).
"""
import argparse, os, subprocess, sys, tempfile
from pathlib import Path
import portmeasure as pm

TESTS = {'memtest': ['u8sel.cpp', 'u8heap.cpp', 'spanker.cpp', 'u8format.cpp'],
         'mousetest': ['mousedrv.cpp']}
ALONE = {'mousetest'}               # without the protected-mode layer
C_TESTS = {'cartotest': ['cartographer.c', 'journeylog.c']}     # the port's own C, with the host's headers alone


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--cxx', default=os.environ.get('CXX', 'clang++'))
    ap.add_argument('--sanitize', action='store_true')
    args = ap.parse_args()
    failed = 0
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        prelude = tmp / 'prelude.h'
        prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
        flags = ['-g', '-O1'] + pm.host_flags(pm.headers_tree(tmp), prelude) + ['-D_GNU_SOURCE']
        if args.sanitize:
            flags += ['-fsanitize=address,undefined', '-fno-sanitize=alignment']
        cc = {'clang++': 'clang', 'g++': 'gcc'}.get(args.cxx, os.environ.get('CC', 'cc'))
        layer = []
        for src in sorted(pm.EXTENDER.glob('*.c')):
            layer.append(str(tmp / f'{src.stem}.o'))
            if subprocess.run([cc, '-c', '-g', '-O1', *pm.extender_flags(), *(f for f in flags if f.startswith(('-fsan', '-fno-san'))),
                               str(src), '-o', layer[-1]]).returncode:
                sys.exit(f'{src.name} does not build')
        for name, parts in TESTS.items():
            exe = tmp / name
            srcs = [str(pm.PORT / 'tests' / f'{name}.cpp')] + [str(pm.PORT / p) for p in parts]
            if subprocess.run([args.cxx] + flags + srcs + ['-x', 'none'] + ([] if name in ALONE else layer) + ['-o', str(exe), '-lpthread']).returncode:
                sys.exit(f'{name} does not build')
            # ASan's fake stack would put locals outside the stack that has _SS's selector
            env = dict(os.environ, ASAN_OPTIONS='detect_stack_use_after_return=0')
            code = subprocess.run([str(exe)], env=env).returncode
            if code < 0:
                print(f'{name} crashed (signal {-code})')
            failed |= code != 0
        for name, parts in C_TESTS.items():
            exe = tmp / name
            srcs = [str(pm.PORT / 'tests' / f'{name}.c')] + [str(pm.PORT / p) for p in parts]
            if subprocess.run([cc, '-g', '-O1', '-Wall', '-D_GNU_SOURCE', '-I', str(pm.PORT), '-I', str(pm.RUNTIME),
                               *(f for f in flags if f.startswith(('-fsan', '-fno-san'))), *srcs, '-o', str(exe)]).returncode:
                sys.exit(f'{name} does not build')
            (tmp / 'home é').mkdir()
            r = subprocess.run([str(exe), str(tmp / 'home é')], stderr=subprocess.PIPE, text=True)
            code = r.returncode
            if code:                    # else only what a player's run says
                print(r.stderr)
            if code < 0:
                print(f'{name} crashed (signal {-code})')
            failed |= code != 0
    sys.exit(failed)


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Build and run the tests of the port's own C++ (port/tests/). They need no game files.

    python3 tools/porttest.py [--cxx CLANG++] [--sanitize]

--sanitize adds the address and undefined behaviour sanitizers (the compiler has to have them).
"""
import argparse, os, subprocess, sys, tempfile
from pathlib import Path
import portmeasure as pm

TESTS = {'memtest': ['u8sel.cpp', 'u8image.cpp', 'u8heap.cpp', 'pharlap.cpp', 'u8format.cpp']}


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
        for name, parts in TESTS.items():
            exe = tmp / name
            srcs = [str(pm.PORT / 'tests' / f'{name}.cpp')] + [str(pm.PORT / p) for p in parts]
            if subprocess.run([args.cxx] + flags + srcs + ['-o', str(exe), '-lpthread']).returncode:
                sys.exit(f'{name} does not build')
            # ASan's fake stack would put locals outside the stack that has _SS's selector
            env = dict(os.environ, ASAN_OPTIONS='detect_stack_use_after_return=0')
            code = subprocess.run([str(exe)], env=env).returncode
            if code < 0:
                print(f'{name} crashed (signal {-code})')
            failed |= code != 0
    sys.exit(failed)


if __name__ == '__main__':
    main()

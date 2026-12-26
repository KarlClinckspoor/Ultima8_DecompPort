#!/usr/bin/env python3
"""The native port's first measurement: compile every C and C++ source of source/ for the host,
compile only, and count what stops it (Exhume's docs/port.md, "Measure").

    python3 tools/portmeasure.py [--cxx CLANG++] [--list CATEGORY] [--file NAME]

Exhume's own tools/portcheck.py compiles C only; Ultima 8's sources are C++ (every flags line has
-P), so this does the same measurement for C++. Each source is compiled as C++98 with GNU
extensions on the host, as the port will compile it: with Exhume's portability layer force-included
(port/u8compat.h, which is compat.h with the names that are also methods renamed for C++), the
port's stand-ins for Phar Lap's and Borland's other headers (port/include), Exhume's portable.h and
its stand-ins for Borland's headers (exhume/runtime), all ahead of the host's. Borland finds a
header in any letter case and through a backslash path relative to the build folder (SRC\\U8); the
host does neither, so the game's headers are laid out under a temporary folder in every case and
under every backslash name the sources use. Nothing in the repository is written.

The summary is the number of sources that compile, and the distinct errors by category. Errors
in a header are counted once, not once per source that includes it.
"""
import argparse, collections, os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / 'source'
RUNTIME = ROOT / 'exhume/runtime/port'
STAND_INS = RUNTIME / 'include'
EXTENDER = ROOT / 'exhume/runtime/pharlap'     # Phar Lap's calls and the port's selectors
COMPAT = ROOT / 'port/u8compat.h'   # compat.h, with the names that are also methods renamed for C++
PORT = ROOT / 'port'            # the project's port C and bindings (portgame.h)
BUILD_DIR = SRC / 'U8'          # Borland's current folder in the DOS build (build.py's SRC\U8)
KEYWORDS = ['far', 'near', 'huge', 'cdecl', 'pascal', 'interrupt', '_export', '_loadds',
            '_saveregs', '_seg', '_far', '_near', '_huge', '_cdecl', '_pascal', '_interrupt']
# Borland's headers that the sources name with a backslash, which no host file name can hold: the
# stand-in each stands for.
DOS_ONLY = 'port: dos-only'
ALIASES = {r'sys\stat.h': 'stat.h'}
CATEGORIES = [
    ('strict warnings', r'\[-Werror'),
    ('registers and inline assembly', r"\b_(AX|BX|CX|DX|AL|AH|BL|BH|CL|CH|DL|DH|ES|DS|SI|DI|BP|SP|FLAGS)\b|\basm\b|__emit__|geninterrupt|expected 'volatile', 'inline'"),
    ('far pointers and segments', r'MK_FP|FP_SEG|FP_OFF|\b_seg\b|segment|selector'),
    ('Phar Lap API', r"\b(Dos[A-Z]\w*|REGS_BINT|PIHANDLER|PRIHANDLER|SEL|ULONG|USHORT|_dos_\w+|PHAR\w*)\b"),
    ('16-bit size_t (operator new and the like)', r"operator new|operator delete|size_t"),
    ('Borland library names', r"\b(random|randomize|itoa|ltoa|strupr|strlwr|stricmp|strnicmp|unlink|find_t|ffblk|findfirst|findnext|farmalloc|farfree|coreleft|farcoreleft|setvect|getvect|inportb|outportb|inp|outp|delay|kbhit|getch)\b"),
    ('C++ rules a 1992 compiler did not apply', r"cannot initialize|assigning to|no matching|cannot convert|incompatible|C-style cast|non-const|reference to|ambiguous|cannot jump from switch|lvalue casts|must return 'int'"),
    ('knock-on errors after an asm statement', r"array subscript is not an integer"),
    ('undeclared names', r"undeclared identifier|unknown type name|no member named|no type named|not a class"),
]


def headers_tree(tmp):
    """Every header under tmp/h in its own case, upper and lower case; backslash names in tmp/b."""
    h, b = tmp / 'h', tmp / 'b'
    dirs = set()
    for p in SRC.rglob('*'):
        if p.suffix.upper() == '.H':
            d = h / p.parent.relative_to(SRC)
            dirs.add(d)
            for name in {p.name, p.name.upper(), p.name.lower()}:
                t = d / name
                t.parent.mkdir(parents=True, exist_ok=True)
                if not t.exists():
                    t.symlink_to(p)
    b.mkdir(parents=True)
    for name, stand_in in ALIASES.items():
        (b / name).symlink_to(STAND_INS / stand_in)
    for p in SRC.rglob('*'):
        if p.suffix.upper() not in ('.C', '.CPP', '.H'):
            continue
        for m in re.findall(r'#include\s*"([^"]+\\[^"]+)"', p.read_text(errors='ignore')):
            if (b / m).exists():
                continue
            for base in (p.parent, BUILD_DIR):
                real = resolve(base, m.split('\\'))
                if real:
                    (b / m).symlink_to(real)
                    break
    return [b] + sorted(dirs)


def resolve(base, parts):
    cur = base
    for part in parts:
        if part == '..':
            cur = cur.parent
            continue
        found = [x for x in cur.iterdir() if x.name.upper() == part.upper()] if cur.is_dir() else []
        if not found:
            return None
        cur = found[0]
    return cur


def host_flags(incs, prelude):
    """How every source, and the port's own C++ that includes game headers, is compiled for the host.
    With no optimisation, and it depends on that: names that only -O0 emits, shifts wider than the value.
    The two -f options promise the code what Borland gave it, integers that wrap and pointers that may
    alias; -O1 needs more than them."""
    return ['-x', 'c++', '-std=gnu++98', '-fsigned-char', '-w', '-fwrapv', '-fno-strict-aliasing', '-D_POSIX_C_SOURCE=200809L',
           '-include', str(COMPAT), '-include', str(prelude),
           '-I', str(PORT), '-I', str(PORT / 'include'), '-I', str(EXTENDER), '-I', str(EXTENDER / 'include'), '-I', str(RUNTIME.parent / 'include'), '-I', str(RUNTIME), '-I', str(STAND_INS), '-I', str(incs[0])] + [
           x for d in incs for x in ('-iquote', str(d))]


def port_cpp():
    """The port's own C++: port/*.cpp, and port/asm's, one for each assembly module it replaces."""
    return sorted(PORT.glob('*.cpp')) + port_asm()


def port_asm():
    return sorted((PORT / 'asm').glob('*.cpp'))


def extender_flags():
    """How Exhume's protected-mode layer (EXTENDER), which is C and has no game headers, is compiled."""
    return ['-std=gnu11', '-D_GNU_SOURCE'] + [x for d in (PORT, EXTENDER, EXTENDER / 'include', RUNTIME) for x in ('-I', str(d))]


# Warnings that are errors here, with every other one off: a value that a 64-bit host loses or makes
# up. A pointer out of a 32-bit integer, a function that ends with no return, a comparison that the
# host's 32-bit int decides always the same way (len == -1), a va_arg of a promoted type.
STRICT = ['int-to-pointer-cast', 'int-to-void-pointer-cast', 'return-type', 'tautological-constant-out-of-range-compare',
          'varargs', 'non-pod-varargs', 'sizeof-pointer-memaccess', 'shift-count-overflow',
          'shift-count-negative', 'unsequenced', 'constant-conversion']


def strict(flags):
    """FLAGS with the STRICT warnings as errors (clang's -w would silence them too)."""
    i = flags.index('-w')
    return flags[:i] + ['-Wno-everything'] + [f'-Werror={w}' for w in STRICT] + flags[i + 1:]


def compile_one(cxx, incs, prelude, f):
    cmd = [cxx, '-fsyntax-only', '-ferror-limit=0', '-fno-color-diagnostics', '-fno-caret-diagnostics'] \
        + strict(host_flags(incs, prelude)) + [str(f)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    errs = []
    for line in r.stderr.splitlines():
        m = re.match(r'(.*?):(\d+):\d+: (?:fatal )?error: (.*)', line)
        if m:
            errs.append((m[1], int(m[2]), m[3]))
    return f, errs


def category(msg):
    for name, rx in CATEGORIES:
        if re.search(rx, msg):
            return name
    return 'other'


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--cxx', default=os.environ.get('CXX', 'clang++'))
    ap.add_argument('--list', metavar='CATEGORY', help='every distinct error of one category')
    ap.add_argument('--file', metavar='NAME', help='every error of one source, by file name')
    args = ap.parse_args()
    if not STAND_INS.is_dir():
        sys.exit('exhume/runtime/port/include is missing: git submodule update --init')
    every = sorted(p for p in SRC.rglob('*') if p.suffix.upper() in ('.C', '.CPP') and 'EUSECODE' not in p.parts)
    # A source whose header comment says `port: dos-only` is replaced by the port's own C, as
    # Exhume's portcheck.py has it ([port] dos_only): it is listed, not compiled.
    dos_only = [p for p in every if DOS_ONLY in p.read_bytes()[:4000].decode('latin-1')]
    files = [p for p in every if p not in dos_only]
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        prelude = tmp / 'prelude.h'
        prelude.write_text(''.join(f'#define {k}\n' for k in KEYWORDS))
        incs = headers_tree(tmp)
        with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
            results = list(ex.map(lambda f: compile_one(args.cxx, incs, prelude, f), files))
    seen, cats, examples, per_file = set(), collections.Counter(), collections.defaultdict(list), {}
    for f, errs in results:
        per_file[f] = errs
        for where, line, msg in errs:
            real = os.path.realpath(where)
            if (real, line, msg) in seen:
                continue
            seen.add((real, line, msg))
            c = category(msg)
            cats[c] += 1
            examples[c].append(f'{os.path.relpath(real, ROOT)}:{line}: {msg}')
    if args.file:
        for f, errs in per_file.items():
            if f.name.upper() == args.file.upper():
                for where, line, msg in errs:
                    print(f'{os.path.relpath(os.path.realpath(where), ROOT)}:{line}: {msg}')
        return
    if args.list:
        for e in examples.get(args.list, []):
            print(e)
        return
    clean = sum(1 for e in per_file.values() if not e)
    if dos_only:
        print(f'{len(dos_only)} sources are dos-only, replaced by the port: '
              + ', '.join(str(p.relative_to(SRC)) for p in dos_only))
    print(f'{len(files)} sources: {clean} compile for the host as they are; {len(seen)} distinct errors')
    for c, n in cats.most_common():
        print(f'{n:6}  {c}')


if __name__ == '__main__':
    main()

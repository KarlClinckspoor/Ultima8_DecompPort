#!/usr/bin/env python3
"""Write port/intrinsics.cpp, the port's port_intrinsic: the C++ functions usecode calls by number
(opcode 0Fh, U8/INTER.C), in U8.EXE's order, from ultima8-portable/tools/data/intrinsics.txt (the
retail USECODE/UNKCOFF.DAT looked up in the rebuilt link map).

    python3 tools/genintrinsics.py [--check]

In DOS the interpreter copied the call's argument bytes from the usecode stack onto the CPU stack
and called the function's far address, so each function read its arguments as Borland passed them:
a member function's far this first, then the parameters in order; int, short, char and enums as 2
bytes, long as 4, pointers and references as a 4-byte far pointer. The result came back in DX:AX.
Each entry here is a small function that reads the arguments in the same way and makes the call,
with arguments of the exact types of the Borland name so that C++ picks the same overload.

A static member function takes no this; which are static is read from the class's header, and
the call is written Class::name(...), which does not compile if the function is not static. A
member function is called as this->Class::name(...): the table held that function's address, so
DOS never made the call through the virtual table.
--check: fail if port/intrinsics.cpp is not what this writes.
"""
import argparse, re, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / 'source'
TABLE = ROOT / 'ultima8-portable/tools/data/intrinsics.txt'
OUT = ROOT / 'port/intrinsics.cpp'

# A Borland parameter type: (how many bytes it took, the expression that reads it at a).
SCALAR = {
    'char': (2, '(char)a[{o}]'),
    'unsigned char': (2, '(unsigned char)a[{o}]'),
    'short': (2, 's16(a + {o})'),
    'int': (2, '(int)s16(a + {o})'),
    'unsigned short': (2, 'u16(a + {o})'),
    'unsigned int': (2, '(unsigned)u16(a + {o})'),
    'long': (4, 's32(a + {o})'),
    'unsigned long': (4, '(uint32)s32(a + {o})'),
}
ENUMS = {'Activity', 'AnimSet', 'ProcessType'}


def arg(t, o):
    """(bytes, expression) of a parameter of Borland type t at offset o."""
    t = t.strip()
    if t in SCALAR:
        n, e = SCALAR[t]
        return n, e.format(o=o)
    if t in ENUMS:
        return 2, f'({t})s16(a + {o})'
    m = re.fullmatch(r'(.+?) far([*&])', t)
    if m:
        base = {'short': 'int16', 'unsigned short': 'uint16'}.get(m[1], m[1])
        p = f'({base} *)farArg(a + {o})'
        return 4, p if m[2] == '*' else f'*{p}'
    sys.exit(f'genintrinsics.py: no reading for the type {t!r}')


def headers():
    """{header path: text} of every .H under source/."""
    return {p: p.read_text(encoding='latin-1') for p in sorted(SRC.rglob('*')) if p.suffix.upper() == '.H'}


def class_body(hs, cls):
    """(header, the class's body) of class cls."""
    for p, t in hs.items():
        m = re.search(r'(?m)^class\s+' + cls + r'\b[^;{]*\{', t)
        if m:
            depth, i = 1, m.end()
            while depth:
                depth += {'{': 1, '}': -1}.get(t[i], 0)
                i += 1
            return p, t[m.end():i]
    sys.exit(f'genintrinsics.py: no header declares class {cls}')


def arity(params):
    params = params.strip()
    return 0 if params in ('', 'void') else params.count(',') + 1


def is_static(body, name, n):
    """Whether the class's declaration of name with n parameters is static; an error if the header
    does not settle it."""
    decls = [(bool(m[1]), arity(m[2])) for m in
             re.finditer(r'(?m)^\s*(static\s+)?[\w\s\*&]*?\b' + re.escape(name) + r'\s*\(([^)]*)\)', body)]
    kinds = {s for s, k in decls if k == n}
    if len(kinds) != 1:
        return None
    return kinds.pop()


def declared_in(hs, name):
    """The header that declares free function name."""
    for p, t in hs.items():
        if re.search(r'(?m)^\w[\w \t\*&]*\b' + re.escape(name) + r'\s*\([^;{]*\)\s*;', t):
            return p
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true')
    a = ap.parse_args()
    hs = headers()
    rows = []
    for line in TABLE.read_text().splitlines():
        if line.startswith('#') or not line.strip():
            continue
        num, seg, off, name = line.split(None, 3)
        rows.append((int(num), seg, off, name))
    assert [r[0] for r in rows] == list(range(len(rows))), 'the table is not numbered 0, 1, 2...'
    includes, entries, funcs = set(), [], []
    for num, seg, off, name in rows:
        if name == '_main':
            entries.append(f'\tnoIntrinsic,\t// {name}')
            continue
        m = re.fullmatch(r'(?:(\w+)::)?(\w+)\((.*)\)', name)
        if not m:
            sys.exit(f'genintrinsics.py: cannot read {name!r}')
        cls, fn, params = m[1], m[2], [p for p in m[3].split(',') if p]
        if cls:
            hdr, body = class_body(hs, cls)
            static = is_static(body, fn, len(params))
            if static is None:
                sys.exit(f'genintrinsics.py: {cls}::{fn} with {len(params)} parameters: the header does not say whether it is static')
        else:
            hdr, static = declared_in(hs, fn), True
            if hdr is None:
                sys.exit(f'genintrinsics.py: no header declares {fn}')
        includes.add(hdr.name)
        at = 0 if static else 4
        args = []
        for p in params:
            n, e = arg(p, at)
            args.append(e)
            at += n
        callee = f'{cls}::{fn}' if cls and static else f'(({cls} *)farArg(a))->{cls}::{fn}' if cls else f'::{fn}'
        funcs.append(f'// {num}: {name}, {seg}:{off}; {at} bytes\n'
                     f'static uint32 i{num}(const char *a)\n{{\n'
                     + ('\t(void)a;\n' if at == 0 else '')
                     + f'\treturn (({callee}({", ".join(args)})), Result()).v;\n}}\n')
        entries.append(f'\ti{num},\t// {name}')
    text = (
        '/* intrinsics.cpp: written by tools/genintrinsics.py from ultima8-portable/tools/data/intrinsics.txt;\n'
        '   do not edit. Replaces, from the DOS build, U8\\INTER.C\'s far call through UPROCESS.C\'s table of\n'
        '   addresses (initCFunctions, unkcoff.dat): usecode\'s intrinsics, by number, each reading its\n'
        '   arguments as Borland passed them from the usecode stack (tools/genintrinsics.py says how). */\n'
        '#include <string.h>\n'
        'extern "C" {\n'
        '#include "port.h"\n'
        '}\n'
        + ''.join(f'#include "{h}"\n' for h in sorted(includes)) +
        '\n'
        'static int16 s16(const char *p) { int16 v; memcpy(&v, p, 2); return v; }\n'
        'static uint16 u16(const char *p) { uint16 v; memcpy(&v, p, 2); return v; }\n'
        'static int32 s32(const char *p) { int32 v; memcpy(&v, p, 4); return v; }\n'
        'static char *farArg(const char *p) { return port_far_ptr(s32(p)); }\n'
        '\n'
        '// The result as DX:AX held it: a void function\'s is 0 (the comma is the built-in one, which\n'
        '// gives the Result), a signed one\'s is sign-extended, a pointer\'s is its far pointer.\n'
        'struct Result { uint32 v; Result() : v(0) {} };\n'
        'static uint32 dxax(long v) { return (uint32)v; }\n'
        'static uint32 dxax(unsigned long v) { return (uint32)v; }\n'
        'static uint32 dxax(int v) { return (uint32)v; }\n'
        'static uint32 dxax(unsigned v) { return v; }\n'
        'static uint32 dxax(const void *p) { return (uint32)port_far_long(p); }\n'
        'template <class T> Result operator,(T v, Result r) { r.v = dxax(v); return r; }\n'
        '\n'
        'static uint32 noIntrinsic(const char *)\n'
        '{\n'
        '\tport_fatal("usecode called main, the last entry of the intrinsics table");\n'
        '\treturn 0;\n'
        '}\n\n'
        + '\n'.join(funcs) +
        '\nstatic uint32 (*const intrinsics[])(const char *) =\n{\n' + '\n'.join(entries) + '\n};\n\n'
        'int32 port_intrinsic(uint16 number, char *args, int16 argBytes)\n'
        '{\n'
        '\t(void)argBytes;\n'
        '\tif (number >= sizeof intrinsics / sizeof intrinsics[0])\n'
        '\t\tport_fatal("usecode called intrinsic %u, which U8.EXE does not have", number);\n'
        '\treturn (int32)intrinsics[number](args);\n'
        '}\n')
    if a.check:
        if not OUT.exists() or OUT.read_text() != text:
            sys.exit('genintrinsics.py: port/intrinsics.cpp is not what tools/genintrinsics.py writes')
        return
    OUT.write_text(text)
    print(f'wrote {OUT.relative_to(ROOT)}: {len(rows)} intrinsics from {len(includes)} headers')


if __name__ == '__main__':
    main()

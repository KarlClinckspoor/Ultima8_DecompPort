#!/usr/bin/env python3
"""Write port/savetable.cpp, how each process class lies in a DOS saved game (port/savefmt.cpp), from
the classes in source/ and the addresses in port/dosaddr.txt.

    python3 tools/gensavefmt.py [--check] [--cxx CLANG++]
    python3 tools/gensavefmt.py --addresses U8.MAP U8.EXE U8RP.MAP U8RP.EXE

KERNEL.DAT holds every process object as DOS had it in memory. The port's classes are packed as
Borland's were and their numbers have Borland's sizes, so an object differs only in its pointers (4
bytes in DOS) and its virtual table pointers (2 bytes, an offset in U8.EXE's data segment). clang's
record layouts give the order of the two kinds in each class, and this writes it down.

A pointer in a save means nothing to the program that loads it. Which are kept as null or not null,
because the class's load looks at that, or as a place in the object itself, is in POINTERS here; the
others are saved as 0 and are 0 after a load. A class with a pointer that POINTERS does not name is an
error: read its load, postLoad and process, and add it.

--addresses writes port/dosaddr.txt: where each virtual table and process name lies in the data segment
of U8.EXE (the four languages' are one file) and of the replay build, from the maps of build.py and
the programs. It holds numbers and the source's own names only. Run it again when a DOS change moves
the replay build's data.
--check: fail if port/savetable.cpp is not what this writes.
"""
import argparse, re, struct, subprocess, sys, tempfile
from pathlib import Path
import portmeasure as pm

ROOT = pm.ROOT
OUT = ROOT / 'port/savetable.cpp'
ADDR = ROOT / 'port/dosaddr.txt'
KEPT, INNER, DROPPED = 'SV_KEPT', 'SV_INNER', 'SV_DROPPED'
# By class that declares the pointer and its name.
POINTERS = {
    ('List', 'data'): KEPT,                     # List::load: allocated or not
    ('UnkProcess', 'killed'): KEPT,             # UnkProcess::load: the same
    ('Data', 'sp'): INNER,                      # UnkProcess::load takes the buffer's address from it
    ('Data', 'top'): INNER,
    ('Routine', 'ip'): DROPPED,                 # UnkProcess::load sets these three
    ('Routine', 'process'): DROPPED,
    ('UnkProcess', 'resultDest'): DROPPED,
    ('FadeProcess', 'palette'): DROPPED,        # FadeProcess::load makes it
    ('SpeakerManager', 'speakers'): DROPPED,    # postLoad makes it
    ('BiosTimer', 'protVector'): DROPPED,       # Kernel::load sets it
    ('U8Dispatcher', 'font'): DROPPED,          # only uninit uses these two, if they are not null
    ('U8Dispatcher', 'drawer'): DROPPED,
    ('AnimPrimitive', 'dest'): DROPPED,         # set only while a constructor tests a move
    ('GravityTracker', 'dest'): DROPPED,
    ('Ball', 'children'): DROPPED,              # savefmt.cpp saves what it points to
    ('StorageData', 'storage'): DROPPED,        # lives within one move
    ('AvatarDeathWatch', 'gump'): DROPPED,      # there is no saving while the Avatar dies
}
# Nothing can be saved while these run (the dispatcher is suspended or not made yet).
NEVER_SAVED = {'FlicPlayer', 'PaganProcess'}
ABSTRACT = {'Process', 'ProcessInterrupt', 'ProcessRealTime'}


def text(p):
    return p.read_text(encoding='latin-1')


def process_classes():
    """{class: header} of Process's descendants."""
    base, header = {}, {}
    for p in sorted(pm.SRC.rglob('*')):
        if p.suffix.upper() == '.H':
            for m in re.finditer(r'(?m)^class (\w+)\s*:\s*([^{;]*)\{', text(p)):
                base[m[1]] = [x.split()[-1] for x in m[2].split(',')]
                header[m[1]] = p
    def descends(c):
        return c == 'Process' or any(descends(b) for b in base.get(c, []))
    return {c: header[c] for c in sorted(base) if descends(c)}


def layouts(cxx, classes):
    """{class: [(host offset, depth, what)]} and {class: host size}, from clang."""
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        incs = pm.headers_tree(tmp)
        prelude = tmp / 'prelude.h'
        prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
        unit = tmp / 'layouts.cpp'
        unit.write_text('#include <phapi.h>\n' + ''.join(f'#include "{h}"\n' for h in sorted(set(classes.values())))
                        + ''.join(f'char size_{c}[sizeof({c})];\n' for c in classes))
        r = subprocess.run([cxx, '-fsyntax-only', '-Xclang', '-fdump-record-layouts'] + pm.host_flags(incs, prelude)
                           + [str(unit)], capture_output=True, text=True)
        if r.returncode:
            sys.exit(r.stderr)
    rows, sizes = {}, {}
    for block in r.stdout.split('*** Dumping AST Record Layout')[1:]:
        found = [(int(m[1]), len(m[2]) // 2, m[3]) for m in re.finditer(r'(?m)^\s*(\d+) \| (\s*)(.*)$', block)]
        name = re.match(r'(?:class|struct|union) (\w+)', found[0][2]) if found else None
        size = re.search(r'sizeof=(\d+)', block)
        if name and size:
            rows[name[1]], sizes[name[1]] = found, int(size[1])
    return rows, sizes


def ops(cls, rows, size, vtables):
    """The class's ops for savefmt.h: [(kind, number)], and its size in DOS."""
    out, path = [], []
    at, dos = 0, 0

    def data(to):
        nonlocal at, dos
        if to > at:
            if out and out[-1][0] == 'SV_BYTES':
                out[-1] = ('SV_BYTES', out[-1][1] + to - at)
            else:
                out.append(('SV_BYTES', to - at))
            dos += to - at
            at = to

    for i, (offset, depth, what) in enumerate(rows):
        path = path[:depth] + [what]
        if re.search(r'\(base\) \(empty\)$', what):
            data(offset if offset else at)
            out.append(('SV_DOS_PAD', 1))       # Borland gives an empty base a byte
            dos += 1
            continue
        if i + 1 < len(rows) and rows[i + 1][1] > depth:
            continue                            # a class: its members follow
        table = re.match(r'\((\w+) vtable pointer\)', what)
        pointer = '*' in what or what.startswith('PIHANDLER ')
        if not table and not pointer:
            continue
        data(offset)
        at += 8
        if table:
            # The object's own table, or that of the member it is in.
            owner = [re.match(r'class (\w+) (\w+)$', x) for x in path[1:-1]]
            owner = [m[1] for m in owner if m]
            name = owner[-1] if owner else cls
            out.append(('SV_VTABLE', vtables.index(name) if owner else 0))
            dos += 2
            continue
        name = what.split()[-1].lstrip('*')
        holder = [re.match(r'(?:class|struct) (\w+)', x)[1] for x in path[:-1]][-1]
        kind = POINTERS.get((holder, name))
        if kind is None:
            if cls not in NEVER_SAVED:
                sys.exit(f'gensavefmt.py: {cls} has a pointer, {holder}::{name}, that POINTERS does not name')
            kind = DROPPED
        # In StdIntHandler only intList is loaded; f_39 is never used.
        if any(x.endswith(' f_39') for x in path):
            kind = DROPPED
        out.append((kind, 0))
        dos += 4
    data(size)
    return out, dos


def read_addresses():
    tables, names = {}, []
    for line in ADDR.read_text().splitlines():
        m = re.match(r'(table|name) (.+) ([0-9A-F]{4}) ([0-9A-F]{4})$', line)
        if m and m[1] == 'table':
            tables[m[2]] = (int(m[3], 16), int(m[4], 16))
        elif m:
            names.append((m[2], int(m[3], 16), int(m[4], 16)))
    return tables, names


FINDERS = ['AreaItemFinder', 'RecursiveAreaItemFinder', 'ContainerItemFinder', 'RecursiveContainerItemFinder',
           'SurfaceItemFinder']          # the search kinds 2 to 6 (U8/INTER.C)
MEMBERS = ['', 'List', 'NotifyList', 'IntList', 'AreaItemFinder']


def write(cxx):
    classes = process_classes()
    rows, sizes = layouts(cxx, classes)
    tables, names = read_addresses()
    s = ['// Written by tools/gensavefmt.py: how each process class lies in a DOS saved game (savefmt.h).',
         '#include <phapi.h>', '#include <new>', '#include <typeinfo>']
    s += [f'#include "{h.name.upper()}"' for h in sorted(set(classes.values()), key=lambda h: h.name.upper())]
    s += ['#include "savefmt.h"', '',
          '// A copy has the virtual tables of its class, which is all that this is for.',
          'template <class T> static void copyOf(void *to, const void *from) { ::new (to) T(*(const T *)from); }', '']
    entries = []
    for c in classes:
        if c not in tables or c in ABSTRACT:
            continue                            # no table in DOS: it is never made (FailWait)
        o, dos = ops(c, rows[c], sizes[c], MEMBERS)
        pointers = sum(k in ('SV_VTABLE', KEPT, INNER, DROPPED) for k, n in o)
        plain = sizes[c] - 8 * pointers
        s.append(f'typedef char hostSize{c}[sizeof({c}) == {plain} + {pointers} * sizeof(void *) ? 1 : -1];')
        s.append(f'static const SaveOp ops{c}[] = {{' + ', '.join(f'{{{k}, {n}}}' for k, n in o) + ', {SV_END, 0}};')
        a, b = tables[c]
        entries.append(f'\t{{"{c}", &typeid({c}), {{0x{a:04X}, 0x{b:04X}}}, sizeof({c}), {dos}, ops{c}, copyOf<{c}>}},')
    s += ['', 'const SaveClass saveClasses[] = {'] + entries + ['\t{0}', '};', '']
    s += ['// Members with a virtual table of their own, by SV_VTABLE\'s number; 0 is the object itself.',
          'const uint16 saveMembers[][SAVE_BUILDS] = {'
          + ', '.join('{0, 0}' if not m else '{0x%04X, 0x%04X}' % tables[m] for m in MEMBERS) + '};', '',
          '// The searches of usecode, kinds 2 to 6 (U8/INTER.C).',
          'const uint16 saveFinders[][SAVE_BUILDS] = {'
          + ', '.join('{0x%04X, 0x%04X}' % tables[f] for f in FINDERS) + '};', '',
          'const SaveName saveNames[] = {']
    s += [f'\t{{"{n}", {{0x{a:04X}, 0x{b:04X}}}}},' for n, a, b in names] + ['\t{0}', '};', '']
    return '\n'.join(s)


def data_segment(exe):
    """The data segment of a DOS build: segment 94h of the program after its stub."""
    d = Path(exe).read_bytes()
    for m in re.finditer(b'NE', d):
        o = m.start()
        if o + 0x40 > len(d):
            break
        count, = struct.unpack_from('<H', d, o + 0x1C)
        table, = struct.unpack_from('<H', d, o + 0x22)
        shift, = struct.unpack_from('<H', d, o + 0x32)
        auto, = struct.unpack_from('<H', d, o + 0x0E)
        if auto == 0x94 and count >= auto and shift < 12:
            sector, size = struct.unpack_from('<2H', d, o + table + 8 * (auto - 1))
            return d[sector << shift:(sector << shift) + size]
    sys.exit(f'gensavefmt.py: no data segment in {exe}')


def addresses(exe_map, exe, rp_map, rp):
    def tables(m):
        return {x[2]: int(x[1], 16) for x in re.finditer(r'(?m)^ 0094:([0-9A-F]{4}) +(\w+)::\s*$', text(Path(m)))}
    a, b = tables(exe_map), tables(rp_map)
    source = ''.join(text(p) for p in sorted(pm.SRC.rglob('*')) if p.suffix.upper() in ('.C', '.CPP', '.H'))
    names = sorted(set(re.findall(r'(?:setIdString|nameProcess)\([^;"]*"([^"]*)"\)', source)))
    segments = data_segment(exe), data_segment(rp)
    s = ["# Where the DOS programs keep what a saved game points to: offsets in the data segment of U8.EXE and",
         "# of the replay build (U8RP.EXE). Written by tools/gensavefmt.py --addresses."]
    for c in list(process_classes()) + MEMBERS[1:] + FINDERS:
        if c in a:
            s.append(f'table {c} {a[c]:04X} {b[c]:04X}')
    for n in names:
        # A name can also be the end of a longer one (Timer); the first copy is WAIT.C's, as in DOS.
        at = [seg.find(n.encode() + b'\0') for seg in segments]
        if min(at) < 0:
            sys.exit(f'gensavefmt.py: the name {n!r} is not in the data segment')
        s.append(f'name {n} {at[0]:04X} {at[1]:04X}')
    ADDR.write_text('\n'.join(s) + '\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--check', action='store_true')
    ap.add_argument('--cxx', default='clang++')
    ap.add_argument('--addresses', nargs=4, metavar=('MAP', 'EXE', 'RPMAP', 'RPEXE'))
    args = ap.parse_args()
    if args.addresses:
        return addresses(*args.addresses)
    new = write(args.cxx)
    if not args.check:
        OUT.write_text(new)
    elif OUT.read_text() != new:
        sys.exit('port/savetable.cpp is not what tools/gensavefmt.py writes')


if __name__ == '__main__':
    main()

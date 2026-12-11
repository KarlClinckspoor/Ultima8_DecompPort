#!/usr/bin/env python3
"""Function crosswalk: every routine in U8.EXE, its source file, its port file, its test.

Reads TLINK's map of the rebuild (out/U8.MAP: "Detailed map of segments" for which object
module each stretch of code came from, "Publics by Value" for the routines in it), finds
each module's file under source/ and the port file(s) converted from it under
ultima8-portable/game/ (by the "// name:" or "Ported from" line at the top, or a file of
the same name), and marks the modules that ultima8-portable/tests/asm_diff.py runs
against the original's bytes.

Writes docs/CROSSWALK.md (one row a module) and docs/crosswalk.csv (one row a routine).
Run it again after adding a test or a port file; --check exits 1 when the files written
would differ from the ones in the tree.

  python3 tools/crosswalk.py [--check]

This is Exhume's crosswalk (docs/port.md) for a game whose rebuild comes with a linker
map: the map gives every address and name, so no matching of code bytes is needed.
"""
import argparse
import csv
import io
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MAP = os.path.join(ROOT, 'out', 'U8.MAP')
SOURCES = [os.path.join(ROOT, 'source'), os.path.join(ROOT, 'lib')]
GAME = os.path.join(ROOT, 'ultima8-portable', 'game')
ASM_DIFF = os.path.join(ROOT, 'ultima8-portable', 'tests', 'asm_diff.py')
OUT_MD = os.path.join(ROOT, 'docs', 'CROSSWALK.md')
OUT_CSV = os.path.join(ROOT, 'docs', 'crosswalk.csv')

SOURCE_EXT = ('.C', '.CPP', '.ASM')


def module_key(mod):
    """TLINK's module name as a file stem: "d:\\stub\\deskip.c" is DESKIP."""
    return os.path.splitext(re.split(r'[\\/]', mod)[-1])[0].upper()


def read_map(path):
    """Code stretches (seg, start, end, module) and publics (seg, off, name)."""
    text = open(path, encoding='latin-1').read()
    detail = text.split('Detailed map of segments', 1)[1].split('Address', 1)[0]
    stretches = []
    for m in re.finditer(r'^\s*([0-9A-F]{4}):([0-9A-F]{4}) ([0-9A-F]{4}) C=CODE\s+S=(\S+)\s+G=\S+\s+M=(\S+)',
                         detail, re.M):
        seg, start, length = (int(m.group(i), 16) for i in (1, 2, 3))
        stretches.append((seg, start, start + length, m.group(5), m.group(4)))
    pubs = text.split('Publics by Value', 1)[1]
    publics = []
    for m in re.finditer(r'^\s*([0-9A-F]{4}):([0-9A-F]{4})\s+(?:idle\s+|Abs\s+)?(.+?)\s*$', pubs, re.M):
        publics.append((int(m.group(1), 16), int(m.group(2), 16), m.group(3)))
    return stretches, publics


def source_files():
    """Module name (upper case, no extension) -> path under source/ or lib/, for C, C++ and ASM."""
    found = {}
    for top in SOURCES:
        for d, _, files in os.walk(top):
            for f in files:
                stem, ext = os.path.splitext(f)
                if ext.upper() in SOURCE_EXT:
                    found.setdefault(stem.upper(), os.path.relpath(os.path.join(d, f), ROOT))
    return found


def port_files():
    """Module name -> port files converted from it."""
    found = {}
    for d, _, files in os.walk(GAME):
        for f in sorted(files):
            if not f.endswith(('.c', '.cpp')):
                continue
            path = os.path.join(d, f)
            head = ''.join(open(path, encoding='utf-8', errors='replace').readlines()[:12])
            # "// name: SKIPDRAW\FWRITSKP.C": the file name, its directory dropped.
            names = re.findall(r'^// name: (\S+)', head, re.M)
            names += re.findall(r'^// Ported from (\S+?\.[A-Za-z]+)', head, re.M)
            names = [os.path.splitext(re.split(r'[\\/]', n)[-1])[0] for n in names]
            if not names:
                names = [os.path.splitext(f)[0]]
            for n in dict.fromkeys(x.upper() for x in names):
                found.setdefault(n, []).append(os.path.relpath(path, ROOT))
    return found


def tested_files():
    """Port files that asm_diff.py builds into its shim: the ones it compares."""
    if not os.path.exists(ASM_DIFF):
        return set()
    text = open(ASM_DIFF, encoding='utf-8').read()
    block = re.search(r'SHIM_SOURCES = \[(.*?)\]', text, re.S).group(1)
    return {os.path.join('ultima8-portable', p) for p in re.findall(r"'(game/[^']+)'", block)}


def build():
    stretches, publics = read_map(MAP)
    src, port, tested = source_files(), port_files(), tested_files()

    def module_at(seg, off):
        for s, a, b, mod, segname in stretches:
            if s == seg and a <= off < b:
                return mod, segname
        return None, None

    rows = []
    for seg, off, name in sorted(publics):
        mod, segname = module_at(seg, off)
        if mod is None:
            continue                       # data, imports, absolutes
        key = module_key(mod)
        files = port.get(key, [])
        rows.append({
            'address': f'{seg:04X}:{off:04X}',
            'routine': name,
            'module': mod,
            'source': src.get(key, ''),
            'port': ' '.join(files),
            'asm_diff': 'yes' if files and any(f in tested for f in files) else '',
        })

    # One line a module, in link order.
    modules = {}
    for seg, a, b, mod, segname in stretches:
        if b == a:
            continue
        key = module_key(mod)
        m = modules.setdefault(mod, {'module': mod, 'first': f'{seg:04X}:{a:04X}', 'bytes': 0,
                                     'routines': 0, 'source': src.get(key, ''),
                                     'port': port.get(key, [])})
        m['bytes'] += b - a
    for r in rows:
        modules[r['module']]['routines'] += 1
    return rows, list(modules.values()), tested


def kind(m):
    s = m['source']
    if not s:
        return 'library'
    return 'asm' if s.upper().endswith('.ASM') else 'C'


def render(rows, modules, tested):
    out = io.StringIO()
    w = csv.DictWriter(out, fieldnames=['address', 'routine', 'module', 'source', 'port', 'asm_diff'],
                       lineterminator='\n')
    w.writeheader()
    w.writerows(rows)
    csv_text = out.getvalue()

    game = [m for m in modules if m['source']]
    lib = [m for m in modules if not m['source']]
    asm = [m for m in game if kind(m) == 'asm']
    ported = [m for m in game if m['port']]
    asm_tested = [m for m in asm if any(f in tested for f in m['port'])]
    lines = [
        '# Crosswalk: U8.EXE to source to port',
        '',
        'Generated by `tools/crosswalk.py` from `out/U8.MAP`; do not edit by hand. '
        '`docs/crosswalk.csv` has one row for each routine, with its address in the rebuild.',
        '',
        f'- {len(game)} game modules linked into U8.EXE ({len(asm)} assembly, '
        f'{len(game) - len(asm)} C or C++), {len(rows)} public routines in all.',
        f'- {len(ported)} of the game modules have a port file; '
        f'{len(game) - len(ported)} have none (listed with an empty port column).',
        f'- {len(asm_tested)} of the {len(asm)} assembly modules are compared with the '
        "original's bytes by `ultima8-portable/tests/asm_diff.py`.",
        f'- {len(lib)} modules come from Borland\'s runtime and the other libraries the link '
        'uses; they have no file under `source/` and are listed last.',
        '',
        '| Module | Kind | Source | Port | Routines | Bytes | Unicorn test |',
        '|---|---|---|---|---|---|---|',
    ]
    for m in game + lib:
        ports = '<br>'.join(f'`{p.replace("ultima8-portable/", "")}`' for p in m['port'])
        test = 'yes' if any(f in tested for f in m['port']) else ''
        src = f'`{m["source"]}`' if m['source'] else ''
        lines.append(f'| `{m["module"]}` | {kind(m)} | {src} | {ports} | {m["routines"]} | '
                     f'{m["bytes"]} | {test} |')
    return '\n'.join(lines) + '\n', csv_text


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--check', action='store_true', help='exit 1 if the files are out of date')
    a = ap.parse_args()
    md, csv_text = render(*build())
    if a.check:
        stale = [p for p, t in ((OUT_MD, md), (OUT_CSV, csv_text))
                 if not os.path.exists(p) or open(p, encoding='utf-8').read() != t]
        for p in stale:
            print('out of date:', os.path.relpath(p, ROOT))
        sys.exit(1 if stale else 0)
    for p, t in ((OUT_MD, md), (OUT_CSV, csv_text)):
        with open(p, 'w', encoding='utf-8') as f:
            f.write(t)
        print('wrote', os.path.relpath(p, ROOT))


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Write the game's integer types with the width they have in DOS (docs/PORT-EXHUME.md, "Widths").

    python3 tools/widths.py            rewrite source/ in place
    python3 tools/widths.py --check    list what would change, write nothing; exit 1 if anything would

int, unsigned, long and unsigned long become int16, uint16, int32 and uint32 (Exhume's portable.h): under
Borland typedefs of the same types, so the gate proves that no byte moves, and on the host the same widths, so
that a value stored anywhere, a local or an argument included, wraps where DOS's did. short and char have one
width everywhere and stay. Exhume's own tools/widths.py does this for C and leaves locals alone; here they are
changed too, since nothing audits the promotions of C++.

Left alone: comments, strings, inline assembly, and the replay bindings (RP*.*, HOOKGAME.H, PORTCPP.H), whose
types are Exhume's. A line with "host int" in a comment keeps its types.
"""
import argparse, re, sys
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent / 'source'
NOT = {'RPDUMP.C', 'RPFILM.C', 'RPGAME.H', 'HOOKGAME.H', 'PORTCPP.H'}
TOKEN = re.compile(r'''(?P<skip>/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'
    |\basm\s*\{[^}]*\}|\basm\b[^\n;}]*|^[ \t]*\#[ \t]*(?:include|pragma|if|ifdef|ifndef|elif|error)\b[^\n]*)
    |(?P<type>\b(?:unsigned|signed|long|int|short)\b(?:[ \t]+(?:unsigned|signed|long|int|short|char|double)\b)*)''', re.S | re.M | re.X)


def name_of(words):
    if {'char', 'double', 'short'} & set(words):
        return None
    return ('u' if 'unsigned' in words else '') + ('int32' if 'long' in words else 'int16')


def rewrite(text):
    n = 0

    def one(m):
        nonlocal n
        if m['skip']:
            return m[0]
        new = name_of(m['type'].split())
        end = text.find('\n', m.end())
        if not new or 'host int' in text[text.rfind('\n', 0, m.start()) + 1:end if end >= 0 else None]:
            return m[0]
        n += 1
        return new
    return TOKEN.sub(one, text), n


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args()
    total = 0
    for p in sorted(SRC.rglob('*')):
        if p.suffix.upper() not in ('.C', '.CPP', '.H') or 'EUSECODE' in p.parts or p.name.upper() in NOT:
            continue
        old = p.read_bytes().decode('latin-1')
        new, n = rewrite(old)
        total += n
        if n and args.check:
            print(f'{p.relative_to(SRC.parent)}: {n}')
        elif n:
            p.write_bytes(new.encode('latin-1'))
    print(f'{total} types ' + ('to rewrite' if args.check else 'rewritten'))
    sys.exit(bool(args.check and total))


if __name__ == '__main__':
    main()

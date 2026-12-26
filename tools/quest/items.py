#!/usr/bin/env python3
"""List where things of a shape lie, in the starting world or in a saved game, with what holds them.

    python3 tools/quest/items.py --data GAME [--save SAVEFILE] [-m MAP] [-q QUALITY] [-n NPC] [--near X Y R] [SHAPE...]

F is a fixed thing, N one that is not. A quality below 256 matches the low byte, so `-q 72 82` finds the keys for lock 72. The
map on which a game was saved is not in its file.
"""
import argparse
import struct


def flex(d):
    count = struct.unpack_from('<I', d, 0x54)[0]
    return [d[o:o + s] for o, s in (struct.unpack_from('<II', d, 0x80 + 8 * i) for i in range(count))]


def load(data, save=None):
    """the maps' fixed and loose things"""
    with open(data + '/STATIC/FIXED.DAT', 'rb') as f:
        fixed = flex(f.read())
    with open(save or data + '/SAVEGAME/U8SAVE.000', 'rb') as f:
        s = f.read()
    return fixed, flex(s[s.find(b'\x1a' * 16, s.find(b'NONFIXED.DAT')):])


def items(record, kind):
    stack = []
    for k in range(len(record) // 16):
        x, y, z, s, f, fl, q, n, mp, _ = struct.unpack_from('<HHBHBHHBBH', record, 16 * k)
        t = dict(x=x, y=y, z=z, s=s, f=f, fl=fl, q=q, n=n, mp=mp, kind=kind, inside=None)
        if fl & 8:  # in a container: x is how deep
            stack = stack[:x]
            t['inside'] = stack[-1] if stack else None
            stack.append(t)
        else:
            stack = [t]
        yield t


def outer(t):
    while t['inside']:
        t = t['inside']
    return t


def show(m, t):
    held, c = '', t
    while c['inside']:
        c = c['inside']
        held += f" in {c['s']}:{c['f']}"
    return (f"map {m} {t['kind']} {t['s']}:{t['f']} at {c['x']},{c['y']},{c['z']} q {t['q']} ({t['q'] >> 8}/{t['q'] & 255}) "
            f"npc {t['n']} map {t['mp']} flags {t['fl']:x}{held}")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--data', required=True, help="the game's language folder")
    p.add_argument('--save')
    p.add_argument('-m', type=int)
    p.add_argument('-q', type=int)
    p.add_argument('-n', type=int)
    p.add_argument('--near', type=int, nargs=3, metavar=('X', 'Y', 'R'))
    p.add_argument('shapes', nargs='*', type=int)
    a = p.parse_args()
    count = 0
    for kind, maps in zip('FN', load(a.data, a.save)):
        for m, record in enumerate(maps):
            if a.m is not None and m != a.m:
                continue
            for t in items(record, kind):
                o = outer(t)
                if ((not a.shapes or t['s'] in a.shapes)
                        and (a.q is None or a.q == (t['q'] & 255 if a.q < 256 else t['q']))
                        and (a.n is None or t['n'] == a.n)
                        and (not a.near or max(abs(o['x'] - a.near[0]), abs(o['y'] - a.near[1])) <= a.near[2])):
                    count += 1
                    print(show(m, t))
    print(count, 'found')


if __name__ == '__main__':
    main()

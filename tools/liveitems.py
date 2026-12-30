#!/usr/bin/env python3
"""Check what an editor may do to the running game's items (docs/LIVE-VIEW.md, "Changing items"): in a new game an item is
made, moved, put in a container, taken out and removed, a container is removed with what it holds, what cannot be is refused,
and the changes are there after a save and a load.

    python3 tools/liveitems.py --data GAME [--port build/u8port]

Needs the game's files. About 40 seconds: the introduction takes most of it.
"""
import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / 'quest'))
import play

BARREL, KEY, COINS = 115, 82, 143          # a container, a small thing, and one there can be many of
HELD, OWNED, FLIPPED = 8, 4, 0x20
bad = []


def check(ok, what):
    print('ok  ' if ok else 'FAIL', what, flush=True)
    if not ok:
        bad.append(what)


def tell(g, n, line):
    """the slot, or the reason it was refused"""
    a = g.ask(f'item {n} {line}')
    if a is None or not a.startswith(f'item {n} '):
        return f'no answer: {a}'
    word, rest = a.split(' ', 3)[2:]
    return int(rest) if word == 'done' else rest


def sound(s):
    """every item is in one list, once: the regions', a container's or the free ones"""
    seen = set()
    for r in range(256, play.N):
        if s.z[r] >= 0xfb or not s.st[r] & HELD:
            continue
        holder, inside = s.x[r], []
        c = s.q[holder]
        while c and len(inside) < play.N:
            inside.append(c)
            c = s.nx[c]
        if r not in inside:
            return f'{s.desc(r)} is not in what holds it, {s.desc(holder)}'
        seen.add(r)
    return ''


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--data', required=True)
    ap.add_argument('--port')
    a = ap.parse_args()
    g = play.Game('liveitems', a.data, port=a.port)
    check('refused' in (g.ask('item 1 move 300 1 1 1 1') or ''), 'refused in the introduction')
    g.new()
    play.chat(g)
    g.calm()
    m, x, y, z = g.where()[:4]

    barrel = tell(g, 2, f'make {BARREL} 0 0 0 0 0 {x + 96} {y} {z}')
    check(isinstance(barrel, int), f'a barrel made: {barrel}')
    key = tell(g, 3, f'make {KEY} 0 {OWNED | FLIPPED | HELD} 77 0 0 {x + 64} {y + 64} {z}')
    s = g.state()
    check(isinstance(key, int) and s.t[key] == KEY and s.q[key] == 77 and (s.x[key], s.y[key]) == (x + 64, y + 64)
          and s.st[key] & (OWNED | FLIPPED | HELD) == OWNED | FLIPPED, f'a key made: {s.desc(key)}')
    check(tell(g, 4, f'move {key} {KEY} {x + 32} {y + 96} {z + 8}') == key, 'moved')
    s = g.state()
    check((s.x[key], s.y[key], s.z[key]) == (x + 32, y + 96, z + 8), f'it is there: {s.desc(key)}')
    check(tell(g, 5, f'into {key} {KEY} {barrel} {BARREL}') == key, 'put in the barrel')
    s = g.state()
    check(s.st[key] & HELD and s.x[key] == barrel and s.q[barrel] == key, f'it is in it: {s.desc(key)}')
    coins = tell(g, 6, f'makein {COINS} 0 0 25 0 0 {barrel} {BARREL}')
    s = g.state()
    check(isinstance(coins, int) and s.x[coins] == barrel and s.q[coins] == 25, f'25 coins made in it: {coins}')
    check(tell(g, 7, f'move {key} {KEY} {x + 64} {y + 64} {z}') == key and not g.state().st[key] & HELD, 'taken out again')

    for n, (line, why) in enumerate((
            (f'move {key} {BARREL} {x} {y} {z}', 'no longer there'), (f'move 1 1 {x} {y} {z}', 'characters'),
            (f'move {key} {KEY} {x} {y} 251', 'no such place'), (f'into {barrel} {BARREL} {barrel} {BARREL}', 'does not fit'),
            (f'into {key} {KEY} {coins} {COINS}', 'nothing can be put'), (f'make 4000 0 0 0 0 0 {x} {y} {z}', 'no such shape'),
            ('make 1', 'well formed'), ('dance', 'well formed'), (f'remove {play.N - 1} 1', 'no longer there')), 10):
        got = tell(g, n, line)
        check(why in str(got), f'refused: {line}: {got}')

    second = tell(g, 30, f'make {BARREL} 0 0 0 0 0 {x + 96} {y + 96} {z}')
    inside = tell(g, 31, f'makein {KEY} 0 0 5 0 0 {second} {BARREL}')
    check(tell(g, 32, f'remove {second} {BARREL}') == second, 'a barrel removed')
    s = g.state()
    check(s.z[second] == 0xfe and s.z[inside] == 0xfe, 'with what was in it')
    check(not sound(s), f'the lists are sound {sound(s)}')

    g.save(1)
    tell(g, 33, f'remove {barrel} {BARREL}')
    check(g.state().z[coins] == 0xfe, 'the first one removed too, after a save')
    g.load(1)
    time.sleep(1)
    s = g.state()
    keys = [r for r in s.items(KEY, at=(x + 64, y + 64), within=0) if s.q[r] == 77]
    held = [r for b in s.items(BARREL, at=(x + 96, y), within=0) for r in s.items(COINS, inside=b) if s.q[r] == 25]
    check(len(keys) == 1 and len(held) == 1, f'the save has the key where it was put, and the barrel with its coins: {keys} {held}')
    check(not sound(s), f'the lists are sound after the load {sound(s)}')
    g.shot('liveitems')
    check(g.p.poll() is None, 'the game goes on')
    g.p.kill()
    print(f'{len(bad)} failed' if bad else 'all is well')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()

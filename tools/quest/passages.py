#!/usr/bin/env python3
"""The game's own passages between maps, each tried in the port: tools/quest/passages.txt, for the quest's recording
(tools/quest/record.py), which goes from map to map through them.

    python3 tools/quest/passages.py --data GAME [--port build/u8port] [--maps 3,6,...] [--part K/N] [--out FILE]

It starts a new game, reads the teleport eggs (shape 508) of each map, puts the Avatar a few steps from each that leads to
another map, and walks him over it. A passage that took him there is a line: MAP X Y Z  EGGX EGGY  TOMAP. Those that a script
or a locked door bars in a new game are not found. --part does every Nth map, to run several side by side.
"""
import argparse
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import play
import replay

TELEPORTER = 508
WAYS = ((0, 1), (1, 0), (0, -1), (-1, 0), (1, 1), (-1, 1), (1, -1), (-1, -1))
STEPS = (110, 30)   # how far outside the egg's reach he starts, at the first try and at the second


def flex(b, at=0):
    """the parts of a flex file that starts at AT"""
    w = lambda o: struct.unpack_from('<I', b, at + o)[0]
    return [b[at + w(0x80 + 8 * i):][:w(0x84 + 8 * i)] for i in range(w(0x54))]


def eggs(data):
    """by map: (x, y, z, reach in x and in y, map it leads to) of each egg that sends to another map in a new game"""
    data = Path(data)
    b = (data / 'SAVEGAME/U8SAVE.000').read_bytes()
    out = {}
    for maps in (flex((data / 'STATIC/FIXED.DAT').read_bytes()), flex(b, b.index(b'\x1a' * 16, b.index(b'NONFIXED.DAT')))):
        for m, part in enumerate(maps):
            for x, y, z, t, f, st, q, npc, to, _ in struct.iter_unpack('<HHBHBHHBBH', part[:len(part) // 16 * 16]):
                if t == TELEPORTER and not f and not st & 8 and to and to != m:
                    out.setdefault(m, set()).add((x, y, z, (npc >> 4) * 32, (npc & 15) * 32, to))
    return {m: sorted(e) for m, e in out.items()}


def alive(g):
    w = g.where()
    if w is None or w[9]:
        exec(replay.AGAIN, dict(vars(play), g=g))
        return False
    return True


def cross(g, m, x, y, z, ex, ey, to, secs=4):
    """from X, Y on map M over the egg: whether he is on map TO then"""
    end = time.time() + secs
    while time.time() < end:
        w = g.where()
        if w[0] != m:
            break
        g.walkto(ex, ey, tol=8, secs=.4)
    g.mouse(160, 60, 0)
    return g.where()[0] == to


def tried(g, m, egg):
    x, y, z, rx, ry, to = egg
    for far, (dx, dy) in ((far, way) for far in STEPS for way in WAYS):
        X, Y = x + dx * (rx + far), y + dy * (ry + far)
        try:
            alive(g)
            g.goto(m, X, Y, z, secs=4, settle=.3)
            w = g.where()
            if w[0] != m or w[9]:
                continue
            if cross(g, m, X, Y, z, x, y, to):
                g.calm(10)
                return X, Y, z, x, y, to
        except play.Stuck as e:
            g.log('stuck', str(e)[:100])
    return None


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--data', required=True)
    a.add_argument('--port')
    a.add_argument('--maps')
    a.add_argument('--part', default='0/1')
    a.add_argument('--out', default=str(Path(__file__).with_name('passages.txt')))
    a.add_argument('--each', type=int, default=2, help='passages wanted from a map to another')
    a = a.parse_args()
    k, n = map(int, a.part.split('/'))
    out = eggs(a.data)
    maps = [int(m) for m in a.maps.split(',')] if a.maps else sorted(out)
    play.WORK.mkdir(parents=True, exist_ok=True)
    g = play.Game(f'passages{maps[0]}-{k}', a.data, port=a.port, log=False)
    exec(replay.START, dict(vars(play), g=g))
    with open(a.out, 'w') as f:
        for m in maps[k::n]:
            found = {}
            for e in out.get(m, ()):
                to = e[5]
                if len(found.get(to, ())) >= a.each:
                    continue
                p = tried(g, m, e)
                print(m, '->', to, e[:3], p[:3] if p else 'no', flush=True)
                if p:
                    found.setdefault(to, []).append(p)
                    f.write('%d %d %d %d  %d %d  %d\n' % (m, *p))
                    f.flush()
    g.p.kill()


if __name__ == '__main__':
    main()

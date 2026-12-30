#!/usr/bin/env python3
"""Check that stopping the scripts changes nothing (docs/LIVE-VIEW.md, "Stopping scripts"): every recorded session replayed
with the scripts stopped, looked at and let go again and again, and the game's state still DOS's at every checkpoint.

    U8_GAMEDATA=GAME python3 tools/debugreplay.py [--port build/u8port] [--every N] [-j N] [SESSION ...]

A stop comes at every Nth instruction of usecode (default 97, a prime, so that it falls on other places each time round a loop).
As tools/test.py, it needs the made saves of `tools/rp.py golden`.
"""
import argparse
import os
import re
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('sessions', nargs='*')
    ap.add_argument('--port', default=str(test.ROOT / 'build/u8port'))
    ap.add_argument('--every', type=int, default=97, metavar='N')
    ap.add_argument('-j', type=int, default=2, metavar='N')
    a = ap.parse_args()
    if not os.path.isdir(os.path.join(os.environ.get('U8_GAMEDATA', ''), 'STATIC')):
        sys.exit("debugreplay.py: U8_GAMEDATA is not the game's folder")
    os.environ.update(EXHUME_TEST_CHEATS='1', U8PORT_TEST_STOPS=str(a.every))
    rp = test.goldens()
    names = sorted(a.sessions or rp.G.SESSIONS, key=lambda n: -os.path.getsize(rp.G.rec_of(n)))
    total = good = 0

    def one(name):
        name, ok, note, secs = test.session(rp, name, Path(a.port).resolve(), 'stops', 400)
        log = test.OUT / 'stops' / name / 'log'
        m = re.search(r'scripts stopped (\d+) times in (\d+)', log.read_text(errors='replace')) if log.exists() else None
        return name, ok, note, secs, int(m[1]) if m else -1
    with ThreadPoolExecutor(a.j) as ex:
        for name, ok, note, secs, stops in ex.map(one, names):
            if ok and stops < 0:
                ok, note = False, 'it says nothing of stops: is this build one with port/debug.cpp?'
            test.row(name, ok, f'{stops} stops, {note}', secs)
            total += max(stops, 0)
            good += ok
    if not total:
        test.row('stops', False, 'no script was stopped')
    print(f'{good} of {len(names)} sessions as in DOS, with {total} stops')
    return not all(test.rows)


if __name__ == '__main__':
    sys.exit(main())

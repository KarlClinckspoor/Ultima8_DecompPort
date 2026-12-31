#!/usr/bin/env python3
"""Check the settings screen's "Open in Cartographer" (docs/JOURNEY.md) in the game itself: an input script opens the
screen and chooses the row, and a stand-in for xdg-open notes what it is given. No browser is opened. On Linux only.

    python3 tools/cartographercheck.py --data GAME [--port build/u8port]

Which logs are sent is port/tests/cartotest.c's to check (tools/porttest.py). Needs the game's files.
"""
import argparse, json, os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FIELDS = ["event", "level", "x", "y", "z", "clock", "hp", "a", "b"]
OLD = [json.dumps({"journey": 1, "game": "u8", "build": "1", "fields": FIELDS}, separators=(',', ':')),
       '["new",3,113,45,8,0,30,0,0]', '["save",3,92,22,48,48,27,1,0]']


def run(args, tmp, name, *more, browser=0, old=(), start=3000):
    """The game with the row chosen some 4 s in: (what it printed, the addresses opened, its home). BROWSER: what the
    stand-in ends with."""
    home, bin_ = tmp / name / 'home', tmp / name / 'bin'
    (home / 'journeys').mkdir(parents=True)
    bin_.mkdir()
    if old:
        (home / 'journeys' / '20260101-100000.jsonl').write_text('\n'.join(old) + '\n')
    opened = tmp / name / 'opened'
    (bin_ / 'xdg-open').write_text(f'#!/bin/sh\necho "$1" >> "{opened}"\nexit {browser}\n')
    (bin_ / 'xdg-open').chmod(0o755)
    keys = ['f11'] + ['tab'] * 5 + ['down', 'down', 'enter']        # the Game tab's third row
    lines = [f'{start + 150 * i} key {k}' for i, k in enumerate(keys)] + [f'{start + 2500} key f11']
    script = tmp / name / 'keys'
    script.write_text('\n'.join(lines) + '\n')
    # no desktop bus: SDL's own way to a browser must not reach the real one
    env = {**os.environ, 'PATH': f'{bin_}:{os.environ["PATH"]}', 'SDL_VIDEODRIVER': 'offscreen',
           'DBUS_SESSION_BUS_ADDRESS': 'disabled:'}
    r = subprocess.run([str(args.port), '--data', str(args.data), '--home', str(home), '--no-audio', '--input-script', str(script),
                        '--exit-after', str(start + 5000), *more], capture_output=True, text=True, errors='replace', env=env, timeout=120)
    said = r.stderr + r.stdout
    if r.returncode:
        said += f'\nthe game ended with {r.returncode}'
    return said, opened.read_text().splitlines() if opened.exists() else [], home


def sent(home):
    """the lines of the journey in the page"""
    page = home / 'cartographer.html'
    return re.search(r'id="log">(.*?)</script>', page.read_text(), re.S)[1].split('\n')[:-1] if page.exists() else None


def newest(home):
    return sorted((home / 'journeys').iterdir())[-1].read_text().splitlines()


def play(args, tmp):
    said, opened, home = run(args, tmp, 'play', '--record', old=OLD)
    log, got = newest(home), sent(home)
    yield 'it opens once, on the page', opened == [f'file://{home}/cartographer.html'], opened
    # a home without a game in progress begins one, so the game before is not of this journey
    yield 'the journey is this session\'s, as far as it was', got and len(got) > 1 and got == log[:len(got)], got
    yield 'the game goes on to its end', 'the game ended with' not in said, said[-300:]
    # the recording of that session replays to the same journey
    replay = tmp / 'replayed.jsonl'
    r = subprocess.run([str(args.port), '--data', str(args.data), '--home', str(tmp / 'again'), '--hidden', '--no-audio', '--replay',
                        str(home / 'RECORD.OUT'), '--journey', str(replay)], capture_output=True, timeout=120)
    again = replay.read_text().splitlines() if replay.exists() else None
    yield 'the session\'s recording replays the same', r.returncode == 0 and again == log, (r.returncode, again, log)


def refused(args, tmp):
    said, opened, home = run(args, tmp, 'refused', '--no-journey', browser=3)
    yield 'no browser: said, and the game goes on', len(opened) == 1 and 'no browser opened' in said and 'the game ended with' not in said, said


def unlogged(args, tmp):
    said, opened, home = run(args, tmp, 'unlogged', '--no-journey')
    yield '--no-journey and no logs: the map opens without a journey', len(opened) == 1 and sent(home) == [], (opened, sent(home))
    said, opened, home = run(args, tmp, 'older', '--no-journey', old=OLD)
    yield '--no-journey: the logs there are', len(opened) == 1 and sent(home) == OLD, (opened, sent(home))


def closed(args, tmp):
    rec = ROOT / 'tests' / 'replay' / 'devon.rec'
    said, opened, home = run(args, tmp, 'replay', '--replay', str(rec), old=OLD, start=300)
    yield 'nothing opens in a replay', 'settings: shown' in said and not opened and sent(home) is None, (said[-300:], opened)
    said, opened, home = run(args, tmp, 'hidden', '--hidden', old=OLD)
    yield 'nothing opens in a hidden run', not opened and sent(home) is None, (said[-300:], opened)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--data', required=True, type=Path)
    ap.add_argument('--port', default=ROOT / 'build' / 'u8port', type=Path)
    args = ap.parse_args()
    args.port, args.data = args.port.resolve(), args.data.resolve()
    failed = False
    with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(2) as pool:
        for rows in pool.map(lambda f: list(f(args, Path(t))), (play, refused, unlogged, closed)):
            for what, ok, got in rows:
                print(f'{"ok  " if ok else "FAIL"}  {what}' + ('' if ok else f': {got}'))
                failed |= not ok
    sys.exit(failed)


if __name__ == '__main__':
    main()

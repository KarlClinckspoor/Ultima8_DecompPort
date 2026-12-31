#!/usr/bin/env python3
"""Check what the settings screen's rows do (F11: docs/RECORDING.md, docs/LIVE-VIEW.md) in the game itself: an input
script presses the keys, and this script stands in for u8edit. On Linux only.

    python3 tools/menucheck.py --data GAME [--port build/u8port]

"Open in Cartographer" is tools/cartographercheck.py's. Needs the game's files.
"""
import argparse, os, re, socket, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import livecheck

ROOT = Path(__file__).resolve().parent.parent
GAME, FIXES, START = 5, 4, 3000         # the tabs' places; when the keys begin, ms


def play(args, home, keys, *more, start=START, secs=6000):
    """The game with KEYS pressed: what it printed"""
    home.mkdir(parents=True, exist_ok=True)
    script = home.parent / f'{home.name}.keys'
    script.write_text(''.join(f'{start + 150 * i} key {k}\n' for i, k in enumerate(keys) if k))
    env = {**os.environ, 'SDL_VIDEODRIVER': 'offscreen', 'DBUS_SESSION_BUS_ADDRESS': 'disabled:', 'HOME': str(home)}
    r = subprocess.run([str(args.port), '--data', str(args.data), '--home', str(home), '--no-audio', '--input-script', str(script),
                        '--exit-after', str(start + secs), *more], capture_output=True, text=True, errors='replace', env=env, timeout=120)
    return r.stderr + r.stdout + (f'\nthe game ended with {r.returncode}' if r.returncode else '')


def journeys(home):
    return [p.read_text().splitlines()[1:] for p in sorted((home / 'journeys').glob('*.jsonl'))]


def record(args, tmp):
    home = tmp / 'record'
    said = play(args, home, ['f11'] + ['tab'] * GAME + ['down'] * 3 + ['enter', 'enter'])
    folders = sorted((home / 'recordings').glob('*')) if (home / 'recordings').exists() else []
    yield 'chosen twice, the game starts again and records', 'starting again, to record' in said and len(folders) == 1, said[-400:]
    if not folders:
        return
    yield 'it ends as it should', 'the game ended with' not in said, said[-400:]
    # the replay from the files the session began with takes the same way
    log = tmp / 'again.jsonl'
    r = subprocess.run([str(args.port), '--data', str(args.data), '--home', str(folders[0] / 'stage'), '--hidden', '--no-audio',
                        '--replay', str(folders[0] / 'RECORD.OUT'), '--journey', str(log)], capture_output=True, timeout=120)
    again = log.read_text().splitlines()[1:] if log.exists() else None
    yield 'the recording replays the same', r.returncode == 0 and again and again == journeys(home)[-1], (r.returncode, again, journeys(home))


def once(args, tmp):
    home = tmp / 'once'
    said = play(args, home, ['f11'] + ['tab'] * GAME + ['down'] * 3 + ['enter', 'f11'])
    yield 'chosen once, nothing happens', 'starting again' not in said and not (home / 'recordings').exists(), said[-400:]


def journey(args, tmp):
    home = tmp / 'journey'
    play(args, home, ['f11'] + ['tab'] * GAME + ['down', 'enter', 'f11'] + [''] * 8 + ['f11', 'enter', 'f11'])
    logs = journeys(home)
    events = [re.match(r'\["(\w+)"', e)[1] for e in logs[0]] if logs else []
    yield 'the journey off and on again: it goes on with a start', len(logs) == 1 and events.count('start') == 1 and events[0] == 'new', logs
    home = tmp / 'off'
    play(args, home, [])
    (home / 'u8port.cfg').write_text((home / 'u8port.cfg').read_text() + 'journey=0\n')
    before = len(journeys(home))
    play(args, home, [])
    yield 'kept off: no log is made', before == 1 and len(journeys(home)) == 1, (before, journeys(home))


class Editor(livecheck.Editor):
    """u8edit with its map open: it has said in HOME where it listens, and answers who joins"""

    def __init__(self, home, answers=True):
        super().__init__(['state 1', 'quit'] if answers else [])
        home.mkdir(parents=True)
        (home / 'u8edit.link').write_text(f'{self.port} secret\n')
        self.start()


def join(args, tmp):
    home = tmp / 'join'
    editor = Editor(home)
    said = play(args, home, ['f11'] + ['tab'] * GAME + ['down'] * 4 + ['enter'] + [''] * 6 + ['f11'] + ['tab'] * 6 + ['enter'])
    kinds = [k for k, _ in editor.frames]
    yield 'the game joins an editor that is open, with its token', editor.of('T') == [b'secret'] and b'joined 1' in b''.join(editor.of('H')), editor.frames[:2]
    yield 'the editor cannot end the player\'s game', any(a.startswith(b'refused quit') for a in editor.of('A')) and kinds.count('S') > 1, (editor.of('A'), kinds.count('S'))
    yield '"Mods, in u8edit" asks for them', kinds.count('M') == 1, kinds.count('M')
    yield 'the game goes on to its end', 'the game ended with' not in said, said[-300:]


def nobody(args, tmp):
    """An offer nobody stands behind any more, and no editor beside the program: it is told, and the game goes on."""
    home = tmp / 'nobody'
    alone = tmp / 'alone' / 'u8port'
    alone.parent.mkdir()
    alone.write_bytes(args.port.read_bytes())
    alone.chmod(0o755)
    with socket.create_server(('127.0.0.1', 0)) as s:
        port = s.getsockname()[1]
    home.mkdir()
    (home / 'u8edit.link').write_text(f'{port} old\n')
    said = play(argparse.Namespace(port=alone, data=args.data), home, ['f11'] + ['tab'] * GAME + ['down'] * 4 + ['enter'])
    yield 'an editor that is gone: nothing answers, and the game goes on', 'nothing answers' in said and 'the game ended with' not in said, said[-300:]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--data', required=True, type=Path)
    ap.add_argument('--port', default=ROOT / 'build' / 'u8port', type=Path)
    args = ap.parse_args()
    args.port, args.data = args.port.resolve(), args.data.resolve()
    failed = False
    with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(3) as pool:
        for rows in pool.map(lambda f: list(f(args, Path(t))), (record, once, journey, join, nobody)):
            for what, ok, got in rows:
                print(f'{"ok  " if ok else "FAIL"}  {what}' + ('' if ok else f': {got}'))
                failed |= not ok
    sys.exit(failed)


if __name__ == '__main__':
    main()

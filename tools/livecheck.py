#!/usr/bin/env python3
"""Check the live view's link (docs/LIVE-VIEW.md): replay sessions of tests/replay without an editor and with one
listening, asking for everything and telling the Avatar to go elsewhere, and compare what the two runs leave.

    python3 tools/livecheck.py --data GAME [--port build/u8port] [SESSION...]

Then a new game, in which the Avatar is told to go to another map and must arrive; and "quit", there and in the menu,
from an editor that hangs up at once. Without a SESSION: devon, teleport and saves. Only sessions that start from a new game work. Needs the game's files.
"""
import argparse, os, socket, struct, subprocess, sys, tempfile, threading, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import journeycheck as jc

STATE = 9216 * 16 + 2 + 8 + 2 * 64 * 64 * 2 + 8 * 2 + 1024


class Editor(threading.Thread):
    """Listens as u8edit does; the frames by kind."""

    def __init__(self, commands=()):
        super().__init__(daemon=True)
        self.server = socket.create_server(('127.0.0.1', 0))
        self.port = self.server.getsockname()[1]
        self.commands, self.frames, self.sock = commands, [], None

    def read(self, sock, n):
        data = b''
        while len(data) < n:
            more = sock.recv(n - len(data))
            if not more:
                raise EOFError
            data += more
        return data

    def run(self):
        sock = self.sock = self.server.accept()[0]
        try:
            for c in self.commands:
                sock.sendall(c.encode() + b'\n')
            while True:
                n, kind = struct.unpack('<IB', self.read(sock, 5))
                self.frames.append((chr(kind), self.read(sock, n)))
        except (EOFError, ConnectionError):
            pass

    def of(self, kind):
        return [p for k, p in self.frames if k == kind]


def check(port, data, session, tmp):
    outs = [tmp / f'{session}-{k}' for k in ('off', 'on', 'off2')]
    editor = Editor(['state 1', 'goto 4 100 100 0', 'nonsense'])
    editor.start()
    for k, out in enumerate(outs):
        out.mkdir()
        rc = jc.play(port, data, session, out, False, ['--link', str(editor.port)] if k == 1 else [])
        if rc:
            return [f'the replay ended with {rc}']
    editor.join(5)
    own = jc.differing(outs[0], outs[2])
    bad = [f'{n} is not the same with an editor listening' for n in jc.differing(outs[0], outs[1]) if n not in own]
    where = [[int(x) for x in w.split()] for w in editor.of('W')]
    state, hello = editor.of('S'), editor.of('H')
    if editor.of('T') != [b'check'] or editor.frames[0][0] != 'T':
        bad.append('the first frame is not the token')
    if len(hello) != 1 or b'mode replay\n' not in hello[0] or not hello[0].startswith(b'version 1\ngame u8\n'):
        bad.append(f'the hello is {hello}')
    if not where or any(len(w) != 10 or not 0 < w[0] < 256 for w in where):
        bad.append(f'odd places: {where[:3]}')
    if not state or any(len(s) != STATE for s in state):
        bad.append(f'{len(state)} states of {sorted({len(s) for s in state})} bytes, not {STATE}')
    elif where:
        x, y = (struct.unpack_from('<H', state[-1], a * 9216 * 2 + 2)[0] for a in (0, 1))
        # The characters are sent with each state, of the same moment; the places have a time of their own.
        kinds = [f[0] for f in editor.frames]
        people = editor.frames[len(kinds) - 1 - kinds[::-1].index('S') - 1]
        first = struct.unpack_from('<7H', people[-1]) if people[0] == 'N' and len(people[-1]) >= 14 else None
        if any(len(p) % 14 for p in editor.of('N')) or not first or first[:3] != (1, x, y):
            bad.append(f'the Avatar is at {x}, {y} in the last state, and among the characters it is {first}')
        if not any(max(abs(w[1] - x), abs(w[2] - y)) <= 256 for w in where):
            bad.append(f'the Avatar is at {x}, {y} in the last state and never near that in the places')
    answers = b' | '.join(editor.of('A')).decode()
    if 'refused goto a session being' not in answers or 'refused nonsense' not in answers:
        bad.append(f'the answers are {answers}')
    return bad or (len(where), len(state), where[-1])


PLACE = [4, 12103, 17591, 48]       # where teleport ends, a floor to stand on


def leaves(editor, game):
    """Whether the game ends at once by "quit" when the editor hangs up at once, as u8edit does."""
    editor.sock.sendall(b'quit\n')
    editor.sock.shutdown(socket.SHUT_RDWR)
    try:
        return game.wait(2) == 0
    except subprocess.TimeoutExpired:
        return False


def menu(port, data, tmp):
    """The menu of the title, and "quit" in it."""
    home = tmp / 'menu'
    home.mkdir()
    script = tmp / 'menukeys'
    script.write_text(''.join(f'{t} key esc\n' for t in (200, 2200, 5200, 8200)))
    editor = Editor()
    editor.start()
    game = subprocess.Popen([str(port), '--data', str(data), '--home', str(home), '--hidden', '--no-audio',
                             '--input-script', str(script), '--link', str(editor.port), '--exit-after', '45000'],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        time.sleep(11)
        seen = len(editor.of('W'))
        time.sleep(1)
        if game.poll() is not None or not editor.sock or len(editor.of('W')) != seen:
            return ['the game is not in its menu']
        return [] if leaves(editor, game) else ['the game did not quit']
    finally:
        game.kill()
        game.wait()


def travel(port, data, tmp):
    """A new game played by an input script, the Avatar told to go to PLACE as soon as they can act."""
    home = tmp / 'play'
    home.mkdir()
    keys = [(200, 'esc'), (2200, 'esc'), (5200, 'esc'), (8200, 'esc'), (11200, 'a'), (11600, 'enter')]
    keys += [(t, 'esc') for t in range(14000, 40000, 1500)]
    script = tmp / 'keys'
    lines = [f'{t} key {k}' for t, k in keys]
    for i, t in enumerate(range(14700, 40000, 1000)):       # Devon's talk: the answers, "Goodbye." among them
        at = ('240 61', '160 61', '145 57', '160 51')[i % 4]
        lines += [f'{t} move {at}', f'{t + 200} mdown {at} left', f'{t + 400} mup {at} left']
    script.write_text('\n'.join(sorted(lines, key=lambda line: int(line.split()[0]))) + '\n')
    editor = Editor()
    editor.start()
    game = subprocess.Popen([str(port), '--data', str(data), '--home', str(home), '--hidden', '--no-audio',
                             '--input-script', str(script), '--link', str(editor.port), '--exit-after', '45000'],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        told, end = 0, time.time() + 45
        while time.time() < end and game.poll() is None:
            time.sleep(0.25)
            where = [[int(x) for x in w.split()] for w in editor.of('W')]
            if b'done goto' in editor.of('A'):
                if where[-1][:4] == PLACE:
                    if not leaves(editor, game):
                        return ['the game did not quit in play']
                    return len(where), told, where[-1]
            elif where and editor.sock:
                editor.sock.sendall(('goto %d %d %d %d\n' % tuple(PLACE)).encode())
                told += 1
        return [f'the Avatar never came to {PLACE}: {set(editor.of("A"))}, {where[-1:]}']
    finally:
        game.kill()
        game.wait()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--data', required=True, type=Path)
    ap.add_argument('--port', default=jc.ROOT / 'build' / 'u8port', type=Path)
    ap.add_argument('sessions', nargs='*')
    args = ap.parse_args()
    os.environ['U8PORT_LINK_TOKEN'] = 'check'
    failed = False
    with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(2) as pool:
        names = args.sessions if args.sessions else ['devon', 'teleport', 'saves']
        for name, r in zip(names, pool.map(lambda n: check(args.port.resolve(), args.data.resolve(), n, Path(t)), names)):
            print(f'{name}: {r[0]} places, {r[1]} states; the last {r[2]}; the run is the same without the editor'
                  if isinstance(r, tuple) else '\n'.join(f'{name}: {b}' for b in r[:10]))
            failed |= not isinstance(r, tuple)
        left = pool.submit(menu, args.port.resolve(), args.data.resolve(), Path(t))
        r = travel(args.port.resolve(), args.data.resolve(), Path(t))
        print(f'goto: told {r[1]} times, then at {r[2]}' if isinstance(r, tuple) else f'goto: {r[0]}')
        failed |= not isinstance(r, tuple)
        print(f'quit in the menu: {(left.result() or ["the game ended"])[0]}')
        failed |= bool(left.result())
    sys.exit(failed)


if __name__ == '__main__':
    main()

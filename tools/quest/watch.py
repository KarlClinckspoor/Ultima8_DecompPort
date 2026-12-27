"""The real u8edit watching a game that tools/quest plays (docs/LIVE-VIEW.md).

The port has one link and the script holds it, so a relay stands between: what the port sends goes to the editor as it
came, and to the script; both send their lines to the port. The editor starts its game itself (F5), so its "port" here
is a small program that writes down where the editor listens, and its token.
"""
import os
import queue
import socket
import stat
import struct
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import livecheck

STAND_IN = '''#!/usr/bin/env python3
import json, os, sys, time
a = sys.argv
f = {file!r}
open(f + '.new', 'w').write(json.dumps([int(a[a.index('--link') + 1]), os.environ['U8PORT_LINK_TOKEN']]))
os.rename(f + '.new', f)
while True:
    time.sleep(1)
'''


def stand_in(folder):
    """build/u8port in the folder, for the editor to start; the file it writes [port, token] to"""
    f = Path(folder) / 'editor.json'
    f.unlink(missing_ok=True)
    p = Path(folder) / 'build/u8port'
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_text(STAND_IN.format(file=str(f)))
    p.chmod(p.stat().st_mode | stat.S_IXUSR)
    return f


class Relay(livecheck.Editor):
    """The script's end of the link, which also hands everything on to the editor at (port, token)."""

    MOST = 8 << 20          # bytes waiting for a slow editor: more, and memory frames are left out

    def __init__(self, to):
        super().__init__()
        self.to, self.lock, self.asked = to, threading.Lock(), False
        self.queue, self.waiting, self.most, self.left_out, self.passed = queue.SimpleQueue(), 0, 0, 0, 0
        self.lost = None

    def run(self):
        game = self.server.accept()[0]
        self.out = socket.create_connection(('127.0.0.1', self.to[0]))
        self.out.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        threading.Thread(target=self.hand_on, daemon=True).start()
        threading.Thread(target=self.hear, args=(game,), daemon=True).start()
        self.game = game
        self.sock = self
        try:
            while True:
                head = self.read(game, 5)
                n, kind = struct.unpack('<IB', head)
                data = self.read(game, n)
                kind = chr(kind)
                self.pass_on(kind, data)
                # The memory comes four times a second for the editor; the script keeps what it asked for.
                if kind != 'S' or self.asked:
                    self.frames.append((kind, data))
        except (EOFError, OSError) as e:
            self.queue.put(None)
            self.ended = repr(e)

    def pass_on(self, kind, data):
        if kind == 'T':
            data = self.to[1].encode()
        if kind == 'S' and self.waiting > self.MOST:
            self.left_out += 1
            return
        self.waiting += len(data)
        self.most = max(self.most, self.waiting)
        self.queue.put(struct.pack('<IB', len(data), ord(kind)) + data)

    def hand_on(self):
        try:
            while (f := self.queue.get()) is not None:
                self.out.sendall(f)
                self.waiting -= len(f) - 5
                self.passed += len(f)
            self.out.close()
        except OSError as e:
            self.lost = f'{time.strftime("%H:%M:%S")} the editor hung up: {e}'

    def hear(self, game):
        """The editor's lines: "state" goes on. It is not to move or end the script's game."""
        f = self.out.makefile('rb')
        try:
            for line in f:
                if line.startswith(b'state '):
                    self.sendall(line, True)
        except OSError:
            pass

    def sendall(self, line, editor=False):
        """a line to the port; the script's "state 0" only ends what the script itself keeps"""
        if not editor:
            if line == b'state 0\n':
                self.asked = False
                for i in range(len(self.frames) - 1, -1, -1):
                    if self.frames[i][0] == 'S':
                        self.frames[i] = ('s', b'')
                    elif self.frames[i][0] == 's':
                        break
                return
            if line == b'state 1\n':
                self.asked = True
        with self.lock:
            self.game.sendall(line)

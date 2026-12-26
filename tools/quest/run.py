#!/usr/bin/env python3
"""Play Ultima VIII in the port from the command line (docs/QUEST_WALKTHROUGH.md).

    python3 tools/quest/run.py start NAME --data GAME [--slot N | --new] [--port build/u8port]
    python3 tools/quest/run.py send NAME < COMMANDS.py
    python3 tools/quest/run.py stop NAME

`start` runs one hidden game in the background and loads the saved game in slot N of its folder, or begins a new one.
`send` runs Python in it and prints what it says: `g` is the game (tools/quest/play.py). `stop` ends it.

    echo 'print(g.where()); g.goto(6, 7359, 24415, 56, "Vividos"); g.shot("vividos")' | python3 tools/quest/run.py send A

The games' folders, saves, logs and pictures are in build/tmp/quest, or where U8_QUEST_DIR says; they hold the game's data and
do not belong in git. Needs Unix sockets, and a port that has the test link.
"""
import argparse
import contextlib
import io
import os
import signal
import socket
import subprocess
import sys
import time
import traceback
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import play

LOAD = '''
for i in range(40):
    a = g.ask('load {slot}', secs=8)
    if a and 'done' in a:
        break
    g.key('esc')
    time.sleep(.8)
time.sleep(1.2)
for k in range(3):
    if any(x['kind'] == 'modal' for x in g.gumps()):
        g.key('esc')
        time.sleep(1)
print(a, g.where())
'''


def path(name, kind):
    return play.WORK / f'{name}.{kind}'


def serve(a):
    """One running game; each connection brings Python and takes away what it prints."""
    g = play.Game(a.name, a.data, save='keep', port=a.port)

    def end(*_):
        g.p.kill()
        for kind in 'sock', 'pid':
            path(a.name, kind).unlink(missing_ok=True)
        os._exit(0)

    signal.signal(signal.SIGTERM, end)
    path(a.name, 'pid').write_text(str(os.getpid()))
    path(a.name, 'sock').unlink(missing_ok=True)
    server = socket.socket(socket.AF_UNIX)
    server.bind(str(path(a.name, 'sock')))
    server.listen(1)
    env = dict(vars(play), g=g)
    while True:
        c, _ = server.accept()
        f = c.makefile('rw')
        code = f.read()

        class Tee(io.StringIO):
            def write(self, text):
                with open(path(a.name, 'txt'), 'a') as log:
                    log.write(text)
                with contextlib.suppress(OSError, ValueError):
                    f.write(text)
                    f.flush()
                return len(text)

        with open(path(a.name, 'txt'), 'a') as log:
            log.write('>>> ' + code + '\n')
        out = Tee()
        with contextlib.redirect_stdout(out):
            try:
                exec(code, env)
            except play.Stuck as e:
                print('STUCK', e)
            except Exception:
                traceback.print_exc(limit=-3, file=out)
        with contextlib.suppress(OSError):
            f.close()
            c.close()


def send(name, code):
    s = socket.socket(socket.AF_UNIX)
    s.connect(str(path(name, 'sock')))
    s.sendall(code.encode())
    s.shutdown(socket.SHUT_WR)
    while b := s.recv(65536):
        sys.stdout.write(b.decode(errors='replace'))
        sys.stdout.flush()


def stop(name):
    """Ends the game that `start` began, if its process is still that one."""
    f = path(name, 'pid')
    if not f.exists():
        return
    pid = int(f.read_text())
    cmd = subprocess.run(['ps', '-o', 'args=', '-p', str(pid)], capture_output=True, text=True).stdout
    if 'run.py serve ' + name in cmd:
        os.kill(pid, signal.SIGTERM)
        time.sleep(.5)
    f.unlink(missing_ok=True)


def start(a):
    stop(a.name)
    play.WORK.mkdir(parents=True, exist_ok=True)
    path(a.name, 'sock').unlink(missing_ok=True)
    with open(path(a.name, 'log'), 'w') as log:
        p = subprocess.Popen([sys.executable, __file__, 'serve', a.name, '--data', a.data] + (['--port', a.port] if a.port else []),
                             stdin=subprocess.DEVNULL, stdout=log, stderr=log, start_new_session=True)
    for _ in range(80):
        if path(a.name, 'sock').exists():
            break
        if p.poll() is not None:
            sys.exit(path(a.name, 'log').read_text())
        time.sleep(.25)
    else:
        sys.exit('the game does not answer')
    if a.new:
        send(a.name, "g.new(); print(g.where())")
    elif a.slot is not None:
        send(a.name, LOAD.format(slot=a.slot))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('do', choices=['start', 'send', 'stop', 'serve'])
    p.add_argument('name')
    p.add_argument('--data', help="the game's language folder")
    p.add_argument('--port')
    p.add_argument('--slot', type=int)
    p.add_argument('--new', action='store_true')
    a = p.parse_args()
    if a.do in ('start', 'serve') and not a.data:
        p.error('--data is needed')
    if a.do == 'send':
        send(a.name, sys.stdin.read())
    else:
        {'start': start, 'serve': serve, 'stop': lambda a: stop(a.name)}[a.do](a)


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Check that an editor can stop the running game's scripts (docs/LIVE-VIEW.md, "Stopping scripts"): at a breakpoint, by
pausing, and step by step, into calls and out; that the game stands still meanwhile and then goes on; that a script that never
ends can be stopped; and that a session being recorded is not.

    python3 tools/livedebug.py --data GAME [--port build/u8port]

Needs the game's files. About a minute: four games at once.
"""
import argparse
import os
import shutil
import struct
import sys
import threading
import time
from pathlib import Path

R = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(R / 'tools/quest'))
import play

KEY, CALLS, DEVON = 82, 579, 1026     # a key; a thing whose look calls another class; a character
bad = []
games = []


def start(*args, **kw):
    g = play.Game(*args, **kw)
    games.append(g)
    return g


def check(ok, what):
    print('ok  ' if ok else 'FAIL', what, flush=True)
    if not ok:
        bad.append(what)


def usecode(data):
    f = next(p for p in (Path(data) / 'USECODE').iterdir() if p.name.upper() == 'EUSECODE.FLX')
    return f, f.read_bytes()


def record(b, c):
    return struct.unpack_from('<II', b, 0x80 + 8 * (c + 2))


def event(b, c, e):
    """where in the class's code its routine for an event begins"""
    return struct.unpack_from('<I', b, record(b, c)[0] + 12 + 4 * e)[0]


class Stop:
    def __init__(s, p):
        head = p[:p.index(b'\n\n')].decode()
        rows = [l.split() for l in head.splitlines()]
        s.why, s.pid, s.item = rows[0][1], int(rows[0][2]), int(rows[0][3])
        s.at = [tuple(int(v) for v in r[1:]) for r in rows if r[0] == 'at']
        s.stack = p[len(head) + 2:][:200]
        s.size = len(p) - len(head) - 2

    def __repr__(s):
        return f'{s.why} ' + ' < '.join(f'{c}:{o:04x}/{bp}' for c, o, bp in s.at)


def news(g, after, secs=4):
    """the next D frame that a stop is in, or None"""
    end = time.time() + secs
    while time.time() < end:
        for _, _, p in g.frames('D', after):
            if p.startswith(b'stopped'):
                return Stop(p)
        time.sleep(0.005)
    return None


def do(g, line, secs=4):
    n = len(g.link.frames)
    g.send(line)
    return news(g, n, secs)


def step(g, how, s, secs=4):
    """one instruction, or what it calls"""
    return do(g, f'step {how} {s.at[0][1]} {s.at[0][1] + 1}', secs)


def began(g):
    g.new()
    play.chat(g)
    g.calm()


def make(g, shape):
    x, y, z = g.where()[1:4]
    a = g.ask(f'item 1 make {shape} 0 0 0 0 0 {x + 64} {y + 64} {z}')
    return int(a.split()[3]) if a and ' done ' in a else 0


def look_at(g, key):
    at = None
    for _ in range(20):
        at = at or g.find(key)
        time.sleep(0.05)
    n = len(g.link.frames)
    g.click(*at)
    return n


def walk_in(g, s):
    """instruction by instruction until it is in something else: that stop, and the one before"""
    for _ in range(400):
        t = step(g, 'into', s, 10)
        if not t or t.pid != s.pid or len(t.at) > len(s.at):
            return t, s
        s = t
    return None, s


def busy(g, secs=0.6):
    """the processor time it takes, of a second"""
    ticks = lambda: sum(int(v) for v in Path(f'/proc/{g.p.pid}/stat').read_text().rsplit(')', 1)[1].split()[11:13])
    t = ticks()
    time.sleep(secs)
    return (ticks() - t) / os.sysconf('SC_CLK_TCK') / secs


def endless(data, port, tmp):
    """a key whose look goes round and round"""
    game = tmp / 'endless'
    shutil.rmtree(game, ignore_errors=True)
    game.mkdir(parents=True)
    for p in Path(data).resolve().iterdir():
        if p.name.upper() != 'USECODE':
            (game / p.name).symlink_to(p)
    f, b = usecode(data)
    shutil.copytree(f.parent, game / f.parent.name)
    b = bytearray(b)
    at = event(b, KEY, 0)
    b[record(b, KEY)[0] + 12 + at + 2:record(b, KEY)[0] + 12 + at + 5] = b'\x52\xfd\xff'
    (game / f.parent.name / f.name).write_bytes(b)
    g = start('livedebug-endless', game, port=port)
    began(g)
    key = make(g, KEY)
    n = look_at(g, key)
    time.sleep(1)
    quiet = len(g.frames('W', n))
    time.sleep(0.5)
    check(len(g.frames('W', n)) == quiet, 'an endless script holds the game')
    s = do(g, 'pause')
    check(s and s.at[0][:2] == (KEY, at + 2), f'it can be paused all the same: {s}')
    # The editor goes away: the script goes on, and round and round.
    still = busy(g)
    g.link.sock.shutdown(2)
    time.sleep(0.3)
    alone = busy(g)
    check(still < 0.3 and alone > 3 * still and alone > 0.3, f'the game goes on without the editor: {still:.2f} of a processor while stopped, {alone:.2f} after')
    g.p.kill()


def ended(data, port):
    """the program told to end, as by its window's button, while a script is stopped"""
    g = start('livedebug-ended', data, port=port)
    g.new()
    s = do(g, 'pause', 30)
    check(s, f'paused in the first script of a new game: {s}')
    g.p.terminate()
    t = time.time()
    while g.p.poll() is None and time.time() < t + 5:
        time.sleep(0.02)
    check(g.p.poll() is not None and time.time() < t + 2, f'and the program ends when it is told to: {time.time() - t:.2f} s')


def recorded(data, port):
    g = start('livedebug-record', data, port=port, record=True)
    for c in (f'break {KEY} 200', 'pause'):
        a = g.ask(c)
        check(a and 'recorded' in a, f'refused while recording: {a}')
    g.p.kill()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--data', required=True)
    ap.add_argument('--port')
    a = ap.parse_args()
    tmp = R / 'build/tmp/livedebug'
    failed = []

    def run(f, *args):
        try:
            f(*args)
        except BaseException as e:
            failed.append(e)
            check(False, f'{f.__name__}: {e!r}')
    others = [threading.Thread(target=run, args=(endless, a.data, a.port, tmp), daemon=True), threading.Thread(target=run, args=(recorded, a.data, a.port), daemon=True),
              threading.Thread(target=run, args=(ended, a.data, a.port), daemon=True)]
    for t in others:
        t.start()
        time.sleep(0.3)
    run(session, a.data, a.port)
    for t in others:
        t.join(90)
        check(not t.is_alive(), 'done')
    print(f'{len(bad)} failed' if bad else 'all is well')
    sys.stdout.flush()
    for g in games:     # os._exit does not come to play's own way of ending them
        g.p.kill()
    os._exit(bool(bad))


def session(data, port):
    b = usecode(data)[1]
    g = start('livedebug', data, port=port)
    began(g)
    key = make(g, KEY)
    at = event(b, KEY, 0)
    g.send(f'break {KEY} {at}')
    s = news(g, look_at(g, key))
    # At the routine's first instruction its frame is not made yet: it stops after that.
    check(s and s.why == 'break' and s.at == [(KEY, at + 2, s.at[0][2])] and s.item == key, f'stopped where the key is looked at: {s} for {s and s.item}')
    check(s.size == 200 + 20000, 'with the stack and the heap')
    bp = s.at[0][2]
    this = struct.unpack_from('<I', s.stack, bp + 6)[0]
    check(this and struct.unpack_from('<H', s.stack, 198)[0] == key, 'the stack holds the key it is for')
    seconds, since = g.where()[7], time.time()
    n = len(g.link.frames)
    time.sleep(2.5)
    check(not g.frames('W', n) and g.frames('B', n), 'the game stands still, and is there')
    x = g.ask('item 9 remove 300 1')
    check(x and 'stopped' in x, f'nothing is changed meanwhile: {x}')

    seen = [s.at[0][1]]
    while len(seen) < 300:
        # Its last instruction ends it. Before that it waits for the text to go, some seconds.
        last = b[record(b, KEY)[0] + 12 + s.at[0][1]] == 0x50
        n = len(g.link.frames)
        t = step(g, 'over', s, 0.7 if last else 10)
        if not t:
            check(last, f'stepped over {len(seen)} instructions to the end of the routine: {s}')
            break
        s = t
        seen.append(s.at[0][1])
        if len(s.at) != 1 or s.at[0][0] != KEY or s.at[0][2] != bp:
            break
    check(len(seen) > 5 and s.at[0][0] == KEY and len(s.at) == 1, 'and never into another')
    check(len(g.frames('W', n)) > 3, 'then the game goes on')
    g.calm()
    late, took = g.where()[7] - seconds, time.time() - since
    check(late <= took - 2, f'its clock stood still while it was stopped: {late} s in {took:.1f}')
    g.send(f'unbreak {KEY} {at}')
    check(not news(g, look_at(g, key), 1.5), 'no longer stopped there')
    g.calm()

    # Into a call.
    a = g.ask(f'item 2 remove {key} {KEY}')
    thing, look = make(g, CALLS), event(b, CALLS, 0)
    g.send(f'break {CALLS} {look}')
    s = news(g, look_at(g, thing))
    check(s and s.at[0][:2] == (CALLS, look + 2), f'stopped at another look: {s}')
    g.send(f'unbreak {CALLS} {look}')
    into, before = walk_in(g, s)
    check(into and into.pid == before.pid and len(into.at) == 2 and into.at[1][0] == CALLS and into.at[1][2] == before.at[0][2]
          and into.at[1][1] == before.at[0][1] + 5, f'stepped into a call: {into} from {before}')
    s = step(g, 'over', into, 8)
    check(s and len(s.at) == 2, f'and on in there: {s}')
    s = step(g, 'out', s, 8)
    check(s and s.at == [into.at[1]], f'and out, just after the call: {s}')
    g.send('continue')
    g.calm()

    # Into a script that this one starts: Devon's conversation has them.
    use = event(b, DEVON, 1)
    where = g.state()
    print('   ', g.ask(f'goto {where.map} {where.x[2] + 96} {where.y[2] + 64} {where.z[2]}'), where.desc(2))
    time.sleep(1)
    n = len(g.link.frames)
    g.send(f'break {DEVON} {use}')
    g.send(f'break {DEVON} {use + 2}')
    g.on(2, True)
    s = news(g, n, 8)
    check(s and s.at[0][:2] == (DEVON, use + 2) and s.item == 2, f'stopped where Devon is talked to: {s}')
    g.send(f'unbreak {DEVON} {use}')
    g.send(f'unbreak {DEVON} {use + 2}')
    into, before = walk_in(g, s)
    check(into and into.pid != before.pid and len(into.at) == 1, f'stepped into a script it starts: {into} from {before}')
    s = step(g, 'out', into, 8)
    check(s and s.pid == before.pid and s.at[0][0] == DEVON, f'and out of it: {s}')
    n = len(g.link.frames)
    g.send('continue')
    time.sleep(0.5)
    check([p for _, _, p in g.frames('D', n)] in ([b'running\n'], []), 'continued')
    g.calm()
    g.say('Goodbye')
    g.send('pause')
    s = news(g, len(g.link.frames) - 1, 10)
    check(s and s.why == 'pause', f'paused in whatever ran next: {s}')
    g.send('quit')
    end = time.time() + 5
    while g.p.poll() is None and time.time() < end:
        time.sleep(0.05)
    check(g.p.poll() is not None, 'and the game ended while it is stopped')


if __name__ == '__main__':
    main()

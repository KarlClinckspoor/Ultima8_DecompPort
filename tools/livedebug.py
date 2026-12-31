#!/usr/bin/env python3
"""Check that an editor can stop the running game's scripts (docs/LIVE-VIEW.md, "Stopping scripts"): at a breakpoint, by
pausing, and step by step, into calls and out; that the game stands still meanwhile and then goes on; that a script that never
ends can be stopped; and that a session being recorded is not. With a class of known values (editor/tests/data/debuglook.txt):
that what is told is right at each instruction, and watches, conditions, counts, values written down, and values changed.

    python3 tools/livedebug.py --data GAME [--port build/u8port]
    python3 tools/livedebug.py --data GAME --trace FILE     only the stops in that class, each one's bytes kept in FILE

Needs the game's files. About a minute: five games at once.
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
        s.heap = p[len(head) + 202:][:20000]
        s.flags = p[len(head) + 20202:]
        s.fields = next((tuple(int(v) for v in r[1:]) for r in rows if r[0] == 'item'), ())
        s.more = dict(l.partition(' ')[::2] for l in head.splitlines() if l.split()[0] in ('point', 'old', 'new', 'by'))
        s.raw = p
        s.size = len(p) - len(head) - 2

    def int(s, at):
        return struct.unpack_from('<h', s.stack, s.at[0][2] + at)[0]

    def text(s, at):
        h = struct.unpack_from('<H', s.stack, s.at[0][2] + at)[0]
        return s.heap[h:s.heap.index(b'\0', h)].decode('cp437') if h else ''

    def flag(s, bit, width):
        return int.from_bytes(s.flags, 'little') >> bit & (1 << width) - 1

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


def point(g, n, what, *more):
    g.send(f'point {n} {what}')
    for m in more:
        verb, _, rest = m.partition(' ')
        g.send(f'{verb} {n} {rest}'.rstrip())
    g.send(f'arm {n}')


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


def changed(data, folder, name, record_of):
    """a copy of the game, links but for the usecode: KEY's record as record_of makes it"""
    game = folder / name
    shutil.rmtree(game, ignore_errors=True)
    game.mkdir(parents=True)
    for p in Path(data).resolve().iterdir():
        if p.name.upper() != 'USECODE':
            (game / p.name).symlink_to(p)
    f, b = usecode(data)
    shutil.copytree(f.parent, game / f.parent.name)
    at, n = record(b, KEY)
    new = record_of(bytearray(b[at:at + n]))
    b = bytearray(b)
    struct.pack_into('<II', b, 0x80 + 8 * (KEY + 2), len(b), len(new))
    (game / f.parent.name / f.name).write_bytes(b + new)
    return game


def with_look(record):
    """the look of tests/data/debuglook.txt, compiled, after the class's own code"""
    code = bytes.fromhex((R / 'ultima8-portable/editor/tests/data/debuglook.hex').read_text())
    struct.pack_into('<I', record, 12, len(record) - 12)
    return record + code


N, SUM, TEXT, LONG = -2, -4, -6, -10       # its variables: local_2, local_4, local_6, local_10
FLAG = (8000, 3)


def values(data, port, tmp, trace=None):
    game = changed(data, tmp, 'values', with_look)
    g = start('livedebug-values', game, port=port)
    began(g)
    key = make(g, KEY)
    look = event(usecode(game)[1], KEY, 0)
    code = bytes.fromhex((R / 'ultima8-portable/editor/tests/data/debuglook.hex').read_text())
    offset = lambda some: look + code.index(bytes.fromhex(some))
    ADD, SETFRAME, PATCH, LAST = offset('3ffe0a0114'), offset('0f061000'), offset('3ffe0a4d24'), offset('0f084900')
    LOOP = offset('3ffe0a0a28')

    def click():
        """looks at the key, once what it said before is gone"""
        g.calm()
        return look_at(g, key)

    def bark(secs=5):
        end = time.time() + secs
        while time.time() < end:
            for p in g.gumps():
                if p['kind'] == 'bark' and p['s']:
                    return p['s'].strip()
            time.sleep(0.05)

    def go():
        """lets it go on, to what the look says at its end"""
        g.send('continue')
        return bark()

    # Every instruction, by the item: what the variables hold at each.
    point(g, 1, f'item {key}')
    s = news(g, click())
    check(s and s.at[0][:2] == (KEY, look + 2) and s.more == {'point': '1'} and s.item == key, f'stopped where a script for the item begins: {s}')
    g.send('unpoint 1')
    all = [s]
    ran = [p for _, _, p in g.frames('R', 0)][-1]
    ran = [struct.unpack_from('<4H', ran, i) for i in range(0, len(ran), 8)]
    check(ran[-1][:3] == (KEY, look + 2, s.pid) and ran[-2][:3] == (KEY, look, s.pid), f'and what ran before is told: {ran[-3:]}')
    while all[-1].at[0][1] != look + len(code) - 1 and len(all) < 400:
        t = step(g, 'into', all[-1])
        if not t or t.pid != s.pid:
            break
        all.append(t)
    if trace:
        Path(trace).write_bytes(b''.join(struct.pack('<I', len(t.raw)) + t.raw for t in all))
        print(len(all), 'stops')
        return
    g.send('continue')
    seen = [(t.int(N), t.int(SUM)) for t in all if t.at[0][1] == LOOP]
    check(seen == [(n, n * (n + 1) // 2 - 3) for n in range(11)], f'the loop\'s variables each time round: {seen}')
    t = next((t for t in all if t.at[0][1] == PATCH), None)
    check(t and t.text(TEXT) == 'one two' and struct.unpack_from('<i', t.stack, t.at[0][2] + LONG)[0] == 70000 and t.flag(*FLAG) == 5 and t.fields[4] == 3,
          f'text, long, flag and the item\'s frame: {t and (t.text(TEXT), t.flag(*FLAG), t.fields)}')
    check(all[-1].flag(*FLAG) == 2 and bark() == 'one two', 'and it says what it should')

    # A flag, by a script; an item's field, by a function a script calls; both only once each time.
    point(g, 2, f'watch 0 flag {FLAG[0]} {FLAG[1]}')
    s = news(g, click())
    check(s and s.why == 'watch' and (s.more['old'], s.more['new']) == ('2', '5') and s.more['by'].split()[1] == str(offset('4f401f03')), f'a flag watched: {s} {s and s.more}')
    s = do(g, 'continue')
    check(s and (s.more['old'], s.more['new']) == ('5', '2'), f'and again: {s and s.more}')
    g.send('unpoint 2')
    go()
    point(g, 3, f'watch 0 item {key} 4')
    point(g, 1, f'item {key}')
    s = news(g, click())
    g.send('unpoint 1')
    s = do(g, f'set {s.at[0][2]} item {key} 4 1')
    check(s and s.why == 'set' and s.fields[4] == 1, f'the frame changed by hand: {s and s.fields}')
    s = do(g, 'continue')
    check(s and s.why == 'watch' and (s.more['old'], s.more['new']) == ('1', '3') and s.more['by'].split()[1] == str(SETFRAME), f'an item watched, the change by hand not told: {s and s.more}')
    g.send('unpoint 3')
    go()
    g.calm()
    # By the engine: the Avatar put elsewhere, while no script runs.
    x, y, z = g.where()[1:4]
    m = g.where()[0]
    point(g, 4, 'watch 0 item 1 0')
    click()     # so that a script runs, and it has a value to begin with
    bark()
    g.calm()
    n = len(g.link.frames)
    g.send(f'goto {m} {x + 32} {y} {z}')
    click()
    s = news(g, n, 6)   # from the goto on: any script that runs tells it, and Devon's may before the click
    check(s and s.why == 'watch' and s.more['by'] == 'engine', f'a change by the game itself: {s and s.more}')
    g.send('unpoint 4')
    go()

    # Conditions, counts, values written down, events and functions.
    point(g, 5, f'at {KEY} {ADD}', 'when local -2 2 == 6')
    s = news(g, click())
    check(s and s.at[0][1] == ADD and s.int(N) == 6, f'a condition: {s} with {s and s.int(N)}')
    g.send('unpoint 5')
    go()
    point(g, 6, f'at {KEY} {ADD}', 'count 4')
    s = news(g, click())
    check(s and s.int(N) == 3, f'the fourth time: {s and s.int(N)}')
    check(not do(g, 'continue', 1), 'and that time only')
    g.send('unpoint 6')
    point(g, 7, f'at {KEY} {LOOP}', 'when local -4 2 > 0', 'log local -2 2', 'log string -6 0', f'log flag {FLAG[0]} {FLAG[1]}', 'quiet')
    n = click()
    said = bark()
    told = [p.split(b'\0') for _, _, p in g.frames('L', n)]
    check([t[1:] for t in told] == [[str(k).encode(), b'one', b'2'] for k in range(3, 11)] and told[0][0].split()[0] == b'7',
          f'written down: {[b" ".join(t[1:]).decode() for t in told]}')
    check(said == 'one two' and not [p for _, _, p in g.frames('D', n) if p.startswith(b'stopped')], 'without a stop')
    g.send('unpoint 7')
    point(g, 8, 'event 0')
    s = news(g, click())
    check(s and s.more == {'point': '8'} and s.at[0][:2] == (KEY, look + 2), f'an event: {s}')
    point(g, 9, 'call 16', 'when string -6 0 == one')
    s = do(g, 'continue')
    check(s and s.more == {'point': '9'} and s.at[0][1] == SETFRAME, f'a function: {s}')
    g.send('unpoint 8')
    g.send('unpoint 9')

    # A variable, to the end of its call.
    go()
    point(g, 10, f'at {KEY} {LOOP}')
    s = news(g, click())
    bp = s.at[0][2]
    g.send('unpoint 10')
    point(g, 11, f'watch {bp} local {N} 2', 'when local -2 2 >= 9')
    s = do(g, 'continue')
    check(s and (s.more['old'], s.more['new']) == ('8', '9') and s.more['by'].split()[1] == str(ADD + 5), f'a variable watched: {s and s.more}')
    s = do(g, 'continue')
    check(s and s.more['new'] == '10', f'and again: {s and s.more}')
    n = len(g.link.frames)
    go()
    g.calm()
    look_at(g, key)
    bark()
    check([p for _, _, p in g.frames('E', n)] == [b'ended 11'], 'and it ends with the call')

    # Other values.
    refused = g.ask('set 0 local 0 2 1')
    check(refused and 'no script is stopped' in refused, f'nothing is changed while it plays: {refused}')
    point(g, 12, f'at {KEY} {PATCH}')
    s = news(g, click())
    bp = s.at[0][2]
    for what, why in ((f'set {bp} local {N} 2 70000', 'fit'), (f'set {bp} flag {FLAG[0]} {FLAG[1]} 8', 'fit'), ('set 190 local 20 2 1', 'no such place'),
                      (f'set {bp} item {key} 0 5', 'not changed this way'), (f'set {bp} local {N}', 'well formed'), (f'set {bp} string {TEXT} 0 ' + 'x' * 300, 'too long')):
        a = g.ask(what)
        check(a and why in a, f'refused: {a and a[-60:]}')
    s = do(g, f'set {bp} local {N} 2 77')
    check(s and s.int(N) == 77, 'a variable changed')
    s = do(g, f'set {bp} flag {FLAG[0]} {FLAG[1]} 7')
    check(s and s.flag(*FLAG) == 7 and s.flag(FLAG[0] - 8, 8) == 0 and s.flag(FLAG[0] + 3, 8) == 0, 'a flag, and not those beside it')
    s = do(g, f'set {bp} item 0 6 9')
    check(s and s.fields[6] == 9, f'the quality of its item: {s and s.fields}')
    check(go() == 'patched', 'and the script went the other way')
    s = news(g, click())
    s = do(g, f'set {s.at[0][2]} string {TEXT} 0 another text, longer than it was')
    check(s and s.text(TEXT) == 'another text, longer than it was', 'a text changed')
    g.send('unpoint 12')
    point(g, 13, f'at {KEY} {LAST}')
    s = do(g, 'continue')
    a = g.ask(f'set {s.at[0][2]} string {TEXT} 0 no')
    check(a is None or 'refused' in a, f'a text that is being used: {a}')
    g.send('unpoint 13')
    said = go()
    check(said and said.split() == 'another text, longer than it was'.split(), f'and it is said: {said}')
    # The heap is whole after all that: a save goes through all of it.
    g.calm()
    point(g, 14, f'item {key}')
    s = news(g, look_at(g, key))
    blocks, at = 0, 1
    while blocks < 3000:
        nxt, prev, size, pid = struct.unpack_from('<4H', s.heap, at)
        blocks += 1
        if nxt == 1:
            break
        if not at < nxt or nxt != at + 8 + (size & 0x7fff):
            blocks = 9999
            break
        at = nxt
    check(blocks < 3000, f'the heap of texts is whole: {blocks} blocks')
    g.p.kill()


def endless(data, port, tmp):
    """a key whose look goes round and round"""
    b = usecode(data)[1]
    at = event(b, KEY, 0)

    def loop(record):
        record[12 + at + 2:12 + at + 5] = b'\x52\xfd\xff'
        return record
    game = changed(data, tmp, 'endless', loop)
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
    alone = max(busy(g) for _ in range(5))      # on a busy computer it gets its turn late
    check(still < 0.3 and alone > 2 * still and alone > 0.2, f'the game goes on without the editor: {still:.2f} of a processor while stopped, {alone:.2f} after')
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
    for c in (f'point 1 at {KEY} 200', 'set 0 local 0 2 1', 'pause'):
        a = g.ask(c)
        check(a and 'recorded' in a, f'refused while recording: {a}')
    g.p.kill()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--data', required=True)
    ap.add_argument('--port')
    ap.add_argument('--trace', metavar='FILE')
    a = ap.parse_args()
    tmp = R / 'build/tmp/livedebug'
    if a.trace:
        values(a.data, a.port, tmp / 'trace', a.trace)
        for g in games:
            g.p.kill()
        return bool(bad)
    failed = []

    def run(f, *args):
        try:
            f(*args)
        except BaseException as e:
            failed.append(e)
            check(False, f'{f.__name__}: {e!r}')
    others = [threading.Thread(target=run, args=(endless, a.data, a.port, tmp), daemon=True), threading.Thread(target=run, args=(recorded, a.data, a.port), daemon=True),
              threading.Thread(target=run, args=(ended, a.data, a.port), daemon=True),
              threading.Thread(target=run, args=(values, a.data, a.port, tmp), daemon=True)]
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
    point(g, 1, f'at {KEY} {at}')
    s = news(g, look_at(g, key))
    # At the routine's first instruction its frame is not made yet: it stops after that.
    check(s and s.why == 'break' and s.at == [(KEY, at + 2, s.at[0][2])] and s.item == key, f'stopped where the key is looked at: {s} for {s and s.item}')
    check(s.size == 200 + 20000 + 1024, 'with the stack, the heap and the flags')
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
    # it stands still for 2.5 s and more; both ends of LATE are whole seconds
    check(late <= took - 1.5, f'its clock stood still while it was stopped: {late} s in {took:.1f}')
    g.send('unpoint 1')
    check(not news(g, look_at(g, key), 1.5), 'no longer stopped there')
    g.calm()

    # Into a call.
    a = g.ask(f'item 2 remove {key} {KEY}')
    thing, look = make(g, CALLS), event(b, CALLS, 0)
    point(g, 2, f'at {CALLS} {look}')
    s = news(g, look_at(g, thing))
    check(s and s.at[0][:2] == (CALLS, look + 2), f'stopped at another look: {s}')
    g.send('unpoint 2')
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
    point(g, 3, f'at {DEVON} {use}')
    point(g, 4, f'at {DEVON} {use + 2}')
    g.on(2, True)
    s = news(g, n, 8)
    check(s and s.at[0][:2] == (DEVON, use + 2) and s.item == 2, f'stopped where Devon is talked to: {s}')
    g.send('unpoint 3')
    g.send('unpoint 4')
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
    sys.exit(main())

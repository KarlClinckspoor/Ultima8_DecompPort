"""The hands and eyes of a script that plays Ultima VIII in the port (docs/QUEST_WALKTHROUGH.md).

A Game is u8port, hidden, driven over its link (docs/LIVE-VIEW.md). What it does, it does with the mouse and the keys; only
goto and load are more than a player's hands could do. `python3 tools/quest/run.py` starts one and sends it commands.
Things are known by their number (ref), which changes each time a map is loaded: look them up after every goto.
"""
import array
import atexit
import os
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

R = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(R / 'tools'))
import livecheck

# Runs, saves, logs and pictures: not in git, they hold the game's data.
WORK = Path(os.environ.get('U8_QUEST_DIR', R / 'build/tmp/quest'))
N = 9216
CONTAINED = 8
F = []
_p = 14
for _l in (R / 'source/EUSECODE/FLAGS.unk').read_text(errors='replace').splitlines():
    _m = re.match('globalflag (\\w+)(?::(\\d+))?;', _l)
    if _m:
        w = int(_m[2] or 1)
        F.append((_m[1], _p, w))
        _p += w
FLAG = {n: (p, w) for n, p, w in F}
KEY = {'2': 3} | dict(esc=1, enter=28, space=57, i=23, z=44, b=48, s=31, c=46, m=50, tab=15, f1=59, a=30, y=21, n=49, up=256 + 72, down=256 + 80, left=256 + 75, right=256 + 77)

class State:

    def __init__(s, b):
        o = 0
        for n, t in (('x', 'H'), ('y', 'H'), ('z', 'B'), ('t', 'H'), ('f', 'B'), ('st', 'H'), ('q', 'H'), ('npc', 'B'), ('mp', 'B'), ('nx', 'H')):
            a = array.array(t)
            k = N * a.itemsize
            a.frombytes(b[o:o + k])
            o += k
            setattr(s, n, a)
        s.bits = int.from_bytes(b[-1024:], 'little')
        s.map = struct.unpack_from('<H', b, o)[0]

    def flag(s, n):
        p, w = FLAG[n]
        return s.bits >> p & (1 << w) - 1

    def there(s, r):
        return s.z[r] < 250 and s.t[r]

    def items(s, *types, at=None, within=None, inside=None):
        out = []
        for r in range(1, N):
            if s.t[r] in types and (s.st[r] & CONTAINED or s.z[r] < 250):
                c = r
                if inside is not None:
                    k = 0
                    while s.st[c] & CONTAINED and k < 20:
                        c = s.x[c]
                        k += 1
                    if c != inside or c == r:
                        continue
                elif s.st[r] & CONTAINED:
                    continue
                if at and max(abs(s.x[r] - at[0]), abs(s.y[r] - at[1])) > (within or 0):
                    continue
                out.append(r)
        if at:
            out.sort(key=lambda r: max(abs(s.x[r] - at[0]), abs(s.y[r] - at[1])))
        return out

    def desc(s, r):
        return f'#{r} {s.t[r]}:{s.f[r]} at {s.x[r]},{s.y[r]},{s.z[r]} q{s.q[r]} st{s.st[r]:x} npc{s.npc[r]}'

class Stuck(Exception):
    pass

class Game:

    def __init__(g, name, data, save=None, port=None, record=False, log=True, link=None):
        g.home = WORK / 'run' / name
        if not save == 'keep':
            subprocess.run(['rm', '-rf', str(g.home)])
        g.home.mkdir(parents=True, exist_ok=True)
        g.heard = None
        os.environ['U8PORT_LINK_TOKEN'] = 'check'
        os.environ['EXHUME_TEST_CHEATS'] = '1'
        if save and save != 'keep':
            subprocess.run(['cp', '-r', *[str(p) for p in Path(save).iterdir() if p.name in ('SAVEGAME', 'GAMEDAT')], str(g.home)], check=True)
        g.link = link or livecheck.Editor([])
        g.link.start()
        g.n = 0
        g.t0 = time.time()
        g.notes = []
        journey = g.home / f'journey-{int(time.time())}.jsonl'
        g.p = subprocess.Popen([str(port or R / 'build/u8port'), '--data', str(data), '--home', str(g.home), '--hidden',
                                '--no-audio', '--link', str(g.link.port), *(['--record'] if record else ['--journey', str(journey)])],
                               stdout=open(g.home / 'log', 'w'), stderr=subprocess.STDOUT)
        atexit.register(g.p.kill)
        while not g.link.sock:
            time.sleep(0.05)
            if g.p.poll() is not None:
                raise Stuck('no game')

    def log(g, *a):
        print(f'[{time.time() - g.t0:6.1f}]', *a, flush=True)

    def send(g, c):
        g.link.sock.sendall(c.encode() + b'\n')

    def frames(g, kinds, after):
        return [(i, k, p) for i, (k, p) in enumerate(g.link.frames[after:], after) if k in kinds]

    def ask(g, c, kind='A', secs=6):
        n = len(g.link.frames)
        g.send(c)
        end = time.time() + secs
        pre = c.split()[0]
        while time.time() < end:
            for i, k, p in g.frames(kind, n):
                t = p.decode('latin-1')
                if kind != 'A' or pre in t or (pre == 'find' and t.startswith('found')):
                    return t
            if g.p.poll() is not None:
                raise Stuck('the game ended: ' + (g.home / 'log').read_text()[-400:])
            time.sleep(0.01)
        return None

    def where(g):
        w = [p for k, p in reversed(g.link.frames[-400:]) if k == 'W']
        return [int(v) for v in w[0].split()] if w else None

    def state(g, secs=3):
        n = len(g.link.frames)
        g.send('state 1')
        end = time.time() + secs
        while time.time() < end:
            s = g.frames('S', n)
            if s:
                g.send('state 0')
                return State(s[-1][2])
            time.sleep(0.02)
            if g.p.poll() is not None:
                raise Stuck('the game ended')
        raise Stuck('no state')

    def gumps(g):
        t = g.ask('gumps', 'G')
        out = []
        for l in (t or '').splitlines():
            if l == 'modal':
                out.append(dict(kind='modal', r=[0] * 4, ref=0, s=''))
                continue
            m = re.match('(\\w+) (-?\\d+) (-?\\d+) (-?\\d+) (-?\\d+) (\\d+) (.*)', l)
            if m:
                out.append(dict(kind=m[1], r=[int(v) for v in m.groups()[1:5]], ref=int(m[6]), s=m[7].strip()))
        return out

    def mouse(g, x, y, b=0):
        g.ask(f'mouse {x} {y} {b}')

    def click(g, x, y, b=1, double=False, gap=0.12):
        g.mouse(x, y)
        time.sleep(0.12)
        for i in range(2 if double else 1):
            g.mouse(x, y, b)
            time.sleep(0.07)
            g.mouse(x, y, 0)
            time.sleep(gap if double and (not i) else 0.05)

    def key(g, k):
        c = KEY[k]
        g.ask(f'key {c} 1')
        time.sleep(0.05)
        g.ask(f'key {c} 0')
        time.sleep(0.05)

    def find(g, ref):
        t = g.ask(f'find {ref}')
        v = [int(q) for q in t.split()[1:]] if t else [0, -1, -1, 0]
        return v[1:3] if v[3] else None

    def shot(g, name='s'):
        p = WORK / f'{name}.png'
        return g.ask(f'shot {p}')

    def save(g, n, what=''):
        a = g.ask(f'save {n}')
        g.log(a, n, what)
        open(WORK / 'saves.txt', 'a').write(f'{g.home.name} {n} {g.where()[:4]} {what}\n')
        return a

    def load(g, n):
        a = g.ask(f'load {n}', secs=10)
        time.sleep(1)
        g.heard = None
        g.log(a, n, g.where())
        return a

    def new(g):
        t0 = time.time()
        keys = [(0.2, 'esc'), (2.2, 'esc'), (5.2, 'esc'), (8.2, 'esc'), (11.2, 'a'), (11.6, 'enter')]
        while keys:
            if time.time() - t0 > keys[0][0]:
                g.key(keys.pop(0)[1])
            time.sleep(0.05)

    def calm(g, secs=40, skip=True):
        """until nobody speaks, nothing is asked and the Avatar has control; returns the answers offered, if any"""
        end = time.time() + secs
        quiet = 0
        while time.time() < end:
            G = g.gumps()
            a = [x for x in G if x['kind'] == 'answer']
            w = g.where()
            for x in G:
                if x['kind'] == 'bark' and x['s'] and (x['s'] != getattr(g, 'heard', None)):
                    g.heard = x['s']
                    g.log('  "%s"' % x['s'][:110])
            if a:
                return a
            if any((x['kind'] == 'bark' for x in G)):
                quiet = 0
                b = [x for x in G if x['kind'] == 'bark'][-1]['r']
                if skip:
                    g.click(min(319, max(0, (b[0] + b[2]) // 2)), min(199, max(0, (b[1] + b[3]) // 2)))
                    time.sleep(0.3)
            elif w and w[8]:
                quiet += 1
            else:
                quiet = 0
            if quiet >= 4:
                return []
            time.sleep(0.12)
        raise Stuck('not calm: %s %s' % (g.where(), [(x['kind'], x['s'][:30]) for x in g.gumps()]))

    def say(g, *texts, secs=40):
        for t in texts:
            a = g.calm(secs)
            if not a:
                raise Stuck(f'nothing asked, wanted {t!r}')
            c = [x for x in a if x['s'].strip().lower() == t.strip().lower()] or [x for x in a if t.strip().lower() in x['s'].lower()]
            if not c:
                raise Stuck(f"{t!r} not among {[x['s'] for x in a]}")
            r = c[0]['r']
            g.log('SAY', c[0]['s'])
            before = [x['s'] for x in a]
            for k in range(4):
                g.click((r[0] + r[2]) // 2, (r[1] + r[3]) // 2)
                time.sleep(0.25)
                if [x['s'] for x in g.gumps() if x['kind'] == 'answer'] != before:
                    break
            else:
                raise Stuck('the answer was not taken')

    def goto(g, m, x, y, z, why='', secs=12, settle=0.6):
        g.calm()
        g.log(f'TELEPORT {g.where()[:4]} -> {(m, x, y, z)} {why}')
        g.notes.append((g.where()[:4], (m, x, y, z), why))
        a = g.ask(f'goto {m} {x} {y} {z}', secs=6)
        end = time.time() + secs
        while time.time() < end:
            w = g.where()
            if w[0] == m and max(abs(w[1] - x), abs(w[2] - y)) < 200:
                break
            time.sleep(0.05)
        else:
            raise Stuck(f'not there: {a} {g.where()}')
        time.sleep(settle)
        return a

    def on(g, ref, double=False, b=1):
        p = g.find(ref)
        if not p:
            raise Stuck('not on the screen: ' + g.state().desc(ref))
        g.click(*p, b=b, double=double)
        return p

    def use(g, ref):
        g.log('USE', g.state().desc(ref))
        return g.on(ref, True)

def chat(g, *prefs, end=('goodbye', 'farewell', 'bye'), most=30, secs=25, wait=20):
    """answers from prefs in turn when offered (each once), else a goodbye, else stops and says what is offered"""
    left = list(prefs) + ['hello', 'greetings']
    heard, end_wait = g.heard, time.time() + wait
    for _ in range(most):
        a = g.calm(secs)
        while not a and g.heard == heard and time.time() < end_wait:    # they may take a while to begin
            time.sleep(.5)
            a = g.calm(secs)
        if not a:
            return True
        L = [x['s'].strip().lower() for x in a]
        p = next((p for p in left if any((p.lower() in l for l in L))), None)
        if p is None:
            g.log('  (offered', [x['s'] for x in a], ')')
            p = next((e for e in end if any((e in l for l in L))), None)
        else:
            left.remove(p)
        if p is None:
            g.log('OFFERED', [x['s'] for x in a])
            return False
        g.say(p)
        time.sleep(0.3)

def meet(g, npc, why='', m=None, talk=True):
    """teleports next to an NPC, wherever their timetable has them, and double-clicks them"""
    for k, (dx, dy) in enumerate(((96, 96), (0, 128), (128, 0), (-96, 96), (96, -96), (0, -128), (-128, 0), (64, 64), (192, 192))):
        s = g.state()
        w = g.where()
        g.log('npc', s.desc(npc), 'map', s.mp[npc])
        if k == 0 and s.mp[npc] != w[0]:
            g.goto(s.mp[npc], s.x[npc] + dx, s.y[npc] + dy, s.z[npc], why)
            continue
        if max(abs(s.x[npc] - w[1]), abs(s.y[npc] - w[2])) > 260 or k > 1:
            g.goto(s.mp[npc], s.x[npc] + dx, s.y[npc] + dy, s.z[npc], why)
        if not talk:
            return
        for _ in range(4):
            p = g.find(npc)
            if p:
                g.log('TALK TO', npc)
                g.click(*p, double=True)
                time.sleep(1.2)
                if any((x['kind'] in ('bark', 'answer') for x in g.gumps())):
                    return
            time.sleep(0.4)
    g.shot()
    raise Stuck(f'npc {npc} did not answer')

def drag(g, x0, y0, x1, y1):
    g.mouse(x0, y0)
    time.sleep(0.15)
    g.mouse(x0, y0, 1)
    time.sleep(0.25)
    for i in range(1, 7):
        g.mouse(x0 + (x1 - x0) * i // 6, y0 + (y1 - y0) * i // 6, 1)
        time.sleep(0.07)
    time.sleep(0.2)
    g.mouse(x1, y1, 0)
    time.sleep(0.6)

def packgump(g, want=True, corner=None):
    """opens or closes the Avatar's pack; the box things lie in"""
    for _ in range(6):
        b = [x for x in g.gumps() if x['kind'] == 'inside' and x['ref'] == 256]
        if bool(b) == want:
            if not b:
                return None
            c = [x['r'] for x in g.gumps() if x['kind'] == 'container' and x['ref'] == 256][0]
            tx, ty = corner or (0, 98)
            if abs(c[0] - tx) + abs(c[1] - ty) > 12:
                drag(g, c[0] + 63, c[1] + 8, tx + 63, ty + 8)
                continue
            return b[0]['r']
        if want:
            g.key('i')
        else:
            c = [x['r'] for x in g.gumps() if x['kind'] == 'container' and x['ref'] == 256][0]
            g.click((c[0] + c[2]) // 2, c[1] + 8, double=True)
        time.sleep(0.6)
    raise Stuck('the pack does not open or close')

def all_at(s, types, x=None, y=None, z=None, q=None, f=None, rng=40, inside=None):
    types = [types] if isinstance(types, int) else types
    out = []
    for r in range(1, N):
        if s.t[r] not in types or (q is not None and s.q[r] & 255 != q) or (f is not None and s.f[r] != f):
            continue
        if inside is not None:
            if s.st[r] & 8 and holder(s, r) == inside:
                out.append(r)
        elif not s.st[r] & 8 and s.z[r] < 250 and (abs(s.x[r] - x) <= rng) and (abs(s.y[r] - y) <= rng) and (z is None or abs(s.z[r] - z) <= 24):
            out.append(r)
    return out

def holder(s, r):
    """what the thing is in at last: 1 the Avatar"""
    k = 0
    while s.st[r] & 8 and k < 20:
        r = s.x[r]
        k += 1
    return r

def all_carried(g, types, q=None, f=None):
    s = g.state()
    return ref_at(s, types, q=q, f=f, inside=1)

def use_open(g, ref, target):
    s = g.state()
    g.log('USE', s.desc(ref), 'ON', s.desc(target))
    if s.st[ref] & 8:
        packgump(g)
    for k in range(3):
        p = g.find(ref)
        if not p:
            g.shot()
            raise Stuck('cannot see ' + s.desc(ref))
        g.click(*p, double=True)
        end = time.time() + 3
        while time.time() < end and (not any((x['kind'] == 'target' for x in g.gumps()))):
            time.sleep(0.1)
        if any((x['kind'] == 'target' for x in g.gumps())):
            break
    else:
        g.shot()
        raise Stuck('no target asked for')
    for k in range(5):
        p = g.find(target)
        if not p:
            g.shot()
            raise Stuck('cannot see the target ' + s.desc(target))
        g.click(*p)
        time.sleep(0.8)
        if not any((x['kind'] == 'target' for x in g.gumps())):
            return
    raise Stuck('the target cursor stays')

def step(g, secs, x, y):
    g.mouse(x, y, 2)
    time.sleep(secs)
    g.mouse(x, y, 0)
    time.sleep(0.3)

def closeall(g):
    for _ in range(8):
        c = [x for x in g.gumps() if x['kind'] == 'container']
        if not c:
            return
        r = c[-1]['r']
        g.click((r[0] + r[2]) // 2, r[1] + (8 if c[-1]['ref'] == 256 else 6), double=True)
        time.sleep(0.6)
    g.shot()
    raise Stuck('gumps stay open')

def flags(g):
    s = g.state()
    return {n: s.flag(n) for n in FLAG if s.flag(n) and (not n.endswith('Schedule'))}

def ref_at(s, types, x=None, y=None, *a, **k):
    o = all_at(s, types, x, y, *a, **k)
    return sorted(o, key=lambda r: abs(s.x[r] - x) + abs(s.y[r] - y)) if x is not None else o

def bag(g, b):
    s = g.state()
    return [s.desc(r) for r in range(1, N) if s.t[r] and s.z[r] < 250 and s.st[r] & 8 and (s.x[r] == b)]

def inside(s, box):
    return [r for r in range(1, N) if s.t[r] and s.z[r] < 250 and s.st[r] & 8 and (s.x[r] == box) and (not s.st[r] & 64)]

def spot(g, s, box, r, but=0):
    """the freest place of a container's box, on the screen"""
    A = [(s.y[i] & 255, s.y[i] >> 8) for i in inside(s, box) if i != but]
    w, h = (r[2] - r[0], r[3] - r[1])
    C = [(x, y) for x in range(8, w - 5, 6) for y in range(8, h - 3, 6)]
    c = max(C, key=lambda c: (min([abs(c[0] - a[0]) + abs(c[1] - a[1]) for a in A] or [99]), -abs(c[0] - w // 2)))
    return (r[0] + c[0], r[1] + c[1])

def boxrect(g, box):
    return next((x['r'] for x in g.gumps() if x['kind'] == 'inside' and x['ref'] == box), None)

def seen(g, ref, box):
    """where a carried thing can be clicked, others moved off it if they cover it: each of them once, the nearest first
    (not the coins, 143: a pile asks how many)"""
    moved = set()
    for _ in range(16):
        p = g.find(ref)
        if p:
            return p
        s = g.state()
        r = boxrect(g, box)
        a = (s.y[ref] & 255, s.y[ref] >> 8)
        O = sorted((i for i in inside(s, box) if i != ref and i not in moved and s.t[i] != 143), key=lambda i: abs((s.y[i] & 255) - a[0]) + abs((s.y[i] >> 8) - a[1]))
        for i in O:
            q = g.find(i)
            if q:
                moved.add(i)
                # as far from it as the box allows, on the other side
                x = r[0] + 10 if a[0] > (r[2] - r[0]) // 2 else r[2] - 12
                drag(g, *q, x, r[3] - 8 - 6 * (len(moved) % 4))
                break
        else:
            break
    g.shot()
    raise Stuck('covered: ' + g.state().desc(ref))

def grab(g, ref):
    s = g.state()
    d = s.desc(ref)
    for k in range(5):
        b = packgump(g)
        p = g.find(ref)
        for c in ((192, 98), (192, 0), (0, 0)):
            if p:
                break
            b = packgump(g, corner=c)
            p = g.find(ref)
        if not p:
            g.shot()
            raise Stuck('cannot see ' + d)
        drag(g, *p, *spot(g, g.state(), 256, b))
        howmany(g)
        s = g.state()
        if holder(s, ref) == 1 and s.st[ref] & 8:
            g.log('TOOK', s.desc(ref))
            return ref
        if not s.t[ref] or s.z[ref] >= 250:
            g.log('TOOK, joined a heap:', d)
            return ref
    g.shot()
    raise Stuck('not taken ' + d + ' now ' + s.desc(ref))

def put(g, ref, box):
    packgump(g)
    for k in range(6):
        r = boxrect(g, box)
        if not r:
            g.click(*seen(g, box, 256), double=True)
            time.sleep(1)
            continue
        c = [x['r'] for x in g.gumps() if x['kind'] == 'container' and x['ref'] == box][0]
        if c[0] < 140 or c[1] > 70:
            drag(g, (c[0] + c[2]) // 2, c[3] - 14, 250, c[3] - c[1] - 14)
            continue
        s = g.state()
        p = seen(g, ref, s.x[ref])
        drag(g, *p, *spot(g, s, box, r))
        s = g.state()
        if s.st[ref] & 8 and s.x[ref] == box:
            g.log('PUT', s.desc(ref), 'in', s.desc(box))
            return
        if not s.t[ref] or s.z[ref] >= 250:
            g.log('PUT, joined a heap')
            return
    g.shot()
    raise Stuck('not put')

def useon(g, ref, target):
    s = g.state()
    if s.st[ref] & 8:
        packgump(g)
        seen(g, ref, s.x[ref])
    return use_open(g, ref, target)

def aside(g, box):
    """an open container's window to the right edge, off the pack"""
    for _ in range(3):
        c = [x['r'] for x in g.gumps() if x['kind'] == 'container' and x['ref'] == box]
        if not c or (c[0][0] >= 126 and c[0][1] <= 20) or (c[0][2] >= 314 and c[0][1] <= 20):
            return
        c = c[0]
        dx = min(318 - c[2], 150 - c[0]) if c[2] - c[0] < 168 else 0
        dy = -c[1]
        x, y = ((c[0] + c[2]) // 2, c[3] - 10)
        drag(g, x, y, x + 318 - c[2], y + dy)

def take(g, ref):
    """drags a thing into the pack, from the ground or from a container: one on the ground must be open"""
    s = g.state()
    if not s.st[ref] & 8:
        closeall(g)
    elif s.x[ref] != 256:
        box = s.x[ref]
        if not boxrect(g, box) and holder(s, box) == 1:
            packgump(g)
            g.click(*seen(g, box, s.x[box]), double=True)
            time.sleep(1)
        aside(g, box)
    return grab(g, ref)

def rest(g, periods=2):
    """sleeps on the bedroll: 4 hours a period, hit points and mana full"""
    closeall(g)
    h = g.where()[7]
    g.key('b')
    time.sleep(0.8)
    g.say(str(periods))
    time.sleep(1)
    g.calm(20)
    g.log('SLEPT', periods, 'periods; clock', h, '->', g.where()[7])

def howmany(g):
    """the game's 'how many' slider: takes them all, with its OK"""
    G = g.gumps()
    if not any((x['kind'] == 'slider' for x in G)):
        return
    r = max((x['r'] for x in G if x['kind'] == 'gump'), key=lambda r: r[0])
    g.click((r[0] + r[2]) // 2, (r[1] + r[3]) // 2)
    time.sleep(0.7)

def read(g, ref):
    """double-clicks a carried scroll; a click taken for a drag asks how many, and that is answered first"""
    for _ in range(4):
        packgump(g)
        g.click(*seen(g, ref, 256), double=True)
        time.sleep(2)
        if not any(x['kind'] == 'slider' for x in g.gumps()):
            return
        howmany(g)
    raise Stuck('the scroll does not open')

def shut(g):
    """turns an open scroll's, book's or sign's pages, a click each, until it closes"""
    for _ in range(30):
        howmany(g)
        try:
            g.state(1)
            return
        except Stuck:
            pass
        g.click(160, 100)
        time.sleep(0.5)
    raise Stuck('the page does not close')

def drop(g, ref):
    """drags a carried thing onto the ground by the Avatar, at the first place that takes it"""
    for dx, dy in ((40, 25), (60, 10), (-10, 45), (30, 45), (70, 30), (50, -20), (-50, 25), (-60, 0), (10, 60), (80, 0), (-30, 60),
                   (60, 55), (-50, -25), (20, -45)):
        packgump(g)
        p = seen(g, ref, 256)
        a = g.find(1) or [160, 90]
        x, y = a[0] + dx, a[1] + dy
        if not (0 < x < 319 and 0 < y < 199) or any(r[0] <= x <= r[2] and r[1] <= y <= r[3] for r in (b['r'] for b in g.gumps())):
            continue
        drag(g, *p, x, y)
        howmany(g)
        s = g.state()
        if not s.st[ref] & 8:
            g.log('LAID', s.desc(ref))
            return ref
    g.shot()
    raise Stuck('not laid down')

def it(g, t, f=None, x=None, y=None, q=None, rng=60, box=None):
    """the number of the thing of that shape, frame and quality at (x, y) or in the box, else of one the Avatar has: a thing's
    number is not the same in every game"""
    s = g.state()
    t, f = ([v] if isinstance(v, int) else v for v in (t, f))
    R = [r for r in range(1, N) if s.t[r] in t and s.z[r] < 250 and (f is None or s.f[r] in f) and (q is None or s.q[r] & 255 == q)]
    if x is not None:
        near = [r for r in R if not s.st[r] & 8 and max(abs(s.x[r] - x), abs(s.y[r] - y)) <= rng]
        if near:
            return min(near, key=lambda r: abs(s.x[r] - x) + abs(s.y[r] - y))
    R = [r for r in R if s.st[r] & 8]
    if box:
        R = [r for r in R if s.x[r] == box] or [r for r in R if holder(s, r) == 1]
    if x is not None:
        R = [r for r in R if holder(s, r) == 1]
    if not R:
        raise Stuck(f'no {t}:{f} here')
    return min(R, key=lambda r: holder(s, r) != 1)

def talk(g, npc, why, *prefs, tries=5, **k):
    """meets and chats; again when they only muttered"""
    for i in range(tries):
        meet(g, npc, why)
        for _ in range(12):
            if any((x['kind'] == 'answer' for x in g.gumps())):
                break
            b = [x for x in g.gumps() if x['kind'] == 'bark']
            if b:
                g.click((b[0]['r'][0] + b[0]['r'][2]) // 2, (b[0]['r'][1] + b[0]['r'][3]) // 2)
            elif _ > 4 and g.where()[8]:
                break
            time.sleep(0.4)
        else:
            pass
        if any((x['kind'] == 'answer' for x in g.gumps())):
            return chat(g, *prefs, **k)
    raise Stuck('no talk with %d' % npc)
# The world's step for each direction of the pointer, up on the screen first; and where the pointer goes for it.
DIRS = [(-1, -1), (0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0)]
AT = [(0, -1), (1, -0.5), (1, 0), (1, 0.5), (0, 1), (-1, 0.5), (-1, 0), (-1, -0.5)]

def walkto(g, x, y, tol=24, secs=6, careful=120, center=(160, 114)):
    """short straight walk with the right button held; the pointer near the screen's centre means careful steps"""
    t = time.time()
    while time.time() - t < secs:
        w = g.where()
        dx, dy = (x - w[1], y - w[2])
        if max(abs(dx), abs(dy)) <= tol:
            break
        n = max(abs(dx), abs(dy))
        u = (round(dx / n), round(dy / n))
        a = AT[DIRS.index(u)]
        k = 18 if n < careful else 45
        g.mouse(int(center[0] + a[0] * k * 1.3), int(center[1] + a[1] * k), 2)
        time.sleep(0.1)
    g.mouse(160, 60, 0)
    time.sleep(0.05)
    return g.where()

def snatch(g, m, X, Y, Z, types, x, y, why='', f=None, rng=60):
    """into a dangerous place with the pack open already, one drag, and what was taken"""
    closeall(g)
    r = packgump(g)
    p1 = spot(g, g.state(), 256, r)
    g.goto(m, X, Y, Z, why)
    s = g.state()
    O = ref_at(s, types, x, y, rng=rng, f=f)
    for k in range(4):
        p = g.find(O[0])
        if not p:
            time.sleep(0.1)
            continue
        drag(g, *p, *p1)
        howmany(g)
        s = g.state()
        if holder(s, O[0]) == 1 or s.z[O[0]] >= 250:
            g.log('TOOK', s.desc(O[0]))
            return O[0]
    g.log('NOT taken', s.desc(O[0]), g.find(O[0]), g.where())
    g.shot()

def carried(g, *a, **k):
    s = g.state()
    return [r for r in all_carried(g, *a, **k) if s.z[r] < 250]

def lay(g, ref, on, tries=6):
    """drags a carried thing onto another thing (an altar, a pentacle)"""
    for k in range(tries):
        packgump(g)
        p = seen(g, ref, 256)
        q = g.find(on)
        if not q:
            for c in ((192, 98), (192, 0), (0, 0), (0, 98)):
                packgump(g, corner=c)
                q = g.find(on)
                if q:
                    p = seen(g, ref, 256)
                    break
        if not q:
            g.shot()
            raise Stuck('cannot see what to lay it on')
        o = ((0, 0), (6, 0), (-6, 0), (0, -5), (0, 5), (10, 4))[k]
        drag(g, *p, q[0] + o[0], q[1] + o[1])
        s = g.state()
        if not s.st[ref] & 8:
            g.log('LAID', s.desc(ref), 'on', s.desc(on))
            return ref
    g.shot()
    raise Stuck('not laid')

def jump(g, d, near=0, secs=3.5, at=None):
    """a jump: both buttons, the pointer in direction d (0 = up on the screen) or at a point; returns the way"""
    a = AT[d]
    k = (18, 45)[not near]
    x, y = at or (int(160 + a[0] * k * 1.3), int(114 + a[1] * k * 1.3))
    w0 = g.where()[1:4]
    T = []
    for i in range(3):
        g.mouse(x, y, 0)
        time.sleep(0.1)
        g.mouse(x, y, 3)
        time.sleep(0.2)
        g.mouse(x, y, 0)
        t = time.time()
        while time.time() - t < secs:
            w = g.where()[1:4]
            if not T or T[-1] != w:
                T.append(w)
            time.sleep(0.08)
        if g.where()[1:4] != w0:
            break
    g.log('JUMP', d, near, at, w0, '->', g.where()[1:4])
    return T

def jumpto(g, x, y, z=None, secs=3):
    """a jump aimed at a place on the screen, as a player clicks it"""
    w = g.where()
    dz = (z if z is not None else w[3]) - w[3]
    dx, dy = (x - w[1], y - w[2])
    T = jump(g, 0, at=(int(160 + (dx - dy) / 4), int(118 + (dx + dy) / 8 - dz)), secs=secs)
    g.log('  wanted', x, y, 'cells', round(max(abs(dx), abs(dy)) / 32, 1), 'STR', None)
    return T

def cast(g, f, wait=3, types=396):
    F = g.carried(types, f=f)[0]
    g.packgump()
    g.click(*seen(g, F, 256), double=True)
    time.sleep(wait)
    g.calm(15)
    g.closeall()
    g.log('CAST', types, f, g.where()[1:4])

def train(g, secs=60):
    """swings at the air in combat mode: practice, as a player can do anywhere"""
    a = g.find(1)
    g.mouse(*a)
    g.click(*a, b=2, double=True)
    time.sleep(0.8)
    t = time.time()
    n = 0
    while time.time() - t < secs:
        g.click(160, 60, double=True, gap=0.08)
        n += 1
        time.sleep(0.12)
    a = g.find(1)
    g.click(*a, b=2, double=True)
    time.sleep(0.8)
    return n

def charge(g, F):
    """a silver focus laid on the Altar of Focus, and taken back charged"""
    g.goto(37, 18560, 18600, 56, 'the Altar of Focus')
    s = g.state()
    A = ref_at(s, 206, 18438, 18474, rng=60)[0]
    f0 = s.f[F]
    for dx, dy in ((0, -14), (4, -17), (-6, -12), (8, -10)):
        g.packgump()
        p = seen(g, F, 256)
        q = g.find(A)
        drag(g, *p, q[0] + dx, q[1] + dy)
        s = g.state()
        if not s.st[F] & 8 and s.z[F] > 72:
            break
        if not s.st[F] & 8:
            g.closeall()
            g.take(F)
    g.closeall()
    t = time.time()
    while time.time() - t < 16:
        time.sleep(0.5)
        s = g.state()
        if s.f[F] != f0 and g.where()[8]:
            break
    g.log('CHARGED', s.desc(F))
    g.take(F)
    g.closeall()

def until(g, a, b):
    """sleeps until the hour is in a..b-1"""
    for _ in range(7):
        h = g.where()[7] // 900 % 24
        if a <= h < b:
            return h
        g.rest(1)

def place(g, ref, X, Y, Z, tol=16, side=None):
    """puts a thing on the ground at a world place: drags it there, looks where it lies, corrects"""
    s = g.state()
    d = s.desc(ref)
    ex = ey = 0
    for k in range(9):
        s = g.state()
        if not s.st[ref] & 8 and max(abs(s.x[ref] - X), abs(s.y[ref] - Y)) <= tol and (abs(s.z[ref] - Z) <= 8):
            g.log('PLACED', s.desc(ref), 'off', s.x[ref] - X, s.y[ref] - Y)
            return ref
        o = ((100, -60), (-60, 100), (110, -20), (-20, 110))[(k // 3 + (side or 0)) % 4]
        w = g.where()
        if k % 3 == 0 and max(abs(w[1] - X - o[0]), abs(w[2] - Y - o[1])) > 20:
            closeall(g)
            g.ask(f'goto {w[0]} {X + o[0]} {Y + o[1]} {Z}')
            time.sleep(0.35)
        w = g.where()
        s = g.state()
        if s.st[ref] & 8:
            packgump(g)
            p = seen(g, ref, 256)
        else:
            closeall(g)
            p = g.find(ref)
            if not p:
                continue
        dx, dy = (X + ex - w[1], Y + ey - w[2])
        q = (int(160 + (dx - dy) / 4), int(118 + (dx + dy) / 8 - (Z - w[3])))
        if not s.st[ref] & 8:
            a, b = (X - s.x[ref], Y - s.y[ref])
            q = (round(p[0] + (a - b) / 4), round(p[1] + (a + b) / 8))
        if s.st[ref] & 8 and q[0] < 130 and (q[1] > 95):
            packgump(g, corner=(192, 98))
            p = seen(g, ref, 256)
        drag(g, *p, *q)
        s = g.state()
        if not s.st[ref] & 8:
            ex += X - s.x[ref]
            ey += Y - s.y[ref]
            ex = max(-90, min(90, ex))
            ey = max(-90, min(90, ey))
    g.shot()
    raise Stuck('not placed ' + d + ' now ' + g.state().desc(ref))

def quick(g, m, t, x, y, z, ox=70, oy=60, home=(14, 15615, 2700, 8), why='quick'):
    """pack open beforehand, go, one drag, away again: for places where something hatches"""
    for k in range(3):
        r = g.packgump()
        s = g.state()
        q = spot(g, s, 256, r)
        g.goto(m, x + ox, y + oy, z, why, settle=0.3)
        s = g.state()
        R = ref_at(s, t, x, y, rng=50)
        p = g.find(R[0]) if R else None
        if p:
            drag(g, *p, *q)
        a = g.ask('goto %d %d %d %d' % home)    # away first, a look afterwards
        time.sleep(0.4)
        s = g.state()
        ok = R and s.st[R[0]] & 8 and holder(s, R[0]) == 1
        g.log('QUICK', 'got' if ok else 'missed', t, p, a)
        if not g.where()[8]:
            raise Stuck('dead?')
        if ok:
            return R[0]
        ox, oy = (-60, 90) if k == 0 else (100, -40)

def dress(g, refs):
    """arms and armour from the pack onto the figure"""
    g.closeall()
    g.packgump(corner=(170, 98))
    if not any((x['kind'] == 'inside' and x['ref'] == 1 for x in g.gumps())):
        g.key('z')
        time.sleep(1)
    for r in refs:
        p = seen(g, r, 256)
        if p:
            drag(g, *p, 46, 60)
            time.sleep(0.3)
        g.log('WEAR', g.state().desc(r))
    g.shot()
    g.closeall()

def unwear(g, r):
    g.closeall()
    g.packgump(corner=(170, 98))
    g.key('z')
    time.sleep(1)
    p = seen(g, r, 1)
    drag(g, *p, 232, 155)
    time.sleep(0.3)
    g.log('OFF', g.state().desc(r))
    g.closeall()

def drink(g, f):
    R = g.carried(766, f=f)
    if not R:
        return False
    g.packgump()
    p = seen(g, R[0], 256)
    g.click(*p, double=True)
    time.sleep(0.5)
    g.closeall()
    g.log('DRINK', f)
    return True

def hits(g, npc=1):
    """hit points, and whether blows do nothing now"""
    a = (g.ask(f'hits {npc}') or '').split()
    return (int(a[2]), a[3] == '1') if len(a) == 4 else (255, False)

def fight(g, npc, secs=40, shots=0, flee=0):
    """FLEE: he stops with no more hit points than this, unless a potion guards him, and the answer is 'hurt'"""
    a = g.find(1)
    g.click(*a, b=2, double=True)
    time.sleep(0.6)
    t = time.time()
    why = 'time'
    lt = 0
    n = 0
    while time.time() - t < secs:
        s = g.state()
        w = g.where()
        d = (s.x[npc] - w[1], s.y[npc] - w[2])
        p = g.find(npc)
        if s.st[npc] & 2048 or not s.t[npc] or flee and hits(g, npc)[0] == 0:
            why = 'down'
            break
        if s.st[1] & 2048:
            why = 'dead'
            break
        if flee:
            hp, guarded = hits(g)
            if not hp:
                why = 'dead'
                break
            if hp <= flee and not guarded:
                why = 'hurt'
                break
        if not p:
            time.sleep(0.2)
            continue
        if max(map(abs, d)) > 90:
            g.mouse(*p, 2)
            time.sleep(0.3)
            g.mouse(*p, 0)
        else:
            if flee:        # a swing goes where the mouse is from him, in eight steps: a click on a raised arm goes past
                k = 60 / max(map(abs, d))
                p = (round(160 + (d[0] - d[1]) * k), round(114 + (d[0] + d[1]) * k / 2))
            g.click(*p, double=True, gap=0.07)
            n += 1
            time.sleep(0.15)
        if n in (6, 12) and shots:
            g.shot('f%d' % n)
        if time.time() - lt > 4:
            lt = time.time()
            g.log('  fight', s.desc(npc), 'dist', d, 'swings', n, 'hits', hits(g), hits(g, npc))
    s = g.state()
    g.log('FIGHT', why, s.desc(npc), 'swings', n, round(time.time() - t, 1))
    return why

def bind(g, piece, shape, go, why, maxwait=60, boxwait=1.0):
    """pack open, go to a Titan, and the moment the Avatar may act: piece on the Titan"""
    T = g.carried(442, f=piece)[0]
    g.packgump()
    g.goto(*go, why)
    t = time.time()
    time.sleep(boxwait)
    said = set()

    def hear():
        for x in g.gumps():
            if x['s'] and x['s'] not in said:
                said.add(x['s'])
                g.log('  ', x['s'])

    def titan():
        s = g.state()
        L = [r for r in range(1, N) if s.t[r] == shape and s.z[r] < 250]
        return L[0] if L else None
    while time.time() - t < maxwait:
        hear()
        if g.where()[8] and titan() and (g.state().f[titan()] or shape in (385,)):
            break
        time.sleep(0.1)
    P = titan()
    g.log('FREE after', round(time.time() - t, 1), g.where(), g.state().desc(P) if P else None)
    for k in range(4):
        p = g.find(T) if boxrect(g, 256) else None
        if not p:
            packgump(g)
            p = seen(g, T, 256)
        g.click(*p, double=True)
        e = time.time() + 1.5
        while time.time() < e and (not any((x['kind'] == 'target' for x in g.gumps()))):
            time.sleep(0.05)
        P = titan()
        q = g.find(P) if P else None
        g.log('AIM', p, q)
        if q:
            g.click(*q)
            time.sleep(0.5)
        if g.state().t[T] == 793 or not g.where()[8]:
            break
    t = time.time()
    g.shot('s2')
    while time.time() - t < 50:
        hear()
        if g.where()[0] == 43 and g.where()[8]:
            break
        time.sleep(0.3)
    time.sleep(1.5)
    g.log(g.where(), g.state().desc(T))
    return g.where()[0] == 43


for _f in (chat, meet, drag, packgump, all_carried, use_open, step, closeall, flags,
           bag, spot, boxrect, seen, grab, put, useon, aside, take,
           rest, howmany, read, shut, it, drop, talk, walkto, snatch, carried, lay,
           jump, jumpto, cast, train, charge, until, place, quick, dress,
           unwear, drink, fight, bind):
    setattr(Game, _f.__name__, _f)

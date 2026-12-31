#!/usr/bin/env python3
"""Make a replay session by playing it in the port: a script that sees the game's state (tools/quest/play.py) sends
real keys and mouse moves, and the port records them. DOS then replays the recording and has the last word
(rp.py golden), as for one made in DOS.

    python3 tools/replay/live.py NAME [--port EXE] [--keep]     to tests/replay/NAME.rec (with --keep: only to build/live)
    python3 tools/replay/live.py --list

U8_GAMEDATA is the English game's folder; a session that starts from a made save (sessions.toml) needs what
`rp.py golden` left of the session it is made from. Only the keyboard and the mouse act on the game: everything the script
asks through the link (state, find, gumps) only looks. A teleport is a key of the replay builds, no keyboard's, with its place
in the recording (source/U8/WORLD.C, goTo), so DOS does it too; menu_teleport types it into the game's own cheat menu.
"""
import argparse, os, shutil, subprocess, sys, time, tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / 'build' / 'live'
os.environ['U8_QUEST_DIR'] = str(WORK)
sys.path.insert(0, str(ROOT / 'tools' / 'quest'))
import play                                                          # noqa: E402
from play import Stuck, seen, drag, boxrect, spot                    # noqa: E402

SESSIONS = {}
DIGIT = {c: i for i, c in enumerate('1234567890', 2)}
CTRL, ALT, SHIFT = 29, 56, 42
F7, F8, F9 = 65, 66, 67
DOORS = (68, 69, 340, 342)


def session(fn):
    SESSIONS[fn.__name__.replace('_', '-')] = fn
    return fn


class Rec(play.Game):
    cheating = False

    def press(g, code, down):
        play.Game.ask(g, f'key {code} {int(down)}')

    def tap(g, code):
        g.press(code, 1); time.sleep(.06); g.press(code, 0); time.sleep(.1)

    def ask(g, c, kind='A', secs=6):
        """the link's own ways to change the game are not input, so a replay would not have them"""
        w = c.split()
        if w[0] == 'goto':
            return g.teleport(*map(int, w[1:]))
        assert w[0] in ('key', 'mouse', 'find', 'hits', 'shot', 'gumps', 'state'), c
        return play.Game.ask(g, c, kind, secs)

    def shot(g, name='s'):
        return play.Game.ask(g, f'shot {WORK / (g.home.name + "-" + name)}.png')

    def cheats(g):
        g.key('esc'); time.sleep(1)
        for c in (CTRL, ALT, SHIFT): g.press(c, 1)
        g.mouse(0, 0, 1); time.sleep(.1)
        for _ in range(16):
            g.mouse(0, 0, 3); time.sleep(.05); g.mouse(0, 0, 1); time.sleep(.05)
        g.mouse(0, 0, 0)
        for c in (SHIFT, ALT, CTRL): g.press(c, 0)
        g.key('esc'); time.sleep(1)
        g.cheating = True

    def teleport(g, m, x, y, z, then=None):
        """at once, by the key; THEN is called just before"""
        if then: then(); time.sleep(.1)
        n = len(g.link.frames)
        r = play.Game.ask(g, f'goto {m} {x} {y} {z}')
        if not r or not r.startswith('done'): g.log('teleport:', r); return None
        end = time.time() + 4
        while time.time() < end:
            for _, _, p in g.frames('W', n):
                w = [int(v) for v in p.split()]
                if w[0] == m and max(abs(w[1] - x), abs(w[2] - y)) < 200: return 'done'
            time.sleep(.02)
        return None

    def menu_teleport(g, m, x, y, z, then=None):
        """the cheat menu's Teleport, To Location"""
        if not g.cheating: g.cheats()
        g.mouse(160, 100); g.tap(F9); time.sleep(1)
        g.mouse(140, 4); time.sleep(.2); g.mouse(140, 4, 1); time.sleep(.4)
        for py in (12, 20, 28): g.mouse(136, py, 1); time.sleep(.2)
        g.mouse(136, 28, 0); time.sleep(.7)
        for i, v in enumerate((x, y, z, m)):
            for ch in str(v): g.tap(DIGIT[ch])
            if then and i == 3: then(); time.sleep(.1)
            g.tap(28); time.sleep(0 if then else .2)
        time.sleep(1.2)
        if 'modal' in g.kinds(): g.key('esc'); time.sleep(1)
        return 'typed'

    def goto(g, m, x, y, z, why='', secs=12):
        g.calm(); g.log('TELEPORT', (m, x, y, z), why)
        for k in range(3):
            g.teleport(m, x, y, z); time.sleep(.6)
            w = g.where()
            if w[0] == m and max(abs(w[1] - x), abs(w[2] - y)) < 200: return
        g.shot(); raise Stuck(f'not there: {w}')

    def begin(g):
        """a new game up to the end of Devon's first words"""
        g.new(); g.until_asked(25); g.chat('goodbye'); g.calm()

    def resume(g):
        """the made save: past the introduction, then F8"""
        time.sleep(1)
        for _ in range(6): g.key('esc'); time.sleep(1.2)
        for _ in range(8):
            if g.where() and g.where()[8] and not g.gumps(): break
            g.key('esc'); time.sleep(1)
        g.tap(F8); time.sleep(3); g.calm()

    def until_asked(g, secs):
        end = time.time() + secs
        while time.time() < end:
            if any(x['kind'] == 'answer' for x in g.gumps()): return
            time.sleep(.2)
        raise Stuck('nobody asks')

    def stop(g):
        time.sleep(1); g.press(SHIFT, 1); time.sleep(.1); g.press(F9, 1)
        try: g.p.wait(10)
        except subprocess.TimeoutExpired: g.p.kill(); raise Stuck('the recording did not stop')

    def kinds(g): return [x['kind'] for x in g.gumps()]

    def pages(g, name, most=30):
        """a click a page, until the page has gone"""
        for n in range(1, most):
            g.click(160, 100); time.sleep(.8)
            if not any(k in ('gump', 'modal') for k in g.kinds()):
                g.log(name, n, 'clicks'); return n
        g.shot(); raise Stuck(name + ' does not close')

    def split(g, part):
        """the slider that asks how many: its bar clicked at PART of its length, then OK"""
        time.sleep(.6); G = g.gumps(); g.shot('slider')
        if not any(x['kind'] == 'slider' for x in G): g.log('no slider', G); return
        b = next(x['r'] for x in G if x['kind'] == 'slider'); g.log('slider', G)
        g.click(int(b[0] + (b[2] - b[0]) * part), (b[1] + b[3]) // 2); time.sleep(.5)
        g.howmany(); time.sleep(.5)

    def through(g, x, y, m):
        """walks toward a place until the map is M"""
        t = time.time()
        while g.where()[0] != m:
            if time.time() - t > 15: raise Stuck('no way through')
            g.walkto(x, y, secs=.6)
        time.sleep(2.5); g.calm(); g.log('through to', g.where()[:4])

    def reply(g):
        """whoever stops him gets an answer, the last one offered, until they have nothing more to ask"""
        for _ in range(12):
            a = g.calm(8)
            if not a: return
            g.log('asked', [x['s'] for x in a]); g.say(a[-1]['s'])
        raise Stuck('no end of questions')

    def walk_way(g, name):
        """a way of walks.txt, on foot: from turn to turn, over the passages' eggs; a door in the way is opened, and where he is
        stuck he tries from a step aside"""
        way, on = [], False
        for line in (Path(__file__).with_name('walks.txt')).read_text().splitlines():
            if line[0] == '=': on = line.split()[1].rstrip(':') == name
            elif on and line[0] != '#':
                x, y, z, m = map(int, line.split(','))
                if way and way[-1][3] == m:                 # in pieces: he strays from a long straight
                    a, b = way[-1][:2]; n = max(abs(x - a), abs(y - b)) // 256
                    way += [(a + (x - a) * i // (n + 1), b + (y - b) * i // (n + 1), z, m) for i in range(1, n + 1)]
                way.append((x, y, z, m))
        eggs = [tuple(map(int, l.split())) for l in (ROOT / 'tools/quest/passages.txt').read_text().splitlines() if l[0] != '#']
        rows, k, best = 0, 0, -1
        while k < len(way):
            x, y, _, m = way[k]; w = g.where()
            if w[9]: raise Stuck('dead on the way')
            if w[0] != m:                                   # the egg nearest to him that leads there
                e = min((p for p in eggs if p[0] == w[0] and p[6] == m), key=lambda p: abs(p[4] - w[1]) + abs(p[5] - w[2]))
                g.through(e[4], e[5], m); w = g.where()
                while k + 1 < len(way) and way[k + 1][3] == m and max(abs(way[k + 1][i] - w[i + 1]) for i in (0, 1)) < max(abs(way[k][i] - w[i + 1]) for i in (0, 1)): k += 1
                continue
            g.walkto(x, y, tol=20, secs=max(3, max(abs(w[1] - x), abs(w[2] - y)) / 90)); g.reply(); v = g.where()
            if v[0] == m and max(abs(v[1] - x), abs(v[2] - y)) <= 28: rows = rows if k <= best else 0; best = max(best, k); k += 1; continue
            if v[0] != m: k += 1; continue
            near = [i for i in range(k + 1, min(k + 5, len(way))) if way[i][3] == v[0] and max(abs(v[1] - way[i][0]), abs(v[2] - way[i][1])) <= 48]
            if near: k = near[-1] + 1; rows = 0; continue       # past a corner that he could not stand on
            if max(abs(v[1] - w[1]), abs(v[2] - w[2])) > 64: continue
            rows += 1; g.log('stuck', rows, v[:4], 'to', way[k])
            if rows > 9: g.shot(); raise Stuck(f'the way ends at {v[:4]}, before {way[k]}')
            s = g.state()
            doors = [r for r in range(256, play.N) if s.t[r] and s.z[r] < 250 and not s.st[r] & 8 and max(abs(s.x[r] - v[1]), abs(s.y[r] - v[2])) < 220 and s.t[r] in DOORS]
            if doors and rows < 4: g.use(min(doors, key=lambda r: abs(s.x[r] - v[1]) + abs(s.y[r] - v[2]))); time.sleep(1.5); g.calm(6)
            else:
                dx, dy = x - v[1], y - v[2]; n = max(abs(dx), abs(dy), 1); far = 60 * (rows + 1) // 2 * (1 if rows % 2 else -1)
                g.walkto(v[1] - dy * far // n, v[2] + dx * far // n, secs=1 + rows / 4)      # square to the way, farther each time
        g.log('walked', name, g.where()[:4])

    def gone(g):
        s = g.state(8); return bool(s.st[1] & 2048) or not g.where()[8]

    def aim(g, ref):
        end = time.time() + 1.5
        while time.time() < end and 'target' not in g.kinds(): time.sleep(.05)
        if 'target' in g.kinds():
            p = ref and g.find(ref) or (215, 125); g.click(*p)

    def focus(g, kind, f, target):
        r = g.mine(kind, f)[0]; g.log('focus', g.state().desc(r)); g.open_carried(r, .3); g.aim(target); time.sleep(1.2)
        g.shot(f'focus{kind}-{f}'); time.sleep(2.5); g.calm(15); g.closeall()

    def face_up(g):
        g.mouse(160, 96, 2); time.sleep(.3); g.mouse(160, 60, 0); time.sleep(.5)

    def face_right_up(g):
        g.mouse(190, 90, 2); time.sleep(.3); g.mouse(160, 60, 0); time.sleep(.5)

    def mine(g, kind, f=None): return g.carried(kind, f=f)

    def open_carried(g, r, wait=1.2):
        g.packgump(); g.click(*seen(g, r, 256), double=True); time.sleep(wait)


@session
def pages(g):
    """a book turned page by page, a scroll and a plaque read, each closed with single clicks"""
    g.resume()
    for t in (613, 159):
        r = g.mine(t)[0]; g.open_carried(r); g.shot(f'p{t}'); g.pages(f'type {t}'); g.closeall()
    g.goto(12, 14335, 18500, 56); s = g.state()
    P = [r for r in range(1, play.N) if s.t[r] in (599, 614) and s.z[r] < 250 and g.find(r)]
    g.log('plaques', [s.desc(r) for r in P]); g.use(P[0]); time.sleep(1.2); g.shot('plaque'); g.pages('plaque')


@session
def things(g):
    """a stack divided with the slider, the status window, a bag filled, moved and emptied, a potion drunk"""
    g.resume(); g.packgump(); g.shot('pack')
    for t in (143, 395):                                # part of the stack onto the ground, and the rest later
        r = g.mine(t)[0]; p = seen(g, r, 256); a = g.find(1)
        drag(g, *p, a[0] + 45, a[1] + 28); g.split(.3)
        g.log(t, g.kinds()); g.packgump()
    g.shot('split'); g.closeall()
    g.key('z'); time.sleep(1.5); g.shot('status'); g.closeall()
    bag = g.mine(637)[0]
    for r in g.mine((579, 592))[:2]: g.put(r, bag)
    g.log('in the bag', g.bag(bag)); g.packgump()
    p = seen(g, bag, 256); drag(g, *p, p[0] + 24, p[1] - 12); time.sleep(.5)
    for _ in range(4):
        g.open_carried(bag)
        if boxrect(g, bag): break
    g.shot('bag')
    first = next(r for r in g.mine((579, 592)) if g.state().x[r] == bag)
    drag(g, *seen(g, first, bag), *spot(g, g.state(), 256, boxrect(g, 256))); time.sleep(.6)
    g.log('taken out', g.bag(bag)); g.closeall(); g.drink(1); time.sleep(1.5)


@session
def door(g):
    """out of Tenebrae's gate, whose egg leads to another map, and back in"""
    g.begin()
    g.goto(40, 14600, 3290, 48); g.through(15600, 3298, 41); g.shot('east')
    g.through(12300, 3327, 40)


@session
def death(g):
    """the Avatar killed by a ghoul, the quick save loaded from there, then drowned in deep water"""
    g.resume(); g.goto(4, 14523, 23739, 48)
    t = time.time()
    while time.time() - t < 60 and not g.gone(): time.sleep(.5)
    g.log('killed after', round(time.time() - t), g.kinds()); time.sleep(8); g.shot('dead')
    for _ in range(4):
        g.click(160, 100); time.sleep(1.5)
        g.log(g.kinds())
    g.shot('after'); g.key('esc'); time.sleep(1); g.tap(F8); time.sleep(4); g.cheating = False; g.calm()
    g.goto(3, 14600, 5950, 8); g.teleport(3, 14700, 6850, 8)          # deep water
    time.sleep(6); g.log('drowned', g.gone(), g.where()); g.shot('drowned'); g.click(160, 100); time.sleep(2)


@session
def explosions(g):
    """two kinds of flask used beside the Avatar; the second blows him to pieces"""
    g.resume(); g.goto(3, 14600, 5950, 8)
    for t in (592, 579):
        g.open_carried(g.mine(t)[0], .6); g.log(t, g.kinds())
        if 'target' in g.kinds(): g.click(215, 125)
        for k in range(5): g.shot(f'boom{t}-{k}'); time.sleep(1.2)
        if g.gone(): g.log('dead by', t); break
        g.closeall()
    time.sleep(4); g.click(160, 100); time.sleep(2)


@session
def missiles(g):
    """darts thrown, the game's one missile weapon: at the ground, at a barrel and at a person"""
    g.resume(); g.goto(3, 14600, 5950, 8)
    for k, at in enumerate(((230, 70), (100, 60), None)):
        D = g.mine(123)
        if not D: break
        g.open_carried(D[0], .3); g.log(g.kinds())
        if 'target' in g.kinds(): g.click(*(at or g.find(near_person(g)) or (120, 70)))
        time.sleep(.4); g.shot(f'dart{k}'); time.sleep(1.5); g.closeall()


def near_person(g):
    s = g.state(); w = g.where()
    return min((r for r in range(2, 256) if s.t[r] and s.z[r] < 250 and g.find(r)), key=lambda r: abs(s.x[r] - w[1]) + abs(s.y[r] - w[2]))


@session
def casts(g):
    """a cast of each school with its own things: Open Ground from the bag, air foci, fire foci, scrolls"""
    g.resume()
    g.goto(6, 7850, 19700, 8, 'the rock wall')
    bag = g.mine(637)[0]
    for r in g.mine(395): g.put(r, bag)
    g.closeall(); g.useon(g.mine(232)[0], bag); g.calm(15)
    g.log('talismans', g.bag(bag)); g.open_carried(bag)
    g.click(*g.find(g.mine(746)[0]), double=True); time.sleep(3); g.calm(20); g.shot('ground'); g.closeall()
    for f in (9, 13): g.focus(396, f, 1)
    for f in (3, 12): g.focus(397, f, None)
    for r in g.mine(827)[:3]:
        g.open_carried(r); g.shot(f'scroll{r}')
        if 'gump' in g.kinds(): g.pages('scroll')
        g.aim(None); time.sleep(3); g.calm(15); g.closeall()


@session
def ending(g):
    """the five stones set on their plates, the black gate walked into, the ending; then the quotes from the menu"""
    g.resume(); g.goto(43, 16350, 16850, 24, 'the plates'); g.tap(25)       # P, the cheats' immortal Avatar: his double waits at the gate
    through_the_gate(g)
    g.tap(DIGIT['7']); time.sleep(10); g.shot('quotes'); g.key('esc'); menu(g, 'quotes', 60)


def through_the_gate(g):
    s = g.state()
    plate = {s.q[r]: r for r in range(1, play.N) if s.t[r] == 686 and s.z[r] < 250}
    stone = {s.f[r]: r for r in g.mine(793)}; g.log(plate, stone)
    for f in (0, 3, 4, 2, 1):
        if f == 1: g.drink(5)
        s = g.state(); p = plate[f + 1]
        for side in range(4):                            # its last try may be the one that did it: looked at again
            try: g.place(stone[f], s.x[p] - 6, s.y[p] - 6, 24, tol=18, side=side); break
            except Stuck as e: g.log(e)
            if g.state().t[stone[f]] != 793: break       # the gate has taken them
        g.closeall(); time.sleep(.5)
    t = time.time(); inside = False
    while time.time() - t < 60 and not inside:
        try: s = g.state(1)
        except Stuck: break
        w = g.where(); inside = s.flag('yojustchill')
        G = [r for r in range(1, play.N) if s.t[r] == 685 and s.z[r] < 250]
        if G and s.f[G[0]] > 22 and w[8]:                # open: before that it throws him back
            dx, dy = 16177 - w[1] - 48, 16656 - w[2] - 48
            g.mouse(int(max(4, min(315, 160 + (dx - dy) / 4))), int(max(4, min(195, 114 + (dx + dy) / 8))), 2)
        else: g.mouse(160, 100, 0)
        time.sleep(.1)
    g.mouse(160, 100, 0); g.log('in the gate', inside, g.where()); g.shot('gate')
    if not inside: raise Stuck('not in the gate')
    menu(g, 'ending', 300)                              # the first time it cannot be skipped


def menu(g, what, secs):
    t = time.time(); k = 0
    while 'modal' not in g.kinds():
        if time.time() - t > secs: raise Stuck('no menu after ' + what)
        time.sleep(3); k += 1
        if k % 5 == 0: g.shot(f'{what}{k}'); g.key('esc') if k > 28 else None          # by then the credits run, which can be
    time.sleep(2); g.log(what, round(time.time() - t), 's'); g.shot(what + '-menu')


TITANS = (('pyros', 4, 109, (13567, 15295), (44, 23950, 15300, 48), 1.0), ('stratos', 3, 385, (14770, 19166), (46, 14850, 3470, 176), .6),
          ('hydros', 2, 80, (14764, 14036), (45, 7154, 12760, 32), 1.5), ('lithos', 1, 433, (18678, 15266), (47, 2790, 14600, 56), 2))


@session
def blackrock(g):
    """the pieces laid down and the tip used, the four Titans bound, the pieces joined, the stones set, through the gate to the ending"""
    g.resume(); g.goto(3, 14600, 5950, 8, 'clear ground'); g.tap(25)       # P, as in ending
    X, Y = 14428, 5900; P = {g.state().f[r]: r for r in g.mine(442)}
    for i, (dx, dy) in enumerate(((0, 0), (64, 0), (0, 64), (-64, 0), (0, -64))): g.place(P[i], X + dx, Y + dy, 8, tol=70)
    g.closeall(); s = g.state(); g.goto(3, s.x[P[0]] + 82, s.y[P[0]] + 150, 8, 'beside them'); g.shot('laid')
    g.click(*g.find(P[0]), double=True); t = time.time()
    while g.where()[0] == 3 or not g.where()[8]:
        if time.time() - t > 40: g.shot(); raise Stuck('not in the Ether')
        time.sleep(.3)
    time.sleep(2); g.log('in the Ether', g.where(), [g.state().desc(r) for r in g.mine(442)]); g.shot('ether')
    for name, piece, shape, pad, at, wait in TITANS:
        g.calm(); g.log('the pad to', name); g.teleport(43, *pad, 16); time.sleep(4)       # it sends him on at once
        if g.where()[0] != at[0]: g.shot(); raise Stuck(f'no pad: {g.where()}')
        if not g.bind(piece, shape, at, name, boxwait=wait): g.shot(); raise Stuck(name)
        g.calm(10); g.closeall(); g.shot(name); g.log(name, 'bound', [g.state().desc(r) for r in g.mine(793)])
    tip = g.mine(442)[0]; g.open_carried(tip, 1); g.click(*g.find(1)); time.sleep(8); g.calm(10); g.closeall(); g.shot('joined')
    g.log('joined', g.state().desc(tip))
    if g.state().t[tip] != 793: raise Stuck('not joined')
    g.goto(43, 16350, 16850, 24, 'the plates'); through_the_gate(g)


@session
def mushroom(g):
    """bad mushrooms eaten until the colours turn, and what follows until they are right again"""
    g.resume(); colours = lambda: g.state().flag('shroomPaletteEffectsActive')
    for r in g.mine(465):
        g.open_carried(r, 1); g.log('ate', g.state().desc(1), colours())
        if colours(): break
    else: raise Stuck('all of them were good')
    g.closeall(); t = time.time(); k = 0
    while colours():
        if time.time() - t > 150: raise Stuck('it does not wear off')
        g.shot(f'c{k % 24}'); k += 1; time.sleep(1.5)
    g.log('over after', round(time.time() - t), 's'); time.sleep(2); g.shot('over')


LEDGE = (12, 16959, 20927, 8)             # a step 48 high, up the screen and to its upper right


@session
def ledge(g):
    """a climb; then a fall beside the same ledge with the right button held, which catches hold of it"""
    g.begin(); g.goto(*LEDGE); g.face_up(); g.jump(0, secs=2.2); g.log('climbed', g.where())
    for k in range(6):
        g.goto(*LEDGE); g.face_right_up()
        g.teleport(12, 16959, 20927, 106, then=lambda: g.mouse(190, 90, 2)); w = g.where(); g.shot('ledge')
        if 8 < w[3] < 40: break
        g.mouse(160, 60, 0); time.sleep(2)
    else: raise Stuck('no catch')
    g.log('hangs', w, g.state().desc(1)); g.mouse(190, 90, 3); time.sleep(.3); g.mouse(190, 90, 2); time.sleep(1.5); g.shot('up')
    g.log('then', g.where()); g.mouse(160, 60, 0); time.sleep(1.5); g.log('at', g.where(), g.state().desc(1))


@session
def busy_saves(g):
    """quick saves in the middle of a fight, of a cast and of a climb, each loaded again"""
    g.resume()
    def again(what):
        g.tap(F7); time.sleep(2.5); g.shot(what); time.sleep(1.5); g.tap(F8); time.sleep(4); g.log(what, g.where(), g.state().desc(1))
    g.goto(4, 14523, 23739, 48); time.sleep(3); a = g.find(1); g.click(*a, b=2, double=True); time.sleep(.5)
    for _ in range(4): g.click(160, 60, double=True, gap=.08); time.sleep(.15)
    again('fight')
    g.goto(3, 14600, 5950, 8); r = [x for x in g.mine(396, 9)][0]
    g.packgump(); g.click(*seen(g, r, 256), double=True); time.sleep(.7)
    if 'target' in g.kinds(): g.click(*g.find(1)); time.sleep(.4)
    again('cast'); g.calm(15); g.closeall()
    g.goto(*LEDGE); g.face_up(); g.mouse(160, 96, 3); time.sleep(.2); g.mouse(160, 96, 0); time.sleep(.35); again('climb')


PENTACLE = (12, 16799, 16159, 40)


@session
def pentacle_base(g):
    """a teleport beside the pentacle in Vardion's house, his greeting, and a quick save: what pentacle's save is made from"""
    g.begin(); g.goto(12, 16880, 16230, 40, 'beside the pentacle')
    time.sleep(5); g.chat('goodbye'); time.sleep(2); g.calm()         # a save made while he talks would leave the Avatar held
    g.shot('greeted'); g.tap(F7); time.sleep(3); g.log('at', g.where())


@session
def pentacle(g):
    """a double click on the pentacle, with the candles lit and the reagents laid: the focus is enchanted with Flame Bolt"""
    g.resume(); g.shot('before'); s = g.state()
    f = next(r for r in range(256, play.N) if s.t[r] == 397 and s.z[r] < 250 and not s.st[r] & 8 and abs(s.x[r] - PENTACLE[1] + 128) < 9)
    P = [r for r in range(256, play.N) if s.t[r] in (454, 398, 124) and s.z[r] < 250 and abs(s.x[r] - PENTACLE[1]) < 400 and abs(s.y[r] - PENTACLE[2]) < 400]
    g.log('mana', g.where(), 'laid out', [s.desc(r) for r in P], 'focus', s.desc(f))
    g.use(next(r for r in P if s.t[r] == 124)); t = time.time(); k = 0
    while time.time() - t < 25:
        time.sleep(1); k += 1; g.shot(f'cast{k}')
        for x in g.gumps():
            if x['s']: g.log(k, x['s'])
        if g.state().f[f] != 16 and g.where()[8] and time.time() - t > 6: break
    time.sleep(2); s = g.state(); g.shot('after'); g.log('focus', s.desc(f), 'spell', s.q[f] >> 8, 'charges', s.q[f] & 255)
    g.log('left', [s.desc(r) for r in P if s.z[r] < 250])
    if not 3 <= s.f[f] <= 5 or s.q[f] >> 8 != 4: raise Stuck('not enchanted')


@session
def food(g):
    """meals of every kind, two bad mushrooms, and a night on the bedroll"""
    g.resume()
    for t in (537, 180, 538, 465, 624):
        for r in g.mine(t):
            f = g.state().f[r]; g.open_carried(r, .9); g.log('ate', t, f, g.state().desc(1)); g.shot(f'eat{t}-{f}')
    g.calm(); g.closeall()
    g.key('b'); g.until_asked(15); g.say('1'); time.sleep(3); g.calm(); g.log('slept', g.state().desc(1))


@session
def keyboard(g):
    """windows closed with keys, the letters that use a thing, the quit question refused, the intro and the credits from the menu"""
    g.resume()
    g.open_carried(g.mine(613)[0]); g.log('book', g.kinds()); g.key('esc'); time.sleep(1); g.log('closed', g.kinds())
    r = g.mine(143)[0]; g.packgump(); p = seen(g, r, 256); a = g.find(1)
    drag(g, *p, a[0] + 45, a[1] + 28); time.sleep(.8); g.log('slider', g.kinds()); g.key('enter'); time.sleep(1); g.log('after', g.kinds())
    g.closeall(); g.open_carried(g.mine(123)[0], .6); g.log('target', g.kinds()); g.shot('target'); g.key('esc'); time.sleep(1); g.log('after', g.kinds())
    g.key('z'); time.sleep(1); g.key('i'); time.sleep(1); g.log('open', g.kinds()); g.tap(14); time.sleep(1.2); g.log('backspace', g.kinds())
    g.closeall(); g.key('c'); time.sleep(1.5); g.key('c'); time.sleep(1.5)
    g.tap(37); time.sleep(1); g.shot('k'); g.log('k', g.kinds()); g.key('esc') if 'target' in g.kinds() else None; time.sleep(1); g.closeall()
    for _ in range(2): g.press(ALT, 1); g.tap(35); g.press(ALT, 0); time.sleep(1.5)         # Alt-H, the other hand
    g.shot('hand'); g.calm()
    for k in (49, 21): g.press(ALT, 1); g.tap(45); g.press(ALT, 0); time.sleep(1); g.shot(f'quit{k}'); g.log('quit?', g.kinds()); g.tap(49); time.sleep(1)
    g.key('esc'); time.sleep(1); g.tap(DIGIT['6']); time.sleep(1); g.shot('quit'); g.tap(49); time.sleep(1); g.log('no', g.kinds())
    g.tap(DIGIT['5']); time.sleep(12); g.shot('credits'); g.key('esc'); time.sleep(3); g.shot('credits-after'); g.log(g.kinds())
    g.tap(DIGIT['1']); time.sleep(15); g.shot('intro'); g.key('esc'); time.sleep(3); g.shot('intro-after'); g.log(g.kinds())
    for _ in range(4):
        if g.where() and g.where()[8] and not g.gumps(): break
        g.key('esc'); time.sleep(1.5)
    g.log('back', g.kinds(), g.where()); g.walkto(g.where()[1] + 150, g.where()[2], secs=2)


@session
def graves(g):
    """three gravestones read, the first closed with a key, the others with a click"""
    g.begin()
    for k, (x, y, z) in enumerate(((6591, 22367, 8), (5983, 23647, 16), (8543, 26143, 8))):
        g.goto(6, x + 70, y + 70, z); s = g.state()
        r = min((r for r in range(256, play.N) if s.t[r] in (197, 350) and s.z[r] < 250), key=lambda r: abs(s.x[r] - x) + abs(s.y[r] - y))
        for _ in range(3):
            g.use(r); t = time.time()
            while 'gump' not in g.kinds() and time.time() - t < 5: time.sleep(.2)
            if 'gump' in g.kinds(): break
        else: raise Stuck('nothing to read')
        time.sleep(1); g.shot(f'grave{k}'); g.log(k, g.kinds())
        if k: g.pages('grave')
        else: g.key('space'); time.sleep(1); g.log('closed', g.kinds())


@session
def mirror(g):
    """a wall switch that turns the picture upside down, a walk so, and the switch again"""
    g.begin(); g.goto(50, 4287 + 70, 3519 + 30, 48); s = g.state()
    r = next(r for r in range(256, play.N) if s.t[r] == 505 and s.z[r] < 250 and abs(s.x[r] - 4287) < 9 and abs(s.y[r] - 3519) < 9)
    def turn(name):
        q = g.state().q[r]
        for _ in range(4):
            g.use(r); time.sleep(2.5); g.shot(name); g.log(g.where(), g.state().desc(r))
            if g.state().q[r] != q: return
        raise Stuck('the switch does not move')
    turn('over')
    g.mouse(160, 40, 2); time.sleep(.8); g.mouse(160, 40, 0); time.sleep(1); g.shot('walked'); g.log(g.where(), g.find(r))
    g.key('z'); time.sleep(1); g.shot('status'); g.closeall()
    g.walkto(4287 + 70, 3519 + 30, secs=4); turn('again')


@session
def platform(g):
    """the lift in the dungeon ridden up and down, and pressure plates walked over"""
    g.begin(); g.goto(54, 12780, 7400, 16); g.shot('lift'); s = g.state()
    r = next(r for r in range(256, play.N) if s.t[r] == 549 and s.z[r] < 250 and abs(s.x[r] - 12799) < 9)
    g.log(g.where(), s.desc(r)); 
    for k in range(2): g.use(r); time.sleep(5); g.log(g.where(), g.state().desc(r)); g.shot(f'lift{k}')
    for x, y in ((14751, 5567), (17311, 6143), (15295, 9599)):
        g.goto(54, x + 60, y + 100, 16); g.walkto(x - 30, y - 30, secs=3); g.log(g.where()); g.shot(f'plate{x}'); g.walkto(x + 60, y + 120, secs=3); time.sleep(1)


@session
def stones(g):
    """stones that give way or sink under the Avatar, spikes of fire, a trapped floor"""
    g.begin()
    g.goto(37, 11439, 16431, 112); g.shot('rock'); g.jump(2); g.log(g.where()); g.shot('rock2')
    g.goto(31, 19039 + 120, 8191 - 30, 120); g.walkto(19000, 8160, secs=4); g.log(g.where(), g.state().desc(1)); g.shot('spikes'); time.sleep(2)
    g.goto(15, 12687, 7471, 24); g.shot('sink')
    for k in range(8): time.sleep(2.5); g.log(g.where()[:4], g.state().desc(1)); g.shot(f'sink{k}')


@session
def recall(g):
    """the recall ring to four of its places, the hidden plates that throw the Avatar elsewhere"""
    g.resume()
    for k, to in enumerate(('Plateau', 'Upper Catacombs', 'Carthax', 'Central Tenebrae')):
        g.tap(19); g.until_asked(15); g.shot(f'ask{k}'); g.say(to); time.sleep(5); g.calm(); g.log(to, g.where()); g.shot(f'at{k}')
    g.goto(5, 10134 + 100, 21394 - 20, 0); g.walkto(10110, 21370, secs=4); time.sleep(4); g.calm(); g.log('plate', g.where()); g.shot('plate2')


@session
def passages(g):
    """eggs that lead elsewhere: down in the lower catacombs, at Mythran's plateau, and out of the catacombs"""
    g.begin()
    for k, (m, x, y, z) in enumerate(((8, 13988, 15084, 48), (8, 3071, 1791, 0), (50, 2943, 10879, 48), (28, 15182, 8146, 104))):
        g.teleport(m, x + 20, y + 20, z)            # not goto, which would insist: the egg takes him on at once
        time.sleep(6); g.shot(f'to{k}'); g.log(k, g.where()); k < 3 and g.calm()


@session
def execution(g):
    """the execution on the docks of Tenebrae, from the first step onto them to the Avatar's freedom"""
    g.begin(); g.goto(3, 11732, 6100, 48); g.shot('docks'); g.walkto(11732, 5880, secs=5); t = time.time(); k = 0
    while time.time() - t < 150:
        time.sleep(4); k += 1; a = [x['s'] for x in g.gumps() if x['s']]; w = g.where()
        g.log(w[:4], w[8], a[:2]); g.shot(f'ex{k}') if k % 3 == 0 else None
        if any(x['kind'] == 'answer' for x in g.gumps()) or w[8] and time.time() - t > 25 and not g.gumps(): break
    for _ in range(20):
        a = g.calm(60)
        if not a: break
        g.say(a[-1]['s'] if any('bye' in x['s'] for x in a[-1:]) else a[0]['s'])
    g.log(g.where()); g.shot('free')


@session
def gems(g):
    """an unstable gem that sets off the others round it, and two marbles rolled"""
    g.resume(); g.goto(39, 11737, 6459, 48); M = g.mine(215)
    for k, r in enumerate(M): g.place(r, 11760 + 50 * k, 6560, 48, tol=20)
    g.closeall(); g.shot('marbles')
    for k in range(2): g.use(M[k]); time.sleep(1.5); g.log(g.state().desc(M[0]), g.state().desc(M[1])); g.shot(f'roll{k}')
    F = {r: g.state().f[r] for r in g.mine(592)}
    for k, r in enumerate(sorted(F, key=F.get)): g.place(r, 11640 + 40 * k, 6600, 48, tol=20)
    g.closeall(); r = max(F, key=F.get); g.use(r)
    g.walkto(11500, 6900, secs=3)
    for k in range(6): time.sleep(1.2); g.shot(f'gem{k}')


@session
def coins(g):
    """a beggar in Tenebrae given twelve coins with the slider, who gives advice for them"""
    g.resume()
    for x, y in ((13306, 3102), (19519, 5183), (12822, 16722)) * 3:
        g.goto(41, x + 110, y + 40, 48); time.sleep(1.5); s = g.state()
        P = [r for r in range(2, 251) if s.t[r] == 836 and s.z[r] < 250 and g.find(r)]
        if P: break
        g.goto(12, 14335, 18500, 56)
    g.log(s.desc(P[0])); g.shot('beggar'); g.use(P[0]); g.until_asked(25); g.say('Yes')
    t = time.time()
    while 'slider' not in g.kinds() and time.time() - t < 8: time.sleep(.2)
    g.split(.35); g.shot('gave'); g.calm(); time.sleep(2); g.calm(); g.log('left', [s.desc(r) for r in g.mine(143)])


def to_darion(g):
    for _ in range(6):                      # till his hour at the training ground
        if g.state().mp[5] == 41: break
        g.key('b'); g.until_asked(15); g.say('1'); time.sleep(3); g.calm(); s = g.state(); g.log(s.mp[5], s.desc(5))
        if s.mp[5] == 41 and abs(s.x[5] - 15583) < 300 and abs(s.y[5] - 13760) < 300: break
    play.meet(g, 5, talk=False)
    for _ in range(9):                      # he talks to himself as he practises, and walks about: too far off he calls it cowardice
        if g.calm(): break
        s = g.state()
        if max(abs(s.x[5] - s.x[1]), abs(s.y[5] - s.y[1])) > 250: play.meet(g, 5, talk=False)
        elif g.find(5): g.use(5)
        time.sleep(2.5)
    g.say('training'); g.say('Yes')


@session
def training(g):
    """the arms master's lesson, blows given and taken, until time is up"""
    g.resume(); to_darion(g)
    t = time.time(); time.sleep(3); g.shot('ready')
    while time.time() - t < 75:
        if any('Time is up' in x['s'] or x['kind'] == 'answer' for x in g.gumps()): break
        if g.find(1) and g.find(5): g.fight(5, 4)
        else: time.sleep(.3)
    g.shot('done'); g.log(g.state().desc(1), g.state().desc(5)); time.sleep(4); g.chat('no', 'bye'); g.log(g.where())


@session
def lesson(g):
    """the arms master's lesson left with the weapon drawn; another whose time runs out in the middle of the fight"""
    def draw(name):
        for _ in range(60):                 # his words first: till then a click does nothing
            if g.where()[8] and not g.gumps(): break
            time.sleep(.5)
        before = g.state().f[1]; g.click(*g.find(1), b=2, double=True); time.sleep(2); g.log('drawn', before, g.state().f[1]); g.shot(name)
        if g.state().f[1] == before: raise Stuck('no weapon drawn')
    g.resume(); to_darion(g); time.sleep(3); w = g.where(); g.shot('ready'); draw('drawn-first')
    heard = lambda what, secs: next((x['s'] for _ in range(int(secs * 5)) for x in g.gumps() or [{'s': time.sleep(.2) or ''}] if what in x['s']), None)
    t = time.time(); said = None
    ways = [(20, 180), (300, 180), (20, 20), (300, 20)]
    while not said and time.time() - t < 100:
        a = g.where(); g.mouse(*ways[0], 2); said = heard('cowards', .8); b = g.where()
        if not said and abs(a[1] - b[1]) + abs(a[2] - b[2]) < 30: g.mouse(160, 100, 0); time.sleep(.2); ways.append(ways.pop(0))    # a fence, or him
    g.mouse(160, 100, 0); g.log('ran', w[:4], g.where()[:4], said); g.shot('coward')
    if not said: raise Stuck('he does not mind')
    time.sleep(3); g.calm(); to_darion(g); time.sleep(3)
    draw('drawn')
    t = time.time(); said = None
    while not said and time.time() - t < 200:           # 5 s for each point of strength; blows now and then, never out of combat
        p = g.find(5); s = g.state()
        if p and time.time() - t < 20: g.click(*p, double=True, gap=.07)
        said = heard('Time is up', 1)
    g.log(said, round(time.time() - t), g.state().desc(1)); g.shot('up')
    if not said: raise Stuck('time is not up')
    time.sleep(8); g.log(g.where())


@session
def duel(g):
    """killed by a sorcerer, who looks for another enemy then"""
    g.resume(); s = g.state(); g.log(s.desc(58), s.mp[58])
    g.goto(s.mp[58], s.x[58] + 70, s.y[58] + 70, s.z[58]); g.shot('met'); t = time.time(); g.fight(58, 12); g.shot('struck')
    while time.time() - t < 90 and not g.gone():
        time.sleep(1.5); s = g.state(); g.log(s.desc(58), s.desc(1))
    g.shot('dead')
    if not g.gone(): raise Stuck('he does not fight')
    g.log('killed after', round(time.time() - t)); time.sleep(12); g.shot('later'); g.click(160, 100); time.sleep(2)


@session
def monsters(g):
    """a skeleton felled that rises again; a Troodle killed with a sword of fire"""
    g.resume(); g.dress([g.mine(816)[0]]); g.goto(12, 14335, 18500, 56); g.tap(25)          # P, the cheats' immortal Avatar
    def near(kind, *places):
        for m, x, y, z in places:
            g.goto(m, x + 150, y + 60, z); time.sleep(3); s = g.state()
            P = [r for r in range(2, 256) if s.t[r] == kind and s.z[r] < 250 and g.find(r)]
            if P: g.log(s.desc(P[0])); return P[0]
        raise Stuck(f'no {kind}')
    r = near(119, *[(5, 5904, 12384, 48), (5, 6111, 17279, 48)] * 3); g.fight(r, 14); g.shot('felled'); g.key('c'); f = g.state().f[r]
    for k in range(9):
        time.sleep(3)
        if g.state().f[r] != f: break
    else: raise Stuck('it stays down')
    time.sleep(1); g.log('risen', g.state().desc(r)); g.shot('risen')
    g.goto(12, 14335, 18500, 56, 'away from it'); g.closeall(); g.unwear(g.mine(816)[0]); g.dress([g.mine(817)[0]])
    r = near(357, (4, 12640, 28768, 48), (5, 9951, 15999, 48), (5, 7408, 27472, 48)); g.shot('troodle')
    for k in range(4): time.sleep(1.5); g.log(g.state().desc(r)); g.shot(f'troodle{k}')
    g.fight(r, 25); g.shot('after')


@session
def odds(g):
    """a chest opened, the version window, the text speed turned up with the right button, the quit question's No clicked"""
    g.begin(); g.goto(8, 16351 + 90, 17183 + 60, 48); s = g.state()
    r = next(r for r in range(256, play.N) if s.t[r] == 78 and s.z[r] < 250 and abs(s.x[r] - 16351) < 9 and abs(s.y[r] - 17183) < 9)
    for k in range(3): g.use(r); time.sleep(2.5); g.log(g.state().desc(r), g.kinds()); g.shot(f'chest{k}')
    g.closeall()
    g.press(CTRL, 1); g.tap(47); g.press(CTRL, 0); time.sleep(1.5); g.log('version', g.kinds()); g.shot('version'); g.click(160, 132); time.sleep(1); g.log('closed', g.kinds())
    g.key('esc'); time.sleep(1); g.tap(DIGIT['4']); time.sleep(1); g.click(210, 101, b=2); time.sleep(1); g.shot('options')
    g.key('esc'); time.sleep(1); g.tap(DIGIT['6']); time.sleep(1); g.shot('quit'); g.click(185, 114); time.sleep(1); g.log('no', g.kinds()); g.shot('no')
    g.key('esc'); time.sleep(1.5); g.log(g.kinds(), g.where())


@session
def shortcut(g):
    """the replay builds' teleport key: on the same map, to other maps, and just short of two passages that he then walks through"""
    g.begin()
    g.goto(3, 14600, 5950, 8, 'the same map'); g.goto(8, 16441, 17243, 48, 'another'); g.shot('house')
    g.goto(40, 14600, 3290, 48, 'the west gate'); g.through(15600, 3298, 41); g.through(12300, 3327, 40)
    g.goto(12, 14335, 18500, 56, 'far'); g.tap(F7); time.sleep(3); g.goto(3, 14600, 5950, 8); g.tap(F8); time.sleep(4); g.calm()
    g.log('loaded', g.where()[:4])


@session
def buttons(g):
    """a window's button left and come back to with the mouse held, and pressed with the right one; both buttons on the pack"""
    g.begin()
    def version(): g.press(CTRL, 1); g.tap(47); g.press(CTRL, 0); time.sleep(1.5); g.log('version', g.kinds())
    for b in (2, 1):                                        # its Ok held, left, come back to, let go on it
        version()
        for x, y in ((160, 132), (160, 60), (160, 132)): g.mouse(x, y, b); time.sleep(.5)
        g.mouse(160, 132, 0); time.sleep(1); g.log('let go', g.kinds())
        if 'modal' in g.kinds(): g.click(160, 132); time.sleep(1); g.log('clicked', g.kinds())
    version(); g.tap(28); time.sleep(1); g.log('Enter', g.kinds())
    for b in (1, 2):                                        # held, off the button, on it again, let go beside it
        g.key('esc'); time.sleep(1.5); g.tap(DIGIT['6']); time.sleep(1); g.shot(f'quit{b}')
        for x, y in ((185, 114), (185, 60), (186, 114), (150, 70)): g.mouse(x, y, b); time.sleep(.5)
        g.shot(f'held{b}'); g.mouse(150, 70, 0); time.sleep(.5); g.log('still asked', g.kinds())
        g.click(185, 114, b=b); time.sleep(1); g.log('no', g.kinds());
        if len(g.kinds()) > 2: g.click(185, 114); time.sleep(1); g.log('no', g.kinds())
        g.key('esc'); time.sleep(1.5)
    g.log(g.kinds(), g.where()); r = g.packgump(); g.log('pack', r); g.shot('pack')
    x, y = (r[0] + r[2]) // 2, (r[1] + r[3]) // 2
    for b in (3, 2, 3): g.click(x, y, b=b); time.sleep(.6); g.mouse(x + 6, y + 5); time.sleep(.4); g.mouse(x, y, b); time.sleep(.3); g.mouse(x + 9, y + 3, b); time.sleep(.3); g.mouse(x + 9, y + 3, 0); time.sleep(.5)
    G = g.gumps(); g.log(G); c = next((q['r'] for q in G if q['kind'] == 'container' and q['ref'] == 256), None)
    if c: g.click(c[0] + 5, (c[1] + c[3]) // 2, b=3); time.sleep(.6); g.click(c[0] + 5, (c[1] + c[3]) // 2, b=2); time.sleep(.6)
    g.shot('after'); g.closeall(); g.calm(6); g.log(g.kinds(), g.where())


@session
def walk_docks(g):
    """the execution, then on foot from the docks' gate through Tenebrae and out to the Plateau's road, over three maps"""
    execution(g); g.calm(20); g.walk_way('docks'); g.shot('end')


@session
def walk_wilds(g):
    """on foot, no teleports after the first: from the city's east gate through the wilds"""
    g.begin(); g.goto(40, 15100, 3423, 48, 'the east gate'); g.walk_way('wilds'); g.shot('end')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('name', nargs='?'); ap.add_argument('--list', action='store_true')
    ap.add_argument('--port', default=str(ROOT / 'build/u8port')); ap.add_argument('--keep', action='store_true')
    a = ap.parse_args()
    if a.list or not a.name:
        for n, f in SESSIONS.items(): print(f'{n:16} {f.__doc__}')
        return 0
    WORK.mkdir(parents=True, exist_ok=True)
    made = tomllib.load(open(ROOT / 'tests/replay/sessions.toml', 'rb')).get(a.name)
    start = None
    if made:            # the same files as DOS starts from: made from the base session's save
        start = WORK / (a.name + '.made'); shutil.rmtree(start, ignore_errors=True)
        script, *kit = made['make'].split()
        base = WORK / 'base'                # the scripts read RUN/G; rp.py golden leaves the run itself
        base = base / a.name; base.mkdir(parents=True, exist_ok=True); (base / 'G').unlink(missing_ok=True)
        (base / 'G').symlink_to(ROOT / 'build/replay/golden-work' / made['from'] / 'base')
        subprocess.run([sys.executable, str(ROOT / script), str(base), str(start), *kit], check=True)
        start = start / 'G'
    os.environ['U8PORT_SAVE_FOR'] = 'replay'; os.environ['UWRPCK'] = '400'; os.environ['UWRPFULL'] = '0,ffffffff'
    g = Rec(a.name, os.environ['U8_GAMEDATA'], save=start, port=a.port, record=True)
    if not start:
        shutil.copytree(Path(os.environ['U8_GAMEDATA']) / 'SAVEGAME', g.home / 'SAVEGAME', dirs_exist_ok=True)
    try:
        SESSIONS[a.name](g); g.stop()
    except Exception:
        g.shot('stuck'); g.log('at', g.where(), g.gumps()); g.p.kill(); raise
    rec = g.home / 'RECORD.OUT'
    print(f'{rec}: {rec.stat().st_size} bytes, {time.time() - g.t0:.0f} s')
    if not a.keep: shutil.copy(rec, ROOT / 'tests/replay' / (a.name + '.rec'))
    return 0


if __name__ == '__main__':
    sys.exit(main())

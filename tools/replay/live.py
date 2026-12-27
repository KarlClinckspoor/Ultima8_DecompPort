#!/usr/bin/env python3
"""Make a replay session by playing it in the port: a script that sees the game's state (tools/quest/play.py) sends
real keys and mouse moves, and the port records them. DOS then replays the recording and has the last word
(rp.py golden), as for one made in DOS.

    python3 tools/replay/live.py NAME [--port EXE] [--keep]     to tests/replay/NAME.rec (with --keep: only to build/live)
    python3 tools/replay/live.py --list

U8_GAMEDATA is the English game's folder; a session that starts from a made save (sessions.toml) needs what
`rp.py golden` left of the session it is made from. Only the keyboard and the mouse act on the game: everything the script
asks through the link (state, find, gumps) only looks. Teleports go through the game's own cheat menu.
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
        assert w[0] in ('key', 'mouse', 'find', 'shot', 'gumps', 'state'), c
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
            g.teleport(m, x, y, z)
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
    """the five stones set on their plates, the black gate, the ending, the quotes and the credits"""
    g.resume(); g.drink(5)
    g.goto(43, 16350, 16850, 24, 'the plates'); g.tap(25); s = g.state()   # P, the cheats' immortal Avatar: his double waits at the gate
    plate = {s.q[r]: r for r in range(1, play.N) if s.t[r] == 686 and s.z[r] < 250}
    stone = {s.f[r]: r for r in g.mine(793)}; g.log(plate, stone)
    for f in (0, 3, 4, 2, 1):
        if f == 1: g.drink(5)
        s = g.state(); p = plate[f + 1]
        g.place(stone[f], s.x[p] - 6, s.y[p] - 6, 24, tol=18); g.closeall(); time.sleep(.5)
    t = time.time()
    while time.time() - t < 40:
        s = g.state(); G = [r for r in range(1, play.N) if s.t[r] == 685 and s.z[r] < 250]
        if G and g.where()[8] and time.time() - t > 6: break
        time.sleep(.5)
    g.shot('gate'); g.walkto(16177, 16656, tol=8, secs=12)
    for k in range(12):
        time.sleep(8); g.shot(f'end{k}'); g.log(k, g.where(), g.kinds())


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
        base.mkdir(exist_ok=True); (base / 'G').unlink(missing_ok=True)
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

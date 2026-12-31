#!/usr/bin/env python3
"""Play the whole quest again, from a new game to the ending, in one game (docs/QUEST_WALKTHROUGH.md).

    python3 tools/quest/replay.py --data GAME --saves FOLDER [--name R] [--port build/u8port] [--editor FILE] [--from N] [--to N]

It does the steps of path.txt with the mouse and the keys; teleports are the one cheat. FOLDER has the saves of the time it was
first played (u8save.NNN), made with session.txt's commands. After each step the story's flags and the keys, foci and blackrock
carried are compared with that save. A step that comes out otherwise (a fight lost, say) is done again from this game's own save
before it, as a player would. After six tries the game goes on from the first time's save of the step, and is then no longer one
game from the start; the end says how often.

With --editor, a real u8edit watches (tools/quest/watch.py): FILE is what the editor's stand-in port wrote.
The game's folder, saves, log and pictures go to U8_QUEST_DIR, or build/tmp/quest.
"""
import argparse
import ast
import collections
import contextlib
import io
import json
import re
import shutil
import struct
import sys
import threading
import time
import traceback
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import play
import run
import watch

# Keys, foci and talismans, blackrock and stones, the bag, arms of the story
KEYS = (82, 231, 232, 395, 396, 397, 442, 637, 746, 793, 816, 817)
TRIES = 6
START = "g.new(); g.say('Goodbye.'); g.calm(20)"
# After a death the menu is all there is, and it takes no command to load: a player's hands begin a new game there (the diary's
# first entry), from which any save can be loaded.
AGAIN = """
for i in range(30):
    if any(x['r'] == [10, 10, 316, 167] for x in g.gumps()):    # the menu's book, after the gravestone
        break
    if i % 3 == 0:
        g.key('esc')
    time.sleep(1)
time.sleep(1)
g.key('2')
time.sleep(2)
g.click(75, 40)
time.sleep(3)
""" + START


def steps():
    """[slot, what, whether the save on disk is this one, blocks]"""
    out = []
    for part in re.split(r'(?m)^=== ', (Path(__file__).with_name('path.txt')).read_text())[1:]:
        head, code = part.split('\n', 1)
        n, what = head.split(' ', 1)
        out.append((int(n), what.removesuffix(' (also later)'), not what.endswith(' (also later)'), code.strip().split('\n---\n')))
    return out


def grouped():
    """the steps, those together whose saves cannot be compared one by one"""
    groups, g = [], []
    todo = steps()
    for s, then in zip(todo, todo[1:] + [todo[-1]]):
        g.append(s)
        if s[2] and any(b.strip() for b in then[3]):    # else one command made both saves: compared at the second
            groups.append(g)
            g = []
    return groups


def saved(file):
    """what a saved game holds, as play.State"""
    b = Path(file).read_bytes()
    f, o = {}, 0x1a
    for _ in range(struct.unpack_from('<H', b, 0x18)[0]):
        n = struct.unpack_from('<I', b, o)[0]
        name = b[o + 4:o + 4 + n].rstrip(b'\0').decode()
        size = struct.unpack_from('<I', b, o + 4 + n)[0]
        o += 8 + n
        f[name] = b[o:o + size]
        o += size
    return play.State(f['ITEMCACH.DAT'][144:] + f['FLAG.DAT'])


def holds(s):
    """the story's flags (not the timers of spells and weather, nor whether the Avatar's waking was played), and how many of
    each key thing the Avatar has"""
    flags = {n for n in play.FLAG if s.flag(n) and not n.endswith(('Schedule', 'Active')) and n not in ('doChannel', 'breakWind', 'getUp')}
    things = collections.Counter()
    for r in range(1, play.N):
        if s.t[r] in KEYS and s.st[r] & 8 and s.z[r] < 250 and play.holder(s, r) == 1:
            key = s.t[r] in (82, 231, 232)
            if (s.t[r], s.f[r]) == (397, 16):       # of no use after its spell: the path puts it down when the pack is full
                continue
            # a charged focus (397) flickers between frames
            things[(s.t[r], s.q[r] & 255 if key else 0 if s.t[r] == 397 else s.f[r])] += 1
    return flags, things


class Player:
    def __init__(p, a):
        p.saves, p.name = Path(a.saves), a.name
        link = watch.Relay(json.loads(Path(a.editor).read_text())) if a.editor else None
        p.log = open(play.WORK / f'{a.name}.replay.txt', 'w')
        p.g = play.Game(a.name, a.data, port=a.port, link=link)
        p.env = dict(vars(play), g=p.g)
        p.own = p.g.home / 'KEPT'
        shutil.rmtree(p.own, ignore_errors=True)
        p.done, p.step, p.counts = set(), '', collections.Counter()
        save = p.g.save

        def noted(n, what=''):
            r = save(n, what)
            if r and r.startswith('done'):
                p.done.add(n)
            return r
        p.g.save = noted
        threading.Thread(target=p.status, daemon=True).start()

    def status(p):
        """a line for whoever looks, twice a second"""
        f = play.WORK / f'{p.name}.status.json'
        while True:
            link = p.g.link
            d = dict(time=time.time(), step=p.step, where=p.g.where(), port=p.g.p.pid, over=p.g.p.poll())
            if isinstance(link, watch.Relay):
                d.update(waiting=link.waiting, most=link.most, left_out=link.left_out, passed=link.passed, lost=link.lost)
            f.with_suffix('.new').write_text(json.dumps(d))
            f.with_suffix('.new').rename(f)
            time.sleep(.5)

    def file(p, slot, folder=None):
        want = f'u8save.{slot:03}'
        d = folder or p.saves
        return next((f for f in d.iterdir() if f.name.lower() == want), d / want)

    def do(p, code):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            try:
                exec(code, p.env)
            except play.Stuck as e:
                print('STUCK', e)
            except Exception:
                traceback.print_exc(limit=-3, file=out)
        p.log.write(f'>>> {code}\n\n{out.getvalue()}\n')
        p.log.flush()
        if p.g.p.poll() is not None:
            sys.exit(f'{p.step}: the game ended with {p.g.p.returncode}: {(p.g.home / "log").read_text()[-600:]}')
        return out.getvalue()

    def keep(p, slot):
        """this game's save after a step that came out right, for doing the next one again"""
        p.own.mkdir(exist_ok=True)
        shutil.copy(p.file(slot, p.g.home / 'SAVEGAME'), p.own / f'U8SAVE.{slot:03}')

    def load(p, slot, own=False):
        """a save: this game's own, or that of the first time in its place"""
        home = p.g.home / 'SAVEGAME'
        home.mkdir(exist_ok=True)
        for f in home.iterdir():
            if f.name.lower() == f'u8save.{slot:03}':
                f.unlink()
        shutil.copy(p.file(slot, p.own if own else None), home / f'U8SAVE.{slot:03}')
        w = p.g.where()
        if w is None or w[9]:
            p.counts['deaths'] += 1
            p.do(AGAIN)
        return 'done load' in p.do(run.LOAD.format(slot=slot))

    def differs(p, slot):
        """what the first time's save has and this game has not"""
        f0, t0 = holds(saved(p.file(slot)))
        f1, t1 = holds(p.g.state())
        return sorted(f0 - f1) + [f'{n} of {t}:{k}' for (t, k), n in (t0 - t1).items()], sorted(f1 - f0)

    def play(p, group):
        said = ''
        for step in group:
            for b in step[3]:
                p.done -= {int(n) for n in re.findall(r'save\((\d+),', b)}
        for slot, what, kept, blocks in group:
            p.step = f'{slot} {what}'
            for b in blocks:
                said += p.do(b)
        if not slot:
            return [] if 'IN THE GATE' in said else ['the gate']
        if slot not in p.done:
            return ['no save']
        try:
            end = time.time() + 60      # some things come later: a healed torax gets up, someone walks home
            while True:
                miss, more = p.differs(slot)
                if not any(m in play.FLAG for m in miss) or time.time() > end:
                    break
                time.sleep(2)
        except play.Stuck as e:
            return [str(e)]
        if more:
            p.log.write(f'more than then: {more}\n')
        return miss


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--data', required=True)
    a.add_argument('--saves', required=True)
    a.add_argument('--name', default='R')
    a.add_argument('--port')
    a.add_argument('--editor')
    a.add_argument('--from', dest='first', type=int, help='the slot to begin from, not a new game')
    a.add_argument('--to', type=int, help='the last slot')
    a = a.parse_args()
    play.WORK.mkdir(parents=True, exist_ok=True)
    groups = grouped()
    ends = [g[-1][0] for g in groups]
    first = ends.index(a.first) + 1 if a.first is not None else 0
    last = ends.index(a.to) + 1 if a.to is not None else len(groups)
    p = Player(a)
    for g in groups[:first]:        # the helpers the steps before defined
        for s in g:
            for b in s[3]:
                for n in ast.parse(b).body:
                    if isinstance(n, (ast.FunctionDef, ast.Import)) or isinstance(n, ast.Assign) and isinstance(
                            n.value, (ast.Lambda, ast.List, ast.Tuple, ast.Dict)) or '= dict(' in ast.unparse(n):
                        with contextlib.suppress(Exception):
                            exec(ast.get_source_segment(b, n), p.env)
    t0 = time.time()
    if first:
        p.do(START)     # the title does not load: a game has to be on
        if not p.load(a.first):
            sys.exit(f'slot {a.first} could not be loaded')
    for i in range(first, last):
        for k in range(TRIES):
            groups = grouped()      # as the file is now: it can be put right while the game runs
            slot, what = groups[i][-1][:2]
            if k:
                if i:
                    before = ends[i - 1]
                    p.load(before, (p.own / f'U8SAVE.{before:03}').exists())
            t = time.time()
            miss = p.play(groups[i])
            print(f'{time.time() - t0:6.0f} s  {slot:3} {what[:44]:44} {time.time() - t:4.0f} s  '
                  + ('ok' if not miss else 'try %d: %s' % (k + 1, ', '.join(miss)[:150])), flush=True)
            if not miss:
                if slot:
                    p.keep(slot)
                p.counts['live' if not k else 'again'] += 1
                break
        else:
            p.counts['given up'] += 1
            if not slot or not p.load(slot):
                sys.exit(f'stopped at {slot} {what}')
    print(dict(p.counts), 'of', last - first, 'steps')
    sys.exit(bool(p.counts['given up']))


if __name__ == '__main__':
    main()

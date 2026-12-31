#!/usr/bin/env python3
"""Play the whole quest into one recording, which DOS can replay (docs/QUEST_WALKTHROUGH.md, tests/replay/README.md).

    python3 tools/quest/record.py --data GAME --saves FOLDER [--name quest] [--port build/u8port] [--after SLOT --save FILE]

It does path.txt's steps as replay.py does, but only with what a recording holds: the keyboard, the mouse and the teleport key
of the replay builds (source/U8/WORLD.C, goTo). Onto another map it goes through a passage of the game's own, listed in
passages.txt: the key puts the Avatar just short of it and he walks. A few places are left at once instead (DIRECT).

FOLDER has the saves of the time the quest was first played: each step's flags and things are compared with them. A step
that came out right is kept with the quick save (F7), and one that did not is done again from there (F8), all in the
recording. After six tries it says NEEDS HELP and waits for the file WORK/NAME.go, so that path.txt can be put right meanwhile.
--after begins with the quick save FILE, made after that step, to try a part. The recording is WORK/run/NAME/RECORD.OUT.
"""
import argparse
import ast
import collections
import contextlib
import os
import shutil
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(ROOT / 'tools/replay'), str(ROOT / 'tools/quest')]
import live                                                          # noqa: E402
import passages                                                      # noqa: E402
import play                                                          # noqa: E402
import replay                                                        # noqa: E402

# Steps whose places are left at once: something there kills while he would still be walking.
# 66 to 68: the one passage into the fortress is the way out of the Trials, whose scene is for one who has done them;
# a player is first let in by a script
DIRECT = {66, 67, 68, 88, 89, 97, 98, 123, 124, 0}
# Before these the pack is too full for what they take: old armour and the like is laid down.
FULL = {88, 89, 94}
OLD = (812, 827, 398, 523, 530, 532, 841, 843)


def known():
    """{map: [(from map, x, y, z, egg's x, y)]}: the passages that lead to it"""
    out = collections.defaultdict(list)
    for line in Path(__file__).with_name('passages.txt').read_text().splitlines():
        if line and line[0] != '#':
            m, x, y, z, ex, ey, to = map(int, line.split())
            out[to].append((m, x, y, z, ex, ey))
    return out


class Clock:
    """the steps' time, without what the ways take: they were written for teleports only"""
    away = 0.
    sleep = staticmethod(time.sleep)

    def time(c):
        return time.time() - c.away


class Quest(live.Rec):
    now = -1
    ways, used, clock = known(), collections.Counter(), Clock()
    walked, jumped = collections.Counter(), collections.Counter()

    def save(g, n, what=''):
        g.calm()
        return 'done save'

    def goto(g, m, x, y, z, why='', secs=12, settle=.6):
        if g.calm():
            raise play.Stuck('no teleport while something is asked')
        w = g.where()
        g.notes.append((w[:4], (m, x, y, z), why))
        g.log('TELEPORT', w[:4], '->', (m, x, y, z), why)
        if m != w[0]:
            t = time.time()
            if g.now in DIRECT or not g.walk(w[0], m):
                g.jumped[w[0], m] += 1
                g.log('  straight to map', m)
            g.clock.away += time.time() - t
        for _ in range(3):
            if g.teleport(m, x, y, z):
                time.sleep(settle)
                return 'done'
            g.log('  again: at', g.where()[:4])
        raise play.Stuck(f'not there: {g.where()}')

    def walk(g, here, m):
        """through a passage to map M: one from HERE if there is one, else that used least"""
        for p in sorted(g.ways[m], key=lambda p: (p[0] != here, g.used[p]))[:3]:
            a, x, y, z, ex, ey = p
            try:
                if not g.teleport(a, x, y, z):
                    continue
                time.sleep(.3)
                if g.calm(8):
                    raise play.Stuck('asked something')
                if passages.cross(g, a, x, y, z, ex, ey, m):
                    g.calm(12)
                    if g.where()[0] == m:
                        g.used[p] += 1
                        g.walked[a, m] += 1
                        g.log('  walked from map', a, 'to', m)
                        return True
            except play.Stuck as e:
                g.log('  the passage from', a, str(e)[:80])
                if g.where()[9]:
                    raise
        return False

    def untarget(g):
        """a pointer left open for a target takes every key, F7 and F8 too"""
        for _ in range(3):
            if 'target' not in g.kinds():
                return
            g.key('esc')
            time.sleep(.8)

    def lighten(g):
        s = g.state()
        for r in [r for r in play.inside(s, 256) if s.t[r] in OLD or (s.t[r], s.f[r]) == (397, 16)]:
            with contextlib.suppress(play.Stuck):
                g.drop(r)
        g.closeall()

    def forget(g):
        """what the link sent long ago: hours of whole states would fill the memory"""
        done, sent = 0, g.link.frames
        while True:
            time.sleep(20)
            end = max(done, len(sent) - 3000)
            for i in range(done, end):
                if len(sent[i][1]) > 2000:
                    sent[i] = (sent[i][0], b'')
            done = end


def helpers(p, groups):
    """what the steps before defined for the later ones"""
    for step in (s for g in groups for s in g):
        for b in step[3]:
            for n in ast.parse(b).body:
                if isinstance(n, (ast.FunctionDef, ast.Import)) or isinstance(n, ast.Assign) and isinstance(
                        n.value, (ast.Lambda, ast.List, ast.Tuple, ast.Dict)) or '= dict(' in ast.unparse(n):
                    with contextlib.suppress(Exception):
                        exec(ast.get_source_segment(b, n), p.env)


def back(p):
    """to the last quick save; from the title after a death"""
    g = p.g
    w = g.where()
    if w is None or w[9]:
        p.counts['deaths'] += 1
        p.do(replay.AGAIN)
    g.mouse(160, 100, 0)
    with contextlib.suppress(play.Stuck):
        g.calm(8)
        g.closeall()
    g.untarget()
    g.tap(live.F8)
    time.sleep(4)
    g.calm()


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument('--data', required=True)
    a.add_argument('--saves', required=True)
    a.add_argument('--name', default='quest')
    a.add_argument('--port', default=str(ROOT / 'build/u8port'))
    a.add_argument('--after', type=int)
    a.add_argument('--save')
    a.add_argument('--to', type=int, help='the last step, by its slot: then the recording ends')
    a = a.parse_args()
    os.environ.update(U8PORT_SAVE_FOR='replay', UWRPCK='400', UWRPFULL='0,ffffffff')
    live.WORK.mkdir(parents=True, exist_ok=True)
    g = Quest(a.name, a.data, port=a.port, record=True)
    shutil.copytree(Path(a.data) / 'SAVEGAME', g.home / 'SAVEGAME', dirs_exist_ok=True)
    threading.Thread(target=g.forget, daemon=True).start()
    play.time = g.clock
    p = replay.Player.__new__(replay.Player)
    p.saves, p.name, p.g = Path(a.saves), a.name, g
    p.log = open(live.WORK / f'{a.name}.quest.txt', 'w')
    p.done, p.step, p.counts = set(), '', collections.Counter()
    save = g.save
    g.save = lambda n, what='': (save(n, what), p.done.add(n))[0]
    p.env = dict(vars(play), g=g, time=g.clock)
    go = live.WORK / f'{a.name}.go'
    go.unlink(missing_ok=True)

    def say(*what):
        print(f'{time.time() - g.t0:6.0f} s', *what, flush=True)

    groups = replay.grouped()
    first = 0
    if a.after is not None:
        first = [x[-1][0] for x in groups].index(a.after) + 1
        helpers(p, groups[:first])
        p.do(replay.START)
        shutil.copy(a.save, g.home / 'SAVEGAME/u8save.999')
        back(p)
    for i in range(first, len(groups)):
        k = 0
        while True:
            group = replay.grouped()[i]         # as the file is now
            slot, what = group[-1][:2]
            g.now = slot
            t = time.time()
            try:
                if k:
                    back(p)
                if slot in FULL:
                    g.lighten()
                miss = p.play(group)
                g.untarget()
            except play.Stuck as e:
                miss = [repr(e)]
            k += 1
            say(f'{i + 1}/{len(groups)}', slot, what[:44], f'{time.time() - t:.0f} s', 'ok' if not miss else f'try {k}: ' + ', '.join(miss)[:200])
            if not miss:
                break
            p.counts['again'] += 1
            if k % replay.TRIES == 0:
                say('NEEDS HELP at', slot, what)
                p.counts['helped'] += 1
                while not go.exists():
                    time.sleep(1)
                go.unlink()
        if slot:
            g.calm()
            g.tap(live.F7)
            time.sleep(2.5)
        if slot == a.to:
            break
    else:
        live.menu(g, 'ending', 400)
    g.stop()
    f = g.home / 'RECORD.OUT'
    say('RECORDED', f, f.stat().st_size, 'bytes', dict(p.counts))
    say('map to map: walked', sum(g.walked.values()), 'straight', dict(g.jumped))


if __name__ == '__main__':
    main()

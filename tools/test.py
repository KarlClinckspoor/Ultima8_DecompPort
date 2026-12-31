#!/usr/bin/env python3
"""Check the port, in one command, and print a table (docs/PORT-EXHUME.md, "The checks").

    python3 tools/test.py               fast: the source checks, the port's own tests, a build, and every
                                        recorded session replayed in it against DOS's goldens
    python3 tools/test.py --full        the same, then the tests and every session again in a build with the
                                        address and undefined-behaviour sanitizers
    python3 tools/test.py --no-game     only what needs no game data (GitHub's job)
    python3 tools/test.py --port EXE [SESSION ...]      only these sessions (default all), in this build
                                        (a Windows one, u8port.exe with its DLLs beside it, runs in Wine
                                        here, with a Wine folder of its own: build/wine)
    -j N                                sessions at a time (2)

The sessions need U8_GAMEDATA, the English game's folder, and those of sessions.toml the made saves that
`tools/rp.py golden` leaves in build/replay/golden-work. U8PORT_ROM_FONT=FILE gives the text screens DOS's
letters; without it a picture of the cheat menu differs. Runs go in build/test, with each one's log.

A session passes when the game's state is DOS's at every checkpoint: items, people, flags, clock and both random
seeds. A picture that differs is counted beside it. KERNEL.DAT, and the saves that hold it, always differ (stale
bytes in DOS's) and are not counted.
"""
import argparse, os, shutil, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'build' / 'test'
PY = sys.executable
SANITIZE = 'address,undefined'
rows = []


def row(name, ok, note='', secs=None):
    rows.append(ok)
    print(f'{"ok  " if ok else "FAIL"}  {name:<34} {"" if secs is None else f"{secs:5.0f} s"}  {note}', flush=True)


def step(name, *cmd):
    """a command that must end with 0; its last line goes in the table, all of it in build/test"""
    t = time.time()
    r = subprocess.run([str(c) for c in cmd], cwd=ROOT, capture_output=True, text=True)
    out = r.stdout + r.stderr
    (OUT / (name.replace(' ', '-').replace('/', '-') + '.log')).write_text(out)
    last = (out.strip().splitlines() or [''])[-1][:100]
    row(name, r.returncode == 0, last, time.time() - t)
    return r.returncode == 0


def side_by_side(steps):
    with ThreadPoolExecutor(2) as ex:
        return all(list(ex.map(lambda s: step(*s), steps)))


def goldens():
    sys.path.insert(0, str(ROOT / 'tools'))
    argv, sys.argv = sys.argv, ['rp.py']
    import rp
    sys.argv = argv
    return rp


def start_folder(rp, name, home):
    """the saved games a session starts from; False when its made save is not here"""
    made = Path(rp.G.WORK) / name / 'made' / 'out' / 'G'
    if name in rp.MADE and not made.is_dir():
        return False
    shutil.rmtree(home, ignore_errors=True)
    if name in rp.MADE:
        shutil.copytree(made, home)
    else:
        home.mkdir(parents=True)
        shutil.copytree(Path(os.environ['U8_GAMEDATA']) / 'SAVEGAME', home / 'SAVEGAME')
    for p in [home, *home.rglob('*')]:
        p.chmod(p.stat().st_mode | 0o200)
    return True


def judge(rp, name, home):
    """(state equal, note) of a run against the golden"""
    g = rp.G.load_golden(name)
    if not g:
        return False, 'no golden'
    if why := rp.G.stale(name, g):
        return False, 'stale golden: ' + '; '.join(w for _, w in why)
    ours = rp.R.read_dump(str(home))
    pictures, n = 0, 0
    for e, ck in zip(g['checkpoints'], ours):
        if e['ck'] != rp.G.header(ck):
            return False, f'checkpoint {n}: went another way ({rp.G.label(e["ck"])}; here {rp.G.label(rp.G.header(ck))})'
        mine = rp.G.canon(ck)
        bad = sorted(t for t in set(mine) | set(e['secs']) if mine.get(t) != e['secs'].get(t))
        if set(bad) - {'SCRN', 'PAL'}:
            return False, f'checkpoint {n} ({rp.G.label(e["ck"])}): {", ".join(bad)} differ'
        pictures += bool(bad)
        n += 1
    if len(ours) != len(g['checkpoints']):
        return False, f'{len(ours)} checkpoints of {len(g["checkpoints"])}'
    saves, want = rp.G.save_hashes(str(home)), g.get('saves', {})
    other = [f for f in sorted(set(saves) | set(want)) if saves.get(f) != want.get(f)
             and not (f in saves and f in want and ('KERNEL.DAT' in f or 'U8SAVE.' in f))]
    if other:
        return False, 'saved game: ' + ', '.join(other)
    return True, f'{n} checkpoints' + (f', {pictures} picture{"s" * (pictures > 1)} differ' if pictures else '')


def runner(port):
    """what starts a build: Wine for a Windows one elsewhere"""
    if port.suffix != '.exe' or os.name == 'nt':
        return [str(port)], {}
    env = dict(WINEPREFIX=str(ROOT / 'build' / 'wine'), WINEDEBUG='-all', WINEDLLOVERRIDES='mscoree,mshtml=')
    if not (ROOT / 'build' / 'wine' / 'system.reg').exists():       # made once, before two sessions ask for it
        subprocess.run(['wineboot', '-i'], env=dict(os.environ, **env), capture_output=True)
    return ['wine', str(port)], env


def session(rp, name, port, tag, limit):
    home, t = OUT / tag / name, time.time()
    if not start_folder(rp, name, home):
        return name, False, 'its made save is missing: tools/rp.py golden ' + name, 0
    env = dict(os.environ, U8PORT_SAVE_FOR='replay', **rp.DUMPS,
               ASAN_OPTIONS='detect_stack_use_after_return=0:detect_leaks=0:handle_segv=0:handle_sigfpe=0',
               UBSAN_OPTIONS='print_stacktrace=1')
    start, more = runner(port)
    env.update(more)
    with open(home / 'log', 'w') as log:
        try:
            code = subprocess.run([*start, '--data', os.environ['U8_GAMEDATA'], '--home', str(home), '--hidden', '--no-audio',
                                   '--replay', str(rp.G.rec_of(name))], stdout=log, stderr=log, env=env, timeout=limit).returncode
        except subprocess.TimeoutExpired:
            code = f'stopped after {limit} s'
    text = (home / 'log').read_text(errors='replace')
    report = next((l for l in text.splitlines() if 'runtime error:' in l or 'ERROR: AddressSanitizer' in l), None)
    if report:
        ok, note = False, report[-150:]
    elif code:
        ok, note = False, f'ended with {code} (log: {(home / "log").relative_to(ROOT)})'
    else:
        ok, note = judge(rp, name, home)
    if ok:
        (home / 'STATE.OUT').unlink(missing_ok=True)       # some 40 MB each, the quest's 2.5 GB
    return name, ok, note, time.time() - t


def sessions(names, port, tag, jobs, limit):
    rp = goldens()
    names = names or rp.G.SESSIONS
    # the longest recordings first
    names = sorted(names, key=lambda n: -os.path.getsize(rp.G.rec_of(n)))
    runner(port)
    good = 0
    with ThreadPoolExecutor(jobs) as ex:
        for name, ok, note, secs in ex.map(lambda n: session(rp, n, port, tag, limit), names):
            row(('' if tag == 'plain' else tag + ' ') + name, ok, note, secs)
            good += ok
    print(f'      {good} of {len(names)} sessions as in DOS', flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('sessions', nargs='*')
    ap.add_argument('--full', action='store_true')
    ap.add_argument('--no-game', action='store_true')
    ap.add_argument('--port', metavar='EXE')
    ap.add_argument('-j', type=int, default=2, metavar='N')
    a = ap.parse_args()
    OUT.mkdir(parents=True, exist_ok=True)
    if not a.no_game and not os.path.isdir(os.path.join(os.environ.get('U8_GAMEDATA', ''), 'STATIC')):
        sys.exit('test.py: U8_GAMEDATA is not the game\'s folder (--no-game checks what needs none)')
    if a.port:
        sessions(a.sessions, Path(a.port).resolve(), 'given', a.j, 3600)
        return not all(rows)
    side_by_side([('repocheck', PY, 'tools/repocheck.py'), ('widths', PY, 'tools/widths.py', '--check'),
                  ('intrinsics table', PY, 'tools/genintrinsics.py', '--check'),
                  ('saved game formats', PY, 'tools/gensavefmt.py', '--check')])
    step('sources for the host', PY, 'tools/portmeasure.py')
    step('port tests', PY, 'tools/porttest.py')
    port = OUT / 'u8port'
    if step('build', PY, 'tools/portlink.py', '--keep', 'build/portobj', '--link', port) and not a.no_game:
        sessions(a.sessions, port, 'plain', a.j, 900)
    if a.full:
        step('port tests, sanitized', PY, 'tools/porttest.py', '--sanitize')
        port = OUT / 'u8port-sanitized'
        if step('build, sanitized', PY, 'tools/portlink.py', '--sanitize', SANITIZE, '--keep', 'build/portobj-sanitized',
                '--link', port) and not a.no_game:
            sessions(a.sessions, port, 'sanitized', a.j, 3600)
    bad = rows.count(False)
    print('all pass' if not bad else f'{bad} FAILED')
    return bad > 0


if __name__ == '__main__':
    sys.exit(main())

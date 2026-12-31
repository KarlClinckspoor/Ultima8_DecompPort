#!/usr/bin/env python3
"""What the sessions run of the game, and what they never reach: docs/COVERAGE.md. A session proves the port equal to
DOS only in the code it runs, so the functions listed there are unproved, and the list is where to record new sessions
from. Ultima VI's tools/coverage.py is the model.

    python3 tools/coverage.py [-j N] [--out FILE]
        builds the port with counters (build/coverage), replays every session of tests/replay/ in it against DOS's
        goldens (N at once, default 3) and writes the page. A session that is not DOS's stops it: its counters say nothing.
    python3 tools/coverage.py --no-run
        only the page, from the counters of the last run

U8_GAMEDATA as for tools/test.py. It needs clang and its llvm-profdata and llvm-cov.
"""
import argparse
import collections
import glob
import json
import os
import re
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / 'tools'))
import test                                                          # noqa: E402

BUILD = ROOT / 'build/coverage'
EXE, RAW, SUM = BUILD / 'u8port', BUILD / 'raw', BUILD / 'all.profdata'
COUNT = '-fprofile-instr-generate -fcoverage-mapping'
PARTS = (('source/ITEM/', 'items, people and combat'), ('source/U8/', 'the engine and its windows'), ('source/SOUND/', 'sound'),
         ('source/XCACHE/', 'the resource cache'), ('source/ZACKCMP/', 'packed shapes'), ('source/UNK/', 'usecode'))
# What a player never sees: the makers' debugger and the windows only it uses, and what runs when something is broken.
TOOLS = re.compile(r'DEBUG|FILEBOX|WRITSKP|TEXTEDIT|TBUTTON|SBUTTON|LISTBOX|SCROLBAR|MSGPROC|PROFILER|HANDLES|ERROR|CEXIT|DESKIP|FVINFO|BALLS')


def llvm(tool):
    """TOOL of the clang that builds the port"""
    v = subprocess.run(['clang', '-dumpversion'], capture_output=True, text=True, check=True).stdout.split('.')[0]
    for c in (f'{tool}-{v}', f'/usr/lib/llvm-{v}/bin/{tool}', tool):
        if shutil.which(c):
            return c
    sys.exit(f'coverage: no {tool} for clang {v}')


def replay(jobs):
    BUILD.mkdir(parents=True, exist_ok=True)
    r = subprocess.run([sys.executable, 'tools/portlink.py', '--cxx', f'clang++ {COUNT}', '--cc', f'clang {COUNT}', '--keep', BUILD / 'obj',
                        '--link', EXE], cwd=ROOT, capture_output=True, text=True)
    if r.returncode:
        sys.exit('coverage: the port did not build:\n' + (r.stdout + r.stderr)[-3000:])
    shutil.rmtree(RAW, ignore_errors=True)
    os.environ['LLVM_PROFILE_FILE'] = str(RAW / '%p.profraw')
    rp = test.goldens()
    names = sorted(rp.G.SESSIONS, key=lambda n: -os.path.getsize(rp.G.rec_of(n)))
    bad = []
    with ThreadPoolExecutor(jobs) as ex:
        for name, ok, note, secs in ex.map(lambda n: test.session(rp, n, EXE, 'coverage', 1800), names):
            test.row(name, ok, note, secs)
            if not ok:
                bad.append(name)
    if bad:
        sys.exit('coverage: not as in DOS, no page written: ' + ' '.join(bad))
    subprocess.run([llvm('llvm-profdata'), 'merge', '-sparse', *glob.glob(str(RAW / '*.profraw')), '-o', SUM], check=True)


def counters():
    """{file: ({(line, column): [runs, name]}, lines run, lines)} of the game's sources. A function in a header is one, however
    many sources include it, as is a template."""
    r = subprocess.run([llvm('llvm-cov'), 'export', EXE, f'-instr-profile={SUM}'], capture_output=True, text=True, check=True)
    d = json.loads(r.stdout)['data'][0]
    here = str(ROOT) + '/'
    out = {}
    for f in d['files']:
        if f['filename'].startswith(here + 'source/'):
            c = f['summary']['lines']
            out[f['filename'][len(here):]] = ({}, c['covered'], c['count'])
    for f in d['functions']:
        name = f['filenames'][0][len(here):]
        if name in out:
            at = out[name][0].setdefault(tuple(f['regions'][0][:2]), [0, f['name'].split(':')[-1]])
            at[0] = max(at[0], f['count'])
    every = [v for f in out.values() for v in f[0].values()]
    plain = subprocess.run(['c++filt', '-p'], input='\n'.join(v[1] for v in every), capture_output=True, text=True, check=True).stdout
    for v, n in zip(every, plain.splitlines()):
        v[1] = n
    return out


def usecode_calls(got):
    """(the functions the game's scripts can call that ran, those that did not)"""
    table = (ROOT / 'ultima8-portable/editor/src/data/intrinsics.inc').read_text()
    names = {n.split('(')[0] for n in re.findall(r'^\t\{"([^"]+)"', table, re.M)}
    ran = collections.Counter()
    for f in got.values():
        for runs, name in f[0].values():
            ran[name.replace('::bc_', '::').removeprefix('bc_')] += runs     # bc_: the script's own way in
    return sorted(n for n in names if ran[n]), sorted(n for n in names if not ran[n])


def pct(a, b):
    return f'{a:,} of {b:,} ({100 * a // b}%)' if b else '-'


def page(got):
    def row(title, files):
        fs = [v for f in files for v in got[f][0].values()]
        return f'| {title} | {pct(sum(v[0] > 0 for v in fs), len(fs))} | {pct(sum(got[f][1] for f in files), sum(got[f][2] for f in files))} |'

    play_ = [f for f in got if not TOOLS.search(f)]
    tools = [f for f in got if TOOLS.search(f)]
    yes, no = usecode_calls(got)
    o = ['# What the sessions reach', '',
         'Written by `python3 tools/coverage.py`: the port replaying every session of `tests/replay/`, each as in DOS. The sessions',
         'prove the port equal to DOS only in the code they run. A function listed under "Never run" is unproved.', '',
         '| Part | Functions run | Lines run |', '|---|---|---|', row('**The game**', play_)]
    o += [row(f'{title} (`{key}`)', [f for f in play_ if f.startswith(key)]) for key, title in PARTS if any(f.startswith(key) for f in play_)]
    o += [row("**The makers' tools, and what runs only when something is broken**", tools), '',
          f'The scripts of the game (usecode) can call {len(yes) + len(no)} of its functions; {len(yes)} ran.', '',
          'A function that is never run is not always one a player could reach: some are called by nothing that was shipped.', '',
          '## Never run: what scripts can call', '', ', '.join(f'`{n}`' for n in no), '']
    for title, files in (('the game', play_), ("the makers' tools and broken things", tools)):
        o += [f'## Never run: {title}', '']
        for f in sorted(files, key=str.lower):
            never = [n for _, (runs, n) in sorted(got[f][0].items()) if not runs]
            if never:
                o.append(f'- `{f}`: ' + ', '.join(f'`{n}`' for n in never))
        o.append('')
    o += ['## By file', '', '| File | Functions run | Lines run |', '|---|---|---|']
    o += [row(f'`{f}`', [f]) for f in sorted(got, key=str.lower) if got[f][0]]
    return '\n'.join(o) + '\n'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default=str(ROOT / 'docs/COVERAGE.md'))
    ap.add_argument('--no-run', action='store_true')
    ap.add_argument('-j', type=int, default=3)
    a = ap.parse_args()
    if not a.no_run:
        replay(a.j)
    text = page(counters())
    Path(a.out).write_text(text)
    print('\n'.join(l for l in text.splitlines() if l.startswith(('| **', 'The scripts'))))


if __name__ == '__main__':
    main()

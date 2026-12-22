#!/usr/bin/env python3
"""Check the Hero's journey's log (docs/JOURNEY.md): replay sessions of tests/replay without it and twice with it,
and compare what the runs leave (the replay's dumps and saved games) and the two logs.

    python3 tools/journeycheck.py --data GAME [--port build/u8port] [SESSION...]

Without a SESSION: devon, saves and ghoul. Only sessions that start from a new game work. Needs the game's files.
"""
import argparse, filecmp, json, os, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
EVENTS = {'new', 'start', 'step', 'save', 'restore', 'teleport', 'level', 'get', 'lose', 'hurt', 'stat', 'kill', 'talk',
          'death', 'resurrect', 'ending'}


def play(port, data, session, out, log, more=()):
    shutil.copytree(data / 'SAVEGAME', out / 'SAVEGAME')
    for p in out.rglob('*'):
        p.chmod(p.stat().st_mode | 0o200)
    cmd = [str(port), '--data', str(data), '--home', str(out), '--hidden', '--no-audio', '--replay',
           str(ROOT / 'tests' / 'replay' / f'{session}.rec')]
    cmd += more
    if log:
        cmd += ['--journey', str(out.parent / f'{out.name}.jsonl')]
    with open(out.parent / f'{out.name}.log', 'w') as f:
        return subprocess.run(cmd, stdout=f, stderr=f, timeout=300,
                              env={**os.environ, 'UWRPCK': '400', 'UWRPFULL': '0,ffffffff'}).returncode


def differing(a, b):
    names = {p.relative_to(d) for d in (a, b) for p in d.rglob('*') if p.is_file()}
    return sorted(str(n) for n in names if not ((a / n).exists() and (b / n).exists() and filecmp.cmp(a / n, b / n, False)))


def check(port, data, session, tmp):
    outs = [tmp / f'{session}-{k}' for k in ('off', 'on', 'again')]
    for k, out in enumerate(outs):
        out.mkdir()
        rc = play(port, data, session, out, k > 0)
        if rc:
            return [f'the replay ended with {rc}']
    # a save holds a few stale addresses (docs/PORT-EXHUME.md, "Saved games"), other ones each run
    own = differing(outs[1], outs[2])
    bad = [f'{n} is not the same with the log on' for n in differing(outs[0], outs[1]) if n not in own]
    bad += [f'{n} is another each run' for n in own if not n.upper().endswith('KERNEL.DAT') and 'SAVEGAME' not in n.upper()]
    logs = [(tmp / f'{o.name}.jsonl').read_text() for o in outs[1:]]
    if logs[0] != logs[1]:
        bad.append('two replays wrote different logs')
    head, *lines = [json.loads(l) for l in logs[0].splitlines()]
    if head['journey'] != 1 or head['game'] != 'u8' or len(head['fields']) != 9:
        bad.append(f'the header is {head}')
    if not lines or lines[0][0] != 'new':
        bad.append('the log does not begin with a new game')
    for l in lines:
        if len(l) != 9 or l[0] not in EVENTS or not (0 < l[1] < 256 and 0 <= l[2] < 256 and 0 <= l[3] < 256 and 0 <= l[4] < 251):
            bad.append(f'an odd entry: {l}')
    return bad or len(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--data', required=True, type=Path)
    ap.add_argument('--port', default=ROOT / 'build' / 'u8port', type=Path)
    ap.add_argument('sessions', nargs='*')
    args = ap.parse_args()
    failed = False
    with tempfile.TemporaryDirectory() as t, ThreadPoolExecutor(2) as pool:
        names = args.sessions or ['devon', 'saves', 'ghoul']
        for name, r in zip(names, pool.map(lambda n: check(args.port.resolve(), args.data.resolve(), n, Path(t)), names)):
            print(f'{name}: {r} entries, the same twice; the run is the same without the log' if isinstance(r, int)
                  else '\n'.join(f'{name}: {b}' for b in r[:10]))
            failed |= not isinstance(r, int)
    sys.exit(failed)


if __name__ == '__main__':
    main()

#!/usr/bin/env python3
"""Ultima 8's replay sessions and their golden references, as Ultima VI's port keeps them
(u6-decompiled, docs/PROVING_A_PORT.md): DOS judges a session once, and what it did is kept as digests, so
that the port can be checked without DOS.

    python3 tools/rp.py golden [NAME ... | all] [-j N] [--check | --missing]
        replay each session in DOS twice, at 60000 and at 45000 cycles, require the two runs identical
        (every dump, every saved game), and write tests/replay/golden/NAME/golden.json. --check writes
        nothing: the new runs are compared with the committed golden. --missing leaves out
        the sessions that have a good golden already (after a run that was cut short).
    python3 tools/rp.py verify NAME RUN
        compare RUN, a folder with a replay's STATE.OUT, SAVEGAME and GAMEDAT, with the golden: exit 1 with
        the first differences, 2 when the golden is missing or stale.
    python3 tools/rp.py status
        which sessions have a golden, and which goldens are stale.

It needs U8_GAMEDATA and U8_KIT (tests/replay/README.md), and DOSBox-X for golden. Exhume's golden.py makes
the digests. What this adds: the second run's other speed, the sessions that start from a made save
(tests/replay/sessions.toml), dumps that all hold the screen, and the digests of the files a session starts from.
A golden holds no game data.
"""
import argparse, hashlib, json, os, re, shlex, shutil, struct, subprocess, sys, time, tomllib
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ARGV = sys.argv[1:]
sys.argv[1:] = ['--config', os.path.join(ROOT, 'exhume.toml')]       # read by golden.py's import
sys.path.insert(0, os.path.join(ROOT, 'exhume', 'tools'))
import golden as G                                                   # noqa: E402

R, RC = G.R, G.RC
CYCLES = (60000, 45000)
# every dump full, so that the screen is in every checkpoint; part of what a golden is
DUMPS = {'UWRPCK': '400', 'UWRPFULL': '0,ffffffff'}
BOTH = False                # a session's two DOS runs side by side: when there are more jobs than sessions
MADE = tomllib.load(open(os.path.join(RC.sessions, 'sessions.toml'), 'rb'))


def loaded(d):
    """The part of an NE program that DOS loads: the headers and every segment with its relocations, up to
    the debugger's information that the linker puts after them (signature NB02). A change to a header
    that alters only the debugger's type numbers leaves it as it was."""
    at, = struct.unpack_from('<I', d, 0x3C)
    count, = struct.unpack_from('<H', d, at + 0x1C)
    table, = struct.unpack_from('<H', d, at + 0x22)
    nonres, size = struct.unpack_from('<IH', d, at + 0x2C)
    shift, = struct.unpack_from('<H', d, at + 0x32)
    end = nonres + size
    for k in range(count):
        sector, length, flags, _ = struct.unpack_from('<4H', d, at + table + 8 * k)
        if sector:
            e = (sector << shift) + (length or 0x10000)
            end = max(end, e + (2 + 8 * struct.unpack_from('<H', d, e)[0] if flags & 0x100 else 0))
    return d[:end]


def code_sha():
    """The replay build's code and data, as loaded (loaded), without the time of day in them (MAIN.C's
    TimeOfBuild): DOSBox-X's clock at that compile depends on the host's load. The golden of a session
    no longer describes a build whose code_sha differs."""
    d, n = re.subn(rb'(Jan 01 1993\0)\d\d:\d\d:\d\d\0', rb'\g<1>00:00:00\0', loaded(open(R.exe_path(), 'rb').read()))
    if n != 1: sys.exit(f'rp: {n} build times in {R.exe_path()}, not one')
    return hashlib.sha256(d).hexdigest()


BUILD_TIME = b'00:02:21'      # the goldens' screens show the 2 of 21


def pin_build_time():
    """Gives the replay build a fixed TimeOfBuild. The cheats' title line prints it, and what that line
    leaves in the text memory shows in the screen of the next dump: a build a second later would not match."""
    exe = R.exe_path()
    old = open(exe, 'rb').read()
    new, n = re.subn(rb'(Jan 01 1993\0)\d\d:\d\d:\d\d\0', rb'\g<1>' + BUILD_TIME + rb'\0', old)
    if n != 1: sys.exit(f'rp: {n} build times in {exe}, not one')
    if new != old: open(exe, 'wb').write(new)


def tree(d):
    return {os.path.relpath(os.path.join(p, f), d).replace(os.sep, '/').upper(): G.sha256(os.path.join(p, f))
            for p, _, fs in sorted(os.walk(d)) for f in sorted(fs)} if d else {}


def start_files(stage):
    """What a session starts from: the game's own saved-game folders, with the stage's files over them."""
    out = {}
    for s in RC.saves:
        d = os.path.join(R.DATA, s)
        if os.path.isdir(d): out.update({f'{s}/{k}': v for k, v in tree(d).items()})
    out.update(tree(stage))
    return out


def make_stage(name, base_run):
    """The folder whose files go over the game's for session NAME: the build's UNKCOFF.DAT, and the
    made save of a session in sessions.toml."""
    stage = os.path.join(G.WORK, name, 'stage')
    shutil.rmtree(stage, ignore_errors=True)
    os.makedirs(os.path.join(stage, 'USECODE'))
    shutil.copy(os.path.join(os.path.dirname(R.exe_path()), 'UNKCOFF.DAT'), os.path.join(stage, 'USECODE'))
    if name in MADE:
        made = os.path.join(G.WORK, name, 'made')
        shutil.rmtree(made, ignore_errors=True); os.makedirs(made)
        src = os.path.join(made, 'run'); os.makedirs(src)            # the scripts read RUN/G
        os.symlink(base_run, os.path.join(src, 'G'))
        script, *kit = shlex.split(MADE[name]['make'])
        subprocess.run([sys.executable, os.path.join(ROOT, script), src, os.path.join(made, 'out'), *kit], check=True)
        for s in RC.saves: shutil.copytree(os.path.join(made, 'out', 'G', s), os.path.join(stage, s))
    return stage


def dos_run(name, k, stage):
    """Run K (1 or 2) of session NAME in DOS: (seconds, None or what went wrong)."""
    d = os.path.join(G.WORK, name, f'dos{k}')
    shutil.rmtree(d, ignore_errors=True)
    t = time.time()
    with open(os.path.join(G.WORK, name, f'dos{k}.log'), 'w') as log:
        # a process of its own: the cycles are set in Exhume's configuration
        r = subprocess.run([sys.executable, os.path.abspath(__file__), '_dos', name, d, stage, str(CYCLES[k - 1])],
                           stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, **DUMPS))
    s = time.time() - t
    G.say(f'  {name}: DOS run {k} ({CYCLES[k - 1]} cycles) {"done" if r.returncode == 0 else "FAILED"} in {s:.0f} s')
    return s, None if r.returncode == 0 and os.path.exists(os.path.join(d, 'STATE.OUT')) else f'DOS run {k} failed ({d}.log)'


def one_dos(name, out, stage, cycles):
    conf = open(RC.dosbox_conf).read()
    if conf.count('cycles=fixed 60000\n') != 1: sys.exit('rp: dosbox-x.conf has no "cycles=fixed 60000"')
    RC.dosbox_conf = os.path.join(G.WORK, name, f'cycles-{cycles}.conf')
    open(RC.dosbox_conf, 'w').write(conf.replace('cycles=fixed 60000\n', f'cycles=fixed {cycles}\n'))
    return R.run_dos(out, G.rec_of(name), stage=stage, backend='dosbox-x', exe=R.exe_path(),
                     timeout=int(os.environ.get('EXHUME_DOS_TIMEOUT') or 5400))


def meta(name, run, stage):
    rec = G.rec_of(name)
    return {
        'format': G.FORMAT,
        'session': name,
        'recording': {'path': G.rel(rec), 'sha256': G.sha256(rec)},
        'cfg': None,
        'start': start_files(stage),
        # exe_sha256 is the whole file, which Exhume's replay notes a change of; code_sha256 is rp's
        'replay_build': {'code_sha256': code_sha(), 'exe_sha256': G.sha256(R.exe_path())},
        'dos': {'backend': 'dosbox-x', 'cycles': list(CYCLES), 'identical': True, 'dumps': DUMPS},
        'digest': 'BLAKE2b-64 of each section (exhume/tools/golden.py, canon)',
        'saves': G.save_hashes(run),
    }


def stale(name, g):
    out = [why for _, why in G.stale(name, g)]
    if os.path.exists(R.exe_path()) and g['replay_build'].get('code_sha256') != code_sha():
        out.append(f'the code of {G.rel(R.exe_path())} differs from the build that made the golden')
    if g['dos']['dumps'] != DUMPS: out.append('the dumps are not those the golden was made with')
    return out


def compare(name, run, kind):
    """(exit status, lines) of RUN against NAME's golden."""
    g = G.load_golden(name)
    if not g: return 2, ['no golden']
    why = stale(name, g)
    if why: return 2, ['stale: ' + '; '.join(why)]
    ok, lines = G.compare_golden(name, g, run, kind)
    return 0 if ok else 1, lines


def golden(name, base, check, keep):
    m = make_golden(name, base, check, keep)
    G.say(f'{name}: {m}')
    return m


def make_golden(name, base, check, keep):
    try: stage = make_stage(name, base.result() if base else None)
    except Exception as e: return f'FAILED: no starting save: {e}'
    if BOTH:
        with ThreadPoolExecutor(2) as two: runs = list(two.map(lambda k: dos_run(name, k, stage), (1, 2)))
    else:
        runs = [dos_run(name, 1, stage)]
        if runs[0][1]: return 'FAILED: ' + runs[0][1]
        runs.append(dos_run(name, 2, stage))
    d1, d2 = (os.path.join(G.WORK, name, f'dos{k}') for k in (1, 2))
    for _, bad in runs:
        if bad: return 'FAILED: ' + bad
    report = os.path.join(G.WORK, name, 'two-runs.txt')
    with open(report, 'w') as f:
        me = [sys.executable, os.path.join(ROOT, 'exhume', 'tools', 'replay.py'), '--config', os.path.join(ROOT, 'exhume.toml')]
        bad = [c for c in (['compare', d1, d2, '--same-build'], ['saves', d1, d2])
               if subprocess.run(me + c, stdout=f, stderr=f).returncode]
    if bad: return f'FAILED: the two DOS runs differ in their {" and ".join("dumps" if c[0] == "compare" else "saved games" for c in bad)} ({report})'
    if check:
        r, lines = compare(name, d1, 'DOS')
        msg = 'identical to the committed golden' if r == 0 else '\n    '.join(['DIFFERS from the committed golden:'] + lines)
    else: msg = f'{G.write_golden(name, d1, meta(name, d1, stage))} checkpoints written'
    shutil.rmtree(d2)                                                # the dumps are large
    if not keep: os.remove(os.path.join(d1, 'STATE.OUT'))
    return f'{msg} (DOS twice identical, {runs[0][0]:.0f} and {runs[1][0]:.0f} s)'


def cmd_golden(names, jobs, check, keep):
    global BOTH
    BOTH = jobs >= 2 * len(names)
    R.build(quiet=True)
    pin_build_time()
    bases = sorted({MADE[n]['from'] for n in names if n in MADE})
    ready = {}
    with ThreadPoolExecutor(jobs) as ex, ThreadPoolExecutor(len(bases) or 1) as bx:
        def base_run(b):
            """a folder with what session b leaves in DOS, for the saves made from it"""
            d = os.path.join(G.WORK, b, 'base')
            if os.path.islink(d): os.unlink(d)           # what an earlier run with b among its names left
            shutil.rmtree(d, ignore_errors=True)
            stage = make_stage(b, None) if b not in names else os.path.join(G.WORK, b, 'stage')
            if b in names:
                bad = runs[b].result()
                if 'FAILED' in bad: raise RuntimeError(f'{b} failed')
                os.symlink(os.path.join(G.WORK, b, 'dos1'), d)
            else:
                _, bad = dos_run(b, 1, stage)
                if bad: raise RuntimeError(bad)
                os.rename(os.path.join(G.WORK, b, 'dos1'), d)
            return d
        # the sessions others start from go first; the made ones wait in threads of their own
        runs = {n: ex.submit(golden, n, None, check, keep) for n in sorted(names, key=lambda n: n not in bases) if n not in MADE}
        ready = {b: bx.submit(base_run, b) for b in bases}
        for b in ready.values(): b.exception()
        for n in names:
            if n in MADE: runs[n] = ex.submit(golden, n, ready[MADE[n]['from']], check, keep)
        out = {n: runs[n].result() for n in names}
    print('\n== golden' + (' --check' if check else ''))
    for n, m in out.items(): print(f'  {n:20s} {m}')
    return any('FAILED' in m or 'DIFFERS' in m for m in out.values())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('golden'); p.add_argument('names', nargs='*'); p.add_argument('-j', type=int, default=3)
    p.add_argument('--check', action='store_true'); p.add_argument('--missing', action='store_true'); p.add_argument('--keep', action='store_true', help="keep the first run's dump")
    p = sub.add_parser('verify'); p.add_argument('name'); p.add_argument('run')
    sub.add_parser('status')
    p = sub.add_parser('_dos'); [p.add_argument(x) for x in ('name', 'out', 'stage', 'cycles')]
    a = ap.parse_args(ARGV)
    if a.cmd == '_dos': return one_dos(a.name, a.out, a.stage, a.cycles)
    if a.cmd == 'golden':
        names = G.SESSIONS if a.names in ([], ['all']) else a.names
        for n in names:
            if n not in G.SESSIONS: sys.exit(f'rp: no recording {G.rel(G.rec_of(n))}')
        if a.missing: names = [n for n in names if not (g := G.load_golden(n)) or stale(n, g)]
        return cmd_golden(names, a.j, a.check, a.keep)
    if a.cmd == 'verify':
        r, lines = compare(a.name, a.run, 'run')
        print(f'{a.name}: ' + ('identical to the golden' if r == 0 else '\n  '.join(['NOT the golden'] + lines)))
        return r
    bad = 0
    for n in G.SESSIONS:
        g = G.load_golden(n)
        why = stale(n, g) if g else ['no golden']
        bad |= bool(why)
        print(f'  {n:20s} ' + ('; '.join(why) or f'{len(g["checkpoints"])} checkpoints'))
    return bad


if __name__ == '__main__':
    sys.exit(main())

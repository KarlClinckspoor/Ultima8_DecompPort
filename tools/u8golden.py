#!/usr/bin/env python3
r"""Goldens: a session replayed in DOS, as digests and screens, and the port checked against them.

    uv run python tools/u8golden.py make SESSION_DIR --name NAME [--exe U8RP.EXE] [--game DIR]
                                    [--replace] [--cycles N] [--timeout S] [--keep]
        Replay the session in DOS twice (tools/dos/run.py), require the two STATE.OUT files (and
        RPCALLS.OUT, if written) to be byte-identical (gate G5), and write goldens/NAME/:
        golden.json and scr-<index>.png for each checkpoint with a screen. Nothing is written
        when the runs differ. An existing golden is replaced only with --replace, and then what
        changed is printed.
    uv run python tools/u8golden.py verify [NAME ...] [--port-exe Ultima8.exe] [--data DIR]
                                    [--sessions DIR] [--jobs N] [--out DIR]
        Replay each golden's session in the port (--home <temp> --replay <session> --dump
        <temp>, U8_DATA=<data>) and compare its STATE.OUT with the golden, checkpoint by
        checkpoint and section by section (gate G6). One line per session; exit 0 only if all
        match. With --out, a differing screen is written as DOS, port and difference PNGs.
    uv run python tools/u8golden.py compare DOS_STATE PORT_STATE [--out DIR]
        Two raw dumps: the first differing checkpoint and section, the differing fields (or the
        first differing byte), and DOS, port and difference PNGs of the first differing screen.

Every command takes --paths (default tools/dos/paths.toml); see tools/README.md for its keys.
A golden holds digests and PNGs only: no dump, no recording, no game data.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parent
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / 'dos'))
import u8state as S      # noqa: E402
import run as R          # noqa: E402

TOOL_VERSION = '1'
FORMAT = 1
STATE = 'STATE.OUT'
RPCALLS = 'RPCALLS.OUT'


# ------------------------------------------------------------------ hashing

def blake(b: bytes) -> str:
    return hashlib.blake2b(b, digest_size=32).hexdigest()


def sha256_file(p) -> str:
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def stage_sha256(stage) -> str | None:
    """SHA-256 over the stage folder: for each file, in order of its relative path (with '/',
    sorted by its UTF-8 bytes), the path, a NUL, the size as 8 bytes little-endian, the bytes.
    None if there is no stage folder."""
    stage = Path(stage)
    if not stage.is_dir():
        return None
    h = hashlib.sha256()
    files = sorted((p for p in stage.rglob('*') if p.is_file()),
                   key=lambda p: p.relative_to(stage).as_posix().encode('utf-8'))
    for p in files:
        data = p.read_bytes()
        h.update(p.relative_to(stage).as_posix().encode('utf-8') + b'\0')
        h.update(len(data).to_bytes(8, 'little'))
        h.update(data)
    return h.hexdigest()


def read_header(rec) -> dict:
    """SESSION.U8R's text header: key -> value, with `arg` collected as a list."""
    raw = Path(rec).read_bytes()
    out: dict = {'arg': []}
    lines = iter(raw.split(b'\n'))
    first = next(lines, b'').rstrip(b'\r')
    if first != b'U8REC 1':
        raise SystemExit(f'{rec}: not a recording (first line {first[:20]!r})')
    for line in lines:
        line = line.rstrip(b'\r').decode('latin-1')
        if line == 'end':
            return out
        k, _, v = line.partition('=')
        if k == 'arg':
            out['arg'].append(v)
        else:
            out[k] = v
    raise SystemExit(f'{rec}: the header has no end')


# ------------------------------------------------------------------ digests and comparison

def checkpoint_digests(dump: S.Dump) -> list[dict]:
    out = []
    for cp in dump.checkpoints:
        out.append({
            'index': cp.index, 'game_ms': cp.game_ms, 'kind': cp.kind,
            'screen': f'scr-{cp.index}.png' if len(cp.section('SCR ').data) == S.SCR_LEN else None,
            'sections': {S.name_of(s.tag): {'blake2b': blake(s.data), 'length': len(s.data)}
                         for s in cp.sections},
        })
    return out


def first_difference(a: list[dict], b: list[dict], names=('golden', 'port')):
    """The first place two digest lists differ, as (checkpoint index, section name or None,
    message); None if they are equal."""
    na, nb = names
    for x, y in zip(a, b):
        i = x['index']
        for key in ('game_ms', 'kind'):
            if x[key] != y[key]:
                return i, None, f'checkpoint {i}: {key} {x[key]} ({na}) != {y[key]} ({nb})'
        for tag in list(x['sections']) + [t for t in y['sections'] if t not in x['sections']]:
            sx, sy = x['sections'].get(tag), y['sections'].get(tag)
            if sx != sy:
                detail = ('missing in ' + (na if sx is None else nb) if sx is None or sy is None
                          else f'length {sx["length"]} ({na}) vs {sy["length"]} ({nb})'
                          if sx['length'] != sy['length'] else 'digest differs')
                return i, tag, f'checkpoint {i} (game {x["game_ms"]} ms), section {tag}: {detail}'
    if len(a) != len(b):
        n = min(len(a), len(b))
        return n, None, f'{len(a)} checkpoints ({na}) != {len(b)} ({nb}); the first {n} match'
    return None


def differing_sections(x: dict, y: dict) -> list[str]:
    return [t for t in x['sections'] if x['sections'][t] != y['sections'].get(t)]


def problems_text(problems, limit=3) -> str:
    """Problems on one line: the errors' count and the first few."""
    errors = [p for p in problems if not p.warning] or problems
    text = '; '.join(str(p) for p in errors[:limit])
    more = (f'; ... {len(errors) - limit} more (tools/u8state.py dump shows all)'
            if len(errors) > limit else '')
    return f'{len(errors)} problem{"s" if len(errors) != 1 else ""}: {text}{more}'


# ------------------------------------------------------------------ golden files

def goldens_dir(args, paths) -> Path:
    return Path(args.goldens or paths.get('goldens') or REPO / 'goldens')


def load_golden(d: Path) -> dict:
    return json.loads((d / 'golden.json').read_text())


def golden_changes(old: dict, new: dict) -> list[str]:
    """What --replace changes, in lines."""
    lines = []

    def walk(a, b, prefix):
        for k in sorted(set(a) | set(b)):
            if k == 'checkpoints':
                continue
            va, vb = a.get(k), b.get(k)
            if isinstance(va, dict) and isinstance(vb, dict):
                walk(va, vb, f'{prefix}{k}.')
            elif va != vb:
                lines.append(f'{prefix}{k}: {va!r} -> {vb!r}')
    walk(old, new, '')
    oc, nc = old.get('checkpoints', []), new.get('checkpoints', [])
    d = first_difference(oc, nc, ('old', 'new'))
    if d:
        changed = sum(1 for x, y in zip(oc, nc) if x != y)
        lines.append(f'checkpoints: first change at {d[2]}; {changed} of {min(len(oc), len(nc))} '
                     f'common checkpoints changed; count {len(oc)} -> {len(nc)}')
    if not lines:
        lines.append('nothing changed')
    return lines


def dos_runner(args, paths):
    """The real DOS replay: run.py with the golden settings."""
    def go(exe, game, session, work):
        return R.run(exe, game, session=session, collect=(STATE, RPCALLS), work=work,
                     cycles=args.cycles, timeout=args.timeout, stall=args.stall,
                     dosbox=args.dosbox, paths=paths)
    return go


def dosbox_info(args, paths) -> str:
    box = R.find_dosbox(args.dosbox, paths)
    return R.dosbox_version(box) if box else 'DOSBox-X (not found)'


def make(args, paths, runner=None, dosbox_version=None, out=print) -> int:
    session = Path(args.session)
    rec = session / 'SESSION.U8R'
    if not rec.exists():
        out(f'make: no SESSION.U8R in {session}')
        return 2
    header = read_header(rec)
    gdir = goldens_dir(args, paths) / args.name
    if (gdir / 'golden.json').exists() and not args.replace:
        out(f'make: {gdir} already holds a golden; a golden is never regenerated silently '
            f'(pass --replace to replace it and see what changed)')
        return 2
    exe = Path(args.exe or paths.get('replay_exe') or REPO / 'out' / 'U8RP.EXE')
    if not exe.exists():
        out(f'make: no replay executable at {exe}')
        return 2
    game = args.game or paths.get('game_english')
    runner = runner or dos_runner(args, paths)
    cycles = R.cycles_setting(args.cycles)

    with tempfile.TemporaryDirectory(prefix='u8golden-') as tmp:
        works = [Path(tmp) / f'run{i}' for i in (1, 2)]
        t = time.monotonic()
        with ThreadPoolExecutor(2) as ex:
            results = list(ex.map(lambda w: runner(exe, game, session, w), works))
        if args.keep:
            for i, r in enumerate(results, 1):
                shutil.copytree(r.work, Path(args.keep) / f'run{i}', dirs_exist_ok=True)
        for i, r in enumerate(results, 1):
            if r.status != 'exited' or r.exit_code is None:
                out(f'make {args.name}: DOS run {i} did not end cleanly ({r.status}, exit code '
                    f'{r.exit_code})')
                return 1
            if STATE not in r.files:
                last = (r.log.strip().splitlines() or ['(no output)'])[-1]
                out(f'make {args.name}: DOS run {i} wrote no {STATE} (exit code {r.exit_code}); '
                    f'its last line: {last}')
                return 1
        blobs = [{n: p.read_bytes() for n, p in r.files.items()} for r in results]
        dumps = []
        for i, blob in enumerate(blobs, 1):
            try:
                dumps.append(S.parse(blob[STATE], complete=True))
            except S.DumpError as e:
                out(f'make {args.name}: DOS run {i}: {STATE} is not a valid dump: '
                    + problems_text(e.problems) + '; nothing written')
                return 1
        a, b = blobs
        if a[STATE] != b[STATE]:
            d = first_difference(checkpoint_digests(dumps[0]), checkpoint_digests(dumps[1]),
                                 ('run 1', 'run 2'))
            out(f'make {args.name}: G5 FAIL: the two DOS runs differ: '
                + (d[2] if d else 'in bytes the parser does not show (header?)'))
            if d and d[1]:
                c1, c2 = dumps[0].checkpoints[d[0]], dumps[1].checkpoints[d[0]]
                for line in S.section_diff(d[1], c1.section(d[1]).data, c2.section(d[1]).data,
                                           names=('run 1', 'run 2')):
                    out(f'    {line}')
            out('nothing written')
            return 1
        if a.get(RPCALLS) != b.get(RPCALLS):
            off = S.first_diff(a.get(RPCALLS, b''), b.get(RPCALLS, b''))
            out(f'make {args.name}: G5 FAIL: {RPCALLS} differs between the two DOS runs '
                f'(first differing byte {off}); nothing written')
            return 1
        if results[0].exit_code != results[1].exit_code:
            out(f'make {args.name}: G5 FAIL: DOS exit codes {results[0].exit_code} and '
                f'{results[1].exit_code}; nothing written')
            return 1
        dump = dumps[0]
        golden = {
            'format': FORMAT,
            'name': args.name,
            'tool_version': TOOL_VERSION,
            'session': {
                'sha256': sha256_file(rec),
                'stage_sha256': stage_sha256(session / 'stage'),
                'data_fingerprint': header.get('data'),
                'quantum': header.get('quantum'), 'music': header.get('music'),
                'args': header.get('arg', []), 'rp': header.get('rp'),
            },
            'replay_exe': {'file': exe.name, 'sha256': sha256_file(exe)},
            'dosbox': {'version': dosbox_version or dosbox_info(args, paths), 'cycles': cycles},
            'dos_exit_code': results[0].exit_code,
            'dump_version': dump.version,
            'rpcalls': ({'blake2b': blake(a[RPCALLS]), 'length': len(a[RPCALLS])}
                        if RPCALLS in a else None),
            'checkpoints': checkpoint_digests(dump),
        }
        old = load_golden(gdir) if (gdir / 'golden.json').exists() else None
        stage = gdir.with_name(gdir.name + '.new')
        if stage.exists():
            shutil.rmtree(stage)
        stage.mkdir(parents=True)
        for cp in dump.checkpoints:
            if len(cp.section('SCR ').data) == S.SCR_LEN:
                S.scr_png(cp.section('SCR ').data, stage / f'scr-{cp.index}.png')
        (stage / 'golden.json').write_text(json.dumps(golden, indent=1) + '\n')
        if gdir.exists():
            shutil.rmtree(gdir)
        stage.rename(gdir)
        screens = sum(1 for c in golden['checkpoints'] if c['screen'])
        out(f'make {args.name}: G5 PASS: two DOS runs identical, {len(dump.checkpoints)} checkpoints, '
            f'{screens} screens, {time.monotonic() - t:.0f} s; wrote {gdir}')
        if old is not None:
            out('replaced; what changed:')
            for line in golden_changes(old, golden):
                out(f'    {line}')
    return 0


# ------------------------------------------------------------------ verify

def port_runner(port_exe, data):
    """The real port replay; returns (exit code, output, path of STATE.OUT or None)."""
    def go(session, home, dumpdir):
        env = dict(os.environ, U8_DATA=str(data))
        p = subprocess.run([str(port_exe), '--home', str(home), '--replay', str(session),
                            '--dump', str(dumpdir)], env=env, capture_output=True, text=True,
                           errors='replace')
        st = Path(dumpdir) / STATE
        return p.returncode, p.stdout + p.stderr, st if st.exists() else None
    return go


def golden_screen(gdir: Path, entry: dict) -> bytes | None:
    """A golden screen's SCR bytes rebuilt from its PNG (pixel indices and the 6-bit palette:
    the PNG's 8-bit palette shifted back), or None."""
    from PIL import Image
    if not entry.get('screen') or not (gdir / entry['screen']).exists():
        return None
    img = Image.open(gdir / entry['screen'])
    pal = (img.getpalette() or [])[:768]
    pal += [0] * (768 - len(pal))
    return img.tobytes() + bytes(v >> 2 for v in pal)


def verify_one(name, gdir: Path, session: Path | None, runner, outdir=None) -> tuple[bool, str]:
    t = time.monotonic()
    golden = load_golden(gdir)
    if session is None:
        return False, f'FAIL {name}: no session folder (pass --sessions or add it to [sessions] in paths.toml)'
    rec = session / 'SESSION.U8R'
    if not rec.exists():
        return False, f'FAIL {name}: no SESSION.U8R in {session}'
    if sha256_file(rec) != golden['session']['sha256']:
        return False, f'FAIL {name}: {rec} is not the recording the golden was made from'
    if stage_sha256(session / 'stage') != golden['session']['stage_sha256']:
        return False, f'FAIL {name}: {session / "stage"} is not the stage the golden was made from'
    with tempfile.TemporaryDirectory(prefix='u8verify-') as tmp:
        home, dumpdir = Path(tmp) / 'home', Path(tmp) / 'dump'
        home.mkdir()
        dumpdir.mkdir()
        code, output, st = runner(session, home, dumpdir)
        secs = time.monotonic() - t
        if st is None:
            last = (output.strip().splitlines() or ['no output'])[-1]
            return False, f'FAIL {name}: the port wrote no {STATE} (exit {code}): {last}'
        try:
            dump = S.read(st, complete=True)
        except S.DumpError as e:
            return False, f'FAIL {name}: the port\'s {STATE} is not a valid dump: ' + problems_text(e.problems)
        mine = checkpoint_digests(dump)
        d = first_difference(golden['checkpoints'], mine)
        if d is None:
            return True, (f'ok   {name}: {len(mine)} checkpoints match, {secs:.1f} s, port exit {code}')
        msg = f'FAIL {name}: {d[2]} (port exit {code}, {secs:.1f} s)'
        if d[1] is not None:
            others = differing_sections(golden['checkpoints'][d[0]], mine[d[0]])
            if len(others) > 1:
                msg += f'; sections differing there: {" ".join(others)}'
        if outdir:
            # The first checkpoint whose screen differs, as three PNGs.
            for g, m, cp in zip(golden['checkpoints'], mine, dump.checkpoints):
                if g['sections'].get('SCR') == m['sections'].get('SCR'):
                    continue
                dos, port = golden_screen(gdir, g), cp.section('SCR ').data
                if dos and len(port) == S.SCR_LEN:
                    o = Path(outdir) / name
                    write_screens(dos, port, o, cp.index)
                    msg += f'; screen of checkpoint {cp.index} differs, PNGs in {o}'
                break
        return False, msg


def write_screens(dos: bytes, port: bytes, outdir: Path, index: int) -> list[Path]:
    outdir.mkdir(parents=True, exist_ok=True)
    names = [outdir / f'scr-{index}-{k}.png' for k in ('dos', 'port', 'diff')]
    S.scr_png(dos, names[0])
    S.scr_png(port, names[1])
    S.scr_diff_image(dos, port).save(names[2], format='PNG')
    return names


def verify(args, paths, runner=None, out=print) -> int:
    root = goldens_dir(args, paths)
    names = args.names
    if not names and root.exists():
        names = sorted(p.name for p in root.iterdir() if (p / 'golden.json').exists())
    if not names:
        out(f'verify: no goldens in {root}')
        return 2
    if runner is None:
        port_exe = args.port_exe or paths.get('port_exe')
        data = args.data or paths.get('port_data')
        if not port_exe or not data:
            out('verify: pass --port-exe and --data (or set port_exe and port_data in paths.toml)')
            return 2
        runner = port_runner(port_exe, data)
    table = dict(paths.get('sessions', {}))

    def session_of(name):
        if args.sessions:
            return Path(args.sessions) / name
        return Path(table[name]) if name in table else None

    def one(name):
        gdir = root / name
        if not (gdir / 'golden.json').exists():
            return False, f'FAIL {name}: no golden at {gdir}'
        return verify_one(name, gdir, session_of(name), runner, args.out)

    with ThreadPoolExecutor(max(1, args.jobs)) as ex:
        results = list(ex.map(one, names))
    for _, line in results:
        out(line)
    bad = sum(1 for ok, _ in results if not ok)
    out(f'G6 {"PASS" if not bad else "FAIL"}: {len(results) - bad} of {len(results)} sessions match')
    return 1 if bad else 0


# ------------------------------------------------------------------ compare

def compare(args, out=print) -> int:
    # Both files are checked in full before they are compared: two broken files that are
    # identical to each other still fail. A missing final checkpoint is only a warning here.
    dumps, bad = [], False
    for label, path in (('dos', args.dos), ('port', args.port)):
        try:
            d = S.read(path, complete=False)
        except S.DumpError as e:
            out(f'compare: {label} {path} is not a valid dump: ' + problems_text(e.problems))
            bad = True
            continue
        for w in d.problems:
            out(f'compare: warning: {label} {path}: {w}')
        dumps.append(d)
    if bad:
        return 2
    dos, port = dumps
    da, db = checkpoint_digests(dos), checkpoint_digests(port)
    d = first_difference(da, db, ('dos', 'port'))
    if d is None:
        out(f'identical: {len(da)} checkpoints')
        return 0
    out(d[2])
    i, tag = d[0], d[1]
    if tag is not None:
        others = differing_sections(da[i], db[i])
        if len(others) > 1:
            out(f'sections differing at checkpoint {i}: {" ".join(others)}')
        a, b = dos.checkpoints[i].section(tag).data, port.checkpoints[i].section(tag).data
        for line in S.section_diff(tag, a, b, names=('dos', 'port')):
            out(f'    {line}')
    # The first checkpoint whose screen differs, as three PNGs.
    for x, y in zip(dos.checkpoints, port.checkpoints):
        sa, sb = x.section('SCR ').data, y.section('SCR ').data
        if sa != sb and len(sa) == len(sb) == S.SCR_LEN:
            names = write_screens(sa, sb, Path(args.out), x.index)
            out(f'screen of checkpoint {x.index} differs: wrote {" ".join(str(n) for n in names)}')
            break
    return 1


# ------------------------------------------------------------------ CLI

def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--paths', default=str(R.DEFAULT_PATHS))
    ap.add_argument('--goldens', help="goldens folder (default: paths.toml's goldens, else <repo>/goldens)")
    sub = ap.add_subparsers(dest='cmd', required=True)

    p = sub.add_parser('make', help='replay a session in DOS twice and write its golden')
    p.add_argument('session', help='session folder (SESSION.U8R, stage/)')
    p.add_argument('--name', required=True)
    p.add_argument('--exe', help="replay build (default: paths.toml's replay_exe, else out/U8RP.EXE)")
    p.add_argument('--game', help="game folder (default: paths.toml's game_english)")
    p.add_argument('--replace', action='store_true', help='replace an existing golden')
    p.add_argument('--cycles', default=R.DEFAULT_CYCLES)
    p.add_argument('--timeout', type=float, default=R.DEFAULT_TIMEOUT)
    p.add_argument('--stall', type=float, default=R.DEFAULT_STALL)
    p.add_argument('--dosbox')
    p.add_argument('--keep', help='copy both work folders here')

    p = sub.add_parser('verify', help='check the port against goldens')
    p.add_argument('names', nargs='*')
    p.add_argument('--port-exe')
    p.add_argument('--data', help='game data folder for the port (U8_DATA)')
    p.add_argument('--sessions', help='folder holding one session folder per golden name')
    p.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    p.add_argument('--out', help='write DOS/port/difference PNGs of a differing screen here')

    p = sub.add_parser('compare', help='compare two raw STATE.OUT files')
    p.add_argument('dos')
    p.add_argument('port')
    p.add_argument('--out', default='u8compare', help='folder for the screen PNGs')

    args = ap.parse_args(argv)
    paths = R.load_paths(args.paths)
    if args.cmd == 'make':
        return make(args, paths)
    if args.cmd == 'verify':
        return verify(args, paths)
    return compare(args)


if __name__ == '__main__':
    sys.exit(main())

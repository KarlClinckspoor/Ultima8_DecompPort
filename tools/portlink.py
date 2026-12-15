#!/usr/bin/env python3
"""The native port's link, measured: compile every source of source/ that is not DOS-only, the port's
own C++ (port/) and Exhume's runtime for the host, and list the names the game's objects use that
nothing defines yet (docs/PORT-EXHUME.md, step 4).

    python3 tools/portlink.py [--cxx CLANG++] [--cc CLANG] [--list GROUP|all] [--who NAME]

The groups say who should define a name: an assembly module (a PUBLIC of source/**/*.ASM), a DOS-only
source the port has not replaced, or the rest (Borland's library, the platform). Names the host's C
and C++ libraries define are not listed. --who NAME lists the objects that use a name.
Nothing in the repository is written.
"""
import argparse, collections, os, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import portmeasure as pm

ROOT = pm.ROOT
# Exhume's runtime files that this port does not link: port/ has its own in their place, or the
# game has no use for them.
NOT_LINKED = {'parmap.c'}


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True)


def names(obj, kind):
    """The names an object defines (kind 'T') or leaves undefined ('U')."""
    out = run(['nm', '-P', '-g', str(obj)]).stdout
    rows = [l.split() for l in out.splitlines() if len(l.split()) > 1]
    return {r[0] for r in rows if (r[1] == 'U') == (kind == 'U') and not (kind == 'U' and r[1] in 'wv')}


def demangled(every):
    every = sorted(every)
    return dict(zip(every, subprocess.run(['c++filt'], input='\n'.join(every), capture_output=True,
                                          text=True).stdout.splitlines()))


def host_names(cxx, tmp):
    """What the host's C and C++ libraries define, from the shared libraries cxx links."""
    probe = tmp / 'probe.cpp'
    probe.write_text('#include <stdio.h>\n#include <math.h>\nint main(int c, char **v) { void *p = operator new(c);'
                     ' operator delete(p); return printf("%f", sin(c)); }\n')
    out = tmp / 'probe'
    r = run(['c++', str(probe), '-o', str(out), '-lm'])
    if r.returncode:
        sys.exit('the host C++ compiler cannot link a program:\n' + r.stderr)
    libs = re.findall(r'=> (/\S+)', run(['ldd', str(out)]).stdout)
    found = set()
    for lib in libs:
        for l in run(['nm', '-D', '-P', '--defined-only', lib]).stdout.splitlines():
            found.add(l.split()[0].split('@')[0])
    return found


def asm_publics():
    """The assembly modules' public names, upper case without Borland's leading underscore or mangling."""
    out = {}
    for p in pm.SRC.rglob('*'):
        if p.suffix.upper() == '.ASM':
            for m in re.finditer(r'(?im)^\s*public\s+(?:pascal\s+|c\s+)?([^\s;]+)', p.read_text(errors='ignore')):
                for n in m[1].split(','):
                    out.setdefault(plain(n), p.name)
    return out


def plain(name):
    """A name to compare across the two manglings: class and function, letters only, upper case."""
    m = re.match(r'@(?:([\w]+)@)?([$\w]+?)(?:\$q.*)?$', name)
    if m:
        return ((m[1] or '') + m[2]).upper()
    return name.split('(')[0].replace('::', '').strip().lstrip('_').upper()


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--cxx', default=os.environ.get('CXX', 'clang++'))
    ap.add_argument('--cc', default=os.environ.get('CC', 'clang'))
    ap.add_argument('--list', metavar='GROUP', help='the names of one group, or all')
    ap.add_argument('--who', metavar='NAME', help='the objects that use a name')
    args = ap.parse_args()
    every = sorted(p for p in pm.SRC.rglob('*') if p.suffix.upper() in ('.C', '.CPP') and 'EUSECODE' not in p.parts)
    dos_only = [p for p in every if pm.DOS_ONLY in p.read_bytes()[:4000].decode('latin-1')]
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        prelude = tmp / 'prelude.h'
        prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
        flags = pm.host_flags(pm.headers_tree(tmp), prelude)
        # portable.h's hookgame.h for the runtime's C, alone: the game's other headers would shadow the
        # host's (U8\STDINT.H)
        hooks = tmp / 'hooks'
        hooks.mkdir()
        (hooks / 'hookgame.h').symlink_to(pm.SRC / 'U8' / 'HOOKGAME.H')
        jobs = [('game', p) for p in every if p not in dos_only] + [('port', p) for p in pm.port_cpp()]
        jobs += [('layer', p) for p in sorted(pm.EXTENDER.glob('*.c'))]
        jobs += [('exhume', p) for p in sorted(pm.RUNTIME.rglob('*.c'))
                 if p.name not in NOT_LINKED and 'platform' not in p.parts and 'stubs' not in p.parts]

        def build(job):
            i, (kind, src) = job
            obj = tmp / f'{i}.o'
            if kind == 'exhume':
                cmd = [args.cc, '-c', '-w', '-D_GNU_SOURCE', '-I', str(pm.PORT), '-I', str(pm.RUNTIME)]\
                    + [x for d in ('platform', 'sys', 'sound', 'gfx', 'ui', 'mem') for x in ('-I', str(pm.RUNTIME / d))] + [
                       '-I', str(pm.RUNTIME.parent / 'include'),
                   '-I', str(hooks), str(src), '-o', str(obj)]
            elif kind == 'layer':
                cmd = [args.cc, '-c', '-w', *pm.extender_flags(), str(src), '-o', str(obj)]
            else:
                cmd = [args.cxx, '-c'] + flags + [str(src), '-o', str(obj)]
            r = run(cmd)
            return kind, src, obj if r.returncode == 0 else None, r.stderr

        with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
            built = list(ex.map(build, enumerate(jobs)))
        defined, used = set(), collections.defaultdict(set)
        for kind, src, obj, err in built:
            if obj is None:
                print(f'{kind}: {src.relative_to(ROOT)} does not compile: '
                      + next((l for l in err.splitlines() if 'error' in l), '?'))
                continue
            defined |= names(obj, 'T')
            if kind not in ('exhume', 'layer'):
                for n in names(obj, 'U'):
                    used[n].add(src.name)
        host = host_names(args.cxx, tmp)
    missing = {n for n in used if n not in defined and n not in host}
    pretty = demangled(missing)
    publics = asm_publics()
    dos_text = {p: p.read_bytes().decode('latin-1') for p in dos_only}
    groups = collections.defaultdict(list)
    for n in missing:
        d = pretty[n]
        short = d.split('(')[0]
        owner = next((p.name for p, text in dos_text.items()
                      if re.search(r'(?m)^[^\s/#].*' + re.escape(short) + r'\b', text)), None)
        if plain(d) in publics:
            groups['assembly'].append((d, n, publics[plain(d)]))
        elif owner:
            groups['dos-only'].append((d, n, owner))
        else:
            groups['other'].append((d, n, ''))
    if args.who:
        for n in used:
            if args.who in (n, pretty.get(n, n), pretty.get(n, n).split('(')[0]):
                print(pretty.get(n, n), ':', ', '.join(sorted(used[n])))
        return
    print(f'{len(missing)} names the game uses are not defined yet: '
          + ', '.join(f'{len(v)} {k}' for k, v in sorted(groups.items())))
    for g, rows in sorted(groups.items()):
        if args.list in (g, 'all'):
            print(f'\n{g}:')
            for d, n, owner in sorted(rows, key=lambda r: (r[2], r[0])):
                print(f'  {owner:14}{d}   [{", ".join(sorted(used[n])[:4])}]')


if __name__ == '__main__':
    main()

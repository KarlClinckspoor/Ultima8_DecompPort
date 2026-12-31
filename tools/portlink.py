#!/usr/bin/env python3
"""The native port's link, measured: compile every source of source/ that is not DOS-only, the port's
own C++ (port/) and Exhume's runtime for the host, and list the names the game's objects use that
nothing defines yet (docs/PORT-EXHUME.md, step 4).

    python3 tools/portlink.py [--cxx CLANG++] [--cc CLANG] [--list GROUP|all] [--who NAME]
    python3 tools/portlink.py --link EXE [--libs DIR] [--opl DIR]

The groups say who should define a name: an assembly module (a PUBLIC of source/**/*.ASM), a DOS-only
source the port has not replaced, or the rest (Borland's library, the platform). Names the host's C
and C++ libraries define are not listed. --who NAME lists the objects that use a name.
Nothing in the repository is written.

The port's own C (port/*.c: the main) and Exhume's replay.c are compiled too. --link EXE also compiles
what only a program needs (the platform layer on SDL3, and the OPL emulator when --opl holds it), links
everything into EXE, and lists the names the linker finds undefined. --libs is where exhume/tools/setup-libs.sh put SDL3 and libmt32emu
(default build/libs), --opl where exhume/tools/setup-sound.sh put Nuked OPL3 (default build/nuked-opl3).
--keep DIR keeps the objects there, and the next run with it compiles only what has changed.
"""
import argparse, collections, contextlib, hashlib, os, re, shlex, shutil, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import portmeasure as pm

ROOT = pm.ROOT
# Exhume's runtime files that this port does not link: port/ has its own in their place, or the
# game has no use for them.
# asmrt.c: the machine of translated assembly, which this port does not use (port/asm is C++).
NOT_LINKED = {'parmap.c', 'asmrt.c'}
# Names the linker defines itself: C++'s handle for this program's destructors, the GOT (GCC), and the
# table of the game's constructors (link below).
LINKER = {'__dso_handle', '_GLOBAL_OFFSET_TABLE_', 'u8_constructors'}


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


def program_deps(args):
    """The compile and link flags of SDL3 and libmt32emu from pkg-config in --libs, and whether --opl holds
    Nuked OPL3."""
    env = dict(os.environ, PKG_CONFIG_PATH=str(Path(args.libs) / 'lib' / 'pkgconfig'))
    out = {'cflags': [], 'libs': [], 'opl': (Path(args.opl) / 'opl3.c').exists()}
    for name, define in (('sdl3', None), ('mt32emu', '-DAUDIO_HAVE_MT32EMU')):
        r = subprocess.run(['pkg-config', '--cflags', '--libs', name], capture_output=True, text=True, env=env)
        if r.returncode:
            sys.exit(f'portlink.py: no {name} in {args.libs} (exhume/tools/setup-libs.sh {args.libs})')
        flags = r.stdout.split()
        out['cflags'] += [f for f in flags if f.startswith('-I')] + ([define] if define else [])
        out['libs'] += [f for f in flags if not f.startswith('-I')]
    return out


def link_order():
    """{object stem, upper case: its place} in lib/U8.LNK, the DOS build's link order."""
    text = (ROOT / 'lib' / 'U8.LNK').read_text()
    return {m.upper(): i for i, m in enumerate(re.findall(r'^OBJ\\(\w+)\.OBJ', text, re.M))}


def for_windows(cxx):
    """Whether a compiler makes Windows programs (MinGW)."""
    return 'mingw' in run([*cxx, '-dumpmachine']).stdout


def for_macos(cxx):
    return bool(re.search('darwin|macos', run([*cxx, '-dumpmachine']).stdout))


def tool(cxx, name):
    """The object tool that goes with a compiler: a cross compiler has its own."""
    path = run([*cxx, f'-print-prog-name={name}']).stdout.strip() or name
    if '/' not in path:         # it names only what it finds in folders of its own
        path = shutil.which(run([*cxx, '-dumpmachine']).stdout.strip() + '-' + name) or path
    return path


def mac_assembly(text, ctor, name):
    """A source's assembly for macOS as the link wants it, and CTOR when the source has a constructor, which
    is now called that and no longer in the list that the system runs. CTOR is None for the port's own."""
    text = text.replace('___cxa_atexit', '_u8_no_destructor')
    starts = re.findall(r'(?m)^"?(__GLOBAL__sub_I_[^\s":]+)"?:', text)
    if ctor is None or not starts:
        return text, None
    lists = r'(?m)^\s*\.section\s+__DATA,__mod_init_func,mod_init_funcs\n(?:\s*\.p2align.*\n)?\s*\.quad\s+"?__GLOBAL__sub_I_.*\n'
    text, cut = re.subn(lists, '', text)
    if len(starts) != 1 or cut != 1 or '__mod_init_func' in text:
        sys.exit(f'portlink.py: {name}: constructors that are not as expected: {starts}, {cut}')
    text = re.sub('"?' + re.escape(starts[0]) + '"?', '_' + ctor, text)
    return text + f'\t.globl\t_{ctor}\n', ctor


def link(args, pkg, built, tmp):
    """Link the program; 0, or 1 with the names the linker found undefined.

    The game's static constructors run on the game's thread, as C0 ran them, not at the host's start: each
    game object's one start function (_GLOBAL__sub_I_*) loses its place in the list the host runs, and goes
    in a table, u8_constructors, which port/u8main.cpp runs once the game's heap and selectors are there.
    C0 ran them in link order (no source sets a #pragma startup priority), so the table is in lib/U8.LNK's
    order, those it does not name (the replay build's) after them. The game's destructors, and those of the
    port's own C++, never run (port/u8main.cpp's u8_no_destructor and u8_no_atexit): the program can end
    with the game's thread anywhere. The compiled objects stay as they are; the changed copies are linked.

    macOS has no objcopy, so there the game's and the port's C++ are compiled to assembly text, and the same
    changes are made in it (mac_assembly)."""
    order = link_order()
    game = sorted([(src, obj) for kind, src, obj, err in built if obj and kind == 'game'],
                  key=lambda so: (order.get(so[0].stem.upper(), len(order)), str(so[0])))
    port = [(src, obj) for kind, src, obj, err in built if obj and kind == 'port']
    windows = for_windows(args.cxx)
    macos = for_macos(args.cxx)
    objcopy, nm = tool(args.cxx, 'objcopy'), tool(args.cxx, 'nm')
    folder = tmp / 'linked'
    folder.mkdir()

    def prepare(job):
        """An object's copy for the link, and its constructor's name in the table, if it has one."""
        i, (src, obj) = job
        out, ctor = folder / obj.name, None
        if macos:
            text, found = mac_assembly(obj.read_text(), f'u8_ctor_{i}' if i < len(game) else None, src.name)
            out.write_text(text)
            r = run([*args.cxx, '-c', str(out), '-o', str(out.with_suffix('.o'))])
            if r.returncode:
                sys.exit(f'portlink.py: {src.name}: {r.stderr}')
            return out.with_suffix('.o'), found
        cmd = [objcopy, '--redefine-sym', '__cxa_atexit=u8_no_destructor']
        if windows:     # GCC registers destructors with atexit there, or lists them in .dtors
            cmd += ['--redefine-sym', 'atexit=u8_no_atexit', '-R', '.dtors', '-R', '.rela.dtors']
        if i < len(game):
            r = run([nm, str(obj)])
            starts = re.findall(r' [tT] (_GLOBAL__sub_I_\S+)', r.stdout)
            if r.returncode or len(starts) > 1:
                sys.exit(f'portlink.py: {src.name}: {r.stderr or starts}')
            if starts:
                ctor = f'u8_ctor_{i}'
                cmd += ['--redefine-sym', f'{starts[0]}={ctor}', '--globalize-symbol', ctor]
                for s in ('.init_array', '.ctors'):
                    cmd += ['-R', s, '-R', '.rela' + s]
        r = run(cmd + [str(obj), str(out)])
        if r.returncode:
            sys.exit(f'portlink.py: objcopy {src.name}: {r.stderr}')
        return out, ctor

    with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
        ready = list(ex.map(prepare, enumerate(game + port)))
    ctors = [c for o, c in ready if c]
    table = folder / 'constructors.c'
    table.write_text(''.join(f'void {c}(void);\n' for c in ctors) + 'void (*const u8_constructors[])(void) = {'
                     + ''.join(f'{c}, ' for c in ctors) + '0};\n')
    r = run([*args.cc, '-c', str(table), '-o', str(table.with_suffix('.o'))])
    if r.returncode:
        sys.exit(f'portlink.py: {table.name}: {r.stderr}')
    objs = [o for o, c in ready] + [table.with_suffix('.o')]
    objs += [obj for kind, src, obj, err in built if obj and kind not in ('game', 'port')]
    libs = pkg['libs']
    if windows:         # it has no run paths: the DLLs go beside the program
        libs = [f for f in libs if not f.startswith(('-Wl,-rpath', '-Wl,--enable-new-dtags'))]
        libs += ['-static-libgcc', '-static-libstdc++', '-lws2_32', '-ladvapi32', '-lshell32', '-lole32', '-mwindows']
        manifest = pm.PORT / 'windows' / 'u8port.rc'
        objs.append(folder / 'u8port.res.o')
        r = run([tool(args.cxx, 'windres'), '-I', str(manifest.parent), str(manifest), str(objs[-1])])
        if r.returncode:
            sys.exit(f'portlink.py: {manifest.name}: {r.stderr}')
    elif args.rpath:    # a package's, in place of the libraries' folder here, which pkg-config gives
        libs = [f for f in libs if not f.startswith('-Wl,-rpath')] + [f'-Wl,-rpath,{args.rpath}']
    if macos:           # the game's packed tables hold pointers at odd addresses, which the newer format cannot say
        libs = libs + ['-Wl,-no_fixup_chains']
    r = run([*args.cxx, *sanitizers(args), '-o', args.link] + [str(o) for o in objs] + libs
            + (['-Wl,-Bstatic', '-lpthread', '-Wl,-Bdynamic'] if windows else ['-pthread', '-lm']))
    if r.returncode == 0:
        print(f'linked {args.link} ({os.path.getsize(args.link)} bytes)')
        return 0
    und = sorted(set(re.findall(r"undefined reference to [`']([^']+)'", r.stderr)) | set(re.findall(r'(?m)^\s+"(.+)", referenced from', r.stderr))
                 | set(re.findall(r'undefined symbol: (\S+)', r.stderr)))
    print(f'link failed: {len(und)} undefined names')
    for n in und:
        print('  ' + n)
    if not und:
        print(r.stderr[-3000:])
    return 1


def sanitizers(args):
    """--sanitize's flags. The game reads words at odd addresses, as a 286 may, shifts negative numbers, and links up raw memory
    as objects before it makes them (vptr, which clang's undefined holds up to version 20)."""
    if not args.sanitize:
        return []
    return ['-g', '-fno-omit-frame-pointer', f'-fsanitize={args.sanitize}', '-fno-sanitize=alignment,shift,vptr',
            '-fno-sanitize-recover=' + ','.join(s for s in args.sanitize.split(',') if s != 'address') if args.sanitize != 'address'
            else '-fno-omit-frame-pointer']


@contextlib.contextmanager
def kept(folder):
    """--keep's folder, in a temporary one's place: its objects stay; the headers' tree is made anew."""
    root = Path(folder).resolve()
    root.mkdir(parents=True, exist_ok=True)
    for p in root.iterdir():
        if p.is_dir() and not p.is_symlink():
            shutil.rmtree(p)
    yield str(root)


def current(obj, cmd):
    """Whether --keep's object is what this command would make of the files as they are now."""
    line, deps = obj.with_suffix('.cmd'), obj.with_suffix('.d')
    if not (obj.exists() and line.exists() and deps.exists()) or line.read_text() != '\n'.join(cmd):
        return False
    made = line.stat().st_mtime
    names = re.findall(r'(?:\\ |\S)+', deps.read_text().split(':', 1)[1].replace('\\\n', ' '))
    try:
        return all(os.stat(n.replace('\\ ', ' ')).st_mtime < made for n in names if not n.endswith('prelude.h'))
    except FileNotFoundError:
        return False


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--cxx', default=os.environ.get('CXX', 'clang++'))
    ap.add_argument('--cc', default=os.environ.get('CC', 'clang'))
    ap.add_argument('--list', metavar='GROUP', help='the names of one group, or all')
    ap.add_argument('--who', metavar='NAME', help='the objects that use a name')
    ap.add_argument('--link', metavar='EXE', help='link a program, and list what the linker finds undefined')
    ap.add_argument('--keep', metavar='DIR', help='keep the objects in DIR, and compile only what has changed since')
    ap.add_argument('--sanitize', metavar='LIST', help='build with these sanitizers, e.g. address,undefined (give it a --keep of its own)')
    ap.add_argument('--arch', help='macOS: the processor to build for, arm64 or x86_64')
    ap.add_argument('--rpath', metavar='DIR', help='where the linked program looks for its libraries ($ORIGIN: its own folder)')
    ap.add_argument('--libs', default=str(ROOT / 'build/libs'), help='SDL3 and libmt32emu (exhume/tools/setup-libs.sh)')
    ap.add_argument('--opl', default=str(ROOT / 'build/nuked-opl3'), help='Nuked OPL3 (exhume/tools/setup-sound.sh)')
    args = ap.parse_args()
    args.cxx, args.cc = ([*shlex.split(c), *(['-arch', args.arch] if args.arch else [])] for c in (args.cxx, args.cc))
    macos = for_macos(args.cxx)
    pkg = program_deps(args) if args.link else None
    every = sorted(p for p in pm.SRC.rglob('*') if p.suffix.upper() in ('.C', '.CPP') and 'EUSECODE' not in p.parts)
    dos_only = [p for p in every if pm.DOS_ONLY in p.read_bytes()[:4000].decode('latin-1')]
    with kept(args.keep) if args.keep else tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        prelude = tmp / 'prelude.h'
        prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
        incs = pm.headers_tree(tmp)
        flags = pm.host_flags(incs, prelude)
        # Borland's layout of bitfields, which GCC and Clang share everywhere but in Windows programs
        layout = ['-mno-ms-bitfields'] if for_windows(args.cxx) else []
        flags += layout
        # portable.h's hookgame.h for the runtime's C, alone: the game's other headers would shadow the
        # host's (U8\STDINT.H)
        hooks = tmp / 'hooks'
        hooks.mkdir()
        (hooks / 'hookgame.h').symlink_to(pm.SRC / 'U8' / 'HOOKGAME.H')
        jobs = [('game', p) for p in every if p not in dos_only] + [('port', p) for p in pm.port_cpp()]
        jobs += [('layer', p) for p in sorted(pm.EXTENDER.glob('*.c'))]
        jobs += [('exhume', p) for p in sorted(pm.RUNTIME.rglob('*.c'))
                 if p.name not in NOT_LINKED and 'platform' not in p.parts and 'stubs' not in p.parts]
        jobs += [('replay', pm.RUNTIME.parent / 'replay' / 'replay.c')]
        jobs += [('exhume', p) for p in sorted(pm.PORT.glob('*.c'))]
        if args.link:
            jobs += [('platform', p) for p in sorted((pm.RUNTIME / 'platform').glob('*.c'))]
            jobs += [('platform', p) for p in sorted((pm.RUNTIME / 'platform' / 'sdl3').glob('*.c'))]
            jobs += [('platform', p) for p in sorted((pm.PORT / 'platform').glob('*.c'))]
            if for_windows(args.cxx):
                jobs += [('platform', p) for p in sorted((pm.PORT / 'windows').glob('*.c'))]
            if (Path(args.opl) / 'opl3.c').exists():
                jobs += [('vendor', Path(args.opl) / 'opl3.c')]

        def build(job):
            i, (kind, src) = job
            # macOS has a setmode of its own, which it hides from a program that asks for POSIX alone
            shown = '-D_POSIX_C_SOURCE=200809L' if macos and src.name == 'borland.c' else '-D_GNU_SOURCE'
            suffix = '.s' if macos and kind in ('game', 'port') else '.o'
            obj = tmp / ((hashlib.sha1(str(src).encode()).hexdigest()[:16] if args.keep else str(i)) + suffix)
            if kind in ('exhume', 'platform'):
                cmd = [*args.cc, '-c', '-w', shown, '-I', str(pm.PORT), '-I', str(pm.RUNTIME)]\
                    + [x for d in ('platform', 'sys', 'sound', 'gfx', 'ui', 'mem') for x in ('-I', str(pm.RUNTIME / d))] + [
                       '-I', str(pm.RUNTIME.parent / 'include'), '-I', str(pm.EXTENDER),
                   '-I', str(hooks), str(src), '-o', str(obj)]
                if pkg and (kind == 'platform' or src.name in ('audio.c', 'mt32roms.c')):
                    cmd[1:1] = pkg['cflags'] + (['-DAUDIO_HAVE_OPL', '-I', args.opl] if pkg['opl'] else [])
            elif kind == 'replay':      # game C, as Exhume compiles it: compat.h, the stand-ins, RPGAME.H
                cmd = [*args.cc, '-x', 'c', '-std=gnu89', '-fsigned-char', '-w', '-D_POSIX_C_SOURCE=200809L', *layout, '-c',
                       '-include', str(pm.RUNTIME / 'compat.h'), '-I', str(pm.PORT), '-I', str(pm.RUNTIME),
                       '-I', str(pm.STAND_INS), '-I', str(pm.RUNTIME.parent / 'include'), '-I', str(pm.EXTENDER),
                       '-I', str(pm.EXTENDER / 'include')] + [x for d in incs for x in ('-iquote', str(d))] + [
                       str(src), '-o', str(obj)]
            elif kind == 'vendor':
                cmd = [*args.cc, '-c', '-w', '-O2', str(src), '-o', str(obj)]
            elif kind == 'layer':
                cmd = [*args.cc, '-c', '-w', *pm.extender_flags(), str(src), '-o', str(obj)]
            else:
                cmd = [*args.cxx, '-S' if macos else '-c'] + flags + [str(src), '-o', str(obj)]
            if kind != 'vendor':
                cmd += sanitizers(args)
            cmd += [f'-ffile-prefix-map={ROOT}/=']      # __FILE__ says source/..., not where this copy is
            if args.keep:
                cmd += ['-MD', '-MF', str(obj.with_suffix('.d'))]
                if current(obj, cmd):
                    return kind, src, obj, ''
            r = run(cmd)
            if args.keep and r.returncode == 0:
                obj.with_suffix('.cmd').write_text('\n'.join(cmd))
            return kind, src, obj if r.returncode == 0 else None, r.stderr

        with ThreadPoolExecutor(os.cpu_count() or 4) as ex:
            built = list(ex.map(build, enumerate(jobs)))
        defined, used = set(), collections.defaultdict(set)
        for kind, src, obj, err in built:
            if obj is None:
                print(f'{kind}: {src.relative_to(ROOT)} does not compile: '
                      + next((l for l in err.splitlines() if 'error' in l), '?'))
                continue
            if args.link:
                continue
            defined |= names(obj, 'T')
            if kind not in ('exhume', 'layer'):
                for n in names(obj, 'U'):
                    used[n].add(src.name)
        if args.link:
            return link(args, pkg, built, tmp)
        host = host_names(args.cxx, tmp)
    missing = {n for n in used if n not in defined and n not in host and n not in LINKER}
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
    if not missing:
        print('every name the game uses is defined')
        return 0
    print(f'{len(missing)} names the game uses are not defined yet: '
          + ', '.join(f'{len(v)} {k}' for k, v in sorted(groups.items())))
    for g, rows in sorted(groups.items()):
        if args.list in (g, 'all'):
            print(f'\n{g}:')
            for d, n, owner in sorted(rows, key=lambda r: (r[2], r[0])):
                print(f'  {owner:14}{d}   [{", ".join(sorted(used[n])[:4])}]')


if __name__ == '__main__':
    sys.exit(main())

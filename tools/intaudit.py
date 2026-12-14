#!/usr/bin/env python3
"""Exhume's promotion and overflow audit (exhume/tools/intaudit.py explains the categories) for this
tree's C++: the integer expressions whose value on the host can differ from Borland's 16-bit one.

    python3 tools/intaudit.py                          a summary, and out/host/intaudit.txt
    python3 tools/intaudit.py --list CAT [--why WHY]   every finding of one category
    python3 tools/intaudit.py --file STEM              every finding in one source or header

What is added to Exhume's, which reads C: methods and constructors, functions in headers (each
reported once), C++'s casts, calls and bool, enums and typedefs by their bare names. A finding is a
place to look, not a bug."""
import argparse, collections, importlib.util, json, re, subprocess, sys, tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT / 'exhume/tools')]
import portmeasure as pm
_argv, sys.argv = sys.argv, [sys.argv[0], '--config', str(ROOT / 'exhume.toml')]
_spec = importlib.util.spec_from_file_location('exhume_intaudit', ROOT / 'exhume/tools/intaudit.py')
base = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(base)
sys.argv = _argv

FUNCTIONS = ('FunctionDecl', 'CXXMethodDecl', 'CXXConstructorDecl', 'CXXDestructorDecl', 'CXXConversionDecl')
CALLS = ('CXXMemberCallExpr', 'CXXOperatorCallExpr', 'CXXConstructExpr', 'CXXTemporaryObjectExpr', 'CXXNewExpr')
CASTS = ('CXXStaticCastExpr', 'CXXReinterpretCastExpr', 'CXXFunctionalCastExpr')
names = {}                      # this source's typedefs and enums: what each stands for
plain_dos, plain_host = base.dos_of_type, base.host_of_type


def resolve(t, plain):
    t = re.sub(r'\b(const|volatile|enum)\b', '', t).replace('&', '').strip()
    for _ in range(8):
        if t == 'bool':
            return base.I16 if plain is plain_dos else (8, 0)
        r = plain(t)
        if r or t not in names:
            return r
        t = names[t]
    return None


base.dos_of_type = lambda t, bitfield=False: resolve(t, plain_dos)
base.host_of_type = lambda t: resolve(t, plain_host)


class Audit(base.Audit):
    def __init__(self, path, ast):
        self.files = {}
        self.text = ''
        base.Audit.__init__(self, path, ast)

    def index_fields(self, n):
        stack = [n]
        while stack:
            n = stack.pop()
            k = n.get('kind')
            if k == 'FieldDecl':
                w = None
                if n.get('isBitfield'):
                    for c in n.get('inner', []):
                        if c.get('kind') == 'ConstantExpr' and 'value' in c:
                            w = int(c['value'])
                self.fields[n['id']] = (w, base.ty(n))
            elif k == 'TypedefDecl' and n.get('name') not in ('int16', 'uint16', 'int32', 'uint32'):
                names[n['name']] = base.ty(n)
            elif k == 'EnumDecl' and n.get('name'):
                names[n['name']] = 'short'
            if k in CALLS:
                n['kind'] = 'CallExpr'
            elif k in CASTS:
                n['kind'] = 'CStyleCastExpr'
            n['inner'] = [c for c in n.get('inner') or [] if isinstance(c, dict)]
            stack += n['inner']

    def source(self, f):
        if f not in self.files:
            p = Path(f)
            real = p.resolve() if p.exists() else p
            ours = pm.SRC in real.parents
            text = real.read_text('latin-1') if ours else ''
            starts = [0]
            for line in text.split('\n'):
                starts.append(starts[-1] + len(line) + 1)
            self.files[f] = (real, text, starts) if ours else None
        return self.files[f]

    def note(self, loc):
        if not isinstance(loc, dict):
            return None
        if 'expansionLoc' in loc:
            self.note(loc.get('spellingLoc'))
            return self.note(loc['expansionLoc'])
        if 'file' in loc:
            self.cur['file'] = loc['file']
        return (self.cur['file'], loc['offset']) if 'offset' in loc and self.source(self.cur['file']) else None

    def tok(self, n):
        at = n.get('_off')
        b = (n.get('range') or {}).get('begin') or {}
        if not at or 'expansionLoc' in b or 'tokLen' not in b:
            return None
        return self.source(at[0])[1][at[1]:at[1] + b['tokLen']]

    def run(self):
        self.ret_plain = False              # the widths pass left no plain int
        self.top(self.ast)
        out = []
        for f in self.findings:
            if f['at']:
                real, text, starts = self.source(f['at'][0])
                line = text.count('\n', 0, f['at'][1]) + 1
                f.update(file=str(real.relative_to(ROOT)), line=line, text=text[starts[line - 1]:starts[line] - 1].strip())
                del f['at']
                out.append(f)
        return out

    def top(self, n):
        for c in n['inner']:
            at = self.where(c)
            if c.get('kind') in FUNCTIONS and at and any(x.get('kind') == 'CompoundStmt' for x in c['inner']):
                for x in c['inner']:
                    self.walk(x, [c])
            else:
                self.top(c)

    def check(self, n, parents):
        self.lines, self.lstart = [''], [0]
        before, at, n['_off'] = len(self.findings), n['_off'], None
        base.Audit.check(self, n, parents)
        n['_off'] = at
        for f in self.findings[before:]:
            f['at'] = at


def audit_one(job):
    cxx, flags, path = job
    r = subprocess.run([cxx] + flags + ['-fsyntax-only', '-Xclang', '-ast-dump=json', path], capture_output=True, text=True)
    if r.returncode:
        return path, None, r.stderr[-1500:]
    names.clear()
    return path, Audit(path, json.loads(r.stdout)).run(), None


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--cxx', default='clang++')
    ap.add_argument('--list', metavar='CAT')
    ap.add_argument('--why', default='')
    ap.add_argument('--file', metavar='STEM')
    ap.add_argument('-j', type=int, default=3)
    a = ap.parse_args()
    sys.setrecursionlimit(20000)
    found = {}
    with tempfile.TemporaryDirectory() as t:
        t = Path(t)
        prelude = t / 'prelude.h'
        prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
        flags = pm.host_flags(pm.headers_tree(t), prelude)
        files = [p for p in sorted(pm.SRC.rglob('*')) if p.suffix.upper() in ('.C', '.CPP') and 'EUSECODE' not in p.parts
                 and pm.DOS_ONLY not in p.read_text('latin-1')]
        failed = 0
        with ProcessPoolExecutor(a.j) as ex:
            for path, fs, err in ex.map(audit_one, [(a.cxx, flags, str(p)) for p in files]):
                if err:
                    failed = 1
                    print(f'{path}: clang failed\n{err}')
                for f in fs or []:
                    found.setdefault((f['file'], f['line'], f['cat'], f['why'], f['op']), f)
    found = [found[k] for k in sorted(found)]
    lines = [(f, f"{f['file']}:{f['line']}: {f['cat']} {f['why']} ({f['op']}): {f['text']}") for f in found]
    if a.list or a.file:
        for f, line in lines:
            if (not a.list or f['cat'] == a.list) and a.why in f['why'] and (not a.file or Path(f['file']).stem == a.file.upper()):
                print(line)
        return failed
    out = ROOT / 'out/host/intaudit.txt'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(''.join(line + '\n' for _, line in lines))
    print(f'{len(files)} sources, {len(found)} findings ({out.relative_to(ROOT)})')
    count = collections.Counter((f['cat'], f['why']) for f in found)
    for (cat, why), n in sorted(count.items()):
        print(f'  {cat:12} {why:22} {n:5}')
    return failed


if __name__ == '__main__':
    sys.exit(main())

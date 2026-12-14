#!/usr/bin/env python3
"""Compare the port's C++ for the assembly modules (port/asm) with the original's machine code.

    exhume/.venv/bin/python tools/asmtest.py [--dos FOLDER] [--deep] [--seed N] [--only NAME[,NAME...]]
                                             [--list] [--cxx CLANG++] [--sanitize]

Each routine runs on the same input twice: its own bytes, out of a U8.EXE that build.py made
(--dos, the build's --out folder, default out; the gate proves those bytes are the original's), in
Unicorn, an emulator of the processor; and the port's C++, in a library built for the test. What each
returns, and every byte of the memory they share, must be the same, and the original must write
nowhere else. The inputs are random from a printed seed, with the edges of each routine among them.
port/tests/asmcases.py makes them; a new module needs a case there. --deep runs thirty times as many.

Needs Unicorn: python3 -m venv exhume/.venv && exhume/.venv/bin/pip install -r exhume/tools/requirements.txt

In the emulator the segments are real-mode ones at fixed paragraphs, which a routine that only loads
and uses its selectors cannot tell from protected mode. One that does arithmetic on selectors, or
calls DOS, cannot be tested this way.
"""
import argparse, ctypes, os, random, re, struct, subprocess, sys, tempfile, time
from pathlib import Path
import portmeasure as pm
sys.path.insert(0, str(pm.PORT / 'tests'))
sys.modules.setdefault('asmtest', sys.modules[__name__])       # asmcases.py imports this file by name

BLOCK = 0x10000                 # every shared block is a whole segment
CODE, DATA, STACK, FIRST = 0x1000, 0x2000, 0x3000, 0x4000   # paragraphs
MAX_BLOCKS = 10
RETURN = 0xFFF0                 # the return address, in the stack's segment
DGROUP = 0x94                   # U8.EXE's data segment
LIMIT = 20_000_000              # instructions


class W:
    """A 16-bit argument (a char is pushed as one)."""
    def __init__(self, v): self.v = v


class L:
    """A 32-bit argument."""
    def __init__(self, v): self.v = v


class P:
    """A far pointer into a shared block."""
    def __init__(self, block, off=0): self.block, self.off = block, off


class S:
    """The selector of a shared block."""
    def __init__(self, block): self.block = block


class Vport:
    """A pointer to a Vport: the block its pixels are in, where in the block 'obj' its row offsets
    are, and its clip rectangle. The pointer in it differs between the two, so each has its own."""
    def __init__(self, block, ytable, rect): self.block, self.ytable, self.rect = block, ytable, rect


class Case:
    """One call: the arguments, the shared blocks' contents by name, the result's type ('w', 'b' or
    None), and whether a difference in a block matters (names in ignore do not)."""
    def __init__(self, args, blocks, result=None, dgroup=None):
        self.args, self.blocks, self.result, self.dgroup = args, blocks, result, dgroup or {}


class Dos:
    def __init__(self, folder):
        import unicorn, unicorn.x86_const as x
        self.unicorn, self.x = unicorn, x
        exe = (folder / 'dos/U8.EXE').read_bytes()
        at = struct.unpack_from('<I', exe, 0x3C)[0]
        table, = struct.unpack_from('<H', exe, at + 0x22)
        shift, = struct.unpack_from('<H', exe, at + 0x32)
        self.segments = lambda k: self._segment(exe, at + table + 8 * (k - 1), shift)
        self.names = {}
        for seg, off, name in re.findall(r'^ ([0-9A-F]{4}):([0-9A-F]{4})\s+(?:idle)?\s*(\S.*)$',
                                         (folder / 'U8.MAP').read_text(errors='replace'), re.M):
            if not re.match(r'[0-9A-F]{4} C=', name):
                self.names.setdefault(name.strip().lstrip('_'), (int(seg, 16), int(off, 16)))
        self.u = u = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_16)
        u.mem_map(0, 0x110000)
        self.stray = None
        self.loaded = None
        self.data = bytes(self._image(DGROUP))
        for low, high in ((0, DATA * 16), (FIRST * 16 + MAX_BLOCKS * BLOCK, 0x10FFFF)):
            u.hook_add(unicorn.UC_HOOK_MEM_WRITE, self._stray, begin=low, end=high - 1)

    def _stray(self, u, access, address, size, value, _):
        self.stray = self.stray or address

    @staticmethod
    def _segment(exe, entry, shift):
        sector, length, flags, _ = struct.unpack_from('<4H', exe, entry)
        at = sector << shift
        length = length or 0x10000
        relocs = []
        if flags & 0x100:
            n, = struct.unpack_from('<H', exe, at + length)
            relocs = [struct.unpack_from('<BBHHH', exe, at + length + 2 + 8 * i) for i in range(n)]
        return bytearray(exe[at:at + length]), relocs

    def _image(self, k):
        """Segment k with its fixups made: to itself and the data segment; others point at nothing."""
        image, relocs = self.segments(k)
        para = {k: DATA if k == DGROUP else CODE, DGROUP: DATA}
        for kind, flags, at, seg, off in relocs:
            if flags & 3:
                continue
            while at != 0xFFFF:
                following, = struct.unpack_from('<H', image, at)
                if kind == 3:
                    struct.pack_into('<HH', image, at, off, para.get(seg & 255, 0))
                elif kind == 2:
                    struct.pack_into('<H', image, at, para.get(seg & 255, 0))
                elif kind == 5:
                    struct.pack_into('<H', image, at, off)
                if flags & 4:
                    break
                at = following
        return image

    def call(self, name, case, blocks):
        x, u = self.x, self.u
        seg, off = self.names[name]
        if self.loaded != seg:
            u.mem_write(CODE * 16, b'\xCC' * BLOCK)
            u.mem_write(CODE * 16, bytes(self._image(seg)))
            self.loaded = seg
            u.ctl_remove_cache(CODE * 16, CODE * 16 + BLOCK)
        u.mem_write(DATA * 16, self.data)
        for where, value in case.dgroup.items():
            u.mem_write(DATA * 16 + self.names[where][1], value)
        para = {b: FIRST + i * 0x1000 for i, b in enumerate(case.blocks)}
        for b, content in blocks.items():
            u.mem_write(para[b] * 16, content)
        objects, stack = 0x8000, b''
        for a in case.args:
            if isinstance(a, W): stack += struct.pack('<H', a.v & 0xFFFF)
            elif isinstance(a, L): stack += struct.pack('<I', a.v & 0xFFFFFFFF)
            elif isinstance(a, S): stack += struct.pack('<H', para[a.block])
            elif isinstance(a, P): stack += struct.pack('<HH', a.off, para[a.block])
            else:
                v = struct.pack('<HHHB4hBB', para[a.block], a.ytable, para['obj'], 0, *a.rect, 0, 0)
                u.mem_write(STACK * 16 + objects, v)
                stack += struct.pack('<HH', objects, STACK)
                objects += 32
        sp = 0x7F00 - len(stack)
        u.mem_write(STACK * 16 + sp - 4, struct.pack('<HH', RETURN, STACK) + stack)
        for reg, v in ((x.UC_X86_REG_SS, STACK), (x.UC_X86_REG_SP, sp - 4), (x.UC_X86_REG_DS, DATA), (x.UC_X86_REG_ES, 0),
                       (x.UC_X86_REG_EFLAGS, 2), (x.UC_X86_REG_EAX, 0), (x.UC_X86_REG_EDX, 0), (x.UC_X86_REG_CS, CODE)):
            u.reg_write(reg, v)
        self.stray = None
        u.emu_start(CODE * 16 + off, STACK * 16 + RETURN, count=LIMIT)
        if u.reg_read(x.UC_X86_REG_CS) != STACK or u.reg_read(x.UC_X86_REG_SP) != sp:
            raise RuntimeError('the original did not return')
        if self.stray is not None:
            raise RuntimeError(f'the original wrote outside the shared memory, at {self.stray:05X}')
        out = {b: bytes(u.mem_read(para[b] * 16, BLOCK)) for b in case.blocks}
        near = {n: bytes(u.mem_read(DATA * 16 + self.names[n][1], len(v))) for n, v in case.dgroup.items()}
        return u.reg_read(x.UC_X86_REG_AX) | u.reg_read(x.UC_X86_REG_DX) << 16, out, near


class Host:
    def __init__(self, lib):
        self.lib = lib = ctypes.CDLL(str(lib))
        lib.sel_map.restype, lib.sel_map.argtypes = ctypes.c_uint16, [ctypes.c_uint32] * 2
        lib.sel_host.restype, lib.sel_host.argtypes = ctypes.c_void_p, [ctypes.c_uint32]
        lib.sel_own.argtypes = [ctypes.c_uint16, ctypes.c_uint32, ctypes.c_uint32]
        self.sel, self.at = [], []
        for i in range(MAX_BLOCKS):
            linear = 0x200000 + i * 2 * BLOCK
            self.sel.append(lib.sel_map(linear, BLOCK))
            self.at.append(lib.sel_host(linear))
            lib.sel_own(self.sel[i], linear, BLOCK)

    def call(self, name, case, blocks):
        n = {b: i for i, b in enumerate(case.blocks)}
        for b, content in blocks.items():
            ctypes.memmove(self.at[n[b]], content, BLOCK)
        for where, value in case.dgroup.items():
            ctypes.memmove(ctypes.addressof(ctypes.c_char.in_dll(self.lib, where)), value, len(value))
        args, keep = [], []
        for a in case.args:
            if isinstance(a, W): args.append(ctypes.c_int16(a.v & 0xFFFF))
            elif isinstance(a, L): args.append(ctypes.c_int32(a.v))
            elif isinstance(a, S): args.append(ctypes.c_uint16(self.sel[n[a.block]]))
            elif isinstance(a, P): args.append(ctypes.c_void_p(self.at[n[a.block]] + a.off))
            else:
                v = struct.pack('<HQB4hBB', self.sel[n[a.block]], self.at[n['obj']] + a.ytable, 0, *a.rect, 0, 0)
                keep.append(ctypes.create_string_buffer(v))
                args.append(keep[-1])
        f = getattr(self.lib, name)
        f.restype = {'w': ctypes.c_uint16, 'b': ctypes.c_uint8, 'l': ctypes.c_uint32, None: None}[case.result]
        r = f(*args)
        out = {b: ctypes.string_at(self.at[n[b]], BLOCK) for b in case.blocks}
        near = {w: ctypes.string_at(ctypes.addressof(ctypes.c_char.in_dll(self.lib, w)), len(v)) for w, v in case.dgroup.items()}
        return r or 0, out, near


def build(cxx, tmp, sanitize):
    prelude = tmp / 'prelude.h'
    prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
    extra = ['-g', '-O1', '-fPIC'] + (['-fsanitize=undefined', '-fno-sanitize=alignment', '-fno-sanitize-recover'] if sanitize else [])
    cc = {'clang++': 'clang', 'g++': 'gcc'}.get(cxx, os.environ.get('CC', 'cc'))
    flags = pm.host_flags(pm.headers_tree(tmp), prelude)
    jobs = [[cxx, '-c', *extra, *flags, str(p)] for p in [*pm.port_asm(), pm.PORT / 'tests/asmhost.cpp']]
    jobs += [[cc, '-c', *extra, *pm.extender_flags(), str(p)] for p in sorted(pm.EXTENDER.glob('*.c'))]
    objects = []
    for i, job in enumerate(jobs):
        objects.append(str(tmp / f'{i}.o'))
        if subprocess.run(job + ['-o', objects[-1]]).returncode:
            sys.exit(f'{job[-1]} does not build')
    lib = tmp / 'asm.so'
    if subprocess.run([cxx, '-shared', *extra, *objects, '-Wl,-z,defs', '-lpthread', '-o', str(lib)]).returncode:
        sys.exit('the library does not link')
    return lib


def compare(case, dos, host):
    """What differs, or None."""
    mask = {'w': 0xFFFF, 'b': 0xFF, 'l': 0xFFFFFFFF, None: 0}[case.result]
    if dos[0] & mask != host[0] & mask:
        return f'returns {dos[0] & mask:X} in DOS and {host[0] & mask:X} here'
    for part in (1, 2):
        for b in dos[part]:
            if dos[part][b] != host[part][b]:
                at = [i for i, (p, q) in enumerate(zip(dos[part][b], host[part][b])) if p != q]
                return (f'{b}: {len(at)} bytes differ, the first at {at[0]:04X}: {dos[part][b][at[0]]:02X} in DOS, '
                        f'{host[part][b][at[0]]:02X} here')


def describe(case):
    one = {W: lambda a: str(a.v), L: lambda a: f'{a.v}L', S: lambda a: f'sel {a.block}', P: lambda a: f'{a.block}+{a.off:X}',
           Vport: lambda a: f'vport {a.block} {a.rect}'}
    return ', '.join(one[type(a)](a) for a in case.args)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--dos', type=Path, default=pm.ROOT / 'out')
    ap.add_argument('--deep', action='store_true')
    ap.add_argument('--seed', type=int, default=None)
    ap.add_argument('--only', default='')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--cxx', default=os.environ.get('CXX', 'clang++'))
    ap.add_argument('--sanitize', action='store_true')
    a = ap.parse_args()
    import asmcases
    cases = {k: v for k, v in asmcases.CASES.items() if not a.only or k in a.only.split(',')}
    if a.list:
        print('\n'.join(cases))
        return 0
    if not (a.dos / 'dos/U8.EXE').exists():
        sys.exit(f'no DOS build in {a.dos}: give the --out folder of a build.py run with --dos')
    seed = a.seed if a.seed is not None else random.SystemRandom().randrange(1 << 32) if a.deep else 1
    dos = Dos(a.dos)
    failed = 0
    with tempfile.TemporaryDirectory() as t:
        host = Host(build(a.cxx, Path(t), a.sanitize))
        for name, make in cases.items():
            rng = random.Random(f'{seed} {name}')
            n, start, changed = 300 * (30 if a.deep else 1), time.time(), 0
            for i in range(n):
                case = make(rng)
                blocks = {b: c + bytes(BLOCK - len(c)) for b, c in case.blocks.items()}
                try:
                    d = dos.call(name, case, blocks)
                    wrong = compare(case, d, host.call(name, case, blocks))
                    changed += any(d[1][b] != blocks[b] for b in blocks) or d[2] != case.dgroup
                except Exception as e:
                    wrong = f'{type(e).__name__}: {e}'
                if wrong:
                    print(f'{name}: case {i}: {wrong}\n    ({describe(case)})')
                    failed += 1
                    break
            else:
                print(f'{name:28} {n} cases, {changed} of them wrote something, {time.time() - start:.1f} s')
    print(f'seed {seed}: {len(cases) - failed} of {len(cases)} routines the same as the original')
    return failed != 0


if __name__ == '__main__':
    sys.exit(main())

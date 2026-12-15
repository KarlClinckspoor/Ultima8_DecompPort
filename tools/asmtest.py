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
import faulthandler
import portmeasure as pm
faulthandler.enable()
sys.path.insert(0, str(pm.PORT / 'tests'))
sys.modules.setdefault('asmtest', sys.modules[__name__])       # asmcases.py imports this file by name

BLOCK = 0x10000                 # every shared block is a whole segment
CODE, DATA, STACK, FIRST, CALLS = 0x1000, 0x2000, 0x3000, 0x4000, 0xF000   # paragraphs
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


class HostOnly:
    """A variable's value that only the host has (one the port added)."""
    def __init__(self, value): self.value = value


class Linear:
    """The linear address of a shared block (for a variable only)."""
    def __init__(self, block): self.block = block


class Obj:
    """A pointer to an object of the game's at OFF in a shared block, made on the host by the class's
    default constructor (port/tests/asmstubs.cpp, asm_make), so it has its own vtable. FIELDS is its
    members by name, which the two sides lay out differently: port/tests/asmcases.py has the DOS
    offsets (DOS_FIELDS), asmstubs.cpp the host's."""
    def __init__(self, cls, block, off, **fields): self.cls, self.block, self.off, self.fields = cls, block, off, fields


class Vport:
    """A pointer to a Vport: the block its pixels are in, where in the block 'obj' its row offsets
    are, and its clip rectangle. The pointer in it differs between the two, so each has its own."""
    def __init__(self, block, ytable, rect): self.block, self.ytable, self.rect = block, ytable, rect


class Case:
    """One call: the arguments, the shared blocks' contents by name, the result's type ('w', 'b', 'l'
    or None), and DGROUP, the game's variables by name: bytes, which are compared afterwards, or a P
    or Linear, which are set and not compared. BEFORE is calls to make first, (name, arguments), their
    results not looked at.
    PASCAL is the order the arguments are pushed in. Calls to routines of other modules go to the
    stand-ins of asmcases.CALLS, and what they are given is compared too."""
    def __init__(self, args, blocks, result=None, dgroup=None, before=(), pascal=False, slots=None, objects=()):
        self.args, self.blocks, self.result, self.dgroup = args, blocks, result, dgroup or {}
        self.before, self.pascal = before, pascal
        self.extra = list(objects)    # objects that are not arguments, in the pools
        self.slots = slots or {}        # a pool whose objects are larger on the host: block: (first, DOS step, host step)

    def host_offset(self, block, off):
        if block not in self.slots or off < self.slots[block][0]:
            return off
        first, step, size = self.slots[block]
        return first + (off - first) // step * size + (off - first) % step

    def dos_offset(self, block, off):
        if block not in self.slots or off < self.slots[block][0]:
            return off
        first, step, size = self.slots[block]
        return first + (off - first) // size * step + (off - first) % size

    def objects(self):
        return [a for a in [*self.args, *(a for _, args in self.before for a in args)] if isinstance(a, Obj)] + self.extra

    def members(self, side):
        """The members of the objects, those asmcases.DOS_FIELDS names: a block with an object in it is
        compared by these, as the two sides lay it out differently."""
        import asmcases
        return {(o.block, o.off, f): side.get((o.block, o.off), f) for o in self.objects()
                for f in asmcases.DOS_FIELDS if f.startswith(o.cls + '.') and not f.endswith('.vptr')}

    def variables(self):
        return {n: v for n, v in self.dgroup.items() if isinstance(v, bytes)}

    def dos_variables(self):
        return {n: v for n, v in self.dgroup.items() if not isinstance(v, HostOnly)}

    def host_variables(self):
        return {n: v.value if isinstance(v, HostOnly) else v for n, v in self.dgroup.items()}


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
                name = name.strip().lstrip('_')
                for n in (name, name.split('(')[0]):
                    self.names.setdefault(n, (int(seg, 16), int(off, 16)))
        # where each module's part of DGROUP starts, for its variables that are not public (asmcases.MODULE_VARS)
        for seg, off, module in re.findall(r'^ ([0-9A-F]{4}):([0-9A-F]{4}) [0-9A-F]{4} C=DATA\s+S=_DATA\s+G=DGROUP\s+M=(\S+)',
                                           (folder / 'U8.MAP').read_text(errors='replace'), re.M):
            self.names.setdefault('@' + module, (int(seg, 16), int(off, 16)))
        self.u = u = unicorn.Uc(unicorn.UC_ARCH_X86, unicorn.UC_MODE_16)
        u.mem_map(0, 0x110000)
        self.stray = None
        self.loaded = None
        self.reverse = {}
        for name, where in self.names.items():
            if '(' in name or where not in self.reverse:
                self.reverse[where] = name
        self.outside = []           # the routines a stand-in takes the place of, by offset in CALLS
        u.hook_add(unicorn.UC_HOOK_CODE, self._called, begin=CALLS * 16, end=CALLS * 16 + 0xFFFF)
        u.hook_add(unicorn.UC_HOOK_INSN, self._out, aux1=x.UC_X86_INS_OUT)
        u.hook_add(unicorn.UC_HOOK_INSN, self._in, aux1=x.UC_X86_INS_IN)
        for low, high in ((0, DATA * 16), (FIRST * 16 + MAX_BLOCKS * BLOCK, 0x10FFFF)):
            u.hook_add(unicorn.UC_HOOK_MEM_WRITE, self._stray, begin=low, end=high - 1)

    def _stray(self, u, access, address, size, value, _):
        self.stray = self.stray or address

    def _out(self, u, port, size, value, _):
        self.ports.append((port, value))

    def _in(self, u, port, size, _):
        self.ports.append((port, 'read'))
        return port_gives(len(self.ports))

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

    def _image(self, k, code):
        """Segment k with its fixups made, CODE being the one under test: to it and the data segment as
        they are, to any other at a stand-in of its own in CALLS."""
        image, relocs = self.segments(k)
        para = {code: CODE, DGROUP: DATA}
        if k == DGROUP:
            self.pointers = {}      # where in DGROUP a far pointer to a routine is: (segment, offset): [places]
        for kind, flags, at, seg, off in relocs:
            if flags & 3:
                continue
            while at != 0xFFFF:
                following, = struct.unpack_from('<H', image, at)
                if k == DGROUP and kind == 3:
                    self.pointers.setdefault((seg & 255, off), []).append(at)
                if kind == 3 and (seg & 255) not in para:
                    struct.pack_into('<HH', image, at, self._outside(seg & 255, off), CALLS)
                elif kind == 3:
                    struct.pack_into('<HH', image, at, off, para[seg & 255])
                elif kind == 2:
                    struct.pack_into('<H', image, at, para.get(seg & 255, 0))
                elif kind == 5:
                    struct.pack_into('<H', image, at, off)
                if flags & 4:
                    break
                at = following
        return image

    def _outside(self, seg, off):
        name = self.reverse.get((seg, off), f'{seg:04X}:{off:04X}')
        if name not in self.outside:
            self.outside.append(name)
            self.u.mem_write(CALLS * 16 + len(self.outside) - 1, b'\xCB')      # retf
        return self.outside.index(name)

    def _called(self, u, address, size, _):
        import asmcases
        x = self.x
        name = self.outside[address - CALLS * 16]
        key = name.split('(')[0]
        if key not in asmcases.CALLS:
            raise RuntimeError(f'the original called {name}, which has no stand-in in asmcases.CALLS')
        kinds, give = asmcases.CALLS[key]
        at = u.reg_read(x.UC_X86_REG_SS) * 16 + u.reg_read(x.UC_X86_REG_SP) + 4
        args = []
        for kind in kinds:
            if kind in ('w', 'b'):
                v, = struct.unpack('<H', u.mem_read(at, 2))
                args.append(v & (0xFF if kind == 'b' else 0xFFFF))
                at += 2
            else:
                off, seg = struct.unpack('<HH', u.mem_read(at, 4))
                at += 4
                if kind == 'word@':
                    args.append(struct.unpack('<H', u.mem_read(seg * 16 + off, 2))[0])
                elif kind == 'str':
                    text = bytes(u.mem_read(seg * 16 + off, 256))
                    args.append(text[:text.index(0)].decode('latin-1'))
                else:
                    args.append(self._where(seg, off))
        self.calls.append((key, *args))
        v = give(self, *args)
        u.reg_write(x.UC_X86_REG_AX, v & 0xFFFF)
        u.reg_write(x.UC_X86_REG_DX, v >> 16 & 0xFFFF)

    def _where(self, seg, off):
        """A far pointer as (block, offset)."""
        return next(((b, off) for b, p in self.para.items() if p == seg), (f'{seg:04X}', off))

    def field(self, where, name):
        """The bytes of a member of the object at where, (block, offset), and their size."""
        import asmcases
        at, size = asmcases.DOS_FIELDS[name]
        return self.para[where[0]] * 16 + where[1] + at, size

    def get(self, where, name):
        at, size = self.field(where, name)
        return int.from_bytes(self.u.mem_read(at, size), 'little')

    def set(self, where, name, v):
        at, size = self.field(where, name)
        self.u.mem_write(at, (v & (1 << 8 * size) - 1).to_bytes(size, 'little'))

    def call(self, name, case, blocks):
        u = self.u
        seg = self.names[name][0]
        if self.loaded != seg:
            u.mem_write(CODE * 16, b'\xCC' * BLOCK)
            u.mem_write(CODE * 16, bytes(self._image(seg, seg)))
            u.ctl_remove_cache(CODE * 16, CODE * 16 + BLOCK)
            self.data = bytes(self._image(DGROUP, seg))
            self.loaded = seg
        u.mem_write(DATA * 16, self.data)
        self.calls = []
        self.para = para = {b: FIRST + i * 0x1000 for i, b in enumerate(case.blocks)}
        for where, v in case.dos_variables().items():
            if isinstance(v, P): v = struct.pack('<HH', v.off, para[v.block])
            elif isinstance(v, Linear): v = struct.pack('<I', para[v.block] * 16)
            elif isinstance(v, S): v = struct.pack('<H', para[v.block])
            u.mem_write(self._variable(where), v)
        for b, content in blocks.items():
            u.mem_write(para[b] * 16, content)
        for a in case.objects():
            self._make(a)
        self.stray, self.ports = None, []
        for first, args in case.before:
            self._enter(first, args, case.pascal, para)
        result = self._enter(name, case.args, case.pascal, para)
        if self.stray is not None:
            raise RuntimeError(f'the original wrote outside the shared memory, at {self.stray:05X}')
        out = {b: bytes(u.mem_read(para[b] * 16, BLOCK)) for b in case.blocks}
        near = {n: bytes(u.mem_read(self._variable(n), len(v))) for n, v in case.variables().items()}
        return result, out, near, self.ports, self.calls, case.members(self)

    def _variable(self, name):
        """The address of a variable, or of a member of one: GlobalTypes.typeFlags."""
        import asmcases
        if name in asmcases.MODULE_VARS:
            module, at = asmcases.MODULE_VARS[name][:2]
            return DATA * 16 + self.names['@' + module][1] + at
        if name in asmcases.DOS_FIELDS:
            whole, at = asmcases.DOS_FIELDS[name]
            return DATA * 16 + self.names[whole][1] + at
        return DATA * 16 + self.names[name][1]

    def _make(self, obj):
        """The object's vtable pointer, if it has one, then its members."""
        import asmcases
        if obj.cls in asmcases.DOS_VTABLES:
            first, at = asmcases.DOS_VTABLES[obj.cls]
            places = self.pointers.get(self.names[first], [])
            if len(places) != 1:
                raise RuntimeError(f'{len(places)} vtables with {first} in them, not one')
            self.set((obj.block, obj.off), f'{obj.cls}.vptr', places[0] - at)
        for n, v in obj.fields.items():
            self.set((obj.block, obj.off), f'{obj.cls}.{n}', v)

    def _enter(self, name, arguments, pascal, para):
        x, u = self.x, self.u
        seg, off = self.names[name]
        if self.loaded != seg:
            u.mem_write(CODE * 16, b'\xCC' * BLOCK)
            u.mem_write(CODE * 16, bytes(self._image(seg)))
            self.loaded = seg
            u.ctl_remove_cache(CODE * 16, CODE * 16 + BLOCK)
        objects, stack = 0x8000, b''
        for a in reversed(arguments) if pascal else arguments:
            if isinstance(a, W): stack += struct.pack('<H', a.v & 0xFFFF)
            elif isinstance(a, L): stack += struct.pack('<I', a.v & 0xFFFFFFFF)
            elif isinstance(a, S): stack += struct.pack('<H', para[a.block])
            elif isinstance(a, P) or isinstance(a, Obj): stack += struct.pack('<HH', a.off, para[a.block])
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
        u.emu_start(CODE * 16 + off, STACK * 16 + RETURN, count=LIMIT)
        if u.reg_read(x.UC_X86_REG_CS) != STACK or u.reg_read(x.UC_X86_REG_SP) != (0x7F00 if pascal else sp):
            raise RuntimeError('the original did not return')
        return u.reg_read(x.UC_X86_REG_AX) | u.reg_read(x.UC_X86_REG_DX) << 16


def port_gives(n):
    """What the nth port access gives, if it is a read. port/tests/asmhost.cpp has the same."""
    return n * 37 + 11 & 255


class Host:
    def __init__(self, path):
        self.lib = lib = ctypes.CDLL(str(path))
        self.names = {}             # as the game writes them, to the symbols
        plain, pretty = (subprocess.run(['nm', '-D', '--defined-only', *how, str(path)], capture_output=True, text=True,
                                        check=True).stdout.splitlines() for how in ([], ['-C']))
        for a, b in zip(plain, pretty):
            symbol, name = a.split(' ', 2)[2], b.split(' ', 2)[2]
            for n in (name, name.split('(')[0]):
                self.names.setdefault(n, symbol)
        lib.sel_map.restype, lib.sel_map.argtypes = ctypes.c_uint16, [ctypes.c_uint32] * 2
        lib.sel_host.restype, lib.sel_host.argtypes = ctypes.c_void_p, [ctypes.c_uint32]
        lib.sel_own.argtypes = [ctypes.c_uint16, ctypes.c_uint32, ctypes.c_uint32]
        self.sel, self.at, self.linear = [], [], []
        lib.asm_field.restype, lib.asm_field.argtypes = ctypes.c_long, [ctypes.c_char_p, ctypes.POINTER(ctypes.c_int)]
        lib.asm_make.restype, lib.asm_make.argtypes = ctypes.c_int, [ctypes.c_char_p, ctypes.c_void_p]
        lib.asm_string.restype, lib.asm_string.argtypes = ctypes.c_char_p, [ctypes.c_int64]
        self.callback = ctypes.CFUNCTYPE(ctypes.c_int64, ctypes.c_char_p, ctypes.POINTER(ctypes.c_int64), ctypes.c_int)(self._called)
        ctypes.c_void_p.in_dll(lib, 'asmCalled').value = ctypes.cast(self.callback, ctypes.c_void_p).value
        for i in range(MAX_BLOCKS):
            linear = 0x200000 + i * 2 * BLOCK
            self.sel.append(lib.sel_map(linear, BLOCK))
            self.at.append(lib.sel_host(linear))
            self.linear.append(linear)
            lib.sel_own(self.sel[i], linear, BLOCK)

    def call(self, name, case, blocks):
        n = {b: i for i, b in enumerate(case.blocks)}
        for b, content in blocks.items():
            ctypes.memmove(self.at[n[b]], content, BLOCK)
        self.case = case
        for where, v in case.host_variables().items():
            if isinstance(v, P): v = struct.pack('<Q', self.at[n[v.block]] + v.off)
            elif isinstance(v, Linear): v = struct.pack('<I', self.linear[n[v.block]])
            elif isinstance(v, S): v = struct.pack('<H', self.sel[n[v.block]])
            ctypes.memmove(self._variable(where), v, len(v))
        ctypes.c_int.in_dll(self.lib, 'portCount').value = 0
        self.calls, self.n = [], n
        for a in case.objects():
            if not self.lib.asm_make(a.cls.encode(), self.at[n[a.block]] + case.host_offset(a.block, a.off)):
                raise RuntimeError(f'asmstubs.cpp cannot make a {a.cls}')
            for f, v in a.fields.items():
                self.set((a.block, a.off), f'{a.cls}.{f}', v)
        for first, args in case.before:
            self._enter(first, args, None, n)
        result = self._enter(name, case.args, case.result, n)
        out = {b: ctypes.string_at(self.at[n[b]], BLOCK) for b in case.blocks}
        near = {w: ctypes.string_at(self._variable(w), len(v)) for w, v in case.variables().items()}
        count = ctypes.c_int.in_dll(self.lib, 'portCount').value
        log = (ctypes.c_int * (2 * count)).in_dll(self.lib, 'portLog')
        return (result, out, near, [(log[i], 'read' if log[i + 1] < 0 else log[i + 1]) for i in range(0, 2 * count, 2)], self.calls,
                case.members(self))

    def _variable(self, name):
        import asmcases
        if name in asmcases.MODULE_VARS:
            symbol, at = asmcases.MODULE_VARS[name][2:]
            return ctypes.addressof(ctypes.c_char.in_dll(self.lib, self.names[symbol])) + at
        if name in self.names:
            return ctypes.addressof(ctypes.c_char.in_dll(self.lib, self.names[name]))
        return self.lib.asm_field(name.encode(), None)

    def _called(self, name, args, count):
        """A stand-in on the host side: asmstubs.cpp has turned pointers into addresses and what a
        'word@' points at into the word."""
        import asmcases
        key = name.decode()
        kinds, give = asmcases.CALLS[key]
        values = [args[i] if kind in ('w', 'b', 'word@') else self.lib.asm_string(args[i]).decode('latin-1') if kind == 'str'
                  else self._where(args[i]) for i, kind in enumerate(kinds)]
        self.calls.append((key, *values))
        try:
            return give(self, *values)
        except Exception as e:          # an exception cannot pass through C++
            self.failed = e
            return 0

    def _where(self, address):
        """An address as (block, offset), the offset as DOS has it."""
        return next(((b, self.case.dos_offset(b, address - self.at[i])) for b, i in self.n.items() if 0 <= address - self.at[i] < BLOCK),
                    ('host', address))

    def field(self, where, name):
        size = ctypes.c_int()
        at = self.lib.asm_field(name.encode(), ctypes.byref(size))
        if at < 0:
            raise RuntimeError(f'asmstubs.cpp has no field {name}')
        return self.at[self.n[where[0]]] + self.case.host_offset(where[0], where[1]) + at, size.value

    def get(self, where, name):
        at, size = self.field(where, name)
        return int.from_bytes(ctypes.string_at(at, size), 'little')

    def set(self, where, name, v):
        at, size = self.field(where, name)
        ctypes.memmove(at, (v & (1 << 8 * size) - 1).to_bytes(size, 'little'), size)

    def _enter(self, name, arguments, result, n):
        args, keep = [], []
        for a in arguments:
            if isinstance(a, W): args.append(ctypes.c_int16(a.v & 0xFFFF))
            elif isinstance(a, L): args.append(ctypes.c_int32(a.v))
            elif isinstance(a, S): args.append(ctypes.c_uint16(self.sel[n[a.block]]))
            elif isinstance(a, P) or isinstance(a, Obj):
                args.append(ctypes.c_void_p(self.at[n[a.block]] + self.case.host_offset(a.block, a.off)))
            else:
                v = struct.pack('<HQB4hBB', self.sel[n[a.block]], self.at[n['obj']] + a.ytable, 0, *a.rect, 0, 0)
                keep.append(ctypes.create_string_buffer(v))
                args.append(keep[-1])
        f = getattr(self.lib, self.names[name])
        f.restype = {'w': ctypes.c_uint16, 'b': ctypes.c_uint8, 'l': ctypes.c_uint32, None: None}[result]
        self.failed = None
        v = f(*args) or 0
        if self.failed:
            raise self.failed
        return v


def build(cxx, tmp, sanitize):
    import asmcases
    prelude = tmp / 'prelude.h'
    prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
    extra = ['-g', '-O1', '-fPIC'] + (['-fsanitize=undefined', '-fno-sanitize=alignment,vptr', '-fno-sanitize-recover'] if sanitize else [])
    cc = {'clang++': 'clang', 'g++': 'gcc'}.get(cxx, os.environ.get('CC', 'cc'))
    flags = pm.host_flags(pm.headers_tree(tmp), prelude)
    jobs = [[cxx, '-c', *extra, *flags, str(p)] for p in [*(p for p in pm.port_asm() if p.name not in asmcases.UNTESTED), pm.PORT / 'tests/asmhost.cpp', pm.PORT / 'tests/asmstubs.cpp']]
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
    if dos[5] != host[5]:
        k = next(k for k in dos[5] if dos[5][k] != host[5][k])
        return f'{k[2]} of the object at {k[0]}+{k[1]:X}: {dos[5][k]:X} in DOS, {host[5][k]:X} here'
    laid_out = {o.block for o in case.objects()} | set(case.slots)
    mask = {'w': 0xFFFF, 'b': 0xFF, 'l': 0xFFFFFFFF, None: 0}[case.result]
    if dos[0] & mask != host[0] & mask:
        return f'returns {dos[0] & mask:X} in DOS and {host[0] & mask:X} here'
    for part in (1, 2):
        for b in dos[part]:
            if b not in laid_out and dos[part][b] != host[part][b]:
                at = [i for i, (p, q) in enumerate(zip(dos[part][b], host[part][b])) if p != q]
                return (f'{b}: {len(at)} bytes differ, the first at {at[0]:04X}: {dos[part][b][at[0]]:02X} in DOS, '
                        f'{host[part][b][at[0]]:02X} here')
    if dos[4] != host[4]:
        i = next((i for i, (p, q) in enumerate(zip(dos[4], host[4])) if p != q), min(len(dos[4]), len(host[4])))
        return f'call {i} to another module: {dos[4][i:i + 1]} in DOS, {host[4][i:i + 1]} here'
    if dos[3] != host[3]:
        i = next((i for i, (p, q) in enumerate(zip(dos[3], host[3])) if p != q), min(len(dos[3]), len(host[3])))
        return f'port access {i}: {dos[3][i:i + 1]} in DOS, {host[3][i:i + 1]} here (port, value)'


class Fields:
    """The members of a case's objects as it sets them, to tell whether a routine changed any."""
    def __init__(self, case): self.case = case

    def get(self, where, name):
        o = next(o for o in self.case.objects() if (o.block, o.off) == where)
        return o.fields.get(name.split('.', 1)[1], 0)


def describe(case):
    one = {Obj: lambda a: f'{a.cls} {a.fields}', W: lambda a: str(a.v), L: lambda a: f'{a.v}L', S: lambda a: f'sel {a.block}', P: lambda a: f'{a.block}+{a.off:X}',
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
            print(f'{name:28} ', end='', flush=True)      # a crash in the C++ leaves this as the last line
            rng = random.Random(f'{seed} {name}')
            n, start, changed, results = 300 * (30 if a.deep else 1), time.time(), 0, set()
            for i in range(n):
                case = make(rng)
                blocks = {b: c + bytes(BLOCK - len(c)) for b, c in case.blocks.items()}
                try:
                    d = dos.call(name, case, blocks)
                    wrong = compare(case, d, host.call(name, case, blocks))
                    results.add(d[0] & {'w': 0xFFFF, 'b': 0xFF, 'l': 0xFFFFFFFF, None: 0}[case.result])
                    changed += any(d[1][b] != blocks[b] for b in blocks if b not in {o.block for o in case.objects()} | set(case.slots)) or d[2] != case.variables() or bool(d[3]) or bool(d[4]) or d[5] != case.members(Fields(case))
                except Exception as e:
                    import traceback
                    wrong = f'{type(e).__name__}: {e}' + (''.join(traceback.format_exc(limit=-3)) if os.environ.get('ASMTEST_TRACE') else '')
                if wrong:
                    print(f'case {i}: {wrong}\n    ({describe(case)})')
                    failed += 1
                    break
            else:
                print(f'{n} cases, {changed} with something written or called, {len(results)} results, {time.time() - start:.1f} s')
    print(f'seed {seed}: {len(cases) - failed} of {len(cases)} routines the same as the original')
    return failed != 0


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
"""Differential test of the port's C++ rewrites of U8.EXE's assembly against the original.

Each `.ASM` module of `../source` is a `.cpp` file in `game/` (PORTING.md, "Assembly").
This test runs the original routine's own bytes, taken from a U8.EXE, in Unicorn, and the
port's C++ for the same routine, built into a shared library with tests/asm_shim.cpp and
called through ctypes, on the same inputs, and compares what the callers can see: the
result registers, the state the routine keeps (the random seed), and that the original
kept the registers Borland's calling convention saves (SI, DI, BP, SP, DS, SS). It is
Exhume's routine fuzzing (docs/port.md, "Fuzzing single routines"), as Ultima VI's port
does it for its drivers (u6-decompiled port/tests/*_diff.py).

The machine. U8.EXE is a Phar Lap 286 program: protected mode, a selector per segment.
The routines tested here never build a selector themselves: they use the CS, DS and ES
they are given and the selectors the loader writes into their code. So the emulator runs
them in real mode, with each NE segment the test needs at a paragraph of its own and the
segment relocations of those segments pointed at it; references to segments not loaded
point at a paragraph of HLT, so a routine that strays outside what the test set up stops
there and fails. Inputs come from a seed (printed, and given with --seed), edge values
first (0, 1, 7FFFh, 8000h, FFFFh and each routine's own boundaries).

  RAND       RandInt, Ultima5Random, PseudoRandom, SetRandomSeed, GetRandomSeed
             (RANDINT.ASM / game/u8/randint.cpp): results and the seed after each call
  COLLIDE    Collision (COLLIDE.ASM / game/u8/collide.cpp): random shape frames, both
             encodings, points inside, outside and at 16-bit extremes
  DRAW       PutPixel, DrawBox, DrawRectangle, DrawLine, ClearViewport (VDPUTPIX, VDBOX,
             VDRECT, VDLINE, CLRVPT): random viewports and clip rectangles, the whole
             64 KB of pixels compared
  COPYVP     CopyViewport (CPYVPT): two viewports of different sizes and pitches
  SCROLL     the eight MoveScreen routines (MSUP ... MSDR): every shift from 0 to the
             viewport's size less one
  SKIP       the six skip drawers, SkipDraw, SkipTransformDraw, SkipDoubleTransformDraw
             and their mirrored forms (SKIPDRAW, SDXF, SDDXF, FLIPSKIP, SDFXF, SDFDXF):
             random frames placed across the clip edges, random remap and mix tables
  SCALE      scale (SCALE.ASM): frames shrunk into boxes across the clip edges

Where the original would have stopped with a CPU fault, the case is counted as skipped
and not compared: a word at offset FFFFh of a 64 KB selector (a general protection fault),
or a divide error from idiv when a line's ends are 16-bit extremes. The port keeps going
in both, by design (segmem.h, vdline.cpp). FlipSkipDoubleTransformDraw on an uncompressed
row it cannot keep its stack balanced for ran on through lost registers and crashed the
game; the port stops there with Fatal (sdfdxf.cpp), and such a case is skipped too.

  python3 tests/asm_diff.py --exe /path/to/U8.EXE [--map ../out/U8.MAP] [--quick|--deep]
                            [--seed N] [test names...]

The EXE can also come from $U8_EXE. Any U8.EXE whose code is the decompiled source's
works: the shipped 2.13 and the rebuild in ../out differ only in DGROUP's build date and
version string. Addresses come from TLINK's map of the rebuild (../out/U8.MAP), which has
the same segment layout. Exit status 0 when everything matched.
"""
import argparse
import ctypes
import os
import random
import re
import struct
import subprocess
import sys
import tempfile

from unicorn import UC_ERR_EXCEPTION, UC_HOOK_MEM_READ, UC_HOOK_MEM_WRITE, Uc, UcError, UC_ARCH_X86, UC_MODE_16
from unicorn.x86_const import (UC_X86_REG_AX, UC_X86_REG_BX, UC_X86_REG_CX, UC_X86_REG_DX,
                               UC_X86_REG_SI, UC_X86_REG_DI, UC_X86_REG_BP, UC_X86_REG_SP,
                               UC_X86_REG_CS, UC_X86_REG_DS, UC_X86_REG_ES, UC_X86_REG_SS,
                               UC_X86_REG_EFLAGS)

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
ROOT = os.path.dirname(PORT)

# The emulated machine's paragraphs.
STOP = 0x0050          # a HLT: the far return address of every call
TRAP = 0x0060          # 64 KB of HLT: every segment the test did not load
FIRST_CODE = 0x1060    # code segments, one 64 KB slot each from here
DATA_SEG = 0x7000      # the test's own far data (shape frames)
STACK = 0x8000         # SS; SP starts at FFF0h
DGROUP_PARA = 0x9000   # U8's DGROUP (segment 94h, B960h bytes)
STACK_TOP = 0xFFF0
STEP_LIMIT = 200000    # instructions per call

U8_DGROUP = 0x94


# --- U8.EXE -----------------------------------------------------------------------------

class NeExe:
    """The NE image behind Phar Lap's stub: its segments and their relocations."""

    def __init__(self, path):
        d = self.data = open(path, 'rb').read()
        ne = struct.unpack_from('<I', d, 0x3C)[0]
        if d[ne:ne + 2] != b'NE':
            sys.exit(f'{path}: no NE header')
        count = struct.unpack_from('<H', d, ne + 0x1C)[0]
        table = ne + struct.unpack_from('<H', d, ne + 0x22)[0]
        shift = struct.unpack_from('<H', d, ne + 0x32)[0]
        self.segs = {}
        for i in range(count):
            sector, size, flags, _ = struct.unpack_from('<4H', d, table + 8 * i)
            size = size or 0x10000
            at = sector << shift
            body = bytearray(d[at:at + size]) if sector else bytearray()
            relocs = []
            if sector and flags & 0x100:
                p = at + size
                n = struct.unpack_from('<H', d, p)[0]
                relocs = [struct.unpack_from('<BBHBBH', d, p + 2 + 8 * k) for k in range(n)]
            self.segs[i + 1] = (body, relocs)


def read_map(path):
    """Public names from TLINK's map: name -> (segment, offset)."""
    out = {}
    with open(path, errors='replace') as f:
        text = f.read()
    text = text[text.index('Publics by Value'):]
    for m in re.finditer(r'^ ([0-9A-F]{4}):([0-9A-F]{4}) (.*)$', text, re.M):
        name = re.sub(r'^\s*(idle|Abs)\s', '', m.group(3)).strip()
        out.setdefault(name, (int(m.group(1), 16), int(m.group(2), 16)))
    return out


class OriginalFault(RuntimeError):
    """The original stopped with a CPU fault: there is nothing for the port to match."""


class Machine:
    """The segments a test needs, loaded at their own paragraphs, relocations applied."""

    def __init__(self, exe, segments):
        self.exe = exe
        self.para = {}
        slot = FIRST_CODE
        for s in segments:
            if s == U8_DGROUP:
                self.para[s] = DGROUP_PARA
            else:
                self.para[s] = slot
                slot += 0x1000
                assert slot <= DATA_SEG
        self.images = {s: self.relocate(s) for s in segments}
        self.uc = None
        self.hooks = []

    def add_hook(self, kind, callback, begin, end):
        """A hook kept across resets."""
        self.hooks.append((kind, callback, begin, end))
        self.uc.hook_add(kind, callback, begin=begin, end=end)

    def relocate(self, seg):
        body, relocs = self.exe.segs[seg]
        body = bytearray(body)
        for src, kind, offset, target, _, value in relocs:
            if kind & 3 != 0:          # imports (Phar Lap's API, the AIL driver): not here
                tseg, toff = None, 0
            elif target == 0xFF:       # a movable entry: U8 has none in the code tested
                tseg, toff = None, 0
            else:
                tseg, toff = target, value
            para = self.para.get(tseg, TRAP)
            if tseg not in self.para:
                toff = 0
            additive = kind & 4
            while True:
                nxt = struct.unpack_from('<H', body, offset)[0]
                if src == 2:           # selector
                    struct.pack_into('<H', body, offset, (nxt + para) & 0xFFFF if additive else para)
                elif src == 3:         # far address
                    struct.pack_into('<HH', body, offset, toff, para)
                elif src == 5:         # offset
                    struct.pack_into('<H', body, offset, (nxt + toff) & 0xFFFF if additive else toff)
                elif src == 0:         # low byte
                    body[offset] = toff & 0xFF
                else:
                    raise SystemExit(f'segment {seg:X}h: relocation type {src} not handled')
                if additive or nxt == 0xFFFF:
                    break
                offset = nxt
        return body

    def reset(self):
        """A fresh machine, every loaded segment as the loader left it."""
        uc = self.uc = Uc(UC_ARCH_X86, UC_MODE_16)
        uc.mem_map(0, 0x110000)
        uc.mem_write(STOP * 16, b'\xF4' * 16)
        uc.mem_write(TRAP * 16, b'\xF4' * 0x10000)
        for s, body in self.images.items():
            uc.mem_write(self.para[s] * 16, bytes(body))

        for hook in self.hooks:
            uc.hook_add(*hook[:2], begin=hook[2], end=hook[3])
        return uc

    def call(self, seg, off, words, ds=DGROUP_PARA, es=0, limit=STEP_LIMIT):
        """A far call, as Borland's C pushes it: the words last to first, then CS:IP."""
        uc = self.uc
        sp = STACK_TOP
        for w in reversed(list(words)):
            sp -= 2
            uc.mem_write(STACK * 16 + sp, struct.pack('<H', w & 0xFFFF))
        sp -= 4
        uc.mem_write(STACK * 16 + sp, struct.pack('<HH', 0, STOP))
        saved = dict(si=0x5151, di=0xD1D1, bp=0xB0B0)
        regs = {UC_X86_REG_SS: STACK, UC_X86_REG_SP: sp, UC_X86_REG_DS: ds, UC_X86_REG_ES: es,
                UC_X86_REG_SI: saved['si'], UC_X86_REG_DI: saved['di'],
                UC_X86_REG_BP: saved['bp'], UC_X86_REG_AX: 0xAAAA, UC_X86_REG_BX: 0xBBBB,
                UC_X86_REG_CX: 0xCCCC, UC_X86_REG_DX: 0xDDDD, UC_X86_REG_EFLAGS: 0x0002,
                UC_X86_REG_CS: self.para[seg]}
        for r, v in regs.items():
            uc.reg_write(r, v)
        start = self.para[seg] * 16 + off   # Unicorn 2 wants CS * 16 + IP
        try:
            uc.emu_start(start, STOP * 16, count=limit)
        except UcError as e:
            if e.errno == UC_ERR_EXCEPTION:
                # A CPU exception: in the code tested, a divide error from idiv. The original
                # game stopped there. The emulator cannot go on after one, so the machine is
                # built again; the caller writes its data afresh for every case.
                self.reset()
                raise OriginalFault('CPU exception')
            raise RuntimeError(f'emulation stopped: {e}')
        cs = uc.reg_read(UC_X86_REG_CS)
        if cs != STOP:
            raise RuntimeError(f'did not return (stopped in segment {cs:04X}h)')
        kept = {
            'si': uc.reg_read(UC_X86_REG_SI) == saved['si'],
            'di': uc.reg_read(UC_X86_REG_DI) == saved['di'],
            'bp': uc.reg_read(UC_X86_REG_BP) == saved['bp'],
            'sp': uc.reg_read(UC_X86_REG_SP) == sp + 4,
            'ds': uc.reg_read(UC_X86_REG_DS) == ds,
            'ss': uc.reg_read(UC_X86_REG_SS) == STACK,
        }
        bad = [k for k, ok in kept.items() if not ok]
        if bad:
            raise RuntimeError('original did not keep ' + ', '.join(bad))
        return uc.reg_read(UC_X86_REG_AX), uc.reg_read(UC_X86_REG_DX)


# --- the port ---------------------------------------------------------------------------

SHIM_SOURCES = ['tests/asm_shim.cpp', 'game/u8/randint.cpp', 'game/u8/collide.cpp',
                'game/u8/vdputpix.cpp', 'game/u8/vdbox.cpp', 'game/u8/vdrect.cpp',
                'game/u8/vdline.cpp', 'game/u8/clrvpt.cpp', 'game/u8/cpyvpt.cpp',
                'game/u8/msup.cpp', 'game/u8/msdown.cpp', 'game/u8/msleft.cpp',
                'game/u8/msright.cpp', 'game/u8/msul.cpp', 'game/u8/msur.cpp',
                'game/u8/msdl.cpp', 'game/u8/msdr.cpp', 'game/u8/skipdraw.cpp',
                'game/u8/sdxf.cpp', 'game/u8/sddxf.cpp', 'game/u8/flipskip.cpp',
                'game/u8/sdfxf.cpp', 'game/u8/sdfdxf.cpp', 'game/u8/scale.cpp']


def build_shim(outdir):
    """The modules under test, compiled as the port compiles game/ (CMakeLists.txt)."""
    cxx = os.environ.get('CXX', 'clang++')
    incs = []
    for top in ('game', 'platform'):
        for d, _, _ in os.walk(os.path.join(PORT, top)):
            incs.append('-I' + d)
    lib = os.path.join(outdir, 'asm_shim.so')
    cmd = [cxx, '-std=gnu++20', '-O2', '-fPIC', '-shared', '-fsigned-char',
           '-fno-delete-null-pointer-checks', '-fwrapv', '-fno-strict-aliasing', '-w'] + incs
    cmd += [os.path.join(PORT, s) for s in SHIM_SOURCES] + ['-o', lib]
    subprocess.run(cmd, check=True)
    c = ctypes.CDLL(lib)
    port = type('Port', (), {})()
    i16, i32 = ctypes.c_int16, ctypes.c_int32
    for name, res, args in [
            ('RandInt', i16, []), ('Ultima5Random', i16, [i16, i16]),
            ('SetRandomSeed', None, [i32]), ('GetRandomSeed', i32, []),
            ('PseudoRandom', i16, [i16]),
            ('Collision', i16, [ctypes.c_char_p, i16, i16, i16, i16]),
            ('SetVport', None, [ctypes.c_int, ctypes.c_char_p, ctypes.c_void_p, i16, i16, i16, i16]),
            ('PutPixel', i16, [i16, i16, ctypes.c_uint8]),
            ('DrawBox', None, [i16, i16, i16, i16, ctypes.c_uint8]),
            ('DrawRectangle', None, [i16, i16, i16, i16, ctypes.c_uint8]),
            ('DrawLine', None, [i16, i16, i16, i16, ctypes.c_uint8]),
            ('ClearViewport', None, [ctypes.c_uint8]), ('CopyViewport', None, []),
            ('MoveScreenUp', None, [i16]), ('MoveScreenDown', None, [i16]),
            ('MoveScreenLeft', None, [i16]), ('MoveScreenRight', None, [i16]),
            ('MoveScreenUpLeft', None, [i16, i16]), ('MoveScreenUpRight', None, [i16, i16]),
            ('MoveScreenDownLeft', None, [i16, i16]), ('MoveScreenDownRight', None, [i16, i16]),
            ('SkipDraw', i16, [i16, i16, ctypes.c_char_p]),
            ('FlipSkipDraw', i16, [i16, i16, ctypes.c_char_p]),
            ('SkipTransformDraw', i16, [i16, i16, ctypes.c_char_p, ctypes.c_char_p]),
            ('FlipSkipTransformDraw', i16, [i16, i16, ctypes.c_char_p, ctypes.c_char_p]),
            ('SkipDoubleTransformDraw', i16, [i16, i16, ctypes.c_char_p, ctypes.c_char_p]),
            ('FlipSkipDoubleTransformDraw', i16, [i16, i16, ctypes.c_char_p, ctypes.c_char_p]),
            ('scale', None, [i16, i16, i16, i16, ctypes.c_char_p]),
            ('FatalCalled', ctypes.c_int, [])]:
        f = getattr(c, 'shim_' + name)
        f.restype, f.argtypes = res, args
        setattr(port, name, f)
    return port


# --- the tests --------------------------------------------------------------------------

EDGE = [0, 1, 2, 0x7FFF, 0x8000, 0x8001, 0xFFFF, 0xFFFE]


def words(rng, n, edge=EDGE):
    """Edge values first, then random ones."""
    out = list(edge)
    while len(out) < n:
        out.append(rng.choice([rng.getrandbits(16), rng.getrandbits(4), -rng.getrandbits(4) & 0xFFFF]))
    return out[:n]


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


class Report:
    def __init__(self):
        self.fails = 0
        self.cases = 0
        self.skipped = {}    # cases the original could not have run, by the fault it took

    def check(self, test, case, dos, port):
        self.cases += 1
        if dos != port:
            self.fails += 1
            if self.fails <= 20:
                print(f'  {test}: {case}: DOS {dos} port {port}')


def test_rand(exe, syms, port, rng, n, rep):
    names = ['_RandInt', '_Ultima5Random', '_SetRandomSeed', '_GetRandomSeed', '_PseudoRandom']
    addr = {k: syms[k] for k in names}
    m = Machine(exe, [addr['_RandInt'][0], U8_DGROUP])
    m.reset()

    def dos(name, *args):
        seg, off = addr[name]
        return m.call(seg, off, args)

    def seed_both(s):
        dos('_SetRandomSeed', s & 0xFFFF, s >> 16)
        port.SetRandomSeed(ctypes.c_int32(s - (1 << 32) if s & 0x80000000 else s).value)

    def seeds():
        ax, dx = dos('_GetRandomSeed')
        return (dx << 16 | ax), port.GetRandomSeed() & 0xFFFFFFFF

    # The seed as loaded: DGROUP's initial value against the port's.
    d, p = seeds()
    rep.check('RAND', 'initial seed', hex(d), hex(p))

    seed_list = [0, 1, 0xFFFFFFFF, 0x0BAD0BAD, 0x12345678, 0x7FFFFFFF, 0x80000000]
    while len(seed_list) < max(8, n // 8):
        seed_list.append(rng.getrandbits(32))
    for s in seed_list:
        seed_both(s)
        d, p = seeds()
        rep.check('RAND', f'SetRandomSeed({s:08X}h)', hex(d), hex(p))
        for k in range(16):
            ax, _ = dos('_RandInt')
            rep.check('RAND', f'RandInt #{k} from {s:08X}h', s16(ax), port.RandInt())
        d, p = seeds()
        rep.check('RAND', f'seed after RandInt from {s:08X}h', hex(d), hex(p))

    seed_both(rng.getrandbits(32))
    for a, b in zip(words(rng, n), words(rng, n, EDGE[::-1])):
        ax, _ = dos('_Ultima5Random', a, b)
        rep.check('RAND', f'Ultima5Random({a:04X}h, {b:04X}h)', s16(ax), port.Ultima5Random(s16(a), s16(b)))
    for v in words(rng, n):
        ax, _ = dos('_PseudoRandom', v)
        rep.check('RAND', f'PseudoRandom({v:04X}h)', s16(ax), port.PseudoRandom(s16(v)))
    d, p = seeds()
    rep.check('RAND', 'seed at the end', hex(d), hex(p))


def make_frame(rng, exact=False):
    """A shape frame as U8SHAPES.FLX stores one: header, a row table, each row's runs.

    With exact, every row's skips and runs add up to the frame's width, as in the game's
    shapes: the drawers walk a row until the count comes out at exactly the width, so a row
    that overshoots sends them through whatever follows. Collision stops at the width, so its
    test also gets rows that overshoot."""
    compressed = rng.random() < 0.6
    width = rng.choice([1, 2, rng.randint(1, 64), rng.randint(1, 300)])
    height = rng.choice([1, rng.randint(1, 64), rng.randint(1, 200)])
    xoff = rng.choice([0, width // 2, width - 1, rng.randint(-40, 340), rng.getrandbits(16)])
    yoff = rng.choice([0, height // 2, height - 1, rng.randint(-40, 240), rng.getrandbits(16)])
    rows = []
    for _ in range(height):
        row = bytearray()
        x = 0
        while x < width:
            skip = min(rng.choice([0, 0, 1, rng.randint(0, 20)]), 255)
            if exact:
                skip = min(skip, width - x)
            x += skip
            row.append(skip)
            if x >= width:
                break
            count = min(rng.randint(1, max(1, min(width - x + 3, 120))), 127)
            if exact:
                count = min(count, width - x)
            if compressed and rng.random() < 0.4:
                row += bytes([count << 1 | 1, rng.getrandbits(8)])
            else:
                row.append(count << 1 if compressed else count)
                row += bytes(rng.getrandbits(8) for _ in range(count))
            x += count
        rows.append(bytes(row))
    head = struct.pack('<5H', 1 if compressed else 0, width, height, xoff & 0xFFFF, yoff & 0xFFFF)
    table_at = len(head)
    data_at = table_at + 2 * height
    frame = bytearray(head + bytes(2 * height))
    for i, r in enumerate(rows):
        slot = table_at + 2 * i
        struct.pack_into('<H', frame, slot, (len(frame) - slot) & 0xFFFF)
        frame += r
    return bytes(frame), s16(xoff), s16(yoff), width, height


def test_collide(exe, syms, port, rng, n, rep):
    seg, off = syms['_Collision']
    m = Machine(exe, [seg, U8_DGROUP])
    m.reset()
    frames = max(4, n // 25)
    for f in range(frames):
        frame, xoff, yoff, width, height = make_frame(rng)
        if len(frame) > 0xFFF0:
            continue
        # The frame at offset 0 of its own segment, the rest of the segment FFh. A point
        # whose 16-bit row or column wraps makes the original read a row offset outside the
        # frame, within the segment (its offsets wrap at 64 KB); FFh there ends every walk
        # (a skip of 255). The port gets the same segment three times over, so that the same
        # reads, which do not wrap on the host, find the same bytes.
        seg_bytes = frame + b'\xFF' * (0x10000 - len(frame))
        m.uc.mem_write(DATA_SEG * 16, seg_bytes)
        buf = ctypes.create_string_buffer(seg_bytes * 3, 0x30000)
        ox, oy = rng.getrandbits(16), rng.getrandbits(16)
        pts = []
        for _ in range(25):
            pick = rng.random()
            if pick < 0.6:      # on the frame
                x = (ox - xoff + rng.randint(-2, width + 1)) & 0xFFFF
                y = (oy - yoff + rng.randint(-2, height + 1)) & 0xFFFF
            elif pick < 0.8:    # 16-bit extremes around the origin
                x = (ox + rng.choice(EDGE)) & 0xFFFF
                y = (oy + rng.choice(EDGE)) & 0xFFFF
            else:
                x, y = rng.getrandbits(16), rng.getrandbits(16)
            pts.append((x, y))
        for x, y in pts:
            try:
                ax, _ = m.call(seg, off, [0, DATA_SEG, ox, oy, x, y])
                dos = s16(ax)
            except RuntimeError as e:
                dos = str(e)
            got = port.Collision(buf, s16(ox), s16(oy), s16(x), s16(y))
            rep.check('COLLIDE', f'frame {f} ({width}x{height}, offsets {xoff},{yoff}, '
                      f'{"compressed" if frame[0] & 1 else "plain"}) origin ({s16(ox)},{s16(oy)}) '
                      f'point ({s16(x)},{s16(y)})', dos, got)


# --- viewports ---------------------------------------------------------------------------
# DOS VPORT (VPORT.INC), 15 bytes: vpSeg dw, vpYTable dd, vpYTableFlag db, vpX1..vpY2 dw.
# Viewport 0's pixels are segment A000h, viewport 1's C000h; both structs and row tables sit
# in the test's data segment. The port gets the same 64 KB and the same row table for each:
# its offsets are 16 bits, so they wrap in the same 64 KB.
#
# A word stored or moved at offset FFFFh was a general protection fault in the original (its
# selectors were 64 KB long); the emulator, in real mode, would carry it into the next
# paragraphs instead. The 64 KB after each pixel segment is left empty and watched: a case
# that touches it is counted as one the original could not run, and not compared.

PIX = [0xA000, 0xC000]
VP_OFF = [0x0000, 0x0020]
YT_OFF = [0x0100, 0x1100]
YROWS = 0x800
VP_LIMIT = 5_000_000


class Viewports:
    def __init__(self, m, port):
        self.m, self.port = m, port
        self.ytables = [None, None]
        self.bufs = [None, None]
        self.faulted = False

        # The emulator reports a word at FFFFh as one access starting there.
        def guard(uc, access, address, size, value, data):
            if address + size > ((address + 3) & ~0xFFFF):
                self.faulted = 'a 64 KB overrun'
        for p in PIX:
            end = (p + 0x1000) * 16
            m.add_hook(UC_HOOK_MEM_READ | UC_HOOK_MEM_WRITE, guard, end - 3, end + 15)

    def make(self, rng, i, small=False):
        """A clip rectangle inside a buffer whose rows are pitch bytes apart from base."""
        pitch = rng.choice([320, 256, 320, rng.randint(1, 400)])
        w = rng.randint(1, min(pitch, 64 if small else 320))
        h = rng.randint(1, 48 if small else 200)
        x1 = rng.randint(0, pitch - w)
        y1 = rng.randint(0, 40)
        base = rng.choice([0, 0, rng.getrandbits(16)])
        table = [(base + y * pitch) & 0xFFFF for y in range(YROWS)]
        pixels = rng.randbytes(0x10000)
        rect = (x1, y1, x1 + w - 1, y1 + h - 1)
        uc = self.m.uc
        uc.mem_write(PIX[i] * 16, pixels)
        uc.mem_write(DATA_SEG * 16 + YT_OFF[i], struct.pack(f'<{YROWS}H', *table))
        uc.mem_write(DATA_SEG * 16 + VP_OFF[i],
                     struct.pack('<HHHBhhhh', PIX[i], YT_OFF[i], DATA_SEG, 0, *rect))
        self.bufs[i] = ctypes.create_string_buffer(pixels, 0x10000)
        self.ytables[i] = (ctypes.c_uint16 * YROWS)(*table)
        self.port.SetVport(i, self.bufs[i], self.ytables[i], *rect)
        return rect

    def call(self, name, words, limit=VP_LIMIT):
        seg, off = self.syms['_' + name]
        self.faulted = False
        try:
            return self.m.call(seg, off, words, limit=limit)
        except OriginalFault:
            self.faulted = 'a divide error'
            return None, None

    def compare(self, rep, test, case, dos_ret=None, port_ret=None, which=(0,)):
        if self.faulted:
            rep.skipped[self.faulted] = rep.skipped.get(self.faulted, 0) + 1
            return
        dos, got = [dos_ret], [port_ret]
        for i in which:
            a = self.m.uc.mem_read(PIX[i] * 16, 0x10000)
            b = self.bufs[i].raw[:0x10000]
            if a == b:
                dos.append('same'), got.append('same')
            else:
                diff = [k for k in range(0x10000) if a[k] != b[k]]
                k = diff[0]
                dos.append(f'{len(diff)} bytes differ in segment {i}, first at {k:04X}h: {a[k]:02X}')
                got.append(f'{b[k]:02X}')
        rep.check(test, case, dos, got)


def vp_machine(exe, syms, port, names):
    segs = sorted({syms['_' + n][0] for n in names} | {U8_DGROUP})
    m = Machine(exe, segs)
    m.reset()
    v = Viewports(m, port)
    v.syms = syms
    return v


def coord(rng, lo, hi):
    """Near the clip rectangle mostly, sometimes anywhere in 16 bits."""
    pick = rng.random()
    if pick < 0.75:
        return rng.randint(lo - 12, hi + 12)
    if pick < 0.9:
        return s16(rng.choice(EDGE))
    return s16(rng.getrandbits(16))


def test_draw(exe, syms, port, rng, n, rep):
    names = ['PutPixel', 'DrawBox', 'DrawRectangle', 'DrawLine', 'ClearViewport']
    v = vp_machine(exe, syms, port, names)
    vp = [VP_OFF[0], DATA_SEG]
    for case in range(n):
        rect = v.make(rng, 0)
        x1, y1, x2, y2 = rect
        color = rng.getrandbits(8)
        name = names[case % len(names)]
        if name == 'ClearViewport':
            args = (color,)
        elif name == 'PutPixel':
            args = (coord(rng, x1, x2), coord(rng, y1, y2), color)
        else:
            xa, xb = coord(rng, x1, x2), coord(rng, x1, x2)
            ya, yb = coord(rng, y1, y2), coord(rng, y1, y2)
            if name != 'DrawLine':
                # A box whose corners are the wrong way round fills with 16-bit counts, most
                # of the segment many times over, as the original would have; the game never
                # draws one.
                xa, xb, ya, yb = min(xa, xb), max(xa, xb), min(ya, yb), max(ya, yb)
            args = (xa, ya, xb, yb, color)
        try:
            ax, _ = v.call(name, vp + [a & 0xFFFF for a in args])
            dos_ret = s16(ax) if name == 'PutPixel' and ax is not None else None
        except RuntimeError as e:
            dos_ret = str(e)
        port_ret = getattr(port, name)(*args)
        v.compare(rep, 'DRAW', f'{name}{args} clip {rect}', dos_ret, port_ret)


def test_copyvp(exe, syms, port, rng, n, rep):
    v = vp_machine(exe, syms, port, ['CopyViewport'])
    for case in range(max(20, n // 4)):
        src = v.make(rng, 0)
        dest = v.make(rng, 1)
        try:
            v.call('CopyViewport', [VP_OFF[1], DATA_SEG, VP_OFF[0], DATA_SEG])
            dos_ret = None
        except RuntimeError as e:
            dos_ret = str(e)
        port.CopyViewport()
        v.compare(rep, 'COPYVP', f'src clip {src} dest clip {dest}', dos_ret, None, which=(0, 1))


def test_scroll(exe, syms, port, rng, n, rep):
    one = ['MoveScreenUp', 'MoveScreenDown', 'MoveScreenLeft', 'MoveScreenRight']
    two = ['MoveScreenUpLeft', 'MoveScreenUpRight', 'MoveScreenDownLeft', 'MoveScreenDownRight']
    v = vp_machine(exe, syms, port, one + two)
    vp = [VP_OFF[0], DATA_SEG]

    def shift(dim):
        # The game scrolls by less than the viewport; 0 and dim - 1 are the ends.
        return min(dim - 1, rng.choice([0, 1, dim - 1, rng.randint(0, dim - 1), rng.randint(0, 16)]))

    names = one + two
    for case in range(max(40, n // 2)):
        rect = v.make(rng, 0)
        w, h = rect[2] - rect[0] + 1, rect[3] - rect[1] + 1
        name = names[case % len(names)]
        if name in two:
            args = (shift(w), shift(h))
        elif name in ('MoveScreenLeft', 'MoveScreenRight'):
            args = (shift(w),)
        else:
            args = (shift(h),)
        try:
            v.call(name, vp + list(args))
            dos_ret = None
        except RuntimeError as e:
            dos_ret = str(e)
        getattr(port, name)(*args)
        v.compare(rep, 'SCROLL', f'{name}{args} clip {rect}', dos_ret, None)


# --- shape frames into a viewport ----------------------------------------------------------
# The frame sits at offset 0 of segment E000h, the rest of that segment FFh; the remap or mix
# table fills segment F000h. The port gets the same bytes. A remap table is the first 256
# bytes of it; a mix table is all 64 KB, the first 256 bytes each a row number or FFh (draw
# the shape pixel as is).

FRAME_SEG = 0xE000
TABLE_SEG = 0xF000
SKIP_PLAIN = ['SkipDraw', 'FlipSkipDraw']
SKIP_TABLE = ['SkipTransformDraw', 'FlipSkipTransformDraw', 'SkipDoubleTransformDraw',
              'FlipSkipDoubleTransformDraw']


def load_frame(v, frame):
    seg_bytes = frame + b'\xFF' * (0x10000 - len(frame))
    v.m.uc.mem_write(FRAME_SEG * 16, seg_bytes)
    return ctypes.create_string_buffer(seg_bytes * 2, 0x20000)


def load_table(v, rng):
    table = bytearray(rng.randbytes(0x10000))
    for k in range(256):
        if rng.random() < 0.3:
            table[k] = 0xFF
    table = bytes(table)
    v.m.uc.mem_write(TABLE_SEG * 16, table)
    return ctypes.create_string_buffer(table, 0x10000)


def place(rng, lo, hi, size, off):
    """Where a frame's hot spot goes: so that the frame overlaps the clip edge mostly."""
    if rng.random() < 0.8:
        return s16(rng.randint(lo - size - 2, hi + 2) + off)
    return coord(rng, lo, hi)


def test_skip(exe, syms, port, rng, n, rep):
    names = SKIP_PLAIN + SKIP_TABLE
    v = vp_machine(exe, syms, port, names)
    vp = [VP_OFF[0], DATA_SEG]
    for case in range(n):
        frame, xoff, yoff, width, height = make_frame(rng, exact=True)
        if len(frame) > 0xFFF0:
            continue
        rect = v.make(rng, 0)
        buf = load_frame(v, frame)
        name = names[case % len(names)]
        # A mirrored frame's hot spot is sfXOff in from its right edge.
        x = place(rng, rect[0], rect[2], width, width - 1 - xoff if 'Flip' in name else xoff)
        y = place(rng, rect[1], rect[3], height, yoff)
        words = vp + [x & 0xFFFF, y & 0xFFFF, 0, FRAME_SEG]
        args = [x, y, buf]
        if name in SKIP_TABLE:
            table = load_table(v, rng)
            words += [0, TABLE_SEG]
            args.append(table)
        try:
            ax, _ = v.call(name, words)
            dos_ret = s16(ax) if ax is not None else None
        except RuntimeError as e:
            dos_ret = str(e)
        port_ret = getattr(port, name)(*args)
        if port.FatalCalled():
            if isinstance(dos_ret, str):
                # FlipSkipDoubleTransformDraw on a row it cannot balance its stack for
                # (sdfdxf.cpp): the original ran on through lost registers, the port stops.
                rep.skipped['a broken stack'] = rep.skipped.get('a broken stack', 0) + 1
                continue
            port_ret = 'Fatal'
        v.compare(rep, 'SKIP', f'{name} at ({x},{y}) frame {width}x{height} offsets '
                  f'{xoff},{yoff} {"compressed" if frame[0] & 1 else "plain"} clip {rect}',
                  dos_ret, port_ret)


def test_scale(exe, syms, port, rng, n, rep):
    v = vp_machine(exe, syms, port, ['scale'])
    vp = [VP_OFF[0], DATA_SEG]
    for case in range(max(40, n // 2)):
        frame, xoff, yoff, width, height = make_frame(rng, exact=True)
        if len(frame) > 0xFFF0:
            continue
        rect = v.make(rng, 0)
        buf = load_frame(v, frame)

        def span(lo, hi, size):
            # The game shrinks a frame into a box no bigger than the frame; sometimes bigger.
            a = rng.randint(lo - 20, hi + 4)
            d = rng.choice([1, size, max(1, size // 2), rng.randint(1, size + 8)])
            return a, a + d - 1
        x1, x2 = span(rect[0], rect[2], width)
        y1, y2 = span(rect[1], rect[3], height)
        try:
            v.call('scale', vp + [x1 & 0xFFFF, y1 & 0xFFFF, x2 & 0xFFFF, y2 & 0xFFFF, 0, FRAME_SEG])
            dos_ret = None
        except RuntimeError as e:
            dos_ret = str(e)
        port.scale(x1, y1, x2, y2, buf)
        if port.FatalCalled():
            dos_ret = dos_ret or 'returned'
            port_ret = 'Fatal'
        else:
            port_ret = None
        v.compare(rep, 'SCALE', f'scale ({x1},{y1})-({x2},{y2}) frame {width}x{height} '
                  f'{"compressed" if frame[0] & 1 else "plain"} clip {rect}', dos_ret, port_ret)


TESTS = {'RAND': test_rand, 'COLLIDE': test_collide, 'DRAW': test_draw, 'COPYVP': test_copyvp,
         'SCROLL': test_scroll, 'SKIP': test_skip, 'SCALE': test_scale}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('tests', nargs='*', help='names from: ' + ' '.join(TESTS))
    ap.add_argument('--exe', default=os.environ.get('U8_EXE'), help='a U8.EXE ($U8_EXE)')
    ap.add_argument('--map', default=os.path.join(ROOT, 'out', 'U8.MAP'))
    ap.add_argument('--seed', type=int)
    g = ap.add_mutually_exclusive_group()
    g.add_argument('--quick', action='store_true', help='a few hundred cases a test (default)')
    g.add_argument('--deep', action='store_true', help='fifty times as many')
    a = ap.parse_args()
    if not a.exe:
        sys.exit('give --exe or set U8_EXE to a U8.EXE (never committed)')
    seed = a.seed if a.seed is not None else random.SystemRandom().getrandbits(32)
    n = 400 * (50 if a.deep else 1)
    print(f'seed {seed}')
    exe = NeExe(a.exe)
    syms = read_map(a.map)
    with tempfile.TemporaryDirectory() as tmp:
        port = build_shim(tmp)
        rep = Report()
        for name in a.tests or TESTS:
            before = rep.fails, rep.cases
            rep.skipped = {}
            TESTS[name](exe, syms, port, random.Random(f'{seed}:{name}'), n, rep)
            fails, cases = rep.fails - before[0], rep.cases - before[1]
            note = ''.join(f', {k} skipped ({why}, a fault in the original)'
                           for why, k in sorted(rep.skipped.items()))
            print(f'{name:8} {"ok  " if not fails else "FAIL"} {cases} cases, {fails} differ{note}')
    sys.exit(1 if rep.fails else 0)


if __name__ == '__main__':
    main()

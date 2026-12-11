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

from unicorn import Uc, UcError, UC_ARCH_X86, UC_MODE_16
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
        return uc

    def call(self, seg, off, words, ds=DGROUP_PARA, es=0):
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
            uc.emu_start(start, STOP * 16, count=STEP_LIMIT)
        except UcError as e:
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

SHIM_SOURCES = ['tests/asm_shim.cpp', 'game/u8/randint.cpp', 'game/u8/collide.cpp']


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
            ('Collision', i16, [ctypes.c_char_p, i16, i16, i16, i16])]:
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


def make_frame(rng):
    """A shape frame as U8SHAPES.FLX stores one: header, a row table, each row's runs."""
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
            x += skip
            row.append(skip)
            if x >= width:
                break
            count = min(rng.randint(1, max(1, min(width - x + 3, 120))), 127)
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


TESTS = {'RAND': test_rand, 'COLLIDE': test_collide}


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
            TESTS[name](exe, syms, port, random.Random(f'{seed}:{name}'), n, rep)
            fails, cases = rep.fails - before[0], rep.cases - before[1]
            print(f'{name:8} {"ok  " if not fails else "FAIL"} {cases} cases, {fails} differ')
    sys.exit(1 if rep.fails else 0)


if __name__ == '__main__':
    main()

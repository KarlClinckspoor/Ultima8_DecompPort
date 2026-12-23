#!/usr/bin/env python3
"""Compare the port's XMIDI driver (port/xmidrv.cpp over Exhume's xmidi.c, mt32.c and yamaha.c) with
the user's own AILXMI.DLL, call for call.

    exhume/.venv/bin/python tools/xmicheck.py [--data FOLDER] [--dll FILE] [--ticks N] [--branch N]
                                              [--records R,R,...] [--stress N] [--cxx CLANG++]

Ultima 8 imports its music calls from AILXMI.DLL, which its installer copied from SOUND\\A16MT32.DLL
(the Roland MT-32 through an MPU-401) or SOUND\\A16SBFM.DLL (the Sound Blaster's FM chip): Miles'
XMIDI driver of AIL 2.14 with Origin's 1993 changes, built as a Phar Lap DLL. The tool loads the
DLL (--dll, by default the game's AILXMI.DLL) into Unicorn, an x86 emulator: its two segments at
fixed paragraphs, its two selector fixups pointed at the data segment's paragraph, which code
that only loads its selector cannot tell from protected mode. It builds the port's driver into a
library, and makes the same calls of both, as the game makes them (AMUSIC.CPP, MUSICFLS.CPP):
describe, init, each tune of MUSIC.FLX for that driver registered (on the FM chip with the
timbres it asks for, from the GTL record), started, served --ticks times with its status and
measure asked, and a branch every --branch ticks, then stopped and released. Every byte the DLL
writes to the MPU-401's data port or the FM chip's registers must be the port's, on the same
service tick, and every answer the same. Then --stress made-up tunes the same way: random notes, more
at once than the FM chip has voices (which the game's music never does), on every channel, with
the pedal, the volumes, the bends, the programs and the voice protection changing under them.

--data is the game folder (U8_GAMEDATA by default, as exhume.toml's [replay] data). Needs Unicorn:
python3 -m venv exhume/.venv && exhume/.venv/bin/pip install -r exhume/tools/requirements.txt
"""
import argparse, ctypes, os, random, struct, subprocess, sys, tempfile
from pathlib import Path
import portmeasure as pm

try:
    from unicorn import Uc, UC_ARCH_X86, UC_MODE_16, UC_HOOK_INSN
    from unicorn.x86_const import (UC_X86_REG_CS, UC_X86_REG_IP, UC_X86_REG_SS, UC_X86_REG_SP, UC_X86_REG_DS,
                                   UC_X86_REG_ES, UC_X86_REG_AX, UC_X86_REG_DX, UC_X86_REG_EFLAGS,
                                   UC_X86_INS_OUT, UC_X86_INS_IN)
except ImportError:
    sys.exit('xmicheck.py: needs Unicorn (exhume/.venv/bin/pip install -r exhume/tools/requirements.txt)')

CODE, DATA, XMI, STATE, CACHE, TIMB, STACK, RET = 0x1000, 0x2000, 0x3000, 0x5000, 0x5400, 0x6000, 0x7000, 0x0F00
NW = 1 << 22
GTL = 0x103                     # MUSIC.FLX's global timbre library (MUSICFLS.CPP)


def u16(b, o): return struct.unpack_from('<H', b, o)[0]


def ne_load(path):
    """An NE file's segments (body with fixups, their list) and its exports by name -> (segment, offset)."""
    d = open(path, 'rb').read()
    ne = struct.unpack_from('<I', d, 0x3C)[0]
    if d[ne:ne + 2] != b'NE': sys.exit(f'{path} is not an NE file')
    nseg, segtab, restab = u16(d, ne + 0x1C), ne + u16(d, ne + 0x22), ne + u16(d, ne + 0x26)
    entries, nrestab, align = ne + u16(d, ne + 4), struct.unpack_from('<I', d, ne + 0x2C)[0], u16(d, ne + 0x32)
    segs = []
    for i in range(nseg):
        off, ln, fl, _ = struct.unpack_from('<HHHH', d, segtab + 8 * i)
        off <<= align; ln = ln or 0x10000
        rel = []
        if fl & 0x100:
            n = u16(d, off + ln)
            rel = [struct.unpack_from('<BBHHH', d, off + ln + 2 + 8 * k) for k in range(n)]
        segs.append((bytearray(d[off:off + ln]), rel))
    names = {}
    for p in (restab, nrestab):
        while d[p]:
            n = d[p]; names[u16(d, p + 1 + n)] = d[p + 1:p + 1 + n].decode(); p += 3 + n
    ents, p, o = {}, entries, 1
    while d[p]:
        cnt, ind = d[p], d[p + 1]; p += 2
        for _ in range(cnt):
            if ind == 0xFF: ents[o] = (d[p + 3], u16(d, p + 4)); p += 6
            elif ind: ents[o] = (ind, u16(d, p + 1)); p += 3
            o += 1
    return segs, {names[k].lstrip('_').upper(): v for k, v in ents.items() if k in names}


class Dll:
    """The DLL in Unicorn: its exports called as the game calls them (far, C, arguments pushed)."""
    def __init__(self, path):
        segs, self.ents = ne_load(path)
        if len(segs) != 2: sys.exit(f'{path}: {len(segs)} segments, not a code and a data one')
        para = {1: CODE, 2: DATA}
        mu = self.mu = Uc(UC_ARCH_X86, UC_MODE_16)
        mu.mem_map(0, 0x100000)
        for i, (body, rel) in enumerate(segs):
            for atype, rtype, off, a, _ in rel:
                if atype != 2 or rtype != 0 or a not in para:
                    sys.exit(f'{path}: a fixup the tool does not know ({atype}, {rtype}, segment {a})')
                while True:                         # a chain of the same fixup, 0FFFFh at its end
                    nxt = u16(body, off); struct.pack_into('<H', body, off, para[a])
                    if nxt == 0xFFFF: break
                    off = nxt
            mu.mem_write(para[i + 1] * 16, bytes(body))
        mu.mem_write(0x463, struct.pack('<H', 0x3D4))     # the BIOS's CRTC port, for sysex_wait
        self.writes, self.tick, self.ack, self.vbl, self.reg = [], 0, 0, 0, {}
        mu.hook_add(UC_HOOK_INSN, self.on_out, None, 1, 0, UC_X86_INS_OUT)
        mu.hook_add(UC_HOOK_INSN, self.on_in, None, 1, 0, UC_X86_INS_IN)

    def ports(self, io, mpu):
        self.io, self.mpu = io, mpu
        # the FM chip's index ports (data at index + 1): the Sound Blaster's at io + 8, the Ad Lib's
        self.index = {} if mpu else {io + 8: 0, 0x388: 0}

    def on_out(self, uc, port, size, value, ud):
        value &= 0xFF
        if self.mpu:
            if port == self.io: self.writes.append((self.tick, -1, value))
            elif port == self.io + 1: self.ack = 1     # a command: the MPU-401 acknowledges it
            return
        if port in self.index: self.reg[port] = value
        elif port - 1 in self.index:
            self.writes.append((self.tick, self.index[port - 1] << 16 | self.reg.get(port - 1, 0), value))

    def on_in(self, uc, port, size, ud):
        if port == 0x3DA:                           # the VGA's status: sysex_wait counts retraces
            self.vbl ^= 8; return self.vbl
        if self.mpu and port == self.io + 1: return 0x00 if self.ack else 0x80
        if self.mpu and port == self.io:
            if self.ack: self.ack = 0; return 0xFE
        return 0

    def call(self, name, *words):
        mu = self.mu
        sp = 0xFFF0
        for w in reversed(words):
            sp -= 2; mu.mem_write(STACK * 16 + sp, struct.pack('<H', w & 0xFFFF))
        sp -= 4; mu.mem_write(STACK * 16 + sp, struct.pack('<HH', 0, RET))
        for r, v in ((UC_X86_REG_SS, STACK), (UC_X86_REG_SP, sp), (UC_X86_REG_CS, CODE),
                     (UC_X86_REG_DS, DATA), (UC_X86_REG_ES, DATA), (UC_X86_REG_EFLAGS, 0x202)):
            mu.reg_write(r, v)
        mu.emu_start(self.ents[name][1], RET * 16, count=50_000_000)   # CODE's base is 0 modulo 64 KB
        if (mu.reg_read(UC_X86_REG_CS), mu.reg_read(UC_X86_REG_IP)) != (RET, 0):
            sys.exit(f'{name} did not return (stopped at {mu.reg_read(UC_X86_REG_CS):04X}:{mu.reg_read(UC_X86_REG_IP):04X})')
        return mu.reg_read(UC_X86_REG_AX), mu.reg_read(UC_X86_REG_DX)


def build(cxx, tmp):
    prelude = tmp / 'prelude.h'
    prelude.write_text(''.join(f'#define {k}\n' for k in pm.KEYWORDS))
    cc = {'clang++': 'clang', 'g++': 'gcc'}.get(cxx, os.environ.get('CC', 'cc'))
    extra = ['-g', '-O1', '-fPIC', '-w']
    sound = pm.RUNTIME / 'sound'
    jobs = [[cxx, '-c', *extra, *pm.host_flags(pm.headers_tree(tmp), prelude), str(pm.PORT / 'xmidrv.cpp')]]
    game = tmp / 'game.cpp'     # the game's one variable that xmidrv.cpp sets (AMUSIC.CPP)
    game.write_text('struct Music { static short mpu_401_device; };\nshort Music::mpu_401_device;\n')
    jobs += [[cxx, '-c', *extra, str(game)]]
    jobs += [[cc, '-c', *extra, '-I', str(sound), '-I', str(pm.RUNTIME), str(p)] for p in
             (sound / 'xmidi.c', sound / 'mt32.c', sound / 'yamaha.c', pm.PORT / 'originfm.c', pm.PORT / 'tests/xmistubs.c')]
    objects = []
    for i, job in enumerate(jobs):
        objects.append(str(tmp / f'{i}.o'))
        if subprocess.run(job + ['-o', objects[-1]]).returncode: sys.exit(f'{job[-1]} does not build')
    lib = tmp / 'xmi.so'
    if subprocess.run([cxx, '-shared', *extra, *objects, '-Wl,-z,defs', '-o', str(lib)]).returncode:
        sys.exit('the library does not link')
    return lib


class Port:
    """The port's driver: XMI_ as the game calls them, in the library."""
    def __init__(self, lib, dll):
        L = self.L = ctypes.CDLL(str(lib))
        V, U, I = ctypes.c_void_p, ctypes.c_uint16, ctypes.c_int16
        sig = {'XMI_describe_driver': (V, []), 'XMI_detect_device': (I, [U] * 4), 'XMI_init_driver': (None, [U] * 4),
               'XMI_SERVE_DRIVER': (None, []), 'XMI_state_table_size': (I, []), 'XMI_default_timbre_cache_size': (U, []),
               'XMI_define_timbre_cache': (None, [V, U]), 'XMI_install_timbre': (None, [I, I, V]),
               'XMI_register_sequence': (U, [V, U, V, V]), 'XMI_timbre_request': (U, [U]),
               'XMI_sequence_status': (U, [U]), 'XMI_measure_count': (I, [U]), 'XMI_branch_index': (I, [U, U])}
        for n in ('release_sequence_handle', 'start_sequence', 'stop_sequence', 'resume_sequence'):
            sig['XMI_' + n] = (None, [U])
        for n, (res, args) in sig.items():
            f = getattr(L, n); f.restype = res; f.argtypes = args
        self.name = ctypes.c_char_p(str(dll).encode())
        ctypes.c_void_p.in_dll(L, 'xmi_dll').value = ctypes.cast(self.name, ctypes.c_void_p).value
        self.tick = ctypes.c_uint32.in_dll(L, 'xmi_tick')
        self.nw = ctypes.c_int.in_dll(L, 'xmi_nw')
        self.wt = (ctypes.c_uint32 * NW).in_dll(L, 'xmi_w_tick')
        self.wc = (ctypes.c_int32 * NW).in_dll(L, 'xmi_w_chip')
        self.wv = (ctypes.c_int32 * NW).in_dll(L, 'xmi_w_val')
        self.keep = []

    def __getattr__(self, n): return getattr(self.L, 'XMI_' + n)

    def buffer(self, data, size=None):
        b = ctypes.create_string_buffer(data, size or len(data)); self.keep.append(b); return b

    def writes(self, start):
        return [(self.wt[i], self.wc[i], self.wv[i]) for i in range(start, self.nw.value)]


def flex(path):
    d = open(path, 'rb').read()
    n = struct.unpack_from('<I', d, 0x54)[0]
    out = {}
    for i in range(n):
        o, s = struct.unpack_from('<II', d, 0x80 + 8 * i)
        if s: out[i] = d[o:o + s]
    return out


def gtl_timbre(gtl, bank, patch):
    """MUSICFLS.CPP's load_global_timbre: the timbre's bytes, its length word first, or None."""
    p = 0
    while p + 6 <= len(gtl):
        tp, tb, off = struct.unpack_from('<bbi', gtl, p); p += 6
        if tb == -1: return None
        if tb == (bank if bank < 128 else bank - 256) and tp == (patch if patch < 128 else patch - 256):
            n = struct.unpack_from('<h', gtl, off)[0]
            return gtl[off:off + n] if n else None
    return None


def stress(seed, patches):
    """A made-up tune: an XMIDI file of one sequence, its timbres from patches, [(bank, number)].
    At most 30 notes at once: with 32 AIL's queue wraps wrongly (after its last entry expires, REPE SCASB
    runs with CX 0 on old flags), and the DLL sends junk until its count is 0. The port does not copy that."""
    r = random.Random(seed)
    chunk = lambda tag, b: tag + struct.pack('>I', len(b)) + b + b'\0' * (len(b) & 1)
    picked = r.sample([p for p in patches if p[0] == 0], 12)
    drums = [p for p in patches if p[0] == 127]
    ev, now, ends = bytearray(), 0, []
    for c in range(1, 15):
        if c != 9: ev += bytes((0xC0 | c, r.choice(picked)[1]))
    for _ in range(1500):
        c, k = r.randrange(1, 15), r.random()
        ends = [e for e in ends if e > now]
        if k < 0.70 and len(ends) < 30:
            n = r.choice(drums)[1] if c == 9 and drums else r.randrange(24, 100)
            d = r.choice((1, 2, 5, 20, 60, 127, 300)); ends.append(now + d + 2)
            ev += bytes((0x90 | c, n, r.randrange(1, 128))) + (bytes((0x80 | d >> 7, d & 0x7F)) if d > 127 else bytes((d,)))
        elif k < 0.70: pass
        elif k < 0.76: ev += bytes((0xE0 | c, r.randrange(128), r.randrange(128)))
        elif k < 0.80 and c != 9: ev += bytes((0xC0 | c, r.choice(picked)[1]))
        else: ev += bytes((0xB0 | c, r.choice((1, 7, 10, 11, 64, 64, 112, 123)), r.choice((0, 63, 64, 100, 127))))
        if r.random() < 0.6: w = r.choice((1, 1, 2, 4, 9)); now += w; ev.append(w)
    ev += b'\xFF\x2F\x00'
    timb = [(n, b) for b, n in picked + drums]
    seq = b'XMID' + chunk(b'TIMB', struct.pack('<H', len(timb)) + bytes(x for p in timb for x in p)) + chunk(b'EVNT', bytes(ev))
    return chunk(b'FORM', b'XDIR' + chunk(b'INFO', struct.pack('<H', 1))) + chunk(b'CAT ', b'XMID' + chunk(b'FORM', seq))


def gtl_patches(g):
    out, k = [], 0
    while k + 6 <= len(g) and g[k + 1] != 0xFF:
        out.append((g[k + 1], g[k])); k += 6
    return out


def fmt(w):
    return f'tick {w[0]} ' + (f'MIDI {w[2]:02X}' if w[1] == -1 else f'chip {w[1] >> 16} reg {w[1] & 0xFFFF:03X} = {w[2]:02X}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--data', default=os.environ.get('U8_GAMEDATA', 'gamedata'))
    ap.add_argument('--dll')
    ap.add_argument('--ticks', type=int, default=3600)
    ap.add_argument('--branch', type=int, default=500)
    ap.add_argument('--records')
    ap.add_argument('--stress', type=int, default=8)
    ap.add_argument('--cxx', default='clang++')
    a = ap.parse_args()
    data = Path(a.data)
    find = lambda *parts: next((p for p in data.rglob('*') if p.relative_to(data).as_posix().upper() == '/'.join(parts)), None)
    dll = Path(a.dll) if a.dll else find('AILXMI.DLL')
    flx = find('SOUND', 'MUSIC.FLX')
    if not dll or not flx: sys.exit(f'xmicheck.py: no AILXMI.DLL or SOUND/MUSIC.FLX in {data}')
    D = Dll(dll)
    with tempfile.TemporaryDirectory() as t:
        P = Port(build(a.cxx, Path(t)), dll)
        return session(a, D, P, flex(flx))


def session(a, D, P, music):
    answers, wrong = [], []

    def same(what, dll, port):
        answers.append(what)
        if (dll & 0xFFFF) != (port & 0xFFFF):
            if len(wrong) < 20: print(f'tick {D.tick}: {what}: the DLL answered {dll & 0xFFFF:X}, the port {port & 0xFFFF:X}')
            wrong.append(what)
            return False
        return True
    bad = 0

    ax, dx = D.call('XMI_DESCRIBE_DRIVER')
    if dx != DATA: sys.exit(f'describe_driver gave {dx:04X}:{ax:04X}, not the data segment')
    table = bytes(D.mu.mem_read(DATA * 16 + ax, 0x18))
    # AMUSIC.H's drvr_desc on the host: 8 bytes, the device names' pointer, 12 bytes
    desc = P.describe_driver()
    if not desc: sys.exit('the port found no driver in the file')
    pw_ = ctypes.sizeof(ctypes.c_void_p)
    pd = ctypes.string_at(desc, 2 * pw_ + 12)
    names = bytes(D.mu.mem_read(DATA * 16 + u16(table, 8), 64)).split(b'\0')[0].decode('latin-1')
    port_names = ctypes.string_at(ctypes.c_void_p.from_address(desc + pw_).value).decode('latin-1')
    if table[:8] + table[12:24] != pd[:8] + pd[2 * pw_:2 * pw_ + 12] or names != port_names:
        print(f'the description table: the DLL\'s {table.hex()} {names!r}, the port\'s {pd.hex()} {port_names!r}'); bad = 1
    io, irq, dma, drq = struct.unpack_from('<hhhh', table, 12)
    mpu = table[4:6] == b'MT'
    D.ports(io & 0xFFFF, mpu)
    print(f'{names}: I/O {io & 0xFFFF:X}h, {"MPU-401" if mpu else "FM chip"}')
    D.call('XMI_INIT_DRIVER', io, irq, dma, drq); P.init_driver(io, irq, dma, drq)
    same('state_table_size', D.call('XMI_STATE_TABLE_SIZE')[0], P.state_table_size())
    cache = D.call('XMI_DEFAULT_TIMBRE_CACHE_SIZE')[0]
    same('default_timbre_cache_size', cache, P.default_timbre_cache_size())
    if cache:
        D.call('XMI_DEFINE_TIMBRE_CACHE', 0, CACHE, cache)
        P.define_timbre_cache(P.buffer(b'', cache), cache)
    records = [int(r) for r in a.records.split(',')] if a.records else \
        [r for r in sorted(music) if (r < 128) == mpu and r < 256 and music[r][:4] == b'FORM']
    gtl = music.get(GTL, b'')
    for n in range(a.stress):
        r = f'stress {n}'; records.append(r)
        music[r] = stress(n, gtl_patches(gtl) or [(0, i) for i in range(128)])
    tick, dn, pn = 0, 0, 0
    for r in records:
        form = music[r]
        if len(form) > 0x20000: sys.exit(f'record {r} is larger than the tool\'s buffer')
        D.mu.mem_write(XMI * 16, form)
        pf, ps = P.buffer(form), P.buffer(b'', 0x1000)
        hd = D.call('XMI_REGISTER_SEQUENCE', 0, XMI, 0, 0, STATE, 0, 0)[0]
        hp = P.register_sequence(pf, 0, ps, None)
        same(f'record {r}: register_sequence', hd, hp)
        while not mpu:                              # MUSICFLS.CPP's load_timbres
            req = D.call('XMI_TIMBRE_REQUEST', hd)[0]
            if not same(f'record {r}: timbre_request', req, P.timbre_request(hp)) or req == 0xFFFF: break
            timb = gtl_timbre(gtl, req >> 8, req & 0xFF)
            if timb:
                D.mu.mem_write(TIMB * 16, timb)
                D.call('XMI_INSTALL_TIMBRE', req >> 8, req & 0xFF, 0, TIMB); P.install_timbre(req >> 8, req & 0xFF, P.buffer(timb))
        D.call('XMI_START_SEQUENCE', hd); P.start_sequence(hp)
        same(f'record {r}: measure_count before the first bar', D.call('XMI_MEASURE_COUNT', hd)[0], P.measure_count(hp))
        for t in range(a.ticks):
            tick += 1; D.tick = tick; P.tick.value = tick
            D.call('XMI_SERVE_DRIVER'); P.SERVE_DRIVER()
            if t % 7 == 0:
                same(f'record {r}: sequence_status', D.call('XMI_SEQUENCE_STATUS', hd)[0], P.sequence_status(hp))
                same(f'record {r}: measure_count', D.call('XMI_MEASURE_COUNT', hd)[0], P.measure_count(hp))
            if a.branch and t and t % a.branch == 0:
                mk = (0, 0x7E, 1)[(t // a.branch) % 3]
                same(f'record {r}: branch_index {mk}', D.call('XMI_BRANCH_INDEX', hd, mk)[0], P.branch_index(hp, mk))
        D.call('XMI_STOP_SEQUENCE', hd); P.stop_sequence(hp)
        D.call('XMI_RELEASE_SEQUENCE_HANDLE', hd); P.release_sequence_handle(hp)
        dw, pw = D.writes[dn:], P.writes(pn)
        dn, pn = len(D.writes), P.nw.value
        k = next((i for i in range(min(len(dw), len(pw))) if dw[i] != pw[i]), None)
        if k is None and len(dw) != len(pw): k = min(len(dw), len(pw))
        print(f'record {r}: {len(dw)} writes by the DLL, {len(pw)} by the port' + ('' if k is None else f', different from {k} on'))
        if k is not None:
            for j in range(max(0, k - 4), min(k + 6, max(len(dw), len(pw)))):
                print(f'   {j}: DLL {fmt(dw[j]) if j < len(dw) else "-":28}  port {fmt(pw[j]) if j < len(pw) else "-"}')
            bad = 1
            break
    bad = bad or bool(wrong)
    print(f'{len(records)} tunes, {len(answers)} answers ({len(wrong)} different), {len(D.writes)} writes: '
          + ('DIFFERENT' if bad else 'identical'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())

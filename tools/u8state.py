#!/usr/bin/env python3
r"""STATE.OUT, the sectioned state dump (ultima8-portable/docs/EQUIVALENCE.md, section 4).

Library: parse() / read() give a Dump of Checkpoints, each with its sections in file order;
decode() turns a fixed-layout section into named fields; section_diff() says how two copies of
one section differ (field by field where the layout is known, else the first differing byte);
scr_image() turns a `SCR ` section into a pillow image.

    uv run python tools/u8state.py dump STATE.OUT [--fields]
    uv run python tools/u8state.py png STATE.OUT INDEX OUT.png

The parser is strict: a bad magic, a truncated section, a section out of order, an unknown tag,
a checkpoint index out of sequence or a screen that does not match the checkpoint's kind is an
error that names its byte offset.
"""
from __future__ import annotations

import argparse
import struct
import sys
from dataclasses import dataclass, field
from pathlib import Path

MAGIC = b'U8ST'
VERSION = 1
CHK = b'CHK '
END = b'END '

# Section tags, in the order the contract fixes.
TAGS = ('SEED', 'TIME', 'ITEM', 'NPC ', 'FLAG', 'PROC', 'UCOD', 'CAM ', 'MAP ', 'SCR ', 'CALL')
KINDS = {0: 'light', 1: 'full', 2: 'save', 3: 'final'}
SCREEN_KINDS = (1, 2, 3)            # the kinds whose checkpoints carry SCR (section 5)

SCR_W, SCR_H = 320, 200
SCR_PIXELS = SCR_W * SCR_H
SCR_LEN = SCR_PIXELS + 768

MAX_ITEMS = 9216
ITEM_ARRAYS = (('xArray', 'H'), ('yArray', 'H'), ('zArray', 'B'), ('typeArray', 'H'),
               ('frameArray', 'B'), ('statusArray', 'H'), ('qArray', 'H'), ('npcNumArray', 'B'),
               ('mapNumArray', 'B'), ('nextArray', 'H'))
ITEM_LEN = 1 + MAX_ITEMS * sum(struct.calcsize(w) for _, w in ITEM_ARRAYS)
NPC_RECORDS, NPC_RECORD = 256, 49
NPC_LEN = 1 + NPC_RECORDS * NPC_RECORD
FLAG_LEN = 0x400


def name_of(tag: str) -> str:
    """A tag as golden.json and messages spell it: without its padding space."""
    return tag.strip()


class DumpError(ValueError):
    def __init__(self, offset: int, message: str):
        super().__init__(f'byte {offset} (0x{offset:x}): {message}')
        self.offset = offset
        self.reason = message


@dataclass
class Section:
    tag: str
    offset: int          # of the tag in the file
    data: bytes


@dataclass
class Checkpoint:
    index: int
    game_ms: int
    kind: int
    offset: int          # of "CHK " in the file
    sections: list[Section] = field(default_factory=list)

    @property
    def kind_name(self) -> str:
        return KINDS.get(self.kind, str(self.kind))

    def section(self, tag: str) -> Section | None:
        tag = tag.ljust(4)
        return next((s for s in self.sections if s.tag == tag), None)

    def where(self) -> str:
        return f'checkpoint {self.index} ({self.kind_name}, game {self.game_ms} ms)'


@dataclass
class Dump:
    version: int
    checkpoints: list[Checkpoint]


def parse(data: bytes) -> Dump:
    """The whole file, strictly. Every section of the table must be present in each checkpoint,
    in table order (a section that does not apply has length 0); SCR is 64768 bytes in the
    checkpoints that carry a screen (kinds 1, 2, 3) and 0 bytes in light ones."""
    at = 0

    def take(n: int, what: str) -> bytes:
        nonlocal at
        if at + n > len(data):
            raise DumpError(at, f'truncated: {what} needs {n} bytes, {len(data) - at} left')
        b = data[at:at + n]
        at += n
        return b

    if take(4, 'magic') != MAGIC:
        raise DumpError(0, f'bad magic {data[:4]!r}, expected {MAGIC!r}')
    version, reserved = struct.unpack('<HH', take(4, 'header'))
    if version != VERSION:
        raise DumpError(4, f'version {version}, this reader knows {VERSION}')
    if reserved != 0:
        raise DumpError(6, f'reserved field is {reserved}, expected 0')
    cps: list[Checkpoint] = []
    while at < len(data):
        start = at
        tag = take(4, 'checkpoint tag')
        if tag != CHK:
            raise DumpError(start, f'expected {CHK!r}, found {tag!r}')
        index, game_ms, kind = struct.unpack('<IIB', take(9, 'checkpoint header'))
        if index != len(cps):
            raise DumpError(start + 4, f'checkpoint index {index}, expected {len(cps)}')
        if kind not in KINDS:
            raise DumpError(start + 12, f'unknown checkpoint kind {kind}')
        cp = Checkpoint(index, game_ms, kind, start)
        want = 0
        while True:
            sat = at
            tag = take(4, 'section tag')
            if tag == END:
                (zero,) = struct.unpack('<I', take(4, 'END field'))
                if zero != 0:
                    raise DumpError(sat + 4, f'END field is {zero}, expected 0')
                break
            try:
                name = tag.decode('ascii')
            except UnicodeDecodeError:
                name = None
            if name not in TAGS:
                raise DumpError(sat, f'unknown section tag {tag!r} in {cp.where()}')
            pos = TAGS.index(name)
            if pos < want:
                raise DumpError(sat, f'section {name!r} out of order in {cp.where()} '
                                     f'(after {TAGS[want - 1]!r})')
            if pos > want:
                raise DumpError(sat, f'section {TAGS[want]!r} missing in {cp.where()} '
                                     f'(found {name!r})')
            (length,) = struct.unpack('<I', take(4, f'{name!r} length'))
            body = take(length, f'section {name!r} of {cp.where()}')
            if name == 'SCR ':
                need = SCR_LEN if kind in SCREEN_KINDS else 0
                if length != need:
                    raise DumpError(sat, f'SCR is {length} bytes in a {cp.kind_name} checkpoint, '
                                         f'expected {need}')
            cp.sections.append(Section(name, sat, body))
            want += 1
        if want != len(TAGS):
            raise DumpError(sat, f'section {TAGS[want]!r} missing in {cp.where()} (found END)')
        cps.append(cp)
    return Dump(version, cps)


def read(path) -> Dump:
    return parse(Path(path).read_bytes())


# ------------------------------------------------------------------ decoding

class LayoutError(ValueError):
    pass


def _fields(data: bytes, spec) -> list[tuple[str, int]]:
    fmt = '<' + ''.join(w for _, w in spec)
    if len(data) != struct.calcsize(fmt):
        raise LayoutError(f'{len(data)} bytes, expected {struct.calcsize(fmt)}')
    return list(zip((n for n, _ in spec), struct.unpack(fmt, data)))


SEED_SPEC = (('random_seed', 'I'), ('rand_state', 'I'))
TIME_TIMERS = (('systemTimer.ticks', 'I'), ('Kernel.theCurrentTick', 'I'))
TIME_GAMETIME = (('GameTime.loops', 'I'), ('GameTime.pause', 'h'), ('GameTime.hourChanged', 'B'))
TIME_ANIM = (('Animation.f_38', 'I'), ('Animation.f_3c', 'i'), ('Animation.f_40', 'i'),
             ('Animation.f_44', 'i'), ('Animation.f_48', 'i'), ('Animation.f_4c', 'B'),
             ('Animation.f_4d', 'B'))
CAM_SPEC = (('_x', 'H'), ('_y', 'H'), ('_z', 'B'), ('_h', 'h'), ('_v', 'h'), ('_roof', 'h'),
            ('centeredOn', 'H'), ('quakeMagnitude', 'b'), ('quakeX', 'b'), ('quakeY', 'b'),
            ('quakeDX', 'b'), ('quakeDY', 'b'), ('catchingAvatar', 'B'))
MAP_SPEC = (('map', 'H'), ('avatar.x', 'H'), ('avatar.y', 'H'), ('avatar.z', 'B'),
            ('avatar.mapNum', 'B'))
CALL_SPEC = (('pumps', 'I'), ('events', 'I'), ('values.tag1', 'I'), ('values.tag2', 'I'),
             ('values.tag3', 'I'), ('values.tag4', 'I'), ('values.tag5', 'I'),
             ('checkpoints', 'I'))
PROC_HEAD = (('maxProcesses', 'H'), ('totalProcesses', 'H'), ('currentPriority', 'B'))
PROC_ROW = (('pid', 'H'), ('ref', 'H'), ('processType', 'H'), ('priority', 'B'),
            ('result', 'i'), ('flags', 'H'), ('f_10', 'H'), ('messageGroups', 'H'))
UCOD_ROW = (('pid', 'H'), ('unit', 'H'), ('ip', 'H'), ('thisOffset', 'H'), ('thisSize', 'B'),
            ('finished', 'B'), ('running', 'B'), ('suspended', 'B'))


def _time(data: bytes):
    sizes = [struct.calcsize('<' + ''.join(w for _, w in s)) for s in (TIME_TIMERS, TIME_GAMETIME, TIME_ANIM)]
    t, g, a = sizes
    layouts = {t: TIME_TIMERS, t + g: TIME_TIMERS + TIME_GAMETIME, t + a: TIME_TIMERS + TIME_ANIM,
               t + g + a: TIME_TIMERS + TIME_GAMETIME + TIME_ANIM}
    if len(data) not in layouts:
        raise LayoutError(f'{len(data)} bytes, expected one of {sorted(layouts)}')
    return _fields(data, layouts[len(data)])


def _rows(data: bytes, at: int, spec, prefix: str, out: list):
    size = struct.calcsize('<' + ''.join(w for _, w in spec))
    if at + size > len(data):
        raise LayoutError(f'row {prefix} truncated at byte {at}')
    out += [(f'{prefix}.{n}', v) for n, v in _fields(data[at:at + size], spec)]
    return at + size


def _words(data: bytes, at: int, prefix: str, out: list):
    if at + 2 > len(data):
        raise LayoutError(f'{prefix} count truncated at byte {at}')
    (n,) = struct.unpack_from('<H', data, at)
    at += 2
    if at + 2 * n > len(data):
        raise LayoutError(f'{prefix} truncated at byte {at}')
    out.append((f'{prefix}.count', n))
    out += [(f'{prefix}[{k}]', w) for k, w in enumerate(struct.unpack_from(f'<{n}H', data, at))]
    return at + 2 * n


def _proc(data: bytes):
    if not data:
        return []
    out = _fields(data[:5], PROC_HEAD) if len(data) >= 5 else None
    if out is None:
        raise LayoutError(f'{len(data)} bytes, header needs 5')
    at = 5
    while at < len(data):
        if at + 2 > len(data):
            raise LayoutError(f'slot number truncated at byte {at}')
        (slot,) = struct.unpack_from('<H', data, at)
        at += 2
        p = f'slot{slot}'
        at = _rows(data, at, PROC_ROW, p, out)
        at = _words(data, at, f'{p}.dependList', out)
        at = _words(data, at, f'{p}.notifyList', out)
    return out


def _ucod(data: bytes):
    out: list = []
    size = struct.calcsize('<' + ''.join(w for _, w in UCOD_ROW))
    if len(data) % size:
        raise LayoutError(f'{len(data)} bytes, not a whole number of {size}-byte rows')
    for at in range(0, len(data), size):
        (pid,) = struct.unpack_from('<H', data, at)
        out += [(f'pid{pid}.{n}', v) for n, v in _fields(data[at:at + size], UCOD_ROW)[1:]]
    return out


def decode(tag: str, data: bytes) -> list[tuple[str, int]] | None:
    """Named fields of a fixed-layout section, in file order; None when the section is not
    decoded field by field (ITEM, NPC, FLAG, SCR). Length 0 (the subsystem not set up) is an
    empty list. A length the layout cannot have raises LayoutError."""
    tag = tag.ljust(4)
    if tag in ('ITEM', 'NPC ', 'FLAG', 'SCR '):
        return None
    if not data and tag in ('SEED', 'CAM ', 'MAP ', 'CALL', 'TIME'):
        return []
    return {'SEED': lambda d: _fields(d, SEED_SPEC), 'TIME': _time,
            'CAM ': lambda d: _fields(d, CAM_SPEC), 'MAP ': lambda d: _fields(d, MAP_SPEC),
            'CALL': lambda d: _fields(d, CALL_SPEC), 'PROC': _proc, 'UCOD': _ucod}[tag](data)


def check_lengths(tag: str, data: bytes) -> str | None:
    """None if the section's length is one the layout allows, else a description."""
    tag = tag.ljust(4)
    n = len(data)
    fixed = {'ITEM': (0, 1, ITEM_LEN), 'NPC ': (0, 1, NPC_LEN), 'FLAG': (0, FLAG_LEN),
             'SCR ': (0, SCR_LEN)}
    if tag in fixed:
        if n not in fixed[tag]:
            return f'{n} bytes, expected one of {fixed[tag]}'
        if tag in ('ITEM', 'NPC ') and n == 1 and data[0] != 0:
            return 'present byte is not 0 but the arrays are missing'
        if tag in ('ITEM', 'NPC ') and n > 1 and data[0] != 1:
            return f'present byte is {data[0]} with the arrays there'
        return None
    try:
        decode(tag, data)
    except LayoutError as e:
        return str(e)
    return None


def _item_diff(a: bytes, b: bytes, limit: int):
    out = []
    at = 1
    for name, w in ITEM_ARRAYS:
        size = struct.calcsize(w)
        n = MAX_ITEMS * size
        xa = struct.unpack_from(f'<{MAX_ITEMS}{w}', a, at)
        xb = struct.unpack_from(f'<{MAX_ITEMS}{w}', b, at)
        diffs = [i for i in range(MAX_ITEMS) if xa[i] != xb[i]]
        for i in diffs[:limit]:
            out.append(f'{name}[{i}]: {xa[i]} != {xb[i]}')
        if len(diffs) > limit:
            out.append(f'{name}: {len(diffs) - limit} more elements differ')
        at += n
    return out


def first_diff(a: bytes, b: bytes) -> int | None:
    n = min(len(a), len(b))
    for i in range(n):
        if a[i] != b[i]:
            return i
    return None if len(a) == len(b) else n


def section_diff(tag: str, a: bytes, b: bytes, limit: int = 20, names=('a', 'b')) -> list[str]:
    """Lines saying how two copies of a section differ ([] if equal): the decoded fields that
    differ for fixed-layout sections, array elements for ITEM, the record and byte for NPC,
    otherwise the first differing byte offset."""
    if a == b:
        return []
    tag = tag.ljust(4)
    na, nb = names
    lines = []
    if len(a) != len(b):
        lines.append(f'length {len(a)} ({na}) != {len(b)} ({nb})')
    try:
        fa, fb = decode(tag, a), decode(tag, b)
    except LayoutError as e:
        fa = fb = None
        lines.append(f'not decoded: {e}')
    if fa is not None and fb is not None:
        da, db = dict(fa), dict(fb)
        order = [k for k, _ in fa] + [k for k, _ in fb if k not in da]
        shown = 0
        for k in order:
            va, vb = da.get(k, '(absent)'), db.get(k, '(absent)')
            if va != vb:
                if shown < limit:
                    lines.append(f'{k}: {va} ({na}) != {vb} ({nb})')
                shown += 1
        if shown > limit:
            lines.append(f'{shown - limit} more fields differ')
        return lines
    if tag == 'ITEM' and len(a) == len(b) == ITEM_LEN:
        return lines + _item_diff(a, b, limit)
    off = first_diff(a, b)
    if off is not None:
        where = f'first differing byte at offset {off}'
        if tag == 'NPC ' and off >= 1:
            where += f' (npc {(off - 1) // NPC_RECORD}, byte {(off - 1) % NPC_RECORD} of its record)'
        elif tag == 'SCR ':
            where += (f' (pixel x={off % SCR_W} y={off // SCR_W})' if off < SCR_PIXELS
                      else f' (palette entry {(off - SCR_PIXELS) // 3})')
        count = sum(x != y for x, y in zip(a, b)) + abs(len(a) - len(b))
        lines.append(f'{where}; {count} bytes differ')
    return lines


# ------------------------------------------------------------------ screens

def vga8(v: int) -> int:
    """A 6-bit DAC value as 8 bits, as VGA scales it."""
    v &= 0x3F
    return (v << 2) | (v >> 4)


def scr_image(data: bytes):
    """The SCR section as a pillow 'P' image with its palette scaled to 8 bits."""
    from PIL import Image
    if len(data) != SCR_LEN:
        raise LayoutError(f'SCR is {len(data)} bytes, expected {SCR_LEN}')
    img = Image.frombytes('P', (SCR_W, SCR_H), data[:SCR_PIXELS])
    img.putpalette(bytes(vga8(v) for v in data[SCR_PIXELS:]))
    return img


def scr_png(data: bytes, path) -> None:
    scr_image(data).save(path, format='PNG', optimize=False)


def scr_diff_image(a: bytes, b: bytes):
    """An RGB image: pixels whose colour (after the palette) is the same in both are the first
    screen dimmed to grey; pixels that differ are bright red."""
    from PIL import Image
    ra, rb = scr_image(a).convert('RGB'), scr_image(b).convert('RGB')
    pa, pb = ra.tobytes(), rb.tobytes()
    out = bytearray(len(pa))
    for i in range(0, len(pa), 3):
        if pa[i:i + 3] == pb[i:i + 3]:
            g = (pa[i] * 30 + pa[i + 1] * 59 + pa[i + 2] * 11) // 400
            out[i:i + 3] = bytes((g, g, g))
        else:
            out[i:i + 3] = b'\xff\x00\x00'
    return Image.frombytes('RGB', (SCR_W, SCR_H), bytes(out))


# ------------------------------------------------------------------ CLI

def cmd_dump(args) -> int:
    d = read(args.file)
    print(f'{args.file}: version {d.version}, {len(d.checkpoints)} checkpoints')
    for cp in d.checkpoints:
        sizes = ' '.join(f'{name_of(s.tag)}={len(s.data)}' for s in cp.sections)
        print(f'  #{cp.index:<4} {cp.game_ms:>9} ms  {cp.kind_name:<5}  {sizes}')
        for s in cp.sections:
            bad = check_lengths(s.tag, s.data)
            if bad:
                print(f'        {name_of(s.tag)}: {bad}')
            elif args.fields:
                f = decode(s.tag, s.data)
                if f:
                    print(f'        {name_of(s.tag)}: ' + ', '.join(f'{k}={v}' for k, v in f))
    return 0


def cmd_png(args) -> int:
    d = read(args.file)
    cp = d.checkpoints[args.index]
    s = cp.section('SCR ')
    if not s.data:
        raise SystemExit(f'{cp.where()} has no screen')
    scr_png(s.data, args.out)
    print(f'wrote {args.out}')
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest='cmd', required=True)
    p = sub.add_parser('dump', help='list checkpoints and section lengths')
    p.add_argument('file')
    p.add_argument('--fields', action='store_true', help='also print the decoded fields')
    p.set_defaults(fn=cmd_dump)
    p = sub.add_parser('png', help="write a checkpoint's screen as PNG")
    p.add_argument('file')
    p.add_argument('index', type=int)
    p.add_argument('out')
    p.set_defaults(fn=cmd_png)
    args = ap.parse_args(argv)
    try:
        return args.fn(args)
    except DumpError as e:
        print(f'{args.file}: {e}', file=sys.stderr)
        return 2


if __name__ == '__main__':
    sys.exit(main())

#!/usr/bin/env python3
r"""STATE.OUT, the sectioned state dump (ultima8-portable/docs/EQUIVALENCE.md, section 4).

Library: parse() / read() give a Dump of Checkpoints, each with its sections in file order;
decode() turns a fixed-layout section into named fields; section_diff() says how two copies of
one section differ (field by field where the layout is known, else the first differing byte);
scr_image() turns a `SCR ` section into a pillow image.

    uv run python tools/u8state.py dump STATE.OUT [--fields] [--quiet]
    uv run python tools/u8state.py png STATE.OUT INDEX OUT.png

Reading is in two steps, both on every path. frame() reads the framing and stops at the first
error: magic, version, reserved field, truncation, a section missing, out of order or unknown,
an index out of sequence, an unknown kind, a non-zero END field. validate() then checks every
rule on the contents and returns all the problems, each with its byte offset and rule name:

  lengths      SEED 8; TIME 8/15/30/37; ITEM 1 (present 0) or 147457 (present 1); NPC 1
               (present 0) or 12545 (present 1); FLAG 0/1024; CAM 0/19; MAP 0/8, and 8 exactly
               when ITEM is present; CALL 32
  SCR          64768 in kinds 1 and 2, 0 in kind 0; in kind 3 64768 while the game runs (PROC
               has its header) and 0 after the game's own exit (PROC empty after a checkpoint
               that had the kernel); a final with PROC empty and no kernel ever seen may be
               either, since the file cannot tell the two apart
  PROC         0, or header + rows that consume the section exactly; slots strictly increasing
               and below maxProcesses; each list's words present
  UCOD         a multiple of 12 bytes; each pid a PROC row of the same checkpoint, not one with
               PROC_PHANTOM (0x0008); rows in PROC slot order
  across       game_ms never decreasing; CALL counters never decreasing; CALL's checkpoint
               counter equal to the periodic checkpoints before; full periodic checkpoints at
               periodic numbers 0, 10, 20, ... exactly; exactly one final checkpoint, the last
               record. A file without one is incomplete: an error by default (parse(),
               goldens, verify), a warning for `dump` and `compare`.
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
SCREEN_KINDS = (1, 2, 3)            # the kinds whose checkpoints may carry SCR (kind 3: see validate)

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


@dataclass
class Problem:
    """One broken rule: where (byte offset in the file), which rule, what."""
    offset: int
    rule: str
    message: str
    warning: bool = False

    def __str__(self):
        return (f'byte {self.offset} (0x{self.offset:x}): [{self.rule}] {self.message}'
                + (' (warning)' if self.warning else ''))


class DumpError(ValueError):
    """The first error in a dump; `problems` holds every problem found (framing errors stop
    the reading, so then it is that one alone)."""
    def __init__(self, offset: int, message: str, rule: str = 'framing', problems=None):
        super().__init__(f'byte {offset} (0x{offset:x}): [{rule}] {message}')
        self.offset = offset
        self.rule = rule
        self.reason = message
        self.problems = problems if problems is not None else [Problem(offset, rule, message)]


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
    problems: list[Problem] = field(default_factory=list)   # warnings left after parse()

    @property
    def complete(self) -> bool:
        return bool(self.checkpoints) and self.checkpoints[-1].kind == 3


def frame(data: bytes) -> Dump:
    """The file's framing alone: header, checkpoints, every section of the table once and in
    order, END. Raises DumpError at the first framing error. Section contents are not looked at
    (validate() does that)."""
    at = 0

    def take(n: int, what: str) -> bytes:
        nonlocal at
        if at + n > len(data):
            raise DumpError(at, f'{what} needs {n} bytes, {len(data) - at} left', 'truncated')
        b = data[at:at + n]
        at += n
        return b

    if take(4, 'magic') != MAGIC:
        raise DumpError(0, f'bad magic {data[:4]!r}, expected {MAGIC!r}', 'magic')
    version, reserved = struct.unpack('<HH', take(4, 'header'))
    if version != VERSION:
        raise DumpError(4, f'version {version}, this reader knows {VERSION}', 'version')
    if reserved != 0:
        raise DumpError(6, f'reserved field is {reserved}, expected 0', 'reserved')
    cps: list[Checkpoint] = []
    while at < len(data):
        start = at
        tag = take(4, 'checkpoint tag')
        if tag != CHK:
            raise DumpError(start, f'expected {CHK!r}, found {tag!r}', 'framing')
        index, game_ms, kind = struct.unpack('<IIB', take(9, 'checkpoint header'))
        if index != len(cps):
            raise DumpError(start + 4, f'checkpoint index {index}, expected {len(cps)} '
                                       f'(indexes are consecutive from 0)', 'index')
        if kind not in KINDS:
            raise DumpError(start + 12, f'unknown checkpoint kind {kind}', 'kind')
        cp = Checkpoint(index, game_ms, kind, start)
        want = 0
        while True:
            sat = at
            tag = take(4, 'section tag')
            if tag == END:
                if want != len(TAGS):
                    raise DumpError(sat, f'section {TAGS[want]!r} missing in {cp.where()} '
                                         f'(found END)', 'section-order')
                (zero,) = struct.unpack('<I', take(4, 'END field'))
                if zero != 0:
                    raise DumpError(sat + 4, f'END field is {zero}, expected 0', 'end-field')
                break
            try:
                name = tag.decode('ascii')
            except UnicodeDecodeError:
                name = None
            if name not in TAGS:
                raise DumpError(sat, f'unknown section tag {tag!r} in {cp.where()}', 'unknown-tag')
            pos = TAGS.index(name)
            if pos < want:
                raise DumpError(sat, f'section {name!r} out of order in {cp.where()} '
                                     f'(after {TAGS[want - 1]!r})', 'section-order')
            if pos > want:
                raise DumpError(sat, f'section {TAGS[want]!r} missing in {cp.where()} '
                                     f'(found {name!r})', 'section-order')
            (length,) = struct.unpack('<I', take(4, f'{name!r} length'))
            body = take(length, f'section {name!r} of {cp.where()}')
            cp.sections.append(Section(name, sat, body))
            want += 1
        cps.append(cp)
    return Dump(version, cps)


def examine(data: bytes, complete: bool = True) -> tuple[Dump | None, list[Problem]]:
    """Every problem in a dump, without raising: (the dump or None if its framing is broken,
    the problems). complete: a missing final checkpoint is an error (else a warning)."""
    try:
        d = frame(data)
    except DumpError as e:
        return None, e.problems
    return d, validate(d, complete)


def parse(data: bytes, complete: bool = True) -> Dump:
    """The whole file, strictly: framing and every rule of validate(). Raises DumpError (with
    all problems attached) if anything is wrong; warnings (an incomplete file when complete is
    False) are left in dump.problems."""
    d, problems = examine(data, complete)
    errors = [p for p in problems if not p.warning]
    if errors:
        e = errors[0]
        raise DumpError(e.offset, e.message, e.rule, problems)
    d.problems = problems
    return d


def read(path, complete: bool = True) -> Dump:
    return parse(Path(path).read_bytes(), complete)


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
    if not data and tag in ('CAM ', 'MAP '):
        return []
    return {'SEED': lambda d: _fields(d, SEED_SPEC), 'TIME': _time,
            'CAM ': lambda d: _fields(d, CAM_SPEC), 'MAP ': lambda d: _fields(d, MAP_SPEC),
            'CALL': lambda d: _fields(d, CALL_SPEC), 'PROC': _proc, 'UCOD': _ucod}[tag](data)


# ------------------------------------------------------------------ validation

PROC_PHANTOM = 0x0008
UCOD_ROW_LEN = 12
CAM_LEN, MAP_LEN, SEED_LEN, CALL_LEN = 19, 8, 8, 32
TIME_LENS = (8, 15, 30, 37)
PERIODIC_KINDS = (0, 1)

# Lengths each section may have (SCR, PROC and UCOD have their own rules).
LENGTHS = {'SEED': (SEED_LEN,), 'TIME': TIME_LENS, 'ITEM': (1, ITEM_LEN), 'NPC ': (1, NPC_LEN),
           'FLAG': (0, FLAG_LEN), 'CAM ': (0, CAM_LEN), 'MAP ': (0, MAP_LEN), 'CALL': (CALL_LEN,)}


def proc_rows(data: bytes, base: int, problems: list | None = None):
    """PROC's rows as (slot, pid, flags, offset of the row in the file); checks the structure:
    the header, rows that consume the section exactly, slots strictly increasing and below
    maxProcesses, each list's words present. base: the file offset of the section's data."""
    def bad(off, msg):
        if problems is not None:
            problems.append(Problem(base + off, 'PROC-structure', msg))
        return rows

    rows: list = []
    if not data:
        return rows
    if len(data) < 5:
        return bad(0, f'{len(data)} bytes, the header needs 5')
    maxp, _total, _prio = struct.unpack_from('<HHB', data, 0)
    at, last = 5, -1
    while at < len(data):
        row_at = at
        if at + 23 > len(data):
            return bad(at, f'row truncated: {len(data) - at} bytes left, a row needs at least 23')
        slot, pid = struct.unpack_from('<HH', data, at)
        (flags,) = struct.unpack_from('<H', data, at + 13)
        if slot <= last:
            bad(at, f'slot {slot} after slot {last}: slots must be strictly increasing')
        if slot >= maxp:
            bad(at, f'slot {slot} is not below maxProcesses {maxp}')
        last = slot
        at += 2 + 17
        for lst in ('dependList', 'notifyList'):
            if at + 2 > len(data):
                return bad(at, f'slot {slot}: {lst} count truncated')
            (n,) = struct.unpack_from('<H', data, at)
            if at + 2 + 2 * n > len(data):
                return bad(at, f'slot {slot}: {lst} count {n} runs past the section end '
                               f'({(len(data) - at - 2) // 2} words left)')
            at += 2 + 2 * n
        rows.append((slot, pid, flags, base + row_at))
    return rows


def validate(dump: Dump, complete: bool = True) -> list[Problem]:
    """Every rule of EQUIVALENCE.md section 4 (with its clarifications and revisions 1.1-1.5)
    and section 5 that one file can show, as a list of problems (empty: the file is good).
    complete: a file without a final checkpoint is an error; else it is a warning."""
    out: list[Problem] = []

    def err(off, rule, msg):
        out.append(Problem(off, rule, msg))

    kernel_seen = False          # some earlier checkpoint had the kernel (PROC header)
    periodic = 0                 # periodic checkpoints before this one
    prev_ms = None
    prev_call = None
    finals = []
    for cp in dump.checkpoints:
        sec = {s.tag: s for s in cp.sections}
        w = cp.where()
        # Lengths.
        for tag, allowed in LENGTHS.items():
            s = sec[tag]
            if len(s.data) not in allowed:
                err(s.offset, f'{name_of(tag)}-length',
                    f'{name_of(tag)} is {len(s.data)} bytes in {w}, expected one of {allowed}')
        for tag in ('ITEM', 'NPC '):
            s = sec[tag]
            if len(s.data) in LENGTHS[tag]:
                want = 0 if len(s.data) == 1 else 1
                if s.data[0] != want:
                    err(s.offset + 8, f'{name_of(tag)}-present',
                        f'{name_of(tag)} present byte is {s.data[0]} with length {len(s.data)} '
                        f'in {w}, expected {want}')
        item = sec['ITEM'].data
        item_present = len(item) == ITEM_LEN
        m = sec['MAP ']
        if len(m.data) in (0, MAP_LEN) and (len(m.data) == MAP_LEN) != item_present:
            err(m.offset, 'MAP-item', f'MAP is {len(m.data)} bytes in {w} while ITEM is '
                                      f'{"present" if item_present else "absent"}: MAP is 8 bytes '
                                      f'exactly when ITEM is present')
        # PROC and UCOD.
        p = sec['PROC']
        rows = proc_rows(p.data, p.offset + 8, out)
        by_pid = {}
        for slot, pid, flags, off in rows:
            by_pid.setdefault(pid, (slot, flags, off))
        u = sec['UCOD']
        if len(u.data) % UCOD_ROW_LEN:
            err(u.offset, 'UCOD-length', f'UCOD is {len(u.data)} bytes in {w}, not a multiple of '
                                         f'{UCOD_ROW_LEN}')
        else:
            last_slot = -1
            for at in range(0, len(u.data), UCOD_ROW_LEN):
                (pid,) = struct.unpack_from('<H', u.data, at)
                off = u.offset + 8 + at
                if pid not in by_pid:
                    err(off, 'UCOD-pid', f'UCOD row for pid {pid} in {w} has no PROC row')
                    continue
                slot, flags, _ = by_pid[pid]
                if flags & PROC_PHANTOM:
                    err(off, 'UCOD-phantom', f'UCOD row for pid {pid} (slot {slot}) in {w}: its '
                                             f'PROC row has PROC_PHANTOM set; phantom processes '
                                             f'have no UCOD row')
                if slot <= last_slot:
                    err(off, 'UCOD-order', f'UCOD row for pid {pid} (slot {slot}) in {w} after '
                                           f'slot {last_slot}: rows are in PROC slot order')
                last_slot = max(last_slot, slot)
        # SCR by kind.
        s = sec['SCR ']
        n = len(s.data)
        if cp.kind in (1, 2) and n != SCR_LEN:
            err(s.offset, 'SCR-length', f'SCR is {n} bytes in {w}, expected {SCR_LEN}')
        elif cp.kind == 0 and n != 0:
            err(s.offset, 'SCR-length', f'SCR is {n} bytes in {w}, expected 0')
        elif cp.kind == 3:
            if n not in (0, SCR_LEN):
                err(s.offset, 'SCR-length', f'SCR is {n} bytes in {w}, expected 0 or {SCR_LEN}')
            elif p.data and n != SCR_LEN:
                err(s.offset, 'SCR-final', f'SCR is 0 bytes in {w} while the kernel still runs '
                                           f'(PROC has its header): a final written while the '
                                           f'game runs has the screen')
            elif not p.data and kernel_seen and n != 0:
                err(s.offset, 'SCR-final', f'SCR is {n} bytes in {w}, written after the game\'s '
                                           f'own exit (PROC is empty and an earlier checkpoint had '
                                           f'the kernel): such a final has SCR length 0')
        # Across checkpoints.
        if prev_ms is not None and cp.game_ms < prev_ms:
            err(cp.offset + 8, 'game_ms', f'game_ms {cp.game_ms} in {w} is below the previous '
                                          f'checkpoint\'s {prev_ms}')
        prev_ms = cp.game_ms
        if cp.kind in PERIODIC_KINDS:
            want = 1 if periodic % 10 == 0 else 0
            if cp.kind != want:
                err(cp.offset + 12, 'full-periodic',
                    f'{w} is periodic checkpoint number {periodic}: kind should be '
                    f'{want} ({KINDS[want]}); full periodic checkpoints are numbers 0, 10, 20, ...')
        c = sec['CALL']
        if len(c.data) == CALL_LEN:
            vals = struct.unpack('<8I', c.data)
            if prev_call is not None:
                for (name, _), a, b in zip(CALL_SPEC, prev_call, vals):
                    if b < a:
                        err(c.offset + 8, 'CALL-decrease',
                            f'CALL {name} {b} in {w} is below the previous checkpoint\'s {a}')
            if vals[7] != periodic:
                err(c.offset + 8 + 28, 'CALL-periodic',
                    f'CALL checkpoints is {vals[7]} in {w}; {periodic} periodic checkpoints '
                    f'come before it')
            prev_call = vals
        if cp.kind in PERIODIC_KINDS:
            periodic += 1
        if cp.kind == 3:
            finals.append(cp)
        if p.data:
            kernel_seen = True
    # The final checkpoint.
    last = dump.checkpoints[-1] if dump.checkpoints else None
    for f in finals:
        if f is not last:
            err(f.offset + 12, 'final', f'{f.where()} is a final checkpoint but not the last '
                                        f'record (there is exactly one final, at the end)')
    if not finals:
        off = last.offset if last else 8
        out.append(Problem(off, 'incomplete', f'no final checkpoint: the run did not end properly '
                                              f'({len(dump.checkpoints)} checkpoints)',
                           warning=not complete))
    return out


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

def report(problems: list[Problem], per_rule: int = 5, file=None) -> None:
    """Problems grouped by rule: the count and the first few of each."""
    file = file or sys.stdout
    rules: dict[str, list[Problem]] = {}
    for p in problems:
        rules.setdefault(p.rule, []).append(p)
    for rule, ps in rules.items():
        kind = 'warning' if all(p.warning for p in ps) else 'error'
        print(f'{kind} [{rule}]: {len(ps)} time{"s" if len(ps) != 1 else ""}', file=file)
        for p in ps[:per_rule]:
            print(f'    {p}', file=file)
        if len(ps) > per_rule:
            print(f'    ... {len(ps) - per_rule} more', file=file)


def cmd_dump(args) -> int:
    d, problems = examine(Path(args.file).read_bytes(), complete=False)
    if d is not None and not args.quiet:
        print(f'{args.file}: version {d.version}, {len(d.checkpoints)} checkpoints')
        for cp in d.checkpoints:
            sizes = ' '.join(f'{name_of(s.tag)}={len(s.data)}' for s in cp.sections)
            print(f'  #{cp.index:<4} {cp.game_ms:>9} ms  {cp.kind_name:<5}  {sizes}')
            if args.fields:
                for s in cp.sections:
                    try:
                        f = decode(s.tag, s.data)
                    except LayoutError as e:
                        print(f'        {name_of(s.tag)}: not decoded: {e}')
                        continue
                    if f:
                        print(f'        {name_of(s.tag)}: ' + ', '.join(f'{k}={v}' for k, v in f))
    errors = [p for p in problems if not p.warning]
    report(problems)
    print(f'{args.file}: ' + (f'{len(errors)} errors' if errors else 'valid')
          + (f', {len(problems) - len(errors)} warnings' if len(problems) > len(errors) else ''))
    return 1 if errors else 0


def cmd_png(args) -> int:
    d = read(args.file, complete=False)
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
    p.add_argument('--quiet', '-q', action='store_true', help='only the problems')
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

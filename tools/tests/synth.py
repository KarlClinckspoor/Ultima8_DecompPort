"""Synthetic STATE.OUT files, built per EQUIVALENCE.md section 4, for the unit tests.

checkpoint(index, game_ms, kind, **overrides) gives a dict of section bytes (every tag of the
table, in order, each with a length the layout allows); dump(checkpoints) packs them into a file.
"""
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import u8state as S  # noqa: E402


def seed(a=0x1234, b=0x5678):
    return struct.pack('<II', a, b)


def time_(ticks=100, tick=200, gametime=True, anim=True):
    b = struct.pack('<II', ticks, tick)
    if gametime:
        b += struct.pack('<IhB', 7, -1, 0)
    if anim:
        b += struct.pack('<IiiiiBB', 1, -2, 3, -4, 5, 6, 7)
    return b


def item(rng, present=True):
    if not present:
        return b'\0'
    b = bytearray(b'\1')
    for _, w in S.ITEM_ARRAYS:
        n = S.MAX_ITEMS * struct.calcsize(w)
        b += rng.randbytes(64) + bytes(n - 64)
    return bytes(b)


def npc(rng):
    return b'\1' + rng.randbytes(S.NPC_RECORDS * S.NPC_RECORD)


def flag(rng):
    return rng.randbytes(S.FLAG_LEN)


def proc(rows=((3, 7, 0, 1, 2, 0), (9, 12, 0, 4, 1, 1)), maxp=64):
    """rows: (slot, pid, ref, type, ndepend, nnotify[, flags]); flags default 0x10 (not
    PROC_PHANTOM)."""
    b = struct.pack('<HHB', maxp, len(rows), 1)
    for row in rows:
        slot, pid, ref, typ, nd, nn = row[:6]
        flags = row[6] if len(row) > 6 else 0x10
        b += struct.pack('<HHHHBiHHH', slot, pid, ref, typ, 2, -5, flags, 0, 0)
        b += struct.pack('<H', nd) + struct.pack(f'<{nd}H', *range(nd))
        b += struct.pack('<H', nn) + struct.pack(f'<{nn}H', *range(nn))
    return b


def ucod(pids=(7, 12)):
    return b''.join(struct.pack('<HHHHBBBB', p, 3, 0x40, 0, 2, 0, 1, 0) for p in pids)


def cam(x=100):
    return struct.pack('<HHBhhhHbbbbbB', x, 200, 16, 0, 0, -1, 1, 0, 0, 0, 0, 0, 1)


def map_(m=1):
    return struct.pack('<HHHBB', m, 1000, 2000, 32, m)


def scr(rng, colour=0):
    pixels = (bytes(range(colour, 256)) + bytes(range(256)) * 251)[:S.SCR_PIXELS]
    pal = bytes(b & 0x3F for b in rng.randbytes(768))
    return pixels + pal


def call(pumps=10, events=2, checks=1):
    return struct.pack('<8I', pumps, events, 1, 2, 3, 4, 5, checks)


def checkpoint(index, game_ms=None, kind=None, seed_=0, periodic=None, **over):
    """One checkpoint with every section valid. kind None: periodic, full when its periodic
    number (default: index, as when no save came before) is 0, 10, 20, ..."""
    rng = random.Random(seed_ * 1000 + index)
    if periodic is None:
        periodic = index
    if kind is None:
        kind = 1 if periodic % 10 == 0 else 0
    if game_ms is None:
        game_ms = (index + 1) * 1000
    secs = {
        'SEED': seed(index, 99), 'TIME': time_(index * 18, index * 30), 'ITEM': item(rng),
        'NPC ': npc(rng), 'FLAG': flag(rng), 'PROC': proc(), 'UCOD': ucod(), 'CAM ': cam(),
        'MAP ': map_(), 'SCR ': scr(rng, index) if kind in (1, 2, 3) else b'',
        'CALL': call(pumps=index * 60, checks=periodic),
    }
    for k, v in over.items():
        secs[k.ljust(4) if len(k) < 4 else k] = v
    return {'index': index, 'game_ms': game_ms, 'kind': kind, 'sections': secs}


def pack_checkpoint(cp, order=None, end=0):
    b = b'CHK ' + struct.pack('<IIB', cp['index'], cp['game_ms'], cp['kind'])
    for tag in order or list(cp['sections']):
        data = cp['sections'][tag]
        b += tag.encode('ascii') + struct.pack('<I', len(data)) + data
    return b + b'END ' + struct.pack('<I', end)


def dump(cps, version=1, reserved=0):
    return b'U8ST' + struct.pack('<HH', version, reserved) + b''.join(pack_checkpoint(c) for c in cps)


def series(kinds: str, seed_=0):
    """Checkpoints from a string: p periodic (full at periodic numbers 0, 10, ...), s save,
    f final. game_ms follows the index; a save repeats the time before it."""
    cps, periodic, ms = [], 0, 0
    for i, k in enumerate(kinds):
        if k == 'p':
            ms = (periodic + 1) * 1000
        cps.append(checkpoint(i, game_ms=ms, kind={'p': None, 's': 2, 'f': 3}[k], seed_=seed_,
                              periodic=periodic))
        periodic += k == 'p'
    return cps


def session(n=12, seed_=0):
    """n checkpoints: periodic ones, full at 0 and 10, the last one final."""
    return series('p' * (n - 1) + 'f', seed_)


def write_recording(folder: Path, body=b'\x05\x00\x00', data='0123456789abcdef'):
    """A session folder: SESSION.U8R with a header and a body, and a stage."""
    folder.mkdir(parents=True, exist_ok=True)
    head = f'U8REC 1\nversion=test\nmusic=-\nquantum=1000\ndata={data}\narg=-n\nend\n'
    (folder / 'SESSION.U8R').write_bytes(head.encode() + body)
    (folder / 'stage' / 'SAVEGAME').mkdir(parents=True, exist_ok=True)
    (folder / 'stage' / 'GAMEDAT').mkdir(parents=True, exist_ok=True)
    (folder / 'stage' / 'SAVEGAME' / 'U8SAVE.001').write_bytes(b'save one')
    return folder

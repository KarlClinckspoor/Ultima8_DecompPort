"""The game's saved-game files (U8SAVE.nnn) for torwin_save.py and hydros_save.py: unpack(bytes) gives
{name: bytearray}, pack() the reverse."""
import struct

def unpack(d):
    i = d.index(b'\0') + 1; n, = struct.unpack_from('<H', d, i); i += 2; o = {}
    for _ in range(n):
        l, = struct.unpack_from('<I', d, i); name = d[i + 4:i + 3 + l].decode(); i += 4 + l
        s, = struct.unpack_from('<I', d, i); o[name] = bytearray(d[i + 4:i + 4 + s]); i += 4 + s
    assert i == len(d)
    return o

def pack(files):
    o = b'Ultima 8 SaveGame File.\0' + struct.pack('<H', len(files))
    for n, b in files.items():
        o += struct.pack('<I', len(n) + 1) + n.encode() + b'\0' + struct.pack('<I', len(b)) + bytes(b)
    return o

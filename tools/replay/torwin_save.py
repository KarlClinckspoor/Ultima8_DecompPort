"""torwin_save.py RUN OUTDIR: turns the quick save (U8SAVE.999) of the replay-build run RUN into a save at the
point of Torwin's quest, and writes OUTDIR/G/SAVEGAME and OUTDIR/G/GAMEDAT (for u8rp.sh's SAVES=).
The flags' bit numbers are the ones CYRRUS, TORWIN and XAVIER use in EUSECODE.FLX; flag names from
source/EUSECODE/FLAGS.unk. Changed: the flags, nine air foci in the backpack, the cheater marks cleared,
and KERNEL.DAT and GUMPS.DAT left out, so that U8.EXE and every U8RP.EXE load it."""
import struct, sys, os, shutil
FLAGS = dict(spokeAboutTorwinS=115, spokeAboutTorwinX=116,            # the two Cyrrus's question needs
    cyrrusMet=433, cyrrusName=434, cyrrusJob=435, torwinMet=440, torwinName=441, torwinJob=442,
    stellosMet=448, stellosName=449, stellosJob=450, xavierMet=422, xavierName=423, xavierJob=424,
    spokeAboutTests=427, askedAboutArgent=432, spokeOfTests=125, havAvaName=493,
    attemptedWisdomTest=121, passedWisdomTest=120, attemptedCenteredTest=123, passedCenteredTest=124,
    attemptedThirdTest=129, passedThirdTest=130, hasOwnFoci=128, madeToraxForTest=458,
    focusMissing=139, spokenAboutFoci=455)
MUST_BE_0 = dict(torwinGottaJump=118, torwinJumped=444, hearTruthActive=39, fociReturned=113, hasXavierFoci=114)
M = 9216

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

run, out = sys.argv[1:3]
raw = open(run + '/G/SAVEGAME/U8SAVE.999', 'rb').read(); f = unpack(raw); assert pack(f) == raw
bits = f['FLAG.DAT']
for b in MUST_BE_0.values(): assert not bits[b >> 3] >> (b & 7) & 1
for b in FLAGS.values(): bits[b >> 3] |= 1 << (b & 7)
f['AVATAR.DAT'][42:44] = b'\0\0'          # cheater, canCheat
c = f['ITEMCACH.DAT']
o, _ = struct.unpack_from('<II', c, 0x80); o1, n1 = struct.unpack_from('<II', c, 0x88); tail = o1 + n1 - 16
g = lambda p: struct.unpack_from('<H', c, p)[0]
def p16(p, v): struct.pack_into('<H', c, p, v)
pack_ref = 256; assert g(o + 5 * M + 2 * pack_ref) == 529 and g(o + 10 * M + 2 * pack_ref) == 0
for k, frame in enumerate([8, 9, 10, 11, 12, 14, 15, 17, 13]):
    r = g(tail + 4); assert c[o + 4 * M + r] == 254      # firstFree; 254 marks a free slot
    p16(tail + 4, g(o + 14 * M + 2 * r)); p16(tail, g(tail) - 1)
    p16(o + 2 * r, pack_ref); p16(o + 2 * M + 2 * r, (24 + 18 * (k // 5)) << 8 | 10 + 15 * (k % 5))
    c[o + 4 * M + r] = 0; p16(o + 5 * M + 2 * r, 396); c[o + 7 * M + r] = frame
    p16(o + 8 * M + 2 * r, 0x2408); p16(o + 10 * M + 2 * r, 0); c[o + 12 * M + r] = 0; c[o + 13 * M + r] = 0
    p16(o + 14 * M + 2 * r, g(o + 10 * M + 2 * pack_ref)); p16(o + 10 * M + 2 * pack_ref, r)
for n in ('KERNEL.DAT', 'GUMPS.DAT'): del f[n]      # they belong to one build; without them any build loads the save
S, D = out + '/G/SAVEGAME', out + '/G/GAMEDAT'
os.makedirs(S); os.makedirs(D)
shutil.copy(run + '/G/SAVEGAME/U8SAVE.000', S)
for n in ('001', '999'): open(S + '/U8SAVE.' + n, 'wb').write(pack(f))
h = bytearray(12 * 104); h[104:104 + 6] = b'Torwin'; h[130:130 + 5] = b'quest'
open(S + '/SGHEADER.DAT', 'wb').write(h)
for n, b in f.items(): open(D + '/' + n, 'wb').write(b)

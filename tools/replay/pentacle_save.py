"""pentacle_save.py RUN OUTDIR: turns the quick save (U8SAVE.999) of the replay-build run RUN (pentacle-base, beside the
pentacle in Vardion's house) into one where Flame Bolt can be enchanted with a double click on the pentacle, and writes
OUTDIR/G/SAVEGAME and OUTDIR/G/GAMEDAT. What the ritual asks for is in source/EUSECODE/PENT.unk.
Changed: the five candles that stand there are lit, and the one at the back is black, not red; three of the five reagents
are ash, pumice and obsidian, and the other two are gone (one is daemon bone, which calls a hostile daemon if it is left over);
an uncharged fire focus lies in the middle; the Avatar is Vardion's Acolyte and has his numbers. The cheater
marks are cleared, and KERNEL.DAT and GUMPS.DAT left out, as in torwin_save.py, so that U8.EXE, every U8RP.EXE and
the port load it."""
import os, shutil, struct, sys
from u8save import pack, unpack

M, FREE = 9216, 254                       # items; the z of a free slot
PENTACLE = 16799, 16159, 40               # map 12
CANDLE, REAGENT, FOCUS, RED, BLACK = 454, 398, 397, 13, 9          # the frames of lit candles
# (type, from the pentacle): the frame it gets, or None to take it away
THINGS = {
    (CANDLE, -64, -64): RED, (CANDLE, -32, -192): RED, (CANDLE, -160, -256): BLACK, (CANDLE, -256, -160): RED, (CANDLE, -192, -32): BLACK,
    (REAGENT, -32, -160): 1, (REAGENT, -224, -160): 3, (REAGENT, -160, -32): 11, (REAGENT, -96, -64): None, (REAGENT, -160, -224): None,
}
FOCUS_AT, FOCUS_FRAME = (-128, -128), 16
VARDION_JOINED = 375                      # vardionJoined, by the order of source/EUSECODE/FLAGS.unk
STATS = 25, 25, 25, 75, 50                # strength, dexterity, intelligence, hit points, mana


def main(run, out):
    raw = open(run + '/G/SAVEGAME/U8SAVE.999', 'rb').read(); f = unpack(raw); assert pack(f) == raw
    assert not f['AVATAR.DAT'][44], 'the Avatar is held (inStasis): somebody was talking'
    f['AVATAR.DAT'][42:44] = b'\0\0'      # cheater, canCheat
    c = f['ITEMCACH.DAT']
    o, _ = struct.unpack_from('<II', c, 0x80); o1, n1 = struct.unpack_from('<II', c, 0x88); tail = o1 + n1 - 16
    get = lambda p: struct.unpack_from('<H', c, p)[0]
    def put(p, v): struct.pack_into('<H', c, p, v)
    assert get(o1) == 12, 'the save is not on map 12'
    def region(x, y): return (x >> 9) * 64 + (y >> 9)
    start = lambda at: o1 + 10 + 2 * at
    count = lambda at: o1 + 10 + 64 * 64 * 2 + 2 * at
    nxt = lambda r: o + 14 * M + 2 * r
    left = dict(THINGS)
    for r in range(256, M):
        if c[o + 4 * M + r] != PENTACLE[2] or get(o + 8 * M + 2 * r) & 8: continue
        x, y = get(o + 2 * r), get(o + 2 * M + 2 * r); key = get(o + 5 * M + 2 * r), x - PENTACLE[0], y - PENTACLE[1]
        if key not in left: continue
        frame = left.pop(key)
        if frame is not None: c[o + 7 * M + r] = frame; continue
        p = start(region(x, y))           # off its region's list, onto the free one
        while get(p) != r: assert get(p); p = nxt(get(p))
        put(p, get(nxt(r))); put(count(region(x, y)), get(count(region(x, y))) - 1)
        put(o + 8 * M + 2 * r, 0); c[o + 4 * M + r] = FREE
        put(nxt(r), get(tail + 4)); put(tail + 4, r); put(tail, get(tail) + 1)
    assert not left, left
    r = get(tail + 4); assert c[o + 4 * M + r] == FREE
    put(tail + 4, get(nxt(r))); put(tail, get(tail) - 1)
    x, y = (PENTACLE[i] + FOCUS_AT[i] for i in (0, 1)); at = region(x, y)
    put(o + 2 * r, x); put(o + 2 * M + 2 * r, y); c[o + 4 * M + r] = PENTACLE[2]; put(o + 5 * M + 2 * r, FOCUS)
    c[o + 7 * M + r] = FOCUS_FRAME; put(o + 8 * M + 2 * r, 0x400); put(o + 10 * M + 2 * r, 0)
    c[o + 12 * M + r] = 0; c[o + 13 * M + r] = 0
    put(nxt(r), get(start(at))); put(start(at), r); put(count(at), get(count(at)) + 1)
    n = f['NPCDATA.DAT']; at = struct.unpack_from('<I', n, 0x80)[0] + 49           # the Avatar is number 1
    n[at:at + 4] = bytes(STATS[:4]); struct.pack_into('<h', n, at + 45, STATS[4])
    f['FLAG.DAT'][VARDION_JOINED >> 3] |= 1 << (VARDION_JOINED & 7)
    for name in ('KERNEL.DAT', 'GUMPS.DAT'): del f[name]
    S, D = out + '/G/SAVEGAME', out + '/G/GAMEDAT'
    os.makedirs(S); os.makedirs(D)
    shutil.copy(run + '/G/SAVEGAME/U8SAVE.000', S)
    open(S + '/U8SAVE.999', 'wb').write(pack(f))
    for name, b in f.items(): open(D + '/' + name, 'wb').write(b)


if __name__ == '__main__': main(*sys.argv[1:3])

"""kit_save.py RUN OUTDIR KIT: turns the quick save (U8SAVE.999) of the replay-build run RUN (torwin-base) into the
start of a session that needs things a new game does not have, and writes OUTDIR/G/SAVEGAME and OUTDIR/G/GAMEDAT.
A kit is what goes in the backpack, flags to set (their numbers are from source/EUSECODE/FLAGS.unk's order)
and the Avatar's numbers. The cheater marks are cleared, and KERNEL.DAT and GUMPS.DAT left out, as in torwin_save.py,
so that U8.EXE, every U8RP.EXE and the port load it."""
import os, shutil, struct, sys
from u8save import pack, unpack

BAG, COINS, KEY_OF_CARETAKER, EARTH, FIRE, SCROLL = (637, 0, 0), 143, (232, 0, 0), 395, 397, 827
# name: (things (type, frame, quality), flags, strength, dexterity, intelligence, hit points, mana)
KITS = {
    'pages': ([(613, 5, 29), (159, 2, 11), BAG], [], None),
    'things': ([(COINS, 7, 40), (EARTH, 7, 9), BAG, (766, 1, 0), (579, 0, 0), (579, 0, 0), (592, 0, 0)], [], None),
    'darts': ([(123, 0, 0)] * 3, [], (25, 25, 25, 75, 50)),
    'frail': ([], [], (10, 10, 10, 6, 10)),
    'casts': ([BAG, KEY_OF_CARETAKER, (EARTH, 2, 1), (EARTH, 3, 1), (EARTH, 14, 1), (EARTH, 15, 1), (396, 9, 0), (396, 13, 0), (396, 14, 0), (FIRE, 12, 2305),
               (FIRE, 3, 1290), (SCROLL, 0, 1), (SCROLL, 1, 51), (SCROLL, 9, 52)], [], (20, 20, 20, 60, 40)),
    'food': ([(537, 0, 0), (537, 3, 0), (180, 5, 0), (180, 7, 0), (180, 9, 0), (538, 0, 0), (538, 1, 0), (538, 3, 0), (538, 11, 0), (538, 15, 0), (538, 17, 0),
              (465, 0, 0), (624, 0, 0), (534, 0, 0)], [], (25, 25, 25, 20, 10)),
    'keys': ([(613, 5, 29), (COINS, 7, 40), BAG, (123, 0, 0), (159, 2, 11), (79, 0, 0), (534, 0, 0), (833, 0, 0)], [], None),
    'gems': ([(592, 0, 0), (592, 0, 0), (592, 4, 0), (215, 0, 0), (215, 1, 0)], [], (25, 25, 25, 75, 50)),
    'recall': ([(833, 0, 0)], [70, 71, 72, 73, 74, 75, 76], (25, 25, 25, 75, 50)),
    'coins': ([(COINS, 7, 90), (534, 0, 0)], [91, 474, 477, 485], (15, 15, 15, 45, 30)),
    'purse': ([(COINS, 7, 90), (COINS, 7, 90), (534, 0, 0)], [91, 474, 477, 485], (15, 15, 15, 45, 30)),
    'arms': ([(817, 0, 0), (816, 0, 0)], [], (25, 25, 25, 75, 50)),
    'pieces': ([(442, f, 0) for f in range(5)] + [(766, 5, 0), (766, 1, 0), (766, 1, 0)], [], (25, 25, 25, 75, 50)),
    'mushrooms': ([(465, 0, 0)] * 6, [], (25, 25, 25, 75, 50)),
    'ending': ([(793, f, 0) for f in range(5)] + [(766, 5, 0), (766, 1, 0), (766, 1, 0)], [], (25, 25, 25, 75, 50)),
}
M = 9216                                  # items; the backpack is 256 in a new game
FREE = 254


def main(run, out, kit):
    things, flags, stats = KITS[kit]
    raw = open(run + '/G/SAVEGAME/U8SAVE.999', 'rb').read(); f = unpack(raw); assert pack(f) == raw
    for b in flags: f['FLAG.DAT'][b >> 3] |= 1 << (b & 7)
    f['AVATAR.DAT'][42:44] = b'\0\0'      # cheater, canCheat
    c = f['ITEMCACH.DAT']
    o, _ = struct.unpack_from('<II', c, 0x80); o1, n1 = struct.unpack_from('<II', c, 0x88); tail = o1 + n1 - 16
    get = lambda p: struct.unpack_from('<H', c, p)[0]
    def put(p, v): struct.pack_into('<H', c, p, v)
    holder = 256; assert get(o + 5 * M + 2 * holder) == 529
    first = o + 10 * M + 2 * holder       # the first thing in it
    for k, (kind, frame, quality) in enumerate(things):
        r = get(tail + 4); assert c[o + 4 * M + r] == FREE
        put(tail + 4, get(o + 14 * M + 2 * r)); put(tail, get(tail) - 1)       # off the free list
        put(o + 2 * r, holder); put(o + 2 * M + 2 * r, (24 + 16 * (k // 5)) << 8 | 10 + 15 * (k % 5))
        c[o + 4 * M + r] = 0; put(o + 5 * M + 2 * r, kind); c[o + 7 * M + r] = frame
        put(o + 8 * M + 2 * r, 0x2408); put(o + 10 * M + 2 * r, quality)
        c[o + 12 * M + r] = 0; c[o + 13 * M + r] = 0
        put(o + 14 * M + 2 * r, get(first)); put(first, r)
    if stats:
        n = f['NPCDATA.DAT']; at = struct.unpack_from('<I', n, 0x80)[0] + 49      # the Avatar is number 1
        assert n[at + 3] <= 100, n[at:at + 49].hex()
        n[at:at + 4] = bytes(stats[:4]); struct.pack_into('<h', n, at + 45, stats[4])
    for name in ('KERNEL.DAT', 'GUMPS.DAT'): del f[name]
    S, D = out + '/G/SAVEGAME', out + '/G/GAMEDAT'
    os.makedirs(S); os.makedirs(D)
    shutil.copy(run + '/G/SAVEGAME/U8SAVE.000', S)
    open(S + '/U8SAVE.999', 'wb').write(pack(f))
    for name, b in f.items(): open(D + '/' + name, 'wb').write(b)


main(*sys.argv[1:4])

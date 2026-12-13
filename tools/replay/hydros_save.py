"""hydros_save.py RUN OUTDIR: turns the quick save (U8SAVE.999) of the replay-build run RUN into one in which the
Ancient Ones have told the Avatar of the power (flags ancientOnesMet, getPowerAO of source/EUSECODE/FLAGS.unk):
without the second, Hydros sends the Avatar away. Writes OUTDIR/G/SAVEGAME and OUTDIR/G/GAMEDAT (for u8rp.sh's
SAVES=). The cheater marks are cleared, and KERNEL.DAT and GUMPS.DAT left out, as in torwin_save.py."""
import sys, os, shutil
from u8save import pack, unpack
run, out = sys.argv[1:3]
raw = open(run + '/G/SAVEGAME/U8SAVE.999', 'rb').read(); f = unpack(raw); assert pack(f) == raw
for b in (77, 78): f['FLAG.DAT'][b >> 3] |= 1 << (b & 7)
f['AVATAR.DAT'][42:44] = b'\0\0'          # cheater, canCheat
for n in ('KERNEL.DAT', 'GUMPS.DAT'): del f[n]
S, D = out + '/G/SAVEGAME', out + '/G/GAMEDAT'
os.makedirs(S); os.makedirs(D)
shutil.copy(run + '/G/SAVEGAME/U8SAVE.000', S)
open(S + '/U8SAVE.999', 'wb').write(pack(f))
for n, b in f.items(): open(D + '/' + n, 'wb').write(b)

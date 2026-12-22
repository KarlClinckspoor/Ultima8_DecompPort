"""leap_save.py RUN OUTDIR: turns the quick save (U8SAVE.999) of the replay-build run RUN into a save where
Stellos has allowed the last test of the Theurgists, the leap of faith, and writes OUTDIR/G/SAVEGAME and
OUTDIR/G/GAMEDAT (for u8rp.sh's SAVES=). The flag's bit number is from the order of
source/EUSECODE/FLAGS.unk. Changed: that flag, the cheater marks cleared, and KERNEL.DAT and GUMPS.DAT
left out, so that U8.EXE and every U8RP.EXE load it."""
import sys, os, shutil
from u8save import pack, unpack
PERMISSION, STRATOS_MET = 133, 111       # permissionToAirWalk; stratosMet must be 0, or the egg turns itself off

run, out = sys.argv[1:3]
raw = open(run + '/G/SAVEGAME/U8SAVE.999', 'rb').read(); f = unpack(raw); assert pack(f) == raw
bits = f['FLAG.DAT']
assert not bits[STRATOS_MET >> 3] >> (STRATOS_MET & 7) & 1
bits[PERMISSION >> 3] |= 1 << (PERMISSION & 7)
f['AVATAR.DAT'][42:44] = b'\0\0'          # cheater, canCheat
for n in ('KERNEL.DAT', 'GUMPS.DAT'): del f[n]      # they belong to one build; without them any build loads the save
S, D = out + '/G/SAVEGAME', out + '/G/GAMEDAT'
os.makedirs(S); os.makedirs(D)
shutil.copy(run + '/G/SAVEGAME/U8SAVE.000', S)
open(S + '/U8SAVE.999', 'wb').write(pack(f))
for n, b in f.items(): open(D + '/' + n, 'wb').write(b)

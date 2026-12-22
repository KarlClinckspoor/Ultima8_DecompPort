"""keep_save.py RUN OUTDIR: the saved games and GAMEDAT that the replay-build run RUN left, as they are, in
OUTDIR/G (for u8rp.sh's SAVES=). KERNEL.DAT stays, so only the same build and the port load them."""
import shutil, sys

run, out = sys.argv[1:3]
for d in ('SAVEGAME', 'GAMEDAT'): shutil.copytree(f'{run}/G/{d}', f'{out}/G/{d}')

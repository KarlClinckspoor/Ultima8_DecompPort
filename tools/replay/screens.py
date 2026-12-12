"""screens.py STATE.OUT OUT.png [FROM[:TO[:STEP]]]   contact sheet of a dump's full screens, each with its
clock in the corner (default: the last six; FROM, TO and STEP index the screens as a Python slice does)"""
import sys, re, struct
from PIL import Image, ImageDraw
d = open(sys.argv[1], 'rb').read(); out = []
for m in re.finditer(rb'SCRN', d):
    p = d.rfind(b'PAL ', 0, m.start()); t = d.rfind(b'TIME', 0, m.start())
    px = d[m.start() + 8:m.start() + 8 + 64000]
    if p < 0 or len(px) != 64000: continue
    im = Image.frombytes('P', (320, 200), px); im.putpalette([min(255, x * 4) for x in d[p + 8:p + 776]])
    im = im.convert('RGB'); ImageDraw.Draw(im).text((2, 188), '#%d %d' % (len(out), struct.unpack_from('<I', d, t + 8)[0]), fill='white')
    out.append(im)
sl = slice(-6, None)
if len(sys.argv) > 3: sl = slice(*[int(x) if x else None for x in sys.argv[3].split(':')])
n = out[sl]; c = 4 if len(n) > 6 else 3
W = Image.new('RGB', (320 * c, 200 * ((len(n) + c - 1) // c)))
for i, im in enumerate(n): W.paste(im, (i % c * 320, i // c * 200))
W.save(sys.argv[2]); print(len(out), 'screens')

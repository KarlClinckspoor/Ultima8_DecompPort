# Draw family: differences between the port and DOS

Found by `tools/u8fuzz.py` (W9a: the draw-family targets in `targets.toml`, helpers in
`gen_draw.py`). Every difference seen in the runs is one of the five below; each target that
shows one accepts it only through a check that models exactly that difference
(`known_check`, in `gen_draw.py`) and fails on anything else. No port code was changed.

To see the cases themselves: `uv run python tools/u8fuzz.py --only <target> --strict` (known
differences then fail and are printed with their inputs and the disassembly).

| | Routines | DOS | Port | Kind | Game data? |
| --- | --- | --- | --- | --- | --- |
| D1 | ClearViewport, DrawBox, DrawRectangle, CopyViewport, SaveRect, RestoreRect | #GP: a word store or move across offset FFFFh | wraps to offset 0 and goes on | DOS faults where the port cannot; no effect on proper calls | no |
| D2 | TransformScreen | reads from the caller's SI | reads from 0 | port deliberately differs (cpyvd.cpp says so); routine unused | no (never called) |
| D3 | DrawLine | #DE in the clipping's `idiv` | keeps the quotient's low word | DOS faults where the port cannot | no (ends > 32 767 pixels apart) |
| D4 | FlipSkipDoubleTransformDraw | stack broken, runs wild | `Fatal` | DOS bug the port stops at (sdfdxf.cpp says so) | no (per sdfdxf.cpp) |
| D5 | scale | #DE in `div` | `Fatal` | equivalent: both end the game | not known |

None of them is the port computing a different picture from a call the game makes. D1, D3
and D5 are calls on which DOS stops with a processor exception that the port cannot raise;
D2 and D4 are documented, deliberate departures.

## D1: word accesses across the end of a 64K segment

**Routines**: ClearViewport (CLRVPT), DrawBox (VDBOX), DrawRectangle (VDRECT), CopyViewport
(CPYVPT), SaveRect (TMSVRECT), RestoreRect (TMRSRECT): each fills or copies a row with
`rep stosw` / `rep movsw`, then the odd byte.

**Minimal case** (DrawBox; pitch 320, clip 0,0-319,199, row table y * 320):
`DrawBox(vp, 11, 0, 9, 0, 5Ah)` (x2 = x1 - 2).

- DOS: `#GP (emulated): write past offset FFFFh of selector 0610h` at `002A:00A7`, the
  `rep stosw`.
- Port: fills 65 292 bytes and returns.
- With x1 = 12, x2 = 10 (an even start) both sides agree byte for byte: the words wrap at even
  offsets, which the processor allows.

**Cause.** VDBOX.ASM does not check the size after clipping: x2 < x1 gives the 16-bit width
x2 - x1 + 1 = FFFFh, so `rep stosw` stores 7FFFh words from di = 11. From an odd offset the
stores reach a word at FFFFh, whose second byte is past the 64K limit: the 286 and 386 raise
#GP (Phar Lap ends the program). The port's `SegStos` / `SegMovs` (`game/u8/segmem.h`) address
the block with 16-bit offsets that wrap byte by byte, so the word becomes `dst[FFFF]`,
`dst[0000]` and the loop goes on. The same holds wherever these routines get a 16-bit count
from an inverted or zero size (ClearViewport with a clip x2 < x1; CopyViewport with either
clip x2 < x1; SaveRect / RestoreRect with rect x2 < x1, or zero rows: 65 536 rows) and an odd
offset somewhere on the way.

**Port lines**: `segmem.h` `SegStos` (`while (count--) { dst[di++] = lo; if (size == 2)
dst[di++] = hi; }`) and `SegMovs` (the byte loop with `dst[(uint16_t)(di + 1)] = hi;`), as
called from `clrvpt.cpp`, `vdbox.cpp`, `vdrect.cpp`, `cpyvpt.cpp`, `tmsvrect.cpp`,
`tmrsrect.cpp`.

**Proposed fix**: none needed for the game. A port that wanted DOS's behaviour exactly would
make `SegStos` / `SegMovs` call `Fatal` when a word unit starts at offset FFFFh (DOS ended the
program there); no proper call reaches it.

**Game data**: no. Every Vport the game builds has its clip inside its pitch and its 200 rows
(offsets below 64 000), and an inverted box or rect is a caller bug on both sides.

**Accepted by** `word_wrap_fault`: the case's one problem must be that fault (an access at
offset 10000h of a 64K buffer segment the target declares; no single-byte access can reach it,
offsets being 16-bit), and there is then no DOS result to compare. Proper sizes, most cases,
are compared whole.

## D2: TransformScreen reads from the caller's SI

**Routine**: TransformScreen (CPYVD).

**Minimal case**: any screen and table, SI = 1 on entry.

- DOS: pixel k becomes `table[screen[(SI + k) & FFFFh]]`, in place (SI = 1: the picture shifted
  one pixel left through the table).
- Port: pixel k becomes `table[screen[k]]`.

**Cause**: CPYVD.ASM has `mov si, si` where `xor si, si` was meant, so the reads start at
whatever SI the caller left (and wrap at 64K, past the 64 000-byte screen, onto pixels already
transformed). The port starts at 0 and says so.

**Port lines**: `cpyvd.cpp` `TransformScreen`: `uint16_t si = 0;`.

**Proposed fix**: none; the port's choice is the intended behaviour and nothing calls the
routine (cpyvd.cpp; no caller in `source/` either).

**Accepted by** `transform_screen_si`: DOS must equal the model with the entry SI (the harness
randomises SI per case) and the port the same model with SI = 0, and they must differ. All
64 000 pixels are compared through the model.

## D3: DrawLine's clipping divides overflow for ends more than 32 767 apart

**Routine**: DrawLine (VDLINE).

**Minimal case** (clip 0,0-319,199): `DrawLine(vp, -32768, 0, 32767, 10, 1)`.

- DOS: #DE at `002A:0148` (the right-edge `idiv bx`).
- Port: `ClipStep` keeps the low word of the quotient and goes on (here the clipped line then
  misses and nothing is drawn).

**Cause**: the similar-triangles step computes (edge - x1) * (y2 - y1) / (x2 - x1) with 16-bit
differences. When the ends are more than 32 767 apart a difference wraps, the quotient no
longer fits 16 bits, and `idiv` raises #DE; all four idivs (0148h right edge, 0172h left,
01C5h bottom, 01F2h top) were seen to. vdline.cpp's comment says that "cannot happen for the
ends being clipped, and here it would keep the low word"; the first half holds only for ends
less than 32 768 apart.

**Port lines**: `vdline.cpp` `ClipStep`: `return (int16_t)(((int32_t)a * b) / c);`.

**Proposed fix**: none needed; to match DOS, `ClipStep` would `Fatal` when the quotient is
outside -32768..32767. The comment could be corrected.

**Game data**: no: the game's lines are on screen. In 20 000 cases every #DE had an end
coordinate of magnitude 16 384 or more.

**Accepted by** `drawline_divide_overflow`: the case's one problem must be #DE at the very idiv
that a Python model of VDLINE.ASM's clipping (`drawline_clip_dos`) finds overflowing.

## D4: SDFDXF.ASM breaks its stack on uncompressed frames drawn whole

**Routine**: FlipSkipDoubleTransformDraw (SDFDXF), the raw, horizontally unclipped path.

**Case**: an uncompressed frame drawn without horizontal clipping one of whose visible rows has
a first run that does not end the row; e.g. pitch 137h, clip 49h,63h-FEh,8Ah, a 9 x 26
uncompressed frame with hot spot 19h,41h drawn at E5h,BCh.

- DOS: runs on until the watchdog stops it (or faults, or returns with SI/DI/DS wrong).
- Port: `Fatal("FlipSkipDoubleTransformDraw: a row of this frame breaks SDFDXF.ASM's stack")`.

**Cause**: in `@@rawSkip` / `@@rawBlend` the assembly pushes each run's length, pops it only
when `sub ax, dx` ends the row, and subtracts dx, the last pixel drawn (not the run length),
from the pixels left (its own comment: "Bug"). The row's end then pops the run length as the
row-table pointer and the routine draws from and to garbage. The port documents this and
stops.

**Port lines**: `sdfdxf.cpp`, the raw whole-row loop: `ax -= dx; if (ax != 0) Fatal(...)`.

**Proposed fix**: none (no game call reaches it: per sdfdxf.cpp no uncompressed frame of a
translucent shape is flipped in FIXED.DAT; not re-checked here).

**Accepted by** `sdfdxf_stack`: an independent model of the row loop (`sdfdxf_fatal_rows`: the
frame, the screen and the mix table as the assembly walks them) must say a row breaks the
stack, the port must have called Fatal (`draw_fatal = 1`; the glue returns -1), and the DOS
side must differ in some way (what it does next follows no model). The target draws
uncompressed frames in one case of ten only and stops DOS after 1 s (`seconds`), as each such
case would otherwise cost the 5 s watchdog.

## D5: scale with an empty target rectangle

**Routine**: scale (SCALE).

**Minimal case** (clip 0,0-319,199; an 8 x 8 compressed frame): `scale(vp, 10, 10, 9, 20, frame)`.

- DOS: #DE at `0027:00DB` (`div dstW`, dstW = 0); at `0027:0103` for dstH = 0.
- Port: `Fatal("scale: divide by zero")` before drawing.

**Cause / port lines**: `scale.cpp` checks `dstW == 0 || dstH == 0` and calls Fatal, as its
comment says ("a divide error in DOS, which ended the game").

**Proposed fix**: none: both end the game.

**Accepted by** `scale_divide`: one problem, #DE at the div for the empty side, the port called
Fatal and left the pixels and lineBuffer untouched.

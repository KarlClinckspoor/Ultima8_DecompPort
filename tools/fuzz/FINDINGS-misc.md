# Findings: the mouse and misc family

What `tools/u8fuzz.py` found in the family's routines (TARGETS.md, "Mouse and misc"). Each
difference is accepted in `targets.toml` only through a check that requires both sides to
match a written model of exactly that difference (`known_check` / `fault_check`, in
`gen_misc.py`); anything else in the same target fails. None of them is reachable with the
game's own data as far as the callers show; the one port bug that matters on the host (V1)
crashes a 64-bit build where DOS would have stopped with a GP fault.

| Id | Routine | Kind | Reachable by the game |
| --- | --- | --- | --- |
| V1 | ViewFile::parse | **port bug**: writes 4 GB past the text | debugger only: an empty source file, or one starting with LF |
| M1 | MoveScreen* (all 8) | DOS faults (#GP), the port wraps | no: only blocks that wrap the 64K segment |
| S1 | DAC_Output | DOS reads DGROUP past clipTable (or faults), the port clamps | no: four channels add at most -480..476 |
| S2 | DGTL_channel_volume, DGTL_play, DGTL_play_ambient | DOS points past VolumeTable, the port keeps the row inside | only with a negative volume (none known; unverified) |
| S4 | DGTL_set_voice | the play position is kept differently | no: no caller in U8.EXE or the port |
| G1 | GETCOLORRGB, GETCOLORBANKRGB | DOS skips a buffer at offset 0, the port reads it | only through PaletteData::grab, which has no caller found |
| I1 | disableInterrupt, enableInterrupt | IRQs outside 0..15 differ | no: the game passes 0 |
| V2 | ViewFile::parse | DOS side: SI and DI not preserved | invisible: the callers save them |
| S3 | DGTL_init (via BuildVolumeTables) | DOS side: DI not preserved | invisible: the caller saves it |
| D1 | DCMP8 | invalid blocks (out of scope) | no |
| D2 | DCMP8 | reads one byte past the block, both sides | yes, harmless |

## V1. ViewFile::parse writes outside the text for an empty, one-byte or LF-first text

- **Routine**: `ViewFile::parse` (`source/U8/VIEWFILE.ASM`; port `game/u8/viewfile.cpp`).
- **Inputs** (minimal): text `"\nab\n"`, len 4, base 0; or any text with len 1; or len 0.
- **DOS**: after the first line, `dec edi; dec edi; mov byte ptr es:[edi], 0`. With the first
  LF at offset 0 (EDI = 1 after the scan), a one-byte text (the count runs out at EDI = 1) or an
  empty one (EDI = 0), EDI is FFFFFFFFh or FFFFFFFEh: past the 64K limit, #GP (harness:
  `1-byte write past offset FFFFh of selector 0608h ... at 03C8:002C`; the 32-bit address lands
  below the text selector's base). The game would stop with Phar Lap's GP fault report.
- **Port**: `uint32_t edi`; `text[edi - 2] = 0;` computes `edi - 2` in 32-bit unsigned
  arithmetic, FFFFFFFFh or FFFFFFFEh, and a 64-bit host writes 0 at `text + 4294967295` (or
  `+ 4294967294`): an access violation, or silent corruption if something is mapped there (a
  32-bit host would wrap to `text[-1]`: heap corruption before the farmalloc block). The glue
  (`glue_viewfile.cpp`) commits a page at text + FFFFFFFEh and shows the write: `port:guard`
  bit 33, `port:wrap` = `a5 00` (the byte at +FFFFFFFFh made 0).
- **Port line**: `game/u8/viewfile.cpp`, `ViewFile::parse`: `text[edi - 2] = 0;`
- **Proposed fix** (DOS cannot be matched: it crashed):
  ```c++
  if (edi >= 2)
  	text[edi - 2] = 0;
  ```
  or `halt()` there. With the fix the known check stops matching and `ViewFileParse` fails until
  `known`/`fault_check` are replaced by a model of the new behaviour.
- **Real data**: only the debugger's source viewer (`ViewFile::loadFile`) calls parse, on a
  usecode source file: an empty file or one whose first byte is LF. Not reachable in play.
- **Harness**: `ViewFileParse`, `fault_check = "vf_underrun"`: the fault alone, at that
  instruction, on inputs that predict it, and on the port side exactly that byte written with 0
  and nothing else outside the text.

## M1. MoveScreen*: outside their domain DOS faults where a word copy straddles offset FFFFh

- **Routines**: all eight (`source/U8/MS*.ASM`; port `game/u8/ms*.cpp`, `segmem.h` SegMovs).
- **Inputs** (minimal): `MoveScreenUp`, Vport x1 = 0, x2 = 2, y1 = y2 = 0 (3 x 1), ytable[0] =
  FFFEh, dy = 0. The block FFFEh..10000h wraps the segment.
- **DOS**: `rep movsb` moves the odd byte at FFFEh, then `rep movsw` from FFFFh: a word at
  offset FFFFh is a limit violation, #GP (harness: `2-byte read past offset FFFFh of selector
  0610h ... at 0200:06BD`, the `rep movsw`).
- **Port**: SegMovs wraps the word's second byte to offset 0 (`segmem.h`, by design: the pixel
  buffers are 64K) and carries on.
- **Cause**: inputs outside the routines' domain (a block that wraps 64K, shifts larger than the
  viewport or negative, an empty rectangle, for the diagonal routines dy = height, which runs
  65536 rows). Inside the domain (any block inside the segment, shifts 0..size) nothing
  straddles and everything matches; outside it, the cases where no word lands on FFFFh match
  too (both sides wrap the same way).
- **Port lines**: none to change: matching a GP fault is not a goal.
- **Real data**: the game calls these only from Camera through MoveScreen, on the 320 x 200
  viewport at offset 0 with 1 <= |dx| <= 319, 1 <= |dy| <= 199 (`camera.cpp`): always inside.
- **Harness**: `fault_check = "ms_wrap_straddle"`: one fault, an access past offset FFFFh of the
  pixel selector (with 16-bit addressing only a straddling word gets there; Unicorn reports
  either the word or its second byte), at a `rep movsw` of the routine, on inputs outside the
  domain (`gen_misc.ms_in_domain`). A fault inside the domain fails. Such cases cannot be
  compared after the fault.

## S1. DAC_Output: sums outside -512..511 read past clipTable

- **Routine**: `DAC_Output` (`source/U8/SBDAC.ASM`; port `game/u8/sbdac.cpp`).
- **Inputs**: any DACBuffer word outside -512..511, e.g. 600 (DOS reads DGROUP 5570h, past
  clipTable) or 30000 (index C648h, past DGROUP's limit B960h).
- **DOS**: `mov al, clipTable[bx + 512]` with BX the raw sum: other DGROUP bytes, or #GP past
  the limit (harness: `1-byte read past the limit of selector 04A0h`).
- **Port**: clamps the index to 0..1023 (00h below, FFh above).
- **Real data**: the mixer adds four channels, each scaled through VolumeTable rows 0..15 (at
  most |s * 15 / 16| = 120): sums stay within -480..476. The clamp is a documented port choice.
- **Harness**: `known_check = "dac_clip_outside"` (inside DGROUP: every DMA byte equals DOS's
  DGROUP byte at that index and the port's clamped table byte) and `fault_check =
  "dac_clip_fault"` (the fault at the offset the first sum past DGROUP predicts, at that
  instruction).

## S2. DGTL_channel_volume: negative volumes

- **Routines**: `DGTL_channel_volume`, and `DGTL_play` / `DGTL_play_ambient`, which call it
  (`source/U8/DAC.ASM`; port `game/u8/dac.cpp`).
- **Inputs**: channel 0..3, volume -1: DOS chVolTable = 3E6Eh + FF00h = 3D6Eh (row 255, before
  VolumeTable); port VolumeTable row 15.
- **DOS**: `cmp ax, MAX_VOLUME; jle` is signed, so negative volumes are not clamped; the row
  `(volume << 4) & FF00h` is 80h..FFh and chVolTable points outside the table into DGROUP.
- **Port**: `c->volTable = VolumeTable[row & 15];` keeps it inside (its comment says so).
- **Real data**: volumes come from SndMgr (`play`, `play_ambient`, `set_volume`; int16 from the
  callers, ultimately usecode). Whether any usecode passes a negative volume is not verified.
  No fix proposed (the port's choice is the sane one).
- **Harness**: `known_check = "dac_negative_volume"`.

## S4. DGTL_set_voice: the play position after a sample swap

- **Inputs**: channel 1, new sample at offset B7B9h of the sample segment.
- **DOS**: positions are segment offsets; swapping the sample leaves chPos, chRestart, chStop on
  the same segment bytes.
- **Port**: positions count from `base`; after `c->base = data` the unchanged pos/restart/stop
  count from the new address (in DOS terms they move by the new sample's offset minus the old).
- **Real data**: none: U8.MAP marks `_DGTL_set_voice` idle, and the port has no caller. If it is
  ever used, the port should rebase pos, restart and stop by `old base - new base`.
- **Harness**: `known_check = "dac_set_voice_rebase"`.

## G1. GETCOLORRGB / GETCOLORBANKRGB skip a buffer at offset 0 on DOS

- **Routines**: `source/U8/GETRGB.ASM`; port `game/u8/getrgb.cpp`.
- **DOS**: `les di, rgb; or di, di; je @@done` tests only the offset, so a buffer at offset 0 is
  never filled. PORTING.md: Phar Lap put every allocation at offset 0, so a buffer from `new`
  (PaletteData::colors) is always skipped.
- **Port**: `if (rgb == 0) return;` tests the pointer, so it reads the entries.
- **Real data**: the callers are `PaletteData::grab()` and `grab(first, n)` (CPALETTE.C), with
  `colors` from `new RGB[count]`. No caller of either grab was found in `source/`, so it is not
  reachable as far as the source shows. If one exists, DOS never read the palette back there.
- **Harness**: `GETCOLORRGB_at0`, `GETCOLORBANKRGB_at0` (buffer at offset 0), `known_check =
  "rgb_offset0"`. At offset 10h (`GETCOLORRGB`, `GETCOLORBANKRGB`) both sides match.

## I1. disableInterrupt / enableInterrupt: IRQs outside 0..15

- **Inputs**: irq 16 (DOS: slave, `shl bl, 8` shifts the bit out: no change; port: bit 0),
  irq -1 (DOS: master, count 255 & 31 = 31: no change; port: bit 15).
- **Cause**: DOS compares the byte signed and shifts a byte; the port uses `1 << (irq & 15)`.
- **Real data**: the game passes 0 (the timer) only. **Harness**: `known_check = "pic_irq_outside"`.

## V2. ViewFile::parse does not preserve SI and DI (DOS side)

ESI and EDI are used without saving (`USES ds` only). The only caller, `ViewFile::loadFile`
(007A:1E12), keeps nothing in SI or DI, and its caller `ViewFile::setFile` (007A:1C7C) pushes SI
and DI on entry and pops them before each return, with nothing live in them across the call
(read from U8.EXE). Invisible; nothing for the port to do. The target excludes SI and DI from the
preserved-register check with this reason.

## S3. DGTL_init returns with DI changed (DOS side)

`BuildVolumeTables` uses SI and DI; `DGTL_init` saves SI (`USES si`) and loads DI with the DMA
channel for `DAC_Init`, returning with DI changed. Its one caller, `SndMgr::init_sound_blaster`
(004A:01F6), pushes and pops DI itself and does not use it after the call (read from U8.EXE):
invisible. (DGTL_init itself is out of reach: it calls DAC_Init.)

## D1. DCMP8 on blocks the game cannot produce (notes, not gated)

Run once with crafted blocks:

- checksum fails: both return -1 and write nothing;
- mode outside 8..21 with a valid checksum (0, 7, 22, 40): DOS decodes with width_table "rows"
  taken from the code bytes around the table and returns 0; mode 255 reads past the code
  segment's limit (#GP). The port refuses those modes with -1 and writes nothing (its comment).
  The game's 9181 blocks use modes 8..20;
- truncated stream (the count asks for more samples than the code bits hold): both read on
  into the bytes after the block, identically, and agree;
- a count past the decompression buffer (1400h - order + 1): both write past it (DOS past the
  selector's limit, a GP fault on real hardware; the port overruns `decompressionBuffer`).

## D2. DCMP8 reads one byte past the code bits (both sides; harmless)

The bit reader refills its window whenever a shift needs more bits than are left, also after the
last value: for 4606 of the game's 9181 blocks (50.2 %) it loads the byte after the block. The
port does the same. In the game that byte is the next block's first byte or, after a sample's
last block, inside the 32 spare bytes `sample_load` checks out; never a fault. The synthetic
blocks are cut where the game's are (after the last used byte) and followed by random bytes,
the same on both sides.

Also: the table DCMP8.ASM calls `trailing_zeros` holds the trailing ONE bits of each index (1 ->
1, 3 -> 2, FFh -> 8, 0 -> 0); a code is a run of one bits ended by a zero. The code is right on
both sides; only the comments are wrong (`lib/DCMP8.ASM` above the table; `game/sound/dcmp8.cpp`
above `trailing_zeros` and `unpack_samples`: "a run of zero bits ended by a one").

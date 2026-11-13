# Fuzz targets: every routine of the `.ASM` modules

A proposal for splitting W9 among three workers, by the plan's families. Read from the 50
`.ASM` files in `source/`: each module's `PUBLIC` names, its interface comment, what its
instructions do (I/O, `int`, far pointers, selector loads, calls out), and the port file of
the same name in `ultima8-portable/game/`.

Classes:

- **A** arithmetic, on arguments and the module's own globals;
- **B** reads a buffer or structure through a far pointer and returns a value;
- **C** writes a buffer through a far pointer (pixels, a viewport, a table);
- **D** reads or writes the game's structures and globals and calls other C++ code;
- **E** hardware, interrupts or DOS calls;
- **F** no port counterpart (replaced by the platform layer or dropped, PORTING.md).

Harness column: **done** (in `targets.toml`, passing), **yes** (the harness as it stands can
do it: glue and a target entry are the work), **partly** (some routines, or after a stated
extension), **no** (out of reach as it stands, with the reason).

Most draw routines load selectors from memory (`lds`, `les`, `push [bx]; pop ds`): they are
why the harness runs in protected mode. A real-mode harness with arranged segment bases
could not run any of them.

## Draw (worker 1): 16 modules, 21 routines

All take a `Vport far *` (VPORT.INC) and write pixels through its selector; the glue builds
the port's `Vport` from the DOS bytes as `glue_vdputpix.cpp` does. The shape-drawing ones
also need a generator of valid frames (`generators.py`: SKIPDRAW.INC's run-length format),
and inputs shaped so that frames land partly inside, outside and across each clip edge.

| Module | Routine (public) | Class | Port | Harness |
| --- | --- | --- | --- | --- |
| VDPUTPIX | `PutPixel` | C | `game/u8/vdputpix.cpp` `PutPixel` | **done** |
| VDBOX | `DrawBox` | C | `game/u8/vdbox.cpp` | **done** (`DrawBox`; finding D1 accepted by its model) |
| VDRECT | `DrawRectangle` | C | `game/u8/vdrect.cpp` | **done** (`DrawRectangle`; D1) |
| VDLINE | `DrawLine` | C | `game/u8/vdline.cpp` | **done** (`DrawLine`; D3) |
| CLRVPT | `ClearViewport` | C | `game/u8/clrvpt.cpp` | **done** (`ClearViewport`; D1) |
| CPYVPT | `CopyViewport` | C (two Vports) | `game/u8/cpyvpt.cpp` | **done** (`CopyViewport`, and `CopyViewportShared`: both on one segment; D1) |
| TMSVRECT | `SaveRect` | C (Vport, buffer, Rect) | `game/u8/tmsvrect.cpp` | **done** (`SaveRect`; D1) |
| TMRSRECT | `RestoreRect` | C (in CPYVD_TEXT) | `game/u8/tmrsrect.cpp` | **done** (`RestoreRect`; D1) |
| CPYVD | `ClearScreenOnly`, `SlamScreen`, `SlamWordScreen`, `TransformScreen`, `ClearAnyScreenOnly` | C (a screen selector argument: `sel:`; the port takes `uint8_t *`) | `game/u8/cpyvd.cpp` | **done** (one target each; TransformScreen: D2) |
| CPYVD | `SlamClearScreenOnly` | C (no-op on DOS; the port presents the screen) | `game/u8/cpyvd.cpp` | **done**: nothing to compare but the DOS-side checks; the glue stubs `plat_video_present` (counts calls) and defines `VgaScreen` |
| SKIPDRAW | `SkipDraw` | C (Vport, shape frame) | `game/u8/skipdraw.cpp` | **done** (frame generator `gen_draw.skip_frame`) |
| FLIPSKIP | `FlipSkipDraw` | C | `game/u8/flipskip.cpp` | **done** |
| SDXF | `SkipTransformDraw` | C (+ transform table) | `game/u8/sdxf.cpp` | **done** |
| SDFXF | `FlipSkipTransformDraw` | C | `game/u8/sdfxf.cpp` | **done** |
| SDDXF | `SkipDoubleTransformDraw` | C | `game/u8/sddxf.cpp` | **done** |
| SDFDXF | `FlipSkipDoubleTransformDraw` | C | `game/u8/sdfdxf.cpp` | **done** (D4) |
| SCALE | `_scale` | C (Vport, rectangle, frame; lineBuffer at DGROUP:2B52h compared) | `game/u8/scale.cpp` (included by the glue for its static lineBuffer) | **done** (`scale`; D5) |

What the draw targets found is in `FINDINGS-draw.md`: D1 (word accesses across offset FFFFh:
DOS #GP, the port wraps), D2 (TransformScreen reads from the caller's SI), D3 (DrawLine's
clipping idiv overflows for ends over 32 767 apart), D4 (SDFDXF.ASM's broken stack, the port's
Fatal), D5 (scale's divide by zero, the port's Fatal). None is reachable from the game's data
or proper calls; each is accepted only by a check modelling it exactly.

## World (worker 2): 5 modules, 40 public names (one of them data)

| Module | Routine (public) | Class | Port | Harness |
| --- | --- | --- | --- | --- |
| COLLIDE | `Collision` | B (shape frame, point) | `game/u8/collide.cpp` | yes (frame generator, COLLIDE.ASM's SHAPEFRAME) |
| AREAFIND | `AreaItemFinder::inArea`, `AreaItemFinder::findNext` | D: reads `ItemData::xArray`, `yArray`, `nextArray`; far calls `gotoNextList`, `ItemFinder::meetsSearchCriteria` | `game/item/areafind.cpp` | partly: `inArea` if it makes no call (globals and the finder object as buffers); `findNext` no: needs call stubs |
| MOTCHECK | `MotionTracker::check` | D: item arrays, `_GlobalTypes`, far calls `CollisionBuffer::surfaceFlags`/`volumeFlags`, `MotionTracker::collision` | `game/u8/motcheck.cpp` | no: needs call stubs (or loading those modules' segments with their state), and item arrays laid out on both sides |
| DLASM | `DisplayListQueue::remove_head`, `::add_tail`, `DisplayList::draw`, `::checkNewItems`, `::sort`, `DL_ItemNode::compare` | D: display-list nodes, camera globals; far calls `draw`, `sort`, `trace` | `game/u8/dlasm.cpp` | partly: the queue routines and `compare` (structures as globals/buffers) if they make no call; `draw`/`sort`/`checkNewItems` need call stubs |
| CACHENOD | 29 `CacheNodePtr::` routines (`getSize`, `setNext`, `makeMru`, `unlinkFromMruThread`, `shiftUpAsm`, `shiftFreeBlock`, ...), and the data `CacheNodePtr::memBase` | D: 29-byte node headers at 32-bit offsets into the cache block | `game/xcache/cachenod.cpp` | partly: the field getters and setters on a block under 64K now; the list and shift routines on a realistic block need segments over 64K (big-limit descriptors over several slots: a harness extension) |

## Mouse and misc (worker 3): 29 modules, 77 public names (6 of them data)

The plan's "MS* mouse-direction" routines are the viewport scrolls `MoveScreen*`: class C,
like the draw family; they are listed here to keep the families balanced.

| Module | Routine (public) | Class | Port | Harness |
| --- | --- | --- | --- | --- |
| MSUP, MSDOWN, MSLEFT, MSRIGHT, MSUL, MSUR, MSDL, MSDR | `MoveScreenUp`, `MoveScreenDown`, `MoveScreenLeft`, `MoveScreenRight`, `MoveScreenUpLeft`, `MoveScreenUpRight`, `MoveScreenDownLeft`, `MoveScreenDownRight` | C (Vport, shift) | `game/u8/ms*.cpp` | yes |
| RANDINT | `_RandInt`, `_Ultima5Random`, `_SetRandomSeed`, `_GetRandomSeed`, `_PseudoRandom` | A | `game/u8/randint.cpp` | **done** (RandInt: a known difference, see below) |
| VIEWFILE | `ViewFile::parse` | C (writes NULs into the text and line offsets; scans from offset 0 of the text's segment) | `game/u8/viewfile.cpp` | yes |
| CALLDTOR | `Process::callDestructor` | D (virtual call through the object's vtable, using the caller's frame) | `game/u8/calldtor.cpp` | no: needs call stubs and a caller frame |
| GETRGB | `GETCOLORRGB`, `GETCOLORBANKRGB` (pascal) | E (VGA DAC ports 3C7h/3C9h) | `game/u8/getrgb.cpp` (`plat_video_get_palette`) | no as it stands: needs an I/O hook with a DAC model and a platform stub in the host |
| SETRGB | `SETCOLORRGB`, `SETCOLORBANKRGB` (pascal) | E (ports 3C8h/3C9h) | `game/u8/setrgb.cpp` | no, as GETRGB |
| FILEUTIL | `fileerr` (data), `file_attribs`, `file_exists` | E (`int 21h`) | `game/u8/fileutil.cpp` | no: DOS calls |
| OPENFILE | `OpenFile`, `CloseFile` | E | `game/u8/openfile.cpp` | no |
| RCFILE | `SafeCreateFile` | E | `game/u8/rcfile.cpp` | no |
| ROFILE | `SafeOpenFile` | E | `game/u8/rofile.cpp` | no |
| READFILE | `ReadFile`, `_FileBytesTransferred` (data) | E | `game/u8/readfile.cpp` | no |
| SEEKFILE | `SeekFile` | E | `game/u8/seekfile.cpp` | no |
| WRITFILE | `WriteFile` | E | `game/u8/writfile.cpp` | no |
| DAC | `DACBuffer` (data), `DAC_IsPaused`, `DGTL_init`, `DGTL_shutdown`, `DGTL_channel_volume`, `DGTL_channel_rate`, `DGTL_play`, `DGTL_stop`, `DGTL_play_ambient`, `DGTL_release`, `DGTL_set_voice`, `DRV_UpdateHardware` | E/A: the channel setters and the mixer (`DRV_UpdateHardware` filling `DACBuffer`) are arithmetic on the module's data; init and the callbacks reach SBDAC and the driver | `game/u8/dac.cpp` | partly: the channel routines and the mixer with the module's DGROUP data declared, if the callback (`digital_call_back`) is not reached; the rest no |
| SBDAC | `_mondo`, `_DAC_update`, `_DAC_AreYouHungry`, `_DAC_Init`, `_DAC_Deinit`, `_DAC_Pause`, `_DAC_UnPause`, `_DAC_Output` | E (calls SB.ASM, `cli`) | `game/u8/sbdac.cpp` (replaced: `plat_pcm_queue`) | no |
| INTERUPT | `setInterrupt`, `getInterrupt`, `disableInterrupt`, `enableInterrupt`, `sendEoi` | E (PIC ports, `int 21h`) | `game/u8/interupt.cpp` (replaced: emulated mask) | no |
| NEWHOOK | `_mouseHook`, `_mouseActive`, `_fakeStackOverflowFlag`, `_fakeStack` (data) | E (mouse driver callback, stack switch) | `game/u8/newhook.cpp` (replaced) | no |
| GETREGS | `getRegisters` | F (`sgdt`/`sldt`/`sidt`) | none | no |
| SETREGS | `_getSetRegsCodeInfo` | F | none | no |
| REDIRECT | `_getIntJumpTable`, `_getPatchPosition` | F (interrupt redirection) | none | no |
| SMEMCPY | `superMemCopy` | F | none | no |
| SB | 13 routines (`sbinit`, `sbdetect`, `sbstartdma`, ...) | F/E (Sound Blaster DSP and DMA) | none | no |

## Counts

| Family | Modules | Public names | done | yes | partly | no |
| --- | --- | --- | --- | --- | --- | --- |
| Draw | 16 | 21 | 21 | 0 | 0 | 0 |
| World | 5 | 40 (1 data) | 0 | 1 | 4 modules (≈ 34 names) | MOTCHECK, and the calling routines of the partly modules |
| Mouse and misc | 29 | 77 (6 data) | 5 | 9 (MS* 8, VIEWFILE 1) | DAC (some of its 11 routines) | the rest: the file modules (11 names), SBDAC, INTERUPT, NEWHOOK, GETRGB/SETRGB, CALLDTOR, and the 18 F names |

By class (modules, 50 in all): A 1 (RANDINT); B 1 (COLLIDE); C 25 (draw 16, MS* 8,
VIEWFILE); D 5 (AREAFIND, MOTCHECK, DLASM, CACHENOD, CALLDTOR); E 13 (GETRGB, SETRGB,
FILEUTIL, OPENFILE, RCFILE, ROFILE, READFILE, SEEKFILE, WRITFILE, DAC, SBDAC, INTERUPT,
NEWHOOK; DAC is partly arithmetic); F 5 (GETREGS, SETREGS, REDIRECT, SMEMCPY, SB).

Out of reach as the harness stands: routines that call out (MOTCHECK, CALLDTOR, the calling
routines of AREAFIND and DLASM): need call stubs; the cache list routines over a realistic
block: need segments over 64K; I/O and DOS (GETRGB, SETRGB, the file modules, SBDAC,
INTERUPT, NEWHOOK, most of DAC): need device models, and for the file modules the sessions
already cover the port's `plat_file` path; no counterpart (F): nothing to compare.

## Found so far

- **RandInt** (`RANDINT.ASM`, port `game/u8/randint.cpp`): the assembly ends with
  `inc cx` / `adc ax, 0`. INC sets no carry, so ADC adds the carry of the preceding
  `add ax, bx` (bit 32 of seed·10003h, which should be dropped) and loses the carry of the +1.
  The port computes `seed * 0x10003 + 1`, as the module's comment says; about half of all
  steps differ (high word one less in the port), and the sequences part from there. The port
  needs, in place of `seed = seed * 0x10003UL + 1;`:

  ```c++
  uint32_t t = seed * 3;                                   // 3 * seed (the add/rcl/adc chain)
  uint32_t h = (t >> 16) + (uint16_t)seed;                 // add ax, bx; its carry is bit 16
  seed = ((uint32_t)(uint16_t)(h + (h >> 16)) << 16)       // adc ax, 0 adds that carry
         | (uint16_t)(t + 1);                              // inc cx: no carry out of the low word
  ```

  (the formula of `harness.randint_step_dos`, checked against an instruction-level model of
  the routine on 300 000 seeds and against Unicorn on the targets' cases; the review found it
  exact on all 2^32 seeds; `selftest.py --port-variants` builds the host with it and RandInt,
  Ultima5Random and PseudoRandom then pass with nothing accepted). While the port has the old
  formula (probed at start-up) the target accepts the difference only where both sides match
  these models; with the fix linked, the acceptance switches off by itself.

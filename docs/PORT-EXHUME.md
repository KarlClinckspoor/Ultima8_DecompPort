# The native port on Exhume: the plan and where it stands

Started 2026-12-11. The port is rebuilt from `source/`, the decompiled C++ that rebuilds `U8.EXE`
byte for byte, the way the Ultima VI, Savage Empire and Martian Dreams ports and Underworld
Exhumed were built: one tree, two builds, and every session replayed in DOS and in the port with
equal state at every checkpoint. The earlier port in `ultima8-portable/` is a separate C++ copy of
the game; it stays as it is, and its platform layer and its C++ for the assembly modules are a
source to take from, not the starting point.

## Exhume

[Exhume](https://github.com/abedegno/Exhume) is a submodule at `exhume/`, from Karl's fork
(KarlClinckspoor/Exhume), branch `u8-pharlap`. Its commit is the pin. The branch is the
upstream master (7d859c1: the replay changes made for Ultima VI, `RP_FAR_STORAGE`, `RP_START`,
`[replay] build`, `dos_env`, `rp_exec` and the rest, and the `borland-tc20` profile) with what
Ultima VIII needs on top, each a default that keeps the code before it, for the upstream PR:

- `RP_IVT_PTR()` and `RP_VGA_SEG` in replay.c: the vector table and the VGA window, which under
  Phar Lap 286 are selectors the game maps, not real mode's segments 0 and A000h;
- C linkage for the hooks in portable.h when the game is C++ (Borland's `-P`), since replay.c
  is C.

The port takes from it, as the Ultima VI ports do:

- `runtime/include/portable.h`, staged beside `source/`'s headers in the DOS build, its hooks
  the original tokens there (the gate proves they cost no byte);
- `runtime/replay/replay.c`, compiled by the replay DOS build and by the port;
- `tools/replay.py` and `tools/golden.py`: recording, replaying, comparing and goldens.

`build.py` stays the gate: `build.py --borland ... --pharlap ... --libs ... --original <U8.EXE>`
compares the rebuilt U8.EXE with the shipped one part by part. On master it prints
`identical: 289 of 291 parts`: the build stamp in data/seg_148 (9 bytes) and the debug data
differ, and nothing else. A change to `source/` keeps that report as it is, the debug data's size
aside (a renamed type changes only the mangled names there). Exhume has no profile for Borland C++ 3.1 under Phar Lap 286, so its own build and
gate do not apply here.

## What is different from the other Exhume ports

- **C++.** Every source compiles with `-P`. Exhume's `portcheck.py` compiles C only, so
  `tools/portmeasure.py` does its measurement for C++.
- **Protected mode.** U8.EXE runs under Phar Lap's 286 DOS extender: far pointers hold selectors,
  not paragraphs, memory comes from the Phar Lap API (`DosAllocSeg`, `DosMapLinSeg`,
  `DosAllocRealSeg` ...), and interrupts go through its handlers (`REGS_BINT`, `PIHANDLER`).
  Exhume's runtime has a paragraph map for real-mode programs; this port needs a selector table
  in its place, and a Phar Lap layer.
- **Size.** 230 modules linked into U8.EXE, 52 of them assembly.

## Measurement (2026-12-11)

`python3 tools/portmeasure.py` compiles every source of `source/` for a 64-bit Linux host with
clang, unchanged:

| | |
| --- | --- |
| Sources | 182 (C++ and C, not the usecode) |
| Compile as they are | 28 |
| Distinct errors | 898 |

| Errors | What |
| ---: | --- |
| 229 | C++ rules Borland C++ 3.1 did not apply: a jump past an initialisation in a `switch`, casts used as lvalues, pointer conversions |
| 190 | registers (`_AX` ...) and `asm` statements |
| 186 | far pointers and segments (`MK_FP`, `FP_SEG`, `FP_OFF`) |
| 129 | names the sources take from headers that have no stand-in yet |
| 65 | the Phar Lap API |
| 45 | Borland's library (`random`, `find_t`, `unlink` ...) |
| 32 | knock-on errors after an `asm` statement |
| 6 | `operator new` declared with a 16-bit `size_t` |
| 16 | other |

The link's unresolved names come once the sources compile: the 52 assembly modules' entry
points (23 of them already compared with the original by `ultima8-portable/tests/asm_diff.py`),
Borland's library and the Phar Lap API.

## Steps

1. The submodule and this measurement. *Done.*
2. Make `source/` compile for the host, each change the original tokens under Borland
   (`portable.h`'s way, through `source/`'s own `hookgame.h`), with `build.py`'s gate after each
   module: types and widths first, then far pointers, registers and the C++ rules. *Done for
   compiling* (below); the widths and layout pass of Exhume's "Writing for both builds" is still
   to do, with the link.
3. The replay DOS build: hooks at every input in `source/` (keys, mouse, timer, file times, disk
   free, the music driver's read-backs), Exhume's `replay.c` linked in, and the first sessions
   recorded in DOSBox-X from a new game.
4. The port links: a selector table and the Phar Lap layer, Borland's library, the assembly
   modules in C (each compared with the original in Unicorn), and the platform layer. Run as far
   as Devon's opening talk.
5. The port replays the DOS sessions with every dump identical to DOS; goldens for CI.

## Step 2: every source compiles for the host (2026-12-11)

`python3 tools/portmeasure.py` now reports all 171 sources that are not DOS-only compiling for
the host with no error, and the gate shows the DOS build as it was on master after every change.
What it took:

- **The portability layer for C++.** `port/u8compat.h` is Exhume's `compat.h` with what C++
  needs on top: the library calls that are also method names (`read`, `write`, `open`, `close`,
  `unlink`, `rename`, `exit`) renamed with object-like macros; Borland's C++ `random`, `abs`, and
  no `max` or `min`; the Borland names Exhume's stand-in headers lack (conio's screen calls,
  `find_t`, `chsize`, `ctrlbrk` ...); and the void `main`, renamed `u8_void_main` and called by
  `port/u8main.cpp`, the `PORT_GAME_MAIN` Exhume's runtime runs. `port/include` has stand-ins for
  Phar Lap's `phapi.h` and for `process.h` and `direct.h`.
- **`portable.h` in the DOS build.** `build.py` stages Exhume's `runtime/include/portable.h` as
  `SRC\EXHUME\PORTABLE.H`; `source/U8/PORTCPP.H` includes it, and adds the macros C++ needed,
  each the original tokens under Borland: `TEMP_REF` (a temporary bound to a reference),
  `VA_FROM` (a `va_list` taken from a parameter's address), `FETCH` (a cast used as an lvalue to
  step through usecode), `CASE_SCOPE` (a block around a `case` whose locals another case jumps
  past), `INTS_SAVE_OFF` and the other interrupt-flag macros, and `FRAME_PUSH` and `FRAME_POP`
  (the machine stack used as a stack of words).
- **Source changes the gate proves free.** Reference parameters made `const` where temporaries
  are passed; `operator new(size_t)`; enum casts; loop counters used after their loop declared
  before it; a far pointer's offset kept in a 16-bit integer written `FP_OFF`.
- **DOS-only files.** Eleven sources are the DOS machine itself: Phar Lap's descriptors and
  selectors (`DOSFIX32`, `DEXT286`), the protected-mode heap, the BIOS timer, the PIT, the mouse
  driver, the VGA mode switch, the interrupt chain and the hardware checks. Each says
  `port: dos-only` in its header, as Exhume's `portcheck.py` reads it; the port replaces them in
  `port/`, and `portmeasure.py` lists them instead of compiling them.
- **Host versions of inline assembly.** The BIOS, DOS and port I/O the game's C++ does in inline
  assembly has a host version beside it under `#ifdef __TURBOC__`, as Underworld Exhumed's
  sources do: the same register loads through `compat.h`'s register file and `geninterrupt`, and
  `outportb`, so the runtime sees the calls DOS saw. Where DOS read arguments off its own stack
  frame (`List::constructList`, `NewGump::registerHotKeys`, `getRomFontPtr`), the host reads them
  as parameters.

Still open before the link: Exhume's C runtime declares its functions with C linkage and has no
`extern "C"` for C++ callers, so the link needs that settled; the widths pass (`unsigned` and
`int` are 16 bits in DOS); and the host warnings, which `portmeasure.py` does not count yet.


## Step 3: the replay build (in progress, 2026-12-11)

The hooks, `RPGAME.H`, `RPDUMP.C` and `build.py --replay` are in, and the DOS build is unchanged.
`U8RP.EXE` runs in DOSBox-X: a short session into a new game records, and its replays are
byte-identical. There are no kept recordings yet. `docs/HANDOFF-EXHUME.md` has the details and the
next steps.

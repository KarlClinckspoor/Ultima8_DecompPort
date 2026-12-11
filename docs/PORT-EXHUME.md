# The native port on Exhume: the plan and where it stands

Started 2026-12-11. The port is rebuilt from `source/`, the decompiled C++ that rebuilds `U8.EXE`
byte for byte, the way the Ultima VI, Savage Empire and Martian Dreams ports and Underworld
Exhumed were built: one tree, two builds, and every session replayed in DOS and in the port with
equal state at every checkpoint. The earlier port in `ultima8-portable/` is a separate C++ copy of
the game; it stays as it is, and its platform layer and its C++ for the assembly modules are a
source to take from, not the starting point.

## Exhume

[Exhume](https://github.com/abedegno/Exhume) is a submodule at `exhume/`, at the upstream master.
Its commit is the pin. That master has the replay changes made for Ultima VI (`RP_FAR_STORAGE`,
`RP_START`, `[replay] build`, `dos_env`, `rp_exec` and the rest) and the `borland-tc20` profile.
The port takes from it, as the Ultima VI ports do:

- `runtime/include/portable.h`, staged beside `source/`'s headers in the DOS build, its hooks
  the original tokens there (the gate proves they cost no byte);
- `runtime/replay/replay.c`, compiled by the replay DOS build and by the port;
- `tools/replay.py` and `tools/golden.py`: recording, replaying, comparing and goldens.

`build.py` stays the gate: `build.py --release gog --original <GOG U8.EXE>` must print
`GATE PASS`. Exhume has no profile for Borland C++ 3.1 under Phar Lap 286, so its own build and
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
   module: types and widths first, then far pointers, registers and the C++ rules.
3. The replay DOS build: hooks at every input in `source/` (keys, mouse, timer, file times, disk
   free, the music driver's read-backs), Exhume's `replay.c` linked in, and the first sessions
   recorded in DOSBox-X from a new game.
4. The port links: a selector table and the Phar Lap layer, Borland's library, the assembly
   modules in C (each compared with the original in Unicorn), and the platform layer. Run as far
   as Devon's opening talk.
5. The port replays the DOS sessions with every dump identical to DOS; goldens for CI.

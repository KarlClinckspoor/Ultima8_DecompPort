# Handoff: the U8 port on Exhume (2026-12-11)

Where the restart of the port on Exhume stands, for whoever picks it up. The plan and the
measurements are in `docs/PORT-EXHUME.md`; this note is what is done, what is built but not yet
run, and what comes next.

## Next session: the first kept session

**Goal.** One recording, from a new game through Devon's opening talk, kept in the repository, which
replays twice in DOS with equal dumps through Exhume's own `tools/replay.py`.

**Start here.**

```sh
cd /home/karl/Documents/Claude/U8/Ultima8_Decomp
git fetch && git worktree add ../exhume-port exhume-port
cd ../exhume-port && git submodule update --init
```

The build inputs are in `U8/zips/u8-build-kit.zip` (unzip it outside any clone; its README has the
command). `python3 build.py --replay ...` takes two minutes and writes `U8RP.EXE` and the
`UNKCOFF.DAT` that goes with it.

**Tools on Karl's machine, not in the repository:** `U8/tools/u8rp/` (the build in `bin/` is that of
commit 481c6de):

| File | What it does |
| --- | --- |
| `u8rp.sh play NAME` | a DOSBox-X window to play in by hand; Shift-F9 ends the recording. **Not tried yet** |
| `u8rp.sh record NAME "KEYS"` | headless, the keys typed by `keyfeed.py`, counted in the game's polls |
| `u8rp.sh replay NAME REC` | headless replay; `FULL=lo,hi` (hex clock range) adds screens to the periodic dumps |
| `keyfeed.py` | Ultima VI's, with the key name `stop` (Shift-F9) added |
| `dumpdiff.py A B [x]` | two `STATE.OUT`s by checkpoint and section; `x` lists the items that differ |
| `screens.py STATE PNG` | the last six screens of a dump |
| `nedis.py`, `trap.py` | disassemble a code segment with the map's names; the trap that found the crash |
| `devon-start.rec` | the 2026-12-11 session: it ends at Devon's first question, unanswered |

`devon-start.rec` was made with the keys `esc/200 esc/2000 esc/3000 esc/3000 K/3000 a/300 r/300
l/300 enter/300 stop/3000` and replays in about a minute. The game's clock ends at 3419.

**What to do.**

1. **Record it by hand** (`u8rp.sh play devon`): skip the intro, new game, a name, answer Devon to
   the end of the talk, walk a few steps, Shift-F9. By hand because the answers are mouse only
   (`InputElementGump::commandMouseLeft`, `BARK.C`) and `keyfeed.py` types only keys. It is the
   first test of the mouse hook with real input, so look at the pointer, clicks, and holding a
   button to walk. If sessions have to be remade by script later, `keyfeed.py` needs a second hook,
   int 33h AX=3, which the replay build calls once a poll.
2. **Replay it twice** at different `CYC`, and compare with `dumpdiff.py`: nothing may differ.
   The recording's own dump differs only as "First runs" below says.
3. **Put it in the repository**: `tests/replay/devon.rec`, and a `[replay]` section in `exhume.toml`
   after Ultima VI's (`u6-decompiled/exhume.toml`): `magic = "U8RP"`, `exe_name = "U8RP.EXE"`,
   `data`, `data_skip`, `dosbox_conf` (the settings in `u8rp.sh`), `keystate_len = 1`, and `build`
   naming `build.py --replay`. Run `tools/repocheck.py` before the commit.
4. **Two gaps to close for `exhume/tools/replay.py`.** It stages the game's folder and the program,
   and knows nothing of `UNKCOFF.DAT` (`--stage DIR`, with `DIR/USECODE/UNKCOFF.DAT`, may be
   enough). And `build` must leave `<work>/U8RP.EXE`, so give `build.py` that folder as `--out`.
   Neither has been tried.
5. **Decide on `mapNum`** (see "First runs"): set it to 0 under `HOOKED` in `GLOB.C`, or mask it.
   Setting it is simpler, as the port would have to agree byte for byte with whatever is masked.

**Then:** the upstream PR for Exhume's two bindings, now that they are proven in use (Karl opens
it), and step 4 below, the native Phar Lap layer, which has not been started anywhere.

**Open:** PR #10's description still says `U8RP.EXE` has not been run. `portmeasure.py` needs
`clang++`, which Karl's machine does not have, so the host compile was not rechecked after 481c6de
(which changed only a flags comment in `source/`).

## Where things are

- **Branch** `exhume-port` of this repository, draft PR #10, started from `master`. `master`,
  the old `equiv/*` branches and PRs #8 and #9 were left as they were.
- **Exhume** is the submodule `exhume/`: Karl's fork `KarlClinckspoor/Exhume`, branch
  `u8-pharlap`, which is upstream master (7d859c1) plus one commit (46c0047):
  - `runtime/replay/replay.c`: two optional bindings, `RP_IVT_PTR()` and `RP_VGA_SEG`, for
    Phar Lap 286's protected mode, where selector 0 faults and A000h needs a selector of its own.
    Each defaults to the code before it (`MK_FP(0, 0)`, `0xA000`); `gcc -E` of `replay.c` is the
    same as upstream's for DOS, DOS with `RP_FAR_STORAGE`, and the host.
  - `runtime/include/portable.h`: `RP_C_BEGIN`/`RP_C_END` around the `rp_*` prototypes and the
    sound hooks, so a C++ game links them with C linkage; empty for C.
  - Upstream PR for these two: not opened (Karl opens it when he likes).
- **Game files** are never in the repository (`python3 tools/repocheck.py` before every commit
  and push; `CLAUDE.md` has the rule). The build needs Borland C++ 3.1, the Phar Lap 286 SDK,
  the link libraries and the shipped `U8.EXE` (Karl's u8-build-kit and game data on Drive).

## Checks to run after any change in `source/`

1. The gate: `python3 build.py --borland ... --pharlap ... --libs ... --original <U8.EXE>`. Its
   `compare.txt` must match `master`'s (289 of 291 parts identical; the two that differ are the
   build date and the debug data, as on `master`). Every hook below passes it: the retail build's
   bytes are unchanged.
2. `python3 tools/portmeasure.py`: 172 sources compile for the host, 0 errors (11 DOS-only files
   listed, not compiled).
3. `python3 tools/repocheck.py`: all checks pass.

## Done

1. Submodule, measurement, plan (`docs/PORT-EXHUME.md`).
2. Every game source compiles for the host with the DOS build unchanged (`docs/PORT-EXHUME.md`,
   "Step 2").
3. (part) **The replay build's hooks and build step** (it runs, records and replays: "First runs"
   below):
   - `source/U8/HOOKGAME.H` explains the design. Ultima 8 gets its inputs from interrupts (the
     PIT runs the real-time processes, `KERNEL.C`'s `realTimeInterruptHandler`; the mouse
     driver calls `NEWHOOK.ASM`'s `mouseHook`), so a replay can only hit the same program points
     if those run at fixed points. In the replay build and the port (`HOOKED`):
     - **Timer**: the PIT handler only counts (`u8RpClock`, `KERNEL.C`'s `rpTickHandler`), which
       is `GAME_TIME()`'s clock. `Kernel::rpPump` runs the timer's work once for every tick
       counted since the last pump, the way the interrupt did (`processBlank` 0, so
       `doProcesses`' deferral of non-safe processes still happens). Pumps: between two
       processes in `doProcesses`, and in every loop that waits on the clock (`Kernel::execute`,
       `SYSTIMER.C`'s wait, `WORLD.C`'s five-second wait, `DISPATCH.C`'s playback wait).
     - **Keys**: `KEY()` in `Dispatcher::poll` (`DISPATCH.C`) and in `PAGAN.C`'s intro/credits
       skip (`kbhit`/`getch`). `u8RpKeyRead` is a non-blocking BIOS read (0 for none).
     - **Mouse**: no driver callback (`CMOUSE.C` skips `install_mouse_hook` under `REPLAY`).
       `Dispatcher::poll` calls `rpMouse`, which reads `MOUSE()` and `MBUTTONS()` once a poll and
       hands each change to the handlers as `mouseHook` did (event mask 1 moved, 2/4 left
       down/up, 8/10h right down/up; last handler first; `mouseLastX/Y` set).
     - **RECORDED values**: the BIOS shift flags (`CMSELECT.C`'s mouse events, `ANIM.C`'s cheat
       tracker), the day of the week (`CONTGUMP.C`), the mouse driver's answer and button count
       at init (`CMOUSE.C`).
   - `source/U8/RPGAME.H`: the bindings for Exhume's `replay.c`. Magic `U8RP`; stop key
     Shift-F9 (scan 5Ch, unused by the game); RAND is `RANDINT.ASM`'s seed; `RP_SHUTDOWN` runs
     the game's exit systems; dump = TIME, ITEM, NPC, FLAG (from `RPDUMP.C`), then RAND, NULL,
     CNTS, and in a full dump PAL and SCRN (the 320x200 mode-13h frame).
   - `source/U8/RPDUMP.C` (`// replay: only`): the game sections, as pieces of memory, and the
     selectors for the vector table and the VGA.
   - `build.py --replay [--out DIR]`: every module with `-DREPLAY` (TASM `/dREPLAY`), the
     `replay: only` modules and Exhume's `replay.c` (staged as `SRC\EXHUME\REPLAY.C`, compiled
     as C) appended to a copy of `lib/U8.LNK`; writes `U8RP.EXE`, no comparison. It compiles and
     links with no error (236 modules, 1,139,808 bytes); `replay.c` gives three harmless warnings (two always-false conditions, one unused variable).

## First runs (2026-12-11)

Headless DOSBox-X 2026.01.02: `machine=svga_s3`, `memsize=16`, `core=normal`, `cputype=386`, fixed
cycles, `sbtype=none`, keys from Ultima VI's `keyfeed.py` (mode `bios`, with Shift-F9, 5C00h, added
to its key names).

To run it: copy the game folder, put `U8RP.EXE` in it, and put the `UNKCOFF.DAT` that
`build.py --replay` writes beside it into the copy's `USECODE`.

- **No more than 149 segments.** The extender refuses an image with more segments than the shipped
  one ("Fatal error 286.2250: Load program failed -- Bad .EXE file"). The replay-only modules
  therefore go into `KERNEL_TEXT` (`-zC`), and `build.py` stops if a build has more.
- **`USECODE\UNKCOFF.DAT` belongs to one build of the program.** It holds the addresses of the 256
  functions usecode calls by number. The shipped file holds the shipped `U8.EXE`'s; with it, the
  replay build's usecode called `Kernel::resetRef` at its old address, inside `getProcess`, and a
  new game ended in a general protection fault. `build.py --replay` writes the table for its own
  link map from the names in `ultima8-portable/tools/data/intrinsics.txt`; from the retail build's
  map the same code gives the shipped file, byte for byte.
- **Result.** A session (skip the intro, new game, type a name, about 18 checkpoints) records, and
  two replays of it, at 60000 and 40000 cycles, give byte-identical `STATE.OUT`s.
- **The recording's own `STATE.OUT` differs from its replays' in two places**, neither from the
  replay. `NULL`: the interrupt vectors, as the key feeder is resident only while recording.
  `ITEM`: `mapNumArray` of 340 items, because `GlobExpander::expand` (`GLOB.C`) never sets `mapNum`
  in the records it makes, so a glob's items get whatever the heap held. To be masked, or set to 0
  under `HOOKED`, before DOS is compared with the port.
- A session that faults loses the end of `RECORD.OUT` (it is written in chunks), so it cannot be
  replayed up to the fault.

## Not done yet: next steps, in order

1. **Run `U8RP.EXE` in DOSBox-X.** *Done*, with the sound card off; see "First runs" below. Still
   to watch for: a busy-wait on a real-time value that has no pump would hang (the four known ones
   are pumped), and the `DOS_ONLY` sound IRQ (DSFXMAN) still runs asynchronously, so record first
   sessions without it (DOSBox-X `sbtype=none`, or `U8.INI` without digital sound).
2. **The first kept session.** This is the next thing to do; see "Next session" below.
3. **Replay each session twice in DOS** and compare the `STATE.OUT`s (`tools/replay.py compare
   --same-build`). Mask what differs by design, find what differs by accident.
4. **Step 4, the native link** (`docs/PORT-EXHUME.md`): the port's `rpport.h` (the same
   bindings for the host), the Phar Lap layer and selector table, Borland's library, the 11
   DOS-only files in `port/`, the assembly modules in C checked in Unicorn (PR #4's harness on
   `master`). The NPC section must be written in Borland's 49-byte layout field by field on the
   host (`RPDUMP.C` checks the size only under Borland).
5. **Step 5**: the port replays the DOS sessions with every dump identical; goldens for CI.

## Known loose ends

- Not hooked yet, and not needed for the first sessions: file dates (`FileSpec::getDate`,
  `BaseFile::getTime`, used for save ordering), `findfirst` in `FILESPEC.C`/`FEXIST`, disk free,
  the music driver's XMI reads (`AMUSIC.CPP`), and the debug/cheat key reads (`ANIM.C`'s
  `waitForKey`, `WORLD.C`'s test screen, `DEBUGUMP.C`, `UPROCESS.C`, `YAMM.C`), which normal
  play never reaches.
- `replay.c`'s trace (`UWRPTRACE`) reads its caller's CS:IP through `(unsigned *)_BP`, which in
  the large model goes through DS, not SS; if U8's stack segment differs from DS the trace's
  caller addresses will be wrong. Only matters when tracing; not checked.
- `KERNEL.C`'s `rpPump` sends an EOI as the interrupt did (`processBlank` 0); with no interrupt
  in service the PIC ignores a non-specific EOI, so this is harmless, but it is a place to look
  if IRQs misbehave.
- The old DOS equivalence work (`equiv/*`, PR #9, `ultima8-portable/`) used its own recorder and
  DOSBox-X runner; worth reading for the DOSBox-X settings that ran U8 (S3 SVGA, 16 MB, EMS/XMS,
  normal core, 386).

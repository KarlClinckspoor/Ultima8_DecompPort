# Ultima 8 port: proving it matches DOS (plan)

Proposal, 2026-11-11. Based on a read of Underworld Exhumed (`abedegno/underworld-exhumed`, its
`docs/PORT.md`, and `exhume/docs/port.md`, "Verifying a port") and of `Ultima8_DecompPort` at
release 0.4.0. Nothing here is built yet.

## 1. How Underworld Exhumed proves its ports

Its claim is narrow and checkable: "N recorded sessions run identically in DOS and in the port,
on every OS, on every push". It rests on six layers.

| Layer | What it does |
| --- | --- |
| Byte-exact gate | The same C that the port compiles also rebuilds `UW.EXE`/`UW2.EXE` byte for byte. Every portability macro is the original tokens under Turbo C, so the gate proves the macros cost nothing. |
| Hooks at the program's boundary | Every read from the outside world goes through a macro: game clock, key, mouse, buttons, joystick, wall time, `srand`, plus `CHECKPOINT(n)`. A recording is those values, in order, one stream per kind. |
| A replay DOS build | The same sources with `-DREPLAY` and a recorder module linked in. It records and replays in DOS, and dumps state at checkpoints. The port compiles the same recorder. |
| State comparison | At each checkpoint both builds write the state in sections (player, level, frame buffer, rand seed, video memory...). Sections are compared byte for byte, with config masks for machinery (interrupt stacks, string junk) and segment words normalised to "block n". |
| Goldens | Each session is replayed in DOS **twice**, the two runs must be identical, and per-checkpoint digests plus PNG screens are committed. The port is then checked against the goldens alone (20 to 30 s), on Linux, macOS and Windows. Saved games must match byte for byte. A mismatch is a port bug: the golden is never edited. |
| Beyond the sessions | Single routines fuzzed against the original bytes in Unicorn; sound drivers compared write for write with the real `.ADV` files; a coverage report listing what no session reaches; UBSan and uninitialised-local builds; the black box for players' sessions. |

Sound gets special care: every value the game reads back from a driver is a recorded stream, and
code that ran from the timer interrupt is run at clock reads instead, so it is a function of the
clock alone.

## 2. Where the Ultima 8 port stands

Already there:

- `build.py` rebuilds `U8.EXE` and compares it with the shipped file.
- Everything from outside reaches the port through `platform/plat.h`, and
  `platform/matoya/record.c` records it (`SESSION.U8R`: pumps, events, values, checkpoints).
- `--replay` with exit codes, a state digest once a game second (`game/port/digest.cpp`),
  `--shots`, scripted runs (`U8_TEST_INPUT`), the black box.

Missing: any DOS-side reference. Today's replay proves "the port still does what the port did",
not "the port does what DOS does".

Differences from Underworld Exhumed that shape the plan:

1. **Two source trees.** `source/` (Borland, DOS) and `ultima8-portable/game/` (converted
   `.cpp`). Hooks must sit at matching points in both; nothing proves that automatically.
2. **Interrupt-driven real time.** In DOS the kernel's real-time processes (`BiosTimer`,
   `SysTimer`, `Animation`, `DsfxMan`, `AMusic`, flic player) run from the PIT interrupt at
   arbitrary instructions. The port runs them in `plat_pump`.
3. **C++ objects.** Process objects differ in layout between 16-bit and 64-bit, so raw memory
   cannot be compared: the dump has to be semantic.
4. **286 protected mode (Phar Lap).** Selectors instead of segments; Unicorn fuzzing needs
   descriptor tables set up.
5. **Sound is new code.** `xmidi.cpp`/`xmiopl.cpp`/`xmimt32.cpp` replace `AILXMI.DLL`.

## 3. The plan

### Phase 0: toolchain and a spike (days)

- DOS toolchain where the work runs: Borland C++ 3.1, Phar Lap 286 SDK 3.0, DOSBox-X, the
  original `U8.EXE`. `build.py` must pass there first.
- Spike: add one harmless hook macro to `KERNEL.C`, confirm the gate still passes; build once
  with `-DREPLAY` and a stub module in `U8.LNK`, confirm it runs headless in DOSBox-X and can
  write a file at exit. This settles whether the Phar Lap link takes an extra module cleanly.

### Phase 1: hooks in `source/`, gate-proven (about a week)

A new `source/U8/RPHOOK.H`. Without `REPLAY` each macro is exactly the original tokens.

| Hook | DOS site | Port counterpart |
| --- | --- | --- |
| `RP_TICKS()` | `Kernel` pending-interrupt check, `BiosTimer::interruptHandler` | pump clock steps |
| `RP_KEY()`, `RP_SHIFT()` | BIOS key reads | `plat_key_available/get`, modifiers |
| `RP_MOUSE()` | `NEWHOOK.ASM` event hook, int 33h in `GRAVITY.C`/`TEXTGUMP.C` | mouse events in the pump |
| `RP_PCM()` | `SBDAC.ASM` "hungry"/DMA position | `plat_pcm_pending` |
| `RP_MUSIC()` | status reads from AILXMI in `AMUSIC.CPP` | recorded value |
| `RP_VALUE(tag)` | file times, `_dos_findfirst` order, date, free disk | `record_value` |
| `RP_CHECKPOINT()` | once per game second, and at saves | `plat_set_state_digest` point |

Use the port's existing stream tags and the `.U8R` format, so one recording serves both builds.

**Interrupt deferral** (the one deliberate difference from retail). Under `REPLAY` the PIT and
mouse handlers only count and queue; the kernel runs the real-time executor at fixed points,
using the `interruptPending`/`processBlank` path the original already has. Those points must be
the same places the port calls `plat_pump`/`plat_yield`. Deliverable: a table of pump sites,
DOS file:function against port file:function, checked by a script that counts hook calls per
site in both builds on the same recording.

### Phase 2: recorder and state dump, both builds (1 to 2 weeks)

- `source/U8/REPLAY.C` (16-bit, large model): reads `SESSION.U8R`, serves the hooks, writes
  `STATE.OUT`. The port already has the reader.
- **Sectioned semantic dump**, same writer logic in both trees, replacing the single 64-bit
  digest:
  - `SEED`: both generators
  - `ITEM`: the item arrays (already digested), plus extended/contents data
  - `NPC`: the 49-byte `NpcData` records
  - `FLAG`: global flags
  - `PROC`: process list as (pid, class id, flags, state, wait target), no pointers
  - `UCODE`: usecode process stacks with far pointers normalised to (block, offset)
  - `TIME`: system timer, game time, animation clock
  - `CAM`/`MAP`: camera, current map, egg state
  - `SCR`: the 320x200 frame and the DAC palette (full checkpoints only)
  - `CALLS`: calls per stream so far
- **Saved games**: every section whose layout is the same in both builds compared byte for
  byte; `KERNEL.DAT` compared through the `PROC` view.
- A compare tool that names the first checkpoint and section that differ and writes DOS's
  screen, the port's and the difference side by side.

### Phase 3: goldens and sessions (1 to 2 weeks, mostly divergence hunting)

- **Record in the port, replay in DOS.** Underworld Exhumed records in DOS because it had to;
  here the port's recorder exists and a DOS replay needs no live input. So existing black-box
  recordings and scripted runs become DOS tests. Logically it is the same proof: one input
  stream, two builds, equal state. Add DOS-side recording later for sessions that should
  originate in DOS.
- `tools/u8golden.py make SESSION`: DOSBox-X headless, fixed cycles, turbo; replay twice;
  require identical dumps; write per-checkpoint section digests, PNGs, and SHA-256 of the
  recording, the stage and the replay build. No game data committed.
- `tools/u8golden.py verify`: port only, in parallel, against the goldens.
- First sessions, short and chained by saved game: intro and new game; Devon's conversation;
  walk, run, jump, climb; combat; a spell of each school; inventory and containers; save and
  load; a map change; death; the ending from a setup save.
- Expect the first runs to diverge. Each divergence is one of: a port bug (fix it), an
  uninitialised read in the original (two DOS replays differ: pin it with a `STACK_JUNK`-style
  macro), or a pump-site mismatch (fix the table). All port enhancements off.

### Phase 4: what sessions do not reach (2 to 3 weeks, optional but where the rigour is)

- **Assembly modules.** About 50 `.ASM` files were rewritten as C++ (`SKIPDRAW`, `SCALE`,
  `COLLIDE`, `AREAFIND`, `MOTCHECK`, the `MS*` mouse-direction and `SD*` draw routines).
  Fuzz each against its bytes from `U8.EXE` in Unicorn with a small GDT for the selectors,
  edge values first, comparing registers and changed memory. Fallback if 286 protected mode
  in Unicorn is awkward: a DOS test harness linked from the same objects, run in DOSBox-X,
  writing outputs for fixed-seed inputs (test vectors).
- **Music.** Capture DOSBox-X's raw OPL and MIDI output for a session with music and compare
  with the port's register writes and MIDI bytes, tick for tick. This replaces their
  Unicorn-run `.ADV` check, since `AILXMI.DLL` is a protected-mode DLL.
- **Coverage.** llvm-cov over all sessions, listing functions and usecode intrinsics nothing
  reaches: the list to record new sessions from.
- **Sanitiser tiers.** UBSan over every session, and `-ftrivial-auto-var-init=pattern` with
  `calloc` switched to a pattern fill, to find reads of unset memory the sessions reach.

### Phase 5: CI and the claim (days)

- `make test` (fast): gate where the toolchain is, port build, every session against its
  golden. Pre-push hook.
- GitHub Actions: goldens verified on Linux and Windows builds, and from the release zip.
  Nightly or manual: goldens regenerated from DOS and required to equal the committed ones.
  That needs the game and Borland in an encrypted private bundle, as they do; otherwise the
  DOS tier stays local.
- README states exactly what is proven: "N recorded sessions identical to DOS on Linux and
  Windows", with the session list and the coverage figure.

## 4. Risks

- **Deferral changes retail timing.** The replay DOS build is DOS's code with the port's
  interrupt points, so races that exist only in retail timing are out of scope. The build with
  hooks off stays byte-identical, which bounds the change to the hook sites.
- **Two trees can drift.** The pump-site table and per-site call counts are the guard.
- **Sound timing in DOSBox.** Their finding: DOSBox ends Sound Blaster transfers 0 to 3 ms
  early. Record the game's reads in DOS and let the port follow the recording under replay.
- **Phar Lap headless.** The shipped game already runs in DOSBox-X from `build.py`; the spike
  confirms the replay build does too.
- **Effort.** Phases 0 to 3 give the headline claim in roughly 3 to 5 weeks of work; phase 4
  roughly doubles it.

## 5. Decisions needed

1. Where the DOS toolchain runs (your machine through the bridge, or copies provided to the
   work session).
2. Hooks on `master` behind the gate (their way, recommended) or on a `replay` branch.
3. Port-recorded sessions first (recommended), or DOS-recorded from the start.
4. Whether phase 4 is in scope now or after the first goldens.

## Sources

- https://github.com/abedegno/underworld-exhumed (README, docs/PORT.md, docs/BUILDING.md)
- https://github.com/abedegno/Exhume (docs/port.md, runtime/replay)
- https://github.com/KarlClinckspoor/Ultima8_DecompPort (BUILD.md, ultima8-portable/PORTING.md, README.md)

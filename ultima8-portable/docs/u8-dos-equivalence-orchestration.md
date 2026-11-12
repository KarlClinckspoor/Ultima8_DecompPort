# Ultima 8 DOS equivalence: orchestration plan

How one Fable session on your PC runs the work in `claude/u8-dos-equivalence-plan.md` (all
five phases in scope) with Opus workers. Read that plan first: this file only says who does
what, in what order, and what "done" means for each piece.

## 1. Before the session starts (you)

| Item | Why |
| --- | --- |
| `Ultima8_DecompPort` checked out, `master` clean and pushed to your fork | workers branch from it |
| Borland C++ 3.1 (`BIN`, `INCLUDE`), Phar Lap 286 SDK 3.0, DOSBox-X, original `U8.EXE` | the gate and every DOS replay |
| A full game folder (GOG) the session may copy | sessions and goldens |
| `python3 build.py` passing, with your paths (`--borland`, `--pharlap`, `--dosbox`, `--original`) | the baseline; nothing starts until it passes |
| The port building and `--replay` working on one black-box recording | the port-side baseline |
| A clone of `abedegno/underworld-exhumed` with `--recursive`, read-only | reference for workers |
| Python packages: `unicorn`, `iced-x86`, `pillow`; `llvm-cov` on PATH | phase 4 |

Write the four toolchain paths into one file, `tools/dos/paths.toml` (untracked), so no worker
guesses them.

## 2. Roles

**Orchestrator (Fable).** Owns the design, the shared contracts, the integration branch and
every merge. Writes each worker's brief, reads each worker's report, runs the gates itself
before merging, and decides when a divergence is a port bug, an original bug or a hook
mismatch. Never delegates: the contracts in section 4, merges, golden acceptance, and
anything that changes what retail DOS code does.

**Workers (Opus), one per work package.** Each runs in its own git worktree on its own branch
(`equiv/<id>-<name>`), from the integration branch `equiv/main`. A worker gets: the brief, the
contracts, the paths file, and the files it may touch. It returns a report: what it changed,
the gate results it ran (commands and output tails), what it could not do, and open questions.
It does not merge, push, or touch files outside its list.

**Reviewer (Opus, fresh context).** For packages marked R, a second worker that has not seen
the work reads the diff against the brief and the contracts and tries to break it. Its findings
go to the orchestrator, not back to the author.

Rules for everyone:

- Push only to `KarlClinckspoor/Ultima8_DecompPort`, never to Kitrinx's repository.
- No game data, Borland files or dumps committed. Goldens hold digests and PNG screens only.
- `source/` changes must leave `build.py`'s comparison passing with `REPLAY` undefined. A
  worker that cannot keep it passing stops and reports.
- A session that differs from its golden is a bug to explain, never a golden to regenerate.
- Each worktree uses its own `out/` and its own copy of the game folder. One DOSBox-X run per
  worktree at a time.

## 3. Gates

| Gate | Command (to be created where marked) | Must hold |
| --- | --- | --- |
| G1 byte-exact | `python3 build.py` | `out/U8.EXE` equals the original as today |
| G2 port builds | CMake Debug and Release, clang and GCC | no new warnings in `game/` |
| G3 port self-replay | `Ultima8 --replay` on the kept recordings | exit 0 |
| G4 replay DOS build | `python3 build.py --replay` (W2) | links, runs headless, exits cleanly |
| G5 DOS determinism | `tools/u8golden.py make` (W6) | two DOS replays identical |
| G6 equivalence | `tools/u8golden.py verify` (W6) | port equals every golden |
| G7 routines | `tools/u8fuzz.py --quick` (W9) | no differing case |

The orchestrator runs G1 to G3 before every merge into `equiv/main`, and G4 to G7 as they
come into being.

## 4. Contracts the orchestrator writes first (wave 0, no workers)

These are the interfaces workers build against in parallel. They go in
`ultima8-portable/docs/EQUIVALENCE.md` on `equiv/main` before any worker starts.

1. **Stream contract.** The `.U8R` streams and tags as `platform/matoya/record.c` has them
   today, with any additions the DOS side needs (PCM and music read-backs), each with its
   width and the rule for when a read happens.
2. **Pump-site table.** Every place the port calls `plat_pump`/`plat_yield`, with the matching
   place in `source/` (file, function, the statement it sits before). Built by reading both
   trees. This is the most important document in the project: a wrong row is a false
   divergence later.
3. **Hook list.** `RPHOOK.H`'s macros: name, the original tokens it stands for, its site, its
   stream. From the plan's phase 1 table, with sites confirmed in the source.
4. **Dump format.** `STATE.OUT`: checkpoint header, sections (`SEED`, `ITEM`, `NPC`, `FLAG`,
   `PROC`, `UCODE`, `TIME`, `CAM`, `MAP`, `SCR`, `CALLS`), the exact fields and byte order of
   each, and how far pointers and pids are normalised. Written so that two people could
   implement it without talking.
5. **Checkpoint rule.** When a checkpoint happens (once per game second, at each save, at the
   end), stated in terms of the game clock so both builds agree.

Also in wave 0: the orchestrator runs the phase 0 spike itself (one no-op hook through G1; a
stub module linked under `-DREPLAY`; a file written from DOSBox-X headless). If the spike
fails, stop and report to you before spending workers.

## 5. Work packages

R = gets an independent reviewer. Deps = must be merged first.

| Id | Package | Deps | R |
| --- | --- | --- | --- |
| W1 | Hooks in `source/` | wave 0 | R |
| W2 | DOS recorder and `build.py --replay` | wave 0 | |
| W3 | Interrupt deferral in the replay build | W1, W2 | R |
| W4 | Dump writer, port side | wave 0 | |
| W5 | Dump writer, DOS side | W2 | R |
| W6 | Golden and verify tools, DOSBox-X runner | wave 0 (format), W2 to run | |
| W7 | Sessions and setup saves | W3, W4, W5, W6 | |
| W8 | Divergence hunting | W7 | |
| W9 | Assembly-module fuzzing | wave 0 | R |
| W10 | Music comparison | W6 | |
| W11 | Coverage and sanitiser tiers | W7 | |
| W12 | CI, private bundle, README claim | W8 | |

### W1. Hooks in `source/`
- **Do:** add `source/U8/RPHOOK.H`; put each macro of the hook list at its site. With `REPLAY`
  undefined every macro is the original tokens.
- **Touch:** `source/**` at listed sites only, `RPHOOK.H`.
- **Done when:** G1 passes; a script (`tools/dos/hooksites.py`) lists every hook site and the
  list equals the contract's.
- **Watch:** `.ASM` sites (`NEWHOOK.ASM`, `SBDAC.ASM`) need TASM conditionals that assemble to
  the same bytes; BCC's flags lines per file must not change.

### W2. DOS recorder and replay build
- **Do:** `source/U8/REPLAY.C` (Borland large model): open `SESSION.U8R`, serve each stream,
  count calls per stream, flush on exit and on fault. `build.py --replay`: `-DREPLAY`, the
  module added to the link, comparison skipped, output `out/U8RP.EXE`.
- **Touch:** `REPLAY.C`, `build.py`, `lib/U8.LNK` handling (a generated copy, not the file).
- **Done when:** G1 still passes without the option; G4 passes; the build replays a recording
  of the intro to its end and reports stream call counts.
- **Watch:** Phar Lap memory limits; file I/O must not go through the hooked routines.

### W3. Interrupt deferral
- **Do:** under `REPLAY`, the PIT and mouse handlers only count and queue; the real-time
  executor and mouse events run at the pump sites of the table, through the kernel's own
  `interruptPending`/`processBlank` path.
- **Touch:** `KERNEL.C`, `BIOSTIME.C`, `INTERUPT.ASM`, `NEWHOOK.ASM`, under `REPLAY` only.
- **Done when:** G1 passes; on one recording, per-site hook call counts in DOS equal the
  port's (`tools/dos/sitecounts.py`, which this package writes).
- **Watch:** this is the one place the replay build departs from retail. The reviewer checks
  that nothing outside `#ifdef REPLAY` moved.

### W4. Dump writer, port side
- **Do:** `game/port/statedump.cpp` writing `STATE.OUT` per the contract; keep the existing
  64-bit digest working for old recordings; `--dump <dir>` option.
- **Done when:** G2, G3; two port replays of one recording give identical dumps on Debug and
  Release, clang and GCC.

### W5. Dump writer, DOS side
- **Do:** the same sections from `source/` structures, in `REPLAY.C` or beside it.
- **Done when:** G4; a dump from DOS parses with W6's reader; field-by-field layout notes
  for every section where the two trees' structures differ.
- **Watch:** the reviewer compares W4 and W5 against the contract independently, since a
  shared misreading would make both agree and both be wrong.

### W6. Golden tools and the DOSBox-X runner
- **Do:** `tools/u8golden.py make|verify|compare`, `tools/dos/run.py` (headless DOSBox-X,
  fixed cycles, turbo, a mounted copy of the game, timeout, exit status). Goldens: per
  checkpoint and section a BLAKE2b digest, PNGs at full checkpoints, SHA-256 of the
  recording, stage and replay build. `compare` names the first differing checkpoint and
  section and writes DOS, port and difference images.
- **Done when:** unit tests on synthetic dumps; `make` on the intro passes G5.

### W7. Sessions
- **Do:** record the plan's session list in the port (scripted where possible, so they can
  be re-recorded), chained by saved game; setup saves for late-game states.
- **Done when:** each session replays in the port (G3) and has been through `make`.
- **Parallel:** one worker per two or three sessions once the first session passes G6.

### W8. Divergence hunting
- **Do:** for each session failing G5 or G6: narrow to the tick and the hook call, classify
  (port bug, original's uninitialised read, pump-site error, dump error), fix or pin, re-run.
- **How it runs:** one worker per failing session, in parallel; each returns a one-page
  finding. The orchestrator classifies and merges. Fixes to `game/` get a regression note
  in `PORT-LESSONS.md`.
- **Done when:** every session passes G5 and G6 on Linux and Windows builds.

### W9. Assembly-module fuzzing (starts in wave 1, independent)
- **Do:** `tools/u8fuzz.py`: load each routine's bytes from `U8.EXE` into Unicorn with
  descriptors for its selectors; run the port's C++ for the same routine in a host linked
  from the port's objects; compare registers and changed memory. Targets file with one entry
  per routine. If protected mode in Unicorn proves impractical within two days, report and
  switch to the DOS-harness fallback.
- **Parallel:** after the harness works on one routine (`RANDINT` first), split targets among
  three workers by family: draw (`SKIPDRAW`, `SCALE`, `SD*`, `VD*`, `CPY*`), world
  (`COLLIDE`, `AREAFIND`, `MOTCHECK`), mouse and misc (`MS*`, `TMR*`, `CACHENOD`).
- **Done when:** G7 passes for every translated module, with each excluded register or byte
  justified in the targets file.

### W10. Music
- **Do:** capture DOSBox-X's raw OPL and MIDI output during a DOS replay of a music session;
  log the port's register writes and MIDI bytes; compare tick for tick.
- **Done when:** a report per device (AdLib, MT-32) with the count compared and every
  difference explained or fixed.

### W11. Coverage and sanitisers
- **Do:** llvm-cov over all sessions and the fuzzing, a page of unreached functions and
  usecode intrinsics; UBSan build over every session; pattern-fill build for unset memory.
- **Done when:** the page exists, and each sanitiser finding is fixed or filed. The unreached
  list feeds new W7 sessions.

### W12. CI and the claim
- **Do:** `make test` and `make test-full`; pre-push hook; Actions workflows for G2, G3, G6
  on Linux and Windows; the encrypted private bundle for the DOS tier if you want it in CI;
  README section stating exactly what is proven, with session count and coverage.
- **Done when:** workflows green on your fork; you approve the README wording.

## 6. Waves

| Wave | Runs in parallel | Ends when |
| --- | --- | --- |
| 0 | orchestrator alone: baseline, spike, contracts | contracts on `equiv/main`, spike passes |
| 1 | W1, W2, W4, W6, W9 (harness) | all merged, G1 to G4 pass |
| 2 | W3, W5, W9 (split in three) | per-site counts match on the intro; DOS dump parses |
| 3 | W7 first session, then W7 split; W10 | first session passes G5 and G6 |
| 4 | W8 (one per failing session), W11 | all sessions pass |
| 5 | W12; final independent review of the whole diff | you sign off |

Checkpoints where the orchestrator stops and reports to you: end of wave 0 (spike result and
contracts), first session through G6 (the proof of concept), end of wave 4 (all sessions),
and before any push or release.

## 7. Worker brief template

```
Package: W<n> <name>          Branch: equiv/w<n>-<name>   Base: equiv/main
Goal: <one paragraph, the outcome>
Read first: docs/EQUIVALENCE.md sections <...>; <files>
You may change: <paths>
You may not change: anything else; never push; never commit game or Borland files
Toolchain: tools/dos/paths.toml
Done means: <gates and artefacts>
Report back: diff summary; each gate's command and last lines of output; what is unverified;
questions. If G1 cannot be kept passing, stop and report.
```

## 8. Kick-off prompt for the Fable session

```
You are orchestrating the Ultima 8 DOS-equivalence work in this repository.
Read claude/u8-dos-equivalence-plan.md and claude/u8-dos-equivalence-orchestration.md
(copies in docs/ if present). Follow the orchestration plan exactly:
1. Verify the baseline (build.py passes; the port builds; --replay works). Stop if not.
2. Create equiv/main from master. Do wave 0 yourself: the spike and the five contracts.
   Report to me and wait.
3. Then run the waves. Use Opus subagents, one per work package, each in its own worktree,
   briefed with the template. Use a fresh Opus reviewer for packages marked R.
4. Run gates G1-G3 yourself before every merge. Never push without asking. Never push to
   Kitrinx's repository.
5. Keep docs/EQUIVALENCE-STATUS.md current: package, branch, state, gate results, open
   questions.
Toolchain paths are in tools/dos/paths.toml.
```

## 9. What can go wrong, and the orchestrator's answer

| Sign | Answer |
| --- | --- |
| Spike fails (Phar Lap link or headless file write) | stop; report options before wave 1 |
| W1 cannot keep G1 at a site | move the hook to the nearest site that can, update the table, tell W3 |
| Two DOS replays differ | W8 treats it first: an unset read or a missed interrupt source |
| DOS and port part at the same tick in every session | suspect the pump-site table or the dump, not the game |
| Unicorn cannot model a routine's selectors | DOS-harness fallback for that family only |
| A worker's report claims a gate without output | rerun the gate; do not merge on a claim |

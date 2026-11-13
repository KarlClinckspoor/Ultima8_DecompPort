# DOS equivalence: status

Kept by the orchestrator. Contracts: `EQUIVALENCE.md`. Last update 2026-11-12.

## Wave 0 (orchestrator): done, waiting for sign-off

| Item | Result |
| --- | --- |
| Baseline G1 | `build.py --release gog`: 290 of 291 parts identical to GOG's `U8.EXE`, debug data aside; `GATE PASS` |
| Baseline G3 | `20261109-071611` replays on a copy of `U8_test\PORTUGUESE`: 360 of 360 checkpoints, exit 0 (existing `build/port2` binary) |
| Baseline G2 | not run: the port was not rebuilt in this worktree |
| Spike: hook through G1 | `RP_PUMP()` in `Kernel::doProcesses` (`RPHOOK.H`): `GATE PASS`, 290 of 291 |
| Spike: stub module under `-DREPLAY` | `build.py --replay` links `REPLAY.C` under Phar Lap; `out/U8RP.EXE`, 1,119,352 bytes |
| Spike: file from headless DOSBox-X | `SPIKE.OUT` written after 2000 pumps; DOSBox-X exit 0 in 7 s |
| Contracts | `EQUIVALENCE.md` revision 1 (stream, pump sites, hooks, dump format, checkpoint rule) |

Finding from the spike: the replay build must end through the game's own `Exit()`
(`MISC\CEXIT.C`). A bare `exit()` from inside the kernel loop gives a general protection fault in
the extender and leaves DOSBox-X hanging.

## Wave 1: merged 2026-11-12

Gates run by the orchestrator on `equiv/main` after the merges: G1 `GATE PASS` and `U8.EXE`
byte-identical to the baseline (debug data included); G2 Release with GCC only; G3 the three
short Portuguese recordings, every checkpoint matching; G4 `U8RP.EXE` links with every `rp_*`
symbol resolved, starts headless and leaves through `Exit()`; G7 `u8fuzz --quick` exit 0.

## Packages

| Id | Package | Branch | State |
| --- | --- | --- | --- |
| W1 | Hooks in `source/` | `equiv/w1-hooks` | merged; reviewed (the review caught debug-data drift, fixed) |
| W2 | DOS recorder, `build.py --replay` | `equiv/w2-recorder` | merged |
| W3 | Interrupt deferral, timer and sound card sites | `equiv/w3-deferral` | wave 2 |
| W4 | Dump writer, port | `equiv/w4-portdump` | merged |
| W5 | Dump writer, DOS | `equiv/w5-dosdump` | wave 2 |
| W6 | Golden tools, DOSBox-X runner | `equiv/w6-golden` | merged |
| W7 | Sessions | | on hold: English recordings wait for the user; a scripted intro is possible |
| W8 | Divergence hunting | | waits for W7 |
| W9 | Assembly fuzzing | `equiv/w9-fuzz` | harness merged; reviewed; targets split in wave 2 |
| W10 | Music | | waits for a first DOS session |
| W11 | Coverage, sanitisers | | waits for W7 |
| W12 | CI, README claim | | waits for W8 |

## Paused 2026-11-13 (at the user's request), in the middle of wave 2

On `equiv/main`: wave 1 (W1, W2, W4, W6, W9 harness), W9a (draw routines), the port dump's
first follow-up, the strict dump validator, contracts up to revision 1.6.

Not merged; each worker was stopped mid-task and can be resumed from its own branch:

| Branch | Where it stopped |
| --- | --- |
| `equiv/w3-deferral` | retail gate passing; replay build and proof run in progress (was writing a speed benchmark) |
| `equiv/w5-dosdump` | first version committed (88ec37b) and reviewed; the review's seven fixes not done |
| `equiv/w4-portdump` | second follow-up committed (bceb4fa: phantoms, no screen after exit, bitfield check); reported passing; the orchestrator's own rebuild and validation was interrupted |
| `equiv/w9b-world` | call stubs working; world routines in progress |
| `equiv/w9c-misc` | its 20,000-case runs passing; quick gate was running; no report yet |

To resume: merge `equiv/w4-portdump` after rebuilding the port and validating a fresh dump;
restart the four stopped workers from their branches.

## Findings so far

1. **Port bug: `RandInt`.** DOS's routine (`RANDINT.ASM`) adds the wrong carry (`inc cx` leaves
   CF alone); the port computes `seed * 10003h + 1`. They differ on half of all seeds and part
   at the 5th call from the initial seed. Fix verified on all 2^32 seeds, **not applied**: it
   retires the kept Portuguese recordings, so it waits for the user.
2. **Port saves are not loadable by DOS.** `Kernel::load` faults on the port's `KERNEL.DAT`
   (retail does too). Sessions cannot start from a port-made save until that is fixed.
3. **Replay speed.** 1.41 billion pumps in a 6-minute recording; DOS wall time unmeasured.
4. **Extender limit:** no more than the retail 149 segments.

## Open questions

1. Apply the `RandInt` fix to the port? (the user's decision)
2. Port save format: make it DOS-loadable (a port fix), or only start DOS sessions from a new game?
3. Contract: `UCOD` stack bytes and item extended data are still revision-2 items.
4. The uncommitted live-view work in the main checkout is not on `equiv/main`.

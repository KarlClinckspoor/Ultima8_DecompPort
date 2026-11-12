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

## Packages

| Id | Package | Branch | State |
| --- | --- | --- | --- |
| W1 | Hooks in `source/` | | not started |
| W2 | DOS recorder, `build.py --replay` | | not started (spike stub and option exist) |
| W3 | Interrupt deferral | | waits for W1, W2 |
| W4 | Dump writer, port | | not started |
| W5 | Dump writer, DOS | | waits for W2 and contract revision 2 |
| W6 | Golden tools, DOSBox-X runner | | not started |
| W7 | Sessions | | on hold: English recordings wait for the user |
| W8 | Divergence hunting | | waits for W7 |
| W9 | Assembly fuzzing | | not started |
| W10 | Music | | waits for W6 |
| W11 | Coverage, sanitisers | | waits for W7 |
| W12 | CI, README claim | | waits for W8 |

## Open questions

1. Contract open points: `EQUIVALENCE.md` section 7 (usecode stack bytes, item extended data, the `[W1]` rows).
2. The kept recordings are Portuguese and have no `rp=2` line, so they are port-only tests; DOS sessions need new recordings.
3. Phar Lap: the SDK archive in `U8\tools` is 2.5, not 3.0. The three 3.0 files the build needs are the ones the repository already tracks under `out/`.
4. The uncommitted live-view work in the main checkout is not on `equiv/main`.

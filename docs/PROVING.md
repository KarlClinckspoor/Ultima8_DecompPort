# What is proved about the port, and how

The port is compiled from the same source as the DOS program. Its proof is that the two do the same when they are given the
same input. The method is Ultima VI's port's (`docs/PROVING_A_PORT.md` in
[u6-decompiled](https://github.com/KarlClinckspoor/u6-decompiled)).

## The chain

1. **The source is the game's.** Built with the original compiler it gives GOG's `U8.EXE`, version 2.13: 289 of 291 parts are
   the same bytes. The other two are the build's date and the debug data ([BUILD.md](../BUILD.md)).
2. **The same source has a DOS build that records and replays** (`build.py --replay`). A recording is what the game reads from outside:
   keys, mouse, clock, the sound card. At some of those reads, and now and then between them, it writes a *checkpoint*: the
   items, the people, the flags, the clock, both random seeds, and the picture.
3. **Each session is replayed in DOS twice**, at two processor speeds. The two must be identical in every checkpoint and every
   saved game. Digests of them are kept (`tests/replay/golden/`): no game data.
4. **The port replays the same recordings** and must have DOS's state at every checkpoint. `python3 tools/test.py` does it for
   all, in a few minutes. GitHub does it at each push, on Linux, macOS and Windows, and once more with the compilers' checks for
   memory faults and undefined behaviour ([accuracy.yml](../.github/workflows/accuracy.yml)). The game's data comes to it encrypted
   (`tools/makebundle.sh`), and none of it is public.

Where a session was played makes no difference: one played in the port is judged by DOS in the same way.

## The whole game

One of the sessions, `quest`, is a whole game without a break: New Game to the ending, 116 steps, 2 hours 13 minutes. DOS and the
port are the same at all of its 11,002 checkpoints, pictures included. So this can be claimed:

> The port plays Ultima VIII from beginning to end as the DOS game does: the same recorded game leaves both with the same items, people, flags,
> clock and random numbers at every one of 11,002 checkpoints.

And this cannot: that the game was played as a player would. A script played it. It goes from map to map through the game's own
passages, but for two, and within a map it jumps to where the next thing is done. What a player meets on the walks between is in other
sessions (`walk-docks`, `walk-wilds`), and only in part. [tests/replay/README.md](../tests/replay/README.md#the-quest) has the exact list.

## What it covers

- The sessions, one by one: [tests/replay/README.md](../tests/replay/README.md).
- What they run of the source, and every function they never reach: [COVERAGE.md](COVERAGE.md). What is listed there as never run is
  not proved.

## What it does not say

- **Not "no bugs".** The port has the original's bugs, and may have its own in what the sessions do not reach.
- **Pictures are compared but may differ** where the cheat menu or the version window was open: the PC's font and the build's date
  are not the port's. Each case was traced ([tests/replay/README.md](../tests/replay/README.md), "Pictures that differ").
- **Sound:** what the game asks of the sound drivers is in the recording. What comes out of the loudspeaker is not compared.
- **Pace and feel** are not compared: a replay runs on the recording's clock.
- **Fixes and settings of the port** (F11): a replay has those its recording was made with, and the sessions were made with none.
- **The replay DOS build is not the shipped program.** It is the same source with the recording's hooks in it.

## Shortcuts in the sessions

A player walks; most sessions jump. Some use the game's own cheat menu for it, and those from 2026-12-31 on a key that only the replay
builds have, whose place is in the recording: DOS makes the same jump with the same code ([LIVE-VIEW.md](LIVE-VIEW.md), "Playing from outside, for tests").
Some sessions start from a saved game made by a tool (`tests/replay/sessions.toml`), the same one in DOS and in the port, and some have the cheats'
"Power Avatar" on.

# The Hero's journey

The port logs where the Avatar went and what happened on the way. [Ultima
Cartographer](https://github.com/KarlClinckspoor/UltimaCartographer) draws the logs over its maps of the game. The
Underworld ports and Ultima VI's write the same format.

## Where the logs are

A run with a window writes `journeys/YYYYMMDD-HHMMSS.jsonl` in the port's home folder (`--home`). The file is made
when the first map is on, and every log is kept. `--no-journey` turns it off for a run.

`--journey FILE` logs any run to FILE, one without a window and a replay too, so an old recording can be given a log:

    build/u8port --data GAME --home OUT --replay RECORD.OUT --journey journey.jsonl

A log is never written over: if FILE exists, the port says so and stops.

## The format

JSON lines. The first is a header:

    {"journey":1,"game":"u8","build":"0123456789abcdef","fields":["event","level","x","y","z","clock","hp","a","b"]}

`build` is a hash of the program. Each other line is an array of the values that `fields` names:

| Field | Meaning |
|---|---|
| `event` | what happened, below |
| `level` | the map's number |
| `x`, `y` | the tile: the game's coordinates over 128, what a floor tile covers |
| `z` | the Avatar's height, in the game's units |
| `clock` | the time played, in seconds (the game's hour is 900 of them) |
| `hp` | hit points |
| `a`, `b` | depend on the event; 0 where not listed |

| Event | When | `a` | `b` |
|---|---|---|---|
| `new`, `start` | a new game; a game already under way when the port started | | |
| `step` | on another tile, or 16 or more higher or lower than the last entry | | |
| `save`, `restore` | a game saved or restored | slot (999 is the quick one) | |
| `teleport` | moved to another place on the map in one go | | |
| `level` | arrived on another map | | |
| `get`, `lose` | an item gained, or lost or used up | item id | count |
| `hurt` | hit points lost | how many | |
| `stat` | a statistic went up | 1 strength, 2 intelligence, 3 dexterity | what it is now |
| `kill` | the Avatar's blow or spell killed someone | shape | character number |
| `talk` | the Avatar was offered things to say | shape of who spoke last | character number |
| `death`, `resurrect` | the Avatar died; came back without a restore | | |
| `ending` | the end of the game was shown | | |

An item id is the item's shape, and for a reagent the first frame of its kind times 65536 as well, since reagents
share two shapes. `u8edit --data GAME --export-names FILE` writes the names of the items and people for the page.

What the Avatar carries is counted once a pass of the main loop, bags included, and compared with the last count, so
moving things about in the pack logs nothing. A conversation is one entry until a minute passes without a question
or someone else speaks. A death by something the Avatar set off, such as an explosion, is not a `kill`.

## In the code

`port/journey.cpp` makes the entries and `port/journeylog.c` writes them. Where the Avatar is, what they carry and
how they are is compared once a pass, from `Spanky::checkProfiler`, which `MAIN.C` calls and the port has no other use
for. The rest comes from lines of `source/` that only the host compiles (`#ifndef __TURBOC__`), so U8.EXE is unchanged.

The log only reads: no random numbers, nothing loaded, no memory from the game's heap. A replay is the same with it as
without. `tools/journeycheck.py --data GAME` checks that, and that two replays write the same log.

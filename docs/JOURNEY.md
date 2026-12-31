# The Hero's journey

The port logs where the Avatar went and what happened on the way. [Ultima
Cartographer](https://github.com/KarlClinckspoor/UltimaCartographer) draws the logs over its maps of the game. The
Underworld ports and Ultima VI's write the same format.

## Where the logs are

A run with a window writes `journeys/YYYYMMDD-HHMMSS.jsonl` in the port's home folder (`--home`). The file is made
when the first map is on, and every log is kept. `--no-journey` turns it off for a run.

**Record hero's journey**, on the settings screen's Game tab (F11), turns it off and on, and is remembered. Turned on again in
the middle of a session, the log goes on with a `start` entry.

`--journey FILE` logs any run to FILE, one without a window and a replay too, so an old recording can be given a log:

    build/u8port --data GAME --home OUT --replay RECORD.OUT --journey journey.jsonl

A log is never written over: if FILE exists, the port says so and stops.

## Open in Cartographer

The settings screen (F11) has the row on its Game tab. It opens the site in the browser, on Ultima VIII's maps, with the
journey of the game being played, up to that moment. The game waits meanwhile, as always while the screen is open.

- **Which logs.** Each session is a log, and all those of the game being played go as one, from its `new` on. With many
  save slots that is not always the last `new`: restoring a save can take you back to a game that another was begun
  after. So the entries are followed back from the newest, and from a `restore` to the last `save` in its slot if their
  clocks agree, as the site does. Whatever was undone on the way goes too, and the site draws it in red. A `start` goes
  on from the last save, restore or new game before it. If the save restored is in no log, the last `new` counts; if
  no log has a `new`, it begins with the first log.
- **What it says.** "Opened"; "Opened, no journey yet" (there are no logs: the maps open without one); "No browser";
  "Cannot write the page".
- **With `--no-journey`, or the row above off,** this session is not in it, and the logs there are go. `--journey FILE`'s log counts as this
  session's.
- A replay's screen does not have the row, and a hidden run has no screen.

A web page cannot read the logs, so the port writes `cartographer.html` in its home folder, with the journey in it, and
opens that. The page packs the journey into the part of the site's address after the `#`, which browsers do not send:
the journey stays on your computer. A journey too long for an address (1,000,000 characters packed, some 200,000 steps)
is not sent along: the page says so, and you choose the logs on the site yourself.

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

`port/cartographer.c` joins the logs and writes the page, and `port/platform/openurl.c` opens it. Both are checked
without a browser: `tools/porttest.py` (`port/tests/cartotest.c`) the joining and the page, and
`tools/cartographercheck.py --data GAME` the row in the game.

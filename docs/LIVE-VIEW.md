# The live view

u8edit can show a running game on its map. It listens on 127.0.0.1 and starts `u8port --link PORT`, with a
one-time token in `U8PORT_LINK_TOKEN`; the port connects. The channel is Exhume's (`runtime/port/sys/link.c`,
its docs/port.md, "A link to an editor"): it never makes the game wait.

From the port, frames of a 4-byte length (low byte first), a letter and the payload:

| Kind | Payload |
| --- | --- |
| `T` | the token, always first |
| `H` | lines: `version 1`, `game u8`, `mode play`, `record` or `replay`, `data FOLDER`, `home FOLDER`; `joined 1` from a game the player started (below) |
| `W` | 15 times a second at most: `map x y z`, the camera's `x y z`, seconds played, 1 if the player has control, 1 if the Avatar is dead. Their place is 0 0 0 when they are nowhere, as after some deaths: the editor then keeps the last one |
| `S` | 4 times a second at most, when asked for: the two records of `ITEMCACH.DAT` as they are in memory, then the 1024 bytes of flags |
| `N` | with each `S` and between them, 15 times a second at most, when the state is asked for: the characters of the map in play, 7 words each: slot, x, y, z, shape, frame, status. The frame is the whole one: the item arrays have only its low byte |
| `U` | when it changed and the state is asked for, looked at as often as `N`: the scripts that run, a line for each: `CLASS OFFSET ITEM PID`, the offset being where in the class's code it goes on, PID the game's number for the script. ITEM is what the script says it is for, or what it was started on |
| `K` | the same for what is said on the screen: for each, `ITEM TEXT` and a 0 byte, the page in sight only |
| `A` | an answer: `done goto`, or `refused` and why; to an `item` line, below, `item ID done SLOT` or `item ID refused WHY` |
| `D`, `R`, `L`, `E` | a script stopped, or `running` when it goes on; what ran before; values written down; a watch that ended: "Stopping scripts", below |
| `M` | nothing: the player asks for the list of mods |
| `B` | nothing; every second, also in menus |
| `G` | the answer to `gumps`, below |

To the port, lines: `state 1` or `state 0`; `goto MAP X Y Z` (the cheat menu's teleport); `quit`. `goto` and
`quit` are refused while recording or replaying; only a test (`EXHUME_TEST_CHEATS=1`) may `goto` while recording, below. `quit` works in a menu too, and when the editor hangs up right after it.

## A game that is on already

The player can connect a game they started themselves: F11, Game, **Connect to u8edit**. "Mods, in u8edit" on the Fixes tab does
the same, and then sends `M`: the editor opens the list of the mods that come with it (Mod > Mods That Come with It).

- An open editor says where it listens in `u8edit.link`, in the port's home folder: `PORT TOKEN`, readable by the
  owner only. It takes the file away when it closes.
- If there is none, or nothing answers there, the port starts the `u8edit` beside it on its own game folder,
  and waits up to 60 seconds for the file.
- The hello has `joined 1`, and `quit` is refused: the editor cannot end a game it did not start.
- An editor that has another game folder open asks whether to open the running game's.
- While the editor is gone the game goes on, and can be connected again.

`python3 tools/menucheck.py --data GAME` tries it with a stand-in for the editor; the editor's tests are `joinedGame` and `modList`.

## Changing items

Lines that begin with `item ID`, a number of the editor's own that comes back in the answer:

| Line | What it does |
| --- | --- |
| `item ID move SLOT SHAPE X Y Z` | puts an item there, out of what held it if something did |
| `item ID into SLOT SHAPE HOLDER HOLDER_SHAPE` | puts it in a container, or in a character's backpack |
| `item ID make SHAPE FRAME STATUS QUALITY NPC MAP X Y Z` | a new one; of STATUS only owned (4), invisible (16) and flipped (32) are taken |
| `item ID makein SHAPE FRAME STATUS QUALITY NPC MAP HOLDER HOLDER_SHAPE` | the same, in a container |
| `item ID remove SLOT SHAPE` | takes it away with all it holds |

SHAPE is what the editor takes the slot to have: another there now means that the slot was given to something else, and
the line is refused. Refused too: while recording or replaying, in a menu, while the game is loading or in a loop of its
own, when the Avatar is dragging something, for characters, and where the thing does not fit. The game's own
functions do the work (`Item::grab`, `move`, `legal_move`, `create`, `destroy`), between two passes of its main
loop, so its lists, open windows and saves stay sound. Taking away something the story needs does not stop
saving, as it would in the game. Land and buildings (fixed shapes) are read from the game's files again at each change
of map, so a change to them lasts until then.

`python3 tools/liveitems.py --data GAME` tries each line in a new game, with a save and a load.

In the editor, `LiveMatch` (`editor/src/data/livematch.cpp`) says which running item is which of the edited map's, and
what is gone; `World::showRunning` makes a map of the running game's memory; `LiveEdits` (`editor/src/ui/liveedits.cpp`)
changes it, with an undo of its own. The tests are `liveItems`.

## The two sides

The port's side is `port/live.c` and `port/livestate.cpp`, called once a pass of the main loop from
`port/spanker.cpp`. Unasked it only reads, so a replay is the same with an editor watching:
`python3 tools/livecheck.py --data GAME` checks that, and `goto` in a new game. The editor's side is
`LiveLink` (`editor/src/ui/livelink.cpp`), tested by `liveLink` and, with `U8_PORT` and `U8_REPLAY` set, `liveGame`.

## Following a cutscene

From `U` the editor knows which scene of its Scenes tab plays, its own or the game's, and at which step: each step has a
place in the class's code (`Scenes::places`, from where the usecode generator puts its statements), and the step that runs is
the last one that begins before the script's offset. The usecode compared is that of when the game was started, not what was
edited since. `N` moves and animates the characters on the map, and `K` puts what they say above them. While a scene has the
control, the view goes with the game's camera. Fades are not shown: the map stays lit.

## Watching the scripts

The Usecode tab's list Running has a row for each script of `U`: its class, its line, and whose it is. In Source the lines
where scripts wait are marked. `UcPlaces` (`editor/src/data/ucplaces.cpp`) tells the line of an offset and back: the generator
says where it puts each statement of the text, and its bytes are compared with the class's, so a line is told only when
it is certain (it is for all 1578 routines of the English game). A class changed since the game was started has other lines: the list
goes on telling the game's, and the text is not marked. The tests are `usecodePlaces` and `usecodeRunning`.

## Stopping scripts

| Line | What it does |
| --- | --- |
| `point ID at CLASS OFFSET` | stop before the instruction there, whenever a script comes to it. ID is the editor's own number; 256 points at most |
| `point ID item SLOT` | where any script for that item begins |
| `point ID event N` | where any script that answers that event begins |
| `point ID call N` | before any call of that intrinsic |
| `point ID watch BP PLACE` | when the value there is another than at the instruction before. A variable (BP is its call's) only while its script is stopped, and until its call ends; else BP is 0 |
| `when ID PLACE OP VALUE` | only if that is so; OP is `==`, `!=`, `<`, `<=`, `>` or `>=` |
| `count ID N` | only the Nth time |
| `log ID PLACE`, `quiet ID` | do not stop: send an `L` frame with these values, 8 at most |
| `arm ID` | from now on; the last of a point's lines |
| `unpoint ID` | no longer |
| `set BP PLACE VALUE` | another value, while stopped. Answered by a new `D` frame, `stopped set` |
| `pause` | stop at the next instruction any script runs |
| `continue` | go on |
| `step into FROM TO`, `step over FROM TO`, `step out 0 0` | go on until the script is out of FROM to TO (the code of its line) or back at FROM; with `into`, or in what it calls or starts; with `out`, only when it is back in what called it |

PLACE is `local OFFSET SIZE` (from the call's frame; 1, 2 or 4 bytes), `string OFFSET 0`, `flag BIT WIDTH`, or `item SLOT FIELD` (slot 0: the
item the script is for; fields: x, y, z, shape, frame, status, quality, npc, map). VALUE is a number, or for a string the rest of the line.

They are answered only when refused: `refused`, the line's beginning, a colon and why. While recording or replaying they always are, so a
recording never has a stop in it. A stop is told by a `D` frame:

```
stopped break|watch|step|pause|set PID ITEM
point ID                    of a break or a watch
old VALUE, new VALUE        of a watch, a line each
by CLASS OFFSET PID         the instruction that changed it, or `by engine`: no script did
stack BASE SP
at CLASS OFFSET BP          a line for each call, the innermost first; an outer one's offset is just after its call
item X Y Z SHAPE FRAME STATUS QUALITY NPC MAP
(an empty line)
the script's stack, 200 bytes; the game's heap of strings and lists, 20,000 bytes; the global flags, 1,024 bytes
```

BP is the call's frame in the stack: its locals are below, its arguments from BP + 6. BASE is the stack's place as the game's
own pointers have it. The editor makes sense of the bytes (`StoppedScript`, `editor/src/data/stoppedscript.cpp`), with the types and names of the
variables from the class's text.

`port/debug.cpp` does it. The interpreter asks it before each instruction, only in a game an editor started (`port_debug_on`);
the DOS build has nothing of it. To stop is to not come back: the game's thread waits there, its clock stands still
as under F11, its window is still drawn, and before `D` come a `U` and an `S` of that moment, if the state is asked for. Commands go on being read. Those that
change the game are refused, `quit` works, and if the editor goes away the game goes on. A stop at a routine's first
instruction comes after it, since that makes the frame. A script that never lets go would keep the main loop from reading commands, so the
interpreter reads them too, every 300,000 instructions: `pause` stops an endless loop.

Before `D` comes an `R` frame, what ran last: up to 2,048 instructions, the one about to run last, each four 16-bit numbers: class, offset, script
and BP. `L` is `ID PID ITEM CLASS OFFSET` and then each value after a zero byte. `E` is `ended ID`: the call whose variable was watched is over.

A watch compares before each instruction, so a change by the engine is told at the next line of usecode, whichever script runs it. Loading a saved game
changes flags and items too, and a watch tells it. `set` writes a variable, a flag, or an item's frame, quality, npc or map number by the game's own
functions; it refuses a text while the line being run holds it, and lists are not changed. A change by `set` does not set off a watch.

Keys and clicks given to the game's window while it is stopped reach the game when it goes on.

Three checks:

- `python3 tools/livedebug.py --data GAME` tries all of this in the game, partly with a class made for it, whose values are known
  (`editor/tests/data/debuglook.txt`).
- `U8_GAMEDATA=GAME python3 tools/debugreplay.py` replays every recorded session with the scripts stopped, told of and let go at every 97th instruction
  (`--every N`), and compares the game's state with DOS's at each checkpoint: a stop changes nothing. It is the one way to stop in a replay: the port
  does it to itself, with `U8PORT_TEST_STOPS=N` and `EXHUME_TEST_CHEATS=1`.
- The editor's tests `usecodeStopped`, `usecodePoints` and `debugWords`, with a stand-in for the game, and `usecodeTrace`: the made class stepped through
  in the game and in the editor's own usecode machine, every variable compared at every instruction.

## Playing from outside, for tests

With `EXHUME_TEST_CHEATS=1` in its environment the port also takes these lines (`port/drive.cpp`), so a script can
play as a person would and see what they would. Without it they are refused.

| Line | What it does, and the answer |
| --- | --- |
| `mouse X Y HELD` | the mouse at X Y of 320 by 200, with the buttons held (1 left, 2 right, 3 both) |
| `key CODE DOWN` | a set-1 scan code, plus 256 after E0, pressed (1) or let go (0) |
| `gumps` | a `G` frame, a line for each window in sight, the topmost last: its kind, its rectangle on the screen, its item, its text. The kinds: `answer` (one to click), `ask`, `bark`, `container`, `inside` (where a container's things lie), `target` (a script or a gump waits for one), `slider`, `world`, `gump`; `modal` begins the windows that hold the game still |
| `hits NPC` | `hits NPC POINTS GUARDED`: the hit points of a person (1 is the Avatar), and 1 if blows do nothing to them now |
| `find ITEM` | `found ITEM X Y PIXELS`: a place where a click would be on the item, on the map or in an open container; 0 pixels if it is nowhere in sight |
| `shot FILE` | the screen as a PNG |
| `save SLOT`, `load SLOT` | the diary's own functions, from the main loop |

Only `load` and `goto` do what a player's hands could not. While the game is busy in a loop of its own (a question,
a window being dragged) `goto`, `save` and `load` are refused; the rest work there too.

While a session is recorded, `goto` is a key: the game reads BIOS key 0200h, which no keyboard gives, and the place goes into
the recording as two recorded values (`RV_GOTO_MAPZ`, `RV_GOTO_XY` in `source/U8/HOOKGAME.H`; `goTo` in `WORLD.C`). The replay
DOS build has the same code, so DOS makes the same jump when it replays the recording. The retail build has none of it.

`tools/quest/run.py` plays through these lines, from a shell. `tools/quest/replay.py --editor` plays the whole quest through them with
u8edit watching: `tools/quest/watch.py` stands between and hands every frame on to the editor. It followed
one game to the ending so: docs/QUEST_WALKTHROUGH.md, section 10.

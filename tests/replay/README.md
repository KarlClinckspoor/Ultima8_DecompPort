# Replay sessions

Each session is a recording of the replay DOS build (`docs/PORT-EXHUME.md`, step 3) that replays with
the same state dumps every time:

| Session | What it plays |
| --- | --- |
| `devon` | new game, three questions to Devon and goodbye, a run right and one back, a look at a tree, the backpack |
| `saves` | a quick save, a save into the diary, both loaded again, with walks between |
| `teleport` | the cheats: hackmover, the Avatar dragged over the bushes, a teleport to map 4, a run. **Its `.rec` is from before the sound hooks and has to be recorded again from its script** |

- `NAME.script`: what is typed and clicked, for `tools/replay/keyfeed.py`. Sessions need nobody at
  the keyboard: its resident program gives the game the keys (int 16h) and the mouse (int 33h
  function 3: moves, clicks, a button held), each after a number of the game's own polls.
- `NAME.rec`: the recording made from it (`RECORD.OUT`).
- `dosbox-x.conf`: the DOSBox-X settings of every run.

The dumps hold the game's data, so they are not kept here.

## Running them

```sh
export U8_GAMEDATA=.../ENGLISH     # the English game, 2.13
export U8_KIT=...                  # a folder with borland/, pharlap/, libs/ and the shipped U8.EXE
python3 exhume/tools/replay.py build                     # build/replay/U8RP.EXE; does nothing if up to date
python3 exhume/tools/replay.py --stage build/replay/stage dos tests/replay/devon.rec OUT1
python3 exhume/tools/replay.py --stage build/replay/stage dos tests/replay/devon.rec OUT2
python3 exhume/tools/replay.py compare OUT1 OUT2 --same-build
```

`--stage` puts the build's own `USECODE/UNKCOFF.DAT` over the game's. Without it a new game crashes.

## Making one

Write a script, record it with full dumps, look at the screens, and correct the script:

```sh
CK=80 FULL=400,ffff tools/replay/u8rp.sh record tests/replay/NAME.script OUT
python3 tools/replay/screens.py OUT/G/STATE.OUT sheet.png 0::4    # every fourth screen, with its clock
```

### Sound

Every run has a sound card and an MPU-401 (`dosbox-x.conf`); headless, nobody hears them. `u8rp.sh play`
and `u8rp.sh watch REC OUT` (a replay in a window, at the game's speed) turn them up.

### Saving

Do not save while somebody is talking or a script is running. The shipped game saves the running scripts
but not the heap their strings are in, so a load can end in a protection fault (`docs/HANDOFF-EXHUME.md`).

### Walking

In a script, `walk:WAY,POLLS` (and `run:`, `step:`) holds the right button with the pointer that way:
`n`, `ne`, `e` ... on the screen. Playing by hand (`u8rp.sh play`), the arrow keys do the same, two for
a diagonal, with Shift to run and Ctrl to step; the left button with an arrow held jumps. Neither is in the game: a small
resident program (`keyfeed.py --mode arrows`) answers the game's mouse read as if the button were held,
so a recording holds ordinary mouse input and replays without it. While it is loaded the game does not
see the arrow keys (they move the cursor in text boxes).

Do not test with DOSBox-X's `AUTOTYPE`: it presses keys from another thread, and runs with it froze at random.

### Getting about: the cheats

Walking needs a path found by eye, step by step. The game's own cheats need none, and
`keyfeed.py` has words for them:

- `cheats`: switches cheating on (Ctrl, Alt and Shift with both buttons, 16 times in the corner).
- `teleport:X,Y,Z,MAP`: the cheat menu's "To Location", to any place on any map. The places of items and
  NPCs are in a dump's `ITEM` section.
- `H`: hackmover. Anything can then be dragged with `m:`, out of reach, through walls, the Avatar
  too (always at about 160,90 on the screen), half a screen at a time.
- Once cheats are on, `P` toggles the immortal Avatar.

The cheats skip code: walking, falling, reach checks and egg triggers on the way, and they set
`avatar.cheater`. Use them to get to the place, then play what the session is for by the game's
rules (`H` again turns hackmover off), and keep some sessions with none. The cheat menu's window polls far faster
than the game, so waits inside it are in the thousands.

Then copy `OUT/G/RECORD.OUT` to `tests/replay/NAME.rec`. A long stretch of real play can be recorded
by hand instead with `u8rp.sh play OUT` (Shift-F9 ends it); it then has no script.

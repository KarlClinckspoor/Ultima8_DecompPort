# Replay sessions

Each session is a recording of the replay DOS build (`docs/PORT-EXHUME.md`, step 3) that replays with
the same state dumps every time:

| Session | What it plays |
| --- | --- |
| `devon` | new game, three questions to Devon and goodbye, a run right and one back, a look at a tree, the backpack |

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

Then copy `OUT/G/RECORD.OUT` to `tests/replay/NAME.rec`. A long stretch of real play can be recorded
by hand instead with `u8rp.sh play OUT` (Shift-F9 ends it); it then has no script.

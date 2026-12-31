# Recording a session

A recording holds the keys, the mouse and the times of a session, so that the port can play it again exactly. It is the
most useful thing to send with a bug report.

## From the game

F11, Game, **Record a session**, and Enter twice. **The game starts again to record**, so save first, then load that
save when it is back. A recording has to begin where the program does.

The recording ends when you quit, or with **Stop** in the same row, which starts the game again without recording.

`u8port --record-session` starts one from the terminal.

Each session has a folder of its own in the port's home folder, `recordings/YYYYMMDD-HHMMSS/`:

| In it | What it is |
| --- | --- |
| `RECORD.OUT` | the recording |
| `stage/` | the saved games and the game's state as they were when it began |

All are kept. To send one, zip its folder. It has your saved games, and what you typed in the game, in it.

## While recording

The game plays as in DOS, so that the recording can be compared with it: the longer reach and the easier leap of faith are off, and
so are changes made from u8edit to the running game. The Cheats tab is not there. The game's own cheat keys work as they do
in DOS, and are recorded.

## Playing it again

```sh
cp -r recordings/20261231-120000/stage /tmp/again
u8port --data GAME --home /tmp/again --replay recordings/20261231-120000/RECORD.OUT
```

Use a copy of `stage/`, since the replay writes its saves there. It needs the same game files, mods included, as when it was recorded.

## As a film

```sh
u8port --data GAME --home /tmp/again --hidden --replay RECORD.OUT --video session.mp4
```

`--video FILE` films a replay, 640 by 400 at 30 pictures a second, with its sound. It needs [ffmpeg](https://ffmpeg.org) on the
PATH, or its place in `U8PORT_FFMPEG`. With `--hidden` it goes as fast as the computer can, some four times the game's speed,
and the film still plays at the game's pace: pictures and sound are both taken by the replayed clock (`port/video.c`). Add
`--journey FILE` for the Hero's journey of the same session ([JOURNEY.md](JOURNEY.md)).

The music is the MT-32's if you have its ROMs (`--mt32-roms`), else the Sound Blaster's. The film changes nothing in the game:
the replay's states are the same with it as without.

`--record` is the other way, for the sessions compared with DOS (`tests/replay`): one `RECORD.OUT`, in the home folder
itself, with the state at each checkpoint.

`python3 tools/menucheck.py --data GAME` records a session from the settings screen and replays it.

# DOS-equivalence tools

Python 3.11+, with `pillow` as the only package. Set up once from the repository root:

```
uv venv
uv pip install -r tools/requirements.txt
```

The contracts these tools implement are in `ultima8-portable/docs/EQUIVALENCE.md` (section 4,
the `STATE.OUT` format; section 5, the checkpoint rule).

## Commands

```
# A state dump: its checkpoints and section lengths (--fields: the decoded fixed-layout fields),
# then every rule it breaks, grouped by rule with byte offsets (-q: the rules only); exit 1 on errors
uv run python tools/u8state.py dump STATE.OUT [--fields] [-q]
uv run python tools/u8state.py png STATE.OUT INDEX screen.png

# Run a DOS program headless in DOSBox-X, in a copy of a game folder
uv run python tools/dos/run.py out/U8RP.EXE --session SESSION_DIR --collect STATE.OUT RPCALLS.OUT --out OUT_DIR

# Make a golden: replay the session in DOS twice, require identical dumps (G5), write goldens/NAME/
uv run python tools/u8golden.py make SESSION_DIR --name NAME [--exe out/U8RP.EXE] [--game DIR] [--replace]

# Check the port against goldens (G6); all goldens when no name is given
uv run python tools/u8golden.py verify [NAME ...] --port-exe build/port/Ultima8.exe --data GAME_DIR [--sessions DIR] [--jobs N] [--out DIR]

# Compare two raw dumps: first differing checkpoint and section, the fields, and screen PNGs
uv run python tools/u8golden.py compare DOS_STATE.OUT PORT_STATE.OUT [--out DIR]

# Unit tests (the DOSBox-X ones are skipped when dosbox is not configured)
uv run python -m unittest discover tools/tests
```

Every path checks each dump in full before using it: the framing, then every rule of the
format (lengths, PROC and UCOD structure, SCR by kind, game_ms and CALL never decreasing, the
periodic counter, full periodic checkpoints at 0, 10, 20, ..., one final checkpoint at the end).
The full list is in `u8state.py`'s docstring. `make` and `verify` reject a dump without its
final checkpoint; `dump` and `compare` warn and go on. `compare` fails on a broken file even
when both files are identical.

A session folder is what the port records: `SESSION.U8R` and `stage/` (`GAMEDAT`, `SAVEGAME`).
Recordings are not committed; `verify` finds each golden's session in `--sessions DIR/NAME` or in
the `[sessions]` table of `paths.toml`, and refuses to run when its recording or stage is not the
one the golden was made from (by SHA-256).

## The DOSBox-X runner

`tools/dos/run.py` copies the game folder into a work folder (the original is never written),
copies the session's `SESSION.U8R` in, and replaces the copy's `GAMEDAT` and `SAVEGAME` with the
stage's, so DOS starts from the saved games the port's replay starts from. The program runs from
a generated `RUN.BAT` with its output in `RUN.LOG`; DOS's exit code is written to `RC.TXT` by an
`if errorlevel` ladder and read back. The run is killed after `--timeout` seconds, or when neither
`RUN.LOG` nor any file to collect has grown for `--stall` seconds.

The emulated machine is the GOG release's (`dosboxULTIMA8.conf`): `svga_s3`, 16 MB, EMS, XMS and
UMB on, Sound Blaster Pro 1 at 220/5/1/5, an intelligent MPU-401, PC speaker and Disney on;
video and audio go to SDL's dummy drivers. Speed is `cycles=fixed 60000` with turbo on: a fixed
count makes every emulated millisecond run the same number of instructions, so the emulated
machine is the same from run to run, and turbo stops DOSBox-X from waiting for the host clock,
so the wall time is short without touching emulated time. (`cycles=max` sizes the slices from the
host's speed; `--cycles max` exists for experiments and turns turbo off.) The BIOS clock is set
to 1996-01-01 00:00 and host time sync is off.

## What a golden holds

`goldens/NAME/golden.json` and `goldens/NAME/scr-<index>.png`. No dump, no recording, no game data.

- `checkpoints`: for each, `index`, `game_ms`, `kind` (0 light, 1 full, 2 save, 3 final),
  `screen` (the PNG's name, for each checkpoint with a 64768-byte SCR: kinds 1 and 2, and a
  final written while the game still runs) and `sections`: for every section, by its tag
  without the padding space (`SEED`, `TIME`, `ITEM`, `NPC`, `FLAG`, `PROC`, `UCOD`, `CAM`,
  `MAP`, `SCR`, `CALL`), its BLAKE2b-256 digest (hex) and its length.
- `session`: the SHA-256 of `SESSION.U8R`; the SHA-256 of the stage folder (for each file in
  order of its relative path with `/`: the path, a NUL, its size as 8 bytes little-endian, its
  bytes); the recording header's data fingerprint (`data=`), `quantum`, `music`, `arg`s and `rp`.
- `replay_exe`: the replay build's file name and SHA-256.
- `dosbox`: the DOSBox-X version string and the cycles setting.
- `tool_version`, `format`, `dump_version`, `dos_exit_code`, and `rpcalls` (digest and length of
  `RPCALLS.OUT`, or null when the replay build wrote none).

A PNG is the 320 by 200 frame with its palette, the 6-bit values scaled to 8 bits as VGA does
(`v << 2 | v >> 4`); `verify` rebuilds the DOS screen from it to draw a difference image.

A golden is never regenerated silently: `make` refuses an existing name unless `--replace` is
given, and then prints what changed. `make` writes nothing when the two DOS runs differ.

## `tools/dos/paths.toml`

Machine-local and untracked. Every tool takes `--paths` (default `tools/dos/paths.toml`), and the
command-line options override it. Keys these tools read:

| Key | Used by | Meaning |
| --- | --- | --- |
| `dosbox` | run.py, make | the DOSBox-X executable (else `dosbox-x` on the PATH) |
| `game_english` | run.py, make | the game folder copied for a DOS run (`--game`) |
| `replay_exe` | make | the replay build (`--exe`; default `out/U8RP.EXE`) |
| `goldens` | make, verify | the goldens folder (`--goldens`; default `goldens/` at the repository root) |
| `port_exe` | verify | the port's executable (`--port-exe`) |
| `port_data` | verify | the game data folder given to the port as `U8_DATA` (`--data`) |
| `[sessions]` | verify | a table `NAME = "session folder"` (`--sessions DIR` instead: `DIR/NAME`) |

`replay_exe`, `goldens`, `port_exe`, `port_data` and `[sessions]` are new with these tools and
optional. Since a TOML table runs to the end of the file, put `[sessions]` last:

```
replay_exe = "C:/.../out/U8RP.EXE"
port_exe   = "C:/.../build/port/Ultima8.exe"
port_data  = "C:/.../gamedata/ENGLISH"

[sessions]
intro = "C:/.../sessions/intro"
```

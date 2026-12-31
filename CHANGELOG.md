# Changes

Each release's notes. The newest is first. From 0.5.0 on they are of the native port (`port/`) and the
editor. 0.1.0 to 0.4.0 were of the older port (`ultima8-portable/`) and the editor; their packages are no
longer on GitHub. [RELEASING.md](RELEASING.md) says how each kind is made.

## 0.5.0

2026-12-31. The first packages for **Windows** and **macOS**, beside Linux's. Each has the native port and the
editor. It needs your own copy of the game: the GOG release, English, U8.EXE 2.13; nothing of the game is included.

| System | Package | Needs |
| --- | --- | --- |
| Windows | `ultima8-0.5.0-windows-x64.zip` | 64-bit Windows 10 (1903) or 11 |
| Linux | `ultima8-0.5.0-linux-x64.tar.gz` | x86-64, glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36 or later) |
| macOS | `ultima8-0.5.0-macos.zip` | macOS 12 or newer, Apple silicon or Intel |

`README.txt` in each says how to start. The programs are not signed, so Windows and macOS stop them at the first start; it says how to go on.

**Checked against DOS.** 60 recorded sessions, one of them a whole game from New Game to the ending, give the same game state in the port as in
the DOS game at all of their 18,473 checkpoints. They were replayed on Linux, on Windows, and on Macs with Intel and with Apple silicon.

New since 0.5.0-beta4:

- **Editor: the running game's things.** A switch over the map shows the running game itself: what a container holds
  there now, and items moved, placed and taken away in it at once.
- **Editor: cutscenes.** Play in Scenes shows a scene on the map without the game. A scene the running game plays is
  followed on the map, with what is said, and its step is marked in Scenes.
- **Editor: the running scripts.** The Usecode tab lists the scripts the running game has going, with the line each
  one is at, and marks those lines in the source.
- **Editor: breakpoints.** Click beside a line of usecode and the running game stops there, showing what its variables
  hold and what called it. From there, step over a line, into what it calls, or out.
- **Editor: more to stop at.** A variable, a flag or an item's field that changes; any script of an item; an event; a call of
  one of the game's functions. Each with a condition or a count, or only writing values down in a log. While stopped, values can be
  changed, and the lines that ran before are listed.
- **F11: record a session**, for a bug report. The game starts again to record, and the session goes to a folder of its own
  that replays it exactly.
- **`--video FILE`** films a recorded session as it replays, with its sound (needs ffmpeg).
- **F11: Hero's journey** can be turned off and on.
- **F11: Connect to u8edit** joins a game that is on already to the editor, which is started if need be.
- **F11: Mods, in u8edit** opens a list of the mods that come with the editor, to tick and put on. It is also in the
  editor's Mod menu.
- **F11: Cheats**, a tab for the game's own cheats and the debug keys its makers left in.
- A saved game loaded after the Avatar's death, with a chest or bag left open, could end the game with an error about
  `u8shapes.flx`. It no longer does.

Known limits:

- Nobody has played this version on Windows or a Mac with its window and sound; the sessions were replayed there without
  them. Please [report](https://github.com/KarlClinckspoor/Ultima8_DecompPort/issues) what you see.
- No person has played it through (a script has, with jumps within a map), so keep copies of saves you care about.
- After changing usecode, start a new game.

## 0.5.0-beta4

2026-12-29. The first public build of the native port, with the current editor, in one package. A test
version, for Linux on x86-64 with glibc 2.35 or newer. It needs your own copy of the game: the GOG
release, English, U8.EXE 2.13.

- **The native port** (`u8port`) is built from the decompiled game's own source files, not from the older
  port's copy of them. 37 recorded sessions give the same game state as in DOS at every checkpoint.
- It reads and writes the DOS game's own saved games.
- Settings on F11. A longer reach and an easier leap of faith at Windy Point are on at first; fixes for
  the original engine's bugs are off at first.
- "Open in Cartographer", on F11's Game tab, shows where your Avatar has been, in the browser.
- The music is the MT-32's with its ROM images (not included), else the Sound Blaster's.
- **Editor: the live view.** The map follows the running game. F5 plays what was just saved, and Play from
  Here puts the Avatar where you point.
- **Editor: usecode as text**, to change and compile, and scenes as lists of steps.
- **Editor: people.** What they carry, new characters, and conversations made in a form.
- **Editor: maps.** Copy and paste between maps, import from another copy of the game, new maps, and
  painting the ground with the game's own pieces.
- **Editor: sprites, animations, voices and films**, to look at, save and replace.
- **Editor: mods** as small files with only the differences, a check for what would break the game, and
  seven example mods.

Known limits: Linux only. No person has played it through yet (a script has, with teleports), so keep
copies of saves you care about. After changing usecode, start a new game.

## 0.4.0

The editor gets tools for finding things and for seeing what the game's scripts do with them,
and a manual. The packages are as before and need the same: your own copy of the game,
Windows 10 or 11, or Linux with glibc 2.38 or newer.

- **Editor: picking and selecting.** A right-click lists everything drawn at and around the
  pointer, with pictures, to pick buried items from. Ctrl+click, Ctrl+drag and Ctrl+A select
  several items; moving, copying, deleting, flipping and frame changes apply to them all, each
  as one step to undo.
- **Editor: exact moves.** Alt+arrows, Alt+drag and the Item window's Nudge buttons move items
  by single units.
- **Editor: seeing inside.** Heights shows an item's bottom and top; Opacity fades each layer;
  X-ray fades each layer above a height around the pointer.
- **Editor: search.** Find items on one map or in the whole game, by name or by terms such as
  `shape:`, `q:`, `key:` or `is:locked`.
- **Editor: doors and keys.** A key lists the doors it opens and a door its keys, anywhere in
  the game, and the map outlines them; doors edit their key number, lock and open state.
- **Editor: teleporters.** Arrows to where a teleport egg leads on the same map, Go to sender
  on receiving eggs, and map names on the egg labels.
- **Editor: names.** Full names (a person is named before the Avatar meets them), names for
  shapes and maps, shared through File > Export Names and Import Names.
- **Editor: the Usecode tab.** Every usecode class, disassembled, with its calls, branches and
  flags to follow, the items that run it and the classes that call it; the Item window's
  Usecode button opens an item's class there.
- **Editor: the manual** (Help > Manual, F1): using the editor, and what every field means in
  the game, from the decompiled sources; what is inferred is marked as such.
- **Editor:** tooltips that describe each item; the Item window is a dock that stays where it
  is put; monster eggs no longer accept probability or activity values that break the game.

## 0.3.0

The editor reads the game's story state: the usecode's global flags, and items' names as the
game gives them. The packages are as before and need the same: your own copy of the game,
Windows 10 or 11, or Linux with glibc 2.38 or newer.

- **Editor: the Flags tab.** Every global flag the usecode uses, with its value in the saved
  game (changes are saved to its `FLAG.DAT`), the classes that read and write it, where in the
  usecode, with the strings around each use, and names and notes of your own.
- **Editor: item names.** The Item window and the map's tooltip give an item's name as the
  game shows it when looked at, by running the item's look routine from the usecode in a copy
  of the game's interpreter, against its quality, frame and the saved game's flags.

## 0.2.0

The editor can now make the game in another language, with Brazilian Portuguese included. The
packages are as in 0.1.0 and need the same: your own copy of the game, Windows 10 or 11, or
Linux with glibc 2.38 or newer.

- **Editor: File > Apply a Translation.** Makes a translated copy of the English game folder
  from a translation table: the usecode's strings swapped (every branch and call moved to
  match), the letters the language needs added to the fonts from a small font patch, and, by
  choice, the English voices left out so that their lines show as text. The editor comes with
  the Brazilian Portuguese table (`languages/pt_BR.json`) and its font patch. The result is
  the same, byte for byte, as `u8lang.py build`.
- `u8lang.py fontpatch` writes a font patch; `u8lang.py build --keep-voices`; the tool runs
  with `uv run u8lang.py ...`, with no Python to install.

## 0.1.0

The first release of the portable Ultima VIII and its editor, for Windows and Linux (64-bit).
Both need your own copy of the game: nothing of the game is included.

**Ultima VIII, portable** (`ultima8-…`): the decompiled game built for today's systems.

- The whole game, with the emulated Roland MT-32 (given its ROMs, not included) or AdLib for
  music and the Sound Blaster for speech and effects.
- A settings screen (F11): window, scaling, fullscreen, volumes, the game folder.
- Saved games and settings in a home folder of their own; the game folder is only read.
- Every session recorded and replayable exactly (`--replay`), for checking that changes keep
  the game the same.
- The weapon, armour and monster statistics read from the game folder's U8.EXE, so changes
  made with the editor play the same here as in DOS.

**U8 Editor** (`u8edit-…`): an editor for the game's world and data, in Qt 6.

- Every map, drawn as the game draws it, with layers, eggs and their ranges, a minimap and a
  graph of the ways between maps.
- Place, move, copy, delete and change items and eggs; NPCs' places and statistics; the
  weapon, armour and monster tables. Undo and redo. What it saves plays in DOS U8.EXE too.
- Test in the Port (F5): save, and start a new game in the port.

**Also in the repository** (not packaged): `ultima8-portable/editor/tools/lang/`, which makes
a new language from a table of translated strings, with a complete Brazilian Portuguese table;
and the writeups `GAME-MECHANICS.md`, `DECOMPILATION-LESSONS.md` and
`ultima8-portable/PORT-LESSONS.md`.

Needs: Windows 10 or 11 with a Vulkan graphics driver; Linux with glibc 2.38 or newer
(Ubuntu 24.04, Debian 13, Fedora 39 or later).

Known limits: the port's Windows build draws with Vulkan only; macOS builds are not made.

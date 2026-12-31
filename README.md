# Ultima 8 Decompile

Ultima VIII: Pagan (1994), decompiled, in three parts:

- **the decompilation**: C++ and assembly that the original compiler turns back into the last retail `U8.EXE`, with the
  English usecode;
- **a native port** made from those same files, which goes through the same states as the DOS game;
- **u8edit**, an editor for nearly everything in the game, which shows the running game on its map.

You need your own copy of the game: none of it is here.

![u8edit with the game running: the player's screen in green on the map, the Avatar and Devon in green boxes](ultima8-portable/editor/screenshots/live-view.png)

*u8edit following a running game: the green frame is what the player sees.*

## Downloads

**[0.5.0](https://github.com/KarlClinckspoor/Ultima8_DecompPort/releases/tag/0.5.0)** (2026-12-31) has the native port and u8edit in one
package for each system. It needs your own copy of the game: the GOG release, English, U8.EXE 2.13.

| System | Package | Needs |
| --- | --- | --- |
| Windows | `ultima8-0.5.0-windows-x64.zip` | 64-bit Windows 10 (1903) or 11 |
| Linux | `ultima8-0.5.0-linux-x64.tar.gz` | x86-64, glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36 or later) |
| macOS | `ultima8-0.5.0-macos.zip` | macOS 12 or newer, Apple silicon or Intel |

Unpack it anywhere. On Windows and macOS start the programs and choose the game's folder (for u8edit a copy of it, as it writes there); they are not signed, and the package's README says how
to get past the warning. On Linux:

```sh
./u8port --data "/path/to/Ultima 8/ENGLISH"
./u8edit --data "/path/to/a copy of Ultima 8/ENGLISH"    # the editor writes to this folder
```

[Its README.txt](tools/package/README.txt) has the rest, and [CHANGELOG.md](CHANGELOG.md) what each version brought. Versions 0.1.0
to 0.4.0 were of [the first port](#the-first-port) and the editor of then; their tags are here, but no packages.

## The decompilation

`source/` is the work of Jamie Blanks, from [Kitrinx/Ultima8_Decomp](https://github.com/Kitrinx/Ultima8_Decomp), of which this
repository is a fork. The program still held some debug symbols, so most of the file and function names are the original ones.
It is the code of version 2.12, which GOG's 2.13 differs from only in its build date, time and version number. The compiler was Borland C++ 3.1, with a mix of flags. `build.py` rebuilds `U8.EXE` and compares it with the shipped one part by
part: **289 of its 291 parts are the same bytes** as in GOG's 2.13. The other two are that stamp (9 bytes) and the debug data at the
end of the file, which 2.13 does not have. Helper libraries such as the DOS extender were left as binaries, as they are mostly assembly and tell little about
the game. [BUILD.md](BUILD.md) says how to build it.

## The native port

`port/` makes a 64-bit program out of the files in `source/`, for Linux, Windows and macOS. It is not a rewrite: the game's own code is
compiled, and only what spoke to DOS and the hardware is replaced. The aim is a game that cannot be told from the original,
and this is how that is checked:

- **Sessions replayed against DOS.** 60 recorded sessions (fights, spells, conversations, saves, deaths, long walks, a whole game) are played in the DOS
  game and in the port. At each of their 18,473 checkpoints the items, people, flags, clock and both random seeds are the
  same. The screens are compared too: 83 of them differ, all where the game shows or leaves behind the build's date, the free memory
  or the PC's own font. [tests/replay](tests/replay/README.md) lists the sessions.
- **One source for both.** After a change in `source/`, the DOS build must still give the same 289 parts.
- **Assembly against its C++.** Most of the game's assembly routines were rewritten in C++, and run beside the original machine code on thousands of
  random inputs, comparing the memory they leave. [docs/PORT-EXHUME.md](docs/PORT-EXHUME.md) says which could not be tested so.
- **The whole quest.** One of the sessions is a single unbroken game of 2 hours 13 minutes, from New Game to the ending, the same in both at all of its
  11,002 checkpoints, pictures included. A script played it, with mouse and keys; it goes through the game's own passages from map to map, and
  jumps to the next place within one ([what exactly](tests/replay/README.md#the-quest)).
- **On other systems.** GitHub replays all sessions at each change, on Linux, Windows and macOS, and once more with checks for memory faults.
- **Saved games are the DOS game's**, and go both ways.

What this does not prove is said as plainly: the sessions run 76% of the game's functions, and [the rest is listed](docs/COVERAGE.md) by name.
[docs/PROVING.md](docs/PROVING.md) has the method, what may be claimed from it and what may not.

It plays the original's bugs as well. [Fixes](docs/FIXES.md) for bugs of the engine are off unless asked for. Two
[comforts](docs/ENHANCEMENTS.md) are on in normal play and can be turned off: a longer reach, and an easier leap of faith at
Windy Point. Recordings and replays always have the original's behaviour.

F11 opens its settings, and from there: [recording a session](docs/RECORDING.md) for a bug report, the Avatar's way on
[Ultima Cartographer's maps](docs/JOURNEY.md), u8edit on the running game with its list of [mods](ultima8-portable/editor/mods/README.md), and the
[cheats](docs/CHEATS.md) the game's makers left in.

It is in the [downloads](#downloads). [docs/PORT-EXHUME.md](docs/PORT-EXHUME.md) says
[how to build it](docs/PORT-EXHUME.md#building-and-running-it) and how it works, and [RELEASING.md](RELEASING.md) how the package is made.

### Exhume

The port stands on [Exhume](https://github.com/abedegno/Exhume), a toolkit for decompiling old programs byte for byte and porting them
from the same source, which came out of the work on Ultima Underworld. From it come:

- **the proof**: the harness that records a session in DOS, replays it in the port and compares the two;
- **the machine**: stand-ins for Borland's library, the VGA, the BIOS, the timer, the interrupt controllers and the Miles sound drivers,
  so that the game's code finds what it found in 1994;
- **the link** between the running game and the editor, behind the live view.

Exhume's runtime was made for real-mode programs. Ultima VIII is C++ in protected mode, under Phar Lap's 286 DOS extender, so that
support was added in [a fork](https://github.com/KarlClinckspoor/Exhume) (branch `u8-pharlap`, the submodule `exhume/`), kept general and
documented for other games to use. [What was added](docs/PORT-EXHUME.md#what-goes-to-exhume).

### The first port

`ultima8-portable/` is an earlier port, a separate copy of the source converted to portable C++ after the Ultima VII portable
port, for Windows and Linux (its build files cover macOS too, which has not been tried), with emulated MT-32 or AdLib music. Its
saved games are its own, not the DOS game's. The native port replaces it when it is finished. See
[ultima8-portable/README.md](ultima8-portable/README.md) for building and running it, and
[ultima8-portable/PORTING.md](ultima8-portable/PORTING.md) for how it was ported.

## The editor

`ultima8-portable/editor/` is **u8edit**, written in Qt 6. It reads and writes the game's own files the way the game does,
so what it saves plays in DOS U8.EXE as well as in the port. Every change can be undone, and the first save of a file keeps the
original beside it. F1 opens its manual, which also explains what every field means in the game.

![The map with the Avatar selected: maps and minimap on the left, the Item window on the right](ultima8-portable/editor/screenshots/map.png)

*The world, drawn as the game draws it, with everything about the selected item at the right.*

- **World.** Select, move, copy, place and delete items on every map, paint ground with the game's own pieces (the editor
  suggests what fits beside what), see through roofs and walls, and follow teleporters, keys and doors. Import maps from another copy, or
  start from an empty world.
- **People.** Their statistics and what they carry; new characters, with conversations made in a form.
- **Usecode.** The game's scripts as a listing, as a graph, and as C-like text to change and compile, with names and comments of your own.
- **Scenes.** Cutscenes as lists of steps, new ones and the game's own.
- **Story.** Every global flag with who reads and writes it, all the texts, the credits.
- **Art.** Shapes and their properties, a sprite editor with PNG import and export, animations, the interface, fonts and colours.
- **Sound.** Voices, films, tunes and effects: hear them, save them, replace them, or give a voice to someone who had none.
- **Statistics.** The weapon, armour and monster tables inside U8.EXE.
- **Mods.** Check the Mod finds what would break the game. A mod is exported as one small file with only the differences; several can go on one
  copy, and on a translated one. [Seven examples](ultima8-portable/editor/mods/README.md) are ready to use.
- **Translations.** A translated copy of the game from a table of texts; Brazilian Portuguese comes with it.
- **Play.** F5 starts the native port on what was just saved, Play from Here puts the Avatar where you point, and the map follows the game
  ([the live view](docs/LIVE-VIEW.md)).

| | |
|---|---|
| ![Usecode as text: a routine of the key ring in a C-like language](ultima8-portable/editor/screenshots/usecode-source.png) | ![The same class as a graph of blocks joined by branches](ultima8-portable/editor/screenshots/usecode-graph.png) |
| *Usecode as text, to change and compile.* | *A routine as a graph.* |
| ![Scenes: one of the game's own cutscenes as numbered steps](ultima8-portable/editor/screenshots/scenes.png) | ![Flags: every global flag, its value, and the classes that read and write it](ultima8-portable/editor/screenshots/flags.png) |
| *One of the game's own scenes, step by step.* | *Flags: what the story remembers.* |
| ![Voices: who speaks, each line, how long its recording is](ultima8-portable/editor/screenshots/voices.png) | ![Animations: the Avatar's walk, with its steps in a table](ultima8-portable/editor/screenshots/animations.png) |
| *Voices: what is said, and which of it is recorded.* | *Animations, step by step.* |
| ![Map Links: the maps as a graph joined by teleport eggs and usecode](ultima8-portable/editor/screenshots/map-links.png) | |
| *Map Links: how the maps connect.* | |

See [ultima8-portable/editor/README.md](ultima8-portable/editor/README.md) for building, running and using it.

### Limitations

- **Work on a copy of the game folder.** Saving writes into the open folder (the first write of
  each file keeps the original as `name.orig`).
- **Glob items** (the floors and scenery a glob egg puts down) cannot be edited one by one in
  place: a glob is shared by every egg that puts it down. Break the egg apart to edit its items,
  a few eggs at a time: the items then stay loaded with the map, which holds about 7,000.
- **Names are computed, not stored.** They come from running the item's usecode in a copy of the
  interpreter, so a few items fall back to their shape's name or their usecode class.
- **The usecode scan reads bytes, not decoded code**, and keeps only calls whose arguments are all
  constants: transitions made by computed calls are not drawn.
- **After changing usecode**, start a new game: a saved game remembers running scripts by their place in the code.
- **Weapon, armour and monster tables** are found by what editing leaves alone, so they work on the
  retail U8.EXE and may not on a differently patched one.
- **Conversations** of the original game are scripts: the form is for new ones.
- **New maps**: the game takes maps 1 to 255 and a teleport egg reaches any of them. It
  does not clear the screen where a map has nothing, so floor has to fill all that can be seen.
- **Sprites** are written uncompressed, at most 255 pixels wide; new shapes should take the free
  numbers 855 to 1023.
- **Starting maps:** a new game takes the map `U8SAVE.000` was saved on from the save's item cache
  (see the editor README); that map is rebuilt on save, so check edits to it by playing (F5).
- Built and tested on Linux (Ubuntu 22.04, Qt 6.2). On Windows (MSYS2) it was last packaged with 0.4.0, in November 2026; macOS
  has not been tried.

## How the game works

[docs/MECHANICS.md](docs/MECHANICS.md): the game's rules as the code implements them:
events and usecode, time and schedules, conversation, quest flags, statistics and how they
grow, and combat, with the formulas.

[docs/ENGINE.md](docs/ENGINE.md): how U8.EXE works as a program: build, boot, the process kernel and timers, memory, the world and its drawing, input, sound, files, usecode and open questions.

[docs/QUEST_WALKTHROUGH.md](docs/QUEST_WALKTHROUGH.md): all that the quest needs, from the ending back, with the proof
that it can be finished. Spoilers.

## Lessons learned

- [docs/LESSONS-DECOMPILATION.md](docs/LESSONS-DECOMPILATION.md): what working on top of the
  decompilation taught: what the source says and what only the rebuilt executable can, and
  how to check what you learn against the game's own data.
- [ultima8-portable/PORT-LESSONS.md](ultima8-portable/PORT-LESSONS.md): how the portable
  version was made, what went wrong, and what to do differently next time.

# Testing the editor: the plan

What `u8edit-tests` covers today, what it misses, and the suite it should grow into. The game's
data cannot be shipped, so most tests run against a copy of the player's game folder (`U8_DATA`)
and are skipped without one; the plan adds tests that need no game data at all, so that some
checking happens everywhere.

## What there is

`tests/tests.cpp`, one Qt Test program, every test on a fresh copy of the data in a temporary
folder:

| Test | What it checks |
| --- | --- |
| `roundTrip` | every map's FIXED.DAT and NONFIXED.DAT records written back byte for byte |
| `translation` | Mod > Apply a Translation with the Portuguese table: strings, fonts, voices |
| `editInWindow` | the main window driven with the mouse: select, drag, undo, place, delete, a weapon, save |
| `itemNames` | look routines: a key by its quality, Devon by the flags, full names |
| `flags` | FLAG.DAT written and read back |
| `groupEdits` | moving, flipping, copying and deleting several items, each one step to undo |
| `doorsAndKeys` | KEYRING's rule over the whole game; `key:` and `is:door` searches |
| `picking` | the right-click list's order; X-ray passing over faded items |
| `usecodeGenerate` | every routine that decompiles, compiled from its text, gives the shipped bytes |
| `usecodeUnchanged` | every class's text put back unchanged gives the file it came from |
| `usecodeStrings` | a string made longer gives the same file as the translation builder, which moves code its own way |
| `usecodePadded` | a statement that does nothing in every routine: all code moves and still says and does the same |
| `usecodeEdited` | new code, a new routine and a new event, run by the editor's machine, undone, saved |
| `usecodeMistakes` | what is wrong is refused, on its line |
| `usecodeNotes` | a comment on every line of every class is read, put back and kept in its place; none reaches the compiler |
| `usecodeNotesFile` | names and comments follow moved, changed and translated code, undo, and another EUSECODE.FLX |
| `usecodeNaming` | F2 on a variable, a routine and a flag |
| `newMap` | an empty map begun, filled with the mouse, undone, saved and loaded |
| `globEditor` | a new glob filled, moved, copied and changed by mouse and keys, placed on the map; a shared glob changed at every egg or copied for one; eggs and containers refused; undone, saved and read back; the window closed with changes not saved |
| `globViews` | the globs as pictures: listed, filtered, placed, given to an egg, undone; the border around every glob egg holds its items; the player's view against the game's camera and region rules |
| `globPaint` | painting with globs: a drag, a rectangle, a mix by chance, heights, squares replaced or left, a glob taken from the map, a whole map at once, undone, saved and loaded |
| `globFit` | which globs go side by side, learnt from the maps: squares of the game's own asked for, the brush that fits the neighbours, the suggestions under the pointer and as pictures, one given to an egg with its height |
| `scenes` | a scene made step by step, every kind of step, places picked on the map, mistakes refused, undone, called from another class, saved and loaded |
| `playedScenes` | every scene of the game's own opened as steps and put back unchanged; a step of each kind changed, a new one of each kind added |
| `usecodePlaces` | the code of every line of every class, and the line of every piece of code |
| `usecodeRunning` | the running game's scripts listed and marked in the source; not marked in a text typed in or changed since |
| `usecodeStopped` | breakpoints set, moved with changed code and taken away; a stop's calls and each kind of variable shown; steps; going on; refusals |
| `usecodePoints` | conditions, counts, values written down, watches, other things to stop at, values changed or refused, the lines run before |
| `debugWords` | what is written for a condition or a list of values, and what is wrong with it |
| `usecodeTrace` | a class made for it (`tests/data/debuglook.txt`) in the editor's usecode machine and, with `U8_PORT`, stepped through in the real game: every variable the same at every instruction |
| `scenePreview` | a scene of every kind of step played without the game, from the start and from a step, if and else, what is passed over; every scene of the game's own played to its end; the bar over the map, and nothing changed by it |
| `playedScenesPage` | the same in the Scenes tab: names and comments kept, steps added, moved, copied, removed, undone |
| `newClass` | a usecode class for a shape that has none; refused names and numbers; undone |
| `inventory` | every character's things written again are the same bytes; things given, worn, copied, put in bags, taken away, undone, saved and loaded |
| `changedOutside` | a file another program changed is told, not written over without asking, and kept as `.outside` |
| `recovery` | work not saved comes back after a crash, typed text too; put off, damaged, two editors on one game |
| `checkTheMod` | nothing is listed for the game as it came; one of each mistake is, and leads to its place |
| `modDifferences` | what differs between two files, made again from it; two changes of a map's items in one, or refused |
| `modFile` | a change of every kind listed, made into a mod, put on a clean copy: the same game; a second time nothing; damaged and foreign mods refused |
| `modsTogether` | two mods on one copy in either order give the same game; the same thing changed twice is refused |
| `modUsecode` | usecode of two mods together, one calling a routine the other moved |
| `modFollows` | usecode changes that follow the code: three in one routine in every order, a translation, the German file, routines two mods add; the same place changed otherwise is refused |
| `modByContent` | a map's change made with no `.orig` to go by, and two mods that change a flag each of one shape |
| `modWindow` | the list leads to its places; a mod exported, applied over unsaved work and with a player's saved game open, refused |
| `importMap` | a map from another copy of the game with its shapes, glob and usecode, undone, saved and loaded; the same where a mod took the numbers: new ones, and every call still goes to its routine; the window (`U8_IMPORT_SHOT=<file.png>` keeps a picture) |
| `copyPaste` | items with what they hold to another map, by keys and mouse, cut, undone, saved and loaded; globs keep their places, and come along to another game; characters stay; bad clipboards refused |
| `keysAndToolbar` | no two actions have one key; a long Undo does not push the toolbar out of the window |
| `voiceSounds` | every recording read, packed again and read: the same samples; noise at the lengths where the format changes; WAVs; how a line is looked up |
| `voices` | the Voices tab: a recording replaced, added, removed, a voice for someone without one, undone, checked, listed, recovered, saved, loaded |
| `voiceMods` | two mods on one voice in either order, a clash, a damaged mod and one that would write elsewhere |
| `films` | the opening and the ending: timed, drawn the same whichever way they are gone through, their speech, damaged files |
| `usecodeSourcePage` | the Source page: check, apply, undo, a save with a mistake in the text |

`U8_INVENTORY_OUT=<file>` makes `inventory` write its saved game, and `U8_INVENTORY_SHOT=<file.png>` a picture of the
window.

`U8_MOD_OUT=<file>` makes `modFile` write its mod, and `U8_CHANGES_SHOT=<file.png>` makes `modWindow` save a picture of the
list.

`U8_VOICES_SHOT=<file.png>` makes `voices` save a picture of its tab, and `U8_FILM_SHOT` does it for `films`.

`U8_SCENE_SHOT=<file.png>` makes `scenes` save a picture of its tab.

`U8_GLOB_SHOT=<file.png>` makes `globViews` save pictures of the borders, the picker and a glob being placed.

`U8_PAINT_SHOT=<file.png>` makes `globPaint` save pictures of a stroke and of a rectangle painted.

`U8_FIT_SHOT=<file.png>` makes `globFit` save pictures of a map the brush filled and of the suggestions.

`U8_GLOBEDIT_SHOT=<file.png>` makes `globEditor` save a picture of its tab.

`U8_NEWMAP_OUT=<file>` makes `newMap` write its FIXED.DAT: map 1 has a floor from 15360 to 16384. In a copy of the
game folder, the session `teleport` with its four recorded numbers changed to 15871, 15871, 0, 1 puts the Avatar on it.

`U8_PADDED_OUT=<file>` makes `usecodePadded` write its usecode. Put in a copy of the game folder, the
replay sessions (`tests/replay`) played by the port on it must give the same results as on the original.

Gaps: no test runs without the game data; the drawing is never compared with what it should look
like; the right-click menu, the rubber band, the keys, the Item window's fields and Nudge, the
Search dock and the manual are not driven; nothing checks that what the editor saves plays in the
game; nothing measures speed; there is no continuous integration for the editor.

`tests/rules.cpp` is a second program, `u8edit-rules`: one test for each finding of the review of 2026-12-26 (what the game
cannot take and the editor must not write), and the round trips of the files added then: animations, texts, credits,
interface, colours, the Avatar, copied characters. `U8_SAVES=<folder of saved games>` gives `inProgress` real ones, and
`U8_SHOTS=<folder>` saves pictures of the views.

## The suite

### 1. Without game data (runs everywhere, every build)

Small synthetic files made by the tests themselves:

- **Flex files**: records in, the same records out; the checksum (`FlexFile::getChecksum`) right
  after every change; record 0 and 1 kept where EUSECODE.FLX keeps them.
- **TYPEFLAG.DAT decoding**: one record per bit, each landing in its field (Borland bit-field
  order); the footpad rules (`getWorldSize`: a loose shape is never flat).
- **Item records**: the 16-byte layout, contained items after their container, glob items never
  written.
- **Screen projection**: `toScreen` and `toWorld` undo each other; `DL_ItemNode::compare` on hand-made
  pairs (side by side, stacked, the tie-breakers).
- **The search language**: every term, quoting, hexadecimal numbers, unknown terms refused.
- **Names**: the names file written and read back; bad lines refused with their line number.
- **The usecode machine**: hand-assembled routines for each opcode the look events use; flags read
  with every width.

### 2. With the game data (as today)

- **Every map, every file**: load, save untouched, compare bytes (FIXED.DAT, NONFIXED.DAT,
  ITEMCACH.DAT, NPCDATA.DAT, FLAG.DAT, U8.EXE's tables), for the starting save and a game in progress.
- **Random edits and undo**: a seeded sequence of a few hundred edits (move, add, delete, copy,
  shape changes that cross FIXED/NONFIXED, flips, NPC statistics, flags, tables), then undo all:
  the files saved must equal the originals. Redo all and save: loading gives the same world.
- **Names over the whole game**: every item's look name computed without the run limit tripping;
  a list of known names (keys, the people of Tenebrae) checked in full and in save mode.
- **Transitions**: the count of teleport eggs, usecode teleports and missing destinations, against
  numbers recorded once (they change only when the data does).
- **Keys and doors**: every key with a door, every locked door with a key, written to a report;
  the numbers recorded.

### 3. Drawing (golden images)

- Render fixed views (a corner of map 3 at zoom 1, the whole of a small map, heights shown, X-ray at
  a point, each layer at half opacity) to images and compare them with images recorded once, by a
  hash and, when that differs, by the share of pixels that differ (fonts and smoothing vary between
  platforms; overlays are compared without labels).
- The overview image and the minimap the same way.

### 4. The interface (QTest, offscreen)

- **Map**: right-click a pile and choose the third entry; Ctrl+click two items and drag them;
  Ctrl+drag a box; Ctrl+A; Alt+arrows and Page Up/Down with Shift and Alt; Delete, Ctrl+D, F, `[`
  `]` on a selection; Esc. Each checks the world and the undo stack.
- **Item window**: every field of every egg kind, a door and a key, typed into and undone; Nudge
  with each step; Go to destination and Go to sender (one and several senders); Find key N.
- **Search dock**: this map and every map, inside containers or not, sorting by map, double-click
  showing the item.
- **Names**: naming a map and a shape, Export and Import Names, Full Names on and off.
- **Manual**: it opens from Help, every link inside it leads somewhere, every brown passage has a
  tooltip.
- **Settings**: the window's layout, snap, nudge step and X-ray settings survive a restart.

### 5. Against the game

- **In the port**: save an edit (an item placed, a door unlocked, a monster egg changed, a teleport
  egg moved), start the port headless on it with scripted input (it already takes scripted input
  and writes a state digest), and check the item is where it was put, the door opens, the Avatar
  arrives at the moved egg.
- **In DOS**: the same saves started in DOSBox-X with the original U8.EXE, for the files the
  original reads (a smoke test that it loads and the first frames match the port's).

### 6. Speed

- Opening the largest map, a whole-game search for a word and for `key:N`, a right-click on the
  densest pile, and a full save, each timed with `QBENCHMARK`; a failure when one is more than
  twice its recorded time.

### 7. Where they run

| Where | What |
| --- | --- |
| every push (CI) | part 1 on Windows (MSYS2 UCRT64), Ubuntu 22.04 (Qt 6.2, the oldest supported) and Ubuntu 24.04; a build with `-Werror` |
| before a release, by hand | parts 2 to 6 with the game data, on Windows and Linux |
| with a sanitizer build | parts 1, 2 and 4 under AddressSanitizer and UndefinedBehaviorSanitizer on Linux |

The game data stays on the machine of whoever runs the tests; CI never sees it.

## Order of work

1. Split `tests.cpp` into a data-free program and the one that needs the game, with a CMake test
   for each (`ctest`), and the CI workflow for the data-free one.
2. Random edits and undo (part 2): it finds the worst bugs for the least code.
3. The interface tests for the new map tools and the Item window (part 4).
4. Golden images (part 3).
5. The port round trip (part 5) and the benchmarks (part 6).

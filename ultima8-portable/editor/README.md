# U8 Editor (u8edit)

An editor for Ultima VIII's world and game data, for making new games out of it. It reads and
writes the game's own files the way the game does (the decompiled sources in `../game/item` and
`../game/u8` are the reference for every format), so what it saves plays in DOS U8.EXE as well as
in the port. "The port" here is the native one, `u8port`, made from `port/` and `source/` at the
top of the repository; F5 starts that one, not the older `Ultima8` of `ultima8-portable/`.

A ready-made build for Linux comes in the native port's package
([Downloads](../../README.md#downloads)).

![A game started from the editor: the player's screen in green on the map](screenshots/live-view.png)

*A game started from the editor. More pictures are in the [project's README](../../README.md#the-editor).*

## Building

It needs Qt 6.2 or newer (Widgets and Network, both in Qt's base package; built and tested with 6.2.4 on Ubuntu 22.04 and 6.12 on
MSYS2) and CMake. It is a project of its own, apart from the
game. From the repository's top folder:

    cmake -S ultima8-portable/editor -B build/editor -DCMAKE_BUILD_TYPE=Release
    cmake --build build/editor

### Windows, with MSYS2

[MSYS2](https://www.msys2.org) installs Qt, the compiler and CMake from its package manager,
with no Qt account or installer. Use its **UCRT64** terminal (the *MSYS* terminal is for
MSYS2's own tools, and its packages do not make Windows programs):

    pacman -Syu
    pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-tools,qt6-translations}

`pacman -Syu` may close the terminal to finish updating itself: open UCRT64 again and run it
once more before the second line. Install every package with the same `ucrt-x86_64` prefix;
packages for another environment (`x86_64` is MINGW64's) do not mix.

Then, from the repository's top folder (MSYS2 names `C:\` as `/c/`):

    cmake -S ultima8-portable/editor -B build/editor -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build/editor
    ./build/editor/u8edit --data /c/path/to/Ultima8/ENGLISH

Started from the UCRT64 terminal it finds Qt's DLLs on that terminal's `PATH`. To start it by
double-clicking, or to copy it elsewhere, put the DLLs it needs beside it:

    windeployqt6 build/editor/u8edit.exe
    ldd build/editor/u8edit.exe build/editor/*/*.dll |
        grep -i ucrt64 | awk '{print $3}' | sort -u | xargs -I{} cp {} build/editor/

`windeployqt6` copies Qt's own DLLs and plug-ins. The `ldd` line copies the rest that MSYS2
builds need and `windeployqt6` leaves out: the compiler's run-time (`libstdc++-6.dll`,
`libgcc_s_seh-1.dll`, `libwinpthread-1.dll`) and the libraries Qt uses (ICU, FreeType,
HarfBuzz, zlib, ...). `windeployqt6` stops with *Cannot open .../translations/catalogs.json*
when `qt6-translations` is not installed: install it, or add `--no-translations`.

Qt here is LGPL: it stays in its own DLLs beside `u8edit.exe`, which is how the LGPL lets it
be shipped with a program.

### Windows, with Qt's installer

Point CMake at Qt with `-DCMAKE_PREFIX_PATH=C:\Qt\6.x\msvc2022_64` and run `windeployqt` on
the result to ship it.

### Linux

Qt 6.2 or newer from the distribution, with a C++17 compiler, CMake 3.19 or newer and Ninja.
On Ubuntu 22.04 or newer, Debian 12 or newer, and in WSL (Ubuntu) on Windows:

    sudo apt install build-essential cmake ninja-build qt6-base-dev libgl1-mesa-dev

`libgl1-mesa-dev` is there because Qt's CMake files look for OpenGL headers even for a Widgets
program. On Fedora the packages are `gcc-c++ cmake ninja-build qt6-qtbase-devel`, on Arch
`base-devel cmake ninja qt6-base`. Then, from the repository's top folder:

    cmake -S ultima8-portable/editor -B build/editor -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build/editor
    ./build/editor/u8edit --data ~/games/ultima8

The program uses the system's Qt, so it runs where it was built. In WSL it opens its window
through WSLg (Windows 11, or Windows 10 with a recent WSL); a game folder on the Windows side is
under `/mnt/c/...`.

### Running the tests

`-DU8EDIT_TESTS=ON` also builds `u8edit-tests` (Qt Test comes with the packages above). It
copies the game folder given in `U8_DATA` to a temporary folder and works on the copy, so the
game folder is left alone; without `U8_DATA` it skips everything. `QT_QPA_PLATFORM=offscreen`
runs it without opening windows:

    cmake -S ultima8-portable/editor -B build/editor -G Ninja -DCMAKE_BUILD_TYPE=Release -DU8EDIT_TESTS=ON
    cmake --build build/editor
    U8_DATA=~/games/ultima8 QT_QPA_PLATFORM=offscreen ./build/editor/u8edit-tests

On Windows (MSYS2 UCRT64), the build folder holds only the plug-ins `windeployqt6` copied, which
do not include *offscreen*; point Qt at MSYS2's own plug-ins, and give the paths as Windows
paths:

    export QT_PLUGIN_PATH=C:/msys64/ucrt64/share/qt6/plugins
    U8_DATA='C:\path\to\Ultima8\ENGLISH' QT_QPA_PLATFORM=offscreen ./build/editor/u8edit-tests -o results.txt,txt

The program is a Windows program, so in MSYS2 its output goes to the file given with `-o` rather
than to the terminal. [TESTING.md](TESTING.md) has what the tests cover and the plan for more.

## Running

    u8edit [--data <game folder>] [--save <U8SAVE.nnn or a GAMEDAT folder>] [--map <n>]

Without `--data` it tries `U8_DATA`, then the folder it used last, then the folder the port
remembers (`data=` in the port's `u8port.cfg`), and then asks.

**Work on a copy of the game folder.** Saving changes the files in the folder that is open
(the first time each file is written, the original is kept beside it as `name.orig`).

    u8edit [--data <game folder>] [--save <file>] --check

prints what would go wrong in the game (below, Check the Mod) and quits: 0 when there are no errors, 1 when
there are, 2 when the game cannot be read.

    u8edit [--data <game folder>] --changes
    u8edit [--data <game folder>] --export-mod <file.u8mod> [--mod-name <name>] [--mod-author <name>] [--mod-about <text>]
    u8edit [--data <game folder>] --apply-mod <file.u8mod>

list what differs from the original game, write it as a mod, and put a mod on a game folder and save (below,
Mods). They quit with 0 when done, 1 when there is nothing to write or something is in the mod's way (it is
printed, and nothing is changed), and 2 when a file cannot be read or written. `--apply-mod` may be repeated.

    u8edit [--data <game folder>] --export-names <file>

writes the names of the items and people for Ultima Cartographer ([docs/JOURNEY.md](../../docs/JOURNEY.md)) and quits. `u8edit --help`
lists the options that choose what the window shows.

## What it edits, and where it goes

| What | File | Notes |
|------|------|-------|
| Fixed items: land, walls, buildings, eggs | `STATIC/FIXED.DAT` | shared by every game |
| Movable items | `NONFIXED.DAT` in the saved game | |
| NPCs: where they stand, frame, flags, what they carry | `ITEMCACH.DAT` in the saved game | what they wear is in `NPCDATA.DAT` too |
| NPC strength, dexterity, intelligence, hit points, mana, alignment, flags | `NPCDATA.DAT` in the saved game | |
| Weapons, armour, monsters | `U8.EXE` | tables in the program's data; see below |
| Global flags (the story so far) | `FLAG.DAT` in the saved game | written when a flag is changed; `U8SAVE.000` has none, so a new game starts with every flag 0 |
| Shapes' sizes and flags | `STATIC/TYPEFLAG.DAT` | shared by every game; the family and the fixed flag only while nothing in the game is of the shape |
| Shapes' pictures (frames) | `STATIC/U8SHAPES.FLX` | shared by every game; written uncompressed |
| Globs: what glob eggs put down, new ones, and ones made from placed items | `STATIC/GLOB.FLX` | shared by every game; changing a glob changes it at every egg that has it |
| Names and comments given to the usecode | `USECODE/EUSECODE.notes.json` | the game does not read it |
| Names of maps, shapes and flags, and notes on flags | `u8edit-names.json` in the game's folder | the game does not read it |
| Scenes: cutscenes made of steps | `USECODE/EUSECODE.FLX`, their eggs in the saved game | the steps are in `EUSECODE.notes.json`. The game's own scenes open as steps too; a change there is made in that line of their usecode alone |
| Recordings of what is said | `SOUND/E<shape>.FLX` | shared by every game; a new file for a shape without one, which the game finds by itself |
| Tunes and sound effects | `SOUND/MUSIC.FLX`, `SOUND/SOUND.FLX` | shared by every game |
| Films | `STATIC/*.SKF` | shared by every game |
| Animations, and where weapons are held in them | `STATIC/ANIM.DAT`, `STATIC/WPNOVLAY.DAT` | shared by every game |
| The interface's pictures, the pointer, the fonts | `STATIC/U8GUMPS.FLX`, `GUMPAGE.DAT`, `U8MOUSE.SHP`, `U8FONTS.FLX` | shared by every game |
| Colours | `STATIC/U8PAL.PAL`, `STATIC/XFORMPAL.DAT` | shared by every game |
| Credits and quotes | `STATIC/ECREDITS.DAT`, `STATIC/QUOTES.DAT` | shared by every game |
| The Avatar's name and progress | `AVATAR.DAT` in the saved game | no name in `U8SAVE.000`: the game would skip its beginning |
| Usecode: the scripts | `USECODE/EUSECODE.FLX` | shared by every game; unchanged routines keep their bytes; start a new game after changing it |

The saved game is `SAVEGAME/U8SAVE.000` unless another is opened: every new game starts from it.
File > Open the Game in Progress edits `GAMEDAT` (the game the DOS version continues) instead.

A new item goes in `FIXED.DAT` when its shape is fixed (`TYPEFLAG.DAT`), else in
`NONFIXED.DAT`; an item put in a container goes where the container is. Changing an item's shape
moves it between the files when that changes. Glob items (the floors and scenery a glob egg puts
down) cannot be edited on the map: change the glob in the Globs tab (Ctrl+E), which changes it
at every egg that has it, or for one egg after giving it a copy; move or delete the glob egg, pick another glob, or
break the egg apart (Map > Break Apart the Glob Egg), which puts its items on the map as items of
their own. They then stay loaded with the map and count against what it can hold, and the
GLOBSWAP and REGWIPER routines treat them as placed items. Map > Make Globs from the Selection
does the opposite: selected fixed scenery becomes one glob egg a 512-unit region, with a glob in
`GLOB.FLX` (shared when two regions hold the same items); what a glob cannot keep (a quality,
flags, contents, eggs) is left as it is. The manual has more.

### The map the starting save was made on

`U8SAVE.000` was saved with map 3 loaded, and a new game takes map 3 from the save's item cache,
not from `FIXED.DAT` and `NONFIXED.DAT`. The editor shows map 3's movable items from that cache.
When map 3 changes, saving loads it into the cache again from the files just written, as
`ItemCache::loadMapLevel` would, and marks no region as loaded, so the game brings in the regions
around the avatar itself (and expands their globs) when it starts. The same goes for whichever
map another saved game was made on.

### Weapons, armour and monsters

Their statistics are not in any data file: they are tables in U8.EXE's data segment
(`u8/wpncache.cpp`, `u8/armordat.cpp`, `u8/mondata.cpp`). The editor finds them by what editing
leaves alone (the weapon shapes, the monster shapes, the ends of the armour lists) and changes
only their bytes, so DOS U8.EXE plays with the new numbers. The port reads the same tables from
U8.EXE in the game folder when it starts (`port/exetables.cpp`) and says so on its console
when they differ from the original ones.

- Weapons: a hit does strength / 5 + base damage + 0 to the random bonus; dexterity bonuses for
  attack and defence, an armour class bonus, and damage type bits (normal, blade, blunt, fire,
  undead, magic, slayer, pierce, falling).
- Armour: the armour class each piece adds, by its frame: the game reads the number at frame / 2,
  so frames 2n and 2n+1 share one.
- Monsters: what monster eggs and the like make: hit points, dexterity and damage between a
  minimum and a maximum, armour class, alignment, damage type and the damage types it defends
  against.

## Using it

The middle of the window has five workspaces, each with its views: **World** (Map, Map Links), **Story** (Usecode, Scenes,
Flags, Texts, Credits), **Art** (Shapes, Globs, Animations, Interface, Colours), **Sound** (Voices, Films, Tunes, Effects) and
**Statistics**. The panels at the sides belong to the map.

- **Maps** (left): every map with items, with counts and the number of teleport eggs leading out.
  Double-click a name (or press F2) to name a map; names are saved beside the game, in `u8edit-names.json`, and
  show wherever the map is named (egg labels, the Item window, search results, the graph).
  People lists the named NPCs standing on the map, to tell maps apart. File > Export Names and
  Import Names write and read the map and shape names as a text file (`map 5 = name`,
  `shape 82 = name`), to share them with a mod.
- **Map**: drawn in the game's own order (`DL_ItemNode::compare`). Drag to move the view, wheel
  to zoom, arrow keys to move, `+`/`-` to zoom, `1` for actual size, `0` for the whole map.
  Click an item to select it and see it in the Item window. Hover over an item for its name.
  - **Right-click** lists everything drawn at and around the pointer, the topmost first, with
    pictures: pointing at an entry highlights it on the map, choosing it selects it (Ctrl: adds
    it to the selection), and "Select All of These" takes them all. Items buried in a pile need
    no layers hidden.
  - Ctrl+click adds an item to the selection or takes it away, Ctrl+drag selects what a box
    holds, Ctrl+A everything in the view. Moves, Delete, Ctrl+D, F and `[` `]` apply to all
    selected items, each as one step to undo.
  - Drag the selection to move it; Shift+drag moves it up and down, Alt+drag ignores the snap.
  - Ctrl+arrows move it along the world's x and y by the snap, Alt+arrows by 1; Page Up/Down
    raise and lower it by 8 (Shift or Alt: by 1). The Item window's Nudge buttons do the same in
    steps of 1 to 64.
  - Delete deletes it (and what it holds), Ctrl+D copies it, F flips it, `[` and `]` change its
    frame.
  - Ctrl+C and Ctrl+X copy and cut the selection with all it holds. Ctrl+V hangs it on the pointer, on this map,
    another, or in another editor with another copy of the game: click to put it down (the wheel raises and lowers
    it). Ctrl+Shift+V puts it at once at the coordinates it was copied from. With a glob egg among the items they
    move in steps of 512, the globs' own; a glob the other game does not have comes along under a free number.
    The single items of a glob are not copied, nor are characters: Map > Copy a Character does those.
  - Map > Import a Map brings a whole map from another copy of the game under a free number, with the globs,
    shapes and usecode classes this one lacks, renumbered where the numbers are taken. Characters stay behind.
  - Snap (toolbar) sets the step for moves and placing, in world units.
  - Show (toolbar, or View > Show) shows and hides fixed, glob, movable and NPC items, eggs (with where each
    hatches and what it does), and invisible items. "Roof below" hides what is above a height,
    as the game does inside buildings. Opacity has a slider for each layer, to see through walls
    and roofs.
  - Heights (H) draws the bottom (blue) and top (orange) of the selected items and the one under
    the pointer, with their heights.
  - Glob Borders (G) draws a border around every glob egg and the items it puts down. Player's View
    (V) shows the 320 by 200 screen the player sees from the selected item or the pointer, and the
    area the game runs around it.
  - Map > Globs (Ctrl+Shift+G) shows every glob as a picture, to place one or give it to the
    selected glob egg. The Globs tab (Ctrl+E) edits one item by item, or makes a new one.
    Paint on the Map there puts them down by dragging, one to a 512-unit square, in place of what the square
    had or only where it is empty; Shift+drag fills a rectangle, several chosen globs are mixed by chance, and
    Ctrl+click takes the glob and height from the map. A stroke is one step to undo.
    What the game's maps have side by side is learnt when the game is loaded: Fit the Neighbours lets the
    brush choose what goes with the squares around, ] and [ step through suggestions for the square under the
    pointer, and F, or "What fits the square" with a glob egg selected, lists them as pictures.
  - Collision (C) draws every item as the box the game collides with (its TYPEFLAG.DAT size):
    solid items orange, the rest faint blue, what can be stood on with a green top.
  - X-ray (X) fades what is at or above a height in a circle around the pointer (X-ray Settings sets
    the height and the radius, and Fade how much of each layer still shows, as Opacity does; at
    the left a layer is left out). A click inside the circle
    passes over what is faded.
  - Hovering over a teleport egg (or selecting it) draws an arrow to where it leads on the same
    map, or from the eggs that lead to it. Selecting a key outlines the doors it opens in cyan;
    selecting a door outlines its keys (or what holds them).
- **Shapes** (right): every shape, filtered by number, usecode name or family. Pick one and a
  frame, then Place (or double-click, or press P over the map) and click on the map; a new item
  stands on what is under the mouse, and the wheel raises and lowers it (by 8, Shift: by 1;
  Ctrl+wheel zooms). Heights stays on while placing. A generic shape (floors, ground) is placed as
  a block of columns x rows copies (Block, 3 x 3 to begin with), one step to undo. Right-click or
  Esc stops placing. I picks the selected item's shape.
  - **Properties** (or Map > Shape Properties): the shape's TYPEFLAG.DAT record over its picture:
    the box the game moves, collides and sorts by (x and y in steps of 32, height in steps of 8),
    its flags, weight, volume and animation. A change holds for every item of the shape.
  - **Sprite** (or Map > Shape Sprite): the shape's frames in a window of their own: paint with
    the game's palette, set each frame's size and hot spot, add, copy, delete and reorder frames,
    import PNG images (colours mapped to the palette) and export them (with their hot spots), and
    write them to this or another shape (855 to 1023 are free). What the game cannot draw is
    refused (wider than 255, taller than 400, over 64 KB); what may look wrong is a warning (a
    picture well outside the box, a translucent shape without the blending colours, more than 256
    frames on an item, a shape number from 1024).
- **Names**: an item's name is what the game shows when the Avatar looks at it: the editor runs
  the item's look routine from the usecode (in a small copy of the game's usecode interpreter)
  against the item's quality, frame and the saved game's flags, so a key says which door it
  opens and Devon is "man" until the flags say the Avatar knows him. With View > Full Names (on
  by default) the routine runs with every flag set, so Devon is "Devon" from the start; the
  tooltip and the Item window also give the name in the open saved game when it differs. Items
  whose usecode has no look routine (most scenery) go by the name given to their shape (in the
  Item window's Name box), else by their usecode class, made readable.
- **Items** (right, beside Shapes; Ctrl+F): the open map's items as a list, filtered as you type
  in the same terms as Search and by the Look in buttons (Fixed, Globs, Movable, NPCs). Click an
  item to select it; the map's selection is the list's current row.
- **Search the Game** (Edit, Ctrl+Shift+F, a window of its own): finds items in every map, inside
  containers too. Words match names, classes, families and shape names; a number alone is a shape; `shape:`,
  `frame:`, `q:`, `npc:`, `mapnum:`, `id:` (teleport, usecode or monster egg id), `key:N` (the
  keys of number N and the doors they open), `family:`, `class:` and `is:door`, `key`, `locked`,
  `egg`, `npc`, `invisible`, `contained`, `fixed`, `movable` narrow it. Double-click a result to
  show it. The Look in buttons (Fixed, Globs, Movable, NPCs) leave kinds of item out: glob items
  are most of the items on many maps. A long search runs in slices, so the window keeps
  answering, and Find turns into Stop while it runs.
- **Item** (a dock; drag it anywhere or float it, and the editor remembers; View > Reset the
  Layout puts the docks back): the Edit tab changes the item: its position, shape, frame, quality, npcNum,
  mapNum and flags, and in plain terms what it does as an egg: a teleport egg's destination map,
  teleport id, fade and hatch range; a monster egg's monster, count, probability and activity; a
  usecode egg's type; a glob egg's glob. An NPC also shows its statistics. The Details tab shows
  everything about it, with links (double-click) to its container, glob egg, contents and the
  transitions it is part of. A sending teleport egg has "Go to destination"; a receiving one "Go
  to sender" (a menu when there are several). A key lists the doors it opens and a door its
  keys, anywhere in the game, with "Find key N" to search for them; a door's Edit tab has its key
  number, lock and open state (quality's low byte, 0x400 and 0x100).
- **Minimap**: the whole map with the view's area and the teleport eggs (orange sends, green
  receives). Click or drag to move.
- **Map Links** (the World workspace): the maps as a graph. Solid arrows are teleport eggs; dashed ones usecode that
  calls `teleportToEgg` with constant arguments; dotted ones (off by default) usecode that calls
  `Npc::teleport` with a fixed place, which also moves NPCs off stage. Hover an arrow for the
  ways it stands for; double-click to go to the first. Double-click a map to open it. Drag maps
  to tidy the picture; the places are kept.
- **Statistics**: the weapon, armour and monster tables and the NPCs' statistics, to type into.
- **Usecode** (View > Usecode, Ctrl+U): every usecode class with its events and how many items
  run it; a class's code disassembled an instruction a line (intrinsics by name, strings, flags),
  with its branches, calls and spawns as links to follow and its flags linked to the Flags tab;
  below it the items on the maps that run the class and the classes that call it. **Graph**
  shows a routine as IDA does: blocks of instructions joined by its branches (green when the
  test holds, red when it fails, blue for go to), loops round the left; a flag read has a red
  arrow coming into its line, a write a green arrow going out. **Source** shows the class as
  C-like text to change: Check lists what is wrong by line, Apply compiles the routines that
  changed, points every call in the file at where the code is now, and is one step to undo.
  Routines can be added, and events a class did not have. **F2** names the variable, routine or
  flag under the cursor everywhere it is used; names and comments are kept beside the usecode, in
  `EUSECODE.notes.json`. The manual has the language. The Item
  window's Usecode button, and its Details rows for each event, open an item's class there.
- **Voices** (View > Voices, Ctrl+Shift+O): what each character says, which of it is recorded and for how long. Listen,
  save a recording as a WAV, put a WAV in for a line (new, or in place of the one there), or take one out, which shows
  the line as text again. Someone without a voice gets one with the first recording. The game does the rest: it needs
  no change in the program, so voices go in a `.u8mod` like anything else. Any plain WAV will do; it is made mono, 11,111
  samples a second and 8 bits, as the game's own are, and packed as they are. Playing uses what the computer has
  (Windows itself, `afplay`, or `pw-play`, `paplay`, `aplay`, `ffplay` or `play`).
- **Films** (View > Films, Ctrl+Shift+I): the opening and the ending, played with their speech, stopped, and looked through
  picture by picture, with a list of what happens when. A picture can be saved as a PNG and what is said as a WAV. A film can
  be skipped, replaced with another SKF file, or made from pictures shown one after the other with a tune.
- **Tunes** and **Effects** (the Sound workspace): the game's music and sound effects, to hear, to save as MIDI or WAV, and to
  replace with a MIDI or WAV file. A tune with an instrument the game does not have is refused: the game would stop.
- **Texts** (View > Texts): every text of the scripts in one list, to find, change, and replace in all that are shown. A text
  changes everywhere its class has it, since scripts tell questions apart by their text. Names and comments stay in place.
- **Credits** (View > Credits and Quotes): the texts that roll up the screen.
- **Animations** (the Art workspace): what characters and monsters do, played, changed step by step, given to another shape;
  and where the Avatar holds each weapon. The Avatar's animations with a weapon keep their number of steps.
- **Interface** (the Art workspace): the pictures of the game's windows and buttons, the mouse pointer and the fonts, opened
  in the sprite window; and where a container's window shows what is in it.
- **Colours** (the Art workspace): the palette, and how each see-through colour mixes with what is under it.
- **Characters** (Map menu): Add a Character, Copy a Character (looks, statistics and things; the script is a new one that says
  the name), Conversation (greeting, questions, answers and flags as a form), Take the Character Away, and The Avatar (the
  name, except in the starting save, and how near each statistic is to going up).
- **A new adventure** (Map menu): Empty the World takes everything off every map, and Start the Game Here makes a new game
  begin at the place of your choice. File > Make a Working Copy copies the whole game folder first, to work in.
- **Flags** (View > Flags, Ctrl+L): every global flag the usecode reads or writes (445 of
  them), with its value in the open saved game, the classes that read and write it, and a name
  and notes of your own (saved in `u8edit-names.json` too; a few the editor knows
  are filled in, greyed). Type a value to change it; it is saved to the saved game's
  `FLAG.DAT`. Search by number, name, notes or class, or show only the flags that are not 0.
  Double-click a flag's number or its classes for every place the usecode uses it, with the
  routine and the strings around it, which usually say what the flag means.
- **Mod > Apply a Translation** makes a translated copy of the English game folder from a
  translation table: the dialogue, books, signs and item names, the letters the language needs
  added to the fonts, and (by choice) the English voices left out, so that their lines show as
  text. The Brazilian Portuguese table comes with the editor (`languages/` beside it); see
  `tools/lang/README.md`.
- **Edit > Undo/Redo** take back any change; **File > Save** (Ctrl+S) writes them.
- **Help > Manual** (F1) explains the editor and what every field means in the game, from the
  decompiled sources; what is inferred rather than read plainly from the code is brown, with a
  tooltip saying why. The map's tooltip, the right-click list and the search results describe
  each item in plain words, and every field in the Item window has a tooltip.
- **Mod > Check the Mod** (Ctrl+K) lists what would go wrong in the game, errors first: too many items on a
  map, items the game drops when it loads the map, eggs that lead nowhere or run nothing, globs and pictures that are not there, monster eggs that make
  nothing, locked doors without a key, scenes nothing starts, lines whose end is lost because only the beginning is recorded. What the original game has too (from the `.orig`
  files) is left out unless asked for. Double-click a line to go there.
- **Mod > What Changed** lists what differs from the original game (the `.orig` files), map by map: items new,
  changed and gone, characters, globs, usecode routines, shapes, statistics, flags, recordings, names. Double-click a line to go there.
- **Mods**: **Mod > Export the Mod** writes those changes to one file (`.u8mod`), and **Mod > Apply a Mod** puts
  one on another copy of the game, as work to look at and save. See [Mods](#mods).
- **Changes made by another program**: when one of the open files changes on the disk (another editor, the
  game, a copied file), a bar over the tabs says so and can load the game again. Saving then asks first, writes
  nothing if the answer is no, and otherwise keeps the other program's version as `name.outside`.
- **Recovery**: work not saved is kept in the editor's own data folder up to 15 seconds after a change, and
  offered when the same game and saved game are next opened after a crash. Text typed in the Source page is
  kept too; text still being typed in a scene's step is not until the step is left.
- **Play > Start** (F5) saves, then starts the port (`u8port` beside `u8edit` or one
  level up, or the one chosen with Play > Choose the Port Program) on a home folder of its own
  holding only the edited saved game, so it begins a new game from what was saved.

## Mods

Seven ready to apply are in [`mods/`](mods/README.md). **Mod > Mods That Come with It** lists them, shows which are on already, and puts
on the ones you tick. The port opens the same list from its settings screen (F11, Fixes, Mods, in u8edit).

A `.u8mod` file has the difference between a game folder and the original game: of each file only the records
that changed, and of those only the bytes that differ. What the original has nothing of (the names, and the
usecode's names, comments and scenes) is in it whole. Saved or not, what is in the editor is what is exported.
Of the saved games it has only the one new games start from (`SAVEGAME/U8SAVE.000`).

Applying one checks that each record is as the mod expects it, by its SHA-1:

- as in the original: the change is made;
- as the mod leaves it: nothing to do, so applying a mod twice does no harm;
- changed by something else: the two changes are put together when they are apart: other items of a map, other
  flags or numbers of a shape in `TYPEFLAG.DAT`, other bytes of `U8.EXE`, `NPCDATA.DAT` and `FLAG.DAT`. This goes by
  the `.orig` file; without one, by what the mod says was there: an item is looked for wherever it is now in
  the map, and bytes must be as they were. A glob or a shape's pictures are one mod's or the other's.

Recordings go by what is said, not by their place in the file: mods that record other lines of one character go
together, in any order, also where a copy has no voices (a translation).

**Usecode follows the code.** Of a class the game had, a mod has the instructions that changed in each routine, with
the routine's other instructions, a hash each, as the context (`src/data/ucpatch.h`). Texts, offsets and line
numbers are not part of the context. So a change finds its place:

- in a translation: code goes in, and only a text the mod itself changes is left as it is there, which is said;
- in a class, or a routine, that another mod changed elsewhere. All that it takes out, and the instruction on
  each side, must still be there and together; if not, it is in the way. Two mods can each add routines to a class;
- where another mod moved the routine that is called: calls are to the first, second.. routine of a class;
- in `FUSECODE.FLX` and `GUSECODE.FLX` beside `EUSECODE.FLX`, which get what the English one gets. A mod exported
  from a folder that has them, with their `.orig` files, has what differs only there too. (The editor itself edits
  the English one.)

A class the original has not goes in whole.

Anything in the way is listed and then nothing at all is changed. Also in the way: a map with more items than the
game can load, and two mods that both change characters' places or what they carry. Nothing is renumbered: two mods that each made a
new glob, map, shape or usecode class often took the same free number, and then they clash. Names this copy already
has are kept. A mod can only change the files listed in `src/data/modfile.cpp`. It is JSON, described in
`src/data/modfile.h`. Mods of version 1, from before usecode followed the code, can still be applied; editors of then
refuse those of version 2.

`--apply-mod` can be given more than once, and Mod > Apply a Mod takes several files: they go on one after
another. On the command line it is all of them or none.

## How the data is read

| File | What | Where the game reads it |
|------|------|-------------------------|
| `STATIC/FIXED.DAT` | fixed items, a flex record of 16-byte items a map | `ItemCache::loadMapLevel` |
| `NONFIXED.DAT` (in the save) | movable items, the same; map 0 holds the NPCs | the same |
| `ITEMCACH.DAT` (in the save) | the item slots, NPCs in slots 1-255, the loaded map | `ItemCache::save`, `load` |
| `NPCDATA.DAT` (in the save) | 256 records of 49 bytes | `Npc::load`, `NpcData` |
| `STATIC/GLOB.FLX` | groups of items that glob eggs stand for | `GlobExpander::expand` |
| `STATIC/U8SHAPES.FLX`, `U8PAL.PAL` | shapes and the palette | `u8/skipdraw.h`, `FilePalette::read` |
| `STATIC/TYPEFLAG.DAT` | 8 bytes of flags a shape | `item/type.h` |
| `USECODE/EUSECODE.FLX` | class names; teleport calls | `spawnUnk`, `u8/intrinsics.cpp` |
| `U8.EXE` | weapon, armour and monster tables | `u8/wpncache.cpp`, `u8/armordat.cpp`, `u8/mondata.cpp` |

A contained item follows its container in the file, its x the depth it is at. Teleport eggs
with frame 0 send the avatar to the egg with frame 1 and the same id (the quality's low byte)
on the map in their mapNum byte (`TeleporterProcess`). The usecode scan reads bytes, not decoded
code, and keeps only calls whose arguments are all constants. A flex file's checksum is the
signed sum of its bytes from the end of the header to 0x80 before the end of the file
(`FlexFile::getChecksum`); the editor keeps it right, though the game only shows it on its
diagnostics screen.

Writing a map back gives the same bytes it was read from (`u8edit-tests` checks every map), so
a save only changes what was changed.

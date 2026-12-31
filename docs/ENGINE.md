# Engine breakdown: Ultima VIII: Pagan (MS-DOS, U8.EXE versions 2.12 and 2.13)

`source/` holds the number 2.12 (`U8/MAIN.C`); GOG's 2.13 differs from it only in the build date, time and number
([../BUILD.md](../BUILD.md)).

How U8.EXE works as a piece of software: the build, boot, the process kernel and its timers,
memory, the world and how it is drawn, input, sound, files, usecode, movement and AI, the
random numbers, the platform, and what changed since Serpent Isle. The source is the
decompiled C/C++ and assembly in `source/`, which rebuilds U8.EXE with Borland C++ 3.1 and
the Phar Lap 286 SDK ([../BUILD.md](../BUILD.md), [../README.md](../README.md)).
`ultima8-portable/game/` is the same program made portable
([../ultima8-portable/PORTING.md](../ultima8-portable/PORTING.md)); where the port differs it is
said in a line, and the port's own design is in its README and PORTING.md. "The port" below is that one, unless the native
port (`port/`, [PORT-EXHUME.md](PORT-EXHUME.md)) is named.

The rules of the game (events, time, conversation, flags, statistics, combat, with the formulas)
are in [MECHANICS.md](MECHANICS.md) and are linked, not repeated. What the work on this source
taught is in [LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md) and
[../ultima8-portable/PORT-LESSONS.md](../ultima8-portable/PORT-LESSONS.md).

**Nothing in this document was checked in the running game by its writer.** It is read from the
source. What the repository's own docs say was run:
- the rebuilt `out/U8.EXE` "plays the intro" in DOSBox-X, and 289 of its 291 parts compare
  identical with GOG's U8.EXE 2.13 ([../BUILD.md](../BUILD.md));
- the native port: 55 recorded sessions replayed with the same state as DOS's at every checkpoint, and the whole quest played
  by a script ([PORT-EXHUME.md](PORT-EXHUME.md), [QUEST_WALKTHROUGH.md](QUEST_WALKTHROUGH.md));
- the older port's Linux build, headless with scripted input on the English GOG data: the intro,
  naming the Avatar, conversations, Tenebrae and the docks scene, paperdoll and backpack, combat
  mode, dying, saving and loading, recording and replaying
  ([../ultima8-portable/README.md](../ultima8-portable/README.md), "What has been tested");
- the Windows build under Wine, frames identical to Linux
  ([../ultima8-portable/PORT-LESSONS.md](../ultima8-portable/PORT-LESSONS.md));
- five recorded play sessions replayed, four matching to the end and one diverging at game
  second 5649 ([../ROADMAP.md](../ROADMAP.md), W1).

Conventions:
- A citation is `DIR/FILE.C` `Class::function`, with paths relative to `source/`. The port's file
  of the same name is the lower-case `.cpp` under `ultima8-portable/game/` (PORTING.md,
  "Assembly"). C functions have no addresses in the source; `out/U8.MAP`, which the build writes,
  gives every one ([LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md) section 1). Assembly
  modules give their data size in a `; data:` line.
- Numbers in `halt(__FILE__, n)` calls are the shipped `__LINE__` values, kept as literals so the
  rebuilt strings match (comments in `U8/INIT.C`, `U8/AMUSIC.CPP`).
- **(inferred)** marks a conclusion drawn from the code but not stated in it or in the
  repository's docs. **(outside knowledge)** marks a claim resting on facts outside the
  repository; there are none on purpose.
- Hex is written `0x..` as in the C, or `..h` as in the assembly.

---

## 1. Program structure & build

### What U8.EXE is

U8.EXE is a 16-bit protected-mode program for the Phar Lap 286 DOS extender: a bound run-time
extender in front of an NE (segmented "new executable") image ([../BUILD.md](../BUILD.md),
"Binding"). `lib/U8.DEF` declares `PROTMODE`, `STACKSIZE 8192` and the stub
`GORUN286.EXE`. Everything is the Borland large memory model (`CC_FLAGS` `-ml -DDOSX286` in
`build.py`): far code, far data, 16-bit `int`.

| Part | What it is | Evidence |
| --- | --- | --- |
| Extender | Origin's bound extender, the first 225,136 bytes of U8.EXE (`build.py` takes it from the original) | BUILD.md "Binding" |
| NE image | 147 code segments, DGROUP and a stack segment | BUILD.md "How it compares" |
| Debug data | TDINFO, with module and line records, the one part that differs | BUILD.md |
| Imports | `AILXMI`, the Miles XMIDI driver, a DLL the installer copied in | `lib/AILXMI.DEF`, LESSONS-DECOMPILATION section 3 |

### Build chain

The one command is `build.py`; its pipeline is drawn in [../BUILD.md](../BUILD.md) "What
happens". In short:

| Step | Tool | Notes |
| --- | --- | --- |
| compile | BCC 3.1, each file with its own `// flags:` line | compiled through a one-line stub so `__FILE__` and the segment name come out as in the original |
| assemble | TASM 3.1 `/ml /m5` plus a `; flags:` line | 50 modules in `source/`, plus `lib/AIL16.ASM` and `lib/DCMP8.ASM` |
| librarian | TLIB, 63 objects through a `/0` library | reproduces which modules the debug data lists |
| link | TLINK `/c /C /v /s /P=2048`, then MARKPHAR | order from `lib/U8.LNK` (239 lines) |
| bind | `build.py` puts the original's extender in front of the NE image | the SDK's BIND286 refuses this extender |
| compare | `build.py` | `out/compare.txt`, part by part |

The DOS clock is pinned and source file times are restored from `lib/SRCTIME.TSV`, because
`U8/MAIN.C` stores `__DATE__` and `__TIME__` (10 Feb 1995, 16:02:44; `BUILD_CLOCK` in
`build.py`).

### The source tree

| Folder | Files | What |
| --- | --- | --- |
| `U8/` | about 270 | the game: kernel, world gump, camera, display list, gumps, usecode interpreter, animation, combat, sound glue, and the hardware assembly |
| `U8/DEXT286/`, `U8/DOSFIX32/` | 10 | the protected-mode memory manager, selectors, descriptor tables, the `Spanky` profiler |
| `U8/EVENT/`, `U8/FILE/`, `U8/FLEX/`, `U8/GRAPHICS/`, `U8/MEM/`, `U8/MISC/` | | mouse and events, files, flex archives, video modes and viewports, memory handles, lists and errors |
| `ITEM/` | 33 | items, containers, NPCs, eggs, globs, the item cache, map files, type flags |
| `XCACHE/` | 9 | the shape, glob and frame cache |
| `SOUND/` | 6 | the digital sound manager and speech |
| `EUSECODE/` | 516 | the usecode classes as `.unk` listings (data, not compiled) |
| `GLIB/`, `POLIB/`, `UI/`, `UNK/`, `ZACKCMP/`, `_lib/` | | shared headers (`PROCESS.H`, `FLEX.H`, `NEWGUMP.H`, `AIL.H`), the usecode unit file and the shape decompressor |

In all, 180 C files, 2 C++ files (`U8/AMUSIC.CPP`, `U8/MUSICFLS.CPP`) and 50 assembly modules
(PORT-LESSONS "How it went"). Every `.C` file is compiled as C++ (`-P` in its flags line).
Many files start with a block of inline functions marked "Inline in the shared headers when
this file was built": each file carries its own copy of the header inlines it used, as Borland
emitted them ([LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md) section 2, PORTING.md
"Inline functions per file").

What stays binary, and outside the repository (BUILD.md "Prerequisites"): `C0PL.OBJ`, `CL.LIB`,
`TMPL.LIB` (Borland's start-up and run-time library), `PHAPI.LIB` (Phar Lap's API) and the bound
extender. The Miles timer services
(`lib/AIL16.ASM`) and the speech decoder (`lib/DCMP8.ASM`) are disassemblies, assembled by the
build; their headers say they were "linked into U8.EXE as a finished object".

---

## 2. Boot & initialization

### `U8/MAIN.C` `main`

| Step | Code | What it does |
| --- | --- | --- |
| 1 | `Spanky::init` | installs the IDT hooks the profiler and interrupt checks use (`U8/DOSFIX32/SPANKER.C`) |
| 2 | `trace(copyrightStatement)` | prints "Ultima VIII: Pagan, Copyright (c) 1994 by Origin Systems" (`U8/U8DIR.C`) |
| 3 | `parseCommandLine` | `-help`, `-record`, `-playback`, `-test`, `-u <dir>`, `-german`, `-french`, `-english`, `-cheat <code>`, `-demo`, `-cache <MB>` |
| 4 | `HardwareChecker(3000000, 2000000, 0, CPU_386).verifyAll` | 3 MB free disk, 2 MB memory, a 386, a mouse driver (`int 33h` reset); prints the failures in English, French and German and exits (`U8/HARDWARE.C`) |
| 5 | `checkForPatchFiles` | for every `usecode\*.flx`, `static\*.*` and `sound\*.*` with a `.$$$` file beside it, applies the patch (`PatchFlexFile`) |
| 6 | `initSystem` | everything below |
| 7 | `TestScreen` if `-test` | |
| 8 | `preamble` | starts the intro and, for a new game, the main menu |
| 9 | `Kernel::execute(1, mainLoopFunction)` | the main loop; never returns |

`-cheat` hashes the next argument into `cheatcheck1..3`, which the paperdoll compares with a
code for the day of the week ([MECHANICS.md](MECHANICS.md) section 4, "Cheats"). `-demo` is in
the argument table but the switch has no case for it.

### `U8/INIT.C` `initSystem`

Each step is wrapped in `INIT_STEP` with the shipped line number.

1. Checks that DOS gives 40 file handles (`FileHandleExtender::check`; otherwise "You must set
   FILES=40 in your CONFIG.SYS").
2. `initKernel` (section 3).
3. If `static\u8shapes.cmp` exists, decompresses it into `u8shapes.flx` with `deskip`
   (`ZACKCMP/DESKIP.C`), with the warning that it "only happens once and takes about 10
   minutes".
4. Reads the sound and music cards from `u8.ini` (`getSoundStuff`, section 8).
5. `initCache` (section 4), unless demoing.
6. Creates `gamedat\` if missing and, if it has no `nonfixed.dat`, unpacks saved game 0, the
   starting save (`SavedGames::unpack(0)`, `U8/SAVEGAME.C`).
7. `LargeGameSystem` (video mode), palette, game time.
8. The scratch buffer, the language (which loads `avatar.dat` and sets the letter of
   `eusecode.flx` and `eintro.skf`), the usecode (`initUnk`), the display list, the item cache,
   `typeflag.dat`, the cache handlers, the glob expander, the death loader, the debugger, the
   animation cache, `flag.dat`.
9. The dispatcher (input), NPCs, the World gump, the camera, the first processes
   (`StatRestorer`, `HeadShaker`, `ProcessMonitor`), then `Kernel::load` from `gamedat\`, which
   replaces the process table with the saved one when `kernel.dat` exists, and the saved gumps.
10. Music (`music.flx`) and sound, if `u8.ini` turned them on.

### The preamble and a new game

`U8/PREAMBLE.C` `PreambleProcess` checks whether the Avatar has a name. If not, it is a new
game: it puts the Avatar in stasis, finds the starting egg with an item search, centres the
camera on it, gives the Avatar item type 529 in equipment slot 6, and queues the main menu
(where the name is typed). In both cases it raises the kernel priority, suspends the camera and
the dispatcher, fades to black and plays the intro flic (`eintro.skf`, or the language's copy).
When the preamble's turn comes, it unpauses game time and hatches the starting egg.

Loading and saving (`U8/INIT.C` `load`, `save`) stop sound and music, write or read each part of
`gamedat\` (section 9), pack or unpack the slot, restart sound, and play a Guardian bark (`-4`)
after a short wait.

---

## 3. The process kernel, main loop & timing

Almost everything that happens over time is a *process*: an object with a `process()` method
that the kernel calls. The kernel saves itself with the game; its file says
"Kernel Ver. 1.00" (`U8/KERNEL.C` `Kernel::save`).

### Processes

`GLIB/PROCESS.H` `Process`:

| Field | Meaning |
| --- | --- |
| `pid` | slot in `Kernel::processList` |
| `ref` | the item it belongs to (an item referent), for searches and kills by item |
| `processType` | a number: 3 is the BIOS timer, 6 matches any type in a search, 0x204 a path finder, 0x230 the Animation clock, 0x245 GameTime, 0x239 the preamble |
| `priority` | 0 to 31 in the low 5 bits |
| `result` | handed to processes waiting on this one |
| `flags` | suspended, daemon, phantom (dead, awaiting free), skip, linear, real-time, safe interrupt, terminated, dependency failed, ... |
| `dependList`, `notifyList` | what it waits for, and who waits for it |

Derived kinds: `ProcessInterrupt` receives typed interrupts (`interruptHandler`), and
`ProcessRealTime` is also run from the timer interrupt at its own rate (`setHertz`, which sets
`period = 1000000 / hz` and recomputes the timer, `U8/PROCESS.C`).

Waiting: `then` and `push` chain processes, and a dependency list (pids joined by `DEP_AND`,
`DEP_OR` words) keeps a process from running until its dependencies end; their result is passed
on through the notify list (`U8/NOTLIST.C`). Usecode uses this for every bark, menu and spawned
routine ([MECHANICS.md](MECHANICS.md) section 1).

### The priority scheme

`Kernel::doProcesses` walks the whole table once. A process runs if it is not a phantom, not
skipped this pass, has no pending dependencies, is not suspended, and is a **daemon**, or has
**the current priority**, or has priority 31. When no process of the current priority is left,
`calculateProcessPriority` drops to the highest priority still present.

So raising `Kernel::currentPriority` by one freezes every ordinary process below it while the
new, higher one runs: that is how the main menu, flics, the credits and the preamble take over
the game and hand it back (`PauseGame` in `U8/FLICPLAY.C`, `PreambleProcess`). Daemons (the
camera, the dispatcher, game time, timers) run at every level unless suspended
**(inferred** from the run test above and the places that clear `PROC_DAEMON` before a flic**)**.

### The table

It starts with 100 slots and grows by 30 when full (`reconfigureExpand`, halting past 1023, and
only when `expandOnDemand` is set, which `main` sets after the preamble). Every 150 passes it
shrinks back by 20 if the top is empty, down to 100 (`reconfigureCheck`). Beside it the kernel
keeps a 1,152-byte array (one bit for each of the 9,216 items) and a 9,216-byte array (one byte
per item), used to answer quickly whether an item has processes, and of which types
(`quickRefProcessArray`, `quickProcessTypeArray` in `Kernel::initMemory`; the per-item reading is
**(inferred)** from the sizes and the `setProcessRefActive` and `setProcessTypeActive` names).

### The main loop

`Kernel::execute(ticks, idle)` is an endless loop: note `systemTimer->ticks`, run
`doProcesses`, call `idle`, then busy-wait until `ticks` timer ticks have passed since the note.

`main` passes `ticks = 1`, and `SystemTimer` runs at 60 Hz (`U8/SYSTIMER.C`), so a pass of the
process list starts at most 60 times a second and a slow pass is not caught up. The idle
function only polls the profiler (`mainLoopFunction`). There is no separate render step: drawing
is the camera process's `process()` (section 6), input is the dispatcher process's.

### The timer interrupt and real-time processes

`Kernel::init` hooks IRQ 0, keeps the BIOS timer as a real-time process (`BiosTimer`), and
programs the PIT itself:

- `calculateTimerRate` sets the PIT to the period of the fastest real-time process
  (`setPitPeriod`, divisor `period x 10000 / 8380`, at most the BIOS 54,920 us).
- `realTimeInterruptHandler` switches to its own stack (0x960 bytes, allocated in real-mode
  memory), or to a second "exception" stack if it interrupted itself, sends the EOI, and calls
  `realTimeExecutor`, which steps every real-time process whose period has elapsed.
- A process not marked *safe* must not run inside DOS or while `doProcesses` is running. The
  handler reads DOS's InDOS flag (found with `int 21h` function 34h at start) and, if DOS or the
  kernel is busy, sets `interruptPending`; `doProcesses` then runs the pending interrupt
  between two processes.

The real-time processes and their rates are listed in [MECHANICS.md](MECHANICS.md) section 2
"Clocks" (SystemTimer 60 Hz, Animation 30 Hz, Wait 30 Hz, SoundTimer 140 Hz, Timer 10 Hz,
StatRestorer 1 Hz); others are the profiler at 500 Hz (`U8/PROFILER.C`), `ProcessMonitor` at
60 Hz (`U8/PROCMON.C`), the credits at 20 Hz (`U8/PAGAN.C`) and flics at their own speed.

### Game time

`U8/GAMETIME.C`: `Animation` is a safe real-time process at 30 Hz. Each tick it advances the
game clock (27,000 ticks an hour) and, unless the game is paused, the animation counter that
tells the camera to animate. On an hour change it sets a flag that the `GameTime` daemon turns
into a `Scheduler` process for the NPC schedules. The rules that follow from this are in
[MECHANICS.md](MECHANICS.md) section 2.

### Saving the kernel

`Kernel::save` fails every process not marked to be saved, frees phantoms, stops the timer, and
writes `kernel.dat` as a flex file: one record holding the kernel's static variables as they lie
in the data segment, then the real-time list, the size, item and type tables, priority counts and
name strings, then each process as raw bytes plus its own `save` record. `Kernel::load` reverses
it, keeping this session's interrupt stacks and DOS pointers, rebuilding each process with the
global `operator new` and calling `postLoad`, then rehooking the timer and checking two magic
bytes. The statics record carried the real-time list's count, which a port has to keep
(PORTING.md "Data the DOS save format carried implicitly").

**Port:** the PIT is emulated: `plat_pit_set` stores the period and `plat_pump` runs the handler
on the game thread, and the busy-wait in `execute` calls `plat_yield`
(`ultima8-portable/game/u8/kernel.cpp`, `platform/matoya/events.c` `run_pit`). The game's clock
moves only in the pump, which is what makes recordings replay (PORTING.md "Keeping the game
deterministic"). `kernel.dat` holds each process's class name and host layout, so port saves are
not DOS saves (README "Differences from DOS"). That is `ultima8-portable`; the port on Exhume reads and
writes DOS's own `kernel.dat` (`port/savefmt.cpp`, `docs/PORT-EXHUME.md` "Saved games").

---

## 4. Memory

### The protected-mode heap

Under Phar Lap each allocation gets its own selector, and a block starts at offset 0.
`U8/DEXT286/CPROTMEM.C` `ProtMemoryManager` manages fragments of extended memory first-fit
(`Fragment::allocate`), frees with merging, and can garbage-collect by sliding used blocks down
(`Fragment::garbageCollect`); `SelectorManager` (`SELMNGR.C`) keeps free descriptors in a ring
and can move every selector based at one address to another (`remapBase`), which is what lets a
block move. `LocalDescriptorTable` and `GlobalDescriptorTable` (`CDESC.C`) edit descriptors
directly.

Code that relies on this: handles kept as selectors (`FP_SEG(p)`), blocks found again with
`MK_FP(sel, 0)`, offsets taken as the low word of a pointer. The port replaced all of it with
plain pointers (PORTING.md "Memory").

### The cache (`XCACHE/`)

Shapes, globs and animation frames live in one large block managed by `CacheNodePtr`
(`XCACHE/CACHE.C`): three dummy nodes anchor the block list, the free list and the
most-recently-used list, and up to seven `CacheHandler`s (shapes, frames, globs, ...) attach to
it by type. A handler reserves a run of handles (`ShapeHandler` takes 2,048, `SHAPHAND.C`) and
loads a record from its flex file the first time a handle is used. When no free node is big
enough, `findSpace` either compacts the block (`garbageCollect` slides allocated nodes down) or
first calls `release`, which throws out nodes along the chain from `blockRoot` until at least a
tenth of the cache is free, telling each node's handler through its `cacheOut`.

`allocateCache` asks the memory manager how much is free and takes all of it but 4 KB, then
zeroes it in chunks. `initCache(size)` caps the `-cache` size at 8 MB (`DEFAULT_CACHE`), but
`allocateCache` overwrites `totalBytes` before use, so the switch has no effect
**(inferred)**; see section 18.

### Other pools

| Pool | Size | Where | Used for |
| --- | --- | --- | --- |
| item arrays | 9,216 items, 10 parallel arrays | `ITEM/ITEMDATA.H` | the world (section 5) |
| scratch buffer | 64 KB, lent out; a second request gets a new block | `U8/SCRATCHM.C` | loading a map in chunks of 4,000 items, other temporary work |
| YAMM | 20,000 bytes | `U8/YAMM.C`, `YAMM.H` | usecode strings and lists (section 10) |
| usecode units | 30 slots, 0x19000 bytes (102,400) | `U8/UPROCESS.C` `RoutineIndex` | loaded usecode classes |
| display list | 1,500 nodes, 4,000 edges, each pool in its own selector | `U8/DLIST.H` | drawing order (section 6) |
| process table | 100 to 1023 slots | `U8/KERNEL.C` | section 3 |
| C stack | `_stklen = 0x8000` | `U8/MAIN.C` | but `lib/U8.DEF` says `STACKSIZE 8192`; see section 18 |

YAMM ("yet another memory manager", **(inferred)** from the name) is a doubly linked heap of
blocks with an 8-byte header (next, previous, size with a free bit, owning pid). A *handle* is
the offset just past the header, so a string is `Yamm::buffer + handle`. `Yamm::flimFlam`
allocates, `Yamm::scram` frees and merges, `Yamm::clean(pid)` frees everything a dead usecode
process owned, `Yamm::shazamm` checks the chains. The port registers the YAMM heap at a fixed
"selector" so usecode's far pointers to strings keep working (PORTING.md, "Usecode far pointers
whose offset matters").

---

## 5. World representation

### Items are referents into parallel arrays

An item is a 16-bit **referent**, an index into ten arrays of 9,216 entries
(`ITEM/ITEMDATA.H` `ItemData`): x, y (16 bits), z (8 bits), type (shape, 16 bits), frame,
status, quality, NPC number, map number and next. `ITEM/ITEM.H` `Item` is a thin wrapper around
the referent whose methods read and write the arrays. Referent 0 is "no item", 1 is the Avatar
(`Item::isAvatar`), and 2 to 255 are the NPC slots (`MAX_NPCS 256` in `ITEM/ITEMCACH.C`).

- **Position.** World x and y are 16-bit units, 32 to a footpad cell; z is 8 to a height step
  (`TypeFlag::getWorldSize`, `ITEM/TYPE.H`).
- **Containment.** A contained item has status bit `CONTAINED`, and its x holds its container's
  referent; `Item::getX` follows the chain to the outermost item. Contents are a list through
  `nextArray`.
- **Status bits** (`ITEM/ITEM.H`): in the display list, disposable, owned, contained, invisible,
  flipped, fast only, container gump open, ethereal, fast area.
- **Special z values** (`ITEM/ITEMCACH.C`): 0xFB an item out of play, 0xFE a free node.
- **The record on disk** is `OneItem` (`ITEM/GLOB.H`): x, y, z, type, frame, flags, quality,
  NPC number, map number, next; 16 bytes packed **(inferred** from the field sizes and
  `#pragma pack(1)` in the port's `u8port.h`**)**.

### Types

`typeflag.dat` gives each of 2,048 shapes (`NUM_TYPES`) a `TypeFlag` (`ITEM/TYPE.H`): fixed,
solid, sea, land, occludes, bag, damaging, noisy, draw, ignore, roof, translucent; a *family*;
equipment type; x, y and z size in cells; animation type, data and speed; weight and volume. The
families decide what kind of object an item is:

| Family | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Meaning | generic | quality | quantity | glob egg | usecode egg | breakable | container | monster egg | teleport egg | reagent |

`typename.dat` holds shape names for the debugger. An item's *usecode class* is its shape
number ([MECHANICS.md](MECHANICS.md), "Classes").

### Maps, regions and the fast area

The game keeps **one map in memory at a time** (`ItemCache::mapIn`). `ItemCache::loadMapLevel`
reads the map's record from `static\fixed.dat` (the scenery, through `FixedMapFile`) and then
from `gamedat\nonfixed.dat` (the movable items, through `MapFile`, a `StepFlexFile` of 256
records), in chunks of 4,000 items through the scratch buffer, and links every item into the
list of its **region**. A map is 64 x 64 regions of 512 units (`REGIONS 64` in `ITEMCACH.C`,
`REGION_SIZE 512` in `ITEMFIND.C`), each with a start referent and an item count
(`regionStartHash`, `itemCount`). Leaving a map writes its non-fixed items back into
`nonfixed.dat` and frees the nodes (`dumpMapLevel`). With the global `inGameMode` clear it would
write the fixed items back into `fixed.dat` as well; `U8/MAIN.C` sets it to TRUE, so this looks
like a leftover of an editing mode **(inferred)**, as does the `editor` folder name in
`U8/U8DIR.C`.

The **fast area** is the set of regions near the camera: a diamond in region coordinates,
`rx + ry` within 7 and `rx - ry` within 3 of the camera's region, without its four corners
(`RegionRectangle::calculateNeeded`, `isNeeded`). When a region enters it, `loadRegion` expands
its glob eggs and sends every item in it `enterFastArea`; when it leaves, `dumpRegion` undoes
that. Usecode sees this as events 15 and 16, and NPCs only act near the Avatar
([MECHANICS.md](MECHANICS.md) section 1) **(inferred** for the last part, from the event
names**)**.

**Globs** are reusable sets of scenery (`ITEM/GLOB.C`): a glob egg item stands for a glob from
`glob.flx`, whose items are placed relative to the egg's region. The `GlobExpander` reads globs
through the cache and creates their items when the region comes into the fast area. The
editor's README discusses the item limit this saves ([../README.md](../README.md),
"Limitations").

**Eggs** are invisible trigger items: usecode eggs run a class when the Avatar steps into their
range, teleport eggs move the Avatar to a matching egg, and monster eggs hatch monsters by a
probability table (`ITEM/EGG.C` with `TeleporterProcess`, `ITEM/MONEGG.C`); the rules are in
[MECHANICS.md](MECHANICS.md) section 4.

### NPCs and the Avatar

NPCs are items in slots 1 to 255 with a 49-byte `NpcData` record each (`ITEM/NPC.H`; layout in
[MECHANICS.md](MECHANICS.md) section 5), saved as `npcdata.dat`. The Avatar's extra fields
(name, statistic counters, cheater flag, sound and music switches, language byte, random seed)
follow and are saved as `avatar.dat`, which `Avatar::load` reads into the tail of the object
(`sizeof(Avatar) - sizeof(Npc)` bytes, `ITEM/NPC.C`).

### Saving the world

`ItemCache::save` writes `itemcach.dat`: record 0 is the ten item arrays end to end, record 1
the loaded map number, the fast-area rectangle, the 64 x 64 region heads and counts, and the
free-list and ethereal-list heads. `ItemCache::load` reads them back and clears every
`IN_DISPLAY_LIST` bit. So a save holds the current map's items as they lie in memory, and
`nonfixed.dat` holds the others ([LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md)
section 5, on the starting save's map 3).

A string `"u7items."` (`U7FileName`) is defined in `ITEM/ITEMCACH.C` and nothing else in
`source/` uses it.

---

## 6. Rendering

### Video

The game runs in VGA mode 13h, 320 x 200 with one byte per pixel (`U8/GRAPHICS/CVIDMODE.C`).
Screen memory at A000:0000 is mapped to a selector at start (`U8/GRAPHICS/INITSYS.C`). All drawing
goes into a back buffer (`GlobalVport::global_ptr`); `BaseCamera::slam` hides the pointer, copies
the whole buffer to the screen (`SlamScreen` in `U8/CPYVD.ASM`) and draws the pointer again, only
when `needSlam` is set.

A `Vport` (viewport) is a selector of pixels plus a table of row offsets
(`GraphicYtable`); the assembly primitives take one: `VDPUTPIX`, `VDLINE`, `VDRECT`, `VDBOX`,
`CLRVPT`, `CPYVPT`, the shape drawers below, and `TransformScreen`, which maps every pixel
through a colour table in place.

### Projection

`U8/DLITEM.C` `DL_ItemNode::update`, with world x and y quartered first:

```
x' = x / 4,  y' = y / 4
screenX = x' - y'
screenY = x'/2 + y'/2 - z
```

so world x runs down and to the right on screen, y down and to the left, and z straight up,
one pixel per unit **(inferred** from the formula**)**. The camera's `_h` and `_v` are subtracted
when drawing.

### The display list

The world is drawn through a persistent, incrementally updated **display list** (`U8/DLIST.C`,
`U8/DLITEM.C`, `DLASM.ASM`), not redrawn from scratch each frame:

- Each visible item has a node (1,500 at most) with its screen box and footpad. An edge (4,000 at
  most) records that one node is drawn over another (`connect_nodes`), decided pairwise by
  `DisplayList::sort` for nodes that overlap.
- The screen is divided into *shadow squares* of 64 x 64 (`SQUARE_SHIFT 6`, a 6 x 5 grid,
  `DLIST.H`; pixels **(inferred)**) so that a node is only compared with nodes on the squares it covers (`resort`).
- When an item moves or changes frame, its old and new areas are *marked*
  (`DisplayList::mark`), and the nodes in them are queued and drawn again in dependency order
  through a waiting and a drawing queue. A node under something translucent is flagged so it is
  redrawn with it.
- `find_target` returns the topmost node under a screen point, which is how a click finds an
  item; `DL_ItemNode` tests the footpad box or the shape's drawn pixels (`COLLIDE.ASM`
  `Collision`).
- `checkAnimatingItems` and `animate` give animated shapes their next frame when the Animation
  counter says so.

`U8/CAMERA.C` `Camera::position` fills the list with every item of the loaded regions that shows
on screen. The camera scrolls in whole shadow squares, dropping the nodes that scroll off.
`CameraProcess` is a daemon whose `process()` is `theCamera->show()`: one draw per pass of the
kernel. Its state (position, roof height, earthquake, palette, screen inversion) is saved in
`kernel.dat` with it.

### Roofs and occlusion

`U8/OCCLUDE.C` `Zbuffer` is a 144 x 144 grid of 32-unit cells over the 9 x 9 regions around the
camera. `make` records, for each cell, the highest z of a fixed occluding shape over it.
`Camera::roof` gives the height above the Avatar; shapes above it are left out, which is how
buildings open when the Avatar walks in **(inferred** from `isHidden` and the roof test in
`make`**)**.

### Shapes and palettes

Shapes come from `static\u8shapes.flx` through the cache. A frame is run-length coded
("skip" frames): `SKIPDRAW.ASM` `SkipDraw` draws one clipped at its hot spot, `FLIPSKIP.ASM` the
mirrored version for flipped items, and `SkipTransformDraw` and `SkipDoubleTransformDraw`
through one or two 256-byte tables from `xformpal.dat` for translucency
(`DL_ItemNode::draw` in `DLITEM.C`). `SCALE.ASM` draws a frame shrunk into a rectangle. The
shipped `u8shapes.cmp` is decompressed once at first start (section 2). The editor's sprite
writer documents the same frame rules from the writing side
([../ultima8-portable/editor/README.md](../ultima8-portable/editor/README.md)).

The palette is `static\u8pal.pal`, either 256 words or 256 bytes after a 4-byte header
(`U8/PAL.C`). `PAL.C` also merges palettes over time for fades, flashes the screen white for
lightning, and switches the rain and firestorm palettes that the Avatar's schedule chooses
([MECHANICS.md](MECHANICS.md) section 2).

### Gumps, fonts and movies

On-screen windows are **gumps** (`U8/NEWGUMP.C`, `UI/NEWGUMP.H`): a tree of gumps under one of
up to five *base* gumps on the dispatcher's stack; the World gump (`U8/WORLD.C`) is the base of
the game. Gump art is `static\u8gumps.flx`, with positions from `gumpage.dat`
(`U8/U8GMPSHP.C`). Fonts are shapes in `u8fonts.flx`, frame *n* being character *n*
(LESSONS-DECOMPILATION section 5). Open gumps are saved in `gamedat\gumps.dat`
(`U8/IRGUMP.C`).

The intro, endgame and other movies are "skip flics" (`.skf`), flex files of frames and events
played by `U8/FLICPLAY.C` `FlicPlayer`; the event numbers in the file start music, sound
effects, fades, loops, waits and subtitles (`FLIC_MUSIC` 3 to `FLIC_CLEAR_SUBTITLE` 18).

**Port:** `VgaScreen` is a 320 x 200 byte array shown by `plat_video_present`, and `Vport::seg`
became a pointer (PORTING.md "Memory"); the shape drawers are C++ translations of the assembly
(PORTING.md "Assembly").

---

## 7. Input

### The mouse

`U8/EVENT/CMOUSE.C` `MouseDevice` talks to the DOS mouse driver through `int 33h` and installs
`mouseHook` (`U8/NEWHOOK.ASM`) for every driver event. The hook switches to a private stack with
guard words and passes each event to the registered handlers. `MouseSelectChronicler`
(`U8/EVENT/CMSELECT.C`) buffers raw button events and turns them into select events, waiting
up to a threshold to tell a click from a double click. The game's mouse space is 640 x 200
(`move x y` in the port's scripted input, ultima8-portable/README.md "Scripted runs").

### The keyboard

Keys are read from the BIOS buffer (`Dispatcher` checks it with "Nonzero when a key is waiting
in the BIOS buffer", `U8/DISPATCH.C`). The kernel also keeps fields for its own keyboard
buffer and vector (`keyboardBufferHead`, `origKeyboardProt` in `U8/KERNEL.H`).

### The dispatcher

`U8/DISPATCH.C` `Dispatcher` (as `U8Dispatcher`, a daemon process) owns the event ring (25
events), the gump base stack, and an *exclusive* gump. Each pass, `process` polls, then reads
each event and sends it to the exclusive gump if there is one, else to the gump the event names,
else down the base gump's tree to whichever gump `caresAbout` it, calling `command`. A modal gump
loops inside `process` until it closes. Gumps list the keys they answer (`NEWGUMP.C`).

What the clicks and keys do in the world (use, look, walk, combat moves, cheats) is the World
gump's `commandMouse...` and key handling, summarized in [MECHANICS.md](MECHANICS.md) sections
3, 4 and 6.

### Record and playback

`-record` and `-playback` set the dispatcher's mode: events are stored in a 65,500-byte buffer
(3,275 `RecordedEvent`s) and written to or read from `events.dat`, timed by an `AccurateTimer`
(`Dispatcher::Dispatcher`, `uninit`, `recordEvent`). Whether a recording replayed faithfully in
DOS is not shown by the repository. The port's own recording is separate and records at the
platform layer (ultima8-portable/README.md "Recording and replaying").

**Port:** the mouse driver's hook is `plat_mouse_set_handler`, the BIOS keyboard is
`plat_key_available` and `plat_key_get` (PORTING.md "DOS, BIOS and hardware").

---

## 8. Sound & music

### Configuration

`u8.ini` is two 8-byte card records, sound then music, each with a type, port, IRQ and DMA
(`SOUND/DSFXMAN.C` `getSoundStuff`). The names the game knows are, for sound: none, Sound
Blaster, Sound Blaster Pro, Sound Blaster 16; and for music: none, Adlib, Sound Blaster, Sound
Blaster Pro, Wave Blaster, Sound Canvas, General MIDI (`soundNames`, `musicNames`).

### Digital sound

- **Mixing.** `U8/DAC.ASM` mixes four 8-bit channels at 11,025 Hz, 128 samples at a time, with
  16.16 fixed-point steps (`rate / MIX_RATE`) and a 16-level volume table built at start.
  `U8/SBDAC.ASM` plays the mix on a Sound Blaster through a looping two-half DMA buffer, filling
  the half the card has left; `U8/SB.ASM` is the DSP, PIC and DMA driver.
- **Channels.** `SOUND/SNDMGR.C` `SndMgr` has four channels (`NUM_CHANNELS`); a new sound takes a
  free channel or the lowest-priority one if that is not above it. Large samples are streamed in
  0x7F00-byte chunks into the half of a buffer not playing.
- **Positional volume.** `SpeakerManager` (`DSFXMAN.C`) keeps each sound tied to an item, and
  `GetVolumeByDistance` sets its volume, 0 to 0xFF, by the item's distance from the camera.
  Ambient sounds of items can be suspended and resumed when channels free up.
- **Data.** Effects are records of `sound\sound.flx`; `SoundTimer` runs the manager at 140 Hz.
- **Speech.** Speech files are `sound\<language letter><shape>.flx` (the comment in
  `DSFXMAN.C` says "npc type"); the first record lists phrases, and a bark is spoken when its
  text starts with one (`U8/FLEX/SPCHFLEX.C`, `playSpeech`; rules in [MECHANICS.md](MECHANICS.md)
  section 3). Speech is compressed with Sonarc and decoded by `DCMP8` (`SOUND/SONARC.C`,
  `lib/DCMP8.ASM`, "Speech Compression's 1993 DCMP8 speech decoder").

### Music

Music is XMIDI from `static\music.flx`, played through the Miles XMIDI driver DLL whose entry
points `lib/AILXMI.DEF` lists (`XMI_init_driver`, `XMI_register_sequence`,
`XMI_start_sequence`, `XMI_branch_index`, `XMI_define_timbre_cache`, ...). `U8/AMUSIC.CPP` keeps
two buffers for the last two files read so a transition can reuse the one still playing, and
switches sequences at the end of a measure; `U8/MUSICFLS.CPP` loads timbres from the global
timbre library on the driver's request. Combat swaps the music and keeps the last piece to come
back to (`playCombatMusic`, music 44 in `DSFXMAN.C`).

**Port:** `u8.ini` is read but the port always has a Sound Blaster and plays music on an
emulated MT-32 (with ROMs) or AdLib; the XMIDI driver is new code (`game/sound/xmidi.cpp`,
`xmimt32.cpp`, `xmiopl.cpp`), `SBDAC` queues blocks with `plat_pcm_queue`, and `AIL16` became
empty functions (PORTING.md "Assembly"; README "What you need to supply").

---

## 9. File I/O, data formats & saving

### Files

The DOS file calls are assembly (`OPENFILE`, `READFILE`, `WRITFILE`, `SEEKFILE`, `RCFILE`,
`ROFILE`, `VIEWFILE`, `FILEUTIL`) under the `BaseFile` class (`U8/FILE/CFILE.C`); `SharedFile`
and `FlexFile` sit on top. Folders are fixed names (`U8/U8DIR.C`): `static`, `gamedat`,
`savegame`, `sound`, `usecode` (or `-u`), and `editor`. A name whose first letter is the
language letter (`eusecode.flx`, `eintro.skf`, `espeech.flx`, `ecredits.dat`) is swapped for the
current language's copy when it exists (`languageSensitiveFile`).

### The flex format

`POLIB/INC/FLEX.H`: a 128-byte `FlexHeader` (an 82-byte label, then the record count at 0x54, a
version, the file size and a checksum at 0x60), then an index of 8-byte entries (offset, size),
then the data. A record of size 0 is empty. `writeRecord` moves a record that grows to the end of
the file; `FastFlex` keeps the index in memory, `StepFlexFile` grows the index in steps, and
`SpeechFlex` adds the phrase search (`U8/FLEX/`). Details of the checksum and record order are
in [LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md) section 5.

### What the game reads and writes

| File | Folder | Kind | Read or written by |
| --- | --- | --- | --- |
| `u8shapes.flx` (`.cmp` once) | static | flex of shapes | `ShapeHandler`, `deskip` |
| `u8gumps.flx`, `u8fonts.flx`, `gumpage.dat` | static | gump and font shapes, gump positions | `U8GMPSHP.C`, `CAFONT.C` |
| `u8pal.pal`, `xformpal.dat` | static | palette, translucency tables | `PAL.C` |
| `typeflag.dat`, `typename.dat` | static | shape flags and names | `ITEM/TYPE.C` |
| `fixed.dat`, `glob.flx` | static | scenery per map, globs | `ItemCache`, `GlobExpander` |
| `anim.dat`, `wpnovlay.dat` | static | animations per shape, weapon overlays | `ANIMFILE.C`, `WPNCACHE.C` |
| `music.flx`, `eintro.skf`, `endgame.skf`, `quotes.dat`, `ecredits.dat` | static | music, movies, texts | `AMUSIC.CPP`, `FLICPLAY.C`, `PAGAN.C` |
| `sound.flx`, `<l><shape>.flx` | sound | effects, speech | `DSFXMAN.C` |
| `eusecode.flx`, `unkcoff.dat`, `unkcsym.dat`, `flagsym.dat` | usecode | usecode, intrinsic tables, flag names (not shipped) | section 10 |
| `nonfixed.dat`, `itemcach.dat`, `npcdata.dat`, `avatar.dat`, `flag.dat`, `kernel.dat`, `gumps.dat` | gamedat | the game in progress | `INIT.C` `save`, `load` |
| `u8save.000` to `u8save.NNN`, `sgheader.dat` | savegame | packed saves, 12 slot names of 104 bytes | `SAVEGAME.C`, `MAINMENU.C` |
| `u8.ini` | game folder | card settings | `getSoundStuff` |
| `events.dat`, `interupt.dat`, `profiler.dat`, `fprofile.dat`, `u8.map` | game folder | record/playback, debugging | `DISPATCH.C`, `SPANKER.C`, `PROFILER.C`, `UPROCESS.C` |

### Saved games

The game in progress always lives in `gamedat\` as separate files. A save slot is all of them
packed into one file (`U8/SAVEGAME.C`): the string "Ultima 8 SaveGame File." and its zero, a
count, then for each `*.DAT` file in the folder its name length, name, size and contents.
Unpacking deletes everything in `gamedat\` first. Slot 0 (`u8save.000`) is the start of a new
game; the save menu offers twelve slots, with names in `savegame\sgheader.dat`
(`MainMenu::MainMenu`, `U8/MAINMENU.C`).

Two marker files in `static\` unlock main menu entries: one named `OuPb4Ip.iCu` is written
after the quotes are shown, one named `I81b4u83.iCu` when the endgame plays, each holding the
copyright string (`quotesFlagName`, `endGameFlagName`, `flagExtension` in `U8/U8DIR.C`;
`MakeSemi::process` in `PAGAN.C`, `playEndgame` in `FLICPLAY.C`, `MainMenu::MainMenu` in
`MAINMENU.C`).

---

## 10. Usecode: the scripting engine

The story, conversations, spells and most item behaviour are usecode
([MECHANICS.md](MECHANICS.md) introduction). This section is the machine; MECHANICS.md is what
runs on it, and [LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md) section 5 the format.

### Loading

`U8/UPROCESS.C` `initUnk` opens `usecode\<l>usecode.flx` as a `FastFlex`, reads record 1, the
overload table (a 32-bit mask of the events each class handles), and builds the intrinsic table
(below). Each class ("unit") is a record whose code starts with 32 entry offsets, one per event.
`RoutineIndex::getCode` loads a unit on first use into one of 30 slots, counts users, and throws
out unused units while more than 0x19000 bytes are loaded (`cacheOut`). The unit file reader is
`UNK/UNITFILE.C`.

### Processes and routines

`spawnUnk` starts an item's class at an event's entry if the overload table says the class
handles it ([MECHANICS.md](MECHANICS.md) section 1 lists the events). Each running routine is an
`UnkProcess`, a kernel process, holding a `Routine` (`U8/INTER.H`) with a 200-byte stack, a
stack pointer, a frame pointer and an instruction pointer. Saving writes the process, the
`this` offset and size, and the instruction pointer as an offset into the unit
(`UnkProcess::save`, `load`).

### The interpreter

`U8/INTER.C` `Routine::interpret` runs until the routine returns (1), suspends (2) or its process
is killed (4). It is one `switch` on the opcode byte, with about 110 cases:

| Group | Opcodes (from the case comments) |
| --- | --- |
| locals and stack | store and load local byte, word, dword, string, list (0x00 to 0x03, 0x3e to 0x45), push s8, u16, u32, string (0x0a to 0x0d), allocate locals 0x5a, adjust stack 0x6e |
| arithmetic and logic | add, subtract, multiply, divide, remainder in word and dword; comparisons; not, and, or; bit and, or, not; shifts (0x14 to 0x3d) |
| strings and lists | concat string 0x16, list append 0x17, add unique 0x19, remove 0x1a, list contains 0x38, string equality 0x26, free and duplicate (0x62 to 0x6c) |
| control | branch false 0x51, branch 0x52, return 0x50, call near and far 0x10, 0x11, call intrinsic 0x0f |
| processes | suspend 0x53, process dependency 0x54, spawn 0x57, spawn inline 0x58, push pid 0x59, load dependency result 0x6d, set process info 0x77, exclude process 0x78 |
| globals | load and store global flag 0x4e, 0x4f |
| loops | search start, next, token (0x70, 0x73, 0x74, item searches in `U8/ZSEARCH.C`), iterate list and string list (0x75, 0x76) |
| debugging | debug line 0x5b, debug unit 0x5c, which feed the usecode debugger (`U8/DEBUGGER.C`) |

Strings and lists live in the YAMM heap (section 4), owned by the process that made them, and
are freed when it ends (`Yamm::clean`). Global flags are a 0x400-byte bit array saved as
`flag.dat` (`U8/FLAG.C`, MECHANICS section 4).

### Intrinsics

Opcode 0x0f takes an argument byte count and a 16-bit intrinsic number, copies that many bytes
of the usecode stack onto the C stack and calls the C++ function directly; whatever it leaves in
DX:AX becomes the usecode temp value. That is why `void` functions "returned" values usecode
relied on ([LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md) section 1).

In DOS the table of function addresses is built at start (`initCFunctions`): `unkcsym.dat` lists
the C++ prototypes usecode calls in 74-byte records, and if `u8.map` (the link map) is newer, the
map's "Publics by Name" section is parsed, each name mangled to the usecode form, and the
addresses cached in `unkcoff.dat`; otherwise the cache is read. The last entry is `main`, used to
turn the map's real-mode segments into selectors. A missing symbol asks "Continue anyway?".

**Port:** `game/u8/intrinsics.cpp`, generated from `tools/data/intrinsics.txt`, is the table in
U8.EXE's order; the cache's addresses pick entries from it (`ultima8-portable/game/u8/uprocess.cpp`
`initCFunctions`).

---

## 11. Movement, AI and schedules

### Animation primitives

Movement is a process per action. `U8/ANIMPRIM.C` `AnimPrimitive` (a `ProcessInterrupt`) plays
one animation of an NPC from `anim.dat` (`ANIMFILE.C`, cached by `ANIMCACH.C`), moving it each
frame and checking collisions. Moves can be built in *test* mode to see whether they would work:
the Avatar walking into something tries slower moves, then sidesteps, before giving up; a swing
hits the first NPC, then the first item, its frames reach (`weaponCheck`). `U8/MOTRAK.C` turns
collisions into usecode events (hit, gotHit), and `U8/MOTCHECK.ASM` does the hot collision
tests.

### Gravity and missiles

`U8/GRAVITY.C` `GravityTracker` makes an unsupported item fall, `Climb` climbs, and falling
damage is computed here ([MECHANICS.md](MECHANICS.md) section 6). `U8/MISSILE.C`
`MissileTracker` flies thrown and fired items.

### Path finding

`U8/PATHFIND.C` `PathFinder` (process type 0x204, one per NPC) is a greedy walker, not a graph
search: each step it heads straight for the goal with a test `Walk` (or `Advance` in combat),
and when the straight step is blocked it sweeps round the directions on one side, following the
obstacle, until it gets closer again; it gives up after its step budget. A goal that is not a
solid item counts as reached within 64 units. `PathFinder` can also run in test mode at once to
answer whether a place is reachable.

### Brains

- `U8/COMBATBR.C` `CombatBrain`: a monster's fight, with special cases for changelings (type 357)
  and for undead and type 96 seeing through feigned death; the monster table is `DataTable`,
  13 bytes per monster shape (`U8/MONDATA.C`).
- `U8/LOITER.C` `Loiter`: walk to a random spot near the NPC, wait or fidget, repeat.
- Schedules are usecode: the `Scheduler` process (`ITEM/ITEMCACH.C`) sends each NPC event 8 on
  an hour change, one NPC a pass ([MECHANICS.md](MECHANICS.md) section 2).

The tactics themselves are described in [MECHANICS.md](MECHANICS.md) section 6 "Monsters'
tactics".

---

## 12. Rules-engine implementation

Where the arithmetic of the rules lives; the rules are in [MECHANICS.md](MECHANICS.md):

| Rule | Code |
| --- | --- |
| damage, armour, to-hit, immunities | `ITEM/ITEM.C` `Item::receiveHit`, `ITEM/NPC.C` `Npc::getDamageAmount`, `getArmorClass` |
| statistics growth | `ITEM/NPC.C` `Avatar::accumulateStrength` and siblings |
| regeneration, hunger | `U8/STATREST.C` `StatRestorer` |
| weapon, armour, monster tables | initialised arrays in the data segment: `U8/WPNCACHE.C`, `U8/ARMORDAT.C`, `U8/MONDATA.C` |
| eggs and teleports | `ITEM/EGG.C`, `ITEM/MONEGG.C` |
| carrying | `ITEM/CONTAIN.C` |
| everything else | usecode |

Because the tables are in U8.EXE, changing them means patching the executable
([LESSONS-DECOMPILATION.md](LESSONS-DECOMPILATION.md) section 1). **Port:** the port reads them
back from the U8.EXE in the game folder when present (`game/port/exetables.cpp`, README
"Differences from DOS").

---

## 13. Memory management & overlays

There are no overlays: the extender loads the whole NE image (section 1). Large data goes
through the caches and per-map item loading of sections 4 and 5. The checkers `heyMan` and
`shazamm` (YAMM) and `verify` (heap, cache) walk the structures and halt on a broken link.

---

## 14. Random number generator

`U8/RANDINT.ASM`, a hand-written 32-bit linear congruential generator:

```
seed = seed * 0x10003 + 1          (mod 2^32, nearly: see below), initial 0BAD0BADh
RandInt()          = high word of the new seed
PseudoRandom(n)    = RandInt() mod n   (the whole word when n is 0)
Ultima5Random(a,b) = a..b inclusive, either order
SetRandomSeed(s)   = seed = s with the low bit set
```

"Nearly": the assembly computes the step in 16-bit halves and ends with `inc cx` then
`adc ax, 0`. `inc` leaves the carry flag alone, so the `adc` adds the carry of the earlier
`add ax, bx` (the low word added into the high word for the `* 10000h`), and the `+ 1` never
carries into the high word. Starting from a seed of 1, the two formulas part at the tenth call.
`ultima8-portable/game/u8/randint.cpp` follows the assembly, and `tests/asm_diff.py` (RAND)
checks it against U8.EXE's own bytes.

`U8/URANDOM.C` wraps it for the game (`urandom(n)`, `rndRange`, `OneIn(n)`). `urandomize`, which
would seed it with 0x12345678, is never called. The seed is saved in `avatar.dat`
(`Avatar::save` stores `GetRandomSeed()`, `Avatar::load` restores it, `ITEM/NPC.C`), so a loaded
game continues the same sequence.

Borland's own `rand()` is used in two places only: the Grant Peace sound choice
(`U8/GRANTPEA.C`, `rand() * 3 / 0x8000`) and the kernel's interrupt debug pixels. That 15-bit
assumption is the one that broke the port (PORTING.md, LESSONS-DECOMPILATION section 2).

**Port:** the state digest that checks replays includes the random seeds (PORTING.md "Keeping
the game deterministic").

---

## 15. Copy protection & platform specifics

- **No copy protection was found** in `source/`: no manual lookup, disk check or key code
  outside the cheat check **(inferred** from searching the source for such code; absence is hard
  to prove**)**.
- **Hardware requirements** are enforced at start (section 2): a 386, about 2 MB of memory,
  3 MB of disk, a mouse driver, `FILES=40`. The CPU test is in `HardwareChecker::getCpu`.
- **Cheats**: `-cheat <code>` plus a paperdoll click, or a corner-click sequence, set
  `avatar.cheater`; the version banner then shows `v2.12.1`, or `v2.13.1` in 2.13 (`U8/WORLD.C`). The menus are in
  [MECHANICS.md](MECHANICS.md) section 4.
- **Debugging left in**: the usecode debugger and trace (`U8/DEBUGGER.C`, `U8/DEBUGUMP.C`), the
  process monitor, `Spanky`, a CS:IP sampling profiler that hooks the IDT through call gates
  (`U8/DOSFIX32/SPANKER.C`), the `Profiler` at 500 Hz, the kernel's interrupt debug display,
  and `kernelDump`, an empty function.
- **Phar Lap calls**: `DosRealIntr`, `DosAllocRealSeg`, `DosMapRealSeg` (`Kernel::init`) and
  `DosExitList` (`initCache`).
- **Languages**: English, French and German share the code; the language is byte 54 of
  `avatar.dat` and picks the first letter of language files (LESSONS-DECOMPILATION section 5).
  Start-up errors are printed in all three.

---

## 16. Lineage

What the repository shows:

- The kernel's save header names it "Kernel Ver. 1.00" with an author (`Kernel::save`).
- `RANDINT.ASM` exports `Ultima5Random`, and `ITEM/ITEMCACH.C` keeps an unused `"u7items."` file
  name: names carried over from earlier Ultima code **(inferred)**.
- The shared folders `GLIB` and `POLIB` and the `.unk` usecode suggest libraries shared across
  Origin projects **(inferred** from the names only**)**.
- The decompilation is Jamie Blanks's work (LESSONS-DECOMPILATION, opening), from the shipped build
  with its debug data (README).
- The port copies the Ultima VII portable port's architecture: `platform/plat.h`, libmatoya,
  Munt, Nuked OPL3, the same CMake layout and vendored commits (PORT-LESSONS "Copy an
  architecture that already worked").

---

## 17. Changes since Serpent Isle

How U8.EXE differs as software from SI.EXE, the *Serpent Isle* engine (1993). "U7 engine 16.2"
is section 16.2 of `docs/ENGINE.md` in the Ultima7_Decomp repository (what Serpent Isle changed);
a bare "U7 engine 7.2" is a Black Gate section that Serpent Isle kept. `SI:...` paths are that
repository's Serpent Isle source; paths on this side are relative to `source/` as above. The
rules a player sees are compared in [MECHANICS.md](MECHANICS.md) section 7.

In short: almost nothing of SI.EXE's code shows in U8.EXE. The random number generator is the
same to the constant; the Flex archive, usecode, eggs, gumps and the Miles libraries are kept as
ideas; everything else (the toolchain, the memory model, the loop, the world format, the
renderer, the save format, the interpreter) was replaced.

### Platform and toolchain

- **Changed:** SI.EXE is a 16-bit real-mode program in Borland C++ 2.0's medium model, with
  Turbo Assembler 2.51 and TLINK 4.0 overlays (U7 engine 1.1, 16.1, `SI:si/main/BUILD.md`).
  U8.EXE is a 16-bit protected-mode program for the Phar Lap 286 extender, in Borland C++ 3.1's
  large model with TASM 3.1, bound behind Origin's extender (section 1, `lib/U8.DEF`,
  `build.py`).
- **Changed:** start-up checks. SI.EXE needs XMS and refuses an EMS driver (U7 engine 5.2, 16.3,
  `SI:si/main/xmm/xmminit.c:OpenExtendedMemory`); U8.EXE checks for a 386, 2 MB of memory, 3 MB
  of disk, a mouse and `FILES=40` (section 2, `U8/HARDWARE.C`, `U8/INIT.C`).

### Program structure and size

- **Gone:** the launcher chain. Serpent Isle is a launcher, `SERPENT.COM`, that runs the menu,
  the intro, SI.EXE and the endgame one after another by exit code (U7 engine 2, 17,
  `SI:serpent/`, `SI:mainmenu/`). U8.EXE is one program: the main menu, the intro and endgame
  flics and the credits run inside it as processes (section 2, `U8/PREAMBLE.C`,
  `U8/FLICPLAY.C`, `U8/MAINMENU.C`).
- **Changed:** size. SI.EXE is 754,240 bytes, 346 recorded rows, mostly segments (U7 engine
  16.1); U8.EXE is a 225,136-byte extender in front of an NE image of 147 code segments, built
  from 180 C files, 2 C++ files and 50 assembly modules (section 1).
- **Changed:** the shape of the program. SI.EXE calls one step function, `RunGameStep`, in a
  loop (U7 engine 4.1, `SI:si/main/main.c`); U8.EXE is a process kernel: everything that happens
  over time is a process with a priority and dependencies, run by `Kernel::doProcesses`
  (section 3, `U8/KERNEL.C`).

### Timing

- **Changed:** the game clock. SI.EXE's clock moves one tick per step, and `WaitForFrame` holds
  the loop to 10 steps a second (U7 engine 4.2, 16.2, `SI:si/main/speed.c`). U8.EXE's clock is
  the `Animation` real-time process at 30 Hz, run from the timer interrupt, so game time no
  longer depends on how fast the loop draws (section 3, `U8/GAMETIME.C`).
- **Kept:** a 60 Hz timer paces the program in both (`TICKS_PER_SECOND 60` in
  `SI:si/zevent/systimer.c`, U7 engine 4.2; `SystemTimer` in `U8/SYSTIMER.C`, section 3).

### Memory and overlays

- **Gone:** overlays. SI.EXE overlays its code with the stock Borland manager and caches overlays
  in XMS (U7 engine 16.1, 16.3, `_OvrInitExt` in `SI:si/main/init.c`); U8.EXE has none, because
  the extender loads the whole image (section 13).
- **Changed:** the heap. SI.EXE runs in flat real mode and hands out XMS from the "Voodoo" block,
  a bump allocator that never frees (U7 engine 5.2, `SI:si/main/xmm/vooalloc.c`); U8.EXE gives
  each allocation its own selector, allocates first-fit and can compact by moving selectors
  (section 4, `U8/DEXT286/CPROTMEM.C`).
- **Changed:** the caches. SI.EXE keeps shapes, faces, gumps, paperdolls and usecode in one
  record cache in XMS (U7 engine 5.3, `SI:si/common/rescache.c`); U8.EXE has one cache for
  shapes, frames and globs with handlers per type (`XCACHE/CACHE.C`), a 30-slot usecode unit
  cache and a 20,000-byte heap, YAMM, for usecode strings and lists (section 4, `U8/YAMM.C`).

### Data files and formats

- **Kept:** most data is in Flex archives, indexed files of records (U7 engine 10.1,
  `SI:si/common/flex.c`; section 9, `POLIB/INC/FLEX.H`); their layouts were not compared.
- **Changed:** graphics. Serpent Isle reads `SHAPES.VGA`, `FACES.VGA`, `GUMPS.VGA` and
  `PAPERDOL.VGA` (U7 engine 5.3, 16.5, `SI:si/main/u7manage.c`); Ultima VIII reads
  `u8shapes.flx` (shipped compressed and unpacked at first start), `u8gumps.flx` and
  `u8fonts.flx`, and has no face portraits (sections 2, 6 and 9).
- **Changed:** the weapon, armour and monster tables. Serpent Isle reads them from `STATIC` .DAT
  files (U7 engine 10.2, `SI:si/main/voolook.c:LoadItemDataFiles`); in Ultima VIII they are
  arrays in U8.EXE's data segment, so changing them means patching the program (section 12,
  `U8/WPNCACHE.C`, `U8/ARMORDAT.C`, `U8/MONDATA.C`).

### World representation

- **Changed:** items. Serpent Isle keeps every object in one buffer of 8-byte records, sized by
  `AllocItemBuffer(6668, 256, 100)` (U7 engine 6.2, `SI:si/main/initwp.c`); Ultima VIII has
  9,216 items in ten parallel arrays, addressed by a 16-bit referent (section 5,
  `ITEM/ITEMDATA.H`).
- **Changed:** the map. Serpent Isle has one 12 x 12 grid of regions with ground drawn from chunk
  cells (`U7MAP`, `U7CHUNKS`), fixed objects in `U7IFIXnn` and movable ones in `U7IREGnn`, four
  regions loaded (U7 engine 6.1, 6.2, `SI:si/main/initwp.c` `AddMap(12)`). Ultima VIII has
  numbered maps of 64 x 64 regions of 512 units, one map loaded at a time from `fixed.dat` and
  `nonfixed.dat`, with glob eggs expanded into scenery as regions come near (section 5,
  `ITEM/ITEMCACH.C`, `ITEM/GLOB.C`). No ground layer of chunk cells was found **(inferred)**.
- **Changed:** the active area. Serpent Isle keeps an 80 x 80 cell window around the camera,
  moved in 16-cell steps (U7 engine 6.4, `CELL_WINDOW` in `SI:si/common/mapview.h`); Ultima VIII
  keeps a diamond of regions, the fast area, and tells items when they enter and leave it
  (section 5).

### Rendering and video

- **Kept:** VGA mode 13h, 320 x 200 in 256 colours (`BiosVideoModes` in
  `SI:si/main/video/vidmode.c`, U7 engine 7.1; section 6, `U8/GRAPHICS/CVIDMODE.C`).
- **Changed:** drawing. Serpent Isle repaints the world each frame into an XMS buffer, ground
  first, then items through a render order of up to 1,024 items, a depth buffer and an occlusion
  mask (U7 engine 7.1, 7.2, `SI:si/common/sortitem.c`, `depthbuf.asm`). Ultima VIII keeps a
  persistent display list of nodes and "drawn over" edges and redraws only the areas that
  changed (section 6, `U8/DLIST.C`, `U8/DLITEM.C`).
- **Changed:** palettes. Serpent Isle swaps whole palettes for the time of day, light sources
  and weather (U7 engine 7.3, `SI:si/main/palette/creeper.c`); Ultima VIII has one palette,
  `u8pal.pal`, with fades, lightning flashes and the rain and firestorm palettes (section 6,
  `U8/PAL.C`). **Kept:** translucency by colour tables (`SI:si/main/xmm/drawblnd.asm`, U7 engine
  7.2; `xformpal.dat`, section 6).
- **Changed:** movies. Serpent Isle's intro and endgame are separate programs (U7 engine 17);
  Ultima VIII plays "skip flics" (`.skf`) inside the game (section 6, `U8/FLICPLAY.C`).

### Input

- **Changed:** Serpent Isle reads one key or mouse event per step inside `RunGameStep` (U7 engine
  4.1, 8, `SI:si/zevent/u7event.c`); Ultima VIII's dispatcher is a daemon process with a 25-event
  ring that routes events through a stack of gumps (section 7, `U8/DISPATCH.C`).
- **New:** recording and replaying input (`-record`, `-playback`; section 7); Serpent Isle's
  command line has no such switch (U7 engine 3.1) **(inferred)**.

### Sound

- **Kept:** the Miles libraries. Serpent Isle uses Miles AIL 2.14 with drivers listed in
  `snddrvrs.dat` (U7 engine 16.5, `SI:si/main/sound/ail.asm`); Ultima VIII plays XMIDI through
  the Miles XMIDI driver DLL and Miles timer services (section 8, `lib/AILXMI.DEF`,
  `lib/AIL16.ASM`).
- **New:** Ultima VIII mixes its own effects, four 8-bit channels at 11,025 Hz, with volume set by
  the sound's distance from the camera (section 8, `U8/DAC.ASM`, `SOUND/DSFXMAN.C`).
- **Changed:** speech. Serpent Isle's goes through `SI:si/sound/voice.c` and the AIL drivers
  (U7 engine 9.2, 16.5); Ultima VIII keeps one speech file per shape, compressed with Sonarc and
  decoded by its own `DCMP8` (section 8, `SOUND/SONARC.C`, `lib/DCMP8.ASM`).

### Save format

- **Kept:** the game in progress is a folder of files, packed into one file per slot (U7 engine
  10.3, `SI:si/main/dirpack.c:SaveGameFile::save`; section 9, `U8/SAVEGAME.C`).
- **Changed:** what is saved of running code. Serpent Isle saves its queue of pending scripted
  actions (`ACTION.DAT`, `SI:si/main/actqueue.c`, U7 engine 10.3); Ultima VIII saves the whole
  process table in `kernel.dat`, usecode routines with their stacks included, so a scene half
  played survives a save (section 3, `Kernel::save`).

### Scripting and conversation

- **Changed:** the usecode machine. Serpent Isle runs one function per type (NPCs 0x400 plus
  their number) for one of 7 events, with Black Gate's 52 opcodes and 198 engine calls, and
  loads a function with its whole call tree (U7 engine 11.1 to 11.4, 16.6,
  `SI:si/inter/inter.h`, `SI:si/inter/ucintrin.c`). Ultima VIII runs classes (an item's class
  is its shape, an NPC's 1024 plus its number) with 32 event slots, about 110 opcodes and about
  250 intrinsics called directly on the C stack, and each running routine is a kernel process
  (section 10, `U8/INTER.C`, `U8/UPROCESS.C`; [MECHANICS.md](MECHANICS.md) section 1).
- **Changed:** conversation. Serpent Isle's interpreter has `CONVERSE` and `CASE` opcodes over an
  engine keyword list (U7 engine 11.2, `SI:si/inter/keywords.c`); in Ultima VIII a menu hands
  back the chosen line as a string, which usecode compares by string equality (opcode 0x26;
  [MECHANICS.md](MECHANICS.md) section 3, `U8/BARK.C`).

### AI and schedules

- **Changed:** activities. Serpent Isle has 53 activity handlers in C and reads schedules from
  `SCHEDULE.DAT` (U7 engine 12.1, 12.2, `WorkTypeHandlers` in `SI:si/main/actitem.c`); in Ultima
  VIII schedules are usecode, sent hourly as event 8, and the engine keeps only `CombatBrain` and
  `Loiter` (section 11, `U8/COMBATBR.C`, `U8/LOITER.C`).
- **Changed:** who acts. Serpent Isle loops over NPCs spending move points (U7 engine 12.3,
  `SI:si/main/combat/attack.c`); in Ultima VIII each action is its own animation process
  (section 11, `U8/ANIMPRIM.C`).
- **Changed:** paths. Serpent Isle plans a route with wall following and straightening (U7
  engine 12.4, `SI:si/main/npcpath.c`); Ultima VIII's `PathFinder` is a greedy walker, one
  process per NPC, that follows obstacles within a step budget (section 11, `U8/PATHFIND.C`).

### Random numbers

- **Kept, exactly:** the generator's code, nearly `seed = seed * 65539 + 1` (0x10003; section
  14 has the carry quirk that makes it differ), the high word as the result, the
  initial seed 0x0BAD0BAD and the low bit forced on by `SetRandomSeed`
  (`SI:si/common/random.asm`, U7 engine 14; section 14, `U8/RANDINT.ASM`). This is the one piece
  of code visibly carried over, and U8's copy still exports `Ultima5Random` (section 16).
- **Changed:** the seed is saved in `avatar.dat` instead of `RANDSEED.DAT`
  (`SI:si/common/randseed.c`; section 14, `ITEM/NPC.C`).

### Copy protection and cheats

- **Gone:** copy protection. Serpent Isle's is in usecode, a quiz with a penalty mode (U7 engine
  15, Ultima7_Decomp `docs/MECHANICS.md` 16.11, `SI:si/usecode/FEDABIBL.use`); none was found in
  U8.EXE (section 15) **(inferred)**.
- **Changed:** cheats. Serpent Isle switches them on with a password argument (U7 engine 15,
  16.4, `SI:si/main/preload.c`); Ultima VIII hashes the `-cheat` argument and compares it with a
  code for the day of the week (section 2, `U8/MAIN.C`).

### How much carried over

- 21 of the roughly 235 module base names in `source/` also occur in Serpent Isle's source
  (`colbuf`, `systimer`, `flex`, `savegame`, `inter` and others), but the one pair compared,
  `SI:si/main/colbuf.c` and `U8/COLBUF.C`, does different jobs (game arguments and interrupt
  stubs against a collision buffer) **(inferred:** the names were reused, not the code**)**.
- Beyond the generator and the unused `"u7items."` string in `ITEM/ITEMCACH.C` (section 5), the
  shared parts are designs, not code: Flex files, usecode driven by events, eggs, gumps and Miles
  sound (this section and section 16).

---

## 18. Open questions and contradictions

Contradictions between the docs, or between the docs and the code:

1. **Compiler version.** [../README.md](../README.md) says "Borland C++ 3.0"; BUILD.md,
   PORTING.md, LESSONS-DECOMPILATION.md and `build.py` say 3.1.
2. **What stayed binary.** README says the helper libraries "were left as binary", and
   LESSONS-DECOMPILATION section 3 counts the Miles `AIL16` among them; but `lib/AIL16.ASM` and
   `lib/DCMP8.ASM` are disassemblies that `build.py` assembles (BUILD.md "What happens":
   `lib/*.ASM --TASM`).
3. **Build defaults.** `build.py` is at the repository root, but its defaults resolve `references/` two folders above it
   (`ROOT = HERE.parents[1]`), as if it still sat in a larger tree.
4. **Speech file names.** LESSONS-DECOMPILATION section 5 writes `SOUND/E<npc>.FLX`; MECHANICS
   section 3 says the number is a *shape*; the code comment in `SOUND/DSFXMAN.C` says "npc type".
   The code agrees with MECHANICS.
5. **Replay speed.** ultima8-portable/README.md says replays run "10 to 20 times faster" than
   play; ROADMAP W1 measured about 0.6x on a 360-second recording, and one long recording diverged
   at game second 5649.
6. **Missing files.** ROADMAP.md cites `HANDOFF-live-view.md`, `PLAN-assists.md` and
   `game/port/livelink.cpp`; none is in this repository.

Questions the code raises:

7. **Memory check.** `main` asks for 2,000,000 bytes (`HardwareChecker(3000000L, 2000000L, ...)`),
   but the error says "at least 3580K bytes of free memory" (`U8/HARDWARE.C`).
8. **`-cache` has no effect** (inferred): `initCache` stores the size, then `allocateCache` sets
   `totalBytes = free - 0x1000` (`XCACHE/CACHE.C`).
9. **Stack size.** `_stklen = 0x8000` in `U8/MAIN.C`, `STACKSIZE 8192` in `lib/U8.DEF`. Which one
   Phar Lap honours is not stated.
10. **YAMM is not saved** (inferred): `Yamm::save` and `Yamm::load` have no callers in `source/`,
    yet usecode processes saved in `kernel.dat` can hold YAMM handles. `Yamm::load` would also put
    the list head at offset 8 where `initYamm` puts it at 1. Whether a save made mid-conversation
    loses strings is not shown.
11. **Timer rate loop.** `Kernel::calculateTimerRate` scans the real-time list with
    `i < count - 1`, skipping its last member; whether the last entry is a terminator is not
    clear.
12. **`-demo`** is in `validArgs` but `parseCommandLine` has no case for it, so `options.demo` is
    never set from the command line (and `CommandLineOptions` has no constructor).
13. **Music devices.** The DOS music card list has no Roland MT-32 entry, while the port defaults
    to an emulated MT-32. How a card type maps to a Miles driver is decided by the installed
    `AILXMI.DLL`, which is not in the repository.
14. **Original record and playback** (`events.dat`): implemented, but nothing says it was ever
    tried.
15. **`Process` header.** `PROC_DEPFAILED` is defined twice in `GLIB/PROCESS.H` with two different
    comments ("waited on" and "notified of").

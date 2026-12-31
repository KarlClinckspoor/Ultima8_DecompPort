# The native port on Exhume: how it is built and how it works

**Where it stands (2026-12-31).** The port plays the whole game, replays all 55 recorded sessions with DOS's state at
every checkpoint, and reads and writes DOS's saved games. The first public build is
[0.5.0-beta4](https://github.com/KarlClinckspoor/Ultima8_DecompPort/releases/tag/0.5.0-beta4), for Linux on x86-64. The sections
after the next are in the order the work was done, each true at its date.

## Building and running it

On Linux, x86-64. It needs clang, CMake, Ninja, pkg-config, Python 3, curl and git, and the development files SDL3 wants for
windows and sound; on Ubuntu:

```sh
sudo apt install git curl clang cmake ninja-build pkg-config python3 binutils \
    libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev \
    libxkbcommon-dev libwayland-dev libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev \
    libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev
git clone --recurse-submodules https://github.com/KarlClinckspoor/Ultima8_DecompPort
cd Ultima8_DecompPort
sh exhume/tools/setup-libs.sh build/libs           # SDL3 and libmt32emu, once
sh exhume/tools/setup-sound.sh build/nuked-opl3    # the Sound Blaster's music chip, once
python3 tools/portlink.py --link build/u8port
build/u8port --data "/path/to/Ultima 8/ENGLISH"
```

No Borland or Phar Lap file is needed. `build/u8port --help` lists the options. Saved games and settings go to `~/.u8port`
(`--home DIR` or `U8PORT_HOME` for another). The older port, `ultima8-portable/`, uses the same folder and other saved games:
if you have both, give this one a home of its own. The editor finds `build/u8port` by itself when it is built in `build/editor`
([its README](../ultima8-portable/editor/README.md#building)).

`python3 tools/test.py --no-game` checks what needs no game files ("The checks", below).

## The plan

Started 2026-12-11. The port is rebuilt from `source/`, the decompiled C++ that rebuilds `U8.EXE`
byte for byte, the way the Ultima VI, Savage Empire and Martian Dreams ports and Underworld
Exhumed were built: one tree, two builds, and every session replayed in DOS and in the port with
equal state at every checkpoint. The earlier port in `ultima8-portable/` is a separate C++ copy of
the game; it stays as it is, and its platform layer and its C++ for the assembly modules are a
source to take from, not the starting point.

## Exhume

[Exhume](https://github.com/abedegno/Exhume) is a submodule at `exhume/`, from Karl's fork
(KarlClinckspoor/Exhume), branch `u8-pharlap`. Its commit is the pin. The branch is the
upstream master (7d859c1: the replay changes made for Ultima VI, `RP_FAR_STORAGE`, `RP_START`,
`[replay] build`, `dos_env`, `rp_exec` and the rest, and the `borland-tc20` profile) with what
Ultima VIII needs on top, each a default that keeps the code before it, for the upstream PR:

- `RP_IVT_PTR()` and `RP_VGA_SEG` in replay.c: the vector table and the VGA window, which under
  Phar Lap 286 are selectors the game maps, not real mode's segments 0 and A000h;
- C linkage for the hooks in portable.h when the game is C++ (Borland's `-P`), since replay.c
  is C.

The port takes from it, as the Ultima VI ports do:

- `runtime/include/portable.h`, staged beside `source/`'s headers in the DOS build, its hooks
  the original tokens there (the gate proves they cost no byte);
- `runtime/replay/replay.c`, compiled by the replay DOS build and by the port;
- `tools/replay.py` and `tools/golden.py`: recording, replaying, comparing and goldens.

`build.py` stays the gate: `build.py --borland ... --pharlap ... --libs ... --original <U8.EXE>`
compares the rebuilt U8.EXE with the shipped one part by part. On master it prints
`identical: 289 of 291 parts`: the build stamp in data/seg_148 (9 bytes) and the debug data
differ, and nothing else. A change to `source/` keeps that report as it is, the debug data's size
aside (a renamed type changes only the mangled names there). Exhume has no profile for Borland C++ 3.1 under Phar Lap 286, so its own build and
gate do not apply here.

## What is different from the other Exhume ports

- **C++.** Every source compiles with `-P`. Exhume's `portcheck.py` compiles C only, so
  `tools/portmeasure.py` does its measurement for C++.
- **Protected mode.** U8.EXE runs under Phar Lap's 286 DOS extender: far pointers hold selectors,
  not paragraphs, memory comes from the Phar Lap API (`DosAllocSeg`, `DosMapLinSeg`,
  `DosAllocRealSeg` ...), and interrupts go through its handlers (`REGS_BINT`, `PIHANDLER`).
  Exhume's runtime has a paragraph map for real-mode programs; this port needs a selector table
  in its place, and a Phar Lap layer.
- **Size.** 230 modules linked into U8.EXE, 52 of them assembly.

## Measurement (2026-12-11)

`python3 tools/portmeasure.py` compiles every source of `source/` for a 64-bit Linux host with
clang, unchanged:

| | |
| --- | --- |
| Sources | 182 (C++ and C, not the usecode) |
| Compile as they are | 28 |
| Distinct errors | 898 |

| Errors | What |
| ---: | --- |
| 229 | C++ rules Borland C++ 3.1 did not apply: a jump past an initialisation in a `switch`, casts used as lvalues, pointer conversions |
| 190 | registers (`_AX` ...) and `asm` statements |
| 186 | far pointers and segments (`MK_FP`, `FP_SEG`, `FP_OFF`) |
| 129 | names the sources take from headers that have no stand-in yet |
| 65 | the Phar Lap API |
| 45 | Borland's library (`random`, `find_t`, `unlink` ...) |
| 32 | knock-on errors after an `asm` statement |
| 6 | `operator new` declared with a 16-bit `size_t` |
| 16 | other |

The link's unresolved names come once the sources compile: the 52 assembly modules' entry
points (23 of them already compared with the original by `ultima8-portable/tests/asm_diff.py`),
Borland's library and the Phar Lap API.

## Steps

1. The submodule and this measurement. *Done.*
2. Make `source/` compile for the host, each change the original tokens under Borland
   (`portable.h`'s way, through `source/`'s own `hookgame.h`), with `build.py`'s gate after each
   module: types and widths first, then far pointers, registers and the C++ rules. *Done*
   (steps 2 and 5 below), but for the integer audit's findings.
3. The replay DOS build: hooks at every input in `source/` (keys, mouse, timer, file times, disk
   free, the music driver's read-backs), Exhume's `replay.c` linked in, and the first sessions
   recorded in DOSBox-X from a new game. *Done* ([tests/replay](../tests/replay/README.md)).
4. The port links: a selector table and the Phar Lap layer, Borland's library, the assembly
   modules in C (each compared with the original in Unicorn), and the platform layer. Run as far
   as Devon's opening talk. *Done.*
5. The port replays the DOS sessions with every dump identical to DOS; goldens for CI. *Done* for the game's
   state; the pictures that differ are explained in [tests/replay](../tests/replay/README.md). The sessions need the game's files, so they are run by hand; GitHub runs only what
   needs none.

## Step 2: every source compiles for the host (2026-12-11)

`python3 tools/portmeasure.py` now reports all 171 sources that are not DOS-only compiling for
the host with no error, and the gate shows the DOS build as it was on master after every change.
What it took:

- **The portability layer for C++.** `port/u8compat.h` is Exhume's `compat.h` with what C++
  needs on top: the library calls that are also method names (`read`, `write`, `open`, `close`,
  `unlink`, `rename`, `exit`) renamed with object-like macros; Borland's C++ `random`, `abs`, and
  no `max` or `min`; the Borland names Exhume's stand-in headers lack (conio's screen calls,
  `find_t`, `chsize`, `ctrlbrk` ...); and the void `main`, renamed `u8_void_main` and called by
  `port/u8main.cpp`, the `PORT_GAME_MAIN` Exhume's runtime runs. `port/include` has stand-ins for
  Phar Lap's `phapi.h` and for `process.h` and `direct.h`.
- **`portable.h` in the DOS build.** `build.py` stages Exhume's `runtime/include/portable.h` as
  `SRC\EXHUME\PORTABLE.H`; `source/U8/PORTCPP.H` includes it, and adds the macros C++ needed,
  each the original tokens under Borland: `TEMP_REF` (a temporary bound to a reference),
  `VA_FROM` (a `va_list` taken from a parameter's address), `FETCH` (a cast used as an lvalue to
  step through usecode), `CASE_SCOPE` (a block around a `case` whose locals another case jumps
  past), `INTS_SAVE_OFF` and the other interrupt-flag macros, and `FRAME_PUSH` and `FRAME_POP`
  (the machine stack used as a stack of words).
- **Source changes the gate proves free.** Reference parameters made `const` where temporaries
  are passed; `operator new(size_t)`; enum casts; loop counters used after their loop declared
  before it; a far pointer's offset kept in a 16-bit integer written `FP_OFF`.
- **DOS-only files.** Eleven sources are the DOS machine itself: Phar Lap's descriptors and
  selectors (`DOSFIX32`, `DEXT286`), the protected-mode heap, the BIOS timer, the PIT, the mouse
  driver, the VGA mode switch, the interrupt chain and the hardware checks. Each says
  `port: dos-only` in its header, as Exhume's `portcheck.py` reads it; the port replaces them in
  `port/`, and `portmeasure.py` lists them instead of compiling them.
- **Host versions of inline assembly.** The BIOS, DOS and port I/O the game's C++ does in inline
  assembly has a host version beside it under `#ifdef __TURBOC__`, as Underworld Exhumed's
  sources do: the same register loads through `compat.h`'s register file and `geninterrupt`, and
  `outportb`, so the runtime sees the calls DOS saw. Where DOS read arguments off its own stack
  frame (`List::constructList`, `NewGump::registerHotKeys`, `getRomFontPtr`), the host reads them
  as parameters.

Still open before the link: Exhume's C runtime declares its functions with C linkage and has no
`extern "C"` for C++ callers, so the link needs that settled (*done, step 4*); the widths pass
(`unsigned` and `int` are 16 bits in DOS) and the host warnings (*done, step 5*).


## Step 3: the replay build (2026-12-11)

The hooks, `RPGAME.H`, `RPDUMP.C` and `build.py --replay` are in, and the DOS build is unchanged.
`U8RP.EXE` runs in DOSBox-X: a short session into a new game records, and its replays are
byte-identical. `docs/HANDOFF-EXHUME.md` has the details. (Since then 55 recordings are kept, in `tests/replay`.)

## Step 4: the link (started 2026-12-14)

`python3 tools/portlink.py` compiles the game, `port/` and Exhume's runtime for the host and lists the
names that the game uses and nothing defines (`--list all`; `--who NAME` for who uses one).

| | Names missing |
| --- | ---: |
| Before | 249 |
| Exhume's C declared as C to the game's C++ (`port/u8compat.h`) | 212 |
| The Phar Lap layer | 179 |
| The assembly modules in C++ (step 6); `port/ailgame.h`, so that Exhume's AIL library builds | 85 |
| The DOS-only sources (below), and `NEWHOOK.ASM`'s flag | 62 |
| The keyboard and the reads behind the hooks (`port/u8input.cpp`) | 58 |
| Borland's file name, drive, memory, Ctrl-Break and console calls, in Exhume's library | 43 |
| The inline functions that sources call and do not define (`port/inlines.cpp`) | 35 |
| The XMIDI driver DLL's calls, on Exhume's XMIDI shell (`port/xmidrv.cpp`) | 14 |
| `DCMP8`, the speech decoder (`port/asm/dcmp8.cpp`) | 13 |
| The program: the intrinsics, the main, `replay.c` (below) | 0 |

The 179: 87 from assembly modules, 15 from DOS-only sources not replaced yet (the mouse, the video mode,
the hardware checks, the sound library's timer, and a list's destructor in `CINTLIST.C`), and 77 others: the
XMIDI driver, Exhume's `replay.c` and diagnostics, a few of Borland's calls, the interrupt flag, constructors
that Borland found inline in other sources, and parts of the same DOS-only and assembly classes.

The 85, now that no assembly module is missing: the same 15 DOS-only names, and 70 others: the XMIDI driver's
entry points (`XMI_*`, which go to Exhume's `xmidi.c`), `replay.c`'s hooks (`rp_*`), a few of Borland's
calls, and the inline constructors. Three of Exhume's files still need bindings the port does not have yet:
`sys/gamedir.c` (`PORT_GAME_EXE`), `x86/asmrt.c` (`asmgame.h`, for translated assembly, which this port has
none of) and the platform backend. The runtime's C sees only the game's `HOOKGAME.H` of its headers: the rest
would hide the host's (`U8\STDINT.H`).

The 13 were `replay.c`'s hooks (`rp_*`), the port's own `port_intrinsic`, `port_debug_break` and
`u8_void_main`, and Exhume's `port_log` and `port_fatal`, which a project's main defines. `port/u8compat.h`
no longer declares Borland's calls itself: Exhume's stand-in headers do (`direct.h` among them), and it
includes them inside `extern "C"`.

**The program.** `python3 tools/portlink.py --link build/u8port` links it: the game, `port/`, Exhume's runtime
and `replay.c`, the SDL3 platform layer and the OPL emulator. It needs SDL3 and libmt32emu
(`sh exhume/tools/setup-libs.sh build/libs`; where SDL's X11 check wants the XTEST headers, build SDL with
`-DSDL_X11_XTEST=OFF`) and Nuked OPL3 (`sh exhume/tools/setup-sound.sh build/nuked-opl3`), all under `build/`,
which git ignores. `build/u8port --data GAME` plays from the user's copy (`--help` for the rest); it finds the
game by its `U8.EXE`, which must be the shipped 2.13 (`port/portmain.c` checks its size and CRC-32) but for the armour, weapon and
monster tables. u8edit changes those in `U8.EXE`, and the port plays with what they hold (`port/exetables.cpp`). It runs
the intro.

| File | What it is |
| --- | --- |
| `port/portmain.c` | the main: the options, the game's folder and the home directory over it, the screen, the PIT and the timer's IRQ, the sound, and the platform's `port_log` and `port_fatal`; the divide trap; `port_check_exe` |
| `port/intrinsics.cpp` | `port_intrinsic`, written by `tools/genintrinsics.py` from `ultima8-portable/tools/data/intrinsics.txt` (the retail `UNKCOFF.DAT`'s order): each of the 256 reads its arguments from the usecode stack as Borland passed them and calls the function, a member one as `this->Class::name`, since DOS called that function's address and never through the virtual table. `--check` says whether the file is current |
| `port/savefmt.cpp`, `savetable.cpp`, `dosaddr.txt` | DOS's `KERNEL.DAT`, read and written ("Saved games" below) |
| `port/u8main.cpp` | `PORT_GAME_MAIN`: the game's thread, its static constructors, `main`, then `exit(0)` as C0 did, which runs the Phar Lap exit list (`portgame.h`'s `PORT_EXIT_CHAIN`) |

- **The static constructors run on the game's thread.** C0 ran them after the extender's set-up, and
  `TYPE.C`'s opens the game's files. On the host they would run before `main`, with no game folder, heap or
  selectors, so `portlink.py --link` takes each game object's start function off the list that the host runs and
  names it in a table, `u8_constructors` (`objcopy`, on copies of the objects; Linux and Windows), and `u8main.cpp` runs it. No source gives a `#pragma startup` priority, so
  C0's order was the link's, and the table is in `lib/U8.LNK`'s order.
- **Windows.** `tools/package/windows-port.sh OUTDIR` builds `u8port.exe` on Linux with mingw-w64, and
  `tools/test.py --port OUTDIR/u8port.exe` replays the sessions in it under Wine: all as in DOS. It is a windowed
  program that writes to the terminal it was started from (`port/windows/console.c`), takes file names in UTF-8
  (`u8port.manifest`), and keeps its files in `%APPDATA%\u8port-beta`.
- **macOS.** `tools/package/macos.sh` runs `portlink.py --arch` once for Apple silicon and once for Intel and joins
  the two. A Mac has no `objcopy`, so the game's C++ is compiled to assembly and `mac_assembly()` edits that text
  before it is assembled: the start functions leave `__mod_init_func` and get the table's names. The game's packed
  tables hold pointers at odd addresses, which Apple's newer pointer format cannot describe: `-no_fixup_chains`.
  GitHub's Macs build it, start it and run `tools/porttest.py`. No session has been replayed on one, as that needs
  the game's files. It keeps its files in `~/Library/Application Support/u8port-beta`.
- **The screen is linear A0000h.** The game draws through selectors onto the VGA's 64 KB
  (`CPYVD.ASM`'s `SlamScreen` copies whole frames), so the main makes the Phar Lap layer's A0000h
  mode 13h's memory (`vga_linear_window`, fork). Mode 13h's scan-out was wrong in Exhume for every pixel past
  the fourth (UW2 draws unchained); fixed in the fork, with a test.
- **Fixed on the way:** `ReadFile` and `WriteFile` cut a buffer's offset to 16 bits, and a buffer in the
  program's data (a region longer than 64 KB on the host) was read to another address (`port/asm/dosfile.h`);
  `INIT.C` writes the language's letter into string literals, which the host keeps read-only
  (`PORTCPP.H`'s `WRITABLE_LITERAL`, in `U8DIR.C`); `CAMERA.C` took a display list node's offset with
  `FP_OFF`, where the host needs `NODE_OFF`; `SONARC.C` steps through the speech and sound blocks by
  moving the selectors' bases (`incPtr`), which leaves a host pointer where it was, so the decoder read the
  first block forever; `Item::ask` and `Item::getSliderInput` were void, but each ends in a call that returns
  the gump's process, which Borland left in DX:AX for the usecode to wait on: the port gave 0, and the usecode
  went on without an answer (both now return it; the DOS code is the same).
- **DOS through `geninterrupt` and `int86`:** the fork answers 21h functions 3Eh, 58h, 67h, 68h and 5Ch and
  the BIOS's teletype (10h function 0Eh).
- **The sound card's mixer ports** (224h, 225h): the game writes them once, 0Bh to register 83h, before it
  starts the card (`SNDMGR.C`), and never reads them. The Sound Blaster Pro's mixer has no such register, and
  nothing in it is a volume; the port ignores the write (`-v` logs it), as nothing it plays depends on it.
- **Replays:** every session matches DOS's golden ("The checks", below).

**The music driver.** Ultima 8 imports its `XMI_` calls from `AILXMI.DLL`, which the installer copied from
`SOUND\A16MT32.DLL` (the MT-32 through an MPU-401) or `SOUND\A16SBFM.DLL` (the Sound Blaster's FM chip).
Both are Miles' XMIDI driver of AIL 2.14 (its public-domain source is at github.com/Tronix286/AIL2), built
as Phar Lap DLLs with Origin's changes, "Sound System Modifications 10-13-1993 By Aaron Martin": the bar
count is the music's own, set by its CALLBACK_TRIG controllers and never counted from the beats or the time
signatures, the beat and bar queries are not advanced, `XMI_measure_count` gives at least 1, and
`XMI_branch_index` tells whether it found the marker (the music's transitions test it). `port/xmidrv.cpp`
puts the calls on Exhume's `xmidi.c` with `Synth.rev214` and `Synth.origin1993` set (fork, below) over
`mt32.c` or `yamaha.c`, and reads the user's DLL for the game's view of it: the description table from its
data segment, at the offset its `describe_driver` returns, and the synthesiser by its device names. The game
serves the driver itself (`MusicProcess`, at the table's 120 Hz), as with the DLL, which registers no AIL
timer.

GOG's `AILXMI.DLL` is the MT-32's, which is silent without the user's ROM images. So when a game is played with
sound and no ROMs are found (`--mt32-roms`, `roms/` in the home, DOSBox's folders), the port reads
`SOUND\A16SBFM.DLL` in its place, and clears `Music::mpu_401_device`, which the game sets from `AILXMI.DLL` itself:
set, it loads no timbres and the FM chip plays no note. A recording or a replay always has the driver the game is set up for, since the
answers it holds are that driver's.

`tools/xmicheck.py` runs the user's DLL in Unicorn beside the port's driver, making the calls the game makes
(each tune of `MUSIC.FLX` for that driver registered, its timbres installed from the GTL record on the FM
chip, started, served, its status and measure asked, branched, stopped, released) and compares every byte
each writes to the MPU-401 or the FM chip, tick for tick, and every answer. The MT-32's is the same for all
33 tunes (3600 ticks each: 199128 writes, 34289 answers), and since 2026-12-22 so is the FM chip's (165273
writes, 34381 answers). Three things were missing:

- the DLL plays MIDI channels 2 to 15, where AIL's own drivers stop at 10, so whole parts of the music were
  silent, notes in 19 of the 33 tunes (`Synth.max_rec_chan`);
- a voice that a note off frees goes to the first note without one, and the voices go by priority again 5
  times in 120 services: what Origin's ALE.INC adds (`port/originfm.c`). The music never has more notes than
  the chip has voices, so only made-up tunes show it: `--stress N` plays N of them, up to 30 notes at once.

Origin's time-variant timbres (TVFX) are in the DLL but not in the game's library, whose 269 timbres are
plain ones, so the port does not have them. With 32 notes at once AIL's note queue wraps wrongly and sends
junk; the port does not copy that, and no tune comes near it.

```sh
exhume/.venv/bin/python tools/xmicheck.py --data GAME                    # the game's AILXMI.DLL
exhume/.venv/bin/python tools/xmicheck.py --data GAME --dll GAME/SOUND/A16SBFM.DLL
```

**The inline copies.** Borland had no shared definition of the small functions the headers declare
(`Rect::Rect`, `NewGumpId::NewGumpId`, `MemHandle::init` and the rest): each source defined, at its top, the
ones it used, inline. A source built with `-vi-`, or a virtual one, had them emitted out of line, and the
linker kept one copy, which the calls in other sources that did not define them reached. The sources hold 539
such definitions of 137 functions. On the host every copy that the compiler does not expand is a weak symbol,
and the linker keeps one of each for the whole game, so the copies must agree. They do, but for two: twelve
functions are written in more than one way, and ten of those do the same thing (`init(0, 0)` against the
three fields it sets, `MOUSE_MOVED` against 0). The two that differ are in `ZACKCMP\DESKIP.C`: its `Rect()`
is the whole screen where the others' leaves the rectangle alone, and its `Vport()` sets neither `seg` nor
`f_10`. Borland expanded both there; `PORTCPP.H`'s `OWN_INLINE` makes the host always expand them, so DESKIP.C
emits neither and no other source can get its bodies, nor it theirs. `port/inlines.cpp` has the eight copies
that a source calls and defines nowhere, from the module that gave DOS its copy (`docs/crosswalk.csv`); they
are weak, not inline, as Clang emits only the base-object form of an inline constructor marked `used`.

**The keyboard.** Ultima 8 reads its keys through the BIOS (int 16h), so the platform's scan codes go to
Exhume's BIOS keyboard (`runtime/port/sys/bioskbd.c`, added for this; `getch`, `kbhit` and `bioskey` too),
through `kbd_byte` and `kbd_tick_ms` in `port/u8input.cpp`. The same file has the reads behind the hooks that
`DISPATCH.C` compiles only for the replay DOS build: the BIOS key, the shift flags, the day of the week and the
mouse.

**The DOS-only sources.** Each has a file in `port/` that keeps what the game sees of it:

| File | Replaces |
| --- | --- |
| `port/ktimer.cpp` | `EVENT\KTIMER.C`, the process that ran Miles' AIL16 timer services. AIL16 is Exhume's AIL library, built with `AIL_GAME_PIT` (`port/ailgame.h`), which calls the game's `hook_timer_process`, `unhook_timer_process` and `set_PIT_period` where AIL16 did. Nothing in Ultima 8 registers an AIL timer (no game source calls `AIL_register_timer`, the XMIDI driver DLL names no AIL entry point, and `MusicProcess` serves the driver), so the process is made, keeping its process number, and never connected |
| `port/cintlist.cpp` | `EVENT\CINTLIST.C`: only `DoubleLinkedList`'s destructor, which `NEWGUMP.C` needs; the port installs no interrupt through the list |
| `port/cvidmode.cpp` | `GRAPHICS\CVIDMODE.C`: the BIOS's record of the mode, and a mode set through Exhume's VGA BIOS (`vgabios_set_mode`); the tweaked modes' register writes as they were |
| `port/hardware.cpp` | `HARDWARE.C`: the disk through `getdfree`, the memory from the port's heap, a 386, the port's mouse driver |
| `port/cmouse.cpp`, `port/mousedrv.cpp` | `EVENT\CMOUSE.C`, as the replay build has it (no event hook; the driver's answers at init recorded), on the port's int 33h driver: the position follows the host's pointer in the driver's 640 by 200 (640 by 400 in 50-row text), inside the box the game sets, and in text mode the driver draws the pointer |

**The PIT.** The kernel programs the PIT (`Kernel::setPitDivisor`, ports 43h and 40h) for its most frequent
real-time process, and its handler counts `u8RpClock`. Exhume's PIT thread keeps channel 0 as written
(`runtime/port/sys/pit.c`, added for this) and raises IRQ 0 at that rate through the PICs, where the port's
handler counts the tick (`port/u8io.cpp`); the sound's clock (`ail_now_us`, the card's and the music's) moves
with the same ticks, and under replay with the replayed clock (`RPGAME.H`'s `RP_PORT_CLOCK_READ`).
`HOOKGAME.H` declares `u8RpClock` as an `unsigned int` in the port, 32 bits as in DOS.

**The Phar Lap layer.** It links with the game's objects, passes its own tests, and runs the game to its
intro.

| File | Replaces |
| --- | --- |
| `exhume/runtime/pharlap/` | the extender: linear memory, the descriptor table, `MK_FP`, `FP_SEG` and `FP_OFF` (`selmap.c`, in place of Exhume's `parmap.c`), the Phar Lap calls (`pharlap.c`, `include/phapi.h`), and finding the program's image and stack (`progmem.c`) |
| `port/u8sel.cpp` | the game's classes over it: the selector ring and descriptor tables (`DEXT286\SELMNGR.C`, `CDESC.C`) |
| `port/u8heap.cpp` | the protected-mode heap (`DEXT286\CPROTMEM.C`), behind `farmalloc`, `malloc` and `new` |
| `port/drive.cpp` | nothing of DOS: a test's mouse, keys and view of the screen over the link (`docs/LIVE-VIEW.md`) |
| `port/spanker.cpp` | `DOSFIX32\SPANKER.C`, `DESCRIPT.C` ; its call once a pass of the main loop keeps the Hero's journey (`docs/JOURNEY.md`) |
| `port/biostime.cpp` | `BIOSTIME.C` |

- **One block is the machine's linear memory**, low memory and extended memory, and the descriptor table is a
  real table of `Desc`: the sources that read it (`CACHE.C`, `DESKIP.C`, `DEBUGUMP.C`) work as they are.
- **Heap blocks never move.** In DOS the garbage collector slides blocks and rebases their selectors; the port's
  pointers are host addresses and would be left behind. The collector still asks the game for memory back.
  The heap is larger instead: 8 MB for the cache, 64 MB for the rest.
- **`free` goes to the game's heap too**: the kernel frees with it what it made with `new`.
- **The display list's nodes keep DOS's offsets.** A node is 45 bytes on the host, 39 in DOS (its vtable
  pointer is 8 bytes), and 1500 of them would pass the 64 KB that 16-bit offsets reach. So the offsets stay
  39 apart, as in DOS, and each names a 45-byte slot: `DLIST.H`'s `NODE` and `NODE_OFF`, which the DOS
  build compiles as before (`MK_FP` and `FP_OFF`).
- **The main** calls `u8_timer_start` (IRQ 0's handler), and `exit` runs `pharlap_run_exit_list`. Interrupt
  8's vector is kept (`pharlap_handler`) but not called: the tick comes through the PICs.

`python3 tools/porttest.py` builds and runs the layer's tests (`--cxx g++ --sanitize` with the sanitizers);
they need no game files.

**Compilers.** `clang++` for the host: `sudo apt install clang`. For the others, `mingw-w64` or Zig's clang
(`uv tool install ziglang`, then `python-zig c++ -target aarch64-macos` or `x86_64-windows-gnu`). The layer
compiles for both; it has run on Linux only.

## Step 5: widths and layout (2026-12-14)

Every `int`, `unsigned` and `long` of the game, locals and parameters too, is now `int16`, `uint16`, `int32`
or `uint32` (`source/U8/PORTCPP.H`; the same types to Borland). `python3 tools/widths.py` did it, 4841 places
in 309 files, and `--check` lists any that come back. A line whose comment says "host int" is left alone.

What the types alone do not settle has a macro in `PORTCPP.H`, the original tokens to Borland:

| Macro | For |
| --- | --- |
| `FAR_LONG`, `FAR_PTR`, `FAR_STORE` | a pointer that usecode keeps in 32 bits: selector and offset on the host, so the low word of a string's pointer is still its handle |
| `PTRLONG` | an unsigned long that holds a pointer and is never saved (`MemHandle`, `mapNames`) |
| `ENUM16` | enums of 16 bits |
| `VA_SMALL`, `VA_BEGIN` | 16-bit arguments of variadic functions |
| `HOST_RETURN`, `HOST_UNREACHED` | a function that ends with no return: what DOS left in AX, read from the disassembly, or 0 where no caller reads it |
| `POP_BOTH`, `PUT_NEXT` | expressions whose order C++ leaves open, in the order of Borland's code |
| `SIZE_IS` | the size of a structure that the game reads from a file or a save, checked by both compilers |

- **`portmeasure.py` is stricter**: warnings that mean a lost or made-up value are errors (`STRICT`). All 172
  sources pass.
- **Search loops** (usecode 0x70 to 0x73) keep their finder on the usecode stack, which saves hold, and drop it
  by its DOS size. The host stores the same bytes, DOS's address of the virtual table included
  (`port_finder_word`, `port/savefmt.cpp`), so a save made in the middle of a search loop works both ways.
- **`printf` and `scanf`** go through `port/u8format.cpp`, which reads Borland's sizes (`%ld` is 32 bits).
- **Intrinsics**: usecode opcode 0x0F calls `port_intrinsic(number, arguments, bytes)` (`port/intrinsics.cpp`, step 4).

**The integer audit.** Borland computes in 16 bits and compares an unsigned value with a signed one as unsigned;
the host does both in 32 bits, signed. `python3 tools/intaudit.py` (Exhume's, taught C++) lists every expression
where that can change the result: 544 when it was first run. Those that the game's values can reach now have the
cast that DOS applies (`(uint16)(avatarX - xd + 1) <= x2`), and Borland's code is the same with them: tests on map
coordinates, heights and footprints; weights and volumes of stacks; missiles; the camera and the shadow squares;
flags; the row table of a viewport; `NewGumpId::check`; `IntList::removeFromList` of a process that is not listed.
The rest were read and left: indexes into small tables, string lengths, screen and dialog positions, loop bounds,
and the skip-shape writers, whose rows never run backwards. A session that differs from DOS is the test of that.

## Step 6: the assembly modules (started 2026-12-14)

Each module the game needs gets a C++ file of its own name in `port/asm/`, begun from the old port's
(`ultima8-portable/game/`). `port/asm/asmdraw.h` has what the drawing ones share.

`tools/asmtest.py` proves them: it runs the routine's own machine code, out of the U8.EXE that the DOS build
makes, in an emulator of the processor (Unicorn), and the C++ on the same random input, and compares the
result and every byte of the memory the two share. `port/tests/asmcases.py` makes the inputs.

```sh
exhume/.venv/bin/python tools/asmtest.py --dos OUT          # OUT: a build.py --dos run's --out folder
exhume/.venv/bin/python tools/asmtest.py --dos OUT --deep   # thirty times the cases, a new seed
```

| Modules | Routines | State |
| --- | --- | --- |
| The shape drawers, `COLLIDE`, boxes, lines and pixels, viewport copies, screen scrolls (24 modules) | 24 | the same as the original: 9,000 random cases each, and with the undefined-behaviour sanitizer |
| `CACHENOD`, `RANDINT`, `GETRGB`, `SETRGB` (port accesses compared too) | 32 | the same |
| `AREAFIND`, `MOTCHECK` (calls to other modules compared too) | 3 | the same |
| `DLASM`, `VIEWFILE` | 7 | the same |
| `CALLDTOR` | 1 | a virtual destructor called in place; not tested, as it reads its caller's frame |
| `INTERUPT` (the PICs' masks and the end of interrupt; port accesses compared) | 3 | the same |
| The DOS files (`FILEUTIL`, `OPENFILE`, `RCFILE`, `READFILE`, `ROFILE`, `SEEKFILE`, `WRITFILE`) | 8 | on Exhume's Borland library (`bc_open` and the rest); not tested here, as the emulator has no DOS: the sessions' saved games test them |
| `DAC`, the mixer (its private variables compared too, found from the map's module data starts) | 7 | the same; `DGTL_init` and `DGTL_shutdown` start and stop the card, and are not run |
| `SBDAC`, the card | 6 | the port's own card on Exhume's DAC; `DAC_Output` is compared through the mixer, the rest is not run |
| `DCMP8` (`lib/`, Speech Compression's speech decoder, a finished object in the DOS build) | 1 | the same: valid blocks of every coding and filter order, and broken checksums |
| `NEWHOOK`, the mouse driver's event hook | 0 | not installed in the port, as in the replay build; only `fakeStackOverflowFlag` is kept, which nothing sets |

A call to another module goes, on both sides, to a stand-in in `port/tests/asmcases.py` (`CALLS`), which
records what it was given and answers the same to both; the two records are compared. An object with a vtable
is made by its own constructor on the host and given the game's vtable in DOS, and compared member by member,
as the two lay it out differently. A routine that calls DOS or does arithmetic on selectors cannot be run this
way. Two things it showed:

- **`SDFDXF.ASM` loses its stack** on an uncompressed, translucent, mirrored frame that no side cuts: DOS
  crashed. The C++ stops with a message there, and the test leaves that input out.
- **`CPYVD.ASM`'s other routines** are called by nothing, so only `SlamScreen` is there.
- **The DOS file calls** keep what the assembly did around each `int 21h`: `fileerr`, the 0FFF0h-byte chunks
  whose offset wraps in the buffer's selector, `WriteFile`'s 1 whatever happens and 7Fh for a short write, a
  write of 0 bytes cutting the file (Exhume's `chsize`), and `CloseFile`'s 3E00h. Handles are binary, as DOS's
  are. `file_attribs` and `OpenFile` are called by nothing.
- **The mixer** (`port/asm/dac.cpp`) is DAC.ASM routine for routine: the 16-bit offsets wrap in the sample's
  selector, and the test for a block that ends before the stop is the assembly's 32-bit sum, its carry out lost.
  The test plays all four channels, then a random run of the game's calls, and compares the channels, the mix
  and the card's bytes; a fifth of the mixes put the four channels' sum on the clip table's edges. A planted
  `0xFFFE` for the sum's `0xFFFF` is not caught: the two differ in one block in 65,536.
- **The card** (`port/asm/sbdac.cpp`) is a position on Exhume's sound clock (`ail_now_us`, the music's too) at
  the rate SB.ASM's time constant gives, 11,111 Hz, not 11,025; each half the mixer fills goes to Exhume's DAC
  (`hw_dac_play`, under AIL's lock) for the next time the card comes to it. The half `DAC_update` sees is
  SNDMGR.C's `u8RpCardHalf`, now compiled in the port too, so a replay reads the recorded one. SB.ASM has no
  part in the port.
- **The interrupt flag and IRQ 0.** In the port the timer's work runs on the game's thread at its clock reads,
  as in the replay build, so `INTS_OFF` and the rest do nothing (`port/u8io.cpp`). The kernel's masking of
  IRQ 0 is real: Exhume's 8259 PICs (`runtime/port/sys/pic.c`, added for this) hold a tick that comes while it
  is masked and count it when it is unmasked, as the PC did.

## Saved games (2026-12-22)

The port's saved games and the original's are the same files: `U8.EXE` 2.13 (one program in all four languages)
loads the port's, and the port loads `U8.EXE`'s. Only `KERNEL.DAT` needed work. DOS wrote the kernel's variables
and every process object to it as they lay in memory, and read them back the same way.

- **What differs in memory.** The port's classes are packed and their numbers have Borland's sizes, so only the
  pointers (4 bytes in DOS) and the virtual tables' addresses (2 bytes) are not the same. A virtual table's
  address in `U8.EXE`'s data segment also says which class a saved object is of.
- **`tools/gensavefmt.py`** writes `port/savetable.cpp`: the bytes, pointers and tables of each class in order,
  from clang's record layouts, with the addresses in `port/dosaddr.txt`, which it takes from the link maps. The
  sizes it gives were checked against the objects in DOS saves. A new pointer in a process class stops it until
  its table says what a load does with that pointer. `--check` says whether the file is current.
- **Pointers in a save** are stale, and DOS's loads replace those they use. The port writes 0 for the others,
  and not null where a load tests that.
- **The replay build** has its data elsewhere, so its saves and `U8.EXE`'s are not interchangeable in DOS. The
  port tells the two apart and reads both. It writes `U8.EXE`'s, or the replay build's with
  `U8PORT_SAVE_FOR=replay` in the environment, which is how the two were compared.
- **A save it cannot read**, such as one from the port before this or from `ultima8-portable`, ends the game with a
  message before anything is freed (`port_check_save`).
- **As in DOS**, strings that a running script holds are not saved (`docs/ENGINE.md`), and a script stopped inside
  a routine that it called has a stale return address after a load in another run of the game.

What was checked: the session `saves` leaves the same files as DOS but for stale addresses and unused bytes in
`KERNEL.DAT`. The session `continue` starts from the save that `saves` left; from DOS's copy or the port's, DOS and
the port go through the same states.

## Text screens (2026-12-22)

The cheat menu, the hardware test (`-test`) and the debugger are text screens, 80 by 50
(`BASECAM.C`'s `textVideoMode`). The port ignored their int 10h calls, so they opened over a frozen
picture of the game. Exhume's VGA now has text mode (`exhume/runtime/port/gfx/vga.c`, `vgabios.c`),
on the same video memory as mode 13h: the game sets both modes with the memory kept, and what the
text screen leaves there shows in the next dump of the screen, in the port as in DOS.

The characters are the public domain font8x8's, not IBM's. To compare the screens with DOS's byte for
byte, give the port the emulator's: `U8PORT_ROM_FONT=FILE`, 9728 bytes, the characters 0 to 255 of the
8x8, 8x14 and 8x16 fonts whose addresses int 10h function 1130h gives (BH 3, 2 and 6). Such a file is
never committed. With it, the palettes and screens at the cheat switch are DOS's, except in one dump
the letters of text that is not the same: the build's date and time, and the free memory and the
selectors the menu prints.

## What goes to Exhume

Exhume covered real-mode programs only. The protected-mode work may be offered to it, so whatever is not about
Ultima 8 belongs in our fork (`KarlClinckspoor/Exhume`, branch `u8-pharlap`), in Exhume's style, with its
documentation and tests, one subject to a commit. `port/` keeps what depends on the game's own classes.

| In the fork | Where |
| --- | --- |
| Protected mode and the Phar Lap calls | `runtime/pharlap/`, `docs/port.md` ("Protected mode and Phar Lap"), `runtime/tests/pharlap_test.c` |
| `[port] extender = "pharlap"` | `tools/portcfg.py`, `docs/config.md` |
| `replay.c` and `portable.h` for protected mode and C++ | commit 46c0047 |
| `chsize` | `runtime/port/sys/borland.c` |
| The 8259 PICs | `runtime/port/sys/pic.c`, `runtime/tests/pic_test.c`, `docs/port.md` |
| `ail_lock`, for a game's own sound code | `runtime/port/sound/ail.c`, `aildrv.h` |
| The PIT's channel 0, and `AIL_GAME_PIT` for a game whose kernel owns the PIT | `runtime/port/sys/pit.c`, `runtime/port/sound/ail.c`, `runtime/tests/pit_test.c`, `docs/port.md` |
| The BIOS's keyboard: int 16h, `bioskey`, `getch`, `kbhit` | `runtime/port/sys/bioskbd.c`, `runtime/tests/bioskbd_test.c`, `docs/port.md` |
| Borland's `fnsplit`, `fnmerge`, `movmem`, `setmem`, `_fstrlen`, `_fmemcpy`, `_dos_findfirst`, the drives, `ctrlbrk`, conio's window | `runtime/port/sys/borland.c`, `runtime/port/include/` (`direct.h` new), `docs/port.md` |
| AIL 2.14's XMIDI shell (`Synth.rev214`) and Origin's 1993 build of it (`Synth.origin1993`); `xmidi_branch_index` returns whether it found the marker | `runtime/port/sound/xmidi.c`, `aildrv.h`, `docs/port.md` |
| Mode 13h's scan-out fixed; `vga_linear_window`, for a game that writes A0000h as plain memory | `runtime/port/gfx/vga.c`, `runtime/tests/vga_test.c`, `docs/port.md` |
| Text mode (`vga_text_window`) and the VGA BIOS's int 10h, with a public domain font; `geninterrupt(33h)` | `runtime/port/gfx/`, `tools/font8x8c.py`, `runtime/tests/vga_test.c`, `docs/port.md` |
| The XMIDI shell with a driver that receives more channels than AIL's 10 | `runtime/port/sound/xmidi.c` |

| May follow | Now |
| --- | --- |
| C++ in the integer audit, and in the other tools as far as it is general | `tools/intaudit.py`, `portmeasure.py`, `portlink.py`, `widths.py` |
| `printf` and `scanf` with Borland's sizes | `port/u8format.cpp` |
| Comparing an assembly module with its C in Unicorn, for a program with selectors | `tools/asmtest.py`; to be made general when the modules are done |
| Comparing an AIL driver built as an NE DLL with Exhume's drivers in Unicorn | `tools/xmicheck.py`; `ailcheck.py` compares `.ADV` drivers against a port's logs |
| Building a C++ port with its static constructors run on the game's thread, in the DOS link's order | `tools/portlink.py --link`; Exhume's `portbuild.py` builds C |

## Saves, and how the program ends (2026-12-26)

- **A save is written beside the old one** (`U8SAVE.$$$`) and takes its name only when every write
  succeeded, so a full disk leaves the old save, its description and `NONFIXED.DAT`'s changes as they were,
  and the player is told. `WRITFILE.ASM` left the error in `fileerr`, which nothing looked at;
  `port_write_failed` (`port/asm/writfile.cpp`) keeps it for the whole save. DOS's program is unchanged.
- **A save is checked before anything is given up for it** (`port/savecheck.cpp`): the names and sizes of its
  files, `KERNEL.DAT`'s records and classes, the item cache's links, slots and coordinates. A bad one is
  refused with a message and the game goes on. `u8port --check-save FILE...` asks the same from the command
  line. Item types are not checked: real saves hold types above 2047.
- **At the start** the game in progress (`GAMEDAT`) gets the same check. Scripts that cannot be read are set
  aside as `KERNEL.BAD-n`, anything worse as the folder `GAMEDAT.BAD-n`; nothing is deleted.
- **Closing the window** stops the game's thread at its next clock read, closes a recording whole and
  flushes the files, then ends (`end_game`, called by the platform layer while SDL still runs: after
  `SDL_Quit` a sleeping thread never wakes). F11 pauses the game's clock.
- **The black box** (Exhume's recording of every session, for bug reports) is linked but not started:
  recording turns the longer reach and the moving leap off, which would change play for everyone.
- **`portlink.py --keep DIR`** compiles only what has changed since the last run.

## The checks (2026-12-26)

```sh
python3 tools/test.py               # source checks, port tests, a build, every session replayed against DOS's goldens
python3 tools/test.py --full        # the same, and the tests and sessions again with the sanitizers
python3 tools/test.py --no-game     # what needs no game data; GitHub's `port` job runs this with --full
python3 tools/test.py --port EXE NAME ...     # some sessions in a build you have
```

It prints a table and ends with 1 if anything failed. `--full` builds the port with the address and
undefined-behaviour sanitizers (`portlink.py --sanitize address,undefined`), as Underworld Exhumed's full check
does; the first report fails the session. The runs and their logs are in `build/test`.

- **What a session proves.** At each checkpoint the items, people, flags, clock and both random seeds are DOS's.
  The second seed, Borland's `rand`, is in the dump since 2026-12-26 (`RPDUMP.C`, `BRND`): before that,
  a run could draw a different number of values from it and still pass.
- **The recorded clock and buttons.** An exclusive process (`DISPATCH.C`) polls the mouse without
  going round the main loop, so the replay build now pumps its clock there too; without it, a click in a book
  or on a plaque was measured against a clock that stood still. `GRAVITY.C` read the mouse itself during a fall and
  now takes the last poll's buttons, which a recording holds. Both changes are under `HOOKED`: the DOS game is as it was.
- **New sessions** can be played in the port by a script that sees the game (`tools/replay/live.py`); DOS then
  judges the recording like any other.
- **What the new sessions found.** `things` and `ending` differed from DOS in one freed item. `MISSILE.C` asks whether a
  throw is too steep, but Borland compared with the BP register in place of `speed >> 2` (`cmp es:[bx+0Ah], bp`), and BP,
  an address in the 32K stack, is above any speed: DOS never refuses a throw for being steep. The port did. It has DOS's
  answer now. The sanitizers found a file name copied onto itself (`CFILE.C`) and an offset from a null pointer
  (`IWRITSKP.C`), both without effect.
- **The pentacle ritual** has a session of its own, `pentacle`, from a made save beside Vardion's pentacle (Flame Bolt). **Not
  covered:** the other eleven spells laid out there, and a cast that fails.

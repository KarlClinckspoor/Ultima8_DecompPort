# Handoff: the U8 port on Exhume (2026-12-12)

**A working note of 11 to 14 December 2026, kept as a record.** Where the port stands now, and how to build it, is in
[PORT-EXHUME.md](PORT-EXHUME.md); the sessions and how to make them are in [tests/replay](../tests/replay/README.md). The
branches named here are gone from GitHub (what was merged is in `master`; the pull requests can still be read), and
the folders `U8/tools/...` are not in this repository.

PR #10 was merged into `master` on 2026-12-12, and `replay/sound-saves` after it ("Sound, saving and loading").
Work since then was on `replay/combat-spells`, merged into `master` on 2026-12-14: the next section. Its last steps were Torwin's quest, then
the Titans' speech and the game without speech. **To do next:** the list under "Open".

Where the restart of the port on Exhume stands, for whoever picks it up. The plan and the
measurements are in `docs/PORT-EXHUME.md`; this note is what is done, what is built but not yet
run, and what comes next.

## Combat, spells, Torwin and the Titans (branch `replay/combat-spells`, 2026-12-12)

Karl asked for a scripted fight with a ghoul, then for every spell, then for a save for Torwin's quest, then for the
places with speech (the four Titans), and last for the game with the speech file gone or the speech off. The scripts and
recordings are in `tests/replay/`. No file in `source/` changed; new in `tools/replay/`: `torwin_save.py`,
`hydros_save.py` and `u8save.py`, which both use.

| Session | What it shows | Two replays (60000 and 45000 cycles) |
| --- | --- | --- |
| `ghoul` | a sword from map 50, then a ghoul on map 4 killed with swings and kicks, starting stats | same dumps |
| `spells-earth` | Rock Flesh, Summon Undead, Open Ground, Withstand Death, Grant Peace, Call Quake, Mask of Death, Death Speak (on no necromancer), Meteor Shower | same |
| `spells-golem` | Create Golem, "Follow": it comes to the Avatar, and again after he walks off (re-recorded 2026-12-14) | same |
| `spells-air1` | Divination, Healing Touch, Reveal, Fade From Sight, Air Walk, Hear Truth (re-recorded 2026-12-14: below) | same |
| `spells-air2` | Aerial Servant, a burn from the campfire, Restoration, Intervention (re-recorded 2026-12-14) | same |
| `spells-ether` | Summon Creature twice, Confusion, Call Destruction, Death Blast, Etherial Travel | same |
| `spells-devastation` | Devastation, and the tombstone | same |
| `spells-fire1` | Extinguish, Ignite, Flash, Endure Heat, Fire Shield, Armour of Flames | same |
| `spells-fire2` | Flame Bolt, Create Fire, Explosion, Summon Daemon, Banish Daemon, Conflagration | same |
| `spells-death-speak` | Death Speak on the first necromancer (map 62, 24063,29503,64): sits up, gives the whole speech, lies down | same |
| `torwin` | Torwin's quest from a made save: "Hear Truth" below | same |
| `titan-lithos` | Lithos's whole scene | same |
| `titan-stratos` | Stratos, every question of a first visit | same |
| `titan-hydros` | Hydros, from a made save, up to her farewell | same |
| `titan-pyros` | Pyros in Malchir's ritual, then the Guardian | same |
| `speech-off` | Sound FX off, then Lithos with his lines as text | same |

All spells are cast from the game's own test menu (cheats on, then a left click on the Avatar, "Spell
Book"). That skips keys, foci, reagents, scrolls and the pentagram, so **casting the normal way is not covered**.

**Death Speak.** It failed at first because of the script, not the story: the click on the body was sent
as the recording ended. With the timing right it works. `deathSpeak()` (`ERTHSPEL.unk`) checks only for 1
mana and a target of type 623; `NEC1::use` picks the speech by the body's quality (1 to 6) and that body's own
`metNec` flag. Neither checks Vividos, the key or the order. In the real game (from Karl) the necromancers
are met in sequence, after the drop to their map, with the key from Vividos (which key was not looked up);
the session skips all that. Do not use "Jump ahead" / "ginaf" before it: that sets `metNec1` to `metNec6`,
and they then only say that they will not help further.

**Hear Truth.** Done in `torwin`: the spell is cast from its focus, not the test menu. Cyrrus answers "Have you
seen Torwin?" with "(yes I have)", and "Where is he?" sets `torwinGottaJump`; then Torwin at Windy Point, up to his
jump (`torwinJumped`, `solvedMystery`, `hasXavierFoci`). The question needs `spokeAboutTorwinS` (flag 115) and
`spokeAboutTorwinX` (116), which `tools/replay/torwin_save.py` sets in a saved game made from `torwin-base`
(`tests/replay/README.md`, "Torwin's quest"). Flag numbers: a flag's place in `FLAGS.unk`, adding the widths, plus 14
from `hearTruthActive` on; checked against the usecode for the flags Cyrrus and Torwin use. Two replays of `torwin`:
the same `STATE.OUT` (60000 and 45000 cycles). Not covered: giving the Focus back to Xavier, the ring, and Rhian.
Orlok the innkeeper (map 39) also answers to the spell in his tales; no session with him is finished.

**The Titans' speech.** Done in `titan-lithos`, `titan-stratos`, `titan-hydros` and `titan-pyros`. Films of the same
recordings were searched for the decoded samples of each Titan's file; lines found: Lithos 16 of 20, Stratos 28 of
40, Hydros 17 of 33, Pyros 10 of 13, and the Guardian's two after Pyros. Nearly all the others belong to other
situations (a later visit, the fights at the end); Stratos's "Take this Focus" was just under the limit. Places:

- Lithos: 1850,1850,0 on map 31; Stratos: 10640,17230,112 on map 37; Hydros: 19950,14300,136 on map 26. Their eggs
  start the scene when the Avatar arrives.
- Pyros: the test menu's "Demo", "Run Pyros" starts Malchir's ritual. Not played: the Obsidian Fortress before it.
- `getPowerAO` (flag 78) decides whether Hydros talks; `tools/replay/hydros_save.py` sets it.

**Without speech.** There is no switch for speech alone; it goes with Sound FX.

- Sound FX off (`speech-off`): Lithos's lines come as text, and the intro shows its subtitles (the intro is not kept).
- `E433.FLX` or `E109.FLX` taken away, sound on: the lines come as text.
- **The Guardian has no text.** `Item::bark` returns before it makes any for him (`source/ITEM/ITEM.C`, referent
  666). Seen with `E666.FLX` taken away; with the sound off it is only read in the code.

**Open:**

1. ~~`spells-air1`~~ (2026-12-14): the test menu's spell list moves up 8 pixels after Fade From Sight (its top
   row from y 18 to y 10), so the last two clicks hit the row below: Intervention ("In Sanct An Jux") and Reveal
   ("Ort Lor") instead of Air Walk and Hear Truth. The script now clicks 8 pixels higher for those two, and the new
   recording casts Air Walk ("Vas Hur Por", 15 mana) and Hear Truth ("An Quas Lor", 3). Two replays (60000 and 45000
   cycles): the same `STATE.OUT`. Mana is byte 45 of an NPC's 49 in the dump's `NPC ` section.
2. ~~`spells-air2`~~ (2026-12-14): Restoration had never been cast. Aerial Servant asks for a second target once the
   servant has flown to the first; the script clicked it during the casting gesture, so the servant took the click
   meant for Restoration instead. (An earlier note here blamed the Avatar's full health; the spell takes its 15 mana
   before it asks for a target.) The new script waits, then walks him into the campfire: health 42 to 39, Restoration
   ("Vas In Mani") back to 42, mana 39 to 24.
3. ~~`spells-death-speak`~~ (2026-12-14): two replays (60000 and 45000 cycles) give byte-identical `STATE.OUT`s.
4. ~~The golem following~~ (2026-12-14): the old script clicked "Attack", the row under "Follow". It also needs
   open ground: beside the camp the golem is stuck among the scenery. It now goes from 488 units away to 64, and after
   the Avatar's walk from 316 to 76.
5. ~~`tests/replay/README.md`~~ (2026-12-14): it has rows for `ghoul` and the spell sessions, and the test menu. The
   notes below are still only here.
6. The shipped `U8.EXE` has not been tried with any of this section's Titan or no-speech scenes, nor with the
   30-second question limit: all of it is the replay build and the decompiled code.
7. Speech not reached yet: the Ancient Ones (`E44`, `E597`, `E129`) and Khumash-Gor (`E289`) in the tomb on map 54,
   near 11544,2848,8; the Titans at the end, on maps 44 to 47; Hydros set free; Stratos on later visits.
8. ~~The Guardian's text~~: Karl decided (2026-12-14) that he stays silent when he cannot be heard, as in the
   original.
9. ~~The branch is not merged into `master`~~: merged 2026-12-14.

**Learned about scripts:**

- Two recordings of one script are not always the same run (four of `spells-golem`'s script gave four different
  files, and in one the menu click missed). Look at what a new recording did before keeping it; its replays are exact.
- Create Golem works only on earth (types 3, 4, 9 and 470), not on stone. Its quake can move the next menu 8 pixels.
- For a spell with two targets, leave about 700 polls between them.
- Runs go in `U8/tools/u8rp/runs/`, not `/tmp`: dense full dumps filled the quota there and cut recordings short.
- GAP is the wait **before** its entry. To let something play out, put the wait on the next entry.
- After a teleport to a new map the "get up" scene ignores keys (`c`, `P`) and the camera is still moving, so
  menus open at other heights: wait about 400 to 600 polls.
- Menus also move when somebody's speech is on the screen.
- A question closes by itself after about 30 seconds with no answer (`InputGump`, `source/U8/BARK.C`). Most scripts
  ask again, so the menu seems never to move; Malchir takes it for a refusal and attacks.
- In the options, move the pointer to the line first and click some time later; a click at once is lost.
  The game clock stands still there, so the dumps have no screens of it: film it instead.
- A double click is `m:X,Y,1/20 m:X,Y/3 m:X,Y,1/3 m:X,Y/3`; `dbl:` did not work on Orlok.
- `CK=4` or `CK=10` on long runs writes gigabytes; use `CK=80`. Nine replays at once need `LIMIT` over 900.

**Outside the repository:** the generator and the viewers are in `U8/tools/u8rp/spell-scripts/` (`gen.py`
writes the spell scripts; `see.py`, `npc.py`, `pos.py`, `near.py`, `tm.py` read dumps and maps; their paths
still name the old scratch folder, and `near.py` needs files extracted there). The runs are in
`U8/tools/u8rp/runs/` (2.5 GB), all from this work: `nec`, `orlok`, `o*`, `v_*`. They can be deleted.

The Titans' files are in `U8/tools/u8rp/titans/` (1.7 GB): `film_*/film.mp4` to look at and hear; `rec.sh NAME`, which
records `NAME.script` there; and `voices.py FILM FLX DECODED`, which lists the lines heard in a film (the decoded samples
are in `decoder/out/`, made by `decoder/dec`). `data_nofile/` is a copy of the game without three speech files. The
`run_*` and `check` folders can be deleted. They all hold the game's data: never commit them.

Karl's UltimaCartographer repository has maps of U8, for finding places.

## Sound, saving and loading (branch `replay/sound-saves`, 2026-12-12)

**Works.** Sessions record and replay with the sound card and the music on, and with saves and loads:

| Session | Checked |
| --- | --- |
| `devon`, recorded again with sound | two replays, at 60000 and 45000 cycles: the same `STATE.OUT` |
| `saves` (new): F7, a save into the diary, F8, a load from the diary | the same, and the replays' `SAVEGAME` and `GAMEDAT` files are the same too |
| `teleport`, recorded again with sound | two replays, at 60000 and 45000 cycles: the same `STATE.OUT` |
| `sound` (new): music and sound off and on, F7, both off, F8 seven times | the same, and once more at normal speed (`watch`) |
| a run started from an earlier run's saves (`SAVES=`; not kept) | two replays, the same |

- **Digital sound** needed one hook. The game mixes its sounds itself, from the timer's work, which
  already runs at the pumps; all it takes from the card is which half of the DMA buffer is playing
  (`SBDAC.ASM`'s `DAC_update`, through `SNDMGR.C`'s `u8RpCardHalf`, `SND_READ` driver 0). In a replay of
  `devon` the card's own answer differed at 11,372 of 31,809 reads and the dumps were still the same.
- **Music**: the XMIDI driver is stepped from the timer's work too. What the game reads back (status,
  measure, branch) is `SND_READ` driver 1 (`AMUSIC.CPP`).
- The kernel's interrupt stack is 1800h bytes in the replay build (960h in the game), as the recording
  is now written from there too.
- **Saving and loading** needed no change.
- The gate: 289 of 291 parts, `compare.txt` the same as before.

**A bug of the shipped game, kept.** Saving while a conversation's script runs and loading that save
ends in a general protection fault in `YammList::operator=`. The kernel saves the running scripts, but
nothing saves the heap their strings are in (`Yamm::save` and `Yamm::load` have no callers). The shipped
`U8.EXE` faults at the same place (CS:IP 056F:0712) from the same keys. So save at quiet moments.

**Speech** (`speech`, new): the Guardian speaks after one save or load in three. Two replays give the same
dumps, and with `E666.FLX` taken away the burst of sound is gone. A load takes the random seed from the
save, so loading one save again always rolls the same; saving at another moment rolls afresh.

**Videos** (`u8rp.sh film REC OUT`; `tests/replay/README.md`, "Videos"). Ultima VI's port films itself at
its virtual clock (`--video`); here the replay DOS build does it, `source/U8/RPFILM.C`, and
`tools/replay/film.py` puts picture, mixer output and music together. The music is caught as the bytes sent
to the MPU-401 (DOSBox-X's `oss` device, writing to a file), and one MIDI clock byte a tick, sent by the game,
places them. DOSBox-X's own capture (`DX-CAPTURE`) aborts when the game changes the screen mode.

**Saved games belong to one build.** `KERNEL.DAT` holds the process objects as they are in memory, with
that build's addresses. `U8.EXE` crashes on a save made by `U8RP.EXE`; the same build loads it.

**The recording's own `KERNEL.DAT` can differ from its replays'** by two bytes in an `AnimPrimitive`: its
`saved...` fields, which the game sets and reads only when it tests a move (`dest`) and otherwise saves
as the heap left them. Harmless.

**Left to do:**

1. Listen to `play` and `watch` in a window: nobody has judged the sound by ear.
2. `SNDCHECK.OUT` (Exhume's count of the sound reads that differed) is sometimes empty, filming or not.
   The dumps do not depend on it; the cause was not looked for.
3. Voices other than the Guardian's: the characters who have them only appear late in the story.

**Worth knowing.**
- Sounds are mixed between processes, not in the interrupt, so a slow frame can repeat a little of the
  buffer. In `devon`, 1 to 2% of the time is in waits of 3 clock ticks or more.
- Recordings grow about 5 MB an hour from the sound reads, by `devon`'s rate.
- Compare runs made with the same `CK`: another environment size moves DOS's vectors in `NULL`.
- FluidSynth opens the desktop's audio itself, whatever `SDL_AUDIODRIVER` says; `SOUNDFONT=/none` stops it.
- All recordings from before this branch lack the sound stream and have to be made again.

## The first kept session (2026-12-12): done

`tests/replay/devon.rec`: a new game, three questions to Devon and goodbye, a run, a look and the
backpack. Two replays through Exhume's `tools/replay.py` give the same `STATE.OUT`, byte for byte,
and so does one at 40000 cycles against the recording's own dump, but for the interrupt vectors
(`NULL`: the key feeder is resident only while recording). `tests/replay/README.md` has the commands.

- **Nobody has to play.** `tools/replay/keyfeed.py` now feeds the mouse as well as the keys: the
  replay build reads int 33h function 3 once a poll of the dispatcher, so a script's moves, clicks
  and held buttons land on fixed polls. (Underworld Exhumed's DOS steps move and click the emulated
  mouse in real time and cannot drag.) Write short sessions as scripts; only whole-game runs need a
  person (`tools/replay/u8rp.sh play`, where the arrow
  keys walk; its window has not been tried).
- **`mapNum`** is set to 0 under `HOOKED` in `GLOB.C` (see "First runs").
- **`UNKCOFF.DAT`**: `build.py --replay` also writes it under `stage/USECODE`, for `--stage`.
- **`build.py --replay --cached`** does nothing when the sources have not changed, as `replay.py`
  calls the build before every replay.

- **Modal windows stopped the clock** (fixed): `TightDispatcher::run` had no pump, so while a menu, a
  question or a slider was open the replay build's timer stood still, where the original's interrupt
  runs on, and a single click there was never delivered. Recordings made before this fix do not
  replay on later builds; `devon.rec` was made again.
- **The cheats work from a script** (`tests/replay/teleport.rec`): hackmover and teleport. Numbers
  typed into the cheat menu are a RECORDED value (`RV_TYPED_INT`), read only when recording. Its
  flag names and the F-key debug screens (`scanf`, `waitForKey`) are still not recorded.

**Since then:** the sessions asked for here exist, and the native port (step 4, not started when this was
written) plays the whole game: `docs/PORT-EXHUME.md`. Open: the upstream PR for Exhume's two bindings.

**Open:** `portmeasure.py` needs
`clang++`, which Karl's machine does not have, so the host compile was not rechecked after 481c6de.

## Where things are

- **Branch** `replay/combat-spells`, in the worktree `U8/Ultima8_Decomp-master`. `replay/sound-saves` before it is
  merged, as is PR #10 (`exhume-port`). The old `equiv/*` branches and PRs #8 and #9 were left as they were.
- **Exhume** is the submodule `exhume/`: Karl's fork `KarlClinckspoor/Exhume`, branch
  `u8-pharlap`, which is upstream master (7d859c1) plus one commit (46c0047):
  - `runtime/replay/replay.c`: two optional bindings, `RP_IVT_PTR()` and `RP_VGA_SEG`, for
    Phar Lap 286's protected mode, where selector 0 faults and A000h needs a selector of its own.
    Each defaults to the code before it (`MK_FP(0, 0)`, `0xA000`); `gcc -E` of `replay.c` is the
    same as upstream's for DOS, DOS with `RP_FAR_STORAGE`, and the host.
  - `runtime/include/portable.h`: `RP_C_BEGIN`/`RP_C_END` around the `rp_*` prototypes and the
    sound hooks, so a C++ game links them with C linkage; empty for C.
  - Upstream PR for these two: not opened (Karl opens it when he likes).
- **Game files** are never in the repository (`python3 tools/repocheck.py` before every commit
  and push; `CLAUDE.md` has the rule). The build needs Borland C++ 3.1, the Phar Lap 286 SDK,
  the link libraries and the shipped `U8.EXE` (Karl's u8-build-kit and game data on Drive).

## Checks to run after any change in `source/`

1. The gate: `python3 build.py --borland ... --pharlap ... --libs ... --original <U8.EXE>`. Its
   `compare.txt` must match `master`'s (289 of 291 parts identical; the two that differ are the
   build date and the debug data, as on `master`). Every hook below passes it: the retail build's
   bytes are unchanged.
2. `python3 tools/portmeasure.py`: 172 sources compile for the host, 0 errors (12 DOS-only files
   listed, not compiled). `python3 tools/portlink.py`: no more names missing than before (179).
   `python3 tools/porttest.py`: 0 failed.
3. `python3 tools/repocheck.py`: all checks pass.

## Done

1. Submodule, measurement, plan (`docs/PORT-EXHUME.md`).
2. Every game source compiles for the host with the DOS build unchanged (`docs/PORT-EXHUME.md`,
   "Step 2").
3. (part) **The replay build's hooks and build step** (it runs, records and replays: "First runs"
   below):
   - `source/U8/HOOKGAME.H` explains the design. Ultima 8 gets its inputs from interrupts (the
     PIT runs the real-time processes, `KERNEL.C`'s `realTimeInterruptHandler`; the mouse
     driver calls `NEWHOOK.ASM`'s `mouseHook`), so a replay can only hit the same program points
     if those run at fixed points. In the replay build and the port (`HOOKED`):
     - **Timer**: the PIT handler only counts (`u8RpClock`, `KERNEL.C`'s `rpTickHandler`), which
       is `GAME_TIME()`'s clock. `Kernel::rpPump` runs the timer's work once for every tick
       counted since the last pump, the way the interrupt did (`processBlank` 0, so
       `doProcesses`' deferral of non-safe processes still happens). Pumps: between two
       processes in `doProcesses`, and in every loop that waits on the clock (`Kernel::execute`,
       `SYSTIMER.C`'s wait, `WORLD.C`'s five-second wait, `DISPATCH.C`'s playback wait).
     - **Keys**: `KEY()` in `Dispatcher::poll` (`DISPATCH.C`) and in `PAGAN.C`'s intro/credits
       skip (`kbhit`/`getch`). `u8RpKeyRead` is a non-blocking BIOS read (0 for none).
     - **Mouse**: no driver callback (`CMOUSE.C` skips `install_mouse_hook` under `REPLAY`).
       `Dispatcher::poll` calls `rpMouse`, which reads `MOUSE()` and `MBUTTONS()` once a poll and
       hands each change to the handlers as `mouseHook` did (event mask 1 moved, 2/4 left
       down/up, 8/10h right down/up; last handler first; `mouseLastX/Y` set).
     - **RECORDED values**: the BIOS shift flags (`CMSELECT.C`'s mouse events, `ANIM.C`'s cheat
       tracker), the day of the week (`CONTGUMP.C`), the mouse driver's answer and button count
       at init (`CMOUSE.C`).
   - `source/U8/RPGAME.H`: the bindings for Exhume's `replay.c`. Magic `U8RP`; stop key
     Shift-F9 (scan 5Ch, unused by the game); RAND is `RANDINT.ASM`'s seed; `RP_SHUTDOWN` runs
     the game's exit systems; dump = TIME, ITEM, NPC, FLAG (from `RPDUMP.C`), then RAND, NULL,
     CNTS, and in a full dump PAL and SCRN (the 320x200 mode-13h frame).
   - `source/U8/RPDUMP.C` (`// replay: only`): the game sections, as pieces of memory, and the
     selectors for the vector table and the VGA.
   - `build.py --replay [--out DIR]`: every module with `-DREPLAY` (TASM `/dREPLAY`), the
     `replay: only` modules and Exhume's `replay.c` (staged as `SRC\EXHUME\REPLAY.C`, compiled
     as C) appended to a copy of `lib/U8.LNK`; writes `U8RP.EXE`, no comparison. It compiles and
     links with no error (236 modules, 1,139,808 bytes); `replay.c` gives three harmless warnings (two always-false conditions, one unused variable).

## First runs (2026-12-11)

Headless DOSBox-X 2026.01.02: `machine=svga_s3`, `memsize=16`, `core=normal`, `cputype=386`, fixed
cycles, `sbtype=none`, keys from Ultima VI's `keyfeed.py` (mode `bios`, with Shift-F9, 5C00h, added
to its key names).

To run it: copy the game folder, put `U8RP.EXE` in it, and put the `UNKCOFF.DAT` that
`build.py --replay` writes beside it into the copy's `USECODE`.

- **No more than 149 segments.** The extender refuses an image with more segments than the shipped
  one ("Fatal error 286.2250: Load program failed -- Bad .EXE file"). The replay-only modules
  therefore go into `KERNEL_TEXT` (`-zC`), and `build.py` stops if a build has more.
- **`USECODE\UNKCOFF.DAT` belongs to one build of the program.** It holds the addresses of the 256
  functions usecode calls by number. The shipped file holds the shipped `U8.EXE`'s; with it, the
  replay build's usecode called `Kernel::resetRef` at its old address, inside `getProcess`, and a
  new game ended in a general protection fault. `build.py --replay` writes the table for its own
  link map from the names in `ultima8-portable/tools/data/intrinsics.txt`; from the retail build's
  map the same code gives the shipped file, byte for byte.
- **Result.** A session (skip the intro, new game, type a name, about 18 checkpoints) records, and
  two replays of it, at 60000 and 40000 cycles, give byte-identical `STATE.OUT`s.
- **The recording's own `STATE.OUT` differs from its replays' in two places**, neither from the
  replay. `NULL`: the interrupt vectors, as the key feeder is resident only while recording.
  `ITEM`: `mapNumArray` of 340 items, because `GlobExpander::expand` (`GLOB.C`) never sets `mapNum`
  in the records it makes, so a glob's items get whatever the heap held. It is now
  set to 0 under `HOOKED`, and the difference is gone.
- A session that faults loses the end of `RECORD.OUT` (it is written in chunks), so it cannot be
  replayed up to the fault.

## Not done yet: next steps, in order

1. **Run `U8RP.EXE` in DOSBox-X.** *Done*, with the sound card off; see "First runs" below. Still
   to watch for: a busy-wait on a real-time value that has no pump would hang (the four known ones
   are pumped). The sound is hooked since `replay/sound-saves` (above).
2. **The first kept session.** *Done*: `devon`, see above.
3. **Replay each session twice in DOS** and compare the `STATE.OUT`s (`tools/replay.py compare
   --same-build`). Mask what differs by design, find what differs by accident.
4. **Step 4, the native link** (`docs/PORT-EXHUME.md`). *Started*: the Phar Lap layer and the selector
   table are in `port/`. The rest: the port's `rpport.h` (the same
   bindings for the host), Borland's library, the other DOS-only files in `port/`, the assembly modules in C checked in Unicorn (PR #4's harness on
   `master`). The NPC section must be written in Borland's 49-byte layout field by field on the
   host (`RPDUMP.C` checks the size only under Borland).
5. **Step 5**: the port replays the DOS sessions with every dump identical; goldens for CI.

## Known loose ends

- Not hooked yet, and not needed for the first sessions: file dates (`FileSpec::getDate`,
  `BaseFile::getTime`; nothing calls them), `findfirst` in `FILESPEC.C`/`FEXIST`, disk free, and the debug/cheat key reads (`ANIM.C`'s
  `waitForKey`, `WORLD.C`'s test screen, `DEBUGUMP.C`, `UPROCESS.C`, `YAMM.C`), which normal
  play never reaches.
- `replay.c`'s trace (`UWRPTRACE`) reads its caller's CS:IP through `(unsigned *)_BP`, which in
  the large model goes through DS, not SS; if U8's stack segment differs from DS the trace's
  caller addresses will be wrong. Only matters when tracing; not checked.
- `KERNEL.C`'s `rpPump` sends an EOI as the interrupt did (`processBlank` 0); with no interrupt
  in service the PIC ignores a non-specific EOI, so this is harmless, but it is a place to look
  if IRQs misbehave.
- The old DOS equivalence work (`equiv/*`, PR #9, `ultima8-portable/`) used its own recorder and
  DOSBox-X runner; worth reading for the DOSBox-X settings that ran U8 (S3 SVGA, 16 MB, EMS/XMS,
  normal core, 386).

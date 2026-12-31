# Replay sessions

Each session is a recording of the replay DOS build (`docs/PORT-EXHUME.md`, step 3) that replays with
the same state dumps every time:

| Session | What it plays |
| --- | --- |
| `devon` | new game, three questions to Devon and goodbye, a run right and one back, a look at a tree, the backpack |
| `saves` | a quick save, a save into the diary, both loaded again, with walks between |
| `speech` | quick saves at different moments, after one of which the Guardian speaks, and a quick load |
| `jumps` | two jumps at a target, there and back, both buttons pressed together |
| `leap-of-faith` | from a made save ("The leap of faith"): the Avatar walks between the pillars at Windy Point, stops, and leaps the gap |
| `teleport` | the cheats: hackmover, the Avatar dragged over the bushes, a teleport to map 4, a run |
| `sound` | the options: music and sound off and on; a quick save, both off, seven quick loads (which put them back on) |
| `continue` | from the saved games `saves` leaves: a quick load in the middle of a fight, walks, a quick save |
| `torwin` | from a made save ("Torwin's quest"): Hear Truth from its focus, Cyrrus gives Torwin away, Torwin at Windy Point up to his jump |
| `torwin-base` | a new game and a teleport beside Cyrrus, then a quick save: what that save is made from |
| `titan-lithos` | Lithos speaks: the whole scene plays by itself |
| `titan-stratos` | Stratos speaks: every question of a first visit |
| `titan-hydros` | from a made save ("The Titans"): Hydros speaks, up to her farewell |
| `titan-pyros` | Pyros speaks, in Malchir's ritual (from the test menu), then the Guardian |
| `speech-off` | Sound FX off in the options, then Lithos: his lines come as text |
| `ghoul` | a sword from map 50, then a ghoul on map 4 fought with swings and kicks |
| `spells-earth` | Rock Flesh, Summon Undead, Open Ground, Withstand Death, Grant Peace, Call Quake, Mask of Death, Death Speak (on no necromancer), Meteor Shower |
| `spells-golem` | Create Golem; told to follow, it comes to the Avatar, and again after he walks off |
| `spells-air1` | Divination, Healing Touch, Reveal, Fade From Sight, Air Walk, Hear Truth |
| `spells-air2` | Aerial Servant, a burn from the campfire, Restoration, Intervention |
| `spells-ether` | Summon Creature twice, Confusion, Call Destruction, Death Blast, Etherial Travel |
| `spells-devastation` | Devastation, and the tombstone |
| `spells-fire1` | Extinguish, Ignite, Flash, Endure Heat, Fire Shield, Armour of Flames |
| `spells-fire2` | Flame Bolt, Create Fire, Explosion, Summon Daemon, Banish Daemon, Conflagration |
| `spells-death-speak` | Death Speak on the first necromancer: the whole speech |
| `pages` | a book turned page by page, a scroll and a plaque, each closed with single clicks |
| `things` | part of a stack taken with the slider, the status window, a bag filled, moved and emptied, a potion |
| `door` | out of Tenebrae's gate to the next map, and back |
| `death` | the Avatar killed by a ghoul, the tombstone, the quick save loaded; then drowned |
| `explosions` | two kinds of flask; the second kills the Avatar |
| `missiles` | three darts thrown |
| `casts` | the normal way, with keys and foci: Open Ground from the bag, two air foci, two fire foci, three scrolls |
| `ledge` | a climb; then a fall in which the Avatar catches a ledge and pulls himself up |
| `busy-saves` | quick saves in a fight, a cast and a climb, each loaded again |
| `ending` | the five stones on their plates, the black gate walked into, the ending, the first of the credits; then the quotes from the menu |
| `pentacle` | from a made save ("The pentacle"): a double click on Vardion's pentacle, laid out for Flame Bolt, enchants the focus in it |
| `pentacle-base` | a new game and a teleport beside that pentacle, then a quick save: what that save is made from |
| `execution` | the execution on the docks, whole, and the captain's questions after it |
| `keyboard` | a book, the slider, the target pointer and all windows closed with keys; the K, C, Z, I and Alt-H keys; the quit question refused twice; the credits and the intro from the menu |
| `food` | thirteen kinds of food and drink, bad mushrooms among them; four hours' sleep on the bedroll |
| `coins` | a beggar in Tenebrae given coins with the slider |
| `training` | sleep until the arms master's hour, then his lesson, blows given and taken |
| `graves` | three gravestones, one closed with a key |
| `mirror` | a switch in the catacombs that turns the picture upside down, a walk and the status window so, and back |
| `platform` | the lift on map 54 up and down, three pressure plates walked over |
| `stones` | the floating rocks of Argentrock, the gems on the floor of the Mountain King's hall, a stone that sinks and drowns the Avatar |
| `recall` | the recall ring to four places, and a hidden plate that sends the Avatar elsewhere |
| `passages` | eggs that lead from the plateau to Mythran's house and back, out of the catacombs, and to Carthax |
| `gems` | two marbles rolled, a chaos gem that sets off the fire gems beside it |
| `monsters` | a skeleton felled that rises again; a Troodle killed with a sword of fire |
| `odds` | a chest opened, the version window, the text speed turned up with a right click, the quit question's No clicked |
| `mushroom` | a bad mushroom eaten: the colours turn, again and again, until it wears off |
| `blackrock` | the five pieces laid down and the tip used, the four Titans bound, the pieces joined, the stones on their plates, through the black gate to the ending |
| `lesson` | the arms master's lesson left with the weapon drawn ("I will not chase cowards!"), then another whose time runs out in the middle of the fight |
| `duel` | the Avatar killed by a sorcerer, who looks for another enemy then |
| `shortcut` | the replay builds' teleport key: on the same map, to other maps, and just short of two passages that he walks through |
| `buttons` | a window's button pressed, left and come back to with the mouse held, with either mouse button; both buttons together on the pack |
| `walk-docks` | the execution, then on foot from the docks through Tenebrae's streets and gate to the road to the Plateau: three maps, no teleport after the docks |
| `walk-wilds` | on foot from Tenebrae's east gate through the wilds: three maps, no teleport after the first |
| `quest` | the whole game in one: New Game to the ending ("The quest") |

The last thirty-five, from `pages` on, were played in the port by `tools/replay/live.py` ("Played in the port", below) and have no script.

Together they run most of what a player can reach, not every function. Left out on purpose: the developers' keys and test menu,
what only runs when the game is out of memory or a file is missing, and what the shipped usecode and maps never use (the levers of
kinds 2 to 4 with `TonysBalls`; the plant bud and pipe, whose picture is one empty point).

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

## Goldens

As in Ultima VI's port (`u6-decompiled`, `docs/PROVING_A_PORT.md`), DOS judges each session once, and
what it did is kept: `golden/NAME/golden.json` holds digests of every checkpoint (BLAKE2b-64, from
Exhume's `tools/golden.py`), of the saved games the session leaves, and of the files it starts from. It
holds no game data, so it is committed, and the port is checked against it without DOS.

```sh
python3 tools/rp.py golden all -j 3      # each session in DOS twice, at 60000 and 45000 cycles
python3 tools/rp.py golden NAME --check  # again, compared with the committed golden; writes nothing
python3 tools/rp.py verify NAME RUN      # a run's STATE.OUT, SAVEGAME and GAMEDAT against the golden
python3 tools/rp.py status               # which goldens are missing or stale
```

A golden is written only when the two DOS runs are identical, every dump and every saved game. All
60 are, each in half a minute to 15 minutes a run, and `quest` in an hour and a half.

`ending` was recorded again on 2026-12-30: in the first recording the Avatar's double killed him at the gate, so the ending
itself had never been compared with DOS.

### Pictures that differ

A checkpoint compares the video memory too, and some of these differ from DOS's with everything else the same. All of
them were traced on 2026-12-30, and none is a fault in the drawing:

- After the cheat menu (F9), a text screen, what it wrote stays in the video memory until the game draws again, and shows as stripes at
  the top of the next dump. The port's letters are of another font than the PC's, and the menu prints the build's date and
  the free memory, which are not the same.
- The version window (`odds`, `buttons`) prints the build's date.

With DOS's font (`U8PORT_ROM_FONT`) and the DOS build's date and free memory in their places, every picture is DOS's to the byte.

A golden is stale when its recording changes, or when the replay build's code does: `code_sha256` is the
part of `U8RP.EXE` that DOS loads, without the build time and the debugger's information after it, so
changing a header that alters only type numbers keeps it. `exe_sha256`, the whole file, is what Exhume's
`replay.py` notes a change of. `rp.py golden` gives the build a fixed build time (`BUILD_TIME`): the
cheats' title line prints it, and one digit of it shows in the screen of the next dump.

Run one `rp.py golden` at a time: two would write the same folders in `build/replay/golden-work`.

The sessions that start from a made save are in `sessions.toml`: the session whose first run leaves the
save, and the script that edits it.

## Played in the port

`tools/replay/live.py NAME` plays a session in the port: a Python script that sees the game's state sends real keys and mouse
moves, and the port records them. It suits what cannot be typed blind, such as finding a thing in the backpack. Everything
else the link can do (`tools/quest/play.py`) is refused, as a replay would not have it. A teleport is a key of the replay builds,
with its place in the recording, so DOS does it too (`docs/LIVE-VIEW.md`, "goto"); in the sessions made before 2026-12-31 it was typed
into the cheat menu. DOS then judges the recording (`rp.py golden NAME`).

```sh
python3 tools/replay/live.py --list
python3 tools/replay/live.py casts --port build/u8port --keep     # try it: the recording stays in build/live
python3 tools/replay/live.py casts --port build/u8port            # to tests/replay/casts.rec
```

`tools/replay/kit_save.py` makes the saves most of them start from: `torwin-base`'s, with a kit of things in the
backpack. The scripts wait on the real clock, so a second take is a different recording: make its golden again.

### The pentacle

`tools/replay/pentacle_save.py` changes what stands at Vardion's pentacle (map 12) in a new game: candles, reagents and all, laid
out there for Summon Daemon but unlit. In the made save the candles are lit and laid out for Flame Bolt, an empty rod lies in the
middle, and the Avatar is Vardion's Acolyte. One double click then plays the whole ritual (`PENT.unk`): the words "In Ort
Flam!", the three reagents burnt, and the rod turned into a fire focus with Flame Bolt's charges.
A quick save made while somebody holds the Avatar in talk would hold him for ever, as the made save has no
`KERNEL.DAT`; the script refuses one.

### The quest

`quest.rec` is one unbroken game of 2 hours 13 minutes, from New Game to the closing scene, with the 116 steps of
`tools/quest/path.txt`. `tools/quest/record.py` played it, with what a recording holds: the keyboard, the mouse and the teleport key.

- **From map to map** he goes through the game's own passages (`tools/quest/passages.txt`): the key puts him just short of one and he walks
  through. That is 92 changes of map.
- **Two changes are straight**, by the key alone: from Tenebrae (map 3) to Vardion's (12, step 66), whose one listed passage is the way out of the
  Trials and starts a scene of theirs; and to the Slayer (15, step 101), a sword that the quest does not need, behind levers and a locked door.
- **Within a map** he is put near the place where the step is done. So the long walks are not in it: `walk-docks` and `walk-wilds` are for those.
- **No other cheat.** He is not made immortal or strong. He died 13 times and went on from that game's own quick saves, which is in the recording too.
- `quest.journey.jsonl` is the Avatar's way through it, for [Ultima Cartographer](../../docs/JOURNEY.md).

DOS takes an hour and a half for each of its two runs, and the state it writes is 2.5 GB a run. The port replays it in two minutes:
`python3 tools/test.py --port build/u8port quest`. For a film of it: [RECORDING.md](../../docs/RECORDING.md#as-a-film).

### The walks

`walks.txt` in `tools/replay/` holds the ways, which `tools/questpath.cpp -w` found; `live.py` follows them from turn to turn. They end where they do for
a reason: farther on in the wilds a pack of ghouls kills an Avatar who has just come ashore.

## Making one

Write a script, record it with full dumps, look at the screens, and correct the script:

```sh
CK=80 FULL=400,ffff tools/replay/u8rp.sh record tests/replay/NAME.script OUT
python3 tools/replay/screens.py OUT/G/STATE.OUT sheet.png 0::4    # every fourth screen, with its clock
```

### Sound

Every run has a sound card and an MPU-401 (`dosbox-x.conf`); headless, nobody hears them. `u8rp.sh play`
and `u8rp.sh watch REC OUT` (a replay in a window, at the game's speed) turn them up.

### Saving

Do not save while somebody is talking or a script is running. The shipped game saves the running scripts
but not the heap their strings are in, so a load can end in a protection fault (`docs/HANDOFF-EXHUME.md`).

`SAVES=OUT u8rp.sh ...` starts with the saved games and `GAMEDAT` of the earlier run in `OUT`, and goes on
where that run last saved (after the introduction). A replay of such a recording needs the same `SAVES`.

A saved game belongs to the build that wrote it: `KERNEL.DAT` holds the processes as they are in memory.
The shipped `U8.EXE` crashes on one made by `U8RP.EXE`, and another build of `U8RP.EXE` may too, so keep
the `U8RP.EXE` and `UNKCOFF.DAT` of a long game with its saves. The port loads both programs' saves, and
writes `U8.EXE`'s unless `U8PORT_SAVE_FOR=replay` is set (`docs/PORT-EXHUME.md`, "Saved games").

`verify` always reports the port's `KERNEL.DAT`, and the `U8SAVE` files that hold it, as different: DOS's has stale
addresses and unused bytes in it that the port has no reason to copy.

`continue` starts from the saved games that `saves` leaves, `KERNEL.DAT` and all (`tools/replay/keep_save.py`).

### Torwin's quest: a save made from a recording

`torwin` starts from a saved game that no short session reaches: the healers' tests passed, and the two flags
set that make Cyrrus's question about Torwin appear. Saved games hold the game's data, so this one is not
kept; `tools/replay/torwin_save.py` makes it from a replay of `torwin-base`, the same bytes every time:

```sh
tools/replay/u8rp.sh replay tests/replay/torwin-base.rec BASE
python3 tools/replay/torwin_save.py BASE SAVE
SAVES=SAVE LIMIT=2000 tools/replay/u8rp.sh replay tests/replay/torwin.rec OUT
```

It sets the flags, puts the nine air foci in the backpack and clears the cheater marks. It also leaves out
`KERNEL.DAT` and `GUMPS.DAT`: without them the game starts with no scripts running, and any build loads the
save, the shipped `U8.EXE` included. The story before Argentrock is still a new game's (Mordea is alive).

### The leap of faith

The Theurgists' last test, at Windy Point (map 37), works only once Stellos has allowed it, so `leap-of-faith`
starts from a save with his flag set:

```sh
tools/replay/u8rp.sh replay tests/replay/torwin-base.rec BASE
python3 tools/replay/leap_save.py BASE SAVE
SAVES=SAVE tools/replay/u8rp.sh replay tests/replay/leap-of-faith.rec OUT
```

An egg between the two pillars (`LEAPFAIT`) then lets the Avatar walk on air. From standing, facing the gap, both
buttons with the pointer away from him give the long leap: 976 units, where the gap is about 740. A run does not
help. Both buttons while he runs give the ordinary running leap, which fell short even from the edge, and a run
into the edge stops about 100 units before it.

### The Titans

With sound on, a speaker who has a file `SOUND/E<type>.FLX` (Lithos 433, Stratos 385, Hydros 80, Pyros 109)
says the line and no text is shown, so the screens show only the Avatar's side. To hear a session, film it.
`titan-hydros` needs a save in which the Ancient Ones have spoken, or Hydros sends the Avatar away:

```sh
tools/replay/u8rp.sh replay tests/replay/torwin-base.rec BASE
python3 tools/replay/hydros_save.py BASE SAVE
SAVES=SAVE LIMIT=3400 tools/replay/u8rp.sh replay tests/replay/titan-hydros.rec OUT
```

The other sessions start a new game. All five are long: give them `LIMIT=3400`.

### Videos

`u8rp.sh film REC OUT` replays a recording without a window and writes `OUT/film.mp4`, with the sound
effects, the speech and the music, at the game's own pace however fast the replay runs. It needs ffmpeg, and for
the music FluidSynth's library and a General MIDI soundfont (`SOUNDFONT`); nothing comes out of the speakers.

The replay build writes the screen (35 times a second) and the mixer's blocks with their moments on the
recorded clock (`source/U8/RPFILM.C`), and `tools/replay/film.py` makes the video. The dumps are the same
with and without it. The sound is what the mixer made, not the card's output, so the clicks a card gives
after a load are not in it. `FILM.*` is deleted as the video is made, and the videos, which
show the game's art, are never committed.

### Walking

In a script, `walk:WAY,POLLS` (and `run:`, `step:`) holds the right button with the pointer that way:
`n`, `ne`, `e` ... on the screen. Playing by hand (`u8rp.sh play`), the arrow keys do the same, two for
a diagonal, with Shift to run and Ctrl to step; the left button with an arrow held jumps. Neither is in the game: a small
resident program (`keyfeed.py --mode arrows`) answers the game's mouse read as if the button were held,
so a recording holds ordinary mouse input and replays without it. While it is loaded the game does not
see the arrow keys (they move the cursor in text boxes).

Do not test with DOSBox-X's `AUTOTYPE`: it presses keys from another thread, and runs with it froze at random.

### Getting about: the cheats

Walking needs a path found by eye, step by step. The game's own cheats need none, and
`keyfeed.py` has words for them:

- `cheats`: switches cheating on (Ctrl, Alt and Shift with both buttons, 16 times in the corner), with the
  game's menu open. Without the menu the Avatar jumps at the clicks, with no target, and the original then
  reads a target it never set: where he lands depends on what the heap held, so not even DOS repeats it, and
  the port jumps straight ahead. Not while somebody talks, when Esc skips a line instead of opening the menu.
- `teleport:X,Y,Z,MAP`: the cheat menu's "To Location", to any place on any map. The places of items and
  NPCs are in a dump's `ITEM` section.
- `H`: hackmover. Anything can then be dragged with `m:`, out of reach, through walls, the Avatar
  too (always at about 160,90 on the screen), half a screen at a time.
- Once cheats are on, `P` toggles the immortal Avatar.

The cheats skip code: walking, falling, reach checks and egg triggers on the way, and they set
`avatar.cheater`. Use them to get to the place, then play what the session is for by the game's
rules (`H` again turns hackmover off), and keep some sessions with none. The cheat menu's window polls far faster
than the game, so waits inside it are in the thousands.

### The test menu

With cheats on, a left click on the Avatar opens the game's own test menu. "Spell Book" casts any spell with no
keys, foci, reagents or scrolls (mana is still spent); "Demo" has scenes such as "Run Pyros". The spell
sessions use it, so they do not cover casting the normal way.

Then copy `OUT/G/RECORD.OUT` to `tests/replay/NAME.rec`. A long stretch of real play can be recorded
by hand instead with `u8rp.sh play OUT` (Shift-F9 ends it); it then has no script.

# The quest, from the ending back

What Ultima VIII needs done to finish it, and proof that it can be done.

1. **Traced** from the ending back to a new game, in the scripts (`source/EUSECODE`), the engine's source and the starting
   maps.
2. **Played** in the native port, by a script, from a new game to the ending film. Every talk, spell, fight and item was
   real mouse and keyboard input. The one cheat was to teleport between the places (`goto` on the port's test link).
3. **Walked**: for each such teleport, `tools/questpath.cpp` looks for a way by the game's own rules of movement. Section 9
   has the result.

The programs are in `tools/quest`: `run.py` starts a hidden game and sends it commands, `play.py` is what the commands can do,
`items.py` lists where things lie, and `session.txt` is the record of every command that played the quest. `path.txt` is the same
quest without the tries that failed, and `replay.py` plays it again in one game, from a new game to the ending. After each step it
compares the story's flags and the key items with a save from the first time, and does a step again if they differ. With
`--editor`, u8edit's live view watches (`watch.py`).

Places are (x, y, z, map). **[H]** (hard): the game enforces it. **[S]** (story): only a clue. Numbers such as 442:1 are a
shape and its frame. Answers in quotation marks are the game's own.

## 1. The ending [H]

The black gate at (16177, 16656, 24, 43) opens when all five plates around it hold their stone:

| Plate | Stone | Place on map 43 |
|---|---|---|
| 1 | Ether | (16260, 16748) |
| 2 | Earth | (16320, 16560) |
| 3 | Water | (16142, 16474) |
| 4 | Air | (16060, 16788) |
| 5 | Fire | (15992, 16616) |

The Avatar's dark double attacks at the gate: drink a protection potion (766:5) before the last stone. Walk into the gate once
it is fully open.

**The stones.** Each of the four Titans is bound with the blackrock piece of their element, used on them in their own part of
the Ether. Then the obelisk tip is used beside the four bound pieces ("I feel very powerful...").

| Titan | Pad on map 43 | Stand at | Piece |
|---|---|---|---|
| Pyros | (13567, 15295) to map 44 | (23950, 15300) | Tongue of Flame, 442:4 |
| Stratos | (14764, 14036) to map 45 | (14850, 3470, 176) | Breath of Wind, 442:3 |
| Hydros | (14770, 19166) to map 46 | (7154, 12760, 32) | Tear of the Seas, 442:2 |
| Lithos | (18678, 15266) to map 47 | (2790, 14600, 56) | Heart of Earth, 442:1 |

Use the Tongue at once: Pyros waits 28 seconds, then the hall takes 6 to 8 hit points a second. Nobody can sleep in the Ether.

## 2. Into the Ether [H]

Lay the obelisk tip (442:0) and the four pieces on the ground within 5 cells of each other, anywhere, and use the tip.
**Exactly** four: a fifth piece stops it, and more than one Tear exists. Mythran's Ethereal Travel does the same and is not
needed.

## 3. The obelisk tip [H]

In a chest at (9804, 2772, 8, 54), in Khumash-Gor's tomb.

1. **The outer doors, lock 102.** On foot the entrance leads only to doors with this lock, and its key lies behind them, in
   the hall of the Ancient Ones. **A golem opens them**: raise it on the ground in front of (14207, 11583, 8), use it, say
   "Open", and point at the door. It takes some ten seconds.
2. **Key 17** is on a table at (12420, 7564, 32). It is behind a fence with an open side; the levers and the moving
   platforms are not needed. A chest at (12760, 7624, 16) has 216 coins.
3. **The hall's door**, (13727, 2815, 8), lock 17.
4. **The tomb's door**, (11295, 2815, 8), has lock 250, and no key. Mythran's Scroll of Dispelling Magical Portals opens it,
   with a Zealan ceremonial shield (828) on the ground nearby. One hangs in Mythran's house at (1090, 1678, 64, 8), another
   is at (12319, 10367, 8, 54).
5. Khumash-Gor's ghost attacks. The chest can be opened without killing it.

**The scroll** costs 50 coins and is not used up: "I wish to buy scrolls". It opens section 5's wall too.

**The golem** needs one each of blood, bone, wood, dirt and blackmoor in the bag, then the Key of the Caretaker used on it.
The Necromancers' library has the first four. It has blackmoor for two spells only, and both are needed elsewhere, so take the
one at (10527, 671, 48, 50).

## 4. The Heart of Earth (Necromancy) [H]

The Heart is in a pit at (25280, 29096, 0, 57) under a slab. From the end back:

- **Open Ground** removes the slab. Cast it from the doorway, (25440, 30330).
- **Key 59** opens the doors before it. It is on Mariota's body at (14303, 16223, 16, 57), behind bars that the switch
  (14367, 16031, 32) opens. The ghost there throws fire.
- **Lock 72**, the door (11295, 9023, 48, 50), shuts the way down to the Lower Catacombs. The Key of the Scion opens it.
- **The Key of the Scion** comes from Vividos once Lithos has been met. The same key opens Argentrock, Daemon's Crag and
  Carthax Lake, so Lithos comes before the other three schools.
- **Lithos** is at (1768, 1776, 0, 31), past the door (17919, 15807, 120), lock 9. Its key is in the chest at
  (19184, 7584, 168). The jumps over the platforms reach that chest without the lever at (27746, 15486, 128).
- **Stone Cove's door**, (4351, 2047, 0, 21), opens with key 48, the one from Aramina. A golem also works.
- **The rock wall** (7775, 19455, 8, 6) opens to Open Ground. It closes again behind the Avatar, and is there again on each
  visit. From within, it opens by itself.
- **Open Ground** needs blood and blackmoor in the bag and the **Key of the Caretaker**. Vividos gives that key to an
  apprentice for an executioner's hood, 10, at (11487, 13119, 48, 5), and a deadman's elbow, 20, at (15103, 2655, 48, 39).
- **The apprentice**: bring Vividos the ceremonial dagger. It is in the chest (12692, 7796, 64, 40), lock 48, past the
  bedroom doors, lock 33, whose key is at (12622, 9010, 72, 40).
- **Key 48**: Aramina at home, (16735, 16127, 48, 41), in the first hours after midnight, after the first talk with Vividos.
- **The docks' gate** opens with Toran's execution, (11732, 5844, 48, 3). Devon's first talk starts by itself.

## 5. The Tear of the Seas (Tempestry) [H]

In the locked chest (11871, 11007, 48, 40), in Devon's study. Two other Tears are inside walls.

- **Key 90** comes only from Devon, asked for the Tear while he rules. `May you farewell. ` at the wrong moment loses it for
  good.
- He can be asked once the Avatar has read the **book of the Temple**, in Malchir's sanctum, (6719, 2559, 8, 14). So the Tear
  comes after most of Sorcery.
- **Devon rules** after Mordea's fall. That starts with Bentic's journal, (3839, 4703, 16, 40), in the palace dungeon. On the
  docks, say "Devon is the rightful heir!", then "I have proof!". The line about the tyrant Mordea's birthright kills the
  Avatar.
- The journal's room is shut by a magic wall. Mythran's scroll (section 3), read at (3480, 4960, 0, 40), removes it.
- The journal appears after "What reagents do you need?" to Vividos.

Hydros need not be freed.

## 6. The Breath of Wind (Theurgy) [H]

On a rock at (10474, 16686, 112, 37), invisible and behind an invisible wall.

- **Reveal**, then **Aerial Servant** to fetch it: there is no room to stand beside it.
- **The pads** to Stratos's rock follow the leap of faith, from (13028, 18880, 112) straight west at Windy Point. Stratos
  gives the Air Walk focus, for the way back.
- **The leap** needs Stellos's leave. Back from there: Torwin confronted at Windy Point; Cyrrus asked about Torwin under Hear
  Truth; Stellos and Xavier asked about Torwin; the wounded torax at (3282, 3190, 8, 37) healed; and the Avatar's own foci.
- **Four foci**, so four silver ores: pointing hand (Healing Touch), chain (Hear Truth), open eye (Reveal) and bracer (Aerial
  Servant). The ore and the open eye that lie about elsewhere are hidden in masonry. Ask Stellos for the mine key before any
  focus is charged. Something in the mine hits for 20. Korick forges them in the hours 0 to 11; the Altar of Focus,
  (18438, 18474, 72), charges them.
- **The first two tests**: Xavier's five questions, then ten gusts of wind on the rock (14750, 18898, 168).
- **Argentrock** is behind the door (18847, 16127, 48, 49), lock 72.

| Xavier asks about | Answer |
|---|---|
| seeking respite | a breezy evening on the porch |
| a battle | tend the injured |
| a dying child | my sight |
| your liege | the battle is lost |
| the tavern | remain quiet |
| your only child | welcome him home |
| comrades | honesty |
| wisdom and brawn | a weapon destroys, wit builds |
| your brother | give truthful testimony |
| a sad or a wicked child | comfort a sad child |

## 7. The Tongue of Flame (Sorcery) [H]

In dead Malchir's pack, (7519, 2271, 8, 14), and only after the ritual.

- **Malchir** kills an unready Avatar in about 5 seconds. The Slayer (816, at (7972, 6812, 80, 15), a help and not a need; the way to it, past levers and lock 83, was not checked) and a protection potion
  settled it in 27 seconds without a wound.
- **The Ritual of Flame**: "Yes, Master." three times, then "In Sanct An Por". Carry a red candle and an Ignite focus.
- **Malchir's test**: Flame Bolt, Explosion, Summon Daemon, Banish Daemon.
- **The four symbols** (397:20) on map 14: (19240, 5928, 104), (31148, 23020, 88), (15466, 24718, 72) and the chest at
  (6608, 22784, 72), where a daemon hatches. Armour lies on the same map: (15487, 24735), (18175, 7487), (18111, 7519),
  (18047, 7647), (30367, 21023). Greet Arcadion first. The pad (13567, 2303, 24) leads to the trials until all four are
  carried; then Arcadion opens the sanctum, and the same pad leads there.
- **The fortress's gate** opens for one who has passed the first test: Flash, Flame Bolt and Endure Heat at Vardion's
  pentacle, (16799, 16159, 40, 12). The candles stand there already. Each reagent must lie 32 to 48 units from its candle.
- **Vardion's trust**: join both Vardion and Bane, then tell him that her true name is Sabriane.
- **Daemon's Crag**: from the door (27391, 19295, 48, 49), lock 72, and the lever (27103, 18527, 48) that opens the sliders,
  over the Mouth of the Daemon, map 24. No flight and no spell is needed there.

## 8. Good to know

- **The recall item** (833), from Mythran at the first "Goodbye.", saves long walks. It works for each pad once the Avatar
  has stood by it. It does nothing on the maps of the Ether and on map 14.
- The pack holds four times the Strength. When it is full, the game refuses things without a word.
- **Ways to get stuck:** Aramina, Vividos, Korick or Stellos dead too early; the dagger's key not fetched before the ceremony;
  the first test at the pentacle broken off half-way; Malchir killed before the ritual; the key 90 not taken when Devon
  offers it.

## 9. The ways between the places

`tools/questpath.cpp` knows the maps, doors and keys, and the game's rules of movement: steps, climbs, falls that do no harm,
and jumps no longer than the Avatar's Strength allows. It crosses maps by the teleporters, and jumps only where no other way
is left. Levers, spells and scripted passages it does not know; the list of ways, `tools/questpath-legs.txt`, names them.

    c++ -O2 -std=c++17 -o build/questpath tools/questpath.cpp
    build/questpath GAMEDIR tools/questpath-legs.txt

The memory is limited to 1024 MB (`-m` changes it).

**Every leg has a way.** From the list, each starts in the starting world and none uses the recall item. All but two were
also run on the saves of the played quest, with the recall item where it had been charged.

- **Back from Stratos** needs the recall item, or the Air Walk focus Stratos gives: the gap at Windy Point is too wide to
  jump. In play the focus crossed that gap, towards the pads.
- **Jumps that cannot be avoided** are at most 10 cells, and one of 14 straight ahead, down to the wounded torax. The latter
  needs no Strength; the former need Strength 10.

| Where | Jumps | Longest |
|---|---|---|
| Map 49, to Stone Cove | 1 | 10 |
| Hall of the Mountain King, to the chest with key 9 | 16 | 10 |
| Argentrock's caves, to the torax | 1 | 14, straight |
| The pads to Stratos | 16 | 10 |
| The Ether, to Stratos | 11 | 10 |

- **Without the recall item**, each walk from the city down to the catacombs needs Open Ground once more, and so blackmoor.
  The chest at (13632, 7360, 32, 54) has 16.

**Not proven by it:** enemies, traps, and whether an item can be reached from where the way ends (a leg may end up
to 4 cells away). The play covers the last. Three things were only played: the leap of faith, the Aerial Servant's fetch, and the
golem's opening of lock 102. The last, and key 17, were played afterwards on a save: the run to the ending had teleported into
the tomb past those doors.

## 10. The quest in one game

The play of point 2 above loaded its saves often. On 2026-12-27 `replay.py --editor` played `path.txt` as one game, from New Game to
the closing scene, with u8edit's live view following it.

| | |
|---|---|
| Time | 2 hours 21 minutes |
| Steps | 116: 106 at the first try, 10 done again from that game's own last save |
| Steps taken from the first play's saves | none |
| Deaths | 3 |
| The live view | right at 763 of 771 checks: 5 of the others came while the Avatar was dead, 2 as the map changed |
| Memory | the port about 82 MB throughout; the editor 277 MB at first, 367 MB at most |

- **What it proves:** the port plays the whole story without a fault that stops it. None was found in the port. Most tries that failed were the
  script's doing: a full pack takes nothing more, and a thing in it can lie under another.
- **What it does not:** the script was mended while the game ran, and the steps mended were played again by themselves, not the whole. The
  places were reached by teleport (section 9 has the ways). The editor only watched.

On 2026-12-31 the quest was played again as one game and recorded, now through the game's own passages from map to map. DOS plays that recording
the same as the port, at all of its 11,002 checkpoints: `quest` in [tests/replay](../tests/replay/README.md#the-quest).

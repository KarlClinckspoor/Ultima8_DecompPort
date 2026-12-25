# ScummVM (Pentagram) vs the original: Ultima VIII gameplay deviations

Where ScummVM's Ultima VIII engine plays differently from the original DOS game, found by reading
the decompiled `U8.EXE` in `source/` (Kitrinx's decompilation, which this repository rebuilds
byte-exact with Borland C++ 3.1 and Phar Lap) side by side with ScummVM's source. ScummVM's U8
engine is the old Pentagram code, merged into ScummVM in 2020.

* **ScummVM** master at `3afde3e` (2026-12-21): C++ in `engines/ultima/ultima8/`, and the data
  tables ScummVM loads from ini files in `devtools/create_ultima8/` (`u8weapons.ini`,
  `u8armour.ini`, `u8monsters.ini`, `u8game.ini`). `common/random.cpp` was read from master on
  GitHub.
* **Original:** `source/` of KarlClinckspoor/Ultima8_DecompPort at `948bde5` (master, 2026-12-22).
  Map data figures (egg counts, animation flags, usecode bytecode) come from the English GOG 2.13
  data files, read in place.

This is a source-level comparison; nothing here was confirmed by playing either game. Behaviour
only: presentation (widescreen, high resolution, fonts, sound quality, UI layout) and Crusader code
are left out, except where a presentation option changes play (the fast area, below).

Conventions:
* The original is the authority, because `source/` rebuilds `U8.EXE`. Decomp paths are relative to
  `source/` and cited as `DIR/FILE.C` `Class::function` with line numbers. ScummVM paths are relative
  to `engines/ultima/ultima8/` at `3afde3e`. Skip `GAME_IS_CRUSADER` branches.
* `urandom(n)` is 0 to n−1 (`U8/URANDOM.C`); ScummVM's `getRandomNumber(n)` is 0 to n
  **inclusive**. Many off-by-one items below come from that.
* **Confidence:** *verified* means both sides were read in full for that item; *likely* means
  both were read but one step is inferred; *inferred* means the effect in play is a conclusion
  from the code. ✔ marks items whose code was re-read a second time for this document.
* **Origin:** the ScummVM checkout is a one-commit clone, so the commit that introduced each
  difference is not given. Most of this code is Pentagram's (2002 to 2009, many dated comments);
  where a comment says so, the item says so.
* The original's own crash and overflow bugs are in the separate U8 port code review (Claude Doc
  "U8 port code review", 2026-12-14, items G1 to G71) and are not repeated here. Where ScummVM
  *fixes* an original bug, it is noted.

Contents
1. [The most noticeable ones](#the-most-noticeable-ones)
2. [Random numbers](#random-numbers)
3. [The usecode machine](#the-usecode-machine)
4. [Usecode intrinsics](#usecode-intrinsics)
5. [Combat](#combat)
6. [Statistics, healing and death](#statistics-healing-and-death)
7. [Monster AI](#monster-ai)
8. [Movement, falling and physics](#movement-falling-and-physics)
9. [Items, eggs and the world](#items-eggs-and-the-world)
10. [Kernel, timing, saving and loading](#kernel-timing-saving-and-loading)
11. [Where ScummVM fixes an original bug](#where-scummvm-fixes-an-original-bug)
12. [Checked and matching](#checked-and-matching)
13. [ScummVM gameplay enhancements](#scummvm-gameplay-enhancements)
14. [Not covered](#not-covered)
15. [Reproducing, and reporting upstream](#reproducing-and-reporting-upstream)

## The most noticeable ones

| | Original | ScummVM |
|---|---|---|
| ✔ Random numbers | LCG `seed*0x10003+1` (carry quirk), seed saved in `avatar.dat`; a second Borland `rand()` stream for loot | xorshift `Common::RandomSource`, seeded from the clock, never saved |
| ✔ To-hit | `urandom(atkDex)+3 > urandom(defDex)`: 72% at dex 10 vs 10 | `rnd(0..atkDex+2) > rnd(0..defDex−1)`: 58% |
| Tough-hide monsters | troll, golem, demon, torax, kith turn 1 miss in 4 into a hit | missing (troll vs Avatar 57% → 33%) |
| ✔ Regeneration | 1 HP and 1 mana per 35 real seconds | per 60 seconds (42% slower) |
| ✔ Monster eggs | hatch chance 5 to 100%, 0 to 7 monsters per egg | always exactly one monster |
| Usecode eggs | re-fire each time you step back into the box | fire once per fast-area visit |
| ✔ `getRange` intrinsic | largest axis gap | assignments crossed: wrong axis, often negative (golem commands) |
| ✔ `setInt` intrinsic | sets Intelligence | sets Strength (summoned creatures) |
| ✔ Global flags | a too-wide value spills into the next flag (Mythran unlocks magic lessons) | masked |
| Inline spawn (0x58) | child gets the parent's locals | child gets nothing (Pyros and ENDPYRO scenes) |
| Kicks | +4 base damage, stun for `dmg*8+22` ticks | 4 less damage, never stun |
| Dex gain on a hit | rewards hitting nimbler foes | inverted: rewards hitting weaker foes |
| Calls for help | allies within 1024 join the fight | not implemented |
| Combat after leaving the fast area | resumes | forgotten: monsters come back calm |
| Fast area | 7×15 diamond of 512-unit regions, about 900×960 px | screen plus a border, about 576×328 px at 320×200 |
| Bags | count as the volume of their contents | count as volume 1: unlimited bulk |
| Path finding | greedy walker with a step budget from usecode | A* (200 nodes or 350 ms), budget ignored |
| Fall damage | `((h/8)−9)*2` from the start height | `(h−72)/4` from the peak, can be applied twice |
| Ledge grab | right button, catches ledges up to 64 units ahead | any move key, only where you are |
| Modal dialogs, books, dragging | the clock and timers keep running | the world pauses |

## Random numbers

1. ✔ **A different generator.** The original is `U8/RANDINT.ASM` `_RandInt` (l.17-31): a 32-bit LCG
   `seed = seed*0x10003 + 1` computed in 16-bit halves, returning the high word. `inc cx` does not
   set the carry, so the `adc ax, 0` adds the carry of the earlier `add ax, bx`, not of the `+1`
   (the "carry quirk", already fixed in the port, PR #5). `PseudoRandom(n)` is the word mod n, the
   whole word for n = 0. ScummVM has one `Common::RandomSource _randomSource("Ultima8")`
   (`ultima8.cpp` l.120): xorshift, then `(seed * 0xDEADBF03) % (max+1)`. No roll sequence can
   match. Confidence: verified.
2. ✔ **The seed is saved in the original and not in ScummVM.** `ITEM/NPC.C` `Avatar::save` (l.1413)
   stores `GetRandomSeed()` in `avatar.dat`; `Avatar::load` (l.1403) restores it at start-up and on
   every restore. Every new game starts from the seed in the shipped `U8SAVE.000` `AVATAR.DAT`
   (`0x678EEAD0`, offset 46, so `0x678EEAD1` with the low bit forced). `urandomize` (seed
   0x12345678) is never called. ScummVM seeds from the wall clock (or the global `random_seed`
   key) once per engine start and saves no seed (`ultima8.cpp` `saveGameStream` l.1213-1291). In
   the original, reloading and repeating the same input repeats the same rolls (subject to real
   time, see [timing](#kernel-timing-saving-and-loading)); in ScummVM every reload rerolls.
   Confidence: verified.
3. **The original has a second generator, Borland `rand()`.** `random(n)` is
   `(rand()*n)/32768`, `srand` is never called, so it starts at seed 1 at every launch and is never
   saved. It drives monster death drops (`U8/ANIMCALL.C` `deathAnimCall` l.304-396, e.g.
   `random(100) < 80`), the armour round-up in `ITEM/ITEM.C` `Item::receiveHit` l.1725, and the
   Grant Peace sound (`U8/GRANTPEA.C` l.130). ScummVM uses its single generator for all of these.
   In DOS the first kills after launching the game drop the same loot each time, whatever save is
   loaded. Note: `U8/RPGAME.H` l.50 and `docs/ENGINE.md` section 14 say Borland `rand` is used in
   two places only; the drop code is a third and larger user, so those notes need correcting.
   Confidence: verified.
4. **Usecode `urandom`/`rndRange` edges.** The original's intrinsics 182/183 are the C functions:
   `urandom(0)` is the full word, `urandom(1)` is 0 but still steps the seed, `rndRange(hi, lo)`
   swaps. ScummVM `UCMachine::I_urandom` (`usecode/uc_machine.cpp` l.2392-2399) returns 0 for
   n <= 1 without drawing; `I_rndRange` (l.2401-2411) returns `lo` when `hi <= lo`. No shipped
   usecode reverses the bounds; `urandom(1)` appears 6 times (one RNG step fewer in ScummVM, same
   result); one `urandom(local_m0C / 8)` site could reach 0. Confidence: verified.
5. **Call-site ranges** (each pair read; the generator difference comes on top):

| What | Original | ScummVM | Effect |
|---|---|---|---|
| Stat gain chance | `ITEM/NPC.C` l.1316 `OneIn(650−pts)` | `main_actor.cpp` l.604/620/636 `getRandomNumber(650−acc)==0` | 1/(651−p) instead of 1/(650−p) |
| Explosion damage | `ITEM/ITEM.C` `Item::explode` l.2089 `rndRange(6,12)` | `world/item.cpp` l.2280 `Rng(6,11)` | max 11 |
| Tony's balls | `U8/BALLS.C` l.135 `rndRange(5,10)`, `OneIn(600)` frame change, `OneIn(20)` burst on a wall | `world/fireball_process.cpp` l.137 `Rng(5,9)`, 5% per frame vanish after age 300 | less damage, other lifetime |
| Skeleton revival | `ITEM/ITEM.C` l.1815 `rndRange(2,25)*30` | `actor.cpp` l.1366 `Rng(5,30)*30` | rises after 5 to 30 s, not 2 to 25 |
| Bark pause | `U8/BARKFIDG.C` l.50 `Wait(rndRange(1,3)*30)` only after a talk anim | `actor_bark_notify_process.cpp` l.66 `Rng(30,75)` always | shorter spacing |
| Loiter target | `U8/LOITER.C` l.30-31 `rndRange(−320,320)` | `loiter_process.cpp` l.77-78 `32*RngSigned(−10,10)` | coarser grid |
| Loiter fidget | `U8/LOITER.C` l.58-71: wait 1 in 2, else fidget twice | `loiter_process.cpp` l.91: one idle 1 in 3 | NPCs fidget less |
| Blood height | `ITEM/ITEM.C` l.1781 `rndRange(0,24)` | `actor.cpp` l.1203 `getRandomNumber(23)` | cosmetic |

## The usecode machine

The interpreter (`U8/INTER.C` `Routine::interpret`) against `usecode/uc_machine.cpp`
`UCMachine::execProcess`. A throwaway disassembler decoded all 516 classes of the English
`EUSECODE.FLX` with no undecodable bytes; the usage counts below come from it.

1. **Event usecode starts later in ScummVM.** The original's `U8/UPROCESS.C` `spawnUnk`
   (l.345-369) builds an `UnkProcess` whose constructor (l.371-402) runs the routine at once, inside
   the engine code that fired the event, up to its first suspend; if the handler already finished,
   `spawnUnk` returns pid 0. Every engine event goes this way (look, use, hit, gotHit, cachein,
   enter/leaveFastArea, egg hatch, schedule; `ITEM/ITEM.C` l.1052-1346, `ITEM/EGG.C` l.180).
   ScummVM's `Item::callUsecodeEvent` (`world/item.cpp` l.1515) → `Object::callUsecode`
   (`kernel/object.cpp` l.59-64) uses `Kernel::addProcess`, which only queues it; it runs later in
   the pass or on the next even tick. Usecode-to-usecode spawns (0x57/0x58) use `addProcessExec`
   and match. In the original, the first part of a handler (frame change, flag set, destroy) has
   happened before the engine code goes on, so later events in the same loop see it; in ScummVM
   they don't. `use` also returns a live pid where the original returned 0. Confidence: verified
   mechanism, effect inferred (no broken quest found).
2. **Inline spawn (0x58) gives the child none of the parent's locals or arguments.** Original
   `U8/INTER.C` l.657-675: the child gets the this pointer and `uu` bytes of the parent's arguments,
   runs to its first suspend, then the parent copies its whole local area (`bp−sp` bytes) onto the
   child's stack. ScummVM case 0x58 (l.1396-1440) copies neither and calls `uu` "unknown ... seems
   unused". Of the 20 inline spawns, three read parent locals:
   * PYROS (class 0x6D, child at 0x09B8): local bp−10 holds whichever acolyte (28 or 29) is still
     alive; the child plays its defence animation ("Strengthen your defense, Acolytes!"). In
     ScummVM it gets a leftover stack value.
   * ENDPYRO (class 0x491, child at 0x072F): after 160 ticks the child calls `setInCombat()` and
     `setTarget(1)` on the creature the egg just made (local bp−14). In ScummVM those go to a
     garbage id, so that creature is not made hostile by this path.
   * AVATAR (class 0x401, child at 0x300B): a "Call Guards" branch that looks like a developer test.

   Confidence: verified in code and bytecode; the visible result in the scenes is inferred.
3. ✔ **A value too wide for a global flag spills into the next flag in the original.** `U8/FLAG.C`
   `GlobalFlag::set` (l.32-38) clears the field, then ORs in `value << (index & 7)` without masking
   it to the field width. ScummVM `BitSet::setEntries` (`usecode/bit_set.cpp` l.86-113) masks.
   Confirmed case: MYTHRAN (class 0x421, 0x5B39), topic "You sell scrolls?", does `paganLore = 2` on
   a 1-bit flag (bit 0x129). In the original that also sets bit 0x12A, `mythMagic`, which unlocks
   Mythran's "I want to learn magic." and "I wish to learn spells." topics. ScummVM drops it; the
   topics still open through the four other places that set `mythMagic`. Narrow counters (2-bit
   flags 0x190, 0x19D, 0x245, 0x24F; 3-bit 0x165) would spill in the original and wrap in ScummVM
   if they ever overflow; their guards were not checked. Confidence: verified for Mythran.
4. **A spawned child that finishes at once.** Original `U8/INTER.C` l.618-656: temp = 0 and the
   parent's result is set at once, so the usual `push temp; implies; suspend` adds no dependency.
   ScummVM (l.1358-1394) pushes the pid and the parent waits for the deferred termination, then
   resumes in the same pass. Same result, different timing: chains of instantly-finishing helpers
   (`class_0581`/`057C`) can run several steps per pass in ScummVM. Confidence: verified VM, timing
   likely.
5. **Which class an NPC's events go to.** Original `spawnUnk` l.352-358: NPC with FAST_ONLY clear →
   class referent+1024, otherwise its shape class. ScummVM `Item::callUsecodeEvent` l.1519-1534
   uses its own `EXT_PERMANENT_NPC` flag (set for npcdata actors only): a permanent NPC always gets
   objId+1024, and a non-permanent NPC without FAST_ONLY gets no usecode at all. Deliberate
   (comment by wjp, 2005-01-28: the original "would call the wrong class"). A creature reusing an NPC
   slot without FAST_ONLY runs that person's script in the original and nothing in ScummVM.
   Confidence: verified rule, frequency inferred.
6. **List element out of range (0x44).** The original pushes zeros (`U8/YAMM.C` l.243-253).
   ScummVM pushes nothing for a plain list (stack left short, later pops read garbage) and reads a
   string list without a bounds check (l.1113-1146). Not shown to happen in play. Confidence: verified.
7. **List subtraction (0x1A, 1140 uses; 0x1B, 51 uses).** The original removes the first equal
   element per right-hand element (`U8/YAMM.C` l.312-351); ScummVM removes every copy
   (`usecode/uc_list.h` l.91-105). Differs only for lists holding duplicates. Confidence: verified.
8. **Search loops (0x70/0x73).** The original walks the live item lists one item ahead
   (`U8/INTER.C` l.806-887, `ITEM/ITEMFIND.C`, `ITEM/AREAFIND.ASM`); ScummVM snapshots every match at
   0x70 and skips ids that no longer exist (l.1680-1868; its comment: "This may not be the way the
   original did things"). Order, range and recursion match. Differs only when the loop body
   creates, destroys or moves items of the kind searched. Confidence: verified mechanism.
9. **Surface search treats zero-height movable items as 1 high in the original**
   (`ITEM/ITEMFIND.C` `SurfaceItemFinder` l.400-458); ScummVM does not
   (`world/current_map.cpp` `surfaceSearch` l.608-660). 1244 of 2048 shapes are zero-height and
   movable. COLLAPSE was checked and is not affected; 16 other classes were not. Confidence: verified code.
10. **String and list heap.** The original has one 20,000-byte heap that halts the game when full
    and frees a process's blocks only when it is killed (`U8/YAMM.C`, `U8/UPROCESS.C` l.423-439).
    ScummVM is unbounded and frees nothing on process death. No normal-play case found.

## Usecode intrinsics

The two 256-entry tables line up index for index (`ultima8-portable/tools/data/intrinsics.txt`
vs `usecode/u8_intrinsics.h`). ScummVM has 61 null entries; shipped usecode calls only one of them,
206 `setRef`, from a FREE routine nothing calls. 254 `isGameRunning` is always true.

1. ✔ **`getRange` (86) is broken.** Original `ITEM/ITEM.C` `Item::getRange` l.2179-2210: the
   largest of four positive axis gaps. ScummVM `world/item.cpp` `Item::getRange` l.725-732: the
   tests and assignments are crossed (`if (thisXmin − pt2.x > range) range = thisYmin − pt2.y;` and
   so on; only the fourth line is right), and it adds a z test the original does not have. A 64×64
   actor at (1000,1000) and a 32×32 item at (800,1000): original 136, ScummVM −32. GOLEM `Follow`
   (`getRange > 32`) and `Move` (`> 16`) stop early or never move in three of four directions;
   MAGARM's `<= 128` fires at the wrong distance. ScummVM's own explosion, `actor_anim_process.cpp`
   l.448 and `ambush_process.cpp` l.68 use it too. Confidence: verified.
2. ✔ **`setInt` (169) sets Strength.** `actor.cpp` `Actor::I_setInt` l.2244-2251 calls `setStr`.
   Original `ITEM/NPC.C` l.1240 sets intelligence. Every `setStr(a); setInt(b)` leaves STR = b and
   INT at 0: summoned creatures in ERTHSPEL, ETHRSPEL and PENT roll STR 15 to 25 and then get the INT
   roll 15 to 20 as STR; ENDPYRO sets 25 then 20. Less melee damage and carrying for them.
   Confidence: verified.
3. **`legal_create` into a container (52) never fails.** Original l.552-564 checks room and the
   carrier's STR×40 with `Container::can_hold` (`ITEM/CONTAIN.C` l.104-138). ScummVM
   `I_legalCreateInCont` (`item.cpp` l.3241-3278) ignores the quantity and moves with weight and
   volume checks off. FREE's give-item routine (rewards, purchases, reagents) never refuses, so a
   full or overweight pack keeps taking items, and PENT's "I can't carry all that is on the
   pentagram." can never appear. Confidence: verified.
4. **Enemy alignment is stored in two nibble positions.** The original keeps it in the high nibble
   and shifts before comparing (`ITEM/NPC.C` l.447-456, `isEnemy` l.701, `U8/COMBATBR.C` l.143).
   ScummVM shifts it for monsters it creates (`actor.cpp` l.157, with a `!! CHECKME`) but not for
   npcdata NPCs (`world/world.cpp` l.312) or `I_setEnemyAlignment`, and never shifts at the check
   (`I_isEnemy` l.2378, `CombatProcess::isEnemy` `combat_process.cpp` l.201). For permanent NPCs and
   for GUARD_EW's `setEnemyAlignment(32)`, `isEnemy` and automatic target choice are always false;
   they only fight explicitly set targets. Confidence: verified code, effect likely.
5. **The quantity slider (75) starts at the minimum.** Original `U8/SLIDER.C` l.78/37 starts at
   the maximum. ScummVM `I_getSliderInput` (`item.cpp` l.3838) passes `minval` as the start.
   Pressing Enter at once: the beggar (PESANT3) gets all your coins in DOS and 0 in ScummVM; the
   cheat-menu sliders too. Confidence: verified.
6. **The 8-way direction sectors (88 to 91, `getDirToItem` has 256 uses) have different edges.**
   Original `U8/DIST.C` l.35-60: diagonal for 26.6° to 63.4°. ScummVM
   `misc/direction_util.h` `Direction_GetWorldDir` l.128-139: 22.5° to 67.5°. dx=100, dy=45 is east
   in DOS, a diagonal in ScummVM. `getDirFromCoords` at the same point returns 1 instead of 5.
   Affects NPC facing, throw and knock-back directions and usecode branches. Confidence: verified.
7. **`cSetActivity` (174, 35 uses) does not stop animations or end combat first.** Original
   `ITEM/NPC.C` l.881-901: `resetRef(ref, 0xf0)`, `clrInCombat()`, then the new activity. ScummVM
   `Actor::setActivityU8` (l.729-747) does neither, and case 1 returns early if already in combat.
   An NPC told to loiter at the end of a fight keeps its combat process. Confidence: verified code,
   effect likely.
8. **HP is a byte in the original** (`ITEM/NPC.C` l.1241). DAEMSCEN's `Malchir.setHp(getHp()+200)`
   wraps if he has more than 55 HP (80 → 24); ScummVM gives 280. His HP there was not checked.
9. **`canReach` (85) is more lenient.** Original `ITEM/ITEM.C` l.2097-2166: "touches" shortcut,
   two corner-to-corner line-of-sight cases, then centre to centre. ScummVM `Item::canReach`
   l.2442-2516: no touches shortcut, one z case, plus a third eye-to-top test; footprints swapped
   for flipped items. Confidence: verified logic (the LOS engines themselves were not compared).
10. **`legal_move` into a container (65)** uses different fit rules (see bags below) and skips the
    original's random gump position, which also drew two random numbers (`ITEM/ITEM.C` l.646-656 vs
    `I_legalMoveToContainer` l.3652).
11. **`doAnim` (159) ignores `maxAnims` and `stopOthers`** (`ITEM/NPC.C` l.155-180 vs
    `actor.cpp` `I_doAnim` l.2135). SKULLHEA's quake fall on the Avatar queues behind the current
    animation instead of replacing it.
12. **`use` (93) on an NPC** skips the original's special cases (`ITEM/ITEM.C` l.1046-1078): a dead
    NPC opens its inventory, a live fighting NPC refuses. ScummVM always runs use event 1.
13. **Smaller:** `setQuantity` (29) skips the combine event, so usecode-set coin piles show frames
    6/7 instead of 5 (visual); `getQuantity` of a non-stack is 0 not 1 and `setQuality` writes for
    any family (no shipped case); `getCX`/`getCY` (6/7) swap axes for flipped items (MAGARM homing).

## Combat

`ITEM/ITEM.C` `Item::receiveHit` against `world/actors/actor.cpp` `Actor::receiveHitU8` and
`calculateAttackDamage`.

1. ✔ **To-hit is weaker in ScummVM.** Original l.1737: hit if stunned or
   `urandom(attackDex)+3 > urandom(defendDex)` (attack side 3 to A+2). ScummVM l.1743-1745:
   `getRandomNumber(attackdex+2) > getRandomNumber(defenddex−1)` (attack side 0 to A+2). Exact hit
   chances, original vs ScummVM: dex 10 vs 10, 72.0% vs 57.7%; 15 vs 15, 65.3% vs 55.6%; 25 vs 15,
   79.2% vs 71.4%; 15 vs 25, 40.0% vs 34.0%. Every blow, both ways. Confidence: verified.
2. **Tough-hide monsters lose their extra hit.** Original l.1738-1745: when a non-Avatar attacker
   whose own defence has pierce (troll, torax, demon, golem, kith) misses, `OneIn(4)` makes it a
   hit. ScummVM has a TODO that misdescribes it as an Avatar bonus (l.1748-1749). Troll (dex 8) vs
   Avatar dex 15: 57.5% in DOS, 33.3% in ScummVM. Confidence: verified.
3. **Blocking gives no dex bonus.** Original `ITEM/NPC.C` `Npc::getDefendingDex` l.1083-1093 adds
   `dex/5` while blocking. ScummVM `MainActor::getDefendingDex` (`main_actor.cpp` l.462-475) adds
   only the weapon bonus. Blocking at dex 15 drops the enemy's hit chance from 65% to about 57% in
   DOS; in ScummVM blocking only subtracts `str/5` damage. Confidence: verified.
4. **Armour does not round up at random.** Original l.1722-1726: after `ac'*damage/100`, add 1 if
   there was a remainder and `random(ac') >= random(100)` (Borland rand). ScummVM truncates (l.1729,
   "TODO: replace rounding bias"). About 0.1 to 0.5 less damage per blow. Confidence: verified.
5. **Damage-type order.** Original l.1696-1703: pierce-defence halving, then Slayer's `OneIn(10)`
   sets 255, then the undead line `damage * 2;`, **which has no assignment and does nothing**.
   ScummVM l.1688-1706: Slayer 255 first, then `damage *= 2` for undead, then halving. So Slayer
   against a troll, golem, kith, torax or demon does 127 instead of killing outright, and the
   Khumash-Gor sword does double damage to undead only in ScummVM (see
   [fixes](#where-scummvm-fixes-an-original-bug)). Confidence: verified.
6. **Spells can miss.** Original l.1690-1694, 1733: the to-hit roll runs only for blockable blow
   types (normal, blade, blunt) from an NPC. ScummVM l.1736: any non-pierce blow from an Actor.
   FIRESPEL's area damage, which passes the caster as attacker, never misses in DOS and misses 20 to
   45% of the time in ScummVM, awarding dex when it hits. Confidence: verified for FIRESPEL.
7. **Kicks.** Original `ITEM/NPC.C` `Npc::getDamageAmount` l.924-935: `urandom(str/2+1)+4`, +3
   with the magic leggings (845). ScummVM `MainActor::getDamageAmount` l.509-522:
   `getRandomNumber(str/2)` + `kick_bonus` (3 for 845 in `u8armour.ini`, else 0). STR 15: 4 to 11 in
   DOS, 0 to 7 in ScummVM. Also, a kick that hurts stuns for `damage*8+22` ticks in the original
   (against pierce defenders 1 time in 3 and half as long; `ITEM/ITEM.C` l.1982-2014), and a stunned
   target is always hit at half armour with blocking ignored; ScummVM never stuns on a kick. And the
   original gives `damage>>2` strength points for kicks as for swings (l.1670-1673); ScummVM skips
   kicks (`actor.cpp` l.1176-1180). The kick-then-swing tactic does not exist in ScummVM.
   Confidence: verified.
8. **Hit reactions.** Original l.1866-1907, 1962-1968: an engaged tough-hide monster keeps swinging
   (only `OneIn(10)` or a kick cancels it); other engaged NPCs have their animations cancelled and
   stumble. ScummVM l.1282-1297 queues a stumble on every damaging hit and cancels nothing. Trolls
   and golems swing through your blows in DOS and stagger in ScummVM; lighter monsters lose their
   swing in DOS and finish it in ScummVM. Confidence: likely.
9. **The Avatar's hit reaction.** Original l.1838-1850, 1922-1980: any hurt cancels animations,
   6+ damage plays no stumble, a damaging fall knocks him down and he gets up by himself. ScummVM
   l.1229-1239: every hit stumbles; a fall of 6+ sets `ACT_STUNNED`, cleared only when the player
   next moves (`avatar_mover_process.cpp` l.140-155), so monsters hit him every time at half armour
   until then. Confidence: verified.
10. **Who a hit NPC turns on.** Original l.1852-1864, 1909-1918: only an idle brain retargets; the
    new target is the attacker if it is an NPC, the Avatar if there is no attacker. ScummVM
    l.1265-1275: every hit retargets, and any non-actor source (campfire, fire field, thrown
    missile) makes the target the Avatar. A neutral NPC standing in a fire field attacks the Avatar
    in ScummVM. Confidence: verified.
11. **Calls for help are not implemented.** Original `ITEM/NPC.C` `Npc::callForHelp`
    l.1153-1188: every live NPC of the same alignment within a 0x400 box takes the victim's target;
    guards (574) only rouse guards; peasants and children (707, 708, 835, 836) never join. ScummVM
    has only a comment (`actor.cpp` l.1263, 1276-1278). Hitting a guard brings the other guards in
    DOS and only that guard in ScummVM. Confidence: verified.
12. **Grant Peace.** Original `U8/GRANTPEA.C` l.75-118: against an undead target it kills every
    live NPC of **the same shape** within ±0x300, each for its own HP, and hurls them (`rndRange(5,10)`,
    harder at Khumash-Gor). ScummVM `grant_peace_process.cpp` l.89-139: hits every undead of **any**
    shape within 768, each for **the target's** HP, hurl under `#if 0`. Ghouls and ghosts with more HP
    than the targeted skeleton survive in ScummVM. Confidence: verified.
13. **Death loot** (`U8/ANIMCALL.C` `deathAnimCall` l.175-398 vs `Actor::giveTreasure`
    `actor.cpp` l.162-386 with `u8monsters.ini`/`u8game.ini`). Amounts and odds differ for nearly
    every monster: troll obsidian 30 to 75, gems 1 to 8, flasks 1 to 8 (DOS 30 to 67, 1 to 3, 0 to
    16); guard obsidian 10 to 20 (7 to 15); skeleton gems 1 to 4, flasks 1 to 4 (1 to 3, 0 to 4);
    ghost obsidian 20 to 40, gems 1 to 5 (16 to 36, 1 to 3); theurgist obsidian 5 to 10 (3 to 7);
    demon no gems, reagent 19 at 60%, reagent 20 as 0 to 2 at 75%; at most one weapon, scanned by
    shape number (DOS walks an ordered list, continuing 1 time in 2). Sorcerers: DOS always leaves a
    symbol (charged half the time, one charge of spell 10 or 11) and charges a talisman 10% of 20%;
    ScummVM leaves a symbol half the time with any of spells 1 to 11 (3 to 6 charges) and charges
    the talisman 20% of 20%. Shapes 191, 192, 315, 316 drop sorcerer loot in DOS and nothing in
    ScummVM. Confidence: verified for the listed monsters.
14. **Smaller:** an item that is hit scatters `rndRange(−5,5)*speed` with gravity 2 in DOS
    (l.2030-2050) and is hurled 16 away with gravity 4 in ScummVM (`item.cpp` l.2335-2337);
    explosions in ScummVM also hit fixed items and use the reversed direction (see intrinsics);
    withstand-death on a monster with STR 0 still dies in DOS (l.1768-1788) and lives at 0 HP in
    ScummVM (l.1210-1222); victory music plays for any NPC death while in combat in DOS
    (`checkForVictoryMusic` l.1603-1614) and only for hostile ones in ScummVM.

## Statistics, healing and death

1. ✔ **Regeneration is 42% slower.** Original `U8/STATREST.C` `StatRestorer` (1 Hz real-time,
   l.25-49): mana +1 at tick 20, HP +1 and hunger +1 at tick 35, then reset: one each per 35 real
   seconds (the code comment "mana every 20 seconds" is wrong). ScummVM `heal_process.cpp` l.39-69 at
   30 runs/s: mana at 900, HP and hunger at 1800: one each per 60 s, and only while the kernel runs.
   About 103 vs 60 points an hour; 20 HP takes 11.7 min in DOS and 20 min in ScummVM. Hunger rises
   more slowly too, so food heals less. The feed formula matches, but ScummVM's `feedAvatar` clamps HP
   to the maximum, cutting a usecode-boosted HP down; DOS leaves it. Confidence: verified.
2. **Dex gain from landing a blow is inverted.** Original `ITEM/ITEM.C` l.1747-1754: gain
   `(defDex − atkDex)` if the defender is better, else 1, times 2. ScummVM l.1751-1757:
   `2*(atkDex − defDex)` if the Avatar is better, else 2. Avatar dex 20 hitting a dex 8 troll: +2 in
   DOS, +24 in ScummVM. Farming weak monsters raises dex about 12 times faster in ScummVM; fighting
   strong ones raises it more slowly. Confidence: verified.
3. **Throwing gives no dex.** Original `U8/WORLD.C` l.1667-1679 calls `accumulateDexterity(1)` per
   throw; ScummVM `GameMapGump::DropItem` does not. Confidence: verified.
4. **Stat cap test.** Original grows a stat only while it is below 25; ScummVM stops only at exactly
   25 (`main_actor.cpp` l.597-643), so a stat raised above 25 by cheat or usecode keeps growing.
5. **Feign death lasts half as long.** Original `ITEM/NPC.C` `Npc::setFeignDeath` l.555-567:
   `Wait(1800)` (60 s) from the cast, in parallel with the fall. ScummVM `I_setFeignDeath`
   l.2493-2523: `DelayProcess(900)` after the fall and stand, about 32 s. Confidence: verified.
6. **Avatar death:** 12 s from death to gravestone in DOS (`ITEM/ITEM.C` l.1532 `Wait(360)`), 5 s
   after the death animation in ScummVM (`main_actor.cpp` l.573).

## Monster AI

`U8/COMBATBR.C` `CombatBrain` against `world/actors/combat_process.cpp` `CombatProcess`.

1. **Wander flag ignored, idle threats added.** Original l.275-279: with a target, a monster whose
   record has flag bit 0 (most beasts, undead, golems) does `wander(0)` 1 decision in 10. ScummVM
   loads that flag as `_unk` and never reads it; instead any monster with idle animations plays one
   1 time in 5 when in reach instead of attacking (l.103-121). Guards, peasants and sorcerers attack
   about 20% less often. Confidence: verified.
2. **Attack recovery runs after the swing, not with it.** Original `CombatBrain::attackTarget`
   l.183-205 starts `Wait((25−dex)*3)` together with the swing. ScummVM l.124-135 waits for the swing,
   then the delay. Each monster attack cycle is longer by the swing length. Confidence: likely.
3. **Target search.** Original l.141-160, 284-290, 314: idle brains search ±600; seekers (509) also
   target children (708); an invisible target is not approached unless the seeker is a ghost or fire
   skull. ScummVM l.63, 205-229: range 768, alignment only, invisible targets chased ("TODO: handle
   invisible targets"). Monsters notice the Avatar 28% farther away and chase him while invisible.
4. **Failed approach.** Original l.281-288, 372-393: pathfind again, fidget and retry. ScummVM
   l.139-150, 278-302: after one failed approach the monster loiters off (changelings 50% ambush).
   ScummVM monsters wander off mid-fight around stairs and bridges. Confidence: verified.
5. **Ghosts summon fire skulls far more often.** Original l.176-177 and `U8/ANIMCALL.C` l.74-90: a
   ghost "can hit" only on `OneIn(10)` with fewer than 3 skulls within 1024, and a spawn needs fewer
   than 6 within 1536. ScummVM's `_ranged` keeps it always in range, so it attacks every cycle with
   only the 6 cap; the skull's y offset uses the x factor; a ghoul summon tries once instead of five
   times (`combat_process.cpp` l.259-260, `actor_anim_process.cpp` l.398-430). Up to 6 skulls in
   quick succession instead of a slow trickle of about 3. Confidence: verified.
6. **Changelings lose their Avatar disguise.** Original l.255-312, 62-93: with no target and the
   Avatar within 0x800 it shifts into shape 1 (looks like the Avatar, uses the Avatar's monster
   record) for 5 to 25 s; far from the Avatar it hides, flagged dead, for up to 25 to 45 s; with a
   target it breaks off 1 decision in 8. ScummVM: no disguise; 50% chance to hide with no time limit
   until a target is within 192 (`ambush_process.cpp` l.43-70). Confidence: verified.
7. **Flying monsters in combat drift toward their target's height** by 1 z per frame in the original
   (`U8/ANIMPRIM.C` `AnimPrimitive::process` l.368-378). ScummVM has no equivalent, so hovering
   monsters can get stuck above or below their target. Confidence: verified.
8. **Monster table** (`U8/MONDATA.C` vs `u8monsters.ini`): 28 of 31 rows match field by field.
   ScummVM has no rows for shapes 860 (40 to 60 HP, dex 18, dmg 6 to 12, AC 17) and 861 (90 to 130
   HP, dex 14 to 18, dmg 8 to 15, AC 25, blade), so those get no rolled stats, AC 0, damage 1; it adds
   a row for 187 (Malchir), who in DOS uses his fixed NPC data. What 860 and 861 are was not checked.
9. **Loiter:** see the RNG table (coarser grid, fewer fidgets).

## Movement, falling and physics

1. **Fall damage.** Original `U8/GRAVITY.C` `GravityTracker::~GravityTracker` l.154-176:
   `fall = (startZ − z)/8`; 13+ kills, 10 to 12 does `(fall−9)*2` = 2, 4 or 6. ScummVM
   `GravityProcess::actorFallStoppedU8` l.323-332: 104+ kills, 80 to 103 does `(h−72)/4` = 2 to 7,
   so up to 1 more in between; and `run` l.87-90 raises the start to the highest point reached, so an
   upward hurl counts from its peak. Confidence: verified.
2. **Fall damage taken twice.** The original computes damage once, when the whole fall including
   any slide off an edge has ended. ScummVM `GravityProcess::run` l.144-255 calls `fallStopped()` on
   landing on an unsupported spot and again on the final landing, without resetting the start: a 90
   drop onto a crate edge then 10 more costs 4 + 6 instead of 6 once. It can kill. ScummVM also plays
   the land animation after a damaging fall; DOS does not. Confidence: verified.
3. **Bounce rewritten.** Original l.273-437: blocks quarter horizontal speed; landing on full
   support bounces at |vz|/4; low-friction items jitter with `urandom`; partial support slides ±4 per
   tick up to 16. ScummVM l.144-283: bounce at 1/3 plus a random impulse in a 180° cone computed with
   `atan2` in floating point, blocks halve speed, slides start at ±16. Items bounce higher and come to
   rest in different places. Pentagram's comments say it "approximates" the original. Confidence:
   verified.
4. **200-tick fall lifetime.** Original `Item::hurl` l.552-561 gives trackers 200 ticks; a fall or
   slide stops there. ScummVM has no limit, and a later hurl can raise an item's gravity
   (`GravityProcess::setGravity` l.69-74); the original keeps the first. Confidence: verified.
5. **Ledge grab.** Original `GravityTrackerCling::move` l.485-543, every fall tick: only while the
   right mouse button is held, at z rounded to 8, tests a climb40 from 64, 32, 32, 16 and 0 units
   ahead; the end point must be an edge (support on one side only); on success the Avatar is moved
   there (up to 64 forward), no fall damage, HANG plays. Letting go (`U8/WORLD.C`
   `World::commandMouseRight` l.1337-1341) starts a fresh fall from rest with gravity 2 and a new
   fall start; left+right climbs up (anim 46). ScummVM `AvatarGravityProcess::run` l.44-63: any
   held move key or right button, climb40 only at the current spot, no edge test, no forward snap;
   letting go resumes the old fall with its speed and start height
   (`u8_avatar_mover_process.cpp` `handleHangingMode` l.48-91); climbing out uses anim 22. ScummVM
   misses ledges a short way ahead, catches spots that are not edges, and can hurt you when you drop
   from a ledge. Note: the original reads the mouse button directly here, outside recorded input
   (review item G26). Confidence: verified, resumed-fall effect likely.
6. **Blocked moves.** Original `AnimPrimitive::initialize` l.85-232, for the Avatar: run, then walk,
   then step, each trying straight, sidestep 16 and 32 left/right (moving the Avatar there), one
   direction right and left, then 48 left/right; if all fail it may walk off an edge. ScummVM
   `U8AvatarMoverProcess::step` l.661-731: next direction left/right, then the next slower move; no
   sidestep beyond `scanForValidPosition`'s ±4; walk and run turn into step and balance at an edge.
   The DOS Avatar slides around door frames by up to 48 units; ScummVM stops or turns, and never runs
   off a ledge without a balance step. Confidence: verified, run-off likely.
7. **Running into walls hurts in the original.** `AnimPrimitive::failFunction` l.644-674: a blocked
   animation with flag 0x10 resets queued animations and costs 1 HP 1 time in 3 (flag 0x20: always).
   In the English `ANIM.DAT` the Avatar's run (1), running jump (10) and airwalk jump (18) have 0x10.
   ScummVM `AnimAction::loadAnimActionFlags` l.87-105 drops 0x20 and 0x40 and never hurts.
   Confidence: verified.
8. **Step heights.** Original `U8/MOTRAK.C` `SuperMotionTracker::tryMove` l.360-418: step down to
   a floor within 9, step up exactly 8 or 9. ScummVM `CurrentMap::scanForValidPosition` l.779-951:
   z offsets 0, ±4, ±8 only. A 9-high step is walkable in DOS and a wall in ScummVM; a 9-deep drop is
   a step in DOS and a fall in ScummVM. Confidence: verified constants, cases likely.
9. **Support.** Original `ItemSupport::figureInfo` l.35-124: stands if two opposite footprint
   corners are on blocking tops at its z. ScummVM `getPositionInfo` l.694-776: needs land under the
   centre within 8. Straddling a narrow gap stands in DOS and falls in ScummVM. ScummVM also ignores
   "sea" surfaces (its own comment, l.834). Confidence: likely.
10. **Mouse zones.** Original `U8/U8POINT.C` `U8MousePointer::calcErection`: step inside 60×50
    around (160,114); run only within 10 px of the screen edge; sectors from `dy*8/dx`. ScummVM
    `kernel/mouse.cpp` `getMouseLength` l.152-183: run in the outer third (`run_threshold` 160),
    step box 6 px shorter, sectors at 22.5°/67.5° on 2·dy. Confidence: verified.
11. **Targeted jump.** Original `U8/ANIM.C` `jumpAvatar` l.229-263: allowed if
    `Str >= max(|dx|,|dy|)>>5` (reach below (Str+1)·32), forward-jump anim 17 through
    `StandingLeap`, any height change; on failure look left, stand, look right, stand. ScummVM
    `U8AvatarMoverProcess::jump` l.735-779: both axes below Str·32 from the Avatar's centre, anim 3,
    height change clamped to ±16 (`setTargetedMode` l.401-435); failure shakes the head once.
    32 units shorter reach and targets more than 16 up or down land short. Confidence: likely.
12. **Climbing.** Original `jumpAvatar` l.204-226: climb16 to climb72, lowest first, only if the top
    is fully supported (strict `ItemSupport`). ScummVM `handleNormalMode` l.485-536: any support
    passes, so you can climb onto half-supported ledges; but holding right and then clicking left
    only jumps. Confidence: likely.
13. **Path finding.** Original `U8/PATHFIND.C` l.87-292: greedy, one step per tick, sweeping round
    obstacles, fails after `maxSteps` (usecode passes 20 or 25, brains 12); reached on bumping a
    solid target or within 64 of anything else; ends facing the target. ScummVM
    `world/actors/pathfinder.cpp` `Pathfinder::pathfind` l.489-610: A* to 200 nodes or **350 ms of
    wall-clock time**; reached within 32 of an item or 48 of a point; `I_pathfindToItem` ignores the
    budget; no turn to face. NPCs reach places the original gives up on, usecode relying on a failure
    within N steps behaves differently, and results depend on host CPU speed. Confidence: verified.
14. **Throwing.** Original `U8/MISSILE.C` l.10-73: range `(max(|dx|,|dy|)+|dx|+|dy|)/2`; the path
    test simulates the real throw and needs it to land within 50; spread only below dex 30,
    `urandom(s)−urandom(s)` (triangular, s = (30−dex)·4); 4 facing directions. ScummVM
    `missile_tracker.cpp` l.56-170 and `GameMapGump::DropItem` l.554-584: range `|dx|+|dy|`, sweep
    test, uniform spread with a floor of 20, from z+24, 8 directions. Diagonal throws take a third more
    frames (256,256 at speed 32: 16 vs 12); at dex 10 the average miss is 40 units vs 27.
15. **Hit force.** Original `MotionTracker::makeItSo` l.291-352: force
    `(|dx|/4+|dy|/4+|dz|+max)/2` for the first blocking item only, and same-type stacks merge on
    contact. ScummVM `Item::collideMove` l.1069-1076 compares `deltay` with itself, so x never counts
    (about half the force along x in hit/gotHit usecode), every touched item gets it, and thrown coins
    or reagents do not merge. Confidence: verified force, merge likely.
16. **Weapon swings.** Original `AnimPrimitive::weaponCheck` l.677-764: first living NPC in the
    weapon box, else any movable item; damage type 0x200 (ghost) hits regardless. ScummVM
    `AnimationTracker::checkWeaponHit` l.437-490: first Actor only, dead or alive; no 0x200. Swings
    cannot break barrels or boxes in ScummVM, and a corpse can absorb the swing. Confidence: likely.

## Items, eggs and the world

1. **Usecode eggs fire once per visit.** Original `ITEM/EGG.C` `EggHatcher::process` l.205-217
   clears `hatched` when the Avatar leaves the box, so the egg fires again on every re-entry.
   ScummVM `EggHatcherProcess::run` l.82-86 calls `Egg::unhatch`, which does nothing for U8
   (`world/egg.cpp` l.46-53, Crusader only); `_hatched` resets only when the egg leaves the fast area
   or the map changes. Traps, barks and door-lock eggs fire once. Confidence: verified.
2. ✔ **Monster eggs ignore chance and count.** Original `ITEM/MONEGG.C` `MonsterEgg::hatch`
   l.13-58: `urandom(100) < chances[q>>11]` with `{5,10,20,35,50,65,80,100}`, then `npcNum & 7`
   monsters (0 spawns none), the rest on a 4×4 grid at 64-unit spacing. ScummVM
   `world/monster_egg.cpp` l.43-80 ("do we need to check probability here?") always makes one. In
   `FIXED.DAT`: 418 monster eggs; 262 below 100% (9 at 5%, 3 at 10%, 10 at 20%, 52 at 35%, 50 at 50%,
   64 at 65%, 74 at 80%); 110 should spawn 2 to 7 (77×2, 28×3, 4×4, 1×7); 13 should spawn none.
   Many encounters always happen in ScummVM but are smaller than designed. Confidence: verified.
3. **NPCs forget combat when they leave the fast area.** Original `Item::enterFastArea`
   l.1258-1263 re-runs `setInCombat` for an NPC still flagged (casters cast first). ScummVM
   `Item::enterFastArea` (`item.cpp` l.1874-1886) clears combat. You can shake off any fight by
   walking away. Confidence: verified.
4. **The fast area is screen-shaped.** Original `ITEM/ITEMCACH.C` `RegionRectangle` l.84-112: every
   512-unit region within ±7 by sum and ±3 by difference of the camera's, minus corners, about
   900×960 px whatever the screen. ScummVM `CurrentMap::updateFastArea` l.402-504: the game view
   plus a half-chunk border, about 576×328 px at 320×200 and 896×528 at 640×400. NPCs, monsters and
   falling items north and south of the view freeze much sooner, and the size changes with the
   resolution option. Confidence: verified formulas, sizes computed.
5. **Air Walk survives map changes.** Original `ItemCache::loadMapLevel` l.594-603 runs cachein for
   the Avatar, whose usecode (AVATAR) begins with `setAirWalkEnabled(0)`. ScummVM
   `CurrentMap::loadMap` l.212-216 skips actor cachein for U8 ("very strange in U8; disabled for
   now"). Confidence: verified code, effect inferred.
6. **Schedules on a map change** run for all NPCs in one frame in ScummVM (`loadMap` l.208-210),
   skipping the dead and not waiting; the original runs one NPC per tick and waits for each
   schedule's process (`Scheduler::process` l.439-454). The hourly pass matches.
7. **Bags.** Original `ITEM/CONTAIN.C` l.210-229: a container counts as the larger of its own
   volume and its contents, recursively; `can_hold` asks the parent for volume-0 containers. ScummVM
   `Container::getContentVolume` l.247-254 counts a bag as its own volume 1. A full bag (32) takes 1
   of the backpack's 175 in ScummVM and 32 in DOS: you can carry far more bulk. Confidence: verified.
8. **Barrels and chests in the backpack.** ScummVM `Container::CanAddItem` l.101-114 raises the
   backpack's capacity to 500 for shapes 115, 78 and 117 ("TODO: make this off by default"), and
   `getTotalWeight` l.229-232 sets a barrel's weight to 300 (DOS 2550, more than any carry limit).
   Impossible in DOS; always on. Confidence: verified.
9. **Weight limit** applies in ScummVM only when the top container is the Avatar and the item comes
   from outside (`container.cpp` l.123-131); DOS checks any NPC carrier (`can_hold` l.60-76).
10. **Splitting a stack into a container.** DOS caps the slider at what fits (`U8/WORLD.C`
    `World::postDragItem` l.1598-1626); ScummVM refuses unless the whole stack fits
    (`ContainerGump::DraggingItem` l.455-460). 500 coins into a nearly full pack: a cross in ScummVM.
11. **Teleport eggs** have no fade, no stasis and no fall check on arrival in ScummVM
    (`TeleportEgg::hatch` l.39-48, `MainActor::teleport` l.389-429; `I_teleportToEgg` drops its third
    argument, TODO). DOS fades, locks input and drops the Avatar if unsupported
    (`TeleporterProcess` l.64-111). ScummVM's sender test is `frame != 1` where DOS uses frame 0 only;
    no effect with shipped data (frames 0 and 1 only).
12. **The Guardian barks every time.** Original `ITEM/GUARDIAN.C` `guardianBark` l.32-41 does
    nothing 2 times in 3 and returns pid 0. ScummVM `Item::I_guardianBark` (`item.cpp` l.3863-3871)
    always barks. Three times as many taunts; in PYROS the bark pid is a dependency before the "kill
    avatar" step, which DOS skips 2 times in 3. The original also has the Guardian taunt 1 time in 3
    after saving (4 s) and loading (1 s) with sound on (`U8/INIT.C` l.429-437, 477-485); ScummVM
    never does. Confidence: verified.
13. **The "can't save" flag is missing.** Original `ITEM/ITEMCACH.C` `ItemCache::destroy`
    l.1040-1041: destroying a non-disposable item whose typeflag bit 47 is set (only shape 760, the
    blue field passage gem GEMOFPRO) sets `avatar.f_3b`, and `U8/MAINMENU.C` l.380-384 then ignores
    Save (also `setCantSaveGameFlag`). ScummVM loads `SI_UNKNOWN47` and never uses it. Likely a
    guard against saving an unwinnable game. Confidence: verified mechanism, intent inferred.
14. **Smaller:** you can pick up the item you stand on in ScummVM (DOS refuses, `World::preDragItem`
    l.1529); dropping gear on the Avatar equips it in DOS and pockets it in ScummVM (`U8/WORLD.C`
    l.1686-1736); any usecode move into the Avatar marks items OWNED in ScummVM
    (`Item::moveToContainer` l.337-339), only player drags in DOS; a frame-5 necromancy reagent (395)
    merges with the others only in ScummVM (`ITEM/COMBIN.C` l.30-43 vs `canMergeWith` l.2569-2580);
    the egg box's lower z edge is exclusive in ScummVM (negligible).

## Kernel, timing, saving and loading

1. **Modal dialogs, books and dragging.** In the original the game clock (`Animation`, 30 Hz),
   `Wait` timers and the 60 Hz system timer run from the timer interrupt (`U8/GAMETIME.C` l.57-91,
   `U8/WAIT.C` l.49-64) and keep counting while a modal gump runs its own loop without
   `doProcesses` (`U8/DISPATCH.C` `TightDispatcher::run` l.690-705). Books, scrolls and dragging are
   not modal at all in DOS: they only take exclusive input (`ITEM/BOOK.C` l.36-66, `U8/WORLD.C`
   `World::startDragging` l.1543-1557). ScummVM pauses the kernel for every `ModalGump` (book, scroll,
   grave, menu, slider, message box; `gumps/modal_gump.cpp` l.51) and while dragging
   (`kernel/mouse.cpp` l.435), and game time comes from `_tickNum`, which stops. In DOS, leaving the
   menu open for 15 minutes passes an hour, and enemies keep fighting while you read or drag; in
   ScummVM the world freezes. Grant Peace targeting is the reverse: it freezes DOS and not ScummVM
   (`target_gump.cpp` l.41). Confidence: verified clocks and pause; books likely.
2. **New and woken processes run in the same tick in ScummVM.** Original `U8/KERNEL.C`
   `doProcesses` l.197-255 runs a slot table in order; `shouldSynchronize` l.767-772 marks a process
   spawned after the current slot to skip this pass. ScummVM `Kernel::setNextProcess` l.229-255 inserts
   new and woken processes right after the running one. Every anim → wait → next action link can run
   a pass earlier. Pentagram's comment (l.210-221) notes U8 frame counts are sensitive to this.
   Confidence: verified for spawn, likely for wake-up.
3. **Pass rate.** DOS runs up to 60 passes a second, waiting one 60 Hz tick after each
   (`Kernel::execute` l.1363-1376); real-time processes are independent of it, but animation steps
   follow the machine. ScummVM runs most processes 30 times a second (`ultima8.cpp` `runGame`
   l.617-660, `ticksPerRun` 2). A frame with repeat 0 lasts 1/60 s in DOS on a fast machine and 1/30 s
   in ScummVM. On a slow DOS machine game time keeps real time while the world slows; ScummVM without
   frame skipping slows both. Confidence: likely (DOS pass rate not measured).
4. **"Speed Limiting" is missing.** The original's options menu has it (`U8/MAINMENU.C` l.341,
   default on, saved in `avatar.dat`); off, running animations skip their frame delay
   (`U8/ANIMPRIM.C` l.519-525) and the Avatar runs up to twice as fast. ScummVM always waits.
5. **Saving.** DOS kills unsaved processes on save and runs `Kernel::restart` before loading
   (`U8/KERNEL.C` l.1016-1020, `U8/INIT.C` l.395-442); it refuses only when the Avatar is dead (and
   with the can't-save flag). ScummVM refuses while the Avatar is in stasis or a prevent-save gump or
   process is up (`canSaveGameStateCurrently` l.1162-1184). Both save the clock, processes and timers;
   only DOS saves the RNG seed.
6. **ScummVM cannot load DOS saves.** `filesys/u8_save_file.cpp` reads the format, but only
   `U8Game::startGame` uses it, to take NONFIXED, ITEMCACH and NPCDATA from `U8SAVE.000`;
   `AVATAR.DAT` is never read, so the shipped seed is lost.

## Where ScummVM fixes an original bug

These follow what the original code evidently meant rather than what it does. If the port wants
them, the U6 pattern applies to the engine's: a fix flag, off by default, so the DOS build stays
byte-identical (`docs/FIXES.md`). The faults in the game's data are for a mod.

In the engine:
* **Undead damage doubling:** the original's `damage * 2;` (`ITEM/ITEM.C` l.1701-1702) has no
  assignment; ScummVM doubles. Holy and undead-slaying weapons work as their flags suggest only in
  ScummVM, and in the port with `--enhance undead-damage`.
* **List index past the end and heap exhaustion:** ScummVM kills the offending process with a
  warning instead of halting the game (`execProcess` l.2005-2010), and its heap has no 20,000-byte
  limit.

In the data:
* **German sorcery candle string** (class 0x7C): ScummVM changes "Irgendetwas stimmt nicht!" to end
  in "." so a later string compare succeeds; the original fails (Pentagram bug 196;
  `uc_machine.cpp` l.310-316).
* **Ancient Ones scene started twice:** when class 0x48B calls `setAvatarInStasis` (0xD0), ScummVM
  sets global flag 0 (`startedConvo`) early so two eggs cannot start the scene twice
  (`uc_machine.cpp` l.404-412).
* **Map tiles:** ground that is missing or at a wrong height, so that the Avatar falls through: maps 5, 7, 21
  and 62 (and water at a wrong height on map 49). Not all of ScummVM's tiles for map 62, nor its one for map 50,
  answer a fault that shows in the original.
* **Moss curtains** (shapes 459 to 464, the catacombs): all solid but 461, so `Item::canReach` finds them in the
  way of the bodies in the niches behind. ScummVM clears the flag.

No fault of the original: **the Guardian**. `I_bark` creates him if he is not there (`item.cpp` l.3059); the
original's `Item::bark` handles his number, 666, itself.

## Checked and matching

* **Combat:** weapon table (all 15 rows) and armour values (`U8/WPNCACHE.C`, `U8/ARMORDAT.C` =
  `u8weapons.ini`, `u8armour.ini`); 28 of 31 monster rows; monster HP, dex and alignment rolls
  (`ITEM/NPC.C` l.731-746 = `actor.cpp` l.132-160); weapon damage `str/5 + base + 0..mod`, unarmed
  `1 + 0..str/2`, monster min..max; defence filter, magic immunity and pierce halving condition;
  armour AC×3, blocking −str/5, fire halves, stunned halves, cap 100, pierce and Slayer skip armour;
  withstand death; feign death fooling undead and demons; monster recovery `(25−dex)*3`; block
  re-raise sounds; skeleton is the only reviver and fire stops it; ghost skull cap and the map-54
  ghoul rule; Grant Peace on a living target (1 in 10).
* **Statistics:** max HP 2×STR and mana 2×INT; stat cap 25 and the 650-point threshold; swing +1 to 2
  STR and +2 to 3 DEX, climbing +h STR and +2h DEX; `FeedAvatar` heal formula; hunger has no effect in
  either.
* **Usecode machine:** operand decoding; 16/32-bit arithmetic, division by zero (0), truncation;
  signed comparisons and arithmetic shifts; frame layout; 0x54 operand order; 0x77/0x78; list
  append, union, membership, copies, iteration; flag reads (ScummVM's 4096 bits cover the highest
  flag, 0x251); event arguments for the events that read them; the overload mask equals the entry
  table; unk-egg class = quality + 0x47F; loop-script results (shipped scripts only use `= & + <`
  and friends on small values). Unimplemented ScummVM opcodes 0x10, 0x13, 0x18, 0x27, 0x55, 0x56,
  0x68, 0x6A never appear in shipped usecode.
* **Intrinsics:** table order 0 to 255; getQ/setQ, getQuality, getFamily, typeflag bits 0 to 63,
  status bits, footpad flip, egg ranges, isDead, destroy refusing the Avatar, AvatarStoleSomething,
  setImmortal, numToStr, getName, ask, getNumProcesses/resetRef, igniteChaos, setInCombat order,
  time-of-day at 30 ticks/s and 27,000 ticks per game hour.
* **Movement:** `Item::fall` conditions and gravity 4; hurl adds speed; walking off an edge; fall
  damage type 0x180 and SFX 51; climb heights; running jump after a run; run only after walk;
  mouse reference point (160,114); air-walk jump; careful step balance; missile vertical speed;
  throw speed `64 − weight + STR` and range about speed²/2; weapon reach 32×range; Advance in combat.
* **Items:** weight and volume formulas; carry limit 40×STR; container cycle checks; stack cap 666;
  glob expansion; egg range nibbles and box; teleport destination search; hourly scheduler; no
  schedule pass on load; FAST_ONLY items destroyed on leaving the fast area; TYPEFLAG layout; reach
  128 for pick-up and use; keys B, K, R (recursive search for 534, 79, 833), Z, I, C, Esc, Backspace.
* **Timing:** 30 ticks a second and 15 real minutes per game hour; `Wait` vs `DelayProcess` length.
* **Loot:** sorcerer wand (80%, 40% charged, 3 to 6 charges, spells 1 to 4) and rod (60%, 20%
  charged, spells 1 to 7).

## ScummVM gameplay enhancements

Things ScummVM adds on purpose that the original does not have, for study as port options. Several
that look new are in the original already: the B (bedroll), K (keyring) and R (recall) keys, jump to
the mouse target, and hackmover (the original cheat window's H).

| Enhancement | Where | Default, toggle | Port effort |
|---|---|---|---|
| Keyboard and joystick movement (arrows/keypad move, Shift run, Ctrl careful step, Space jump) | `metaengine.cpp` l.48-72; `avatar_mover_process.cpp` `onActionDown` l.226-290; `u8_avatar_mover_process.cpp` `handleNormalMode` l.563-617 | on; keymap | Medium: a new input path in the World handler, and recordings must capture it |
| Ledge grab with keyboard keys (no right button needed) | `avatar_gravity_process.cpp` l.46 | on | Easy, but ScummVM's version also changes reach; see movement 5 |
| Jump from a walk (DOS only from standing or running) | `u8_avatar_mover_process.cpp` l.465-499 | on | Easy |
| Middle-click walk to a point with the pathfinder | `gumps/game_map_gump.cpp` `onMouseClick` l.315-333 | on | Easy if the original `PathFinder` can drive the Avatar |
| Double right-click on the Avatar toggles combat | `u8_avatar_mover_process.cpp` l.445-458 | on | Easy |
| Configurable walk/run cursor zones (`walk_threshold` 50, `run_threshold` 160) | `kernel/mouse.cpp` l.63-67 | larger run zone than DOS; config keys | Easy |
| Option to turn off targeted jumps (`targetedjump`) | `games/u8_game.cpp` l.54 | on (DOS behaviour) | Trivial |
| No running off ledges without a balance step | `u8_avatar_mover_process.cpp` l.698-708 | always | Easy (safer walking) |
| A* path finding for NPCs | `world/actors/pathfinder.cpp` | always | Large; changes AI and makes it CPU-speed dependent |
| Item highlight while H is held | `ultima8.cpp` l.1071, 1134 | on; key H | Easy (draw only) |
| Minimap (M) | `ultima8.cpp` l.942-953 | on; key M | Medium (presentation) |
| Save anywhere, quick save F1, auto-resume last save (`lastSave`), original-style menu (`originalsaveload`) | `metaengine.cpp` l.43-45; `ultima8.cpp` l.600, 900-909; `gumps/u8_save_gump.cpp` l.309 | on | Quick save easy; save in stasis needs care |
| Pause while reading or dragging | `gumps/modal_gump.cpp` l.51; `kernel/mouse.cpp` l.435 | always | Easy, but changes timing: keep it optional and off in recordings |
| Barrels and chests in the backpack, barrel weight 300 | `world/container.cpp` l.101-114, 229 | always (TODO says it should be off) | Trivial; should be an option |
| Cheats without the weekday code: `cheat` makes `AvatarCanCheat` true, and also ends the opening stasis early | `ultima8.cpp` l.1450, 1744-1747 | off; "Enable cheats" | Trivial (set `avatar.canCheat`) |
| Debugger cheats: `Cheat::maxstats`, `heal`, `toggleInvincibility`, `items`, `equip`, teleport to map/egg or x,y,z, `mark`/`recall` | `misc/debugger.cpp` l.87-112, 349-635, 990-1060 | need `cheat` | Easy each, as a debug console |
| QuickAvatarMover: no-clip and ascend/descend keys | `metaengine.cpp` l.104-108; `ultima8.cpp` l.1109-1113 | off; needs `cheat` | Medium |
| Footstep sounds | `actor_anim_process.cpp` l.456 | on; `footsteps` | Easy (sound only) |
| Combat idle "threat" animations instead of 1 attack in 5 | `combat_process.cpp` l.103-121 | always | Easy, but weakens monsters |
| Fixed RNG seed (`random_seed`), frame limit/skip, interpolation, frame-by-frame debug | `common/random.cpp`; `ultima8.cpp` l.583-586, 1082-1097, 1447-1449 | config | The port has its own replay determinism already |
| Bridge slope correction for shapes 675 to 681 | `animation_tracker.cpp` l.301-330 | always | Study first; no counterpart in the decomp |

None of ScummVM's options changes the combat rules; the combat differences above are all
unconditional.

## Not covered

* `MOTCHECK.ASM`/`COLLIDE.ASM` traced only for the floor gap: water, damaging surfaces and roofs
  were not compared line by line with `sweepTest`.
* The original's priority layers (intro, flics, credits), linear process queues and AND/OR
  dependencies, process table limits.
* Avatar combat input (two queued swings, swing toggler), block hold, retreat; pathfinder use by the
  combat brain; mana costs, potions and spell damage other than Grant Peace and FIRESPEL.
* Animation flag 0x40 (repeat at end; Avatar hang and shape 824), not implemented in ScummVM.
* The identity of shapes 860, 861, 191, 192, 315 and 316; Malchir's HP in the DAEMSCEN scene.
* Grave and plaque details, book page turns, container gumps closing on distance, sprites.
* Earthquake camera jitter, head-shake idle and container drop positions: seen, not compared.
* Usecode in languages other than English; values left in AX by `void` intrinsics beyond `ask`.

## Reproducing, and reporting upstream

To get the sources:

    git clone --filter=blob:none --sparse https://github.com/scummvm/scummvm
    git -C scummvm sparse-checkout set engines/ultima/ultima8 devtools/create_ultima8

The usecode figures came from a small throwaway disassembler of `EUSECODE.FLX`, and the egg
figures from reading `FIXED.DAT`; neither script is in the repository yet.

These findings were made with AI assistance. ScummVM's `AI-GUIDELINES.md` asks that AI help be
disclosed in pull requests, that commits, pull requests and their messages be written by people,
and that AI never be an author of submitted code. An issue or fix sent upstream should be written
by the person sending it, from the evidence here, and say that AI helped. The clearest candidates
for upstream reports are `getRange`, `setInt`, the to-hit roll, monster egg chance and count, the
inline-spawn locals, the double fall damage and `collideMove`'s force.

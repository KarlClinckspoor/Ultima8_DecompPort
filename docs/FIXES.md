# Fixes for the original engine's bugs

The port plays as DOS Ultima VIII 2.13 does, bugs included. A bug of the original engine can be put right by a
fix, off unless asked for:

```sh
u8port --enhance list            # what there is
u8port --enhance undead-damage   # turn one on; "fixes" is all of them
u8port --no-enhance fixes        # turn them off again
```

A run with a window remembers the choice for the next one. A hidden run has only what its command line says.

| Fix | The bug | With the fix |
| --- | --- | --- |
| `undead-damage` | `Item::receiveHit` (`source/ITEM/ITEM.C`) has `damage * 2;` where a weapon that hurts the undead strikes one of them: the double is worked out and thrown away | The damage is doubled. A slayer's kill stays 255, the number the armour's test knows it by |

## What belongs here

Only bugs of the engine, the program's own code. Faults in the game's data (maps, shape flags, usecode, texts)
and changes of balance belong in a mod (`.u8mod`, made with u8edit; examples in `ultima8-portable/editor/mods`), which
works in DOS too. The settings screen's "Mods, in u8edit" (F11, Fixes) opens the list of those. Comforts that are not fixes, such as a longer reach, are in `docs/ENHANCEMENTS.md`.
`docs/SCUMMVM_DEVIATIONS.md` lists the faults of both kinds that ScummVM mends.

## How it works

- The table is `port/fixtab.c`, its order the enum in `port/fixes.h`; Exhume's registry (`sys/enhance.h`) does the
  names, the settings file and the recordings. The game's code tests a fix with `ENHANCED(FIX_...)`, inside
  `#ifndef __TURBOC__`, so the DOS build is the same bytes.
- A recording made with a fix on names it, and `--replay` turns on what the recording names, so `--enhance` is
  refused with it. The recordings of `tests/replay` name none.
- Saved games do not hold the choice and keep DOS's format.

## Credit

Pentagram's authors, whose engine is now ScummVM's Ultima VIII one, found the bug. Their code is under the GPL and
none of it is here: the fix is made from the decompiled source.

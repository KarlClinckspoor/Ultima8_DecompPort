# Enhancements

What the port adds for comfort, beyond the original engine. Each is a choice of the player's, in the settings screen
(F11, Enhancements) or on the command line. The original engine's bugs are in `docs/FIXES.md`. Changes of the
game's data or balance are mods (`ultima8-portable/editor/mods`).

## Reach

How far away the Avatar can use, open, take and put down things. The original's is 128 units; the setting is that
times 1 to 3, in steps of a quarter, and **2 unless you change it**.

```
u8port --reach 1.5      # kept for the next start
u8port --reach 1        # the original's
```

In the settings screen it is a percentage, 100 to 300, and applies at once.

- What is in the way still is: a clear line from the Avatar to the thing is needed, as before.
- It is the same for the scripts that ask whether a thing is in reach (keys, the key ring, torches, the trowel, a dagger).
- A thing dropped within reach is put down, and farther away it is thrown. So a longer reach makes the shortest
  throw longer too.
- Characters are talked to from any distance, as in the original.

**A hidden run, a recording and a replay have the original's reach**, so that they can be compared with DOS.
`--reach` works with `--hidden`, but is refused with `--record` and `--replay`.

It is `port/reach.c`. The game's code asks it in `Item::canReach` (`source/ITEM/ITEM.C`) and twice in
`source/U8/WORLD.C`, outside `__TURBOC__`, so the DOS build is the same.

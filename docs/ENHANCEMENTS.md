# Enhancements

What the port adds for comfort, beyond the original engine. Each is a choice of the player's, in the settings screen
(F11, Enhancements) or on the command line. The original engine's bugs are in `docs/FIXES.md`. Changes of the
game's data or balance are mods (`ultima8-portable/editor/mods`; F11, Fixes, "Mods, in u8edit" opens their list).
The game's own cheats are in `docs/CHEATS.md`, and recording a session in `docs/RECORDING.md`.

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

## The leap of faith on the move

At Windy Point, once Stellos has allowed it, the Avatar walks on air when he jumps off the ledge. In the original that is
only so when he jumps from standing: both buttons do nothing while he walks, and make the ordinary running leap while he
runs. With this setting they are the leap of faith then too, and it starts at once. It is **on unless you change it**.

```
u8port --moving-leap off    # the original's; kept for the next start
u8port --moving-leap on
```

In the settings screen it is "Leap of faith on the move", and applies at once.

- It is only so where the game has let him walk on air, which is that ledge. Every other jump is as it was.
- The leap is as long as before (976 units), which crosses from anywhere on the ledge.
- Pressed in the last step before the edge, or with the pointer close to him, it does not help.

As with the reach, a hidden run, a recording and a replay have the original's, and `--moving-leap on` is refused with
`--record` and `--replay`. It is `port/moveleap.c`, asked in `leapOnTheMove` (`source/U8/WORLD.C`), outside
`__TURBOC__`, so the DOS build is the same.

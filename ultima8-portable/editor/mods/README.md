# Example mods

Seven small mods made with u8edit, to use or to learn from. Put on any of them, in any order, in a copy of the
game in any language. Mod > Mods That Come with It lists them to tick (in the port: F11, Fixes, "Mods, in u8edit"); Mod > Apply a Mod takes several files at once, and so does the command line:

```sh
u8edit --data COPY --apply-mod no-spitter-fire.u8mod --apply-mod no-stalactites.u8mod
```

Work on a copy of the game's folder, and **start a new game**: saved games remember places in the usecode, which
these change. (`easier-pentacle` alone moves nothing, and goes with a game begun before it.)

| File | What it does | How |
| --- | --- | --- |
| `no-spitter-fire` | Fire spitters throw no fire | class 795 no longer starts its loop |
| `no-stalactites` | Stalactites do not fall | class 1181's `hatch` returns at once |
| `no-crumbling-floors-over-lava` | Floors over lava hold. Trapdoors over anything else still open: some lead somewhere | class 525's `gotHit` looks for lava (shape 409) near it |
| `no-sinking-stones` | Stepping stones stay up, in water and in lava | class 527 no longer starts its loop; class 755's `release` no longer sinks it |
| `no-disappearing-platforms` | Floating platforms that come and go stay. Those a lever calls up still wait for it | class 745 no longer starts its loop; class 687's ends once the platform is there |
| `easier-pentacle` | Candles and reagents may lie further from their places on a pentacle: a candle 48 units from its spot instead of 24, a reagent 64 from its candle instead of 48. No candle can count for two spots | one number in class 1409, five in class 124 |
| `map-and-script-fixes` | Faults in the game's data: 28 floor tiles missing or at the wrong height (maps 5, 7, 21, 49, 62), moss curtains in the way of what is behind them, the Ancient Ones' talk that could start twice, and in the German game the pentagram's failed spells | fixed items, `TYPEFLAG.DAT`, classes 1163 and 124 |

A mod file has only what it changes, and hashes of the code around it to find its place by. It is no use without
your own copy of the game. The format is in `../src/data/modfile.h`, and `../README.md` (Mods) says how mods are
put together.

The faults of the last one were found by the Pentagram and ScummVM projects. None of their code is here: the
changes were made anew in the editor.

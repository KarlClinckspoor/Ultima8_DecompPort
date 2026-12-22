# The live view

u8edit can show a running game on its map. It listens on 127.0.0.1 and starts `u8port --link PORT`, with a
one-time token in `U8PORT_LINK_TOKEN`; the port connects. The channel is Exhume's (`runtime/port/sys/link.c`,
its docs/port.md, "A link to an editor"): it never makes the game wait.

From the port, frames of a 4-byte length (low byte first), a letter and the payload:

| Kind | Payload |
| --- | --- |
| `T` | the token, always first |
| `H` | lines: `version 1`, `game u8`, `mode play`, `record` or `replay`, `data FOLDER`, `home FOLDER` |
| `W` | 15 times a second at most: `map x y z`, the camera's `x y z`, seconds played, 1 if the player has control |
| `S` | 4 times a second at most, when asked for: the two records of `ITEMCACH.DAT` as they are in memory, then the 1024 bytes of flags |
| `A` | an answer: `done goto`, or `refused` and why |
| `B` | nothing; every second, also in menus |

To the port, lines: `state 1` or `state 0`; `goto MAP X Y Z` (the cheat menu's teleport); `quit`. `goto` and
`quit` are refused while recording or replaying.

The port's side is `port/live.c` and `port/livestate.cpp`, called once a pass of the main loop from
`port/spanker.cpp`. It only reads, so a replay is the same with an editor watching:
`python3 tools/livecheck.py --data GAME` checks that, and `goto` in a new game. The editor's side is
`LiveLink` (`editor/src/ui/livelink.cpp`), tested by `liveLink` and, with `U8_PORT` and `U8_REPLAY` set, `liveGame`.

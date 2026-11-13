# World family: findings (W9b)

Routines: COLLIDE, AREAFIND, MOTCHECK, DLASM, CACHENOD (40 public names: 39 routines and the
data word `CacheNodePtr::memBase`). Every routine has a target in `targets.toml`
(`# ---- world family`); `TARGETS.md` has the table.

**No difference between the DOS routines and the port was found.** Each target ran at least
20 000 cases (Collision 60 000), with every instruction of each routine executed (`--coverage`).
That the targets can fail is proven by `selftest_world.py` (a patched instruction per module,
and the call-stub checks).

What follows are the places where the two sides do different things that the targets do not
report as differences, each with the reason, so that nothing is hidden: one deliberate,
documented port difference that the target compares by meaning (W-1), and the input domains
the targets keep to (W-2 to W-5), each outside what the game reaches.

## W-1: `CacheNodePtr::shiftUpAsm` stores the handle into DGROUP, not into the handle table

- Routine: `CACHENOD.ASM` `CacheNodePtr::shiftUpAsm(long)`, `0022:0588`.
- DOS: for a node whose handle is below FFFDh it runs
  `xor edi, edi; mov di, 2A40h; mov es:[edi + eax*4], ecx` with ES = DGROUP, EAX = the handle,
  ECX = the new offset + 1Dh: it writes DGROUP:2A40h + handle * 4. DGROUP:2A40h is
  `CacheHandler::handles` (U8.MAP), the far *pointer* to the handle table, not the table: for
  handle 0 it overwrites the pointer itself, for the others the DGROUP data after it (from
  handle 23C8h the address is past DGROUP's end: #GP on the real machine).
- Port (`game/xcache/cachenod.cpp`, `shiftUpAsm`):
  `if (handle < NO_HANDLE) CacheHandler::handles[handle] = to + NODE_HEADER;` writes the
  table, as `CACHE.C`'s own `shiftUp` does; the port's comment above the function says so.
- Effect on the game: none. `shiftUpAsm` is `idle` in U8.MAP (never called), and the port's
  comment says nothing calls it; `CACHE.C` uses its own `shiftUp`.
- How the target (`CN_shiftUpAsm`) treats it: the DOS global `handles` is declared at
  `CacheHandler::handles` (256 bytes from 2A40h) and its port counterpart is the host table
  `fz_handles` that the glue's `CacheHandler::handles` points at (`glue_cachenod.cpp`). Both
  start from U8.EXE's bytes there; what is compared is the value stored at handle * 4 from
  each base, the one thing the two sides mean to agree on. Handles are drawn from 0..63 and
  FFFDh..FFFFh; a larger handle would make DOS write over other DGROUP data (the stray-write
  check would report it). This is a written model of the difference, not an exclusion: another
  value, another index, or a store one side makes and the other does not, fails.
- Proposed fix: none in the port (its behaviour is the intended one). Reproducing DOS exactly
  would mean the port overwriting its own `handles` pointer.

## W-2: Collision on 16-bit offsets that wrap (modelled with a mirrored segment)

- Routine: `COLLIDE.ASM` `Collision`, `0041:00F0`; port `game/u8/collide.cpp`.
- DOS addresses the frame with 16-bit offsets in its segment (`bx = row*2 + 10 + si`,
  `si = [bx] + bx`, `lodsb`), which wrap at 64K; the port uses host pointers
  (`SkipFrameRowEntry`, `SkipFrameRowData`, `si++`), which do not.
- They part only for a row number that is negative as a 16-bit value but passes the row test
  (sfYOff + (y - originY) above 32767: `jl` after the add tests the true sum, the compare takes
  the 16-bit one; the port reproduces both tests), or for a frame straddling its segment's
  end. Real frames have small hot spots and the point comes from screen or gump coordinates;
  the game reaches neither.
- How the target treats it: the port is handed a pointer into eight copies of the 64K segment
  end to end (`glue_collide.cpp`), so where DOS wraps the port reads the same bytes. That
  compares the routine's arithmetic on those inputs (the same on both sides); it does not
  claim the port would read the same memory in the game for such inputs (it would read past
  the frame).

## W-3: Collision columns within 510 of 32767 (outside the domain)

- The walk adds a skip and a run (up to 255 each) to its 16-bit column before each compare.
  With the column within 510 of 32767 inside the frame's width, the column can wrap negative
  and the walk goes on until it lands exactly on the column: on DOS a possible hang (seen:
  frame width 32767, column 32766, "did not return within 5 s"), in the port the same loop on
  `int16_t cx` (`-fwrapv`) running off its memory. Both do the same arithmetic; neither result
  can be compared, so the generator moves such a point 1000 to the left. Only frames over
  32000 pixels wide have such columns; the game's are at most a screen wide.

## W-4: Item numbers below MAX_ITEMS (AREAFIND, MOTCHECK, DLASM)

- DOS indexes ItemData's word arrays with the item number doubled in 16 bits (`add si, si`,
  `shl ax, 1`), which wraps at 8000h; the port indexes `uint16_t` arrays with the number. The
  game numbers items below MAX_ITEMS (9216), so the targets keep to that and give both sides
  arrays of MAX_ITEMS entries. Types likewise stay below NUM_TYPES (2048) (`shl ax, 3` wraps at
  2000h).

## W-5: MotionTracker::check passes four bytes of the TypeFlag to its callees

- DOS copies only the first four bytes of the item's typeflag record to its stack
  (`mov eax, es:[bx]; mov [bp-30h], eax`) and passes `ss:bp-30h` as the `TypeFlag &` to
  `CollisionBuffer::surfaceFlags` and `volumeFlags`; bytes 4..7 of that "record" are other
  locals (`moveZ` at bp-2Ch, ...). The port passes a full 8-byte copy. `colbuf.cpp` reads
  only the first word (sea, land; solid, damaging, roof), as `motcheck.cpp`'s comment says: no
  visible effect. The target's stubs compare the first four bytes (`deref:4`).

## Not covered, and why a difference could still hide

- Callees are stubs: AREAFIND's `gotoNextList`, `meetsSearchCriteria` and the other finder
  classes' `inArea`; MOTCHECK's `surfaceFlags`, `volumeFlags`, `collision`; DLASM's `draw(n)`,
  `sort(n, other)`, `trace` and the nodes' `draw()`. They are C++ on both sides and not
  compared here; what is compared is that each routine calls them in the same order with the
  same arguments and does the same with what they return and change.
- `AreaItemFinder::callInArea` (the port's stand-in for the DOS virtual call) lives in
  `itemfind.cpp`, which is not linked; the glue carries a copy. A later change to the real one
  would not be seen.
- DLASM's structures are generated consistent (queues and edge lists well formed and finite);
  a cycle in a queue would make both sides loop for ever, so none is generated.
- CACHENOD's block is 192K, not the game's size; the routines have no branch on the size, and
  offsets past 64K and headers straddling 64K boundaries are reached.

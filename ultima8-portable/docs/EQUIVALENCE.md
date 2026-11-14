# DOS equivalence: the contracts

Revision 1, 2026-11-12. Owned by the orchestrator; workers build against it and do not change it.
If a contract is wrong, stop and report: a silent fix on one side makes both sides disagree.

The aim: one recording, made by the port, replayed by the port and by a replay build of the DOS
program, with equal state at every checkpoint. This file fixes what "recording", "the same
place", "state" and "checkpoint" mean, so the two sides can be built apart.

Rows marked **[read]** were confirmed by reading both statements. Rows marked **[W1]** name the
port side exactly and the DOS side by rule; W1 confirms the DOS statement and reports it.

## 0. Reference executable and gates

- The reference is the **GOG release**: `U8.EXE` 2.13, 935 440 bytes, build stamp
  `Nov 18 1995 10:28:46`, no debug data. `source/` builds the boxed 2.12; the two share every byte
  of code and data except that stamp and the version string (9 bytes of one data segment).
- **G1** is `python build.py --release gog --original <GOG U8.EXE>` printing `GATE PASS`
  (exit 0): every part of the image identical; the debug part is not compared, since GOG's file
  has none. `--release gog` gives the build copy of `MAIN.C` the 2.13 string and clock; `source/`
  itself stays 2.12.
- **G1 is also whole-file** (revision 1.2): the built `U8.EXE` must be byte-identical to the
  baseline build (`baseline` in `paths.toml`: `equiv/main` built before the wave 1 hooks), debug
  data included. The GOG file has no debug data, so `GATE PASS` alone lets line-number records
  drift; W1's first version did exactly that. Rule that follows: in a module whose flags line has
  `-y` (C) or `/zd` (assembly), a hook or include may not add a physical line.
- **G4** is `python build.py --replay --release gog`, which writes `out/U8RP.EXE`.
- Paths: `tools/dos/paths.toml` (untracked). Python: `uv venv && uv pip install -r
  tools/requirements.txt`, then `uv run python ...`.

## 1. Stream contract

The recording is the port's `SESSION.U8R`, unchanged in framing (`platform/matoya/record.c`).
It is **one ordered stream of operations**, not one stream per kind: the order in which the
game took things is part of the recording.

Header: text lines, LF or CRLF. `U8REC 1`, then `key=value` lines, then `end`. Keys the DOS
side uses: `quantum` (microseconds per clock step, 1000), `music` (`r`, `a` or `-`), `arg`
(one game argument each, in order), `rp` (see 1.3). Others are ignored.

Body: operations. Each is one byte (the kind), an unsigned LEB128 count of **idle pumps**
before it (pumps with no clock step and no events), then its own numbers, all unsigned LEB128
unless said otherwise.

| Kind | Name | Numbers | Consumed by |
| --- | --- | --- | --- |
| 1 | PUMP | step | one pump: the clock moves on by `step` quanta |
| 2 | EVENTS | step, count, then `count` events | one pump, which also takes these events |
| 3 | VALUE | tag, value (32 bits) | one value read with that tag |
| 4 | CHECK | game milliseconds, then 8 bytes of digest, low first | one checkpoint |
| 5 | END | exit code, zigzag | the end of the session |

An event is one byte, `kind | 0x80 if pressed`, then: kind 0 KEY: key, modifiers; kind 1 MOVE:
x, y (each the 16-bit value as unsigned); kind 2 BUTTON: number (1 left, 2 right); kind 3
FOCUS_LOST: nothing. Key and modifier numbers are libmatoya's (`MTY_Key`: set 1 scan code,
`0x100` for E0-prefixed keys; `MTY_Mod`).

### 1.1 Reading rules (both builds, identical)

1. A **pump** first counts down the pending operation's idle count; while it is above zero the
   pump is empty (step 0, no events). At zero the pending operation must be PUMP or EVENTS; it
   is consumed. Anything else is a divergence ("the game took input where the recording has X").
2. A **value read** with tag `t` requires idle count zero and a pending VALUE with tag `t`.
3. A **checkpoint** requires idle count zero and a pending CHECK. The port also compares the
   8-byte digest; the DOS build ignores those 8 bytes (it writes `STATE.OUT` instead).
4. END or the end of the file at a pump ends the replay.

### 1.2 Value tags

| Tag | Name | Value | Read when |
| --- | --- | --- | --- |
| 1 | FILE_TIME | DOS date (high word) and time (low word) of last change; 0 when the file is missing | once per `plat_file_time`, per `plat_file_handle_time`, and per entry a directory listing returns |
| 2 | DISK_FREE | free bytes, capped at 0x7FFFFFFF | once per `plat_disk_free` |
| 3 | DAY_OF_WEEK | 0 Sunday to 6 | once per `plat_day_of_week` |
| 4 | TIME_NOW | seconds since 1970 | once per `plat_time_now` (only `randomize()` uses it) |
| 5 | MUSIC_READ | a value the game read back from the XMI driver, as 32 bits | once per call, from `Music` (`amusic.cpp`), whose return value the game uses, of `XMI_sequence_status`, `XMI_measure_count`, `XMI_branch_index`, `XMI_register_sequence` (revision 1.2: status alone did not cover the game's music decisions). Both builds still make the real call, then use the recorded value |

### 1.3 Additions for the DOS side

- **Music read-back (tag 5, new).** The port's sequencer (`xmidi.cpp`) and DOS's `AILXMI.DLL` are
  different programs, so the sequence status the game reads back is recorded, as Exhume records
  every driver read-back. The port records tag 5 only when it writes the header line `rp=2`,
  and consumes it in replay only when the recording has that line; recordings without it replay
  in the port as before (G3 on old recordings is unchanged) and are **not** valid DOS sessions.
- **Digitised sound needs no stream.** `plat_pcm_pending` is already a function of the game
  clock alone (`audio.c`, `game_pcm_drain`): `pending` falls by `rate * elapsed` with the
  remainder carried, and is 0 after `plat_pcm_start`. The DOS replay build answers
  `DAC_AreYouHungry` and the DMA position from the same model and never asks the card.
- **OPL status reads** (`plat_opl_read`) come from timers on the platform clock; the DOS replay
  build does not load the real driver for music decisions (tag 5 covers them). W10 compares
  the actual register writes separately.

### 1.4 What a pump does (the platform model both builds implement)

`plat_pump` in `events.c` is the definition. In order:

1. If a pump is already running (a handler pumped), return.
2. Checkpoint if due (section 5).
3. Read the step and events (1.1). `game_us += step * quantum`.
4. For each event, in order (`handle()`):
   - KEY: `modifiers = bios_modifiers(mod)` (1 right shift, 2 left shift, 4 ctrl, 8 alt). If
     pressed, `word = keys_bios_word(key, mod)`; if nonzero and the 64-entry key buffer is not
     full, append it.
   - MOVE: clamp to the mouse bounds; if the position changed, store it and call the mouse
     handler with `PLAT_MOUSE_MOVED`.
   - BUTTON: if the state changes, flip the bit and call the handler with the matching
     left/right down/up mask.
   - FOCUS_LOST: `modifiers = 0`.
5. `run_pit()`: with `now = game_us - clock_start`, if a handler is set, clamp `pit_next` to at
   most 8 periods behind `now`, then while `now >= pit_next` and fewer than 8 calls were made:
   `pit_next += period`; call the handler.

`plat_pit_set(fn, period)`: stores them (either zero stops it); if the timer was not running,
`pit_next = now + period`. `plat_ticks = (game_us - start) * 60 / 1000000`;
`plat_milliseconds = (game_us - start) / 1000`. The mouse is 640 by 200 with bounds as int 33h
functions 7 and 8 set them. `keys_bios_word` and the key buffer rules (`plat_key_available`,
`plat_key_get`, `plat_key_bios`) are as written in `events.c`; the DOS recorder carries a
16-bit C copy of those functions, and W2 adds a test that both give the same word for every
(key, modifier) pair.

## 2. Pump-site table

Every place the port pumps, and the DOS statement it stands at. `plat_yield` is one pump. In
the DOS replay build the pump is `rp_pump()`; nothing else in that build advances the clock,
delivers input or runs the real-time executor (section 3.3).

| Id | Port site | What the port does | DOS site | DOS statement the hook sits at | |
| --- | --- | --- | --- | --- | --- |
| P1 | `kernel.cpp` `Kernel::doProcesses`, line 187 | `plat_pump()` after each process slot, before the `interruptPending` test | `KERNEL.C` `Kernel::doProcesses` | `RP_PUMP();` on its own line immediately before `if (interruptPending && realTimeEnabled) {` (in place since the spike) | [read] |
| P2 | `kernel.cpp` `Kernel::execute`, line 1451 | `plat_yield()` as the body of `while (theCurrentTick + ticks > systemTimer->ticks)` | `KERNEL.C` `Kernel::execute` | the empty body `;` of the same `while` becomes `RP_YIELD();` | [read] |
| P3 | `systimer.cpp` `SystemTimer::wait`, line 55 | `plat_yield()` as the body of `while (start + count > ticks)` | `SYSTIMER.C` `SystemTimer::wait` | the empty body `;` becomes `RP_YIELD();` | [read] |
| P4 | `dispatch.cpp` `Dispatcher::getNextRecordedEvent`, line 516 | `plat_yield()` as the body of `while (atimer->getTicks() < ticks)` | `DISPATCH.C`, same function, line 508 | the empty body `;` becomes `RP_YIELD();` | [read] |
| P5 | `u8port.cpp` `u8_delay`, line 381 | `until = ms_now + n; while ((long)(until - ms_now) > 0) plat_yield();` | every call of `delay(n)` | `delay` is `rp_delay` under `REPLAY`, with that loop | [W1] lists the calls |
| P6 | `events.c` `plat_key_available`, line 259 | one pump **only if** no key is buffered and no scan code is pending | `kbhit()` calls; `keyWaiting()` in `DISPATCH.C` (int 16h, AH=1) | `kbhit` is `rp_kbhit`; `keyWaiting`'s body is `RP_KEY_WAITING` | [read] for `keyWaiting`, [W1] lists `kbhit` |
| P7 | `events.c` `plat_key_get` line 268 and `plat_key_bios` line 289 | `while (!plat_key_available()) plat_yield();` (so two pumps per turn of the loop: one in `available`, one in `yield`) | `getch()`, `gets()` calls; int 16h AH=0 in `Dispatcher::poll` (`DISPATCH.C` line 204) and `congetkey` (`MISC/CBIOS`) | `getch`/`gets` are `rp_getch`/`rp_gets` (as `u8_getch`/`u8_gets` in `u8port.cpp`); the int 16h reads are `RP_KEY_BIOS` | [read] for `poll`, [W1] the rest |

No other pump exists in `game/` (`grep plat_pump|plat_yield`): `plat_video_wait_retrace` pumps
but the game does not call it. The DOS retrace waits and port-I/O delays take time but read
nothing the game branches on; they stay as they are and get no hook.

Rule for anything W1 or W3 finds that is not in this table (a busy-wait in DOS on a counter
that only an interrupt moves): it would hang the replay build. Report it; the orchestrator adds
a row and the port gets the matching pump. Do not add a hook on one side only.

## 3. Hook list

`source/U8/RPHOOK.H`. Without `REPLAY` each macro is exactly the original tokens, or the site
is an `#ifdef REPLAY` / `#else` (original lines, untouched) / `#endif` block where the original
is inline assembly. `tools/dos/hooksites.py` (W1) lists every site from the source and must
print this table.

### 3.1 Pumps

| Macro | Retail tokens | Replay | Sites |
| --- | --- | --- | --- |
| `RP_PUMP()` | nothing (the statement is `;`) | `rp_pump()` | P1 |
| `RP_YIELD()` | nothing | `rp_pump()` | P2, P3, P4 |

### 3.2 Input and values

| Hook | Retail | Replay | DOS sites | Port counterpart | Stream |
| --- | --- | --- | --- | --- | --- |
| `kbhit`, `getch`, `gets`, `delay` | the Borland library functions (no macro defined) | `#define` to `rp_kbhit`, `rp_getch`, `rp_gets`, `rp_delay` | every call in `source/` ([W1]; e.g. `ANIM.C` 44-46, `ITEMCACH.C` 1353, `DEBUGUMP.C` 343, 384) | `u8port.h` defines the same four names to `u8_*` | pumps (P5-P7) |
| `RP_KEY_WAITING` | `asm mov ah, 1` / `asm int 16h` / `asm jnz done` / `asm xor ax, ax` | `return rp_key_available();` | `DISPATCH.C` `keyWaiting` | `plat_key_available` | pump (P6) |
| `RP_KEY_BIOS` | `asm xor ah, ah` / `asm int 16h` (result in AX) | `_AX = rp_key_bios();` | `DISPATCH.C` `Dispatcher::poll`; `MISC/CBIOS` `congetkey` | `plat_key_bios` | pumps (P7) |
| `RP_SHIFT` | `_AH = 2; geninterrupt(0x16);` (result in AL) | `_AL = rp_key_modifiers();` | `ANIM.C` `handleTracker` (583); `EVENT/CMSELECT.C` (64) | `plat_key_modifiers` (`anim.cpp` 585, `cmselect.cpp` 67) | none (state) |
| `RP_MOUSE_STATE` | `_AX = 3; geninterrupt(0x33);` (buttons in BL) | `_BX = rp_mouse_buttons();` | `GRAVITY.C` `GravityTrackerCling::move` (491) | `plat_mouse_state` (`gravity.cpp` 496) | none (state) |
| `RP_MOUSE_*` | the int 33h calls of `MouseDevice` | `rp_mouse_set_handler`, `rp_mouse_move_to`, `rp_mouse_set_bounds`, `rp_mouse_state` | `EVENT/CMOUSE.C` `init`, `reset`, `install_mouse_hook`, `remove_mouse_hook`, `move_to`, `set_x_bounds`, `set_y_bounds`, `freeze`/`release` | the `plat_mouse_*` calls in `event/cmouse.cpp` (51-103), one for one | none (state) |
| mouse event hook | the driver calls the handler in `NEWHOOK.ASM` | `rp_pump` calls the same handler with the same register values (AX mask, BX buttons, CX x, DX y) | `NEWHOOK.ASM` | `newhook.cpp`, called from the pump | events |
| `findfirst`, `findnext`, `_dos_findfirst`, `_dos_findnext` | the library functions | `rp_` versions: the listing in **name order** (as `files.c` sorts it), plain files always and directories when asked; each returned entry's time is one FILE_TIME value | `FILE/FILESPEC.C` (109, 195, 227, 229, 241, 252), `FILE/FEXIST.C` (10), `SOUND/DSFXMAN.C` (649, 663) | `u8dos.cpp` `findfirst`/`findnext` over `plat_find_*` | FILE_TIME per entry |
| `RP_FILE_HANDLE_TIME` | the `fstat` call in `BaseFile::getTime` | `rp_value(1)` low 16 bits | `FILE/CFILE.C` `BaseFile::getTime` | `plat_file_handle_time` (`cfile.cpp` 301) | FILE_TIME |
| `RP_DISK_FREE` | int 21h function 36h | `rp_value(2)` | `HARDWARE.C` `HardwareChecker::getHardDriveSpace` | `plat_disk_free` (`hardware.cpp` 42) | DISK_FREE |
| `RP_DAY_OF_WEEK` | DOS get date, AL | `rp_value(3)` | `CONTGUMP.C`, the cheat check on the paperdoll | `plat_day_of_week` (`contgump.cpp` 526) | DAY_OF_WEEK |
| `randomize` | Borland's `randomize()` | `srand(rp_value(4)); rand();` | every call in `source/` ([W1]) | `u8_randomize` (`u8port.cpp` 118) | TIME_NOW |
| `RP_MUSIC_STATUS(h)` | the AIL sequence-status call | `rp_value(5)` | `AMUSIC.CPP`, each call the port has as `XMI_sequence_status` (`amusic.cpp` 316, 510, 561, 754, 768, 779, 905) | records tag 5 there when `rp=2` | MUSIC_STATUS |
| `RP_PCM_HUNGRY` | the body of `_DAC_AreYouHungry` | the clock model of 1.3 | `SBDAC.ASM` (TASM `IFDEF REPLAY`) | `DAC_update` over `plat_pcm_pending` (`sbdac.cpp` 45-52) | none (clock) |

### 3.3 The timer (W3, the one departure from retail)

Under `REPLAY`:

- The game never takes IRQ 0 and never installs the mouse driver's event hook. Where the port
  calls `plat_pit_set` (`kernel.cpp` 1192 `setPitDivisor`, 1205 `setPitPeriod`, 1386
  `seizeRealTimeVector`, 1392 `releaseRealTimeVector`), the DOS build calls
  `rp_pit_set(on, period_us)` with the same values instead of programming the PIT or the
  vector. `timerVectorChanged` and the other kernel flags are set exactly as in retail.
- `rp_pump`'s PIT handler is the port's `Kernel::pitTick`: `if (timerVectorChanged &&
  !isInterruptMasked(0)) realTimeInterruptHandler(...)`, entered through the same frame
  `doProcesses` builds for its own call (`processBlank` is **not** set by the pump).
- `disableInterrupt(0)`/`enableInterrupt(0)` keep an emulated mask bit for IRQ 0, as
  `interupt.cpp` does, and leave the PIC alone.
- `BiosTimer` does not chain to the BIOS handler.

Everything else in the kernel, including the `interruptPending`/`processBlank` path, runs as
in retail.

### 3.4 Checkpoint

`RP_CHECKPOINT` has no site of its own: `rp_pump` does it (section 5), as `plat_pump` does.
Saves add one: `RP_CHECKPOINT_SAVE()` at the end of the function that writes a saved game
(port: the same point; [W1] names both).

### 3.5 The `rp_*` interface (declared in `RPHOOK.H` by W1, defined in `REPLAY.C` by W2)

All are declared `extern "C"` (guarded by `__cplusplus`), large model, cdecl, so assembly sites
call `_rp_name`. W1 writes exactly these declarations; W2 defines exactly these; neither adds
or renames one without the orchestrator.

```c
void          rp_pump(void);
int           rp_kbhit(void);
int           rp_getch(void);
char         *rp_gets(char *buffer);
void          rp_delay(unsigned milliseconds);
int           rp_key_available(void);            /* plat_key_available */
unsigned      rp_key_bios(void);                 /* plat_key_bios: scan high, ASCII low */
unsigned      rp_key_modifiers(void);            /* BIOS shift flags */
unsigned      rp_mouse_buttons(void);            /* 1 left, 2 right */
void          rp_mouse_state(int *x, int *y, unsigned *buttons);
void          rp_mouse_set_handler(void far *handler);   /* 0 removes it */
void          rp_mouse_move_to(int x, int y);
void          rp_mouse_set_bounds(int left, int top, int right, int bottom);  /* -1 leaves a side */
unsigned long rp_value(int tag);                 /* section 1.2 */
int           rp_findfirst(const char *path, struct ffblk *found, int attrib);
int           rp_findnext(struct ffblk *found);
unsigned      rp_dos_findfirst(const char *path, unsigned attrib, struct find_t *found);
unsigned      rp_dos_findnext(struct find_t *found);
void          rp_pit_set(int on, unsigned long period_us);
int           rp_pcm_hungry(void);               /* nonzero when a block is due */
void          rp_checkpoint_save(void);
```

## 4. Dump format: `STATE.OUT`

Little-endian throughout. No padding. Written by `rp_checkpoint` in DOS (`REPLAY.C`) and by
`game/port/statedump.cpp` in the port (`--dump <dir>`); the two files are compared section by
section, never as a whole.

```
file       = "U8ST" u16 version(1) u16 reserved(0)  checkpoint*
checkpoint = "CHK " u32 index  u32 game_ms  u8 kind  section*  "END " u32 0
section    = tag[4]  u32 length  bytes[length]
```

`index` counts from 0. `kind`: 0 light, 1 full (adds `SCR`), 2 save, 3 final. Sections appear
in the order below; one that does not apply (the subsystem is not set up yet) is written with
length 0. Widths: `u8`, `u16`, `u32`, `i16`, `i32`.

| Tag | Contents |
| --- | --- |
| `SEED` | `u32` `GetRandomSeed()` (the `RANDINT` seed); `u32` Borland `rand` state (`_seed` / `u8_rand_state()`) |
| `TIME` | `u32 systemTimer->ticks` (0 if none); `u32 Kernel::theCurrentTick`; then, if `GameTime` exists: `u32 loops`, `i16 pause`, `u8 hourChanged`; then, if `theAnimation` exists: `u32 f_38`, `i32 f_3c`, `i32 f_40`, `i32 f_44`, `i32 f_48`, `u8 f_4c`, `u8 f_4d`. A missing object is 0 bytes; the length tells which are present |
| `ITEM` | `u8 present` (0: the arrays are not allocated, section ends); then the ten `ItemData` arrays, each `MAX_ITEMS` (9216) elements, in this order and width: `xArray u16`, `yArray u16`, `zArray u8`, `typeArray u16`, `frameArray u8`, `statusArray u16`, `qArray u16`, `npcNumArray u8`, `mapNumArray u8`, `nextArray u16` |
| `NPC ` | `u8 present`; then `Npc::npcData`: 256 records of 49 bytes, as stored (the `NpcData` struct, Borland layout, which the port keeps for saved games). Mask, bytes within each record: `pad_0a` (offset 10) and `pad_0c` (offsets 12-26) are written as 0 |
| `FLAG` | the 0x400 bytes of `GlobalFlag::bits` (length 0 if not allocated) |
| `PROC` | `u16 maxProcesses`, `u16 totalProcesses`, `u8 currentPriority`; then for each slot `i` in `0 .. maxProcesses-1` with `isProcess(processList[i])`, in slot order: `u16 i`, `u16 pid`, `u16 ref`, `u16 processType`, `u8 priority`, `i32 result`, `u16 flags`, `u16 f_10`, `u16 messageGroups`, `u16 n` and `n` words of `dependList`, `u16 m` and `m` words of `notifyList`. No pointers, no `allocations` (heap bookkeeping) |
| `UCOD` | for each process that is an `UnkProcess`, in slot order: `u16 pid`, `u16 unit`, `u16 ip` (offset into the unit's code: the offset part of `routine.ip` in DOS, `routine.ip - RoutineIndex::codeBase(unit)` in the port, exactly what `UnkProcess::save` writes), `u16 thisOffset`, `u8 thisSize`, `u8 finished`, `u8 running`, `u8 routine.suspended`. Revision 1 stops there: the stack bytes are added in revision 2, once W4 and W5 have each reported how the `Data` stack holds far pointers, so the normalisation (block number, offset) is decided from both layouts and not from one |
| `CAM ` | `Camera`: `u16 _x`, `u16 _y`, `u8 _z`, `i16 _h`, `i16 _v`, `i16 _roof`, `u16 centeredOn`, `i8 quakeMagnitude`, `i8 quakeX`, `i8 quakeY`, `i8 quakeDX`, `i8 quakeDY`, `u8 catchingAvatar` |
| `MAP ` | `u16` current map number; `u16` the Avatar's item number's `xArray`, `yArray`, `u8 zArray`, `u8 mapNumArray` entry (item 1). Egg state is in `ITEM` (`statusArray`, `qArray`) |
| `SCR ` | full checkpoints only: the 64000 bytes of the 320 by 200 frame as last shown, then 768 bytes of palette as 6-bit red, green, blue |
| `CALL` | `u32` each: pumps so far, events taken, then values read by tag 1 to 5, then checkpoints so far |

Clarifications (revision 1.1, from W6's reading of the format):

1. Every checkpoint holds all eleven sections, in table order, each exactly once. `SCR ` is
   64768 bytes in kinds 1, 2 and 3 and has length 0 in kind 0.
2. Which periodic checkpoints are full is counted on a counter of **periodic** checkpoints
   only (the first is number 0; numbers 0, 10, 20, ... are full). `index` counts every
   checkpoint, save and final ones included, so the two differ once a save has happened.
3. `ITEM` and `NPC ` when not allocated: length 1, the `present` byte 0. `FLAG`, `PROC`,
   `UCOD`, `CAM `, `MAP ` and `TIME` when the subsystem is not set up: length 0. `PROC` once
   the kernel exists always has its 5-byte header, even with no rows; `UCOD` with no usecode
   process has length 0.
4. `CALL` is 32 bytes in version 1 (pumps, events, five tags, checkpoints). A new tag means a
   new file version.
5. `game_ms` never decreases; a save checkpoint may repeat the value of its neighbour.
6. A complete file ends with a final checkpoint (kind 3). A file without one is a run that
   did not end properly, and the tools say so.
7. The stage replaces the game copy's `GAMEDAT` and `SAVEGAME` (as the port's replay starts
   from the stage alone); it is not laid over them.

Normalisation rule for anything added later: a far pointer is written as (`u16` block, `u16`
offset) where the block is the index of the object it points into in a list both builds can
enumerate in the same order (a pid, a unit number, an item number), never a selector or host
address. A field that cannot be written that way is left out and listed here as left out.

Masks are part of this contract. A byte may be masked only because it is machinery (padding,
an interrupt stack, heap bookkeeping), with the reason written here. A difference in a game
field is never masked.

The port keeps its 64-bit digest (`digest.cpp`) as it is for `--replay`; `STATE.OUT` is extra.

## 5. Checkpoint rule

Stated on the game clock, which only pumps move, so both builds agree by construction:

- `next_check` starts at 1 000 000 us. At the **start** of every pump (before the step is read,
  so the state is as the game left it): if `game_us >= next_check`, a checkpoint happens and
  `next_check = game_us - game_us % 1000000 + 1000000`. (`events.c`, `checkpoints()`.)
- Its `game_ms` is `game_us / 1000`. It consumes one CHECK operation (1.1 rule 3).
- **Full** checkpoints (`SCR` included): every 10th periodic checkpoint (index 0, 10, 20, ...),
  every save checkpoint and the final one.
- **Save** checkpoints (`kind` 2): written at `RP_CHECKPOINT_SAVE()`, with the current
  `game_ms`. They consume nothing from the recording (the port's recorder has no operation for
  them), so they need no format change.
- **Final** checkpoint (`kind` 3): when the replay ends (END, or the end of the file), before
  the program exits.

## 6. What each package takes from this file

| Package | Sections |
| --- | --- |
| W1 hooks | 2, 3 (not 3.3) |
| W2 DOS recorder | 0, 1, 3.2 (the `rp_*` functions), 5 |
| W3 interrupt deferral | 2, 3.3 |
| W4 port dump | 1.3 (tag 5, `rp=2`), 4, 5 |
| W5 DOS dump | 4, 5 |
| W6 tools | 0, 4 (reader), 5 |
| W9 fuzzing | 0 |

## 6a. Revision 1.2 corrections to sections 2 and 3 (from W1 and its review)

- **No `delay()` and no `randomize()` call exists** in `source/`: P5 and the `randomize` row
  have no DOS site and no macro.
- **Digitised sound:** `_DAC_AreYouHungry` is dead code. The card position is read in
  `_DAC_update` (`SBDAC.ASM`, `call near ptr _sbfifopos`), called from `SOUND/SNDMGR.C`. Under
  `REPLAY`, `_DAC_update` must do what the port's `DAC_update` (`sbdac.cpp`) does: loop on the
  clock model's pending count, up to `BLOCKS_AHEAD` blocks a call. This site moves to **W3**
  (it is assembly and timing); W1 leaves `SBDAC.ASM` untouched.
- **Music:** hooks are `RP_MUSIC_READ(expr)`: retail `expr`; replay calls the driver and returns
  `rp_value(5)`. `XMI_register_sequence` uses `RP_MUSIC_HANDLE(expr)` instead: the
  recorded handle is consumed and dropped and the build keeps its own driver's handle, since
  the handle goes back into that driver (the port does the same in replay: W4). Sites: every used return value of the four calls of tag 5 in `AMUSIC.CPP`.
- **Busy-waits with no pump on either side** (would hang a replay build if reached; no session
  may reach them until fixed on both sides together): `MUSICFLS.CPP` ~461, `while
  (XMI_sequence_status(...) != 2) ;` (MT-32 timbre loading); `WORLD.C` ~655, `while
  (timer->seconds < 5) ;` (the test screen).
- **Sound hardware:** the DOS replay runs with DOSBox-X's Sound Blaster and music device
  present as the recording's `music` key says, so detection takes the port's path.
- `UPROCESS.C` 269 `getch()` (the unresolved-symbol prompt) is hooked but has no port path.

## 6b. Revision 1.3: from W2 (the DOS recorder)

- **No new segments.** The bound extender (`lib/RUN286B.EXE`) refuses an image with more than
  the retail 149 segments ("Fatal error 286.2250 ... Bad .EXE file"). Replay-only code goes into
  an existing code segment (`-zC<name>` in the module's flags line; `REPLAY.C` uses
  `KERNEL_TEXT`), buffers are allocated, small statics go in DGROUP (about 49.5 KB of 64 KB used
  after W2). A far array is a segment of its own and is not allowed.
- **Added to the `rp_*` interface** (`REPLAY.H`): `void rp_pit_set_handler(void far *handler)`;
  `void rp_pcm_start(unsigned rate)` (0 stops), `unsigned rp_pcm_queue(unsigned count)`,
  `unsigned long rp_pcm_pending(void)`; `unsigned long rp_milliseconds(void)`,
  `unsigned long rp_ticks(void)`. Their call sites are W3's.
- **Ending:** the replay build leaves through `Exit()`: 0 the recording ended in step, 2 a
  divergence, 3 a safety stop, 1 a setup error. `RPCALLS.OUT` holds the counts and the reason.
- **Saved games (open, blocks sessions that start from a save):** DOS's `Kernel::load` faults on
  the `KERNEL.DAT` the port writes (the retail program does too). Until the port's process
  save format is loadable by DOS, a DOS session must start from a new game or a DOS-made save.
- **Speed (open):** the port pumps after every process slot, so a 6-minute recording holds 1.41
  billion pumps. The DOS replay's wall time per pump has to be measured on a hooked build
  before sessions are sized.

## 6c. Revision 1.4: from W4 (the port's dump), binding on W5

- `TIME` is never empty: its first 8 bytes (`ticks`, 0 without a timer; `theCurrentTick`) are
  always written. This overrides clarification 3 for `TIME`.
- `CALL` counts are as of just before this checkpoint: the pump in progress and the
  checkpoint itself are not counted. The last `u32` counts periodic checkpoints.
- `SCR ` before any frame was shown: 64000 zero bytes, then the palette.
- `MAP `: the map number is `ItemCache::mapIn` (`ITEM/ITEMCACH.H`; -1 is written as 0xFFFF).
  Length 0 when the item arrays are not allocated.
- `PROC` list words: `n` is the list's `count` when allocated, else 0.
- `UCOD`: the port finds `UnkProcess` by type; DOS has no RTTI and must use another test
  (W5 names it; both must list the same processes).
- **Final checkpoint:** written once, when the replay stops for any reason (END, end of file,
  a divergence, a stop on request) or when the game itself exits. After a game exit the
  kernel is gone, so `PROC` and `UCOD` have length 0; DOS writes its final at the same point
  (after the kernel is freed, before the program ends).
- **Save checkpoint sites:** port `game/u8/init.cpp` `save(int16_t)`, last statement; DOS
  `source/U8/INIT.C` `save(short)`, last statement (`RP_CHECKPOINT_SAVE()`). The early return
  for a dead Avatar writes none on either side.
- **Usecode stack, for revision 2:** `Routine` is a 200-byte buffer with `sp`, `top`, `bp`,
  `ip`; never dumped as stored (pointers are 4 bytes in DOS, 8 in the port). Far pointers on
  the stack are 4 bytes in both. Planned normalisation: a pointer into a usecode stack is
  (pid, buffer index); into unit code (unit, offset); into the YAMM heap (heap, handle).
  Pointers to an intrinsic's own data have no order both builds share and are left out.

## 6d. Revision 1.5: where the two dump writers read the contract differently (settled)

W5 wrote the DOS dump from the contract and the DOS source before reading the port's writer.
Four readings differed; the DOS reading stands in each and the port was changed.

- `CAM ` has length 0 while `theCamera == 0` (set in `U8Dispatcher`'s constructor, reset in
  `U8Dispatcher::uninit`, same lines in both trees). Overrides "always 19 bytes".
- `TIME`: the `GameTime` and `Animation` parts are written only while the object is a live
  process (the pointer is non-null and equals some `processList[i]`; pointers are compared,
  never followed). The port's first writer read both after the kernel had freed them.
- `CALL` in a final checkpoint written from the end of the recording does not count the pump
  in progress.
- `CALL` values by tag count only reads that matched the recording.

Also settled: `UCOD` rows are the processes whose vtable pointer is `UnkProcess`'s (DOS) or
that are `UnkProcess` by type (port); neither tree has a subclass. The Borland `rand` state is
read in DOS from the static in the library's RAND module (its DGROUP offset taken from
`rand`'s first instructions, pattern-checked). `SCR ` in DOS is VGA memory through
`VgaScreenDescriptor` and the hardware DAC read with the game's `GETCOLORBANKRGB`.

Known content differences to expect in `SCR ` (not yet ruled on; wait for a real session): the
palette before the game's first DAC write (BIOS default in DOS, zeros in the port); the frame
before the switch to mode 13h; the frame in a final checkpoint after a game exit (DOS has
already left graphics mode).

## 6e. Revision 1.6: from the review of the DOS dump writer

- **`UCOD` excludes phantoms.** A row is a process that is an `UnkProcess` and
  `!isPhantom()`, tested explicitly on both sides. (Borland's destructor leaves the vtable
  pointer, so a terminated process still in `processList` would otherwise be listed in DOS and
  not in the port.) `PROC` lists phantoms.
- **`SCR ` in a final checkpoint** is 64768 bytes when the final is written while the game
  still runs (END, end of file, divergence, a stop on request) and has **length 0** when it is
  written after the game's own exit: by then DOS has restored text mode. This overrides
  clarification 1 for kind 3.
- **Pinned memory.** DOS's `new` returns memory as it finds it; the port's is `calloc`. Under
  `REPLAY` the DOS build zero-fills heap memory where the port does, so unused item slots and
  the like are equal. This is a second deliberate difference from retail, bounded to the
  replay build.
- **Pinned palette.** Under `REPLAY`, right after the game sets mode 13h, the DAC is written
  with zeros, as the port's palette starts.
- **Order at a checkpoint divergence:** the periodic record is written and counted, then the
  recording is checked, then the final is written (as `record.c` does).
- **Saved games:** `Kernel::load` restores processes byte for byte, vtable pointers included,
  so "a DOS-made save" means one made by the same replay executable.
- The validator (`tools/u8state.py validate`) enforces every length and structure rule of this
  section on every path; two identical but broken files do not compare as equal.

## 7. Open points (the orchestrator's, before the wave they block)

1. `UCOD` stack bytes: revision 2, before W5 starts (needs W4's and W2's layout notes).
2. Item extended and contents data (`ITEM` holds the ten arrays only): revision 2.
3. The `[W1]` rows: W1's report fills in the DOS line of each; the table is then frozen.
4. `MAP `: the name of the current-map variable in each tree ([W4]/[W5] report it).
5. The retail 2.12 executable is not on this machine; if one turns up, `--release retail` is
   the stricter gate (it also covers the debug data's module list).

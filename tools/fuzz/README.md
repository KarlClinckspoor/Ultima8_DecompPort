# Routine fuzzing: `tools/u8fuzz.py`

Recorded sessions reach only some branches of the hand-written assembly modules. This
harness runs a single routine of the original `U8.EXE` and the port's C++ for the same
routine on the same inputs, many times, and compares what each leaves behind. It is gate G7
of the equivalence plan (`ultima8-portable/docs/u8-dos-equivalence-orchestration.md`, W9).

## Running

```sh
uv venv && uv pip install -r tools/requirements.txt     # once
uv run python tools/u8fuzz.py --quick                   # gate G7: 2000 cases per target, seed 8
uv run python tools/u8fuzz.py --cases 100000 --seed 42 --only RandInt,PutPixel
uv run python tools/u8fuzz.py --list
uv run python tools/fuzz/selftest.py                    # proves differences are caught
```

- The reference executable is `original` in `tools/dos/paths.toml` (the GOG `U8.EXE`; its
  code segments are byte for byte those of `out/U8.EXE`, whose map `out/U8.MAP` gives the
  addresses), or `--exe`.
- The port side is a shared library built from `tools/fuzz/host` with CMake. `u8fuzz.py`
  configures and builds it on every run (a no-op when up to date) into `U8FUZZ_BUILD`, or by
  default `build-w9/<checkout folder>` beside the checkout. On Windows it uses MSYS2 UCRT64
  (`C:/msys64/ucrt64/bin`, or `U8FUZZ_TOOLCHAIN`): GCC, CMake, Ninja. `--no-build` skips it.
- Without `--cases` the budget is the quick one; without `--seed` a `--cases` run takes its
  seed from the clock and prints it, so a failing run repeats with `--seed`.
- Exit status 1 if any case fails. A failing case is printed with its inputs, the entry
  registers, both results, the DOS-side problems, and a disassembly of the original routine
  (iced-x86) with the instructions executed in that case marked `*` and the last one `>`.
- `--patch SEG:OFF=HEX` changes bytes of the loaded original (for the self-test, or to try a
  hypothesis about an instruction); `--strict` makes known differences fail too; `-v` prints
  every case before running it (the way to find a case that crashes the port library).

## How it works

**DOS side** (`machine.py`, `ne.py`, `mapfile.py`). Unicorn in `UC_MODE_16` with CR0.PE set
and a GDT of 256 286-style descriptors at linear 1000h. NE segment *n* gets selector *n*·8,
with its own 64K slot at linear *n*·10000h; only the segments a target declares are mapped
(the routine's code segment, DGROUP = NE segment 94h, the stack = 95h, and `segments`), with
their relocations applied (internal references become those selectors; imports and OS fixups
inside the routine's module stop the run with an error). Every other descriptor is
not-present, so loading an unexpected selector raises #NP. Buffers passed by far pointer get
selectors of their own (C0h·8 up), like Phar Lap's one selector per allocation.

A fixed stub (selector F8h·8) enters each call: Python writes the arguments and the return
address on the stack and a parameter block (selector F9h·8); the stub loads SS:SP, ES, FS,
GS, FLAGS, the general registers and DS from it and jumps to the routine with a far return.
The routine returns to the stub (a near routine through a trampoline at FFF0h in its code
segment), where emulation stops. Things learned getting there, each checked at start-up by
`Machine.selftest()`:

- `uc_reg_write` of DS, ES, SS, FS, GS in 16-bit mode sets the base to selector·16 even in
  protected mode; segment registers must be loaded by instructions (which do use the GDT).
  CS written with `uc_reg_write` is loaded from the GDT, and `uc_emu_start(begin)` sets
  EIP = begin − CS·16, so begin is passed as CS·16 + offset.
- Unicorn does not see host writes to code it has translated: after rewriting code the
  harness calls `ctl_remove_cache` (so the stub is never rewritten per case), and after
  adding or removing the trace hook, `ctl_flush_tb`.
- Unicorn (QEMU) does not check segment limits on data accesses. Each segment is mapped only
  up to its limit rounded to a 4K page, so an access past the page faults (unmapped); the
  bytes between the limit and the page end are checked for writes after each case.
- Unicorn 2.1.4 gets slower with every `uc_emu_start` and crashes the process with an
  access violation after roughly 450 000 of them (reproduced with a 4-byte routine, with
  `until` and with the exits API alike). The harness moves to a fresh machine with the same
  segments every 100 000 calls (`Machine.renew`, `RENEW_CALLS`).
- An instruction count (`emu_start(count=…)`) makes each call several times slower, and a
  `timeout` starts a thread per call; instead a watchdog thread stops a routine that runs
  longer than 5 s.
- Exceptions (#DE, #GP, #NP, ...) come to an interrupt hook, which records them and stops.

**Port side** (`porthost.py`, `host/`). A shared library linked from the port's own sources,
compiled with the game's options, plus thin glue: `glue_<module>.cpp` gives each routine an
`extern "C"` entry `fz_<name>` taking scalars and plain buffers, converts DOS-layout structs
to the port's (a Vport's selector and far pointer become host pointers), and registers the
port's globals with `FZ_GLOBAL(name, variable)`. Python loads it with ctypes: the buffers it
compares are handed to the port routine directly, globals are read and written in place, and
a call costs about a microsecond. (A pipe protocol would isolate crashes of port code; with
ctypes a crash ends the fuzzer, and `-v` shows the case.) A module whose state is a
file-scope static is included into its glue file (`glue_randint.cpp` includes `randint.cpp`)
instead of being linked separately; the code is still the port's, unchanged.

**Each case**: inputs are drawn (edge values first, then seeded random), memory is set up the
same on both sides (declared globals from inputs or from the EXE's initial data, buffers),
the DOS routine runs `repeat` times, the port routine as many, and after each call the return
value, globals with `compare = true` and buffers with `compare = true` are compared. The DOS
side alone is checked for: SI, DI, BP, DS, SS preserved; SP back to its value after the
arguments were pushed (C) or before (pascal); DF clear; no write outside the declared
outputs in any loaded data segment, in the caller's stack frame (above the arguments), in
input buffers, or past any segment's limit; no exception (unless `faults` says why one is
acceptable).

Speed, on this machine: about 50 µs per emulated call plus Python overhead; `--quick` over
the six current targets takes about 15 s plus 10 s of start-up.

## Adding a target

1. Find the routine: its public name in `out/U8.MAP` (`Publics by Name`), its interface in the
   comment above it in `source/**.ASM`, its port counterpart in
   `ultima8-portable/game/**/<module>.cpp`.
2. Port side: add `tools/fuzz/host/glue_<module>.cpp` with `FZ_EXPORT ... fz_<Name>(...)`
   calling the port function; convert structs from the DOS layout (see `glue_vdputpix.cpp`);
   register globals with `FZ_GLOBAL`. Add the module's `.cpp` to `FUZZ_PORT_SOURCES` in
   `host/CMakeLists.txt` (or include it into the glue file if you need its statics). If the
   port module drags in other modules, link those too or stub what is never called, in the
   glue, and say so in a comment.
3. Add a `[[target]]` to `targets.toml`:

| key | meaning |
| --- | --- |
| `name`, `module`, `note` | target name (for `--only`), the `.ASM` module, a line on what it does |
| `entry` | public symbol, `SSSS:OOOO`, or `MODULE.SEGMENT+off` |
| `port` | the glue's exported function |
| `call`, `convention` | `far` (default) or `near`; `c` (default) or `pascal` |
| `args` | `[{name, type}]` in C order; type `i8 u8 i16 u16 i32 u32` or `farptr:<buffer>`; scalar args may have `range`, `edges`, `ge`, `between` like inputs |
| `ret` | `void`, `u8`/`i8` (AL), `i16`/`u16` (AX), `i32`/`u32` (DX:AX) |
| `inputs` | other values: `{name, type, range = [lo, hi], edges = [...], ge = "other", between = ["a", "b"]}`; ranges are in the type's signedness |
| `globals` | `{name, at, size, port, init = "<input>" or "image", compare = true}`: DOS address, size, the port's FZ_GLOBAL name |
| `buffers` | `{name, size, fill, offset, limit, compare, scratch}`; fill `zero`, `pattern` (fixed per run), `random` (with `elem`, `range`), `struct` (with `layout = [[type, name], ...]`, where type `sel`/`farptr` name another buffer), `gen:<name>` (a function in `generators.py`) |
| `port_args` | what the glue function takes, in order: `arg:<name>`, `in:<input>`, `buf:<buffer>`; default the args (a farptr arg passes its buffer) |
| `segments` | extra NE segments to load (far data, other code segments the routine calls) |
| `repeat` | calls per case, state carried over (sequences) |
| `es` | `null` (default) or `dgroup`: ES on entry |
| `exclude` | `{reg = "why"}`: a preserved-register, `sp` or `df` check this routine is exempt from |
| `faults` | why a DOS-side exception is acceptable (the case then passes if nothing else differs) |
| `known`, `known_check` | a known difference and the check (`KNOWN_CHECKS` in `harness.py`) that accepts it only where both sides match written models; others in the target still fail; with no difference left, the entry is reported stale |
| `port_init` | `{global = "<transform>"}`: the port side's value derived from the DOS side's (see `randint_preimage`) |

4. Run `--only <name> --cases 100000`, then prove the target can fail: patch a byte of the
   routine with `--patch` and check the report (and add the case to `selftest.py`).

Every exclusion needs its reason written in the targets file; the harness's own default
exclusions (BX, CX, ES and flags other than DF are not results under the Borland C
convention) are stated at the top of `targets.toml`.

## What it cannot model (as it stands)

- **Calls out of the routine.** A far call to another module needs that segment loaded and
  everything it touches declared; there are no call stubs yet (a stub segment that records a
  call and returns a chosen value). This blocks AREAFIND, MOTCHECK, DLASM, CALLDTOR (a
  virtual call through a vtable) and the sound modules' callbacks.
- **Hardware and DOS.** `in`/`out` (the VGA DAC in GETRGB/SETRGB, the PIC, the Sound
  Blaster), `int 21h` file calls, interrupt handlers and `cli`/`sti` timing are not modelled.
  An I/O-port hook (`UC_HOOK_INSN`) with a small device model would cover GETRGB/SETRGB.
- **Segments over 64K.** Each selector has one 64K slot; CACHENOD's 32-bit offsets into the
  cache block (`CacheNodePtr::memBase`) need a big-limit descriptor over several slots.
- **Selector values.** Selectors are the harness's (*n*·8, GDT, RPL 0), not Phar Lap's
  (LDT, its own numbering); code that compares or does arithmetic on selector values beyond
  loading them would see different numbers. Descriptor bases and limits are also the
  harness's; no routine should read them (`lsl`/`lar` would).
- **Reads past a limit inside the last page** are not caught (writes are), and a read of
  unset memory reads zero on the DOS side; the port side reads whatever its buffer holds.
- **Flags as results.** Only for C-callable routines; an assembly-to-assembly interface that
  returns in flags would need its glue to return them.
- **Timing** (cycle counts, the PIT) is not modelled; nor is self-modifying code beyond the
  invalidation above.
- **Crashes in port code** end the fuzzer (ctypes); out-of-bounds reads in port code that do
  not crash are only caught if they change a compared result. Building the host with
  `-fsanitize=address` would catch them (not set up).

## Files

- `../u8fuzz.py`: the command.
- `harness.py`: targets file, inputs, DOS side, port side, comparison, reports.
- `machine.py`: the protected-mode Unicorn machine. `ne.py`: NE loader and relocations.
  `mapfile.py`: `U8.MAP`. `porthost.py`: builds and loads the host library.
  `generators.py`: structured buffer contents.
- `targets.toml`: the targets. `TARGETS.md`: every routine in the `.ASM` modules, by family.
- `host/`: the host library (CMake), `fuzzhost.cpp` (the globals registry), `glue_*.cpp`.
- `selftest.py`: runs u8fuzz on deliberately patched code and requires each run to fail.

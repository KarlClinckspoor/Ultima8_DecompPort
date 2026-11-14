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
and a GDT of 256 286-style descriptors (in the last stride, FFh·20000h). NE segment *n* gets
selector *n*·8, with its own 64K slot at linear *n*·20000h (the 64K after each slot is never
mapped, a guard); only the segments a target declares are mapped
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
- Unicorn (QEMU) does not check segment limits, null selectors or descriptor types on data
  accesses; the harness gets the faults from the memory map instead, reported as
  `#GP (emulated)` with the cause:
  - each segment is mapped only up to its limit rounded to a 4K page, so an access past the
    page faults (unmapped); the bytes between the limit and the page end are checked for
    writes after each case;
  - a word access at offset FFFFh of a 64K segment would spill into the next slot: the guard
    64K after every slot makes it fault, as the 286 does;
  - a null selector in ES (the default on entry) or any data register has base 0 in QEMU and
    reads and writes linear 0 onwards without a fault: linear 0 to 20000h is never mapped, so
    such an access faults;
  - code segments are mapped read and execute only, so a write through a CS override or with
    a code selector in a data register faults.
- After a CPU exception, Unicorn misreports the next one on the same machine (a second
  divide error came back as #DF, after which the interrupt hook was not called at all and
  calls ended "stopped before returning"). After any fault the harness moves to a fresh
  machine (`Machine.renew`) before the next call; `Machine.call` refuses to run on a faulted
  machine.
- Unicorn 2.1.4 gets slower with every `uc_emu_start` and crashes the process with an
  access violation after roughly 450 000 of them (reproduced with a 4-byte routine, with
  `until` and with the exits API alike). The harness moves to a fresh machine with the same
  segments every 100 000 calls (`Machine.renew`, `RENEW_CALLS`) as well.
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

**Known differences and the port's state.** A difference the port is known to have is
accepted only through a check that both sides match written models (`known_check`), and only
while the linked port has it: at start-up a probe asks the host library which variant it
implements (`harness.PROBES`; one call of the port routine on seeds where the variants
differ), and the targets' `known_if` / `port_init_if` (`"probe=value"`) switch on that. The
summary prints each probe's answer. For RandInt (`randint_port`):

- `old` (the port as it is: seed·10003h + 1): RandInt's differences are accepted where both
  sides match their models, and counted ("known differences", failing only with `--strict`);
  Ultima5Random and PseudoRandom start the port from the preimage of the DOS step
  (`randint_preimage`), so they compare their own arithmetic.
- `fixed` (the port computes what the assembly does): no known difference and no preimage;
  every case is compared directly. Nothing in `targets.toml` has to change.
- `other` (neither formula): nothing is accepted and nothing compensated; the differences
  fail.
- A `known` entry without `known_if` that shows no difference is reported stale and fails.

`selftest.py --port-variants` builds the host from altered copies of `randint.cpp` (fixed,
and a third formula) in a scratch folder and checks each state.

**Each case**: inputs are drawn (edge values first, then seeded random), memory is set up the
same on both sides (declared globals from inputs or from the EXE's initial data, buffers),
the DOS routine runs `repeat` times, the port routine as many, and after each call the return
value, globals with `compare = true` and buffers with `compare = true` are compared. The DOS
side alone is checked for: SI, DI, BP, DS, SS preserved; SP back to its value after the
arguments were pushed (C) or before (pascal); DF clear; no write outside the declared
outputs in any loaded data segment, in the caller's stack frame (above the arguments), in
input buffers, in the rest of a buffer's segment (before its offset and after its end), or
past any segment's limit (a data segment's BSS tail, memory beyond its file bytes, counts as
part of it and starts zero); no fault (unless `faults` says why a CPU exception is
acceptable; emulated #GP from the memory map and timeouts are never accepted).

Speed, on this machine: about 50 µs per emulated call plus Python overhead; `--quick` over
the six current targets takes about 7 s plus 10 s of start-up (build check, map, self-test).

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
| `call`, `convention` | `far` (default) or `near` (refused if the code segment has bytes at FFF0h, where the return trampoline goes); `c` (default) or `pascal` |
| `args` | `[{name, type}]` in C order; type `i8 u8 i16 u16 i32 u32`, `farptr:<buffer>`, or `sel:<buffer>` (the buffer's selector alone, a WORD; the buffer must be at offset 0; the port gets its address); scalar args may have `range`, `edges`, `ge`, `between` like inputs |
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
| `known`, `known_check` | a known difference and the check (`KNOWN_CHECKS` in `harness.py`) that accepts it only where both sides match written models; others in the target still fail; with no difference left, the entry is reported stale. A check with the attribute `problems = True` is also called for cases with DOS-side problems, as `f(t, values, dos, port, problems, {'bufsel', 'host'})`, and may accept a fault it models exactly (the draw family's `word_wrap_fault`, `drawline_divide_overflow`, `scale_divide`, `sdfdxf_stack`) |
| `known_if` | `"probe=value"`: `known` applies only while the probe gives that value (see above) |
| `port_init` | `{global = "<transform>"}`: the port side's value derived from the DOS side's (see `randint_preimage`) |
| `port_init_if` | `"probe=value"`: as `known_if`, for `port_init` |
| `stats` | a `STATS` function in `harness.py` whose counts are printed after the target (RandInt: steps of each kind) |
| `shape` | a `SHAPERS` function `f(rng, values, target, edge_phase)` that adjusts a case's scalar inputs after they are drawn (relations `ge`/`between` cannot state: a clip inside the pitch, a frame placed across a clip edge) |
| `seconds` | the DOS-side watchdog for this target (default 5 s) |
| `fault_check` | a `FAULT_CHECKS` function f(t, v, dos, port, problems, where, dos_side): true only when a DOS-side fault is exactly the `known` one (written model of where and why); counted as a known difference |
| `regs` | `{reg = spec}`: entry register values for a register interface (`si = "@_DACBuffer"`: a map symbol's offset; an input name; a number); the preserved-register check expects them back |
| `io`, `io_init`, `io_port` | an `IO_DEVICES` model of the I/O ports the routine uses (`in`/`out`; without one any I/O faults), the generator of its state (both sides start from it) and the port's `FZ_GLOBAL` holding the same state; the model's state after each call is compared with that global |

Globals may also have `init = "gen:<generator>"` (generated bytes, both sides), `init =
"sel:<buffer>"` (a buffer's DOS selector: a DOS-only global, `port = ""`, `compare = false`),
`port = ""` (DOS-only, never compared: scratch words the routine owns; declared so the
stray-write check allows them) or `at = ""` (port-only: something the glue observes, e.g. a
write outside a buffer; never compared, read by a known or fault check as `port:<name>`).
`port_args` may also pass `sel:<buffer>` (the buffer's DOS selector) and `addr:<map address>`
(an offset) as 16-bit values, for glue that translates DOS selectors and offsets back to host
pointers. A known check that declares a `dos_side` parameter also gets the DOS side (to rebuild
the memory the case started from). A family module may also define `FAULT_CHECKS` and `IO_DEVICES`.


4. Run `--only <name> --cases 100000`, then prove the target can fail: patch a byte of the
   routine with `--patch` and check the report (and add the case to `selftest.py`).

**Family modules.** A family's generators, shapers, known checks, stats, transforms and probes
go in `tools/fuzz/gen_<family>.py` as dicts named `GENERATORS`, `SHAPERS`, `KNOWN_CHECKS`,
`STATS`, `TRANSFORMS`, `PROBES`; `harness.py` merges every such module at import (a name defined
twice is an error), so a family adds targets without editing the shared files.

Every exclusion needs its reason written in the targets file; the harness's own default
exclusions (BX, CX, ES and flags other than DF are not results under the Borland C
convention) are stated at the top of `targets.toml`.

## What it cannot model (as it stands)

- **Calls out of the routine.** A far call to another module needs that segment loaded and
  everything it touches declared; there are no call stubs yet (a stub segment that records a
  call and returns a chosen value). This blocks AREAFIND, MOTCHECK, DLASM, CALLDTOR (a
  virtual call through a vtable) and the sound modules' callbacks. The design they need:
  - DOS side: a target lists `stubs = [{symbol, returns, args}]`. The callee's NE segment
    gets a selector whose descriptor points at a harness stub segment; at the callee's offset
    sits fixed code (like the loader stub, never rewritten per case) that copies the caller's
    arguments from SS:SP+4 into a call log in the PARAM segment, bumps a counter, loads AX
    (DX) from a per-call return table there and `retf`s. Per-case values go in the table, not
    the code. The relocations already point at segment:offset, so no byte of the routine
    changes. Virtual calls (CALLDTOR) need the object's vtable to point at a stub, i.e. the
    vtable as a buffer.
  - Port side: the glue defines the callee (`AreaItemFinder::gotoNextList`, ...) in the
    host, recording its arguments and returning from the same table; the module that really
    defines it must then not be linked.
  - Compared: the two call logs (count, order, arguments) besides the usual results.
  About a day with one proof routine; the larger cost is per routine, laying the world's
  structures (item arrays, the finder object) out in both layouts.
- **Hardware and DOS.** `in`/`out` go to a device model a target declares (`io`: the VGA DAC
  for GETRGB/SETRGB and the two 8259 PICs for INTERUPT, in `gen_misc.py`); without one any
  I/O stops the routine with a fault naming the port. `int 21h` file calls, interrupt handlers
  and `cli`/`sti` timing are not modelled (the file modules need an `int 21h` model).
- **Segments over 64K.** Each selector has one 64K slot; CACHENOD's 32-bit offsets into the
  cache block (`CacheNodePtr::memBase`) need a big-limit descriptor over several slots.
- **Descriptor checks the memory map cannot express**: execution from a data segment, a read
  past a limit inside the segment's last mapped page, expand-down (stack) segments, privilege
  levels. Descriptor loads themselves are QEMU's (type and presence are checked there).
- **Selector values.** Selectors are the harness's (*n*·8, GDT, RPL 0), not Phar Lap's
  (LDT, its own numbering); code that compares or does arithmetic on selector values beyond
  loading them would see different numbers. Descriptor bases and limits are also the
  harness's; no routine should read them (`lsl`/`lar` would).
- **Reads of unset memory** read zero on the DOS side; the port side reads whatever its
  buffer holds.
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
  `generators.py`: structured buffer contents. `gen_draw.py`: the draw family's shape-frame
  generator, shapers and known checks; `FINDINGS-draw.md`: what the draw targets found.
- `targets.toml`: the targets. `TARGETS.md`: every routine in the `.ASM` modules, by family.
- `host/`: the host library (CMake), `fuzzhost.cpp` (the globals registry), `glue_*.cpp`.
- `selftest.py`: runs u8fuzz on deliberately patched code and requires each run to fail.

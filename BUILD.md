# Building U8.EXE

One command rebuilds Ultima 8's `U8.EXE` from the decompiled source and compares it with the
shipped file, part by part.

```sh
python3 projects/U8/build.py
```

It takes about two minutes. The result is `out/U8.EXE`. It runs: in DOSBox-X it plays the intro, just
like the original.

## Prerequisites

| What | Default location | Option |
|---|---|---|
| Python 3.9 or later | `python3` | |
| DOSBox-X (Homebrew `dosbox-x`) | on `PATH` | `--dosbox` |
| Borland C++ 3.1 (`BIN`, `INCLUDE`) | `/Users/kitrinx/workspace/Ultima/borland/bcpp31/BCPP31` | `--borland` |
| Phar Lap 286 SDK 3.0 (`disk1/BIN/GORUN286.EXE`, `disk1/INC`) | `references/pharlap-286-dos-extender-sdk/extracted` | `--pharlap` |
| `C0PL.OBJ`, `CL.LIB`, `TMPL.LIB`, `PHAPI.LIB`: the Borland and Phar Lap libraries U8.EXE was linked with, in one folder | `references/u8-link-libs` | `--libs` |
| Original `U8.EXE` 2.13, for its extender and the comparison | `references/ULTIMA8-game/U8.EXE` | `--original` (`--no-compare` skips the comparison) |

From Borland the build uses `BCC`, `TASM`, `TLINK`, `TLIB`, `IMPLIB`, the DPMI files `BCC` needs,
and the headers. The four libraries and the original `U8.EXE` are proprietary, so the repository does
not hold them; `build.py` checks their SHA-256 before it starts. Everything else it links comes from
`lib/`.

## What happens

```
source/**.C, .CPP  --BCC 3.1 -ml + each file's "// flags:" line----->  out/dos/OBJ
source/**.ASM, lib/*.ASM  --TASM 3.1 /ml /m5 + "; flags:"------------->  out/dos/OBJ
objects (all but 10)  --through TLIB libraries and back (63 with /0)-->  out/dos/OBJ
CL.LIB + TMPL.LIB (--libs)  --TLIB /0, Phar Lap's MKLIB steps---------->  BCL286.LIB
lib/AILXMI.DEF  --IMPLIB---------------------------------------------->  AILXMI.LIB
objects in lib/U8.LNK order + AILXMI, PHAPI, BCL286 + lib/U8.DEF
                --TLINK /c /C /v /s /P=2048, MARKPHAR--------------------->  NE image (GORUN286 stub)
extender of the original + NE image  --bind---------------------------->  out/U8.EXE
out/U8.EXE vs original  --compare-------------------------------------->  out/compare.txt
```

- **Compiling.** Each C module is compiled from the original build folder, `source/U8`, under the
  name its `// name:` line gives (`..\ITEM\ITEM.C`). BCC lower-cases a file name typed on its
  command line, `__FILE__` included, so it compiles a one-line stub, `out/dos/STUB/ITEM.C`, that
  includes the source under that name. The stub's name sets the code segment name (`ITEM_TEXT`).
  The flags lines carry the original debug options too: `-y` (line numbers) in the 10 C modules
  that have them in the shipped debug data, `/zd` in the 43 assembly modules that do. `-y` can
  change code, so grading uses the same flags.
- **Libraries.** The shipped debug data names most modules after their object file and lists 63
  not at all: those objects went through TLIB libraries, the 63 through one built with `/0`, which
  drops all comment and line records. `build.py` does the same, in batches of 40 (TLIB runs out of
  memory on more). BCL286 is built with `tlib /0` too, which keeps Phar Lap's modules out of the
  debug data as in the original. SETREGS is assembled with TASM `/o`, whose loader-resolved offsets
  give the two NE relocations the original has.
- **Clock and file times.** The DOS clock is pinned. Source files get the times (to the two-second
  step DOS keeps) recorded in the original debug data (`lib/SRCTIME.TSV`), or 1993-01-01. `MAIN.C` stores `__DATE__`/`__TIME__`, so
  the build sets the clock to 10 Feb 1995 16:02:44 for it, checks the object and retries.
- **Link order.** `lib/U8.LNK` is the TLINK response file. Its object order is the original's,
  taken from the segment layout and the debug data's module list. `/P=2048` packs code segments the
  way the original is packed. `/C` keeps import names case-sensitive (`_DosRealIntr`,
  `_XMI_describe_driver`). Phar Lap's `MARKPHAR` then sets the NE header's target-system byte.
- **Binding.** The SDK has no bindable run-time extender, and its `BIND286` refuses the one in
  U8.EXE (OEM serial WA1 against the SDK's W1). So `build.py` takes Origin's bound extender from the
  original (the first 225,136 bytes of U8.EXE), puts it in front of the linked NE image, as BIND286
  did, and moves the image's file offsets by the same whole number of 512-byte sectors.

## Output

`out/` holds `U8.EXE`, `U8.MAP` (TLINK's detailed map), `compile.log`, `link.log` and
`compare.txt`. `out/dos/` is the DOS working tree (sources, stubs, response files, objects);
`out/tools/` is the toolchain drive. Git ignores all of it except `out/U8.MAP`, which the documents
and tools refer to: the rest is, or contains, proprietary files.

## How it compares with the original

`compare.txt` splits both files into multiple parts (extender,
NE tables, each segment, each segment's relocations, debug data). 290 of 291 parts are
identical: the extender, NE tables, all 147 code segments, all relocation tables, DGROUP and the
stack segment. The one that differs:

| Part | Why it differs |
|---|---|
| debug data (TDINFO) | The module list matches except `GRAPHICS\CVRESTO.C` and `COLLIDE.C`, which have no code or data in U8.EXE and no source here. Line records follow the decompiled layout, which is not a target. Listed C modules compile through an include stub, so each names the stub (`D:\STUB\ITEM.C`) as its first file. No object is rewritten to hide either. |

For a closer look at one segment, `U8.MAP` lists every module's place, and the split tool's
`segment_map.tsv` and `source_map.tsv` give the original's.

## The GOG release, the gate and the replay build

The source builds the boxed 2.12 executable (`Feb 10 1995 16:02:44`, with debug data). The
executable GOG ships is 2.13 (`Nov 18 1995 10:28:46`, 935,440 bytes, debug data stripped). The
two share every byte of code and data except the build stamp and the version string in `MAIN.C`.
Since the GOG file is the one anyone can get, it is the reference for the DOS-equivalence work
(`ultima8-portable/docs/EQUIVALENCE.md`):

```
python build.py --release gog --original <GOG folder>/ENGLISH/U8.EXE \
    --borland <BCPP31> --pharlap <Phar Lap 3.0> --dosbox <dosbox-x>
```

`--release gog` compiles the build folder's copy of `MAIN.C` with the 2.13 string at GOG's clock
(`source/` is not changed) and leaves the debug part out of the comparison. The last line is the
gate: `GATE PASS` and exit code 0 when every other part is identical, `GATE FAIL` and 1
otherwise. Without `--release` the comparison is against the boxed 2.12 file, as before; the gate
then allows the debug part to differ, as described above.

`--replay` builds the replay executable instead: every module with `-DREPLAY`, the modules
marked `// replay: only` (`source/U8/REPLAY.C`) added to a copy of the link script, no
comparison, output `out/U8RP.EXE`. Those modules are never part of the retail build.

Python tools beyond `build.py` (the golden and fuzzing tools) need a few packages. With
[uv](https://docs.astral.sh/uv/):

```
uv venv
uv pip install -r tools/requirements.txt
uv run python tools/<tool>.py ...
```

Toolchain paths for this machine go in `tools/dos/paths.toml` (not tracked).

## Checking the repository

`python3 tools/repocheck.py` checks what is committed, without the toolchain or the game: Python
and shell syntax, Markdown links, and that nothing is committed that this repository must not
publish. That means no DOS executable, object or library, none of Ultima 8's game data, the
shipped `U8.EXE` under no name, and nothing carrying the Borland or Phar Lap copyright notices
(the toolchain this build uses stays where the Prerequisites table puts it, outside the
repository). `--history` checks every commit as well. The settings are in `exhume.toml`; the
check is Exhume's, as Underworld Exhumed runs it, and `.github/workflows/repocheck.yml` runs it
on every push and pull request.

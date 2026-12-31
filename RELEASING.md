# Releasing

A release is the native port (`port/`) with the editor, one package for each system. GitHub Actions builds the
packages into a **draft**; a person tests those files and publishes the draft. Nothing is published by a push.

The first public one, [0.5.0-beta4](https://github.com/KarlClinckspoor/Ultima8_DecompPort/releases/tag/0.5.0-beta4), was
for Linux only and made by hand; [0.5.0](https://github.com/KarlClinckspoor/Ultima8_DecompPort/releases/tag/0.5.0) was the first for all three. 0.1.0 to 0.4.0 were of [the older port](#the-older-port).

| Package | Built by | Where |
| --- | --- | --- |
| `ultima8-VERSION-linux-x64.tar.gz` | `tools/package/linux.sh` | Linux, in an Ubuntu 22.04 folder |
| `ultima8-VERSION-windows-x64.zip` | `tools/package/windows-port.sh`, then `windows.sh` | the game on Linux with mingw-w64, the editor on Windows in MSYS2 UCRT64 |
| `ultima8-VERSION-macos.zip` | `tools/package/macos.sh` | a Mac; for Apple silicon and Intel in one |

Each holds the game, `u8edit`, their libraries, the example mods, a `README.txt` (from `tools/package/README*.txt`) and
`LICENSES/`. None holds anything of the game's own: players need their copy. The scripts check that at their end.

## Making one

1. **Test** the commit: the replays (`tests/replay/README.md`), `tools/porttest.py` and the editor's tests.
2. **Write the notes**: a `## VERSION` section at the top of `CHANGELOG.md`, for players. Commit and push it.
3. **Run the workflow**: Actions > Release > Run workflow, with the version (such as `0.5.1`). It stops if the
   version has a release or a draft, or no notes. A version with a `-` becomes a pre-release.
4. **Test the draft's own files.** GitHub has no game data, so this is done here:
   - Linux: both programs from the unpacked package, and the sessions;
   - Windows: the sessions under Wine, `python3 tools/test.py --port FOLDER/u8port.exe`, and someone plays it on a real
     Windows, with sound. The editor's window does not open in Wine 10, which lacks a function that Qt calls
     (`WcsCreateIccProfile`): try it on Windows;
   - macOS: someone with a Mac starts both programs. Until then its README and the notes call it untested.
5. **Publish** the draft on GitHub. That makes the tag, on the commit that the packages' `README.txt` names.

If a test fails, delete the draft, fix it, and run the workflow again.

The jobs for macOS run on both kinds of Mac and build the same package, for both processors. The release takes the one built on Apple
silicon, or Intel's when GitHub has no Apple silicon free and cancels that job (after 15 minutes).

## Test packages without a release

The `packages` workflow (Actions > packages > Run workflow) builds the same files and keeps them as the run's artifacts.
It also runs after a push that changes how they are built. For Linux alone, here:

```sh
git submodule update --init
tools/package/linux.sh VERSION          # dist/ultima8-VERSION-linux-x64.tar.gz
```

It is built in an Ubuntu 22.04 folder that `tools/package/ubuntu-root.sh` makes in `build/` the first time (about 2 GB; it
needs bubblewrap, not root), so it runs with glibc 2.35 or newer. `--here` uses this computer's compiler and Qt instead.
Build it from a commit: `README.txt` names the commit, and says so when there were changes on top.

**macOS signing.** The apps are signed ad hoc, not with a developer's name, so macOS stops them at the first start, and
their README says how to go on. Signing and notarising them needs a paid Apple developer account.

## The older port

0.1.0 to 0.4.0 were of `ultima8-portable/` and the editor. Their tags are here, but their releases no longer are.
`VERSION` holds the last number and starts nothing.

### What a release was

One version for both programs, `MAJOR.MINOR.PATCH` (no `v`: the first release is `0.1.0`), as
a git tag on `master` and a GitHub release with these packages:

| Package | What | Built on |
| --- | --- | --- |
| `ultima8-VERSION-windows-x64.zip` | `Ultima8.exe`, one file | Linux, cross-compiled with mingw-w64 |
| `ultima8-VERSION-linux-x64.tar.gz` | `Ultima8`, one file | Linux (clang) |
| `u8edit-VERSION-windows-x64.zip` | `u8edit.exe` with Qt's DLLs | Windows, MSYS2 UCRT64 |
| `u8edit-VERSION-linux-x64.tar.gz` | `u8edit` with Qt in `lib/` and `plugins/`, started by `./u8edit` | Linux |

Each holds a `README.txt` (from `ultima8-portable/tools/release/README-*.txt`) and a
`LICENSES/` folder: the licenses of the libraries inside (libmatoya MIT; Munt's mt32emu and
Nuked OPL3, LGPL 2.1; Qt, LGPL 3, as separate libraries) and where the source is. No package
holds anything of the game: players need their own copy.

While the version is 0.x, the minor number goes up for new features and the patch number for
fixes. A recording made by one version replays in another only if the game's behaviour did
not change; say so in the notes when it did.

#### Compatibility

- **Linux:** the packages are built on Ubuntu 24.04 and need glibc 2.38 and libstdc++ from
  GCC 12 or newer. The editor carries its Qt (and ICU, HarfBuzz, xcb utilities, ...) but uses
  the system's C and C++ run-times, OpenGL, X11, fontconfig, GLib and D-Bus, as AppImages do.
  To reach older systems, build on an older distribution.
- **Windows:** 10 or 11, 64-bit. The port's mingw build draws with Vulkan only (libmatoya's
  Direct3D renderers need Microsoft's shader compiler). The editor runs on the Qt that MSYS2
  ships.

### Making one

The workflow that did it builds the native port now. The same scripts still make the packages, into `dist/`:

```sh
ultima8-portable/tools/release/linux.sh VERSION          # Linux: the port and the editor
ultima8-portable/tools/release/windows-port.sh VERSION   # Linux, with mingw-w64: the port for Windows
ultima8-portable/tools/release/windows-editor.sh VERSION # Windows, in MSYS2 UCRT64: the editor
```

### Scripts

`ultima8-portable/tools/release/`:

| Script | Does |
| --- | --- |
| `common.sh` | the paths, the version and the `LICENSES/` folder, for the others |
| `linux.sh` | builds the port and the editor and packs them; bundles Qt for the editor |
| `windows-port.sh` | cross-compiles the port with `cmake/mingw-w64.cmake` and zips it (needs `glslangValidator` for libmatoya's Vulkan shaders) |
| `windows-editor.sh` | builds the editor in MSYS2, runs `windeployqt6`, adds the DLLs it leaves out, zips it |
| `notes.sh` | prints a version's section of `CHANGELOG.md` |

Builds go to `build/release/` and packages to `dist/`, both ignored by git.

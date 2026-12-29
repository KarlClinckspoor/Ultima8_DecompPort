#!/usr/bin/env bash
# The native port for Windows x64, built on Linux with mingw-w64: u8port.exe and its DLLs, in OUTDIR. It is one
# half of the Windows package; windows.sh adds the editor.
#
#   tools/package/windows-port.sh OUTDIR
#
# Needs mingw-w64 (posix threads), cmake, ninja and pkg-config. It is not built on Windows, where the headers'
# tree (tools/portmeasure.py) cannot be: it has links, and file names with a backslash.
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
OUT="$(mkdir -p "${1:?usage: windows-port.sh OUTDIR}" && cd "$1" && pwd)"
cd "$REPO"
work=build/package/windows
mkdir -p "$work/tmp"
export TMPDIR="$REPO/$work/tmp"
CMAKE_TOOLCHAIN_FILE="$REPO/tools/package/mingw-w64.cmake" sh exhume/tools/setup-libs.sh "$work/libs"
python3 tools/portlink.py --cxx x86_64-w64-mingw32-g++-posix --cc x86_64-w64-mingw32-gcc-posix \
	--libs "$REPO/$work/libs" --opl "$REPO/ultima8-portable/third_party/nuked-opl3" --link "$OUT/u8port.exe"
cp "$work/libs/bin/SDL3.dll" "$work/libs/bin/libmt32emu-2.dll" "$OUT/"
cp "$work/libs/share/licenses/SDL3/LICENSE.txt" "$OUT/SDL3-zlib.txt"
x86_64-w64-mingw32-strip --strip-unneeded "$OUT"/*.dll

# Checks: it loads nothing but its own DLLs and Windows's, and it names no folder of this computer.
bad=0
if x86_64-w64-mingw32-objdump -p "$OUT"/*.exe "$OUT"/*.dll | sed -n 's/^\s*DLL Name: //p' | sort -uf \
	| grep -viE '^(SDL3|libmt32emu-2|kernel32|user32|gdi32|advapi32|shell32|ole32|oleaut32|ws2_32|winmm|version|setupapi|imm32|msvcrt)\.dll$'; then
	echo "windows-port.sh: a DLL that is not in the package" >&2; bad=1
fi
if grep -laF "$REPO" "$OUT"/*.exe "$OUT"/*.dll; then echo "windows-port.sh: a path of this computer in it" >&2; bad=1; fi
exit $bad

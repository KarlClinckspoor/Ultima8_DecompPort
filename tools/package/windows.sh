#!/usr/bin/env bash
# The Windows package of the native port and the editor, dist/ultima8-VERSION-windows-x64.zip. Run it in
# MSYS2's UCRT64 terminal, with the port that windows-port.sh built on Linux in PORTDIR:
#
#   tools/package/windows.sh VERSION PORTDIR
#
# Needs: pacman -S --needed git zip mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-tools}
# It publishes nothing. No file of the game goes in, which the end checks. GitHub does both halves:
# .github/workflows/packages.yml.
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
VERSION="${1:?usage: windows.sh VERSION PORTDIR}"
PORT="$(cd "${2:?usage: windows.sh VERSION PORTDIR}" && pwd)"
[[ "$VERSION" =~ ^[A-Za-z0-9._-]+$ ]] || { echo "windows.sh: $VERSION is no version" >&2; exit 1; }
cd "$REPO"
COMMIT="$(git rev-parse HEAD)$([ -z "$(git status --porcelain -uno)" ] || echo ', with changes')"
work=build/package/windows
name="ultima8-$VERSION-windows-x64"
dir="$work/$name"
mkdir -p "$work" dist

cmake -S ultima8-portable/editor -B "$work/editor" -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build "$work/editor" --target u8edit
rm -rf "$dir"
mkdir -p "$dir/mods" "$dir/LICENSES"
cp "$PORT/u8port.exe" "$PORT"/*.dll "$work/editor/u8edit.exe" "$dir/"
strip "$dir/u8edit.exe"
cp -r "$work/editor/languages" "$dir/languages"
# only what git has: a mod someone is trying out in that folder stays out
git ls-files -z 'ultima8-portable/editor/mods/*.u8mod' | xargs -0 cp -t "$dir/mods/"

# Qt's DLLs and plug-ins; then what these load of UCRT64's own, which windeployqt leaves out for MSYS2
deploy="$(command -v windeployqt6 || command -v windeployqt)"
"$deploy" --no-translations --no-compiler-runtime "$dir/u8edit.exe"
while :; do
	added=0
	while read -r dll; do
		[ -e "$dir/$(basename "$dll")" ] || { cp "$dll" "$dir/"; added=1; }
	done < <(find "$dir" -iname '*.dll' -o -name u8edit.exe | xargs -d '\n' ldd 2>/dev/null | grep -i '/ucrt64/' | awk '{print $3}' | sort -u)
	[ $added = 1 ] || break
done

sed "s/@VERSION@/$VERSION/g; s/@COMMIT@/$COMMIT/g; s/\$/\r/" tools/package/README-windows.txt > "$dir/README.txt"
cp exhume/LICENSE "$dir/LICENSES/Exhume-MIT.txt"
cp "$PORT/SDL3-zlib.txt" "$dir/LICENSES/"
cp ultima8-portable/third_party/munt/mt32emu/COPYING.LESSER.txt "$dir/LICENSES/mt32emu-LGPL-2.1.txt"
cp ultima8-portable/third_party/nuked-opl3/LICENSE "$dir/LICENSES/nuked-opl3-LGPL-2.1.txt"
cp ultima8-portable/tools/release/QT-LGPL.txt "$dir/LICENSES/Qt-LGPL-3.txt"
# the texts of MSYS2's libraries that came along with Qt
for dll in "$dir"/*.dll; do
	pkg="$(pacman -Qqo "/ucrt64/bin/$(basename "$dll")" 2>/dev/null)" || continue
	short="${pkg#mingw-w64-ucrt-x86_64-}"
	[ -d "/ucrt64/share/licenses/$short" ] && cp -r "/ucrt64/share/licenses/$short" "$dir/LICENSES/"
done
# COPYING.LIB is a text, but has the name of a library, which the check below stops
find "$dir/LICENSES" -name '*.LIB' -exec mv {} {}.txt \;
cat > "$dir/LICENSES/SOURCE.txt" <<NOTE
Built from https://github.com/KarlClinckspoor/Ultima8_DecompPort at commit
$COMMIT,
with Exhume at the commit its submodule names. SDL3 and libmt32emu are built from the tags in
exhume/tools/setup-libs.sh; Nuked OPL3's source is in ultima8-portable/third_party.
Qt and the other DLLs are MSYS2's own, unchanged: https://packages.msys2.org
Those under the LGPL can be replaced by other builds of the same version.
NOTE

# Checks: every DLL is in the package or Windows's, both programs start, and no file is the game's.
bad=0
alone="$PWD/$dir:/c/Windows/System32:/c/Windows"	# not UCRT64's folder: its DLLs would stand in for a missing one
PATH="$alone" "$dir/u8port.exe" --help > /dev/null || { echo "windows.sh: u8port does not start" >&2; bad=1; }
rc=0; PATH="$alone" "$dir/u8edit.exe" --changes --data no-such-folder || rc=$?
[ $rc = 2 ] || { echo "windows.sh: u8edit does not start ($rc; it should say that there is no such folder: 2)" >&2; bad=1; }
[ -e "$dir/platforms/qwindows.dll" ] || { echo "windows.sh: no Qt platform plug-in" >&2; bad=1; }
if find "$dir" -type f | grep -iE '\.(flx|skf|pal|xmi|dat|rom|adv|drv|obj|lib|[0-9]{3})$'; then
	echo "windows.sh: a file that may be the game's" >&2; bad=1
fi
[ $bad = 0 ] || exit 1
rm -f "dist/$name.zip"
(cd "$work" && zip -qr "$REPO/dist/$name.zip" "$name")
echo "dist/$name.zip: $(du -h "dist/$name.zip" | cut -f1)"

#!/usr/bin/env bash
# The macOS package of the native port and the editor, for Apple silicon and Intel in one:
# dist/ultima8-VERSION-macos.zip. Run it on a Mac:
#
#   tools/package/macos.sh VERSION QT      QT: a universal Qt 6, such as aqtinstall's .../6.8.3/macos
#
# Needs Xcode's command-line tools, cmake, ninja, pkg-config and python3. Homebrew's Qt will not do: it is for
# one processor. The apps are signed ad hoc, which Apple silicon asks of every program, not with a developer's
# name. It publishes nothing. No file of the game goes in, which the end checks. GitHub runs it:
# .github/workflows/packages.yml.
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
VERSION="${1:?usage: macos.sh VERSION QT}"
QT="$(cd "${2:?usage: macos.sh VERSION QT}" && pwd)"
[[ "$VERSION" =~ ^[A-Za-z0-9._-]+$ ]] || { echo "macos.sh: $VERSION is no version" >&2; exit 1; }
cd "$REPO"
COMMIT="$(git rev-parse HEAD)$([ -z "$(git status --porcelain -uno)" ] || echo ', with changes')"
work=build/package/macos
name="ultima8-$VERSION-macos"
dir="$work/$name"
mkdir -p "$work" dist
export MACOSX_DEPLOYMENT_TARGET=12.0

SETUP_MACOS_ARCHS="arm64;x86_64" sh exhume/tools/setup-libs.sh "$work/libs"
for arch in arm64 x86_64; do
	python3 tools/portlink.py --arch $arch --link "$work/u8port-$arch" --libs "$REPO/$work/libs" \
		--opl "$REPO/ultima8-portable/third_party/nuked-opl3" --rpath '@executable_path/../Frameworks'
done
lipo -create "$work/u8port-arm64" "$work/u8port-x86_64" -output "$work/u8port"
cmake -S ultima8-portable/editor -B "$work/editor" -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_PREFIX_PATH="$QT" "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
cmake --build "$work/editor" --target u8edit

plist() {	# plist APP PROGRAM TITLE ID
	cat > "$1/Contents/Info.plist" <<XML
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleExecutable</key><string>$2</string>
<key>CFBundleName</key><string>$3</string>
<key>CFBundleIdentifier</key><string>$4</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
<key>CFBundleShortVersionString</key><string>$VERSION</string>
<key>CFBundleVersion</key><string>$VERSION</string>
<key>LSMinimumSystemVersion</key><string>$MACOSX_DEPLOYMENT_TARGET</string>
<key>NSHighResolutionCapable</key><true/>
<key>NSPrincipalClass</key><string>NSApplication</string>
</dict></plist>
XML
	plutil -lint -s "$1/Contents/Info.plist"
}
put_port() {	# the game's program and its libraries into APP
	mkdir -p "$1/Contents/MacOS" "$1/Contents/Frameworks"
	cp "$work/u8port" "$1/Contents/MacOS/"
	cp -L "$work/libs/lib/libSDL3.0.dylib" "$work/libs/lib/libmt32emu.2.dylib" "$1/Contents/Frameworks/"
}

rm -rf "$dir"
mkdir -p "$dir/mods" "$dir/LICENSES"
game="$dir/Ultima VIII.app" editor="$dir/u8edit.app"
put_port "$game"
plist "$game" u8port "Ultima VIII" io.github.karlclinckspoor.u8port
cp -R "$work/editor/u8edit.app" "$editor"
"$QT/bin/macdeployqt" "$editor"
plist "$editor" u8edit u8edit io.github.karlclinckspoor.u8edit
# codesign takes all in MacOS/ for programs
mkdir -p "$editor/Contents/Resources"
mv "$editor/Contents/MacOS/languages" "$editor/Contents/Resources/languages"
# The editor starts the port beside it (F5). It has one of its own, since macOS may run a downloaded app from
# a place where its neighbours are not.
put_port "$editor"
for app in "$game" "$editor"; do codesign --force --deep --sign - "$app"; done
git ls-files -z 'ultima8-portable/editor/mods/*.u8mod' | xargs -0 -I{} cp {} "$dir/mods/"

sed "s/@VERSION@/$VERSION/g; s/@COMMIT@/$COMMIT/g" tools/package/README-macos.txt > "$dir/README.txt"
cp exhume/LICENSE "$dir/LICENSES/Exhume-MIT.txt"
cp "$work/libs/share/licenses/SDL3/LICENSE.txt" "$dir/LICENSES/SDL3-zlib.txt"
cp ultima8-portable/third_party/munt/mt32emu/COPYING.LESSER.txt "$dir/LICENSES/mt32emu-LGPL-2.1.txt"
cp ultima8-portable/third_party/nuked-opl3/LICENSE "$dir/LICENSES/nuked-opl3-LGPL-2.1.txt"
cp ultima8-portable/tools/release/QT-LGPL.txt "$dir/LICENSES/Qt-LGPL-3.txt"
cat > "$dir/LICENSES/SOURCE.txt" <<NOTE
Built from https://github.com/KarlClinckspoor/Ultima8_DecompPort at commit
$COMMIT,
with Exhume at the commit its submodule names. SDL3 and libmt32emu are built from the tags in
exhume/tools/setup-libs.sh; Nuked OPL3's source is in ultima8-portable/third_party.
Qt is the Qt Project's own build, unchanged: https://download.qt.io/official_releases/qt/
Those under the LGPL can be replaced by other builds of the same version.
NOTE

# Checks: both processors in every program and library, nothing loaded from this computer, both programs start,
# and no file is the game's.
bad=0
while IFS= read -r -d '' f; do
	file -b "$f" | grep -q Mach-O || continue
	lipo "$f" -verify_arch arm64 x86_64 || { echo "macos.sh: $f lacks a processor" >&2; bad=1; }
	if otool -L "$f" | grep '^	' | grep -vE '^	(/usr/lib/|/System/|@)'; then echo "macos.sh: $f loads what is not in the package" >&2; bad=1; fi
	if otool -l "$f" | grep -A2 LC_RPATH | grep -F "path /Users"; then echo "macos.sh: $f: a run path leads out of the package" >&2; bad=1; fi
done < <(find "$dir" -type f -print0)
for app in "$game" "$editor"; do codesign --verify --deep --strict "$app" || bad=1; done
for arch in arm64 x86_64; do
	arch -$arch /usr/bin/true 2>/dev/null || { echo "macos.sh: this Mac does not run $arch programs: not started"; continue; }
	for app in "$game" "$editor"; do
		arch -$arch "$app/Contents/MacOS/u8port" --help > /dev/null || { echo "macos.sh: u8port ($arch) does not start" >&2; bad=1; }
	done
	rc=0; arch -$arch "$editor/Contents/MacOS/u8edit" --changes --data no-such-folder || rc=$?
	[ $rc = 2 ] || { echo "macos.sh: u8edit ($arch) does not start ($rc; it should say that there is no such folder: 2)" >&2; bad=1; }
done
if find "$dir" -type f | grep -iE '\.(flx|skf|pal|xmi|exe|dll|dat|rom|adv|drv|obj|lib|[0-9]{3})$'; then
	echo "macos.sh: a file that may be the game's" >&2; bad=1
fi
[ $bad = 0 ] || exit 1
rm -f "dist/$name.zip"
ditto -c -k --norsrc --noextattr --keepParent "$dir" "dist/$name.zip"
echo "dist/$name.zip: $(du -h "dist/$name.zip" | cut -f1)"

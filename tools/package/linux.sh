#!/usr/bin/env bash
# The Linux package of the native port (source/ and port/) and the editor, one .tar.gz in dist/:
#
#   tools/package/linux.sh VERSION            build it in an Ubuntu 22.04 folder (ubuntu-root.sh)
#   tools/package/linux.sh VERSION --here     build it with this computer's compiler and Qt
#
# It publishes nothing and has nothing to do with VERSION and tools of the older port's releases
# (RELEASING.md). No file of the game goes in, which the end checks.
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
VERSION="${1:?usage: linux.sh VERSION [--here]}"
[[ "$VERSION" =~ ^[A-Za-z0-9._-]+$ ]] || { echo "linux.sh: $VERSION is no version" >&2; exit 1; }
cd "$REPO"
# asked here: a worktree's git folder is outside what the Ubuntu folder sees
COMMIT="${COMMIT:-$(git rev-parse HEAD)$([ -z "$(git status --porcelain -uno)" ] || echo ', with changes')}"
MODS="${MODS:-$(git ls-files 'ultima8-portable/editor/mods/*.u8mod' | tr '\n' ' ')}"
read -ra mods <<< "$MODS"
[ ${#mods[@]} -gt 0 ] || { echo "linux.sh: no example mods" >&2; exit 1; }
if [ "${2:-}" != --here ]; then
	exec tools/package/ubuntu-root.sh env COMMIT="$COMMIT" MODS="$MODS" bash tools/package/linux.sh "$VERSION" --here
fi

# each system's builds apart: their libraries differ
work="build/package/$(. /etc/os-release && echo "$ID-$VERSION_ID")"
name="ultima8-$VERSION-linux-x64"
dir="$work/$name"
mkdir -p "$work/tmp" dist
export TMPDIR="$REPO/$work/tmp"

sh exhume/tools/setup-libs.sh "$work/libs"
cmake -S ultima8-portable/editor -B "$work/editor" -G Ninja -DCMAKE_BUILD_TYPE=Release > "$work/cmake.log"
python3 tools/portlink.py --link "$work/u8port" --libs "$REPO/$work/libs" --opl ultima8-portable/third_party/nuked-opl3 \
	--rpath '$ORIGIN/../lib'
cmake --build "$work/editor" --target u8edit

rm -rf "$dir"
mkdir -p "$dir/bin" "$dir/lib" "$dir/plugins" "$dir/LICENSES"
cp "$work/u8port" "$work/editor/u8edit" "$dir/bin/"
strip "$dir/bin/u8edit"
cp -L "$work/libs/lib/libSDL3.so.0" "$work/libs/lib/libmt32emu.so.2" "$dir/lib/"
strip --strip-unneeded "$dir"/lib/*

# Qt and its plug-ins. What every desktop has stays the system's, as in AppImages and as in
# ultima8-portable/tools/release/linux.sh, whose lists these are.
qtplugins="$(qmake6 -query QT_INSTALL_PLUGINS 2>/dev/null || qtpaths6 --query QT_INSTALL_PLUGINS)"
for p in platforms/libqxcb.so platforms/libqwayland-generic.so platforms/libqwayland-egl.so platforms/libqwayland.so \
	platforms/libqoffscreen.so xcbglintegrations wayland-shell-integration wayland-decoration-client \
	wayland-graphics-integration-client imageformats platforminputcontexts; do
	[ -e "$qtplugins/$p" ] || continue
	mkdir -p "$dir/plugins/$(dirname "$p")"
	cp -a "$qtplugins/$p" "$dir/plugins/$(dirname "$p")/"
done
system='^(linux-vdso|ld-linux.*|libc|libm|libdl|libpthread|librt|libresolv|libutil|libstdc\+\+|libgcc_s|libGL|libGLX|libGLdispatch|libEGL|libOpenGL|libgbm|libdrm|libX11|libX11-xcb|libxcb|libxcb-glx|libxcb-dri[23]|libxcb-present|libxcb-sync|libXau|libXdmcp|libXext|libXrender|libfontconfig|libfreetype|libexpat|libz|libglib-2\.0|libgobject-2\.0|libgthread-2\.0|libgio-2\.0|libgmodule-2\.0|libdbus-1|libsystemd|libudev|libasound|libwayland-client|libwayland-cursor|libwayland-egl|libffi|libselinux|libmount|libblkid|libpcre2-8|libcap|libgcrypt|libgpg-error|liblzma|liblz4|libbsd|libmd|libzstd|libuuid)\.so'
bundle() {	# the libraries FILES load, and those these load
	local lib base
	for lib in $(ldd "$@" 2>/dev/null | awk '/=> \//{print $3}' | sort -u); do
		base="$(basename "$lib")"
		[[ "$base" =~ $system ]] || [ -e "$dir/lib/$base" ] || cp -L "$lib" "$dir/lib/"
	done
}
mapfile -t files < <(echo "$dir/bin/u8edit"; find "$dir/plugins" -name '*.so')
bundle "${files[@]}"
printf '[Paths]\nPrefix=..\nPlugins=plugins\n' > "$dir/bin/qt.conf"
cp -r "$work/editor/languages" "$dir/languages"
# The example mods: what they change and hashes of the code around it, nothing of the game's own.
# Only what git has: a mod someone is trying out in that folder stays out.
mkdir -p "$dir/mods"
cp "${mods[@]}" "$dir/mods/"

# The start scripts. The port has a home of its own: the older port also uses ~/.u8port. The editor
# reads the last game folder there (U8_HOME), and starts bin/u8port for File > Test in the Port.
cat > "$dir/u8port" <<'RUN'
#!/bin/sh
# Starts Ultima VIII. Saved games and settings are in ~/.u8port-beta, or in $U8PORT_HOME.
here="$(dirname "$(readlink -f "$0")")"
U8PORT_HOME="${U8PORT_HOME:-$HOME/.u8port-beta}" exec "$here/bin/u8port" "$@"
RUN
cat > "$dir/u8edit" <<'RUN'
#!/bin/sh
# Starts the editor with the Qt libraries in this folder.
here="$(dirname "$(readlink -f "$0")")"
U8_HOME="${U8_HOME:-${U8PORT_HOME:-$HOME/.u8port-beta}}"
LD_LIBRARY_PATH="$here/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export U8_HOME LD_LIBRARY_PATH
exec "$here/bin/u8edit" "$@"
RUN
chmod +x "$dir/u8port" "$dir/u8edit"

sed "s/@VERSION@/$VERSION/g; s/@COMMIT@/$COMMIT/g" tools/package/README.txt > "$dir/README.txt"
cp exhume/LICENSE "$dir/LICENSES/Exhume-MIT.txt"
cp "$work/libs/share/licenses/SDL3/LICENSE.txt" "$dir/LICENSES/SDL3-zlib.txt"
cp ultima8-portable/third_party/munt/mt32emu/COPYING.LESSER.txt "$dir/LICENSES/mt32emu-LGPL-2.1.txt"
cp ultima8-portable/third_party/nuked-opl3/LICENSE "$dir/LICENSES/nuked-opl3-LGPL-2.1.txt"
cp ultima8-portable/tools/release/QT-LGPL.txt "$dir/LICENSES/Qt-LGPL-3.txt"
# the texts of the distribution's libraries that came along with Qt
if command -v dpkg > /dev/null; then
	for lib in "$dir"/lib/*; do
		owner="$(dpkg -S "*/$(basename "$lib")" 2>/dev/null | head -1 | cut -d: -f1)" || true
		[ -z "$owner" ] || cp -L "/usr/share/doc/$owner/copyright" "$dir/LICENSES/$owner.txt" 2>/dev/null || true
	done
fi
cat > "$dir/LICENSES/SOURCE.txt" <<NOTE
Built from https://github.com/KarlClinckspoor/Ultima8_DecompPort at commit
$COMMIT,
with Exhume at the commit its submodule names. SDL3 and libmt32emu are built from the tags in
exhume/tools/setup-libs.sh; Nuked OPL3's source is in ultima8-portable/third_party.
Qt and the other libraries in lib/ are Ubuntu's own, unchanged: https://packages.ubuntu.com
Those under the LGPL can be replaced by other builds of the same version.
NOTE

# Checks: everything loads, nothing points into this computer, and no file is the game's.
bad=0
while read -r f; do
	if LD_LIBRARY_PATH="$dir/lib" ldd "$f" | grep 'not found'; then echo "linux.sh: $f lacks a library" >&2; bad=1; fi
done < <(find "$dir/bin" "$dir/lib" "$dir/plugins" -type f \( -name '*.so*' -o -name u8port -o -name u8edit \))
if readelf -d "$dir"/bin/u8port "$dir"/lib/* | grep -E 'R(UN)?PATH' | grep -v 'ORIGIN'; then
	echo "linux.sh: a run path leads out of the package" >&2; bad=1
fi
if find "$dir" -type f | grep -iE '\.(flx|skf|pal|xmi|exe|dll|dat|rom|adv|drv|obj|lib|[0-9]{3})$'; then
	echo "linux.sh: a file that may be the game's" >&2; bad=1
fi
[ $bad = 0 ] || exit 1
glibc="$({ find "$dir/bin" "$dir/lib" "$dir/plugins" -type f -exec objdump -T {} + 2>/dev/null || true; } | grep -oE 'GLIBC_[0-9.]+' | sort -uV | tail -1)"
tar -C "$work" --owner=0 --group=0 --numeric-owner -czf "dist/$name.tar.gz" "$name"
echo "dist/$name.tar.gz: $(du -h "dist/$name.tar.gz" | cut -f1), needs $glibc"

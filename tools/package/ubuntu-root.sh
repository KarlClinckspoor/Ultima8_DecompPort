#!/usr/bin/env bash
# An Ubuntu 22.04 folder to build the Linux package in, so that it runs on systems as old as that one
# (glibc 2.35), whatever this computer has. It needs bubblewrap and curl, and neither root nor Docker.
#
#   tools/package/ubuntu-root.sh             make build/ubuntu-22.04 (about 2 GB), once
#   tools/package/ubuntu-root.sh COMMAND...  run COMMAND in it, with this repository at its own path
#   tools/package/ubuntu-root.sh --packages  print what it installs, for GitHub's build, which has a container
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
ROOT="$REPO/build/ubuntu-22.04"
URL=https://cdimage.ubuntu.com/ubuntu-base/releases/22.04/release/ubuntu-base-22.04.5-base-amd64.tar.gz
SHA=242cd8898b33ea806ef5f13b1076ed7c76f9f989d18384452f7166692438ff1a
# the port's compiler and tools; what SDL3 needs for windows and sound; Qt 6 for the editor
PACKAGES="ca-certificates git clang cmake ninja-build pkg-config python3 binutils file
	libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev libxfixes-dev libxtst-dev
	libxkbcommon-dev libwayland-dev libdecor-0-dev libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev
	libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev
	qt6-base-dev qt6-wayland libqt6svg6-dev"

if [ "${1:-}" = --packages ]; then echo $PACKAGES; exit; fi

inside() {
	bwrap --bind "$ROOT" / --dev /dev --proc /proc --tmpfs /run --ro-bind "$(readlink -f /etc/resolv.conf)" /etc/resolv.conf \
		--bind "$REPO" "$REPO" --chdir "$REPO" --unshare-user --uid 0 --gid 0 --unshare-pid --die-with-parent \
		--clearenv --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin --setenv HOME /root --setenv LANG C.UTF-8 \
		--setenv DEBIAN_FRONTEND noninteractive "$@"
}

if [ ! -e "$ROOT/.ready" ]; then
	mkdir -p "$ROOT"
	base="$REPO/build/ubuntu-base.tar.gz"
	curl -fsSL -o "$base" "$URL"
	echo "$SHA  $base" | sha256sum -c --quiet
	tar -xzf "$base" -C "$ROOT" --no-same-owner
	rm "$base"
	# one user only is mapped, so apt cannot change to its own
	echo 'APT::Sandbox::User "root";' > "$ROOT/etc/apt/apt.conf.d/99one-user"
	inside apt-get -qq update
	# shellcheck disable=SC2086
	inside apt-get -qq install -y --no-install-recommends $PACKAGES
	inside apt-get -qq clean
	touch "$ROOT/.ready"
fi
[ $# -eq 0 ] || inside "$@"

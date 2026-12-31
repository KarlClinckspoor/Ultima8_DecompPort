#!/bin/sh
# The CI's private data as one encrypted file (exhume/docs/ci-bundle.md): what the port reads of your copy of the
# English game, and the saved games that some sessions start from (tools/rp.py golden leaves them in
# build/replay/golden-work). Of the game's programs only U8.EXE and AILXMI.DLL, which the port reads; no compiler:
# CI replays the sessions in the port only.
# With MANIFEST.txt and SHA256SUMS, tar.gz'ed and encrypted with age to the CI's public key: nothing in it can be read
# without the secret key (the repository secret U8_ASSETS_AGE_KEY). Commit the one file it writes to the private
# repository that keeps the bundles; tools/ci-fetch.sh gets it from there.
#
#     U8_GAMEDATA=.../ENGLISH U8_AGE_RECIPIENT=age1... sh tools/makebundle.sh [OUT]     default build/u8-ci-assets.tar.gz.age
#     U8_GAMEDATA=.../ENGLISH sh tools/makebundle.sh --list                             only what would be in it
set -e
cd "$(dirname "$0")/.."
[ -d "$U8_GAMEDATA/STATIC" ] || { echo "makebundle: U8_GAMEDATA is not the game's folder"; exit 2; }
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/game" "$tmp/made"
for d in STATIC USECODE SOUND SAVEGAME; do cp -r "$U8_GAMEDATA/$d" "$tmp/game/"; done
find "$tmp/game" -type f \( -iname '*.exe' -o -iname '*.dll' -o -iname '*.orig' \) -delete
for f in U8.EXE U8.INI AILXMI.DLL; do cp "$U8_GAMEDATA/$f" "$tmp/game/"; done
mkdir "$tmp/game/GAMEDAT"
touch "$tmp/game/GAMEDAT/empty"
for n in $(sed -n 's/^\[\(.*\)\]$/\1/p' tests/replay/sessions.toml); do
	from=build/replay/golden-work/$n/made/out/G
	[ -d "$from" ] || { echo "makebundle: $n has no made save (python3 tools/rp.py golden $n)"; exit 2; }
	mkdir -p "$tmp/made/$n/made/out"
	cp -r "$from" "$tmp/made/$n/made/out/G"
done
cat > "$tmp/MANIFEST.txt" <<EOF
Ultima VIII port: the CI's private data (tools/makebundle.sh, $(date -u +%Y-%m-%d)).
game/   what the port reads of the owner's copy of the game (English, 2.13): STATIC, USECODE, SOUND, SAVEGAME, U8.EXE, U8.INI, AILXMI.DLL
made/   the saved games that some sessions start from, by session
EOF
(cd "$tmp" && find game made MANIFEST.txt -type f | LC_ALL=C sort | xargs -d '\n' sha256sum > SHA256SUMS)
if [ "$1" = --list ]; then
	(cd "$tmp" && find game -type f -printf '%10s  %p\n' | LC_ALL=C sort -k2; du -sb made/* | sed 's/$/ (saves)/'; du -shc game made)
	exit
fi
OUT=${1:-build/u8-ci-assets.tar.gz.age}
[ -n "$U8_AGE_RECIPIENT" ] || { echo "makebundle: U8_AGE_RECIPIENT is not set (age-keygen -y KEYFILE prints a key's)"; exit 2; }
(cd "$tmp" && tar -czf - game made MANIFEST.txt SHA256SUMS) | age -r "$U8_AGE_RECIPIENT" -o "$OUT"
echo "makebundle: $OUT ($(wc -c < "$OUT") bytes, $(wc -l < "$tmp/SHA256SUMS") files)"

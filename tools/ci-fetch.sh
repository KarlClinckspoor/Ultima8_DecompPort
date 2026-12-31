#!/bin/sh
# CI: gets the private data (tools/makebundle.sh) from the private repository with the read-only deploy key
# (U8_ASSETS_DEPLOY_KEY), trusting only the SSH host keys that GitHub publishes, and unpacks it: the game in build/ci/game,
# the made saves in build/replay/golden-work. The age secret key (U8_ASSETS_AGE_KEY) reaches age on its standard input,
# never a file. Every file is checked against SHA256SUMS; only their count is printed.
#
#     U8_ASSETS_DEPLOY_KEY=... U8_ASSETS_AGE_KEY=... sh tools/ci-fetch.sh
#     U8_ASSETS_AGE_KEY=... sh tools/ci-fetch.sh BUNDLE       a bundle that is here
set -e
cd "$(dirname "$0")/.."
REPO=${U8_ASSETS_REPO:-KarlClinckspoor/u6port_testing}
FILE=u8-ci-assets.tar.gz.age
[ -n "$U8_ASSETS_AGE_KEY" ] || { echo "ci-fetch: U8_ASSETS_AGE_KEY is not set"; exit 2; }
umask 077
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
BUNDLE=$1
if [ -z "$BUNDLE" ]; then
	[ -n "$U8_ASSETS_DEPLOY_KEY" ] || { echo "ci-fetch: U8_ASSETS_DEPLOY_KEY is not set"; exit 2; }
	printf '%s\n' "$U8_ASSETS_DEPLOY_KEY" > "$T/key"
	for try in 1 2 3 4 5; do
		curl -fsSL ${GITHUB_TOKEN:+-H "Authorization: Bearer $GITHUB_TOKEN"} https://api.github.com/meta -o "$T/meta" && break
		echo "ci-fetch: api.github.com/meta failed (try $try)"
		sleep $((try * 5))
	done
	python3 -c "import json,sys; [print('github.com', k) for k in json.load(open(sys.argv[1]))['ssh_keys']]" "$T/meta" > "$T/hosts"
	GIT_SSH_COMMAND="ssh -i $T/key -o IdentitiesOnly=yes -o UserKnownHostsFile=$T/hosts -o StrictHostKeyChecking=yes" \
		git clone -q --depth 1 "git@github.com:$REPO.git" "$T/repo"
	rm -f "$T/key"
	BUNDLE=$T/repo/$FILE
fi
mkdir "$T/open"
printf '%s\n' "$U8_ASSETS_AGE_KEY" | age -d -i - "$BUNDLE" | tar -xzf - -C "$T/open"
if command -v sha256sum >/dev/null; then SUM=sha256sum; else SUM='shasum -a 256'; fi
(cd "$T/open" && $SUM --quiet -c SHA256SUMS) || { echo "ci-fetch: a file does not match SHA256SUMS"; exit 1; }
echo "ci-fetch: $(wc -l < "$T/open/SHA256SUMS") files checked"
rm -rf build/ci
mkdir -p build/ci build/replay/golden-work
mv "$T/open/game" build/ci/game
cp -R "$T/open/made/." build/replay/golden-work/

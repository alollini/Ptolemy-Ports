#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# sign-tag.sh TAG COMMIT: the version's tag, signed (SSH, the repository's secret SIGNING_KEY), so that GitHub shows
# "Verified". From ShapeShiftShaver's tools/ci/sign_tag.sh. The public key is a Signing key of Alex's account.
# sign-tag.sh --all: the tag of every release that has none yet; same commit, the release does not change.
set -euo pipefail
EMAIL=12020669+alollini@users.noreply.github.com
[ -n "${SIGNING_KEY:-}" ] || { echo "::error::The secret SIGNING_KEY is missing in this repository (Settings, Secrets and variables, Actions): nothing signed"; exit 1; }
D=$(mktemp -d); trap 'rm -rf "$D"' EXIT; umask 077
printf '%s\n' "$SIGNING_KEY" | tr -d '\r' > "$D/key"
ssh-keygen -y -P "" -f "$D/key" > "$D/key.pub" || { echo "::error::SIGNING_KEY is not a private key without passphrase (was the .pub file pasted?)"; exit 1; }
echo "$EMAIL $(cat "$D/key.pub")" > "$D/allowed"
G=(git -c user.name=alollini -c user.email=$EMAIL -c gpg.format=ssh -c gpg.ssh.program=ssh-keygen -c user.signingkey="$D/key" -c gpg.ssh.allowedSignersFile="$D/allowed")
sign() { # tag, commit
	"${G[@]}" tag -s -f -m "Ptolemy-Ports $1" "$1" "$2"
	"${G[@]}" tag -v "$1"
	git push --force origin "refs/tags/$1" # this one tag, never a branch
}
verdict() { gh api "repos/$GITHUB_REPOSITORY/git/tags/$(git rev-parse "refs/tags/$1")" --jq '.verification.reason' 2>/dev/null || echo unsigned; }
if [ "$1" = --all ]; then
	git fetch -q --force --tags origin
	for T in $(gh release list --limit 200 --json tagName --jq '.[].tagName'); do
		[ "$(git cat-file -t "refs/tags/$T")" = tag ] && [ "$(verdict "$T")" = valid ] || sign "$T" "$(git rev-parse "refs/tags/$T^{commit}")"
		echo "$T: GitHub says $(verdict "$T")"
	done
else
	sign "$1" "$2"
	echo "$1: GitHub says $(verdict "$1")"
fi

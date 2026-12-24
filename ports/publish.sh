#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# publish.sh FOLDER - the last step of the workflow: the release of the version in ports/version.h, with the downloads of
# the systems on which the machine started. As ShapeShiftShaver's: a release is never replaced; of the older ones, only
# those named in docs/releases-keep.txt stay (their git tags stay all).
set -euo pipefail
OUT=$(cd "$1" && pwd); cd "$(dirname "$0")/.."
V=$(sed -n 's/.*PP_VERSION "\(.*\)".*/\1/p' ports/version.h); NOTES=$(mktemp); FILES=()
[ "$GITHUB_REF" = refs/heads/main ] || { echo "a release is made from main only"; exit 1; }
cat "docs/release-notes/$V.md" > "$NOTES"
add() { # system, result of its build and start, its download
	if [ "$2" = success ]; then FILES+=("$OUT"/$3)
	else printf '\n**Not in this release: %s.** Its build, or its first start on a GitHub machine, failed.\n' "$1" >> "$NOTES"; fi
}
add Linux "$LINUX" '*linux*.run'
add Windows "$WINDOWS" '*windows*.zip'
add "Intel Macs" "$MACOS" '*macOS*.zip'
[ ${#FILES[@]} -gt 0 ] || { echo "nothing started: nothing to publish"; exit 1; }
ls -l "${FILES[@]}"
# GitHub refuses (403) a release on a commit that is no longer the last one when the workflow changed since
HEAD=$(git ls-remote origin refs/heads/main | cut -f1)
[ "$HEAD" = "$GITHUB_SHA" ] || { echo "main has moved on during this run: Run workflow again"; exit 1; }
[ -n "$(git ls-remote origin "refs/tags/$V")" ] || ports/sign-tag.sh "$V" "$GITHUB_SHA"
gh release create "$V" --verify-tag --prerelease --title "Ptolemy-Ports $V" --notes-file "$NOTES" "${FILES[@]}"
KEEP=$(sed -e 's/#.*//' -e 's/[[:space:]]//g' docs/releases-keep.txt | grep . || true)
gh release list --limit 200 --json tagName --jq '.[].tagName' | while read -r OLD; do
	[ "$OLD" = "$V" ] || grep -qx -- "$OLD" <<< "$KEEP" || gh release delete "$OLD" --yes < /dev/null
done

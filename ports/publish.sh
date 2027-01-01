#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# publish.sh FOLDER - the last step of the workflow: the release of the version in ports/version.h, with the downloads of
# the systems on which the machine started (Apple silicon: built, GitHub's machines have no hypervisor), and the settings for
# Tiger. As ShapeShiftShaver's: a release is never replaced; the one before stays too (Alex, 26 Dec), and those named in
# docs/releases-keep.txt; all git tags stay.
set -euo pipefail
OUT=$(cd "$1" && pwd); cd "$(dirname "$0")/.."
V=$(sed -n 's/.*PP_VERSION "\(.*\)".*/\1/p' ports/version.h); NOTES=$(mktemp); FILES=()
[ "$GITHUB_REF" = refs/heads/main ] || { echo "a release is made from main only"; exit 1; }
cat "docs/release-notes/$V.md" > "$NOTES"
add() { # system, result of its build and start, its download
	if [ "$2" = success ]; then FILES+=("$OUT"/$3)
	else printf '\n**Not in this release: %s.** Its build, or its first start on a GitHub machine, failed.\n' "$1" >> "$NOTES"; fi
}
add Linux "$LINUX" '*linux-x86_64.run'
add "the Raspberry Pi 5" "$ARM64" '*linux-arm64.run'
add Windows "$WINDOWS" '*windows*.zip'
if ls "$OUT"/*macOS-universal.zip > /dev/null 2>&1; then add Macs success '*macOS-universal.zip' # one for Intel and Apple silicon
else
	add "Intel Macs" "$MACOS" '*macOS-intel.zip'
	add "Apple silicon Macs" "$M4" '*macOS-apple-silicon.zip'
fi
[ ${#FILES[@]} -gt 0 ] || { echo "nothing started: nothing to publish"; exit 1; }
# "10.4.13 alollini" is in no release before Alex has tried it on a real G4 (ORCHESTRE 006, contract, 8). Then, here:
#   sh ports/tiger/app.sh "$T" && (cd "$T" && zip -q -X -r "$OUT/Tiger-10.4.13-alollini.zip" "10.4.13 alollini.app"), and in FILES below
T=$(mktemp -d); install -m 755 ports/tiger/classic-propre.command "$T/Classic propre.command"
(cd "$T" && zip -q -X "$OUT/Classic-propre.zip" "Classic propre.command")
cp ports/cleaner/System-Folder-Cleaner.zip "$OUT/" # the cleaners (Alex, 28 Dec): this one, in English and French, is also ShapeShiftShaver's
FILES+=("$OUT/System-Folder-Cleaner.zip" "$OUT/Classic-propre.zip")
ls -l "${FILES[@]}"
# GitHub refuses (403) a release on a commit that is no longer the last one when the workflow changed since
HEAD=$(git ls-remote origin refs/heads/main | cut -f1)
[ "$HEAD" = "$GITHUB_SHA" ] || { echo "main has moved on during this run: Run workflow again"; exit 1; }
[ -n "$(git ls-remote origin "refs/tags/$V")" ] || ports/sign-tag.sh "$V" "$GITHUB_SHA"
gh release create "$V" --verify-tag --prerelease --title "Ptolemy-Ports $V" --notes-file "$NOTES" "${FILES[@]}"
KEEP=$(sed -e 's/#.*//' -e 's/[[:space:]]//g' docs/releases-keep.txt | grep . || true)
BEFORE=$(gh release list --limit 200 --json tagName,createdAt --jq 'sort_by(.createdAt) | reverse | map(.tagName) | map(select(. != "'"$V"'")) | .[0] // empty')
gh release list --limit 200 --json tagName --jq '.[].tagName' | while read -r OLD; do
	[ "$OLD" = "$V" ] || [ "$OLD" = "$BEFORE" ] || grep -qx -- "$OLD" <<< "$KEEP" || gh release delete "$OLD" --yes < /dev/null
done

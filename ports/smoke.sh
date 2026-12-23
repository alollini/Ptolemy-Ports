#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# smoke.sh PROGRAM - does the machine start on this system? Without a window, 50 s: the firmware must reach its prompt,
# and its page must be, to the pixel, the one seen in the lab on Linux (at the prompt, or just before on a slow machine).
PROGRAM=$1; ROM=$(dirname "$0")/openbios-ppc; T=$(mktemp -d)
"$PROGRAM" --rom "$ROM" --interpreter --radeon-fast --cpu 7447a --ram-mb 1536 --network-user --shots "$T" 5 \
	--of 'auto-boot?=true' --seconds 50 > "$T/out.txt" 2> "$T/err.txt" || { echo "the machine stopped: $?"; tail -20 "$T/err.txt"; exit 1; }
sum() { if command -v sha256sum > /dev/null; then sha256sum < "$1"; else shasum -a 256 < "$1"; fi | cut -c1-16; }
LAST=$(ls "$T"/shot-*.ppm | sort | tail -1); S=$(sum "$LAST")
grep 'CPU type' "$T/out.txt"
case $S in
c2347080722c297d | 4c4ac98b43d837e3) echo "PASS: the firmware's page is the right one" ;;
*) echo "FAIL: another picture ($S) in $(basename "$LAST")"; tail -20 "$T/err.txt"; exit 1 ;;
esac

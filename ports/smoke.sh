#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# smoke.sh PROGRAM - does the machine start on this system? Without a window: the firmware must reach its prompt within
# three minutes, and its page must be, to the pixel, the one seen in the lab on Linux.
PROGRAM=$1; ROM=$(dirname "$0")/openbios-ppc; T=$(mktemp -d); N=0
"$PROGRAM" --rom "$ROM" --radeon-fast --cpu 7447a --ram-mb 1536 --network-user --shots "$T" 2 --of 'auto-boot?=true' \
	--seconds 180 > "$T/out.txt" 2> "$T/err.txt" &
P=$!
sum() { if command -v sha256sum > /dev/null; then sha256sum < "$1"; else shasum -a 256 < "$1"; fi | cut -c1-16; }
while [ $N -lt 180 ]; do
	sleep 2; N=$((N + 2)); LAST=$(ls "$T"/shot-*.ppm 2> /dev/null | sort | tail -1)
	if [ -n "$LAST" ] && [ "$(sum "$LAST")" = c2347080722c297d ]; then
		kill $P; grep 'CPU type' "$T/out.txt"
		echo "PASS: the firmware's page is the right one, after about $N s"; exit 0
	fi
	kill -0 $P 2> /dev/null || break
done
kill $P 2> /dev/null
echo "FAIL after $N s: the last picture is another one (${LAST:+$(sum "$LAST")} ${LAST:-none})"; tail -20 "$T/err.txt"; exit 1

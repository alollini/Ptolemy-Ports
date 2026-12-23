#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# tiger.sh DISK FOLDER [SECONDS] - the lab's real test: Mac OS X on a copy of DISK, without a window, a picture every 10
# seconds in FOLDER (shot-NNNN.ppm). The desktop is there after about 25 s. ENGINE: another program (Wine).
set -e
P=$(cd "$(dirname "$0")/.." && pwd); mkdir -p "$2"
[ -d "$2/disk.sparsebundle" ] || cp -a "$1" "$2/disk.sparsebundle"
"${ENGINE:-$P/build/ptolemy-ports}" --rom "$P/openbios-ppc" --radeon-fast --cpu 7447a --ram-mb 1536 --disk "$2/disk.sparsebundle" \
	--nvram "$2/nvram.bin" --network-user --shots "$2" 10 --of 'auto-boot?=true' --seconds "${3:-60}" > "$2/out.txt" 2> "$2/err.txt"
ls "$2"/shot-*.ppm | tail -1

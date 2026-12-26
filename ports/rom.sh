#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# rom.sh - makes ports/openbios-ppc, the machine's firmware, again from firmware/openbios. Kept in the repository so
# that a build need not fetch a PowerPC compiler: run it only when upstream changes its firmware (in the lab:
# apt install gcc-powerpc-linux-gnu fcode-utils xsltproc). Same date and compiler, same file: with gcc 13.3 and without
# the two changes below it is, to the byte, the one in Ptolemy 1.0.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); cp -R ../firmware/openbios/. "$T"
# The disk is asked every 20 us whether it is ready, not every ms: it answers in a tenth of one, a thousand times before
# Tiger. Same patience, 5 s. Tiger's desktop 2.6 s sooner (14.9 -> 12.3 s in the lab, 26 Dec).
sed -i '/BUSY_STAT/,/udelay/s/udelay(1000)/udelay(20)/; s/i < 5000; i++/i < 250000; i++/' "$T/drivers/ide.c"
[ "$(diff ../firmware/openbios/drivers/ide.c "$T/drivers/ide.c" | grep -c '^>')" = 2 ]
# A cpu node for a third and a fourth G4, each with its reset line (src/firmware.c, smp_gpio).
patch -s -p1 -d "$T" < four-cpus.patch
(cd "$T" && CROSS_COMPILE=powerpc-linux-gnu- config/scripts/switch-arch ppc && SOURCE_DATE_EPOCH=1792972800 make -j4) > "$T/log" 2>&1 || { tail -20 "$T/log"; exit 1; }
cp "$T/obj-ppc/openbios-qemu.elf" openbios-ppc; chmod 644 openbios-ppc; rm -rf "$T"
sha256sum openbios-ppc

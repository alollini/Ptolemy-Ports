#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# rom.sh - makes ports/openbios-ppc, the machine's firmware, again from firmware/openbios. Kept in the repository so
# that a build need not fetch a PowerPC compiler: run it only when upstream changes its firmware (in the lab:
# apt install gcc-powerpc-linux-gnu fcode-utils xsltproc). Same date and compiler, same file: with gcc 13.3 it is,
# to the byte, the one in Ptolemy 1.0.
set -e
cd "$(dirname "$0")"
T=$(mktemp -d); cp -R ../firmware/openbios/. "$T"
(cd "$T" && CROSS_COMPILE=powerpc-linux-gnu- config/scripts/switch-arch ppc && SOURCE_DATE_EPOCH=1792972800 make -j4) > "$T/log" 2>&1 || { tail -20 "$T/log"; exit 1; }
cp "$T/obj-ppc/openbios-qemu.elf" openbios-ppc; chmod 644 openbios-ppc; rm -rf "$T"
sha256sum openbios-ppc

#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# make.sh RETRO68-TOOLCHAIN PAQUET_SIT - builds the cleaner and packs it twice, here: System-Folder-Cleaner.sit for Mac OS 8.1 and 9 (it needs
# StuffIt Expander), System-Folder-Cleaner.zip for Tiger (a double click opens it in Classic). Both are kept in the repository: GitHub's
# machines have no Retro68. PAQUET_SIT: outils/paquet_sit.py of alollini/classic-mac-tools.
set -e
cd "$(dirname "$0")"; HERE=$PWD; B=$(mktemp -d); N="System Folder Cleaner"
cmake -S . -B "$B" -DCMAKE_TOOLCHAIN_FILE="$1/m68k-apple-macos/cmake/retro68.toolchain.cmake" > "$B/log" && make -C "$B" >> "$B/log"
python3 -I "$2" System-Folder-Cleaner.sit "$N" "app:$B/Cleaner.bin:$N:SFCl" "ascii:Read Me.txt:Read Me"
python3 -I - "$B/%Cleaner.ad" "$N" <<'P'
import sys, zipfile
double, n = sys.argv[1:]
with zipfile.ZipFile('System-Folder-Cleaner.zip', 'w', zipfile.ZIP_DEFLATED) as z:
    def put(name, data):
        z.writestr(zipfile.ZipInfo(name, (2026, 12, 28, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
    put('%s/%s' % (n, n), b'')
    put('__MACOSX/%s/._%s' % (n, n), open(double, 'rb').read())
    put('%s/Read Me.txt' % n, open('Read Me.txt', 'rb').read())
P
rm -rf "$B"; ls -l "$HERE"/System-Folder-Cleaner.*

#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# universal.sh INTEL.zip APPLE-SILICON.zip FOLDER - on a Mac: one Ptolemy-Ports for every Mac (Alex, 1 Jan 2027), of the two that the
# workflow has made. Each processor finds its own program in it; settings stay where each of them has them.
set -euo pipefail
OUT=$(cd "$3" && pwd); T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
ditto -x -k "$1" "$T/i"; ditto -x -k "$2" "$T/a"; cd "$(dirname "$0")/../.."
V=$(sed -n 's/.*PP_VERSION "\(.*\)".*/\1/p' ports/version.h); I="$T/i/Ptolemy-Ports $V"; A="$T/a/Ptolemy-Ports $V Apple silicon"
APP="$I/Ptolemy-Ports $V.app"; C="$APP/Contents"; ARM="$A/Ptolemy-Ports $V Apple silicon.app/Contents"
[ -d "$C" ] && [ -d "$ARM" ] || { echo "not two programs of $V"; exit 1; }
for f in openbios-ppc PtolemyTools.dmg; do cmp "$C/Resources/$f" "$ARM/Resources/$f"; done
for f in MacOS/ptolemy-ports Frameworks/SDL2.framework/Versions/A/SDL2; do
	${LIPO:-lipo} -create "$C/$f" "$ARM/$f" -output "$T/both"; cat "$T/both" > "$C/$f"
	${LIPO:-lipo} "$C/$f" -verify_arch x86_64 arm64
done
sed -i.old 's#<key>LSMinimumSystemVersion</key>.*#&\
	<key>LSMinimumSystemVersionByArchitecture</key><dict><key>x86_64</key><string>10.13.0</string><key>arm64</key><string>15.0.0</string></dict>#' "$C/Info.plist"
rm "$C/Info.plist.old"; grep -q ByArchitecture "$C/Info.plist"
{ sed "s/@VERSION@/$V/" ports/m4/universal.txt; echo; cat "$I/README.txt"; } > "$T/readme"; mv "$T/readme" "$I/README.txt"
codesign --force --sign - "$C/Frameworks/SDL2.framework"
codesign --force --sign - --entitlements epicycle/hv.entitlements "$APP" # the Mac's own hypervisor, for Apple silicon
codesign --verify --deep --strict "$APP"
ditto -c -k --keepParent "$I" "$OUT/Ptolemy-Ports-$V-macOS-universal.zip"; ls -l "$OUT"

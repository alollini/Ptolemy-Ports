#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# package.sh linux|windows|macos PROGRAM FOLDER - one download, ready to use, for one system
set -e
SYSTEM=$1; PROGRAM=$(cd "$(dirname "$2")" && pwd)/$(basename "$2"); mkdir -p "$3"; OUT=$(cd "$3" && pwd)
cd "$(dirname "$0")"
V=$(sed -n 's/.*PP_VERSION "\(.*\)".*/\1/p' version.h); T=$(mktemp -d); NAME="Ptolemy-Ports $V"
LICENSES="../LICENSE sss/imgui/LICENSE.txt"
case $(od -An -tx1 -j18 -N1 "$PROGRAM" | tr -d ' ') in b7) ARCH=arm64 MACHINE=aarch64 ;; *) ARCH=x86_64 MACHINE=x86_64 ;; esac # Linux: in the program's head
fill() { sed "s/@VERSION@/$V/g;s/@NUMBER@/${V#p}/g;s/@ARCH@/$ARCH/g;s/@MACHINE@/$MACHINE/g" "$1"; }
tools() { gzip -dc PtolemyTools.dmg.gz > "$1/PtolemyTools.dmg"; } # for a Mac without Ptolemy Tools: upstream's own disc (THIRD-PARTY.md)
case $SYSTEM in
linux) # installs itself, with the SDL 2 it was built with
	P=$T/p; mkdir -p "$P/lib"
	install -m 755 "$PROGRAM" "$P/ptolemy-ports"; strip "$P/ptolemy-ports"
	cp -L "$(ldd "$PROGRAM" | awk '/libSDL2-2.0/ {print $3}')" "$P/lib/"
	cp openbios-ppc icon/ptolemy-ports.png "$P/"; tools "$P"; cat $LICENSES > "$P/LICENSE"; fill package/README.txt > "$P/README.txt"
	tar -cz -C "$P" --owner=0 --group=0 . > "$T/payload"
	R=$OUT/Ptolemy-Ports-$V-linux-$ARCH.run
	fill package/header.sh | cat - "$T/payload" > "$R"; chmod +x "$R" ;;
windows) # one folder; the program holds its SDL 2
	P=$T/$NAME; mkdir -p "$P"
	cp "$PROGRAM" "$P/Ptolemy-Ports.exe"; ${STRIP:-strip} "$P/Ptolemy-Ports.exe"
	cp openbios-ppc "$P/"; tools "$P"; cat $LICENSES > "$P/LICENSE.txt"; fill package/README.txt > "$P/README.txt"
	sed -i 's/$/\r/' "$P/README.txt"
	(cd "$T" && zip -qr "$OUT/Ptolemy-Ports-$V-windows-x64.zip" "$NAME") ;;
macos) # $SDL: the SDL2.framework to carry; signed for this Mac only ("ad hoc"), not notarized
	APP="$T/$NAME/$NAME.app"; A=$APP/Contents; mkdir -p "$A/MacOS" "$A/Resources" "$A/Frameworks"
	fill package/Info.plist > "$A/Info.plist"; cp "$PROGRAM" "$A/MacOS/ptolemy-ports"; strip "$A/MacOS/ptolemy-ports"
	cp openbios-ppc icon/ptolemy-ports.icns "$A/Resources/"; tools "$A/Resources"
	cat $LICENSES > "$T/$NAME/LICENSE.txt"; fill package/README.txt > "$T/$NAME/README.txt"
	ditto --arch x86_64 "$SDL" "$A/Frameworks/SDL2.framework"; rm -rf "$A/Frameworks/SDL2.framework/Versions/A/Headers" "$A/Frameworks/SDL2.framework/Headers"
	codesign --force --sign - "$A/Frameworks/SDL2.framework"; codesign --force --sign - "$APP"
	codesign --verify --deep --strict "$APP"
	ditto -c -k --keepParent "$T/$NAME" "$OUT/Ptolemy-Ports-$V-macOS-intel.zip" ;;
*) echo "package.sh linux|windows|macos PROGRAM FOLDER"; exit 2 ;;
esac
rm -rf "$T"; ls -l "$OUT"

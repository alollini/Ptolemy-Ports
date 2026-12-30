#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# build.sh SDL2.framework FOLDER - on an Apple silicon Mac with Xcode: the program for Apple silicon.
# It is Ptolemy itself, dadanobel's engine and window (Metal, the Mac's own hypervisor), with what Ptolemy-Ports adds before and
# beside it: the settings, the shared folders, the USB disk, the history. A name, settings and preferences of its own: it reads and
# writes nothing of Ptolemy's. The engine is made by upstream's own script, tools/build-optics.sh, with ports/machine.c, block.c
# and net.c in the place of the three files that they include.
set -euo pipefail
SDL=$(cd "$1" && pwd); mkdir -p "$2"; OUT=$(cd "$2" && pwd)
cd "$(dirname "$0")/../.."; O=build/m4; rm -rf $O; mkdir -p $O/include
V=$(sed -n 's/.*PP_VERSION "\(.*\)".*/\1/p' ports/version.h); NAME="Ptolemy-Ports $V Apple silicon"
export MACOSX_DEPLOYMENT_TARGET=15.0
[ "$(uname -m)" = arm64 ] || { echo "an Apple silicon Mac is needed"; exit 1; }

S="-F$(dirname "$SDL") -I$SDL/Headers"
C="-std=gnu11 -O2 -Wall -D_DARWIN_C_SOURCE -DPP_M4 -Iinclude $S"
OURS=""
for f in main kind disks nfs tools history battery; do clang $C -c ports/$f.c -o $O/$f.o; OURS="$OURS $O/$f.o"; done
for f in settings companion alone computer usbdisk sss/imgui_unity; do
	clang++ -std=c++17 -O2 -w -DPP_M4 $S -c ports/$f.cpp -o $O/$(basename $f).o; OURS="$OURS $O/$(basename $f).o"
done
clang -fobjc-arc -O2 -Wall -Wextra $S -c ports/m4/m4.m -o $O/m4.o; OURS="$OURS $O/m4.o"

# The list of recent images is in Ptolemy's own preferences: here in ours.
sed 's/org\.ptolemy\.experimental/io.github.alollini.ptolemy-ports-arm/' include/guest_window_macos.h > $O/include/guest_window_macos.h
sed -e 's/ -Werror//g' -e 's/-Iinclude/-Ibuild\/m4\/include -Iinclude/g' \
	-e 's#-c "src/$unit.c" -o "$D/$unit.o" -pthread#-c "$(pp_unit $unit)" -o "$D/$unit.o" -pthread#' \
	-e 's#^set -eu$#set -eu; pp_unit() { case $1 in block) echo ports/block.c ;; net_user) echo ports/net.c ;; *) echo "src/$1.c" ;; esac; }#' \
	-e 's#^\( *\)src/firmware.c "\$D"/export.o#\1-DPP_M4 ports/machine.c $PP_OURS "$D"/export.o#' \
	-e 's#^icns=.*#icns=#' -e 's#^\[ -f assets/engine.icns.*##' -e 's#^plist=;.*#plist=#' tools/build-optics.sh > $O/engine.sh
[ "$(grep -c pp_unit $O/engine.sh)" = 2 ] && [ "$(grep -c 'ports/machine.c $PP_OURS' $O/engine.sh)" = 2 ] ||
	{ echo "tools/build-optics.sh is another one by now: look at this script"; exit 1; }
sed -i '' 's#^cd "$(dirname "$0")/.."#cd "'"$PWD"'"#' $O/engine.sh
ln -sfn "$(dirname "$SDL")" build/Frameworks # the script starts the program that it has made, to see it refuse a G5
PP_OURS="$OURS -F$(dirname "$SDL") -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks" \
	OPTICS_NO_TESTS=1 O=$O/optics OUT=$O/program sh $O/engine.sh

APP="$O/$NAME/$NAME.app"; A="$APP/Contents"; mkdir -p "$A/MacOS" "$A/Resources" "$A/Frameworks"
sed -e "s/@VERSION@/$V/;s/@NUMBER@/${V#p}/" -e 's/<string>Ptolemy-Ports</<string>Ptolemy-Ports Apple silicon</;s/alollini.ptolemy-ports</alollini.ptolemy-ports-arm</' \
	-e 's/<string>10.13</<string>15.0</' ports/package/Info.plist > "$A/Info.plist"
cp $O/program "$A/MacOS/ptolemy-ports"; cp ports/openbios-ppc ports/icon/ptolemy-ports.icns "$A/Resources/"
gzip -dc ports/PtolemyTools.dmg.gz > "$A/Resources/PtolemyTools.dmg"
ditto --arch arm64 "$SDL" "$A/Frameworks/SDL2.framework"; rm -rf "$A/Frameworks/SDL2.framework/Versions/A/Headers" "$A/Frameworks/SDL2.framework/Headers"
cp LICENSE "$O/$NAME/LICENSE.txt"; sed "s/@VERSION@/$V/" ports/m4/README.txt > "$O/$NAME/README.txt"
codesign --force --sign - "$A/Frameworks/SDL2.framework"
codesign --force --sign - --entitlements epicycle/hv.entitlements "$APP"
codesign --verify --deep --strict "$APP"
ditto -c -k --keepParent "$O/$NAME" "$OUT/Ptolemy-Ports-$V-macOS-apple-silicon.zip"; ls -l "$OUT"

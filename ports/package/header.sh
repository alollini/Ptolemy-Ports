#!/bin/sh
# Ptolemy-Ports @VERSION@ for Linux @ARCH@ (Debian 13, Q4OS, Raspberry Pi 5). Installs itself, no sudo (as ShapeShiftShaver).
#   sh Ptolemy-Ports-@VERSION@-linux-@ARCH@.run              install or update
#   sh Ptolemy-Ports-@VERSION@-linux-@ARCH@.run --uninstall  remove it
set -e
if [ "$(uname -m)" != @MACHINE@ ]; then
	echo "This download is for @ARCH@ computers, and this one is $(uname -m): take the other linux one (x86_64: Intel and AMD; arm64: Raspberry Pi 5)."
	exit 1
fi
APP="$HOME/.local/share/Ptolemy-Ports"
BIN="$HOME/.local/bin/ptolemy-ports"
MENU="$HOME/.local/share/applications/ptolemy-ports.desktop"
DESK="$(xdg-user-dir DESKTOP 2>/dev/null || true)"
[ -n "$DESK" ] && [ -d "$DESK" ] || DESK="$HOME/Desktop"
if [ "$1" = "--uninstall" ]; then
	rm -rf "$APP"; rm -f "$BIN" "$MENU" "$DESK/ptolemy-ports.desktop"
	echo "Ptolemy-Ports removed (settings in ~/.config/Ptolemy-Ports kept)."
	exit 0
fi
mkdir -p "$APP" "$HOME/.local/bin" "$HOME/.local/share/applications" "$DESK"
N=$(LC_ALL=C awk '/^__PAYLOAD__$/ { print NR + 1; exit }' "$0")
LC_ALL=C tail -n +"$N" "$0" | tar -xz -C "$APP"
cat > "$BIN" <<EOF2
#!/bin/sh
export LD_LIBRARY_PATH="$APP/lib\${LD_LIBRARY_PATH:+:\$LD_LIBRARY_PATH}"
exec "$APP/ptolemy-ports" "\$@"
EOF2
cat > "$MENU" <<EOF2
[Desktop Entry]
Type=Application
Name=Ptolemy-Ports
GenericName=PowerPC Mac emulator
Comment=Mac OS X on an emulated PowerPC G4
Exec=$BIN %f
Icon=$APP/ptolemy-ports.png
Terminal=false
Categories=System;Emulator;
StartupWMClass=ptolemy-ports
EOF2
cp -f "$MENU" "$DESK/ptolemy-ports.desktop"
chmod +x "$BIN" "$APP/ptolemy-ports" "$MENU" "$DESK/ptolemy-ports.desktop"
for t in kbuildsycoca tdebuildsycoca; do command -v $t >/dev/null 2>&1 && $t >/dev/null 2>&1 || true; done
command -v update-desktop-database >/dev/null 2>&1 && update-desktop-database "$HOME/.local/share/applications" >/dev/null 2>&1 || true
echo "Ptolemy-Ports @VERSION@ installed: menu entry (System), icon in $DESK, launcher $BIN"
echo "How to use it: $APP/README.txt"
exit 0
__PAYLOAD__

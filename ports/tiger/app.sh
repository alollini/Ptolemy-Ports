#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# app.sh FOLDER: "10.4.13 alollini.app" there: an application for Tiger whose program is the script beside this file, with Mail's helper. Nothing of
# Apple's in it. No Dock icon (LSUIElement): a script never tells the Dock that it has started, and the icon would jump for ever.
set -e
A="$1/10.4.13 alollini.app/Contents"
mkdir -p "$A/MacOS" "$A/Resources"
install -m 755 "$(dirname "$0")/mail/secure-mail" "$A/Resources/secure-mail"
install -m 644 "$(dirname "$0")/mail/mail-account.py" "$A/Resources/"
install -m 644 "$(dirname "$0")/mail/LICENSE.txt" "$A/Resources/secure-mail LICENSE.txt"
install -m 755 "$(dirname "$0")/10.4.13-alollini.command" "$A/MacOS/10.4.13-alollini"
printf 'APPL????' > "$A/PkgInfo"
cat > "$A/Info.plist" <<'END'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple Computer//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleExecutable</key>
	<string>10.4.13-alollini</string>
	<key>CFBundleIdentifier</key>
	<string>com.espacelollini.tiger-10-4-13</string>
	<key>CFBundleName</key>
	<string>10.4.13 alollini</string>
	<key>CFBundlePackageType</key>
	<string>APPL</string>
	<key>CFBundleSignature</key>
	<string>????</string>
	<key>CFBundleShortVersionString</key>
	<string>4</string>
	<key>LSUIElement</key>
	<string>1</string>
</dict>
</plist>
END

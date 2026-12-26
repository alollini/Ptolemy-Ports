#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# 10.4.13 alollini: Mac OS X 10.4.11 at its best in Ptolemy-Ports. Settings only: no file of Apple's is replaced nor carried.
# Double-click it: Install, or Put back what was there (kept in $KEPT). By hand: sudo sh this-file on|off USER.
# Each setting was measured alone on a copy of a disk, or is there for the reason that is said; what gave nothing is not here (Beam
# Sync, Dashboard, the network's buffers, prebinding: docs/manual.txt of Ptolemy-Ports, section 8).
KEPT="/Library/Application Support/10.4.13 alollini"
VERSION=/System/Library/CoreServices/SystemVersion.plist
WHO=$2
HOME_OF=`eval echo "~$WHO"`
me() { sudo -u "$WHO" "$@"; }
case $1 in
"")	# by itself, for Terminal has nothing left that runs: it would hold up the restart
	osascript - "$0" "$USER" <<'END' > /dev/null 2>&1 &
on run {us, who}
	set told to "10.4.13 alollini, for Mac OS X 10.4.11 in Ptolemy-Ports." & return & return & "Install: no Spotlight, no sleep, no update check, no slow window effects. No file of Apple's is replaced." & return & "Put back: as it was before."
	tell application "Finder"
		activate
		set asked to button returned of (display dialog told buttons {"Cancel", "Put back", "Install"} default button "Install" with icon note)
	end tell
	if asked is "Cancel" then return
	set what to " on "
	if asked is "Put back" then set what to " off "
	set said to do shell script "sh " & quoted form of us & what & quoted form of who & " 2>&1 || true" with administrator privileges
	tell application "Finder"
		if button returned of (display dialog said buttons {"Later", "Restart"} default button "Restart" with icon note) is "Restart" then restart
	end tell
end run
END
	;;
on)
	case `sw_vers -productVersion` in 10.4.1[12]) ;; *) echo "Mac OS X 10.4.11 is needed; this one is `sw_vers -productVersion`."; exit 1;; esac
	if [ ! -d "$KEPT" ]; then
		mkdir -p "$KEPT/user" && cp -p /etc/hostconfig $VERSION "$KEPT/" || exit 1
		pmset -g custom > "$KEPT/pmset.txt" 2>/dev/null
		for f in .GlobalPreferences com.apple.dock com.apple.finder loginwindow; do
			cp -p "$HOME_OF/Library/Preferences/$f.plist" "$KEPT/user/" 2>/dev/null
		done
		chown -R "$WHO" "$KEPT/user"
	fi
	# Spotlight: it reads each file that is written. Off: a sixth less work in the half minute after the start, its index given back.
	perl -pi -e 's/^SPOTLIGHT=.*/SPOTLIGHT=-NO-/' /etc/hostconfig
	grep -q '^SPOTLIGHT=' /etc/hostconfig || echo 'SPOTLIGHT=-NO-' >> /etc/hostconfig
	mdutil -i off / > /dev/null 2>&1; mdutil -E / > /dev/null 2>&1
	# An emulated Mac does not sleep by itself, nor its disk: the real computer does that. A Mac asleep cannot be told from a frozen one.
	pmset -a sleep 0 disksleep 0 displaysleep 0 > /dev/null 2>&1
	# Nothing comes any more from Apple's update server for this system, asked each week.
	softwareupdate --schedule off > /dev/null 2>&1
	# Pictures that nobody waits for: windows that grow, the genie of the Dock, icons that jump, sheets that unroll.
	me defaults write com.apple.dock mineffect scale
	me defaults write com.apple.dock launchanim -bool false
	me defaults write com.apple.finder AnimateWindowZoom -bool false
	me defaults write com.apple.finder ZoomRects -bool false
	me defaults write -g NSWindowResizeTime -float 0.01
	# iTunes' helper waits for an iPod.
	me osascript -e 'tell application "System Events" to delete (every login item whose name contains "iTunesHelper")' > /dev/null 2>&1
	# The name, in About This Mac only: programs and installers read ProductVersion, which stays as it is.
	perl -0pi -e 's/(ProductUserVisibleVersion<.key>\s*<string>)[^<]*/${1}10.4.13 alollini/' $VERSION
	echo "Done. Restart the Mac.";;
off)
	[ -d "$KEPT" ] || { echo "10.4.13 alollini is not here."; exit 1; }
	cp -p "$KEPT/hostconfig" /etc/hostconfig; cp -p "$KEPT/SystemVersion.plist" $VERSION
	mdutil -i on / > /dev/null 2>&1; softwareupdate --schedule on > /dev/null 2>&1
	pmset -a sleep 10 disksleep 10 displaysleep 10 > /dev/null 2>&1
	for f in "$KEPT/user/"*.plist "$KEPT/user/".[A-Z]*; do
		[ -f "$f" ] && cp -p "$f" "$HOME_OF/Library/Preferences/"
	done
	rm -rf "$KEPT"
	echo "As before. Restart the Mac.";;
*)	echo "on USER | off USER"; exit 2;;
esac

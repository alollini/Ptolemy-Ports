# SPDX-License-Identifier: GPL-2.0-or-later
# settle.sh classic|tidy - the second half of Reference-Tiger, run by tiger.py as root in the new disk itself. HERE: the folder
# that this computer shares with it.
HERE=/Volumes/share; SF="/System Folder"
case $1 in
classic) # Classic 9.2.2: what classic.list says, from the whole Mac OS 9.2.2 of the iso; Tiger adds its own at the first start
	[ -f /var/db/SystemKey ] || systemkeychain -C
	yes | hdiutil attach -readonly -nobrowse "$HERE/MacOS9LivesMR.img" > /dev/null
	O=/Volumes/MacOS9Lives A="/Applications (Mac OS 9)"
	while read p; do ditto --rsrc "$O$SF/$p" "$SF/$p" || echo "NOT THERE: $p"; done < "$HERE/classic.list"
	for d in Preferences "Startup Items" "Shutdown Items" Servers Favorites "PrintMonitor Documents"; do mkdir -p "$SF/$d"; done
	mkdir -p "$A"; ditto --rsrc "$HERE/SimpleText" "$A/SimpleText"
	hdiutil detach $O > /dev/null; chown -R user:admin "$SF" "$A"
	ditto --rsrc "$HERE/10.4.13 alollini.app" "/Applications/Utilities/10.4.13 alollini.app"
	sh "/Applications/Utilities/10.4.13 alollini.app/Contents/MacOS/"* on user
	;;
tidy) # nothing of the making stays: no log, no history, no cache
	rm -rf "/Users/user/Desktop/"* /Users/user/.Trash/* /.Trashes/* /Users/user/Library/Caches/* /Users/user/Library/Logs/* /Users/user/.*_history \
		/Library/Caches/* /Library/Logs/* /private/var/tmp/* /private/tmp/* /.Spotlight-V100 /private/var/db/dhcpclient/leases/* /private/var/db/sudo/*
	find "$SF/Apple Menu Items/"Recent* -type f ! -name "Icon*" -exec rm -f {} \;
	rm -f "$SF/Classic Update Log.txt" "/Users/user/Library/Application Support/Ptolemy/agent.log" /private/var/root/Library/Preferences/ByHost/*
	for f in com.apple.recentitems com.apple.finder.plist.lockfile; do rm -f /Users/user/Library/Preferences/$f.plist; done
	for f in `find /private/var/log -type f`; do : > $f; done
	;;
esac

#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# 10.4.13 alollini: Mac OS X 10.4.11, or the 10.4.12 of Shuriken, at its best in Ptolemy-Ports, and harmless on a real G4 or G5. Settings, and a helper of ours
# for Mail: no file of Apple's is carried; four small ones are changed, each set aside first.
# It is the program of "10.4.13 alollini.app" (app.sh): double-click it: Install, or Put back. An application and no .command file, for
# such a file opens in a text editor where the user has one that takes them (Alex's TextWrangler: p10's never ran there).
# By hand: sudo sh this-file on|off USER; without sudo: check USER, where, account ADDRESS.
#
# THE CONTRACT (Alex, 28 Dec 2026: "in the hands of a chimpanzee it breaks nothing"; Coordination, ORCHESTRE 006):
# 1. It knows where it is, and puts in only what serves there (an emulated Mac: the disk is named Ptolemy; else a real Mac).
# 2. It refuses BEFORE it acts, in one sentence, and changes nothing: not 10.4.11 nor 10.4.12, not a PowerPC, no room on the disk.
# 3. Nothing is erased or overwritten: a file that is changed is first set aside and noted (place, size, fingerprint), the new
#    one is written beside it, then renamed.
# 4. Put back: each thing to ITS value of before, only what this changed, and only where it is still as this left it: what you
#    changed since is yours.
# 5. Cut in mid-work, it ends the work at the next launch: what was there is noted BEFORE each change, once.
# 6. Twice is once: a step that finds its value there writes nothing.
# 7. Each piece says where it works; elsewhere it is left out, and that is said.
# Each setting was measured alone on a copy of a disk, or is there for the reason that is said (docs/manual.txt of
# Ptolemy-Ports, section 8). The proof, at each change of this file: install, put back, compare the whole disk (the same manual).
KEPT="/Library/Application Support/10.4.13 alollini"
NOTE="$KEPT/note.txt"	# what was there before: "what<tab>value", a line a thing
STATE="$KEPT/state"	# on-going, on, off-going
VERSION=/System/Library/CoreServices/SystemVersion.plist
POWER=/Library/Preferences/SystemConfiguration/com.apple.PowerManagement.plist
NAME="10.4.13 alollini"
MAIL="`dirname "$0"`/../Resources/secure-mail"	# Mail with today's services: mail/secure-mail.c; launchd listens, and starts it when Mail calls
JOB=/Library/LaunchDaemons/com.espacelollini.secure-mail.plist
WHO=$2; [ "$1" = account ] && WHO=	# an address is no account of this Mac, and goes into no eval
SCHEDULE="`eval echo "~$WHO"`/Library/Preferences/com.apple.scheduler.plist"
did=0			# how many things this run has changed
left=			# something was changed since, and stays
step=0
count() { did=`expr $did + 1`; }
stop() { echo "Stopped: no room to keep what was there. What was done is noted: Put back undoes it."; exit 1; }
me() { sudo -u "$WHO" "$@"; }
# Where: "emulated" (Ptolemy-Ports, Ptolemy, Fusion) or "real". ALOLLINI_WHERE: for the lab alone.
where() {
	if [ -n "$ALOLLINI_WHERE" ]; then echo "$ALOLLINI_WHERE"
	elif ioreg -w0 -c IOMedia 2> /dev/null | grep -q Ptolemy; then echo emulated
	else echo real; fi
}
# The sentence that refuses, if there is one: nothing has been touched yet.
check() {
	v=`sw_vers -productVersion`; free=`df -k / | awk 'NR == 2 { print int($4 / 1024) }'`
	case $v in 10.4.1[12]) ;; *) echo "Mac OS X 10.4.11 is needed, or the 10.4.12 of Shuriken; this one is $v. Nothing was changed."; return 1;; esac
	[ "`uname -p`" = powerpc ] || { echo "A Mac with a PowerPC (G3, G4, G5) is needed; this one has another processor. Nothing was changed."; return 1; }
	[ "$free" -ge 10 ] || { echo "The startup disk is full: $free MB free, 10 are needed. Nothing was changed."; return 1; }
	id "$WHO" > /dev/null 2>&1 || { echo "No such account: \"$WHO\". Nothing was changed."; return 1; }
}
was() { [ -f "$NOTE" ] && awk -F'\t' -v k="$1" '$1 == k { print $2; f = 1; exit } END { exit !f }' "$NOTE"; }
keep() { was "$1" > /dev/null || { printf '%s\t%s\n' "$1" "$2" >> "$NOTE"; sync; }; }
sum() { echo "`wc -c < "$1" | tr -d ' '` `md5 -q "$1"`"; }
# aside FILE: a copy is kept, once, and noted with its size and fingerprint, before the file is changed
aside() {
	was "file $1" > /dev/null && return
	n=`basename "$1"`
	cp -p "$1" "$KEPT/$n.new" && mv "$KEPT/$n.new" "$KEPT/$n" && keep "file $1" "`sum "$1"`"
}
# mine FILE: its fingerprint as this leaves it, the newest one
mine() { awk -F'\t' -v k="ours $1" '$1 != k' "$NOTE" > "$NOTE.new"; printf 'ours %s\t%s\n' "$1" "`sum "$1"`" >> "$NOTE.new"; mv "$NOTE.new" "$NOTE"; sync; }
# back FILE: a whole file that was set aside is given back if it is still as this left it; 1: it was changed since, and stays
back() {
	old=`was "file $1"` || return 0
	now=`[ -f "$1" ] && sum "$1"`
	if [ "$now" = "$old" ]; then return 0
	elif [ "$now" != "`was "ours $1"`" ]; then return 1
	elif [ "$old" = "(none)" ]; then rm -f "$1"	# it was not there before
	else put "$1" < "$KEPT/`basename "$1"`"; fi
}
# put FILE: what comes on standard input takes its place: written beside it with its owner and rights, then renamed
put() { cp -p "$1" "$1.alollini" && cat > "$1.alollini" && mv "$1.alollini" "$1"; }
# The lab cuts the work after step ALOLLINI_CUT, as a power failure would.
next() { step=`expr $step + 1`; [ "$ALOLLINI_CUT" = "$step" ] && { echo "cut after step $step"; exit 9; }; return 0; }
# pref DOMAIN KEY TYPE VALUE SHOWN: a preference of the user's; SHOWN: how "defaults read" shows VALUE
pref() {
	now=`me defaults read "$1" "$2" 2> /dev/null` || now="(none)"
	[ "$now" = "$5" ] && return
	keep "pref $1 $2" "$now"; me defaults write "$1" "$2" "-$3" "$4"; count
}
unpref() {	# DOMAIN KEY TYPE SHOWN
	old=`was "pref $1 $2"` || return
	now=`me defaults read "$1" "$2" 2> /dev/null` || now="(none)"
	[ "$now" = "$old" ] && return
	[ "$now" = "$4" ] || { echo "$2: changed since, left as it is."; left=1; return; }
	case "$3$old" in bool1) old=true;; bool0) old=false;; esac
	if [ "$old" = "(none)" ]; then me defaults delete "$1" "$2"; else me defaults write "$1" "$2" "-$3" "$old"; fi
	count
}
spotlight() { sed -n 's/^SPOTLIGHT=//p' /etc/hostconfig | tail -1; }
indexed() { mdutil -s / 2> /dev/null | grep -c 'Indexing Enabled'; }
# It never sleeps: so say the settings on the disk, for each source of power. (Those in use change only at the next start.)
awake() { pmset -g disk | awk '$1 ~ /^(sleep|disksleep|displaysleep)$/ && $2 != 0 { n++ } END { exit n > 0 }'; }
# The weekly check is on: Software Update has its line in the user's schedule, and not for the year 4001, which is how "off" is kept.
checks() { me defaults read com.apple.scheduler 2> /dev/null | awk '/com.apple.SoftwareUpdate/ { s = 1 } /date = 4001/ { o = 1 } END { exit !(s && !o) }'; }
helper() { me osascript -e 'tell application "System Events" to get path of (every login item whose name contains "iTunesHelper")' 2> /dev/null; }
hidden() { me defaults read loginwindow AutoLaunchedApplicationDictionary 2> /dev/null | perl -0ne 'while (/\{(.*?)\}/sg) { print $1 =~ /Hide = 1/ ? "true" : "false" if $1 =~ /iTunesHelper/ }'; }
# The name that About This Mac shows: ProductUserVisibleVersion; without that key, "(none)" here, it shows ProductVersion.
shown() { defaults read ${1:-/System/Library/CoreServices/SystemVersion} ProductUserVisibleVersion 2> /dev/null || echo "(none)"; }
named() {
	f=$VERSION; [ "`dd if=$VERSION bs=6 count=1 2> /dev/null`" = bplist ] && plutil -convert xml1 -o "$KEPT/version.new" $VERSION > /dev/null && f="$KEPT/version.new"
	N="$1" perl -0pe 'if ($ENV{N} eq "(none)") { s/\s*<key>ProductUserVisibleVersion<\/key>\s*<string>[^<]*<\/string>// }
		elsif (!s/(<key>ProductUserVisibleVersion<\/key>\s*<string>)[^<]*/$1$ENV{N}/) {
			s/(\s*)(<key>ProductVersion<\/key>)/$1<key>ProductUserVisibleVersion<\/key>$1<string>$ENV{N}<\/string>$1$2/ }' "$f" | put $VERSION
	rm -f "$KEPT/version.new"
}
# A system whose About This Mac has the number written in its own text (no "%@"), and shows no key: in which languages.
fixed() {
	for f in /System/Library/CoreServices/loginwindow.app/Contents/Resources/*.lproj/AboutThisMac.strings; do
		tr -d '\000' < "$f" | grep '"ABOUT_BOX_VERSION_FORMAT_STRING"' | grep -qv '%@' && basename "`dirname "$f"`" .lproj
	done
}
# The three doors are for this Mac alone (127.0.0.1): mail coming in (143, 110) and going out (25).
job() {
	echo '<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple Computer//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key>
	<string>com.espacelollini.secure-mail</string>
	<key>ProgramArguments</key>
	<array>
		<string>'"$KEPT"'/secure-mail</string>
	</array>
	<key>UserName</key>
	<string>nobody</string>
	<key>inetdCompatibility</key>
	<dict>
		<key>Wait</key>
		<false/>
	</dict>
	<key>Sockets</key>
	<dict>'
	for p in 143 110 25; do
		echo "		<key>port$p</key>
		<dict>
			<key>SockNodeName</key>
			<string>127.0.0.1</string>
			<key>SockServiceName</key>
			<string>$p</string>
		</dict>"
	done
	echo '	</dict>
</dict>
</plist>'
}
served() { netstat -anf inet | awk '$6 == "LISTEN" && $4 ~ /\.(25|110|143)$/ { n++ } END { exit !n }'; }	# a Mac that is a mail server itself
# The versions p7 to p10 of this file kept whole files, and no note: what they say of before is noted, then they go.
adopt() {
	[ -f "$KEPT/pmset.txt" ] && [ -f "$KEPT/hostconfig" ] || return
	s=`sed -n 's/^SPOTLIGHT=//p' "$KEPT/hostconfig" | tail -1`
	keep adopted p10; keep "hostconfig SPOTLIGHT" "${s:-(none)}"; keep "file /etc/hostconfig" "`sum "$KEPT/hostconfig"`"; keep "spotlight index" 1
	keep "file $VERSION" "`sum "$KEPT/SystemVersion.plist"`"; keep name "`shown "$KEPT/SystemVersion"`"; mine $VERSION
	for p in com.apple.dock/mineffect com.apple.dock/launchanim com.apple.finder/AnimateWindowZoom com.apple.finder/ZoomRects .GlobalPreferences/NSWindowResizeTime; do
		d=`dirname $p`; k=`basename $p`; v=`defaults read "$KEPT/user/$d" $k 2> /dev/null` || v="(none)"
		[ $d = .GlobalPreferences ] && d=-g
		keep "pref $d $k" "$v"
	done
	defaults read "$KEPT/user/loginwindow" AutoLaunchedApplicationDictionary 2> /dev/null |
		perl -0ne 'while (/\{(.*?)\}/sg) { $e = $1; next if $e !~ /iTunesHelper/; print $e =~ /Hide = 1/ ? "true\n" : "false\n"; print "$1\n" if $e =~ /Path = "?([^";]*)/ }' > "$KEPT/helper"
	[ -s "$KEPT/helper" ] && { keep "login hidden" "`sed -n 1p "$KEPT/helper"`"; keep "login path" "`sed -n 2p "$KEPT/helper"`"; }
	rm -f "$KEPT/helper" "$KEPT/pmset.txt" "$KEPT/user/".[A-Z]*.plist "$KEPT/user/"*.plist; rmdir "$KEPT/user" 2> /dev/null
}

case $1 in -psn*) set --;; esac	# what a double click on an application gives it
case $1 in
where)	where;;
account)	# An address in Mail's own settings, as Mail writes them; no password. What is said is why not.
	a=`echo "$2" | tr -d ' '`; m=${a%%\%*}
	case $a in *[!A-Za-z0-9._%+@-]*|*@*@*|@*|*@) m=;; *@*.*) ;; *) m=;; esac
	[ -n "$m" ] || { echo "\"$2\" is not a whole address (me@gmail.com). Nothing was changed."; exit 1; }
	had=`defaults read com.apple.mail MailAccounts 2> /dev/null`
	echo "$had" | grep -qF "\"$a\"" && exit 0
	osascript -e 'tell application "System Events" to (name of processes) contains "Mail"' | grep -q true && {
		[ -n "$had" ] && { echo "Quit Mail first, then open this again. Nothing was changed."; exit 1; }
		killall Mail; sleep 2	# its "Welcome to Mail", before any account: it waits there and does not quit
	}
	[ -n "$had" ] || { defaults write com.apple.mail TigerImportDone -int 1; defaults write com.apple.mail ReleaseNotesVersion -int 3; }
	who=`niutil -readprop . "/users/$USER" realname 2> /dev/null | tr -d '"\\\\'`
	defaults write com.apple.mail DeliveryAccounts -array-add "{AccountType = SMTPAccount; AuthenticationScheme = PLAIN; Hostname = localhost; PortNumber = 25; SSLEnabled = NO; ShouldUseAuthentication = YES; Username = \"$a\"; }"
	defaults write com.apple.mail MailAccounts -array-add "{AccountName = \"$m\"; AccountPath = \"~/Library/Mail/IMAP-$a@localhost\"; AccountType = IMAPAccount; EmailAddresses = (\"$m\"); FullUserName = \"${who:-$USER}\"; Hostname = localhost; PortNumber = 143; SSLEnabled = NO; SMTPIdentifier = \"localhost:$a\"; Username = \"$a\"; uniqueId = \"`uuidgen`\"; }"
	;;
check)	check;;
"")	# By itself, for Terminal has nothing left that runs: it would hold up the restart.
	no=`sh "$0" check "$USER"` || { osascript -e 'on run {t}' -e 'tell application "Finder"' -e activate -e 'display dialog t buttons {"OK"} default button 1 with icon stop' -e 'end tell' -e 'end run' "$no" > /dev/null 2>&1; exit 1; }
	case `cat "$STATE" 2> /dev/null` in on-going) cut=on;; off-going) cut=off;; on) cut=; [ -f $JOB ] && cut=mail;; *) cut=;; esac
	osascript - "$0" "$USER" "`where`" "$cut" <<'END' > /dev/null 2>&1 &
on run {us, who, place, cut}
	set told to "10.4.13 alollini, for Mac OS X 10.4.11 and for Shuriken's 10.4.12." & return & return
	if place is "emulated" then
		set told to told & "This Mac is an emulated one (Ptolemy, Ptolemy-Ports). Install: no Spotlight, no sleep, no update check, no slow window effects."
	else
		set told to told & "This is a real Mac. Install: no update check; Spotlight, sleep and the window effects stay as they are (changing them serves an emulated Mac only)."
	end if
	set told to told & return & "Mail: a helper, so that it works with today's mail services (Gmail, Gandi...)."
	set told to told & return & "No file of Apple's is replaced." & return & "Put back: each setting as it was before, unless you changed it since."
	tell application "Finder"
		activate
		if cut is "" then
			set asked to button returned of (display dialog told buttons {"Cancel", "Put back", "Install"} default button "Install" with icon note)
		else if cut is "mail" then
			set asked to button returned of (display dialog "10.4.13 alollini is installed." & return & return & "Mail account: gives Mail an address of today (Gmail, Gandi...). Mail itself then asks for its password, twice: to receive, and to send. Gmail wants an app password, made on Google's page of your account." & return & return & "Put back: each setting as it was before." buttons {"Cancel", "Put back", "Mail account"} default button "Mail account" with icon note)
			if asked is "Mail account" then set who to text returned of (display dialog "The whole address:" default answer "" buttons {"Cancel", "OK"} default button "OK" with icon note)
		else
			display dialog "10.4.13 alollini: last time the work was cut before its end. It is finished now." buttons {"Cancel", "Finish"} default button "Finish" with icon note
			set asked to cut
		end if
	end tell
	if asked is "Cancel" then return
	if asked is "Mail account" then
		set said to do shell script "sh " & quoted form of us & " account " & quoted form of who & " 2>&1 || true"
		if said is not "" then
			tell application "Finder" to display dialog said buttons {"OK"} default button 1 with icon stop
			return
		end if
		tell application "Mail"
			activate
			check for new mail
		end tell
		return
	end if
	set what to " on "
	if asked is "Put back" or asked is "off" then set what to " off "
	set said to do shell script "sh " & quoted form of us & what & quoted form of who & " 2>&1 || true" with administrator privileges
	tell application "Finder"
		if said ends with "Restart the Mac." then
			if button returned of (display dialog said buttons {"Later", "Restart"} default button "Restart" with icon note) is "Restart" then restart
		else
			display dialog said buttons {"OK"} default button 1 with icon note
		end if
	end tell
end run
END
	;;
on)
	check || exit 1
	[ "`cat "$STATE" 2> /dev/null`" = off-going ] && { sh "$0" off "$WHO" > /dev/null || exit 1; }	# a put back that was cut: ended first
	st=`cat "$STATE" 2> /dev/null`		# installed already: its state is not even touched
	[ "$st" = on ] || { mkdir -p "$KEPT" && echo on-going > "$STATE"; } || { echo "Nothing was changed: \"$KEPT\" cannot be written."; exit 1; }
	adopt
	place=`where`
	if [ "$place" = emulated ]; then
		# Spotlight reads each file that is written. Off: a sixth less work in the half minute after the start. Its index stays.
		if [ "`spotlight`" != -NO- ]; then
			s=`spotlight`; keep "hostconfig SPOTLIGHT" "${s:-(none)}"; aside /etc/hostconfig || stop
			if [ -n "$s" ]; then sed 's/^SPOTLIGHT=.*/SPOTLIGHT=-NO-/' /etc/hostconfig; else cat /etc/hostconfig; echo SPOTLIGHT=-NO-; fi | put /etc/hostconfig
			count
		fi
		next
		i=`indexed`; keep "spotlight index" "$i"; [ "$i" = 1 ] && { mdutil -i off / > /dev/null 2>&1; count; }
		next
		# An emulated Mac does not sleep by itself, nor its disk or its screen: the real computer does that. A Mac asleep cannot
		# be told from a frozen one. Energy Saver's whole file is set aside: Put back gives it back if it is still as this left it.
		if ! awake; then
			if [ -f $POWER ]; then aside $POWER || stop; else keep "file $POWER" "(none)"; fi
			pmset -a sleep 0 disksleep 0 displaysleep 0 > /dev/null 2>&1; mine $POWER; count
		fi
		next
		# Pictures that nobody waits for: windows that grow, the genie of the Dock, icons that jump, sheets that unroll.
		pref com.apple.dock mineffect string scale scale
		pref com.apple.dock launchanim bool false 0
		pref com.apple.finder AnimateWindowZoom bool false 0
		pref com.apple.finder ZoomRects bool false 0
		pref -g NSWindowResizeTime float 0.01 0.01
		next
		# iTunes' helper waits for an iPod, which an emulated Mac never sees.
		p=`helper`
		[ -n "$p" ] && { keep "login path" "$p"; keep "login hidden" "`hidden`"; me osascript -e 'tell application "System Events" to delete (every login item whose name contains "iTunesHelper")' > /dev/null 2>&1; count; }
		next
	fi
	# Everywhere. Nothing comes any more from Apple's update server for this system, asked each week.
	# The schedule's whole file is set aside, as Energy Saver's.
	if checks; then aside "$SCHEDULE" || stop; me softwareupdate --schedule off > /dev/null 2>&1; mine "$SCHEDULE"; count; fi
	next
	# Mail. Nothing waits in memory: launchd starts the helper when Mail calls. New files only.
	if [ -f "$MAIL" ] && [ -x /bin/launchctl ]; then
		if [ ! -f $JOB ] && served; then echo "Mail's helper is left out: this Mac is a mail server itself."
		elif ! cmp -s "$MAIL" "$KEPT/secure-mail" || [ ! -f $JOB ]; then
			keep "file $JOB" "(none)"
			cp "$MAIL" "$KEPT/secure-mail.new" && chown root:wheel "$KEPT/secure-mail.new" && chmod 755 "$KEPT/secure-mail.new" && mv "$KEPT/secure-mail.new" "$KEPT/secure-mail" || stop
			[ -f $JOB ] || { job > $JOB.alollini && chown root:wheel $JOB.alollini && chmod 644 $JOB.alollini && mv $JOB.alollini $JOB || stop; mine $JOB; launchctl load $JOB > /dev/null 2>&1; }
			count
		fi
	fi
	next
	# The name, in About This Mac only: programs and installers read ProductVersion, which stays as it is.
	[ "`shown`" != "$NAME" ] && { keep name "`shown`"; aside $VERSION || stop; named "$NAME"; mine $VERSION; count; }
	next
	[ "$st" = on ] || echo on > "$STATE"
	[ $did = 0 ] && { echo "10.4.13 alollini is installed already: nothing was changed."; exit 0; }
	[ "$place" = real ] && echo "A real Mac: Spotlight, sleep and the window effects are left as they are."
	l=`fixed | tr '\n' ' '`
	[ -n "$l" ] && echo "About This Mac has its version written in its own text in this system (${l% }): it goes on showing that one."
	echo "Installed. Restart the Mac.";;
off)
	[ -d "$KEPT" ] || { echo "10.4.13 alollini is not here: nothing was changed."; exit 1; }
	echo off-going > "$STATE"
	adopt
	if old=`was name`; then
		if [ "`shown`" = "$NAME" ]; then back $VERSION || named "$old"; elif [ "`shown`" != "$old" ]; then echo "The system's name: changed since, left as it is."; left=1; fi
	fi
	next
	if [ -f $JOB ]; then
		launchctl unload $JOB > /dev/null 2>&1
		back $JOB || { echo "Mail's helper: its settings were changed since, and stay in $JOB."; left=1; }
	fi
	rm -f "$KEPT/secure-mail" "$KEPT/secure-mail.new" $JOB.alollini
	next
	back "$SCHEDULE" || { echo "The update check: changed since, left as it is."; left=1; }
	next
	if old=`was "login path"`; then
		[ -z "`helper`" ] && me osascript -e 'on run {p, h}' -e 'tell application "System Events" to make new login item at end with properties {path:p, hidden:(h is "true")}' -e 'end run' "$old" "`was 'login hidden'`" > /dev/null 2>&1
	fi
	next
	unpref -g NSWindowResizeTime float 0.01
	unpref com.apple.finder ZoomRects bool 0
	unpref com.apple.finder AnimateWindowZoom bool 0
	unpref com.apple.dock launchanim bool 0
	unpref com.apple.dock mineffect string scale
	next
	back $POWER || { echo "Energy Saver: changed since, left as it is."; left=1; }
	next
	[ "`was 'spotlight index'`" = 1 ] && [ "`indexed`" = 0 ] && mdutil -i on / > /dev/null 2>&1
	next
	if old=`was "hostconfig SPOTLIGHT"`; then
		now=`spotlight`
		if [ "${now:-(none)}" = "$old" ]; then :
		elif [ "$now" != -NO- ]; then echo "Spotlight: changed since, left as it is."; left=1
		elif [ "$old" = "(none)" ]; then grep -v '^SPOTLIGHT=-NO-$' /etc/hostconfig | put /etc/hostconfig
		else sed "s/^SPOTLIGHT=.*/SPOTLIGHT=$old/" /etc/hostconfig | put /etc/hostconfig; fi
	fi
	next
	# A file that is again what it was, to the byte, gets its date back too. Then our own notes and copies go, one by one, and
	# the folder if nothing else is in it.
	for f in /etc/hostconfig $VERSION $POWER "$SCHEDULE"; do
		k="$KEPT/`basename "$f"`"; [ -f "$k" ] && [ -f "$f" ] && [ "`sum "$f"`" = "`was "file $f"`" ] && touch -r "$k" "$f"
	done
	was adopted > /dev/null && echo "Energy Saver and the update check stay as they are: the earlier version of this program did not keep what they were."
	for f in /etc/hostconfig $VERSION $POWER "$SCHEDULE"; do rm -f "$f.alollini" "$KEPT/`basename "$f"`" "$KEPT/`basename "$f"`.new"; done
	rm -f "$NOTE" "$NOTE.new" "$STATE"; rmdir "$KEPT" 2> /dev/null
	if [ -n "$left" ]; then echo "The rest is as before. Restart the Mac."; else echo "As before. Restart the Mac."; fi;;
*)	echo "on USER | off USER | check USER | where | account ADDRESS"; exit 2;;
esac

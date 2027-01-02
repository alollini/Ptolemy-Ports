#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# 10.4.13 alollini: Mac OS X 10.4.11, or the 10.4.12 of Shuriken, at its best in Ptolemy-Ports, and harmless on a real G4 or G5. Settings, and a helper of ours
# for Mail: no file of Apple's is carried; four small ones are changed, each set aside first.
# It is the program of "10.4.13 alollini.app" (app.sh): double-click it: one window says each thing it changes,
# why, and what is done already; nothing is touched before Apply. An application and no .command file, for
# such a file opens in a text editor where the user has one that takes them (Alex's TextWrangler: p10's never ran there).
# By hand: sudo sh this-file on USER ["1 3"]|off USER; without sudo: check USER, where, list USER, account ADDRESS.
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
ACCOUNTS="`dirname "$0"`/../Resources/mail-account.py"
JOB=/Library/LaunchDaemons/com.espacelollini.secure-mail.plist
WHO=$2; [ "$1" = account ] && WHO=	# an address is no account of this Mac, and goes into no eval
SCHEDULE="`eval echo "~$WHO"`/Library/Preferences/com.apple.scheduler.plist"
did=0			# how many things this run has changed
left=			# something was changed since, and stays
step=0
count() { did=`expr $did + 1`; }
stop() { t "Arrêté : plus de place pour garder ce qui était là. Ce qui est fait est noté : « Tout remettre » le défait." "Stopped: no room to keep what was there. What was done is noted: Put back undoes it."; exit 1; }
me() { if [ "`id -un`" = "$WHO" ]; then "$@"; else sudo -u "$WHO" "$@"; fi; }
L=`{ [ -n "$WHO" ] && [ "\`id -u\`" = 0 ] && sudo -u "$WHO" defaults read -g AppleLanguages || defaults read -g AppleLanguages; } 2> /dev/null | tr -d '( \n"' | cut -c1-2`
t() { if [ "$L" = fr ]; then echo "$1"; else echo "$2"; fi; }	# in French where the Mac is in French
# Where: "emulated" (Ptolemy-Ports, Ptolemy, Fusion) or "real". ALOLLINI_WHERE: for the lab alone.
where() {
	if [ -n "$ALOLLINI_WHERE" ]; then echo "$ALOLLINI_WHERE"
	elif ioreg -w0 -c IOMedia 2> /dev/null | grep -q Ptolemy; then echo emulated
	else echo real; fi
}
# THE SEVEN PIECES, by number: what the window says, and in which state each one is: todo, done, no (not for this Mac).
WANT=${3:-1 2 3 4 5 6 7}
want() { case " $WANT " in *" $1 "*) return 0;; esac; return 1; }
quick() { [ "`me defaults read com.apple.dock mineffect 2> /dev/null`" = scale ] && [ "`me defaults read com.apple.dock launchanim 2> /dev/null`" = 0 ] &&
	[ "`me defaults read com.apple.finder AnimateWindowZoom 2> /dev/null`" = 0 ] && [ "`me defaults read com.apple.finder ZoomRects 2> /dev/null`" = 0 ]; }
state() {
	case $1 in 4|5|6|7) [ "$place" = real ] && { echo no; return; };; esac
	case $1 in
	1) if [ ! -x /bin/launchctl ] || { [ ! -f $JOB ] && served; }; then echo no; return; fi; cmp -s "$MAIL" "$KEPT/secure-mail" && [ -f $JOB ];;
	2) ! checks;;
	3) [ "`shown`" = "$NAME" ];;
	4) [ "`spotlight`" = -NO- ];;
	5) awake;;
	6) quick;;
	7) [ -z "`helper`" ];;
	esac && echo done || echo todo
}
name() {
	case $1 in
	1) t "Mail" "Mail";;
	2) t "Mises à jour" "Updates";;
	3) t "À propos de ce Mac" "About This Mac";;
	4) t "Spotlight" "Spotlight";;
	5) t "Veille" "Sleep";;
	6) t "Effets des fenêtres" "Window effects";;
	7) t "Aide iTunes pour iPod" "iTunes' iPod helper";;
	esac
}
why() {
	case $1 in
	1) t "Ajoute un petit programme qui chiffre le courrier comme Gandi, Gmail et les autres l'exigent aujourd'hui (TLS 1.2). Tiger ne sait pas le faire. Le bouton « Compte Mail... » règle l'adresse ; à la main, les deux serveurs sont « localhost », sans SSL." \
		"Adds a small program that encrypts mail the way Gandi, Gmail and the others ask today (TLS 1.2). Tiger cannot. The button Mail account... sets the address; by hand, both servers are localhost, without SSL.";;
	2) t "Arrête la recherche automatique : Apple n'envoie plus rien pour Tiger." "Stops the automatic check: Apple sends nothing more for Tiger.";;
	3) t "Affiche « 10.4.13 alollini ». Le vrai numéro du système ne change pas." "Shows \"10.4.13 alollini\". The system's true number does not change.";;
	4) t "L'arrête : il relit chaque fichier écrit et ralentit le Mac émulé. En échange, sa recherche ne trouve plus rien." \
		"Turns it off: it reads again each file that is written, and slows an emulated Mac. In exchange, its search finds nothing.";;
	5) t "La coupe : c'est votre ordinateur qui se met en veille, pas le Mac émulé." "Turns it off: your computer sleeps, not the emulated Mac.";;
	6) t "Coupe le génie du Dock et les zooms, pour que tout s'ouvre plus vite." "Turns off the Dock's genie and the zooms, so that all opens faster.";;
	7) t "Ne le lance plus : un Mac émulé ne voit jamais d'iPod." "No longer starts it: an emulated Mac never sees an iPod.";;
	esac
}
list() {	# a line for each piece; those not for this Mac, in one line at the end
	place=`where`; not=
	for n in 1 2 3 4 5 6 7; do
		case `state $n` in
		no) not="$not, `name $n`"; continue;;
		done) echo "✓ `name $n``t " : en place" ": in place"`";;
		*) echo "○ `name $n``t " : à faire" ": to do"`";;
		esac
		[ -n "$SHORT" ] || { why $n; echo; }
	done
	[ -n "$not" ] && { echo "`t "Laissés tels quels, inutiles sur un vrai Mac" "Left as they are, of no use on a real Mac"``t " :" ":"` ${not#, }."; }
	return 0
}
# What it did, and what went wrong, a line each time: in the folder "debug" of a shared folder, or else in the user's Logs. No address in it.
log() {
	for f in /Volumes/*/debug "$HOME/Library/Logs"; do
		[ -d "$f" ] && { echo "`date '+%Y-%m-%d %H:%M:%S'` 10.4.13 alollini 4, Mac OS X `sw_vers -productVersion`, `where`: $*" >> "$f/10.4.13-alollini.txt"; } 2> /dev/null && break
	done
	return 0
}
# The sentence that refuses, if there is one: nothing has been touched yet.
check() {
	v=`sw_vers -productVersion`; free=`df -k / | awk 'NR == 2 { print int($4 / 1024) }'`
	case $v in 10.4.1[12]) ;; *) t "Il faut Mac OS X 10.4.11, ou le 10.4.12 de Shuriken ; celui-ci est le $v. Rien n'a été changé." "Mac OS X 10.4.11 is needed, or the 10.4.12 of Shuriken; this one is $v. Nothing was changed."; return 1;; esac
	[ "`uname -p`" = powerpc ] || { t "Il faut un Mac à PowerPC (G3, G4, G5) ; celui-ci a un autre processeur. Rien n'a été changé." "A Mac with a PowerPC (G3, G4, G5) is needed; this one has another processor. Nothing was changed."; return 1; }
	[ "$free" -ge 10 ] || { t "Le disque de démarrage est plein : $free Mo libres, il en faut 10. Rien n'a été changé." "The startup disk is full: $free MB free, 10 are needed. Nothing was changed."; return 1; }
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
	[ "$now" = "$4" ] || { t "$2 : changé depuis, laissé tel quel." "$2: changed since, left as it is."; left=1; return; }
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
helper() { me defaults read loginwindow AutoLaunchedApplicationDictionary 2> /dev/null | perl -0ne 'while (/\{(.*?)\}/sg) { $e = $1; print $1 if $e =~ /iTunesHelper/ && $e =~ /Path = "?([^";]*)/ }'; }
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
list)	SHORT=$3; list;;
state)	place=`where`; state "$3";;
todo)	place=`where`; for n in 1 2 3 4 5 6 7; do [ "`state $n`" = todo ] && echo "$n. `name $n`"; done; exit 0;;
say)	# the window's sentences that are not in the list
	case $3 in
	head) t "Cliquer sur « Appliquer » fait ce qui est marqué « à faire ». Rien n'est changé avant, et le mot de passe du Mac sera demandé. Aucun fichier d'Apple n'est remplacé, et « Tout remettre » rend chaque réglage." \
		"Apply does what is marked \"to do\". Nothing is changed before, and the Mac's password is asked. No file of Apple's is replaced, and Put back returns each setting.";;
	all) t "Tout est en place." "All is in place.";;
	cut) t "La dernière fois, le travail a été coupé avant la fin. « Terminer » le finit." "Last time the work was cut before its end. Finish ends it.";;
	pick) t "Gardez choisies les lignes à faire (touche Commande pour en ôter une) :" "Keep chosen what is to be done (Command key to take one out):";;
	after) t "Redémarrez le Mac pour que tout prenne effet." "Restart the Mac for all to take effect.";;
	ask) t "Votre adresse de courrier complète (Gandi, Gmail...) :

Mail va se fermer puis se rouvrir. Il demandera le mot de passe de cette adresse, deux fois : pour recevoir, puis au premier envoi. Gmail et iCloud veulent un « mot de passe d'application », créé sur leur site." \
		"Your whole mail address (Gandi, Gmail...):

Mail will close and open again. It will ask for the password of this address, twice: to receive, then at the first sending. Gmail and iCloud want an app password, made on their site.";;
	buttons) t "Annuler|Choisir...|Appliquer|Tout remettre|Compte Mail...|Terminer|Plus tard|Redémarrer|Fermer" "Cancel|Choose...|Apply|Put back|Mail account...|Finish|Later|Restart|Close";;
	got) log "mail: password accepted"; t "Mail est relié : mot de passe accepté, connexion chiffrée, les messages arrivent." "Mail is connected: password accepted, connection encrypted, the messages come.";;
	nothing) log "mail: nothing after 4 minutes"; t "Mail n'a encore rien reçu. S'il redemande le mot de passe, c'est que le fournisseur l'a refusé." "Mail has received nothing yet. If it asks for the password again, the provider has refused it.";;
	esac;;
# A script that only names Mail waits for its answer before its first line, and Mail does not answer while it shows a window of its
# own: the first "10.4.13" named it, and showed nothing at all (Alex, 2 Jan). So: never in the window's script, and always aside.
look)	osascript -e 'tell application "Mail" to check for new mail' > /dev/null 2>&1 &;;
used)	ls "$HOME/Library/Mail/Envelope Index" 2> /dev/null;;
linked)	netstat -anf inet | grep '\.993 .*ESTABLISHED';;	# secure-mail stays there only once the password is accepted
first)	me python "$ACCOUNTS" first 2> /dev/null;;
account)	# An address in Mail's own settings; no password. First line: OK, or NO. Then what is to be told.
	a=`echo "$2" | tr -d ' '`; m=${a%%\%*}
	case $a in *[!A-Za-z0-9._%+@-]*|*@*@*|@*|*@) m=;; *@*.*) ;; *) m=;; esac
	[ -n "$m" ] || { echo NO; t "« $2 » n'est pas une adresse complète (moi@exemple.com). Rien n'a été changé." "\"$2\" is not a whole address (me@example.com). Nothing was changed."; exit 1; }
	said=`"$KEPT/secure-mail" test "$a" 2>&1` || { log "mail: $said"; echo NO; echo "$said."; t "Rien n'a été changé." "Nothing was changed."; exit 1; }
	opened() { ps -axwwo command | grep -v grep | grep -q "/Mail.app/"; }
	opened && {
		osascript -e 'tell application "Mail" to quit' > /dev/null 2>&1 & n=0
		while opened; do
			n=`expr $n + 1`
			[ $n = 5 ] && [ -z "`python "$ACCOUNTS" any 2> /dev/null`" ] && killall Mail	# its "Welcome", before any account, does not quit
			[ $n = 12 ] && { echo NO; t "Mail n'a pas voulu se fermer. Fermez-le, puis recommencez. Rien n'a été changé." "Mail did not close. Close it, then do this again. Nothing was changed."; exit 1; }
			sleep 1
		done
	}
	who=`niutil -readprop . "/users/$USER" realname 2> /dev/null`
	how=`python "$ACCOUNTS" to "$a" "${who:-$USER}" 2>&1`
	case $how in
	turned) w=`t "Le compte que Mail avait déjà pour $m passe maintenant par ce chiffrement." "The account that Mail had for $m now goes through this encryption."`;;
	made) w=`t "Le compte $m est créé dans Mail." "The account $m is made in Mail."`;;
	already) w=`t "Le compte $m était déjà réglé." "The account $m was set already."`;;
	*) echo NO; echo "$how"; exit 1;;
	esac
	log "mail: $said answers; account $how"
	echo OK; t "$said répond, connexion chiffrée en TLS 1.2, certificat vérifié, pour recevoir et pour envoyer." "$said answers, encrypted by TLS 1.2, its certificate checked, to receive and to send."; echo "$w"
	[ -f "$HOME/Library/Mail/Envelope Index" ] || t "Mail s'ouvre ici pour la première fois : à sa fenêtre « Importation », cliquez « Continuer »." "Mail opens here for the first time: in its window \"Message Import\", click Continue."
	t "Mail va s'ouvrir et demander le mot de passe." "Mail will open and ask for the password.";;
check)	check;;
log)	shift; log "$*";;
"")	# By itself, for Terminal has nothing left that runs: it would hold up the restart.
	no=`sh "$0" check "$USER"` || { f=`mktemp /tmp/10.4.13-alollini.XXXXXX`; echo "$no" > $f; log "refused: $no"; open -e $f; exit 1; }
	log "opened"
	case `cat "$STATE" 2> /dev/null` in on-going) cut=on;; off-going) cut=off;; on) cut=here;; *) cut=;; esac
	# The window is a small application of its own, made on the spot by this Mac's osacompile: another application asked to show it
	# (the Finder, System Events) shows nothing while it waits for something itself.
	d=`mktemp -d /tmp/10.4.13-alollini.XXXXXX` || exit 1
	echo "$0" > $d/us; echo "$cut" > $d/cut; echo "property here : \"$d/\"" > $d/window
	cat >> $d/window <<'END'
on tell_(us, who, what)
	return do shell script "sh " & quoted form of us & " " & what & " 2>&1 || true" without altering line endings
end tell_
on split_(x, sep)
	set AppleScript's text item delimiters to sep
	set y to text items of x
	set AppleScript's text item delimiters to ""
	return y
end split_
on say_(us, who, what)
	set x to tell_(us, who, "say " & quoted form of who & " " & what)
	if x ends with (ASCII character 10) then set x to text 1 thru -2 of x
	return x
end say_
on show_(x, b, main)
	activate
	return button returned of (display dialog x buttons b default button main with title "10.4.13 alollini")
end show_
on mail_(us, who, b)
	set x to tell_(us, who, "first " & quoted form of who)
	if x ends with (ASCII character 10) then set x to text 1 thru -2 of x
	activate
	set r to display dialog (my say_(us, who, "ask")) default answer x buttons {item 1 of b, "OK"} default button 2 with title "10.4.13 alollini"
	if button returned of r is not "OK" then return
	set x to tell_(us, who, "account " & quoted form of (text returned of r))
	set good to x starts with "OK"
	set x to text 4 thru -1 of x
	show_(x, {"OK"}, 1)
	if not good then return
	do shell script "open -a Mail"
	-- Asked to look at its first moment, or a second time, Mail stops with its own password window unseen. So once, when its index has
	-- been there for 9 seconds: after the first windows, where Mail was never used.
	set n to 0
	set ready to 0
	repeat 90 times
		delay 3
		if ready < 3 then
			if tell_(us, who, "used") is not "" then set ready to ready + 1
			if ready is 3 then
				tell_(us, who, "look")
			end if
		end if
		if tell_(us, who, "linked") is "" then
			set n to 0
		else
			set n to n + 1
		end if
		if n is 3 then exit repeat
	end repeat
	if n is 3 then
		show_(say_(us, who, "got"), {"OK"}, 1)
	else
		show_(say_(us, who, "nothing"), {"OK"}, 1)
	end if
end mail_
on run
	try
		set us to do shell script "cat " & here & "us"
		set cut to do shell script "cat " & here & "cut"
		set who to do shell script "id -un"
		run_(us, who, cut)
	on error said number n
		if n is -128 then return
		do shell script "sh " & quoted form of us & " log " & quoted form of ("error " & n & ": " & said)
		show_(said, {"OK"}, 1) -- never nothing: an error is told too
	end try
end run
on run_(us, who, cut)
	set b to split_(say_(us, who, "buttons"), "|")
	set nl to ASCII character 10
	set pieces to ""
	if cut is "on" or cut is "off" then
		if show_(say_(us, who, "cut"), {item 1 of b, item 6 of b}, 2) is item 1 of b then return
		set what to cut
	else
		set l to tell_(us, who, "list " & quoted form of who)
		tell_(us, who, "log window shown")
		set todo to split_(tell_(us, who, "todo " & quoted form of who), nl)
		if last item of todo is "" then set todo to reverse of rest of reverse of todo
		if todo is {} then
			set a to show_(say_(us, who, "all") & nl & nl & l, {item 9 of b, item 4 of b, item 5 of b}, 3)
		else if cut is "here" then
			set a to show_(say_(us, who, "head") & nl & nl & l, {item 1 of b, item 4 of b, item 3 of b}, 3)
		else
			set a to show_(say_(us, who, "head") & nl & nl & l, {item 1 of b, item 2 of b, item 3 of b}, 3)
		end if
		if a is item 1 of b or a is item 9 of b then return
		if a is item 5 of b then
			mail_(us, who, b)
			return
		end if
		if a is item 2 of b then
			activate
			set c to choose from list todo with prompt (my say_(us, who, "pick")) default items todo OK button name (item 3 of b) cancel button name (item 1 of b) with multiple selections allowed
			if c is false then return
			repeat with x in c
				set pieces to pieces & " " & character 1 of x
			end repeat
		end if
		set what to "on"
		if a is item 4 of b then set what to "off"
	end if
	set x to "sh " & quoted form of us & " " & what & " " & quoted form of who
	if pieces is not "" then set x to x & " " & quoted form of pieces
	set said to do shell script x & " 2>&1 || true" with administrator privileges without altering line endings
	set again to said ends with ("RESTART" & nl)
	if again then
		set AppleScript's text item delimiters to "RESTART" & nl
		set said to text item 1 of said
		set AppleScript's text item delimiters to ""
	end if
	if said is not "" then set said to said & nl
	if what is "on" then set said to said & tell_(us, who, "list " & quoted form of who & " short")
	if again then
		set said to said & nl & say_(us, who, "after")
		set a to item 7 of b
		if what is "on" and tell_(us, who, "state " & quoted form of who & " 1") starts with "done" then
			set a to show_(said, {item 7 of b, item 8 of b, item 5 of b}, 3)
		else
			set a to show_(said, {item 7 of b, item 8 of b}, 2)
		end if
		if a is item 5 of b then mail_(us, who, b)
		if a is item 8 of b then do shell script "osascript -e 'tell application \"System Events\" to restart' > /dev/null 2>&1 &"
	else
		show_(said, {"OK"}, 1)
	end if
end run_
END
	osacompile -o "$d/$NAME.app" $d/window > $d/said 2>&1 && open "$d/$NAME.app" || { log "no window: `cat $d/said`"; open -e $d/said; }
	;;
on)
	check || exit 1
	[ "`cat "$STATE" 2> /dev/null`" = off-going ] && { sh "$0" off "$WHO" > /dev/null || exit 1; }	# a put back that was cut: ended first
	st=`cat "$STATE" 2> /dev/null`		# installed already: its state is not even touched
	[ "$st" = on ] || { mkdir -p "$KEPT" && echo on-going > "$STATE"; } || { t "Rien n'a été changé : impossible d'écrire dans \"$KEPT\"." "Nothing was changed: \"$KEPT\" cannot be written."; exit 1; }
	adopt
	place=`where`
	if [ "$place" = emulated ] && want 4; then
		# Spotlight reads each file that is written. Off: a sixth less work in the half minute after the start. Its index stays.
		if [ "`spotlight`" != -NO- ]; then
			s=`spotlight`; keep "hostconfig SPOTLIGHT" "${s:-(none)}"; aside /etc/hostconfig || stop
			if [ -n "$s" ]; then sed 's/^SPOTLIGHT=.*/SPOTLIGHT=-NO-/' /etc/hostconfig; else cat /etc/hostconfig; echo SPOTLIGHT=-NO-; fi | put /etc/hostconfig
			count
		fi
		next
		i=`indexed`; keep "spotlight index" "$i"; [ "$i" = 1 ] && { mdutil -i off / > /dev/null 2>&1; count; }
		next
	fi
	if [ "$place" = emulated ] && want 5; then
		# An emulated Mac does not sleep by itself, nor its disk or its screen: the real computer does that. A Mac asleep cannot
		# be told from a frozen one. Energy Saver's whole file is set aside: Put back gives it back if it is still as this left it.
		if ! awake; then
			if [ -f $POWER ]; then aside $POWER || stop; else keep "file $POWER" "(none)"; fi
			pmset -a sleep 0 disksleep 0 displaysleep 0 > /dev/null 2>&1; mine $POWER; count
		fi
		next
	fi
	if [ "$place" = emulated ] && want 6; then
		# Pictures that nobody waits for: windows that grow, the genie of the Dock, icons that jump, sheets that unroll.
		pref com.apple.dock mineffect string scale scale
		pref com.apple.dock launchanim bool false 0
		pref com.apple.finder AnimateWindowZoom bool false 0
		pref com.apple.finder ZoomRects bool false 0
		pref -g NSWindowResizeTime float 0.01 0.01
		next
	fi
	if [ "$place" = emulated ] && want 7; then
		# iTunes' helper waits for an iPod, which an emulated Mac never sees.
		p=`helper`
		[ -n "$p" ] && { keep "login path" "$p"; keep "login hidden" "`hidden`"; me osascript -e 'tell application "System Events" to delete (every login item whose name contains "iTunesHelper")' > /dev/null 2>&1; count; }
		next
	fi
	# Everywhere. Nothing comes any more from Apple's update server for this system, asked each week.
	# The schedule's whole file is set aside, as Energy Saver's.
	if want 2 && checks; then aside "$SCHEDULE" || stop; me softwareupdate --schedule off > /dev/null 2>&1; mine "$SCHEDULE"; count; fi
	next
	# Mail. Nothing waits in memory: launchd starts the helper when Mail calls. New files only.
	if want 1 && [ -f "$MAIL" ] && [ -x /bin/launchctl ]; then
		if [ ! -f $JOB ] && served; then t "Mail : laissé de côté, ce Mac est lui-même un serveur de courrier." "Mail's helper is left out: this Mac is a mail server itself."
		elif ! cmp -s "$MAIL" "$KEPT/secure-mail" || [ ! -f $JOB ]; then
			keep "file $JOB" "(none)"
			cp "$MAIL" "$KEPT/secure-mail.new" && chown root:wheel "$KEPT/secure-mail.new" && chmod 755 "$KEPT/secure-mail.new" && mv "$KEPT/secure-mail.new" "$KEPT/secure-mail" || stop
			[ -f $JOB ] || { job > $JOB.alollini && chown root:wheel $JOB.alollini && chmod 644 $JOB.alollini && mv $JOB.alollini $JOB || stop; mine $JOB; launchctl load $JOB > /dev/null 2>&1; }
			count
		fi
	fi
	next
	# The name, in About This Mac only: programs and installers read ProductVersion, which stays as it is.
	want 3 && [ "`shown`" != "$NAME" ] && { keep name "`shown`"; aside $VERSION || stop; named "$NAME"; mine $VERSION; count; }
	next
	[ "$st" = on ] || echo on > "$STATE"
	log "applied ($WANT): $did changed"
	[ $did = 0 ] && exit 0
	l=`fixed | tr '\n' ' '`
	[ -n "$l" ] && t "« À propos de ce Mac » a son numéro écrit en dur dans ce système (${l% }) : il garde le sien." "About This Mac has its version written in its own text in this system (${l% }): it goes on showing that one."
	echo RESTART;;
off)
	[ -d "$KEPT" ] || { t "10.4.13 alollini n'est pas installé : rien n'a été changé." "10.4.13 alollini is not here: nothing was changed."; exit 1; }
	echo off-going > "$STATE"
	adopt
	if old=`was name`; then
		if [ "`shown`" = "$NAME" ]; then back $VERSION || named "$old"; elif [ "`shown`" != "$old" ]; then t "Le nom du système : changé depuis, laissé tel quel." "The system's name: changed since, left as it is."; left=1; fi
	fi
	next
	if [ -f $JOB ]; then
		launchctl unload $JOB > /dev/null 2>&1
		back $JOB || { t "Mail : ses réglages ont changé depuis, ils restent dans $JOB." "Mail's helper: its settings were changed since, and stay in $JOB."; left=1; }
	fi
	rm -f "$KEPT/secure-mail" "$KEPT/secure-mail.new" $JOB.alollini
	# The accounts of Mail that went through it, as they were. Those made here stay, and are named: what they hold is the user's.
	h=`eval echo "~$WHO"`/Library/Preferences/com.espacelollini.secure-mail.plist
	if [ -f "$h" ]; then
		if ps -axwwo command | grep -v grep | grep -q "/Mail.app/"; then
			t "Mail est ouvert : ses comptes restent comme ils sont. Pour les remettre, quittez Mail et recommencez." "Mail is open: its accounts stay as they are. To put them back, quit Mail and do this again."; left=1
		else
			for a in `me python "$ACCOUNTS" back 2> /dev/null`; do
				t "Le compte $a, créé ici, reste dans Mail mais ne marche plus : à supprimer dans ses préférences." "The account $a, made here, stays in Mail but works no more: to be removed in its preferences."
			done
		fi
	fi
	next
	back "$SCHEDULE" || { t "La recherche de mises à jour : changée depuis, laissée telle quelle." "The update check: changed since, left as it is."; left=1; }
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
	back $POWER || { t "Économiseur d'énergie : changé depuis, laissé tel quel." "Energy Saver: changed since, left as it is."; left=1; }
	next
	[ "`was 'spotlight index'`" = 1 ] && [ "`indexed`" = 0 ] && mdutil -i on / > /dev/null 2>&1
	next
	if old=`was "hostconfig SPOTLIGHT"`; then
		now=`spotlight`
		if [ "${now:-(none)}" = "$old" ]; then :
		elif [ "$now" != -NO- ]; then t "Spotlight : changé depuis, laissé tel quel." "Spotlight: changed since, left as it is."; left=1
		elif [ "$old" = "(none)" ]; then grep -v '^SPOTLIGHT=-NO-$' /etc/hostconfig | put /etc/hostconfig
		else sed "s/^SPOTLIGHT=.*/SPOTLIGHT=$old/" /etc/hostconfig | put /etc/hostconfig; fi
	fi
	next
	# A file that is again what it was, to the byte, gets its date back too. Then our own notes and copies go, one by one, and
	# the folder if nothing else is in it.
	for f in /etc/hostconfig $VERSION $POWER "$SCHEDULE"; do
		k="$KEPT/`basename "$f"`"; [ -f "$k" ] && [ -f "$f" ] && [ "`sum "$f"`" = "`was "file $f"`" ] && touch -r "$k" "$f"
	done
	was adopted > /dev/null && t "L'économiseur d'énergie et la recherche de mises à jour restent ainsi : la version précédente de ce programme n'avait pas gardé leur état." "Energy Saver and the update check stay as they are: the earlier version of this program did not keep what they were."
	for f in /etc/hostconfig $VERSION $POWER "$SCHEDULE"; do rm -f "$f.alollini" "$KEPT/`basename "$f"`" "$KEPT/`basename "$f"`.new"; done
	rm -f "$NOTE" "$NOTE.new" "$STATE"; rmdir "$KEPT" 2> /dev/null
	if [ -n "$left" ]; then t "Le reste est comme avant." "The rest is as before."; else t "Tout est comme avant." "Everything is as before."; fi
	log "put back${left:+, but for what was changed since}"
	echo RESTART;;
*)	echo "on USER [pieces] | off USER | check USER | where | list USER | account ADDRESS"; exit 2;;
esac

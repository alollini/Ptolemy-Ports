# SPDX-License-Identifier: GPL-2.0-or-later
# copy.sh - the first half of Reference-Tiger, run by tiger.py in the single-user mode of a COPY of the source disk: a new
# volume, and on it what Apple's packages say, taken with the packages' own lists (their receipts), then EXTRA. What is in no list
# is not copied. Nobody of the source comes along: accounts, names, settings and logs are made here.
S=/Library/Receipts; T=/T
stop() { echo "REFERENCE: $*"; sync; sleep 4; halt; sleep 60; }
/sbin/mount -uw /
/usr/libexec/kextd # the USB disk's driver: nobody else loads it in this mode
for i in 1 2 3 4 5 6 7 8 9; do [ -e /dev/rdisk2s2 ] || sleep 2; done
for d in /dev/rdisk[0-9]s[0-9]; do # the volume to make: tiger.py has put a word at its head
	[ "$(dd if=$d bs=512 count=1 2>/dev/null | cut -c1-15 | head -1)" = REFERENCE-TIGER ] && D=$d
done
[ "$D" ] || { ls /dev/rdisk*; ioreg -l -w 100 | grep -i "ptolemy\|USB.*class\|MassStor" | cut -c1-100; stop "no new volume"; }
newfs_hfs -J -v "Macintosh HD" $D || stop newfs
mkdir $T; mount -t hfs /dev/${D#/dev/r} $T || stop mount
# The packages' own lists in one, each name once: ditto takes a list as mkbom makes it, of a tree: here one of empty files
python - $S <<'P' || stop list
import os, re, sys
# what a used disk has filled is not copied, not even to be taken off after: what is erased stays in the free space
full = re.compile('/(private/var/(log|run|tmp|vm|db/netinfo)/|Library/(Caches/|Preferences/SystemConfiguration/preferences.plist)|private/etc/cups/(printers|classes).conf)')
for p in os.listdir(sys.argv[1]):
    for l in os.popen('lsbom -s "%s/%s/Contents/Archive.bom" 2>/dev/null' % (sys.argv[1], p)):
        real = '/' + os.path.normpath(l.rstrip('\n')).lstrip('/'); name = '/list' + real
        if real == '/.': continue
        try:
            if os.path.islink(name) or os.path.exists(name): continue
            if os.path.islink(real): kind = 2
            elif os.path.isdir(real): kind = 1
            elif os.path.exists(real): kind = 0
            else: continue
            up = os.path.dirname(name)
            if not os.path.isdir(up): os.makedirs(up)
            if kind == 2: os.symlink('x', name)
            elif kind: os.mkdir(name)
            elif not full.match(real): open(name, 'w').close()
        except OSError, e: print e
P
mkbom -s /list /all.bom || stop mkbom
ditto --rsrc -bom /all.bom / $T 2>&1 | grep -v "No such file" | head -20
echo 'EXTRA' | while read p; do [ "$p" ] && ditto --rsrc "/$p" "$T/$p"; done
cd $T || stop cd
mkdir -p Volumes Network private/tmp private/var/db/shadow/hash private/var/db/netinfo Users/Shared "Library/Logs"
chmod 1777 Volumes private/tmp private/var/tmp Users/Shared; chmod 700 private/var/db/shadow private/var/db/shadow/hash; chown -R root:wheel private/var/db/shadow
for l in etc tmp var; do [ -L $l ] || ln -s private/$l $l; done
# The account "User", administrator, password "user"
rm -rf private/var/db/netinfo/*; /usr/libexec/create_nidb local localhost $T
N="nicl -raw $T/private/var/db/netinfo/local.nidb"; G=52454645-5245-4E43-4500-000000000501
$N -create /users/user; set -- realname User uid 501 gid 501 home /Users/user shell /bin/bash passwd '********' \
	authentication_authority ';ShadowHash;' generateduid $G picture "/Library/User Pictures/Nature/Zen.tif" _writers_passwd user
while [ $# -gt 0 ]; do $N -create /users/user "$1" "$2"; shift 2; done
$N -create /groups/user; $N -create /groups/user gid 501; $N -create /groups/user passwd '*'
for g in admin appserveradm appserverusr; do $N -append /groups/$g users user; done
$N -read /users/user uid | grep -q 501 || stop "no account"
python - $T/private/var/db/shadow/hash/$G <<'P'
import sha, sys
salt = 'REFT'; h = salt + sha.new(salt + 'user').digest()
open(sys.argv[1], 'w').write('0' * 168 + ''.join(['%02X' % ord(c) for c in h]) + '0' * 1024)
P
chmod 600 private/var/db/shadow/hash/$G
ditto --rsrc "System/Library/User Template/English.lproj" Users/user; chown -R 501:501 Users/user
touch private/var/db/.AppleSetupDone Library/Receipts/.SetupRegComplete
# The computer "Macintosh": opens "User" at the start, French keyboard, the network by itself, Paris
ln -sf /usr/share/zoneinfo/Europe/Paris private/etc/localtime
echo "server time.europe.apple.com minpoll 12 maxpoll 17" > private/etc/ntp.conf
P=$T/Library/Preferences
defaults write $P/com.apple.loginwindow autoLoginUser user; defaults write $P/com.apple.loginwindow autoLoginUserUID -int 501
defaults write $P/loginwindow AutoLaunchedApplicationDictionary -array '{Hide = 0; Path = "/Library/Ptolemy Tools/Ptolemy Tools Setup.app"; }'
defaults write $P/com.apple.HIToolbox AppleDefaultAsciiInputSource '{InputSourceKind = "Keyboard Layout"; "KeyboardLayout ID" = 1; "KeyboardLayout Name" = French; }'
defaults write $P/.GlobalPreferences Country FR; defaults write $P/.GlobalPreferences AppleLanguages -array en fr de es it
python - $T/private/etc/kcpassword <<'P'
import sys
k, p = [125, 137, 82, 35, 210, 188, 221, 234, 163, 185, 31], 'user\0'; p += '\0' * (-len(p) % 12)
open(sys.argv[1], 'wb').write(''.join([chr(ord(p[i]) ^ k[i % 11]) for i in range(len(p))]))
P
chmod 600 private/etc/kcpassword; chmod 644 $P/*.plist; chown root:admin $P/*.plist
cat > $P/SystemConfiguration/preferences.plist <<'P'
NETWORK
P
bless --folder $T/System/Library/CoreServices --bootinfo $T/usr/standalone/ppc/bootx.bootinfo
rm -f $T/all.*; cd /; df -k $T | tail -1; umount $T; fsck_hfs -fy /dev/${D#/dev/r} | tail -2
stop "first half done"

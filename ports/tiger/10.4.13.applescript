-- 10.4.13 alollini: the two buttons in front of 10.4.13.sh (made into a program in Tiger itself: make.sh)
set us to (POSIX path of (path to me)) & "Contents/Resources/10.4.13.sh"
set told to "10.4.13 alollini, for Mac OS X 10.4.11 in Ptolemy-Ports." & return & return & "Spotlight off, no sleep, no update check, no slow window effects. No file of Apple's is replaced. \"Put back\" returns to what was there."
set asked to button returned of (display dialog told buttons {"Quit", "Put back", "Install"} default button "Install" with icon note)
if asked is "Quit" then return
if asked is "Install" then
	set what to " on "
else
	set what to " off "
end if
try
	set said to do shell script "sh " & quoted form of us & what & (do shell script "whoami") with administrator privileges
on error why number n
	if n is not -128 then display dialog why buttons {"OK"} default button 1 with icon stop
	return
end try
if button returned of (display dialog said buttons {"Later", "Restart"} default button "Restart" with icon note) is "Restart" then tell application "Finder" to restart

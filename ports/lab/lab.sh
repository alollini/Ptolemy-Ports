#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# lab.sh: Tiger to work with, in its window, on a display of its own. Everything is in the folder LAB (/tmp/lab), a home for the
# program: LAB/.config/Ptolemy-Ports has its settings and log.txt. NAME=VALUE...: the program's environment (docs/manual.txt).
#   lab.sh new DISK                 makes LAB, with a copy of this Tiger disk
#   lab.sh start [NAME=VALUE...]    starts the program just built (make -C ports); up: waits for Tiger's desktop
#   lab.sh do 'COMMAND'             a shell command in Tiger, through Ptolemy Tools (T=seconds it may take)
#   lab.sh down                     Tiger shuts down as it should; kill: the plug is pulled
#   lab.sh shot FILE [OPTIONS]      a picture of the display (ImageMagick's options)
#   lab.sh drop FILE...             files dropped together on the window, or on that of the settings (pip install python-xlib)
#   lab.sh crashes N [NAME=VALUE]   N starts, and how many crash reports each one adds: 0 is the only good number
#   lab.sh stress SECONDS [NAME..]  stress.py: everything at once. A result with BAD in it, or no result, is a fault
#   lab.sh soak SECONDS [NAME..]    thousands of short sleeps: a G4 that is not woken does not answer; and its longest time without
#                                   service (gap_ms: a few ms). Both also with PT_CPUS=2
# Needs xvfb, openbox, xdotool, imagemagick.
L=${LAB:-/tmp/lab}; P=$(cd "$(dirname "$0")/../.." && pwd); C=$L/.config/Ptolemy-Ports; export DISPLAY=${LAB_DISPLAY:-:77} HOME=$L
me() { pgrep -x -f "$L/ptolemy-ports" | tail -1; }
up() { local i; for i in $(seq 1 90); do T=5 "$0" do true > /dev/null 2>&1 && return; sleep 1; done; echo "no answer from Tiger"; return 1; }
run() { python3 -I "$P/tools/agentctl.py" --socket "$C/tools.$(me)" --timeout "${T:-30}" -- "$@"; }
reports() { "$0" do 'cat /Library/Logs/CrashReporter/*.log ~/Library/Logs/CrashReporter/*.log 2>/dev/null | grep -c ^Date/Time'; }
W=$1; shift
case $W in
new) mkdir -p "$C"; chmod 700 "$C"; cp -a --reflink=auto "$1" "$L/Tiger.sparsebundle"
	printf 'disk %s\nramsize 1610612736\ncpu 7447a\nscreen win/1024/768\nether slirp\n' "$L/Tiger.sparsebundle" > "$C/prefs" ;;
start) "$0" kill; pgrep -f "Xvfb $DISPLAY" > /dev/null || { (setsid nohup Xvfb "$DISPLAY" -screen 0 1600x1200x24 > /dev/null 2>&1 &); sleep 2; (setsid nohup openbox > /dev/null 2>&1 &); sleep 1; }
	cp "$P/ports/build/ptolemy-ports" "$P/ports/openbios-ppc" "$L/" || exit 1; xdotool mousemove 5 5
	(setsid nohup env SDL_AUDIODRIVER=dummy PP_NOGUI=1 "$@" "$L/ptolemy-ports" > "$L/out.txt" 2>&1 &) ;;
up) up ;;
do) run /bin/sh -c "$1" ;;
down) T=9 "$0" do "osascript -e 'tell application \"Finder\" to shut down'" > /dev/null 2>&1
	for i in $(seq 1 60); do [ -n "$(me)" ] || exit 0; sleep 1; done; echo "still there"; exit 1 ;;
kill) for i in 1 2 3 4 5; do [ -n "$(me)" ] || break; kill -9 "$(me)"; sleep .5; done ;;
shot) import -window root "${@:2}" "$1" ;;
drop) F=(); for f; do F+=("$(realpath "$f")"); done; python3 -I "$P/ports/lab/drop.py" "$(xdotool search --name '^Ptolemy-Ports p' | tail -1)" "${F[@]}" ;;
crashes) for i in $(seq 1 "$1"); do "$0" start "${@:2}"; up; sleep 15; B=$(reports); [ $i = 1 ] || echo "start $i: $((B - A)) more"; A=$B; "$0" down; done ;;
stress) "$0" start "${@:2}"; up; T=$(($1 + 90)) run /usr/bin/python -c "$(cat "$P/ports/lab/stress.py")" "$1" ;;
soak) "$0" start PT_PROFILE=1 "${@:2}"; up; sleep 15
	T=$(($1 + 30)) "$0" do "perl -e '\$e = time + $1; while (time < \$e) { select(undef, undef, undef, rand(0.003)); \$n++ } print \"sleeps \$n\\n\"'"
	grep '^counters' "$C/log.txt" | grep -oE 'gap_ms=[0-9]+' | sort -t= -k2 -n | tail -1 ;;
*) sed -n 3,17p "$0" ;;
esac

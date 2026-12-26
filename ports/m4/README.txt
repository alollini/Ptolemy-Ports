PTOLEMY-PORTS @VERSION@ FOR APPLE SILICON (M1 AND LATER, MACOS 15 OR LATER)
======================================================================

This is Ptolemy itself, by dadanobel: its engine, its window, its Metal
graphics card. Ptolemy-Ports adds:
- your shared folders, on the desktop of Mac OS X, each with its name;
- a USB disk in Mac OS Extended, that the Mac itself reads and writes;
- the history of the Mac's disk: a state at each start, then each hour;
- its settings window, shared with ShapeShiftShaver and Basilisk II.
The mouse, the keyboard and the menus are Ptolemy's here. Intel Macs, Linux
and Windows have a window of our own; the same one will come here.

It has its own name and settings (Library/Application Support/Ptolemy-Ports
Apple silicon), and neither reads nor writes anything of Ptolemy's.

FIRST START
1. In the Finder, duplicate your disk of Mac OS X, made by Ptolemy (Cmd-D):
   a copy takes a second. Never give the original.
2. Open the program. macOS refuses it the first time, since Apple has not
   signed it: System Settings, Privacy and Security, Open Anyway.
3. In the settings window: the copy as the startup disk, a shared folder if
   you like, then Start.

Problems: https://github.com/alollini/Ptolemy-Ports/issues (not to dadanobel)

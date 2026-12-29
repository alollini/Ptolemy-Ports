Ptolemy-Ports @VERSION@
===============

Ptolemy, by dadanobel, emulates a PowerPC G4 Mac on Apple silicon. This is
the same machine on Linux (Intel, AMD, Raspberry Pi 5), on Windows and on
Intel Macs.

WHAT THIS VERSION DOES
  It runs Mac OS X 10.4.11 Tiger, with Classic: desktop, network, sound. The
  PowerPC is translated for this processor, which also draws everything,
  unless you try the 3D card (SCREEN, below).
  Other versions of Mac OS X were not tried; Mac OS 9 does not start by
  itself yet.
  This is for testers. Thank you for trying it.

COMPUTER
  An Intel or AMD processor of 64 bits with SSE4.1 (Intel since 2008, AMD
  since 2011). Without it the program starts, and is very slow.
  Or a Raspberry Pi 5 with a 64-bit system (download "linux-arm64"): 8 GB,
  or 4 GB with a Mac of 1 GB. One G4 only there. New: tell us how it goes.

START
  Linux    menu: System, Ptolemy-Ports (or its icon on the desktop)
  Windows  Ptolemy-Ports.exe. Windows may say it does not know the program:
           More info, Run anyway.
  Mac      the first time: System Settings, Privacy and Security, Open
           Anyway (macOS 14 and older: Control-click the program, Open).

SETTINGS
  Their window opens at the first start, and when something must be fixed;
  otherwise the Mac starts at once. During a session: Ctrl and the comma,
  or, on a Mac, Settings... in the program's menu. It is ShapeShiftShaver's
  and Basilisk II's.

A FOLDER TO COPY
  A file named "prefs" beside the program (on a Mac, beside the
  application) serves alone: the settings are read from it and written in
  it, and a disk or a folder that lies there too is written by its name
  only. Copy the whole folder to another computer: it starts as it was.
  Without that file nothing changes. To make one: copy the settings file.

YOUR DISKS
  The settings have a list of them: the Mac starts from the first, the
  others are on its desktop. Add..., or drop them on that window: a disk
  made by Ptolemy (the folder whose name ends in .sparsebundle), a raw disk
  image, a .dsk of ShapeShiftShaver or of Basilisk II. USE A COPY: they are
  written to; "Disk, locked": only read. On the running Mac's window too.
  One emulator at a time has a disk: the second one says that it is in use.
  A CD or DVD image (.iso, .cdr) goes in the drive, a folder is shared.
  What is none of these is not taken, and the window says why.

SHARED FOLDERS
  Up to eight folders of this computer, on the Mac's desktop with their
  names, a few seconds after login. Choose them in the settings, or drop
  them there or on the Mac's window. "For Dropbox": Mac OS's own files go in it only
  when something would be lost without them. "For work": all of them.
  They need Ptolemy Tools in the Mac, and its Ethernet in DHCP (System
  Preferences, Network). A Mac without the Tools gets their disc on its
  desktop, two and a half minutes after the start: open ptolemytools, then
  install.command. Once for each Mac disk; the folders then come by
  themselves, the clipboard too. Without the Tools: in the Finder, Go,
  Connect to Server, nfs://192.0.2.1/ and the folder's name.

  A file dropped on the Mac's window is copied to its desktop, and opened
  if it is an archive or a disk image (Ptolemy Tools).
  A CD or DVD image dropped there goes into the Mac's drive.

CLIPBOARD
  Text goes with you from one window to the other (Ptolemy Tools).

A REAL USB DISK (Linux, Mac)
  Mac OS Extended, journaled or not; the Mac itself reads and writes it.
  On Linux, plug it in: it is on the Mac's desktop. If this computer does
  not let you, the program tells what to do, once. On a Mac: its name in
  the settings. Eject it in the Mac before you unplug it.

HISTORY (Linux on btrfs or XFS, Mac on APFS)
  The state of the Mac's disk at each start, then each hour, is kept beside
  it: settings, History. Open shows one as a second disk, during a session.

SCREEN
  Its size, in the settings, for the next start: the room available (what
  the taskbar or the Dock and the window's frame leave), full screen, or a
  size. Or in Mac OS X, System Preferences, Displays: that choice is kept
  until you choose a size in the settings. In full screen, a size
  with the shape of this screen has no black bands. The window can be made
  larger or smaller and keeps its shape. Thousands or millions of colours:
  at 256, Mac OS X itself draws 5 to 10 times slower.
  After ten minutes without the mouse or the keyboard, Mac OS X puts its
  display to sleep: here its picture stands still, until you move the mouse.
  In Mac OS X: System Preferences, Energy Saver, Never.
  On trial, a 3D card (Quartz Extreme, Core Image, OpenGL): settings,
  "Drawn by this computer's graphics card". It takes OpenGL 3.1. Untick it
  if the picture is wrong or does not come.

TWO OR FOUR PROCESSORS (not on the Raspberry Pi)
  Settings, Machine. Two: for two programs at once, Classic beside Mac OS X,
  or one of Photoshop's filters. Four: only for a program that says that it
  uses four. Each takes a core of this computer when it works.

SAFARI AND TODAY'S SITES
  Tiger's Safari no longer speaks the encryption of today's sites: this
  computer does it for it, and checks their certificates. Type the address
  with http://; settings, Network. Safari's own drawing of pages is of its
  time: many of today's are not shown as they should be.

MAC OS 9'S SYSTEM FOLDER (CLASSIC)
  System-Folder-Cleaner.zip, on the page of downloads: drop it on the
  window. It shows the extensions that an emulated Mac has no use for, puts
  aside those you leave ticked, and can put them back.

STOP
  Close the window: the Mac asks whether to shut down, Return says yes.
  Closing it again within 20 seconds is like pulling the plug.

KEYBOARD
  Apple keyboard, or a computer made by Apple: the keys are what is printed
  on them. PC keyboard: where a Mac has them, Command is Alt and Option is
  the Windows key. The settings change this. On Windows, the Windows key
  goes to the Mac only while it has the keyboard; the settings give it back.
  Control-Return: full screen, and back. In full screen, on Linux and
  Windows, every shortcut goes to the Mac (Command-Tab too).

WHERE THINGS ARE
           settings (text)                    what happened (send it with
                                              any problem)
  Linux    ~/.config/Ptolemy-Ports/prefs      log.txt, same folder
  Windows  Ptolemy-Ports_prefs, beside the    log.txt, same folder
           program
  Mac      ~/Library/Application Support/     log.txt, same folder
           Ptolemy-Ports/prefs
  A folder named "debug" in the first shared folder gets a copy of each
  session's log.txt, named by version, computer and time.
  If someone asks you for a measure: settings, Machine, "Count what the
  translator does"; the numbers are in log.txt when the Mac has shut down.
  Problems: https://github.com/alollini/Ptolemy-Ports/issues
  (here, please, not to dadanobel).

THANKS
  dadanobel (Ptolemy), PsychoSync (Ptolemy-x86_64), coreycusick (ARM without
  a virtual machine), OpenBIOS, SDL 2, Dear ImGui (the settings window).
  GPL-2.0-or-later: see LICENSE. Source of this very version:
  https://github.com/alollini/Ptolemy-Ports/tree/@VERSION@
  No Apple, ATI or 3dfx software is included.

Ptolemy-Ports @VERSION@
===============

Ptolemy, by dadanobel, emulates a PowerPC G4 Mac on Apple silicon. This is
the same machine on Linux, on Windows and on Intel Macs.

WHAT THIS VERSION DOES
  It runs Mac OS X 10.4.11 Tiger: desktop, Finder, network, sound. The
  PowerPC is translated for this processor. Everything is drawn by the
  processor: no 3D card for the Mac yet (no Quartz Extreme, no Core Image).
  Other versions of Mac OS were not tried.
  This is for testers. Thank you for trying it.

COMPUTER
  An Intel or AMD processor of 64 bits with SSE4.1 (Intel since 2008, AMD
  since 2011). Without it the program starts, and is very slow.

START
  Linux    menu: System, Ptolemy-Ports (or its icon on the desktop)
  Windows  Ptolemy-Ports.exe. Windows may say it does not know the program:
           More info, Run anyway.
  Mac      the first time: System Settings, Privacy and Security, Open
           Anyway (macOS 14 and older: Control-click the program, Open).

SETTINGS
  Their window opens at each start; Start goes on. During a session: Ctrl
  and the comma, or, on a Mac, Settings... in the program's menu. It is
  ShapeShiftShaver's and Basilisk II's.

YOUR DISK
  Choose it in the settings, or drop it on their window: a disk made by
  Ptolemy (the folder whose name ends in .sparsebundle), a raw disk image,
  or a CD or DVD image (.iso, .cdr). USE A COPY: it is written to.

FILES: THE UNIX FOLDER
  A folder of this computer that Mac OS X shows on its desktop, as the
  volume "Unix": files go both ways, resource forks included, and it can be
  a Dropbox folder. Choose it in the settings, or drop it on the Mac's
  window. The Mac needs its Ethernet in DHCP (System Preferences, Network).
  Linux and Mac: with Ptolemy Tools it is there a few seconds after login.
  Windows, or without the Tools: in the Finder, Go, Connect to Server,
  nfs://192.0.2.1/Unix

  A file dropped on the Mac's window is copied to its desktop, and opened
  if it is an archive or a disk image (Linux and Mac, Ptolemy Tools).
  A CD or DVD image dropped there goes into the Mac's drive.

SCREEN
  Mac OS X offers all sizes up to this screen's, in System Preferences,
  Displays, and keeps the one you choose. The window can be made larger or
  smaller and keeps its shape. Thousands or millions of colours: at 256,
  Mac OS X itself draws 5 to 10 times slower.

STOP
  Close the window: the Mac asks whether to shut down, Return says yes.
  Closing it again within 20 seconds is like pulling the plug.

KEYBOARD
  Apple keyboard, or a computer made by Apple: the keys are what is printed
  on them. PC keyboard: where a Mac has them, Command is Alt and Option is
  the Windows key. The settings change this.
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
  Problems: https://github.com/alollini/Ptolemy-Ports/issues
  (here, please, not to dadanobel).

THANKS
  dadanobel (Ptolemy), PsychoSync (Ptolemy-x86_64), OpenBIOS, SDL 2,
  Dear ImGui (the settings window).
  GPL-2.0-or-later: see LICENSE. Source of this very version:
  https://github.com/alollini/Ptolemy-Ports/tree/@VERSION@
  No Apple, ATI or 3dfx software is included.

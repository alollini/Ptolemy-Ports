Ptolemy-Ports @VERSION@
===============

Ptolemy, by dadanobel, emulates a PowerPC G4 Mac on Apple silicon. This is
the same machine on Linux, on Windows and on Intel Macs.

WHAT THIS VERSION DOES
  It runs Mac OS X 10.4.11 Tiger: desktop, Finder, network, sound. The
  PowerPC is translated for this processor. Everything is drawn by the
  processor: no 3D card for the Mac yet (no Quartz Extreme, no Core Image),
  and no window for the settings. Other versions of Mac OS were not tried.
  This is for testers. Thank you for trying it.

START
  Linux    menu: System, Ptolemy-Ports (or its icon on the desktop)
  Windows  Ptolemy-Ports.exe. Windows may say it does not know the program:
           More info, Run anyway.
  Mac      the first time: System Settings, Privacy and Security, Open
           Anyway (macOS 14 and older: Control-click the program, Open).

YOUR DISK
  Drop it on the window: a disk made by Ptolemy (the folder whose name ends
  in .sparsebundle), a raw disk image, or a CD or DVD image (.iso, .cdr).
  The machine starts again with it, and remembers it. USE A COPY: it is
  written to.
  Another disk: drop it on the window too; it is used at the next start.

FILES AND PROGRAMS FOR THE MAC
  A CD or DVD image dropped on the window while the Mac runs is on its
  desktop a few seconds later. To send files this way, put them in an .iso
  image first. The clipboard and files dropped one by one: not yet.

STOP
  Close the window: the Mac asks whether to shut down, Return says yes.
  Closing it again within 20 seconds is like pulling the plug.

KEYBOARD
  Apple keyboard: the keys are what is printed on them. PC keyboard: where
  a Mac has them, Command is Alt and Option is the Windows key. Otherwise:
  the setting "modkeys", as in ShapeShiftShaver (com: Apple, cmo: PC).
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
  ramsize: memory in bytes (1.5 GB). jit false: without the translator,
  slow, to compare when something goes wrong.

  Problems: https://github.com/alollini/Ptolemy-Ports/issues
  (here, please, not to dadanobel).

THANKS
  dadanobel (Ptolemy), PsychoSync (Ptolemy-x86_64), OpenBIOS, SDL 2.
  GPL-2.0-or-later: see LICENSE. Source of this very version:
  https://github.com/alollini/Ptolemy-Ports/tree/@VERSION@
  No Apple, ATI or 3dfx software is included.

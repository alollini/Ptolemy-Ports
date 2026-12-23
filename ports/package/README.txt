Ptolemy-Ports @VERSION@
===============

Ptolemy, by dadanobel, emulates a PowerPC G4 Mac on Apple silicon. This is
the same machine on Linux, on Windows and on Intel Macs.

WHAT THIS VERSION DOES
  It starts the machine: its firmware, screen, keyboard, mouse, sound and
  network. The PowerPC is still interpreted, one instruction after the
  other: exact, but slow. Mac OS X has not been tried with it yet, and
  there is no 3D. It is here to find out whether the program starts well on
  many different computers. Thank you for trying it.

START
  Linux    menu: System, Ptolemy-Ports (or its icon on the desktop)
  Windows  Ptolemy-Ports.exe. Windows may say it does not know the program:
           More info, Run anyway.
  Mac      the first time: System Settings, Privacy and Security, Open
           Anyway (macOS 14 and older: Control-click the program, Open).
  The window stays black for 10 to 20 seconds, then becomes white: the
  firmware says that it finds no system, and waits at "0 >".

YOUR DISK
  Drop it on the window: a disk made by Ptolemy (the folder whose name ends
  in .sparsebundle), a raw disk image, or a CD or DVD image (.iso, .cdr).
  The machine starts again with it. USE A COPY: it is written to.

KEYBOARD
  PC keyboard: Command is Alt, Option is the Windows key, as they are
  placed on a Mac.

FILES
           settings (text)                    what happened (send it with
                                              any problem)
  Linux    ~/.config/Ptolemy-Ports/prefs      log.txt, same folder
  Windows  Ptolemy-Ports_prefs, beside the    log.txt, same folder
           program
  Mac      ~/Library/Application Support/     log.txt, same folder
           Ptolemy-Ports/prefs
  Memory: 1.5 GB (the line ramsize, in bytes).

  Problems: https://github.com/alollini/Ptolemy-Ports/issues
  (here, please, not to dadanobel).

THANKS
  dadanobel (Ptolemy), PsychoSync (Ptolemy-x86_64), OpenBIOS, SDL 2.
  GPL-2.0-or-later: see LICENSE. Source of this very version:
  https://github.com/alollini/Ptolemy-Ports/tree/@VERSION@
  No Apple, ATI or 3dfx software is included.

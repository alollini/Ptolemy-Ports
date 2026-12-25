# Ptolemy-Ports

[Ptolemy](https://github.com/dadanobel/ptolemy), by dadanobel, is a PowerPC Mac emulator for Apple silicon: it runs
Mac OS X 10.2 to 10.5 and Mac OS 9.2.2, fast, with 3D on the host's graphics card. This project carries it to other
computers, so that machines people already own can keep running their PowerPC software.

**Early days.** Mac OS X 10.4.11 Tiger runs, with shared folders, real USB disks, the clipboard, a history of its disk, and
the settings window of [ShapeShiftShaver](https://github.com/alollini/ShapeShiftShaver). The processor draws; a 3D card,
drawn by this computer's own with OpenGL, is there on trial. Not here yet: Mac OS 9, a second processor, a real CD. These
versions are for testers. They want an Intel or AMD processor with SSE4.1 (2008 and later). On an Apple silicon Mac, use
Ptolemy itself.

| Computer | State |
|---|---|
| Linux amd64 (Debian 13, Q4OS) | Tiger runs |
| Windows 10 and 11, 64-bit | the same code; Tiger seen under Wine only |
| Intel Macs, macOS 10.13 and later | the same code; Tiger seen through Rosetta 2, not on an Intel Mac yet |
| Raspberry Pi 5, Debian 13 | planned |

An Intel Mac with macOS 15 and an AMD graphics card can already use
[Ptolemy-x86_64](https://github.com/PsychoSync/Ptolemy-x86_64), by PsychoSync.

Downloads: [Releases](https://github.com/alollini/Ptolemy-Ports/releases). You bring your own Mac OS: a disk made by
Ptolemy (work on a copy), or an install disc image. This repository holds no Apple, ATI or 3dfx software.

Please report problems of these ports here, not to dadanobel.

## For the curious

The ports are in [ports/](../ports); everything else is Ptolemy and Ptolemy-x86_64, whose own
[README](../README.md) is kept. How and why: [docs/manual.txt](../docs/manual.txt).

## Thanks

This project is mostly other people's work, put together:

- dadanobel: Ptolemy;
- PsychoSync: Ptolemy-x86_64, the translator from PowerPC to x86-64;
- coreycusick: the ARM64 translator without a hypervisor;
- OpenBIOS; SDL 2; Dear ImGui; linuxkid473, G-Nug85 and Spartan0285: the Radeon work in QEMU.

GPL-2.0-or-later, see [LICENSE](../LICENSE).

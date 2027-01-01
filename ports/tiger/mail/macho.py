#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# macho.py PROGRAM.elf OUT - a static PowerPC ELF program without a library, put in the form that Mac OS X starts (Mach-O, MH_EXECUTE
# with its first registers, LC_UNIXTHREAD). Nothing of Apple's: the numbers are those of the format's public description.
import struct, sys
elf = open(sys.argv[1], 'rb').read()
assert elf[:6] == b'\x7fELF\x01\x02', 'not a 32-bit big-endian ELF'
entry, phoff = struct.unpack('>II', elf[24:32])
phsize, phnum = struct.unpack('>HH', elf[42:46])
PAGE = 4096
parts = [p for p in (struct.unpack('>8I', elf[phoff + i * phsize:][:32]) for i in range(phnum)) if p[0] == 1 and p[5]]
assert len(parts) == 2 and parts[0][2] == 2 * PAGE and not parts[0][6] & 2 and not parts[1][6] & 1 and parts[1][2] % PAGE == 0, parts
up = lambda n: (n + PAGE - 1) // PAGE * PAGE
segment = lambda name, *n: struct.pack('>II16s8I', 1, 56, name, *n)
(_, toff, tva, _, tfile, tmem, _, _), (_, doff, dva, _, dfile, dmem, _, _) = parts
text = PAGE + up(tfile) # the header has the first page, at 0x1000
commands = [segment(b'__PAGEZERO', 0, PAGE, 0, 0, 0, 0, 0, 4),
            segment(b'__TEXT', PAGE, text, 0, text, 7, 5, 0, 0),
            segment(b'__DATA', dva, up(dmem), text, up(dfile), 7, 3, 0, 0),
            struct.pack('>IIII', 5, 16 + 160, 1, 40) + struct.pack('>40I', entry, *[0] * 39)]
head = struct.pack('>7I', 0xFEEDFACE, 18, 0, 2, len(commands), sum(map(len, commands)), 1) + b''.join(commands)
pad = lambda b: b + bytes(up(len(b)) - len(b))
assert dva >= PAGE + text and len(head) <= PAGE
open(sys.argv[2], 'wb').write(pad(head) + pad(elf[toff:toff + tfile]) + pad(elf[doff:doff + dfile]))

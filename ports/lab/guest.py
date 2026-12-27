#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""guest.py KERNEL PROGRAM [NAME...]: Mac OS X 10.4.11's processes, read in the memory of the Ptolemy-Ports that runs (nothing is stopped, nothing
asked of the Mac: it also answers when Tiger does not). KERNEL: a copy of Tiger's /mach_kernel, for its names. PROGRAM: the ptolemy-ports that runs,
with its symbols. For the processes named: their threads, and what each waits for. "shut 1": told to leave, and still there (Tiger's end)."""
import bisect, os, re, struct, subprocess, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")
C = """#include "ppc.h"
#include <stddef.h>
#include <stdio.h>
int main(void) { printf("%zu %zu %zu %zu %zu", offsetof(CPU, spr), offsetof(CPU, preg), sizeof(PRegion), offsetof(PRegion, host), offsetof(PRegion, size)); }"""


def program(binary):
    pid = int(subprocess.run(["pgrep", "-xn", "ptolemy-ports"], capture_output=True, text=True, check=True).stdout)
    base = next(int(l.split("-")[0], 16) for l in open(f"/proc/{pid}/maps") if l.split()[-1].endswith("ptolemy-ports") and l.split()[2] == "00000000")
    names = (l.split() for l in subprocess.run(["nm", binary], capture_output=True, text=True, check=True).stdout.splitlines())
    return open(f"/proc/{pid}/mem", "rb", 0), base + next(int(f[0], 16) for f in names if f[-1] == "cpu_of")


def layout():
    out = "/tmp/guest-layout"
    subprocess.run(["cc", "-w", "-I" + ROOT + "/epicycle", "-I" + ROOT + "/ports/compat", "-x", "c", "-", "-o", out], input=C, text=True, check=True)
    return map(int, subprocess.run([out], capture_output=True, text=True, check=True).stdout.split())


mem, cpu_of = program(sys.argv[2])
SPR, PREG, EACH, HOST, SIZE = layout()


def host(at, n):
    return os.pread(mem.fileno(), n, at)


cpu, = struct.unpack("<Q", host(cpu_of, 8))
ram, = struct.unpack("<Q", host(cpu + PREG + HOST, 8))
sdr1, = struct.unpack("<I", host(cpu + SPR + 4 * 25, 4))


def read(ea, n=4):
    """n bytes of the kernel's memory; its segment s is VSID s << 14, its first 32 MB are where they say"""
    out = b""
    while n:
        k, pa = min(n, 4096 - (ea & 4095)), ea
        if ea >= 0x2000000:
            vsid, page, pa = ea >> 28 << 14, ea >> 12 & 0xffff, None
            for second in 0, 1:
                h = (vsid ^ page) ^ -second
                for a, b in struct.iter_unpack(">II", host(ram + ((sdr1 & 0xffff0000) | (h & ((sdr1 & 0x1ff) << 10 | 0x3ff)) << 6), 64)):
                    if a == 0x80000000 | vsid << 7 | second << 6 | page >> 10:
                        pa = b & ~4095 | ea & 4095
            if pa is None:
                return b""
        out += host(ram + pa, k)
        ea, n = ea + k, n - k
    return out


def word(ea):
    b = read(ea)
    return struct.unpack(">I", b)[0] if b else 0


def symbols(path):
    b, at, s = open(path, "rb").read(), 28, {}
    for _ in range(struct.unpack_from(">I", b, 16)[0]):
        cmd, size = struct.unpack_from(">II", b, at)
        if cmd == 2:
            first, n, text, _ = struct.unpack_from(">4I", b, at + 8)
        at += size
    for i in range(n):
        x, kind, _, _, v = struct.unpack_from(">IBBHI", b, first + 12 * i)
        if not kind & 0xe0 and v:
            s.setdefault(b[text + x:b.index(0, text + x)].decode("latin1"), v)
    return s


sym = symbols(sys.argv[1])
places = sorted((a, n) for n, a in sym.items())


def name(a):
    i = bisect.bisect_right(places, (a, "~")) - 1
    return "%s+%x" % (places[i][1], a - places[i][0]) if 0 <= i and a < 0x400000 else "%08x" % a


p = word(sym["_allproc"])
while p:
    pid, who, shut = word(p + 36), read(p + 195, 17).split(b"\0")[0].decode("latin1"), read(p + 33, 1)
    print("%5d %-17s %s proc %08x" % (pid, who, "shut 1" if shut == b"\1" else "      ", p))
    if who in sys.argv[3:]:
        task = word(p + 228)
        head, count = task + 40, word(task + 48)
        t, link = word(head), 0
        all_of_it = struct.unpack(">300I", read(t, 1200)) if t else ()
        for i in range(30, len(all_of_it)):         # where a thread keeps the next one: found by the list's own end
            if all_of_it[i] == head and count == 1 or i + 1 < len(all_of_it) and count > 1 and all_of_it[i + 1] == head:
                link = 4 * i
                break
        while t and t != head and link:
            event = word(t + 20)
            near = " (this process + %x)" % (event - p) if 0 <= event - p < 0x300 else ""
            print("      thread %08x waits for %s%s" % (t, name(event) if event else "nothing", near))
            t = word(t + link)
    p = word(p)

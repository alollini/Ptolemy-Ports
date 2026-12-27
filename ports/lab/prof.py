#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""prof.py LOG PROGRAM TIGER [N]: names the places of a log.txt's lines "profile:" (ports/threads.c; setting jitcounters). PROGRAM: the same one,
not stripped. TIGER: a folder with Tiger's files under their paths ("Macintosh HD" as 7z takes it out of the disk): its libraries have
fixed addresses, so a place names its function."""
import bisect, collections, os, pickle, struct, subprocess, sys


def nm(tool, path):
    r = subprocess.run([*tool, path], capture_output=True, text=True, errors='replace').stdout
    for l in r.splitlines():
        f = l.split(None, 2)
        if len(f) == 3 and f[1] in 'tTsSwW' and not f[2].startswith('__mh_'):
            yield int(f[0], 16), f[2]


def macho(path):
    """The functions of a PowerPC Mach-O file (llvm-nm refuses Tiger's: too old for it)."""
    b = open(path, 'rb').read()
    if b[:4] == b'\xca\xfe\xba\xbe':
        for i in range(struct.unpack('>I', b[4:8])[0]):
            cpu, _, at, size, _ = struct.unpack_from('>5I', b, 8 + 20 * i)
            if cpu == 18:
                b = b[at:at + size]
                break
    if b[:4] != b'\xfe\xed\xfa\xce':
        return
    at = 28
    for _ in range(struct.unpack_from('>I', b, 16)[0]):
        cmd, size = struct.unpack_from('>II', b, at)
        if cmd == 2:
            sym, n, text, _ = struct.unpack_from('>4I', b, at + 8)
            for i in range(n):
                x, kind, _, _, a = struct.unpack_from('>IBBHI', b, sym + 12 * i)
                if kind & 0xee == 0x0e and a: # in a section, and no debugger's note
                    yield a, b[text + x:b.index(0, text + x)].decode('mac_roman')
        at += size


def tiger(root):
    cache = os.path.join(root, 'symbols.pickle')
    if os.path.exists(cache):
        return pickle.load(open(cache, 'rb'))
    rows = []
    for d, _, files in os.walk(root):
        for n in files:
            p = os.path.join(d, n)
            if not os.path.islink(p) and os.path.getsize(p) >= 4096 and not n.endswith('.jnilib'):
                rows += [(a, s, n) for a, s in macho(p) if a >= 0x80000000 or n == 'mach_kernel']
    rows.sort()
    pickle.dump(rows, open(cache, 'wb'))
    return rows


host = sorted(nm(['nm', '-n'], sys.argv[2]))
guest = tiger(sys.argv[3])
top = int(sys.argv[4]) if len(sys.argv) > 4 else 40
ha, ga = [r[0] for r in host], [r[0] for r in guest]


def named(at): # as threads.c writes a place
    lib, plus, x = at.rpartition('+')
    if plus:
        k = bisect.bisect_right(ha, int(x, 16)) - 1
        return at if lib or k < 0 else f'C: {host[k][1]}'
    user, pc = at.endswith('u'), int(at.rstrip('u'), 16)
    k = bisect.bisect_right(ga, pc) - 1
    where = guest[k] if k >= 0 and (user or pc < 0x600000) and pc - guest[k][0] < 0x20000 else None
    return f'{where[1]} [{where[2]}]' if where else f'{"program" if user else "kernel"} {pc >> 12:05x}xxx'


for line in open(sys.argv[1], errors='replace'):
    if not line.startswith('profile: '):
        continue
    title, _, places = line.strip().partition(' code: ')
    sums = collections.Counter()
    for p in places.split():
        at, _, part = p.rpartition(':')
        sums[named(at)] += float(part)
    print(title, 'code')
    for k, v in sums.most_common(top):
        print(f'  {v:5.1f} %  {k}')

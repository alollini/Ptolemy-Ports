#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""prof.py SAMPLES PROGRAM TIGER [N]: names what prof.h has measured. TIGER: a folder with Tiger's files under their paths
("Macintosh HD" as 7z takes it out of the disk). Its libraries have fixed addresses, so a pc names its function."""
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


data = open(sys.argv[1], 'rb').read()
host = []
for l in open(sys.argv[1] + '.maps'):
    f = l.split()
    a, b = (int(x, 16) for x in f[0].split('-'))
    if f[2] == '00000000' and len(f) > 5 and f[5][0] == '/': # the first piece of a file: its symbols count from here
        tool = ['nm', '-n'] if os.path.basename(f[5]) == 'ptolemy-ports' else ['nm', '-nD']
        here = sys.argv[2] if tool[1] == '-n' else f[5]
        tag = '' if tool[1] == '-n' else ' [' + os.path.basename(f[5]) + ']'
        host += [(a + x, s.split('@')[0] + tag) for x, s in nm(tool, here)]
    if len(f) > 5 and f[5] == '[vdso]':
        host += [(a, 'the clock [vdso]'), (b, '?')]
host.sort()
guest = tiger(sys.argv[3])
top = int(sys.argv[4]) if len(sys.argv) > 4 else 30
ha, ga = [r[0] for r in host], [r[0] for r in guest]
kinds, names, images = collections.Counter(), collections.Counter(), collections.Counter()
n = len(data) // 24
for i in range(n):
    rip, pc, msr, tid, off = struct.unpack_from('<QIIII', data, i * 24)
    user = msr >> 14 & 1
    k = bisect.bisect_right(ga, pc) - 1
    where = guest[k] if k >= 0 and (user or pc < 0x600000) and pc - guest[k][0] < 0x20000 else None
    label = f'{where[1]} [{where[2]}]' if where else f'{"user" if user else "kernel"} {pc >> 12:05x}xxx'
    if rip:
        h = bisect.bisect_right(ha, rip) - 1
        f = host[h][1] if h >= 0 else '?'
        kinds['C: ' + f] += 1
    else:
        kinds['translated code'] += 1
        names[label] += 1
        images[where[2] if where else label.split()[0]] += 1
print(f'{n} samples')
for title, c in ('PROGRAM', kinds), ('TIGER, by file', images), ('TIGER, by function', names):
    print(title)
    for k, v in c.most_common(top):
        print(f'  {100 * v / max(n, 1):5.1f} %  {k}')

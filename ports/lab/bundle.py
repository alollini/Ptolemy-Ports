#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""bundle.py - moves a Mac OS X disk (.sparsebundle, one HFS+ volume) without its empty blocks: 6.3 GB on Alex's disk
are 825 MB on the way. It reads the disk and never writes to it.
  bundle.py pack DISK.sparsebundle | zstd -10 --long=27 | split -b 130m - piece.
  cat piece.* | zstd -dc --long=27 | bundle.py unpack COPY.sparsebundle
Both print the same SHA-256. The volume must have been unmounted cleanly: pack checks it."""
import hashlib, os, plistlib, struct, sys


class Disk:
    def __init__(s, path):
        s.path = path
        s.info = plistlib.load(open(path + '/Info.plist', 'rb'))
        s.band = s.info['band-size']

    def read(s, at, n):
        out = b''
        while n:
            i, o = divmod(at, s.band)
            k = min(n, s.band - o)
            try:
                with open(f'{s.path}/bands/{i:x}', 'rb') as f:
                    f.seek(o)
                    d = f.read(k)
            except FileNotFoundError:
                d = b''
            out += d + bytes(k - len(d))
            at += k
            n -= k
        return out


def pack(path, out):
    d = Disk(path)
    start = 0
    for i in range(1, struct.unpack('>I', d.read(516, 4))[0] + 1):
        e = d.read(512 * i, 512)
        if e[48:57] == b'Apple_HFS':
            start = struct.unpack('>I', e[8:12])[0] * 512
    head = d.read(start + 1024, 512)
    attributes, size, blocks = *struct.unpack('>I', head[4:8]), *struct.unpack('>II', head[40:48])
    assert head[:2] in (b'H+', b'HX') and attributes & 0x100, 'no HFS+ volume, or not unmounted cleanly'
    extents = struct.unpack('>16I', head[128:192])
    assert sum(extents[1::2]) == struct.unpack('>I', head[124:128])[0], 'its bitmap is in more than 8 pieces'
    used = b''.join(d.read(start + extents[i] * size, extents[i + 1] * size) for i in range(0, 16, 2) if extents[i + 1])
    h, n = hashlib.sha256(), 0
    out.write(struct.pack('>IQ', d.band, d.info['size']))
    for name in sorted(os.listdir(path + '/bands'), key=lambda s: int(s, 16)):
        i, b = int(name, 16), bytearray(open(f'{path}/bands/{name}', 'rb').read())
        b += bytes(d.band - len(b))
        for at in range(-(i * d.band - start) % size, d.band, size):
            k = (i * d.band + at - start) // size
            if 0 <= k < blocks and not used[k >> 3] >> (7 - (k & 7)) & 1:
                b[at:at + size] = bytes(min(size, d.band - at))
        if any(b):
            r = struct.pack('>I', i) + b
            h.update(r)
            out.write(r)
            n += 1
    sys.stderr.write(f'{n} bands, SHA-256 {h.hexdigest()}\n')


def unpack(path, f):
    band, size = struct.unpack('>IQ', f.read(12))
    os.makedirs(path + '/bands')
    h, n = hashlib.sha256(), 0
    while r := f.read(band + 4):
        assert len(r) == band + 4, 'cut short'
        h.update(r)
        with open(f'{path}/bands/{struct.unpack(">I", r[:4])[0]:x}', 'wb') as o:
            for k in range(4, band + 4, 4096):
                if any(r[k:k + 4096]):
                    o.seek(k - 4)
                    o.write(r[k:k + 4096])
            o.truncate(band)
        n += 1
    info = {'CFBundleInfoDictionaryVersion': '6.0', 'band-size': band, 'bundle-backingstore-version': 1,
            'diskimage-bundle-type': 'com.apple.diskimage.sparsebundle', 'size': size}
    for x in ('Info.plist', 'Info.bckup'):
        plistlib.dump(info, open(f'{path}/{x}', 'wb'))
    for x in ('token', 'lock'):
        open(f'{path}/{x}', 'w').close()
    sys.stderr.write(f'{n} bands, SHA-256 {h.hexdigest()}\n')


if len(sys.argv) != 3 or sys.argv[1] not in ('pack', 'unpack'):
    sys.exit(__doc__)
pack(sys.argv[2], sys.stdout.buffer) if sys.argv[1] == 'pack' else unpack(sys.argv[2], sys.stdin.buffer)

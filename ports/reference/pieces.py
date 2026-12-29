# SPDX-License-Identifier: GPL-2.0-or-later
# pieces.py FOLDER... - Python 2.3 of Tiger: each extension and control panel with its version ('vers' 1), for the sheet of a
# reference disk. Until classic-mac-tools' own inventory (ORCHESTRE 008, section 4).
import os, struct, sys


def version(path):
    try:
        r = open(path + '/rsrc', 'rb').read()
        data, names = struct.unpack('>2L', r[:8])
        m = r[names:]
        types = struct.unpack('>H', m[24:26])[0]
        for i in range((struct.unpack('>H', m[types:types + 2])[0] + 1) & 0xffff):
            kind, count, at = struct.unpack('>4sHH', m[types + 2 + 8 * i:types + 10 + 8 * i])
            for j in range(count + 1):
                e = m[types + at + 12 * j:types + at + 12 * j + 8]
                if kind == 'vers' and e[:2] == '\0\1':
                    v = r[data + struct.unpack('>L', '\0' + e[5:8])[0] + 4:]
                    return '%x.%x.%x' % (ord(v[0]), ord(v[1]) >> 4, ord(v[1]) & 15)
    except (IOError, struct.error, IndexError):
        pass
    return '-'


for folder in sys.argv[1:]:
    print folder.split('/')[-1] + ':'
    names = [n for n in os.listdir(folder) if os.path.isfile(folder + '/' + n) and n[0] != '.' and n[:4] != 'Icon']
    names.sort()
    for n in names:
        print '  %-34s %s' % (n, version(folder + '/' + n))

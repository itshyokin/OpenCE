#!/usr/bin/env python3
"""Mark a map's empty sounds as MCC's own maps' are: outside the map (its samples
are the player's MCC's). A stub is 72 bytes, the second word "ECHO"."""
import struct, sys
from zlib import crc32
p = sys.argv[1]; d = bytearray(open(p, 'rb').read()); U = lambda o, n=1: struct.unpack_from('<%dI' % n, d, o)
off, size = U(16)[0], U(20)[0]; base = U(off)[0] - 0x28; count = U(off + 12)[0]; n = 0
at = lambda a: off + a - base
for i in range(count):
    e = U(off + 40 + i * 32, 8)
    if e[0] != 0x736e6421: continue
    s = at(e[5]); c, a = U(s + 0x98, 2)
    for r in range(c):
        q = at(a) + r * 0x48; pc, pa = U(q + 0x3C, 2)
        for k in range(pc):
            m = at(pa) + k * 0x7C; z, f, o = U(m + 0x40, 3)
            if z == 72 and d[o + 4:o + 8] == b'ECHO': struct.pack_into('<3I', d, m + 0x40, 72, f | 1, 0); n += 1
print(n, 'sounds are MCC\'s'); open(p, 'wb').write(d)

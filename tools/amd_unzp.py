"""Decompress ZP00 containers: 'ZP00' + u32 LE raw size + zlib stream."""
import sys, zlib, struct, os
src, dst = sys.argv[1], sys.argv[2]
d = open(src, 'rb').read()
assert d[:4] == b'ZP00', d[:4]
n = struct.unpack_from('<I', d, 4)[0]
out = zlib.decompress(d[8:])
print(src, 'declared', n, 'got', len(out))
open(dst, 'wb').write(out)

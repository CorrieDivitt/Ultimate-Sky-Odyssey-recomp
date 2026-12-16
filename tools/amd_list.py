"""List CXM models in a decompressed OBJ/OBJV/OBJJ archive (see docs/MODELS.md).
usage: python -I amd_list.py <decompressed.bin> [tableoff]"""
import sys, struct
d = open(sys.argv[1], 'rb').read()
def cxm(off):
    h = struct.unpack_from('<4s15I', d, off)
    return h
# collect table: u32 offsets starting at tableoff until first CXM
toff = int(sys.argv[2], 0) if len(sys.argv) > 2 else 0x400
offs = []
p = toff
first = None
while True:
    v = struct.unpack_from('<I', d, p)[0]
    if first is not None and p >= first: break
    offs.append(v)
    if v and (first is None or v < first): first = v
    p += 4
starts = sorted(set(o for o in offs if o))
for i, o in enumerate(offs):
    if not o:
        continue
    nxt = next((s for s in starts if s > o), len(d))
    h = cxm(o)
    if h[0] != b'CXM\x00':
        print(f'{i:3d} {o:#08x} not CXM {d[o:o+8].hex()}'); continue
    ver, z, nnode, z2, voff, noff = h[1:7]
    nv = (noff - voff) // 16
    print(f'{i:3d} off={o:#08x} size={nxt-o:#07x} ver={ver} nodes={nnode} verts={nv} hdr={[hex(x) for x in h[7:12]]}')

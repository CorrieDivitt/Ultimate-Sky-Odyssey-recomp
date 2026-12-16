"""CXM model parser (Sky Odyssey). Format notes in docs/MODELS.md. Partial: primitive strides are inferred.
usage: python -I cxm.py <decompressed archive> [tableoff] -> prints type stats"""
import sys, struct
from collections import Counter

STRIDE = {}  # type -> u16 words per primitive (filled by probing)

def header(d, o):
    f = struct.unpack_from('<4s15I', d, o)
    assert f[0] == b'CXM\x00'
    return dict(ver=f[1], nnode=f[3], voff=f[5], noff=f[6], coff=f[8], uvoff=f[9], nodeoff=f[10], polyoff=f[11])

def table(d, toff=0x400):
    if d[0x10:0x14] == b'CXM\x00':   # OBJJ.AMD: fixed 0x57800-byte slots, each 'u32 0x10' + CXM at +0x10
        return [s + 0x10 for s in range(0, len(d), 0x57800) if d[s+0x10:s+0x14] == b'CXM\x00']
    offs, p, first = [], toff, None
    while first is None or p < first:
        v = struct.unpack_from('<I', d, p)[0]; offs.append(v)
        if v and (first is None or v < first): first = v
        p += 4
    return offs

def verts(d, o, h):
    n = (h['noff'] - h['voff']) // 16
    return [struct.unpack_from('<3f', d, o + h['voff'] + 16*i) for i in range(n)]

def node_mats(d, o, h):
    out = []
    for k in range(h['nnode']):
        b = o + h['nodeoff'] + k*0x150
        m = struct.unpack_from('<16f', d, b + 0x110)
        hdr = struct.unpack_from('<4I', d, b)
        out.append((hdr, m))
    return out

def prims(d, o, h, stride, log=None):
    """yield (node, type, [u16...]) ; stops a node list at type 0 or unknown type"""
    base = o + h['polyoff']
    po = struct.unpack_from('<%dI' % h['nnode'], d, base)
    for k, rel in enumerate(po):
        p = o + rel
        while True:
            t, c = struct.unpack_from('<2H', d, p); p += 4
            if t == 0: break
            if t not in stride:
                if log is not None: log[(t,)] += 1
                break
            w = stride[t]
            for i in range(c):
                yield k, t, struct.unpack_from('<%dH' % w, d, p); p += 2*w

def stride_of(t):
    """INFERRED: bit3 quad(4 verts) else tri(3); bit0 per-vertex UV idx; bit1 per-vertex normal idx (else 1);
    bit2 per-vertex colour idx (else 1)."""
    n = 4 if t & 8 else 3
    return n + (n if t & 1 else 0) + (n if t & 2 else 1) + (n if t & 4 else 1)
STRIDE.update({t: stride_of(t) for t in range(1, 16)})

def check(d, o, h, nxt):
    """return number of node lists that parse exactly to the next list start"""
    base = o + h['polyoff']
    po = list(struct.unpack_from('<%dI' % h['nnode'], d, base))
    ends = sorted(set(po)) + [nxt - o]
    ok = 0
    for rel in po:
        end = next(e for e in ends if e > rel)
        p = o + rel
        while True:
            t, c = struct.unpack_from('<2H', d, p); p += 4
            if t == 0 or t not in STRIDE: break
            p += 2 * STRIDE[t] * c
        ok += (t == 0 and (p - o) <= end and end - (p - o) < 16)
    return ok, len(po)

def to_obj(d, o, h, path, name):
    V = verts(d, o, h)
    with open(path, 'w') as f:
        f.write('# %s CXM at %#x, vertices as stored (raw, no node transform)\n' % (name, o))
        for v in V: f.write('v %f %f %f\n' % v)
        cur = None
        for k, t, w in prims(d, o, h, STRIDE):
            if k != cur:
                f.write('g node%02d\n' % k); cur = k
            n = 4 if t & 8 else 3
            vi = [x + 1 for x in w[:n]]
            if any(x > len(V) for x in vi): continue
            if n == 3: f.write('f %d %d %d\n' % tuple(vi))
            else: f.write('f %d %d %d\nf %d %d %d\n' % (vi[0], vi[1], vi[2], vi[1], vi[3], vi[2]))

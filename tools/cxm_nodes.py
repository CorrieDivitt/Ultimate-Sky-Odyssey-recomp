"""Per-node bbox / prim counts for one CXM model. usage: cxm_nodes.py <archive.bin> <id>"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cxm
d = open(sys.argv[1], 'rb').read(); tab = cxm.table(d); o = tab[int(sys.argv[2])]
h = cxm.header(d, o); V = cxm.verts(d, o, h); mats = cxm.node_mats(d, o, h)
from collections import defaultdict
vs = defaultdict(set); pc = defaultdict(int); ty = defaultdict(set)
for k, t, w in cxm.prims(d, o, h, cxm.STRIDE):
    n = 4 if t & 8 else 3; vs[k].update(i for i in w[:n] if i < len(V)); pc[k] += 1; ty[k].add(t)
for k in range(h['nnode']):
    hd, m = mats[k]
    if not vs[k]:
        print(f'{k:3d} hdr={hd[1]:#06x},{hd[2]:#05x} (no prims) T=({m[12]:.1f},{m[13]:.1f},{m[14]:.1f})'); continue
    P = [V[i] for i in vs[k]]
    lo = [min(p[a] for p in P) for a in range(3)]; hi = [max(p[a] for p in P) for a in range(3)]
    print(f'{k:3d} hdr={hd[1]:#06x},{hd[2]:#05x} prims={pc[k]:4d} types={sorted(ty[k])} x[{lo[0]:7.1f},{hi[0]:7.1f}] y[{lo[1]:7.1f},{hi[1]:7.1f}] z[{lo[2]:7.1f},{hi[2]:7.1f}] T=({m[12]:.1f},{m[13]:.1f},{m[14]:.1f})')

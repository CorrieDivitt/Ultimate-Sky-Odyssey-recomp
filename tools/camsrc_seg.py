"""SKYO_TAP camsrc: per-segment (seq ranges) rigid rotation of view-space prims between two fields, vs RAM rotation (own code).
Usage: python -I tools/camsrc_seg.py <dir> <fa> <fb> <seq cut list, e.g. 0,96,139,2579,2711,2751,2791,2818,99999>"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tap_analyse as T
d, fa, fb = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
cuts = [int(x) for x in sys.argv[4].split(',')]
A, B = T.load_prims(d, fa), T.load_prims(d, fb)
ra, rb = T.load_ram(d, fa + 1), T.load_ram(d, fb + 1)   # view written in frame f = RAM at vblank f+1
Rr = T.mm(T.tr([r[:3] for r in rb['view'][:3]]), [r[:3] for r in ra['view'][:3]])
print(f'RAM rotation (vblank {fa+1}->{fb+1}): {T.ang(Rr):.4f} deg axis {T.axis(Rr)}')
segA = lambda p: next(i for i in range(len(cuts) - 1) if cuts[i] <= p['seq'] < cuts[i + 1])
for i in range(len(cuts) - 1):
    pa = [p for p in A if segA(p) == i]; pb = [p for p in B if segA(p) == i]
    va, vb = T.viewpts(pa), T.viewpts(pb)
    common = [k for k in va if k in vb]
    n3 = sum(T.is3d(p) for p in pa)
    if len(common) < 3:
        print(f'seg {cuts[i]}-{cuts[i+1]}: {len(pa)} prims ({n3} 3D), {len(common)} matched'); continue
    P = [pt for k in common for pt in va[k]]; Q = [pt for k in common for pt in vb[k]]
    R, t = T.horn(P, Q)
    res = sorted(math.dist([sum(R[r][c] * p[c] for c in range(3)) + t[r] for r in range(3)], q) for p, q in zip(P, Q))
    zs = sorted(p[2] for p in P)
    print(f'seg {cuts[i]}-{cuts[i+1]}: {len(pa)} prims ({n3} 3D), {len(common)} matched, depth {zs[0]:.0f}..{zs[-1]:.0f}; rot {T.ang(R):.4f} deg axis {T.axis(R)} '
          f't={["%.3f" % x for x in t]} resid med {res[len(res)//2]:.3g}; vs RAM {T.ang(T.mm(T.tr(R), Rr)):.4f} deg')

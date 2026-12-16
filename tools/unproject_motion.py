"""Camera motion between the 4 fields (60/30 Hz check). Usage: python -I tools/unproject_motion.py"""
import json, sys, math
sys.path.insert(0, r'F:/Sky Odyssey/tools')
import unproject_test as U
D = json.load(open(r'F:/Sky Odyssey/build/unproject/prims.json'))
F = {i: [p for p in D['prims'] if p['frame'] == i and p['kind'] in (1, 2)] for i in range(4)}
fx, fy = 450, 211.5
for a, b in ((0, 1), (1, 2), (2, 3), (0, 2), (1, 3)):
    d = []; dpx = []; ident = 0; tot = 0
    for pa, pb in zip(F[a], F[b]):
        if pa['kind'] != pb['kind'] or pa['tex0'] != pb['tex0']: continue
        for va, vb in zip(pa['v'], pb['v']):
            tot += 1; ident += (va[0] == vb[0] and va[1] == vb[1] and va[3] == vb[3])
            Pa, Pb = U.unproject(pa, va, fx, fy), U.unproject(pb, vb, fx, fy)
            if Pa[2] < 300 and 0.5 < va[0] - 1728 < 639 and 0.5 < vb[0] - 1728 < 639 and 0 < va[1] - pa['oy'] < 223.5:  # skip screen-clipped verts
                d.append([Pb[i] - Pa[i] for i in range(3)]); dpx.append(math.hypot(vb[0] - va[0], vb[1] - va[1]))
    n = len(d); med = [sorted(x[i] for x in d)[n // 2] for i in range(3)]
    print('fields %d->%d: verts %d identical(x,y,q) %d; near verts %d median camera-space shift dX %.4f dY %.4f dZ %.4f (|d| %.4f); median screen move %.3f px' % (a, b, tot, ident, n, *med, math.hypot(*med), sorted(dpx)[len(dpx) // 2]))

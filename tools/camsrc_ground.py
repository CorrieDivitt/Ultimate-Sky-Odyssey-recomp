"""SKYO_TAP camsrc: normals of 3D textured triangles (view space from Q) put in world orientation with the RAM view matrix; mean of the
near-horizontal cluster = how far 'up' in the prims is from 'up' in the matrix (own code). Usage: python -I tools/camsrc_ground.py <dir> <field> <ram vblank>"""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tap_analyse as T
d, f, vb = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
M = [r[:3] for r in T.load_ram(d, vb)['view'][:3]]
ns = []
for p in T.load_prims(d, f):
    if not (T.is3d(p) and p['attr'] & 0x10) or len(p['v']) < 3 or min(v['q'] for v in p['v']) <= 0: continue
    P = [((v['x'] / 16.0 - 2048) / v['q'] / T.FX, (v['y'] / 16.0 - 2048) / v['q'] / T.FY, 1 / v['q']) for v in p['v'][:3]]
    a = [P[1][i] - P[0][i] for i in range(3)]; b = [P[2][i] - P[0][i] for i in range(3)]
    n = [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]
    area = math.sqrt(sum(x * x for x in n)) / 2
    if area <= 0: continue
    w = [sum(n[j] / (2 * area) * M[i][j] for j in range(3)) for i in range(3)]   # world = view . M^T
    if w[1] < 0: w = [-x for x in w]
    ns.append((w, area, sum(q[2] for q in P) / 3))
for lim in (5, 10, 20):
    c = [(w, a) for w, a, z in ns if math.degrees(math.acos(min(1, w[1]))) < lim]
    if not c: print(f'within {lim} deg: none'); continue
    s = [sum(w[i] * a for w, a in c) for i in range(3)]; n = math.sqrt(sum(x * x for x in s)); s = [x / n for x in s]
    # tilt of the mean normal, expressed in the view frame: roll (about view Z) and pitch (about view X)
    v = [sum(s[i] * M[i][j] for i in range(3)) for j in range(3)]
    up = [M[1][j] for j in range(3)]
    print(f'field {f} matrix@vblank {vb}: {len(c)}/{len(ns)} tris within {lim} deg of world up (area-weighted); mean normal world {["%.4f" % x for x in s]} '
          f'tilt {math.degrees(math.acos(min(1, s[1]))):.2f} deg; view-frame normal {["%.4f" % x for x in v]} vs matrix up {["%.4f" % x for x in up]}; '
          f'roll diff {math.degrees(math.atan2(v[0], v[1]) - math.atan2(up[0], up[1])):+.2f} deg')

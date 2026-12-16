"""fx/fy fit from k6 diamonds and tree axes; floor planes (k8-k10). Usage: python -I tools/unproject_fit.py [field]"""
import json, sys, math
sys.path.insert(0, r'F:/Sky Odyssey/tools')
import unproject_test as U
D = json.load(open(r'F:/Sky Odyssey/build/unproject/prims.json'))
FIELD = int(sys.argv[1]) if len(sys.argv) > 1 else 1
f = [p for p in D['prims'] if p['frame'] == FIELD]
Q = U.quads(f, 6)
hor = [q for q in Q if max(v[1] for v in q[1]) - min(v[1] for v in q[1]) < 0.6]
ver = [q for q in Q if q not in hor]
sub = lambda a, b: [a[i] - b[i] for i in range(3)]
norm = lambda a: [x / math.hypot(*a) for x in a]
# fx per diamond (fy = 0.47 fx): solve |d1| = |d2| by bisection
fxs = []
for p, vs in hor:
    def g(fx):
        P = [U.unproject(p, v, fx, 0.47 * fx) for v in vs]
        return math.hypot(*sub(P[2], P[0])) - math.hypot(*sub(P[3], P[1]))
    lo, hi = 150.0, 1500.0
    if g(lo) * g(hi) > 0: fxs.append(None); continue
    for _ in range(60):
        m = (lo + hi) / 2
        if g(lo) * g(m) <= 0: hi = m
        else: lo = m
    P = [U.unproject(p, v, lo, 0.47 * lo) for v in vs]
    d1, d2 = sub(P[2], P[0]), sub(P[3], P[1])
    ang = math.degrees(math.acos(sum(a * b for a, b in zip(d1, d2)) / math.hypot(*d1) / math.hypot(*d2)))
    fxs.append((round(lo, 1), round(ang, 1), round(math.hypot(*d1), 2), round(U.depth(6, vs[0]), 0)))
print('per-diamond fx (equal diagonals; fy=0.47fx), angle between diagonals, diagonal length, w:'); [print('   ', x) for x in fxs]
ok = sorted(x[0] for x in fxs if x)
print('median fx', ok[len(ok) // 2], 'range', ok[0], ok[-1])
# fy: tree axis vs ground normal, fx fixed 450
def axis_err(fx, fy):
    ns = []
    for p, vs in hor:
        P = [U.unproject(p, v, fx, fy) for v in vs]
        n = norm(U.cross(sub(P[2], P[0]), sub(P[3], P[1]))); ns.append(n if n[1] < 0 else [-x for x in n])
    nm = norm([sum(n[i] for n in ns) for i in range(3)])
    errs = []
    for p, vs in ver:
        P = [U.unproject(p, v, fx, fy) for v in vs]
        o = sorted(range(4), key=lambda i: vs[i][1])
        top = [(P[o[0]][i] + P[o[1]][i]) / 2 for i in range(3)]; bot = [(P[o[2]][i] + P[o[3]][i]) / 2 for i in range(3)]
        a = norm(sub(top, bot))
        errs.append(math.degrees(math.acos(max(-1, min(1, sum(x * y for x, y in zip(a, nm)))))))
    return sorted(errs)[len(errs) // 2], nm, len(errs)
for fy in (120, 150, 180, 200, 211.5, 230, 260, 300):
    e, nm, n = axis_err(450, fy); print('fy %.1f median tree-axis vs ground-normal angle %.2f deg (n=%d) up=%s' % (fy, e, n, [round(x, 3) for x in nm]))
# floor plane (k8/k9/k10) and foreground k1 plane: least-squares plane via normal from 3 far-apart points
for k in (8, 9, 10):
    pts = [U.unproject(p, v, 450, 211.5) for p in f if p['kind'] == k for v in p['v']]
    pts.sort(key=lambda P: P[2])
    a, b, c = pts[0], max(pts, key=lambda P: P[0]), min(pts, key=lambda P: P[0])
    n = norm(U.cross(sub(b, a), sub(c, a))); n = n if n[1] < 0 else [-x for x in n]
    d = [sum(x * y for x, y in zip(n, P)) for P in pts]
    print('kind', k, 'plane normal', [round(x, 3) for x in n], 'offset median %.1f spread %.2f..%.2f' % (sorted(d)[len(d) // 2], min(d), max(d)))

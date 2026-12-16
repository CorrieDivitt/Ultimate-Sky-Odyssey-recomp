"""Unproject the 3D world of one PS2 GS field of Sky Odyssey to camera space and re-render it from other eye poses.
Usage: python -I tools/unproject_test.py build/unproject/prims.json build/unproject   (prims.json from tools/unproject_load.py)
Own code, pure Python (no numpy). Projection model tested (GS coords, field lines):
  x_gs = 2048 + fx * X / w,  y_gs = 2048 + fy * Y / w,  Q = 1/w,  Z = A/w + B  (A = Zmax*far/(far-near), B = -Zmax/(far-near)).
Constants found in the ELF next to the widescreen anchors: 0x283484 450.0, 0x283488 1.0, 0x28348c 0.47, 0x283498 16777000, 0x28349c 1.0, 0x2834a0 2000, 0x2834a4/a8 2048."""
import sys, os, json, math, struct, zlib
from collections import defaultdict, Counter
ZMAX, NEAR, FAR = 16777000.0, 1.0, 2000.0
A = ZMAX * FAR / (FAR - NEAR); B = -ZMAX / (FAR - NEAR)
WORLD = set(range(1, 11)); TEXTURED = {1, 2, 3, 4, 5, 6, 9, 10}

def depth(kind, v):
    return 1.0 / v[3] if kind in TEXTURED else A / (v[2] - B)

def unproject(p, v, fx, fy):
    w = depth(p['kind'], v)
    return ((v[0] - 2048) * w / fx, (v[1] - 2048) * w / fy, w)

def project(P, fx, fy):
    X, Y, W = P
    return (2048 + fx * X / W, 2048 + fy * Y / W, W)

def quads(prims, kind):
    """k-kind fans: pairs of tris (v0 v1 v2)(v0 v2 v3) -> 4-vertex quads."""
    ps = [p for p in prims if p['kind'] == kind]; out = []
    i = 0
    while i + 1 < len(ps):
        a, b = ps[i]['v'], ps[i + 1]['v']
        if a[0] == b[0] and a[2] == b[1]: out.append((ps[i], [a[0], a[1], a[2], b[2]])); i += 2
        else: i += 1
    return out

def fit(prims):
    """fx, fy from k6 trees: horizontal diamonds (equal diagonals), vertical quads in perpendicular pairs, tree axis normal to the diamond plane."""
    Q = quads(prims, 6)
    hor = [q for q in Q if max(v[1] for v in q[1]) - min(v[1] for v in q[1]) < 0.6]
    ver = [q for q in Q if q not in hor]
    def cost(fx, fy):
        c = []; ns = []
        for p, vs in hor:
            P = [unproject(p, v, fx, fy) for v in vs]
            d1 = [P[2][i] - P[0][i] for i in range(3)]; d2 = [P[3][i] - P[1][i] for i in range(3)]
            l1 = math.hypot(*d1); l2 = math.hypot(*d2)
            c.append(math.log(l1 / l2))
            n = cross(d1, d2); ln = math.hypot(*n); ns.append([x / ln for x in n])
        nm = [sum(n[i] * (1 if n[1] < 0 else -1) for n in ns) for i in range(3)]; ln = math.hypot(*nm); nm = [x / ln for x in nm]
        for p, vs in ver:     # vertical edges v0->v1 and v3->v2 should be parallel to the ground normal
            P = [unproject(p, v, fx, fy) for v in vs]
            for a, b in ((0, 1), (3, 2)):
                e = [P[b][i] - P[a][i] for i in range(3)]; le = math.hypot(*e)
                c.append(math.asin(min(1, math.hypot(*cross(e, nm)) / le)))
        return sum(x * x for x in c) / len(c), len(hor), len(ver)
    best = None
    for fx in range(300, 701, 5):
        for fy in range(120, 321, 5):
            r = cost(fx, fy)
            if best is None or r[0] < best[0]: best = (r[0], fx, fy, r[1], r[2])
    _, fx0, fy0, nh, nv = best
    for fx in [fx0 + d * 0.5 for d in range(-10, 11)]:
        for fy in [fy0 + d * 0.5 for d in range(-10, 11)]:
            r = cost(fx, fy)
            if r[0] < best[0]: best = (r[0], fx, fy, nh, nv)
    return best, cost

def cross(a, b): return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]

def coincident(prims):
    """Vertices of different world kinds at the same GS x,y (exact, 1/16 px): compare their depth."""
    byxy = defaultdict(list)
    for p in prims:
        if p['kind'] in WORLD:
            for v in p['v']: byxy[(v[0], v[1])].append((p['kind'], depth(p['kind'], v)))
    stat = defaultdict(list)
    for key, L in byxy.items():
        ks = {}
        for k, w in L: ks.setdefault(k, w)
        kl = sorted(ks)
        for i in range(len(kl)):
            for j in range(i + 1, len(kl)):
                stat[(kl[i], kl[j])].append(abs(ks[kl[i]] / ks[kl[j]] - 1))
    return stat

def ground_check(prims, kinds_on=(2, 3, 4, 6, 7, 8, 9, 10)):
    """For each vertex of kind k, find k1 triangles that contain its screen point; compare its 1/w to the interpolated 1/w of the
    triangle with the nearest depth to it (relative w error). Small = lies on terrain (decal) or touches it."""
    tris = []
    for p in prims:
        if p['kind'] == 1:
            vs = [(v[0], v[1], 1 / depth(1, v)) for v in p['v']]
            xs = [v[0] for v in vs]; ys = [v[1] for v in vs]
            tris.append((min(xs), max(xs), min(ys), max(ys), vs))
    grid = defaultdict(list)
    for t in tris:
        for gx in range(int(t[0] // 16), int(t[1] // 16) + 1):
            for gy in range(int(t[2] // 16), int(t[3] // 16) + 1): grid[(gx, gy)].append(t)
    out = defaultdict(list)
    for p in prims:
        if p['kind'] not in kinds_on: continue
        for v in p['v']:
            x, y = v[0], v[1]; iw = 1 / depth(p['kind'], v); best = None
            for t in grid.get((int(x // 16), int(y // 16)), []):
                if not (t[0] <= x <= t[1] and t[2] <= y <= t[3]): continue
                (x0, y0, q0), (x1, y1, q1), (x2, y2, q2) = t[4]
                den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
                if den == 0: continue
                l0 = ((y1 - y2) * (x - x2) + (x2 - x1) * (y - y2)) / den; l1 = ((y2 - y0) * (x - x2) + (x0 - x2) * (y - y2)) / den; l2 = 1 - l0 - l1
                if min(l0, l1, l2) < -1e-4: continue
                e = abs((l0 * q0 + l1 * q1 + l2 * q2) / iw - 1)
                if best is None or e < best: best = e
            if best is not None: out[p['kind']].append(best)
    return out

def pct(L, q): L = sorted(L); return L[min(len(L) - 1, int(q * len(L)))]

PAL = {1: (110, 150, 80), 2: (150, 120, 70), 3: (120, 120, 160), 4: (160, 110, 160), 5: (230, 230, 255), 6: (20, 110, 40),
       7: (255, 0, 0), 8: (40, 40, 40), 9: (200, 200, 90), 10: (255, 160, 60)}
BG = (255, 0, 255)

def render(prims, fx, fy, pose, oy, fn):
    """pose: (tx, ty, tz, yaw_deg) eye offset in camera space; renders the field (640x224) with a 1/w Z-buffer, writes 640x448."""
    tx, ty, tz, yaw = pose; c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    W, H = 640, 224; col = [BG] * (W * H); kb = [0] * (W * H); zb = [0.0] * (W * H); ox = 1728.0
    order = sorted((p for p in prims if p['kind'] in WORLD), key=lambda p: p['kind'] == 10)
    maxerr = 0.0
    for p in order:
        V = []
        for v in p['v']:
            X, Y, Z = unproject(p, v, fx, fy)
            X, Y, Z = X - tx, Y - ty, Z - tz
            X, Z = c * X - s * Z, s * X + c * Z
            if Z < NEAR: V = None; break
            x, y, w = project((X, Y, Z), fx, fy)
            if pose == (0, 0, 0, 0): maxerr = max(maxerr, abs(x - v[0]), abs(y - v[1]))
            qt = (v[2] - B) / A if p['kind'] == 5 else 1 / w     # k5 (sky): placed by Q, depth-tested at its Z (=far), like the GS
            V.append((x - ox, y - oy, qt, (X, Y, Z)))
        if not V: continue
        n = cross([V[1][3][i] - V[0][3][i] for i in range(3)], [V[2][3][i] - V[0][3][i] for i in range(3)]); ln = math.hypot(*n) or 1
        sh = 0.35 + 0.65 * abs(n[1] / ln * 0.8 + n[0] / ln * 0.3 - n[2] / ln * 0.5) / 1.0
        base = PAL[p['kind']]; rgb = tuple(min(255, int(ch * min(sh, 1.0))) for ch in base)
        if p['kind'] == 5: rgb = base
        (x0, y0, q0), (x1, y1, q1), (x2, y2, q2) = [t[:3] for t in V]
        den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        if abs(den) < 1e-9: continue
        xa = max(0, int(math.floor(min(x0, x1, x2)))); xb = min(W - 1, int(math.ceil(max(x0, x1, x2))))
        ya = max(0, int(math.floor(min(y0, y1, y2)))); yb = min(H - 1, int(math.ceil(max(y0, y1, y2))))
        add = p['kind'] in (9, 10)
        for yy in range(ya, yb + 1):
            py = yy + 0.5
            for xx in range(xa, xb + 1):
                px = xx + 0.5
                l0 = ((y1 - y2) * (px - x2) + (x2 - x1) * (py - y2)) / den
                if l0 < 0: continue
                l1 = ((y2 - y0) * (px - x2) + (x0 - x2) * (py - y2)) / den
                if l1 < 0 or l0 + l1 > 1: continue
                q = l0 * q0 + l1 * q1 + (1 - l0 - l1) * q2; i = yy * W + xx
                if q >= zb[i] * (1 - 2e-4):
                    if add: o = col[i]; col[i] = tuple((a + b) // 2 for a, b in zip(o, rgb)) if o != BG else rgb
                    else: col[i] = rgb; zb[i] = max(q, zb[i]); kb[i] = p['kind']
    print('   visible pixels per kind', sorted(Counter(kb).items()))
    holes = sum(1 for yy in range(int(H * 0.55), H) for xx in range(W) if col[yy * W + xx] == BG)
    rows = []
    for yy in range(H):
        r = b''.join(bytes(col[yy * W + xx]) for xx in range(W)); rows += [r, r]
    raw = b''.join(b'\0' + r for r in rows)
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(fn, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, 2 * H, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 6)) + ch(b'IEND', b''))
    return maxerr, holes

if __name__ == '__main__':
    D = json.load(open(sys.argv[1])); out = sys.argv[2]; P = D['prims']; FIELD = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    F = defaultdict(list)
    for p in P: F[p['frame']].append(p)
    prims = F[FIELD]; oy = prims[0]['oy']
    print('field', FIELD, 'oy', oy, 'prims', len(prims), 'A', A, 'B', B)
    best, cost = fit(prims)
    print('FIT fx %.1f fy %.1f (field lines) rms %.4g  diamonds %d vertical quads %d' % (best[1], best[2], math.sqrt(best[0]), best[3], best[4]))
    for fx, fy in ((320, 149.3), (450, 211.5), (641.24, 301.4), (best[1], best[2])):
        print('   cost at fx %.1f fy %.1f: rms %.4g' % (fx, fy, math.sqrt(cost(fx, fy)[0])))
    fx, fy = (450.0, 211.5) if '--elf' in sys.argv else (best[1], best[2])
    st = coincident(prims)
    print('coincident vertices across kinds (pair: n, median, max |w_a/w_b - 1|):')
    for k, L in sorted(st.items()): print('   ', k, len(L), '%.2e %.2e' % (pct(L, .5), max(L)))
    g = ground_check(prims)
    print('vertex 1/w vs best covering k1 triangle (kind: n, frac<1e-3, median, p90):')
    for k, L in sorted(g.items()): print('   ', k, len(L), '%.2f' % (sum(1 for e in L if e < 1e-3) / len(L)), '%.2e %.2e' % (pct(L, .5), pct(L, .9)))
    poses = {'orig': (0, 0, 0, 0), 'ipd_left_3p2cm': (-0.032, 0, 0, 0), 'ipd_right_3p2cm': (0.032, 0, 0, 0),
             'left_2m': (-2.0, 0, 0, 0), 'right_2m': (2.0, 0, 0, 0), 'yaw_5deg': (0, 0, 0, 5.0)}
    if '--norender' not in sys.argv:
        for name, pose in poses.items():
            e, h = render(prims, fx, fy, pose, oy, os.path.join(out, f'field{FIELD}_{name}.png'))
            print('render', name, 'max vertex reprojection error px %.2e' % e if pose == (0, 0, 0, 0) else '', 'background pixels in lower 45%%: %d' % h)

"""Sky Odyssey forests: the tree shapes and the leaf pictures, made by our own code (numpy only, no game art, nothing downloaded). Used by build_forest.py.

Mesh space: unit crown radius, y UP, origin at the TOP of the crown, the crown hangs down from it (y <= 0). Edge kinds (the wall of a raised forest
block): y runs 0 (top) .. -1 (foot) and is scaled by the tree's own height, x / z by its radius.
Vertex (16 B): s16 x, y, z (/8192), u16 shade (/32768: how much light the inside of the crown keeps), s8 nx, ny, nz (/127, smooth "foliage"
normals, not the card's own), s8 w (1 = bark), u16 u, v (/65535, into the leaf atlas). Triangle lists; every kind of one detail step has the same vertex count (padded
with empty triangles), so one instanced draw can mix kinds (the vertex shader fetches by kind).
"""
import numpy as np

VDT = np.dtype([('p', '<i2', 3), ('s', '<u2'), ('n', 'i1', 4), ('uv', '<u2', 2)])
assert VDT.itemsize == 16
NKIND, NLOD = 8, 4   # kinds 0..2 broadleaf, 3..4 conifer; the sides of forest blocks: 5 broadleaf foliage, 6 the same at the foot (with trunks), 7 conifer foliage
ATLAS = 512          # four tiles of 256: 0 loose broadleaf tuft, 1 conifer spray, 2 closed leaves (opaque), 3 second broadleaf tuft


# ---------------------------------------------------------------------------------------------- leaf pictures
def _leaf(img, a, cx, cy, ang, ln, wd, tone):
    """one leaf: a pointed ellipse with a light midrib, painted over what is there"""
    r = int(ln) + 2
    x0, x1, y0, y1 = int(cx) - r, int(cx) + r + 1, int(cy) - r, int(cy) + r + 1
    x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, img.shape[1]), min(y1, img.shape[0])
    if x1 <= x0 or y1 <= y0: return
    ys, xs = np.mgrid[y0:y1, x0:x1]
    dx, dy = xs + 0.5 - cx, ys + 0.5 - cy
    c, s = np.cos(ang), np.sin(ang)
    u, v = (dx * c + dy * s) / ln, (-dx * s + dy * c) / wd
    q = np.abs(u) ** 1.6 + np.abs(v) ** 2.0 * (1.0 + 0.6 * np.clip(u, 0, 1))
    m = q < 1.0
    if not m.any(): return
    lit = 1.0 + 0.16 * np.clip(v, -1, 1) - 0.20 * np.clip(q, 0, 1) ** 3 + 0.14 * (np.abs(v) < 0.14)
    sub = img[y0:y1, x0:x1]; sub[m] = (np.asarray(tone)[None, :] * lit[m][:, None])
    a[y0:y1, x0:x1][m] = 1.0


def _tile(kind, seed):
    rng = np.random.default_rng(seed)
    n = 256
    img = np.zeros((n, n, 3)); a = np.zeros((n, n))
    def tone(depth):   # later (upper) leaves are lighter; small hue differences
        t = 0.62 + 0.55 * depth + rng.uniform(-0.12, 0.12)
        h = rng.uniform(-0.07, 0.07)
        return (t * (1 + h), t, t * (1 - 1.3 * h))
    if kind in (0, 3):   # a tuft: leaves in several small bunches round the middle, an uneven outline
        cen = []
        for k in range(9):
            r = 0 if k == 0 else rng.uniform(0.28, 0.66)
            an = k * 2.399963 + rng.uniform(-0.4, 0.4)
            cen.append((n / 2 + np.cos(an) * r * n / 2, n / 2 + np.sin(an) * r * n / 2))
        N = 430 if kind == 0 else 350
        for i in range(N):
            cx, cy = cen[rng.integers(len(cen))]
            rr, th = np.sqrt(rng.random()) * n * 0.17, rng.uniform(0, 6.283)
            ln = rng.uniform(9, 15) if kind == 0 else rng.uniform(11, 18)
            _leaf(img, a, np.clip(cx + rr * np.cos(th), 14, n - 14), np.clip(cy + rr * np.sin(th), 14, n - 14), th + rng.uniform(-0.9, 0.9), ln, ln * rng.uniform(0.45, 0.62), tone(i / N))
    elif kind == 1:      # a conifer spray: a fan of branches from the top edge of the tile (v = 0 is the inner end), needles along each
        for b in range(9):
            an = np.pi / 2 + (b - 4) * 0.2 + rng.uniform(-0.07, 0.07)
            ln = n * rng.uniform(0.68, 0.93) * (1.0 - 0.10 * abs(b - 4) / 4)
            sx, sy = n / 2 + (b - 4) * 9, 6.0
            for i in range(60):
                t = i / 60.0
                px, py = sx + np.cos(an) * ln * t, sy + np.sin(an) * ln * t
                for side in (-1, 1):
                    nl = (18 - 9 * t) * rng.uniform(0.8, 1.2)
                    na = an + side * rng.uniform(0.6, 1.05)
                    _leaf(img, a, np.clip(px + np.cos(na) * nl * 0.7, 6, n - 6), np.clip(py + np.sin(na) * nl * 0.7, 4, n - 6), na, nl, 2.3, tone(0.25 + 0.75 * t * rng.random()))
    else:                # closed leaves: no holes, wraps both ways
        img[:] = 0.42; a[:] = 1.0
        big = np.zeros((n * 2, n * 2, 3)); ba = np.zeros((n * 2, n * 2))
        for i in range(1100):
            cx, cy = rng.uniform(0, n), rng.uniform(0, n); th = rng.uniform(0, 6.283); ln = rng.uniform(7, 13); tn = tone(i / 1100)
            for ox in (0, n):
                for oy in (0, n):
                    if (ox == 0 or cx < 20) and (oy == 0 or cy < 20): _leaf(big, ba, cx + ox, cy + oy, th, ln, ln * 0.55, tn)
        for ox in (0, n):
            for oy in (0, n):
                s = big[oy:oy + n, ox:ox + n]; m = ba[oy:oy + n, ox:ox + n] > 0
                img[m] = s[m]
    m = a > 0.5
    img /= img[m].mean()          # mean of the covered texels = 1: the tree's colour comes from the data, the picture only gives the grain
    img[~m] = 1.0
    return img, a


def leaf_atlas():
    """-> list of mip levels, RGBA8; RGB is the multiplier x 128 (mean 128), A the coverage. The smaller levels keep the covered share (alpha is rescaled)."""
    lv = np.zeros((ATLAS, ATLAS, 4))
    for t in range(4):
        img, a = _tile((0, 1, 2, 3)[t], 7001 + t)
        y, x = (t // 2) * 256, (t % 2) * 256
        lv[y:y + 256, x:x + 256, :3] = img; lv[y:y + 256, x:x + 256, 3] = a
    cov = [float((lv[(t // 2) * 256:(t // 2) * 256 + 256, (t % 2) * 256:(t % 2) * 256 + 256, 3] > 0.5).mean()) for t in range(4)]
    out = []
    w = ATLAS
    cur = lv
    while True:
        o = cur.copy()
        if w >= 8:
            h = w // 2
            for t in range(4):
                sl = (slice((t // 2) * h, (t // 2) * h + h), slice((t % 2) * h, (t % 2) * h + h))
                al = o[sl][:, :, 3]
                if cov[t] < 0.999 and w < ATLAS:
                    thr = np.quantile(al, 1.0 - cov[t])
                    al[:] = np.clip(al * 0.5 / max(thr, 1e-3), 0, 1)
        out.append(np.clip(np.round(o * np.array([128.0, 128.0, 128.0, 255.0])), 0, 255).astype(np.uint8))
        if w == 4: break
        # colour weighted by coverage, so the empty texels do not bleed in
        wt = cur[:, :, 3:4] + 1e-4
        s = lambda q: q.reshape(w // 2, 2, w // 2, 2, q.shape[2]).sum((1, 3))
        nx = np.zeros((w // 2, w // 2, 4))
        nx[:, :, :3] = s(cur[:, :, :3] * wt) / s(wt); nx[:, :, 3] = s(cur[:, :, 3:4])[:, :, 0] / 4.0
        cur = nx; w //= 2
    return out


# ---------------------------------------------------------------------------------------------- meshes
def _unit(v):
    return v / (np.linalg.norm(v, axis=-1, keepdims=True) + 1e-12)


def _uv(tile, q):
    """q (..., 2) in 0..1 -> atlas uv of tile with a small inner margin"""
    off = np.array([(tile % 2) * 0.5, (tile // 2) * 0.5])
    return off + 0.006 + np.asarray(q) * 0.488


def _pack(P, N, UV, S, W):
    v = np.zeros(len(P), VDT)
    v['p'] = np.clip(np.round(P * 8192), -32767, 32767)
    v['n'][:, :3] = np.clip(np.round(N * 127), -127, 127)
    v['n'][:, 3] = W
    v['uv'] = np.clip(np.round(UV * 65535), 0, 65535)
    v['s'] = np.clip(np.round(S * 32768), 0, 65535)
    return v


class Mesh:
    def __init__(self): self.P, self.N, self.UV, self.S, self.W = [], [], [], [], []
    def tri(self, p, n, uv, s):
        self.P += list(p); self.N += list(n); self.UV += list(uv); self.S += list(s); self.W += [0, 0, 0]
    def quad(self, c, t, b, tile, n, s, flip=False):
        """card: centre c, half axes t (u) and b (v, towards the tile's far end); n, s per corner"""
        f = np.cross(t, b); f = f / (np.linalg.norm(f) + 1e-12) * (0.28 * np.linalg.norm(t))     # creased along one diagonal: no flat card to look at
        p = [c - t - b, c + t - b - f, c + t + b, c - t + b - f]
        q = [(0, 0), (1, 0), (1, 1), (0, 1)]
        if flip: q = [(1, 0), (0, 0), (0, 1), (1, 1)]
        uv = _uv(tile, np.array(q, float))
        for i in ((0, 1, 2), (0, 2, 3)):
            self.tri([p[k] for k in i], [n[k] for k in i], [uv[k] for k in i], [s[k] for k in i])
    def done(self):
        return _pack(np.array(self.P), np.array(self.N), np.array(self.UV), np.array(self.S), np.array(self.W))


def _ico():
    t = (1 + 5 ** 0.5) / 2
    v = _unit(np.array([[-1, t, 0], [1, t, 0], [-1, -t, 0], [1, -t, 0], [0, -1, t], [0, 1, t], [0, -1, -t], [0, 1, -t], [t, 0, -1], [t, 0, 1], [-t, 0, -1], [-t, 0, 1]], float))
    f = [[0, 11, 5], [0, 5, 1], [0, 1, 7], [0, 7, 10], [0, 10, 11], [1, 5, 9], [5, 11, 4], [11, 10, 2], [10, 7, 6], [7, 1, 8], [3, 9, 4], [3, 4, 2], [3, 2, 6], [3, 6, 8], [3, 8, 9], [4, 9, 5], [2, 4, 11], [6, 2, 10], [8, 6, 7], [9, 8, 1]]
    return v, f


def _shade_at(rel):
    """light kept at a point of a crown, rel = position relative to the crown centre in half sizes: the underside and the inside are darker"""
    r = np.linalg.norm(rel)
    return float(np.clip(0.72 + 0.42 * rel[1] + 0.45 * (r - 0.82), 0.28, 1.15))


def _lumps(rng):
    ph = rng.uniform(0, 6.3, (4, 3)); k = rng.uniform(1.6, 3.6, (4, 3))
    return lambda d: 1.0 + 0.10 * sum(np.sin(float((d * k[i] + ph[i]).sum())) for i in range(4))


def _broad(kind, lod):
    hv = (0.92, 1.22, 0.70)[kind]          # half height in radii
    rng = np.random.default_rng(100 + kind)
    f = _lumps(rng)
    m = Mesh()
    cy = -hv
    def surf(d, r):                         # point of the lumpy crown in direction d at relative radius r
        q = d * r * min(f(d), 1.18)
        return np.array([q[0], q[1] * hv + cy, q[2]]), q
    if lod == 0: ncard, size, core = 150, 0.27, 0.68
    else: ncard, size, core = 36, 0.46, 0.68
    if lod <= 1:
        v, faces = _ico()
        for i, fc in enumerate(faces):
            p = []; n = []; s = []
            for k in fc:
                pt, q = surf(v[k], core)
                p.append(pt); n.append(_unit(v[k] * [1, 1 / hv, 1])); s.append(_shade_at(q) * 0.82)
            tri_uv = [(0.05, 0.1), (0.55, 0.1), (0.3, 0.55)]
            off = rng.uniform(0, 0.4, 2)
            m.tri(p, n, _uv(2, np.array(tri_uv) + off), s)
        # cards strewn over the crown, mostly lying along its surface, more on top than below
        for i in range(ncard):
            y = 1.0 - (i + 0.5) / ncard * 1.75      # 1 .. -0.75
            a = i * 2.399963 + rng.uniform(-0.3, 0.3)
            rr = np.sqrt(max(0.0, 1 - y * y))
            d = np.array([rr * np.cos(a), y, rr * np.sin(a)])
            r = rng.uniform(0.72, 1.03) if lod == 0 else rng.uniform(0.68, 0.90)
            c, q = surf(d, r)
            face = _unit(d * [1, 1 / hv, 1] + rng.normal(size=3) * 0.42 + [0, 0.3, 0])
            t = _unit(np.cross(face, rng.normal(size=3))); b = np.cross(face, t)
            h = size * rng.uniform(0.8, 1.2)
            corners = [c - t * h - b * h, c + t * h - b * h, c + t * h + b * h, c - t * h + b * h]
            nn = []; ss = []
            for p in corners:
                rel = np.array([p[0], (p[1] - cy) / hv, p[2]])
                nn.append(_unit(_unit(rel * [1, 1 / hv, 1]) * 0.8 + face * 0.2 + [0, 0.15, 0])); ss.append(_shade_at(rel))
            m.quad(c, t * h, b * h, 0 if rng.random() < 0.55 else 3, nn, ss, rng.random() < 0.5)
    else:
        nring = 7 if lod == 2 else 6
        rings = [(0.66, 0.86), (-0.12, 1.02), (-0.95, 0.55)] if lod == 2 else [(-0.12, 1.02)]   # (y in half sizes, radius)
        _dome(m, rng, rings, nring, lambda y, rad, a, j: (np.array([np.cos(a) * rad * j, y * hv + cy + (j - 1) * 0.7 * hv, np.sin(a) * rad * j]), np.array([np.cos(a) * rad, y, np.sin(a) * rad])),
              np.array([0.0, 0.0, 0.0]), np.array([0.0, 1.0, 0.0]), hv)
    return m


def _dome(m, rng, rings, nring, point, top, toprel, hv):
    """apex + rings of nring points, triangles between them; textured with closed leaves"""
    R = []
    jit = rng.uniform(0.86, 1.16, (len(rings), nring))
    for i, (y, rad) in enumerate(rings):
        R.append([point(y, rad, (k + 0.5 * (i & 1)) / nring * 6.283185, jit[i, k]) for k in range(nring)])
    def nrm(rel): return _unit(rel * [1, 1 / hv, 1] + [0, 0.1, 0])
    def shd(rel): return _shade_at(rel)
    def emit(a, b, c):
        uu = np.array([(0.5, 0.05), (0.05, 0.65), (0.65, 0.65)]) * 0.9 + rng.uniform(0, 0.3, 2)
        m.tri([a[0], b[0], c[0]], [nrm(a[1]), nrm(b[1]), nrm(c[1])], _uv(2, uu), [shd(a[1]), shd(b[1]), shd(c[1])])
    for k in range(nring):
        emit((top, toprel), R[0][(k + 1) % nring], R[0][k])
        for i in range(len(rings) - 1):
            a, b = R[i][k], R[i][(k + 1) % nring]
            c, d = R[i + 1][k], R[i + 1][(k + 1) % nring]
            emit(a, b, d if i & 1 else c); emit((d if i & 1 else a), (c if i & 1 else b), (c if i & 1 else d))


def _conifer(kind, lod):
    depth = (2.7, 3.4)[kind - 3]            # crown depth in radii
    rng = np.random.default_rng(200 + kind)
    m = Mesh()
    cone = lambda t: 0.30 + 0.78 * t ** 0.55   # radius at depth share t (broad shoulders: only the top stands clear of the painted surface)
    def shade(t, r): return float(np.clip(1.06 - 0.45 * t + 0.35 * (r - 0.9), 0.36, 1.1))
    def nrm(a, t): return _unit(np.array([np.cos(a), 0.55 + 0.5 * (1 - t), np.sin(a)]))
    if lod <= 1:
        ntier, per = (11, 9) if lod == 0 else (6, 6)
        ncore = 8 if lod == 0 else 6
        for k in range(ncore):               # the dark inner cone
            a0, a1 = k / ncore * 6.283185, (k + 1) / ncore * 6.283185
            p = [np.array([0, -0.12, 0.0]), np.array([np.cos(a1) * 0.55, -depth * 0.94, np.sin(a1) * 0.55]), np.array([np.cos(a0) * 0.55, -depth * 0.94, np.sin(a0) * 0.55])]
            m.tri(p, [np.array([0, 1.0, 0]), nrm(a1, 1), nrm(a0, 1)], _uv(2, np.array([(0.4, 0.05), (0.75, 0.9), (0.05, 0.9)])), [0.8, 0.45, 0.45])
        for i in range(ntier):
            t = (i + 0.75) / ntier
            for k in range(per):
                a = (k + 0.5 * (i & 1) + rng.uniform(-0.2, 0.2)) / per * 6.283185
                rad = cone(t) * rng.uniform(0.86, 1.14)
                out = np.array([np.cos(a), 0, np.sin(a)]); side = np.array([-np.sin(a), 0, np.cos(a)])
                inner = out * rad * 0.04 + [0, -depth * t + depth / ntier * 1.05, 0]
                tip = out * rad * 1.04 + [0, -depth * t - depth / ntier * 0.35, 0]
                c = (inner + tip) / 2; b = (tip - inner) / 2; w = side * rad * (0.52 if lod == 0 else 0.75)
                nn = [_unit(nrm(a, t) + [0, 0.5, 0])] * 2 + [nrm(a, t)] * 2
                s = shade(t, 1.0)
                m.quad(c, w, b, 1, nn, [s * 0.62, s * 0.62, s, s], rng.random() < 0.5)
        # the tip
        for k in range(2):
            a = k * 1.5708
            t_ = np.array([np.cos(a), 0, np.sin(a)]) * 0.22
            m.quad(np.array([0, -depth * 0.11, 0]), t_, np.array([0, -depth * 0.13, 0]), 1, [np.array([0, 1.0, 0])] * 4, [1.0] * 4)
    else:
        nring = 7 if lod == 2 else 6
        rings = [(0.5, 0.0), (0.92, 0.0)] if lod == 2 else [(0.9, 0.0)]
        R = []
        for i, (t, _) in enumerate(rings):
            R.append([(np.array([np.cos((k + 0.5 * i) / nring * 6.283185) * cone(t) * j, -depth * t, np.sin((k + 0.5 * i) / nring * 6.283185) * cone(t) * j]), (k + 0.5 * i) / nring * 6.283185, t)
                      for k, j in enumerate(rng.uniform(0.82, 1.18, nring))])
        top = (np.array([0.0, 0, 0]), 0.0, 0.0)
        def emit(a, b, c):
            uu = np.array([(0.5, 0.05), (0.05, 0.65), (0.65, 0.65)]) * 0.9 + rng.uniform(0, 0.3, 2)
            n = [np.array([0, 1.0, 0]) if q is top else nrm(q[1], q[2]) for q in (a, b, c)]
            m.tri([a[0], b[0], c[0]], n, _uv(2, uu), [shade(q[2], 1.0) for q in (a, b, c)])
        for k in range(nring):
            emit(top, R[0][(k + 1) % nring], R[0][k])
            if lod == 2:
                emit(R[0][k], R[0][(k + 1) % nring], R[1][k]); emit(R[0][(k + 1) % nring], R[1][(k + 1) % nring], R[1][k])
    return m


def _wall(kind, lod):
    """foliage down the side of a forest block: y 0 .. -1 of the tree's height, x / z in radii (so it reaches from the rim to the foot: nothing hangs in the air)"""
    conifer = kind == 7
    rng = np.random.default_rng(300 + kind)
    m = Mesh()
    def width(t): return 0.25 + 0.75 * min(1.0, t * 3.0) if conifer else 0.55 + 0.45 * np.sin(min(1.0, t * 1.4) * 3.14159)
    def shade(t): return float(np.clip(1.05 - 0.5 * t, 0.45, 1.08))
    if lod <= 1:
        n, size = (80, 0.34) if lod == 0 else (24, 0.55)
        for i in range(n):
            t = (i + 0.5) / n
            a = i * 2.399963 + rng.uniform(-0.3, 0.3)
            r = width(t) * rng.uniform(0.45, 0.9)
            d = np.array([np.cos(a), 0.0, np.sin(a)])
            c = d * r + [0, -t * 0.94 - 0.03, 0]
            face = _unit(d + rng.normal(size=3) * 0.4 + [0, 0.45, 0])
            tu = _unit(np.cross(face, [0, 1.0, 0])); bv = np.cross(face, tu)
            hw = size * 1.25 * rng.uniform(0.8, 1.2)
            hh = min(0.16 if lod == 0 else 0.3, max(0.035, size / 4.0)) * rng.uniform(0.8, 1.25)   # in heights: a card about as tall as wide on a 10 m wall
            nn = _unit(d + [0, 0.55, 0])
            s = shade(t)
            m.quad(c, tu * hw, bv * np.array([hw, hh, hw]), 1 if conifer else (0 if rng.random() < 0.5 else 3), [nn] * 4, [s * 0.8, s * 0.8, s, s], rng.random() < 0.5)
    if lod <= 1 and kind == 6:       # trunks and a few boughs inside the foliage: they show where the leaves thin out towards the foot (nrm w = 1: bark)
        for j in range(3 if lod == 0 else 2):
            a = j * 2.1 + rng.uniform(0, 1)
            base = np.array([np.cos(a) * 0.62, -1.0, np.sin(a) * 0.62]); top = np.array([np.cos(a) * 0.3, -0.18, np.sin(a) * 0.3])
            for k in range(3):
                a0, a1 = k * 2.0944, (k + 1) * 2.0944
                o0 = np.array([np.cos(a0), 0, np.sin(a0)]); o1 = np.array([np.cos(a1), 0, np.sin(a1)])
                p = [base + o0 * 0.075, base + o1 * 0.075, top + o1 * 0.035, top + o0 * 0.035]
                nn = [o0, o1, o1, o0]
                for tri in ((0, 1, 2), (0, 2, 3)):
                    m.tri([p[i] for i in tri], [nn[i] for i in tri], _uv(2, np.array([(0.3, 0.3)] * 3)), [0.7] * 3)
                    m.W[-3:] = [1] * 3
    ncore = 6 if lod <= 1 else (6 if lod == 2 else 4)
    core = 0.42 if lod <= 1 else 0.8
    ys = [0.0, -0.3, -1.0]
    rs = [0.25 * core, core, core * 0.85]
    for j in range(2):
        for k in range(ncore):
            a0, a1 = k / ncore * 6.283185, (k + 1) / ncore * 6.283185
            P = lambda a, q: np.array([np.cos(a) * rs[q], ys[q], np.sin(a) * rs[q]])
            N = lambda a, q: _unit(np.array([np.cos(a), 1.2 if q == 0 else 0.35, np.sin(a)]))
            sh = lambda q: shade(-ys[q]) * (0.8 if lod <= 1 else 1.0)
            uv = _uv(2, np.array([(0.05, 0.05 + 0.4 * j), (0.45, 0.05 + 0.4 * j), (0.45, 0.45 + 0.4 * j), (0.05, 0.45 + 0.4 * j)]))
            if not (lod >= 2 and j == 0 and k >= ncore):
                m.tri([P(a0, j), P(a1, j), P(a1, j + 1)], [N(a0, j), N(a1, j), N(a1, j + 1)], [uv[0], uv[1], uv[2]], [sh(j), sh(j), sh(j + 1)])
                m.tri([P(a0, j), P(a1, j + 1), P(a0, j + 1)], [N(a0, j), N(a1, j + 1), N(a0, j + 1)], [uv[0], uv[2], uv[3]], [sh(j), sh(j + 1), sh(j + 1)])
    return m


def meshes():
    """-> list [kind][lod] of vertex arrays, padded per lod to one length"""
    out = []
    for k in range(NKIND):
        row = []
        for l in range(NLOD):
            m = _broad(k, l) if k < 3 else _conifer(k, l) if k < 5 else _wall(k, l)
            row.append(m.done())
        out.append(row)
    for l in range(NLOD):
        n = max(len(out[k][l]) for k in range(NKIND))
        for k in range(NKIND):
            v = out[k][l]
            out[k][l] = np.concatenate([v, np.zeros(n - len(v), VDT)])
    return out

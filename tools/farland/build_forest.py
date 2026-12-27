"""Sky Odyssey forests builder (B232, docs\\FOREST.md): the ground code of every land triangle and the tree crowns on the forests.
Own code, numpy only (the portable Python of the set-up has it). Everything comes from the player's disc:
  build/farland/farland_ring.bin (build_farland.py --split-skirts: triangles, vertex colours, textures), extracted/disc/SO.MPD (the collision list of every
  land chunk with its ground codes, chunk +0x8200, code at 0x167170), build/farland/farobj.bin (placed objects: houses keep their ground free).
Writes (derived data: never commit them):
  ground.bin : header (32 B) 'SKGD', u32 version 1, u32 nchunk, u32 ntexforest, u64 total triangles, u32 ring check, u32 0; u32 ring texture ids that count as forest;
               per chunk 16 B: u16 x, u16 z, u32 ntri (= L0 index count / 3 of the ring file, skirts included), u64 offset; then one byte per triangle in the ring
               file's index order: (ground code >> 8) << 4 | (code & 15), 0xFF = not in the collision list, 0xFE = a skirt. Ground: 0 mixed, 1 grass, 2 rock,
               3 forest, 4 snow, 5 earth, 6 sand, 8 lava, 9 cloud.
  forest.bin : see HEADER below.
usage: python build_forest.py [--ring f] [--mpd f] [--farobj f] [--out-dir d] [--jobs N] [--only x,z ...]
"""
import argparse, os, struct, sys, time
import numpy as np
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))   # B242: the installer's portable Python does not add the script's folder
import forest_shapes as fs
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

FOREST_REV = 4
# Painted woods the disc does not call forest ground (B233: every picture looked at; ids of the ring file built from the player's disc).
# CANOPY: tree crowns seen from above: its ground is forest whether the disc says mixed or grass. The plains round the woods (2, 4, 25, 339, 425, 499, 510), scrub (854, 941,
# 964, 968) and rock faces are NOT forest.
CANOPY = (1, 14, 17, 18, 19, 45, 46, 48, 49, 103, 104, 147, 212, 257, 302, 472, 474, 475, 476, 496, 591, 598, 685, 689, 730, 1398, 1399, 1485)
# B235: the crowns' colour is NOT the ground texture's (neighbouring textures differ by 53..93 in brightness and from blue-green to olive, and the crowns
# showed the borders). It is one field over the land: the wood textures' painted colour averaged over about a kilometre, turned into a forest green
# (hardly any blue), with soft irregular groups and single trees varied on top.
FIELD = 250.0          # metres per cell of the field
FIELD_N = 1200         # cells each way (300 km)
FIELD_SIGMA = 1000.0   # metres: the blend between different woods
GREEN_LUM = 78.0       # crown brightness where the woods around are of average painted brightness (65); the old lighter woods were about 79
# RIM: the painted banks and feet of those woods: clumps only where they hang on a wood and are not level
RIM = (0, 5, 15, 20, 23, 62, 73, 96, 125, 143, 301, 431, 473, 494, 509, 729, 1396)
TILE = 512.0          # the point pattern repeats every TILE metres of the world (every tree also has its own size, turn, tone and kind)
DMIN = 6.0            # metres between two trunks in the pattern
FAR_DMIN = 12.0       # the far subset (rank 0): at least this far apart, so it stays even when the others are gone
CELL = 250.0
NCELL = 16
NPAL = 256
STEEP = 0.56          # |normal y| below this (steeper than 56 degrees) is a wall
PROTRUDE = (1.0, 4.0)  # metres a crown's top stands above the painted surface, at the tree's centre
VDT = np.dtype([('p', '<f4', 3), ('uv', '<f4', 2), ('c', 'u1', 4), ('n', 'i1', 4)])
TDT = np.dtype([('x', '<u2'), ('z', '<u2'), ('h', '<u2'), ('a', '<u2')])   # x, z: cell local * 65535 / 250; h: (height of the crown top above sea + 100) * 8; a: palette | size << 8 | kind << 13
# HEADER (80 B): 'SKFT', u32 version 1, u32 builder revision, u32 nchunk, u32 ncell, u32 ntree, u32 npalette, u32 nkind, u32 nlod, u32 atlas size, u32 atlas levels,
#   u32 ring check (sum of the ring file's L0 index counts, mod 2^32), u64 offsets of: palette (npal x RGBA8, the painted albedo, 128 = 1.0 before light), mesh
#   table, chunk table, cells (offsets 48 / 56 / 64 / 72); the trees follow the cells, then the atlas levels (RGBA8, largest first): no further offsets needed.
#   Mesh table: nkind x nlod x { u32 first vertex, u32 count }, then the vertices (forest_shapes.VDT, 16 B).
# Chunk (12 B): u16 x, u16 z, u32 first cell, u32 cells.  Cell (16 B): u8 ix, iz, u16 trees of rank 0 (the first ones), u32 first tree, u32 trees, u16 lowest, u16 highest (as h).
HDR = 80


# ---------------------------------------------------------------------------------------------- hashing (stable for ever: integers only)
def hsh(*a):
    h = np.uint64(0x9E3779B97F4A7C15)
    with np.errstate(over='ignore'):
        for v in a:
            h = (h ^ (np.asarray(v).astype(np.int64).astype(np.uint64))) * np.uint64(0xBF58476D1CE4E5B9)
            h ^= h >> np.uint64(31)
            h = h * np.uint64(0x94D049BB133111EB)
            h ^= h >> np.uint64(29)
    return h


def h01(*a):
    return (hsh(*a) >> np.uint64(40)).astype(np.float64) / float(1 << 24)


def tile_points():
    """blue-noise points on a TILE x TILE torus (dart throwing) -> (xz (n, 2), rank (n,): 0 = member of the wide-spaced far subset). No rows, no lattice."""
    n = 200000
    pts = np.stack([h01(np.arange(n), 1), h01(np.arange(n), 2)], 1) * TILE
    xy = pts.tolist()
    def throw(cand, dmin, seed=()):
        g = int(TILE // dmin); cs = TILE / g
        grid = {}
        acc = []
        def add(i):
            grid.setdefault((int(xy[i][0] // cs) % g, int(xy[i][1] // cs) % g), []).append(i)
        for i in seed: add(i)
        for i in cand:
            x, z = xy[i]
            cx, cz = int(x // cs), int(z // cs)
            ok = True
            for dx in (-1, 0, 1):
                for dz in (-1, 0, 1):
                    for j in grid.get(((cx + dx) % g, (cz + dz) % g), ()):
                        ex = (xy[j][0] - x + TILE / 2) % TILE - TILE / 2; ez = (xy[j][1] - z + TILE / 2) % TILE - TILE / 2
                        if ex * ex + ez * ez < dmin * dmin: ok = False; break
                    if not ok: break
                if not ok: break
            if ok: acc.append(i); add(i)
        return acc
    far = throw(range(n // 4), FAR_DMIN)
    fset = set(far)
    rest = throw((i for i in range(n) if i not in fset), DMIN, far)
    ids = np.array(far + rest)
    return pts[ids], np.r_[np.zeros(len(far), np.int64), np.ones(len(rest), np.int64)]


# ---------------------------------------------------------------------------------------------- the ring file and the collision codes
class Ring:
    def __init__(self, path):
        self.path = path
        self.f = open(path, 'rb')
        h = struct.unpack('<4s7I', self.f.read(32))
        assert h[0] == b'SKFL' and h[1] == 3, 'farland_ring.bin (version 3) is needed'
        self.nc, nt = h[2], h[3]
        self.tex = [struct.unpack('<HHIQ', self.f.read(16)) for _ in range(nt)]
        d = self.f.read(104 * self.nc)
        self.ch = []
        for i in range(self.nc):
            x, z = struct.unpack_from('<HH', d, 104 * i)
            nv, ni, vo, io = struct.unpack_from('<IIQQ', d, 104 * i + 20)
            ng, go = struct.unpack_from('<IQ', d, 104 * i + 92)
            self.ch.append((x, z, nv, ni, vo, io, ng, go))
        self.check = sum(c[3] for c in self.ch) & 0xFFFFFFFF

    def chunk(self, i):
        x, z, nv, ni, vo, io, ng, go = self.ch[i]
        self.f.seek(vo); V = np.frombuffer(self.f.read(28 * nv), VDT)
        self.f.seek(io); I = np.frombuffer(self.f.read(4 * ni), '<u4').astype(np.int64).reshape(-1, 3)
        self.f.seek(go); G_ = self.f.read(40 * ng)
        gtex = np.full(len(I), -1, np.int64); skirt = np.ones(len(I), bool)
        for g in range(ng):
            t, wr, first, cnt, r, gg, b, odd, real = struct.unpack_from('<4I4BI', G_, 40 * g)
            gtex[first // 3:(first + cnt) // 3] = -1 if t == 0xFFFFFFFF else t
            skirt[first // 3:(first + real) // 3] = False
        return V, I, gtex, skirt

    def texture(self, t):
        w, h, _, off = self.tex[t]
        self.f.seek(off)
        return np.frombuffer(self.f.read(w * h * 4), np.uint8).reshape(h, w, 4)


def pos_key(p):
    """(n, 3) float32 positions -> u64 (the ring file's vertices are the chunk's own floats, so bit-exact)"""
    b = np.ascontiguousarray(p, '<f4').view('<u4').astype(np.int64)
    return hsh(b[:, 0], b[:, 1], b[:, 2])


def tri_key(k):
    k = np.sort(k, 1)
    return hsh(k[:, 0].view(np.int64), k[:, 1].view(np.int64), k[:, 2].view(np.int64))


def collision_codes(d):
    """land chunk -> (triangle keys, codes), from the 16 x 16 lists at +0x8200"""
    P = struct.unpack_from('<I', d, 0x8014)[0]
    rec = []
    for k in range(256):
        p = struct.unpack_from('<I', d, 0x8200 + 4 * k)[0]
        while p:
            a, i, j, l = struct.unpack_from('<h3H', d, p)
            if a < 0: break
            p += 8; rec.append((a, i, j, l))
    if not rec: return np.zeros(0, np.uint64), np.zeros(0, np.int64)
    R = np.array(rec, np.int64)
    n = int(R[:, 1:].max()) + 1
    pos = np.frombuffer(d, '<f4', 4 * n, P).reshape(n, 4)[:, :3]
    k = tri_key(pos_key(pos)[R[:, 1:]])
    u, first = np.unique(k, return_index=True)
    return u, R[first, 0]


def chunk_codes(ring, mpd, tab, i):
    V, I, gtex, skirt = ring.chunk(i)
    x, z = ring.ch[i][0], ring.ch[i][1]
    off, size = tab[2 * (z * 40 + x)], tab[2 * (z * 40 + x) + 1]
    mpd.seek(off); d = mpd.read(size)
    keys, codes = collision_codes(d)
    k = tri_key(pos_key(V['p'])[I])
    code = np.full(len(I), -1, np.int64)
    if len(keys):
        j = np.minimum(np.searchsorted(keys, k), len(keys) - 1)
        m = keys[j] == k
        code[m] = codes[j[m]]
    return V, I, gtex, skirt, code


def code_byte(code, skirt):
    b = np.where(code < 0, 0xFF, ((np.maximum(code, 0) >> 8) & 15) << 4 | (code & 15)).astype(np.uint8)
    b[skirt] = 0xFE
    return b


def tri_area(P):
    return np.linalg.norm(np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]), axis=1) / 2


# ---------------------------------------------------------------------------------------------- pass 1: codes and which textures are forest
G = {}


def init1(ring_path, mpd_path):
    G['ring'] = Ring(ring_path)
    G['cache'] = {}
    G['mpd'] = open(mpd_path, 'rb')
    G['tab'] = struct.unpack('<%dI' % (0x5800 // 4), G['mpd'].read(0x5800))


def pass1(i):
    V, I, gtex, skirt, code = chunk_codes(G['ring'], G['mpd'], G['tab'], i)
    ar = tri_area(V['p'][I].astype(np.float64))
    forest = (code >= 0) & ((code >> 8) == 3)
    nt = len(G['ring'].tex)
    m = ~skirt & (gtex >= 0) & (code >= 0)
    al = np.bincount(gtex[m], ar[m], nt)
    fo = np.bincount(gtex[m & forest], ar[m & forest], nt)
    by = np.bincount(np.where(code < 0, 0, (code >> 8) + 1)[~skirt], ar[~skirt], 17)
    return i, code_byte(code, skirt).tobytes(), al, fo, by, field_sums(G['ring'], i, V, I, gtex, skirt, code, ar)


def field_sums(ring, i, V, I, gtex, skirt, code, ar):
    """(cells, sums (m, 5): area, area x albedo rgb, area x conifer share) of the chunk's wood ground"""
    cl = np.where(code < 0, -1, code >> 8)
    m = ~skirt & (gtex >= 0) & ((cl == 3) | (((cl == 0) | (cl == 1)) & np.isin(gtex, CANOPY)))
    if not m.any(): return np.zeros(0, np.int64), np.zeros((0, 5))
    Im, t, a = I[m], gtex[m], ar[m]
    cen = V['p'][Im].astype(np.float64).mean(1)
    gx = np.clip(((ring.ch[i][0] * 4000 + cen[:, 0]) // FIELD).astype(np.int64), 0, FIELD_N - 1)
    gz = np.clip(((ring.ch[i][1] * 4000 + cen[:, 2]) // FIELD).astype(np.int64), 0, FIELD_N - 1)
    u, inv = np.unique(t, return_inverse=True)
    mean = np.array([tex_small(ring, int(v), G['cache'])[1] for v in u])
    share = np.array([texture_class(c) for c in mean])
    alb = V['c'][Im, :3].astype(np.float64).mean(1) * mean[inv] / 128.0
    cells, k = np.unique(gz * FIELD_N + gx, return_inverse=True)
    vals = [a, a * alb[:, 0], a * alb[:, 1], a * alb[:, 2], a * share[inv]]
    return cells, np.stack([np.bincount(k, v, len(cells)) for v in vals], 1)


def make_field(S):
    """S (FIELD_N, FIELD_N, 5) sums -> (FIELD_N, FIELD_N, 4): smoothed albedo rgb and conifer share; far from any wood the map's mean"""
    total = S.sum((0, 1))
    mean = total[1:] / max(total[0], 1.0)
    sg = FIELD_SIGMA / FIELD
    r = int(3 * sg)
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sg) ** 2); k /= k.sum()
    for ax in (0, 1):
        out = np.zeros_like(S)
        for j, w in zip(range(-r, r + 1), k): out += w * np.roll(S, j, ax)     # the map's edges are open sea
        S = out
    prior = 200.0      # m2 per cell: only decides where there is (almost) no wood near
    return ((S[:, :, 1:] + prior * mean) / (S[:, :, :1] + prior)).astype(np.float32)


def value_noise(wx, wz, cell, salt):
    """smooth noise 0..1 on a lattice of cell metres"""
    fx, fz = wx / cell, wz / cell
    ix, iz = np.floor(fx).astype(np.int64), np.floor(fz).astype(np.int64)
    tx, tz = fx - ix, fz - iz
    tx, tz = tx * tx * (3 - 2 * tx), tz * tz * (3 - 2 * tz)
    a, b = h01(ix, iz, salt), h01(ix + 1, iz, salt)
    c, d = h01(ix, iz + 1, salt), h01(ix + 1, iz + 1, salt)
    return (a + (b - a) * tx) * (1 - tz) + (c + (d - c) * tx) * tz


def field_at(wx, wz):
    F = G['field']
    fx = np.clip(wx / FIELD - 0.5, 0, FIELD_N - 1.001); fz = np.clip(wz / FIELD - 0.5, 0, FIELD_N - 1.001)
    ix, iz = fx.astype(np.int64), fz.astype(np.int64)
    tx, tz = (fx - ix)[:, None], (fz - iz)[:, None]
    return (F[iz, ix] * (1 - tx) + F[iz, ix + 1] * tx) * (1 - tz) + (F[iz + 1, ix] * (1 - tx) + F[iz + 1, ix + 1] * tx) * tz


# ---------------------------------------------------------------------------------------------- pass 2: trees of one chunk
BIN = 25.0
NB = int(4000 / BIN)


def bins_of(px, pz):
    b = np.clip((pz / BIN).astype(np.int64), 0, NB - 1) * NB + np.clip((px / BIN).astype(np.int64), 0, NB - 1)
    order = np.argsort(b, kind='stable')
    start = np.searchsorted(b[order], np.arange(NB * NB + 1))
    return start, order


def raster_points(P, px, pz):
    """which (triangle, point) pairs overlap in plan view. P (T, 3, 3). -> (tri index, point index, height y there)"""
    pbin_start, pbin_ids = bins_of(px, pz)
    x0 = np.clip((P[:, :, 0].min(1) / BIN).astype(np.int64), 0, NB - 1); x1 = np.clip((P[:, :, 0].max(1) / BIN).astype(np.int64), 0, NB - 1)
    z0 = np.clip((P[:, :, 2].min(1) / BIN).astype(np.int64), 0, NB - 1); z1 = np.clip((P[:, :, 2].max(1) / BIN).astype(np.int64), 0, NB - 1)
    w = x1 - x0 + 1; cnt = w * (z1 - z0 + 1)
    out_t, out_p, out_y = [], [], []
    s = 0
    cs = np.cumsum(cnt)
    while s < len(P):
        e = max(int(np.searchsorted(cs, (cs[s - 1] if s else 0) + 100000, 'right')), s + 1)
        c = cnt[s:e]; tot = int(c.sum())
        t = np.repeat(np.arange(s, e), c)
        loc = np.arange(tot) - np.repeat(np.cumsum(c) - c, c)
        b = (z0[t] + loc // w[t]) * NB + x0[t] + loc % w[t]
        n = pbin_start[b + 1] - pbin_start[b]
        tot2 = int(n.sum())
        t = np.repeat(t, n)
        p = pbin_ids[np.repeat(pbin_start[b], n) + np.arange(tot2) - np.repeat(np.cumsum(n) - n, n)]
        a, bb, cc = P[t, 0], P[t, 1], P[t, 2]
        det = (bb[:, 2] - cc[:, 2]) * (a[:, 0] - cc[:, 0]) + (cc[:, 0] - bb[:, 0]) * (a[:, 2] - cc[:, 2])
        ok = np.abs(det) > 1e-6
        det = np.where(ok, det, 1.0)
        l0 = ((bb[:, 2] - cc[:, 2]) * (px[p] - cc[:, 0]) + (cc[:, 0] - bb[:, 0]) * (pz[p] - cc[:, 2])) / det
        l1 = ((cc[:, 2] - a[:, 2]) * (px[p] - cc[:, 0]) + (a[:, 0] - cc[:, 0]) * (pz[p] - cc[:, 2])) / det
        l2 = 1 - l0 - l1
        ok &= (l0 >= -1e-6) & (l1 >= -1e-6) & (l2 >= -1e-6)
        out_t.append(t[ok]); out_p.append(p[ok]); out_y.append((l0 * a[:, 1] + l1 * bb[:, 1] + l2 * cc[:, 1])[ok])
        s = e
    if not out_t: return np.zeros(0, np.int64), np.zeros(0, np.int64), np.zeros(0)
    return np.concatenate(out_t), np.concatenate(out_p), np.concatenate(out_y)


class Surface:
    """highest ground at a set of points, split into forest and other ground"""

    def __init__(self, P, forest):
        self.P, self.forest = P, forest

    def query(self, px, pz):
        """-> (yf, tf: highest forest surface and its triangle, yo: highest other ground; inf / -1 = none)"""
        t, p, y = raster_points(self.P, px, pz)
        n = len(px)
        yf = np.full(n, np.inf); yo = np.full(n, np.inf); tf = np.full(n, -1, np.int64)
        f = self.forest[t]
        np.minimum.at(yo, p[~f], y[~f])
        o = np.lexsort((y[f], p[f]))
        pp = p[f][o]
        if len(pp):
            first = np.r_[True, pp[1:] != pp[:-1]]
            yf[pp[first]] = y[f][o][first]; tf[pp[first]] = t[f][o][first]
        return yf, tf, yo


def tex_small(ring, t, cache):
    """texture box-filtered to 16 x 16 (about 5 m per texel on the usual 80 m repeat) and its mean"""
    if t not in cache:
        px = ring.texture(t)[:, :, :3].astype(np.float64)
        h, w = px.shape[:2]
        qx, qy = max(1, w // 16), max(1, h // 16)
        sm = px[:h // qy * qy, :w // qx * qx].reshape(h // qy, qy, w // qx, qx, 3).mean((1, 3))
        cache[t] = (sm, px.mean((0, 1)))
    return cache[t]


def init2(ring_path, mpd_path, farobj_path, ftex, pts, rank, field):
    init1(ring_path, mpd_path)
    G['ftex'] = list(ftex)
    G['pts'], G['rank'] = pts, rank
    G['obst'] = obstacles(farobj_path)
    G['field'] = field


def obstacles(path):
    """placed objects that keep their ground free of trees: {(chunk x, z): [(local x, z, radius)]}. The giant forest objects (models 328 / 337) do not count."""
    out = {}
    if not os.path.exists(path): return out
    f = open(path, 'rb').read()
    nt, nm, nr = struct.unpack_from('<3I', f, 8)
    o = 48 + 16 * nt
    rad = {}
    for i in range(nm):
        mid, nv, ng, _, vo, go = struct.unpack_from('<IIIIQQ', f, o + 40 * i)
        V = np.frombuffer(f, VDT, nv, vo)
        rad[mid] = float(np.sqrt(V['p'][:, 0].astype(float) ** 2 + V['p'][:, 2].astype(float) ** 2).max()) if nv else 0.0
    o += 40 * nm
    for i in range(nr):
        r = struct.unpack_from('<HHHHHh7f', f, o + 40 * i)
        if r[4] in (328, 337): continue
        out.setdefault((r[0], r[1]), []).append((r[6], r[8], min(rad.get(r[4], 5.0), 120.0)))
    return out


def texture_class(sm_mean):
    """a forest texture's own colour -> share of conifers, by how dark and blue-green it is"""
    r, g, b = sm_mean
    lum = (r + g + b) / 3
    conif = np.clip((52 - lum) / 30.0, 0, 1) * 0.45 + np.clip((b / max(r, 1) - 0.9) * 0.8, 0, 0.25)
    return float(np.clip(conif * 0.65, 0.04, 0.45))


def pass2(i):
    ring = G['ring']
    V, I, gtex, skirt, code = chunk_codes(ring, G['mpd'], G['tab'], i)
    cx, cz = ring.ch[i][0], ring.ch[i][1]
    empty = (i, np.zeros((0, 9)))
    keep = ~skirt
    Ia, gtex, code = I[keep], gtex[keep], code[keep]
    pos = V['p'].astype(np.float64)
    P = pos[Ia]
    cl = np.where(code < 0, -1, code >> 8)
    forest = (cl == 3) | ((cl == 0) & np.isin(gtex, G['ftex'])) | (((cl == 0) | (cl == 1)) & np.isin(gtex, CANOPY))
    if not forest.any(): return empty
    e = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])
    ny = np.abs(e[:, 1]) / (np.linalg.norm(e, axis=1) + 1e-12)
    # the banks of the raised blocks are painted with foliage, yet the disc calls many of them grass: the dark green sides next to the forest, and the
    # darkest of those pictures also on the flat crown of the bank (without it a bare strip runs between the bank's crowns and the wood behind)
    side = block_sides(ring, V, Ia, gtex, cl, forest, ny)
    forest = forest | (block_sides(ring, V, Ia, gtex, cl, forest | side, ny, 1.01, 48) & ~side)
    # the painted banks of the woods: band by band from the wood's edge; steep ones become clumps on their face, gentle ones carry trees like the top
    pk = pos_key(V['p'])[Ia]
    cand = np.isin(gtex, RIM) & ((cl == 0) | (cl == 1)) & (ny < 0.985) & ~forest & ~side
    got = np.zeros(len(cand), bool)
    for _ in range(3):
        got |= cand & ~got & (np.isin(pk, np.unique(pk[forest | side | got])).sum(1) >= 1)
    side = side | (got & (ny < 0.8))
    forest = forest | (got & (ny >= 0.8))
    top = forest & (ny >= STEEP)
    # surfaces for the queries: every land triangle that is not a wall; walls of other ground do not count as ground
    flat = ny >= 0.25
    surf = Surface(P[flat], forest[flat])     # any forest surface counts as forest in the queries; trees stand only on those flat enough
    fidx = np.nonzero(flat)[0]
    ob = G['obst'].get((cx, cz), [])

    def blocked(px, pz):
        b = np.zeros(len(px), bool)
        for ox, oz, r in ob: b |= (px - ox) ** 2 + (pz - oz) ** 2 < (r + 3.0) ** 2
        return b

    # ---- the pattern points of this chunk, in world coordinates
    pts, rank = G['pts'], G['rank']
    wx0, wz0 = cx * 4000.0, cz * 4000.0
    out = []
    Pt = P[top]
    if len(Pt):
        # only points near a forest triangle (cheap cull by 25 m bins)
        want = np.zeros((NB, NB), bool)
        x0 = np.clip((Pt[:, :, 0].min(1) / BIN).astype(int), 0, NB - 1); x1 = np.clip((Pt[:, :, 0].max(1) / BIN).astype(int), 0, NB - 1)
        z0 = np.clip((Pt[:, :, 2].min(1) / BIN).astype(int), 0, NB - 1); z1 = np.clip((Pt[:, :, 2].max(1) / BIN).astype(int), 0, NB - 1)
        for a, b, c, d in zip(x0, x1, z0, z1): want[c:d + 1, a:b + 1] = True
        tx = np.arange(int(wx0 // TILE), int((wx0 + 4000) // TILE) + 1); tz = np.arange(int(wz0 // TILE), int((wz0 + 4000) // TILE) + 1)
        GX, GZ = np.meshgrid(tx * TILE, tz * TILE)
        wx = (pts[None, :, 0] + GX.reshape(-1, 1)).reshape(-1); wz = (pts[None, :, 1] + GZ.reshape(-1, 1)).reshape(-1)
        pid = np.tile(np.arange(len(pts)), GX.size)
        m = (wx >= wx0) & (wx < wx0 + 4000) & (wz >= wz0) & (wz < wz0 + 4000)
        wx, wz, pid = wx[m], wz[m], pid[m]
        lx, lz = wx - wx0, wz - wz0
        m = want[np.clip((lz / BIN).astype(int), 0, NB - 1), np.clip((lx / BIN).astype(int), 0, NB - 1)]
        wx, wz, lx, lz, pid = wx[m], wz[m], lx[m], lz[m], pid[m]
        yf, tf, yo = surf.query(lx, lz)
        ok = (tf >= 0) & (ny[fidx[np.maximum(tf, 0)]] >= STEEP) & (yf < -1.5) & ~(yo < yf - 3.0) & ~blocked(lx, lz)     # y down: yo < yf - 3 = something more than 3 m above (a roof, a cave)
        lx, lz, wx, wz, pid, yf = lx[ok], lz[ok], wx[ok], wz[ok], pid[ok], yf[ok]
        tri = fidx[tf[ok]]
        if len(lx):
            # the neighbourhood: 8 directions. Good = forest there, or the ground drops away (the block's rim). Other ground at this height or higher = keep off (roads, runways, grass, water).
            def around(rad):
                a = np.arange(8) * 0.785398
                qx = (lx[:, None] + np.cos(a) * rad).reshape(-1); qz = (lz[:, None] + np.sin(a) * rad).reshape(-1)
                f2, _, o2 = surf.query(np.clip(qx, 0.01, 3999.99), np.clip(qz, 0.01, 3999.99))
                f2 = f2.reshape(-1, 8); o2 = o2.reshape(-1, 8); y = yf[:, None]
                there = np.isfinite(f2) & (f2 < y + 6.0)
                drop = ~there & (~np.isfinite(o2) | (o2 > y + 5.0))
                return (there | drop).all(1), drop.any(1)
            big, rim = around(3.4)
            small, rim2 = around(1.7)
            ok = big | small
            lx, lz, wx, wz, pid, yf, tri, big = lx[ok], lz[ok], wx[ok], wz[ok], pid[ok], yf[ok], tri[ok], big[ok]
        if len(lx):
            out.append(top_trees(ring, V, Ia, gtex, P, lx, lz, wx, wz, yf, tri, big, rank[pid], ny[tri]))
    w = wall_trees(ring, V, Ia, gtex, P, forest | side, ny, side, surf, cx, cz, blocked)
    if w is not None: out.append(w)
    if not out: return empty
    return i, np.concatenate(out)


def colours(wx, wz):
    """colour and conifer share of the trees at world (wx, wz): the field, as a forest green, with groups of 100..300 m and single trees varied"""
    f = field_at(wx, wz).astype(np.float64)
    r, g, b = f[:, 0], f[:, 1], f[:, 2]
    lum = np.clip(GREEN_LUM * (((r + g + b) / 3) / 65.0) ** 0.3, 71.0, 85.0)     # dark woods (jungle) stay a little darker, pale ones a little lighter
    rg = np.clip(r / np.maximum(g, 1.0), 0.78, 0.86)
    bg = np.clip(0.62 + 0.3 * (b / np.maximum(g, 1.0) - 0.75), 0.58, 0.66)
    # irregular groups: the noise's own coordinates are bent by a second noise, so that no lattice and no straight edge shows
    qx = wx + 140 * (value_noise(wx, wz, 190.0, 41) - 0.5); qz = wz + 140 * (value_noise(wx, wz, 190.0, 42) - 0.5)
    tone = 0.65 * (value_noise(qx, qz, 230.0, 43) - 0.5) + 0.35 * (value_noise(qx, qz, 105.0, 44) - 0.5)
    yel = np.clip(1.8 * (0.7 * value_noise(qx, qz, 270.0, 45) + 0.3 * value_noise(qx, qz, 120.0, 46) - 0.5), 0.0, 1.0)
    ix, iz = np.round(wx * 4).astype(np.int64), np.round(wz * 4).astype(np.int64)
    lum = lum * (1.0 + 0.30 * tone + 0.10 * (h01(ix, iz, 47) - 0.5))
    rg = rg * (1.0 + 0.11 * yel); bg = bg * (1.0 - 0.07 * yel)
    g = 3.0 * lum / (rg + 1.0 + bg)
    return np.clip(np.stack([g * rg, g, g * bg], 1), 0, 255), f[:, 3]


def top_trees(ring, V, Ia, gtex, P, lx, lz, wx, wz, yf, tri, big, rank, slope_ny):
    qx, qz = np.round(wx * 4).astype(np.int64), np.round(wz * 4).astype(np.int64)
    col, share = colours(wx, wz)
    # conifer or broadleaf in patches of about 90 m (edges frayed, a quarter strays), by the colour of the forest texture there
    px = ((wx + 40 * (h01(qx, qz, 5) - 0.5)) // 90).astype(np.int64); pz = ((wz + 40 * (h01(qx, qz, 6) - 0.5)) // 90).astype(np.int64)
    conif = np.where(h01(qx, qz, 9) < 0.25, h01(qx, qz, 12), h01(px, pz, 11)) < share
    conif &= (slope_ny >= 0.8) | (h01(qx, qz, 15) < 0.25)     # on a slope tall cones stand apart in rows: mostly round crowns there
    kind = np.where(conif, 3 + (h01(qx, qz, 13) < 0.4), np.minimum((h01(qx, qz, 14) * 3).astype(int), 2))
    # size: broadleaf radius 3.4 .. 5.5 m, conifer 2.7 .. 4.1 m; the edge of a patch smaller
    r = np.where(conif, 3.5 + 1.7 * h01(qx, qz, 4), 3.8 + 1.9 * h01(qx, qz, 4) ** 1.3) * np.where(big, 1.0, 0.68)
    pro = PROTRUDE[0] + (PROTRUDE[1] - PROTRUDE[0]) * (0.65 * h01(qx, qz, 7) + 0.35 * h01((wx // 30).astype(np.int64), (wz // 30).astype(np.int64), 8))
    pro = np.where(conif, pro + 0.6, pro) * np.where(big, 1.0, 0.75)
    size = np.clip(np.round((r - 2.6) / 0.1), 0, 31).astype(int)
    return np.stack([lx, lz, -yf + pro, col[:, 0], col[:, 1], col[:, 2], size, kind, rank], 1)


def block_sides(ring, V, Ia, gtex, cl, forest, ny, ny_max=0.8, lum_max=62):
    cand = ((cl == 0) | (cl == 1)) & (ny < ny_max) & ~forest & (gtex >= 0)
    if not cand.any(): return cand
    pk = pos_key(V['p'])[Ia]
    for t in np.unique(gtex[cand]):
        r, g, b = tex_small(ring, int(t), G['cache'])[1]
        if not ((r + g + b) / 3 < lum_max and g > r * 1.08): cand &= gtex != t
    # from the forest's rim down the bank, band by band (a bank is one to three triangle rows)
    got = np.zeros(len(cand), bool)
    for _ in range(3):
        got |= cand & ~got & (np.isin(pk, np.unique(pk[forest | got])).sum(1) >= 1)
    return got


def wall_trees(ring, V, Ia, gtex, P, forest, ny, side, surf, cx, cz, blocked):
    """the sides of raised forest blocks: foliage clumps strewn over every steep forest face, about one per 17 m2, so the side looks like the edge of a wood.
    Clumps that reach the ground below get trunks; none have trunks higher up. Stable for ever: every number comes from the triangle's own world position."""
    # walls and sides: one clump per 17 m2. Slopes that carry trees from the plan pattern: the pattern is thinner on their larger surface, clumps make it up
    wall = (ny < STEEP) | side
    ids = np.nonzero(side | (forest & (ny < 0.88)))[0]
    if not len(ids): return None
    T = P[ids]
    e = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    A = np.linalg.norm(e, axis=1) / 2
    c = T.mean(1)
    mx = np.round((cx * 4000 + c[:, 0]) * 8).astype(np.int64); mz = np.round((cz * 4000 + c[:, 2]) * 8).astype(np.int64); my = np.round(c[:, 1] * 8).astype(np.int64)
    fill = np.where(wall[ids], 1.0, np.clip((0.90 - ny[ids]) / 0.25, 0.0, 1.0))
    n = np.floor(A * fill / 17.0 + h01(mx, mz, my, 20)).astype(int)
    ed = np.repeat(np.arange(len(ids)), n)
    if not len(ed): return None
    k = np.arange(len(ed)) - np.repeat(np.cumsum(n) - n, n)
    sx, sz, sy = mx[ed], mz[ed], my[ed]
    u = h01(sx, sz, sy, k, 21); v = h01(sx, sz, sy, k, 26)
    o = u + v > 1
    u = np.where(o, 1 - u, u); v = np.where(o, 1 - v, v)
    q = T[ed, 0] + (T[ed, 1] - T[ed, 0]) * u[:, None] + (T[ed, 2] - T[ed, 0]) * v[:, None]
    # the outward direction in plan: the face normal's horizontal part, turned away from the forest ground above (test a step each way, keep the side that is lower)
    d = e[ed][:, [0, 2]]
    d = d / (np.linalg.norm(d, axis=1)[:, None] + 1e-9)
    def ground(step, sign):
        fx = np.clip(q[:, 0] + sign * d[:, 0] * step, 0.01, 3999.99); fz = np.clip(q[:, 2] + sign * d[:, 1] * step, 0.01, 3999.99)
        yf, _, yo = surf.query(fx, fz)
        return np.minimum(yf, yo)
    gp, gm = ground(4.0, 1.0), ground(4.0, -1.0)
    sign = np.where(np.where(np.isfinite(gp), gp, 1e9) >= np.where(np.isfinite(gm), gm, 1e9), 1.0, -1.0)
    d = d * sign[:, None]
    g1, g2 = ground(3.0, sign), ground(7.0, sign)
    foot = np.maximum(np.where(np.isfinite(g1), g1, -1e9), np.where(np.isfinite(g2), g2, -1e9))     # the lowest ground just outside (y down)
    drop = np.where(foot > q[:, 1], foot - q[:, 1], 30.0)
    bank = ny[ids[ed]] >= STEEP                    # a bank that slopes, not a wall
    up = np.where(bank, 1.8, 0.8) + 1.8 * h01(sx, sz, sy, k, 24)        # the clump's top above its point on the face
    atfoot = drop < 6.0
    H = np.where(atfoot, np.clip(drop + up + 0.3, 4.0, 9.0), 5.0 + 3.0 * h01(sx, sz, sy, k, 27))
    inw = np.where(bank, 0.0, 1.0 + 1.2 * h01(sx, sz, sy, k, 23))        # the centre this far inside the face: the foliage stands 1.5 to 3.5 m out of it
    px = q[:, 0] - d[:, 0] * inw; pz = q[:, 2] - d[:, 1] * inw
    ytop = q[:, 1] - up
    keep = (ytop < -1.5) & ~blocked(px, pz) & (px >= 0) & (px < 4000) & (pz >= 0) & (pz < 4000)
    if not keep.any(): return None
    px, pz, q, ed, k, ytop, H, atfoot, sx, sz, sy = [a[keep] for a in (px, pz, q, ed, k, ytop, H, atfoot, sx, sz, sy)]
    col, share = colours(cx * 4000 + q[:, 0], cz * 4000 + q[:, 2])
    conif = h01(((cx * 4000 + px) // 90).astype(np.int64), ((cz * 4000 + pz) // 90).astype(np.int64), 11) < share
    kind = np.where(conif, 7, np.where(atfoot, 6, 5))
    size = np.clip(np.round(H - 4.0), 0, 31).astype(int)
    rank = (h01(sx, sz, sy, k, 25) >= 0.3).astype(int)
    return np.stack([px, pz, -ytop, col[:, 0], col[:, 1], col[:, 2], size, kind, rank], 1)


# ---------------------------------------------------------------------------------------------- palette
def palette(sample):
    """median cut: n x 3 -> NPAL colours"""
    boxes = [sample]
    while len(boxes) < NPAL:
        sc = [(b.std(0).max() * len(b) ** 0.5 if len(b) > 1 else -1, k) for k, b in enumerate(boxes)]
        s, k = max(sc)
        if s <= 0: break
        b = boxes.pop(k)
        ax = int(b.std(0).argmax())
        o = b[np.argsort(b[:, ax], kind='stable')]
        boxes += [o[:len(o) // 2], o[len(o) // 2:]]
    p = np.array([b.mean(0) for b in boxes])
    return np.concatenate([p, np.zeros((NPAL - len(p), 3))])


def nearest(col, pal):
    out = np.zeros(len(col), np.int64)
    for s in range(0, len(col), 20000):
        c = col[s:s + 20000]
        out[s:s + 20000] = ((c[:, None, :] - pal[None]) ** 2).sum(2).argmin(1)
    return out


def main():
    ap = argparse.ArgumentParser()
    fl = os.path.join(ROOT, 'build', 'farland')
    ap.add_argument('--ring', default=os.path.join(fl, 'farland_ring.bin'))
    ap.add_argument('--mpd', default=os.path.join(ROOT, 'extracted', 'disc', 'SO.MPD'))
    ap.add_argument('--farobj', default=os.path.join(fl, 'farobj.bin'))
    ap.add_argument('--out-dir', default=fl)
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 4) // 2))
    ap.add_argument('--only', nargs='*', help='chunks x,z (test files)')
    a = ap.parse_args()
    t0 = time.time()
    os.makedirs(a.out_dir, exist_ok=True)
    ring = Ring(a.ring)
    todo = [i for i in range(ring.nc) if not a.only or '%d,%d' % ring.ch[i][:2] in a.only]
    # ---- pass 1
    nt = len(ring.tex)
    al = np.zeros(nt); fo = np.zeros(nt); by = np.zeros(17); codes = {}; S = np.zeros((FIELD_N * FIELD_N, 5))
    with Pool(a.jobs, initializer=init1, initargs=(a.ring, a.mpd)) as pool:
        for i, cb, a_, f_, b_, (fc, fv) in pool.imap(pass1, todo, chunksize=4):
            codes[i] = cb; al += a_; fo += f_; by += b_; S[fc] += fv
    field = make_field(S.reshape(FIELD_N, FIELD_N, 5))
    ftex = sorted({int(t) for t in np.nonzero((al > 0) & (fo > 0.5 * al))[0]} | {t for t in CANOPY if t < nt})   # also the floor shade's list
    print('pass 1: ground codes of %d chunks, %.0f s; area km2 by ground: %s; forest textures: %d' % (len(todo), time.time() - t0, ' '.join('%s=%.1f' % ('none' if k == 0 else k - 1, v / 1e6) for k, v in enumerate(by) if v > 0), len(ftex)), flush=True)
    gpath = os.path.join(a.out_dir, 'ground.bin')
    ids = sorted(codes)
    off = 32 + 4 * len(ftex) + 16 * len(ids)
    with open(gpath + '.tmp', 'wb') as f:
        f.write(b'SKGD' + struct.pack('<IIIQII', 1, len(ids), len(ftex), sum(len(codes[i]) for i in ids), ring.check, 0))
        f.write(struct.pack('<%dI' % len(ftex), *ftex))
        for i in ids:
            f.write(struct.pack('<HHIQ', ring.ch[i][0], ring.ch[i][1], len(codes[i]), off)); off += len(codes[i])
        for i in ids: f.write(codes[i])
    os.replace(gpath + '.tmp', gpath)
    # ---- pass 2
    t1 = time.time()
    pts, rank = tile_points()
    print('pattern: %d points per %d m square (one per %.0f m2), %d in the far subset' % (len(pts), TILE, TILE * TILE / len(pts), (rank == 0).sum()), flush=True)
    trees = {}
    with Pool(a.jobs, initializer=init2, initargs=(a.ring, a.mpd, a.farobj, ftex, pts, rank, field)) as pool:
        for i, r in pool.imap_unordered(pass2, todo, chunksize=1):
            if len(r): trees[i] = r
    ids = sorted(trees, key=lambda i: (ring.ch[i][1], ring.ch[i][0]))
    ntree = sum(len(trees[i]) for i in ids)
    print('pass 2: %d trees in %d chunks, %.0f s' % (ntree, len(ids), time.time() - t1), flush=True)
    allc = np.concatenate([trees[i][:, 3:6] for i in ids]) if ids else np.zeros((1, 3))
    pal = palette(allc[::max(1, len(allc) // 200000)])
    # ---- cells
    cells = []; chunks = []; blob = []; first = 0
    for i in ids:
        r = trees[i]
        cx, cz = ring.ch[i][0], ring.ch[i][1]
        ix = np.clip((r[:, 0] // CELL).astype(int), 0, NCELL - 1); iz = np.clip((r[:, 1] // CELL).astype(int), 0, NCELL - 1)
        key = iz * NCELL + ix
        # inside a cell: the far subset first, then by a position hash (so any leading part is an even subset)
        mix = h01(np.round((cx * 4000 + r[:, 0]) * 4).astype(np.int64), np.round((cz * 4000 + r[:, 1]) * 4).astype(np.int64), 31)
        order = np.lexsort((mix, r[:, 8], key))
        r = r[order]; key = key[order]; ix = ix[order]; iz = iz[order]
        rec = np.zeros(len(r), TDT)
        rec['x'] = np.clip(np.round((r[:, 0] - ix * CELL) * 65535 / CELL), 0, 65535)
        rec['z'] = np.clip(np.round((r[:, 1] - iz * CELL) * 65535 / CELL), 0, 65535)
        rec['h'] = np.clip(np.round((r[:, 2] + 100) * 8), 0, 65535)
        rec['a'] = nearest(r[:, 3:6], pal) | (r[:, 6].astype(int) << 8) | (r[:, 7].astype(int) << 13)
        u, st = np.unique(key, return_index=True)
        chunks.append(struct.pack('<HHII', cx, cz, len(cells), len(u)))
        for j, k in enumerate(u):
            e = st[j + 1] if j + 1 < len(u) else len(r)
            s = slice(st[j], e)
            cells.append(struct.pack('<BBHIIHH', int(k % NCELL), int(k // NCELL), min(int((r[s, 8] == 0).sum()), 65535), first + int(st[j]), int(e - st[j]), int(rec['h'][s].min()), int(rec['h'][s].max())))
        blob.append(rec.tobytes()); first += len(r)
    # ---- shapes and leaf pictures
    ms = fs.meshes(); atlas = fs.leaf_atlas()
    mtab = b''; verts = []; v0 = 0
    for k in range(fs.NKIND):
        for l in range(fs.NLOD):
            mtab += struct.pack('<II', v0, len(ms[k][l])); v0 += len(ms[k][l]); verts.append(ms[k][l].tobytes())
    verts = b''.join(verts)
    palb = np.zeros((NPAL, 4), np.uint8); palb[:, :3] = np.clip(np.round(pal), 0, 255); palb[:, 3] = 255
    o_pal = HDR; o_mesh = o_pal + NPAL * 4; o_chunk = o_mesh + len(mtab) + len(verts); o_cell = o_chunk + 12 * len(chunks)
    fpath = os.path.join(a.out_dir, 'forest.bin')
    with open(fpath + '.tmp', 'wb') as f:
        f.write(b'SKFT' + struct.pack('<11I4Q', 1, FOREST_REV, len(chunks), len(cells), ntree, NPAL, fs.NKIND, fs.NLOD, fs.ATLAS, len(atlas), ring.check, o_pal, o_mesh, o_chunk, o_cell))
        assert f.tell() == HDR
        f.write(palb.tobytes()); f.write(mtab); f.write(verts); f.write(b''.join(chunks)); f.write(b''.join(cells))
        for b in blob: f.write(b)
        for m in atlas: f.write(m.tobytes())
    os.replace(fpath + '.tmp', fpath)
    kinds = np.bincount(np.concatenate([trees[i][:, 7] for i in ids]).astype(int), minlength=8) if ids else []
    print('wrote %s: %d trees (by kind %s), %d cells, %.1f MB; mesh vertices per detail step %s' % (fpath, ntree, [int(v) for v in kinds], len(cells), os.path.getsize(fpath) / 1e6, [len(ms[0][l]) for l in range(fs.NLOD)]))
    print('wrote %s: %.1f MB' % (gpath, os.path.getsize(gpath) / 1e6))
    print('time %.0f s (%d processes)' % (time.time() - t0, a.jobs))


if __name__ == '__main__':
    main()

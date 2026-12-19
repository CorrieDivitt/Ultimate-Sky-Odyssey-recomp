r"""B89: the survey of the far land that build_smartfog2.py needs: a class raster (raster_class.npz) and the seam / filler list (bad_spots.csv). Own code (MIT).
Ported from the owner's offline survey of 2026-12-19 (build\inv79: analyse.py, borders.py, raster_stats.py, make_map.py; they read farland.bin v2), keeping only what the
SMART mist map uses and reading the ring file farland_ring.bin (version 3) instead. Nothing else of that survey (pictures, albedo colour steps, cut-wall lists, hole list) is made.
Read: build\farland\farland_ring.bin (git-ignored, derived from the owner's disc). Written: two small intermediate files that the installer deletes after the mist map is made.

usage: python tools\farland\survey_farland.py --ring build\farland\farland_ring.bin --out-dir <folder>      (numpy only)

World: x 0..160 km (40 chunks), z 0..280 km (70 chunks), 4000 m chunks, chunk-local vertex xz, y negative = up (docs\FAR_TEX.md). North = +z.
Steps (same numbers as the survey):
  1. every real triangle of the L0 mesh of every chunk is sampled on a lattice (at most 8 m apart) into 25 m cells: highest / lowest surface (hmax, hmin, metres up) and an "untextured" flag.
     "Real" = not a skirt flap: vertices before the first one that is not a copy of another vertex lowered by 12 m (as build_seaskirt.py does); triangles of real vertices only.
  2. per chunk: the edges that lie on the chunk border (single-use edges whose ends share a border), as intervals along the border with the heights at their ends.
  3. classes per cell (raster_class.npz: cls = 0 sea, 1 land, 2 slope shore, 3 drop (land ends above the water), 4 cut (such an end on a border with no chunk beyond), 5 hole (no mesh, enclosed), 6 untextured land; hmax as int16)
     and bad_spots.csv: kind, x_m, z_m, length_m for gap_seam / height_seam (land on one side of a border only above 1 m / height step > 2 m, longer than 100 m) and filler_tile
     (a square whose vertex data is one of 17 or more identical ones).
"""
import argparse, collections, csv, hashlib, json, os, struct, sys, time
import numpy as np

CELL = 25; CH = 4000; PER = CH // CELL; GW, GH = 160000 // CELL, 280000 // CELL
LAT = 4
EPS = 0.05
NO_TEX = 0xFFFFFFFF
NB = {0: (-1, 0, 1), 1: (1, 0, 0), 2: (0, -1, 3), 3: (0, 1, 2)}   # side -> neighbour chunk offset, opposite side (0 = west x 0, 1 = east x 4000, 2 = south z 0, 3 = north z 4000)
NBC = {0: (0, 0, 0, 1), 1: (1, 0, 1, 1), 2: (0, 0, 1, 0), 3: (0, 1, 1, 1)}   # side -> segment corners in chunk units
S = np.arange(0, 4000, 1.0) + 0.5

def key3(p):
    return np.round(p[:, 0] * 20).astype(np.int64) * (1 << 42) + np.round(p[:, 2] * 20).astype(np.int64) * (1 << 21) + np.round(p[:, 1] * 20).astype(np.int64)

def scan(path):
    m = np.memmap(path, dtype=np.uint8, mode='r')
    magic, ver, nch, ntex, alb = struct.unpack_from('<4s4I', m, 0)
    assert magic == b'SKFL' and ver in (2, 3), 'not a far-land file'
    d0 = 32 + ntex * 16
    gstride = 40 if ver == 3 else 20   # a version 3 group also holds the counts of its skirt triangles per side
    hmax = np.full((GH, GW), -32768, np.int16); hmin = np.full((GH, GW), 32767, np.int16); untex = np.zeros((GH, GW), bool)
    chunks = []
    for i in range(nch):
        o = d0 + i * 104
        cx, cz, ymin, ymax, ao = struct.unpack_from('<HHffQ', m, o)
        nv, ni, vo, io = struct.unpack_from('<IIQQ', m, o + 20)
        ng, go = struct.unpack_from('<IQ', m, o + 92)
        raw = np.frombuffer(m[vo:vo + nv * 28].tobytes(), dtype=np.uint8).reshape(nv, 28)
        xyz = raw[:, :12].copy().view('<f4').reshape(nv, 3).astype(np.float64)
        idx = np.frombuffer(m[io:io + ni * 4].tobytes(), dtype='<u4').astype(np.int64)
        gtex = np.zeros(ni // 3, np.int64)
        for g in range(ng):
            tex, wrap, fi, cnt, r, gg, b, fl = struct.unpack_from('<IIII4B', m, go + g * gstride)
            gtex[fi // 3:(fi + cnt) // 3] = 1 if tex == NO_TEX else 0
        tri = idx.reshape(-1, 3)
        cand = np.isin(key3(xyz - np.array([0, 12.0, 0])), key3(xyz))
        notc = np.nonzero(~cand)[0]
        nv0 = (notc[-1] + 1) if len(notc) else 0
        real = (tri < nv0).all(1)
        tri = tri[real]; gt = gtex[real]
        P = xyz[:nv0]
        h = hashlib.md5(raw[:nv0].tobytes()).hexdigest()
        u, inv = np.unique(key3(P), return_inverse=True)
        t = inv[tri]
        ok = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])
        t = t[ok]; gt = gt[ok]
        Q = np.zeros((len(u), 3)); Q[inv] = P
        A, B, C = Q[t[:, 0]], Q[t[:, 1]], Q[t[:, 2]]
        emax = np.maximum.reduce([np.hypot(*(A - B)[:, [0, 2]].T), np.hypot(*(B - C)[:, [0, 2]].T), np.hypot(*(C - A)[:, [0, 2]].T)])
        need = np.maximum(LAT, np.ceil(emax / 8.0)).astype(np.int64)    # lattice step <= 8 m (cells are 25 m): no sampling gaps
        lats = np.minimum(2 ** np.ceil(np.log2(need)).astype(np.int64), 1024)
        for lat in np.unique(lats):
            sel = lats == lat
            As, Bs, Cs, gs = A[sel], B[sel], C[sel], gt[sel]
            for la in range(lat + 1):
                lb = np.arange(lat + 1 - la)
                w0 = la / lat; w1 = lb / lat
                pp = (As[:, None, :] * w0 + Bs[:, None, :] * w1[None, :, None] + Cs[:, None, :] * (1 - w0 - w1)[None, :, None]).reshape(-1, 3)
                ix = np.clip((pp[:, 0] // CELL).astype(np.int64), 0, PER - 1) + cx * PER
                iz = np.clip((pp[:, 2] // CELL).astype(np.int64), 0, PER - 1) + cz * PER
                up = np.clip(np.round(-pp[:, 1]), -32000, 32000).astype(np.int16)
                np.maximum.at(hmax, (iz, ix), up)
                np.minimum.at(hmin, (iz, ix), up)
                ut = np.repeat(gs == 1, len(lb))
                untex[iz[ut], ix[ut]] = True
        # edges used once, on a chunk border: along-border interval and heights (up) at its ends, per side
        e = np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]])
        es = np.sort(e, 1)
        uk, cnts = np.unique(es[:, 0] * len(u) + es[:, 1], return_counts=True)
        be = uk[cnts == 1]
        pa, pb = Q[be // len(u)], Q[be % len(u)]
        def bc(p):
            return ((p[:, 0] < EPS) * 1 | (p[:, 0] > CH - EPS) * 2 | (p[:, 2] < EPS) * 4 | (p[:, 2] > CH - EPS) * 8)
        common = bc(pa) & bc(pb)
        upa, upb = -pa[:, 1], -pb[:, 1]
        side_edges = {}
        for s, (bit, ax) in enumerate(((1, 2), (2, 2), (4, 0), (8, 0))):   # along-border coordinate axis
            sl = (common & bit) != 0
            side_edges[s] = np.stack([pa[sl, ax], pb[sl, ax], upa[sl], upb[sl]], 1).tolist() if sl.any() else []
        chunks.append(dict(x=cx, z=cz, hash=h, side_edges=side_edges))
        if i % 100 == 0: print('  chunk %d / %d' % (i, nch), flush=True)
    return hmax, hmin, untex, chunks

def nb4(m):
    p = np.pad(m, 1, constant_values=False)
    return p[:-2, 1:-1] | p[2:, 1:-1] | p[1:-1, :-2] | p[1:-1, 2:]

def flood(open_, seed, limit=3000):
    """cells of open_ reached from seed by 4-neighbour steps, at most limit steps (a frontier version of the repeated dilation of the survey: same result)"""
    H, W = open_.shape; Wp = W + 2
    op = np.pad(open_, 1, constant_values=False).ravel()
    re = np.pad(seed, 1, constant_values=False).ravel().copy()
    ring = np.pad(nb4(open_ & ~seed) & seed, 1, constant_values=False).ravel()
    front = np.flatnonzero(ring)
    it = 0
    for it in range(limit):
        cand = np.concatenate([front - 1, front + 1, front - Wp, front + Wp])
        cand = cand[op[cand] & ~re[cand]]
        if not len(cand): break
        cand = np.unique(cand)
        re[cand] = True
        front = cand
    return re.reshape(H + 2, Wp)[1:-1, 1:-1], it

def classes(hmax16, hmin16, untex, chunks):
    hmax = hmax16.astype(np.int32); hmin = hmin16.astype(np.int32)
    cov = hmax > -32768
    chunk = np.zeros((70, 40), bool)
    for c in chunks: chunk[c['z'], c['x']] = True
    inchunk = np.repeat(np.repeat(chunk, PER, 0), PER, 1)
    land = cov & (hmax > 1)            # surface above the sea plane
    wet = ~land
    shore = land & nb4(wet)
    open_ = ~cov
    drop = land & nb4(open_)           # the land surface ends there
    lowmesh = cov & (hmin <= 1)
    near_low = nb4(nb4(lowmesh)) | lowmesh
    drop = drop & ~near_low            # ends ABOVE the water (a cliff down to the water is not one)
    slope_shore = shore & ~drop
    zz, xx = np.mgrid[0:GH, 0:GW]
    lx, lz = xx % PER, zz % PER
    def nochunk(dx, dz):
        return ~chunk[np.clip(zz // PER + dz, 0, 69), np.clip(xx // PER + dx, 0, 39)]
    at_cut = drop & (((lx == 0) & nochunk(-1, 0)) | ((lx == PER - 1) & nochunk(1, 0)) | ((lz == 0) & nochunk(0, -1)) | ((lz == PER - 1) & nochunk(0, 1)))
    del zz, xx, lx, lz
    reach, it = flood(open_, open_ & ~inchunk)
    enc = open_ & ~reach               # holes: no mesh, not connected to the open sea
    cls = np.zeros((GH, GW), np.uint8)
    cls[land] = 1; cls[untex & land] = 6; cls[slope_shore] = 2; cls[drop & ~at_cut] = 3; cls[at_cut] = 4; cls[enc] = 5
    print('  class cells: land %d, drop %d, cut %d, hole %d, untextured land %d (flood steps %d)' % (land.sum(), (cls == 3).sum(), (cls == 4).sum(), (cls == 5).sum(), (cls == 6).sum(), it))
    return cls

def cover(h): return ~np.isnan(h)

def height_on(edges):
    """height along the border (metre samples) from the border edges, NaN where none"""
    h = np.full(4000, np.nan)
    for t0, t1, a, b in edges:
        if t1 < t0: t0, t1, a, b = t1, t0, b, a
        i0, i1 = int(max(0, np.floor(t0))), int(min(4000, np.ceil(t1)))
        if i1 <= i0: continue
        s = S[i0:i1]; w = np.clip((s - t0) / max(t1 - t0, 1e-6), 0, 1)
        v = a + (b - a) * w
        h[i0:i1] = np.where(np.isnan(h[i0:i1]), v, np.fmax(h[i0:i1], v))
    return h

def spots(chunks):
    by = {(c['x'], c['z']): c for c in chunks}
    hc = collections.Counter(c['hash'] for c in chunks)
    rows = []
    cache = {}
    def hon(key, s):
        if (key, s) not in cache: cache[(key, s)] = height_on(by[key]['side_edges'][s])
        return cache[(key, s)]
    for (cx, cz), c in by.items():
        for s in (1, 3):                     # each shared border once (east and north sides)
            dx, dz, opp = NB[s]; nk = (cx + dx, cz + dz)
            if nk not in by: continue
            h = hon((cx, cz), s); h2 = hon(nk, opp)
            cv, cv2 = cover(h), cover(h2); both = cv & cv2
            gap_high = int(((cv & ~cv2 & (np.nan_to_num(h) > 1)) | (cv2 & ~cv & (np.nan_to_num(h2) > 1))).sum())
            d = np.abs(h - h2)[both]
            dh_gt2 = int((d > 2).sum())
            a0, b0, a1, b1 = NBC[s]
            mx, mz = (cx + (a0 + a1) / 2) * 4000, (cz + (b0 + b1) / 2) * 4000
            if dh_gt2 > 100: rows.append(('height_seam', mx, mz, dh_gt2))
            if gap_high > 100: rows.append(('gap_seam', mx, mz, gap_high))
    fill = sorted(k for k, c in by.items() if hc[c['hash']] >= 17)
    for (cx, cz) in fill: rows.append(('filler_tile', cx * 4000 + 2000, cz * 4000 + 2000, 0))
    return rows

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ring', required=True); ap.add_argument('--out-dir', required=True)
    a = ap.parse_args()
    t0 = time.time()
    os.makedirs(a.out_dir, exist_ok=True)
    hmax, hmin, untex, chunks = scan(a.ring)
    print('  scanned %d chunks in %.0f s' % (len(chunks), time.time() - t0), flush=True)
    cls = classes(hmax, hmin, untex, chunks)
    np.savez_compressed(os.path.join(a.out_dir, 'raster_class.npz'), cls=cls, hmax=hmax)
    rows = spots(chunks)
    with open(os.path.join(a.out_dir, 'bad_spots.csv'), 'w', newline='') as f:
        w = csv.writer(f); w.writerow(['kind', 'x_m', 'z_m', 'length_m'])
        for r in rows: w.writerow([r[0], int(r[1]), int(r[2]), r[3]])
    print('  survey done in %.0f s: %s' % (time.time() - t0, dict(collections.Counter(r[0] for r in rows))))

if __name__ == '__main__':
    main()

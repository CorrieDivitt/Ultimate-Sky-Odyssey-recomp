r"""B82: the SMART fog map, version 2 (farland_smartfog2.bin): a visible fog cover over the places of the Free Flight map that look bad (own code, 2026-12-19; the file format is the B80 one,
'SKFG' version 1, so the same loader reads it; the shader treats R as a density and G as the top, see src\vr\shaders\smartray.glsl).
What it covers (all found from the offline survey of the far-land data, build\inv79, read only):
  - the cut walls (raster class 4): a bank on BOTH sides of the wall line and over its top edge, thick at the wall, thinning outward, top above the wall's top, sloping down outward;
  - land that ends above the water (class 3, high land) and holes in raised land (class 5), outside the cave strip;
  - the untextured plain rectangles of the north and west island (class 6 inside boxes, plus two hand-placed rectangles) as a low cloud sheet;
  - the repeated filler squares (bad_spots.csv filler_tile): a thin, patchy haze;
  - the larger gap / height seams (bad_spots.csv).
Not covered: ordinary coasts, the cave strip (x >= 124 km, z <= 42 km: another place in the story), runways (a clear zone around each from --runways, see below).
Edges are irregular (value noise on the reach and on the threshold), the core stays full density so a wall is never left bare.
Inputs (all local, never committed): --raster inv79\raster_class.npz (cls, hmax at 25 m), --spots inv79\bad_spots.csv, --runways the clear zones in game metres: a csv with one 'x,z' per line and # comments (tools\farland\smartfog_clear_zones.csv, tracked) or a json list [[x, z], ...].
usage: python tools\farland\build_smartfog2.py --raster ... --spots ... --runways ... [--out build\farland\farland_smartfog2.bin] [--png preview.png]   (numpy; Pillow only for --png)
"""
import argparse, csv, json, os, struct
import numpy as np
TX = 200; OX = OZ = -20000; GW, GH = 1000, 1600
def vnoise(x, z, period, seed):
    rng = np.random.default_rng(seed)
    n = rng.random((int(GH * TX / period) + 4, int(GW * TX / period) + 4))
    fx = (x - OX) / period; fz = (z - OZ) / period
    ix, iz = np.floor(fx).astype(int), np.floor(fz).astype(int); tx, tz = fx - ix, fz - iz
    tx = tx * tx * (3 - 2 * tx); tz = tz * tz * (3 - 2 * tz)
    a = n[iz, ix] * (1 - tx) + n[iz, ix + 1] * tx; b = n[iz + 1, ix] * (1 - tx) + n[iz + 1, ix + 1] * tx
    return a * (1 - tz) + b * tz
def box(a, r, passes=2):
    for _ in range(passes):
        for ax in (0, 1):
            c = np.cumsum(np.pad(a, [(r + 1, r) if k == ax else (0, 0) for k in range(2)], mode='edge'), axis=ax)
            a = (np.take(c, np.arange(2 * r + 1, c.shape[ax]), axis=ax) - np.take(c, np.arange(0, c.shape[ax] - 2 * r - 1), axis=ax)) / (2 * r + 1)
    return a
def read_zones(path):
    if path.lower().endswith('.json'): return json.load(open(path))
    out = []
    for ln in open(path):
        ln = ln.split('#')[0].strip()
        if ln: x, z = ln.split(',')[:2]; out.append((float(x), float(z)))
    return out
def ss(a, b, x): t = np.clip((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--raster', required=True); ap.add_argument('--spots', required=True); ap.add_argument('--runways', required=True)
    ap.add_argument('--out', default=os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'build', 'farland', 'farland_smartfog2.bin'))
    ap.add_argument('--png', default='')
    ap.add_argument('--wall-reach', type=float, default=3200.0)
    a = ap.parse_args()
    R = np.load(a.raster); cls = R['cls']; hm = R['hmax'].astype(np.int32)
    xs = OX + (np.arange(GW) + 0.5) * TX; zs = OZ + (np.arange(GH) + 0.5) * TX
    X, Z = np.meshgrid(xs, zs)
    # raster (rows z, cols x, 25 m) -> 200 m cells of the land area, embedded in the full grid (cell (j, i) covers x = OX + i * TX)
    def blocks(arr, fn):
        r, c = arr.shape; b = arr[:r // 8 * 8, :c // 8 * 8].reshape(r // 8, 8, c // 8, 8)
        return fn(b)
    def full(small, fill=0.0):
        g = np.full((GH, GW), fill, small.dtype); i0 = -OX // TX; j0 = -OZ // TX
        g[j0:j0 + small.shape[0], i0:i0 + small.shape[1]] = small; return g
    hmask = np.where(hm > -30000, hm, -1)
    HM = full(blocks(hmask, lambda b: b.max(axis=(1, 3))), -1).astype(np.float32)
    def anycls(k): return full(blocks((cls == k).astype(np.uint8), lambda b: b.max(axis=(1, 3))), 0).astype(bool)
    cut, drop, hole, untex = anycls(4), anycls(3), anycls(5), anycls(6)
    cave = (X >= 124000) & (Z <= 42000)
    n_lo = vnoise(X, Z, 3800.0, 21) * 0.6 + vnoise(X, Z, 1700.0, 22) * 0.4       # reach variation
    n_hi = vnoise(X, Z, 1500.0, 23) * 0.55 + vnoise(X, Z, 650.0, 24) * 0.45      # erodes the outskirts
    n_pa = vnoise(X, Z, 5200.0, 25) * 0.6 + vnoise(X, Z, 2400.0, 26) * 0.4       # patches for the haze
    amt = np.zeros((GH, GW), np.float32); top = np.zeros((GH, GW), np.float32)
    def splat(pts, reach, strength, extra, topmin, slope, expo=1.2, noisy=True):
        for (j, i, H) in pts:
            rc = int(reach * 1.6 / TX) + 1
            j0, j1, i0, i1 = max(j - rc, 0), min(j + rc + 1, GH), max(i - rc, 0), min(i + rc + 1, GW)
            x, z = X[j0:j1, i0:i1], Z[j0:j1, i0:i1]
            d = np.hypot(x - xs[i], z - zs[j])
            rr = reach * ((0.45 + 1.1 * n_lo[j0:j1, i0:i1]) if noisy else 1.0)
            t = np.clip(d / rr, 0, 1)
            v = strength * (1 - t) ** expo
            tp = max(topmin, H + extra) * (1 - slope * t)
            sub = amt[j0:j1, i0:i1]; upd = v > sub
            top[j0:j1, i0:i1] = np.where(upd, tp, top[j0:j1, i0:i1]); amt[j0:j1, i0:i1] = np.where(upd, v, sub)
    def cells(mask, minh=-1e9):
        jj, ii = np.nonzero(mask & (HM >= minh)); return [(int(j), int(i), float(HM[j, i])) for j, i in zip(jj, ii)]
    # 1 cut walls: both sides, over the top edge; the bank is as high as the wall plus 700 m and slopes down outward
    splat(cells(cut & ~cave), a.wall_reach, 1.0, 700.0, 1000.0, 0.62, 0.8)
    # 2 land ending above the water (high land only; not the cave strip), holes in raised land
    splat(cells(drop & ~cave, 300.0), 1800.0, 0.95, 500.0, 900.0, 0.55)
    splat(cells(hole & ~cave), 1200.0, 0.9, 400.0, 800.0, 0.5)
    # 3 seams from the survey (the larger ones)
    sp = list(csv.DictReader(open(a.spots)))
    pts = []
    for r in sp:
        if r['kind'] in ('gap_seam', 'height_seam') and float(r['length_m']) >= 400:
            x, z = float(r['x_m']), float(r['z_m'])
            if x >= 124000 and z <= 42000: continue
            i, j = int((x - OX) // TX), int((z - OZ) // TX)
            pts.append((j, i, max(float(HM[j, i]), 300.0)))
    splat(pts, 1500.0, 0.75, 450.0, 700.0, 0.5)
    # 4 plain rectangles: low cloud sheet over the untextured land of the north and west island boxes and the two hand-placed rectangles (x, z in m)
    box_n = (X >= 52000) & (X <= 80000) & (Z >= 212000) & (Z <= 234000)
    box_w = (X >= 24000) & (X <= 40000) & (Z >= 136000) & (Z <= 156000)
    rects = (X >= 70000) & (X <= 77500) & (Z >= 215000) & (Z <= 228500)
    rects |= (X >= 55500) & (X <= 70500) & (Z >= 216000) & (Z <= 232000)
    rects |= (X >= 85000) & (X <= 91000) & (Z >= 223000) & (Z <= 229500)
    m = ((untex & (box_n | box_w)) | rects).astype(np.float32)
    mb = np.clip(box(m, 5, 3) * 1.8, 0, 1)
    hs = np.maximum(box(np.maximum(HM, 0), 4, 2), 0)
    v = 1.0 * mb * (0.7 + 0.5 * ss(0.25, 0.75, n_pa))
    tp = hs + 800.0
    upd = v > amt; top = np.where(upd, tp, top); amt = np.where(upd, v, amt)
    # 5 repeated filler squares: a thin patchy haze (the squares' straight borders are blurred away and cut by the patches)
    fm = np.zeros((GH, GW), np.float32)
    for r in sp:
        if r['kind'] == 'filler_tile':
            x, z = float(r['x_m']), float(r['z_m']); i0, j0 = int((x - 2000 - OX) // TX), int((z - 2000 - OZ) // TX)
            fm[j0:j0 + 20, i0:i0 + 20] = 1.0
    fb = np.clip(box(fm, 7, 3) * 1.15, 0, 1)
    v = 0.34 * fb * (0.25 + 0.95 * ss(0.3, 0.7, n_pa * 0.7 + n_hi * 0.5))
    upd = v > amt; top = np.where(upd, 850.0, top); amt = np.where(upd, v, amt)
    # soften edges: the irregular threshold (the core of a bank stays at 1), a small blur against steps
    amt = np.clip((amt - 0.22 * (1 - n_hi)) / 0.78, 0, 1)
    amt = ss(0.0, 1.0, amt) * 0.5 + amt * 0.5
    amt = box(amt, 1, 1); top = np.where(amt > 0.01, box(top, 1, 1), 0)
    # clear zones: runways and start points
    rw = read_zones(a.runways); clear = np.ones((GH, GW), np.float32)
    for (rx, rz) in rw:
        clear = np.minimum(clear, ss(1500.0, 3800.0, np.hypot(X - rx, Z - rz)))
    amt *= clear
    amt[X > 190000] = 0
    rgba = np.zeros((GH, GW, 4), np.uint8)
    rgba[..., 0] = np.clip(amt * 255 + 0.5, 0, 255); rgba[..., 1] = np.clip(np.ceil(top / 20.0), 0, 255); rgba[..., 3] = 255
    rgba[..., 1][rgba[..., 0] == 0] = 0
    os.makedirs(os.path.dirname(a.out) or '.', exist_ok=True)
    with open(a.out, 'wb') as f:
        f.write(struct.pack('<4sIIiiII', b'SKFG', 1, TX, OX, OZ, GW, GH)); f.write(rgba.tobytes())
    print('wrote %s; density > 0.5 on %.0f km2, > 0.1 on %.0f km2, max %.2f, top max %.0f m' % (a.out, (amt > 0.5).sum() * TX * TX / 1e6, (amt > 0.1).sum() * TX * TX / 1e6, amt.max(), top.max()))
    if a.png:
        from PIL import Image
        g = np.clip(amt[::-1] * 255, 0, 255).astype(np.uint8); rgb = np.stack([g, g, g], -1)
        land = (HM[::-1] >= 0); rgb[..., 2] = np.where(land, np.maximum(rgb[..., 2], 90), rgb[..., 2])
        Image.fromarray(rgb[200:1500, 100:900]).save(a.png)
if __name__ == '__main__':
    main()

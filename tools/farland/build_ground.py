"""Sky Odyssey, the ground up close (B240, docs\\GROUND.md). Own code, numpy only; everything from the player's disc or calculated.
  (B277: the byte also has strip axis << 4 and cliff relief << 6; ground_detail.bin has 5 pictures, 4 and 5 = our own rock wall)
  ground_tex.bin    : 'SKGT', u32 1, u32 textures, u32 ring check, u32 0; one byte per texture of the far land file: kind (1 grass, 2 rock, 3 sand, 4 snow, 5 wood) | may_vary << 3
  ground_detail.bin : 'SKGM', u32 1, u32 512, u32 3, u32 0; three RGBA8 pictures (grass, rock, sand): tone and slopes, calculated here
  valley.bin        : 'SKVL', u32 1, u32 cell, u32 width, u32 height; per cell shade and surface height
usage: python build_ground.py --ring farland_ring.bin --ground ground.bin --heightmap heightmap.bin --out-dir build\\farland"""
import argparse, os, struct, sys, zlib
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_forest as bfo
VETO = (127, 148, 191, 192, 248)   # banded pictures the rule lets through (seen on a contact sheet)


# ---- the textures
def survey(ring, ground_path):
    g = open(ground_path, 'rb').read()
    _, ver, nch, nft = struct.unpack_from('<4sIII', g, 0)
    ftex = set(struct.unpack_from('<%dI' % nft, g, 32))
    GND = {}
    for i in range(nch):
        x, z, n, off = struct.unpack_from('<HHIQ', g, 32 + 4 * nft + 16 * i)
        GND[(x, z)] = np.frombuffer(g, np.uint8, n, off)
    NT = len(ring.tex)
    area = np.zeros((NT, 17)); flat = np.zeros(NT); steep = np.zeros(NT); mpr = [[] for _ in range(NT)]
    wrapn = np.zeros(NT); total = 0
    for i in range(ring.nc):
        cx, cz = ring.ch[i][0], ring.ch[i][1]
        V, I, gtex, skirt = ring.chunk(i)
        code = GND.get((cx, cz), np.full(len(I), 0xFF, np.uint8))
        k = (~skirt) & (gtex >= 0)
        I, t, code = I[k], gtex[k], code[k]
        if not len(t): continue
        p = V['p'][I].astype(float); uv = V['uv'][I].astype(float)
        e1 = p[:, 1] - p[:, 0]; e2 = p[:, 2] - p[:, 0]
        n = np.cross(e1, e2); a2 = np.linalg.norm(n, axis=1); a = a2 / 2
        ny = np.abs(n[:, 1]) / (a2 + 1e-9)
        cl = np.where(code >= 0xFE, 16, code >> 4).astype(int)
        np.add.at(area, (t, cl), a)
        np.add.at(flat, t, a * (ny > 0.9)); np.add.at(steep, t, a * (ny < 0.6))
        u1 = uv[:, 1] - uv[:, 0]; u2 = uv[:, 2] - uv[:, 0]
        ua = np.abs(u1[:, 0] * u2[:, 1] - u1[:, 1] * u2[:, 0]) / 2
        m = np.sqrt(a / np.maximum(ua, 1e-9))
        for tt in np.unique(t):
            s = m[(t == tt) & (ua > 1e-6)]
            if len(s): mpr[tt].append(s[::max(1, len(s) // 50)])
    meas = []
    for t in range(NT):
        px = ring.texture(t).astype(float)
        rgb = px[:, :, :3]; al = px[:, :, 3]
        h, w = al.shape
        lum = rgb @ [0.3, 0.59, 0.11]
        sd = lum.std() + 1e-6
        # wrap seam: step across the border compared with a step inside
        inx = np.abs(np.diff(lum, axis=1)).mean() + 1e-6; iny = np.abs(np.diff(lum, axis=0)).mean() + 1e-6
        sx = np.abs(lum[:, 0] - lum[:, -1]).mean() / inx; sy = np.abs(lum[0] - lum[-1]).mean() / iny
        # large features: spread of 4x4 block means; row / column structure
        bm = lum[:h // 4 * 4, :w // 4 * 4].reshape(4, h // 4, 4, w // 4).mean((1, 3))
        col = np.array([rgb[y * h // 4:(y + 1) * h // 4, x * w // 4:(x + 1) * w // 4].mean((0, 1)) for y in range(4) for x in range(4)])
        big = np.sqrt(((col - col.mean(0)) ** 2).sum(1).mean())
        gx = np.roll(lum, -1, 1) - np.roll(lum, 1, 1); gy = np.roll(lum, -1, 0) - np.roll(lum, 1, 0)
        jxx, jyy, jxy = (gx * gx).mean(), (gy * gy).mean(), (gx * gy).mean()
        aniso = np.sqrt((jxx - jyy) ** 2 + 4 * jxy ** 2) / (jxx + jyy + 1e-9)
        F = np.abs(np.fft.fft2(lum - lum.mean())) ** 2; F[0, 0] = 0
        peak = np.sort(F.ravel())[-8:].sum() / (F.sum() + 1e-9)
        meas.append(dict(w=w, h=h, mean=rgb.mean((0, 1)), sd=sd, seam=max(sx, sy), seam_x=sx, seam_y=sy, big=big, aniso=aniso, peak=peak, alpha=al.min()))
    for t in range(NT):
        meas[t].update(area=area[t].sum() / 1e6, by=area[t] / 1e6, flat=flat[t] / max(area[t].sum(), 1), steep=steep[t] / max(area[t].sum(), 1),
                       mpr=float(np.median(np.concatenate(mpr[t]))) if mpr[t] else 0, forest=t in ftex)
    return meas


KIND = ['none', 'grass', 'rock', 'sand', 'snow', 'wood']
OFF = 0; GRASS, ROCK, SAND, SNOW, WOOD = 1, 2, 3, 4, 5


def classify(t, m):
    r, g, b = m['mean']; lum = 0.3 * r + 0.59 * g + 0.11 * b
    cl = int(np.argmax(m['by']))
    if m['w'] < 32 or m['h'] < 32: return 0, OFF, 'tiny'
    if cl in (8, 9): return 0, OFF, 'lava / cloud'
    if m['alpha'] < 100: return 0, OFF, 'see-through'
    # kind from the colour; the disc's code only decides wood and breaks ties
    if lum > 200 and max(r, g, b) - min(r, g, b) < 30: kind = SNOW
    elif g > r * 1.04 and g > b * 1.02: kind = WOOD if (cl == 3 or lum < 52) else GRASS
    elif r > b * 1.2 and lum > 100 and m['steep'] < 0.3: kind = SAND
    elif lum > 120 and r > b * 1.12: kind = SAND
    elif cl == 6: kind = SAND
    elif cl == 1 and g >= r * 0.96: kind = GRASS
    else: kind = ROCK
    px = ring.texture(t)[:, :, :3].astype(float)
    lm = px @ [0.3, 0.59, 0.11]; h, w = lm.shape
    k = max(h // 8, 1)
    sm = lambda v: np.convolve(np.r_[v[-k:], v, v[:k]], np.ones(2 * k + 1) / (2 * k + 1), 'same')[k:-k]   # wrapped running mean
    bands = max(sm(lm.mean(1)).std(), sm(lm.mean(0)).std()) / (lm.std() + 1e-6)
    m['bands'] = float(bands)
    # whole rows or columns that differ in brightness or in hue: banks, borders, roads
    lp = hp = 0.0
    sdc = (px - px.mean((0, 1))).std() + 3.0
    for ax in (1, 0):
        prof = px.mean(ax); n = max(len(prof) // 32, 1); ext = np.r_[prof[-n:], prof, prof[:n]]
        d = np.stack([np.convolve(ext[:, c], np.ones(2 * n + 1) / (2 * n + 1), 'same') for c in range(3)], 1)[n:-n]; d = d - d.mean(0)
        lp = max(lp, np.ptp(d @ [0.3, 0.59, 0.11]) / sdc); hp = max(hp, np.ptp(np.c_[d[:, 0] - d[:, 1], d[:, 2] - d[:, 1]], axis=0).max() / sdc)
    m['rowlum'], m['rowhue'] = float(lp), float(hp)
    wood_ok = t in bfo.CANOPY and hp < 0.3 and lp < 0.72   # tree canopy seen from above (B233 looked at every one)
    if not wood_ok and (lp > 0.6 or (hp > 0.45 and lp > 0.38) or (hp > 0.35 and lp > 0.45)): return 0, kind, 'bands (rows differ)'
    if m['seam'] > 1.55: return 0, kind, 'edges do not meet'
    if bands > 0.30: return 0, kind, 'bands (border / bank)'
    if m['big'] > 11.5: return 0, kind, 'large features'
    if m['aniso'] > 0.15: return 0, kind, 'directional'
    if m['peak'] > 0.12: return 0, kind, 'periodic (rows / pattern)'
    if m['area'] < 0.3: return 0, kind, 'small area: never seen repeating'
    return 1, kind, ''



# ---- the detail pictures
N = 512
rng = np.random.default_rng(240)


def fbm(beta, lo=1, hi=N // 2, stretch=(1.0, 1.0)):
    """periodic noise with an amplitude spectrum f^-beta between lo and hi cycles per tile"""
    fx = np.fft.fftfreq(N, 1 / N)[None, :] * stretch[0]; fy = np.fft.fftfreq(N, 1 / N)[:, None] * stretch[1]
    f = np.sqrt(fx * fx + fy * fy)
    a = np.where((f >= lo) & (f <= hi), np.maximum(f, 1e-9) ** -beta, 0.0)
    v = np.fft.ifft2(a * np.exp(2j * np.pi * rng.random((N, N)))).real
    return v / v.std()


def cells(n, warp):
    """periodic Voronoi: (distance to the nearest, second - first, value of the nearest cell)"""
    g = np.arange(N) / N * n
    X, Y = np.meshgrid(g, g)
    X = X + warp * fbm(1.6, 2, 40); Y = Y + warp * fbm(1.6, 2, 40)
    px, py, val = rng.random((n, n)), rng.random((n, n)), rng.random((n, n))
    d1 = np.full((N, N), 1e9); d2 = d1.copy(); v1 = np.zeros((N, N))
    ix, iy = np.floor(X).astype(int), np.floor(Y).astype(int)
    for dy in (-2, -1, 0, 1, 2):
        for dx in (-2, -1, 0, 1, 2):
            cx, cy = ix + dx, iy + dy
            d = np.hypot(X - cx - px[cy % n, cx % n], Y - cy - py[cy % n, cx % n])
            m = d < d1
            d2 = np.where(m, d1, np.minimum(d2, d)); v1 = np.where(m, val[cy % n, cx % n], v1); d1 = np.minimum(d, d1)
    return d1, d2 - d1, v1


def blades(count, length, width):
    """short leaning strokes: height and tone, wrapped"""
    h = np.zeros((N, N)); t = np.zeros((N, N))
    nt = count // 22
    tx, ty = rng.random(nt) * N, rng.random(nt) * N
    k = rng.integers(0, nt, count)
    ca = rng.random(count) * 2 * np.pi; cr = np.abs(rng.normal(0, 6.5, count))
    cx, cy = (tx[k] + np.cos(ca) * cr) % N, (ty[k] + np.sin(ca) * cr) % N
    n = count
    ang = rng.random(n) * 2 * np.pi; ln = length * (0.6 + 0.8 * rng.random(n)); tone = rng.random(n); top = 0.4 + 0.6 * rng.random(n)
    order = np.argsort(top)
    for s in np.linspace(0, 1, int(length * 2)):
        for o in np.linspace(-0.5, 0.5, int(width * 2) + 1):
            x = (cx + np.cos(ang) * ln * s - np.sin(ang) * o * width * (1 - 0.7 * s)).astype(int) % N
            y = (cy + np.sin(ang) * ln * s + np.cos(ang) * o * width * (1 - 0.7 * s)).astype(int) % N
            z = top * (0.35 + 0.65 * s)
            x, y, z = x[order], y[order], z[order]
            m = z > h[y, x]
            h[y[m], x[m]] = z[m]; t[y[m], x[m]] = (tone[order] * 0.6 + s * 0.4)[m]
    return h, t


def norm(v, sd):
    v = v - v.mean()
    return v * (sd / v.std())


def blur(v, r):
    fx = np.fft.fftfreq(N)[None, :]; fy = np.fft.fftfreq(N)[:, None]
    return np.fft.ifft2(np.fft.fft2(v) * np.exp(-2 * (np.pi * r) ** 2 * (fx * fx + fy * fy))).real


def pack(tone, height, slope_sd):
    gx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / 2; gy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) / 2
    k = slope_sd / np.sqrt((gx * gx + gy * gy).mean() / 2)
    out = np.zeros((N, N, 4), np.uint8); out[..., 3] = 255
    for i, v in enumerate((tone, gx * k, gy * k)):
        v = np.clip(v, -1, 1); v = v - v.mean()
        q = np.clip(np.round(128 + 127 * v), 0, 255)
        out[..., i] = q.astype(np.uint8)
    return out


def grass():
    h, t = blades(16000, 20.0, 3.0)
    clump = fbm(1.5, 3, 60)
    height = blur(h, 1.0) + 0.35 * clump
    return pack(norm(blur(t + 0.6 * h, 0.5), 0.30) + norm(clump, 0.12) + norm(fbm(1.0, 2, 14), 0.10), height, 0.30)


def rock():
    d1, edge, val = cells(9, 0.22)
    _, edge2, val2 = cells(29, 0.20)
    crack = np.exp(-(edge / 0.055) ** 2) * np.clip(0.6 + 0.6 * fbm(1.3, 3, 30), 0, 1)
    crack2 = np.exp(-(edge2 / 0.07) ** 2) * np.clip(0.3 + 0.7 * fbm(1.3, 4, 40), 0, 1)
    ridge = 1 - np.abs(fbm(1.7, 5, 200)) / 2
    height = 1.5 * val + 0.6 * val2 + 1.1 * ridge + 0.35 * fbm(1.2, 30, 250) - 1.8 * crack - 0.8 * crack2
    tone = norm(val, 0.10) + norm(val2, 0.07) + norm(fbm(1.0, 3, 250), 0.17) - 0.45 * crack - 0.20 * crack2
    return pack(tone, blur(height, 1.0), 0.32)


def sand():
    warp = fbm(1.8, 2, 20)
    u = np.arange(N)[None, :] / N; v = np.arange(N)[:, None] / N
    ripple = np.sin(2 * np.pi * (11 * u + 4 * v) + 1.6 * warp) * np.clip(0.5 + 0.5 * fbm(1.5, 2, 16), 0, 1)
    d1, _, val = cells(48, 0.1)
    stone = np.where(val > 0.975, np.clip(1 - d1 / 0.35, 0, 1), 0)
    grain = fbm(0.4, 60, 256)
    height = 0.55 * ripple + 0.25 * fbm(1.6, 3, 80) + 0.12 * grain + 1.0 * stone
    return pack(norm(grain, 0.16) + norm(fbm(1.3, 3, 60), 0.14) - 0.3 * stone + 0.06 * ripple, blur(height, 0.9), 0.22)


def detail(path):
    with open(path, 'wb') as f:
        f.write(struct.pack('<4s4I', b'SKGM', 1, N, 5, 0) + b''.join(l.tobytes() for l in (grass(), rock(), sand()) + cliff_layers()))




def cliff_layers(seed=277):
    rng = np.random.default_rng(seed)
    fy, fx = np.meshgrid(np.fft.fftfreq(N, 1 / N), np.fft.fftfreq(N, 1 / N), indexing='ij')

    def noise(tile, lu, lv):
        """periodic noise with features about lu m wide and lv m tall, -1..1 roughly"""
        cu, cv = tile / lu / 1.6, tile / lv / 1.6
        a = np.exp(-((np.hypot(fx / cu, fy / cv) - 1.0) / 0.55) ** 2); a[0, 0] = 0
        v = np.fft.ifft2(a * np.exp(2j * np.pi * rng.random((N, N)))).real
        return v / (2.2 * v.std())

    def box(a, r, ax):
        c = np.cumsum(np.concatenate([a.take(range(-r - 1, 0), ax), a, a.take(range(r), ax)], ax), ax, dtype=np.float64)
        return (c.take(range(2 * r + 1, c.shape[ax]), ax) - c.take(range(0, c.shape[ax] - 2 * r - 1), ax)) / (2 * r + 1)

    def pack(h, tile, extra):
        m = tile / N
        gu = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * m); gv = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * m)
        r = max(int(round(18.0 / m)), 1) if tile > 50 else max(int(round(0.9 / m)), 1)
        cav = h - box(box(h, r, 0), r, 1)
        tone = np.tanh(cav / (2.4 if tile > 50 else 0.22)) * (0.6 if tile > 50 else 0.26) + extra
        out = np.full((N, N, 4), 255, np.uint8)
        for i, v in enumerate((tone - tone.mean(), gu / 2, gv / 2)):
            out[..., i] = np.clip(np.round(128 + 127 * np.clip(v, -1, 1)), 0, 255).astype(np.uint8)
        return out

    def cells(tile, nu, nv, warp):
        """periodic irregular blocks, nu x nv over the tile: (two random numbers per block, distance past the nearest centre in blocks, x and y from the centre)"""
        x = (u / tile + warp * noise(tile, tile / 6, tile / 6)) * nu
        y = (v / tile + warp * noise(tile, tile / 6, tile / 6)) * nv
        jx = rng.uniform(0.15, 0.85, (nv, nu)); jy = rng.uniform(0.15, 0.85, (nv, nu)); val = rng.uniform(-1, 1, (2, nv, nu))
        x = np.broadcast_to(x, (N, N)); y = np.broadcast_to(y, (N, N))
        ix = np.floor(x).astype(int); iy = np.floor(y).astype(int)
        best = np.full((N, N), 1e9); a = np.zeros((N, N)); b = np.zeros((N, N)); ox = np.zeros((N, N)); oy = np.zeros((N, N))
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                cx = (ix + dx) % nu; cy = (iy + dy) % nv
                px = x - (ix + dx + jx[cy, cx]); py = y - (iy + dy + jy[cy, cx])
                d = px * px + py * py; m = d < best
                best = np.where(m, d, best); a = np.where(m, val[0, cy, cx], a); b = np.where(m, val[1, cy, cx], b)
                ox = np.where(m, px, ox); oy = np.where(m, py, oy)
        return a, b, np.sqrt(best), ox, oy

    # large: buttresses, ledges, blocks, a few deep cracks
    L = 163.0
    u = np.arange(N)[None, :] / N * L; v = np.arange(N)[:, None] / N * L
    # buttresses: broad rounded masses between narrower bays
    h = 9.0 * np.tanh(1.8 * noise(L, 52, 90)) + 1.5 * noise(L, 24, 30)
    # blocks of rock, each set forward or back and a little tilted: their places, widths and heights are all irregular (no rows, B278)
    wx = u + 6.0 * noise(L, 30, 30); wy = v + 6.0 * noise(L, 30, 30)
    wx = np.broadcast_to(wx, (N, N)); wy = np.broadcast_to(wy, (N, N))
    best = np.full((N, N), 1e9); a = np.zeros((N, N)); b = np.zeros((N, N)); ox = np.zeros((N, N)); oy = np.zeros((N, N))
    for k in range(22):
        sx = rng.uniform(9, 34); sy = rng.uniform(9, 30)
        du = (np.mod(wx - rng.uniform(0, L) + L / 2, L) - L / 2) / sx; dv = (np.mod(wy - rng.uniform(0, L) + L / 2, L) - L / 2) / sy
        d = du * du + dv * dv; m = d < best; val = rng.uniform(-1, 1, 2)
        best = np.where(m, d, best); a = np.where(m, val[0], a); b = np.where(m, val[1], b); ox = np.where(m, du, ox); oy = np.where(m, dv, oy)
    h = h + 1.0 * a + 0.75 * b * np.clip(oy, -1, 1) + 0.4 * a * np.clip(ox, -1, 1)
    # ledges: 6 layers of uneven thickness, their edges wander, each broken along its length
    wob = 6.0 * noise(L, 70, 70) + 1.5 * noise(L, 18, 18)
    cuts = np.sort((np.arange(5) + rng.uniform(-0.45, 0.45, 5)) * L / 5)
    z = np.mod(v + wob, L)
    lay = np.searchsorted(cuts, z) % 5
    lo = np.concatenate([[cuts[-1] - L], cuts]); hi = np.concatenate([cuts, [cuts[0] + L]])
    idx = np.searchsorted(cuts, z)
    f = (z - lo[idx]) / (hi[idx] - lo[idx])
    step = np.clip(f / 0.7, 0, 1) - np.clip((f - 0.84) / 0.16, 0, 1)
    amp = rng.uniform(0.2, 1.3, 5)[lay]
    br = np.clip(0.35 + 1.7 * noise(L, 45, 30), 0, 1)
    h = h + 3.6 * amp * br * step
    ledge_tone = (rng.uniform(-1, 1, 5)[lay]) * 0.08 * np.clip(f / 0.08, 0, 1) * (1 - np.clip((f - 0.92) / 0.08, 0, 1))
    # three cracks, unevenly spaced, nearly straight, of changing width and depth, dying out along their length
    wander = 1.2 * noise(L, 40, 60)
    for u0 in (0.09 * L, 0.34 * L, 0.78 * L):
        ph = rng.uniform(0, 2 * np.pi, 5); t = 2 * np.pi * v / L
        line = u0 + 2.5 * np.sin(t + ph[0]) + 0.7 * np.sin(2 * t + ph[1]) + wander
        wide = 2.6 + 1.6 * np.sin(2 * t + ph[2]) + 0.8 * np.sin(5 * t + ph[3])
        deep = np.clip(0.55 + 0.75 * np.sin(t + ph[4]), 0, 1)
        d = np.mod(u - line + L / 2, L) - L / 2
        h = h - 6.0 * deep * np.clip(1 - np.abs(d) / np.maximum(wide, 0.8), 0, 1) ** 1.3
    big = pack(box(box(h, 1, 0), 1, 1), L, ledge_tone)
    # small: blocks and rough grain, no upright lines
    S = 23.0
    u = np.arange(N)[None, :] / N * S; v = np.arange(N)[:, None] / N * S
    a, b, _, ox, oy = cells(S, 5, 7, 0.05)
    h = 0.2 * a + 0.16 * b * oy + 0.32 * noise(S, 5, 5) + 0.13 * noise(S, 2.0, 2.0) + 0.06 * noise(S, 0.8, 0.8) + 0.025 * noise(S, 0.3, 0.3)
    small = pack(box(box(h, 1, 0), 1, 1), S, 0.0)
    return big, small


# ---- cliffs (B277, docs\CLIFFS.md): which pictures may be shifted along their strip, and which walls get relief
def cliff_survey(ring):
    NT = len(ring.tex)
    area = np.zeros(NT); steep = np.zeros(NT); ulev = np.zeros(NT); vlev = np.zeros(NT)
    for i in range(ring.nc):
        V, I, gtex, skirt = ring.chunk(i)
        k = (~skirt) & (gtex >= 0)
        I, t = I[k], gtex[k]
        if not len(t): continue
        p = V['p'][I].astype(float); uv = V['uv'][I].astype(float)
        e1 = p[:, 1] - p[:, 0]; e2 = p[:, 2] - p[:, 0]
        n = np.cross(e1, e2); a2 = np.linalg.norm(n, axis=1)
        a = a2 / 2
        wall = np.abs(n[:, 1]) / (a2 + 1e-9) < 0.643   # steeper than 50 degrees
        np.add.at(area, t, a); np.add.at(steep, t, a * wall)
        d1 = uv[:, 1] - uv[:, 0]; d2 = uv[:, 2] - uv[:, 0]
        det = d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]
        ok = wall & (np.abs(det) > 1e-7)
        if not ok.any(): continue
        e1, e2, d1, d2, det, a, t = e1[ok], e2[ok], d1[ok], d2[ok], det[ok], a[ok], t[ok]
        tu = (e1 * d2[:, 1:2] - e2 * d1[:, 1:2]) / det[:, None]   # world step per unit of u
        tv = (e2 * d1[:, 0:1] - e1 * d2[:, 0:1]) / det[:, None]
        su = np.abs(tu[:, 1]) / (np.linalg.norm(tu, axis=1) + 1e-9); sv = np.abs(tv[:, 1]) / (np.linalg.norm(tv, axis=1) + 1e-9)
        np.add.at(ulev, t, a * ((su < 0.35) & (sv > su))); np.add.at(vlev, t, a * ((sv < 0.35) & (su > sv)))
    return area, steep, ulev, vlev


# seen by eye on contact sheets (I277): walls that are man-made (temple blocks, carvings, pillars, buildings, houses with windows), lava, and pictures with one dark opening or a left / right split.
# No shift and no relief on these. Named by the CRC32 of the picture's pixels, so that the list holds if the ring file numbers its textures differently.
CLIFF_VETO = frozenset((
    0x00a53987, 0x01b2e074, 0x054c9bb7, 0x101cb302, 0x12a1b1e1, 0x12e5c62f, 0x138bf19f, 0x19a79883, 0x1ad0d6a8, 0x24cf98b5,
    0x252fbf77, 0x26abcf22, 0x28eefa0a, 0x2903201b, 0x2a928072, 0x39095d44, 0x3a5e787c, 0x45d8a406, 0x4bfa2371, 0x4fb65506,
    0x52112f58, 0x524911a6, 0x5aa2cdab, 0x5bfc9bd3, 0x60a12dc3, 0x60fb1f65, 0x66e50024, 0x6f659e5b, 0x72b957c0, 0x7630949d,
    0x7e7bdfcd, 0x800503d9, 0x82cb2061, 0x88a75bcc, 0x8951f789, 0x8a7b5124, 0x8e0180db, 0x9182590a, 0x92e5b403, 0x940eb724,
    0x9516eb8b, 0x97679080, 0xa46783ca, 0xa52034f3, 0xc0117a7e, 0xc0f4591e, 0xc228a934, 0xc771f660, 0xd883cff4, 0xdb9bd060,
    0xde39ac8e, 0xe44e185b, 0xe565639f, 0xee1b7295, 0xf12ec4c7, 0xf1376fad, 0xf5757c4f, 0xf69f8176, 0xfd5a56ac))


def cliff_bits(t, m, vary, kind, why, area, steep, ulev, vlev, veto=False):
    """bits to add to the texture's byte: strip axis << 4 (1 = shift u, 2 = shift v), relief << 6"""
    if veto or why in ('tiny', 'lava / cloud', 'see-through') or kind in (0, 4) or area[t] <= 0: return 0
    share = steep[t] / area[t]
    bits = 0
    if share >= 0.25: bits |= 64
    if not vary and share >= 0.25:
        axis = 1 if ulev[t] >= 0.8 * steep[t] else 2 if vlev[t] >= 0.8 * steep[t] else 0
        # the picture's two edges across the shift must meet (the same measure as 'edges do not meet')
        if axis and m['seam_' + ('x' if axis == 1 else 'y')] <= 1.55: bits |= axis << 4
    return bits


# ---- valleys
def valley(src, dst):
    with open(src, 'rb') as f:
        magic, ver, cell, w, h = struct.unpack('<4s4I', f.read(20))
        assert magic == b'SKHM'
        H = np.frombuffer(f.read(w * h * 2), '<i2').reshape(h, w).astype(np.float32)
    H = np.maximum(H, 0)
    # heightmap.bin has one-cell-wide dips in straight lines (cells the builder found no point in): a cell lower than both neighbours on one axis takes the lower neighbour
    for _ in range(2):
        for ax in (0, 1):
            H = np.maximum(H, np.minimum(np.roll(H, 1, ax), np.roll(H, -1, ax)))
    H = H.reshape(h // 2, 2, w // 2, 2).mean((1, 3), dtype=np.float32)
    cell *= 2; h, w = H.shape


    def box(a, r, axis):
        p = [(0, 0), (0, 0)]; p[axis] = (r + 1, r)
        c = np.cumsum(np.pad(a, p, mode='edge'), axis=axis, dtype=np.float64)
        n = 2 * r + 1
        lo = [slice(None)] * 2; hi = [slice(None)] * 2
        lo[axis] = slice(0, a.shape[axis]); hi[axis] = slice(n, n + a.shape[axis])
        return ((c[tuple(hi)] - c[tuple(lo)]) / n).astype(np.float32)


    def blur(a, r):
        for _ in range(2): a = box(box(a, r, 0), r, 1)
        return a


    v = 0.55 * np.tanh((H - blur(H, 2)) / 14.0) + 0.45 * np.tanh((H - blur(H, 7)) / 50.0)
    f = np.where(v < 0, 0.20 * v, 0.09 * v).astype(np.float32)
    land = H > 0.5
    f[~land] = 0
    f[land] -= f[land].mean()   # the land as a whole keeps its brightness
    out = np.zeros((h, w, 2), np.uint8)
    out[..., 0] = np.clip(np.round(128 + 500 * f), 0, 255)
    out[..., 1] = np.clip(np.round(H / 12.0), 0, 255)
    with open(dst, 'wb') as g:
        g.write(struct.pack('<4s4I', b'SKVL', 1, cell, w, h) + out.tobytes())
    print('valley', w, h, 'cell', cell, 'factor %.3f..%.3f' % (1 + f.min(), 1 + f.max()), 'mean on land %.5f' % f[land].mean())


def main():
    ap = argparse.ArgumentParser()
    for n in ('ring', 'ground', 'heightmap', 'out-dir'): ap.add_argument('--' + n, required=True)
    a = ap.parse_args()
    global ring
    ring = bfo.Ring(a.ring)
    meas = survey(ring, a.ground)
    code = bytearray()
    nv = 0
    cs = cliff_survey(ring)
    for t, m in enumerate(meas):
        v, kind, why = classify(t, m)
        if t in VETO: v = 0
        nv += v
        code.append(kind | v << 3 | cliff_bits(t, m, v, kind, why, *cs, veto=zlib.crc32(ring.texture(t).tobytes()) in CLIFF_VETO))
    with open(os.path.join(a.out_dir, 'ground_tex.bin'), 'wb') as f:
        f.write(struct.pack('<4s4I', b'SKGT', 1, len(code), ring.check, 0) + bytes(code))
    print('ground_tex.bin: %d textures, %d may be varied' % (len(code), nv))
    detail(os.path.join(a.out_dir, 'ground_detail.bin'))
    valley(a.heightmap, os.path.join(a.out_dir, 'valley.bin'))


if __name__ == '__main__':
    import warnings; warnings.filterwarnings('ignore')
    main()

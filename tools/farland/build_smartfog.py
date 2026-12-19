r"""B80: the SMART mist map build\farland\farland_smartfog.bin (own code; starts from the idea and file format of build\inv79\gen_fog.py, 2026-12-19).
Mist patches on the SEA side of the cut walls (the chunk sides listed by build_seaskirt.py --walls), irregular in width and density along the wall (no uniform ribbon), thinning away from the wall.
Nothing else: no mist on shores, holes, seams, the cave strip or lagoons (restraint: those did not look bad in the B80 pictures).
usage: python tools\farland\build_smartfog.py --walls build\b80\walls.json [--out build\farland\farland_smartfog.bin] [--png preview.png]   (numpy; Pillow only for --png)
File: 'SKFG', u32 version 1, u32 texel metres (200), i32 origin x, i32 origin z (-20000), u32 width (1000), u32 height (1600), then width*height RGBA8, row = z ascending, column = x ascending:
  R = mist amount at ground / sea level (0..255 = 0..1), G = mist top above the sea in 20 m steps, B, A = 0 / 255.
Shader (smartfog.glsl): amount(x, z, h) = R * (1 - smoothstep(0.5 * top, top, h)); colour = the game's fog colour of the hour.
"""
import argparse, json, os, struct
import numpy as np
TX = 200; OX = OZ = -20000; GW, GH = 1000, 1600
W_BASE = 2400.0      # outward reach of the mist (m), varied 0.3 .. 1.0 x along the wall
IN_W = 300.0         # how far it spills over the wall's top edge
A_MAX = 0.60
SEG = {0: (0, 0, 0, 1), 1: (1, 0, 1, 1), 2: (0, 0, 1, 0), 3: (0, 1, 1, 1)}
OUT = {0: (-1.0, 0.0), 1: (1.0, 0.0), 2: (0.0, -1.0), 3: (0.0, 1.0)}

def vnoise(x, z, period, seed):
    """smooth value noise 0..1 at metre coordinates (arrays)"""
    rng = np.random.default_rng(seed)
    n = rng.random((int(GH * TX / period) + 4, int(GW * TX / period) + 4))
    fx = (x - OX) / period; fz = (z - OZ) / period
    ix, iz = np.floor(fx).astype(int), np.floor(fz).astype(int); tx, tz = fx - ix, fz - iz
    tx = tx * tx * (3 - 2 * tx); tz = tz * tz * (3 - 2 * tz)
    a = n[iz, ix] * (1 - tx) + n[iz, ix + 1] * tx; b = n[iz + 1, ix] * (1 - tx) + n[iz + 1, ix + 1] * tx
    return a * (1 - tz) + b * tz

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--walls', required=True)
    ap.add_argument('--out', default=os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'build', 'farland', 'farland_smartfog.bin'))
    ap.add_argument('--png', default='')
    a = ap.parse_args()
    walls = json.load(open(a.walls))
    xs = OX + (np.arange(GW) + 0.5) * TX; zs = OZ + (np.arange(GH) + 0.5) * TX
    X, Z = np.meshgrid(xs, zs)
    amount = np.zeros((GH, GW)); top = np.zeros((GH, GW))
    patch = np.clip((vnoise(X, Z, 2600.0, 11) * 0.6 + vnoise(X, Z, 1100.0, 12) * 0.4 - 0.38) / 0.24, 0, 1)   # 0 / 1 patches with soft irregular outlines, about half of the area
    vary = 0.7 + 0.3 * vnoise(X, Z, 5200.0, 13)
    wid = 0.3 + 0.7 * vnoise(X, Z, 3300.0, 14)       # reach variation along the wall (by position, so neighbouring walls agree)
    for w in walls:
        if w['hmean'] < 300.0: continue
        a0, b0, a1, b1 = SEG[w['side']]
        ax, az, bx, bz = (w['x'] + a0) * 4000.0, (w['z'] + b0) * 4000.0, (w['x'] + a1) * 4000.0, (w['z'] + b1) * 4000.0
        ox, oz = OUT[w['side']]
        dx, dz = bx - ax, bz - az; L2 = dx * dx + dz * dz
        pad = W_BASE + 600.0
        i0, i1 = int((min(ax, bx) - pad - OX) // TX), int((max(ax, bx) + pad - OX) // TX) + 1
        j0, j1 = int((min(az, bz) - pad - OZ) // TX), int((max(az, bz) + pad - OZ) // TX) + 1
        i0, j0 = max(i0, 0), max(j0, 0); i1, j1 = min(i1, GW), min(j1, GH)
        x, z = X[j0:j1, i0:i1], Z[j0:j1, i0:i1]
        t = ((x - ax) * dx + (z - az) * dz) / L2
        d = (x - ax) * ox + (z - az) * oz                  # outward distance from the wall line (m), negative = over the land
        reach = W_BASE * wid[j0:j1, i0:i1]
        out_amt = np.clip(1.0 - d / reach, 0, 1) ** 1.6 * (d >= 0)
        in_amt = np.clip(1.0 + d / IN_W, 0, 1) * (d < 0)
        along = np.clip(1.0 - np.abs(t - 0.5) * 0.0, 0, 1)   # (no end fade: neighbouring walls continue the band; the patches break it up)
        amt = (out_amt + 0.6 * in_amt) * (t > -0.15) * (t < 1.15) * patch[j0:j1, i0:i1] * vary[j0:j1, i0:i1] * A_MAX
        tp = min(650.0, 150.0 + 0.25 * w['hmean'])
        sub = amount[j0:j1, i0:i1]; upd = amt > sub
        top[j0:j1, i0:i1] = np.where(upd & (amt > 0.02), tp, top[j0:j1, i0:i1])
        amount[j0:j1, i0:i1] = np.maximum(sub, amt)
    rgba = np.zeros((GH, GW, 4), np.uint8)
    rgba[..., 0] = np.clip(amount * 255 + 0.5, 0, 255); rgba[..., 1] = np.clip(np.ceil(top / 20.0), 0, 255); rgba[..., 3] = 255
    os.makedirs(os.path.dirname(a.out) or '.', exist_ok=True)
    with open(a.out, 'wb') as f:
        f.write(struct.pack('<4sIIiiII', b'SKFG', 1, TX, OX, OZ, GW, GH)); f.write(rgba.tobytes())
    print('wrote %s; mist > 0.3 on %.0f km2, > 0.1 on %.0f km2, max %.2f, top max %.0f m' % (a.out, (amount > 0.3).sum() * TX * TX / 1e6, (amount > 0.1).sum() * TX * TX / 1e6, amount.max(), top.max()))
    if a.png:
        from PIL import Image
        Image.fromarray((np.clip(amount[::-1] * 255 / A_MAX, 0, 255)).astype(np.uint8)).save(a.png)

if __name__ == '__main__':
    main()

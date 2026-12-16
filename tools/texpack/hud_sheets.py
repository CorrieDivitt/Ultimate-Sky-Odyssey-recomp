"""Contact sheets and a whole-HUD mock-up for the HUD packs (docs/TEXPACK.md section 7). Game art: everything is written under build\\ only.
  python -I tools/texpack/hud_sheets.py --o2 build/texpack/skyo_hud_o2.pack --o3 build/texpack/skyo_hud_o3.pack --out build/texpack/hud_sheets [--mock]
sheets: one row per texture: original smoothly enlarged (bilinear, what the renderer does today) | option 2 | option 3, over a blue backdrop (colour x alpha), all three at the same size.
mock-up: the sprites of one recorded gameplay field (SKYO_TAP prims) drawn at 3440x1440 with the original, option 2 and option 3 textures (sprites only, sources matched by key)."""
import argparse, glob, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl, hudsrc as hs, hud_upscale as hu

BG = np.array([60, 85, 130], np.float32)

def comp(rgba255):
    a = rgba255[:, :, 3:4] / 255.0; return np.clip(rgba255[:, :, :3] * a + BG * (1 - a), 0, 255)

def level0(P, ei):
    e = P.entries[ei]; w, h, d = P.read_level(e, 0); return tl.bc7_decode(d, w, h).astype(np.float32)

def smooth_orig(s, size):
    """the original as the renderer shows it today: bilinear of the bled colour, alpha 0..255"""
    r = s['rgba']; rgb = hu.bleed(r[:, :, :3], r[:, :, 3]); al = r[:, :, 3:4].astype(np.float32) * 255 / 128
    q = np.concatenate([rgb, al], 2); return hu.resize(q, size, Image.BILINEAR)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--o2', required=True); ap.add_argument('--o3', required=True); ap.add_argument('--out', required=True)
    ap.add_argument('--mock', action='store_true'); ap.add_argument('--maxh', type=int, default=2400); a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    S = hs.load_all(); P2 = tl.Pack(a.o2); P3 = tl.Pack(a.o3); font = ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf', 14)
    rows = []
    for i, s in enumerate(S):
        w0, h0 = s['w'], s['h']; sc = min(3.0, 600.0 / w0); W, H = max(1, round(w0 * sc)), max(1, round(h0 * sc))
        panels = [smooth_orig(s, (W, H))]
        for P in (P2, P3):
            u = level0(P, P.aim[i][1]); panels.append(hu.resize(u, (W, H), Image.BOX if sc < 4 else Image.BILINEAR))
        im = Image.new('RGB', (3 * W + 8, H + 18), (24, 24, 24)); d = ImageDraw.Draw(im); d.text((2, 1), '%s  %dx%d   original smooth | option 2 | option 3' % (s['name'], w0, h0), font=font, fill=(255, 220, 90))
        for k, p in enumerate(panels): im.paste(Image.fromarray(comp(p).astype(np.uint8)), (k * (W + 4), 18))
        rows.append(im)
    pages = []; cur = []; hh = 0
    for im in rows:
        if hh + im.height > a.maxh and cur: pages.append(cur); cur = []; hh = 0
        cur.append(im); hh += im.height + 4
    pages.append(cur)
    for n, pg in enumerate(pages):
        W = max(im.width for im in pg); sheet = Image.new('RGB', (W, sum(im.height + 4 for im in pg)), (10, 10, 10)); y = 0
        for im in pg: sheet.paste(im, (0, y)); y += im.height + 4
        sheet.save(os.path.join(a.out, 'sheet_%02d.png' % n))
    print('%d sheets in %s' % (len(pages), a.out))
    if a.mock: mock(a, S, P2, P3)

def prim_sprites(tapdir, field):
    sys.path.insert(0, os.path.join(tl.ROOT, 'tools')); import tap_analyse as T
    return T.load_prims(tapdir, field), T

def mock(a, S, P2, P3):
    import glob as g
    sys.path.insert(0, os.path.join(tl.ROOT, 'tools')); import tap_analyse as T
    skey = {tl.tex_key(s['w'], s['h'], s['rgba']): i for i, s in enumerate(S)}
    # the gameplay field with the most sprites of key-matched HUD textures
    best = None
    for d in sorted(g.glob(os.path.join(tl.BUILD, 'inv_hudclass', 'out', '*', 'tap')) + g.glob(os.path.join(tl.BUILD, 'inv_hud', 'out', '*', 'tap'))):
        hm = {}
        for f in g.glob(os.path.join(d, 'tex_*.bin')):
            b = open(f, 'rb').read(); w, h = struct.unpack_from('<II', b, 0)
            if len(b) == 8 + w * h * 4: hm[int(os.path.basename(f)[4:-4], 16)] = (np.frombuffer(b, np.uint8, w * h * 4, 8).reshape(h, w, 4), tl.tex_key(w, h, np.frombuffer(b, np.uint8, w * h * 4, 8).reshape(h, w, 4)))
        for f in sorted(g.glob(os.path.join(d, 'prims_*.bin'))):
            fld = int(os.path.basename(f)[6:-4]); pr = [p for p in T.load_prims(d, fld) if p['path'] == 3 and (p['attr'] & 7) == 6 and (p['attr'] >> 4) & 1 and p['tex'] in hm]
            n = sum(1 for p in pr if hm[p['tex']][1] in skey)
            if best is None or n > best[0]: best = (n, d, fld, pr, hm)
    n, d, fld, pr, hm = best; print('mock-up field %d of %s: %d sprites of matched textures, %d sprites in all' % (fld, d, n, len(pr)))
    CW, CH = 3440, 1440; sc = CH / 448.0; ox = (CW - 640 * sc) / 2
    def render(kind):
        can = np.tile(np.array([95, 125, 170], np.float32), (CH, CW, 1)); can += (np.linspace(0, 1, CH)[:, None, None] * np.array([30, 25, 5], np.float32))
        for p in pr:
            tex, k = hm[p['tex']]; vs = p['v']
            if len(vs) < 2: continue
            x0, y0 = T.screen(p, vs[0]); x1, y1 = T.screen(p, vs[1])
            if x1 < x0: x0, x1 = x1, x0; vs = vs[::-1]
            if y1 < y0: y0, y1 = y1, y0
            fst = (p['attr'] >> 8) & 1; th, tw = tex.shape[:2]
            if fst: u0, v0, u1, v1 = vs[0]['u'] / 16.0, vs[0]['v'] / 16.0, vs[1]['u'] / 16.0, vs[1]['v'] / 16.0
            else: u0, v0, u1, v1 = vs[0]['s'] / vs[0]['q'] * tw, vs[0]['t'] / vs[0]['q'] * th, vs[1]['s'] / vs[1]['q'] * tw, vs[1]['t'] / vs[1]['q'] * th
            X0, Y0, X1, Y1 = int(round(ox + x0 * sc)), int(round(y0 * sc)), int(round(ox + x1 * sc)), int(round(y1 * sc))
            if X1 <= X0 or Y1 <= Y0 or X0 < 0 or Y0 < 0 or X1 > CW or Y1 > CH: continue
            si = skey.get(k)
            if si is not None and kind != 'orig':
                P = P2 if kind == 'o2' else P3; u = level0(P, P.aim[si][1]); src = u; ts = 4.0
            else:
                r = tex.astype(np.float32); src = np.concatenate([r[:, :, :3], r[:, :, 3:4] * 255 / 128], 2); ts = 1.0
            ua0, ua1 = u0 * ts, u1 * ts; va0, va1 = v0 * ts, v1 * ts
            ix = np.linspace(ua0, ua1, X1 - X0, endpoint=False) + 0.5 * (ua1 - ua0) / (X1 - X0); iy = np.linspace(va0, va1, Y1 - Y0, endpoint=False) + 0.5 * (va1 - va0) / (Y1 - Y0)
            ix = np.clip(ix - 0.5, 0, src.shape[1] - 1.001); iy = np.clip(iy - 0.5, 0, src.shape[0] - 1.001)
            x_i = ix.astype(int); y_i = iy.astype(int); fx = (ix - x_i)[None, :, None]; fy = (iy - y_i)[:, None, None]
            def g(yy, xx): return src[yy][:, xx]
            q = (g(y_i, x_i) * (1 - fx) + g(y_i, x_i + 1) * fx) * (1 - fy) + (g(y_i + 1, x_i) * (1 - fx) + g(y_i + 1, x_i + 1) * fx) * fy
            c = vs[0]['rgba']; vr, vg, vb, va = c & 255, (c >> 8) & 255, (c >> 16) & 255, c >> 24
            col = np.clip(q[:, :, :3] * np.array([vr, vg, vb]) / 128.0, 0, 255); al = np.clip(q[:, :, 3:4] / 255.0 * va / 128.0, 0, 1)
            can[Y0:Y1, X0:X1] = can[Y0:Y1, X0:X1] * (1 - al) + col * al
        return np.clip(can, 0, 255).astype(np.uint8)
    for kind in ('orig', 'o2', 'o3'):
        Image.fromarray(render(kind)).save(os.path.join(a.out, 'mock_%s.png' % kind)); print('mock-up', kind)

if __name__ == '__main__':
    main()

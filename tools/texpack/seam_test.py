"""Seam check and look comparison on real terrain patches (docs/TEXPACK.md). Writes pictures (game art: stays under build/) and a metrics table.
  python tools/helper_run.py -- <venv python> -I tools/texpack/seam_test.py --out build/texpack/seams --model v4 --strength 1.0 [--fix none|fade] [--patches 6]
Metrics: mean |colour step| between neighbouring pixels, by class: across a boundary between two different land textures ("boundary"), across a restart of the same texture ("tile"),
and inside a texture ("inside"). Excess seam = (boundary / inside) of the upscaled render divided by the same ratio of the original render; 1.0 = no extra seam."""
import argparse, json, os, sys, time
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl, upscale as us, patches as pa

def merged(L, cx, cz, x0chunk, z0chunk, r=1):
    """chunks (cx-r..cx+r, cz-r..cz+r) as one triangle set in coordinates relative to chunk (cx, cz)"""
    parts = []
    for dx in range(-r, r + 1):
        for dz in range(-r, r + 1):
            if (cx + dx, cz + dz) not in L.index: continue
            c = L.chunk(cx + dx, cz + dz); c['pos'] = c['pos'] + np.array([dx * 4000.0, 0, dz * 4000.0]); parts.append(c)
    return {k: np.concatenate([p[k] for p in parts]) for k in parts[0]}

def pick_patches(L, T, means, n, seed=1):
    """boundary spots between textures of very different colour, spread over different chunks"""
    rng = np.random.default_rng(seed); cand = []
    keys = list(L.index.keys()); rng.shuffle(keys)
    for (cx, cz) in keys[:160]:
        ch = L.chunk(cx, cz); R = 400
        tri, l0, l1 = pa.rasterise_patch(ch, 0, 0, 4000, R)
        tx = np.where(tri >= 0, ch['tex'][np.maximum(tri, 0)], -1).reshape(R, R)
        for ax in (0, 1):
            a = tx[:-1] if ax == 0 else tx[:, :-1]; b = tx[1:] if ax == 0 else tx[:, 1:]
            m = (a >= 0) & (b >= 0) & (a != b)
            d = np.abs(means[np.maximum(a, 0)] - means[np.maximum(b, 0)]).sum(-1)
            m &= (d > 45) & (means[np.maximum(a, 0)].mean(-1) > 35) & (means[np.maximum(b, 0)].mean(-1) > 35)
            ys, xs = np.nonzero(m)
            ok = (xs > 60) & (xs < R - 60) & (ys > 60) & (ys < R - 60)
            ys, xs = ys[ok], xs[ok]
            if len(ys) > 25:
                j = rng.integers(len(ys)); cand.append((len(ys), cx, cz, (xs[j] + .5) * 10.0, (ys[j] + .5) * 10.0))
    cand.sort(reverse=True); out = []; used = set()
    for sc, cx, cz, px, pz in cand:
        if (cx, cz) in used: continue
        used.add((cx, cz)); out.append((cx, cz, px, pz))
        if len(out) >= n: break
    return out

class Cache:
    def __init__(self, T, up, strength): self.T = T; self.up = up; self.s = strength; self.d = {}
    def levels(self, i):
        k = (i, self.s)
        if k not in self.d:
            t = self.T[i]; r = t['rgba']
            eu, ev = tl.edge_wrap_flags(r[:, :, :3]); wu = bool(t['usage'][0] > 0 or eu); wv = bool(t['usage'][1] > 0 or ev)
            self.d[k] = [l[:, :, :3] for l in us.build_levels(r, wu, wv, self.up, self.s)]
        return self.d[k]

def metrics(img, texid, uv):
    out = {}
    for name, (A, B, UA, UB, TA, TB) in {'h': (img[:, :-1], img[:, 1:], uv[:, :-1], uv[:, 1:], texid[:, :-1], texid[:, 1:]),
                                          'v': (img[:-1], img[1:], uv[:-1], uv[1:], texid[:-1], texid[1:])}.items():
        d = np.abs(A - B).mean(-1); ok = (TA >= 0) & (TB >= 0)
        du = np.abs(UA - UB).max(-1)
        out[name] = (d[ok & (TA != TB)], d[ok & (TA == TB) & (du > 0.5)], d[ok & (TA == TB) & (du < 0.05)])
    cat = lambda i: np.concatenate([out['h'][i], out['v'][i]])
    return dict(boundary=float(cat(0).mean()) if len(cat(0)) else 0, tile=float(cat(1).mean()) if len(cat(1)) else 0, inside=float(cat(2).mean()), n_boundary=int(len(cat(0))), n_tile=int(len(cat(1))))

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--out', default=os.path.join(tl.BUILD, 'texpack', 'seams')); ap.add_argument('--model', default='v4')
    ap.add_argument('--strength', type=float, default=1.0); ap.add_argument('--patches', type=int, default=6); ap.add_argument('--near', type=float, default=30.0); ap.add_argument('--high', type=float, default=400.0)
    ap.add_argument('--strengths', default='', help='extra strengths for the comparison sheet, e.g. 0,0.5')
    a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
    T = tl.read_farland(); L = pa.Land(); up = us.Upscaler(a.model)
    means = np.array([t['rgba'][:, :, :3].reshape(-1, 3).mean(0) for t in T])
    spots = pick_patches(L, T, means, a.patches)
    print('patches', spots, flush=True)
    caches = {s: Cache(T, up, s) for s in sorted(set([a.strength] + [float(x) for x in a.strengths.split(',') if x]))}
    res = []; allimgs = {}
    R = 768
    for pi, (cx, cz, px, pz) in enumerate(spots):
        ch = merged(L, cx, cz, 0, 0)
        for mode, size in (('near', a.near), ('high', a.high)):
            tri, l0, l1 = pa.rasterise_patch(ch, px - size / 2, pz - size / 2, size, R)
            def pyr_orig(i): return (caches[a.strength].levels(i)[2:], 0, (T[i]['w'], T[i]['h']))
            imgs = {}
            io, tid, uv = pa.render(ch, tri, l0, l1, R, size, pyr_orig); imgs['original'] = io
            for s, c in caches.items():
                def pyr_up(i, c=c): return (c.levels(i), 2, (T[i]['w'], T[i]['h']))
                iu, _, _ = pa.render(ch, tri, l0, l1, R, size, pyr_up); imgs['%s s=%.2f' % (a.model, s)] = iu
            mo = metrics(io, tid, uv); row = dict(patch=pi, mode=mode, chunk=(cx, cz), original=mo)
            for k, im in imgs.items():
                if k == 'original': continue
                m = metrics(im, tid, uv); row[k] = m
                row[k + ' excess boundary'] = (m['boundary'] / m['inside']) / (mo['boundary'] / mo['inside']) if mo['boundary'] and m['inside'] else None
                row[k + ' excess tile'] = (m['tile'] / m['inside']) / (mo['tile'] / mo['inside']) if mo['tile'] and m['inside'] else None
            allimgs[(pi, mode)] = imgs
            res.append(row); print(json.dumps(row, default=str), flush=True)
            sheet = np.concatenate([np.clip(v, 0, 255) for v in imgs.values()], 1).astype(np.uint8)
            bd = np.zeros((R, R), bool); bd[:, :-1] |= tid[:, :-1] != tid[:, 1:]; bd[:-1] |= tid[:-1] != tid[1:]
            Image.fromarray(sheet).save(os.path.join(a.out, 'patch%d_%s.png' % (pi, mode)))
            np.save(os.path.join(a.out, 'patch%d_%s_boundary.npy' % (pi, mode)), bd)
    json.dump(res, open(os.path.join(a.out, 'metrics.json'), 'w'), indent=1, default=str)
    # one labelled sheet: rows = patches, columns = [near: original, strengths...] then [flying height: original, strengths...], 1:1 centre crops
    from PIL import ImageDraw
    C = 320; names = list(allimgs[(0, 'near')].keys()); ncol = len(names) * 2; rows = len(spots)
    sheet = Image.new('RGB', (ncol * C, rows * C + 24), (20, 20, 20)); dr = ImageDraw.Draw(sheet)
    for pi in range(rows):
        for mi, mode in enumerate(('near', 'high')):
            for ci, nm in enumerate(names):
                x = (mi * len(names) + ci) * C; im = allimgs[(pi, mode)][nm]; c0 = (R - C) // 2
                sheet.paste(Image.fromarray(np.clip(im[c0:c0 + C, c0:c0 + C], 0, 255).astype(np.uint8)), (x, 24 + pi * C))
                if pi == 0: dr.text((x + 4, 6), '%s: %s' % ('near ground %.0f m' % a.near if mode == 'near' else 'flying height %.0f m' % a.high, nm), fill=(255, 255, 255))
    sheet.save(os.path.join(a.out, 'compare_sheet.png')); print('sheet', os.path.join(a.out, 'compare_sheet.png'))
    for mode in ('near', 'high'):
        for k in [k for k in res[0] if k.endswith('excess boundary') or k.endswith('excess tile')]:
            v = [r[k] for r in res if r['mode'] == mode and r[k]]
            print('%s  %-28s mean %.3f  max %.3f' % (mode, k, np.mean(v), np.max(v)))

if __name__ == '__main__':
    main()

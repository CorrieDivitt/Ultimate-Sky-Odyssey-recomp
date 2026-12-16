"""BC7 encoder settings: PSNR and time on a sample of upscaled textures (docs/TEXPACK.md). Writes crops for an eye check under build/texpack/bc7q/.
  python -I tools/texpack/bc7_quality.py [--model lanczos] [--n 24]   (model lanczos needs no GPU)"""
import argparse, os, sys, time
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl, upscale as us, build_pack as bp
from PIL import Image

def psnr(a, b, m=None):
    d = (a.astype(np.float64) - b.astype(np.float64)) ** 2
    if m is not None: d = d[m]
    mse = d.mean(); return 99.0 if mse < 1e-9 else 10 * np.log10(255 ** 2 / mse)

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--model', default='v4'); ap.add_argument('--n', type=int, default=24); ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--out', default=os.path.join(tl.BUILD, 'texpack', 'bc7q')); a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
    srcs, lr, orr, ar = bp.collect(os.path.join(tl.ROOT, 'extracted', 'disc', 'EDAT', 'IMAGE.AIM'))
    land = [s for s in srcs if s['tag'].startswith('land')]; aimt = [s for s in srcs if s['tag'].startswith('aim')]
    rng = np.random.default_rng(5); sample = [land[i] for i in rng.choice(len(land), a.n, replace=False)]
    alpha = [s for s in aimt if s['rgba'][:, :, 3].min() < 128 and s['rgba'].shape[0] >= 64][:6]
    up = us.Upscaler(a.model); lv = {}
    for s in sample + alpha: lv[s['key']] = us.build_levels(s['rgba'], s['wrapu'], s['wrapv'], up, 1.0)
    configs = [(0, 0), (0, 16), (1, 32), (2, 32), (2, 64), (3, 64)]
    print('%d land + %d alpha textures; level 0 texels: %.2f M' % (len(sample), len(alpha), sum(lv[s['key']][0].shape[0] * lv[s['key']][0].shape[1] for s in sample + alpha) / 1e6))
    for uber, part in configs:
        for grp, name in ((sample, 'land'), (alpha, 'alpha')):
            t0 = time.time(); ps = []; pa = []; texels = 0
            for s in grp:
                l0 = np.clip(lv[s['key']][0] + 0.5, 0, 255).astype(np.uint8); h, w = l0.shape[:2]
                b = tl.bc7_encode(l0, uber, part, 0, a.threads); texels += w * h
                d = tl.bc7_decode(b, w, h); ps.append(psnr(l0[:, :, :3], d[:, :, :3])); pa.append(psnr(l0[:, :, 3], d[:, :, 3]))
            dt = time.time() - t0
            print('uber %d partitions %2d  %-5s RGB PSNR mean %.2f min %.2f  alpha PSNR mean %.2f   %.2f Mtexel/s (%d threads)' % (uber, part, name, np.mean(ps), np.min(ps), np.mean(pa), texels / 1e6 / dt, a.threads), flush=True)
    # eye check crops: source, uber1/32, uber3/64 on three textures + an alpha one
    rows = []
    for s in sample[:3] + alpha[:1]:
        l0 = np.clip(lv[s['key']][0] + 0.5, 0, 255).astype(np.uint8); h, w = l0.shape[:2]; c = (slice(h // 2 - 64, h // 2 + 64), slice(w // 2 - 64, w // 2 + 64))
        ims = [l0[c]]
        for uber, part in ((0, 0), (1, 32), (3, 64)): ims.append(tl.bc7_decode(tl.bc7_encode(l0, uber, part, 0, a.threads), w, h)[c])
        rows.append(np.concatenate([np.kron(i[:, :, :3], np.ones((3, 3, 1), np.uint8)) if False else np.repeat(np.repeat(i[:, :, :3], 3, 0), 3, 1) for i in ims], 1))
    Image.fromarray(np.concatenate(rows, 0)).save(os.path.join(a.out, 'bc7_crops.png')); print('crops (source | uber0 p0 | uber1 p32 | uber3 p64, 3x):', os.path.join(a.out, 'bc7_crops.png'))

if __name__ == '__main__':
    main()

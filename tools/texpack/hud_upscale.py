"""4x upscaling of the HUD and menu textures for tools/texpack (own code; docs/HUD_UPSCALE.md and docs/TEXPACK.md section 7).
Method = the one behind "option 2" and "option 3" of the owner's HUD art sheet (build/inv_hud/up/scripts/shapes.py: clean(), tone(), edge()), rewritten here:
  colour and alpha are upscaled apart (transparent texels first take the colour of the nearest opaque texel), by the chosen network; then
  tone(): every output pixel takes the colour error of nearby ORIGINAL texels that have ITS colour (so the original's red / blue arcs return, edges stay put, jagged steps do not come back);
  alpha: network result, tone-corrected to the original coverage, then a steeper step around one half where the edge is sharp (wide soft ramps are left alone).
Models (a setting, `--model`):
  o1  parts: the two measured dials (GAGE:703b0, GAGE:163b0) are redrawn from measured shapes and a font, every other texture = o2.            needs Arimo.ttf (OFL)
  o2  line art: Real-ESRGAN x4plus-anime (BSD-3-Clause code; weights: see docs/TEXPACK.md section 7, not shipped).
  o3  game texture: 4xTextureDAT2_otf (author says CC BY 4.0; trained on textures of a commercial game: the claim is doubtful, NOT shipped, NOT bundled).
  plain  no network: bicubic 4x (also what `PLAIN` textures get).
The weights are read from the folder given by --weights (default build/inv_hud/dl, the owner's own downloads, sha256 checked); this tool never downloads or copies them.
Photographs and maps (hudsrc.PHOTOS) take the land method (PBRify V4, CC0, strength 0.7) instead.
Needs the PyTorch venv of docs/TEXPACK.md."""
import hashlib, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.ndimage import gaussian_filter, map_coordinates
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl

WEIGHTS = {   # model -> (file, sha256 recorded in docs/HUD_UPSCALE.md)
    'o2': ('RealESRGAN_x4plus_anime_6B.pth', 'f872d837d3c90ed2e05227bed711af5671a6fd1c9f7d7e91c911a61f155e99da'),
    'o3': ('4xTextureDAT2_otf.safetensors', '5851f91a4c95d803c919dd279a9353e32b212495cf54c5fbc868eed23b9f068b'),
}
DEFAULT_WEIGHTS = os.path.join(tl.BUILD, 'inv_hud', 'dl')
PAD = 16

def resize(a, size, f=Image.BICUBIC):
    a = a.astype(np.float32); q = a if a.ndim == 3 else a[:, :, None]
    o = np.stack([np.asarray(Image.fromarray(q[:, :, c]).resize(size, f)) for c in range(q.shape[2])], 2)
    return o if a.ndim == 3 else o[:, :, 0]

def bleed(rgb, al):
    if al.min() > 0 or al.max() == 0: return rgb.astype(np.float32)
    i = ndimage.distance_transform_edt(al == 0, return_distances=False, return_indices=True); return rgb[i[0], i[1]].astype(np.float32)

def down4(o):
    return o.reshape(o.shape[0] // 4, 4, o.shape[1] // 4, 4, -1).mean((1, 3)).reshape((o.shape[0] // 4, o.shape[1] // 4) + o.shape[2:])

class Net:
    """spandrel model on the GPU, float32 (the sheet was made in float32). Falls back to tiles when the whole picture does not fit."""
    def __init__(self, model, weights_dir=DEFAULT_WEIGHTS, vram_fraction=0.38, device='cuda'):
        import torch
        from spandrel import ModelLoader
        fn, sha = WEIGHTS[model]; path = os.path.join(weights_dir, fn)
        h = hashlib.sha256(open(path, 'rb').read()).hexdigest()
        if h != sha: raise SystemExit('weights %s do not match the recorded sha256 (%s)' % (path, h))
        self.torch = torch; self.device = device
        if device == 'cuda': torch.cuda.set_per_process_memory_fraction(vram_fraction)
        self.m = ModelLoader().load_from_file(path).to(device).eval(); self.scale = self.m.scale; self.tiles = 0
    def _run(self, x):
        t = self.torch; v = t.from_numpy(np.ascontiguousarray(x) / 255.).permute(2, 0, 1)[None].float().to(self.device).clamp(0, 1)
        with t.inference_mode(): o = self.m(v).clamp(0, 1)
        return o[0].permute(1, 2, 0).cpu().numpy() * 255
    def __call__(self, x):
        """float RGB (h, w, 3) 0..255 -> (4h, 4w, 3); edge-replicated border of PAD texels (and up to a multiple of 32) so that edges are not special"""
        assert self.scale == 4
        h, w = x.shape[:2]; ph = (-(h + 2 * PAD)) % 32; pw = (-(w + 2 * PAD)) % 32
        xp = np.pad(x, ((PAD, PAD + ph), (PAD, PAD + pw), (0, 0)), 'edge')
        try: o = self._run(xp)
        except self.torch.OutOfMemoryError:
            self.torch.cuda.empty_cache(); self.tiles += 1; o = self._tiled(xp)
        return o[4 * PAD:4 * PAD + 4 * h, 4 * PAD:4 * PAD + 4 * w]
    def _tiled(self, xp, T=160, O=16):
        H, W = xp.shape[:2]; out = np.zeros((4 * H, 4 * W, 3), np.float32)
        for y in range(0, H, T):
            for x in range(0, W, T):
                y0, x0 = max(0, y - O), max(0, x - O); y1, x1 = min(H, y + T + O), min(W, x + T + O)
                o = self._run(xp[y0:y1, x0:x1]); out[4 * y:4 * min(H, y + T), 4 * x:4 * min(W, x + T)] = o[4 * (y - y0):4 * (min(H, y + T) - y0), 4 * (x - x0):4 * (min(W, x + T) - x0)]
        return out

def tone(o, src, ss=20.):
    """each output pixel takes the colour error of nearby source texels that have ITS colour (build/inv_hud/up/scripts/shapes.py)"""
    o = o.astype(np.float32); g = down4(o); d = src - g; up4 = lambda q: np.repeat(np.repeat(q, 4, 0), 4, 1)
    num = np.zeros_like(o); den = np.full(o.shape[:2] + (1,), .05, np.float32)
    for y in range(-2, 3):
        for x in range(-2, 3):
            sh = lambda q: np.pad(q, ((2, 2), (2, 2), (0, 0)), 'edge')[2 + y:2 + y + q.shape[0], 2 + x:2 + x + q.shape[1]]
            G = up4(sh(g)); w = np.exp(-((o - G) ** 2).mean(2, keepdims=True) / (2 * ss * ss) - (y * y + x * x) / 6.); num += w * up4(sh(d)); den += w
    return np.clip(o + gaussian_filter(num / den, (1, 1, 0)), 0, 255)

def edge(A, g=1.8):
    """coverage: steeper step around one half, soft glows (wide ramps) are left alone"""
    a = A / 255; gx = np.hypot(*np.gradient(a)); w = np.clip((gaussian_filter(gx, 1) - .05) / .08, 0, 1)
    return 255 * (a * (1 - w) + w * np.clip((a - .5) * g + .5, 0, 1))

def clean(a, f):
    """RGBA (h, w, 4) uint8, alpha 0..128 -> float (4h, 4w, 4), colour 0..255, alpha 0..255"""
    h, w = a.shape[:2]; al = a[:, :, 3].astype(np.float32) * 255 / 128; rgb = bleed(a[:, :, :3], a[:, :, 3])
    if al.min() == al.max(): A = np.full((h * 4, w * 4), al.flat[0], np.float32)
    else: A = edge(tone(f(np.repeat(al.clip(0, 255)[:, :, None], 3, 2)).mean(2, keepdims=True), al.clip(0, 255)[:, :, None])[:, :, 0])
    c = tone(f(rgb), rgb) if rgb.reshape(-1, 3).std(0).max() > 1 else np.broadcast_to(rgb[0, 0], (h * 4, w * 4, 3))
    return np.dstack([c, np.clip(A, 0, 255)]).astype(np.float32)

def plain4x(a):
    """no network: bicubic 4x of the (bled) colour and of the alpha"""
    h, w = a.shape[:2]; al = a[:, :, 3].astype(np.float32) * 255 / 128; rgb = bleed(a[:, :, :3], a[:, :, 3])
    return np.dstack([np.clip(resize(rgb, (w * 4, h * 4)), 0, 255), np.clip(resize(al, (w * 4, h * 4)), 0, 255)]).astype(np.float32)

# ------------------------------------------------------------------ strips that belong together
def with_context(a, joins):
    """joins = {'l': RGBA or None, 'r': ..., 't': ..., 'b': ...} neighbours that continue this texture. Returns (extended RGBA, (top, left)) with up to PAD texels of the REAL neighbour on those sides
    (the others stay as they are: the network replicates the edge there). The caller crops the 4x result with the offsets."""
    h, w = a.shape[:2]; t = l = 0
    if joins.get('l') is not None: n = joins['l'][:, -PAD:]; a = np.concatenate([n, a], 1); l = n.shape[1]
    if joins.get('r') is not None: a = np.concatenate([a, joins['r'][:, :PAD]], 1)
    if joins.get('t') is not None: n = joins['t'][-PAD:]; a = np.concatenate([n, a], 0); t = n.shape[0]
    if joins.get('b') is not None: a = np.concatenate([a, joins['b'][:PAD]], 0)
    return a, (t, l)

def upscale(a, f, joins=None):
    """clean() with the real neighbours of joined strips as context; joins: see with_context"""
    if not joins or not any(v is not None for v in joins.values()): return clean(a, f)
    h, w = a.shape[:2]; ext, (t, l) = with_context(a, joins); o = clean(ext, f)
    return np.ascontiguousarray(o[4 * t:4 * t + 4 * h, 4 * l:4 * l + 4 * w])

# ------------------------------------------------------------------ option 1: the two measured dials (build/inv_hud/up/scripts/shapes.py DIAL / dial())
DIAL = {'GAGE:703b0': dict(c=(64, 64.5), R=53, tick=[(60, 0, 38.8, 41.2, 2.8, 1)], ink=(255, 255, 255), num=[('0', 63.4, 35.9, 7.7), ('65', 41.9, 53.1, 7.7), ('5', 88.9, 53.1, 7.7)], small=[(53, 42, 75, 50), (31, 62, 49, 68), (77, 67, 98, 76)], keep=[(39, 79, 90, 92)]),
        'GAGE:163b0': dict(c=(63.5, 63.5), R=60, tick=[(60, 0, 38.6, 43.8, 1.5, -1), (8, 0, 37.8, 45.2, 2.1, -1)], ink=(8, 8, 8), num=[('0', 64.2, 33.6, 7.4), ('10', 85.1, 46.4, 7.4), ('20', 90.3, 70.3, 7.4), ('50', 37.9, 53, 7.4), ('40', 43.8, 81.6, 7.4)], small=[(53, 39, 75, 45), (31, 61, 44, 65)], keep=[(40, 85, 88, 97)])}

def dial(a, d, base, font_path):
    from PIL import ImageDraw, ImageFont
    SS = 4; hh = a.shape[0] * 4; b = base[:, :, :3]; out = b.copy(); cx, cy = d['c']; R = d['R']; nt = 2160
    rr = np.arange(0, R + .01, .125); th = np.arange(nt) * 2 * np.pi / nt; X = cx + np.outer(rr, np.sin(th)); Y = cy - np.outer(rr, np.cos(th)); X4, Y4 = X * 4 - .5, Y * 4 - .5
    P = np.stack([map_coordinates(b[:, :, c], [Y4, X4], order=1, mode='nearest') for c in range(3)], 2)
    bad = np.zeros(X.shape, bool)
    nb = [(x - len(t) * .4 * h - .8, y - h / 2 - 1, x + len(t) * .4 * h + .8, y + h / 2 + 1) for t, x, y, h in d['num']]
    for x0, y0, x1, y1 in nb + d['small'] + d['keep']: bad |= (X > x0) & (X < x1) & (Y > y0) & (Y < y1)
    P[bad] = np.nan; step = 12
    band = np.zeros(len(rr), bool)
    for n, ph, r0, r1, wd, s in d['tick']: band |= (rr > r0 - 1.2) & (rr < r1 + 1.2)
    def med(Q, W, q):
        st = np.stack([np.roll(Q, k, 1) for k in range(-W, W + 1)]); return np.nanpercentile(st, q, 0)
    G = med(P[:, ::4], int(9 / (360 / nt) / 4), 50)
    qb = 12 if d['tick'][0][5] > 0 else 90; G[band] = med(P[band][:, ::4], int(9 / (360 / nt) / 4), qb)
    for _ in range(40):
        n = np.isnan(G[:, :, 0])
        if not n.any(): break
        for k in (-4, 4):
            m = np.isnan(G[:, :, 0]) & ~np.isnan(np.roll(G, k, 1)[:, :, 0]); G[m] = np.roll(G, k, 1)[m]
    G = np.where(np.isnan(G), np.nanmedian(G, 1, keepdims=True), G)
    n = hh * SS; yy, xx = np.mgrid[0:n, 0:n].astype(np.float32); x = (xx + .5) / 16 - cx; y = (yy + .5) / 16 - cy; r = np.hypot(x, y); t = np.degrees(np.arctan2(x, -y)) % 360
    ring = np.stack([map_coordinates(np.concatenate([G[:, :, c], G[:, :1, c]], 1), [r / .125, t / 360 * G.shape[1]], order=1, mode='nearest') for c in range(3)], 2).astype(np.float32)
    for nn, ph, r0, r1, wd, s in d['tick']:
        rb = (rr > r0 + .6) & (rr < r1 - .6); v = np.nanpercentile(P[rb].reshape(-1, 3), 80 if s > 0 else 8, 0)
        st = 360 / nn; da = np.abs((t - ph + st / 2) % st - st / 2)
        m = (da * np.pi / 180 * r < wd * np.pi / 180 * (r0 + r1) / 2 / 2 if nn == 60 else da * np.pi / 180 * r < wd * .5) & (r > r0) & (r < r1); ring[m] = v
    dn = lambda q: q.reshape(hh, SS, hh, SS, -1).mean((1, 3)); ringd = dn(ring); w = dn((r < R).astype(np.float32)[:, :, None]); out = ringd * w + b * (1 - w)
    def rect(q, src, f=1.):
        nonlocal out
        m = np.zeros((hh, hh), np.float32); x0, y0, x1, y1 = [int(v * 4) for v in q]; m[y0:y1, x0:x1] = 1; m = gaussian_filter(m, f)[:, :, None]; out = out * (1 - m) + src * m
    lan = resize(bleed(a[:, :, :3], a[:, :, 3]), (hh, hh)).clip(0, 255)
    for q in d['keep']: rect(q, b)
    for q in d['small']: rect(q, lan, 2.)
    for s, x, y, h in d['num']:
        f = ImageFont.truetype(font_path, 400); f.set_variation_by_axes([700]); bb = f.getbbox(s); q = h * 16 / (bb[3] - bb[1]); f = ImageFont.truetype(font_path, 400 * q); f.set_variation_by_axes([700])
        im = Image.new('L', (n, n)); ImageDraw.Draw(im).text((x * 16, y * 16), s, font=f, fill=255, anchor='lt'); bx = im.getbbox()
        im = Image.fromarray(np.roll(np.asarray(im), (int(y * 16 - (bx[1] + bx[3]) / 2), int(x * 16 - (bx[0] + bx[2]) / 2)), (0, 1))); m = dn(np.asarray(im).astype(np.float32) / 255); out = out * (1 - m) + np.array(d['ink']) * m
    return np.dstack([out, base[:, :, 3]]).astype(np.float32)

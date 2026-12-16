"""4x texture upscaling for tools/texpack (own code; models: PBRify V4 / SPAN v4, CC0, https://github.com/Kim2091/PBRify_Remix ; loader: spandrel, MIT).
Pipeline per texture (docs/TEXPACK.md): bleed the colour of transparent texels -> pad (wrap on repeating axes, edge replicate elsewhere) -> network or Lanczos ->
crop -> low-frequency colour correction to the original -> blend with a plain Lanczos upscale by `strength` -> alpha upscaled separately."""
import hashlib, os, sys
import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl

MODEL_DIR = os.path.join(tl.BUILD, 'inv_tex', 'dl', 'pbrify')
MODELS = {   # name -> (file, sha256 recorded in docs/TEXTURE_UPSCALE.md)
    'v4': ('v4.safetensors', 'a00fa50116895a9b766aeb012edad0a14d66f3afda65539efc0f6fc28c991ba2'),
    'span': ('spanv4.pth', 'd1f1fa1af7a5ab23fcf143e75aac4951e6c52d56bf77d9ccd4d004a4831d0461'),
}
PAD = 16

def resize(a, size, f=Image.LANCZOS):
    """per-channel float resize; size = (w, h)"""
    a = a.astype(np.float32); a = a[:, :, None] if a.ndim == 2 else a
    return np.stack([np.asarray(Image.fromarray(a[:, :, c]).resize(size, f)) for c in range(a.shape[2])], 2)

def bleed(rgb, al):
    """colour of fully transparent texels := nearest opaque-ish texel, so the network and the filters never see them"""
    rgb = rgb.astype(np.float32)
    if al.max() == 0 or al.min() > 0: return rgb
    i = ndimage.distance_transform_edt(al == 0, return_distances=False, return_indices=True)
    return rgb[i[0], i[1]]

def lowfreq_fix(o, src):
    """add back the smooth difference so that the 4x box average equals the source texel again"""
    h, w = src.shape[:2]
    d = src - o.reshape(h, 4, w, 4, 3).mean((1, 3))
    return o + resize(ndimage.gaussian_filter(d, (2, 2, 0)), (w * 4, h * 4), Image.BICUBIC)

class Upscaler:
    def __init__(self, model='v4', device='cuda', vram_fraction=0.38):
        self.model = model; self.device = device; self.net = None; self.fp32_retries = 0; self.failures = 0
        if model in MODELS:
            import torch
            from spandrel import ModelLoader
            fn, sha = MODELS[model]; path = os.path.join(MODEL_DIR, fn)
            h = hashlib.sha256(open(path, 'rb').read()).hexdigest()
            if h != sha: raise SystemExit('model file %s does not match the recorded sha256 (%s)' % (path, h))
            if device == 'cuda':
                torch.cuda.set_per_process_memory_fraction(vram_fraction)   # keep VRAM well below 10 GB on a 24 GB card shared with the game
            self.torch = torch
            self.net = ModelLoader().load_from_file(path).to(device).eval()
            self.dtype = torch.bfloat16   # float16 overflows to NaN on every input of both networks (measured)
    def describe(self): return self.model

    def _run(self, x):
        torch = self.torch
        t = torch.from_numpy(np.ascontiguousarray(x) / 255.).permute(2, 0, 1)[None].float().to(self.device).clamp(0, 1)
        with torch.inference_mode(), torch.autocast('cuda', self.dtype, enabled=self.device == 'cuda'):
            o = self.net(t)
        o = o[0].float().permute(1, 2, 0).cpu().numpy() * 255
        if not np.isfinite(o).all():   # half precision overflowed on this input: redo in float32
            self.fp32_retries += 1
            with torch.inference_mode():
                o = self.net(t)[0].float().permute(1, 2, 0).cpu().numpy() * 255
            if not np.isfinite(o).all(): self.failures += 1; return None
        return o

    def rgb4x(self, rgb, wrapu, wrapv, strength=1.0):
        """rgb float (h, w, 3) 0..255 (bled) -> (4h, 4w, 3) float, colour corrected, blended with plain Lanczos"""
        h, w = rgb.shape[:2]
        plain = resize(rgb, (w * 4, h * 4))
        if self.net is None or min(h, w) < 8 or strength <= 0:
            out = plain
            if self.model == 'lanczos' and strength > 0:   # the AI-free "model": Lanczos plus a mild unsharp mask, scaled by strength
                out = plain + 0.5 * strength * (plain - ndimage.gaussian_filter(plain, (1.5, 1.5, 0)))
            return np.clip(lowfreq_fix(out, rgb), 0, 255)
        P = PAD
        pad = ((P, P + (-(h + 2 * P)) % 32), (P, P + (-(w + 2 * P)) % 32), (0, 0))   # network input a multiple of 32
        def padax(a, ax, wrap):
            pw = [(0, 0)] * 3; pw[ax] = pad[ax]; return np.pad(a, pw, 'wrap' if wrap else 'edge')
        x = padax(padax(rgb, 0, wrapv), 1, wrapu)
        o = self._run(x)
        if o is None: return np.clip(lowfreq_fix(plain, rgb), 0, 255)   # network failed: plain upscale (counted in self.failures)
        o = o[4 * P:4 * P + 4 * h, 4 * P:4 * P + 4 * w]
        o = np.clip(lowfreq_fix(o, rgb), 0, 255)
        if strength < 1: o = plain + strength * (o - plain)
        return np.clip(o, 0, 255)

def alpha4x(al):
    """alpha 0..128 (h, w) -> (4h, 4w) 0..128; cut-out masks (only 0 and 128) get a steepened edge so they stay crisp, graded alpha stays smooth"""
    h, w = al.shape
    a = resize(al, (w * 4, h * 4), Image.BICUBIC)[:, :, 0] / 128.0
    if set(np.unique(al).tolist()) <= {0, 128}:
        a = np.clip((a - 0.5) * 3.0 + 0.5, 0, 1)
    return np.clip(a, 0, 1) * 128.0

def build_levels(rgba, wrapu, wrapv, up, strength):
    """-> list of float RGBA (0..255 colour, alpha scaled to 0..255) per mip level: [4x, 2x, 1x original, 1/2, ...] down to 1x1.
    Level 1 is the 4x box-filtered; levels >= 2 come from the ORIGINAL texture (docs/TEXTURE_UPSCALE.md section 4: the far view stays as it was)."""
    h, w = rgba.shape[:2]
    al = rgba[:, :, 3].astype(np.float32); rgb = bleed(rgba[:, :, :3], al)
    has_a = not (al.min() == al.max() == 128)
    big = up.rgb4x(rgb, wrapu, wrapv, strength)
    A4 = alpha4x(al) if has_a else np.full((h * 4, w * 4), 128.0, np.float32)
    def pack(c, a): return np.concatenate([c, (a * 255.0 / 128.0)[:, :, None]], 2).astype(np.float32)
    levels = [pack(big, A4)]
    # level 1: box of level 0 (colour weighted by alpha when the texture has alpha)
    def down(c, a):
        if has_a:
            wgt = a[:, :, None] + 1e-3; c2 = tl.box_down(c * wgt) / tl.box_down(wgt); return c2, tl.box_down(a[:, :, None])[:, :, 0]
        c2 = tl.box_down(c); return c2, np.full(c2.shape[:2], 128.0, np.float32)
    c, a = big, A4
    c, a = down(c, a); levels.append(pack(c, a))
    c, a = rgb, al
    levels.append(pack(c, a))
    while c.shape[0] > 1 or c.shape[1] > 1:
        c, a = down(c, a); levels.append(pack(c, a))
    return levels

def encode_levels(levels, uber=1, max_part=32, threads=8):
    return [tl.bc7_encode(np.clip(l + 0.5, 0, 255).astype(np.uint8), uber, max_part, 0, threads) for l in levels]

"""Offline terrain patch renderer for tools/texpack: real land chunks of build/farland/farland.bin, top-down, textured with the group's texture and wrap mode,
trilinear over a mip pyramid chosen per pixel. Used to compare original and upscaled textures (seams between different textures, look at flying height / near the ground).
Own code; reuses the triangle rasteriser of tools/farland/build_farland.py."""
import os, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl
import build_farland as bf

VDT = np.dtype([('p', '<f4', 3), ('uv', '<f4', 2), ('c', 'u1', 4), ('n', 'i1', 4)])

class Land:
    def __init__(self, path=os.path.join(tl.BUILD, 'farland', 'farland.bin')):
        self.path = path; f = open(path, 'rb'); H = f.read(32)
        self.nch, self.ntex = struct.unpack_from('<II', H, 8)
        f.seek(32 + 16 * self.ntex); self.dir = f.read(104 * self.nch); self.mm = np.memmap(path, np.uint8, 'r')
        self.index = {}
        for c in range(self.nch):
            x, z = struct.unpack_from('<HH', self.dir, 104 * c); self.index[(x, z)] = c
    def chunk(self, x, z):
        """-> dict(pos (T,3,3), uv (T,3,2), col (T,3,3), tex (T,), wrap (T,2) bool clamp flags)"""
        e = self.dir[104 * self.index[(x, z)]:][:104]
        nv, ni, vo, io = struct.unpack_from('<IIQQ', e, 20); ng, go = struct.unpack_from('<IQ', e, 92)
        V = np.frombuffer(self.mm, VDT, nv, vo); I = np.frombuffer(self.mm, '<u4', ni, io).astype(np.int64)
        tex = np.full(ni // 3, -1, np.int64); wrap = np.zeros((ni // 3, 2), bool)
        for k in range(ng):
            t, wr, first, cnt = struct.unpack_from('<IIII', self.mm[go + 20 * k:go + 20 * k + 16].tobytes())
            sl = slice(first // 3, (first + cnt) // 3)
            tex[sl] = -1 if t == 0xFFFFFFFF else t; wrap[sl, 0] = wr & 1; wrap[sl, 1] = (wr >> 1) & 1
        T = I.reshape(-1, 3)
        return dict(pos=V['p'][T].astype(np.float64), uv=V['uv'][T].astype(np.float64), col=V['c'][T][:, :, :3].astype(np.float64), tex=tex, clamp=wrap)

def sample_level(img, u, v, cu, cv):
    """bilinear, texel-centre convention; cu / cv = clamp (True) or repeat. img (h, w, c) float"""
    h, w = img.shape[:2]
    x = u * w - 0.5; y = v * h - 0.5; x0 = np.floor(x).astype(np.int64); y0 = np.floor(y).astype(np.int64); fx = (x - x0)[:, None]; fy = (y - y0)[:, None]
    def ix(i): return np.where(cu, np.clip(i, 0, w - 1), i % w)
    def iy(j): return np.where(cv, np.clip(j, 0, h - 1), j % h)
    xa, xb, ya, yb = ix(x0), ix(x0 + 1), iy(y0), iy(y0 + 1)
    return (img[ya, xa] * (1 - fx) + img[ya, xb] * fx) * (1 - fy) + (img[yb, xa] * (1 - fx) + img[yb, xb] * fx) * fy

def sample_pyr(pyr, u, v, lod, cu, cv):
    """pyr: list of (h, w, c) arrays, level 0 finest; lod float per pixel (<0 = magnification)"""
    n = len(pyr); lod = np.clip(lod, 0, n - 1); l0 = np.minimum(np.floor(lod).astype(np.int64), n - 1); fr = (lod - l0)[:, None]
    out = np.zeros((len(u), pyr[0].shape[2]))
    for l in np.unique(l0):
        m = l0 == l
        a = sample_level(pyr[l], u[m], v[m], cu[m], cv[m])
        if l + 1 < n:
            b = sample_level(pyr[l + 1], u[m], v[m], cu[m], cv[m]); a = a * (1 - fr[m]) + b * fr[m]
        out[m] = a
    return out

def rasterise_patch(ch, x0, z0, size, R):
    """-> per pixel: triangle (-1 none), barycentric l0, l1 ; pixel size = size / R metres"""
    s = R / size
    return bf.rasterise((ch['pos'][:, :, 0] - x0) * s, (ch['pos'][:, :, 2] - z0) * s, ch['pos'][:, :, 1], R)   # flat arrays of R*R

def render(ch, tri, l0, l1, R, size, pyr_of, lod_bias=0.0):
    """pyr_of(tex index) -> (pyramid list, shift) ; returns (R, R, 3) float and tex id image (R, R)"""
    img = np.zeros((R * R, 3)); texid = np.full(R * R, -1, np.int64); uvimg = np.zeros((R * R, 2))
    ok = np.nonzero(tri >= 0)[0]; t = tri[ok]; a = l0[ok][:, None]; b = l1[ok][:, None]; c = 1 - a - b
    uv = a * ch['uv'][t, 0] + b * ch['uv'][t, 1] + c * ch['uv'][t, 2]
    col = (a * ch['col'][t, 0] + b * ch['col'][t, 1] + c * ch['col'][t, 2]) / 128.0
    tx = ch['tex'][t]; texid[ok] = tx
    # texel footprint per triangle: sqrt(uv area / screen area) in level-0 ORIGINAL texels
    p = ch['pos'][:, :, [0, 2]]; sa = np.abs((p[:, 1, 0] - p[:, 0, 0]) * (p[:, 2, 1] - p[:, 0, 1]) - (p[:, 2, 0] - p[:, 0, 0]) * (p[:, 1, 1] - p[:, 0, 1])) / 2
    q = ch['uv']; ua = np.abs((q[:, 1, 0] - q[:, 0, 0]) * (q[:, 2, 1] - q[:, 0, 1]) - (q[:, 2, 0] - q[:, 0, 0]) * (q[:, 1, 1] - q[:, 0, 1])) / 2
    for ti in np.unique(tx):
        m = tx == ti
        if ti < 0: img[ok[m]] = 128 * col[m]; continue
        pyr, shift, wh = pyr_of(int(ti))
        sel = t[m]; px_m2 = (size / R) ** 2
        fp = np.sqrt(ua[sel] * wh[0] * wh[1] / np.maximum(sa[sel] / px_m2, 1e-9))     # original texels per pixel edge
        lod = np.log2(np.maximum(fp, 1e-6)) + shift + lod_bias
        cu = ch['clamp'][sel, 0]; cv = ch['clamp'][sel, 1]
        img[ok[m]] = sample_pyr(pyr, uv[m, 0], uv[m, 1], lod, cu, cv)[:, :3] * col[m]
        uvimg[ok[m]] = uv[m]
    return np.clip(img.reshape(R, R, 3), 0, 255), texid.reshape(R, R), uvimg.reshape(R, R, 2)

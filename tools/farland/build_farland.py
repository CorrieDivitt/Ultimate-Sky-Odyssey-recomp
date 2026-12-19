"""Sky Odyssey far land builder v2: SO.MPD land chunks ('CXL') -> build/farland/farland.bin (git-ignored; derived from the owner's disc image).

usage: python -I tools/farland/build_farland.py [--mpd extracted/disc/SO.MPD] [--out build/farland/farland.bin] [--only x,z ...] [--jobs N]
(numpy is needed: run without -I if numpy lives in the user site.)

Decoder: copied from build/inv_decode/cxl.py (own code; format in docs/CHUNK_DECODE.md), vectorised with numpy.
GS memory layout tables (g_off32 / g_off8 / g_off4, page_address, CLUT swizzle) are ported from
external/ps2-native-recomp/runtime/src/gs/gs.cpp (MIT, Copyright (c) 2026 Samir Nuri, exoteric33).

What the file holds (docs/FAR_TEX.md):
  * every distinct terrain texture (decoded PSMT8 / PSMT4 / PSMCT32 + CLUT -> RGBA8, alpha 0..128 as the PS2 stores it), deduplicated by content (1.7k of 14k references);
  * per chunk three LODs. L0 = every decoded triangle with its exact UVs, chunk NORMAL and BASE colour (the lighting is done at run time by the renderer:
    rgb = floor(B * (sum_k C_k max(0, n.L_k) + A)), CHUNK_DECODE.md "Colours, exact"), triangles sorted into draw groups (texture, wrap, tint);
    L1 / L2 = vertex clustering on a 2.5D grid with averaged normals, a baked mean albedo (B x mean texture / 128) per vertex and uv = chunk xz / 4000 into the chunk's albedo map;
  * per chunk an albedo map ALB x ALB RGB (top-down render of the full-detail textured mesh, no lighting, stored as min(255, albedo / 1.5)).
Triangles whose texture index is not decoded (op 0x6f, CHUNK_DECODE.md) and untextured ones are drawn untextured, tinted by the chunk's mean texture colour.

File (little endian):
  header (32 B): 'SKFL', u32 version(2), u32 nchunks, u32 ntex, u32 ALB, u32 x3 reserved
  texture table (ntex x 16 B): u16 w, u16 h, u32 reserved, u64 offset (RGBA8, w*h*4 bytes)
  chunk directory (nchunks x 104 B): u16 x, u16 z, f32 ymin, f32 ymax, u64 albedo offset (ALB*ALB*3 bytes, RGB),
      3 x { u32 nverts, u32 nidx, u64 voff, u64 ioff }, u32 ngroups, u64 group offset
  vertex (28 B): f32 x, y, z (chunk local metres, y negative = up), f32 u, v, u8 r, g, b, a (B colour 0..255, 128 = 1.0; a = 128), s8 nx, ny, nz, 0 (/127)
  index: u32 (triangle list, per LOD, relative to the LOD's first vertex)
  group (20 B, L0 only, in index order): u32 texture (0xFFFFFFFF = none), u32 wrap (bit0 clamp u, bit1 clamp v), u32 first index, u32 index count, u8 tint r, g, b, 0 (mean texture colour; version 3 file: the 4th byte is 1 on the group of the 'odd' triangles = texture index >= 328, I56)
"""
import argparse, os, struct, sys, time
import numpy as np
from multiprocessing import Pool
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # the project folder

GRID = (0, 20, 8)            # cells per side at L1 / L2 (4000 / GRID metres)
SKIRT = (12.0, 60.0, 220.0)  # skirt depth in metres per level
YBIAS = (0.0, 0.0, 0.25)     # rep y = (1-b)*mean + b*min (min y = highest point)
EPS = 0.02

# ---------------------------------------------------------------------------------------------- GS memory tables (port of gs.cpp build_tables)
kBlock32 = [[0, 1, 4, 5, 16, 17, 20, 21], [2, 3, 6, 7, 18, 19, 22, 23], [8, 9, 12, 13, 24, 25, 28, 29], [10, 11, 14, 15, 26, 27, 30, 31]]
kColumn32 = [[0, 1, 4, 5, 8, 9, 12, 13], [2, 3, 6, 7, 10, 11, 14, 15]]
kBlock16 = [[0, 2, 8, 10], [1, 3, 9, 11], [4, 6, 12, 14], [5, 7, 13, 15], [16, 18, 24, 26], [17, 19, 25, 27], [20, 22, 28, 30], [21, 23, 29, 31]]
kColumnWord = [[[0, 1, 4, 5, 8, 9, 12, 13], [2, 3, 6, 7, 10, 11, 14, 15]], [[8, 9, 12, 13, 0, 1, 4, 5], [10, 11, 14, 15, 2, 3, 6, 7]]]
OFF32 = np.zeros((32, 64), np.int64); OFF8 = np.zeros((64, 128), np.int64); OFF4 = np.zeros((128, 128), np.int64)
for y in range(32):
    for x in range(64):
        OFF32[y, x] = kBlock32[y // 8][x // 8] * 256 + ((y & 7) // 2) * 64 + kColumn32[y & 1][x & 7] * 4
for y in range(64):
    for x in range(128):
        block = kBlock32[(y // 16) & 3][(x // 16) & 7]; wx = x % 16; wy = y % 16; column = wy // 4; wy %= 4
        table = (wy & 2) >> 1; byte = ((wx & 8) >> 2) + ((wy & 2) >> 1); table ^= (y // 4) & 1
        OFF8[y, x] = block * 256 + column * 64 + kColumnWord[table][wy & 1][wx & 7] * 4 + byte
for y in range(128):
    for x in range(128):
        block = kBlock16[(y // 16) & 7][(x // 32) & 3]; wx = x % 32; wy = y % 16; column = wy // 4; wy %= 4
        shift = (wx & 0x18) + ((wy & 2) << 1); nibble = shift // 4; table = (wy & 2) >> 1; table ^= column & 1
        OFF4[y, x] = (column * 64 + block * 256 + kColumnWord[table][wy & 1][wx & 7] * 4) * 2 + nibble
MEM = 4 << 20

def page_address(bp, bw, x, y, pw, ph):
    per_row = max(1, bw * 64 // pw)
    return bp * 256 + ((x // pw) + (y // ph) * per_row) * 8192

def byte_addr(psm, bp, bw, x, y):
    """x, y numpy int arrays -> byte address (psm 0 CT32, 0x13 T8, 0x14 T4: for T4 the value is a NIBBLE address)"""
    if psm == 0:
        return (page_address(bp, bw, x, y, 64, 32) + OFF32[y & 31, x & 63]) % MEM
    if psm == 0x13:
        return (page_address(bp, bw, x, y, 128, 64) + OFF8[y & 63, x & 127]) % MEM
    if psm == 0x14:
        return (page_address(bp, bw, x, y, 128, 128) * 2 + OFF4[y & 127, x & 127]) % (MEM * 2)
    raise ValueError('psm %#x' % psm)

def run_gs_upload(d, a, b, stats):
    """Replay the chunk's texture GIF upload (host -> local transfers) into a fresh 4 MB GS memory."""
    mem = np.zeros(MEM, np.uint8)
    q = a; bitblt = trxpos = trxreg = 0
    while q + 16 <= b:
        lo, hi = struct.unpack_from('<QQ', d, q); q += 16
        nloop = lo & 0x7FFF; flg = (lo >> 58) & 3; nreg = ((lo >> 60) & 0xF) or 16
        if flg == 0:
            for _ in range(nloop * nreg):
                data, reg = struct.unpack_from('<QQ', d, q); q += 16; reg &= 0xFF
                if reg == 0x50: bitblt = data
                elif reg == 0x51: trxpos = data
                elif reg == 0x52: trxreg = data
        elif flg == 2:
            n = nloop * 16
            dbp = (bitblt >> 32) & 0x3FFF; dbw = (bitblt >> 48) & 0x3F; dpsm = (bitblt >> 56) & 0x3F
            dsax = (trxpos >> 32) & 0x7FF; dsay = (trxpos >> 48) & 0x7FF
            rrw = trxreg & 0xFFF; rrh = (trxreg >> 32) & 0xFFF
            stats[dpsm] = stats.get(dpsm, 0) + 1
            raw = np.frombuffer(d, np.uint8, n, q); q += n
            if rrw and rrh and dpsm in (0, 0x13, 0x14):
                ys, xs = np.divmod(np.arange(rrw * rrh), rrw); xs = xs + dsax; ys = ys + dsay
                if dpsm == 0:
                    k = min(rrw * rrh, n // 4)
                    ad = byte_addr(0, dbp, dbw, xs[:k], ys[:k])
                    px = np.frombuffer(raw.tobytes(), '<u4', k)
                    m32 = mem.view('<u4'); m32[ad // 4] = px
                elif dpsm == 0x13:
                    k = min(rrw * rrh, n)
                    mem[byte_addr(0x13, dbp, dbw, xs[:k], ys[:k])] = raw[:k]
                else:
                    k = min(rrw * rrh, n * 2)
                    na = byte_addr(0x14, dbp, dbw, xs[:k], ys[:k])
                    nib = np.empty(n * 2, np.uint8); nib[0::2] = raw & 15; nib[1::2] = raw >> 4
                    nib = nib[:k]
                    lo_m = (na & 1) == 0
                    ba = na >> 1
                    mem[ba[lo_m]] = (mem[ba[lo_m]] & 0xF0) | nib[lo_m]
                    mem[ba[~lo_m]] = (mem[ba[~lo_m]] & 0x0F) | (nib[~lo_m] << 4)
        else:
            q += nloop * 16
    return mem


ALB = 256        # albedo map resolution (texels per chunk side); rendered at ALB * SS and box-filtered
SS = 4
ALB_SCALE = 1.5  # stored = min(255, albedo / ALB_SCALE)
NO_TEX = 0xFFFFFFFF

def decode_tex(mem, tex0):
    """-> (w, h, RGBA u32 array) or None (texture formats this builder does not decode)"""
    tbp = tex0 & 0x3FFF; tbw = (tex0 >> 14) & 0x3F; psm = (tex0 >> 20) & 0x3F; tw = 1 << ((tex0 >> 26) & 15); th = 1 << ((tex0 >> 30) & 15)
    cbp = (tex0 >> 37) & 0x3FFF; cpsm = (tex0 >> 51) & 15; csm = (tex0 >> 55) & 1
    ys, xs = np.divmod(np.arange(tw * th), tw)
    if psm == 0:
        return tw, th, mem.view('<u4')[byte_addr(0, tbp, tbw or 1, xs, ys) // 4].copy()
    if psm in (0x13, 0x14):
        if csm or cpsm != 0:
            return None
        if psm == 0x13:
            idx = mem[byte_addr(0x13, tbp, tbw or 1, xs, ys)].astype(np.int64)
            ent = np.arange(256); j = (ent & ~0x18) | ((ent & 8) << 1) | ((ent & 16) >> 1)
            clut = mem.view('<u4')[byte_addr(0, cbp, 1, j & 15, j >> 4) // 4]
        else:
            na = byte_addr(0x14, tbp, tbw or 1, xs, ys)
            b = mem[na >> 1]
            idx = np.where((na & 1) == 0, b & 15, b >> 4).astype(np.int64)
            ent = np.arange(16)
            clut = mem.view('<u4')[byte_addr(0, cbp, 1, ent & 7, ent >> 3) // 4]
        return tw, th, clut[idx]
    return None

def decode(d):
    h = struct.unpack_from('<10I', d, 0x8000)
    up0, P, N, T, C, U = h[4], h[5], h[6], h[7], h[8], h[9]
    bnd = sorted(set(list(h[5:10]) + [0x8000]))
    ext = lambda p: bnd[bnd.index(p) + 1] - p   # arrays are consecutive: an array ends where the next one starts
    Pv = np.frombuffer(d, '<f4', ext(P) // 4, P).reshape(-1, 4)[:, :3]
    Nv = np.frombuffer(d, '<f4', ext(N) // 4, N).reshape(-1, 4)[:, :3]
    Cv = np.frombuffer(d, '<f4', ext(C) // 4, C).reshape(-1, 4)[:, :3]
    Tw = np.frombuffer(d, '<u8', ext(T) // 8, T).reshape(-1, 2)
    Uv = np.frombuffer(d, '<f4', (len(d) - U) // 8 * 2, U).reshape(-1, 2)   # the UV array is the last one: it runs to the end of the chunk data
    pi_l, ni_l, ci_l, ti_l, ui_l = [], [], [], [], []
    for row in range(8):
        for col in range(8):
            p = struct.unpack_from('<I', d, 0x8100 + row * 32 + col * 4)[0]
            if not p: continue
            while True:
                op, cnt = struct.unpack_from('<HH', d, p); p += 4
                if cnt == 0: break
                op &= 15
                nv = 4 if op & 8 else 3; tx = op & 1; sn = op & 2; sc = op & 4
                n = nv + (nv if sn else 1) + (nv if sc else 1) + ((1 + nv) if tx else 0)
                W = np.frombuffer(d, '<u2', cnt * n, p).reshape(cnt, n); p += 2 * n * cnt
                k = 0
                pi = W[:, k:k + nv]; k += nv
                if sn: ni = W[:, k:k + nv]; k += nv
                else: ni = np.repeat(W[:, k:k + 1], nv, 1); k += 1
                if sc: ci = W[:, k:k + nv]; k += nv
                else: ci = np.repeat(W[:, k:k + 1], nv, 1); k += 1
                if tx: ti = W[:, k].astype(np.int64); ui = W[:, k + 1:k + 1 + nv]
                else: ti = np.full(cnt, -1, np.int64); ui = np.zeros((cnt, nv), np.uint16)
                sels = [[0, 1, 2], [0, 2, 3]] if nv == 4 else [[0, 1, 2]]
                for s in sels:
                    pi_l.append(pi[:, s]); ni_l.append(ni[:, s]); ci_l.append(ci[:, s]); ui_l.append(ui[:, s]); ti_l.append(ti)
    cat = lambda l: np.concatenate(l).astype(np.int64)
    return Pv, Nv, Cv, Tw[:, 0], Tw[:, 1], Uv, cat(pi_l), cat(ni_l), cat(ci_l), np.concatenate(ti_l), cat(ui_l), up0, P

def chunk_textures(d, Tv, ti, up0, P):
    """decode the textures a chunk uses: {entry index: (w, h, rgba u32 array)}"""
    out = {}
    if P <= up0: return out
    mem = run_gs_upload(d, up0, P, {})
    used = np.unique(ti[(ti >= 0) & (ti < len(Tv))])
    for i in used:
        r = decode_tex(mem, int(Tv[i]))
        if r is not None: out[int(i)] = r
    return out

# ---------------------------------------------------------------------------------------------- pass 1: textures
def scan_chunk(a):
    x, z, d = a
    Pv, Nv, Cv, Tv, Tc, Uv, pi, ni, ci, ti, ui, up0, P = decode(d)
    import hashlib
    res = {}
    for i, (w, h, px) in chunk_textures(d, Tv, ti, up0, P).items():
        b = px.astype('<u4').tobytes()
        res[i] = (hashlib.md5(b + struct.pack('<HH', w, h)).digest(), w, h, b)
    return x, z, len(Tv), res

# ---------------------------------------------------------------------------------------------- LOD building
def merge_vertices(key_cols):
    """unique corner keys (uint64 per corner) -> (first-corner index per unique vertex, inverse)"""
    u, first, inv = np.unique(key_cols, return_index=True, return_inverse=True)
    return first, inv

def border_code(xyz):
    """per vertex: bit0 x==0, bit1 x==4000, bit2 z==0, bit3 z==4000"""
    return ((xyz[:, 0] < EPS).astype(np.int64) | ((xyz[:, 0] > 4000 - EPS).astype(np.int64) << 1) |
            ((xyz[:, 2] < EPS).astype(np.int64) << 2) | ((xyz[:, 2] > 4000 - EPS).astype(np.int64) << 3))

def cluster(vpos, vattr, tris, grid, ybias):
    """vattr (n, 6): albedo rgb, normal xyz (averaged, normalised afterwards)"""
    cell = 4000.0 / grid
    bc = border_code(vpos)
    cx = np.minimum((vpos[:, 0] / cell).astype(np.int64), grid - 1); cz = np.minimum((vpos[:, 2] / cell).astype(np.int64), grid - 1)
    kx = np.where(bc & 3, -1 - (bc & 3), cx); kz = np.where(bc & 12, -1 - ((bc & 12) >> 2), cz)
    key = (kx + 8) * 4096 + (kz + 8)
    u, inv = np.unique(key, return_inverse=True)
    n = len(u)
    cnt = np.bincount(inv, minlength=n).astype(np.float64)
    pos = np.zeros((n, 3))
    for c in range(3): pos[:, c] = np.bincount(inv, vpos[:, c].astype(np.float64), minlength=n) / cnt
    ymin = np.full(n, 1e30); np.minimum.at(ymin, inv, vpos[:, 1])
    pos[:, 1] = (1 - ybias) * pos[:, 1] + ybias * ymin
    att = np.zeros((n, 6))
    for c in range(6): att[:, c] = np.bincount(inv, vattr[:, c].astype(np.float64), minlength=n) / cnt
    nl = np.sqrt((att[:, 3:] ** 2).sum(1))
    att[:, 3:] = np.where(nl[:, None] > 1e-6, att[:, 3:] / np.maximum(nl, 1e-6)[:, None], np.array([0.0, -1.0, 0.0]))
    kb = np.zeros(n, np.int64); np.maximum.at(kb, inv, bc)
    for bit, axis, val in ((1, 0, 0.0), (2, 0, 4000.0), (4, 2, 0.0), (8, 2, 4000.0)):
        m = (kb & bit) != 0
        pos[m, axis] = val
    t = inv[tris]
    ok = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])
    t = t[ok]
    s = np.sort(t, axis=1)
    _, first = np.unique(s[:, 0] * (n * n) + s[:, 1] * n + s[:, 2], return_index=True)
    t = t[np.sort(first)]
    return pos.astype(np.float32), att, t

def add_skirts(vpos, tris, depth, want_side=False):
    """downward flaps on edges used by one triangle whose both ends lie on the same chunk border. -> (vertex source index per new vertex, new triangles, owner triangle of each)
    want_side (the ring file, B55): also the chunk side of every new triangle, 0 x==0, 1 x==4000, 2 z==0, 3 z==4000 (the lowest border bit both ends share)"""
    z3 = np.zeros((0, 3), np.int64)
    if len(tris) == 0: return (np.zeros(0, np.int64), z3, np.zeros(0, np.int64)) + ((np.zeros(0, np.int64),) if want_side else ())
    e = np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]])
    own = np.concatenate([np.arange(len(tris))] * 3)
    es = np.sort(e, axis=1)
    nv = len(vpos)
    k = es[:, 0] * nv + es[:, 1]
    u, inv, cnt = np.unique(k, return_inverse=True, return_counts=True)
    single = cnt[inv] == 1
    e = e[single]; own = own[single]
    if len(e) == 0: return (np.zeros(0, np.int64), z3, np.zeros(0, np.int64)) + ((np.zeros(0, np.int64),) if want_side else ())
    bc = border_code(vpos)
    ok = (bc[e[:, 0]] & bc[e[:, 1]]) != 0
    e = e[ok]; own = own[ok]
    if len(e) == 0: return (np.zeros(0, np.int64), z3, np.zeros(0, np.int64)) + ((np.zeros(0, np.int64),) if want_side else ())
    common = bc[e[:, 0]] & bc[e[:, 1]]
    side = np.where(common & 1, 0, np.where(common & 2, 1, np.where(common & 4, 2, 3)))
    used = np.unique(e)
    remap = np.full(nv, -1, np.int64); remap[used] = nv + np.arange(len(used))
    a, b = e[:, 0], e[:, 1]
    a2, b2 = remap[a], remap[b]
    sk = np.concatenate([np.stack([a, b, b2], 1), np.stack([a, b2, a2], 1)])
    if want_side: return used, sk, np.concatenate([own, own]), np.concatenate([side, side])
    return used, sk, np.concatenate([own, own])

# ---------------------------------------------------------------------------------------------- albedo map (top-down render of the textured L0 mesh)
def rasterise(tx, tz, ty, R):
    """tx, tz (T,3) pixel coordinates (pixel i centre = i + 0.5), ty (T,3) height (small = high). -> best triangle per pixel (R*R, -1 = none), barycentrics l0, l1"""
    T = len(tx)
    best_y = np.full(R * R, np.inf); best_t = np.full(R * R, -1, np.int64); best_l0 = np.zeros(R * R); best_l1 = np.zeros(R * R)
    ix0 = np.maximum(np.ceil(tx.min(1) - 0.5), 0).astype(np.int64); ix1 = np.minimum(np.floor(tx.max(1) - 0.5), R - 1).astype(np.int64)
    iz0 = np.maximum(np.ceil(tz.min(1) - 0.5), 0).astype(np.int64); iz1 = np.minimum(np.floor(tz.max(1) - 0.5), R - 1).astype(np.int64)
    wid = np.maximum(ix1 - ix0 + 1, 0); hei = np.maximum(iz1 - iz0 + 1, 0)
    cnt = wid * hei
    x0, x1, x2 = tx[:, 0], tx[:, 1], tx[:, 2]; z0, z1, z2 = tz[:, 0], tz[:, 1], tz[:, 2]
    det = (z1 - z2) * (x0 - x2) + (x2 - x1) * (z0 - z2)
    good = (cnt > 0) & (np.abs(det) > 1e-9)
    idx = np.nonzero(good)[0]
    cs = np.cumsum(cnt[idx])
    start = 0
    LIM = 200_000   # B88: 3M -> 200k pixels per batch: byte-identical output (checked on all 1400 chunks), about 15% faster (less memory traffic)
    while start < len(idx):
        base = cs[start - 1] if start else 0
        end = int(np.searchsorted(cs, base + LIM, side='right'))
        end = max(end, start + 1)
        sub = idx[start:end]
        c = cnt[sub]
        tot = int(c.sum())
        tr = np.repeat(sub, c)
        loc = np.arange(tot) - np.repeat(np.cumsum(c) - c, c)
        w = wid[tr]
        px = ix0[tr] + loc % w; pz = iz0[tr] + loc // w
        cx = px + 0.5; cz = pz + 0.5
        dt = det[tr]
        l0 = ((z1[tr] - z2[tr]) * (cx - x2[tr]) + (x2[tr] - x1[tr]) * (cz - z2[tr])) / dt
        l1 = ((z2[tr] - z0[tr]) * (cx - x2[tr]) + (x0[tr] - x2[tr]) * (cz - z2[tr])) / dt
        l2 = 1.0 - l0 - l1
        ins = (l0 >= -1e-7) & (l1 >= -1e-7) & (l2 >= -1e-7)
        tr = tr[ins]; l0 = l0[ins]; l1 = l1[ins]; l2 = l2[ins]; pix = (pz[ins] * R + px[ins])
        y = l0 * ty[tr, 0] + l1 * ty[tr, 1] + l2 * ty[tr, 2]
        o = np.lexsort((y, pix))
        pix = pix[o]; tr = tr[o]; y = y[o]; l0 = l0[o]; l1 = l1[o]
        first = np.ones(len(pix), bool); first[1:] = pix[1:] != pix[:-1]
        pix = pix[first]; tr = tr[first]; y = y[first]; l0 = l0[first]; l1 = l1[first]
        better = y < best_y[pix]
        pix = pix[better]
        best_y[pix] = y[better]; best_t[pix] = tr[better]; best_l0[pix] = l0[better]; best_l1[pix] = l1[better]
        start = end
    return best_t, best_l0, best_l1

def bake_albedo(pos, uvc, bcol, tex_id, wrapc, tint, texmem, texoff, texw, texh):
    """pos (T,3,3), uvc (T,3,2), bcol (T,3,3) base colours, tex_id (T,) (-1 = none), wrapc (T,2) 1 = clamp, tint (T,3) mean colour for untextured. -> (ALB, ALB, 3) uint8"""
    R = ALB * SS
    s = R / 4000.0
    bt, l0, l1 = rasterise(pos[:, :, 0] * s, pos[:, :, 2] * s, pos[:, :, 1], R)
    cov = np.nonzero(bt >= 0)[0]
    t = bt[cov]; a = l0[cov][:, None]; b = l1[cov][:, None]; c = 1.0 - a - b
    B = a * bcol[t, 0] + b * bcol[t, 1] + c * bcol[t, 2]
    rgb = np.zeros((len(cov), 3)); wt = np.ones(len(cov))
    tid = tex_id[t]
    m = tid >= 0
    if m.any():
        uvp = a[m] * uvc[t[m], 0] + b[m] * uvc[t[m], 1] + c[m] * uvc[t[m], 2]
        ti_ = tid[m]
        w = texw[ti_]; h = texh[ti_]
        ixf = np.floor(uvp[:, 0] * w).astype(np.int64); iyf = np.floor(uvp[:, 1] * h).astype(np.int64)
        cu = wrapc[t[m], 0] == 1; cv = wrapc[t[m], 1] == 1
        ix = np.where(cu, np.clip(ixf, 0, w - 1), ixf % w); iy = np.where(cv, np.clip(iyf, 0, h - 1), iyf % h)
        px = texmem[texoff[ti_] + iy * w + ix]
        tr_ = np.stack([px & 255, (px >> 8) & 255, (px >> 16) & 255], 1).astype(np.float64)
        al = np.minimum(((px >> 24) & 255).astype(np.float64) / 128.0, 1.0)
        rgb[m] = B[m] * tr_ / 128.0; wt[m] = al
    if (~m).any():
        rgb[~m] = B[~m] * tint[t[~m]] / 128.0
    acc = np.zeros((R * R, 4))
    acc[cov, :3] = rgb * wt[:, None]; acc[cov, 3] = wt
    acc = acc.reshape(ALB, SS, ALB, SS, 4).sum((1, 3))
    sw = acc[:, :, 3]
    out = np.zeros((ALB, ALB, 3)); valid = sw > 1e-6
    out[valid] = acc[:, :, :3][valid] / sw[valid][:, None]
    # fill texels without a sample from their neighbours (bilinear taps and mips would otherwise pull in black)
    for _ in range(ALB):
        if valid.all(): break
        if not valid.any(): out[:] = 90.0; break
        acc2 = np.zeros_like(out); n2 = np.zeros((ALB, ALB))
        for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            sv = np.roll(valid, (dy, dx), (0, 1)); so = np.roll(out, (dy, dx), (0, 1))
            m2 = sv & ~valid
            acc2[m2] += so[m2]; n2[m2] += 1
        nm = n2 > 0
        out[nm] = acc2[nm] / n2[nm][:, None]; valid = valid | nm
    return np.clip(out / ALB_SCALE + 0.5, 0, 255).astype(np.uint8)

# ---------------------------------------------------------------------------------------------- pass 2: one chunk
G = {}
def init_worker(flat_path, offs, ws, hs, means, split=False, noalb=False):
    G['mem'] = np.memmap(flat_path, dtype='<u4', mode='r')
    G['off'] = offs; G['w'] = ws; G['h'] = hs; G['mean'] = means; G['split'] = split; G['noalb'] = noalb

VDT = np.dtype([('p', '<f4', 3), ('uv', '<f4', 2), ('c', 'u1', 4), ('n', 'i1', 4)])
assert VDT.itemsize == 28

def pack_vertices(pos, uv, rgb, nrm):
    v = np.zeros(len(pos), VDT)
    v['p'] = pos; v['uv'] = uv
    v['c'][:, :3] = np.clip(np.floor(rgb + 0.5), 0, 255).astype(np.uint8); v['c'][:, 3] = 128
    v['n'][:, :3] = np.clip(np.round(nrm * 127.0), -127, 127).astype(np.int8)
    return v

def build_chunk(a):
    x, z, d, ids = a            # ids: global texture id per TEX entry (-1 = not decoded)
    t0 = time.time()
    Pv, Nv, Cv, Tv, Tc, Uv, pi, ni, ci, ti, ui, up0, P = decode(d)
    ids = np.asarray(ids, np.int64)
    T = len(pi)
    nent = len(Tv)
    tex_ok = (ti >= 0) & (ti < nent)
    tid = np.full(T, -1, np.int64)
    tid[tex_ok] = ids[ti[tex_ok]]
    textured = tid >= 0
    odd = (ti >= 0) & ~textured                         # op 0x6f texture index / undecodable texture: untextured, tinted by the chunk's mean texture colour
    present = np.unique(ids[ids >= 0])
    chunk_mean = G['mean'][present].mean(0) if len(present) else np.array([128.0] * 3)
    wrap = np.zeros((T, 2), np.int64)
    ce = np.clip(ti, 0, max(nent - 1, 0))
    if nent:
        wms = Tc[ce] & 3; wmt = (Tc[ce] >> 2) & 3
        wrap[:, 0] = ((wms == 1) | (wms == 2)) & textured; wrap[:, 1] = ((wmt == 1) | (wmt == 2)) & textured
    tint = np.full((T, 3), 128.0)
    tint[textured] = G['mean'][tid[textured]]
    tint[odd] = chunk_mean
    # ---- groups: (texture, wrap, tint) -> sorted triangle order
    gkey = np.where(textured, tid * 8 + wrap[:, 0] + wrap[:, 1] * 2, (1 << 40) + odd.astype(np.int64))
    # ---- L0 vertices: unique (position, normal, colour, uv) corners
    uvz = np.where(textured[:, None], ui, 0)
    key = (pi + (ni << 16) + (ci << 32)).astype(np.uint64) + (uvz.astype(np.uint64) << np.uint64(48))
    flat = key.reshape(-1)
    uq, first, inv = np.unique(flat, return_index=True, return_inverse=True)
    f_pi = pi.reshape(-1)[first]; f_ni = ni.reshape(-1)[first]; f_ci = ci.reshape(-1)[first]; f_ui = ui.reshape(-1)[first]
    f_tx = np.repeat(textured, 3)[first]
    vpos = Pv[f_pi].astype(np.float32); vnrm = Nv[f_ni]; vcol = Cv[f_ci]
    vuv = np.where(f_tx[:, None], Uv[f_ui], 0.0).astype(np.float32)
    tris = inv.reshape(-1, 3).astype(np.int64)
    # ---- L0 skirts + group order
    split = G.get('split', False)   # the ring file (version 3): in every group the real triangles first, then the skirt triangles by chunk side
    if split: used, sk, own, sk_side = add_skirts(vpos, tris, SKIRT[0], True)
    else: used, sk, own = add_skirts(vpos, tris, SKIRT[0])
    nv0 = len(vpos)
    if len(used):
        vpos0 = np.concatenate([vpos, vpos[used] + np.array([0, SKIRT[0], 0], np.float32)])
        vnrm0 = np.concatenate([vnrm, vnrm[used]]); vcol0 = np.concatenate([vcol, vcol[used]]); vuv0 = np.concatenate([vuv, vuv[used]])
    else:
        vpos0, vnrm0, vcol0, vuv0 = vpos, vnrm, vcol, vuv
    alltris = np.concatenate([tris, sk]) if len(sk) else tris
    owner = np.concatenate([np.arange(T), own]) if len(sk) else np.arange(T)
    kind = np.concatenate([np.zeros(T, np.int64), 1 + sk_side]) if (split and len(sk)) else np.zeros(len(owner), np.int64)   # 0 = a decoded triangle, 1..4 = a skirt on side 0..3
    if split: order = np.lexsort((kind, gkey[owner]))
    else: order = np.argsort(gkey[owner], kind='stable')
    alltris = alltris[order]; owner = owner[order]; kind = kind[order]
    gk_sorted = gkey[owner]
    bounds = np.nonzero(np.concatenate([[True], gk_sorted[1:] != gk_sorted[:-1]]))[0]
    ends = np.concatenate([bounds[1:], [len(gk_sorted)]])
    groups = []
    for b0, b1 in zip(bounds, ends):
        o = owner[b0]
        tr = int(tid[o]) if textured[o] else NO_TEX
        tn = np.clip(np.floor(tint[o] + 0.5), 0, 255).astype(np.uint8)
        if split:
            kc = np.bincount(kind[b0:b1], minlength=5)
            groups.append(struct.pack('<IIII4B5I', tr, int(wrap[o, 0] | (wrap[o, 1] << 1)), int(b0) * 3, int(b1 - b0) * 3, int(tn[0]), int(tn[1]), int(tn[2]), 1 if (not textured[o] and odd[o]) else 0, int(kc[0]) * 3, int(kc[1]) * 3, int(kc[2]) * 3, int(kc[3]) * 3, int(kc[4]) * 3))
        else:
            groups.append(struct.pack('<IIII4B', tr, int(wrap[o, 0] | (wrap[o, 1] << 1)), int(b0) * 3, int(b1 - b0) * 3, int(tn[0]), int(tn[1]), int(tn[2]), 0))
    levels = [(pack_vertices(vpos0, vuv0, vcol0, vnrm0), alltris.astype('<u4'))]
    # ---- L1 / L2: corner-level clustering (mean albedo = B x mean texture / 128, averaged normals), uv = chunk xz
    cpos = vpos[tris.reshape(-1)]; cn = vnrm[tris.reshape(-1)]
    calb = vcol[tris.reshape(-1)] * np.repeat(tint, 3, axis=0) / 128.0
    cattr = np.concatenate([calb, cn], 1)
    ctris = np.arange(T * 3).reshape(T, 3)
    for lv in (1, 2):
        p, att, t = cluster(cpos, cattr, ctris, GRID[lv], YBIAS[lv])
        used, sk, own = add_skirts(p, t, SKIRT[lv])
        if len(used):
            p2 = np.concatenate([p, p[used] + np.array([0, SKIRT[lv], 0], np.float32)]); att2 = np.concatenate([att, att[used]]); t2 = np.concatenate([t, sk])
        else: p2, att2, t2 = p, att, t
        uv = np.stack([p2[:, 0] / 4000.0, p2[:, 2] / 4000.0], 1).astype(np.float32)
        levels.append((pack_vertices(p2, uv, att2[:, :3], att2[:, 3:]), t2.astype('<u4')))
    # ---- albedo map from the full-detail textured mesh (no skirts)
    pos3 = Pv[pi]; uv3 = Uv[ui]; b3 = Cv[ci]
    alb = np.zeros(0, np.uint8) if G['noalb'] else bake_albedo(pos3, uv3, b3, tid, wrap, tint, G['mem'], G['off'], G['w'], G['h'])   # B88 --heights-only: no albedo map
    ymin = float(vpos[:, 1].min()); ymax = float(vpos[:, 1].max())
    return x, z, ymin, ymax, levels, groups, alb, T, int(odd.sum()), time.time() - t0

# ---------------------------------------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mpd', default=os.path.join(ROOT, 'extracted', 'disc', 'SO.MPD'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'build', 'farland', 'farland.bin'))
    ap.add_argument('--only', nargs='*')
    ap.add_argument('--jobs', type=int, default=12)
    ap.add_argument('--dump-albedo', default='')
    ap.add_argument('--split-skirts', action='store_true', help='version 3 file (the ring file of docs/SHADOWS.md Gate A): L0 groups hold the decoded triangles first, then the skirts by chunk side; plus a table of the untextured / undecodable triangles per chunk')
    ap.add_argument('--heights-only', action='store_true', help='B88: skip the albedo maps (the slow part; they are left out of the file, header ALB = 0): the file is NOT a far land for the game, only the input of build_heightmap.py (terrain heights for the landing guide) when the far land is not installed')
    ap.add_argument('--odd-tsv', default='', help='write x, z, triangles, odd triangles per chunk')
    a = ap.parse_args()
    f = open(a.mpd, 'rb'); tab = struct.unpack('<%dI' % (0x5800 // 4), f.read(0x5800))
    todo = []
    for i in range(2800):
        off, size = tab[2 * i], tab[2 * i + 1]
        if size in (0, 0x9700): continue
        x, z = i % 40, i // 40
        if a.only and ('%d,%d' % (x, z)) not in a.only: continue
        todo.append((x, z, off, size))
    todo.sort(key=lambda t: (t[1], t[0]))
    n = len(todo)
    print('land chunks:', n, flush=True)
    def gen():
        for x, z, off, size in todo:
            f.seek(off); d = f.read(size)
            assert d[0x8000:0x8004] == b'CXL\0', (x, z)
            yield (x, z, d)
    os.makedirs(os.path.dirname(a.out), exist_ok=True)
    t0 = time.time()
    # ---- pass 1: decode + dedupe textures
    tex_ids = {}; tex_list = []      # list of (w, h, bytes)
    per_chunk_ids = []
    refs = 0; miss = 0
    with Pool(a.jobs) as pool:
        for x, z, nent, res in pool.imap(scan_chunk, gen(), chunksize=2):
            ids = [-1] * nent
            for i, (hh, w, h, b) in res.items():
                if hh not in tex_ids: tex_ids[hh] = len(tex_list); tex_list.append((w, h, b))
                ids[i] = tex_ids[hh]; refs += 1
            per_chunk_ids.append(ids)
    ntex = len(tex_list)
    print('pass 1: %d texture references, %d distinct textures, %.1f MB RGBA; %.0f s' % (refs, ntex, sum(len(t[2]) for t in tex_list) / 1e6, time.time() - t0), flush=True)
    flat_path = a.out + '.tex.tmp'
    offs = np.zeros(ntex, np.int64); ws = np.zeros(ntex, np.int64); hs = np.zeros(ntex, np.int64); means = np.zeros((ntex, 3))
    cur = 0
    with open(flat_path, 'wb') as o:
        for i, (w, h, b) in enumerate(tex_list):
            offs[i] = cur; ws[i] = w; hs[i] = h
            px = np.frombuffer(b, '<u4')
            al = ((px >> 24) & 255).astype(np.float64) + 1e-3
            means[i] = [float((((px >> (8 * c)) & 255) * al).sum() / al.sum()) for c in range(3)]
            o.write(b); cur += w * h
    # ---- pass 2
    HDR = 32; TT = 16; DIR = 104
    ODDT = 4 * n if a.split_skirts else 0   # version 3: u32 odd-triangle count per chunk after the directory
    data_start = HDR + TT * ntex + DIR * n + ODDT
    outf = open(a.out, 'wb')
    outf.write(b'\0' * data_start)
    tex_file_off = []
    for (w, h, b) in tex_list:
        tex_file_off.append(outf.tell()); outf.write(b)
    ents = []; odds = []
    tri_tot = [0, 0, 0]; vert_tot = [0, 0, 0]; odd_tot = 0; ntri_all = 0; ng_tot = 0
    def gen2():
        for k, (x, z, d) in enumerate(gen()):
            yield (x, z, d, per_chunk_ids[k])
    with Pool(a.jobs, initializer=init_worker, initargs=(flat_path, offs, ws, hs, means, a.split_skirts, a.heights_only)) as pool:
        for k, r in enumerate(pool.imap(build_chunk, gen2(), chunksize=1)):
            x, z, ymin, ymax, levels, groups, alb, T, nodd, dt = r
            alb_off = outf.tell(); outf.write(alb.tobytes())
            e = []
            for lv, (vb, ib) in enumerate(levels):
                voff = outf.tell(); outf.write(vb.tobytes())
                ioff = outf.tell(); outf.write(ib.tobytes())
                e.append((len(vb), ib.size, voff, ioff))
                tri_tot[lv] += ib.size // 3; vert_tot[lv] += len(vb)
            goff = outf.tell(); outf.write(b''.join(groups))
            ents.append((x, z, ymin, ymax, alb_off, e, len(groups), goff)); odds.append((x, z, T, nodd))
            odd_tot += nodd; ntri_all += T; ng_tot += len(groups)
            if a.dump_albedo:
                try:
                    from PIL import Image
                    Image.fromarray(np.clip(alb.astype(np.float64) * ALB_SCALE, 0, 255).astype(np.uint8)).save(os.path.join(a.dump_albedo, 'alb_%d_%d.png' % (x, z)))
                except Exception as ex: print('dump failed', ex)
            if k % 50 == 0: print('%d/%d  %.0fs  last chunk (%d,%d) %d tris %.1fs' % (k, n, time.time() - t0, x, z, T, dt), flush=True)
    outf.seek(0)
    outf.write(b'SKFL' + struct.pack('<IIIIIII', 3 if a.split_skirts else 2, n, ntex, 0 if a.heights_only else ALB, 0, 0, 0))
    for i, (w, h, b) in enumerate(tex_list): outf.write(struct.pack('<HHIQ', w, h, 0, tex_file_off[i]))
    for x, z, ymin, ymax, alb_off, e, ng, goff in ents:
        outf.write(struct.pack('<HHffQ', x, z, ymin, ymax, alb_off))
        for nv, ni_, vo, io in e: outf.write(struct.pack('<IIQQ', nv, ni_, vo, io))
        outf.write(struct.pack('<IQ', ng, goff))
    if a.split_skirts:
        for x, z, T, nodd in odds: outf.write(struct.pack('<I', nodd))
    if a.odd_tsv:
        with open(a.odd_tsv, 'w') as ot:
            ot.write('x\tz\ttriangles\todd\n')
            for x, z, T, nodd in odds: ot.write('%d\t%d\t%d\t%d\n' % (x, z, T, nodd))
    outf.close()
    os.remove(flat_path)
    print('wrote %s: %d chunks, %d textures, %.1f MB; triangles L0/L1/L2 = %d / %d / %d, vertices %d / %d / %d, L0 draw groups %d, albedo %dx%d' % (a.out, n, ntex, os.path.getsize(a.out) / 1e6, *tri_tot, *vert_tot, ng_tot, ALB, ALB))
    print('triangles drawn untextured (op 0x6f / undecodable texture): %d of %d' % (odd_tot, ntri_all))
    print('time %.0f s' % (time.time() - t0))

if __name__ == '__main__':
    main()

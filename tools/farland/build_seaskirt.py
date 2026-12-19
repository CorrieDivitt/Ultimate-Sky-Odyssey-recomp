r"""B80: sea-level skirts for the far land: build\farland\farland_seaskirt.bin, an EXTENSION file for farland_ring.bin (the ring file is only read, never written). Own code.

Why: at 77 chunk sides (271 km) the land stops at a square border with plain sea beyond; the mesh ends 300-2500 m above the sea with only a 12 m / 60 m / 220 m flap
(SKIRT in build_farland.py), so from the air a floating slab with sea showing through. This file adds, for exactly those sides (neighbour square absent), a face from the
border edge down to FLOOR (25 m below the sea plane), so the slab becomes a solid cliff. Nothing is added on a side that faces another land chunk.
The renderer (SKYO_FAR_SKIRT_SEA, default decided in docs\FOG.md B80) draws these triangles after the chunk's own, in the same pass, with the chunk's own textures.

usage: python tools\farland\build_seaskirt.py [--ring build\farland\farland_ring.bin] [--out build\farland\farland_seaskirt.bin]   (numpy only, about 2 min)

File (little endian): 'SKSE', u32 version 1, u32 nchunks, u32 reserved, then nchunks x 88 B directory:
  u16 x, u16 z, 3 x { u32 nverts, u32 nidx, u64 voff, u64 ioff } (LOD 0, 1, 2), u32 ngroups, u64 goff
  then the blobs: vertices (28 B, the far-land vertex format), u32 indices (triangle lists, relative to the LOD's first vertex), L0 groups (12 B: u32 ring-file group number in the chunk, u32 first index, u32 index count).
Vertex rule: the top row is a copy of the border-edge vertices (same uv, colour, normal); the bottom row has y = max(top y, FLOOR) (y down is +), colour x BOT_DARK, normal = the side's outward horizontal.
"""
import argparse, os, struct, sys, time
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EPS = 0.02
FLOOR = 25.0      # metres below the sea plane (y down is positive)
BOT_DARK = 0.70   # colour factor of the bottom row
N_UP = 0.87       # the bottom normal is the outward horizontal (x 0.5) plus this much straight up: a face with only the horizontal normal is black in the game's light (B80 first picture)
FLAP = (12.0, 60.0, 220.0)
VDT = np.dtype([('p', '<f4', 3), ('uv', '<f4', 2), ('c', 'u1', 4), ('n', 'i1', 4)])
assert VDT.itemsize == 28
OUT_N = {0: (-1, 0, 0), 1: (1, 0, 0), 2: (0, 0, -1), 3: (0, 0, 1)}   # outward horizontal normal per chunk side (0 x==0, 1 x==4000, 2 z==0, 3 z==4000)

def border_code(p):
    return ((p[:, 0] < EPS).astype(np.int64) | ((p[:, 0] > 4000 - EPS).astype(np.int64) << 1) | ((p[:, 2] < EPS).astype(np.int64) << 2) | ((p[:, 2] > 4000 - EPS).astype(np.int64) << 3))

def real_count(v, D):
    """vertices [0, nv0) are real; the flap copies (y + D) follow (build_farland.add_skirts)"""
    key = lambda p: np.round(p[:, 0] * 20).astype(np.int64) * (1 << 42) + np.round(p[:, 2] * 20).astype(np.int64) * (1 << 21) + np.round(p[:, 1] * 20).astype(np.int64)
    k_all = key(v); cand = np.isin(key(v - np.array([0, D, 0])), k_all)
    nc = np.nonzero(~cand)[0]
    return int(nc[-1] + 1) if len(nc) else 0

def border_edges(v, tri, sea_sides):
    """single-use edges whose ends share a sea border -> (a, b, side, owner triangle)"""
    e = np.concatenate([tri[:, [0, 1]], tri[:, [1, 2]], tri[:, [2, 0]]]); own = np.concatenate([np.arange(len(tri))] * 3)
    es = np.sort(e, axis=1); nv = len(v)
    k = es[:, 0] * nv + es[:, 1]
    u, inv, cnt = np.unique(k, return_inverse=True, return_counts=True)
    m = cnt[inv] == 1
    e, own = e[m], own[m]
    if not len(e): return None
    bc = border_code(v[:, :3].astype(np.float64)); common = bc[e[:, 0]] & bc[e[:, 1]]
    ok = common != 0
    e, own, common = e[ok], own[ok], common[ok]
    side = np.where(common & 1, 0, np.where(common & 2, 1, np.where(common & 4, 2, 3)))
    sea = np.array([s in sea_sides for s in range(4)])[side] if len(side) else np.zeros(0, bool)
    if not sea.any(): return None
    return e[sea, 0], e[sea, 1], side[sea], own[sea]

def make_skirt(vraw, a, b, side, dark, etint=None):
    """vraw: structured VDT array of the chunk LOD; a, b: edge vertex indices; -> (new vertices VDT, index triples, edge mask kept)"""
    ya, yb = vraw['p'][a, 1].astype(np.float64), vraw['p'][b, 1].astype(np.float64)
    keep = (ya < FLOOR - 1.0) | (yb < FLOOR - 1.0)
    a, b, side = a[keep], b[keep], side[keep]
    if etint is not None: etint = etint[keep]
    if not len(a): return None
    used = np.unique(np.concatenate([a, b]))
    # a vertex may serve two sides (a corner): one copy per (vertex, side)
    pair = np.unique(np.concatenate([used.astype(np.int64) * 4 + 0]))  # placeholder (single side per vertex handled below)
    key = np.unique(np.concatenate([a.astype(np.int64) * 4 + side, b.astype(np.int64) * 4 + side]))
    src = key // 4; sd = key % 4; n = len(key)
    top = vraw[src].copy()
    if etint is not None:   # level 0: the face is drawn untextured; each vertex takes its colour = base colour x the mean texture colour of the group of the triangle it belongs to (smooth, no texture streaks)
        allk = np.concatenate([a.astype(np.int64) * 4 + side, b.astype(np.int64) * 4 + side]); allt = np.concatenate([etint, etint])
        first = np.unique(allk, return_index=True)[1]
        vt = allt[first]
        top['c'][:, :3] = np.clip(np.floor(top['c'][:, :3].astype(np.float64) * vt / 128.0 + 0.5), 0, 255).astype(np.uint8)
    bot = top.copy()
    bot['p'][:, 1] = np.maximum(top['p'][:, 1], FLOOR)
    if dark:
        bot['c'][:, :3] = np.clip(np.floor(bot['c'][:, :3].astype(np.float64) * BOT_DARK + 0.5), 0, 255).astype(np.uint8)
    nrm = np.array([OUT_N[int(s)] for s in range(4)], np.float64)[sd] * 0.5
    nrm[:, 1] = -N_UP   # y is negative up
    bot['n'][:, :3] = np.clip(np.round(nrm * 127.0), -127, 127).astype(np.int8)
    pos = {int(k): i for i, k in enumerate(key)}
    ia = np.array([pos[int(x) * 4 + int(s)] for x, s in zip(a, side)]); ib = np.array([pos[int(x) * 4 + int(s)] for x, s in zip(b, side)])
    tris = np.concatenate([np.stack([ia, ib, n + ib], 1), np.stack([ia, n + ib, n + ia], 1)])
    own_idx = np.nonzero(keep)[0]
    return np.concatenate([top, bot]), tris, np.concatenate([own_idx, own_idx])

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ring', default=os.path.join(ROOT, 'build', 'farland', 'farland_ring.bin'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'build', 'farland', 'farland_seaskirt.bin'))
    ap.add_argument('--walls', default='', help='also write the wall list (chunk, side, length, height) as JSON for build_smartfog.py')
    a = ap.parse_args()
    t0 = time.time()
    m = np.memmap(a.ring, dtype=np.uint8, mode='r')
    magic, ver, n, ntex, alb = struct.unpack_from('<4s4I', m, 0)
    assert magic == b'SKFL' and ver == 3, 'needs the version 3 ring file'
    d0 = 32 + ntex * 16
    ents = []
    for i in range(n):
        o = d0 + i * 104
        cx, cz = struct.unpack_from('<HH', m, o)
        lv = [struct.unpack_from('<IIQQ', m, o + 20 + 24 * l) for l in range(3)]
        ng, go = struct.unpack_from('<IQ', m, o + 92)
        ents.append((cx, cz, lv, ng, go))
    land = {(e[0], e[1]) for e in ents}
    out = []; nsea = 0; tot = [0, 0, 0]; sides = 0; walls = []
    for (cx, cz, lv, ng, go) in ents:
        nb = [(cx - 1, cz), (cx + 1, cz), (cx, cz - 1), (cx, cz + 1)]
        sea_sides = {s for s in range(4) if nb[s] not in land}
        if not sea_sides: continue
        res = []
        for l in range(3):
            nv, ni, vo, io = lv[l]
            vraw = np.frombuffer(m[vo:vo + nv * 28].tobytes(), VDT)
            idx = np.frombuffer(m[io:io + ni * 4].tobytes(), '<u4').astype(np.int64)
            tri = idx.reshape(-1, 3)
            v = vraw['p'].astype(np.float64)
            tri_grp = None
            if l == 0:
                gb = np.frombuffer(m[go:go + ng * 40].tobytes(), np.uint8).reshape(ng, 40)
                real_tri = np.zeros(len(tri), bool); tri_grp = np.full(len(tri), -1, np.int64); gtint = np.zeros((ng, 3))
                for g in range(ng):
                    tex, wrap, fi, cnt, r, gg, b2, fl, rl = struct.unpack_from('<IIII4BI', gb[g].tobytes(), 0)
                    real_tri[fi // 3:(fi + rl) // 3] = True; tri_grp[fi // 3:(fi + rl) // 3] = g; gtint[g] = (r, gg, b2)
                keep_tri = real_tri
            else:
                nv0 = real_count(v, FLAP[l])
                keep_tri = (tri < nv0).all(1)
            rt = tri[keep_tri]
            r = border_edges(v, rt, sea_sides)
            if r is None: res.append(None); continue
            ea, eb, es, eo = r
            et = gtint[tri_grp[keep_tri][eo]] if l == 0 else None
            sk = make_skirt(vraw, ea, eb, es, dark=True, etint=et)
            if sk is None: res.append(None); continue
            sv, st, oi = sk
            if l == 0:   # the wall list: per chunk side, the length and the height above the sea of the border edges that got a face
                ln = np.hypot(v[ea, 0] - v[eb, 0], v[ea, 2] - v[eb, 2]); hh = -0.5 * (v[ea, 1] + v[eb, 1])
                for sd in np.unique(es):
                    mk = (es == sd) & (hh > 100.0)
                    if mk.any(): walls.append(dict(x=cx, z=cz, side=int(sd), length=float(ln[mk].sum()), hmax=float(hh[mk].max()), hmean=float((hh[mk] * ln[mk]).sum() / ln[mk].sum())))
            grp = tri_grp[keep_tri][eo][oi] if l == 0 else None
            res.append((sv, st, grp))
        if all(x is None for x in res): continue
        nsea += 1; sides += len(sea_sides)
        out.append(((cx, cz), res))
        for l in range(3):
            if res[l] is not None: tot[l] += len(res[l][1])
    print('chunks with sea sides and a skirt: %d; triangles added L0/L1/L2 = %d / %d / %d; %.0f s' % (nsea, *tot, time.time() - t0), flush=True)
    HDR = 16; DIR = 88
    f = open(a.out, 'wb'); f.write(b'\0' * (HDR + DIR * len(out)))
    dir_ = []
    for (cx, cz), res in out:
        e = []; gl = b''; ngr = 0; goff = 0
        for l in range(3):
            if res[l] is None: e.append((0, 0, 0, 0)); continue
            sv, st, grp = res[l]
            if l == 0:
                goff = f.tell() + sv.nbytes + st.size * 4
                gl = struct.pack('<III', 0xFFFFFFFF, 0, int(st.size)); ngr = 1   # one group, no texture: the renderer draws it untextured with a white tint (the colours are in the vertices)
            vo = f.tell(); f.write(sv.tobytes()); io = f.tell(); f.write(st.astype('<u4').tobytes())
            e.append((len(sv), st.size, vo, io))
            if l == 0: f.write(gl)
        dir_.append((cx, cz, e, ngr, goff))
    f.seek(0); f.write(b'SKSE' + struct.pack('<III', 1, len(out), 0))
    for cx, cz, e, ngr, goff in dir_:
        f.write(struct.pack('<HH', cx, cz))
        for nv, ni, vo, io in e: f.write(struct.pack('<IIQQ', nv, ni, vo, io))
        f.write(struct.pack('<IQ', ngr, goff))
    f.close()
    if a.walls:
        import json
        json.dump(walls, open(a.walls, 'w'))
        print('wall list: %d chunk sides, %.0f km' % (len(walls), sum(w['length'] for w in walls) / 1000.0))
    print('wrote %s: %d chunks, %.1f MB, %.0f s' % (a.out, len(out), os.path.getsize(a.out) / 1e6, time.time() - t0))

if __name__ == '__main__':
    main()

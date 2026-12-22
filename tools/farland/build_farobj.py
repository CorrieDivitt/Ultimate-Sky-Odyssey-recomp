"""Sky Odyssey far OBJECTS builder (docs/OBJECT_POPIN.md O1-O6): placed static scenery -> build/farland/farobj.bin (git-ignored; derived from the owner's disc image).

usage: python build_farobj.py [--mpd extracted/disc/SO.MPD] [--amd extracted/disc/EDAT/OBJ.AMD] [--aim extracted/disc/EDAT/IMAGE.AIM] [--out build/farland/farobj.bin]
(numpy is needed; build_farland.py in the same folder supplies the GS memory decoder: run without -I if numpy lives in the user site.)

Own code. Reuses build_farland.py (GS upload replay / texture decode, which in turn ports the GS tables of ps2-native-recomp, MIT).
Formats (all re-derived from the disc, never shipped):
  * SO.MPD land chunk: at +0 up to 0x191 records of 0x30 bytes, ended by a negative s16 at +0: u16 type, u16 model id, f32 pos x,y,z (+0x18, chunk-local metres, y negative = up), f32 rot x,y,z in degrees (+0x24 / 0x28 / 0x2C).
  * OBJ.AMD (ZP00 + zlib): table of 928 offsets; entry (model id) = CXM model; slot = id - 256 (O1). Vertex / normal / colour / UV arrays, nodes of 0x150 bytes (parent at +4, texture index s16 at +8, matrix at +0x110).
    Prim lists: prim type word (bit0 UV, bit1 per-vertex normals, bit2 per-vertex colours, bit3 quad), count; fields = verts, normals, colours, UVs (MODELS.md corrected in O3); quads split 0-1-2 / 0-2-3.
  * IMAGE.AIM (ZP00 + zlib): 344 (offset, size) entries of GS upload packets, decoded like the terrain textures. Entry 292 (one model) is not decoded: its groups are skipped.
  * The texture override of the game's static types: type 144 -> entry 321, type 1 -> entry 309 (O2: the day variant of the window swap 336).
Textures: RGBA8 as the PS2 stores it (alpha 0..128). The RGB of alpha-0 texels is set to black (they hold e.g. blue (18,148,214) in entry 321 and bled into the edges: O5).

File (little endian):
  header (48 B): 'SKOB', u32 version 1, u32 ntex, u32 nmodel, u32 nrec, u32 nchunk, u32 (dynamic table, below), u32 builder revision (FAROBJ_REV; 0 = made before B144), pad to 48
  texture table (ntex x 16 B): u16 w, u16 h, u32 aim entry index, u64 offset (RGBA8)
  model table (nmodel x 40 B): u32 model id, u32 nverts, u32 ngroups, u32 reserved, u64 vertex offset, u64 group offset, u32 pad x2 (vertices are 28 B: f32 x y z, f32 u v, u8 r g b a (a = 128), s8 nx ny nz 0; non-indexed triangle lists, model space = node chain flattened)
  group (16 B): u32 texture (dense index into the texture table, 0xFFFFFFFF = untextured, 0xFFFFFFFE = skip), u32 first vertex, u32 vertex count, u32 reserved
  record table (nrec x 40 B): u16 chunk x, u16 chunk z, u16 index in the chunk list, u16 type, u16 model id, s16 texture override (dense index, -1 none), f32 pos x y z, f32 rot x y z (degrees), f32 rec+8 (spin rate deg/update of windmills, trigger distance of one-shots)
  header u32 at +24 = offset of the dynamic-model table (0 none): u32 count, then 96 B rows: u32 model id, u32 kind (1 windmill spin nodes, 2 / 3 waterwheel x / y), u32 nverts, u32 ngroups, u64 vertex off, u64 group off, f32 pivot[3], f32 basis[9] (node 11 world 3x3, row vectors), 16 B pad
  (kind 1: the static model of that id omits the spinning nodes; the dynamic vertices are the spinning nodes flattened into model space like the static ones)
"""
import argparse, os, struct, sys, zlib
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))   # the project folder
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_farland as bf

# B144: the revision of the CONTENT this builder makes, written at header offset 28. RAISE IT BY ONE whenever a change here should reach existing installs:
# the set-up (tools\beta\build_beta.ps1, step "farobj") reads this line and rebuilds a farobj.bin with a lower number. 1 = B144 (includes the B136 TEXFIX).
FAROBJ_REV = 1

def unzp(path):
    d = open(path, 'rb').read()
    assert d[:4] == b'ZP00', path
    return zlib.decompress(d[8:])

# ---------------------------------------------------------------------------------------------- IMAGE.AIM
def aim_tex(D, E, i):
    """-> (w, h, RGBA u32 array with alpha-0 texels blackened) or None"""
    o, s = E[2 * i], E[2 * i + 1]
    if not s: return None
    q = o; bb = 0; tr = 0; img = None; cl = None
    while q + 16 <= o + s:
        lo, hi = struct.unpack_from('<QQ', D, q); q += 16
        nloop = lo & 0x7FFF; flg = (lo >> 58) & 3; nreg = ((lo >> 60) & 0xF) or 16
        if flg == 0:
            for _ in range(nloop * nreg):
                data, reg = struct.unpack_from('<QQ', D, q); q += 16; reg &= 0xFF
                if reg == 0x50: bb = data
                elif reg == 0x52: tr = data
        elif flg == 2:
            psm = (bb >> 56) & 0x3F
            if psm in (0x13, 0x14) and img is None: img = (bb, tr)
            elif psm == 0 and cl is None: cl = (bb, tr)
            q += nloop * 16
        else: q += nloop * 16
    if img is None: return None
    mem = bf.run_gs_upload(D, o, o + s, {})
    b, t = img; psm = (b >> 56) & 0x3F; tbp = (b >> 32) & 0x3FFF; tbw = (b >> 48) & 0x3F
    w = t & 0xFFF; h = (t >> 32) & 0xFFF
    cbp = (cl[0] >> 32) & 0x3FFF if cl else 0
    t0 = tbp | (tbw << 14) | (psm << 20) | ((w - 1).bit_length() << 26) | ((h - 1).bit_length() << 30) | (cbp << 37)
    r = bf.decode_tex(mem, t0)
    if r is None: return None
    w, h, px = r
    px = px.astype('<u4').copy()
    px[(px >> 24) == 0] = 0
    return w, h, px

# ---------------------------------------------------------------------------------------------- OBJ.AMD (CXM)
class Amd:
    def __init__(self, D):
        self.D = D; self.offs = struct.unpack_from('<928I', D, 0)
    def model(self, mid):
        D = self.D; o = self.offs[mid]
        f = struct.unpack_from('<4s15I', D, o)
        nnode, voff, noff, coff, uvoff, nodeoff, polyoff = f[3], f[5], f[6], f[8], f[9], f[10], f[11]
        b = sorted(set([voff, noff, coff, uvoff, nodeoff]))
        ext = lambda p: (b[b.index(p) + 1] - p) if b.index(p) + 1 < len(b) else None
        V = np.frombuffer(D, '<f4', (noff - voff) // 4, o + voff).reshape(-1, 4)[:, :3]
        N = np.frombuffer(D, '<f4', ext(noff) // 4, o + noff).reshape(-1, 4)[:, :3]
        C = np.frombuffer(D, '<f4', ext(coff) // 4, o + coff).reshape(-1, 4)[:, :3]
        U = np.frombuffer(D, '<f4', ext(uvoff) // 4, o + uvoff).reshape(-1, 2)
        nodes = []
        for k in range(nnode):
            bb = o + nodeoff + k * 0x150
            par = struct.unpack_from('<I', D, bb + 4)[0]; tex = struct.unpack_from('<h', D, bb + 8)[0]
            m = np.array(struct.unpack_from('<16f', D, bb + 0x110)).reshape(4, 4)
            nodes.append([par, tex, m])
        W = []
        for k in range(nnode):
            m = nodes[k][2].copy(); p = nodes[k][0]
            while p:
                j = (p - nodeoff) // 0x150; m = m @ nodes[j][2]; p = nodes[j][0]
            W.append(m)
        po = struct.unpack_from('<%dI' % nnode, D, o + polyoff)
        tris = []   # (node, vi[3], ui[3] or None, ci[3], ni[3])
        for k, rel in enumerate(po):
            p = o + rel
            while True:
                t, c = struct.unpack_from('<2H', D, p); p += 4
                if t == 0 or t > 15: break
                nv = 4 if t & 8 else 3
                fl = {'uv': nv if t & 1 else 0, 'n': nv if t & 2 else 1, 'c': nv if t & 4 else 1}
                w = nv + sum(fl.values())
                A = np.frombuffer(D, '<u2', c * w, p).reshape(c, w); p += 2 * w * c
                col = {}; k0 = nv
                for name in ('n', 'c', 'uv'):
                    col[name] = A[:, k0:k0 + fl[name]]; k0 += fl[name]
                for i in range(c):
                    vi = A[i, :nv]; ui = col['uv'][i] if fl['uv'] else None
                    ci = np.resize(col['c'][i], nv); ni = np.resize(col['n'][i], nv)
                    for s in ([(0, 1, 2), (0, 2, 3)] if nv == 4 else [(0, 1, 2)]):
                        tris.append((k, vi[list(s)], None if ui is None else ui[list(s)], ci[list(s)], ni[list(s)]))
        return V, N, C, U, W, nodes, tris

VDT = bf.VDT

def build_model(amd, mid, tex_dense, keep=None):
    """-> (vertex array VDT, groups [(dense tex or 0xFFFFFFFF/FE, first, count)]) ; node texture -> dense id through tex_dense(aim index) (None = skip)"""
    V, N, C, U, W, nodes, tris = amd.model(mid)
    byt = {}
    for k, vi, ui, ci, ni in tris:
        if keep is not None and not keep(k): continue
        tex = nodes[k][1] if ui is not None else -1
        t = tex_dense(tex) if tex >= 0 else 0xFFFFFFFF
        Wk = W[k]
        pos = np.c_[V[vi], np.ones(3)] @ Wk
        nrm = N[ni] @ Wk[:3, :3]; nrm = nrm / (np.linalg.norm(nrm, axis=1, keepdims=True) + 1e-9)
        uv = U[ui] if ui is not None else np.zeros((3, 2))
        byt.setdefault(t, []).append((pos[:, :3], uv, C[ci], nrm))
    verts = []; groups = []
    for t, lst in byt.items():
        first = sum(len(x) for x in verts)
        for pos, uv, col, nrm in lst:
            v = np.zeros(3, VDT)
            v['p'] = pos; v['uv'] = uv
            v['c'][:, :3] = np.clip(np.round(col), 0, 255).astype(np.uint8); v['c'][:, 3] = 128
            v['n'][:, :3] = np.clip(np.round(nrm * 127.0), -127, 127).astype(np.int8)
            verts.append(v)
        groups.append((t, first, 3 * len(lst)))
    return (np.concatenate(verts) if verts else np.zeros(0, VDT)), groups

DYN = {866: 1, 529: 2, 530: 3}   # model -> kind: 1 windmill (node 11 + descendants spin about node-local x), 2 / 3 waterwheel (whole model, actor rot x / rot y)
SPIN_NODE = 11

def spin_nodes(amd, mid):
    """node 11 and every descendant (parent field = absolute offset of the parent node in the model)"""
    D = amd.D; o = amd.offs[mid]; f = struct.unpack_from('<4s15I', D, o); nnode, nodeoff = f[3], f[10]
    par = [struct.unpack_from('<I', D, o + nodeoff + k * 0x150 + 4)[0] for k in range(nnode)]
    def anc(k):
        while k is not None:
            if k == SPIN_NODE: return True
            k = None if not par[k] else (par[k] - nodeoff) // 0x150
        return False
    return set(k for k in range(nnode) if anc(k))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--mpd', default=os.path.join(ROOT, 'extracted', 'disc', 'SO.MPD'))
    ap.add_argument('--amd', default=os.path.join(ROOT, 'extracted', 'disc', 'EDAT', 'OBJ.AMD'))
    ap.add_argument('--aim', default=os.path.join(ROOT, 'extracted', 'disc', 'EDAT', 'IMAGE.AIM'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'build', 'farland', 'farobj.bin'))
    ap.add_argument('--no-texfix', action='store_true', help='B136: leave out the TEXFIX override table (the file then bakes type 52 with AIM 333 like B135)')
    a = ap.parse_args()
    # ---- records
    f = open(a.mpd, 'rb'); tab = struct.unpack('<%dI' % (0x5800 // 4), f.read(0x5800))
    recs = []
    for i in range(2800):
        off, size = tab[2 * i], tab[2 * i + 1]
        if size in (0, 0x9700): continue
        f.seek(off); d = f.read(0x4000)
        for k in range(0x4000 // 0x30):
            r = d[k * 0x30:(k + 1) * 0x30]
            if struct.unpack_from('<h', r, 0)[0] < 0: break
            typ, mid = struct.unpack_from('<HH', r, 0)
            x, y, z, rx, ry, rz = struct.unpack_from('<6f', r, 0x18)
            r8 = struct.unpack_from('<f', r, 8)[0]   # rec+8: windmill spin rate (deg/update), one-shot trigger distance (m)
            if mid != 0xFFFF: recs.append((i % 40, i // 40, k, typ, mid, (x, y, z), (rx, ry, rz), r8))
    print('records with a model:', len(recs))
    amd = Amd(unzp(a.amd)); D = unzp(a.aim); E = struct.unpack_from('<688I', D, 0)
    OVR = {144: 321, 1: 309, 168: 298}   # 168 windmill: 298 by day, 337 at night (O6); the game decides at spawn, ours is the day variant
    # B136 TEXFIX (docs/OBJECT_POPIN.md O8): type 52 (the waterfalls, 31 records) has the node texture 333 in OBJ.AMD, but AIM entry 333 is a red image with a
    # white glyph (64x64 for the shared object slot 0x1A40); the game's own near waterfall is drawn white (flat trace, field 10291 of the owner's state) and
    # the best match for its streaks is AIM 332 (a white vertical-streak water texture, a resident see-through texture at GS 0x2750). Chosen by picture, the game's
    # own binding of layer 333 was not found. The loader ignores this override with SKYO_VR_FAROBJ_TEXFIX=0.
    TEXFIX = {52: 332}
    if not a.no_texfix: OVR.update(TEXFIX)
    # ---- textures (dense numbering in first-use order)
    tex_list = []; tex_map = {}; skipped = set()
    def tex_dense(i):
        if i in tex_map: return tex_map[i]
        r = None if i == 292 else aim_tex(D, E, i)
        if r is None:
            tex_map[i] = 0xFFFFFFFE; skipped.add(i)
        else:
            tex_map[i] = len(tex_list); tex_list.append((i, r))
        return tex_map[i]
    models = {}
    spins = {}
    for mid in sorted(set(r[4] for r in recs)):
        if DYN.get(mid) == 1:
            spins[mid] = spin_nodes(amd, mid); print('windmill model', mid, 'spinning nodes', sorted(spins[mid]))
            models[mid] = build_model(amd, mid, tex_dense, lambda k, S=spins[mid]: k not in S)   # static part without the spinning nodes
        else:
            models[mid] = build_model(amd, mid, tex_dense)
    dyn = []   # (mid, kind, verts, groups, pivot p, basis B)
    for mid in sorted(set(r[4] for r in recs)):
        kind = DYN.get(mid)
        if not kind: continue
        v, g = build_model(amd, mid, tex_dense, (lambda k, S=spins[mid]: k in S) if kind == 1 else None)
        if kind == 1:
            W11 = amd.model(mid)[4][SPIN_NODE]; p = W11[3, :3].astype('<f4'); B = W11[:3, :3].astype('<f4')
        else: p = np.zeros(3, '<f4'); B = np.eye(3, dtype='<f4')
        dyn.append((mid, kind, v, g, p, B))
    for o in OVR.values(): tex_dense(o)
    print('models', len(models), 'textures', len(tex_list), 'skipped texture entries', sorted(skipped))
    # ---- write
    HDR = 48; TT = 16; MT = 40; RT = 40
    nm = len(models); nr = len(recs)
    start = HDR + TT * len(tex_list) + MT * nm + RT * nr
    out = open(a.out, 'wb'); os.makedirs(os.path.dirname(a.out), exist_ok=True)
    out.write(b'\0' * start)
    toff = []
    for i, (aimi, (w, h, px)) in enumerate(tex_list):
        toff.append(out.tell()); out.write(px.astype('<u4').tobytes())
    mrows = []
    for mid, (v, groups) in models.items():
        vo = out.tell(); out.write(v.tobytes())
        go = out.tell(); out.write(b''.join(struct.pack('<IIII', t, fi, c, 0) for t, fi, c in groups))
        mrows.append(struct.pack('<IIIIQQQ', mid, len(v), len(groups), 0, vo, go, 0))
    chunks = set((r[0], r[1]) for r in recs)
    # dynamic (animated) models: appended after the vertex / group data; header word at +24 = offset of the table (0 = none)
    drows = []
    for mid, kind, v, g, p, B in dyn:
        vo = out.tell(); out.write(v.tobytes())
        go = out.tell(); out.write(b''.join(struct.pack('<IIII', t, fi, c, 0) for t, fi, c in g))
        drows.append(struct.pack('<IIIIQQ3f9f', mid, kind, len(v), len(g), vo, go, *p, *B.reshape(-1)) + b'\0' * 16)
    dyn_off = out.tell()
    out.write(struct.pack('<I', len(drows)) + b''.join(drows))
    out.seek(0)
    rev = 0 if a.no_texfix else FAROBJ_REV   # a --no-texfix test file counts as old: the set-up replaces it
    out.write(b'SKOB' + struct.pack('<IIIIIII', 1, len(tex_list), nm, nr, len(chunks), dyn_off, rev) + b'\0' * (HDR - 32))
    for i, (aimi, (w, h, px)) in enumerate(tex_list): out.write(struct.pack('<HHIQ', w, h, aimi, toff[i]))
    for m in mrows: assert len(m) == MT; out.write(m)
    types = {}
    for cx, cz, k, typ, mid, pos, rot, r8 in sorted(recs, key=lambda r: (r[1], r[0], r[2])):
        ov = tex_map[OVR[typ]] if typ in OVR else -1
        if ov == 0xFFFFFFFE: ov = -1
        if not np.isfinite(r8): r8 = 0.0
        rb = struct.pack('<HHHHHh6ff', cx, cz, k, typ, mid, ov, *pos, *rot, r8)
        assert len(rb) == RT; out.write(rb)
        types[typ] = types.get(typ, 0) + 1
    out.close()
    print('wrote %s: %d records in %d chunks, %d models, %.1f MB' % (a.out, nr, len(chunks), nm, os.path.getsize(a.out) / 1e6))
    print('record types with a model: ' + ', '.join('%d x%d' % kv for kv in sorted(types.items())))

if __name__ == '__main__':
    main()

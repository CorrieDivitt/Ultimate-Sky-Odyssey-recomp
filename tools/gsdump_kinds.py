"""PCSX2 GS dump (.gs / .gs.zst) analyser for Sky Odyssey: GIF walk, draw-kind grouping, Q/Z statistics, wireframe PNG.

Usage:  python -I tools/gsdump_kinds.py <dump.gs.zst> <outdir> [--png]

The packet reader and GIF PACKED/REGLIST decoding follow F:\\ValkyrieProfile2\\VP2S_Recomp\\tools\\pcsx2_gsdump.py
(MIT licence, (c) 2026 The Bozos and VP2S_Recomp contributors); rewritten here with PRMODECONT, per-transfer stats,
the initial GS state from the freeze blob (layout from PCSX2 pcsx2/GS/GSState.cpp GSState::Freeze, version 9) and kind keys.
Notes: modern PCSX2 sends all GIF paths through GSgifTransfer -> Transfer<3>, so a dump's path byte is 3 for every
transfer and the real GIF path (1/2/3) is NOT recorded (pcsx2/GS/GS.cpp).
Requires Python >= 3.14 (compression.zstd). Pure Python: no numpy / PIL.
"""
import struct, sys, os, json, zlib, math
from collections import Counter, defaultdict
from compression import zstd

f32 = lambda u: struct.unpack('<f', struct.pack('<I', u & 0xffffffff))[0]

def load(path):
    d = open(path, 'rb').read()
    return zstd.decompress(d) if path.endswith('.zst') else d

def packets(d):
    at = 0
    crc, = struct.unpack_from('<I', d, at); at += 4
    if crc == 0xFFFFFFFF:
        hsize, = struct.unpack_from('<I', d, at); at += 4
        hdr = d[at:at + hsize]; at += hsize
        _, state_size, serial_off, serial_size, crc2 = struct.unpack_from('<5I', hdr, 0)
        serial = hdr[serial_off:serial_off + serial_size].decode('ascii', 'replace') if serial_size else ''
        state = d[at:at + state_size]; at += state_size
    else:
        crc2 = crc; serial = ''
        state_size, = struct.unpack_from('<I', d, at); at += 4
        state = d[at:at + state_size]; at += state_size
    regs = d[at:at + 8192]; at += 8192
    out = []
    while at < len(d):
        t = d[at]; at += 1
        if t == 0:
            path = d[at]; size, = struct.unpack_from('<I', d, at + 1); at += 5
            out.append(('transfer', path, d[at:at + size])); at += size
        elif t == 1: out.append(('vsync', d[at])); at += 1
        elif t == 2:
            size, = struct.unpack_from('<I', d, at); at += 4; out.append(('readfifo', size))
        elif t == 3: out.append(('regs', d[at:at + 8192])); at += 8192
        else: raise ValueError(f'bad packet type {t} at {at - 1:x}')
    return dict(crc=crc2, serial=serial), state, regs, out

# GSState::Freeze v9: u32 version, then u64 PRIM PRMODECONT TEXCLUT SCANMSK TEXA FOGCOL DIMX DTHE COLCLAMP PABE BITBLTBUF
# TRXDIR TRXPOS TRXREG TRXREG(obsolete), then per context XYOFFSET TEX0 TEX1 CLAMP MIPTBP1 MIPTBP2 SCISSOR ALPHA TEST FBA FRAME ZBUF.
ENV = [0x00, 0x1a, 0x1c, 0x22, 0x3b, 0x3d, 0x44, 0x45, 0x46, 0x49, 0x50, 0x53, 0x51, 0x52, None]
CTX = [0x18, 0x06, 0x14, 0x08, 0x34, 0x36, 0x40, 0x42, 0x47, 0x4a, 0x4c, 0x4e]
def initial_regs(state):
    r = {}; at = 4
    for reg in ENV:
        if reg is not None: r[reg] = struct.unpack_from('<Q', state, at)[0]
        at += 8
    for c in range(2):
        for reg in CTX:
            r[reg + c] = struct.unpack_from('<Q', state, at)[0]; at += 8
    rgbaq = struct.unpack_from('<Q', state, at)[0]
    r[1] = rgbaq
    return r

class Gs:
    def __init__(self, init):
        self.r = dict(init); self.verts = []; self.prims = []; self.q = f32(self.r.get(1, 0x3f800000 << 32) >> 32) or 1.0
        self.frame = 0; self.xfer = -1; self.events = []; self.images = []; self.tagstats = Counter()
    def cur_prim(self):
        return self.r.get(0, 0) if (self.r.get(0x1a, 1) & 1) else ((self.r.get(0x1b, 0) & ~7) | (self.r.get(0, 0) & 7))
    def write(self, reg, val):
        if reg in (0x16, 0x17):
            keep = (1 << 20) - 1 | ((1 << 37) - 1) & ~(((1 << 26) - 1) & ~((1 << 20) - 1))
            self.r[reg - 0x10] = (self.r.get(reg - 0x10, 0) & keep) | (val & ~keep & (1 << 64) - 1)
        if reg in (0x4c, 0x4d, 0x4e, 0x4f, 0x18, 0x19, 0x40, 0x41) and self.r.get(reg) != val:
            self.events.append((len(self.prims), self.xfer, reg, val))
        if reg == 0x53 and (val & 3) == 0:   # TRXDIR host->local: an upload follows
            self.images.append(dict(xfer=self.xfer, bitbltbuf=self.r.get(0x50, 0), trxreg=self.r.get(0x52, 0), trxpos=self.r.get(0x51, 0), qw=0))
        self.r[reg] = val
        if reg == 0: self.verts = []
        elif reg == 1: self.q = f32(val >> 32)
        elif reg in (4, 5, 0xc, 0xd): self.vertex(reg, val)
    def vertex(self, reg, val):
        p = self.cur_prim(); pt = p & 7
        x = (val & 0xffff) / 16; y = ((val >> 16) & 0xffff) / 16
        if reg in (4, 0xc): z = (val >> 32) & 0xffffff; f = (val >> 56) & 0xff
        else: z = (val >> 32) & 0xffffffff; f = None
        st = self.r.get(2, 0)
        self.verts.append(dict(x=x, y=y, z=z, f=f, rgba=self.r.get(1, 0) & 0xffffffff, q=self.q,
                               s=f32(st), t=f32(st >> 32), uv=self.r.get(3, 0)))
        need = {0: 1, 1: 2, 2: 2, 3: 3, 4: 3, 5: 3, 6: 2}.get(pt, 3)
        if len(self.verts) >= need:
            if reg in (4, 5):
                c = (p >> 9) & 1; R = self.r
                self.prims.append(dict(prim=p, verts=list(self.verts[-need:]), frame=self.frame, xfer=self.xfer,
                    alpha=R.get(0x42 + c, 0), tex0=R.get(6 + c, 0), tex1=R.get(0x14 + c, 0), clamp=R.get(8 + c, 0),
                    test=R.get(0x47 + c, 0), fba=R.get(0x4a + c, 0), fb=R.get(0x4c + c, 0), zbuf=R.get(0x4e + c, 0),
                    xyoff=R.get(0x18 + c, 0), scissor=R.get(0x40 + c, 0), pabe=R.get(0x49, 0), fogcol=R.get(0x3d, 0),
                    texa=R.get(0x3b, 0), dthe=R.get(0x45, 0), colclamp=R.get(0x46, 0), texclut=R.get(0x1c, 0)))
            if pt in (0, 1, 3, 6): self.verts = []
            elif pt in (2, 4): self.verts = self.verts[-(need - 1):]
            elif pt == 5: self.verts = [self.verts[0]] + self.verts[-1:]

def gif(gs, data, ts):
    at = 0; n = len(data); img_left = 0
    while at + 16 <= n:
        lo, hi = struct.unpack_from('<QQ', data, at); at += 16
        nloop = lo & 0x7fff; eop = (lo >> 15) & 1; pre = (lo >> 46) & 1; prim = (lo >> 47) & 0x7ff
        flg = (lo >> 58) & 3; nreg = (lo >> 60) & 15 or 16
        regs = [(hi >> (4 * i)) & 15 for i in range(nreg)]
        ts['tags'][('PACKED', 'REGLIST', 'IMAGE', 'IMAGE')[flg]] += 1
        ts['eop'] += eop
        if flg == 0:
            ts['qw_packed'] += nloop * nreg
            ts['regsig'][(pre, prim if pre else None, tuple(regs))] += 1
            if pre: gs.write(0, prim)
            for _ in range(nloop):
                for reg in regs:
                    if at + 16 > n: return
                    a, b = struct.unpack_from('<QQ', data, at); at += 16
                    if reg == 0xe: gs.write(b & 0xff, a)
                    elif reg == 0: gs.write(0, a & 0x7ff)
                    elif reg == 1:
                        gs.write(1, (a & 0xff) | ((a >> 32 & 0xff) << 8) | ((b & 0xff) << 16) | ((b >> 32 & 0xff) << 24)
                                 | (struct.unpack('<I', struct.pack('<f', gs.q))[0] << 32))
                    elif reg == 2: gs.write(2, a); gs.q = f32(b)
                    elif reg == 3: gs.write(3, a)
                    elif reg == 4:
                        xyz = (a & 0xffff) | ((a >> 32 & 0xffff) << 16) | (((b >> 4) & 0xffffff) << 32) | (((b >> 36) & 0xff) << 56)
                        gs.write(0xc if (b >> 47) & 1 else 4, xyz)
                    elif reg == 5:
                        xyz = (a & 0xffff) | ((a >> 32 & 0xffff) << 16) | ((b & 0xffffffff) << 32)
                        gs.write(0xd if (b >> 47) & 1 else 5, xyz)
                    elif reg == 0xa: gs.write(0xa, (b >> 36 & 0xff) << 56)
                    elif reg == 0xf: pass
                    else: gs.write(reg, a)
        elif flg == 1:
            ts['qw_reglist'] += (nloop * nreg + 1) // 2
            ts['regsig'][(pre, prim if pre else None, ('REGLIST',) + tuple(regs))] += 1
            if pre: gs.write(0, prim)
            total = nloop * nreg
            words = [struct.unpack_from('<Q', data, at + 8 * i)[0] for i in range(total) if at + 8 * i + 8 <= n]
            at += 8 * total + (8 if total & 1 else 0)
            for i, w in enumerate(words):
                reg = regs[i % nreg]
                if reg == 0xe or reg == 0xf: continue
                if reg == 2: gs.write(2, w)
                else: gs.write(reg, w)
        else:
            ts['qw_image'] += nloop
            if gs.images: gs.images[-1]['qw'] += nloop
            at += nloop * 16

PT = ['POINT', 'LINE', 'LINESTRIP', 'TRI', 'TRISTRIP', 'TRIFAN', 'SPRITE', 'BAD7']
PSM = {0: 'CT32', 1: 'CT24', 2: 'CT16', 0xa: 'CT16S', 0x13: 'T8', 0x14: 'T4', 0x1b: 'T8H', 0x24: 'T4HL', 0x2c: 'T4HH',
       0x30: 'Z32', 0x31: 'Z24', 0x32: 'Z16', 0x3a: 'Z16S'}
ATST = ['NEVER', 'ALWAYS', 'LESS', 'LEQUAL', 'EQUAL', 'GEQUAL', 'GREATER', 'NOTEQUAL']
ZTST = ['NEVER', 'ALWAYS', 'GEQUAL', 'GREATER']

def kind_key(p):
    P = p['prim']; tme = (P >> 4) & 1; abe = (P >> 6) & 1
    t0 = p['tex0']; tst = p['test']; zb = p['zbuf']; fb = p['fb']
    k = dict(type=PT[P & 7], IIP=(P >> 3) & 1, TME=tme, FGE=(P >> 5) & 1, ABE=abe, AA1=(P >> 7) & 1, FST=(P >> 8) & 1, CTXT=(P >> 9) & 1)
    if tme:
        k.update(tpsm=PSM.get((t0 >> 20) & 0x3f, hex((t0 >> 20) & 0x3f)), TCC=(t0 >> 34) & 1, TFX=(t0 >> 35) & 3,
                 cpsm=PSM.get((t0 >> 51) & 0xf, 'x') if ((t0 >> 20) & 0x3f) in (0x13, 0x14, 0x1b, 0x24, 0x2c) else None,
                 clamp=f"{p['clamp'] & 3}/{(p['clamp'] >> 2) & 3}", mag=(p['tex1'] >> 5) & 1, min=(p['tex1'] >> 6) & 7,
                 mxl=(p['tex1'] >> 2) & 7)
    if abe or (P & 0x80):
        a = p['alpha']; k.update(alpha=f"({'Cs Cd 0 -'.split()[a & 3]}-{'Cs Cd 0 -'.split()[(a >> 2) & 3]})*{'As Ad FIX -'.split()[(a >> 4) & 3]}+{'Cs Cd 0 -'.split()[(a >> 6) & 3]} FIX={(a >> 32) & 0xff}")
    k.update(ATE=tst & 1, ATST=ATST[(tst >> 1) & 7] if tst & 1 else None, AREF=(tst >> 4) & 0xff if tst & 1 else None,
             AFAIL=(tst >> 12) & 3 if tst & 1 else None, DATE=(tst >> 14) & 1, ZTE=(tst >> 16) & 1, ZTST=ZTST[(tst >> 17) & 3],
             FBA=p['fba'] & 1, FBP=fb & 0x1ff, FBW=(fb >> 16) & 0x3f, FPSM=PSM.get((fb >> 24) & 0x3f, '?'), FBMSK=hex(fb >> 32),
             ZBP=zb & 0x1ff, ZPSM=PSM.get((zb >> 24) & 0xf | 0x30, '?'), ZMSK=(zb >> 32) & 1)
    return tuple(sorted(k.items()))

def analyse(path, outdir, png):
    d = load(path); hdr, state, priv, pk = packets(d)
    init = initial_regs(state)
    gs = Gs(init)
    tstats = []
    nvs = 0
    for p in pk:
        if p[0] == 'transfer':
            gs.xfer += 1
            ts = dict(path=p[1], bytes=len(p[2]), tags=Counter(), eop=0, qw_packed=0, qw_reglist=0, qw_image=0,
                      regsig=Counter(), prim0=len(gs.prims), vsync=nvs)
            gif(gs, p[2], ts); ts['prims'] = len(gs.prims) - ts['prim0']; tstats.append(ts)
        elif p[0] == 'vsync': nvs += 1; gs.frame += 1
    base = os.path.splitext(os.path.splitext(os.path.basename(path))[0])[0].split('_')[-1]
    os.makedirs(outdir, exist_ok=True)
    out = []; P = lambda *a: out.append(' '.join(str(x) for x in a))
    P('dump', path); P('header', hdr, 'packets', Counter(x[0] for x in pk), 'transfer path bytes', Counter(x[1] for x in pk if x[0] == 'transfer'))
    P('vsyncs', nvs, 'prims', len(gs.prims), 'prims per vsync-interval', Counter(p['frame'] for p in gs.prims))
    P('initial regs (freeze):', {hex(k): hex(v) for k, v in sorted(init.items())})
    tags = Counter(); qw = Counter()
    for t in tstats:
        tags.update(t['tags']); qw['packed'] += t['qw_packed']; qw['reglist'] += t['qw_reglist']; qw['image'] += t['qw_image']
    P('GIF tags', dict(tags), 'qwords', dict(qw), 'transfers', len(tstats),
      'transfers with prims', sum(1 for t in tstats if t['prims']), 'with image data', sum(1 for t in tstats if t['qw_image']))
    sig = Counter()
    for t in tstats: sig.update(t['regsig'])
    P('GIF tag register signatures (PRE, PRIM, regs) -> count:')
    for s, c in sig.most_common(40): P('   ', c, s[0], hex(s[1]) if s[1] is not None else '-', s[2])
    P('uploads (BITBLTBUF DBP/DBW/DPSM, size, qw):')
    up = Counter()
    for im in gs.images:
        b = im['bitbltbuf']; r = im['trxreg']
        up[(hex((b >> 32) & 0x3fff), (b >> 48) & 0x3f, PSM.get((b >> 56) & 0x3f, '?'), f"{r & 0xfff}x{(r >> 32) & 0xfff}")] += 1
    for k, c in up.most_common(): P('   ', c, k)
    P('FRAME/ZBUF/XYOFFSET/SCISSOR changes (prim index, transfer, reg, value):')
    names = {0x4c: 'FRAME_1', 0x4d: 'FRAME_2', 0x4e: 'ZBUF_1', 0x4f: 'ZBUF_2', 0x18: 'XYOFFSET_1', 0x19: 'XYOFFSET_2', 0x40: 'SCISSOR_1', 0x41: 'SCISSOR_2'}
    for e in gs.events[:200]: P('   ', e[0], e[1], names[e[2]], hex(e[3]))
    if len(gs.events) > 200: P('    ...', len(gs.events), 'total')
    # kinds
    K = defaultdict(list)
    for i, p in enumerate(gs.prims): K[kind_key(p)].append(i)
    kinds = sorted(K.items(), key=lambda kv: kv[1][0])
    P('\nKINDS:', len(kinds))
    summary = []
    for ki, (key, idx) in enumerate(kinds):
        kd = dict(key); ps = [gs.prims[i] for i in idx]; vs = [v for p in ps for v in p['verts']]
        zs = [v['z'] for v in vs]; qs = [v['q'] for v in vs]; fs = [v['f'] for v in vs if v['f'] is not None]
        xo = ps[0]['xyoff']; ox = (xo & 0xffff) / 16; oy = ((xo >> 32) & 0xffff) / 16
        xs = [v['x'] - ox for v in vs]; ys = [v['y'] - oy for v in vs]
        tbps = Counter(p['tex0'] & 0x3fff for p in ps) if kd['TME'] else Counter()
        rg = Counter(v['rgba'] for v in vs)
        s = dict(kind=ki, n_prims=len(ps), n_verts=len(vs), first=idx[0], last=idx[-1], transfers=len(set(p['xfer'] for p in ps)),
                 z_min=min(zs), z_max=max(zs), z_distinct=len(set(zs)), q_min=min(qs), q_max=max(qs), q_distinct=len(set(qs)),
                 q_not1=sum(1 for q in qs if q != 1.0), fog=(min(fs), max(fs), len(set(fs))) if fs else None,
                 bbox=(round(min(xs)), round(min(ys)), round(max(xs)), round(max(ys))), xyoff=(ox, oy),
                 scissor=hex(ps[0]['scissor']), tbp_count=len(tbps), tbp_top=[hex(t) for t, _ in tbps.most_common(4)],
                 rgba_distinct=len(rg), rgba_top=[hex(c) for c, _ in rg.most_common(3)],
                 st_range=((round(min(v['s'] for v in vs), 3), round(max(v['s'] for v in vs), 3)) if kd['TME'] and not kd['FST'] else None),
                 settings=kd)
        # Z vs Q: affine fit z = a*q + b (z linear in 1/w if both come from one projection)
        if len(set(qs)) > 3 and len(set(zs)) > 3:
            n = len(vs); mq = sum(qs) / n; mz = sum(zs) / n
            sqq = sum((q - mq) ** 2 for q in qs); sqz = sum((q - mq) * (z - mz) for q, z in zip(qs, zs)); szz = sum((z - mz) ** 2 for z in zs)
            s['zq_corr'] = round(sqz / math.sqrt(sqq * szz), 6) if sqq and szz else None
            if sqq: a = sqz / sqq; s['zq_fit'] = (a, mz - a * mq)
        summary.append(s)
        P(json.dumps(s, default=str))
    P('\nTRANSFERS (index, vsync, bytes, tags, eop, prims, image qw):')
    for i, t in enumerate(tstats):
        P('   ', i, t['vsync'], t['bytes'], dict(t['tags']), t['eop'], t['prims'], t['qw_image'])
    open(os.path.join(outdir, f'{base}_analysis.txt'), 'w').write('\n'.join(out))
    json.dump(dict(summary=summary, kind_of_prim=[next(k for k, (key, idx) in enumerate(kinds) if i in set(idx)) for i in range(0)]),
              open(os.path.join(outdir, f'{base}_kinds.json'), 'w'), default=str, indent=1)
    print('\n'.join(out[:12])); print('kinds', len(kinds))
    for s in summary:
        kd = s['settings']
        print(f"k{s['kind']:2d} {kd['type']:9s} n={s['n_prims']:5d} v={s['n_verts']:5d} TME={kd['TME']} FST={kd['FST']} IIP={kd['IIP']} ABE={kd['ABE']} FGE={kd['FGE']}"
              f" tpsm={kd.get('tpsm')} ZTE={kd['ZTE']}/{kd['ZTST']} ZMSK={kd['ZMSK']} ATE={kd['ATE']}{kd['ATST'] or ''} FBP={hex(kd['FBP'])} {kd['FPSM']} z=[{s['z_min']},{s['z_max']}]#{s['z_distinct']}"
              f" q=[{s['q_min']:.4g},{s['q_max']:.4g}]#{s['q_distinct']} fog={s['fog']} bbox={s['bbox']} tbps={s['tbp_count']} corr={s.get('zq_corr')}")
    if png:
        kind_of = {}
        for ki, (key, idx) in enumerate(kinds):
            for i in idx: kind_of[i] = ki
        render(gs.prims, kind_of, len(kinds), os.path.join(outdir, f'{base}_kinds.png'))
    return gs, summary

def render(prims, kind_of, nk, fn):
    W, H = 640, 512
    img = bytearray(W * H * 3)
    pal = [tuple(int(255 * c) for c in hsv(i / max(nk, 1))) for i in range(nk)]
    def line(x0, y0, x1, y1, c):
        n = int(max(abs(x1 - x0), abs(y1 - y0))) + 1
        if n > 4000: return
        for i in range(n + 1):
            t = i / n; x = int(x0 + (x1 - x0) * t); y = int(y0 + (y1 - y0) * t)
            if 0 <= x < W and 0 <= y < H: img[(y * W + x) * 3:(y * W + x) * 3 + 3] = bytes(c)
    W, H = 640, 448   # first rendered field only (prims up to the first FRAME change), y doubled (field rendering, 224 lines)
    img = bytearray(W * H * 3)
    fb0 = prims[0]['fb'] if prims else 0
    for i, p in enumerate(prims):
        if p['fb'] != fb0: break
        xo = p['xyoff']; ox = (xo & 0xffff) / 16; oy = ((xo >> 32) & 0xffff) / 16
        pts = [(v['x'] - ox, 2 * (v['y'] - oy)) for v in p['verts']]
        c = pal[kind_of[i]]
        if p['prim'] & 7 == 6:
            (a, b), (e, f) = pts; pts = [(a, b), (e, b), (e, f), (a, f)]
        for j in range(len(pts)):
            line(*pts[j], *pts[(j + 1) % len(pts)], c)
    raw = b''.join(b'\0' + bytes(img[y * W * 3:(y + 1) * W * 3]) for y in range(H))
    ch = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(fn, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 6)) + ch(b'IEND', b''))

def hsv(h):
    i = int(h * 6) % 6; f = h * 6 - int(h * 6)
    return [(1, f, 0), (1 - f, 1, 0), (0, 1, f), (0, 1 - f, 1), (f, 0, 1), (1, 0, 1 - f)][i]

if __name__ == '__main__':
    analyse(sys.argv[1], sys.argv[2], '--png' in sys.argv)

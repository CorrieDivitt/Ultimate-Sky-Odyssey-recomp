"""SKYO_TAP analysis (own code, pure Python). Reads the per-field files of the SKYO_TAP patch in ps2-native-recomp
(prims_<f>.bin, ram_<f>.bin, tex_<hash>.bin, shown_<f>.ppm) and:
  kinds  <tapdir> <f0> <f1> ...   draw kinds vs the PCSX2 dump kinds (build\\gsdump\\20261212005033_kinds.json), Q/Z fit, RAM matrices
  lag    <tapdir> <f0> <f1> ...   per field pair: camera rotation from the prims (Horn fit) vs rotation from 0x57A600 at several vblanks
  render <tapdir> <f> <outdir> [eye_cm ...]   textured software re-render of one field (3D shifted by eye, HUD kept), PNG + error vs PNR
Usage: python -I tools\\tap_analyse.py kinds "F:\\Sky Odyssey\\build\\tap\\run6900" 6900 6901
"""
import sys, os, struct, json, math, zlib
from collections import Counter, defaultdict

REC = 248
PT = ['POINT', 'LINE', 'LINESTRIP', 'TRI', 'TRISTRIP', 'TRIFAN', 'SPRITE', '?']
PSM = {0: 'CT32', 1: 'CT24', 2: 'CT16', 0xa: 'CT16S', 0x13: 'T8', 0x14: 'T4', 0x1b: 'T8H', 0x24: 'T4HL', 0x2c: 'T4HH',
       0x30: 'Z32', 0x31: 'Z24', 0x32: 'Z16', 0x3a: 'Z16S'}
ATST = ['NEVER', 'ALWAYS', 'LESS', 'LEQUAL', 'EQUAL', 'GEQUAL', 'GREATER', 'NOTEQUAL']
ZTST = ['NEVER', 'ALWAYS', 'GEQUAL', 'GREATER']
FX, FY = 450.0, 211.5
INT_ALPHA = False   # True: truncate the source alpha to an integer before the blend (as the GS does); default off keeps the earlier numbers


def load_prims(d, f):
    raw = open(os.path.join(d, f'prims_{f}.bin'), 'rb').read()
    out = []
    for o in range(0, len(raw) - REC + 1, REC):
        r = raw[o:o + REC]
        magic, path, n = struct.unpack_from('<IBB', r, 0)
        assert magic == 0x31504B53
        regs = struct.unpack_from('<13Q', r, 8)
        tex, seq = struct.unpack_from('<QI', r, 112)
        vs = []
        for i in range(n):
            x, y, z, s, t, q, u, v, rgba, fog = struct.unpack_from('<3I3f4I', r, 128 + 40 * i)
            vs.append(dict(x=x, y=y, z=z, s=s, t=t, q=q, u=u, v=v, rgba=rgba, f=fog))
        k = dict(zip(['attr', 'prim', 'tex0', 'clamp', 'tex1', 'alpha', 'test', 'frame', 'zbuf', 'xyoffset', 'scissor', 'texa', 'fogcol'], regs))
        k.update(path=path, tex=tex, seq=seq, v=vs)
        out.append(k)
    return out


def load_ram(d, f):
    p = os.path.join(d, f'ram_{f}.bin')
    if not os.path.exists(p): return None
    b = open(p, 'rb').read()
    m = lambda o: [list(struct.unpack_from('<4f', b, o + 16 * i)) for i in range(4)]
    return dict(frame=struct.unpack_from('<Q', b, 0)[0], view=m(8), v2s=m(72), clip=m(136), d=struct.unpack_from('<3f', b, 200))


def settings(p):
    P = p['attr']; tme = (P >> 4) & 1; abe = (P >> 6) & 1; t0 = p['tex0']; tst = p['test']; zb = p['zbuf']; fb = p['frame']
    k = dict(type=PT[P & 7], IIP=(P >> 3) & 1, TME=tme, FGE=(P >> 5) & 1, ABE=abe, AA1=(P >> 7) & 1, FST=(P >> 8) & 1, CTXT=(P >> 9) & 1)
    if tme:
        k.update(tpsm=PSM.get((t0 >> 20) & 0x3f, hex((t0 >> 20) & 0x3f)), TCC=(t0 >> 34) & 1, TFX=(t0 >> 35) & 3,
                 cpsm=PSM.get((t0 >> 51) & 0xf, 'x') if ((t0 >> 20) & 0x3f) in (0x13, 0x14, 0x1b, 0x24, 0x2c) else None,
                 clamp=f"{p['clamp'] & 3}/{(p['clamp'] >> 2) & 3}", mag=(p['tex1'] >> 5) & 1, min=(p['tex1'] >> 6) & 7, mxl=(p['tex1'] >> 2) & 7)
    if abe or (P & 0x80):
        a = p['alpha']; k.update(alpha=f"({'Cs Cd 0 -'.split()[a & 3]}-{'Cs Cd 0 -'.split()[(a >> 2) & 3]})*{'As Ad FIX -'.split()[(a >> 4) & 3]}+{'Cs Cd 0 -'.split()[(a >> 6) & 3]} FIX={(a >> 32) & 0xff}")
    k.update(ATE=tst & 1, ATST=ATST[(tst >> 1) & 7] if tst & 1 else None, AREF=(tst >> 4) & 0xff if tst & 1 else None,
             AFAIL=(tst >> 12) & 3 if tst & 1 else None, DATE=(tst >> 14) & 1, ZTE=(tst >> 16) & 1, ZTST=ZTST[(tst >> 17) & 3],
             FBW=(fb >> 16) & 0x3f, FPSM=PSM.get((fb >> 24) & 0x3f, '?'), FBMSK=hex(fb >> 32),
             ZBP=zb & 0x1ff, ZPSM=PSM.get((zb >> 24) & 0xf | 0x30, '?'), ZMSK=(zb >> 32) & 1)
    return k


def is3d(p):
    t = p['attr'] & 7
    if t not in (3, 4, 5) or p['attr'] & 0x100: return False
    zs = {v['z'] for v in p['v']}; qs = {v['q'] for v in p['v']}
    if max(zs) >= 0xFFFF00: return False
    return not (len(zs) == 1 and len(qs) == 1)


def screen(p, v):
    ofx = p['xyoffset'] & 0xFFFF; ofy = (p['xyoffset'] >> 32) & 0xFFFF
    return (v['x'] - ofx) / 16.0, (v['y'] - ofy) / 16.0


A_PC, B_PC = 16785393.0, -8392.7   # PCSX2-derived (docs/UNPROJECT_TEST.md)


def wdepth(p, v):
    """camera depth w: from Q on textured prims, from Z on untextured (stale Q)"""
    if p['attr'] & 0x10 and v['q'] > 0: return 1.0 / v['q']
    return A_PC / max(v['z'] - B_PC, 1.0)


def cmd_kinds(d, frames):
    ref = json.load(open(r'F:\Sky Odyssey\build\gsdump\20261212005033_kinds.json'))['summary']
    refkeys = {}
    for r in ref:
        s = dict(r['settings']); s.pop('FBP', None); s.pop('FBA', None)
        refkeys.setdefault(tuple(sorted((k, str(v)) for k, v in s.items())), []).append(r['kind'])
    for f in frames:
        prims = load_prims(d, f)
        kinds = Counter(); paths = Counter(); ex = {}
        for p in prims:
            s = settings(p)
            key = tuple(sorted((k, str(v)) for k, v in s.items()))
            kinds[key] += 1; paths[(p['path'], is3d(p))] += 1; ex.setdefault(key, p)
        print(f'== field {f}: {len(prims)} prims, {len(kinds)} kinds; (path, 3D) counts {dict(paths)}')
        for key, n in kinds.most_common():
            p = ex[key]; s = dict(key)
            print(f"  n={n:5d} pcsx2 kind {refkeys.get(key, '-')!s:8} {s['type']:8} TME{s['TME']} FST{s['FST']} {s.get('tpsm', '')} clamp {s.get('clamp', '')} "
                  f"ATE{s['ATE']} {s.get('alpha', '')} 3D={is3d(p)} path={p['path']} z0={p['v'][0]['z']} q0={p['v'][0]['q']:.4g}")
        # Q/Z on textured 3D prims
        xs = []; ys = []
        for p in prims:
            if is3d(p) and p['attr'] & 0x10 and len({v['z'] for v in p['v']}) > 1:
                for v in p['v']:
                    if v['z'] > 0: xs.append(v['q']); ys.append(v['z'])
        n = len(xs); mx = sum(xs) / n; my = sum(ys) / n
        sxx = sum((x - mx) ** 2 for x in xs); sxy = sum((x - mx) * (y - my) for x, y in zip(xs, ys)); syy = sum((y - my) ** 2 for y in ys)
        A = sxy / sxx; B = my - A * mx; r = sxy / math.sqrt(sxx * syy)
        res = sorted(abs(y - (A * x + B)) for x, y in zip(xs, ys))
        print(f'  Z = A*Q + B over {n} vertices: A={A:.1f} B={B:.1f} r={r:.7f} |resid| median {res[n // 2]:.1f} p99 {res[int(n * .99)]:.1f}  (PCSX2: A=16786400 B=-8391)')
        ram = load_ram(d, f)
        if ram:
            print('  RAM vblank', ram['frame'], 'd,hs,vs =', ['%.4g' % x for x in ram['d']])
            for nm in ('view', 'v2s', 'clip'):
                print(f'   {nm:5}', ' | '.join(' '.join('%10.4f' % x for x in row) for row in ram[nm]))


# ---------- rotation fit (Horn) ----------
def jacobi4(S):
    A = [row[:] for row in S]; V = [[float(i == j) for j in range(4)] for i in range(4)]
    for _ in range(60):
        off = max(abs(A[i][j]) for i in range(4) for j in range(4) if i != j)
        if off < 1e-15: break
        for p in range(4):
            for q in range(p + 1, 4):
                if abs(A[p][q]) < 1e-18: continue
                th = (A[q][q] - A[p][p]) / (2 * A[p][q]); t = (1 if th >= 0 else -1) / (abs(th) + math.sqrt(th * th + 1))
                c = 1 / math.sqrt(t * t + 1); s = t * c
                for k in range(4):
                    akp, akq = A[k][p], A[k][q]; A[k][p] = c * akp - s * akq; A[k][q] = s * akp + c * akq
                for k in range(4):
                    apk, aqk = A[p][k], A[q][k]; A[p][k] = c * apk - s * aqk; A[q][k] = s * apk + c * aqk
                for k in range(4):
                    vkp, vkq = V[k][p], V[k][q]; V[k][p] = c * vkp - s * vkq; V[k][q] = s * vkp + c * vkq
    i = max(range(4), key=lambda i: A[i][i])
    return [V[k][i] for k in range(4)]


def horn(P, Q):
    """R, t minimising |R p + t - q|"""
    n = len(P); cp = [sum(p[i] for p in P) / n for i in range(3)]; cq = [sum(q[i] for q in Q) / n for i in range(3)]
    M = [[sum((p[i] - cp[i]) * (q[j] - cq[j]) for p, q in zip(P, Q)) for j in range(3)] for i in range(3)]
    (a, b, c), (d_, e, f), (g, h, k) = M
    N = [[a + e + k, f - h, g - c, b - d_], [f - h, a - e - k, b + d_, g + c], [g - c, b + d_, -a + e - k, f + h], [b - d_, g + c, f + h, -a - e + k]]
    w, x, y, z = jacobi4(N)
    R = [[w * w + x * x - y * y - z * z, 2 * (x * y - w * z), 2 * (x * z + w * y)], [2 * (x * y + w * z), w * w - x * x + y * y - z * z, 2 * (y * z - w * x)],
         [2 * (x * z - w * y), 2 * (y * z + w * x), w * w - x * x - y * y + z * z]]
    t = [cq[i] - sum(R[i][j] * cp[j] for j in range(3)) for i in range(3)]
    return R, t


def mm(A, B): return [[sum(A[i][k] * B[k][j] for k in range(3)) for j in range(3)] for i in range(3)]
def tr(A): return [list(r) for r in zip(*A)]
def ang(R):   # atan2 form: acos of the trace has a ~0.03 deg noise floor on float32 matrices
    sk = math.sqrt((R[2][1] - R[1][2]) ** 2 + (R[0][2] - R[2][0]) ** 2 + (R[1][0] - R[0][1]) ** 2) / 2
    return math.degrees(math.atan2(sk, (R[0][0] + R[1][1] + R[2][2] - 1) / 2))


def viewpts(prims):
    """per-prim key -> list of view-space points (x right, y down, z forward), static textured 3D prims only"""
    out = defaultdict(list)
    for p in prims:
        if not (is3d(p) and p['attr'] & 0x10) or len(p['v']) < 3: continue
        key = (p['tex0'] & 0x3FFFFFFFF, p['attr']) + tuple((round(v['s'] / v['q'], 4), round(v['t'] / v['q'], 4)) for v in p['v'])
        pts = []
        for v in p['v']:
            x, y = screen(p, v); w = 1.0 / v['q']
            pts.append(((v['x'] / 16.0 - 2048) * w / FX, (v['y'] / 16.0 - 2048) * w / FY, w))
        out[key].append(pts)
    return {k: v[0] for k, v in out.items() if len(v) == 1}


def cmd_lag(d, frames):
    rams = {}
    for f in range(min(frames) - 1, max(frames) + 3):
        r = load_ram(d, f)
        if r: rams[f] = [row[:3] for row in r['view'][:3]]
    print('RAM view matrices (3x3) present for vblanks', sorted(rams))
    for f in sorted(rams):
        if f - 1 in rams: print(f'  RAM rotation vblank {f-1}->{f}: {ang(mm(tr(rams[f-1]), rams[f])):.4f} deg')
    S = [[1, 0, 0], [0, -1, 0], [0, 0, 1]]   # screen y down -> game view y; sign conventions are tried below
    for a, b in zip(frames, frames[1:]):
        A, B = viewpts(load_prims(d, a)), viewpts(load_prims(d, b))
        common = [k for k in A if k in B]
        P = [pt for k in common for pt in A[k]]; Q = [pt for k in common for pt in B[k]]
        R, t = horn(P, Q)
        for it in range(4):   # drop prims that do not move with the world (own aircraft, camera-fixed layers), refit
            res = [math.dist([sum(R[i][j] * p[j] for j in range(3)) + t[i] for i in range(3)], q) for p, q in zip(P, Q)]
            lim = max(3 * sorted(res)[len(res) // 2], 1e-4)
            keep = [i for i, r in enumerate(res) if r <= lim]
            P2, Q2 = [P[i] for i in keep], [Q[i] for i in keep]
            R, t = horn(P2, Q2)
        res = sorted(math.dist([sum(R[i][j] * p[j] for j in range(3)) + t[i] for i in range(3)], q) for p, q in zip(P2, Q2))
        print(f'== prims field {a} -> {b}: {len(common)} matched prims, {len(P2)}/{len(P)} vertices kept; rotation {ang(R):.4f} deg axis {axis(R)}, '
              f't={["%.4f" % x for x in t]}, resid median {res[len(res)//2]:.3g} p95 {res[int(len(res)*.95)]:.3g}')
        for la, lb in [(a - 2, b - 2), (a - 1, b - 1), (a, b), (a + 1, b + 1), (a + 2, b + 2)]:
            if la not in rams or lb not in rams: continue
            Rr = mm(tr(rams[lb]), rams[la])   # v_view = v_world . M (row vectors) -> view_b = Mb^T Ma view_a; screen x,y,w = game view X,Y,Z
            print(f'   RAM vblanks {la}->{lb}: RAM rot {ang(Rr):.4f} deg axis {axis(Rr)}; |R_prims^T R_ram| = {ang(mm(tr(R), Rr)):.4f} deg')


def axis(R):
    v = [R[2][1] - R[1][2], R[0][2] - R[2][0], R[1][0] - R[0][1]]; n = math.sqrt(sum(x * x for x in v)) or 1
    return '(' + ' '.join('%+.3f' % (x / n) for x in v) + ')'


# ---------- textured software renderer ----------
def png(fn, w, h, rgb):
    raw = b''.join(b'\0' + bytes(rgb[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    ch = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    open(fn, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 6)) + ch(b'IEND', b''))


def ppm(fn):
    b = open(fn, 'rb').read(); parts = b.split(b'\n', 3)
    w, h = map(int, parts[1].split()); return w, h, parts[3]


TEX = {}
def tex(d, hsh):
    if hsh not in TEX:
        b = open(os.path.join(d, f'tex_{hsh:016x}.bin'), 'rb').read(); w, h = struct.unpack_from('<II', b, 0)
        TEX[hsh] = (w, h, struct.unpack_from(f'<{w*h}I', b, 8))
    return TEX[hsh]


def render(d, prims, eye, W=640, H=224):
    fb = [0] * (W * H); zb = [0] * (W * H)
    for p in prims:
        t = p['attr'] & 7
        if t not in (3, 4, 5, 6): continue
        flat = not is3d(p)
        vs = []
        for v in p['v']:
            x, y = screen(p, v)
            if not flat and eye:   # translate the eye along view X: x' = x - fx*e/w (w, S, T, Q, Z unchanged)
                x -= FX * eye / wdepth(p, v)
            vs.append((x, y, v))
        draw(d, p, vs, fb, zb, W, H, sprite=(t == 6))
    return fb


def draw(d, p, vs, fb, zb, W, H, sprite):
    A = p['attr']; tme = A & 0x10; fst = A & 0x100; fge = A & 0x20; abe = A & 0x40; iip = A & 8
    tst = p['test']; ate = tst & 1; atst = (tst >> 1) & 7; aref = (tst >> 4) & 0xff; afail = (tst >> 12) & 3
    zte = (tst >> 16) & 1; ztst = (tst >> 17) & 3; zmsk = (p['zbuf'] >> 32) & 1
    al = p['alpha']; aa, ab, ac, ad, fix = al & 3, (al >> 2) & 3, (al >> 4) & 3, (al >> 6) & 3, (al >> 32) & 0xff
    sc = p['scissor']; sx0, sx1, sy0, sy1 = sc & 0x7ff, (sc >> 16) & 0x7ff, (sc >> 32) & 0x7ff, (sc >> 48) & 0x7ff
    fogc = p['fogcol']
    if tme:
        tw, th, tx = tex(d, p['tex']); t0 = p['tex0']; tcc = (t0 >> 34) & 1; tfx = (t0 >> 35) & 3
        TW, TH = 1 << ((t0 >> 26) & 15), 1 << ((t0 >> 30) & 15)
        cl = p['clamp']; wms, wmt = cl & 3, (cl >> 2) & 3; minu, maxu, minv, maxv = (cl >> 4) & 0x3ff, (cl >> 14) & 0x3ff, (cl >> 24) & 0x3ff, (cl >> 34) & 0x3ff
        def wrap(c, size, mode, mn, mx):
            if mode == 0: return c % size
            if mode == 1: return min(max(c, 0), size - 1)
            if mode == 2: return min(max(c, mn), mx)
            return (c & mn) | mx
    def attrs(x, y, v):
        rgba = v['rgba']
        if fst: s, t, q = v['u'] / 16.0, v['v'] / 16.0, 1.0
        else: s, t, q = v['s'], v['t'], v['q']
        return [float(v['z']), rgba & 255, (rgba >> 8) & 255, (rgba >> 16) & 255, rgba >> 24, s, t, q, float(v['f'])]
    if sprite:
        (x0, y0, v0), (x1, y1, v1) = vs
        a0, a1 = attrs(x0, y0, v0), attrs(x1, y1, v1)
        xa, xb = sorted((x0, x1)); ya, yb = sorted((y0, y1))
        pix = []
        for py in range(max(math.ceil(ya), sy0, 0), min(math.ceil(yb), sy1 + 1, H)):
            for px in range(max(math.ceil(xa), sx0, 0), min(math.ceil(xb), sx1 + 1, W)):
                fx_ = (px - x0) / (x1 - x0) if x1 != x0 else 0; fy_ = (py - y0) / (y1 - y0) if y1 != y0 else 0
                at = a1[:]; at[5] = a0[5] + (a1[5] - a0[5]) * fx_; at[6] = a0[6] + (a1[6] - a0[6]) * fy_; at[7] = a1[7]; at[0] = a1[0]
                pix.append((px, py, at))
    else:
        (x0, y0, v0), (x1, y1, v1), (x2, y2, v2) = vs
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if area == 0: return
        a0, a1, a2 = attrs(x0, y0, v0), attrs(x1, y1, v1), attrs(x2, y2, v2)
        if not iip: a0[1:5] = a1[1:5] = a2[1:5]
        pix = []
        for py in range(max(math.ceil(min(y0, y1, y2)), sy0, 0), min(math.ceil(max(y0, y1, y2)), sy1 + 1, H)):
            for px in range(max(math.ceil(min(x0, x1, x2)), sx0, 0), min(math.ceil(max(x0, x1, x2)), sx1 + 1, W)):
                w0 = ((x1 - px) * (y2 - py) - (x2 - px) * (y1 - py)) / area
                w1 = ((x2 - px) * (y0 - py) - (x0 - px) * (y2 - py)) / area
                w2 = 1 - w0 - w1
                if w0 < 0 or w1 < 0 or w2 < 0: continue
                pix.append((px, py, [w0 * a + w1 * b + w2 * c for a, b, c in zip(a0, a1, a2)]))
    for px, py, at in pix:
        i = py * W + px; z = int(at[0])
        if zte and ztst != 1:
            if ztst == 0 or (ztst == 2 and z < zb[i]) or (ztst == 3 and z <= zb[i]): continue
        r, g, b, a = at[1], at[2], at[3], at[4]
        if tme:
            q = at[7] or 1e-9
            u = int(math.floor(at[5] / q * (TW if not fst else 1))) if not fst else int(at[5]); v = int(math.floor(at[6] / q * (TH if not fst else 1))) if not fst else int(at[6])
            c = tx[wrap(v, TH, wmt, minv, maxv) % th * tw + wrap(u, TW, wms, minu, maxu) % tw]
            tr_, tg, tb, ta = c & 255, (c >> 8) & 255, (c >> 16) & 255, c >> 24
            if tfx == 0: r, g, b = r * tr_ / 128, g * tg / 128, b * tb / 128; a = a * ta / 128 if tcc else a
            elif tfx == 1: r, g, b = tr_, tg, tb; a = ta if tcc else a
            elif tfx == 2: r, g, b = r * tr_ / 128 + a, g * tg / 128 + a, b * tb / 128 + a; a = a + ta if tcc else a
            else: r, g, b = r * tr_ / 128 + a, g * tg / 128 + a, b * tb / 128 + a; a = ta if tcc else a
        r, g, b, a = min(255, r), min(255, g), min(255, b), min(255, a)
        if INT_ALPHA: a = int(a)
        if fge:
            f = at[8] / 255
            r = r * f + (fogc & 255) * (1 - f); g = g * f + ((fogc >> 8) & 255) * (1 - f); b = b * f + ((fogc >> 16) & 255) * (1 - f)
        wz = zte and not zmsk; wf = True
        if ate:
            ia = int(a)
            ok = [False, True, ia < aref, ia <= aref, ia == aref, ia >= aref, ia > aref, ia != aref][atst]
            if not ok:
                if afail == 0: continue
                if afail == 1: wz = False
                elif afail == 2: wf = False
        if wf:
            if abe:
                dst = fb[i]; dc = (dst & 255, (dst >> 8) & 255, (dst >> 16) & 255); da = dst >> 24
                sc_ = (r, g, b); C = (a, da, fix, 0)[ac]
                col = []
                for k in range(3):
                    A_ = (sc_[k], dc[k], 0, 0)[aa]; B_ = (sc_[k], dc[k], 0, 0)[ab]; D_ = (sc_[k], dc[k], 0, 0)[ad]
                    col.append(max(0, min(255, int((A_ - B_) * C / 128 + D_))))
                r, g, b = col
            fb[i] = int(r) | (int(g) << 8) | (int(b) << 16) | (int(a) << 24)
        if wz: zb[i] = z


def cmd_render(d, f, outdir, eyes):
    os.makedirs(outdir, exist_ok=True)
    prims = load_prims(d, f)
    # PNR's picture of this field: the display read at the next vblanks (shown_<f+1>.ppm is the first candidate)
    W, H = 640, 224
    for e in eyes:
        fb = render(d, prims, e / 100.0)
        rgb = bytearray()
        for c in fb: rgb += bytes((c & 255, (c >> 8) & 255, (c >> 16) & 255))
        name = os.path.join(outdir, f'field{f}_eye{e:+.1f}cm.png'); png(name, W, H, rgb); print('wrote', name)
        if e == 0:
            for g in (f, f + 1, f + 2):
                sp = os.path.join(d, f'shown_{g}.ppm')
                if not os.path.exists(sp): continue
                sw, sh, sb = ppm(sp); step = sh // H if sh >= H else 1
                for off in range(step):
                    diffs = []
                    for y in range(H):
                        sy = y * step + off
                        if sy >= sh: break
                        for x in range(min(W, sw)):
                            o = (sy * sw + x) * 3; c = fb[y * W + x]
                            diffs.append(max(abs(sb[o] - (c & 255)), abs(sb[o + 1] - ((c >> 8) & 255)), abs(sb[o + 2] - ((c >> 16) & 255))))
                    diffs.sort(); n = len(diffs)
                    print(f'  vs shown_{g}.ppm ({sw}x{sh}) rows {off}::{step}: mean |d| {sum(diffs)/n:.2f}, median {diffs[n//2]}, p95 {diffs[int(n*.95)]}, '
                          f'exact {sum(1 for x in diffs if x == 0)/n*100:.1f} %, >16: {sum(1 for x in diffs if x > 16)/n*100:.2f} %')


if __name__ == '__main__':
    c = sys.argv[1]
    if c == 'kinds': cmd_kinds(sys.argv[2], [int(x) for x in sys.argv[3:]])
    elif c == 'lag': cmd_lag(sys.argv[2], [int(x) for x in sys.argv[3:]])
    elif c == 'render': cmd_render(sys.argv[2], int(sys.argv[3]), sys.argv[4], [float(x) for x in sys.argv[5:]] or [0.0, -1.6, 1.6])

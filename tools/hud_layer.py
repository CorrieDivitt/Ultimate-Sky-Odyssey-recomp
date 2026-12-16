"""HUD layer study (own code, pure Python; docs\\HUD_LAYER.md). Reads SKYO_TAP dump files (prims_<f>.bin, tex_*.bin, shown_<f>.ppm)
and, per field: prim counts by GIF path / type / FST / TME / ABE / FRAME; the list of non-triangle and screen-space prims;
software renders (tools\\tap_analyse.py rasteriser) of: all prims, PATH1 only, PATH2+3 only (on a clear alpha-0 target, shown over a checkerboard,
plus the target's alpha channel).
Usage: python -I tools\\hud_layer.py <tapdir> <field> <outdir>
"""
import sys, os
from collections import Counter
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tap_analyse as T

W, H = 640, 224


def kind(p):
    s = T.settings(p)
    a = s.get('alpha', '-') if s['ABE'] else '-'
    return (p['path'], s['type'], 'FST' if s['FST'] else 'STQ', 'T' if s['TME'] else '-', s.get('tpsm', ''), 'ABE ' + a, f"fbp {p['frame'] & 0x1ff:x}", f"fb{p.get('fbk', 0)}")


def bbox(p):
    xs, ys = [], []
    for v in p['v']:
        x, y = T.screen(p, v); xs.append(x); ys.append(y)
    return min(xs), min(ys), max(xs), max(ys)


def to_png(fn, fb, mode):
    rgb = bytearray()
    for i, c in enumerate(fb):
        r, g, b, a = c & 255, (c >> 8) & 255, (c >> 16) & 255, c >> 24
        if mode == 'alpha':
            v = min(255, a * 2); rgb += bytes((v, v, v))
        elif mode == 'checker':   # composite over a checkerboard with the target alpha as coverage (a 0x80 = 1.0)
            x, y = i % W, i // W; bg = 200 if ((x // 8) + (y // 8)) & 1 else 90
            k = min(1.0, a / 128.0)
            rgb += bytes(int(cc * k + bg * (1 - k)) for cc in (r, g, b))
        else:
            rgb += bytes((r, g, b))
    T.png(fn, W, H, rgb)


def render_on(d, prims, bg):
    fb = [bg] * (W * H); zb = [0] * (W * H)
    for p in prims:
        t = p['attr'] & 7
        if t not in (3, 4, 5, 6): continue
        T.draw(d, p, [(*T.screen(p, v), v) for v in p['v']], fb, zb, W, H, sprite=(t == 6))
    return fb


def matte(d, prims, out, tag):
    """difference matte: the same prims over black and over white. For blends linear in Cd (Cout = k*Cd + c) this gives the
    premultiplied colour c (black pass) and the coverage 1-k, whatever the GS wrote into its own alpha channel."""
    b = render_on(d, prims, 0); w = render_on(d, prims, 0xFFFFFF)
    rgb_chk = bytearray(); rgb_a = bytearray(); cov = 0
    for i in range(W * H):
        cb = [(b[i] >> s) & 255 for s in (0, 8, 16)]; cw = [(w[i] >> s) & 255 for s in (0, 8, 16)]
        a = 1.0 - max(cw[k] - cb[k] for k in range(3)) / 255.0
        cov += a > 0.02
        x, y = i % W, i // W; bg = 200 if ((x // 8) + (y // 8)) & 1 else 90
        rgb_chk += bytes(min(255, int(cb[k] + (1 - a) * bg)) for k in range(3))
        v = int(a * 255); rgb_a += bytes((v, v, v))
    T.png(os.path.join(out, f'{tag}_matte_checker.png'), W, H, rgb_chk); T.png(os.path.join(out, f'{tag}_matte_alpha.png'), W, H, rgb_a)
    print(f'  {tag}: difference-matte coverage > 0.02 on {cov} of {W*H} pixels')


def main(d, f, out):
    os.makedirs(out, exist_ok=True)
    prims = T.load_prims(d, f)
    raw = open(os.path.join(d, f'prims_{f}.bin'), 'rb').read()
    for i, p in enumerate(prims): p['fbk'] = raw[i * T.REC + 6]
    fbps = Counter(p['frame'] & 0x1ff for p in prims)
    main_fbp = fbps.most_common(1)[0][0]
    print(f'field {f}: {len(prims)} prims; FRAME fbp counts {dict(fbps)}; main fbp {main_fbp:#x}')
    print('by path:', dict(Counter(p['path'] for p in prims)))
    for k, n in sorted(Counter(kind(p) for p in prims).items(), key=lambda kv: (kv[0][0], -kv[1])):
        print(f'  {n:5d}  path {k[0]} {k[1]:9s} {k[2]} {k[3]} {k[4]:5s} {k[5]:28s} {k[6]} {k[7]}')
    print('non-triangle / FST prims on path 1 (first 40), and all path 2/3 prims (first 80): seq type bbox tbp tex Z alpha rgba')
    n1 = n3 = 0
    for p in prims:
        s = T.settings(p)
        if p['path'] == 1 and (s['type'] in ('SPRITE', 'LINE', 'LINESTRIP', 'POINT') or s['FST']):
            n1 += 1
            if n1 > 40: continue
        elif p['path'] != 1:
            n3 += 1
            if n3 > 80: continue
        else:
            continue
        x0, y0, x1, y1 = bbox(p)
        print(f"  p{p['path']} #{p['seq']:5d} {s['type']:9s} {'FST' if s['FST'] else 'STQ'} box {x0:7.1f},{y0:6.1f}-{x1:7.1f},{y1:6.1f} tbp {p['tex0'] & 0x3fff:4x} "
              f"tme {s['TME']} abe {s['ABE']} {s.get('alpha', '')} z {[v['z'] for v in p['v']]} rgba {[hex(v['rgba']) for v in p['v']][:2]} fbp {p['frame'] & 0x1ff:x} fbk {p['fbk']} "
              f"ate {s['ATE']} {s['ATST']} aref {s['AREF']} zte {s['ZTE']} {s['ZTST']}")
    print(f'  path-1 non-tri/FST total {n1}, path 2/3 total {n3}')
    sel = {
        'all': lambda p: True,
        'p1': lambda p: p['path'] == 1,
        'p23': lambda p: p['path'] != 1,
        'p23_nofb': lambda p: p['path'] != 1 and not p['fbk'],
    }
    for name, fn in sel.items():
        ps = [p for p in prims if fn(p) and (p['frame'] & 0x1ff) == main_fbp]
        fb = T.render(d, ps, 0.0)
        to_png(os.path.join(out, f'f{f}_{name}.png'), fb, 'rgb')
        if name.startswith('p23'):
            to_png(os.path.join(out, f'f{f}_{name}_checker.png'), fb, 'checker')
            to_png(os.path.join(out, f'f{f}_{name}_alpha.png'), fb, 'alpha')
            hist = Counter(c >> 24 for c in fb)
            cov = sum(n for a, n in hist.items() if a > 0)
            print(f'  {name}: pixels with alpha>0 {cov} of {W*H}; top alpha values {hist.most_common(8)}')
    last1 = max([p['seq'] for p in prims if p['path'] == 1], default=-1)
    post = [p for p in prims if p['path'] != 1 and p['seq'] > last1 and (p['frame'] & 0x1ff) == main_fbp]
    pre = [p for p in prims if p['path'] != 1 and p['seq'] < last1]
    print(f'  path-3 prims before the last path-1 prim: {len(pre)}; after: {len(post)}')
    matte(d, post, out, f'f{f}_post')
    for g in (f + 1, f + 2):
        sp = os.path.join(d, f'shown_{g}.ppm')
        if os.path.exists(sp):
            sw, sh, sb = T.ppm(sp); T.png(os.path.join(out, f'f{f}_shown{g}.png'), sw, sh, sb[:sw * sh * 3]); break


if __name__ == '__main__':
    main(sys.argv[1], int(sys.argv[2]), sys.argv[3])

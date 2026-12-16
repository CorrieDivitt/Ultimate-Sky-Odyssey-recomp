"""Builds the HUD texture pack (docs/TEXPACK.md section 7): the 146 HUD and menu textures of GAGE.AIM, SYSIME.AIM, PT_ED.AIM, MENU0.AIM, MENU1.AIM at 4x, BC7, full mip chain,
in the pack format of section 3 (version 1), keyed by the renderer's texture key. Pictures stay under build\\ (git-ignored).

usage (GPU: through tools/helper_run.py; the venv python of docs/TEXPACK.md section 1):
  python tools/helper_run.py -- <venv python> -I tools/texpack/hud_pack.py --model o3 --out build/texpack/skyo_hud_o3.pack
--model o1|o2|o3|plain   o1 = parts (two measured dials redrawn, the rest o2), o2 = line-art model, o3 = game-texture model (see hud_upscale.py for licences)
--weights DIR            folder with the downloaded weights (default build/inv_hud/dl; sha256 checked; the tool never copies or downloads them)
--plain FILE             names of textures that get the plain enlargement (default tools/texpack/hud_plain.txt, one name per line, # comments)
--photos land|same       photographs and maps: land method (PBRify V4, strength 0.7; default) or the same model as the rest
--joins FILE             strips that belong together, see tools/texpack/hud_joins.txt (default; no real joins found in the five files)
Resumable: every finished texture is cached in build/texpack/work_hud/<model>_<pipeline>/ ; run the same line again to continue."""
import argparse, os, sys, time
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl, hudsrc as hs, hud_upscale as hu
import build_pack as bp
import upscale as us

HERE = os.path.dirname(os.path.abspath(__file__))
PIPE = 'h1'          # changes when the processing changes (part of the work folder name and of the pack's model text)
BUILDER_VERSION = 101   # 1 = land / object pack builder, 101 = HUD pack builder

def read_list(path):
    if not os.path.exists(path): return []
    return [l.split('#')[0].strip() for l in open(path) if l.split('#')[0].strip()]

def read_plain(path, model):
    """lines "<name> [o1,o2,o3]": the plain enlargement for that texture (for the listed models only; no list = every model)"""
    out = set()
    for l in read_list(path):
        f = l.split()
        if len(f) == 1 or model in f[1].split(','): out.add(f[0])
    return out

def read_joins(path, by_name):
    """lines: <left or top name> <right or bottom name> h|v  ->  {name: {'l'|'r'|'t'|'b': RGBA}}"""
    J = {}
    for l in read_list(path):
        a, b, ax = l.split()
        if a not in by_name or b not in by_name: raise SystemExit('joins: unknown texture in line "%s"' % l)
        A, B = by_name[a]['rgba'], by_name[b]['rgba']
        if ax == 'h': J.setdefault(a, {})['r'] = B; J.setdefault(b, {})['l'] = A
        else: J.setdefault(a, {})['b'] = B; J.setdefault(b, {})['t'] = A
    return J

def box_to(c, w, h):
    """area average of float (H, W, C) to (h, w); sizes may be any (the mip sizes are floor(size / 2))"""
    return hu.resize(c, (w, h), Image.BOX)

def make_levels(big, a0):
    """big: float (4h, 4w, 4) colour 0..255 + alpha 0..255 ; a0: the original RGBA uint8 (alpha 0..128).
    -> list of float RGBA levels: [4x, 2x (box of the 4x), the ORIGINAL, then box mips of the original] down to 1x1, sizes max(1, (4w) >> level) (docs/TEXPACK.md section 3: level 2 is the original size)"""
    h, w = a0.shape[:2]; W, H = w * 4, h * 4
    def prem(x): return np.concatenate([x[:, :, :3] * (x[:, :, 3:4] + 1e-3), x[:, :, 3:4]], 2)
    def unprem(x): return np.concatenate([x[:, :, :3] / (x[:, :, 3:4] + 1e-3), x[:, :, 3:4]], 2)
    has_a = not (a0[:, :, 3].min() == a0[:, :, 3].max())
    org = np.concatenate([a0[:, :, :3].astype(np.float32), (a0[:, :, 3:4].astype(np.float32) * 255 / 128)], 2)
    def red(x, ww, hh):
        if has_a:
            p = prem(x); r = np.stack([hu.resize(p[:, :, c], (ww, hh), Image.BOX) for c in range(4)], 2)
            # colour weighted by alpha; where nothing is visible keep the plain average
            c = r[:, :, :3] / (r[:, :, 3:4] + 1e-3); plain = hu.resize(x[:, :, :3], (ww, hh), Image.BOX); vis = (r[:, :, 3:4] > 1.0)
            return np.concatenate([np.where(vis, c, plain), r[:, :, 3:4]], 2)
        return np.concatenate([hu.resize(x[:, :, :3], (ww, hh), Image.BOX), x[:, :, 3:4][:1, :1].repeat(hh, 0).repeat(ww, 1)], 2)
    lv = [big, red(big, 2 * w, 2 * h), org]; c = org
    while c.shape[0] > 1 or c.shape[1] > 1:
        ww, hh = max(1, c.shape[1] // 2), max(1, c.shape[0] // 2); c = red(c, ww, hh); lv.append(c)
    assert [(x.shape[1], x.shape[0]) for x in lv] == [(max(1, W >> l), max(1, H >> l)) for l in range(len(lv))], 'mip sizes differ from the pack format'
    return lv

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--model', default='o3', choices=['o1', 'o2', 'o3', 'plain']); ap.add_argument('--weights', default=hu.DEFAULT_WEIGHTS)
    ap.add_argument('--font', default=os.path.join(tl.BUILD, 'inv_hud', 'dl', 'font', 'Arimo.ttf'), help='Arimo (OFL) for model o1')
    ap.add_argument('--out', default=''); ap.add_argument('--work', default=os.path.join(tl.BUILD, 'texpack', 'work_hud'))
    ap.add_argument('--plain', default=os.path.join(HERE, 'hud_plain.txt')); ap.add_argument('--joins', default=os.path.join(HERE, 'hud_joins.txt'))
    ap.add_argument('--photos', default='land', choices=['land', 'same']); ap.add_argument('--only', default='', help='comma separated names (e.g. GAGE:703b0)'); ap.add_argument('--limit', type=int, default=0)
    ap.add_argument('--bc7-uber', type=int, default=2); ap.add_argument('--bc7-partitions', type=int, default=64); ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--device', default='cuda'); ap.add_argument('--no-pack', action='store_true')
    a = ap.parse_args(); a.strength = 0.0; t0 = time.time()
    if not a.out: a.out = os.path.join(tl.BUILD, 'texpack', 'skyo_hud_%s.pack' % a.model)
    S = hs.load_all(); by_name = {s['name']: s for s in S}
    for s in S: s['key'] = tl.tex_key(s['w'], s['h'], s['rgba']); s['wrapu'] = s['wrapv'] = False
    if len({s['key'] for s in S}) != len(S): raise SystemExit('two sources with one key: the pack needs distinct keys')
    plain = read_plain(a.plain, a.model); photos = set(hs.PHOTOS); J = read_joins(a.joins, by_name)
    for n in list(plain) + list(photos):
        if n not in by_name: raise SystemExit('unknown texture name %s' % n)
    print('sources: %d HUD / menu textures (%d texels); photographs %d, plain %d, joined %d; %.0f s' % (len(S), sum(s['w'] * s['h'] for s in S), len(photos), len(plain), len(J), time.time() - t0), flush=True)
    work = os.path.join(a.work, '%s_%s_%s_u%d_p%d' % (a.model, PIPE, a.photos, a.bc7_uber, a.bc7_partitions)); os.makedirs(work, exist_ok=True)
    fn = lambda s: os.path.join(work, '%016x.lv' % s['key'])
    todo = [s for s in S if not os.path.exists(fn(s)) and (not a.only or s['name'] in a.only.split(','))]
    if a.limit: todo = todo[:a.limit]
    print('to do: %d (work folder %s)' % (len(todo), work), flush=True)
    if todo:
        net = None; v4 = None
        if a.model in ('o1', 'o2', 'o3') and any(s['name'] not in plain and (s['name'] not in photos or a.photos == 'same') for s in todo):
            net = hu.Net('o2' if a.model == 'o1' else a.model, a.weights, device=a.device)
        if a.photos == 'land' and any(s['name'] in photos for s in todo):
            v4 = us.Upscaler('v4', a.device)
        for i, s in enumerate(todo):
            t = time.time(); r = s['rgba']; nm = s['name']
            if nm in plain or a.model == 'plain': big = hu.plain4x(r); how = 'plain'
            elif nm in photos and a.photos == 'land':
                al = r[:, :, 3].astype(np.float32); rgb = hu.bleed(r[:, :, :3], r[:, :, 3])
                c4 = v4.rgb4x(rgb, False, False, 0.7)
                A4 = us.alpha4x(al) * 255.0 / 128.0 if not (al.min() == al.max()) else np.full((r.shape[0] * 4, r.shape[1] * 4), al.flat[0] * 255.0 / 128.0, np.float32)
                big = np.dstack([c4, A4]).astype(np.float32); how = 'land V4 0.7'
            else:
                big = hu.upscale(r, net, J.get(nm)); how = a.model
                if a.model == 'o1' and nm in hu.DIAL:
                    if not os.path.exists(a.font): raise SystemExit('model o1 needs the font %s (Arimo, OFL)' % a.font)
                    big = hu.dial(r, hu.DIAL[nm], big, a.font); how = 'o1 redraw'
            lv = make_levels(big, r); blocks = us_encode(lv, a)
            bp.save_levels(fn(s), blocks)
            print('%3d/%d %-14s %4dx%-4d %-12s %.1f s' % (i + 1, len(todo), nm, s['w'], s['h'], how, time.time() - t), flush=True)
        if net is not None and net.tiles: print('tiled runs: %d' % net.tiles)
    if a.no_pack: return
    missing = [s for s in S if not os.path.exists(fn(s))]
    if missing: print('%d textures not done yet: no pack written' % len(missing)); return
    bp.BUILDER_VERSION = BUILDER_VERSION; bp.PIPE = '%s_%s' % (a.model, PIPE); a.model = 'hud'    # header text "hud/<model>_<pipeline>"
    order = {s['key']: i for i, s in enumerate(S)}
    aim_ref = [(s['key'], i) for i, s in enumerate(S)]       # HUD pack: the "aim" table lists the 146 sources in decode order (hudsrc.load_all)
    bp.write_pack(a.out, S, [], [], aim_ref, fn, a)
    # side file with the names (index = source order): plain text, no game data
    with open(a.out + '.names.txt', 'w') as f:
        for i, s in enumerate(S): f.write('%d %s %016x %dx%d%s\n' % (i, s['name'], s['key'], s['w'], s['h'], ' photo' if s['name'] in photos else ''))
    print('total %.0f s' % (time.time() - t0))

def us_encode(lv, a):
    return [tl.bc7_encode(np.clip(l + 0.5, 0, 255).astype(np.uint8), a.bc7_uber, a.bc7_partitions, 0, a.threads) for l in lv]

if __name__ == '__main__':
    main()

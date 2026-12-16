"""Run-time key check for the HUD pack (docs/TEXPACK.md section 7). Own code, reads only.
Input: recorded SKYO_TAP dumps (folders with prims_<field>.bin and tex_<hash>.bin: the draws with their TEX0 and the textures as the renderer gets them).
For every texture the game presented it computes the renderer's key (hash version 1, as the pack uses it), and compares with the decoded HUD sources:
  key        the texture IS a source texture (same size, same pixels): the pack answers by key
  crop       the texture is larger (power of two, TW/TH) and its top-left w0 x h0 corner equals a source (leftovers of other uploads around it): key misses, lookup by the crop key hits
  crop-pal   same, but another palette (the index picture is the same, the colours differ)
  inside     the texture is smaller than a source and equals a part of it
  none       no HUD source (land, objects, effects, plane skins, frame-buffer copies, ...)
Draws are counted from the prim records (textured prims, one record per primitive).
usage: python -I tools/texpack/hud_keys.py [--out build/texpack/hud_keys.txt] [dump folder ...]   (default: every folder under build\\ with prims_*.bin)"""
import argparse, collections, glob, os, struct, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl, hudsrc as hs
REC = 248

def prims(d, f):
    raw = open(f, 'rb').read(); out = []
    for o in range(0, len(raw) - REC + 1, REC):
        r = raw[o:o + REC]
        magic, path, n = struct.unpack_from('<IBB', r, 0)
        if magic != 0x31504B53: continue
        regs = struct.unpack_from('<13Q', r, 8); attr, prim, tex0, clamp = regs[0], regs[1], regs[2], regs[3]
        tex, seq = struct.unpack_from('<QI', r, 112)
        if not (attr >> 4) & 1: continue
        fst = (attr >> 8) & 1; uv = []
        for i in range(n):
            x, y, z, s, t, q, u, v, rgba, fog = struct.unpack_from('<3I3f4I', r, 128 + 40 * i)
            uv.append((u / 16.0, v / 16.0) if fst else ((s / q, t / q) if q else (0, 0)))
        out.append(dict(path=path, tex=tex, tex0=tex0, clamp=clamp, fst=fst, uv=uv, type=attr & 7))
    return out

def equiv(a, b):
    """same partition of texels (palette change only): a, b uint32 arrays of equal shape"""
    ua, ia = np.unique(a, return_inverse=True); ub, ib = np.unique(b, return_inverse=True)
    if len(ua) != len(ub): return False
    pair = np.unique(ia.astype(np.int64) * len(ub) + ib)
    return len(pair) == len(ua)

def pack32(rgba): return np.ascontiguousarray(rgba).view('<u4')[:, :, 0]

def norm(rgba):
    """alpha-0 texels: colour does not count"""
    r = rgba.copy(); r[r[:, :, 3] == 0] = 0; return r

def classify(t, S):
    """-> (kind, source name, (x, y)) of the best match of texture t (dict w, h, rgba) with the sources S"""
    w, h, px = t['w'], t['h'], t['rgba']; n = norm(px); n32 = pack32(n)
    best = None
    for s in S:
        w0, h0 = s['w'], s['h']
        if w0 <= w and h0 <= h:
            crop = n[:h0, :w0]
            if np.array_equal(crop, s['norm']):
                k = 'key' if (w0 == w and h0 == h) else 'crop'
                return k, s['name'], (0, 0)
    for s in S:
        w0, h0 = s['w'], s['h']
        if w0 <= w and h0 <= h and w0 * h0 >= 256:
            c32 = n32[:h0, :w0]; s32 = s['n32']
            # palette change keeps which texels have equal colours: cheap rejection on a sample, then the full test
            if equiv(c32, s32): return ('crop-pal' if (w0 != w or h0 != h) else 'key-pal'), s['name'], (0, 0)
    if len(np.unique(n32)) < 8: return 'none', '', (0, 0)     # flat or nearly flat texture: it would "match" every plain area of a source
    for s in S:
        w0, h0 = s['w'], s['h']
        if (w0 > w or h0 > h) and w <= w0 and h <= h0 and w * h >= 256:
            s32 = s['n32']; cand = np.argwhere(s32[:h0 - h + 1, :w0 - w + 1] == n32[0, 0])
            for y, x in cand[:2000]:
                if np.array_equal(s32[y:y + h, x:x + w], n32): return 'inside', s['name'], (int(x), int(y))
    return 'none', '', (0, 0)

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('dirs', nargs='*'); ap.add_argument('--tex-dump', action='append', default=[], help='folder of SKYO_VR_TEX_DUMP files (<key>.ppm + <key>_a.pgm, textures up to 512x512, no draw counts)'); ap.add_argument('--out', default=os.path.join(tl.BUILD, 'texpack', 'hud_keys.txt')); a = ap.parse_args()
    dirs = a.dirs or sorted({os.path.dirname(f) for f in glob.glob(os.path.join(tl.BUILD, '**', 'prims_*.bin'), recursive=True)})
    S = hs.load_all()
    for s in S: s['key'] = tl.tex_key(s['w'], s['h'], s['rgba']); s['norm'] = norm(s['rgba']); s['n32'] = pack32(s['norm'])
    skeys = {s['key']: s['name'] for s in S}
    TX = {}      # renderer key -> dict(w, h, rgba, draws, dirs, tex0 set, clamp set, uv bbox)
    for d in dirs:
        hmap = {}
        for f in glob.glob(os.path.join(d, 'tex_*.bin')):
            b = open(f, 'rb').read(); w, h = struct.unpack_from('<II', b, 0)
            if len(b) != 8 + w * h * 4: continue
            px = np.frombuffer(b, np.uint8, w * h * 4, 8).reshape(h, w, 4).copy(); hmap[int(os.path.basename(f)[4:-4], 16)] = (tl.tex_key(w, h, px), w, h, px)
        for f in sorted(glob.glob(os.path.join(d, 'prims_*.bin'))):
            for p in prims(d, f):
                if p['tex'] not in hmap: continue
                k, w, h, px = hmap[p['tex']]
                t = TX.setdefault(k, dict(w=w, h=h, rgba=px, draws=0, dirs=set(), tex0=collections.Counter(), clamp=collections.Counter(), bbox=[1e9, 1e9, -1e9, -1e9], paths=collections.Counter()))
                t['draws'] += 1; t['dirs'].add(os.path.basename(os.path.dirname(d)) + '/' + os.path.basename(d)); t['paths'][p['path']] += 1
                t0 = p['tex0']; t['tex0'][(t0 & 0x3fff, (t0 >> 14) & 63, (t0 >> 20) & 63, (t0 >> 37) & 0x3fff)] += 1; t['clamp'][p['clamp'] & 15] += 1
                for u, v in p['uv']: t['bbox'] = [min(t['bbox'][0], u), min(t['bbox'][1], v), max(t['bbox'][2], u), max(t['bbox'][3], v)]
    ntap = len(TX)
    for td in a.tex_dump:
        for f in glob.glob(os.path.join(td, '*.ppm')):
            try:
                im = np.asarray(Image.open(f).convert('RGB')); al = np.asarray(Image.open(f[:-4] + '_a.pgm'))
            except Exception: continue
            h, w = im.shape[:2]; px = np.concatenate([im, al[:, :, None]], 2).astype(np.uint8); k = tl.tex_key(w, h, np.ascontiguousarray(px))
            if k not in TX: TX[k] = dict(w=w, h=h, rgba=px, draws=0, dirs={'texdump'}, tex0=collections.Counter(), clamp=collections.Counter(), bbox=[0, 0, 0, 0], paths=collections.Counter())
    print('textures from the prim dumps %d, added from texture dumps %d' % (ntap, len(TX) - ntap))
    rows = []
    for k, t in TX.items():
        kind, name, off = ('key', skeys[k], (0, 0)) if k in skeys else classify(t, S)
        if kind == 'crop':
            sn = next(x for x in S if x['name'] == name); t['cropkey_ok'] = tl.tex_key(sn['w'], sn['h'], np.ascontiguousarray(t['rgba'][:sn['h'], :sn['w']])) == sn['key']
        rows.append((kind, name, k, t))
    tot = collections.Counter(); ntex = collections.Counter()
    hud = collections.Counter(); hudn = collections.Counter()    # draws through GIF path 2 / 3 (the interface passes), or of a texture that matches a HUD source
    for kind, name, k, t in rows:
        tot[kind] += t['draws']; ntex[kind] += 1
        h = t['draws'] if kind != 'none' else t['draws'] - t['paths'].get(1, 0)
        hud[kind] += h; hudn[kind] += 1 if h else 0
    L = []
    L.append('dump folders: %d; textures drawn (distinct renderer keys): %d; textured prims: %d' % (len(dirs), len(TX), sum(tot.values())))
    L.append('HUD sources: %d (distinct keys %d)' % (len(S), len(skeys)))
    for kind in ('key', 'key-pal', 'crop', 'crop-pal', 'inside', 'none'): L.append('  %-9s textures %4d  draws %8d' % (kind, ntex[kind], tot[kind]))
    nc = [r for r in rows if r[0] == 'crop']; L.append('crop lookup: of %d cropped textures the key of the top-left (w0 x h0) corner equals the source key in %d' % (len(nc), sum(1 for r in nc if r[3].get('cropkey_ok'))))
    L.append('interface draws only (matched textures, plus unmatched ones drawn through GIF path 2 / 3):')
    for kind in ('key', 'key-pal', 'crop', 'crop-pal', 'inside', 'none'): L.append('  %-9s textures %4d  draws %8d' % (kind, hudn[kind], hud[kind]))
    L.append('')
    L.append('per HUD source: draws that hit by key / that miss (crop, crop-pal, inside), textures seen')
    per = collections.defaultdict(lambda: collections.Counter()); pert = collections.defaultdict(lambda: collections.Counter())
    for kind, name, k, t in rows:
        if kind != 'none': per[name][kind] += t['draws']; pert[name][kind] += 1
    for s in S:
        c = per.get(s['name'])
        if c: L.append('  %-14s %4dx%-4d %s' % (s['name'], s['w'], s['h'], ' '.join('%s %d draws/%d tex' % (kk, c[kk], pert[s['name']][kk]) for kk in c)))
    L.append(''); L.append('HUD sources never seen drawn in these dumps: %d' % sum(1 for s in S if s['name'] not in per))
    L.append(''); L.append('textures with a HUD source but not by key (key miss), one line each: game size, source, tex0 (tbp, tbw, psm, cbp), clamp, uv bbox, draws')
    for kind, name, k, t in sorted(rows, key=lambda r: -r[3]['draws']):
        if kind in ('key', 'none'): continue
        L.append('  %-8s %016x %4dx%-4d <- %-14s tex0 %s clamp %s bbox %s draws %d paths %s' % (kind, k, t['w'], t['h'], name, ['tbp %x tbw %d psm %x cbp %x' % x for x in t['tex0']][:2], dict(t['clamp']), [round(v) for v in t['bbox']], t['draws'], dict(t['paths'])))
    L.append(''); L.append('textures with no HUD source that were drawn through GIF path 2 / 3 (w x h, psm, draws, paths)')
    for kind, name, k, t in sorted(rows, key=lambda r: -r[3]['draws'])[:400]:
        if kind != 'none' or not (set(t['paths']) - {1}): continue
        L.append('  %016x %4dx%-4d %s draws %d paths %s tex0 %s' % (k, t['w'], t['h'], ['psm %x' % x[2] for x in t['tex0']][:2], t['draws'], dict(t['paths']), ['tbp %x tbw %d' % x[:2] for x in t['tex0']][:2]))
        if len([1 for x in L if x.startswith('  ') and False]) > 30: break
    os.makedirs(os.path.dirname(a.out), exist_ok=True); open(a.out, 'w').write('\n'.join(L) + '\n'); print('\n'.join(L[:60]))

if __name__ == '__main__':
    main()

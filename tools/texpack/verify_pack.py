"""Opens a texture pack, checks every index entry and every entry's data, and writes a contact sheet (game art: stays under build/).
  python -I tools/texpack/verify_pack.py build/texpack/skyo_tex.pack [--sheet build/texpack/contact.png] [--sources] [--run-dump build/inv_flare/out/texd]
Checks: header and offsets inside the file; key table sorted and unique; each entry: mip count / sizes add up, data inside the file, crc32 matches, level 0 and the original-size level decode;
land / far-object / IMAGE.AIM tables point at valid entries and their key maps to the same entry; --sources also recomputes the renderer keys of the sources and compares them with the tables;
--run-dump (folder of recorded run-time textures, optional) reports how many of the recorded keys the pack would answer."""
import argparse, glob, os, sys, zlib
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('pack'); ap.add_argument('--sheet', default=''); ap.add_argument('--sources', action='store_true'); ap.add_argument('--run-dump', default='')
    ap.add_argument('--hud', action='store_true', help='HUD pack: recompute the keys of the 146 decoded HUD sources, compare size / keys, level 2 (the original) against the source, the 4x box mean against the source')
    ap.add_argument('--alpha-sheet', default='', help='picture of cut-out / graded alpha entries: original size level (the original) against level 0'); ap.add_argument('--tiles', type=int, default=96, help='entries on the contact sheet'); a = ap.parse_args()
    P = tl.Pack(a.pack); bad = []; size = os.path.getsize(a.pack)
    print('pack %s: version %d, hash version %d, builder %d, model %s, strength %.2f, upscale x%d, source sha256 %s' % (a.pack, P.version, P.hash_version, P.builder_version, P.model, P.strength, P.upscale, P.source_sha256[:16]))
    print('entries %d, keys %d, land indices %d, far-object indices %d, IMAGE.AIM indices %d, file %.1f MB' % (P.n_entries, P.n_keys, P.n_land, P.n_obj, P.n_aim, size / 1e6))
    if P.file_size != size: bad.append('file size %d != header %d' % (size, P.file_size))
    if not np.all(np.diff(P.keys.astype(np.float64)) >= 0) or len(set(P.keys.tolist())) != len(P.keys): bad.append('key table not sorted / not unique')
    if (P.key_entry >= P.n_entries).any(): bad.append('key table points past the entry table')
    tot_texels = 0
    for i, e in enumerate(P.entries):
        lay = P.mip_layout(e)
        if e['nmips'] != len(tl.Pack.level_dims(e['w'], e['h'], 64)[:0]) + int(np.log2(max(e['w'], e['h']))) + 1: bad.append('entry %d: mip count %d' % (i, e['nmips']))
        if sum(s for _, _, _, s in lay) != e['size']: bad.append('entry %d: sizes do not add up' % i); continue
        if e['off'] + e['size'] > size: bad.append('entry %d: data past the end of the file' % i); continue
        P.f.seek(e['off']); d = P.f.read(e['size'])
        if zlib.crc32(d) != e['crc']: bad.append('entry %d: crc mismatch' % i); continue
        if e['w'] != e['w0'] * 4 or e['h'] != e['h0'] * 4: bad.append('entry %d: not 4x' % i)
        for l in (0, 2):
            w, h, o, s = lay[l]; img = tl.bc7_decode(d[o - e['off']:o - e['off'] + s], w, h)
            if img.size == 0: bad.append('entry %d level %d empty' % (i, l))
        tot_texels += e['w0'] * e['h0']
    for name, tab in (('land', P.land), ('far-object', P.obj), ('IMAGE.AIM', P.aim)):
        miss = 0
        for j, (k, ei) in enumerate(tab):
            if ei == 0xFFFFFFFF: miss += 1; continue
            if ei >= P.n_entries: bad.append('%s %d: entry %d out of range' % (name, j, ei)); continue
            if P.lookup(k) != ei: bad.append('%s %d: key %016x does not map to entry %d' % (name, j, k, ei))
        print('%s table: %d indices, %d without a texture' % (name, len(tab), miss))
    if a.sources:
        import build_pack as bp
        T = tl.read_farland(); wrong = sum(1 for i, t in enumerate(T) if P.land[i][0] != t['key'])
        print('sources: %d land keys recomputed, %d differ' % (len(T), wrong)); bad += ['land key differs'] * wrong
    if a.hud:
        import hudsrc as hs
        S = hs.load_all(); worst2 = 0.0; worst0 = 0.0; wn2 = wn0 = ''; nbad = 0
        if len(S) != P.n_aim: bad.append('hud: %d sources decoded, pack lists %d' % (len(S), P.n_aim))
        for i, s in enumerate(S):
            key = tl.tex_key(s['w'], s['h'], s['rgba']); k, ei = P.aim[i]
            if k != key: bad.append('hud %s: key differs' % s['name']); nbad += 1; continue
            e = P.entries[ei]
            if (e['w0'], e['h0']) != (s['w'], s['h']): bad.append('hud %s: size differs' % s['name']); continue
            w2, h2, d2 = P.read_level(e, 2); o = tl.bc7_decode(d2, w2, h2).astype(np.float32); r = s['rgba'].astype(np.float32); al = r[:, :, 3] / 128.0
            err2 = (np.abs(o[:, :, :3] - r[:, :, :3]).mean(2) * al).sum() / max(al.sum(), 1e-3)      # colour error of the original-size level (BC7 only), weighted by alpha
            w0, h0, d0 = P.read_level(e, 0); u = tl.bc7_decode(d0, w0, h0).astype(np.float32)
            ub = u.reshape(h2, 4, w2, 4, 4).mean((1, 3)); ua = ub[:, :, 3] / 255.0; wgt = np.minimum(al, ua)
            err0 = (np.abs(ub[:, :, :3] - r[:, :, :3]).mean(2) * wgt).sum() / max(wgt.sum(), 1e-3)  # 4x level reduced against the source: colour drift of the upscale
            aerr = np.abs(ub[:, :, 3] - r[:, :, 3] * 255 / 128).mean()
            if err2 > worst2: worst2, wn2 = err2, s['name']
            if err0 > worst0: worst0, wn0 = err0, s['name']
            if err2 > 6 or err0 > 25 or aerr > 25: bad.append('hud %s: level 2 colour error %.1f, 4x reduced colour error %.1f, alpha error %.1f' % (s['name'], err2, err0, aerr))
        print('hud: %d sources, keys equal in the aim table: %d; worst level-2 colour error %.2f (%s), worst 4x-reduced colour drift %.2f (%s) (0..255 levels)' % (len(S), len(S) - nbad, worst2, wn2, worst0, wn0))
    if a.run_dump:
        ks = [os.path.basename(f)[:16] for f in glob.glob(os.path.join(a.run_dump, '*.ppm'))]
        hit = sum(P.lookup(int(k, 16)) >= 0 for k in ks); print('recorded run: %d of %d textures would be answered by the pack' % (hit, len(ks)))
    print('source texels covered: %.1f M; %d problems' % (tot_texels / 1e6, len(bad)))
    for b in bad[:30]: print('  PROBLEM', b)
    if a.sheet:
        from PIL import Image
        rng = np.random.default_rng(0); pick = sorted(rng.choice(P.n_entries, min(a.tiles, P.n_entries), replace=False)); cols = 12; S = 128
        rows = (len(pick) + cols - 1) // cols; sheet = np.full((rows * S, cols * S, 3), 40, np.uint8)
        yy, xx = np.mgrid[0:S, 0:S]; chk = (((yy // 8) + (xx // 8)) % 2 * 60 + 100).astype(np.float32)[:, :, None]
        for n, i in enumerate(pick):
            e = P.entries[i]; w, h, d = P.read_level(e, 0); img = tl.bc7_decode(d, w, h).astype(np.float32)
            from PIL import Image as I
            im = I.fromarray(np.clip(img, 0, 255).astype(np.uint8), 'RGBA'); im.thumbnail((S, S), I.LANCZOS); t = np.asarray(im).astype(np.float32)
            al = t[:, :, 3:4] / 255.0; t = t[:, :, :3] * al + chk[:t.shape[0], :t.shape[1]] * (1 - al)
            y, x = divmod(n, cols); sheet[y * S:y * S + t.shape[0], x * S:x * S + t.shape[1]] = t.astype(np.uint8)
        Image.fromarray(sheet).save(a.sheet); print('contact sheet', a.sheet, '(%d entries)' % len(pick))
    if a.alpha_sheet:
        from PIL import Image
        al = [i for i, e in enumerate(P.entries) if e['flags'] & 1 and e['w0'] >= 32][:8]; S = 256; rows = []
        yy, xx = np.mgrid[0:S, 0:S]; chk = (((yy // 16) + (xx // 16)) % 2 * 60 + 90).astype(np.float32)[:, :, None]
        def show(img):
            im = Image.fromarray(img, 'RGBA').resize((S, S), Image.NEAREST if img.shape[0] < S else Image.LANCZOS); t = np.asarray(im).astype(np.float32); k = t[:, :, 3:4] / 255.0
            return (t[:, :, :3] * k + chk * (1 - k)).astype(np.uint8)
        for i in al:
            e = P.entries[i]; w2, h2, d2 = P.read_level(e, 2); w0, h0, d0 = P.read_level(e, 0)
            o = tl.bc7_decode(d2, w2, h2); u = tl.bc7_decode(d0, w0, h0)
            print('alpha entry %d (%dx%d): coverage alpha>=128/255  original %.4f  4x %.4f' % (i, w2, h2, (o[:, :, 3] >= 128).mean(), (u[:, :, 3] >= 128).mean()))
            rows.append(np.concatenate([show(o), show(u)], 1))
        if rows: Image.fromarray(np.concatenate([np.concatenate(rows[k:k + 2], 1) if len(rows[k:k + 2]) == 2 else np.concatenate(rows[k:k + 1] + [np.zeros_like(rows[0])], 1) for k in range(0, len(rows), 2)], 0)).save(a.alpha_sheet)
        print('alpha sheet', a.alpha_sheet, '(each pair: original | 4x, over a checkerboard)')
    sys.exit(1 if bad else 0)

if __name__ == '__main__':
    main()

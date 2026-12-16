"""Feedback-prim re-score of one field (own code, pure Python; uses tools/tap_analyse.py).
Skeptic 6 bar (docs/HYPOTHESES.md): re-render with feedback prims excluded, scored over pixels where the feedback alpha = 0, vs the
prototype's data under the same mask against the same GPU picture (+0.5). Feedback prims = byte 6 of the prim record (SKYO_TAP_FEEDBACK=1).
Usage: python -I tools/feedback_score.py <tagged_tapdir> <prototype_tapdir> <picture.ppm> <field> [outdir] [--int-alpha] [--thr N]
  --int-alpha: diagnostic, source alpha truncated to an integer before blending (GS behaviour); --thr N: diagnostic mask As <= N instead of As = 0.
"""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import tap_analyse as T

W, H = 640, 224


def load_flags(d, f):
    raw = open(os.path.join(d, f'prims_{f}.bin'), 'rb').read()
    return [raw[o + 6] for o in range(0, len(raw) - T.REC + 1, T.REC)]


def alpha_cover(d, prims):
    """per pixel: None if no feedback prim covers it, else the max source alpha (as tap_analyse.draw computes As) over the feedback prims"""
    out = [None] * (W * H)
    for p in prims:
        q = dict(p); q['attr'] = p['attr'] & ~0x40; q['test'] = p['test'] & ~0x10001   # no blend, no alpha/Z test: just As per pixel
        t = q['attr'] & 7
        if t not in (3, 4, 5, 6): continue
        vs = [(*T.screen(q, v), v) for v in q['v']]
        buf = [-1] * (W * H); zb = [0] * (W * H)
        T.draw(d, q, vs, buf, zb, W, H, sprite=(t == 6))
        for i, c in enumerate(buf):
            if c != -1:
                a = c >> 24
                out[i] = a if out[i] is None else max(out[i], a)
    return out


def score(fb, pic, mask):
    sw, sh, sb = pic; step = sh // H
    res = []
    for off in range(step):
        diffs = []
        for y in range(H):
            for x in range(W):
                i = y * W + x
                if mask is not None and not mask[i]: continue
                o = ((y * step + off) * sw + x) * 3; c = fb[i]
                diffs.append(max(abs(sb[o] - (c & 255)), abs(sb[o + 1] - ((c >> 8) & 255)), abs(sb[o + 2] - ((c >> 16) & 255))))
        diffs.sort(); n = len(diffs)
        res.append((off, n, sum(diffs) / n if n else float('nan'), diffs[n // 2] if n else 0, diffs[int(n * .95)] if n else 0))
    return res


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    thr = int(sys.argv[sys.argv.index('--thr') + 1]) if '--thr' in sys.argv else 0
    if '--thr' in sys.argv: args.remove(str(thr))
    T.INT_ALPHA = '--int-alpha' in sys.argv
    print(f'INT_ALPHA {T.INT_ALPHA}, mask As <= {thr}')
    tag, proto, picf, f = args[0], args[1], args[2], int(args[3])
    out = args[4] if len(args) > 4 else None
    P = T.load_prims(tag, f); flags = load_flags(tag, f)
    Q = T.load_prims(proto, f)
    fbp = [p for p, k in zip(P, flags) if k]; rest = [p for p, k in zip(P, flags) if not k]
    print(f'field {f}: {len(P)} prims, {len(fbp)} tagged feedback (seq {[p["seq"] for p in fbp]}); prototype {len(Q)} prims')
    same = len(P) == len(Q) and all(a['tex0'] == b['tex0'] and a['attr'] == b['attr'] and [v['x'] for v in a['v']] == [v['x'] for v in b['v']] for a, b in zip(P, Q))
    print('prim streams identical apart from texture hashes:', same)
    cov = alpha_cover(tag, fbp)
    covered = sum(1 for a in cov if a is not None)
    hist = {}
    for a in cov:
        if a is not None: hist[a] = hist.get(a, 0) + 1
    mask = [a is None or a <= thr for a in cov]
    print(f'feedback coverage {covered}/{W*H} px; mask (no feedback or As <= thr): {sum(mask)} px = {sum(mask)/(W*H)*100:.2f} %; '
          f'covered with As=0: {hist.get(0, 0)}; As range {min(hist) if hist else "-"}..{max(hist) if hist else "-"}')
    pic = T.ppm(picf)
    fb_excl = T.render(tag, rest, 0.0)
    fb_proto = T.render(proto, Q, 0.0)
    fb_incl = T.render(tag, P, 0.0)
    qmap = {q['seq']: q for q in Q}
    P2 = [dict(p, tex=qmap[p['seq']]['tex']) if k else p for p, k in zip(P, flags)]
    fb_incl_proto = []
    T.TEX.clear()
    # textures of the swapped prims live in the prototype dir: render those prims from there
    def render_mixed():
        fbuf = [0] * (W * H); zb = [0] * (W * H)
        for p, k in zip(P2, flags):
            t = p['attr'] & 7
            if t not in (3, 4, 5, 6): continue
            vs = [(*T.screen(p, v), v) for v in p['v']]
            T.draw(proto if k else tag, p, vs, fbuf, zb, W, H, sprite=(t == 6))
        return fbuf
    fb_incl_proto = render_mixed()
    rows = [('excluded, masked [BAR]', fb_excl, mask), ('prototype data, masked [BAR ref]', fb_proto, mask),
            ('excluded, unmasked', fb_excl, None), ('prototype data, unmasked', fb_proto, None),
            ('including, shadow texture, unmasked', fb_incl, None), ('including, prototype texture, unmasked', fb_incl_proto, None),
            ('including, prototype texture, masked', fb_incl_proto, mask)]
    for name, buf, m in rows:
        for off, n, mean, med, p95 in score(buf, pic, m):
            print(f'  {name:42s} rows {off}::2  n {n:6d}  mean |d| {mean:7.2f}  median {med:3d}  p95 {p95:3d}')
    if out:
        os.makedirs(out, exist_ok=True)
        for name, buf in (('excluded', fb_excl), ('proto', fb_proto)):
            rgb = bytearray()
            for c in buf: rgb += bytes((c & 255, (c >> 8) & 255, (c >> 16) & 255))
            T.png(os.path.join(out, f'field{f}_{name}.png'), W, H, rgb)
        rgb = bytearray()
        for a in cov: rgb += bytes((0, 0, 0) if a is None else (min(255, a * 2),) * 3)
        T.png(os.path.join(out, f'field{f}_feedback_alpha.png'), W, H, rgb)


if __name__ == '__main__':
    main()

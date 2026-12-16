"""Builds a texture pack (docs/TEXPACK.md) from build/farland/farland.bin, build/farland/farobj.bin and IMAGE.AIM: 4x upscaled land and object textures, BC7, full mip chain,
indexed by the renderer's texture key. Everything is written under build/ (git-ignored, derived from the player's own disc).

usage (GPU / long CPU work: through tools/helper_run.py):
  python tools/helper_run.py -- <venv python> -I tools/texpack/build_pack.py --model v4 --strength 0.7 --out build/texpack/skyo_tex.pack
Resumable: every finished texture is kept in the work folder (build/texpack/work/<model>_s<strength>_bc7u<uber>/); run the same command again to continue.
Options: --model v4|span|lanczos, --strength 0..1 (blend of the network result with a plain Lanczos upscale; 1 = pure network), --only land|obj, --limit N, --keys 16-hex,... (only those), --bc7-uber 0..4.
"""
import argparse, hashlib, os, struct, sys, time, zlib
from concurrent.futures import ThreadPoolExecutor
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import texlib as tl
import upscale as us

BUILDER_VERSION = 1
HASH_VERSION = 1     # renderer key: mix(fnv(fnv(seed, w), h), hash64(rgba)), gs.cpp snapshot() shadow branch
PIPE = 'p1'          # changes when the processing changes (part of the work folder name)

def collect(aim_path, only=None):
    """-> list of source dicts (distinct keys) and (land refs, obj refs) per index: [(key, source id)]"""
    srcs = []; by_key = {}
    def add(rgba, wrapu, wrapv, tag):
        k = tl.tex_key(rgba.shape[1], rgba.shape[0], rgba)
        if k not in by_key:
            by_key[k] = len(srcs); srcs.append(dict(key=k, rgba=rgba, wrapu=wrapu, wrapv=wrapv, tag=tag))
        return k, by_key[k]
    land_ref = []; obj_ref = []
    if only in (None, 'land'):
        for i, t in enumerate(tl.read_farland()):
            rgb = t['rgba'][:, :, :3]; eu, ev = tl.edge_wrap_flags(rgb)
            wu = bool(t['usage'][0] > 0 or eu); wv = bool(t['usage'][1] > 0 or ev)
            land_ref.append(add(t['rgba'], wu, wv, 'land %d' % i))
    aim_ref = []
    if only in (None, 'obj'):
        D = tl.unzp(aim_path); E = struct.unpack_from('<688I', D, 0); aim_key = {}
        for i in range(len(E) // 2):          # every IMAGE.AIM entry the decoder can read (135 of 344): near-path objects use them all
            aim_ref.append((0, 0xFFFFFFFF))
            if not E[2 * i + 1]: continue
            try: raw = tl.aim_raw(D, E, i)
            except Exception: continue
            al = raw[:, :, 3]; rgb = us.bleed(raw[:, :, :3], al); eu, ev = tl.edge_wrap_flags(rgb)
            aim_ref[i] = add(raw, bool(eu), bool(ev), 'aim %d' % i)
        for i, t in enumerate(tl.read_farobj_textures()):   # the textures far objects use (index = farobj.bin texture table)
            raw = tl.aim_raw(D, E, t['aim']); chk = raw.copy(); chk[chk[:, :, 3] == 0] = 0
            if raw.shape != t['black'].shape or not np.array_equal(chk, t['black']):
                raise SystemExit('object texture %d (AIM %d): decode differs from farobj.bin (wrong IMAGE.AIM?)' % (i, t['aim']))
            obj_ref.append(aim_ref[t['aim']])
    return srcs, land_ref, obj_ref, aim_ref

def save_levels(path, blocks):
    tmp = path + '.tmp'
    with open(tmp, 'wb') as f:
        f.write(struct.pack('<I', len(blocks)))
        for b in blocks: f.write(struct.pack('<I', len(b)))
        for b in blocks: f.write(b)
    os.replace(tmp, path)

def load_levels(path):
    d = open(path, 'rb').read(); n = struct.unpack_from('<I', d, 0)[0]; sz = struct.unpack_from('<%dI' % n, d, 4); o = 4 + 4 * n; out = []
    for s in sz: out.append(d[o:o + s]); o += s
    return out

def process(src, up, strength, uber, part, threads):
    r = src['rgba']; assert (r.shape[1] & (r.shape[1] - 1)) == 0 and (r.shape[0] & (r.shape[0] - 1)) == 0, 'non power of two texture'
    lv = us.build_levels(r, src['wrapu'], src['wrapv'], up, strength)
    return us.encode_levels(lv, uber, part, threads)

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--model', default='v4', choices=['v4', 'span', 'lanczos']); ap.add_argument('--strength', type=float, default=0.7)
    ap.add_argument('--out', default=os.path.join(tl.BUILD, 'texpack', 'skyo_tex.pack')); ap.add_argument('--work', default=os.path.join(tl.BUILD, 'texpack', 'work'))
    ap.add_argument('--aim', default=os.path.join(tl.ROOT, 'extracted', 'disc', 'EDAT', 'IMAGE.AIM'))
    ap.add_argument('--only', choices=['land', 'obj']); ap.add_argument('--limit', type=int, default=0); ap.add_argument('--keys', default='')
    ap.add_argument('--bc7-uber', type=int, default=1); ap.add_argument('--bc7-partitions', type=int, default=32); ap.add_argument('--threads', type=int, default=8)
    ap.add_argument('--device', default='cuda'); ap.add_argument('--no-pack', action='store_true', help='fill the work folder only')
    a = ap.parse_args()
    t0 = time.time()
    srcs, land_ref, obj_ref, aim_ref = collect(a.aim, a.only)
    print('sources: %d distinct textures (land %d indices, far-object %d indices, IMAGE.AIM %d of %d entries decoded); %.0f s' % (len(srcs), len(land_ref), len(obj_ref), sum(1 for k, e in aim_ref if e != 0xFFFFFFFF), len(aim_ref), time.time() - t0), flush=True)
    s_tag = int(round(a.strength * 100)) if a.model != 'lanczos' else int(round(a.strength * 100))
    work = os.path.join(a.work, '%s_%s_s%03d_u%d_p%d' % (PIPE, a.model, s_tag, a.bc7_uber, a.bc7_partitions)); os.makedirs(work, exist_ok=True)
    fn = lambda s: os.path.join(work, '%016x.lv' % s['key'])
    todo = [s for s in srcs if not os.path.exists(fn(s))]
    if a.keys: ks = set(int(k, 16) for k in a.keys.split(',')); todo = [s for s in srcs if s['key'] in ks and not os.path.exists(fn(s))]
    todo.sort(key=lambda s: s['rgba'].shape[0] * s['rgba'].shape[1])
    if a.limit: todo = todo[:a.limit]
    print('to do: %d (work folder %s)' % (len(todo), work), flush=True)
    if todo:
        up = us.Upscaler(a.model, a.device)
        ex = ThreadPoolExecutor(1); pend = []; done = 0; texels = 0; tg = 0.0; tb = 0.0
        def enc(s, lv):
            t = time.time(); b = us.encode_levels(lv, a.bc7_uber, a.bc7_partitions, a.threads); save_levels(fn(s), b); return time.time() - t
        for s in todo:
            t = time.time(); r = s['rgba']
            lv = us.build_levels(r, s['wrapu'], s['wrapv'], up, a.strength); tg += time.time() - t
            pend.append(ex.submit(enc, s, lv)); texels += r.shape[0] * r.shape[1]; done += 1
            while len(pend) > 2: tb += pend.pop(0).result()
            if done % 50 == 0 or done == len(todo):
                print('%d/%d  %.1f M source texels  gpu+prep %.0f s  bc7 %.0f s  elapsed %.0f s' % (done, len(todo), texels / 1e6, tg, tb, time.time() - t0), flush=True)
        for p in pend: tb += p.result()
        ex.shutdown()
        if a.device == 'cuda':
            import torch; print('peak VRAM allocated %.2f GB' % (torch.cuda.max_memory_allocated() / 1e9))
    if a.no_pack: return
    missing = [s for s in srcs if not os.path.exists(fn(s))]
    if missing:
        print('%d textures are not done yet: no pack written' % len(missing)); return
    write_pack(a.out, srcs, land_ref, obj_ref, aim_ref, fn, a)
    print('total %.0f s' % (time.time() - t0))

def write_pack(out, srcs, land_ref, obj_ref, aim_ref, fn, a):
    # entries
    sha = hashlib.sha256()
    for s in sorted(srcs, key=lambda s: s['key']): sha.update(struct.pack('<QHHBB', s['key'], s['rgba'].shape[1], s['rgba'].shape[0], s['wrapu'], s['wrapv']))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    HDR = 256; nE = len(srcs); keys = sorted(s['key'] for s in srcs); sid = {s['key']: i for i, s in enumerate(srcs)}
    off_keys = HDR; off_ent = off_keys + 12 * len(keys); off_land = off_ent + 32 * nE; off_obj = off_land + 12 * len(land_ref); off_aim = off_obj + 12 * len(obj_ref); off_data = (off_aim + 12 * len(aim_ref) + 4095) // 4096 * 4096
    f = open(out + '.tmp', 'wb'); f.write(b'\0' * off_data); ents = []
    for s in srcs:
        lv = load_levels(fn(s)); o = f.tell(); data = b''.join(lv); f.write(data)
        h, w = s['rgba'].shape[:2]; al = s['rgba'][:, :, 3]
        has_a = not (al.min() == al.max() == 128); cut = has_a and set(np.unique(al).tolist()) <= {0, 128}
        fl = (1 if has_a else 0) | (2 if s['wrapu'] else 0) | (4 if s['wrapv'] else 0) | (8 if cut else 0)
        ents.append(struct.pack('<HHHHBBHQQI', w, h, w * 4, h * 4, len(lv), fl, 0, o, len(data), zlib.crc32(data)))
        if f.tell() % 16: f.write(b'\0' * (16 - f.tell() % 16))
    size = f.tell(); f.seek(0)
    hd = bytearray(HDR); hd[:4] = tl.MAGIC
    struct.pack_into('<IIIIIIII', hd, 4, 1, HASH_VERSION, BUILDER_VERSION, len(aim_ref), nE, len(keys), len(land_ref), len(obj_ref))
    struct.pack_into('<QQQQQQQ', hd, 36, off_keys, off_ent, off_land, off_obj, off_aim, off_data, size)
    hd[96:128] = sha.digest(); hd[128:160] = (a.model + '/' + PIPE).encode().ljust(32, b'\0'); struct.pack_into('<fI', hd, 160, a.strength, 4)
    f.write(bytes(hd))
    for k in keys: f.write(struct.pack('<QI', k, sid[k]))
    f.write(b''.join(ents))
    for k, i in land_ref: f.write(struct.pack('<QI', k, i))
    for k, i in obj_ref: f.write(struct.pack('<QI', k, i))
    for k, i in aim_ref: f.write(struct.pack('<QI', k, i))
    f.close(); os.replace(out + '.tmp', out)
    print('wrote %s: %d entries, %d keys, %d land + %d far-object + %d IMAGE.AIM indices, %.1f MB' % (out, nE, len(keys), len(land_ref), len(obj_ref), len(aim_ref), size / 1e6))

if __name__ == '__main__':
    main()

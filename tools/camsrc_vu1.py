"""SKYO_TAP camsrc: which EE matrices are present in VU1 data memory at the VU1 kicks (own code).
Usage: python -I tools/camsrc_vu1.py <dir with err.txt and vu1_<f>_<seq>.bin>"""
import sys, os, re, struct, glob
d = sys.argv[1]
mats = {}   # name -> 16 floats
for line in open(os.path.join(d, 'err.txt'), errors='replace'):
    m = re.match(r'\[skyo-cam\] f (\d+) seq (\d+) path \d+ (\w+) (.*)', line)
    if m:
        f, s, a, v = int(m[1]), int(m[2]), m[3], [float(x) for x in m[4].split()]
        mats[f'{a}@{f}:{s}'] = v
def find(mem, v, tol=2e-6):
    hits = []
    for q in range(0, 16384 - 64 + 1, 16):
        w = struct.unpack_from('<16f', mem, q)
        if all(abs(a - b) <= tol * max(1, abs(b)) for a, b in zip(w, v)): hits.append(q // 16)
    return hits
seen = {}
for p in sorted(glob.glob(os.path.join(d, 'vu1_*.bin')), key=lambda p: tuple(int(x) for x in re.findall(r'\d+', os.path.basename(p)))):
    mem = open(p, 'rb').read()
    out = []
    for k, v in mats.items():
        if k.startswith('57A600'): continue
        key = tuple(round(x, 5) for x in v)
        if key in seen and seen[key] != k: continue
        seen.setdefault(key, k)
        h = find(mem, v)
        if h: out.append(f'{k} at qw {h}')
    print(os.path.basename(p), '|', '; '.join(out) or 'none')

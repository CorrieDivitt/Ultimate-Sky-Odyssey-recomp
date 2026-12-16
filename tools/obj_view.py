"""Wireframe PNG of an .obj (3 views: front x/y, side z/y, top x/z), optional crop and highlighted groups.
usage: python -I obj_view.py in.obj out.png [x0,x1,y0,y1,z0,z1|-] [node numbers to highlight, comma]"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cxm_sheet import png
V = []; F = []; g = -1
for ln in open(sys.argv[1]):
    if ln.startswith('v '): V.append(tuple(map(float, ln.split()[1:4])))
    elif ln.startswith('g '): g = int(ln.split()[1][4:7])
    elif ln.startswith('f '): F.append(([int(x)-1 for x in ln.split()[1:]], g))
crop = None if len(sys.argv) < 4 or sys.argv[3] == '-' else list(map(float, sys.argv[3].split(',')))
hl = set(int(x) for x in sys.argv[4].split(',')) if len(sys.argv) > 4 else set()
if crop: lo = crop[0::2]; hi = crop[1::2]
else: lo = [min(v[a] for v in V) for a in range(3)]; hi = [max(v[a] for v in V) for a in range(3)]
C = 400; views = [(0, 1), (2, 1), (0, 2)]; W, H = 3*C, C; pix = bytearray(W*H*3)
sc = (C-10)/max(hi[a]-lo[a] for a in range(3))
def put(x, y, c):
    if 0 <= x < W and 0 <= y < H: pix[(y*W+x)*3:(y*W+x)*3+3] = bytes(c)
order = sorted(F, key=lambda f: f[1] in hl)
for vx, (ax, ay) in enumerate(views):
    for t in range(C): put(vx*C, t, (80,80,80))
    for idx, k in order:
        col = (255, 60, 60) if k in hl else (110, 110, 140)
        P = [V[i] for i in idx]
        if crop and not all(lo[a] - 0.5 <= p[a] <= hi[a] + 0.5 for p in P for a in range(3)): continue
        for a in range(len(P)):
            p0, p1 = P[a], P[(a+1) % len(P)]
            x0 = (p0[ax]-lo[ax])*sc; x1 = (p1[ax]-lo[ax])*sc
            y0 = (hi[ay]-p0[ay])*sc if ay == 1 else (p0[ay]-lo[ay])*sc; y1 = (hi[ay]-p1[ay])*sc if ay == 1 else (p1[ay]-lo[ay])*sc
            n = int(max(abs(x1-x0), abs(y1-y0)))+1
            for u in range(n+1):
                f = u/n; put(int(vx*C+5+x0+(x1-x0)*f), int(5+y0+(y1-y0)*f), col)
png(sys.argv[2], W, H, pix); print('lo', lo, 'hi', hi)

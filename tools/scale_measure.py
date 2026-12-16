"""World-scale measurement (own code). Unprojects a tapped field's 3D prims into game view space with the same model as
src/vr/vr_mesh.cpp (w = 1/Q for textured prims, X = (x/16-2048)*w/FX, Y = (y/16-2048)*w/FY) and reports the points inside a
screen box and a w range, with their extents along principal axes.
usage: python -I scale_measure.py <tapdir> <field> <x0> <y0> <x1> <y1> [wmax]   (screen box in 640x448 pixels of the shown image)
       python -I scale_measure.py <tapdir> <field> hist <x0> <y0> <x1> <y1>      (w histogram of textured verts in the box)"""
import sys, os, math, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from tap_analyse import load_prims, FX, FY

d, f = sys.argv[1], int(sys.argv[2])
P = load_prims(d, f)
hist = sys.argv[3] == 'hist'
a = sys.argv[4:8] if hist else sys.argv[3:7]
x0, y0, x1, y1 = map(float, a)
wmax = float(sys.argv[7]) if (not hist and len(sys.argv) > 7) else 1e9

def scr(p, v):   # screen pixel in the 640x448 frame (XYOFFSET removed, frame field = 224 lines -> x2)
    ofx = p['xyoffset'] & 0xFFFF; ofy = (p['xyoffset'] >> 32) & 0xFFFF
    return (v['x'] - ofx) / 16.0, (v['y'] - ofy) / 16.0 * 2.0

tris = []
for p in P:
    if p['path'] != 1 or (p['attr'] & 7) not in (3, 4, 5) or p['attr'] & 0x100 or not (p['attr'] & 0x10): continue
    if len(p['v']) < 3: continue
    vs = p['v'][-3:]
    if any(v['q'] <= 0 for v in vs): continue
    if len({v['z'] for v in vs}) == 1: continue   # sky layer (constant Z)
    pts = []
    inbox = True
    for v in vs:
        sx, sy = scr(p, v)
        if not (x0 <= sx <= x1 and y0 <= sy <= y1): inbox = False
        w = 1.0 / v['q']
        pts.append(((v['x'] / 16.0 - 2048) * w / FX, (v['y'] / 16.0 - 2048) * w / FY, w))
    if inbox and max(q[2] for q in pts) <= wmax: tris.append((p, pts))

ws = sorted(q[2] for _, pts in tris for q in pts)
print(f'field {f}: {len(tris)} textured tris in box, verts w min {ws[0]:.3f} median {ws[len(ws)//2]:.3f} max {ws[-1]:.3f}' if ws else 'none')
if hist:
    import collections
    c = collections.Counter(round(w, 0) for w in ws)
    for k in sorted(c): print(f'  w~{k:6.1f}: {c[k]}')
    texs = collections.Counter(p['tex'] for p, _ in tris)
    for t, n in texs.most_common():
        wl = [q[2] for p, pts in tris if p['tex'] == t for q in pts]
        print(f'  tex {t:016x}: {n} tris, w {min(wl):.2f}..{max(wl):.2f}')
    sys.exit()
pts = [q for _, ps in tris for q in ps]
n = len(pts)
c = [sum(q[i] for q in pts) / n for i in range(3)]
# covariance + power-iteration principal axes
C = [[sum((q[i] - c[i]) * (q[j] - c[j]) for q in pts) / n for j in range(3)] for i in range(3)]
axes = []
for k in range(3):
    v = [1.0, 0.3, 0.1]
    for _ in range(200):
        nv = [sum(C[i][j] * v[j] for j in range(3)) for i in range(3)]
        for ax in axes:
            dp = sum(nv[i] * ax[i] for i in range(3)); nv = [nv[i] - dp * ax[i] for i in range(3)]
        l = math.sqrt(sum(x * x for x in nv)) or 1; v = [x / l for x in nv]
    axes.append(v)
for k, ax in enumerate(axes):
    pr = [sum((q[i] - c[i]) * ax[i] for i in range(3)) for q in pts]
    print(f'axis {k} ({ax[0]:+.3f},{ax[1]:+.3f},{ax[2]:+.3f}): extent {max(pr) - min(pr):.3f} units  ({min(pr):+.3f}..{max(pr):+.3f})')
print(f'centroid ({c[0]:.3f},{c[1]:.3f},{c[2]:.3f}), {n} verts')

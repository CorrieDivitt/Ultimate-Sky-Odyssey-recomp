"""World-scale check (own code): orthographic dot plots with a 1-unit grid, to compare an aircraft as drawn (unprojected tapped
prims, game view space) with a CXM model export (model units) at the same scale.
usage: python -I scale_view.py tap <tapdir> <field> <tex hex,...> <nx,ny,nz up normal in view> <outprefix>
       python -I scale_view.py obj <file.obj> <outprefix> [node numbers to include, comma]
Writes <outprefix>_top.png, _side.png, _front.png (60 px per unit, grid every unit, axes through the centroid / model origin)."""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cxm_sheet import png

S, W = 60, 900

def plot(pts, e1, e2, c, path):
    pix = bytearray(W * W * 3)
    def put(x, y, col):
        if 0 <= x < W and 0 <= y < W: pix[(y * W + x) * 3:(y * W + x) * 3 + 3] = bytes(col)
    for k in range(-8, 9):
        g = int(W / 2 + k * S); col = (90, 90, 90) if k == 0 else (40, 40, 40)
        for t in range(W): put(g, t, col); put(t, g, col)
    for q in pts:
        x = int(W / 2 + S * sum((q[i] - c[i]) * e1[i] for i in range(3))); y = int(W / 2 - S * sum((q[i] - c[i]) * e2[i] for i in range(3)))
        put(x, y, (230, 70, 70))
    png(path, W, W, pix)

def frame(up):
    l = math.sqrt(sum(x * x for x in up)); n = [x / l for x in up]
    a = [1.0, 0.0, 0.0]; d = sum(a[i] * n[i] for i in range(3)); a = [a[i] - d * n[i] for i in range(3)]
    l = math.sqrt(sum(x * x for x in a)); a = [x / l for x in a]
    b = [n[1] * a[2] - n[2] * a[1], n[2] * a[0] - n[0] * a[2], n[0] * a[1] - n[1] * a[0]]
    return a, b, n

if sys.argv[1] == 'tap':
    from tap_analyse import load_prims, FX, FY
    d, f = sys.argv[2], int(sys.argv[3]); texs = {int(t, 16) for t in sys.argv[4].split(',')}
    up = [float(x) for x in sys.argv[5].split(',')]; out = sys.argv[6]
    pts = []
    for p in load_prims(d, f):
        if p['path'] != 1 or (p['attr'] & 7) not in (3, 4, 5) or p['attr'] & 0x100 or len(p['v']) < 3 or not p['attr'] & 0x10: continue
        if p['tex'] not in texs: continue
        for v in p['v'][-3:]:
            w = 1.0 / v['q']; pts.append(((v['x'] / 16 - 2048) * w / FX, (v['y'] / 16 - 2048) * w / FY, w))
    c = [sum(q[i] for q in pts) / len(pts) for i in range(3)]
    a, b, n = frame(up)
else:
    out = sys.argv[3]; keep = {int(x) for x in sys.argv[4].split(',')} if len(sys.argv) > 4 else None
    pts, node = [], None
    for l in open(sys.argv[2]):
        if l.startswith('g '): node = int(l.split()[1][4:7])
        elif l.startswith('v ') and (keep is None or node in keep): pts.append(tuple(map(float, l.split()[1:4])))
    c = [0.0, 0.0, 0.0]; a, b, n = [1.0, 0, 0], [0, 0, 1.0], [0, 1.0, 0]   # exporter: y up, x span, z length
plot(pts, a, b, c, out + '_top.png'); plot(pts, a, n, c, out + '_front.png'); plot(pts, b, n, c, out + '_side.png')
print(len(pts), 'points ->', out + '_*.png')

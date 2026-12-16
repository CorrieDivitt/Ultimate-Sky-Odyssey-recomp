"""Render wireframe contact sheets of CXM models (pure Python PNG, no deps).
usage: python -I cxm_sheet.py <archive.bin> <outprefix> [ids comma list] [--xf]
--xf applies each node's 4x4 matrix (node+0x110) to the vertices that node's prims use."""
import sys, struct, zlib, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cxm

def png(path, w, h, pix):
    raw = b''.join(b'\x00' + bytes(pix[y*w*3:(y+1)*w*3]) for y in range(h))
    def ch(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(bytes(raw))) + ch(b'IEND', b''))

FONT = {c: i for i, c in enumerate('0123456789')}
DIG = ['111101101101111','010110010010111','111001111100111','111001111001111','101101111001001','111100111001111','111100111101111','111001001001001','111101111101111','111101111001111']

def model_lines(d, o, xf):
    h = cxm.header(d, o); V = cxm.verts(d, o, h)
    mats = cxm.node_mats(d, o, h)
    L = []
    for k, t, w in cxm.prims(d, o, h, cxm.STRIDE):
        n = 4 if t & 8 else 3
        idx = list(w[:n]) if n == 3 else [w[0], w[1], w[3], w[2]]
        if any(i >= len(V) for i in idx): continue
        P = [V[i] for i in idx]
        if xf:
            m = mats[k][1]
            P = [(x*m[0]+y*m[4]+z*m[8]+m[12], x*m[1]+y*m[5]+z*m[9]+m[13], x*m[2]+y*m[6]+z*m[10]+m[14]) for x, y, z in P]
        for a in range(len(P)): L.append((P[a], P[(a+1) % len(P)], k))
    return L

def main():
    src, out = sys.argv[1], sys.argv[2]
    xf = '--xf' in sys.argv
    d = open(src, 'rb').read()
    tab = cxm.table(d)
    nodes_of = None
    if '--nodes' in sys.argv:   # one cell per node of model id argv[3]; shared scale = whole model bbox
        nodes_of = int(sys.argv[3])
        allL = model_lines(d, tab[nodes_of], xf)
        ks = sorted(set(l[2] for l in allL))
        pts = [p for l in allL for p in l[:2]]
        glo = [min(p[a] for p in pts) for a in range(3)]; ghi = [max(p[a] for p in pts) for a in range(3)]
    ids = [int(x) for x in sys.argv[3].split(',')] if len(sys.argv) > 3 and not sys.argv[3].startswith('--') else [i for i, o in enumerate(tab) if o]
    if nodes_of is not None: ids = ks
    C = 120; views = [(0, 1), (2, 1), (0, 2)]  # front x/y, side z/y, top x/z
    cols = 2; per = 24
    for s in range(0, len(ids), per):
        chunk = ids[s:s+per]; rows = (len(chunk) + cols - 1)//cols
        W, H = cols*3*C, rows*C; pix = bytearray(W*H*3)
        def put(x, y, c):
            if 0 <= x < W and 0 <= y < H: pix[(y*W+x)*3:(y*W+x)*3+3] = bytes(c)
        for j, i in enumerate(chunk):
            L = model_lines(d, tab[i], xf) if nodes_of is None else [l for l in allL if l[2] == i]
            ox, oy = (j % cols)*3*C, (j//cols)*C
            for vx in range(3):
                for t in range(C): put(ox+vx*C+t, oy, (60,60,60)); put(ox+vx*C, oy+t, (60,60,60))
            # label
            for q, ch in enumerate(str(i)):
                for b, bit in enumerate(DIG[int(ch)]):
                    if bit == '1':
                        for a in range(2):
                            for bb in range(2): put(ox+3+q*8+(b%3)*2+a, oy+3+(b//3)*2+bb, (255,255,0))
            if not L: continue
            pts = [p for l in L for p in l[:2]]
            lo = [min(p[a] for p in pts) for a in range(3)]; hi = [max(p[a] for p in pts) for a in range(3)]
            if nodes_of is not None:
                lo, hi = glo, ghi
                for q in range(len(allL)):
                    if q % 3: continue
                    p0, p1, k = allL[q]
                    for vx, (ax, ay) in enumerate(views):
                        sc0 = (C-14)/max(max(hi[a]-lo[a] for a in range(3)), 1e-6)
                        put(int(ox+vx*C+7+(p0[ax]-lo[ax])*sc0), int(oy+7+(p0[ay]-lo[ay])*sc0), (50,50,50))
            sc = (C-14)/max(max(hi[a]-lo[a] for a in range(3)), 1e-6)
            for vx, (ax, ay) in enumerate(views):
                for p0, p1, k in L:
                    col = ((k*97) % 200+55, (k*57) % 200+55, (k*151) % 200+55)
                    x0 = (p0[ax]-lo[ax])*sc; y0 = (p0[ay]-lo[ay])*sc; x1 = (p1[ax]-lo[ax])*sc; y1 = (p1[ay]-lo[ay])*sc
                    nstep = int(max(abs(x1-x0), abs(y1-y0)))+1
                    for u in range(nstep+1):
                        f = u/nstep
                        put(int(ox+vx*C+7+x0+(x1-x0)*f), int(oy+7+y0+(y1-y0)*f), col)
        png('%s_%03d.png' % (out, s//per), W, H, pix)
        print('%s_%03d.png' % (out, s//per), chunk)
if __name__ == "__main__":
    main()

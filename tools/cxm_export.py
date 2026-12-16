"""Export CXM model(s) to Wavefront .obj with the node hierarchy applied.
INFERRED format: node record 0x150 bytes at header nodeoff; +4 = model-relative offset of parent node record (0 = root);
+0x110 = 4x4 float matrix (row-vector, translation in row 3) local->parent. Vertices are node-local.
usage: python -I cxm_export.py <archive.bin> <id> <out.obj> [crop: x0,x1,y0,y1,z0,x1]"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cxm

def mul(a, b):  # row-vector convention: v*a*b
    return [sum(a[r*4+k]*b[k*4+c] for k in range(4)) for r in range(4) for c in range(4)]

def world_mats(d, o, h):
    nm = cxm.node_mats(d, o, h); W = {}
    def get(k, depth=0):
        if k in W: return W[k]
        hd, m = nm[k]; m = list(m)
        if hd[1] and depth < 64:
            pk = (hd[1] - h['nodeoff']) // 0x150
            m = mul(m, get(pk, depth+1))
        W[k] = m; return m
    for k in range(h['nnode']): get(k)
    return W, nm

def export(d, o, path, name):
    h = cxm.header(d, o); V = cxm.verts(d, o, h); W, nm = world_mats(d, o, h)
    out = []; vcount = 0; cur = None; lines = ['# %s CXM@%#x hierarchy applied (INFERRED)' % (name, o)]
    for k, t, w in cxm.prims(d, o, h, cxm.STRIDE):
        n = 4 if t & 8 else 3
        idx = list(w[:n]) if n == 3 else [w[0], w[1], w[3], w[2]]
        if any(i >= len(V) for i in idx): continue
        m = W[k]
        if k != cur:
            pk = (nm[k][0][1] - h['nodeoff']) // 0x150 if nm[k][0][1] else -1
            lines.append('g node%03d_parent%d' % (k, pk)); cur = k
        base = vcount
        for i in idx:
            x, y, z = V[i]
            lines.append('v %.4f %.4f %.4f' % (x*m[0]+y*m[4]+z*m[8]+m[12], -(x*m[1]+y*m[5]+z*m[9]+m[13]), x*m[2]+y*m[6]+z*m[10]+m[14]))
            vcount += 1
        lines.append('f ' + ' '.join(str(base+j+1) for j in range(n)))
    open(path, 'w').write('\n'.join(lines) + '\n')
    return vcount

if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read(); tab = cxm.table(d)
    print(export(d, tab[int(sys.argv[2])], sys.argv[3], os.path.basename(sys.argv[1]) + '#' + sys.argv[2]))

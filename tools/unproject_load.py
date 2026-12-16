"""Load a PCSX2 GS dump with tools/gsdump_kinds.py and cache 3D/2D prims per field as JSON (for tools/unproject_test.py).
Kinds are numbered like GS_DUMP_ANALYSIS.md: kind key without FBP/FBW/FPSM, ordered by first prim (k0 = clear)."""
import sys, os, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gsdump_kinds as G

def load(path):
    d = G.load(path); hdr, state, priv, pk = G.packets(d)
    gs = G.Gs(G.initial_regs(state)); nvs = 0
    for p in pk:
        if p[0] == 'transfer':
            gs.xfer += 1
            ts = dict(tags=G.Counter(), eop=0, qw_packed=0, qw_reglist=0, qw_image=0, regsig=G.Counter())
            G.gif(gs, p[2], ts)
        elif p[0] == 'vsync': nvs += 1; gs.frame += 1
    order = {}; out = []
    for p in gs.prims:
        k = tuple(kv for kv in G.kind_key(p) if kv[0] not in ('FBP', 'FBW', 'FPSM'))
        if k not in order: order[k] = len(order)
        xo = p['xyoff']
        out.append(dict(kind=order[k], type=p['prim'] & 7, frame=p['frame'], fbp=p['fb'] & 0x1ff, tme=(p['prim'] >> 4) & 1,
                        ox=(xo & 0xffff) / 16, oy=((xo >> 32) & 0xffff) / 16, tex0=p['tex0'],
                        v=[(v['x'], v['y'], v['z'], v['q'], v['s'], v['t'], v['f'], v['rgba']) for v in p['verts']]))
    return out, {str(v): dict(k) for k, v in order.items()}

if __name__ == '__main__':
    prims, kinds = load(sys.argv[1])
    json.dump(dict(prims=prims, kinds=kinds), open(sys.argv[2], 'w'))
    from collections import Counter
    print(len(prims), Counter((p['frame'], p['fbp'], p['oy']) for p in prims))
    for k, s in kinds.items(): print(k, s['type'], 'TME', s['TME'], 'ZTE', s['ZTE'], s.get('ATST'), s.get('alpha'), s.get('clamp'))

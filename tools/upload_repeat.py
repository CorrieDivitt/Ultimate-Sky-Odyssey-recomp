"""Step 0 for the tap texture cache: per field (vsync interval) of a PCSX2 GS dump, count host->local uploads and CLUT loads
that are byte-identical to ones in earlier fields (same dest + same bytes; same bytes at any dest).
Usage: python -I tools/upload_repeat.py <dump.gs.zst>
Reuses the packet reader of tools/gsdump_kinds.py (itself after VP2S_Recomp pcsx2_gsdump.py, MIT)."""
import sys, struct, hashlib, os
from collections import defaultdict, Counter
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gsdump_kinds import load, packets, initial_regs

def main(path):
    hdr, state, regs, pk = packets(load(path))
    R = initial_regs(state)
    field = 0
    ups = []   # (field, dest key, hash, bytes)
    cur = None
    cluts = [] # (field, key)
    def wr(reg, val):
        nonlocal cur
        if reg == 0x53 and (val & 3) == 0:
            b = R.get(0x50, 0); r = R.get(0x52, 0); p = R.get(0x51, 0)
            cur = dict(f=field, dest=(b >> 32 & 0x3fff, b >> 48 & 0x3f, b >> 56 & 0x3f, r & 0xfff, r >> 32 & 0xfff, p >> 32 & 0x7ff, p >> 48 & 0x7ff), data=bytearray(),
                       need=0)
            ups.append(cur)
        if reg in (6, 7):
            cld = (val >> 61) & 7
            # CLUT load key: CBP, CPSM, CSM, CSA; CLD 1 always loads, 2/3 load and set CBP0/1, 4/5 load if CBP differs (approximate as load)
            if cld:
                cluts.append((field, (val >> 37 & 0x3fff, val >> 51 & 0xf, val >> 55 & 1, val >> 56 & 0x1f, cld)))
        R[reg] = val
    for p in pk:
        if p[0] == 'vsync': field += 1; continue
        if p[0] != 'transfer': continue
        d = p[2]; at = 0; n = len(d)
        while at + 16 <= n:
            lo, hi = struct.unpack_from('<QQ', d, at); at += 16
            nloop = lo & 0x7fff; flg = (lo >> 58) & 3; nreg = (lo >> 60) & 15 or 16
            rl = [(hi >> (4 * i)) & 15 for i in range(nreg)]
            if flg == 0:
                for _ in range(nloop):
                    for reg in rl:
                        if at + 16 > n: break
                        a, b = struct.unpack_from('<QQ', d, at); at += 16
                        if reg == 0xe: wr(b & 0xff, a)
            elif flg == 1:
                tot = nloop * nreg; at += 8 * tot + (8 if tot & 1 else 0)
            else:
                if cur is not None: cur['data'] += d[at:at + nloop * 16]
                at += nloop * 16
    for u in ups: u['h'] = hashlib.blake2b(bytes(u['data']), digest_size=16).digest()
    nf = field + 1
    print('dump', os.path.basename(path), 'fields', nf, 'uploads', len(ups), 'clut loads', len(cluts))
    seen_dest = set(); seen_any = set()
    for f in range(nf):
        U = [u for u in ups if u['f'] == f]
        if not U and f == nf - 1: continue
        tot = sum(len(u['data']) for u in U)
        same_dest = [u for u in U if (u['dest'], u['h']) in seen_dest]
        same_any = [u for u in U if u['h'] in seen_any]
        # within-field repeats too
        within = Counter(u['h'] for u in U)
        C = [k for ff, k in cluts if ff == f]
        print(f"field {f}: uploads {len(U)} ({tot/1024:.0f} KiB); identical to an earlier field same dest {len(same_dest)} "
              f"({sum(len(u['data']) for u in same_dest)/1024:.0f} KiB), any dest {len(same_any)} ({sum(len(u['data']) for u in same_any)/1024:.0f} KiB); "
              f"distinct payloads in field {len(within)}; CLUT loads {len(C)} distinct keys {len(set(C))}")
        for u in U: seen_dest.add((u['dest'], u['h'])); seen_any.add(u['h'])
    # per-field upload destination list
    fset = [set((u['dest'], u['h']) for u in ups if u['f'] == f) for f in range(nf)]
    for f in range(1, nf):
        if fset[f]: print(f"field {f} vs field {f-1}: {len(fset[f] & fset[f-1])}/{len(fset[f])} (dest,bytes) pairs shared")
    cs = [set(k for ff, k in cluts if ff == f) for f in range(nf)]
    for f in range(1, nf):
        if cs[f]: print(f"CLUT keys field {f} vs {f-1}: {len(cs[f] & cs[f-1])}/{len(cs[f])} shared")
    dests = Counter((u['dest'][0], u['dest'][2], u['dest'][3], u['dest'][4]) for u in ups)
    print('top dest (DBP, DPSM, w, h) x count:', [(hex(k[0]), hex(k[1]), k[2], k[3], c) for k, c in dests.most_common(12)])
if __name__ == '__main__': main(sys.argv[1])

"""Sky Odyssey: minimal VU micro-mode disassembler for the DVP overlays in SLUS_201.34 (own code).
Read-only on the ELF. Writes one listing per group plus a summary of key ops.
Usage: python -I tools/vu_disasm.py extracted/disc/SLUS_201.34 build/gifsrc"""
import struct, sys, os, collections
d = open(sys.argv[1], 'rb').read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
shoff, = struct.unpack_from('<I', d, 0x20); shnum, shstrndx = struct.unpack_from('<HH', d, 0x30)
secs = [struct.unpack_from('<6I', d, shoff + 40 * i) for i in range(shnum)]
sstr = secs[shstrndx][4]
name = lambda o: d[o:d.index(b'\0', o)].decode()
S = {name(sstr + s[0]): s for s in secs}
tab = S['.DVP.ovlytab']; strt = S['.DVP.ovlystrtab']
ovl = []
for i in range(tab[5] // 12):
    n, ee, vma = struct.unpack_from('<3I', d, tab[4] + 12 * i)
    nm = name(strt[4] + n - strt[3]); sz = S[nm][5]; vt = S['.vutext']
    o = vt[4] + ee - vt[3]; ovl.append((i, ee, vma, d[o:o + sz]))  # read via EE address inside .vutext
GROUPS = {1: range(0, 8), 2: range(8, 16), 3: range(16, 18), 4: range(18, 26), 5: range(26, 29), 6: [29],
          7: [30, 31], 8: [32, 33], 9: [34, 35], 10: [36, 37], 11: [38, 39]}
BC = 'xyzw'
def dest(w): return ''.join(c for k, c in enumerate('xyzw') if (w >> (24 - k)) & 1)
UP6 = {0x1c: 'MULq', 0x1d: 'MAXi', 0x1e: 'MULi', 0x1f: 'MINIi', 0x20: 'ADDq', 0x21: 'MADDq', 0x22: 'ADDi', 0x23: 'MADDi',
       0x24: 'SUBq', 0x25: 'MSUBq', 0x26: 'SUBi', 0x27: 'MSUBi', 0x28: 'ADD', 0x29: 'MADD', 0x2a: 'MUL', 0x2b: 'MAX',
       0x2c: 'SUB', 0x2d: 'MSUB', 0x2e: 'OPMSUB', 0x2f: 'MINI'}
UPBC = ['ADD', 'SUB', 'MADD', 'MSUB', 'MAX', 'MINI', 'MUL']
UP11 = {0x13c: 'ITOF0', 0x13d: 'ITOF4', 0x13e: 'ITOF12', 0x13f: 'ITOF15', 0x17c: 'FTOI0', 0x17d: 'FTOI4', 0x17e: 'FTOI12',
        0x17f: 'FTOI15', 0x1fc: 'MULAq', 0x1fd: 'ABS', 0x1fe: 'MULAi', 0x1ff: 'CLIP', 0x23c: 'ADDAq', 0x23d: 'MADDAq',
        0x23e: 'ADDAi', 0x23f: 'MADDAi', 0x27c: 'SUBAq', 0x27d: 'MSUBAq', 0x27e: 'SUBAi', 0x27f: 'MSUBAi', 0x2bc: 'ADDA',
        0x2bd: 'MADDA', 0x2be: 'MULA', 0x2fc: 'SUBA', 0x2fd: 'MSUBA', 0x2fe: 'OPMULA', 0x2ff: 'NOP'}
UPA = {0: 'ADDA', 1: 'SUBA', 2: 'MADDA', 3: 'MSUBA', 6: 'MULA'}
def upper(w):
    ft, fs, fd, op = (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31, w & 63; ds = dest(w)
    fl = ''.join(f for b, f in ((31, '[I]'), (30, '[E]'), (29, '[M]'), (28, '[D]'), (27, '[T]')) if (w >> b) & 1)
    if op < 0x1c:
        return '%s%s.%s vf%d, vf%d, vf%d%s' % (UPBC[op >> 2], BC[op & 3], ds, fd, fs, ft, BC[op & 3]) + fl
    if op in UP6: return '%s.%s vf%d, vf%d, vf%d' % (UP6[op], ds, fd, fs, ft) + fl
    if op >= 0x3c:
        o11 = w & 0x7ff
        if o11 in UP11: return ('%s.%s vf%d, vf%d' % (UP11[o11], ds, ft, fs) if o11 != 0x2ff else 'NOP') + fl
        g = o11 >> 6
        if g in UPA: return '%s%s.%s ACC, vf%d, vf%d%s' % (UPA[g], BC[o11 & 3], ds, fs, ft, BC[o11 & 3]) + fl
    return 'UP?%08x' % w + fl
L11 = {0x33c: 'MOVE', 0x33d: 'MR32', 0x37c: 'LQI', 0x37d: 'SQI', 0x37e: 'LQD', 0x37f: 'SQD', 0x3bc: 'DIV', 0x3bd: 'SQRT',
       0x3be: 'RSQRT', 0x3bf: 'WAITQ', 0x3fc: 'MTIR', 0x3fd: 'MFIR', 0x3fe: 'ILWR', 0x3ff: 'ISWR', 0x43c: 'RNEXT', 0x43d: 'RGET',
       0x43e: 'RINIT', 0x43f: 'RXOR', 0x67c: 'MFP', 0x6bc: 'XTOP', 0x6bd: 'XITOP', 0x6fc: 'XGKICK', 0x73c: 'ESADD',
       0x73d: 'ERSADD', 0x73e: 'ELENG', 0x73f: 'ERLENG', 0x77c: 'EATANxy', 0x77d: 'EATANxz', 0x77e: 'ESUM', 0x7bc: 'ESQRT',
       0x7bd: 'ERSQRT', 0x7be: 'ERCPR', 0x7bf: 'WAITP', 0x7fc: 'ESIN', 0x7fd: 'EATAN', 0x7fe: 'EEXP'}
L6 = {0x30: 'IADD', 0x31: 'ISUB', 0x32: 'IADDI', 0x34: 'IAND', 0x35: 'IOR', 0x38: 'VCALLMS', 0x39: 'VCALLMSR'}
L7 = {0x00: 'LQ', 0x01: 'SQ', 0x04: 'ILW', 0x05: 'ISW', 0x08: 'IADDIU', 0x09: 'ISUBIU', 0x10: 'FCEQ', 0x11: 'FCSET',
      0x12: 'FCAND', 0x13: 'FCOR', 0x14: 'FSEQ', 0x15: 'FSSET', 0x16: 'FSAND', 0x17: 'FSOR', 0x18: 'FMEQ', 0x1a: 'FMAND',
      0x1b: 'FMOR', 0x1c: 'FCGET', 0x20: 'B', 0x21: 'BAL', 0x24: 'JR', 0x25: 'JALR', 0x28: 'IBEQ', 0x29: 'IBNE',
      0x2c: 'IBLTZ', 0x2d: 'IBGTZ', 0x2e: 'IBLEZ', 0x2f: 'IBGEZ'}
def s11(x): return x - 0x800 if x & 0x400 else x
def lower(w, pc):
    op7 = w >> 25; it, is_, id_ = (w >> 16) & 31, (w >> 11) & 31, (w >> 6) & 31; ds = dest(w); fsf, ftf = (w >> 21) & 3, (w >> 23) & 3
    if op7 == 0x40:
        if (w & 0x3f) >= 0x3c:
            o = w & 0x7ff; n = L11.get(o, 'LO?%08x' % w)
            if n == 'XGKICK': return 'XGKICK vi%d' % is_
            if n == 'DIV': return 'DIV Q, vf%d%s, vf%d%s' % (is_, BC[fsf], it, BC[ftf])
            if n in ('SQRT', 'RSQRT'): return '%s Q, vf%d%s, vf%d%s' % (n, is_, BC[fsf], it, BC[ftf])
            if n in ('ERCPR', 'ESQRT', 'ERSQRT', 'ESIN', 'EATAN', 'EEXP'): return '%s P, vf%d%s' % (n, is_, BC[fsf])
            if n in ('SQI', 'SQD'): return '%s.%s vf%d, (vi%d%s)' % (n, ds, is_, it, '++' if n == 'SQI' else '--')
            if n in ('LQI', 'LQD'): return '%s.%s vf%d, (vi%d%s)' % (n, ds, it, is_, '++' if n == 'LQI' else '--')
            if n in ('ILWR', 'ISWR'): return '%s.%s vi%d, (vi%d)' % (n, ds, it, is_)
            if n in ('MOVE', 'MR32', 'MFP'): return '%s.%s vf%d, vf%d' % (n, ds, it, is_)
            if n == 'MTIR': return 'MTIR vi%d, vf%d%s' % (it, is_, BC[fsf])
            if n == 'MFIR': return 'MFIR.%s vf%d, vi%d' % (ds, it, is_)
            if n in ('XTOP', 'XITOP'): return '%s vi%d' % (n, it)
            return n
        o = w & 0x3f
        if o in (0x30, 0x31, 0x34, 0x35): return '%s vi%d, vi%d, vi%d' % (L6[o], id_, is_, it)
        if o == 0x32: return 'IADDI vi%d, vi%d, %d' % (it, is_, (id_ - 32) if id_ & 16 else id_)
        if o in L6: return L6[o]
        return 'LO?%08x' % w
    n = L7.get(op7)
    if n is None: return 'LO?%08x' % w
    im = s11(w & 0x7ff)
    if n in ('LQ', 'SQ'): return '%s.%s vf%d, %d(vi%d)' % (n, ds, it if n == 'LQ' else is_, im, is_ if n == 'LQ' else it)
    if n in ('ILW', 'ISW'): return '%s.%s vi%d, %d(vi%d)' % (n, ds, it, im, is_)
    if n in ('IADDIU', 'ISUBIU'): return '%s vi%d, vi%d, 0x%x' % (n, it, is_, ((w >> 10) & 0x7800) | (w & 0x7ff))
    if n in ('B', 'BAL', 'IBEQ', 'IBNE', 'IBLTZ', 'IBGTZ', 'IBLEZ', 'IBGEZ'):
        return '%s vi%d, vi%d, ->0x%x' % (n, it, is_, pc + 8 + im * 8)
    if n in ('JR', 'JALR'): return '%s vi%d, vi%d' % (n, it, is_)
    if n == 'FCGET': return 'FCGET vi%d' % it
    return '%s 0x%x vi%d vi%d' % (n, w & 0xffffff, it, is_)
summ = []
for g, idxs in GROUPS.items():
    lines = []; cnt = collections.Counter(); kicks = []
    for i in idxs:
        _, ee, vma, blob = ovl[i]
        for k in range(len(blob) // 8):
            lo, up = struct.unpack_from('<II', blob, 8 * k); pc = vma + 8 * k
            u = upper(up); l = ('LOI %08x (%g)' % (lo, struct.unpack('<f', struct.pack('<I', lo))[0])) if up >> 31 else lower(lo, pc)
            lines.append('%04x  %-44s %s' % (pc, u, l))
            for t in (u.split()[0].split('.')[0].rstrip('[]IEMDT'), l.split()[0].split('.')[0]):
                cnt[t] += 1
            if l.startswith('XGKICK'): kicks.append('0x%04x %s' % (pc, l))
    open(os.path.join(out, 'vu_group%02d.txt' % g), 'w').write('\n'.join(lines) + '\n')
    key = ['XGKICK', 'DIV', 'ERCPR', 'MULq', 'FTOI4', 'FTOI0', 'ITOF0', 'CLIP', 'SQ', 'SQI', 'LQ', 'LQI', 'XTOP', 'XITOP', 'ISW', 'ILW', 'ISWR', 'ESIN']
    summ.append('group %d (%d instr): %s\n   kicks: %s' % (g, len(lines), ' '.join('%s=%d' % (k, cnt[k]) for k in key), ', '.join(kicks)))
open(os.path.join(out, 'vu_summary.txt'), 'w').write('\n'.join(summ) + '\n'); print('\n'.join(summ))

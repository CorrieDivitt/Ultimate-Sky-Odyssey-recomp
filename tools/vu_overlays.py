"""Sky Odyssey: list the DVP overlays in the boot ELF and walk the DMA/VIF packets in .vutext.
Read-only on the ELF. Usage: python tools/vu_overlays.py extracted/disc/SLUS_201.34"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
shoff, = struct.unpack_from('<I', d, 0x20); shnum, shstrndx = struct.unpack_from('<HH', d, 0x30)
secs = []
for i in range(shnum):
    nm, ty, fl, ad, of, sz = struct.unpack_from('<6I', d, shoff + 40 * i); secs.append([nm, ad, of, sz])
sstr = secs[shstrndx][2]
name = lambda o: d[o:d.index(b'\0', o)].decode()
S = {name(sstr + s[0]): s for s in secs}
vt = S['.vutext']; base, voff, vsz = vt[1], vt[2], vt[3]
def w(a): return struct.unpack_from('<I', d, a - base + voff)[0]
tab = S['.DVP.ovlytab']; strt = S['.DVP.ovlystrtab']
ovl = []
for i in range(tab[3] // 12):
    n, ee, vma = struct.unpack_from('<3I', d, tab[2] + 12 * i)
    nm = name(strt[2] + n - strt[1]); ovl.append((i, nm, ee, vma, S[nm][3]))
# walk DMA tags through .vutext
a = base; print('DMA/VIF walk of .vutext 0x%x..0x%x' % (base, base + vsz))
while a < base + vsz:
    t0, t1 = w(a), w(a + 4); qwc = t0 & 0xffff; tid = (t0 >> 28) & 7; addr = w(a+4)
    ids = ['refe','cnt','next','ref','refs','call','ret','end']
    if t0 == 0 and t1 == 0 and w(a+8) == 0 and w(a+12) == 0: a += 16; continue
    vif = [w(a+8), w(a+12)]
    print('  0x%06x dmatag %s qwc=0x%x addr=0x%x vif=%08x %08x' % (a, ids[tid], qwc, addr, vif[0], vif[1]))
    # walk vifcodes inside payload
    p = a + 8; end = a + 16 + qwc * 16
    while p < end:
        c = w(p); cmd = (c >> 24) & 0x7f; num = (c >> 16) & 0xff; imm = c & 0xffff
        if cmd == 0x4a:
            n = num or 256; print('     MPG  @0x%06x vuaddr=0x%04x bytes n=%d instr  end-bit at instr idx %s' % (p, imm * 8, n,
                [hex(imm*8 + 8*k) for k in range(n) if (w(p+4+8*k+4) >> 30) & 1])); p += 4 + 8 * n
        elif cmd in (0, 0x10, 0x11, 0x13, 0x14, 0x15, 0x17): p += 4
        elif cmd in (1, 2, 3, 4, 5, 6, 7): p += 4
        elif cmd == 0x20: p += 8
        elif cmd in (0x30, 0x31): p += 20
        elif cmd >= 0x60:
            vn, vl = (cmd >> 2) & 3, cmd & 3; n = num or 256; sz = ((32 >> vl) * (vn + 1) * n + 31) // 32
            print('     UNPACK @0x%06x cmd=%02x num=%d addr=0x%x' % (p, cmd, n, imm & 0x3ff)); p += 4 + 4 * sz
        else: print('     vif %08x @0x%06x (stop)' % (c, p)); break
    a = end if tid in (1, 5, 6, 7) else end
print('\noverlay table'); 
for o in ovl: print('  %2d ee=0x%06x vu=0x%04x size=0x%03x (%d instr) %s' % (o[0], o[2], o[3], o[4], o[4] // 8, o[1]))

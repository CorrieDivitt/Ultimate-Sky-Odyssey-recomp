"""Sky Odyssey: find EE code in SLUS_201.34 that forms 0x1000A0xx (GIF DMA ch2) or 0x100030xx (GIF regs) addresses
via lui+addiu/ori/load/store, and lui/ori pairs forming VIF DIRECT/DIRECTHL codes (0x50/0x51 in the top byte).
Own code, read only. Usage: python -I tools/ee_gif_refs.py SLUS_201.34"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
phoff, = struct.unpack_from('<I', d, 0x1c); off, va, fsz = struct.unpack_from('<I I 4x I', d, phoff + 4)[0:3]
off, va = struct.unpack_from('<II', d, phoff + 4); fsz, = struct.unpack_from('<I', d, phoff + 16)
text_end = 0x225780  # .vutext starts here; code before it
for a in range(va, text_end, 4):
    w, = struct.unpack_from('<I', d, a - va + off)
    if w >> 26 != 0x0f: continue
    rt, imm = (w >> 16) & 31, w & 0xffff
    for k in range(1, 12):
        b = a + 4 * k; v, = struct.unpack_from('<I', d, b - va + off); op = v >> 26; rs = (v >> 21) & 31; i2 = v & 0xffff
        if rs != rt: continue
        s = i2 - 0x10000 if i2 & 0x8000 else i2
        full = ((imm << 16) + (i2 if op == 0x0d else s)) & 0xffffffff
        if op in (0x09, 0x0d, 0x23, 0x2b, 0x1f, 0x3f, 0x37, 0x1e):
            if 0x1000a000 <= full < 0x1000a100 or 0x10003000 <= full < 0x10003100 or 0x12000000 <= full < 0x12001100:
                print('0x%06x lui r%d,0x%04x ; 0x%06x op%02x -> 0x%08x' % (a, rt, imm, b, op, full))
            if op == 0x0d and (full >> 24) in (0x50, 0x51): print('0x%06x VIF DIRECT%s code 0x%08x' % (a, 'HL' if full >> 24 == 0x51 else '', full))
            break
    if imm in (0x5000, 0x5100):
        nx, = struct.unpack_from('<I', d, a + 4 - va + off)
        print('0x%06x lui r%d,0x%04x (top byte %02x; next %08x)' % (a, rt, imm, imm >> 8, nx))

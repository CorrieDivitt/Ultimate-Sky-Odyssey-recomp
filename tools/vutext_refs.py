"""Sky Odyssey: find EE .text instructions that form addresses inside .vutext (lui + addiu/ori/load/store),
and nearby DMA channel / VIF register addresses. Read-only. Usage: python tools/vutext_refs.py ELF"""
import struct, sys
d = open(sys.argv[1], 'rb').read()
TEXT, TOFF, TSZ = 0x100000, 0x1000, 0x12574c
VT0, VT1 = 0x225780, 0x236600
def ins(a): return struct.unpack_from('<I', d, a - TEXT + TOFF)[0]
def sx(v): return v - 0x10000 if v & 0x8000 else v
hits = []
for a in range(TEXT, TEXT + TSZ, 4):
    i = ins(a)
    if i >> 26 != 0x0f: continue
    rt = (i >> 16) & 31; hi = (i & 0xffff) << 16
    for k in range(1, 12):
        j = ins(a + 4 * k); op = j >> 26; rs = (j >> 21) & 31
        if rs == rt and op in (0x09, 0x0d, 0x23, 0x2b, 0x1e, 0x1f, 0x37, 0x3f, 0x25, 0x21, 0x24, 0x20):
            v = (hi | (j & 0xffff)) if op == 0x0d else (hi + sx(j & 0xffff)) & 0xffffffff
            hits.append((a, a + 4 * k, v, op))
            if op in (0x09, 0x0d) and ((j >> 16) & 31) == rt: break
        if (j >> 26) == 0x0f and ((j >> 16) & 31) == rt: break
for a, b, v, op in hits:
    if VT0 <= v < VT1 or (v & 0xffff0000) in (0x10008000, 0x10009000, 0x10003800, 0x10003c00, 0x10004000, 0x10005000):
        print('0x%06x/0x%06x op=%02x -> 0x%08x' % (a, b, op, v))

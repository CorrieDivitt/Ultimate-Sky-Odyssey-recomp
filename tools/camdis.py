"""Disassemble EE ranges of SLUS_201.34 (capstone MIPS64 LE) and dump floats.
usage: python -I camdis.py ELF dis START END | python -I camdis.py ELF f32 ADDR COUNT"""
import sys, struct
elf = open(sys.argv[1], 'rb').read()
# program headers
phoff = struct.unpack_from('<I', elf, 0x1c)[0]; phnum = struct.unpack_from('<H', elf, 0x2c)[0]
segs = []
for i in range(phnum):
    t, off, va, pa, fsz, msz = struct.unpack_from('<6I', elf, phoff + i*32)
    if t == 1: segs.append((va, off, fsz))
def rd(a, n):
    for va, off, fsz in segs:
        if va <= a < va + fsz: return elf[off + a - va: off + a - va + n]
    return b'\0'*n
md = None and capstone.Cs(capstone.CS_ARCH_MIPS, capstone.CS_MODE_MIPS64 | capstone.CS_MODE_LITTLE_ENDIAN)
if sys.argv[2] == 'dis':
    import capstone; md = capstone.Cs(capstone.CS_ARCH_MIPS, capstone.CS_MODE_MIPS64 | capstone.CS_MODE_LITTLE_ENDIAN)
    s, e = int(sys.argv[3], 16), int(sys.argv[4], 16)
    a = s
    while a < e:
        w = rd(a, 4)
        ins = list(md.disasm(w, a))
        txt = f'{ins[0].mnemonic} {ins[0].op_str}' if ins else f'.word 0x{struct.unpack("<I", w)[0]:08x}'
        print(f'{a:08x}: {txt}'); a += 4
else:
    a, n = int(sys.argv[3], 16), int(sys.argv[4])
    for i in range(n):
        w = rd(a + 4*i, 4)
        print(f'{a+4*i:08x}: {struct.unpack("<I", w)[0]:08x} {struct.unpack("<f", w)[0]:g}')

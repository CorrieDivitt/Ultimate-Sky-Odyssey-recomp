"""Sky Odyssey: scan files for GIF tag high words (PRE=1, PRIM 0x7d/0x7b etc.) and for MIPS lui/ori/addiu pairs
building them, plus EE code touching 0x1000A000 (GIF DMA ch2). Own code, read only. Usage:
python -I tools/gif_tag_scan.py <file> [<file> ...]"""
import struct, sys, collections, mmap
def tag_hi(prim, nreg, pre=1, flg=0): return ((nreg & 15) << 28) | (flg << 26) | (prim << 15) | (pre << 14)
WANT = {tag_hi(0x7d, 14): 'PRE PRIM=7d FLG0 NREG14', tag_hi(0x7b, 11): 'PRE PRIM=7b FLG0 NREG11'}
for p in sys.argv[1:]:
    f = open(p, 'rb'); m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    hits = collections.Counter(); first = {}
    for v, nm in WANT.items():
        pat = struct.pack('<I', v); i = m.find(pat)
        while i != -1:
            if i % 4 == 0: hits[nm] += 1; first.setdefault(nm, []).append(i) if len(first.get(nm, [])) < 5 else None
            i = m.find(pat, i + 1)
    # any qword-aligned word with PRE=1 and PRIM in {7b,7d} regardless of NREG/FLG (hi word at +4 of a 16-byte tag)
    loose = collections.Counter()
    for off in range(4, len(m) - 4, 16):
        w = struct.unpack_from('<I', m, off)[0]
        if (w >> 14) & 1 and ((w >> 15) & 0x7ff) in (0x7b, 0x7d) and ((w >> 26) & 3) == 0:
            loose[(hex((w >> 15) & 0x7ff), w >> 28)] += 1
    print(p, dict(hits), {k: [hex(x) for x in v] for k, v in first.items()}, 'loose(prim,nreg):', dict(loose.most_common(6)))

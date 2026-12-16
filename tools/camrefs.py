"""Approximate absolute-address xrefs from BozoEngine generated C++ (lui+offset and gp-relative, gp=0x289570).
usage: python -I camrefs.py GEN_DIR OUT_TSV   -> lines: addr<TAB>func<TAB>file:line<TAB>kind<TAB>text"""
import sys, re, os, glob
GP = 0x289570
gen, out = sys.argv[1], sys.argv[2]
rfunc = re.compile(r'^static void body_0x([0-9a-f]+)\(')
rlui = re.compile(r'BZ_D\((\d+)\) = 0x([0-9a-f]+)0000ull;')
rref = re.compile(r'BZ_W\((\d+)\) \+ 0x([0-9a-f]+)u')
rref0 = re.compile(r'(load|store)<[^>]+>\(rdram, ctx, rt, BZ_W\((\d+)\)\)')
o = open(out, 'w')
for fn in sorted(glob.glob(os.path.join(gen, 'bozo_0*.cpp'))):
    func = None; hi = {}
    for ln, line in enumerate(open(fn, encoding='utf-8', errors='replace'), 1):
        m = rfunc.match(line)
        if m: func = int(m.group(1), 16); hi = {}; continue
        if func is None: continue
        if line.startswith('L_'): pass  # keep hi across labels (approximate)
        refs = []
        for m in rref.finditer(line):
            r, off = int(m.group(1)), int(m.group(2), 16)
            if off >= 0x80000000: off -= 1 << 32
            if r == 28: refs.append(((GP + off) & 0xffffffff, 'gp'))
            elif r in hi: refs.append(((hi[r] + off) & 0xffffffff, 'lui'))
        for m in rref0.finditer(line):
            r = int(m.group(2))
            if r in hi: refs.append((hi[r], 'lui0'))
        kind = 'st' if 'store' in line else ('ld' if 'load' in line else 'addr')
        for a, k in refs:
            o.write(f'{a:08x}\t{func:06x}\t{os.path.basename(fn)}:{ln}\t{k}/{kind}\t{line.strip()[:150]}\n')
        # update lui tracking after processing (a reg defined by lui)
        for m in rlui.finditer(line):
            hi[int(m.group(1))] = int(m.group(2), 16) << 16
        # kill tracking for regs written by other ops
        for m in re.finditer(r'BZ_D\((\d+)\) = (?!0x[0-9a-f]+0000ull;)', line):
            hi.pop(int(m.group(1)), None)
o.close()

"""Inspect a PS2 (MIPS LE, ELF32) file: header, program/section headers, symbols, build strings.
Usage: python -I elfsyms.py <elf> [<elf> ...]   (read-only; never executes input)"""
import re, struct, sys


def inspect(path):
    d = open(path, 'rb').read()
    print('=' * 70); print(path, 'size', len(d))
    if d[:4] != b'\x7fELF':
        print('not ELF'); return
    (e_type, e_mach, e_ver, e_entry, e_phoff, e_shoff, e_flags, e_ehs, e_phes, e_phn,
     e_shes, e_shn, e_shstr) = struct.unpack_from('<HHIIIIIHHHHHH', d, 16)
    print('type %d mach %d entry 0x%08x flags 0x%x phnum %d shnum %d' % (e_type, e_mach, e_entry, e_flags, e_phn, e_shn))
    for i in range(e_phn):
        p = struct.unpack_from('<8I', d, e_phoff + i * e_phes)
        print('  PH%d type 0x%x off 0x%x vaddr 0x%08x filesz 0x%x memsz 0x%x' % (i, p[0], p[1], p[2], p[4], p[5]))
    secs = []
    if e_shoff and e_shn:
        for i in range(e_shn):
            secs.append(struct.unpack_from('<10I', d, e_shoff + i * e_shes))
        so = secs[e_shstr][4] if e_shstr < len(secs) else 0
        def nm(o):
            e = d.find(b'\0', so + o); return d[so + o:e].decode('latin1')
        names = [nm(s[0]) for s in secs]
        for n, s in zip(names, secs):
            print('  SH %-20s type 0x%-8x addr 0x%08x off 0x%x size 0x%x' % (n, s[1], s[3], s[4], s[5]))
        for n, s in zip(names, secs):
            if s[1] in (2, 11):  # SYMTAB / DYNSYM
                strs = secs[s[6]]
                cnt = s[5] // 16; funcs = []
                for k in range(cnt):
                    st_name, st_val, st_sz, st_info, st_oth, st_shn = struct.unpack_from('<IIIBBH', d, s[4] + k * 16)
                    if st_info & 0xf == 2:
                        e = d.find(b'\0', strs[4] + st_name)
                        funcs.append((st_val, d[strs[4] + st_name:e].decode('latin1')))
                print('  %s: %d symbols, %d FUNC' % (n, cnt, len(funcs)))
                funcs.sort()
                step = max(1, len(funcs) // 20)
                for v, f in funcs[::step][:20]:
                    print('    0x%08x %s' % (v, f))
    pats = [rb'[A-Z][a-z]{2} [ 0-9]\d \d{4}', rb'\d\d:\d\d:\d\d', rb'PsIIlibsd|Sce\w*  *\d\.\d', rb'PsII\w+ +\d+\.\d+\.\d+',
            rb'(?i)gcc[^\0]{0,40}', rb'(?i)(release|version|ver\.?|build)[ :][^\0]{0,30}']
    seen = set()
    for p in pats:
        for m in re.finditer(p, d):
            s0 = d.rfind(b'\0', 0, m.start()) + 1; e = d.find(b'\0', m.end())
            s = d[s0:e][:90]
            if s not in seen and len(seen) < 40 and all(32 <= c < 127 for c in s):
                seen.add(s); print('  STR @0x%x %r' % (s0, s.decode()))


for a in sys.argv[1:]:
    inspect(a)

"""Inspect extracted PS2 disc: ELF header, IRX modules (.iopmod + imports), data magics. Usage: inspect_disc.py DISCDIR"""
import sys, os, struct, re, hashlib
D = sys.argv[1]
def rd(p): return open(os.path.join(D, p), 'rb').read()
SHT = {0:'NULL',1:'PROGBITS',2:'SYMTAB',3:'STRTAB',4:'RELA',8:'NOBITS',9:'REL',0x70000000:'MIPS_LIBLIST',0x70000005:'MIPS_DEBUG',0x70000006:'MIPS_REGINFO',0x70000080:'IOPMOD'}
def elf(b, name):
    print('==== ELF', name, 'size', len(b), 'md5', hashlib.md5(b).hexdigest())
    e_type, e_mach, e_ver, e_entry, e_phoff, e_shoff, e_flags, e_ehsz, e_phes, e_phn, e_shes, e_shn, e_shstr = struct.unpack('<HHIIIIIHHHHHH', b[16:52])
    print('type %d mach %d entry 0x%08x phoff 0x%x shoff 0x%x flags 0x%08x phnum %d shnum %d shstrndx %d' % (e_type, e_mach, e_entry, e_phoff, e_shoff, e_flags, e_phn, e_shn, e_shstr))
    for i in range(e_phn):
        t, off, va, pa, fs, ms, fl, al = struct.unpack('<8I', b[e_phoff+i*e_phes:e_phoff+i*e_phes+32])
        print('  PH%d type 0x%x off 0x%x vaddr 0x%08x filesz 0x%x memsz 0x%x flags %d align 0x%x' % (i, t, off, va, fs, ms, fl, al))
    secs = []
    if e_shoff and e_shn:
        sh = [struct.unpack('<10I', b[e_shoff+i*e_shes:e_shoff+i*e_shes+40]) for i in range(e_shn)]
        so = sh[e_shstr][4]
        for i, s in enumerate(sh):
            nm = b[so+s[0]:b.index(b'\0', so+s[0])].decode()
            secs.append((nm, s))
            print('  SH%-2d %-16s %-12s addr 0x%08x off 0x%x size 0x%x' % (i, nm, SHT.get(s[1], hex(s[1])), s[3], s[4], s[5]))
    return e_type, secs
def strings(b, mn=5):
    return [m.group().decode() for m in re.finditer(rb'[\x20-\x7e]{%d,}' % mn, b)]
def irx(b, name):
    t, secs = elf(b, name)
    for nm, s in secs:
        if s[1] == 0x70000080:
            d = b[s[4]:s[4]+s[5]]
            mi, sa, hp, ts, ds, bs, ver = struct.unpack('<6IH', d[:26])
            print('  IOPMOD name=%r version=0x%04x (%d.%d)' % (d[26:].split(b'\0')[0].decode(), ver, ver >> 8, ver & 0xff))
    # import tables: magic 0x41e00000, 0, version, name[8], then stubs (jr ra; li zero, idx)
    imps = []
    for m in re.finditer(b'\x00\x00\xe0\x41\x00\x00\x00\x00', b):
        o = m.start(); ver = struct.unpack('<I', b[o+8:o+12])[0]
        lib = b[o+12:o+20].split(b'\0')[0].decode(errors='replace')
        p = o+20; idx = []
        while p+8 <= len(b):
            a, c = struct.unpack('<II', b[p:p+8])
            if a != 0x03e00008: break
            idx.append(c & 0xffff); p += 8
        imps.append('%s v%d.%d %s' % (lib, ver >> 8, ver & 0xff, idx))
    print('  IMPORTS:', '; '.join(imps) if imps else 'none found')
    exps = []
    for m in re.finditer(b'\x00\x00\xc0\x41\x00\x00\x00\x00', b):
        o = m.start(); ver = struct.unpack('<I', b[o+8:o+12])[0]
        exps.append('%s v%d.%d' % (b[o+12:o+20].split(b'\0')[0].decode(errors='replace'), ver >> 8, ver & 0xff))
    print('  EXPORTS:', '; '.join(exps) if exps else 'none')
    ss = [s for s in strings(b, 6) if re.search(r'(?i)version|ver\.|copyright|sony|release|\d\.\d', s)]
    print('  ID STRINGS:', ss[:12])
mode = sys.argv[2] if len(sys.argv) > 2 else 'all'
if mode in ('all', 'elf'):
    print('SYSTEM.CNF:'); print(rd('SYSTEM.CNF').decode())
    b = rd('SLUS_201.34'); t, secs = elf(b, 'SLUS_201.34')
    names = [n for n, _ in secs]
    print('  has .symtab:', '.symtab' in names, ' has .mdebug:', any('mdebug' in n for n in names), ' has .debug*:', [n for n in names if n.startswith('.debug')])
    ss = strings(b, 4)
    pat = re.compile(r'(?i)(cdrom0|host0|rom0|\.irx|\.img|libgraph|libvu0|libdma|libpad|libmc|libsd|libcdvd|libmpeg|libipu|sceGs|sceSif|sce[A-Z][a-z]+ ?ver|release|Sony|PlayStation|copyright|\bver(sion)?\b|\d\.\d\.\d|GCC|gcc|ee-gcc|snsys|SN Systems|Metrowerks|CodeWarrior|Cross|Activision|build|__DATE__|200[0-9])')
    seen = set()
    for s in ss:
        if pat.search(s) and s not in seen:
            seen.add(s); print('  STR:', s[:160])
if mode in ('all', 'irx'):
    for fn in sorted(os.listdir(D)):
        if fn.upper().endswith('.IRX'): irx(rd(fn), fn)

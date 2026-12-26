"""Sky Odyssey: synthesize PNR VU1 recordings (16 KB micro-memory images named KEY_ENTRY.bin) for every VU1 overlay group
from SLUS_201.34 .vutext, at E-bit program starts + MSCAL targets + entries recorded in earlier runs, and report how recorded
entries relate to static starts. Read-only on the ELF and the recording dirs; writes only <outdir> (and, for 'vu0' lines, the vu0 folder beside it). vurecomp recomputes VU1 keys
from content, so the key in the file name is a placeholder (the group number).
Usage: python -I tools/vu_aot_synth.py extracted/disc/SLUS_201.34 <outdir> <recorded vu1 dir>... [--entries=tools/vu_aot_entries.txt]  (see docs/AOT_COVERAGE.md)"""
# For each VU1 overlay group: E-bit program starts, and how recorded entries relate to them.
import struct, sys, os, glob
# B68: optional --entries=FILE: lines 'group entry-hex' (group 1/2/4..., entry = micro-memory byte offset): extra JR-target entries that play recorded
# (tools/vu_aot_entries.txt, offsets only), synthesized like recorded ones; a plain boot exploration records only part of them.
extra = [a for a in sys.argv[1:] if a.startswith('--entries=')]
argv = [a for a in sys.argv[1:] if not a.startswith('--entries=')]
elf, outdir, dirs = argv[0], argv[1], argv[2:]
d=open(elf,'rb').read()
shoff,=struct.unpack_from('<I',d,0x20); shnum,shstrndx=struct.unpack_from('<HH',d,0x30)
secs=[list(struct.unpack_from('<6I',d,shoff+40*i)) for i in range(shnum)]
sstr=secs[shstrndx][4]; name=lambda o:d[o:d.index(b'\0',o)].decode()
S={name(sstr+s[0]):s for s in secs}
tab=S['.DVP.ovlytab']; strt=S['.DVP.ovlystrtab']; vt=S['.vutext']
ovl=[]
for i in range(tab[5]//12):
    n,ee,vma=struct.unpack_from('<3I',d,tab[4]+12*i); nm=name(strt[4]+n-strt[3]); s=S[nm]
    o=ee-vt[3]+vt[4]; ovl.append((vma,d[o:o+s[5]]))
groups={1:range(0,8),2:range(8,16),4:range(18,26),5:range(26,29),7:[30,31],8:[32,33],9:[34,35],10:[36,37],11:[38,39]}
mscal={1:[0x21c8],2:[0x1f28],4:[0x100],5:[0x100]}
imgs={}
for g,r in groups.items():
    m=bytearray(16384)
    for i in list(r)+[29]:
        va,p=ovl[i]; m[va:va+len(p)]=p
    imgs[g]=bytes(m)
# recorded
rec={}
for dd in dirs:
    for f in glob.glob(os.path.join(dd,'*.bin')):
        b=open(f,'rb').read(); e=int(os.path.basename(f)[17:21],16)
        # which group explains the reachable region best: compare 0x0..0x880 window
        best=max(groups,key=lambda g: sum(1 for k in range(0,16384,8) if b[k:k+8]==imgs[g][k:k+8] and any(b[k:k+8])))
        rec.setdefault(best,set()).add(e)
for a in extra:
    for ln in open(a[len('--entries='):]):
        ln=ln.split('#')[0].split()
        if len(ln)==2: rec.setdefault(int(ln[0]),set()).add(int(ln[1],16))
# B213: VU0 lines 'vu0 key entry': a program that exploring does not call. The image (overlays 16 + 17, the whole VU0 code) comes from the
# disc; vurecomp checks the key against it and skips the file if it differs. Written beside <outdir> (games/*/vu1 -> vu0), if that folder is there.
vu0=os.path.join(os.path.dirname(os.path.abspath(outdir)),'vu0')
for a in extra:
    for ln in open(a[len('--entries='):]):
        ln=ln.split('#')[0].split()
        if len(ln)==3 and ln[0]=='vu0' and os.path.isdir(vu0):
            m=bytearray(4096)
            for i in (16,17): va,p=ovl[i]; m[va:va+len(p)]=p
            open(os.path.join(vu0,'%s_%04X.bin'%(ln[1],int(ln[2],16))),'wb').write(m); print('synthesized VU0 entry',ln[2])
os.makedirs(outdir,exist_ok=True)
total=0
for g,m in imgs.items():
    ebits=[k for k in range(0,16384,8) if any(m[k:k+8]) and (struct.unpack_from('<I',m,k+4)[0]>>30)&1]
    starts={0}|{k+16 for k in ebits if k+16<16384 and any(m[k+16:k+24])}
    starts|=set(mscal.get(g,[]))
    r=rec.get(g,set())
    print('group',g,'E-bit starts',len(starts),'recorded entries',len(r),'recorded not E-bit/MSCAL start:',sorted('%04X'%x for x in r-starts))
    ent=starts|r
    # analogous small groups share entries
    if g in (7,8,9,10,11): ent|=rec.get(9,set())|rec.get(10,set())
    for e in sorted(ent):
        open(os.path.join(outdir,'%016X_%04X.bin'%(g,e)),'wb').write(m); total+=1
print('synthesized',total)
print('\nIADDIU/IADDI-from-vi0 constants *8 vs recorded JR entries')
for g,m in imgs.items():
    cands=set()
    for k in range(0,16384,8):
        lo=struct.unpack_from('<I',m,k)[0]
        op=lo>>25
        if op==0x08:  # IADDIU
            imm=((lo>>10)&0x7800)|(lo&0x7ff); is_=(lo>>11)&0x1f
            if is_==0: cands.add(imm*8)
    r=rec.get(g,set())
    starts=set()
    print('group',g,'const targets',len([c for c in cands if c<16384]),'recorded entries explained',len(r&cands),'/',len(r),'unexplained',sorted('%04X'%x for x in r-cands))

"""Sky Odyssey: group PNR VU1 recordings by identical 16 KB image and show which .vutext overlays each holds at its VU address.
Usage: python -I tools/vu_bin_images.py extracted/disc/SLUS_201.34 <recorded vu1 dir>...  (see docs/AOT_COVERAGE.md)"""
import struct, sys, os, glob, hashlib
elf, dirs = sys.argv[1], sys.argv[2:]
d=open(elf,'rb').read()
shoff,=struct.unpack_from('<I',d,0x20); shnum,shstrndx=struct.unpack_from('<HH',d,0x30)
secs=[list(struct.unpack_from('<6I',d,shoff+40*i)) for i in range(shnum)]
sstr=secs[shstrndx][4]
name=lambda o:d[o:d.index(b'\0',o)].decode()
S={name(sstr+s[0]):s for s in secs}
tab=S['.DVP.ovlytab']; strt=S['.DVP.ovlystrtab']
ovl=[]
for i in range(tab[5]//12):
    n,ee,vma=struct.unpack_from('<3I',d,tab[4]+12*i)
    nm=name(strt[4]+n-strt[3]); s=S[nm]; vt=S['.vutext']; o=ee-vt[3]+vt[4]; ovl.append((i,vma,d[o:o+s[5]],nm))
files={}
for dd in dirs:
    for f in glob.glob(os.path.join(dd,'*.bin')): files.setdefault(os.path.basename(f),os.path.join(dd,f) if False else f)
imgs={}
for fn,p in sorted(files.items()):
    b=open(p,'rb').read(); imgs.setdefault(hashlib.md5(b).hexdigest()[:8],[]).append(fn)
print('distinct images',len(imgs))
for h,fns in imgs.items():
    b=open(files[fns[0]],'rb').read()
    at=[]
    for i,va,p,nm in ovl:
        k=b.find(p[:64]) if any(p[:64]) else -1
        if b[va:va+len(p)]==p: at.append('%d@ok'%i)
        elif k>=0: at.append('%d@%x(vma %x)'%(i,k,va))
    nz=sum(1 for k in range(0,16384,8) if b[k:k+8]!=bytes(8))
    print(h,len(fns),'nonzero instr',nz,'overlays',at,'entries',sorted(f[17:21] for f in fns)[:40])

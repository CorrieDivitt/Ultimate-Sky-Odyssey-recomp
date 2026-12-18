# writes vulkan-1.def from the export table of a PE file (stdlib only). usage: mkdef.py <dll> <def>
import struct,sys
d=open(sys.argv[1],'rb').read()
pe=struct.unpack_from('<I',d,0x3c)[0]
nsec=struct.unpack_from('<H',d,pe+6)[0]; osz=struct.unpack_from('<H',d,pe+20)[0]
opt=pe+24; magic=struct.unpack_from('<H',d,opt)[0]; assert magic==0x20b
dd=opt+112; exp_rva,exp_size=struct.unpack_from('<II',d,dd)
secs=[struct.unpack_from('<8sIIII',d,opt+osz+40*i)[0:5] for i in range(nsec)]
def off(rva):
    for n,vs,va,rs,rp in secs:
        if va<=rva<va+max(vs,rs): return rva-va+rp
    raise ValueError(rva)
e=off(exp_rva)
nfun,nnames,afun,anames,aord=struct.unpack_from('<IIIII',d,e+20)
names=[]
for i in range(nnames):
    nrva=struct.unpack_from('<I',d,off(anames)+4*i)[0]
    o=off(nrva); names.append(d[o:d.index(b'\0',o)].decode())
open(sys.argv[2],'w').write('LIBRARY vulkan-1.dll\nEXPORTS\n'+'\n'.join(sorted(names))+'\n')
print(len(names),'exports')

"""Unpack a PS2 IOPRP romdir image. Usage: romdir_extract.py IMG OUTDIR"""
import sys, os, struct
b = open(sys.argv[1], 'rb').read(); out = sys.argv[2]; os.makedirs(out, exist_ok=True)
i = b.find(b'RESET\0'); assert i >= 0
ents = []
while True:
    nm, ext, sz = struct.unpack('<10sHI', b[i:i+16]); i += 16
    if nm[0] == 0: break
    ents.append((nm.split(b'\0')[0].decode(), ext, sz))
off = 0
for nm, ext, sz in ents:
    print('%-10s ext=%-4d size=%-7d off=0x%x' % (nm, ext, sz, off))
    if sz and nm: open(os.path.join(out, nm), 'wb').write(b[off:off+sz])
    off += (sz + 15) & ~15
# EXTINFO entries

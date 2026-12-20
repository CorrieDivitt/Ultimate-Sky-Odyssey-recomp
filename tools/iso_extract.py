"""Minimal ISO9660 extractor + listing (read-only on the source). Usage: iso_extract.py ISO OUTDIR LISTING.tsv [--only NAME[,NAME...]]
--only (B88): write only these files (path below the disc root, any case, / or \\, e.g. SO.MPD,EDAT/OBJ.AMD); the listing still has every entry."""
import sys, os, struct
iso, out, lst = sys.argv[1:4]
only = None
if len(sys.argv) > 5 and sys.argv[4] == '--only': only = {x.strip().replace('\\', '/').strip('/').upper() for x in sys.argv[5].split(',') if x.strip()}
f = open(iso, 'rb')
def sec(lba, n=1):
    f.seek(lba*2048); return f.read(2048*n)
pvd = sec(16)
assert pvd[1:6] == b'CD001', 'no PVD'
print('VolumeID:', pvd[40:72].decode().strip(), 'SystemID:', pvd[8:40].decode().strip(), 'blocks:', struct.unpack('<I', pvd[80:84])[0])
print('AppID:', pvd[574:702].decode(errors='replace').strip(), 'Date:', pvd[813:830])
root = pvd[156:190]
rows = []
def walk(lba, size, path):
    data = sec(lba, (size+2047)//2048); i = 0
    while i < len(data):
        l = data[i]
        if l == 0:
            i = (i//2048+1)*2048; continue
        r = data[i:i+l]; i += l
        elba = struct.unpack('<I', r[2:6])[0]; esz = struct.unpack('<I', r[10:14])[0]
        flags = r[25]; nl = r[32]; name = r[33:33+nl]
        if name in (b'\x00', b'\x01'): continue
        name = name.decode('ascii').split(';')[0]
        p = path + '/' + name
        if flags & 2:
            rows.append((p+'/', elba, esz, 'DIR')); os.makedirs(out+p, exist_ok=True) if only is None else None; walk(elba, esz, p)
        else:
            rows.append((p, elba, esz, 'FILE'))
            if only is not None and p.strip('/').upper() not in only: continue
            if only is not None: os.makedirs(os.path.dirname(out+p), exist_ok=True)
            with open(out+p, 'wb') as o:
                f.seek(elba*2048); rem = esz
                while rem:
                    b = f.read(min(rem, 1<<24)); o.write(b); rem -= len(b)
walk(struct.unpack('<I', root[2:6])[0], struct.unpack('<I', root[10:14])[0], '')
with open(lst, 'w') as L:
    for r in sorted(rows, key=lambda x: x[1]): L.write('%s\t%d\t%d\t%s\n' % r)
print(len(rows), 'entries')

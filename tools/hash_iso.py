import sys, hashlib, zlib
p=sys.argv[1]; md5=hashlib.md5(); sha=hashlib.sha1(); crc=0; n=0
with open(p,'rb') as f:
    while True:
        b=f.read(1<<24)
        if not b: break
        md5.update(b); sha.update(b); crc=zlib.crc32(b,crc); n+=len(b)
print("size",n); print("crc32 %08x"%crc); print("md5",md5.hexdigest()); print("sha1",sha.hexdigest())

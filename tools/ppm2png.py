"""ppm2png.py <in.ppm> <out.png> [scale_div]  (own code; P6 only; optional integer downscale by dropping pixels)"""
import sys, zlib, struct
def read_ppm(p):
    b = open(p, 'rb').read()
    parts = b.split(None, 4)
    w, h = int(parts[1]), int(parts[2])
    off = len(b) - w * h * 3
    return w, h, b[off:]
def write_png(p, w, h, rgb):
    raw = b''.join(b'\x00' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(p, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))
if __name__ == '__main__':
    w, h, d = read_ppm(sys.argv[1]); s = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    if s > 1:
        nw, nh = w // s, h // s
        d = b''.join(b''.join(d[(y * s * w + x * s) * 3:(y * s * w + x * s) * 3 + 3] for x in range(nw)) for y in range(nh)); w, h = nw, nh
    write_png(sys.argv[2], w, h, d); print('wrote', sys.argv[2], w, h)

"""step2_sheet.py <out.png> <scale> <ppm> [<ppm> ...]  (own code; docs\SLICE_STEP2.md)
Contact sheet of eye dumps (side-by-side PPM from SKYO_VR_DUMP): the LEFT eye of each file, downscaled by an integer, one file per column; files are tiled in rows of 5."""
import sys
import zlib
import struct


def read_ppm(p):
    b = open(p, 'rb').read()
    parts = b.split(None, 4)
    w, h = int(parts[1]), int(parts[2])
    return w, h, b[len(b) - w * h * 3:]


def write_png(p, w, h, rgb):
    raw = b''.join(b'\x00' + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(p, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))


out, s, files = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
tiles = []
for f in files:
    w, h, d = read_ppm(f)
    ew = w // 2
    nw, nh = ew // s, h // s
    rows = []
    for y in range(nh):
        row = bytearray()
        for x in range(nw):
            o = ((y * s) * w + x * s) * 3
            row += d[o:o + 3]
        rows.append(bytes(row))
    tiles.append((nw, nh, rows))
per = 5
tw, th = tiles[0][0], tiles[0][1]
nrows = (len(tiles) + per - 1) // per
W, H = tw * min(per, len(tiles)) + 4 * (min(per, len(tiles)) - 1), th * nrows + 4 * (nrows - 1)
canvas = [bytearray(b'\x20' * (W * 3)) for _ in range(H)]
for i, (nw, nh, rows) in enumerate(tiles):
    r, c = divmod(i, per)
    ox, oy = c * (tw + 4), r * (th + 4)
    for y in range(nh):
        canvas[oy + y][ox * 3:(ox + nw) * 3] = rows[y]
write_png(out, W, H, b''.join(bytes(r) for r in canvas))
print('wrote', out, W, H)

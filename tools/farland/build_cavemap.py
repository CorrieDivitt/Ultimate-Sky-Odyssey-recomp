r"""Sky Odyssey: floor and roof layers around the runway records that lie UNDER the land (cave runways), for the landing guide (docs\LANDING_GUIDE.md "Any runway").
Own code. Reads build/farland/farland.bin and build/farland/heightmap.bin (both derived from the owner's disc image, git-ignored) and a RAM dump (a local file, never in git) for the runway records;
writes build/farland/cavemap.bin (derived data: never commit it).

usage: python tools/farland/build_cavemap.py --ram build/flightstate/r6900/ram.bin [--far ...] [--heightmap ...] [--out build/farland/cavemap.bin]

For each record whose area lies far under the terrain (4 of its 5 points, centre and corners, have terrain 60 m or more above the record's height: the same test as the guide's `is_buried`)
a tile of 25 m cells covers the record's box plus 1200 m on every side. A cell holds the heights of every sample of every L0 triangle in it (lattice about 3 m apart); sorted, the first
gap of more than 12 m separates the FLOOR (top of the lowest layer) from the ROOF (the lowest height after the gap; none = open sky). The guide then keeps a cave path above floor + 1 m and
below roof - 8 m (several tiles may overlap: the first that has the point is used).
File (little endian): 'SKCV', u32 version 1, u32 cell metres, u32 tile count; per tile: i32 x0, i32 z0 (cell index of the tile's first cell), u32 w, u32 h, i16 floor[w*h], i16 roof[w*h]
(row z, column x; floor -32768 = no surface sampled, roof 32767 = nothing above the floor).
"""
import argparse, os, struct
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CELL, MARGIN, LAT, GAP = 25, 1200, 12, 12


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ram", required=True)
    ap.add_argument("--far", default=os.path.join(ROOT, "build", "farland", "farland.bin"))
    ap.add_argument("--heightmap", default=os.path.join(ROOT, "build", "farland", "heightmap.bin"))
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "farland", "cavemap.bin"))
    a = ap.parse_args()
    if not os.path.exists(a.far):   # a worktree under <project>\\build\\: the data lives in the project
        base = os.path.join(ROOT, "..", "..", "build", "farland")
        if os.path.exists(os.path.join(base, "farland.bin")):
            a.far = os.path.join(base, "farland.bin")
            if a.heightmap.startswith(ROOT): a.heightmap = os.path.join(base, "heightmap.bin")
            if a.out.startswith(ROOT): a.out = os.path.join(base, "cavemap.bin")
    ram = open(a.ram, "rb").read()
    u32 = lambda o: struct.unpack_from("<I", ram, o)[0]
    i64 = lambda o: struct.unpack_from("<q", ram, o)[0]
    hd = np.fromfile(a.heightmap, dtype="<u4", count=5)
    hc, hw, hh = int(hd[2]), int(hd[3]), int(hd[4])
    H = np.fromfile(a.heightmap, dtype="<i2", offset=20).reshape(hh, hw)
    ter = lambda x, z: int(H[min(max(int(z // hc), 0), hh - 1), min(max(int(x // hc), 0), hw - 1)])
    node, recs = u32(0x28BDC0), []
    while node != 0x28BDC0 and node:
        rec = u32(node + 8)
        cs = [(i64(rec + 8 + 16 * i) / 32768.0, i64(rec + 16 + 16 * i) / 32768.0) for i in range(4)]
        up = -i64(rec + 0x48) / 32768.0
        c = (sum(p[0] for p in cs) / 4, sum(p[1] for p in cs) / 4)
        n = (ter(*c) > up + 60) + sum(ter(*p) > up + 60 for p in cs)
        if n >= 4: recs.append((i64(rec) & 0xFFFFFFFF, cs, up))
        node = u32(node)
    m = np.memmap(a.far, dtype=np.uint8, mode="r")
    magic, ver, nch, ntex, alb = struct.unpack_from("<4s4I", m, 0)
    d0 = 32 + ntex * 16
    chunks = {}
    for i in range(nch):
        cx, cz = struct.unpack_from("<HH", m, d0 + i * 104)
        chunks[(cx, cz)] = d0 + i * 104
    tiles = []
    for rid, cs, up in recs:
        x0 = int((min(p[0] for p in cs) - MARGIN) // CELL); x1 = int((max(p[0] for p in cs) + MARGIN) // CELL)
        z0 = int((min(p[1] for p in cs) - MARGIN) // CELL); z1 = int((max(p[1] for p in cs) + MARGIN) // CELL)
        w, h = x1 - x0 + 1, z1 - z0 + 1
        cell_l, hgt_l = [], []
        for cx in range(max(0, (x0 * CELL) // 4000), (x1 * CELL) // 4000 + 1):
            for cz in range(max(0, (z0 * CELL) // 4000), (z1 * CELL) // 4000 + 1):
                o = chunks.get((cx, cz))
                if o is None: continue
                nv, ni, vo, io = struct.unpack_from("<IIQQ", m, o + 20)
                xyz = np.frombuffer(m[vo:vo + nv * 28].tobytes(), dtype=np.uint8).reshape(nv, 28)[:, :12].copy().view("<f4").reshape(nv, 3).astype(np.float64)
                xyz[:, 0] += cx * 4000; xyz[:, 2] += cz * 4000
                tri = np.frombuffer(m[io:io + ni * 4].tobytes(), dtype="<u4").reshape(-1, 3)
                tri = tri[(tri < nv).all(axis=1)]
                A, B, C = xyz[tri[:, 0]], xyz[tri[:, 1]], xyz[tri[:, 2]]
                for la in range(LAT + 1):
                    for lb in range(LAT + 1 - la):
                        P = A * (la / LAT) + B * (lb / LAT) + C * (1 - la / LAT - lb / LAT)
                        ix = (P[:, 0] // CELL).astype(np.int64) - x0; iz = (P[:, 2] // CELL).astype(np.int64) - z0
                        ok = (ix >= 0) & (ix < w) & (iz >= 0) & (iz < h)
                        cell_l.append((iz[ok] * w + ix[ok]).astype(np.int64)); hgt_l.append(np.round(-P[ok, 1]).astype(np.int32))
        floor = np.full(w * h, -32768, np.int16); roof = np.full(w * h, 32767, np.int16)
        if cell_l:
            cl = np.concatenate(cell_l); hg = np.concatenate(hgt_l)
            key = np.unique(cl * 20000 + (hg + 5000))   # sorted by cell then height, duplicates gone
            cl = key // 20000; hg = (key % 20000 - 5000).astype(np.int32)
            first = np.r_[True, cl[1:] != cl[:-1]]
            last = np.r_[cl[1:] != cl[:-1], True]
            gap = (cl[1:] == cl[:-1]) & ((hg[1:] - hg[:-1]) > GAP)   # gap between element i and i+1
            # per cell: the first gap; floor = hg[i], roof = hg[i+1]
            gi = np.nonzero(gap)[0]
            gcell = cl[gi]
            firstgap = np.r_[True, gcell[1:] != gcell[:-1]] if len(gi) else np.zeros(0, bool)
            gi = gi[firstgap]
            # the floor of a cell without a gap is its highest sample; with a gap, the top of the lowest layer
            nogap = np.ones(w * h, bool); nogap[cl[gi]] = False
            cells = cl[last]; floor[cells[nogap[cells]]] = hg[last][nogap[cells]].astype(np.int16)
            floor[cl[gi]] = hg[gi].astype(np.int16); roof[cl[gi]] = hg[gi + 1].astype(np.int16)
        tiles.append((x0, z0, w, h, floor, roof))
        cc = ((x0 + w // 2) - x0) + ((z0 + h // 2) - z0) * w
        fl = floor.reshape(h, w); rf = roof.reshape(h, w)
        cx_, cz_ = int((sum(p[0] for p in cs) / 4) // CELL) - x0, int((sum(p[1] for p in cs) / 4) // CELL) - z0
        print("0x%X record height %.0f: tile %d x %d cells at cell (%d, %d); centre cell floor %d roof %d" % (rid, up, w, h, x0, z0, fl[cz_, cx_], rf[cz_, cx_]))
    with open(a.out, "wb") as f:
        f.write(struct.pack("<4sIII", b"SKCV", 1, CELL, len(tiles)))
        for x0, z0, w, h, fl, rf in tiles:
            f.write(struct.pack("<iiII", x0, z0, w, h)); f.write(fl.astype("<i2").tobytes()); f.write(rf.astype("<i2").tobytes())
    print("wrote", a.out, len(tiles), "tiles")


if __name__ == "__main__":
    main()

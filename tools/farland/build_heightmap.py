r"""Sky Odyssey: a coarse terrain-height raster for the landing guide's terrain check (docs\LANDING_GUIDE.md "Any runway").
Own code. Reads build/farland/farland.bin (git-ignored, derived from the owner's disc image: docs/FAR_TEX.md for the format) and writes
build/farland/heightmap.bin (also git-ignored, derived data: never commit it).

usage: python tools/farland/build_heightmap.py [--far build/farland/farland.bin] [--out build/farland/heightmap.bin]

Result: the HIGHEST surface point (metres above the game's zero level, so conservative for a flight-path check) in each CELL x CELL metre cell of the
whole world (160 x 280 km), from every vertex of the full-detail (L0) land mesh of every chunk (4000 m chunks, chunk-local vertex coordinates, y negative = up),
and a cell without a vertex takes the maximum of its neighbours (repeated 3 times at most). The landing code reads the cell of the point and of the plate's corners. No chunk = sea = 0.
File (little endian): 'SKHM', u32 version 1, u32 cell metres, u32 width, u32 height, then width*height int16 (row z, column x; metres up, i.e. -y).
"""
import argparse, os, struct, sys
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CELL = 100
W_KM, H_KM, CH = 160, 280, 4000


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--far", default=os.path.join(ROOT, "build", "farland", "farland.bin"))
    ap.add_argument("--out", default=os.path.join(ROOT, "build", "farland", "heightmap.bin"))
    a = ap.parse_args()
    if not os.path.exists(a.far):   # a worktree under <project>\build\: the data lives in the project
        alt = os.path.join(ROOT, "..", "..", "build", "farland", "farland.bin")
        if os.path.exists(alt): a.far = alt; a.out = os.path.join(os.path.dirname(alt), "heightmap.bin") if a.out.startswith(ROOT) else a.out
    m = np.memmap(a.far, dtype=np.uint8, mode="r")
    magic, ver, nch, ntex, alb = struct.unpack_from("<4s4I", m, 0)
    assert magic == b"SKFL", "not a farland file"
    d0 = 32 + ntex * 16
    gw, gh = W_KM * 1000 // CELL, H_KM * 1000 // CELL
    g = np.full((gh, gw), -32768, np.int32)   # -32768 = no vertex yet
    per = CH // CELL
    have = np.zeros((gh, gw), bool)
    for i in range(nch):
        o = d0 + i * 104
        cx, cz, ymin, ymax, _ = struct.unpack_from("<HHffQ", m, o)
        nv, ni, vo, io = struct.unpack_from("<IIQQ", m, o + 20)
        if nv == 0: continue
        raw = np.frombuffer(m[vo:vo + nv * 28].tobytes(), dtype=np.uint8).reshape(nv, 28)
        xyz = raw[:, :12].copy().view("<f4").reshape(nv, 3)
        ix = np.clip((xyz[:, 0] // CELL).astype(np.int64), 0, per - 1) + cx * per
        iz = np.clip((xyz[:, 2] // CELL).astype(np.int64), 0, per - 1) + cz * per
        up = np.round(-xyz[:, 1]).astype(np.int32)
        ok = (ix < gw) & (iz < gh)
        np.maximum.at(g, (iz[ok], ix[ok]), up[ok])
        have[iz[ok], ix[ok]] = True
    g[~have] = -32768
    # fill cells without a vertex that lie inside a chunk: the maximum of the 8 neighbours, repeated twice; elsewhere (no chunk at all) = sea = 0
    chunk_has = np.zeros((70, 40), bool)
    for i in range(nch):
        cx, cz = struct.unpack_from("<HH", m, d0 + i * 104)
        chunk_has[cz, cx] = True
    for _ in range(3):
        p = np.pad(g, 1, constant_values=-32768)
        nb = np.max(np.stack([p[1 + dy:1 + dy + gh, 1 + dx:1 + dx + gw] for dy in (-1, 0, 1) for dx in (-1, 0, 1)]), axis=0)
        g = np.where(g == -32768, nb, g)
    inside = np.repeat(np.repeat(chunk_has, per, axis=0), per, axis=1)
    g[(g == -32768) | ~inside] = 0
    out = np.clip(g, -32767, 32767).astype("<i2")
    with open(a.out, "wb") as f:
        f.write(struct.pack("<4s4I", b"SKHM", 1, CELL, gw, gh))
        f.write(out.tobytes())
    print("wrote", a.out, gw, "x", gh, "cells of", CELL, "m; highest", int(out.max()), "m, lowest", int(out.min()), "m; chunks", nch)


if __name__ == "__main__":
    main()

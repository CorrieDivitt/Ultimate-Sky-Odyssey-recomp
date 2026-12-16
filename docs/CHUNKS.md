# Terrain chunks: map size, load path, ways to keep more resident (2026-12-13)

Static reading only (ELF `extracted\disc\SLUS_201.34` via `tools\camdis.py`; `extracted\disc\SO.MPD`). No run. Scratch: `build\inv_chunks\`
(`mpd_table.py`, `mpd_runs.py`, `mpd_grid.py`, `map_dis.txt` = 0x1D8800-0x1D9C00, `terr_dis.txt` = 0x1DA148-0x1DA600).
O = observed in code/data, I = inferred, G = guess.

## Findings first
- **One world, not per-stage maps (O).** `SO.MPD` = 0x5800-byte table of 2816 (offset, size) u32 pairs (2800 used), then raw chunks back to back,
  2048-aligned. Index = z*40 + x (0x1D8960: `mult v1, a1, 0x28`); bounds x < 40 (0x1D8F34 `slti 0x28`), z < 70 (0x1D8F3C `slti 0x46`).
  So the world is 40 x 70 chunks of 4000 m = 160 x 280 km. 802 chunks are land (size != 0x9700); 1998 are 0x9700 = 38.6 KB "sea" chunks.
  Land occupies x 6..39, z 9..58 (map picture: `python -I build\inv_chunks\mpd_grid.py extracted\disc\SO.MPD`). Which stage uses which area: NOT checked.
- **Bytes per chunk (O):** land mean 655 KB, max 0x120018 (1.13 MB); all land 513 MB, whole file 587 MB. Worst window sums: 3x3 8.6 MB, 5x5 21.9 MB, 7x7 40.5 MB.
- **H1 REFUTED for EE RAM** (whole map = 513 MB vs 32 MiB; `ps2::kRamSize = 32u << 20`, `external\ps2-native-recomp\runtime\include\ps2\memory.hpp:10`).
  Trivially feasible on the HOST (587 MB file, could be mmapped).
- **Load path (O):** 0x1D88F0 sceCdSearchFile `\SO.MPD;1` (string 0x27C048) into 0x585CE8, reads 0x16 sectors (the table) to 0x57ACC0.
  Slot buffers: 0x1D8CE8 allocates 9 x 0x122000 (1.13 MB, align 0x80) with 0x1F1D38 (heap ctl 0x2974E0), pointers at 0x3BC350[row*3+col]
  (= 10.2 MB of heap); freed by 0x1D8DC8. Per frame 0x1D9370 -> 0x1D9270: if a read is pending, poll 0x1D8AA8 (sceCdSync(1) 0x2013A8 /
  error 0x201D10, retry 0x1D8A38, reopen after 11 tries); else 0x1D9780 picks wanted, first slot with wanted != resident -> 0x1D9910
  (free that slot's actors, clear 1 KB spawn flags at 0x3B9F50 + slot<<10) -> 0x1D8960 starts ONE async sceCdRead (0x1B4C20: lsn = file
  LSN + off/2048, ceil(size/2048) sectors, into the slot buffer). On completion 0x1D9720: resident = wanted = z<<8|x, then 0x1D9F08 fix-up.
  Stage start 0x1D9068 fills all 9 synchronously (0x1D8B00 waits). Debug alt path 0x1D8C18 reads `host:mpd/xNNNzNNN.cxl`.
- **Slots are a toroidal ring (O):** slot = chunk index mod 3 (0x1D8E50, 0x1D90D8). **No compression (O):** chunk is raw; fix-up 0x1D9F08
  rebases 6 pointers at +0x8010..+0x8024, an 8x8 table at +0x8100 (500 m blocks, I) and 16x16 at +0x8200, flag bit0 of +0x8008; so a chunk is
  relocatable to any address (I). First 0x8000 bytes = 0x30-byte spawn records (floats) used by 0x1D9490 -> 0x182718 (I).
- **Draw (O):** 0x1D9370 calls 0x1DA148(a0 = buffer, a1 = x*4000<<15, a2 = z*4000<<15) per resident slot, with gp-0x5104 = slot.
- **Whole-map low-detail model: none found (G).** ELF strings only show IT_Map1-4 / SE_MapZoomIn/Out (a 2D map screen). Not searched in data.

## Approaches, ranked (effort / risk; all U)
1. **Extra terrain-only ring via cave (M / medium).** Raise PNR `kRamSize` to 64-128 MiB (G: game never sees it), host loads chunks from
   SO.MPD into RAM >= 0x2000000, calls fix-up 0x1D9F08, and a cave after the 0x1D9370 loop calls 0x1DA148 for each extra chunk. No actors,
   no disc timing, no pool overflow. Unknowns: does 0x1DA148 use gp-0x5104 slot state or DMA from buffer addresses PNR masks to 32 MB; texture residency.
2. **Widen game ring to 5x5 (L / high).** Constants 3/0xC/2 in 0x1D8818, 0x1D8CE8, 0x1D8DC8, 0x1D8E50, 0x1D9068, 0x1D9270, 0x1D9370, 0x1D9780,
   0x1D9910; relocate wanted 0x57AC80 (room for 16 words before 0x57ACC0), resident 0x585CC0 (10 before 0x585CE8), ptrs 0x3BC350, flags
   0x3B9F50 (exactly 9 KB, abuts 0x3BC350); 25 x 1.13 MB buffers do not fit 32 MiB; actors (400-pool) for 25 chunks.
3. **Host draws far terrain itself from SO.MPD (L / high):** geometry format inside a chunk not decoded (not in MODELS.md).

## Not verified
Free heap at run time; PNR DMA/VIF address masking above 32 MB; stage-to-area mapping; whether CD reads are instant in PNR.

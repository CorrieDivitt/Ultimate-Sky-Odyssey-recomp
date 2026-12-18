# Terrain chunk geometry decode (SO.MPD 'CXL' chunks) vs the tap (2026-12-13)

Static reading of `extracted\disc\SLUS_201.34` plus 3 offline replays (`build\inv_perf\run.sh`, skyo_vf, run-15 pads, muted + hidden
confirmed in stderr). Scratch and scripts: `build\inv_decode\` (`cxl.py` = the decoder, `census.py`, `match.py`/`icp.py`/`tmatch.py`/
`clipm.py` = tap comparison, `attr.py`/`colfit.py`/`colcmp.py`/`colop.py`/`conflict.py` = UV/colour, `eedis.py` = EE disassembler with
lq/sq/MMI, `flow.py` = per-handler record layout, `vu\` = VU listings from `tools\vu_disasm.py`). Outputs `build\inv_decode\out\`.
O = observed, I = inferred, G = guess.

## Findings first
- **Verdict: geometry, UVs and texture choice decode exactly; vertex colours are static but the lighting formula is only approximated.**
- **Match (O, field 7988, D2):** the tap's terrain section (records 1..20372 of 24180) = 20372 triangles: **97.2% match a decoded
  triangle vertex-for-vertex within max(1 m, 2 px quantum), 100% when the VU1-clipped pieces are counted** (each clipped piece lies on one
  decoded triangle; their new vertices sit on the game clip edge, screen x = 965). Field 8194 (D3): 97.2% / 100% of 20098. Median vertex
  error 0.29 m (screen quantum at ~3 km). Records after 20372 (near own plane, sea surface tbp 3480 at y = 0, objects) are not chunk
  geometry. Transform used: view = (world - eye) x M, M = 3x3 at 0x57A600, eye = s64 /32768 at 0x57A830/838/840; ICP correction
  0.98/0.04/-0.79 m (RAM dump is ~6 fields after the dumped field).
- **Texture (O):** all 19809 matched textured triangles: decoded TEX0.TBP == tap TBP. **UV (O, 8769 vertices):** 84% exact, 94% within 0.02,
  max 0.056 (cause of the small deltas not found).
- **Format (O, EE code):** header at +0x8000 'CXL\0'; +0x10..+0x14 texture GIF upload; +0x14 POS float4 (x, y, z, 1) chunk-local metres
  (x, z 0..4000, y negative = up); +0x18 NRM float4 (unit, w = 1); +0x1C TEX 16-byte entries (TEX0 64-bit + second register word);
  +0x20 COL float4 RGBA (e.g. 178.5,178.5,178.5,128); +0x24 UV float2. +0x8100 [row z][col x] u32 -> block command stream; +0x8600 block
  boxes (xmin,xmax,ymin,ymax,zmin,zmax,...) 32 B. Stream: u16 op, u16 count (0 = end), then count records of u16 indices. Handler table
  0x26E350 (16 entries). op bits: 1 = textured, 2 = per-vertex normals, 4 = per-vertex colours, 8 = quad. Record = pos[nv], nrm[1|nv],
  col[1|nv], then if textured tex[1], uv[nv]. Quads split as a fan (0,1,2)+(0,2,3) (O: 8283 fan vs 24 strip-like hits). World =
  (x*4000 + px, py, z*4000 + pz). In-RAM chunks equal the file except the rebased header/tables +0x8008..+0x85FC (O, all 9 slots).
- **Colours (O): static between fields** (same vertex, fields 7988 vs 8194: 98.8% identical; changes only near the player). VU1 (O, group 1
  at 0x11E0): colour = base x (LC . max(0, LD . [n,1])), two 4x4 VU1 register matrices vf5-8, vf9-12, no position term. One-light fit
  (G-quality): base x (0.318 + 0.41 max(0, n.L)), L = (0.031, -0.899, -0.437): 73% of vertices within 4/255, 87% within 8; median error 1.4.
  4% of vertices are off by > 20, mostly in a few blocks (worst: chunk (36,32) block (5,3), next to the player), same normal giving 12..127:
  **not explained** by normal-only lighting (I: something per-block or dynamic near the player).
- **Counts (O):** all 802 land chunks decode with no stream error: **5,635,962 triangles, mean 7027/chunk, median 5900, max 17168 (26,19)**.
  Ops: 11 (textured quad, smooth) 2.18M records, 3 (textured tri, smooth) 0.74M, 9 0.13M, 15 0.10M. The 9 chunks of D2: 36,553 triangles
  (game drew 20.4k after block culling).
- **Decimation (I):** whole map 5.6M tris; a far mesh at ~50-100k tris needs ~60-110x reduction (e.g. 80 m grid -> 640 m+).

## Not verified
VU1 light matrices (vf5-vf12) values and where they come from (stage / time of day); the off-by->20 blocks; second stage or time of day
(both fields here are the same stage, player nearly still: eye moved 52 m); the per-op VU programs other than 0x11E0 (op 11 kicks MSCAL 0);
UV deltas up to 0.056; tbp for the CLUT/texture data inside +0x10..+0x14 not decoded into images here.

## Colours, exact (2026-12-13, 2 replays: CL1 to field 7990, CL2 to 21000; muted + hidden confirmed in stderr)
Scripts `build\inv_decode\colexact.py` (formula vs tap), `coltri.py` (outlier re-match), `colnear.py`, `lights.py` (reads the
parameters from a RAM dump). Dumps `build\inv_decode\out\CL\` (`vu1_5000.txt` = VU1 registers + data memory at GS draw #5000 of
field 7988 via `PS2_DUMP_VU1AT`; `CL1.ram`, `CL2_21000.ram`).

### Findings first
- **Formula (O, matches the tap):** for each vertex, normal n (chunk NRM entry), base colour B (chunk COL entry, float RGBA):
  `d_k = max(0, n . L_k)` for k = 0,1,2; `rgb = floor(B.rgb * (C_0.rgb d_0 + C_1.rgb d_1 + C_2.rgb d_2 + A.rgb))`; `alpha = B.a` (128).
  No clamp is needed (max factor seen 0.82; FTOI0 truncates). Same formula for every op (1,3,5,7,9,11,15; per-vertex colour ops too).
- **Fit (O, field 7988, 59,427 matched tap vertices):** 98.65% exact, 98.81% within 4/255. All 708 outliers lie in one 500 m block
  (chunk (36,32), block x 3 z 5), inside a dense cluster of sub-metre triangles ~300 m from the eye (~(145967..145993, -81, 130575..130597)).
  Re-matching those 398 tap triangles to decoded triangles within 0.3 m, **100%** have a colour-consistent decoded triangle (null with random
  colours: 0.5%): they are vertex-correspondence errors of the 1 m match, not a lighting term. Outside that block: **99.996% exact, 100% within 4**.
  Field 8194 (D3): 98.71% exact / 98.87% within 4 with the same parameters.
- **Parameters (O):** VU1 `vf5..vf8` (LD) and `vf9..vf12` (LC) are loaded by the VU1 program at 0x21F8 (13 LQI: vf1..vf13). EE terrain draw
  0x1DA244 calls 0x1CD408 with a0 = **0x57A640** (light matrix), t0 = **0x57A050** (light colours); VU0 micro at 0 (group 3) rotates the
  light matrix by the chunk's local matrix (identity for terrain: VU1 vf5..vf7 are bit-identical to RAM 0x57A640..0x57A660) and forces
  vf8 = (0,0,0,1) (the RAM 4th row (-1,-1,-1,1) is discarded).
  - `L_k = (q0[k], q1[k], q2[k])`, q_i = the float4 at 0x57A640 + 16 i (column k of the 3x3). This replay: L0 = (0, -0.6468, -0.7627),
    L1 = (-0.4402, -0.3318, 0.8343), L2 = (0.9578, -0.2410, -0.1565) (y negative = up, so these point toward the lights).
  - `C_k` = float4 at 0x57A050 + 16 k (k = 0..2), `A` = float4 at 0x57A080 (ambient). This replay: 0.64, 0.448, 0.256 (grey), ambient 0.07.
- **Source (O, code; I for semantics):** 0x1B5208 builds both from 3 light directions (negated) + 3 colours + ambient in 0x579E30..0x579F10.
  Callers: 0x1B100C (init) and 0x1B1624 = a **time-of-day + weather** routine (0x1B1108): t = clock 0x284324 / day length 0x2828BC (86400);
  colours interpolated from 24-hour tables 0x26AE60 (sun colour), 0x26AFF0 (ambient), 0x26B170 (sky/fog RGB); directions rotated by an
  angle from t; colours desaturated/scaled by weather values 0x284350 and 0x284338 (/100). Many mission-setup sites (0x13xxxx) write the
  clock and weather; 0x135A20 advances the clock under input-flag conditions (O, checked in code 2026-12-18 (prompted by outside notes): it is inside the debug menu "Time Set" page 0x1359A0, see GAME_CLOCK.md).
- **Variation (O this replay, I in general):** clock 43200 s (12:00), weather 0/0 and identical lights at fields 7990, ~7994, ~8200 and 21000
  (eye moved ~16 km). Hour 12 of the tables = exactly the values seen (0.64, 0.07, sky 160,180,255). **Different missions/times of day will
  give different values (I, from the code; not observed)** -> a host mesh must read them at run time, not bake them.

### Host code needed (per frame, from EE RAM)
Read 7 float4: 0x57A640, 0x57A650, 0x57A660 (L columns) and 0x57A050..0x57A080 (C0, C1, C2, A); bake per vertex (or do it in the
shader with the chunk normal and base colour as attributes): `floor(B.rgb * (sum_k C_k.rgb * max(0, dot(n, L_k)) + A.rgb))`, alpha B.a.
Re-bake when any of the 112 bytes change (cheap compare).

### Not verified
Values in another mission / time of day / weather (needs a replay or save in a different mission); which missions set which clock;
the 0x135A20 clock-advance condition (since found: debug "Time Set" page 0x1359A0, GAME_CLOCK.md); lighting of non-terrain objects (other entries use 0x57A150/0x57A190/0x57A5B0 copies).

# Far land with the game's textures, albedo maps and run-time lighting (2026-12-13)

Switches (defaults 1 in the skyo_vf kDefaults; 0 = off): `SKYO_VR_FARLAND_TEX` (L0 drawn with the game's textures/UVs; off = L0 groups flat in their mean texture colour, as run 22),
`SKYO_VR_FARLAND_MAP` (L1/L2 sample a baked albedo map; off = per-vertex mean albedo), `SKYO_VR_FARLAND_LIGHT` (lighting read from the game's RAM; off = the old one-light fit).
`SKYO_VR_FARLAND_L0` default now 20000 m (L1 45000). Tests: `SKYO_VR_FARLAND_RING=1` (+ `_RING_LOD=0..2`, `_RING_BIAS`) paints ours over the chunks the game draws (depth-tested, small bias) for comparison pictures;
`SKYO_VR_FARLAND_UPLOAD_MB` (12) streaming budget per frame. Data: `python tools\farland\build_farland.py` (run WITHOUT -I: numpy) -> `build\farland\farland.bin` v2, 669 MB, ~2 min, git-ignored.
Code: `tools\farland\build_farland.py`, `src\vr\shaders\far.vert/far.frag` (+ `vr_shaders_spv.h` via `src\vr\build_shaders.py`), `vr_render.cpp` (create_farland, far_upload_step, far_write_lights, record_farland), `vr_bridge.cpp` (light words per vblank).

## What it does
- Textures: all 14,424 terrain texture references decode (PSMT8/PSMT4/PSMCT32 + CLUT, same GS tables as the runtime) to 1,699 distinct textures (146 MB RGBA8). All are resident on the GPU (streamed 12 MB per frame, needed ones first; ~0.5 s at start); same RGBA8 + mip chain upload and the same sampler (linear, mips, anisotropy 8, wrap/clamp per texture from the chunk's TEX entry second word = CLAMP) as the tapped prims.
- Game state matched (O, DIAG of the tapped draws, field 8400): terrain = TFX modulate, TCC 1, alpha blend Cs*As+Cd*(1-As) with As = vertex alpha x texel alpha, depth test + write, no alpha test, linear filter. Our L0 uses the same pipeline blend, the world.frag modulate and the same sRGB output conversion.
- Lighting: vertex shader `floor(B * (sum_k C_k max(0, n.L_k) + A))` with the 7 float4 read in the same vblank as M and eye. Logged: `LIGHT 1 ... L0 (-0.0000 -0.6468 -0.7627) ... C0 0.640 ... A 0.070` = the CHUNK_DECODE values.
- L0 = all 5.89M decoded triangles (9.47M vertices of 28 B, triangles sorted into 14,428 (texture, wrap) groups). L1/L2 = clustered (20 / 8 cells) with averaged normals + per-chunk albedo map 256x256 RGB (top-down render at 1024^2, 4x4 box, alpha-weighted, stored albedo/1.5), uv = chunk xz/4000.
- Untextured / undecoded-index (op 0x6f, 48,487 of 5.6M triangles) are drawn untextured tinted by the chunk's mean texture colour.

## Measurements (offline replay, 1000x900 per eye, 4x MSAA, RTX 4090, pose 2500 m up, field ~9000)
| | L0 14 km | L0 20 km (default) |
|---|---|---|
| far triangles / draw calls per eye | 232k / 657 | 336k / 930 |
| far land GPU time, both eyes (timestamps) | 0.019 ms | 0.047 ms |
| far land CPU record time, both eyes | 0.10 ms | 0.10 ms |
| whole eye pass GPU (world + far + HUD) | 0.20 ms | 0.23 ms |
GPU memory (ours): far vertex 265 MB + index 76 MB (device local), textures 198 MB (with mips), albedo maps 269 MB (with mips) = ~808 MB; the game's own textures add ~609 MB.

## Hand-over check (O)
`docs\far_images\fartex_handover_game_vs_ours.png`: same field, the game's chunks vs ours painted over them (RING=1): mean |difference| 1.3-3.8 levels on slopes (correlation 0.98-0.999), full image mean 0.9. Differences that remain: the aircraft shadow and the sea at the coast (the game blends its own surfaces there, ours overpaints), texels ~2-3 % darker (not explained), UV deltas up to 0.056 (CHUNK_DECODE). `fartex_lod_map_vs_game.png`: L1/L2 + map vs the game, extreme close range.

## Risks
LOD pops at 20 / 45 km (geometry, now colour-matched through the map); a cross-fade is not free: both LODs need drawing with alpha-to-coverage or dithered discard in the overlap band (~+1 draw of the band's chunks, no new data) - cheap in cost, ~half a day of work. The map is 15.6 m per texel: fine beyond 14 km, soft closer (the RING_LOD pictures are the worst case). Other missions/times of day: lights are read live, not seen.

# The 48,487 "odd" triangles: global animated textures (I56, 2026-12-17)

O = observed, I = inferred. Scripts `build\inv56\` (`sites.py` stream reader with the texture index, `tex.py` decoder, `cmpdraw.py` / `colour.py` recorded prims against decoded ones, `hsh.py` runtime hashes, `run56.sh` + `s56.txt` hidden test flight).

**Verdict: all 48,487 decode offline. The index is absolute into a global set on the disc. The game does not draw these triangles as land: it puts them in its sorted see-through list, so they keep being drawn when the game's land is dropped.**

## The rule (O, code)
- Handler table 0x26E350 has 0xA0 entries and is indexed by the WHOLE op. 0x00-0x1F are the 16 plain land routines. 0x20-0x9F are others (0x1DC8C0..0x1E18xx); low 4 bits = same record layout. Bits 0x40 / 0x60 / 0x80 pick a drawing type.
- These routines compute slot k = index - 0x148 (328); UV = chunk UV + float2 at 0x3671A0 + 16 k; texture handle h = u32 at 0x3673A0 + 4 k; TEX0 = u64 at 0x265FC0 + 8 h (static table in the ELF, equal in 4 RAM dumps). The handles are set once by 0x1D9B28.
- Each polygon is queued by 0x19C408 into the list drawn at 0x19C974 (back to front), only if its depth is <= the float at 0x2834A0 (2000.0 in the ELF, 11762 in our patched RAM dump).
- Texels and CLUTs: `\EDAT\EFCIMAGE.CXG`, a plain GIF upload stream from byte 0. `run_gs_upload(file, 0, len)` then `decode_tex(mem, TEX0)`. All PSMT8 + CT32 CLUT, wrap = repeat (CLAMP 0), linear, no mips.

| index | h | TEX0 address (ELF) | size | triangles | chunks | what (I by look) | UV added, T = counter 0x283FA0 |
|---|---|---|---|---|---|---|---|
| 329 | 0x00 | 0x265FC0 | 64x64 | 68 | 3 | wooden fence, texel alpha 0 or 127 | none |
| 336 | 0x14 | 0x266060 | 64x64 | 7,328 | 17 | brown river | v + (T & 511) / 512 |
| 337 | 0x18 | 0x266080 | 64x64 | 1,443 | 6 | blue-green river | v + (T & 511) / 512 |
| 339 | 0x1C | 0x2660A0 | 64x64 | 22,267 | 35 | pale water, alpha 114-126, tinted by vertex colour | v + (T & 127) / 128 |
| 340 | 0x24 | 0x2660E0 | 128x64 | 139 | 3 | as 339, alpha 108 | v + (T & 127) / 128 |
| 341 | 0x22 | 0x2660D0 | 128x128 | 1,028 | 1 | lava | u = small sway, v = running sum at 0x2836B8 |
| 342 | 0x16 | 0x266070 | 64x64 | 6,055 | 8 | mist / falling water, lower layer, alpha 41-117 | v + (T & 255) / 256 |
| 343 | 0x26 | 0x2660F0 | 64x64 | 6,055 | 8 | second layer of 342, alpha 65-102 | v + (T & 127) / 128 |
| 344 | 0x28 | 0x266100 | 64x64 | 2,052 | 1 | 342 turned 90 degrees | u + (T & 255) / 256 |
| 345 | 0x2A | 0x266110 | 64x64 | 2,052 | 1 | 343 turned 90 degrees | u + (T & 127) / 128 |

- Chunks x 32..39, z 9 (O): only 342-345. Every polygon of 342 has an identical 343 polygon (3,103 of 3,103, same UV), and 344 / 345 likewise (1,130 of 1,130). Steep sheets from 840 to 2,118 m up; vertex alpha fades to 0 at edges, so the chunk colour's ALPHA is needed (the builder drops it today).
- Unused: 338 (handle 0x1A) has no triangles in the 802 chunks.

## Proof (O)
- 329 and 337: the decoded texels give the recorded runtime hashes d79395ab008194db and 89c079351922a919. Fence: 20 of 20 decoded triangles of chunk (26,37) were drawn in fields 8850, 10100 (a1) and 5550 (b1), UV offset 0, 180 of 180 vertex colours exact with the land light formula. 337: UV offset (T & 511) / 512, one step between consecutive fields.
- 336, 337, 339, 340, 341, 342, 343: the hidden test flight's texture dump holds each one byte-identical (difference 0 in RGB and alpha).
- 344, 345: not seen drawn. Same table, same file, same code path (I).

## State the game uses (O for 329 and 337, I for the rest: same list, same templates)
Modulate, blend ALPHA 0x44 (source-over), TEST 0x50000 (NO alpha test, depth GEQUAL), depth WRITTEN, CLAMP 0, TEX1 linear.
- Two-sided: fence drawn from both sides.
- Colour by type: 0x6x = the land light formula with vertex alpha = chunk colour alpha (O on 329). 0x4x (336, 337) = constant 255,255,255,255 in two different lightings, so not lit; with modulate that is texel x 1.99 and source alpha 255 = 1.99. 0x8x (341) = no normals are sent: chunk colour, unlit (I).
- As casters (I, choice): 329 cut-out at alpha 64, two-sided. 336, 337, 341 are flat ground covers: receive only. 339, 340, 342-345 see-through: do not cast.

## Not checked
Order between the coincident layers 342 / 343; our picture of 342-345 (the test flight crashed before that view); colours of 0x8x. No mission or time-of-day dependence found in the table, handles or file (4 RAM dumps, 1 mission, plus the test flight in free flight); the scroll runs on the flight counter.

## B191: far lakes and rivers in their own water colour (`SKYO_VR_FARWATER_COLOR`, default 1; 0 = as before)
The far land's untextured "odd" group does not store the texture index: `kFarWater` in `src\vr\vr_render.cpp` names the 57 land water squares and, for the five mixed ones, the height between the two kinds
((21,15) river 336 below 150 m, lake 339 above; (16,19) lake below 80 m, fence above (keeps the rock colour); (7,36), (8,36), (7,37) 339 below 400 m, 340 above).
336 / 337: unlit, texture mean x 255 / 128 (117,101,84 and 89,135,152). 339 / 340: lit vertex colour x texture mean / 128 (220.34, 158.43), alpha 119.75 / 108 over the bed. Full detail only (< 20 km).

## B192: rivers at night (SKYO_VR_WATER_LIGHT, default 1)

336 / 337 are sent unlit; we do not draw the dark fog that hides them at night. Their colour (near: the vertex colour; far: the B191 tint) is multiplied by the light on a flat surface
(C_k * max(0, -L_k.y) + A, words 0x57A640.. / 0x57A050.. / 0x57A080) divided by the 12:00 value 0.694, per channel, at most 1. Needs the far land (the light words are read with it).

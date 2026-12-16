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

# Far land (our renderer draws the terrain beyond the game's 3x3 ring) - quick-check build, 2026-12-13

Switches: `SKYO_VR_FARLAND` (default 1 in the skyo_vf defaults, 0 = old behaviour), `SKYO_VR_FARSEA` (default 1), `SKYO_VR_FARLAND_FILE`, `SKYO_VR_FARLAND_L0/_L1` (LOD distances, m, default 14000 / 45000),
`SKYO_VR_FARSEA_RGB`, `_FALLBACK`, `_DROP`. Data: `python tools\farland\build_farland.py` -> `build\farland\farland.bin` (162 MB, git-ignored, ~5 s). Code: `src\vr\vr_render.cpp` (create_farland, record_farland, record_sea, host_far_plane),
`vr_bridge.cpp` (far_land_vblank: eye 0x57A830.., wanted 0x57AC80, resident 0x585CC0 per vblank), `vr_mesh.*` (far fields in Mesh, fog_edge off while far land is active).
Pictures: `docs\far_images\farland_8400_on.png`, `_off.png`, `_on_yaw90.png` (head test pose 2500 m above the aircraft, pitch -12, run-15 replay, field 8400, SKYO_FAR=12000).
Superseded by docs\FAR_TEX.md (textures, albedo maps, run-time lighting). Run-22 look = all three of its switches off.
Not done: exact lighting (CHUNK_DECODE "Colours, exact": per-field light matrices in a shader) - needs per-vertex normals + base colour in the file and a shader.

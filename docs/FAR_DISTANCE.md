# Far distance and culling once fog is off (2026-12-13)

Static reading only (ELF `extracted\disc\SLUS_201.34`, `tools\camdis.py`, VU0 listing `build\gifsrc\vu_group03.txt`, generated C++ `build\f1\gen\`).
No run was made, no image; nothing below is measured. O = observed in code/data, I = inferred, G = guess. Scratch: `build\inv_far\` (ptrscan.py, scan2000.py).

## Findings first
- **There are four far limits, not one.** (1) far float 0x2834A0 (written each frame by 0x1B1700 from `lui 0x44FA` at 0x1B1768); (2) a hard-coded 2000.0
  inside the VU0 micro-program (LOI words at ELF 0x22DA78 and 0x22DC40); (3) the VU0 "rejected" marker 3000.0 (LOI at 0x22DCF0); (4) the terrain chunk
  test at 0x1DA16C plus the 3x3 grid of resident 4000 m chunks. All four must move together. (O for the words; roles I as written below.)
- **H1 CONFIRMED (static).** 0x2834A0 is read by the projection set-up 0x1B5B78 / 0x1B5C10 (clip matrix far plane, so the VU0 0xCB0 box test of terrain and
  objects culls at w = far, O CAMERA_CULLING) and by ~80 polygon draw functions 0x1C0C48..0x1E1698 (87 xrefs, `build\camera\xrefs.tsv`), reached through
  dispatch tables 0x26C8C0..0x26E5CC that the object/model code 0x1B97E0..0x1B9AE8 uses (O). Each calls a VU0 routine (vcallms 0x338 or 0x500) on the
  polygon's vertices and draws it only if the returned value <= far (O: 0x1C0C8C-0x1C0C94 `c.le.s f12, far`).
  VU0 0x338/0x500 (O, listing lines 104-186): transform by vf1-4, CLIP + FCOR (frustum), then `SUBi.w min_w - I` with I = 2000.0 (LOI); visible returns
  vf20.x = min w, rejected returns vf20 = 3000.0. So the polygon far cut is min(far, 2000) today, and **the 3000 marker must stay > far** (else every
  polygon VU0 rejected as off-screen would be drawn).
- **H2 CONFIRMED with a correction (O).** Terrain chunks are 4000 m squares: chunk index x 0xFA0 (4000, `addiu s6, 0xFA0` at 0x1D938C) << 15
  (1 m = 32768 raw, matches the altitude PEEK 0x13AFAE5 / 630 m = 32767). 0x1DA148 computes d = chunk origin - eye (0x57A830/0x57A840) and rejects if
  |d + 0x3E80000| > 0x7D00000, i.e. |chunk centre - eye| > 4000 m per axis = nearest edge > ~2000 m. 0x3E8 at 0x1DA15C is the half-chunk centre offset,
  NOT a range: do not change it. Only 0x1DA16C (`lui t1, 0x7D0`) is the range.
  Residency (O): 0x1D9370 loops a 3x3 slot grid; 0x1D9780 picks indices = aircraft pos / 4000 (0x2173A8 with 0xFA0); a slot is drawn only if
  wanted 0x57AC80 == resident 0x585CC0. So terrain can reach at most the edge of the 3x3 grid: 4000-8000 m from the aircraft, depending on where it is
  in its chunk (I). How a new slot is filled (disc read or RAM copy) was NOT traced (0x1D9910 frees the actors of the slot, then 0x218CC8 x2, 0x1EE8A8).
- **H3 PARTLY.** Object box cull 0x1B90B0 is the 0xCB0 frustum only; no separate distance/LOD test seen there (O). Object polygons get the per-polygon far
  cut above (O). Actors carry a slot number (+0x1BA) and 0x1D9910 removes all actors of a slot when it changes (O), so objects too exist only in the
  3x3 grid (I). A model LOD switch was not searched for.
- **H4 PARTLY.** Box-test results can be forced visible (patches below, O sites). But "360 / cull nothing" is not reachable through our GS tap: we rebuild
  geometry from screen-space prims, VU1 group 1 also clips (I, not read) and GS coordinates span +-2048 px around 2048, i.e. at most atan(2048/450) = 77.6 deg
  horizontal and atan(2048/211.5) = 84 deg vertical half-angle (I). Behind the game camera nothing can be drawn; the head-steered camera stays required.
  Prims/field cost: NOT measured.
- **Clouds/sky.** k5 layer has constant GS Z = 320. With Z = 16777000 * n(f-w)/(w(f-n)) (fits both FOG.md points: Z=8500 at w~993, Z=320 at w~1927),
  far 20000 puts that Z at w ~14.5 km and fog start (F=255) at ~1.8 km instead of 993 m (I, formula). We draw k5 at infinity (vr_mesh.cpp:413), so it is
  unaffected in VR. Sky dome radius not checked.

## Patch words (all O for the original word, which is in the ELF at that address; effect I; untested)
pnach goes into the ELF BEFORE translation (docs\ALL_VIEWS_BUILD.md:14), so these need a rebuild, not a runtime pnach.
| Switch | Addr | New (example) | Note |
|---|---|---|---|
| SKYO_FAR=m | 0x1B1768 | 3C01467A (16000) / 3C0145FA (8000) | keeps the `-10*vis` weather term |
| SKYO_FAR | 0x22DA78, 0x22DC40 | float(m) | VU0 code changes -> AOT key miss -> interpreter (I, AOT_COVERAGE.md); upload 0x1CBFC0 is at mode init only (4 callers) |
| SKYO_FAR | 0x22DCF0 | 4F000000 (2^31) | must exceed far |
| SKYO_FAR (terrain) | 0x1DA16C | 3C090FA0 (8000: every resident chunk) | 0x1DA15C stays |
| SKYO_NO_CULL=1 | 0x1DA13C | 24020001 | terrain sub-block always "visible" |
| SKYO_NO_CULL=1 | 0x1B91FC | 24020001 | object box always "visible"; other 0xCB0 users 0x1CE340/0x1CE268/0x129EB0 not patched |
Host side: our projection far is 10000 m (src\vr\vr_render.cpp:1961, 2240): raise or make infinite (reversed Z). vr_mesh.cpp reads A/B from 0x57A970 each
field (lines 289-293), defaults (line 67) assume far 2000. With far 20000 untextured w-from-Z has ~6 m steps at 10 km (I).

## Not verified
Any run; prims cost; VU1 clipping; how slots load (disc vs RAM); the ~60 other `lui 0x44FA` sites (game logic? `build\inv_far\scan2000.py` lists them);
whether the AOT build runs the patched VU0 program correctly in the interpreter.

## Update 2026-12-13 (docs\FAR_BUILD.md): measured offline
Built as run-time switches in the skyo_vf test build. The game far + terrain chunk range alone (B, SKYO_FAR_VU0=0) already draw prims out to w = far (6000 / 8000 m measured), so the VU0 2000.0 words (limit 2) do not cap what is drawn: VU0 patch not needed, and it costs 2 extra VU0 interpreter programs. Prims per field x3 (far 6000) to x3.5 (8000). Going past the 3x3 chunk grid: reading notes in FAR_BUILD.md, not implemented.

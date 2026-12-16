# SKYO_TAP prototype: PNR prim stream, RAM camera, textured re-render (2026-12-12)

Hypothesis: "PNR's 3D prims (VU1 group 1 output) unproject with the projection read from RAM at that field's vblank, agree with the
PCSX2-derived projection, and texture snapshots taken at kick time reproduce the textured image."
**Verdict: split.** Projection part CONFIRMED; texture part CONFIRMED; "camera (0x57A600) at vblank = the camera the prims were drawn with"
**REFUTED in one of two scenes** (6420). OBSERVED unless marked GUESS.

## Patch (clone `external\ps2-native-recomp\`, all lines marked `SKYO_TAP`, off unless `SKYO_TAP` is set)
- `runtime\src\gs\gs.cpp`: +2 includes (unordered_map/set); namespace `skyo_tap` before `kick()` (~140 lines: env parsing, texture
  snapshot, per-prim record, vblank dump); 1 line in `kick()` (`if (skyo_tap::g_on) [[unlikely]] skyo_tap::prim(s, needed);`);
  1 line at the TRXDIR write (`++skyo_tap::g_vram_gen;`, texture cache key).
- `runtime\src\system.cpp`: 1 declaration line, 1 call before `g_options.on_vblank()` (`skyo_tap::vblank(g_frames, g_ram)`).
- Files in `$SKYO_TAP`: `prims_<f>.bin` (248-byte records: attr, PRIM, TEX0, CLAMP, TEX1, ALPHA, TEST, FRAME, ZBUF, XYOFFSET, SCISSOR,
  TEXA, FOGCOL, texture hash, seq, GIF path, 3 x (XYZ, STQ, UV, RGBA, F)); `tex_<hash>.bin` (w, h, RGBA; whole texture decoded at kick
  as raster.cpp `fetch()` does, CLAMP left to the reader); `ram_<f>.bin` (0x57A600, 0x57A970, 0x57A9F0, 0x283484..0x28348F);
  `shown_<f>.ppm` (gs::display at that vblank). `<f>` for prims = `trace::g_frame` (prims drawn after vblank f).
- Not recorded: GIF tag layout (PACKED/PRE) — not checked here.

## Build and runs
```bash
# Git Bash, in external/ps2-native-recomp; PATH has llvm-mingw bin; own runtime copy so the shared one is untouched
mkdir -p games/skyo_tap && cp -r games/skyo/vu0 games/skyo/vu1 games/skyo_tap/
PS2_SHARED_RUNTIME=0 CXX=x86_64-w64-mingw32-clang++.exe bash scripts/port.sh skyo_tap "/f/Sky Odyssey/build/pnr/games/skyo/disc.iso" --native-only --no-explore
cd "/f/Sky Odyssey/build/tap/run6900" && SKYO_TAP=. SKYO_TAP_FRAMES=6898-6903 ../../pnr/build/native-skyo_tap/ps2run.exe \
  ../../pnr/games/skyo_tap/disc/SLUS_201.34 --disc ../../pnr/games/skyo/disc.iso --memcard nopress.ps2 --frames 6906 --frames-dir shots --frame-every 1000
```
(run6420: frames 6418-6423, `--frames 6426`; `notap`: same as run6900 without SKYO_TAP.) disc.iso hard link count 3 (skyo, camE, tap).
Analysis: `python -I tools\tap_analyse.py kinds|lag|render ...` (outputs `build\tap\kinds_6900.txt`, `lag_6420.txt`, `lag_6900.txt`,
`lag_far.txt`, `ground_pitch.txt`, `render_6900.txt`).

## Results
1. **Kinds**: field 6900 has 19 kinds; 14 match PCSX2 flight kinds exactly (k0-k13 incl. k1 2587, k2 661, k5 sky Z=320, k6, k7, k8, k9, k10).
   New: 3D textured T8 variants with ATE=1 ATST NEVER AFAIL=1 (45+10+4 prims; otherwise k5/k10 settings), HUD TRIFAN CT24 FST at Z 16000000
   (4, GUESS: "Demonstration" caption), T4 font with CLAMP 2/2 (PCSX2 k15 had 0/0). All 3D prims are **GIF PATH1** (VU1 XGKICK); HUD is PATH3.
2. **Q/Z**: Z = A·Q + B over 11,745 vertices, A = 16,784,820, B = -8391.6, r = 1.0000000 (PCSX2: 16,786,4xx, -8391).
   RAM 0x57A970 at every vblank: [450 0 0 0 | 0 211.5 0 0 | 2048 2048 -8391.70 1 | 0 0 16785392 0] = x = 2048+450X/Z, y = 2048+211.5Y/Z,
   Zgs = 16785392/Z - 8391.7 — identical to the PCSX2 fit. 0x283484/88/8C = 450, 1, 0.47 in both scenes.
3. **Camera lag** (rigid fit of ~1100-1600 prims matched by texture + UV between consecutive fields, vs 0x57A600 deltas, offsets -2..+2):
   - 6900 (canyon, first-person): RAM pitch changes 0.0053-0.0060 deg/field about view X; prims 0.005-0.012 deg about ~X. Too small to tell
     which vblank matches (all within the fit noise).
   - **6420 (orbit view of the parked triplane): RAM 0x57A600 yaws 0.7031 deg EVERY field (= 360/512) about world up, pitch -33.24 fixed;
     the prims rotate 0.001-0.007 deg/field (4750 of 4770 vertices fit rigidly, resid median 0.02 units), and far vertices move dx = 0.000 px.
     No offset -2..+2 fits (all ~0.70 deg off).** Displayed pictures 6418->6425 change by ~3 % per field (static view). So at 6420 the
     matrix at 0x57A600 at vblank is NOT the camera the world was drawn with. GUESS: another LookAt writes 0x57A600 later in the frame
     (orbit/preview camera), or the drawn scene uses a cached/other matrix; not investigated.
   - Ground-plane pitch from prims vs RAM pitch: 6420 -28.0 vs -33.2, 6900 +6.4 vs +4.5 (roll -2.6..-3.0 vs 0) — terrain slope unknown,
     so not a decisive absolute test.
4. **Textured re-render** (pure Python, nearest sampling, STQ, TFX, fog, alpha test/blend, Z GEQUAL; HUD kept unshifted):
   field 6900 vs PNR picture `shown_6902` (2-vblank display delay; line-doubled 640x448): mean |d| 2.55, median 1, p95 8, 1.7 % pixels > 16.
   (vs shown_6900: 4.61, shown_6901: 4.93.) Remaining differences: texture texels (GUESS: PNR bilinear vs our nearest), hilltop outline
   against sky, caption edges. +3.2 cm eye (x' = x - 450·0.032/w): differences only on near textured hills/ground, no holes visible.
   Images: `build\tap\render\field6900_eye+0.0cm.png`, `field6900_eye+3.2cm.png`, `sheet_6900.png` (PNR | render | +3.2 cm | diff x4 | eye diff x8),
   `build\tap\shown_6420.png`, `shown_6900.png`.
5. **Overhead / safety**: tap off vs on: identical EE cycles at frame 6906 (33,981,650,916) and identical frame_06000.ppm. Whole run
   3m13.8s off vs 3m15.3s on (3 runs in parallel, noisy). Per tapped field ~87-97 ms wall vs ~28 ms average (includes a 0.9 MB PPM per vblank and
   texture decode; 47 unique textures, 11 MB for 6 fields; prims ~1 MB/field).

## Not checked
GIF tag layout; whether 0x57A600 is written more than once per frame; units per metre; bilinear filtering; fields other than 6900 rendered.

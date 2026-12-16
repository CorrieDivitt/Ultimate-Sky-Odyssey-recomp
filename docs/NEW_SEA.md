# New sea (branch `sea`, switch SKYO_VR_SEA=1)

O = observed, I = inferred, G = guess. Built and checked with helper replays only (offscreen, copies of the saves). Not tested in the headset.
Pictures stay out of git (`build\sea\`, paths below).

## What it is
An opaque plane at the game's sea level, drawn by our renderer in the place of the game's sea and of our far sea and wash layers.
- **World-fixed.** The shader (`src\vr\shaders\sea.frag`) computes everything from the world position and this eye's position. Both eyes sample the same waves; nothing is tied to the head or the game camera.
  The polar grid (`sea.vert`, 46 rings x 96 segments, 5 m to 400 km) follows the eye but only carries the plane; it changes no shading.
- **Waves.** Four tiling layers (tiles 640 / 140 / 30 / 6.5 m, turned against each other, scrolling at 6 / 3.2 / 1.6 / 0.7 m/s) of a random spectrum (slope energy equal in every octave, wind-biased), made at start-up by inverse FFT (`vr_sea.h`, 350 ms).
  The texture holds slope MOMENTS (mean slope and mean squared slope, RGBA16F, full mip chain, anisotropic): far away a pixel gets a smoother normal and a rougher surface (LEAN mapping), so it does not shimmer. A slow gust noise varies the strength, which hides the repeats.
  One wave-strength value, `SKYO_VR_SEA_WAVE` (1 = calm); `Renderer::sea2_wave_` is the place for the weather later. No geometric displacement (not done).
- **Shading** (linear light, one final flag like the other shaders: sRGB view = linear out, UNORM view = gamma out; so it follows SKYO_VR_GAMMA_BLEND without change): Fresnel reflection of the game's sky colour
  (clear colour = horizon, darker and bluer overhead, a soft sun halo), GGX sun glitter from the live light L0 (direction) and C0 (colour, normalised, warm white when grey), deep colour = the game's own sea texture mean x its vertex colour (which follows the time of day) x `SKYO_VR_SEA_DEEP_GAIN` (3),
  a turquoise shallow tint and a foam band from the sea bed depth. Dusk: sun colour (1.0, 0.67, 0.22) from C0, deep colour darker (vertex colour 0x33 against 0x63 at noon).
  The game's sun is below the horizon at dusk (-7 deg, O) and still lights: for the glitter it is held at +1.5 deg (`_SUN_MIN_EL`) and the glitter fades out between -16 and -2 deg true height (`_SUN_FADE_LO/_HI`); at -7 deg the strength is 0.43 (O, log).
- **Sea bed** (`sea2_build_bed`): at start-up the full-detail triangles of the 340 chunks with ground below the sea are read from `farland.bin` and rasterised top-down into an R8 map (40 m cells, 3400 x 5000, 125 ms; 90.7 % deep / no ground, 7.6 % land, 1.8 % shallow). Nothing is stored on disk.
  Shallow tint `exp(-depth/9 m)`, foam where depth < 1.6 m plus slow stripes to 7 m. Foam strength `SKYO_VR_SEA_FOAM` (1; 0 = none).
- **Time.** `(field + sub-field part) / 59.94`. The sub-field part is the time since the renderer first saw the field, over the measured field interval, at most one field: it stops with the field count (pause, menus) and moves smoothly at 90 / 120 Hz. `SKYO_VR_SEA_SUBFIELD=0` = whole fields only (the replays use this).
- **Plane height** = the median of the game's own sea prims (0.05 .. 0.3 m, O), plus a hair (`SKYO_VR_SEA_DROP`, 0.05 m) under it, so the game's shadow blob, wakes and spray win the depth test.

## Switches
`SKYO_VR_SEA` 0 (default) = today's sea, output unchanged | 1 = new. `SKYO_VR_SEA_QUALITY` low | high (default high; low = 2 wave layers, no bed map, no foam, no gust noise).
Others: `_WAVE`, `_DEEP_GAIN`, `_GLITTER`, `_FOAM`, `_SUN_MIN_EL`, `_SUN_FADE_LO`, `_SUN_FADE_HI`, `_BED_CELL`, `_DROP`, `_SUBFIELD`. Test only: `SKYO_VR_SEA_DEBUG_NOON=1` (noon light, sky and sea colour on any scene, see below).
It needs the far land (`SKYO_VR_FARLAND=1` and its file); without it the new sea stays off and the game's sea is used (log line `[skyo-sea]`).

## How the game's sea prims are recognised (`vr_mesh.cpp`, only with the switch on, only in fields with a valid camera, WORLD coordinates of each triangle)
1. Textured TBP 0x3480 (the two translucent layers) with all three vertices within 3 m of world y = 0. (O: WATER.md; the plane is at 0.05 .. 0.3 m.)
2. Planar TBP 0x1A40 (the glitter wash): the existing rule, inside 3 m of y = 0 and a UV density below 4e-6 per m2 (the big lattice); the small-repeat 0x1A40 triangles (ground details) stay.
3. Untextured, all three vertex colours exactly 0x80000000, longest edge >= 30 m, world y 40 .. 260 m below the sea (O in the d1 dump: 221 prims, y +72 .. +110, edges 38 .. 875 m): the black sheet under the sea.
Kept: spray, wakes, boats, the aircraft's shadow (no rule matches them: they are neither TBP 0x3480 / 0x1A40 nor black 0x80000000), land, rivers and lakes above 3 m. **Might be dropped by mistake:** a lake or coastal lagoon textured 0x3480 that lies within 3 m of sea level; a black 0x80000000 polygon with an edge >= 30 m between 40 and 260 m under the sea (a cave floor or an underwater shadow, none seen). Rivers, lakes and waterfalls: not examined, the rules only match the sea's texture AND height, so water elsewhere keeps its game prims.

## Checks (O = replay of owner recordings, `build\sea\out\<tag>`, scripts `build\sea\searun.sh`, `job.sh`, `view.py`)
- **Switch 0 = unchanged:** eyes pictures of the unchanged worktree build (`build\sea\base\ps2run_base.exe`) and of the new build with SKYO_VR_SEA unset are **byte-identical** at fields 7400, 7800, 8000 (run 15) and 5500, 6500, 6960 (run 32): md5 equal (`n_base`/`n_off`, `s_base`/`s_off`). (The second pair used a runtime clone that had gained the smooth-motion hooks; they are off.)
- **Dusk, behind the sun** (field 7440): `build\sea\cmp_dusk_1.png` (the game's orange sheet and its hard patch edge against the new sea). Towards the sun, fields 5500 / 6500 / 6960: `cmp_dusk_2.png`.
- **Head turned:** yaw 60 against base: `cmp_y60.png` (the game's patch edge and sheen square turn with the head; the new sea has no edge). Yaw -127 / +127 at the same field (head towards / away from the sun), both eyes: `cmp_yaw1.png`: the glitter stays under the sun, none when looking away, left and right eye agree except the parallax.
- **Noon:** none of the recordings shows open sea at noon (run 15 is over a runway then). `SKYO_VR_SEA_DEBUG_NOON=1` puts a noon field's light (sun 40 deg), grey C0 0.64, sea vertex colour 0x63 and a noon sky colour on the dusk scene: `cmp_noon_dbg.png`. The sky prims remain dusk-coloured, so the picture is a test of the sea colours only; the reflection uses the noon sky colour.
- **Coast:** fields 5500 and 6960 show shore with foam; the sea meets cliffs and islands without a seam. `cmp_dusk_2.png`, `cmp_noon_dbg.png`.
- **Shimmer:** 8 pictures 7-25 fields apart (`seq_new`, strip `build\sea\out_seq_new_strip.png`): no flicker or visible repeat; mean frame difference in the sea crop 2.9 .. 3.1 levels per 7-10 fields (camera motion).
- **GPU time** (`[skyo-far] GPU time` and `[skyo-sea] GPU time of the new sea`, both eyes, 3472 x 3472, MSAA 8x, replay field 6960, other helper games were running on this PC at times: I): the new sea alone **0.57 ms mean, 0.74 p95, 1.5 max**. Whole eye pass 3.0 ms (SKYO_VR_SEA=1) against 4.1 ms today (SKYO_VR_SEA=0): it is cheaper, because the game's overdrawn translucent layers and the wash are not drawn. Low quality: whole pass 2.7 ms.

## Not checked
Headset; real noon open sea; weather (wave strength is a constant); night and moon; rivers, lakes, waterfalls; sea inside missions with fog; the glitter strength and colours are judged by eye against the owner-approved mock-up (`build\inv_gfx\MOCKUP_sea.png`), not measured; a pause (no field change) was not replayed; the exact sea level where a boat sits.
Blending: the sea is opaque; the foam is mixed inside the shader. Under SKYO_VR_GAMMA_BLEND (UNORM views) the final conversion follows `srgb_`, nothing else to change; the foam and glitter strengths stay adjustable (`_FOAM`, `_GLITTER`).

## Merging with the smooth-motion work
- `vr_render.cpp`: includes, `FarChunk` (4 fields) and the line in its load loop, `#include "vr_sea.inc"` in the class, `create_sea2()` in `run()`, `sea2_frame_begin()` / `sea2_eye_ = e` in `record_eyes`, `sea2_poll()` in `begin_cmd`, one branch in `record_farland`, the tex_mean condition in `feed`.
  **Build shim:** a weak `skyo_vr_smooth_available()` at the top of `vr_render.cpp` and its declaration in `vr_bridge.h` exist only because the shared clone's `gs.cpp` (smooth motion) now needs it: drop both when merging (the strong one is in main's `vr_bridge.cpp`).
- `vr_mesh.cpp` / `vr_mesh.h`: `sea2_requested`, `g_sea2_active`, one block after the old sea block and a log block after the prim loop. New files: `vr_sea.h`, `vr_sea.inc`, `vr_sea_spv.h`, `build_sea_shaders.py`, `shaders\sea.vert/.frag`. `vr_smooth.h` is not touched. `vr_shaders_spv.h` is not touched.
- If smooth motion moves the camera or eye per frame, `record_sea2` reads `view`, `ms.far_eye` and `far_m` as `record_sea` did; if it interpolates the far eye, the wave phase should use the same eye.

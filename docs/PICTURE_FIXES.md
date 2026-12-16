# Three picture fixes: birds, see-through blending, rain (builder, 2026-12-16)

O = observed, I = inferred, G = guess. Sources: `src\vr\vr_mesh.cpp`, `src\vr\vr_render.cpp` (backups `*.bak_20261216_picfix`). Test build `skyo_rg`; the same source is also built as **`skyo_hfr2`** (new; `skyo_hfr` untouched). `tools\build_skyo_vr.sh` got `skyo_hfr2` in its far-cave list.
Test files: `build\fx\` (scripts `replay.sh`, `run.sh`, `runB.sh`, `q1.sh`..`q3.sh`, `cmp.py`; runs in `out\`; pictures in `pics\`).
All three switches are 0 by default. **The launcher clears every SKYO_* variable and sets none for the main builds, so the owner cannot turn these on with the launcher as it is. That needs a decision (a launcher option or a built-in default); not done.**

## Switches and log lines (each prints once at start; stderr)
| switch | on | log line if it took effect |
|---|---|---|
| `SKYO_VR_FLAT_KEEP_3D=1` | birds and other equal-Z/Q billboards kept | `[skyo-vr] FLAT_KEEP_3D ON`, then `[skyo-flat3d] field N tbp .. w .. m` once per texture |
| `SKYO_VR_GAMMA_BLEND=1` | blend in gamma space (views; copy as fallback) | `[skyo-vr] GAMMA_BLEND path: VIEWS ...`; in the headset also `GAMMA_BLEND: eye swapchains with XR_SWAPCHAIN_USAGE_MUTABLE_FORMAT_BIT: ACCEPTED|REFUSED (XrResult n)` and `test UNORM view ... ok` |
| `SKYO_VR_GAMMA_BLEND=2` | force the copy path (tests, or if views ever look wrong) | `GAMMA_BLEND path: COPY ...` |
| `SKYO_VR_RAIN=1` | rain drawn | `[skyo-vr] RAIN ON ...`, then `[skyo-rain] ... N line prims drawn as ribbons` (first, then every 20000) |
| `SKYO_VR_RAIN_WIDTH=<x>` | ribbon width in PS2 pixels (default 1) | none |
| `SKYO_VR_RAIN_DIAG=<field>` | diagnostic: lists non-triangle prims of one field | `[skyo-raindiag]` |

## 1. Birds (SKYO_VR_FLAT_KEEP_3D)
Ported from `build\inv_fx\src\vr` (a copy of the 2026-12-15 `src\vr`; its base differs from commit e900ec9 only by the I-21 edits, found by diff). Only the rule: inside `zsame && qsame`, also keep a textured triangle with area, Q finite > 0, 1/Q > 2 m and `|Z - (A*Q+B)| <= max(4, 2 %)`; and a "sky" triangle whose three Q differ by at most 0.01 % and whose Z fits Q is not sky. Kept prims take the normal path, so they get the same smoothing correction D as other world prims and the own-aircraft tag is read in the same way.
- O, field 7800 (`build\fx\pics\birds_7800_ref_off_keep.jpg`, left reference, middle off, right on): the flock is back, on the cliff as in the reference.
- O, off vs on, same run: pixels changed by more than 8: 0.09 % (7800), 0.11 % (8400), 0.18 % (11400). Log shows the other kept textures (target-marker layers, puffs, glow) as in `docs\BIRDS_AND_BLENDING.md`.

## 2. See-through blending (SKYO_VR_GAMMA_BLEND)
Eye pass drawn through UNORM views of the sRGB swapchain, shader conversion off (`srgb_ = false` for the eye pass; `quad_srgb_` keeps the HUD quad as it was). Three paths, chosen at start and logged:
1. VIEWS: eye swapchains created with `XR_SWAPCHAIN_USAGE_MUTABLE_FORMAT_BIT`; then a test UNORM view of the first swapchain image is made (the result is logged).
2. COPY: if the flag is refused or the test view fails: swapchains with `TRANSFER_DST`, we draw into our own UNORM image per eye and `vkCmdCopyImage` it into the swapchain image (byte copy, layout back to colour attachment at release).
3. OLD: if both are refused, or the swapchain is not sRGB: the old linear-light path, logged. A refusal therefore cannot give a black or wrong picture (I, never run against SteamVR).
- O, offscreen, the sRGB image stands in for the swapchain (mutable flag on the image for VIEWS): VIEWS and COPY give identical pictures at 7800, 8400 and 11400 (`f_gam1`, `f_gam2`, max difference 0). In the second recipe (`p_g1`, `p_g2`) COPY differs from VIEWS by at most 6/255 on 62,317 px (0.001 % above 4), the same in two repeats; VIEWS equals VIEWS exactly (`p_g1`, `p_g1b`). Cause not looked into (G: MSAA resolve rounding between the two target kinds).
- O, shadow patch at 7800 (RGB mean): reference 36 29 19, off 59 51 33, on 41 34 22 (`pics\shadow_7800_ref_off_gam1.jpg`). Sea and sun rays change as written in the earlier document; the owner must judge them.
- O, HUD quad: the panel image is identical with the switch on or off (`panel_*` byte-identical in all runs); the quad's shader flag is the same variable as before. Gauges (HUD drawn into the eye, `runB`) are drawn unconverted in both settings; looked at in `pics\full_7800_ref_off_all.jpg`, no difference seen by eye. Edge fog: the `p_*` runs have no far land, so edge fog is active; `p_g1` vs `p0` differs only as the see-through gamma change does (sea, haze); no seam looked at (not checked closely).

## 3. Rain (SKYO_VR_RAIN)
- Cause (O, `[skyo-raindiag]`, field 4000 of the second recording, `build\fx\out\rain0\stderr.txt`): the rain is **GS line prims**: PATH1, type 1 (line), untextured, alpha-blended (ALPHA 0x44, source alpha 60/128, colour 0x646464), Z-tested, with a different real Z at the two ends. 2980+ per field (log capped at 3000; the run counts about 4000 a field from field 2952). They have real depth, so they belong in the world. We lost them at the test `type != 3,4,5` (`not_triangle`), not at the points / non-PATH1 rule.
- Fix: each line becomes a ribbon of two triangles in the world, facing the game camera, 1 PS2 pixel wide at its depth (width = w / fx, times `SKYO_VR_RAIN_WIDTH`), with the line's own colour, blend, depth test and fog flag; it goes into the normal world list (not own), so smoothing and the per-eye view treat it like the other world prims. Real depth per eye, so streaks near the head are big and far ones thin.
- O: `pics\rain_<3800|4000|4200|4440>_ref_off_on.jpg` (left reference, middle off, right on): streaks in the right places over dark ground and the hangar; ribbons 0.04 to 0.5 m wide, 0.4 to 3 m long.
- Not a screen overlay, so no design question for the owner except taste: width (default equals the flat game), the rain is about 4000 ribbons.

## Checks
- All switches off, `skyo_rg` and `skyo_hfr2`, field 8400: eyes, panel and panelA byte-identical to `build\main_build\out\main_none\dump` (`out\p0`, `out\h2_off`).
- All on together: runs finish (`p_all`, `r_val`); with `SKYO_VR_SMOOTH=1` too (`sm_all` vs `sm_off`): smooth residual (A against B moved to A) 0.343 / 0.249 / 0.154 mean against 0.345 / 0.249 / 0.152 with the switches off; the smoothing log shows corrected frames and snaps as before. The rain is not in those fields (third person fields 2952 to 4500 only; no first-person rain recording), so rain under smoothing is checked by code only.
- Validation layers (`VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`, loader log shows it loaded) on `p_g1` (views), `p_g2` (copy), `r_val` (views, rain, keep), `sm_all`: no VUID, error or warning line in stdout or stderr (I: the layer's default output is stdout; I did not provoke an error to prove the channel).
- Cost (offscreen 3440x1440 per eye, GPU timestamp of the whole eye pass, both eyes, one run each, mean; `f_*` runs, fields to 11420): off 0.83 ms, keep 0.88, views 0.94, copy 1.33, all three 1.06. Mesh build per field: 0.98 / 1.01 / 0.97 / 0.95 / 1.01 ms. Prims per field 32.7k off, 33.3k keep. Rain adds about 4000 ribbons (8000 triangles) per rain field; its own GPU cost was not measured separately (fields with rain are in `r_rain` only; no timing taken). One-run differences of 0.1 ms are noise-level.

## Only a headset run can show
- Whether SteamVR accepts the mutable-format flag (log lines above); if REFUSED the COPY path takes over, and the log says so.
- Whether the picture in the headset looks like the offscreen one (colour, MSAA edges, HUD quad edges).
- How the rain looks at headset resolution and size (width) and its frame cost with about 4000 ribbons.
- Sea and sun rays after the blending change (the owner's call).

## Not checked
Real SteamVR swapchain behaviour; the copy path in a headset; a first-person rain scene; rain cost alone; night / cave / spray close up; edge-fog seam pictures; the launcher (cannot switch these on yet).

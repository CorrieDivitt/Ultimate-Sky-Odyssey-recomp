# Sun flare cut off in a square (FAULT 7, owner run 32)

O = observed (file:line, value, picture), I = inferred, G = guess. No source changed, no build. Helper replays only (muted, hidden, offscreen, skyo_vf exe of 13:06, game dir skyo_vf, recording `saves\states\run_2026-12-14_13-52-47`).

## Verdict on the hypothesis ("2D screen-space flare prims routed to the HUD, or clipped to the PS2 screen"): not supported by what was found
- No 2D flare was found. The only sun effect seen in the run-32 replay (sunset flight, fields ~4300-11000, clock 17:50) is a **3D sun-glitter wash on the sea**: path-1 textured triangles in the sea plane, not FST, not sprites, not in the HUD panel.
- Our renderer has no screen-rectangle clip in the eye pass: the eye scissor is the whole eye image (`src\vr\vr_render.cpp:1235-1238`). The SCISSOR register is ignored everywhere (`docs\HUD_LAYOUT.md:14`).
- The wash has hard straight edges that are produced by the **game's own choice of where to make wash triangles**, not by our clipping (details below). I (not proven): this is what the owner calls the "sun flare cut off in a square".
- Not excluded: a separate lens-flare / sun-disc effect when looking straight at the sun. No replay field here had one (HUD panel dumps hold only gauges, e.g. `build\inv_flare\out\A\dump\panel_7440.ppm`).

## Evidence
- Replays: `build\inv_flare\run32.sh` (copy of `build\inv_perf\run28.sh`, other recording). Out: `build\inv_flare\out\A` (dumps every 240 fields, yaw 0), `Y90`, `Y180`, `Y270` (fixed head yaw), `P0`, `P90` (field 7440 prim dumps, `SKYO_VR_PRIM_DUMP`).
- Picture: `docs\obj_images\flare_wash_7440_yaw0_yaw90.png`. Left, head forward: an orange glow on the sea ahead, with a straight far edge well below the horizon and a dark band nearest the plane. Right, the same field with the head turned 90 deg left: the glow stops on a straight slanted line; the sea beyond is dark.
- Prims (O, `P0\prims_7440.txt`, `P90\prims_7440.txt`): wash = TME 1, TBP 0x1A40, vertex colour **0x4A214880** (orange, alpha 0x4A), lying on the plane fitted to the sea (TBP 0x3480) within 3 units.
  WATER.md already says this layer is additive and r < ~3.6 km (`docs\WATER.md:59`).
- Where the game makes it (O, azimuth in the steered view, vertices below the horizon):
  - yaw 0: wash vertices across -90..+60 deg; distance 350..2900 units from the eye.
  - yaw 90 (head left): wash only at steered azimuth 0..+75 deg, i.e. only toward the plane's forward. The game's sea (0x3480) still fills the whole widened clip (-75..+75 deg steered in both runs; steer log: "game clip 1679 x 1236 px = half-angles 75.0 x 70.0", `P90\stderr.txt:142`).
  - So the sea follows our widened, steered clip, but the wash does not. The wash is cut by something fixed to the plane or the sun: I = roughly the half-space in front of the unsteered camera, plus a near limit (~350) and a far limit (~2900, the ±2400 m sea patch).
- I: seen from the seat, near limit + far limit + side limits make a bright trapezoid on the sea in front of the plane, with hard edges. The game hides those edges because the edges are outside the 640x448 view. In the headset's wider view the edges show.

## Fix options (ranked by cost and risk)
1. **Confirm first: owner run with `SKYO_VR_SEA_WASH=0`** (B13 switch, `src\vr\vr_mesh.cpp:42` and `:613`; the game's wash is not drawn). If the "square" goes, it is the wash. Cost: one run. Risk: none. Look: the sunset sea loses its glow.
2. **Our code: fade the wash at its own edges.** The tap gives every wash vertex. Scale the alpha of each wash vertex down toward 0 near the patch boundary (distance from the eye and the forward half-space), so there is no hard line. Cost: ~0.5 day. Risk: low. Look: close to the game, softer.
3. **Our code: draw our own sun glitter over the whole sea.** Draw it on B13's far-sea grid from the sun direction, with the 0x1A40 texture and the game's 0x214880 tint (sun direction from the 24 h tables, `docs\CHUNK_DECODE.md:64`), and hide the game's. Cost: 1-2 days. Risk: medium (matching brightness). Look: best for VR.
4. **Game side: find the wash builder's half-space/near/far limits and widen them** (static search from the 0x1A40 upload with alpha 0x4A). Cost: days. Risk: high.
- If a real 2D lens flare does turn up (path 3 sprites after the 3D): re-project it from the sun direction per eye (best match), or drop it. Not needed on current evidence.

## Not checked
- The exact frame the owner saw. Whether run 32 had a moment looking straight at the sun with a lens flare. The exact rule that bounds the wash (half-space vs angle). The units of the prim-dump distances (game units, I).
- B14 (sea wash, builder) is editing the same layer. Its result may already change this.

## F2 (investigator, 2026-12-14): the real lens flare is HUD-routed and only survives inside the sphere tiles — hypothesis CONFIRMED (first variant)
O = observed, I = inferred, G = guess. No source changed, no build. Replays on `build\native-skyo_vf\ps2run.exe` (built 13:06, before today's uncommitted vr_mesh edits; the HUD routing code read below is the working-tree copy), recording `run_2026-12-14_13-52-47`, script `build\inv_flare\run32.sh`.

### What the flare is (O)
- The game's lens flare (sun star sprite with long rays, a warm ghost, a cyan ghost, two purple rings along the sun-to-centre line) is drawn as **non-PATH1 2D prims after the 3D**, i.e. HUD-class prims. It is in every HUD panel dump of the sunset flight, fields 4080-6960 (`build\inv_flare\out\A\dump\panel_4080..6960.ppm`; e.g. `panel_4560.ppm`, sun star at about (390,565) of 1280x896).
- It is never in the eye image in sphere mode (`A\dump\eyes_4320.ppm`, `eyes_5520.ppm`, `eyes_6960.ppm`).
- Its 2D position follows the steered game camera: with `SKYO_VR_TEST_POSE=-10,-20,0,0,0` the whole flare moves up/left in the panel (`build\inv_flare\out\F2S\dump\panel_4320.ppm` vs `A\dump\panel_4320.ppm`). I: the game projects the sun with the steered camera, so the 2D positions are valid in the steered game screen.
- The run-32 log also has a full-screen additive sprite in these fields (`fade add 0.12`, `build\vr_owner\run32\stderr.txt`, `hud: field 4009..`). It is turned into a whole-eye fade, so it is not cut.

### Why it is cut (O, code)
- In flight, every non-PATH1 prim after the last PATH1 prim on the main FRAME goes to the HUD panel (`src\vr\vr_mesh.cpp:460-472`, `add_panel_prim`); non-PATH1 prims never reach the eye's world pass (`vr_mesh.cpp:473`, `not_path1`).
- In sphere layout in flight the panel quad layer is off (`quad_now ... && !sphere_now()`, `src\vr\vr_render.cpp:3609`; `sphere_now`, `:2797`). Only the 8 gauge rectangles of the panel are drawn, as tiles (`default_gauges`, `vr_render.cpp:2691-2702`). Two of them are large and central: `warning` 270,195-695,285 and `messages` 158,425-720,620 (of 960x672). The owner's ini has them at yaw 0, pitch 17 and pitch 5 (`external\ps2-native-recomp\games\skyo_vr\skyo_vr_hud.ini:46-55`).
- So the flare is dropped everywhere except where it happens to fall inside a gauge rectangle; there it is drawn on that tile, at 2 m on the HUD sphere, cut by the tile's straight edges.
- Picture `docs\obj_images\flare2_hud_route_4320.png`: left, panel 4320 with the 8 tile rects in green (only these parts reach the headset); top right, sphere eye 4320: the purple ring arcs appear only inside the warning tile, with a hard straight edge; bottom right, `F2P` run (`SKYO_VR_HUD_LAYOUT=panel SKYO_VR_HUD_TARGET=eyes`): the whole flare is drawn, but only inside the small flat panel.
- `SKYO_VR_HUD=0` is NOT a useful test: it drops the flare completely (HUD prims are only drawn through the panel).

### I (not proven): how this maps to the owner's words
- "Flare near the top and bottom edges, right up in my face, hard cut": flare fragments inside the tiles (warning above, messages below, also compass/throttle/speed/altitude when the sun is off to a side), drawn at 2 m. "Missing in a central square": everything between and outside the tiles; with the old flat panel, the flare existed only inside the panel's rectangle (53 x 38 deg).
- The exact frame the owner saw is not known; the sun angle that put the fragments at the top and bottom edges was not reproduced.

### Fix options (ranked: match to the game's look first, then cost and risk)
1. **Take the flare prims out of the HUD panel and draw them in each eye at their true direction.** Convert each flare vertex from game screen pixels to a direction through the steered game camera of that field (the same fx/fy/cx/cy and `anchor` the mesh already has, `vr_mesh.cpp:355-399`), and draw it as an additive quad at infinity (same direction for both eyes, no depth test, after the world, before the HUD tiles). The flare is then whole, at the sun, and moves with the head as the game's does. Cost about 1 day. Risk low-medium: the flare prims need a classifier (G: textured, additive ABE, drawn before the gauges in the PATH3 post block; their TBP/CLAMP are not yet logged; a one-field PATH3 prim dump is the first step). Switch it (e.g. `SKYO_VR_FLARE=world|hud|off`).
2. **Drop the flare prims from the panel** (same classifier, no re-projection). It removes the hard-cut fragments from the tiles; there is no flare at all. Cost a few hours. Risk low. Look: loses an intended effect (the owner rejected that trade for the sea wash).
3. **Show the panel "remainder" (panel minus the gauge rects) as a centred quad**, as in the HUD_LAYOUT design's `[other]` element. The flare then appears, but squeezed into the 53 x 38 deg panel and not at the sun, with the panel's edges as the cut. Cost about 0.5 day. Risk low. Look: poor (this is roughly the old panel look the owner already described as cut).
- In every option, the tiles must stop sampling flare pixels (otherwise fragments remain), so the classifier in 1/2 is the common first step.

### Not checked
- The flare prims' registers (TBP, blend, PATH 2 vs 3). Other times of day, other stages, the moon. Whether the game also clips the flare when the sun is outside its native screen.
- Replays: `build\inv_flare\out\F2P` (panel in eyes, fields 4320/4560) and `F2S` (sphere, head pose -10/-20).

## B15 (builder, 2026-12-14): the lens flare is drawn in the eyes at its true direction
O = observed. Replay of run 32 on skyo_rg (`build\inv_flare\run15.sh`, outputs `out\BF2` = SKYO_VR_FLARE_WORLD=0, `out\AF2` = default, `out\N1` = clock forced to 22:00).
- **Prims (O, `out\D1\flare_4320.txt`, field 4320):** after the last PATH1 prim, PATH 3, the flare is 8 untextured LINES (the star's rays: ABE, ALPHA 0x48 = Cs*As+Cd, colour alpha 0x57 fading to 0 at the tip) then 8 textured triangle FANS (2 records each: the warm ghost, cyan ghost, purple rings; FST, TBPs 0x2E93/0x2EA3/0x2EB3/0x2ED3, ALPHA 0x48). Then the full-screen sprite pair (ALPHA 0x48 colour 0x10FEFEFE additive and 0x42 subtract alpha 0): the fade. Then the gauges: ALPHA 0x44 (normal blend), TBP 0x1A40 / 0x2710.
- **Classifier (`is_flare_prim`, vr_mesh.cpp):** a post-last-PATH1 prim on the main FRAME with ABE and ALPHA low byte 0x48, and (a line without texture, or a textured triangle / fan / strip / sprite) and not TBP 0x1A40. An untextured sprite (the fade) is never flare. Over 28 sampled flight fields (3958..~7000, `out\AF\flare.txt`) all 0x48 prims are flare or the fade sprites; no gauge prim matched. At 22:00 (`out\N1\flare.txt`, 10 fields) zero flare prims, gauges unchanged.
- **Drawing:** each vertex's 2D position -> view direction with the field's steered camera (`fx fy cx cy` of the mesh: x/16 - cx, y/16 - cy), placed 100 m ahead on the view axis; drawn in the sky pass (rotation-only view = same direction in both eyes, at infinity), no depth, additive, after the world and the cockpit, before the fade. Lines become the same 1 field pixel thick quads as on the panel. Check: the star at panel pixel (196.8, 127) lands at eye pixel (404, 477) by arithmetic and (405, 480) in the picture.
- **Fade:** the full-screen add fade (0.12) was already turned into a whole-eye additive pass (`record_fade_eye`); kept as is (it is the game's own composition and covers the whole view, not cut).
- **Switch:** `SKYO_VR_FLARE_WORLD=0` = old routing (flare prims on the panel). Log: `FLARE_WORLD ON` / `FLARE_WORLD OFF` once, and `FLARE_WORLD field N: 24 flare prims redrawn in the eyes, ... prims left on the HUD panel` (first 3 flare fields, then every 120th). `SKYO_VR_FLARE_DUMP=<file>` (+ `_FIELD`, `_EVERY`) dumps the post-PATH1 prims with the verdict.
- Pictures: `obj_images\b15_flare_before_after_sheet.png` (left eye, before | after, fields 4080, 5040, 6000, 6960), `b15_flare_4320_full.png` (both eyes, before | after), `b15_flare_panel_4320_before_after.png` (HUD panel: the flare is gone, gauges identical).
- Not verified: headset look (additive blend is done in linear light in the sRGB eye image, the GS did it in gamma space, so the glow may look a little stronger); non-FST triangles with varying Q would not be perspective-correct (none seen); other sun angles than this replay (sun straight ahead of the head, sun behind); the moon.

## FAULT 19 / B40 (2026-12-16): the sun shows through mountains and level geometry
O = observed, I = inferred. Replays of the owner's flat04 recording (`run_2026-12-16_09-05-53`), orbit camera (`SKYO_VR_STICK_TEST`) and clock control (`SKYO_CLOCK_TEST`) to put the sun low. Pictures (not in git): `build\sun1\final_1.png`, `final_3.png`, `final_exe.png`, `c1.png`.

### Cause
- O: every flare prim of the game (8 star rays, ghost fans, the fade sprites) has the GS z-test on (TEST 0x50000 = ZTE, ZTST GEQUAL; z 0xFFFFFD / 0xFFFFFE; `build\inv_flare\out\D1\flare_4320.txt`).
- O (CORRECTED 2026-12-16): in the game's z convention a LARGER z is NEARER (field 7440 dump `build\inv_flare\out\P0\prims_7440.txt`, 5652 vertices: z 690083 at w 2.4, 44936 at w 36, 0 at w 1600). The largest land z in that dump is 0x0A8623, far below 0xFFFFFD. With GEQUAL the flare therefore passes over every land pixel: **in the game the flare is drawn on top of everything, it is not hidden by land**. The earlier sentence "the game hides the flare per pixel with its GS depth picture" did NOT follow from the evidence and is withdrawn.
- U: how, or whether, the original hides the flare behind land is unknown (not observed: no SKYO_VR=0 run, and the z values say the test does not do it). Fault 19 is therefore a game behaviour we now choose to change, not a regression of ours (B15 only moved the flare into the eyes).
- O: with the sun BELOW the horizon (L0 y > 0; 17:20 = 1 deg below, 18:20 = 13 deg below) the old build still drew the full flare over the runway, houses and aircraft (`c1.png`). The game does not gate on elevation.
- NOT observed: how the original game itself behaves when the sun is behind a ridge (no SKYO_VR=0 run was made). Marked not checked.

### Fix (switch SKYO_VR_SUN_OCCLUDE; on in skyo_sun, off in every other build)
- Sun place: first vertex of the first star ray (the flare's space, 100 m ahead). Elevation: L0 y (RAM 0x57A640 words, `Mesh::far_light`), ramp -0.5 .. +0.5 deg, so nothing below the horizon.
- Free fraction: a 1.5 deg disc at infinity (clip z = 0) drawn twice per eye with occlusion queries (no depth test = reference; depth-tested against the finished 3D picture = passed). Both eyes' counts are added: ONE fraction. Read at the next frame; one smoothing step per game field, time constant 0.04 s (about 0.1 s to settle), independent of the display rate. Sky and clouds do not write depth, so they do not count. Disc outside the picture: reference 0, fraction 1 (as the game).
- The fraction x elevation x SKYO_VR_FLARE_STRENGTH scales the vertex alpha of the flare prims and of the additive fade. The flare prims are depth-tested at infinity too, so the covered part of the star is cut by depth. Size: SKYO_VR_FLARE_SIZE scales the vertices about the star centre (default 0.6 in skyo_sun, 1.0 elsewhere).
- The new sea's glitter ends with the sun at the horizon under the same switch (ramp -0.5 .. +0.5 deg instead of -16 .. -2 deg, `vr_sea.inc`). The B14/B16 wash path (when the new sea is off) is scaled by the same factor.
- Off (SKYO_VR_SUN_OCCLUDE=0, size 1, strength 1): the old code path runs; no new draw.
- Logs: `[skyo-sun] SUN_OCCLUDE ON ... FLARE_SIZE 0.600 ...`, `[skyo-sun] field N: sun at (x y) m, ref R passed P samples, raw ... smoothed ... elevation factor ...` (every field with SKYO_VR_SUN_LOG=1), `[skyo-sun] glitter wash faded ...`.

### Checks
- Off = unchanged: skyo_flat4 and skyo_sun (SUN_OCCLUDE=0, SIZE=1), run alone one after the other, SKYO_FLAT_SMOOTH=0, 1280x720, fields 7800 and 8420: byte-identical (`cmp`). VR offscreen, field 8400 (run 12-13 recording): panel, panelA and both eyes byte-identical between skyo_flat4 and skyo_sun-off. (Replays run in parallel are NOT pixel-identical to each other; compare only runs made alone.)
- Sun free (16:20, 10 deg up; fields 4380, 4820): fraction 1.0 (ref = passed), flare drawn smaller (0.6).
- Behind near land and buildings (17:07-17:09, sun 1.7 deg above the axis, fields 4320-4346): raw fraction 0.49 -> 0.02 -> 0 over 16 fields while the sun passes behind the roofline and hill; smoothed 0.46 -> 0.13 -> 0.005, largest step 0.07 per field: no pop. Flare gone in `final_1.png` (f4335) and `final_exe.png` (f4350).
- Horizon (fields 4752-4789, the sun settling behind the shore and the sea horizon): the OPEN FAULT of the first report was not a bug: raw fraction 0.995 -> 0.66 -> 0.42 -> 0.52 as the disc meets the shore and the sea; elevation factor 1. The flare looked "gone" because the old pictures came from a first-frame blank (nothing is drawn until the first count returns) and the 0.6 size, where the ghosts are weak. The disc is half-covered when its centre is at the visible horizon, so the fade ends as the sun goes under the sea horizon.
- Below the horizon (17:20, 18:20): no flare (`c1.png`); glitter column gone at 18:20 with the final exe (`final_exe.png`, bottom).
- VR offscreen, two eyes, occlusion on (clock control forced with SKYO_CLOCK_CTL=1): `ref 4504 passed 910 ...` (sums of both eyes, about 2 x the flat count); fraction 0.2 -> 0.47 -> 0.007 as the sun goes behind the roofline. One fraction for both eyes by construction; the two eyes' separate counts were not logged.
- Validation messages: 0 in the flat and VR runs (the runtime counter at shutdown; whether the layers were loaded was not checked).
- Cost: the GPU timer span covers the whole eye pass in the flare frames (about 1.3-1.5 ms mean in this replay, the timer there reads at 1 ns period, I: not trustworthy); the sun part alone was NOT isolated. By construction: two 72-vertex draws per eye plus about 100-200 flare vertices copied per frame.

### Other sun effects (listed, not changed)
- Sea glitter: now gated by elevation (above). The new sea's sky reflection adds a sun glow (`sea.frag` `sky()`), also gated by the same sun factor; it is a reflection, not land-aware.
- No light rays or other land-ignoring sun effect found in the draw lists seen (the game's own prims after the 3D are the flare and the fade).

### Not checked
- The original game's own hiding (no SKYO_VR=0 run). Sunrise (crossing the horizon upward). Far land, a tree and the partial star cut by depth were not seen in a picture (no replay put the sun behind them; the cut is the same depth test). A VR run at 144 Hz or in a headset. Cost of the sun part alone.

### Follow-up (2026-12-16): far land, near hill, ghost switch, pale patch
- Far land (O): sun at an islet and headland of the far land at 17:10 (fields 4782-4816, sunset replay). Raw free fraction 0.68 (4782), 0.67 (4789), down to 0.25 (4800-4816) with far land on; the same fields with SKYO_VR_FARLAND=0 give 1.000 (`h1_nofar`). So the query sees the far land (it is drawn into the same eye depth, D32 reversed Z, clip z = 0 test). Picture `build\sun1\star_cut_4789.png` (3440x1440, left skyo_flat4, right skyo_sun): the star's rays lie over the green islet; after, the rays are cut by the ridge line and weaker. VR offscreen, two eyes: raw 0.70 -> 0.67 -> 0.59 (field 4782-4789, `ref 4504-4508` = both eyes summed), eye picture `vr_far_eyes_4789.png`. No fully covered far-land case was found (sun lowest 0.25).
- Near hill / buildings (O): fields 4318-4348: raw 1.0 (first picture), 0.56 (4331), 0.22 (4338), 0.000 from about 4344 (sun behind the hill and hangars); smoothed follows without a step. `near_hill_sheet.png` (before | after).
- SKYO_VR_FLARE_GHOST_DEPTH (default 1): ghosts and rings are depth-cut like the star; 0 = ghosts over everything, still scaled by the free fraction. `ghost_depth_0_vs_1.png` (left 0: the cyan ghost shows over the aircraft; right 1: hidden behind it).
- Pale patch (report only): the white-blue speckled surface beside the runway (fields 4335-4350, also 16:20 and 18:20) is our NEW SEA. With SKYO_VR_SEA=0 (the game's sea) the same place is dark-blue water; with SKYO_VR_FARLAND=0 it is gone altogether (`pale_bisect.png`, p1 default | p2 SEA=0 | p3 FARLAND=0). So the game's data has water there. I (not verified): the shore-foam term in `sea.frag` (band = smoothstep(1.6, 0, wd), foam colour 0.75 0.78 0.8) saturates because the bed map reads depth 0 for this water, so the whole inlet is foam.

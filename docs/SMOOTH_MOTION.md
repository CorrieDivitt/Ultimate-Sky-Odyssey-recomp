# Smooth motion in the outside view: world moved at the display rate (builder B26, 2026-12-16)

O = observed, I = inferred, G = guess. Build: game name `skyo_hfr` only. The game's simulation is untouched. Off by default.

## What it does
The game steps at 59.94 fields/s, the headset shows 90 or 120 Hz, so without this the world moves every second picture. With `SKYO_VR_SMOOTH`
the renderer draws the newest mesh B moved by a correction D = (camera at B's own field) -> (camera at the sample time). D goes on the world
mesh and, through the view matrix, on far land, far objects, sea and wash. Sky and sun flare get D's rotation only. Dash, stick, virtual
controls, HUD and the own aircraft's prims stay out. The head pose is still read fresh for every display frame. Steering lead stays 2.5.
Math: `p_s = O_s^T (O_B p_B + scale (eye_B - eye_s))`, O = G P lock^T (see `src\vr\vr_smooth.h`); `view[e] = eye_from_world * local_from_mesh * D * a4`.

## Switches
| what | how |
|---|---|
| off / interpolate / extrapolate | `SKYO_VR_SMOOTH` = 0 / 1 / 2. Compiled default 0. With it set to 0 the feature, hook and keys do not exist. The launcher clears SKYO_* variables, so the owner's build starts at 0 and is switched live. |
| live toggle | key **F6** (off -> 1 -> 2 -> off; any window focus; `SKYO_VR_SMOOTH_KEY=<vk>` changes it, `SKYO_VR_SMOOTH_KEYS=0` removes it). Gamepad **L3 + D-pad UP**, first person only. F8 is the runtime's quick load, not free. Each change is logged. |
| margin | `SKYO_VR_SMOOTH_MARGIN_MS` (default 4.0): how far behind "one field" mode 1 samples |
| own-aircraft separation | `SKYO_VR_SMOOTH_OWN=none` turns it off. Not used when `SKYO_VR_SHOW_PLANE=0`. |
| tag check | `SKYO_VR_OWN_LOG=1` prints `[skyo-own] field N drawn X own Y hash H` per field |

Applies in FIRST PERSON flight only. Snaps (no smoothing for that interval, logged with the reason): mode change, view change, flight start/end,
view-lock toggle, seat/stick/scale change, field gap, camera jump (> 10 deg or 8 m), reused far record, invalid pose, clock resync, and
**own aircraft not drawn** (the crash: the rule holds nothing while the mode stays 2).

## Timing
History of 64 un-steered camera poses with field numbers, pushed at every field on the emulation thread (also fields the builder skips).
Field clock: offset = arrival - field * 16.6833 ms, EMA 0.03, resync when more than 3 fields off or on a gap. Render time = predicted
display time - measured lead. Mode 1 samples one field + margin behind it (interpolation between two real poses); mode 2 predicts from the
last poses (capped at 1.6 fields).

## Own aircraft: the rule (OWN_PLANE.md)
A prim is own when the pool entry being drawn belongs to actor 0x457230. Hook in the clone (`tools\pnr_patches\skyo_trial_and_tap.patch`,
files `runtime/src/dmac.cpp`, `runtime/src/gs/queue.hpp`, `runtime/src/gs/gs.cpp`): at a VIF1 DMA start of 15 quadwords with ra 0x1B9298 the
emulation thread reads actor = word at (s0 + 0x4C) and posts a `kOwn` queue message; the vector thread forwards it in order, the drawing thread
keeps it in `g_own_cur`, and every prim record gets it in byte +124. A 15-quadword packet from a known model-batch return address leaves the tag alone;
any other 15-quadword packet resets it to "not own". The hook is one flag test in `start()` when off (`g_own_on` is a const set once from `SKYO_VR_SMOOTH`).
No change to anything the game sees. Not implemented: the depth-sorted list rule (glass, propeller disc): OWN_PLANE.md found no own glass prim in first person in 69 fields, so
if some appears it would be drawn with D (it would swim by the one-field correction, up to a few cm at the canopy).

## Fault 23: the Me-262's ailerons and the wing-tip lights floated in first person (skyo_next5, 2026-12-16)
O = observed, I = inferred. Outputs `build\vr5\` (not in git), pictures `build\vr5\pics\`. Cause found by I46 (`build\inv46\`).
- **Cause (O).** The own aircraft's prims are tagged by the runtime per pool entry; the tag is set by the entry's 15-quadword matrix packet (return address 0x1B9298, actor at node + 0x4C) and cleared by any other 15-quadword packet except four known batch return addresses. Model batches that are 15 quadwords long by chance have other return addresses (the Me-262's two ailerons: 0x1BC594; seen again with the Bf-109 and the Stealth 0x1BC594 and the Swordfish 0x1BBE48), so the tag was cleared and those prims were drawn as WORLD: moved by the camera correction D while the wing is not. The wing-tip lights (TBP 0x2D23, ALPHA 0x48) come from the depth-sorted effect list, which never carries the tag.
- **Fix 1, runtime (`tools\pnr_patches\skyo_own_range.patch`, `gs.cpp`).** A 15-quadword DMA started from a return address in `0x1B9E28..0x1BF100` leaves the tag alone. `SKYO_VR_OWN_RANGE=0` = the old four-address exemption. Why the range is safe (static, from the ELF, jal scan; no disassembly kept): the range holds 40 functions (0x1B9E34..0x1BF228), each builds one batch of at most 19 vertex records and has exactly one `jal` to a batch sender (0x1B8BC8, 0x1BBC40, 0x1BBFA8, 0x1BC358, 0x1BC720, 0x1BCB38, 0x1BCED8, 0x1BD2E0, 0x1BD718, 0x1BDBC0, 0x1BE610); the last call site is 0x1BF0D4. The matrix packet sender 0x1B8C88 has only three callers (0x1B9298, 0x1B9330, 0x1B94A0, all in 0x1B9210..0x1B94D0) and 0x1B8D10 one (0x12A2D0): none in the range. So a 15-quadword DMA from the range is a batch, never a new entry. Run time (`SKYO_OWN_RA_LOG=1`, 11 aircraft, 2,500 fields each): the only matrix return address that ever appears in a model entry is 0x1B9298, so every model entry (own, other aircraft, buildings, animals) starts with a packet that sets or clears the tag by its actor; 0x1B9330 and 0x1B94A0 never occurred. The other 15-quadword return addresses (0x12A2D0, 0x1DA254, 0x1EEF6C, 0x1EF0AC, 0x1F07E0..0x1F09BC) clear the tag as before.
- **Fix 2, renderer (`vr_mesh.cpp`).** In first person with the aircraft's pose known, an untagged see-through prim within 12 m of the aircraft's origin whose TBP is in the list (default `0x2D23` = the wing-tip lights) gets class 2 (no correction D), the rule of the outside views (`SMOOTH_OUTSIDE.md`) limited to this slot. `SKYO_VR_OWN_FX=0` = as before; `=2` = the broad outside rule (every see-through prim within 12 m; test only: in the Bf-109 and Swordfish runs it also took world objects that came within 12 m); `SKYO_VR_OWN_FX_TBP=<hex,hex>` changes the list. Not taken: the shadow (class 3), the wing-tip trail ribbons (TBP 0x2EEF, class 4), the exhaust flame (TBP 0x2D0D), smoke, tracers: they behave as before.
- Log: with the runtime patch the line `[skyo-own-ra] 15-qw DMA ra 1BC594: ... -> tag kept (range rule)` (needs `SKYO_OWN_RA_LOG=1`); `SKYO_VR_OWN_AUDIT=<n>` prints every n meshes a table of the first-person prims by (tagged, TBP, ALPHA, distance from the aircraft); the one-field-back test (`SKYO_VR_SMOOTH_TEST`) now also prints `MISMATCH` lines (which draws disagree with the camera-fixed test).

- **Checks (O, hidden replays of the run51 recording, Me-262, head turned 70 degrees, one field back test).** Camera-fixed prims between two fields (ground truth for "attached to the aircraft") 1194/919/918/918 at fields 6560/6800/7000/7200: next4 classified 1169/893/893/893 (25 missed, the ailerons and lights), next5 1187/911/911/911 (7 missed: the wing-tip trail first segments, TBP 0x9059...); classified but not fixed 0. Aircraft mask picture difference between the two fields: mean 0.006 (next4) and 0.000 (next5) at three fields; world difference unchanged in kind (land, sea). Both switches off: the aircraft-only pictures are byte-identical to next4 and the classifier lines identical; the rest of each picture differs by sea animation noise between any two runs (next4 against next4 differs the same way). Whole mission (14458 fields), next4 against next5 with the validation layer: 0 validation messages, no gap in game fields (14457 frames both), long frames over 25 ms: 7 against 2.
- **Aircraft (O; fields 4988..7498 first person, audit table).** All 11 planes loaded in hidden replays by the aircraft word patch (`1 00283F24 4 <n>`, n 0..10). Own-aircraft prims within reach are tagged (distance from the aircraft origin in m): Bf-109 0.39..5.86, Swordfish 0.41..6.78, Pulse jet 1.19..6.39, Shinden 1.87..8.56, Shinden-Kai 2.00..8.81, Stealth 3.38..11.33, Me-262 0.29..7.52, F4U 0.40..7.01, Autogyro 0.68..6.81, UFO 1.08..6.01 (both). Wing-tip lights tagged (class 2) on all that have them (not Stealth, Autogyro, UFOs). Left on purpose with the world (as before): exhaust flame TBP 0x2D0D (Swordfish, Me-262), wing-tip trail ribbons TBP 0x2EEF, ground shadow. No foreign draw tagged in any plane run. The Pulse jet and the Shinden crash in the replay at about field 6400 (the recording's pad input), so their fast flight is only to that point.

## Proofs (offscreen, replays of copies; outputs under `build\hfr\`)
1. **Switch 0 (`out\p1`, `p1_rep`, `p1_own_none`, `p1_off`)**: `panelA_8400`, `panel_8400` byte-identical to `build\main_build\out\main_none\dump`. `eyes_8400` is byte-identical to it in 3 repeats (`p1_off`, `p1_own_none`, `p1_rep`) and differs by at most 4/255 on 53,678 px in 2 others (`p1`, and `p1_main` = the unmodified current skyo_vr exe, same pixels), so that is run-to-run variation in the existing build, not ours. `p1` = `p1_main` byte for byte.
2. **One-field-back test (`out\p2a|p2b|p2c`, pictures `docs\smooth_images\p2a_*.png`)**: mesh B drawn with D set exactly to field A vs mesh A drawn normally, same head pose, own prims excluded from D:
   see the table below. The difference image shows only edges of the moving own aircraft and sub-pixel texture shimmer; terrain, far land and sky match.
3. **Even motion (`proof3_jitter0.txt`, `proof3_jitter2.txt`, tool `tools\smooth_sim.cpp`)**, real run-42 steer log and arrival times, rms of the step-to-step change of the screen angle (arcmin, near point 60 m / far point 5 km):

| rate / mode | near | far |
|---|---|---|
| 90 Hz off | 178.7 | 28.7 |
| 90 Hz mode 1 | 19.0 | 6.4 |
| 90 Hz mode 2 | 34.3 | 22.1 |
| 120 Hz off | 164.5 | 33.9 |
| 120 Hz mode 1 | 7.8 | 3.75 |
| 120 Hz mode 2 | 15.6 | 11.4 |

   Mode 1 equals the ideal even-clock reference (the rest is the geometry of 3.8 m per field). About 0.3 % of display frames find no data at the sample time (margin hits); 6-8 snaps per run.
4. **Own aircraft (`out\p4`, own-only pictures)**: aircraft alone, A vs B with the classifier (no D) = the aircraft's own move between fields; the "without classifier" column is what D would do to it.

### Proof 2 numbers (both eyes 1000x900; mean |d| of 255; share of pixels differing by more than 8/255)
| run | field | mean | >8 | >32 | what |
|---|---|---|---|---|---|
| p2a static head | 6000 | 1.57 | 2.51 % | 1.45 % | own aircraft still moves between the fields (stick input, 6.8 % of its pixels) |
| p2a | 8400 | 0.51 | 0.29 % | 0.05 % | |
| p2a | 8420 | 0.37 | 0.24 % | 0.03 % | |
| p2b fake head sweep | 6000 / 8400 / 8420 | 0.52 / 0.58 / 0.50 | 0.76 / 0.15 / 0.37 % | 0.00 / 0.02 / 0.19 % | |
| p2c horizon + pitch lock ON (field 7296 on) | 8400 / 8420 | 0.46 / 0.29 | 0.16 / 0.05 % | 0.02 / 0.00 % | what differs: only the own aircraft's edges and sub-pixel shimmer, same as without the lock |
Pictures: `docs\smooth_images\p2a_6000.png`, `p2a_8400.png` (A normal | B moved to A | difference x4); all fields in `build\hfr\out\p2*\dump\smooth_*_<field>.ppm`.
The test draws B with the exact camera of A, so the remaining difference is what a perfect correction cannot remove: things that move on their own (own aircraft, other aircraft, particles) and the clipping edge.

### Proof 4 (`out\p4`, own aircraft alone, static head, offscreen)
Share of the aircraft's pixels that differ by more than 8/255 between field A and B: with the classifier (what is drawn when smoothing) / if D were wrongly applied to it.
| situation | field | with classifier | D applied (wrong) |
|---|---|---|---|
| standing / start of take-off roll | 4650, 4800, 4950, 5100 | 0.00 % | 0.00 % (camera still) |
| taxiing, 6-15 km/h | 5200, 5300, 5500 | 0.00 % | 23 / 64 / 341 % (the aircraft would jump by up to 0.6 m) |
| level flight | 7000, 7146, 8400 | 0.08 / 0.20 / 0.28 % | 113 / 112 / 107 % |
| turn | 7000-7146 (2.3 deg a field), 7400, 8600 | 0.08-0.20 / 10.9 / 4.6 % (the aircraft's own roll) | 103-113 % |
Classifier agreement with "fixed in the un-steered camera frame" (independent check, 11 pairs): tagged = fixed in 9 of 9 flight pairs with a moving camera, 0 wrong either way. Fields 4650-5100: camera still, test degenerate. (`CLASSIFIER` lines in `out\p4\stderr.txt`; the percentages above 100 come from counting the pixels over background in A only.)

### Tag in step with the prims (the threaded pipeline)
- Threaded vs `PS2_ONE_THREAD=1`, same replay, fields 4572-8700 (`out\o_thr`, `out\o_one`, `[skyo-own]` lines): 4124 of 4126 fields have identical (drawn, own, hash of the own-prim positions); the other 2 (5601, 8555) have the same own count and differ in the drawn count (game content), not in the tag.
- Under load (14 busy processes, `out\o_load`): 3355 common fields (the builder skips fields); 3187 identical hash, 168 differ by a few prims in the total with the own count differing by 1-12 in 23 of them, along with the drawn count, which is game content that depends on timing. Not proven identical; no tag sequence error was seen.
- Independent check under load (`out\p6_load`): tagged counts at the 10 test fields 1147, 1131, 1115, 1147, 869, 869, 867, 876, 870, 867 against 1147, 1131, 1115, 1147, 869, 869, 867, 876, 869, 867 unloaded. Tagged-but-not-fixed 0 in 8 of 10; at 8400 and 8600 the pair test's "fixed" side broke (the meshes of the pair were not field A and A+1 under load), the tagged counts are right.
Hook ordering: `kOwn` is on the same queue as the GIF packets, so it can only be consumed in the order it was produced.

## What still steps at 60 Hz
The own aircraft (it is drawn as the game gives it, with the head and steering applied), other aircraft and moving objects, particles and smoke, sea texture scrolling, HUD and gauges
(the HUD is ours, but its source numbers update per field), and everything in views other than first person.
Glass or the propeller disc, if drawn through the depth-sorted list, get D.

## Not checked
Real arrival jitter at the renderer on the owner's PC (proof 3 used the field times of run 42 with 0 or 2 ms synthetic jitter), the headset itself, whether F6 and L3 + D-pad UP are free in the owner's setup, the snap on a crash (compiled, never exercised: the replay has no crash), other aircraft and missions, mode 2 on the headset (its figures are worse than mode 1 in the simulator).

# Smooth motion in the outside camera views (skyo_flat3), 2026-12-16

The game steps once per field (59.94 Hz); the renderer gets one mesh per field. In the chase view (and every outside camera) the old smoothing was off (first person only), so at 120/144/165 Hz the picture stood still for 2 to 3 presents and then jumped. This adds the smoothing to the outside views. Design: `CHASE_SMOOTH.md` ("Recommended design"), `OWN_PLANE.md`, `SMOOTH_MOTION.md`. Flat first, same code in VR.

## Switches (all default OFF everywhere except skyo_flat3)
| Switch | skyo_flat3 | elsewhere | Meaning |
|---|---|---|---|
| `SKYO_VR_SMOOTH` | 1 | 0 | 0 off, 1 in-between (world one field + margin behind the render time), 2 predict (from the last two fields). F6 cycles live (flat too) |
| `SKYO_VR_SMOOTH_OUTSIDE` | 1 | 0 | outside views as well. Live: Shift + F6 |
| `SKYO_VR_SMOOTH_ADAPT` | 1 | 0 | clock = regression over the last 48 field arrivals (instead of a fixed 59.94 Hz offset), margin = 2.5 x the arrival jitter, kept between `SKYO_VR_SMOOTH_MARGIN_MS` (4) and `SKYO_VR_SMOOTH_MARGIN_MAX_MS` (12) |
| `SKYO_FLAT_SMOOTH=0` | - | - | skyo_flat3 only: all three above off (flat2 behaviour). A variable that is set (even to 0) wins over these defaults |
| `SKYO_VR_SMOOTH_TRACE=<file>`, `_SCRIPT=<field>:cycle|outside,...`, `_CLASSDUMP=<field>` | test only | | one line per pushed field and per present; scripted F6 / Shift+F6 for hidden replays; the class 2/3/4 prims of one mesh |

Compile flag `SKYO_FLAT3_BUILD` (game name `skyo_flat3`; `tools\build_skyo_flat.sh` writes `vr_build_flags.h`, not in git) = skyo_flat2's defaults plus the three above.

## What it does
1. World, sea, objects, birds, far land: moved by the interpolated un-steered camera (D = correction between the sample pose and the pose the mesh was made for). Sky: rotation only.
2. Own aircraft (prims tagged to actor 0x457230): its newest mesh is placed by pose(sample) * pose(newest)^-1, using the aircraft's position 0x457240/248/250 and attitude 0x4572C0 recorded per field in the same record as the camera (read at the vblank).
3. Attached see-through prims (glass, propeller disc, flame, tip lights; class 2): an untagged see-through prim whose three vertices are within 12 m of the aircraft follows the aircraft pose. Flat, ALPHA 0x44 triangles below the aircraft (the shadow; class 3): the camera correction plus the aircraft's horizontal move. Wing-tip trail ribbons (TBP 0x2EEF + ALPHA 0x48, within 40 m; class 4): the camera correction plus the aircraft's whole move, no rotation.
4. Cuts, camera mode change, crash, respawn, missing aircraft, pause, flat hand-over, clock resync: the newest field is shown unchanged, one log line each (`[skyo-smooth] field N ...: newest field shown unchanged, reason: ...`).
5. HUD, map and overlays are drawn separately and stay still. First person in flat uses the existing method (no aircraft pose; 3629 presents in the full replay).

## Not done / limits (honest)
- Trails and shadow are NOT matched by order between the two fields; they are moved by the rule in point 3. Class 2 is a proximity test: a world-fixed puff or the trail's remains within 12 m of the aircraft move with it.
- The propeller, the exhaust flame and the ring sprites step at 60 Hz (they are re-made each field; their size changes).
- Evenness figures below are computed from the recorded matrices, not measured on pixels. Pictures only show the one-field-back test and sheets.
- Replay clock: in the hidden replays the game runs at about 59.2 fields/s and the arrival jitter is 3.5 to 7.6 ms rms, more than in the owner's live runs. The adaptive margin (8.8 to 12 ms there) covers this; the fixed 4 ms margin gave 24 to 60 percent margin hits in the first replays. On the owner's PC the margin may sit lower.

## Added input delay (computed, not measured)
Today a present shows the newest field, which is 0 to 16.7 ms old (mean 8.3). Mode 1 shows the world at (render time - 1 field - margin): its age is 16.7 ms + margin always. Added on average: 8.3 ms + margin = 12.3 ms with the 4 ms margin, about 17 ms with the 8.8 ms the adaptive clock chose in the replay, 20.3 ms at the 12 ms ceiling (range of added delay per present: margin - 8.3 ms to 16.7 ms + margin). Mode 2 shows the render-time pose, predicted: age 0, i.e. 8.3 ms less than today on average, paid for with prediction error. The game's own input-to-field delay is unchanged.

## Checks (hidden-window replays of copies of recordings, `build\flat3\`, scripts there, not in git)
Final exe: `build\native-skyo_flat3\ps2run.exe`. Recording A = `run_2026-12-15_15-09-24` (chase, rain; take-off ~3930-4100, roll ~4410-4560, level 5000-5400). Recording C = 13 Dec.
- **Equality, switches off.** Flat (`SKYO_FLAT_SMOOTH=0`) at 1920x1080: C, fields 7324 / 7440 / 7800: byte-identical to the skyo_flat2 exe (max diff 0). A, fields 5000 / 5318 / 5380 / 13092: small differences (max 7 to 77, 1400 to 16000 pixels of 2,073,600), but the skyo_flat2 exe against ITSELF in a new run differs just as much (max 13 to 77; the rain and birds depend on real time), so it is run-to-run variation, not the change. VR, `SKYO_FLAT` unset, field 8400 of C: `panel`, `panelA` and `eyes` byte-identical to `build\main_build\out\main_none\dump` (max 0; the known 4/255 variation did not show).
- **One field back (VR offscreen path of the exe, head still, 1000x900 per eye, mode 1 + outside; own aircraft = mask of the own-only picture, includes attached prims; world = the rest).** Mean |d| (of 255) and share of pixels over 8/255:

| field | what | own: mean / >8 / >32 | world: mean / >8 |
|---|---|---|---|
| 4020 | runway, shadow | 0.51 / 0.74 % / 0.01 % | 0.47 / 0.63 % |
| 4095 | after lift-off | 0.83 / 1.31 % / 0 | 0.12 / 0.03 % |
| 4300 | roll 1.05 deg/field | 1.46 / 2.57 % / 0.24 % | 0.12 / 0.04 % |
| 4470 | turn, roll 2.45 deg/field | 1.58 / 2.10 % / 0.07 % | 0.60 / 0.73 % |
| 5040 | level | 1.26 / 4.14 % / 0.28 % | 0.47 / 0.02 % |

  (log lines `[skyo-smooth-test] field N SPLIT ...`). Seen in the picture sheets: hull, wings and shadow agree; what remains is the propeller, the flame and the ring sprites.
- **Evenness over consecutive presents (computed from the per-present trace, 1280x720, 5000-5400 level; `evenness.py`).** cv = spread of the on-screen step between presents (0 % = perfectly even); "ideal" = the floor set by the game's own pose jitter (an ideal clock). Mode 1, 120 / 144 / 165 Hz, before -> after:

| point | 120 Hz | 144 Hz | 165 Hz | ideal |
|---|---|---|---|---|
| world near | 119 -> 46 % | 133 -> 36 % | 147 -> 36 % | 34-35 % |
| horizon | 110 -> 29 % | 125 -> 20 % | 139 -> 21 % | 18-19 % |
| aircraft nose | 121 -> 46 % | 135 -> 35 % | 149 -> 35 % | 33-34 % |
| wingtip, roll 4410-4560 | 102 -> 5 % | 121 -> 5 % | 134 -> 6 % | 2-3 % |

  Mode 2 (predict): about 37 / 21 / 36 / 32 % in level flight at every rate and 6 to 9 % for the wingtip in the roll (ideal 2 %). The rms residual from the smooth path drops from 1.2-1.3 px to 0.7-0.8 px (level) and from 7 px to 4 px (roll wingtip), at 2560x1440. Before gets worse as the rate rises, after does not.
- **Events** (whole 15:09 mission, 18,900 frames, 1280x720, validation layers, `v_full`): 0 validation messages (no VUID). Log lines: `reason: mode/view` and `camera jump` at every camera change (3263, 3309, 3890, 3923, 7744, 7755), `own aircraft not drawn / no pose (crash)` at field 7754, `flight start/end/pause` at 8971, 13087, 13193, `[skyo-flat] hand-over leaving flight` at mesh fields 8747, 12974, 13141, 17062, `clock resync` where the field clock lost the game. Each time the newest field was shown unchanged, so there is no extra jump by the smoothing; the pixel size of the game's own jumps was not measured. Scripted live F6 and Shift+F6 in a replay (`sc1`): mode 1 -> 2 -> 0 -> 1, outside off at 5200 (193 presents with no smoothing), on at 5300; the log shows each toggle.
- **Frame time** 2560x1440, MSAA 8, vsync off, recording A to field 13300, 34 seconds of flight, two rounds in one session (mean interval ms, p99): skyo_flat2 2.41 / 2.30; flat3 switches off 2.40 / 2.29; flat3 on 2.35 / 2.27 (p99 3.80, 3.49 / 3.78, 3.46 / 3.67, 3.45). No cost seen; the difference between rounds (0.1 ms) is larger than the one between builds.
- Compile: `tools\smooth_sim.cpp` (the core without Vulkan) passes `g++ -std=c++20 -fsyntax-only`; the exe builds without errors.

- **Eight consecutive presents** (144 Hz limiter, 960x540, `SKYO_FLAT_SMOOTH=0` above, default below; cropped around the aircraft): `build\flat3\pics\sheet_roll_4448.png` (roll, fields 4448-4454) and `sheet_takeoff_4018.png` (low over the runway with shadow, fields 4018-4025). Seen: before, the aircraft and the land advance in pairs (equal pictures, then a step); after, the steps are even. No double edges, no shaking, no hole between aircraft and shadow, the propeller disc stays on the nose, the flame and the disc change from picture to picture (they step at 60 Hz). Only these two stretches were looked at, on a downscaled sheet. One-field-back pictures: `pics\pair_4470.png`, `pair_5040.png`, `pair_4020.png` (A, B moved to A, difference).

## Not checked
A visible window at a real 144 Hz display; the headset (VR outside smoothing has only the offscreen test); pixel-measured evenness; the size in pixels of the jumps at the events; a measured input delay; recordings other than A and C; the order-matched trail and shadow of the design.

## Build and run
```powershell
$env:SKYO_FLAT_PNR="F:\Sky Odyssey\build\wt_flat_pnr"; $env:SKYO_FLAT_GAME="skyo_flat3"; $env:SKYO_FLAT_SEED="games/skyo_flat"
& "C:\Program Files\Git\bin\bash.exe" "F:\Sky Odyssey\build\wt_flat\tools\build_skyo_flat.sh"
powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\build\wt_flat\tools\play_skyo_flat.ps1" flat03 -Build skyo_flat3
```
Log when active: `[skyo-smooth] outside views ON ... at start`, `mode INTERPOLATE ... (1) at start`, and each second `[skyo-smooth] mode 1 | display frames N: corrected N ... own prims in the newest mesh 1645 (+ attached ..., shadow ..., trails ...) | margin .. ms ADAPTIVE`.

## B265: on by default in the VR build
`SKYO_VR_SMOOTH_OUTSIDE` now defaults to 1 in the VR beta build too (`SKYO_VR_SMOOTH_OUTSIDE=0` or `-NoSmoothOutside` = off; Shift + F6 toggles). The start log says which (`[skyo-vr] effective settings`, `[skyo-smooth] live toggle`). Flat is unchanged.

# Flat-screen mode (SKYO_FLAT=1)

One camera, our Vulkan renderer in the window, no headset, no OpenXR. Built from `FLAT_WINDOW.md` (why our swapchain is the only thing that presents) and `FLAT_RENDERER.md` (the widescreen picture to compare with). The VR build is unchanged when `SKYO_FLAT` is unset.

## skyo_flat2: the flat build merged with main (f1b9cb5), 2026-12-16

One source for VR and flat: `flat` now contains `main` (HUD2, new sea, birds, see-through blending, rain, smooth motion code). Game name `skyo_flat2` (exe `build\native-skyo_flat2\ps2run.exe` in the runtime copy `build\wt_flat_pnr`, game folder `games\skyo_flat2`); `skyo_flat` (run flat01) was not touched. The launcher takes `-Build skyo_flat2` (default stays `skyo_flat`). Test files and pictures: `build\flat2\` (not in git; the pictures show game art).
Compile flag `SKYO_FLAT2_BUILD` (1 only for the game name `skyo_flat2`; `tools\build_skyo_flat.sh` writes `src\vr\vr_build_flags.h`, which is not in git) decides the defaults. With `SKYO_FLAT` unset the VR path is the main build's.

| Switch | Default in skyo_flat2 | Other builds | Meaning |
|---|---|---|---|
| `SKYO_FLAT_HUD2` | 1 | not applied | 0 = none of the three HUD defaults below |
| `SKYO_VR_HUD_CLIP` | 1 | 0 | each flight HUD prim is cut at its own GS scissor (no stray orange pieces) |
| `SKYO_VR_HUD_MISSION` | 1 | 0 | tiles `mission` (TIME LIMIT, AUTO PILOT!, REFUELING!, weights), `checkpoint`, `other` (the old "remainder": what no tile owns), the trick-letter group |
| `SKYO_VR_HUD_PANEL_SCALE` | 2 | 1 | HUD pictures at 2560x1792 with mips |
| `SKYO_FLAT_PIC` | 1 | not applied | 0 = none of the four picture defaults below |
| `SKYO_VR_SEA` | 1 | 0 | new sea (needs the far land) |
| `SKYO_VR_FLAT_KEEP_3D` | 1 | 0 | birds |
| `SKYO_VR_RAIN` | 1 | 0 | rain ribbons |
| `SKYO_VR_GAMMA_BLEND` | 1 | 0 | see-through blending in gamma space (fixed at start) |
| `SKYO_FLAT_HOLD_FIX` | 1 | 1 (flat code only) | pause / results flicker fix (below); 0 = the old roll-back |
A variable that is set (even to 0) wins. Live: Home = birds + rain + new sea together, End = new sea alone (keys work in flat; gamepad L3 + D-pad down too). The log shows each: `[skyo-flat] effective settings ... (default flat2)`, `[skyo-hud] HUD2: ...`, `[skyo-vr] GAMMA_BLEND path: FLAT ...`, `[skyo-pic] ...`, `[skyo-sea] NEW SEA ON`, `[skyo-vr] RAIN ON`, `[skyo-vr] FLAT_KEEP_3D ON`.
Smooth motion is not part of skyo_flat2 (`SKYO_VR_SMOOTH` stays 0); it is in skyo_flat3 (below).

**HUD in flat.** The tile code of VR is used as it is; flat draws each tile picture on the 4:3 box (left / right third pinned to the safe width, as before). Taken over: the GS scissor per prim, the one-owner routing (`other` is the remainder; a prim is in ONE picture, so nothing is drawn twice), the checkpoint strips and `Checkpoint! n/ m`, the trick-letter group (in flat it is NOT pinned to an edge: the letters fly over the whole picture, so the group stays where the game drew it on the box), the `mission` / `checkpoint` / `other` tiles only in fields that have prims for them (`[skyo-flat] HUD2 tile 'x' shown for the first time at field N`). Pictures: `build\flat2\sheets\readout_*.png` (forced TIME LIMIT, AUTO PILOT!, the three weight icons; stray orange bar in the old flat picture, none in the new), `checkpoint.png`, `tricks_7322.png`.

**New picture in flat.** Sea, rain and birds are drawn by the same code as VR (mesh builder and `record_eyes`), so only blending needed flat code: the render target is an sRGB image with the mutable-format flag, drawn through a UNORM view (the VR "VIEWS" path), then blitted to the sRGB swapchain (the blit reads it as sRGB, so the bytes arrive unchanged). Pictures: `sheets\rain_A.png`, `checkpoint.png` (sea), `birds_7800.png`.

**The pause / results flicker (cause and fix).** Proved with every present of the replay (`build\flat2\flicker_report.txt`, `hold0_ev*.png` before, `hold1_ev*.png` after, `hold1_pause.png`). The flight flag is known about 2 fields late, so the last 2 flight meshes already carry the first fields of the game's overlay (CONTINUE / RETRY / EXIT, Game Over, NEXT / REPLAY): they are shown, so the overlay appears. When the gate decides to leave (4 non-flight fields later) the old code swapped the held picture for an older mesh without the overlay (the "roll-back", added so that a ghost of the pause map would not show), for 4 to 9 pictures: the overlay disappears. Then PNR's own picture arrives with the overlay: it returns. The roll-back is the cause. Fix: keep the newest flight mesh until PNR's picture is complete (`SKYO_FLAT_HOLD_FIX=1`, log `flight ended: holding the newest flight mesh`); the faint first fields of the overlay are the game's own fade-in. `SKYO_FLAT_HOLD_FIX=0` = the old roll-back (and `SKYO_FLAT_ROLLBACK` is only looked at then). Result in all 3 hand-overs of the replay (Game Over, pause, Mission Clear results): before, the menu showed, went for 4 to 5 pictures, returned; after, it shows and stays (0 off-after-on).

## What is on the screen

- Flight (flight flag known and true for 6 fields in a row, textures loaded): OUR picture. One camera with the game's own view (no head, no seat, no pull-back, no near-plane change), vertical angle as the original (55.8 deg), horizontal angle from the window's aspect (16:9 86 deg, 21:9 103 deg, 32:9 124 deg). The mesh is the same one VR uses (far land, far objects, sea and sky as in VR; same fog choices).
- Everything else (menus, movies, loading, briefing, hangar, pause, results): PNR's own finished picture, taken by the asynchronous CPU copy (`display_async`, 3 buffers, never waits) and letterboxed at 4:3. PNR has no window surface in this mode (`g_gpu_present=false`).
- Hand-over: `flat::Gate` (`src/vr/vr_flat.h`) decides by field number. The GS emulation is asked once per field (`skyo_flat_skip3d`) whether to skip its own 3D; the answer is recorded per field. The skip is on only after 3 of our pictures have been shown (warm-up), so the hangar, briefing and pause keep their 3D. On leaving flight the skip is released at once and OUR last picture stays up until a PNR picture arrives that was drawn entirely after the release (tag at least 3 fields later, and no skipped field in the 3 it shows). No flash, black or stale frame is shown at either switch.

## Settings (one object: `flat::Settings`, `src/vr/vr_flat.h`)

| Variable | Default | Meaning |
|---|---|---|
| `SKYO_FLAT` | off | 1 = flat mode |
| `SKYO_FLAT_W`, `_H` | 1600, 900 | window size at start (resizable live, F11 = borderless, any aspect) |
| `SKYO_FLAT_FOV` | 1.0 | multiplier of the view's half-angle tangents |
| `SKYO_FLAT_SCALE` | 1.0 | render size / window size |
| `SKYO_FLAT_MSAA` | 8 | 1, 2, 4, 8 (device's best not above it) |
| `SKYO_FLAT_ANISO` | 16 | 0 or 1 = off |
| `SKYO_FLAT_VSYNC` | 1 | 1 = FIFO; 0 = mailbox/immediate |
| `SKYO_FLAT_LIMIT` | 0 | limiter in Hz when vsync is 0 (high-resolution timer plus spin) |
| `SKYO_FLAT_HUD_SCALE` | 1.0 | HUD size relative to the window height |
| `SKYO_FLAT_HUD_SAFE` | 16:9 | the widest picture the side gauges spread over (`21:9`, a number, 0 = window edge) |
| `SKYO_FLAT_CULL_MARGIN` | 10 (skyo_flat4b: 25; `SKYO_FLAT_CULL_MARGIN_V` top / bottom 35) | degrees added to the game's own culling beyond the view (cut back so half angle + margin stays under 76 deg, which only matters beyond 32:9); the game's culling at 4 deg showed a clipped smoke plume at the edge of a 32:9 picture, 12 did not |
| `SKYO_FLAT_VALIDATE` | 0 | Vulkan validation layer, errors counted |
| `SKYO_FLAT_ENTER`, `_LEAVE`, `_WARM`, `_MARGIN` | 6, 4, 3, 3 | gate debounce |
| `SKYO_FLAT_GATE_LOG` | 1 | one log line per hand-over |
| `SKYO_FLAT_REMAINDER`, `_ROLLBACK` | 1 | the remainder layer, the clean-picture roll-back (the roll-back only with `SKYO_FLAT_HOLD_FIX=0`) |
| `SKYO_FLAT_HOLD_FIX`, `_HUD2`, `_PIC` | 1 | see the skyo_flat2 section (the last two only in the skyo_flat2 build) |

Test-only: `PS2_TEST_WINDOW="<ms>:size:<w>x<h>,<ms>:full,..."` (SDL window actions on the window thread, logged as `[test-window]`), `SKYO_FLAT_TEST_SURFACELOSS=<present>,...` (drops and rebuilds the surface and swapchain on purpose), `SKYO_FLAT_DUMP_RING=0`, `SKYO_FLAT_TRACE=<file>` (a 64x36 thumbnail brightness per presented frame), `SKYO_FLAT_DUMP=<dir>` with `_DUMP_FIELDS=a,b` / `_DUMP_EVERY=n` / `_DUMP_GS=a-b[,c-d]` (every present while the GS field is in the range: the consecutive pictures around a hand-over) (full pictures, and 3 either side of each hand-over; slows the run).

In flat mode these VR defaults are replaced (each can still be set by its variable): SHOW_PLANE, HIDE_PILOT, SEAT_TABLE, SEAT_Z, SEAT_Y, GAME_NEAR, PULLBACK, STICK_CAM, SCALE_LIVE = 0, SCALE = 1, VIEW_LOCK, DASH, VSTICK, HIDE_PARTS, COCKPIT = 0. `XR_RUNTIME_JSON` is not set. Far land, far objects, fog, sky band, unlock-planes, HOTAS defaults stay as in VR. The `[skyo-flat] effective settings` line prints what applies.

## HUD

The 640x448 picture's gauges are the existing per-gauge tiles. The HUD box is 4:3, as tall as the window times `SKYO_FLAT_HUD_SCALE`. Tiles whose centre is in the left 1/3 of the box are placed against the left edge of the safe width, right-third tiles against the right edge, the others stay on the box (never stretched). A full-screen 2D layer in flight is the whole panel in the box.

## Files

`src/vr/vr_flat.h` (settings, camera maths, letterbox, HUD placement, gate, skip history, picture mailbox; no Vulkan), `src/vr/vr_flat_render.inc` (included inside `Renderer`: swapchain, targets, HUD, loop), edits in `vr_render.cpp`, `vr_bridge.cpp/.h`, `vr_internal.h`; PNR side `tools/pnr_patches/skyo_flat.patch` (on top of `skyo_trial_and_tap.patch`); build `tools/build_skyo_flat.sh`; launcher `tools/play_skyo_flat.ps1`; unit checks `tools/flat_test.cpp`.

## Known differences from the original picture and gaps

- The F1 quick menu is not drawn (no PNR surface; its pixels exist but have nowhere to go). F2 look and the blit filter of PNR's own picture are not applied to the async-copy picture.
- Mission markers, rings, arrows, mission text and new warnings that lie in no gauge tile: drawn as the "remainder" (HUD_LAYOUT.md): one extra tile picture holding the HUD prims that no gauge owns (owner 255), drawn as a whole panel in the 4:3 box, so each item sits at its original place relative to the 3D picture and no gauge is drawn twice. Checked: with the points tile switched off (`SKYO_VR_ACRO_TILE=0`) the points counter appears at its box position; with the default tiles the picture is pixel-identical with the remainder on and off. `SKYO_FLAT_REMAINDER=0` turns it off. The VR build has the same gap (its sphere HUD draws tiles only and has no remainder element).
- Far-land textures may still be streaming when flight starts.
- The game's near plane is set as in VR (`SKYO_VR_GAME_NEAR=0.1`). With the stock near plane the game's fog byte of the cloud layer was not corrected and the sky showed bright white clouds and a white horizon; with 0.1 the sky is soft like PNR's and VR's. Views other than the default chase view were not run.
- When flight ends (pause, game over, results) the picture held until PNR's own is complete is the newest flight mesh (skyo_flat2, `SKYO_FLAT_HOLD_FIX=1`): the overlay shows once and stays. skyo_flat (and `SKYO_FLAT_HOLD_FIX=0`) hold a mesh from 4 fields before the first non-flight one, which made the overlay flicker (see above). The jump to PNR's 4:3 picture, and with it the game's fade, remains; the overlay's buttons move from the pinned HUD places to the 4:3 box at that moment.
- Known faults not touched: light plane shadow, motion above 60 fields/s (a 144 Hz window repeats each field), smooth motion in outside views. In skyo_flat2 birds, sea and rain come from the new picture work; in skyo_flat they are as before.
- If the flat renderer fails to start, PNR's own picture (with its own 3D) is shown through SDL, and the log says so.

## Build and run

skyo_flat2 (the runtime copy is `build\wt_flat_pnr`; it already has both patches, checked: `git apply` of `skyo_trial_and_tap.patch` then `skyo_flat.patch` on a clean clone of b33a00b gives the same files, line endings aside):

```powershell
$env:SKYO_FLAT_PNR = "F:\Sky Odyssey\build\wt_flat_pnr"; $env:SKYO_FLAT_GAME = "skyo_flat2"; $env:SKYO_FLAT_SEED = "games/skyo_flat"
& "C:\Program Files\Git\usr\bin\bash.exe" "F:\Sky Odyssey\build\wt_flat\tools\build_skyo_flat.sh"
powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\build\wt_flat\tools\play_skyo_flat.ps1" flat02 -Build skyo_flat2
```

The general build, as before:

The runtime needs `tools/pnr_patches/skyo_trial_and_tap.patch` and then `tools/pnr_patches/skyo_flat.patch` applied (the second one on top of the first; it adds the asynchronous-picture tag, the per-field skip answer, the window handle hand-over and "no PNR surface" in flat mode; without `SKYO_FLAT` it changes nothing). The build script takes the runtime tree from `SKYO_FLAT_PNR` (default `external\ps2-native-recomp`). The game folder is `skyo_flat`, so `native-skyo_vr` and the others are never touched.

```powershell
# build (Git Bash through PowerShell; about 3 minutes)
& "C:\Program Files\Git\usr\bin\bash.exe" "F:\Sky Odyssey\tools\build_skyo_flat.sh"
# check what would start, then play (F11 = borderless full screen, drag the edge to resize)
powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\tools\play_skyo_flat.ps1" -CheckOnly
powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\tools\play_skyo_flat.ps1"
# optional: -Width 2560 -Height 1080 (default 2560 x 1440 or the monitor's work area if smaller), -Fullscreen, -Run name
```

Logs go to `build\flat_owner\<run>`. Lines to look for in `stderr.txt`: `[skyo-flat] flat mode on`, `swapchain ... present mode FIFO (vsync)`, `camera: vertical half angle 27.90 deg ... horizontal half angle ...`, `hand-over PNR -> OURS (flight)`, `hand-over leaving flight`, `hand-over OURS -> PNR`, and every 5 s `pacing: ...`.

## Checks done (build\flat\, test only, not committed)

`tools\flat_test.cpp` (camera angles, letterbox, HUD placement, gate with a 3-field flicker, skip history, mailbox threads) passes. Replays of an owner recording, hidden window, muted: flight pictures at 16:9, 21:9, 32:9 against PNR's own picture of the same field (same terrain, plane and trees at the same places); menu to flight to pause to flight to game over with three pictures either side of every hand-over (no flash, black or stale frame); Vulkan validation layer: 0 messages over 12000 fields; limiter 60 Hz: 60.0 presents/s, p99 interval 18.6 ms; with `SKYO_FLAT` unset the VR path's field 8400 pictures are byte-identical to the main build's.

## Checks for skyo_flat2 (2026-12-16; hidden-window replays of copies of recordings, `build\flat2\`, scripts there; not in git)
- Merge: `git merge f1b9cb5`, 2 conflicts (`vr_bridge.cpp` defaults table and constructor, `vr_render.cpp` tile pictures) resolved by keeping both sides. Runtime patches: on a clean clone of b33a00b, `skyo_trial_and_tap.patch` then `skyo_flat.patch` apply with `git apply --check`, and the files equal those of `build\wt_flat_pnr` (line endings aside). The patches were not changed.
- VR path (SKYO_FLAT unset, smooth, birds, blending, rain, sea, HUD clip, mission tiles, panel scale all 0 / 1), field 8400 of the 13 Dec recording: `panel` and `panelA` byte-identical to `build\main_build\out\main_none\dump` and to `build\hud2\out\t_none2`; `eyes` byte-identical to main_none, and within 4/255 (53,678 px, the known run-to-run variation) of t_none2.
- Flat, every new switch off (`SKYO_FLAT_HUD2=0 SKYO_FLAT_PIC=0 SKYO_FLAT_HOLD_FIX=0`) against the old skyo_flat exe: 36 flight pictures (16:9 and 21:9; fields 5000, 5318, 5380, 13092 of the 15:09 recording, 7324 / 7440 / 7800 of the 13 Dec one, 4800 / 4820 / 5000 with three forced readouts, 7322 / 7330 tricks) byte-identical (max difference 0).
- Contact sheets, original / flat before / flat after, 16:9 and 21:9: `build\flat2\sheets\*.png` (flight, checkpoint, forced readouts, tricks, rain, sea, birds, pause, Game Over, results). The "original" frame is the game run with SKYO_VR=0, which does not follow exactly the same timeline as the replay (other altitude, points): it is a reference for the look and the places of the HUD only.
- Flicker: `flicker_report.txt` (one letter per present, before / after) and `hold0_ev1..3.png`, `hold1_ev1..3.png`, `hold1_pause.png`.
- Validation layers, whole 15:09 mission (18,900 frames, aircraft select to results menus, 6 hand-overs, checkpoints, tricks, pause, Game Over, Mission Clear), 1280x720, defaults of skyo_flat2: exit 3 (end of the recording), 0 validation messages, layer loaded (loader log).
- Frame time, 2560x1440, MSAA 8x, vsync off (the cost, not the cap), recording 15:09 to field 13300, 34 five-second windows of pure flight each, two pairs in one session: old skyo_flat 2.25 ms mean (p99 3.50 ms, 447 presents/s); skyo_flat2 2.40 ms (p99 3.78 ms, 417 presents/s) both times: +0.15 ms (+7 %) for the 2x HUD pictures, the new sea, the rain and the gamma blending together (`timing_result.txt`).
- Not checked: a visible window, a real display at 144 Hz, the live keys in the flat window (only the code path of the VR build's scripted test, which is the same function), Alt-Tab, controllers, sound, other aircraft and missions, a free flight's pause screen, the dusk sea and night (recording 15:09 and 13 Dec are daylight), L3 chord on a pad, the checkpoint / readouts in natural play (the readouts are forced).


## skyo_flat3: smooth motion above 60 pictures a second, outside views included (2026-12-16)
Game name `skyo_flat3` (flag `SKYO_FLAT3_BUILD`): skyo_flat2's defaults plus `SKYO_VR_SMOOTH=1`, `SKYO_VR_SMOOTH_OUTSIDE=1`, `SKYO_VR_SMOOTH_ADAPT=1`; `SKYO_FLAT_SMOOTH=0` turns the three off. F6 cycles the mode live, Shift + F6 toggles the outside views. First person uses the old method, the chase and other outside views move world and aircraft separately. Design, switches, numbers, limits and what was not checked: `SMOOTH_OUTSIDE.md`. The flat picture with the switches off equals skyo_flat2 (field-exact on the recording without rain); VR with `SKYO_FLAT` unset equals main at field 8400.

## skyo_flat4 (2026-12-16): HUD at the window edges, right-stick camera, day/night clock

Build: `$env:SKYO_FLAT_PNR="F:\Sky Odyssey\build\wt_flat_pnr"; $env:SKYO_FLAT_GAME="skyo_flat4"; $env:SKYO_FLAT_SEED="games/skyo_flat"; & "C:\Program Files\Git\bin\bash.exe" "F:\Sky Odyssey\build\wt_flat_ctl\tools\build_skyo_flat.sh"`
Run: `powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\build\wt_flat_ctl\tools\play_skyo_flat.ps1" flat04 -Build skyo_flat4`

### HUD at the edges (`SKYO_FLAT_HUD_EDGE`, default 1 in flat4; 0 = skyo_flat3 placement)
Left group (compass+points, throttle+bar) and right group (clock+icon+ALT+tape, speed) are pinned to the window edge with the margin the game has from its 4:3 picture edge; centre items (warnings, mission readouts, checkpoint, banners, trick text) stay on the 4:3 box. A pop-up (LOW ALT! + numbers) is placed as one group, chosen when it appears (log line `HUD pop-up appears ...`). `SKYO_FLAT_HUD_SAFE` still limits the width (`16:9`, `21:9`, a number; default 0 = window edge when HUD_EDGE=1).

### Right-stick camera (`SKYO_FLAT_STICK`, default on; `0` off; `vr` = exactly the VR mapping)
Outside views: left/right = orbit round the aircraft (the aircraft stays in the middle of the picture), up/down = camera up/down (limit 75 deg, game's ground clamp), L3 held + up/down = distance (x0.4..x4), R3 = back to the game's own view. The offset stays where left. First person: stick looks round (110 deg yaw, 65 deg pitch), returns to straight ahead when released, R3 = at once. HOTAS hat and keys I/J/K/L feed the same stick. Variables: `SKYO_FLAT_STICK_INVERT_X/_Y`, `_SPEED`, `_ORBIT_DEG_S`, `_ELEV_DEG_S`, `_ELEV_MAX`, `_DIST_RATE`, `_DIST_MIN/_MAX`, `_LOOK_YAW/_PITCH/_TAU/_RATE`, `_DEADZONE`, `_CURVE`, `_SMOOTH`. Test scripts: `SKYO_VR_STICK_TEST`, `SKYO_VR_STICK_TEST_R3`, `SKYO_VR_STICK_TEST_NOPAD=1` (ignore the recording's own stick).

#### Stick camera and the ground (skyo_flat4b; `SKYO_FLAT_STICK_GROUND`, `SKYO_FLAT_STICK_SEA`, `SKYO_FLAT_STICK_SLIDE_DEG`; each on wherever the flat stick mapping is on, `0` = the skyo_flat4 behaviour)
**Fault 21 (mode 0 on the runway, lowered and far: only tarmac, as if looking down).** Cause (logged, `SKYO_FLAT_STICK_DBG=1`): the runway is on a plateau 40 m above sea level (world y -40). The old clamp asked the game's terrain functions (0x168490 / 0x169090) about the *final eye*. Lowered to about -73 deg at x3.7 the unclamped eye is 40 m under the runway, and from there the functions answer with the next surface down, the sea at y 0. The eye was then "clamped" to 1.5 m above y 0 = 40 m under the runway (field 3171 to 3172: eye 0.5 -> 40.5 m under the aircraft in one field, clear 1.500, clamped 1), the target stayed turned by -73 deg, and the picture showed the tarmac from underneath. Field 3200: view matrix row 1 = (0 -0.963 -0.271). Not the elevation turn of the target (that was already right for the unclamped eye) and not the distance.
Fix (all behind `SKYO_FLAT_STICK_GROUND`): (1) the surface is searched from above: from the aircraft's / game eye's height in 2 m steps (up if already under a hill) until the first point below the terrain, then 0x169090 there; (2) the offset elevation does not wind up under the ground: the elevation at which the eye on its arc touches the ground is found (bisection, 9 steps) and the wanted elevation goes at most `SKYO_FLAT_STICK_SLIDE_DEG` (30) below it, so the eye slides along the ground, 1.5 m above it, nearer to the aircraft, and raising the stick works at once; (3) after the clamp the game's target (the aircraft, in mode 0 the look-ahead point) is turned about the aircraft by the elevation the *clamped* eye really has, so the camera looks up at the aircraft; (4) nearer than the game's own camera the aim point keeps its visual angle (the game's modes 1 and 3 aim 3 m above the aircraft: at x0.4 the aircraft dropped out of the bottom of the picture, also in skyo_flat4). After the fix, field 3200: eye 37.6 m behind, 0.49 m under the aircraft (1.5 m above ground), view row 2 = (0 -0.013 -1.000), the aircraft in the picture.
**Sea (`SKYO_FLAT_STICK_SEA`):** the eye stays 1.8 m above world y 0 (the new sea's plane is up to 0.3 m above it, docs\NEW_SEA.md; 1.5 m above the plane), except where the aircraft itself is lower (then not lower than the aircraft). Applies to modes 0, 1 and 3 whenever an offset is active.
Test aids: `SKYO_FLAT_STICK_DBG=1` (per build: the game's and our eye / target relative to the aircraft, the view matrix drawn, the aircraft's height above ground), `SKYO_FLAT_STICK_STATE=1` (the aircraft position at each build). Only VR and first person: not touched (mode 2 and the VR mapping keep the old code).
Checks (hidden replays, 2026-12-16, pictures `build\flat4\pics\ground_a_m0/m1/m3.png` runway + low land, `ground_sea.png` low over the sea, `ground_o_m3_flat4.png` = skyo_flat4 for comparison): flight state (aircraft position at 3211 camera builds, runway to sea) identical with and without the scripted stick; no stick = byte-identical pictures to skyo_flat4 at fields 3100 / 3700 / 4150; slow lowering (3101-3500, three modes): the largest step of our eye in a field where the game's own eye is steady is 0.97 m (mode 0, = the game's 0.3 m x 3.7), none at the clamp.

#### Wedge of sea in the runway at speed (fault 22, skyo_flat4b; `SKYO_FLAT_CULL_MARGIN` 25 and `SKYO_FLAT_CULL_MARGIN_V` 35 in skyo_flat4b; skyo_flat4 values = `SKYO_FLAT_CULL_MARGIN=10 SKYO_FLAT_CULL_MARGIN_V=-1`)
Picture: `build\sun1\pale_bisect.png`, field 4350 of run_2026-12-16_09-05-53 (169 kt, 2 m above the runway). Bisect on skyo_flat4b, same field, 960x540 (`build\flat4\pics\ground_pale_bisect.png`): FARLAND=0 complete; FARSEA=0 wedge (pale, our new sea); SEA=0 wedge (dark: the far sea); SEA=0 and FARSEA=0 both off: the wedge is the game's own dark sea (`ground_pale_noseas.png`), so the runway is really missing there and the sea planes only show it; **SKYO_FLAT_STICK=0 (the game's own camera) has it too: not the stick camera**; **SKYO_FLAT_SMOOTH=0 complete** (`ground_pale_smooth0.png`); `SKYO_FLAT_CULL_MARGIN=40` complete; `SKYO_VR_GAMEFOV_DEG=106.5,150` (vertical clip total 150) leaves only a corner (`ground_pale_vfov150.png`).
Cause: the smoothed picture (the world at the display time, camera behind the newest field's by the margin, ~87 m/s x 50 ms = a few metres at 169 kt) looks at ground that the game's clip frustum of that field (screen + 10 deg) had thrown away: the strip of runway 4 to 8 m ahead of a camera 2.3 m up is below the bottom clip plane of the older camera, with a diagonal edge where the left plane cuts in. Our new sea or the far sea (both at y 0, the runway is 40 m above) and the game's own sea show through the gap. Hypotheses (a) and (b) of the brief are ruled out (the stick camera is not involved, the sea is under the runway and correctly hidden elsewhere); (c) is right in this form: near land missing from the field's mesh and made visible by the shift; FARLAND=0 looks complete because that build does not draw the host sea planes and does not run the smoothing in outside views (`outside_cls` needs the far-land camera data), not because of different land.
Fix: the margin (each side of the picture, degrees added to the game's clip) is 25 at the sides and 35 at the top and bottom in skyo_flat4b (kept under the GS cap: half angle + margin <= 76, so a 32:9 window gets less at the sides). With 20 / 30 a sliver is left in the bottom-left corner at field 4350; 25 / 35 is clean at fields 4335 and 4350. New `SKYO_FLAT_CULL_MARGIN_V` (separate top / bottom margin, `-1` = as the sides; `SKYO_VR_GAMEFOV_MARGIN_V_DEG` in `publish_game_fov`, unset in VR = unchanged). The first person view shows the same wedge with the old margins (`ground_pale_firstperson.png`, left old / right new) and is fixed by the same switch. VR (headset) uses its own margin (20 each side, no flat code) and the smoothed camera of its own: not tested whether it shows it; the code path is unchanged.
Checks (hidden replays): the runway (fields 4335 / 4350), low flight over land (4150 / 4230 / 4290), low over the sea and a coast (5950 / 6070 / 6150, `ground_pale_land_sea.png`, old | new: 25 to 1400 of 518400 pixels differ, rain and the flare only, no new hole); all switches off (`SKYO_FLAT_CULL_MARGIN=10 SKYO_FLAT_CULL_MARGIN_V=-1 SKYO_FLAT_STICK_GROUND=0 SKYO_FLAT_STICK_SEA=0`) = byte-identical pictures to skyo_flat4 at fields 3100 / 3700 / 4150. Not measured: the cost of the wider clip (more prims per field) in a long play, other aspect ratios, VR.

### Clock control (`SKYO_CLOCK_CTL`; on only in flat4 flat mode, off elsewhere)
Page Up faster / Page Down slower (stop, 1x, 60x, 600x, 3600x), Insert = +1 hour eased over about 1 s, Delete = back to the mission's own time. Writes only the clock float 0x284324 once per flight field (never the rate or weather words). Nothing is written before the first key. A new mission or retry switches it off. Keys are read only while the flat window has focus. No on-screen text (flat renderer has no text path): log lines `[skyo-clock] ...` only. Test: `SKYO_CLOCK_TEST="field:pu|pd|ins|del,..."`.

### Checks (hidden replays, `build\flat4\`, not in git)
See the report of the builder; pictures in `build\flat4\pics\`.

## skyo_flat5 (2026-12-16): flat4b + sun fix + texture packs + hitch work

Game name `skyo_flat5` (flags `SKYO_FLAT2/3/4_BUILD`, `SKYO_SUN_BUILD`, `SKYO_TEX_BUILD`, `SKYO_HITCH_BUILD`, all written by `tools\build_skyo_flat.sh` for that name only). Branch `flat5` = main + `flat_ctl` (skyo_flat4b) + `texload`. Runtime: `wt_flat_pnr` with `tools\pnr_patches\skyo_hitch.patch` applied on top of the flat patches (it applied unchanged; backups `*.bak_20261216_flat5hitch`; the other flat exes were not rebuilt, md5 before and after identical, `build\flat5\md5_*.txt`).
Run: `powershell -ExecutionPolicy Bypass -File "F:\Sky Odyssey\build\wt_flat5\tools\play_skyo_flat.ps1" flat05 -Build skyo_flat5 -Width 3440 -Height 1440` (saves and data come from the main project folder).

| In it | Switch off | Default |
|---|---|---|
| everything of skyo_flat4b (HUD edges, stick camera and ground / sea clamp, clip margin 25 / 35, clock keys, smooth motion) | `SKYO_FLAT_HUD_EDGE`, `SKYO_FLAT_STICK` (+ `_GROUND`, `_SEA`), `SKYO_FLAT_CULL_MARGIN=10 SKYO_FLAT_CULL_MARGIN_V=-1`, `SKYO_CLOCK_CTL=0`, `SKYO_FLAT_SMOOTH=0` | on |
| sun hidden by land, objects and the horizon; flare size 0.6 | `SKYO_VR_SUN_OCCLUDE=0`, `SKYO_VR_FLARE_SIZE=1` | on |
| texture packs: land and objects `build\texpack\skyo_tex_v4_s70.pack`, HUD `skyo_hud_o3.pack` (path derived from the farland file; a missing pack = original textures and a log line) | `SKYO_VR_TEXPACK=0`, `SKYO_VR_TEXPACK_HUD=0`; **F10 toggles both live** (`SKYO_VR_TEXPACK_KEY`, 0 = no key) | on |
| block timer (`[block]` lines: reads, writes, lock waits over 8 ms, every game frame over 28 ms with the explanation), log writer thread, disc image in memory | `SKYO_BLOCK_LOG=0`, `SKYO_ASYNC_LOG=0`, `SKYO_DISC_RAM=0` | on |
| hold of an empty flight field (below) | `SKYO_FLAT_HOLD_EMPTY=0` | on |

Keys: F10 packs, F6 / Shift+F6 smoothing, Home / End new picture / new sea, Page Up / Page Down / Insert / Delete clock, F11 full screen. Test aids new here: `SKYO_FLAT_TRACE_PRIMS=1` (adds `#mesh field N records R drawn D sky S` lines to the `SKYO_FLAT_TRACE` file).

### Black picture with only the compass (found in `build\flat4\pics\ground_sea.png`, mode 0, field 6070)
Recording 15:09, camera mode forced to 0 (`XP=1 00283FC0 4 0`), stick script `5801-5900:0,1,1;5901-6200:0,1`, 960x540 / 1280x720, smoothing off, `build\flat5\out\{tA,v1..v4,w1,w2,x1..x3,z1}`.
- Not the game's fade or a crash and not a replay transition: the black picture is ONE game field (two presents of ours per field, 2 fields: 6065 and 6067) whose draw list has no 3D at all: 57 and 23 records, 0 world prims, 0 sky prims (the neighbours have about 5100; `w1`, trace of `SKYO_FLAT_TRACE_PRIMS`). Our renderer drew what the game sent.
- It needs the stick camera: stick untouched (`tB`, `tC` with the game's own camera, `y2`) and skyo_flat4 with the same stick (`tD`) have no such field; the stick is at the sea clamp there (our eye 1.8 m above the sea, 60 m under the aircraft, looking up about 72 deg at it: the "aircraft from above" in that picture is its underside against the sky).
- And both new things of 4b: sea clamp off (`SKYO_FLAT_STICK_SEA=0`) still has it, ground clamp off (`v2`) or clip margin back to 10 / -1 (`v4`, `w2`) does not; margin 25 / 25 (`x1`) or 10 / 35 (`x2`) alone does not; eye margin 6 m (`v3`) still has it. The record counts of the margin 10 and 25 / 35 runs are the same (about 5000), so it is not an overflow. The same fields come back in every identical run (deterministic: the game's state), but a debug print that asks the terrain function changes which fields (`tA2`). Root cause inside the game: not found. Probably the game skipping its draw for a field when given that eye.
- Mission time 0.5 s behind (49.53 against 50.03): the same with margin 10 (`y1`: 49.38), absent without the stick (`y2`: 50.03) and in skyo_flat4 mode 3 (`y3`: 50.03). It is built up between fields 5950 and 6066 (already 0.7 s behind at 6066, before the black field) in mode 0 with the stick, so the stick camera in mode 0 makes the game run behind its clock there (mode 1 / 3: no lag). The whitish flash at field 6151 is the checkpoint ring (the "Checkpoint!" tile appears at 50.03 in the modes that are on time) seen from our low eye. Cause of the lag not found.
- Fix (ours, safe net): `SKYO_FLAT_HOLD_EMPTY` (default 1): a flight mesh with 0 world and 0 sky prims, after a mesh with at least 500 prims within 8 fields, is not adopted; the previous picture stays (at most 3 such fields in a row, then it is shown: a real cut). Log `[skyo-flat] hold-empty: ...`. `z1`: both fields held, no dark present left (before: 6 dark presents). With 0 it is as before.

### VR: does the wedge of sea in the runway (fault 22) show? (skyo_next3, VR offscreen, `build\flat5\vr_run.sh`)
Recording 09-05-53, first person forced (`XP=1 00283FC0 4 2`), head fixed: level, 45 deg down, 60 deg left, 60 deg right (-15 pitch), 100x100 deg eyes, fields 4335 / 4350 (pictures `build\flat5\pics\vr_o.png`, `vr_o_4335.png`). No wedge in any of the four poses with the VR defaults (smoothing 1, margin 20) or with smoothing 0. Caveats: the cockpit floor fills the lower picture when looking down, so the 4 to 8 m of runway below the nose is hidden by the aircraft itself; the offscreen replay's smoothing state differs from a headset's (the log shows mode INTERPOLATE, margin 4 ms; o2 and o5 differ in 31k pixels, so it acted). `SKYO_VR_GAMEFOV_MARGIN_DEG=40` is WORSE: the runway ahead is replaced by sea (the runtime caps the clip at the GS range). So no setting is needed or advised; do not raise the margin above 20 to 25.

### Checks (hidden, muted; `build\flat5\`, not in git; recording 15:09 unless said)
- All new switches off (`SKYO_FLAT_HOLD_EMPTY=0 SKYO_VR_TEXPACK=0 SKYO_VR_TEXPACK_HUD=0 SKYO_VR_SUN_OCCLUDE=0 SKYO_VR_FLARE_SIZE=1 SKYO_BLOCK_LOG=0 SKYO_ASYNC_LOG=0 SKYO_DISC_RAM=0 SKYO_FLAT_CULL_MARGIN=10 SKYO_FLAT_CULL_MARGIN_V=-1 SKYO_FLAT_STICK_GROUND=0 SKYO_FLAT_STICK_SEA=0 SKYO_FLAT_SMOOTH=0`), 1280x720: pictures at fields 3100 / 3700 / 4150 byte-identical to skyo_flat4 (`cmp`; `e4`, `e5`).
- Whole mission (18,900 frames, aircraft select to results), `SKYO_FLAT_VALIDATE=1`, defaults: exit 3 (end of the recording), 38,577 presents, 0 validation messages (`val`).
- Owner-like (3440x1440 window, `SKYO_FLAT_VSYNC=0 SKYO_FLAT_LIMIT=144`, whole mission, no `--frames-dir`), skyo_flat4 then skyo_flat5: present interval mean 6.95 / 6.95 ms, median 5 s p99 9.9 / 9.8 ms, worst 5 s p99 14.2 / 12.9; game frames mean 15.95 / 15.91 ms, p99 18.0 / 18.0; frames over 28 ms after start-up: flat4 2 (field 1068 29.8 ms; 18285 709 ms, save card), flat5 2 (13976: 80.6 ms = frame limiter / sound clock 77.5 ms, nothing of ours; 18285: 637 ms = memory card write 636 ms). One present interval of 258 ms near field 8337 (HUD trick pop-up; no block, no pack load at that time; not explained, once in 38,000 presents; flat4 worst 26.5 ms). GPU utilisation mean 36 / 38 %, max 46 / 51 %. Process memory: working set max 821 / 3022 MB (the disc image: +2.2 GB), private max 3214 / 5713 MB. Video memory: the card total is shared with other programs (nvidia-smi, no per-process figure on Windows): over its starting value at most 3.5 / 3.7 GiB; in-process: pack textures resident 255 MB at field 8040, 197 MB in the 09-05 run (budget 3072 MB). `perf_*`, `mon_*.csv`, `perf.py`.
- Start-up: disc image in memory in 0.6 s (3.4 GB/s, warm file cache; a cold cache was not tested: 5.7 s measured earlier), packs opened in 0.3 / 0.6 ms (entries are read when first used: 43 in 43 ms at start, 54 after the first 5 s); no game frame over 28 ms before frame 600, first present window max 18 ms interval (one 87 ms loop in the first window, mesh upload).
- Packs (F10 script), smoothing (F6 script: extrapolate, off, interpolate), new sea (Home / End script) and clock (Insert, Page Up, Delete) toggled in one run, recording 09-05, 1280x720 (`tog`): every scripted toggle logged and took effect, pictures at 11 fields fine (`pics\tog.png`), game ran to the end.
- F10: `postkey.py` posted WM_SYSKEYDOWN / WM_SYSKEYUP VK_F10 to the hidden window of our own run (46 s after start; `f10_post.log`): the run went on, 144 presents/s before and after, frame 7000 reached, exit 4, no menu loop. Hidden window only (no title bar to enter a menu loop in); the key itself is read with GetAsyncKeyState, as F6 / F9 are, so no window message is needed. Not tested with a visible, focused window.
- Pictures at 3440x1440, defaults (packs on): `pics\sun_night.png` (runway at 17:07 with the sun behind the roofline, and at 22:20 night), `pics\pause_results.png` (pause map, game-over menu, results menu, save-replay question, main menu: PNR's own pictures, 4:3 in the middle), `pics\hud_closeup_right.png`; low land flight (field 4335) and sea (field 6000) were looked at and are right, the files were deleted by mistake with the raw dumps. The sunset sun itself is not in view in the picture (behind the roofline).
- Not checked: a visible window, a real 144 Hz display, controllers, sound, other aircraft and missions, a cold disc cache, Alt-Tab, the black field's root cause, a repeat of the 258 ms present.

# Flat-screen mode (SKYO_FLAT=1)

One camera, our Vulkan renderer in the window, no headset, no OpenXR. Built from `FLAT_WINDOW.md` (why our swapchain is the only thing that presents) and `FLAT_RENDERER.md` (the widescreen picture to compare with). The VR build is unchanged when `SKYO_FLAT` is unset.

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
| `SKYO_FLAT_CULL_MARGIN` | 10 | degrees added to the game's own culling beyond the view (cut back so half angle + margin stays under 76 deg, which only matters beyond 32:9); the game's culling at 4 deg showed a clipped smoke plume at the edge of a 32:9 picture, 12 did not |
| `SKYO_FLAT_VALIDATE` | 0 | Vulkan validation layer, errors counted |
| `SKYO_FLAT_ENTER`, `_LEAVE`, `_WARM`, `_MARGIN` | 6, 4, 3, 3 | gate debounce |
| `SKYO_FLAT_GATE_LOG` | 1 | one log line per hand-over |
| `SKYO_FLAT_REMAINDER`, `_ROLLBACK` | 1 | the remainder layer, the clean-picture roll-back |

Test-only: `PS2_TEST_WINDOW="<ms>:size:<w>x<h>,<ms>:full,..."` (SDL window actions on the window thread, logged as `[test-window]`), `SKYO_FLAT_TEST_SURFACELOSS=<present>,...` (drops and rebuilds the surface and swapchain on purpose), `SKYO_FLAT_DUMP_RING=0`, `SKYO_FLAT_TRACE=<file>` (a 64x36 thumbnail brightness per presented frame), `SKYO_FLAT_DUMP=<dir>` with `_DUMP_FIELDS=a,b` / `_DUMP_EVERY=n` (full pictures, and 3 either side of each hand-over; slows the run).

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
- When flight ends (pause, game over, results) the picture held until PNR's own is complete is the flight mesh from 4 fields before the first non-flight one, so the overlay's first ghost never shows (`SKYO_FLAT_ROLLBACK=0` = the newest). The jump to PNR's 4:3 picture, and with it the game's fade, remains.
- Known faults not touched: missing birds, light plane shadow, sea look, motion above 60 fields/s (a 144 Hz window repeats each field).
- If the flat renderer fails to start, PNR's own picture (with its own 3D) is shown through SDL, and the log says so.

## Build and run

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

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
| `SKYO_FLAT_CULL_MARGIN` | 4 | degrees added to the game's own culling beyond the view |
| `SKYO_FLAT_VALIDATE` | 0 | Vulkan validation layer, errors counted |
| `SKYO_FLAT_ENTER`, `_LEAVE`, `_WARM`, `_MARGIN` | 6, 4, 3, 3 | gate debounce |
| `SKYO_FLAT_GATE_LOG` | 1 | one log line per hand-over |

Test-only: `SKYO_FLAT_TRACE=<file>` (a 64x36 thumbnail brightness per presented frame), `SKYO_FLAT_DUMP=<dir>` with `_DUMP_FIELDS=a,b` / `_DUMP_EVERY=n` (full pictures, and 3 either side of each hand-over; slows the run).

In flat mode these VR defaults are replaced (each can still be set by its variable): SHOW_PLANE, HIDE_PILOT, SEAT_TABLE, SEAT_Z, SEAT_Y, GAME_NEAR, PULLBACK, STICK_CAM, SCALE_LIVE = 0, SCALE = 1, VIEW_LOCK, DASH, VSTICK, HIDE_PARTS, COCKPIT = 0. `XR_RUNTIME_JSON` is not set. Far land, far objects, fog, sky band, unlock-planes, HOTAS defaults stay as in VR. The `[skyo-flat] effective settings` line prints what applies.

## HUD

The 640x448 picture's gauges are the existing per-gauge tiles. The HUD box is 4:3, as tall as the window times `SKYO_FLAT_HUD_SCALE`. Tiles whose centre is in the left 1/3 of the box are placed against the left edge of the safe width, right-third tiles against the right edge, the others stay on the box (never stretched). A full-screen 2D layer in flight is the whole panel in the box.

## Files

`src/vr/vr_flat.h` (settings, camera maths, letterbox, HUD placement, gate, skip history, picture mailbox; no Vulkan), `src/vr/vr_flat_render.inc` (included inside `Renderer`: swapchain, targets, HUD, loop), edits in `vr_render.cpp`, `vr_bridge.cpp/.h`, `vr_internal.h`; PNR side `tools/pnr_patches/skyo_flat.patch` (on top of `skyo_trial_and_tap.patch`); build `tools/build_skyo_flat.sh`; launcher `tools/play_skyo_flat.ps1`; unit checks `tools/flat_test.cpp`.

## Known differences from the original picture and gaps

- The F1 quick menu is not drawn (no PNR surface; its pixels exist but have nowhere to go). F2 look and the blit filter of PNR's own picture are not applied to the async-copy picture.
- Target markers and course elements that are not inside a gauge tile are not drawn (as in the VR tiles).
- Far-land textures may still be streaming when flight starts.
- The stock 1 m near plane is back (`GAME_NEAR=0`).
- Known faults not touched: missing birds, light plane shadow, sea look, motion above 60 fields/s (a 144 Hz window repeats each field).
- If the flat renderer fails to start, PNR's own picture (with its own 3D) is shown through SDL, and the log says so.

# Right stick = height, R3 reset, HUD gauges on a sphere (2026-12-12)

Merged build: `external\ps2-native-recomp\build\native-skyo_vr\ps2run.exe`, game dir `games\skyo_vr` (all views + HUD + cockpit + these two changes). `native-skyo_vh` / `native-skyo_vc` untouched; PNR clone and patch untouched. Backups `src\vr\vr_bridge.cpp.bak_20261212_sphere`, `vr_render.cpp.bak_20261212_sphere`. Quick checks only (offscreen replay of run-3 pads, `build\inv_sphere\`); NOT run with the headset.

## Change 1: right stick (`vr_bridge.cpp`)
- Chase views (modes 0, 1, 3): stick left/right = camera height (right = UP; `SKYO_VR_STICK_INVERT_X=1` flips), rate `SKYO_VR_STICK_HEIGHT_RATE` (1.5 game m/s), limit `SKYO_VR_STICK_HEIGHT_MAX` (3 game m, x world size in the eyes). Applied to the eye before the existing ground clamp. Up/down = distance, mode 2 = forward/back: unchanged. `SKYO_VR_STICK_ORBIT=1` = the old orbit.
- R3 click (bit 0x4 of the pad word, as L3 is 0x2): on the press, all modes' distance, height, orbit and forward offsets reset; not while L3 is held; log `view reset at field N`. (Height is per camera mode, like distance.)
- The steer log `o` line got a trailing `h <metres>`.

## Change 2: gauges on a sphere (`vr_render.cpp`)
The panel render is unchanged. In flight the eyes draw 8 tiles (rectangles of the 960 x 672 picture, linear filtering, premultiplied, no depth test by default) as quads on a sphere (radius 1.2 m) around the seat eye point (the frame the panel uses: `HUD_LOCK`), each facing the centre, no roll. Tile size = the same angular size as the panel at its default 1.8 m / 1.8 m (scales with radius). The quad layer is not used while the sphere is shown; menus / pause / non-flight keep the single flat panel (quad layer or eyes as before).
Layout file: `SKYO_VR_HUD_LAYOUT_FILE` (default `skyo_vr_hud.ini` in the working dir); written with defaults if missing, re-read within a second of saving (log `HUD layout RELOADED`). Keys: `radius`, then per gauge `[name]` `on`, `yaw` (+ right), `pitch` (+ up), `scale`.
Gauges: compass, clock, icon, altitude, speed, throttle, messages, warning.
Switches: `SKYO_VR_HUD_LAYOUT=sphere|panel` (default sphere), `SKYO_VR_HUD_SPHERE_DEPTH=1` (depth-test against cockpit / world).

## Checks (O)
- Builds (`build_replay.sh` clean; `build_skyo_vr.sh` exit 0).
- 4300-field replay (72 s of game), three runs: no crash. New switches off (`HUD_LAYOUT=panel`, `STICK_ORBIT=1`) vs the native-skyo_vc exe: 9 of 9 dump files identical. Default (sphere): menu dump identical, the two flight eye dumps differ by design.
- Log: layout loaded and listed; `gauges SHOWN on the sphere (flight)` at field 2954, hidden at 2969 (pause), shown again at 3078.
- Stick test (right stick full right, fields 4020-4100): height 0.025 -> 1.15 m in mode 3 (`h` column = metres moved), orbit mode gives yaw instead; R3 at field 4120 logs `view reset` and the offsets stop.
- Pictures: `docs\sphere_images\eyes_3450_sphere.png`, `stick_height_4095_vs_reset_4150.png`.

## Not checked
Headset; ground clamp with the stick (terrain query is not live offscreen; offset can wind up against the clamp); tile sharpness (panel is still 1280 x 896: if soft, a 2x panel is the next step); message boxes taller than 5 lines.

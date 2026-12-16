# Slice step 1, owner run 2 (SteamVR + Steam Frame, 2026-12-12 15:07): log reading

Owner (fact): saw 3D assets only, no 2D (logos, menus, HUD); depth in flight; no camera steering by head. Both expected for step 1.
Sources: `build\vr_owner\run2\stderr.txt` (byte-identical to `external\ps2-native-recomp\games\skyo_vr\logs\ps2run_2026-12-12_15-07-29.log`),
`build\vr_owner\run2\frames.txt` (7462 frames). Per-second line format: `src\vr\vr_render.cpp:863`.
OBSERVED = log values. INFERRED is marked.

## 1. Runtime and session (OBSERVED)
- `OpenXR runtime: SteamVR/OpenXR 2.19.7`, system "SteamVR/OpenXR : cv", vendor 10462, tracking orientation=1 position=1. 44 extensions, `XR_KHR_vulkan_enable2=1`, `XR_FB_display_refresh_rate=1`.
- Recommended eye 2480x2480 (max 8192), samples 1. Swapchains 2 x 2480x2480, 3 images each, VkFormat 43 (R8G8B8A8_SRGB); offered: 43 50 109 106 97 64 126 124 129 130. MSAA 4x, RTX 4090.
- Refresh rates offered: **[120] only**; current and used 120.0 Hz (none requested).
- IPD 61.8 mm. Left-eye FOV: left -58.9, right +50.5, down -60.0, up +49.4 deg (about 109 x 109 deg).
- Session states 1..5 (FOCUSED). One recentre, at start-up during the logo: head (0.02, -0.05, 0.03) m, yaw 48.0 deg. No F9 recentre was logged.

## 2. XR pacing (OBSERVED, 124 per-second lines, t=1..125 s)
- xr fps 120.0 almost every second; total ~14,830 frames in 124 s. frame ms mean 8.33, p95 8.44-8.55.
- xrWaitFrame time 0.01 ms mean (always); record CPU 0.09-0.20 ms mean, max 3.06 ms; fence 0.00.
- Seconds with one long frame (max 16.5-16.9 ms = one missed display period): 13 of 124 overall, 7 of 83 in flight (t=50, 65, 72, 86, 105, 114, 115). t=1: max 62.3 ms (start-up).
- No dropped-frame / late counters exist in the log beyond these maxima; unbuilt-drops 0 every second.

## 3. Fields and mesh age (OBSERVED)
- Flight (INFERRED from `SO.MPD`, `GAGE.AIM` loads then 4000-6500 3D prims/field): field ~2447 / t=41 s to the end (t=125 s), ~83 s. A `BRIEFING.DAT` load at ~field 2150 suggests a mission, not free flight (INFERRED).
- In flight: fields/s 59.0-60.5 (mean ~60), meshes/s = fields/s, mesh age in fields mean 0.0-0.2 (run mean 0.014), max 1 in 18 of 83 s, otherwise 0.
- Outside flight: t=16-18 s fields/s 28.8 / 0.0 / 26.0 (load), age max 17 at t=18.
- First-person mode 2: **not logged** (no camera-mode line exists).

## 4. Content (OBSERVED, flight t=42-125 s)
- Records/field mean ~4976 (range ~2000-6800); 3D drawn mean 4752 (1974-6542); sky prims mean 104 (0-230).
- Draws (world+sky) mean 246, range 9+1 .. 403+89.
- Skipped per field: path!=1 174-269 (HUD), non-triangle 0 except 28 at field 3593, flat 0-132 (fields 5100-6063), FST 0, bad Q 0, never 0.
- Textures: 177 on GPU, 165 MB at the end (31 before flight); **missing-texture draws 0 in every second**.
- Unsupported: only `CLAMP region mode WMS=2 WMT=2`, `2/0`, `0/2` (logged once each). No unsupported blend equation logged.
- Feedback (ALPHA 0x44): 514 prims in field 1220 only (menu); 0 per field in flight.

## 5. Game frame times (OBSERVED, frames.txt)
- Flight frames 2447-7463 (5017): mean 16.688 ms, p95 16.72, p99 16.73; 1 frame >17.5 ms and 1 >25 ms: the last frame (7463, 41.16 ms, exit). 60 fps.
- Before flight (0-2446): mean 16.835, 145 frames >17.5 ms, 1 >25 ms (frame 1132, 26.55 ms, during the OP.PSS movie).
- Tap cost in flight: 2.1-2.7 ms/field mean, p95 <3.1, max 12.3 ms (frame 2728); not visible in frame times.

## 6. Input, errors, end (OBSERVED)
- Pad: "Xbox One Elite 2 Controller" port 1, GUID 0300938d5e040000000b000000007200. **No `Guide button ignored` line**: no Guide press reached the game.
- No error, warning, `failed`, or `world hidden` line. Audio: 0 dry, 0 dropped.
- End: `[ee] halted: window closed`, 7463 frames, 124.8 s. No session-state change (6/7/8) or VR shutdown line after that.

## 7. Judder risk
- OBSERVED: display 120 Hz (only rate offered), game 60 fields/s, age mean ~0 -> each mesh is the newest for ~2 display frames.
- INFERRED: 120/60 = 2:2 cadence, no 1.5x pattern as at 90 Hz. Fields come from PNR's own clock, not locked to the headset; the 18 s with age max 1 show a phase slip.
  Uses per mesh (`mesh_uses_`, vr_render.cpp:841) is not logged, so 1/3-frame repeats cannot be counted from this log.
- 7 single missed display frames in 83 s of flight: occasional hitch, not a steady judder.

## Surprises
- `xrWaitFrame` takes 0.01 ms but frames are still paced at 8.33 ms: the blocking happens elsewhere (xrBeginFrame / swapchain wait / xrEndFrame?). Not measured.
- `world hidden` never fired: the game submits fields (2-517 records) in menus and movies too, so the stale timeout never triggered; menus show the clear colour / an empty mesh.
- OP.PSS movie fields: 172,800 records/field, all `non-triangle` on path 1 (`last mesh field 1079/1131/1183`).
- The recentre happened during the logo with head yaw 48 deg.

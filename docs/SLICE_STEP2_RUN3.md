# Slice step 2, owner run 3 (SteamVR + Steam Frame, 2026-12-12 16:24): log reading

Owner (fact): first person looked great, head movement smooth, no obvious culling; world scale a little small; patch of missing ground under the plane on the runway; poor draw distance at altitude.
Sources: `build\vr_owner\run3\stderr.txt` (930 lines), `frames.txt` (9437 frames), `steer.log` (18704 lines), `stdout.txt` (empty).
Per-second line formats: `src\vr\vr_render.cpp:987-998`; steer.log `v` line: `src\vr\vr_bridge.cpp:157-171`. OBSERVED = log values; INFERRED/GUESS marked.

## Verdict on "steady 120 Hz, 2:1 cadence, steering throughout flight, no clamping, no stall >100 ms": PARTLY
- 120 Hz steady: CONFIRMED. 2:1 cadence: CONFIRMED. No stall >100 ms: CONFIRMED.
- "Steering throughout flight": REFUTED as worded. Steering ran in every mode-2 second (on N/N, stale head 0), but the owner switched views twice (modes 3/0/1 at t=68-70 and t=96-99), where steering is off by design and NOT COVERED is ~80%.
- "No clamping": the yaw and pitch words are not clamped (no clamp exists in the code). The horizontal clip is `H CAPPED` every mode-2 second (77.0 deg half, against ~79.1 wanted), as designed. NOT COVERED stays at 0.00% in every full mode-2 second.

## 1. Head steering (OBSERVED)
- Start line (stderr:47): cave words 0x1F9CC8/0x1F9CCC, clip words 0x26C300/0x26C304 (stock 320/240), mode 2, lead 41.7 ms. `game FOV wanted: 158.3 x 160.3` (stderr:83).
- Camera mode by second: 0 at t=1-56; **2 at t=57-67**; 3 at t=68; 0 at t=69; 1 at t=70; **2 at t=71-95**; 3 at t=96; 0 at t=97-98; 1 at t=99; **2 at t=100-157**. steer.log: mode-2 vblanks 5702 (frames 3362-9437); mode 0 3476, mode 1 149, mode 3 110.
- Words reached in mode 2 (steer.log a, b): yaw -3.118..+2.506 rad = **-178.7..+143.6 deg**; pitch -0.727..+0.753 rad = **-41.7..+43.1 deg**. The per-second max |yaw| of 178.7 deg is at about t=123.
- Clip written in mode 2: always **W 1945.60, H 2589.88** (5702 of 5702 vblanks). Per-second: `game clip 1946 x 2590 px = half-angles 77.0 x 80.1 deg (GS range cap 77.0 x 83.8, H CAPPED)`. fx 450, fy 211.5.
- NOT COVERED: 0.00/0.00/0.00% in every whole mode-2 second. Only in the seconds with mode changes: t=56 73.2%, t=70 4.7%, t=99 62.3%. In modes 0/1/3 it is 74-83%, as designed.
- Head sample age 1.9-3.1 ms while running; stale head 0 until t=154.
- Lead asked 42 ms; runtime horizon measured 34.4-39.0 ms. **write->first draw mean 67-86 ms in flight** (max 89 ms). Offline it was 36 ms.
- Recentre once at start-up (stderr:92, yaw 82.4 deg). No F9 recentre was logged.

## 2. Cadence (OBSERVED)
- Refresh rates offered: [120] only, 120.0 Hz used (stderr:74).
- From the first mode-2 second to t=153 (96 s): xr fps 118.8-120.4, mean 119.90. Cadence histogram: **1:26, 2:5724, 3:28, 8+:0** (99.1% of meshes on 2 frames). Mesh age max 1 field.
- Seconds with one missed ~16.6 ms period: 10 of 96 in mode-2 flight (worst 16.97 ms). Over t=43-153: 11 of 110. Run 2 had 7 of 83.
- Fields/s 59.0-60.6 in flight; unbuilt-drops 0.

## 3. XR call timings (OBSERVED, per-second mean/max)
- **The wait is in xrWaitFrame**: 7.11-7.58 ms mean, max 15.81 ms. Run 2 logged 0.01 ms here, so the build or the measurement has changed (INFERRED).
- xrBeginFrame 0.11-0.14 / max 2.16 ms. locate 0.02-0.03. acquire+wait-image 0.03-0.05 / max 1.96. release 0.02-0.04. **xrEndFrame 0.61-0.72 mean, max 2.73** in flight. At t=1, xrEndFrame max was 53.49 ms (start-up).
- record 0.09-0.30 ms mean; fence 0.00.

## 4. Stalls (OBSERVED)
- Game (frames.txt): frames 2581-9436, n=6856: mean 16.683 ms, p99 16.74, **max 17.66**, 1 frame >17.5 ms, none >25 ms. Frames 3400-9436 max 16.78.
  Before flight: max 28.40 ms (frame 1060, movie). Last frame 9437: 42.46 ms (exit).
- XR: worst frame in flight 16.97 ms. No gap of 100 ms or more anywhere in flight, in either thread.

## Run end (OBSERVED)
- t=153 → `session state 4` then `session state 3` (stderr:850-851; focus lost: headset off or dashboard, GUESS). From t=154 to t=157: xr fps 1.0/0.0, locate/acquire 0, `stale head 60`, head sample age 2982→3983 ms, words held at 86.7/8.0 deg (hold works as designed). The game kept running at 59.9 fields/s.
- `[ee] halted: window closed` (stderr:873). **No `shutdown requested` / `shutdown: threads joined` line**, which SLICE_STEP2 said to expect. No session state 6/7/8.
- Errors and warnings: only `unsupported (logged once): CLAMP region mode` WMS/WMT 2/2, 2/0, 0/2 (stderr:384, 394, 395). Missing-texture draws 0.

## Content, and the three owner issues
- Flight content (t=57-153): 3D prims drawn per field mean 6433 (3151-9466); draws up to 1033+97. Step 1 run 2 had a mean of 4752: about 1.35x, from the wide clip (INFERRED).
- Runway: steer.log positions are almost still from frame ~3060 to ~3720 (movement of 600-850 units per second), then the take-off roll. In mode 2 on the runway (frames 3426-3720), `flat` skips are only 2-5 per field. GUESS: the ground hole is not these dropped prims; the cause is unlogged.
- `flat` skips (prims with Z >= 0xFFFF00, or constant Z and Q, `src\vr\vr_mesh.cpp:130-132`) climb to 300-1033 per field at frames 8422-9024 (late flight). GUESS: this could be near-plane or saturated-Z geometry being dropped. It is worth checking against the draw-distance and ground complaints.
- **Not logged**: altitude (the `v` line has only posx A+0x30 and posz A+0x40, as 64-bit ints), the near plane and Z range, prims by distance, world-scale effect. Scale: `world scale 1.000 m per game unit` (stderr:46) is the only data.

## Gaps and recommended log additions
1. Log the aircraft's height (the Y word next to A+0x30/A+0x40, to be confirmed) and its speed in the `v` line.
2. Per second: the Z/Q range of drawn prims, the count of `flat` skips split into Z>=0xFFFF00 and constant Z/Q, and the far distance of drawn geometry.
3. Log `shutdown requested/joined` on window close (it was missing), plus a per-second count of frames submitted with no layers or not rendered while the session is not FOCUSED.

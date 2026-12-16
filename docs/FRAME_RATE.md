# Frame rate above 60, flat and VR (I-16, 2026-12-15)

O = observed (code, log or dump), I = inferred, G = guess. No game run and no build was made: everything comes from existing dumps and logs.
Scripts and outputs: `build\inv_fps\` (`match.py`, `diag.py`, `attached.py`, `steps.py`, `xref.py`).

## Verdict
The game advances one fixed step per TV field (59.94 a second) and has no delta time. Keep that, and draw in-between pictures in our own renderer.
The camera move between fields can be rebuilt almost exactly from data we already have. Objects need matching, which works for most prims but not for particles.

## 1. What the speed is tied to
- O: every screen's loop ends in 0x1B5050, which calls the wait 0x1CB798 with 0: leave at the next vblank (counter 0x284458, raised by the vblank handler 0x1CB730). 0x1B5050 has 38 call sites (flight loop via 0x1000C0, menus, results). The only other caller of the wait is the display set-up 0x1B4EF8.
- O: the vblank count since the last wait (0x284450) is read only by that wait. The scan of the main program found no read of the COP0 cycle counter and no EE timer address. So a late frame is simply slow motion: no catch-up, no skipped steps.
- O: flight, owner run 42 (`steer.log`): of 7,756 vblank steps above 60 km/h, 7,307 moved the aircraft by one step of speed/60 (ratio at most 1.06, so never a double step).
  The other 449 are two unbroken stretches with the speed value frozen: 73 fields at 0, and the last 376 before exit at 0.03-0.50. Run 28: one such stretch of 811. I: pause, crash or end sequences, not dropped steps. No isolated missed step in either run.
- O: windmills turn 1.000 step per vblank (`ANIM measured`, earlier runs). Speeds are per-step constants (position step x 216 = km/h, throttle +0.5 a step).
- O: run 42 showed 12,979 new pictures in 13,159 refreshes. In-game screens therefore run at 60, not 30.
- I: menus and in-engine cutscenes are at most one step per vblank, by the same wait. NOT checked: the FMV player (`MOVIE\*.PSS`); G: about 30 pictures a second.
- Slowdown on the PC comes from our side: above about 40-45k prims the render thread makes the EE wait (`SMOOTHNESS_VISUALS.md`). A real PS2 would also slow down when a frame runs late (I).

## 2. What the renderer gets per field
- O: GS-space prims (`SkyoVrCamera` + 248-byte records). `vr_mesh.cpp` turns them into metres in the STEERED game camera's view space. No object id, matrix or source address is recorded. Draw order is kept.
- O: per field we also have the view matrix, the steering words, the un-steered view (`view_pre`), the game eye in world metres (`far_eye`, only when the far land is on), and the view lock rotation. This is enough to place a whole field in the world.
- O: the renderer keeps ONE mesh (`g.latest`), stamped with its arrival time, not its field time. Interpolation needs two, plus a smoothed field clock.

## 3. Matching consecutive fields (stock-view tap dumps)
Key = PRIM word + texture + UVs (+ colour if untextured), aligned in draw order. Second pass: equal-length gaps with the same PRIM/texture sequence.
| dump | prims | strict key | + gap pass | not matched | area not matched (at screen edge) |
|---|---|---|---|---|---|
| attract 6418-6422 | 2940 | 77.1 % | 82.2 % | 17.8 % | 26.4 % (24.6) |
| attract 6898-6902 | 3693 | 80.4 % | 94.0 % | 6.0 % | 9.5 % (8.4) |
| attract 6800-6950 | 3819 | 80.5 % | 89.1 % | 10.9 % | 9.5 % (8.2) |
| attract 26000-26150 | 2015 | 89.1 % | 97.1 % | 2.9 % | 4.0 % (3.8) |
| owner replay 2901-3084 (partly a still screen) | 2955 | 93.4 % | 95.1 % | 4.9 % | 11.3 % (10.9) |
- O: the unmatched area is nearly all sea (TBP 0x3480: UVs wobble) and big ground triangles cut at the screen edge. I: both are fixed in the world, so the camera move alone is right for them.
- O: of the strictly matched prims, 83-98.5 % are fixed in the world and 0.5-17 % move by themselves.
- The second pass checks order only, so its pairs can be wrong. Reject a pair whose world move isn't rigid or is above 3 m over two fields.

**Rebuild test**: field f+1 was rebuilt from f and f+2 and compared with the real one, for prims inside the screen that match f+2. Errors in pixels of a 640-wide picture, over TWO fields, so harder than 60 to 120:
| dump | camera only: prims within 0.5 px | camera + objects | typical (p50) error |
|---|---|---|---|
| attract 6418 | 93.7 % | 97.0 % | 0.08 |
| attract 6898 | 97.2 % | 97.3 % | 0.07 |
| attract 6800 | 95.4 % | 95.9 % | 0.07-0.09 |
| attract 26000 | 79.2 % | 81.0 % | 0.08-0.09 |
| owner replay | 99.7 % | 99.7 % | 0.04-0.05 |
The remainder is mostly TBP 0x1A40, the shared upload slot (particles, glitter, effects): pairing by order fails there.

## 4. VR
**Today (O, run 42, 196 s at 120 Hz):** 95.3 % of meshes are shown for 2 display frames, 2.4 % for 1, 2.2 % for 3. The head pose is fresh each display frame; the world stands still, then jumps.

**Even-step test** (`steps.py`): run 42's real first-person camera path, head still, ideal arrival times, aircraft position used as the eye (7,685 fields, including the last 376 of the log, where the aircraft hardly moves). Fixed world points 60 m and 5 km away. Change between consecutive display steps, rms, arcmin (0 = perfectly even):
| rate | today near / far | interpolated | extrapolated |
|---|---|---|---|
| 90 Hz | 52.2 / 16.3 | 3.8 / 0.35 | 4.0 / 0.68 |
| 120 Hz | 63.1 / 20.0 | 2.0 / 0.22 | 2.5 / 0.75 |
| 144 Hz | 56.8 / 18.2 | 1.4 / 0.16 | 2.0 / 0.66 |
90 Hz needs no special case: field time is continuous, so the 1-2-1-2 pattern goes away too.

**Head steering.** Interpolate the UN-steered camera, never the steered one: the steered one contains head motion (p50 0.36 against 0.17 deg per field, O).
Each mesh already has its exact undo rotation (`anchor`, which includes the view lock). For display field-time s and mesh B:
`view = eye_from_world * local_from_mesh * D(s) * anchor_B`, with `D(s) = O(s)^-1 * T(eye_B - eye_s) * O_B`.
O = world orientation of the anchor frame (un-steered view with the lock applied). Orientation by slerp, eye by lerp.
- The head pose stays per display frame, in the same stereo path: one D for both eyes, and no added head latency.
- The sky uses the rotation part of D only. Far land and far objects use the full D.
- Cost: the field shown is about one field older, so the drawn area trails the head more. Raise the steering lead from 2.5 to about 3.5 fields; a 300 deg/s turn uses 5 deg more of the 20 deg margin (calculated).
- **The own aircraft moves WITH the camera.** Moving it by D would make it shake by up to one field of travel (0.57 m at 34 m/s). It must stay out of D. This holds in first person (struts, nose, propeller) and third person.

## 5. Interpolate or extrapolate
| | interpolate (between the last two fields) | extrapolate (ahead of the newest) |
|---|---|---|
| added delay of the world and controls | 16.7 ms at the moment a field arrives, 8.3 ms on average against today, plus 2-8 ms arrival margin (G) | none |
| added head delay (VR) | none | none |
| accuracy | exact at each field | camera miss one field ahead, run 42: p50 0.006, p95 0.076, p99 0.11 deg; p50 1 cm, p95 5 cm |
| artefacts | softer response; spawns one field late | small snap at each field; overshoot on impact, sharp stick moves and cuts; objects overshoot |
Reference: steering write to first draw is already 88 ms (median of the per-second means, run 42).
Recommendation: one switch with both modes, as the matrix code is the same. Interpolation is the default; the owner compares the feel of the controls.
Flat: the same choice. At 240 Hz interpolation shows four even steps per field.

## 6. What can't be interpolated, and the fallback
| item | fallback |
|---|---|
| particles, smoke, splashes, glitter (0x1A40) | newest field, moved by the camera only; they animate at 60 |
| sea | camera only; the UV wobble stays at 60. The host sea can take field time |
| HUD numbers, gauges, 2D | newest field (60); never blend digits |
| propeller, windmills, animated parts | matched: straight line between corners (fast spin shrinks the blades); if a part turns more than about 20 deg a field, newest field only. Host far windmills: angle from field time |
| own aircraft | stays in the camera frame; attitude per object later (third person) |
| camera cuts, view changes, respawns | no blending when the mode or flight flag changes, or the camera moves > 10 deg or > 8 m in a field: show the newest. Run 42 has such jumps (36 deg) |
| spawn / despawn, edge-clipped triangles | newest mesh, camera only |
| pause, menus, FMV | D = identity |

## 7. Routes
- **(a) Raise the simulation rate: rejected.** Two steps per 1/60 s double the speed. Every per-step constant, counter and animation would need halving, with no central one to patch (O: no delta time).
- **(b) Interpolate in our renderer: recommended.** Camera first (the world is right), then own aircraft, then matched objects.
- **(c) Frame generation / reprojection:** works on finished pictures, smears HUD and struts, and also holds a frame back (G on quality; nothing tested). SteamVR motion smoothing has nothing to do here, as we already submit at 120 (I). Not needed while (b) works.

## 8. Windows and pacing (flat)
- O: PNR posts one present per vblank, so its window can't show more than 59.94 new pictures. Modes: Mailbox by default here, or Fifo / Immediate with `PS2_PRESENT_MODE`; `PS2_FRAME_LATENCY` 1-8. Surface offers Mailbox, Fifo, Immediate (run 42), not FifoRelaxed.
- O: the game clock is 59.94 Hz, steered by up to 1 % by the sound queue. `PS2_NO_LIMIT` speeds up the GAME; it is not an "unlocked" display mode. `PS2_PACE=30` slows the game.
- O: our renderer has no window swapchain (OpenXR or offscreen only). High flat rates need one, with its own loop: Fifo = vsync, Mailbox / Immediate = unlocked, plus a limiter for 30/60/120/144/240. The GPU is not the limit (1.3 ms for two 2480x2480 eyes, earlier runs).
- I: VRR works from a flip-model window when the limiter stays just below the screen's maximum. NOT tested. The owner's monitor reports 144 Hz (O), so 240 can't be judged on it.
- 60 on a 60.00 Hz screen: hold mode repeats a field about every 17 s; interpolation hides this. 30 = every second field, or the same clock sampled at 30; the game still runs at 60.

## 9. Steps
1. **VR camera smoothing**, switch `SKYO_VR_SMOOTH=0|1|2` (off, interpolate, extrapolate), off by default, first person only. Keep the camera data of two fields; put D on world, sky, far land, far objects and sea. Keep the cockpit, panels and the own aircraft's prims out of D. Use a field clock (field number x 1/59.94 s, slowly steered to arrival times). Cut rule from section 6. Log mode, field time s, clamps and cuts per second.
   Interpolation must draw the older mesh until the newer one is due, or the newer mesh moved back by D; the second needs no second vertex buffer.
2. Offline proof before the headset (no pass, no headset run):
   a. D(s = B) is the identity, and switch 0 gives byte-identical offscreen pictures.
   b. Log the drawn angle of 3 fixed world points per display frame at 90 and 120 Hz. Step-to-step change should fall from tens of arcmin to a few (section 4).
   c. Fake head sweep: the points' path with the head motion removed is the same as with the head still.
   d. An own-aircraft point moves 0 in the cockpit frame.
3. Third person: own aircraft kept out of D by class, then its attitude interpolated.
4. Matched objects (section 3 key, rigid check, camera-only fallback), on the builder thread.
5. Flat window with swapchain, limiter and the same clock.

## Not checked
- Whether the own aircraft's prims can be separated reliably in first person: none of the dumps used shows it. `attached.py` found almost none, so this is the main risk of step 1.
- Matching with the wide VR clip, `SKYO_FAR` and 25-45k prims; cost of matching at that size (the Python alignment says nothing about C++).
- Real arrival jitter of fields, so the margin in section 5 is a guess. The even-step test used ideal times.
- Windows 7200 and 9150 gave no usable pairs (reason not looked into). Explosions and crowded scenes weren't measured.

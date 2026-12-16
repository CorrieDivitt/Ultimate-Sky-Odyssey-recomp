# Run 17 (mission 2) "more slowdown": what the logs show (logs only)

Logs: `build\vr_owner\run17\` (and `run16\` for comparison). Scratch: `build\inv_lag17\` (`bin.py`, `t.py`, `r17_bins240.txt`, `r17_t.txt`, `r16_t.txt`).

## Findings (first)

1. **No counter in run 17 shows a slowdown.** OBSERVED:
   - EE / emulation pace: frames.txt fields 2642-11605 (mission flight) are 16.67-16.69 ms/field in every 240-field bin, `wait_window_ms` 0.00 in every bin, `wait_sound_ms` 4.6-14.5 (idle time left). Only 6 fields over 20 ms in fields >2600, the worst 29.3 ms at field 2666 (57,332 prims, the mission start) and 34.7 ms at 11605 (window close).
   - Audio: `[audio] stretching: ... 0.02 s of that stretched` over 170.9 s (run 16: 0.41 s over 486 s). The queue never ran dry.
   - `[pace] 11437 new pictures in 11605 refreshes`: the game made a new picture on nearly every field.
   - `interpreted` column = 0 on every field (this counts VU1 interpreter calls only; VU0 is not counted). No VU1 interpreter fallback.
   - Headset: every `[skyo-vr] t=` second from t=4 to t=167 is 118.8-120.3 fps, frame ms mean 8.32-8.41, fields/s and meshes/s 59-60.6, unbuilt-drops 0, mesh age max <=1. Exceptions: t=18 (one 103 ms frame, prims 1343, before flight), t=25 and t=97 (one 16-17 ms frame each). t=168-171 = shutdown (not focused).
2. **Prims per field in run 17 flight**: 7k-37k on the VR count (t=44-47 at 35-37k; most of the mission at 21-26k; frames.txt `shapes` bins up to 32k mean, 37k max). Run 16 flight: mean 31k (410 seconds >15k). So mission 2 was the *lighter* scene. OBSERVED.
3. **Run 16 had more hitches than run 17**: five 103-104 ms headset frames during flight (t=88, 141, 286, 352, 392) against none in run 17's flight. OBSERVED.
4. **The tap still spikes, but nothing waits for it now.** `[skyo-tap] stats` in flight: mean 2.6-7.8 ms/field, p95 16-19 ms, max up to 129 ms (field 5494); the texture part p95 is ~15 ms. Run 16 is the same (p95 18-23, texture p95 ~15). With SKIP_GS3D=1 the render thread has room for these, so the EE never blocks (`wait_window` 0). OBSERVED. Why a 129 ms tap field doesn't show up as an EE or mesh hitch: not checked (GUESS: the render thread is allowed to be 2 presents behind and catches up).
5. **FOG_EDGE cost is negligible**: mesh build at 20-27k prims is 1.83 ms/field in run 17 vs 1.80 in run 16 (0.079 vs 0.074 µs per prim, about +7%). It runs on the builder thread, which is off the critical path. OBSERVED (`build mean` in `t=` lines).
6. Head-steer latency (`write->first draw`) has a mean of 80 ms in run 17 vs 84 ms in run 16: no change. OBSERVED.

## Counters used
- frames.txt `wall_ms` = EE field time; `wait_window_ms` = EE blocked on the render thread; `wait_sound_ms` = idle pacing; `shapes` = all GS prims.
- `[skyo-vr] t=` lines: xr fps/frame ms = headset render loop; fields/s, meshes/s = delivery from the EE; `build mean` = our mesh builder.
- `[skyo-tap] stats` = time inside the tap on the render thread.
- Not logged anywhere: the SteamVR compositor (reprojection / dropped frames on its side) and the game's own simulation speed.

## Conclusion
The "slowdown" in run 17 is NOT emulation, render thread, mesh builder, interpreter, disc or our headset loop: all of them held 60 fields/s and 120 fps. Either the owner saw something our counters don't cover (SteamVR reprojection, or the game itself flying or animating slowly in mission 2), or it was a short event under 1 s. GUESS.

## Cheapest next step
Ask the owner: when in the mission (time from the start / what was on screen), and what it looked like (everything in slow motion with slowed sound, or stutter/judder while the sound stayed normal)? If it was stutter with normal sound: next run, turn on the SteamVR frame-timing overlay (Advanced Frame Timing) to check for compositor reprojection.

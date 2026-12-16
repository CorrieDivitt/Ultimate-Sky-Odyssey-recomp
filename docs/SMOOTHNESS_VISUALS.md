# Hitches, preloading and visual headroom (I4, 2026-12-14; logs + static reading, no new run)

Logs read: `build\vr_owner\run22,24,25,27,28\` (frames.txt, stderr.txt). run24's frames.txt is the 21:19:35 launch (75,385 fields, written to the run24 folder; its stderr.txt is empty).
Per-field tap times: `build\inv_perf\out\obj3G\tap.txt`, `fo_diag\tap.txt` (helper replays, 2026-12-13/14). Scripts: scratchpad `i4\t.py` (VR per-second lines), `f.py`/inline (frames.txt), `tap.py`.

## Findings (first)

### Q1: where the hitches come from
1. **Not our Vulkan side (hypothesis refuted for the headset loop).** OBSERVED:
   - All world pipeline variants are created at start-up (`src\vr\vr_render.cpp:161-164`: blend 0-4 x depth test x depth write, colour write on; far land, HUD, cockpit at 2106-2107, 2283). Only the colour-write-off variants (ZB_ONLY / FRAME mask, `vr_mesh.cpp:200,205,270,509,514`) are made lazily on first use (`pipeline_for`, `vr_render.cpp:729-803`, no `VkPipelineCache`). Their cost is not measured (GUESS: about 1 ms each with the NVIDIA driver's disk cache, once per launch).
   - In flight, the headset loop holds 119-120 fps every second in runs 25 and 28. `record max` stays at 1-3 ms and `fence` at 0. The slow seconds are single 16.7 ms frames (one missed refresh) in about 10% of seconds. They also happen in menus with 7 prims and no new textures (run25 t=32, 33, 42, 54, 63), so they are not tied to effects or uploads (newtex 0 in most of them). This is a separate small judder. The cause is not known (GUESS: compositor / xrWaitFrame).
   - GPU time for the whole eye pass (both eyes, 2480x2480, MSAA 4x) is 0.6-1.3 ms in flight (`[skyo-far] GPU time` lines, run25/run28). The far land takes 0.15-0.44 ms of that.
2. **The real slowdowns are on the PNR/EE side, when prims per field climb to about 45-73k.** OBSERVED in frames.txt:
   - In 30-field windows the EE falls 12-53 ms behind, with `wait_window_ms` (EE blocked on the PNR render/window thread) at about 9-12 ms on every field. Field times then jitter between 15 and 21 ms. Examples: run24 f46067-46230 (44-52k shapes); run25 f30167-30226 (44-47k); run28 f9752-9840 (50-54k) and f11147-11206 (63-73k); run27 f8717-8760 (40-55k); run22 f7352.
   - This is the same mechanism as the mission-1 lag (docs\PERF_TAP.md: the tap costs about 0.25 ms per 1k prims on the render thread, about 8.5 ms at 34k). With SKIP_GS3D the render thread has room up to about 40k prims but not beyond.
   - The sound confirms that the game really ran slow: run28 `[audio] stretching: ... 2.18 s of that stretched`. Run 25 also ran the sound dry once (f5168).
   - Isolated single EE fields of 40-75 ms with wait_window 0 and cpu 0: run24 f12016 (40 ms), f18387 (74.8 ms), f18402 (43.9 ms); run28 f9840 (46 ms, **152,757 shapes in one field**). This is the game/EE side or the OS, not our renderer. Cause not checked (GUESS: a burst of particle prims, or a load).
   - Whether these moments are the owner's boulders/explosions is **U**: the screen was not seen, and replays desync, so the moments can't be replayed.
3. **Correction to LAG_RUN17 finding 4: the tap "spikes" of 50-170 ms in owner logs are mostly a measurement artefact.** With `SKYO_TAP_FAST=1` the clock is read on 1 prim in 16 and multiplied by 16 (PNR `runtime\src\gs\gs.cpp:1521-1522`). A ~1 ms texture decode on a sampled prim is therefore logged as ~16 ms. The texture-ms histogram of flight fields is bimodal: 8598 fields at 0-2 ms, then a cluster at **14-18 ms (259 fields)** and 18-30 ms. There is about 1 decode per field (`decodes mean 1.0`), and the real cost is about 1 ms. OBSERVED (obj3G, fo_diag). The "texture p95 16 ms" in owner logs means the same thing.
4. Disc/IOP: no runtime VU compiles (`[vu] compiled in: 177 VU1, 9 VU0`); no `[fileio]` timing available. Not checked further.

### Q2: preloading / smoothing options (expected gain)
| option | where | expected gain | cost |
|---|---|---|---|
| a. Let the EE run ahead of the PNR render thread by 3-4 presents instead of 2 (switch) | PNR window/EE handoff | absorbs prim bursts of a few seconds; removes most `wait_window` jitter at 45-55k. GUESS: cuts the slowdown episodes above by most. Adds about 1 field of head-steer latency (steer already 80 ms) | small code, PNR |
| b. Make the tap cheaper, or move record build (3.0-3.5 ms at 35k) and snapshot (2.4 ms) to a worker thread | PNR gs.cpp tap | about -5 ms per field at 35k prims, keeps 60 up to about 60k+ prims | medium |
| c. Skip the GS draw of everything VR doesn't need (2D/HUD already come from records) when the mirror isn't watched | PNR | small (3D is already skipped; the remainder isn't measured) | small |
| d. Pre-size the vertex buffer (now 4 MB that doubles with `vkDeviceWaitIdle`, `vr_render.cpp:1100-1106`) to 64 MB | ours | removes 2-4 one-off stalls early in a launch | trivial |
| e. Create the colour-write-off pipelines at start-up, plus a `VkPipelineCache` saved to disk | ours | removes up to about 20 first-use pipeline builds per launch (GUESS ≤ a few ms each) | trivial |
| f. Pre-decode IMAGE.AIM / effect textures into the tap cache | PNR | about nil for hitches: the tap keys textures on GS-memory content, decodes cost ~1 ms real, and VR uploads happen only on first sight (uploads/s 0-18) | not worth it now |
| g. Diagnostic: log the wall-time gap between `skyo_vr_submit_field` calls (max per second) and the count of lazy pipeline creations | ours, behind a switch | makes the "world freezes while the head moves" hitch visible. Today `mesh age` is relative to the newest submitted field, so it cannot show a tap stall | trivial |

### Q3: visuals with the GPU headroom
Today (OBSERVED, run28 stderr + code):
- Eye images are 2 x 2480x2480 = the SteamVR recommended size (`SKYO_VR_RES`, default 1.0, `vr_render.cpp:373-377`; max swapchain 8192).
- MSAA is 4x (`SKYO_VR_MSAA`, default 4; 8x is accepted if the device supports it, `vr_render.cpp:540-544`).
- Mips are on (box-filter blit chain, `SKYO_VR_MIPS=1`), with no LOD bias.
- Anisotropic filtering is 8x, but only on linear-filtered samplers (`vr_render.cpp:579-591`; nearest-filtered textures get no mips or aniso).
- Note: `SKYO_VR_SCALE` is the world size, not the resolution.
- GPU: 0.6-1.3 ms of the 8.33 ms budget at 120 Hz.

Ranked by value/cost (costs are GUESSES that scale from 1.3 ms at today's pixels):
1. **`SKYO_VR_RES=1.4`** (no code; 3472², 1.96x the pixels): about 2-2.6 ms GPU. This is the largest sharpness/shimmer gain. Set SteamVR's per-app resolution to 100% so the two don't stack.
2. **Alpha-to-coverage for alpha-tested foliage/trees** (code; far.frag already alpha-tests <64): it removes the shimmering tree edges that MSAA does not touch. Almost free.
3. **Anisotropic 16x + LOD bias -0.5** (two constants): sharper ground at grazing angles. Almost free.
4. **`SKYO_VR_MSAA=8`** (no code): cleaner geometry edges. GUESS +0.5-1 ms at RES 1.4. Smaller gain than 1.
5. Force linear+mips+aniso on world textures that the game samples with nearest (switch; whether the game uses nearest in flight is not checked).
6. Far land: denser LOD / higher-resolution albedo maps (far pass is 0.15-0.44 ms now; room exists). Medium code work.
7. Sky/sea: a higher-detail sky dome and sea shading. Larger design work; value depends on the owner's view.
8. Offline texture upscaling of decoded textures (by content hash, loaded at start). High work.

## Not checked / caveats
- No helper replay was run: replays desync (PERF_TAP caveat), so the owner's slow moments can't be reproduced, and the deterministic run-15 replay is already characterised.
- The compositor's own frame timing (SteamVR) is not logged.
- Absolute numbers from different runs were not compared against each other; each statement above is within one run.

## Next cheapest test
One owner run that combines: the diagnostic (g), and the owner noting the clock time of a boulder/explosion hitch and whether it looked like "world freezes, head still smooth" or "everything slow + slow sound". Then match it against frames.txt `wait_window_ms` and the shape count.

# I4b: what the PNR render thread spends its time on at 45-65k prims (2026-12-14, replays of run 28, SKYO_VR_SKIP_GS3D=1)

Replays: new helper `build\inv_perf\run28.sh` (run-28 pads + its card snapshot, VR offscreen, SKIP_GS3D=1, HUD sphere, NO_FOG, FARLAND; `SKYO_FAR=12000 SKYO_FAR_VU0=0` passed as in run 28). Outputs `build\inv_perf\out\i4b_base, i4b_far, i4b_prof, i4b_rprof, i4b_sh`.
Instrumentation: a SCRATCH copy of `runtime\src\gs\gs.cpp` (+ `host\profile_win.cpp`) with rdtsc timers per stage (env `SKYO_I4B=<file>`, one line per present) and the built-in sampling profiler pointed at the render thread, linked into a scratch exe (`%TEMP%\claude\s\696428665973\scratchpad\i4b\ps2run.exe`). The clone's sources and `build\native-skyo_vf\ps2run.exe` were not changed. Scripts: scratchpad `i4b\ana.py`, `ana2.py`.

## Findings (first)
1. **Replay path:** the replay reports `[replay] DIFFERENT ... checkpoint at 15`, but it still passes heavy stretches at **f9700-9900 and f11000-11299** (45-65k prims), the same field ranges as the owner's slow stretches. OBSERVED (i4b_sh i4b.txt).
2. **Render thread per field at 45-55k prims (clean run i4b_prof, no other games running; rdtsc, ms):** busy 15.9 of 16.7; gif message processing **15.3**, present path 0.55, other messages ~0.
   - **The tap: 5.7.** That is texture snapshot 2.1, record insert 0.7, field end (copy into `skyo_vr_submit_field`) 0.5, and the rest of the per-prim tap (record build, fb::check, skip test, `skyo_vr_wants_data` call) 2.35.
   - **The non-tap GS work: 9.6.** Of that, `gpu::draw` is **0.01 ms** (about 220 prims are still drawn). **So the GS emulation no longer rasterises anything that matters.**
   - At 55-65k the numbers are the same (tap 6.3, GS 9.0). OBSERVED.
3. **The non-tap 9.6 ms is mostly the SKYO_TAP shadow (the CPU copy of GS memory, kept for VR texture hashing)** plus GIF parsing. At 35-45k (i4b_sh; per-call timers add a little):
   - load_clut 2.8, of which shadow::clut is 2.4 for **1635 CLUT loads per field**. Each load does 256 x materialize + read_pixel + a 2 KB hash.
   - feed_image 1.4; shadow finalize 0.6.
   - The rest, 4.6, is GIF walk / write_packed_run / registers.
   - Materialize runs about **6100 blocks per field (3.7 ms)**, nested inside the clut, snapshot and finalize work. It writes per pixel through `write_pixel`.
   - OBSERVED (rdtsc). The render-thread sampling profile for f9900-11250 (`i4b_rprof\render_profile.txt`) agrees. write_pixel 13.5 %, apply_block 5.4 %, read_pixel 4.3 %, shadow::clut 3.8 %, byte_addr 3.0 %, hash64 2.9 %: about 33 % of all samples and about 44 % of the busy ones. tap::prim 7.6 %, snapshot 6.5 %, write_packed_run 6.1 %, skyo_vr_wants_data 2.2 %, steady_clock::now 2.2 %. Idle (wait_for_work) 20 %.
4. Why the owner waits 9-12 ms and the replay doesn't: in the clean replay the render thread is at 15.9-16.1 of 16.7 ms at 45-65k, so it sits right at the limit (f9900-11300: EE mean 16.79 ms, 135 of 1400 fields > 17.5 ms). GUESS: in the owner's session SteamVR, our VR threads and the compositor take CPU and cache, so the same work goes past 16.7 ms. A run with 6 other helper games running (i4b_far) showed the same pattern as the owner: waitW 10-25 ms at 45-80k.
5. **The 40-75 ms EE stalls with wait_window 0.**
   - **The 152,757 shapes at owner f9840 are a counting artefact.** It is 3.0 x the ~50.9k of the fields around it. `shapes` = the render thread's `g_primitives` delta between EE vblanks (`host\window.cpp:1988-1995`), so during a 46 ms EE stall the render thread drains its 2-field backlog. Then wait_window is 0 for the next fields (run28 f9840-9845). OBSERVED (logs + code).
   - In both clean replays: **0** fields > 28 ms with wait_window 0 (i4b_prof, i4b_rprof). With 6 other games running (i4b_far) there were dozens, many with wait_sound 15-55 ms. No disc read > 8.3 ms was logged (`PS2_HITCH_LOG=25`).
   - So in the replays these stalls came from CPU contention. The cause of the owner's single stalls is **not determined** (not reproduced; GUESS: OS/SteamVR scheduling, not disc).

## Fixes ranked (render-thread ms per field at ~50k prims; gains are estimates)
| # | fix | where | est. gain | cost |
|---|---|---|---|---|
| 1 | CLUT memo in shadow::clut: skip the 256-entry rebuild + hash when the CLUT source blocks' ids/epoch and CSA/CSM/TEXCLUT are unchanged | gs.cpp skyo_shadow | -2 to -3.5 (of 2.4-4) | small |
| 2 | Block fast path in apply_block/materialize: copy whole 256-byte swizzled blocks instead of write_pixel per pixel | gs.cpp skyo_shadow | -2 to -3 (of ~3.7) GUESS | small-medium |
| 3 | Per-prim small items: read `skyo_vr_wants_data()` once per field; drop the Clock::now pairs in shadow data/clut/finalize | gs.cpp | -0.5 to -0.8 | trivial |
| 4 | Move record build + snapshot to a worker (needs a copy of the state per prim) | gs.cpp tap | up to -4 of the 5.7 tap; ordering risk | medium-high |
| 5 | EE runs 3-4 presents ahead (`post_present`, `> 2`) | gs.cpp:2924 | 0 for sustained 45-65k stretches (the deficit is per field); hides only short bursts; +1 field latency | small |
| 6 | Skip GS rasterisation entirely | — | ~0 (gpu::draw is 0.01 ms already) | — |
| 7 | Larger ring (`PS2_GS_RING_MB`) | env | ~0 (no ring-full waits seen) GUESS | none |
1+2+3 together: GUESS about -5 to -7 ms. That takes the render thread from about 16 to about 9-11 ms at 50k, which leaves room for the headset session's CPU load.

## Caveats
- Absolute ms in i4b_sh's 45-65k bins are inflated (2 other helper games started during that run). The 35-45k shares and the clean i4b_prof numbers are the reference. Timers add rdtsc overhead: about 4-8 calls per prim.
- `QueryThreadCycleTime` was converted at the TSC rate (approximate).
- The clone's `git status` now also shows `kernel.cpp`, `memory.cpp` modified, and `libps2runtime.a` was rebuilt at 00:33. That is another agent's work, and the scratch exe was linked against that archive.

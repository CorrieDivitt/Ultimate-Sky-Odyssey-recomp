# Run 15 lag: where the time goes (logs only)

Logs: `build\vr_owner\run15\` (and `run14\` for comparison). Scratch tables: `build\inv_lag\r15_frames120.txt` (frames.txt in 120-field bins), `build\inv_lag\r15_t.txt`.

## Findings (first)

1. **The lag is on PNR's window/GS render thread, not the EE and not the headset.** In every lag period the emulation thread spends 13-20 ms per field in `wait_window_ms` (waiting for the render thread) and 0 in `wait_sound_ms`; in smooth periods it is the reverse (wait_window 0, wait_sound 12-15 = idle). OBSERVED.
2. **The headset renderer is unaffected**: every `[skyo-vr] t=` line in the lag periods shows xr ~120 fps, frame ms mean 8.33, p95 10.0. OBSERVED. Mesh build is on our builder thread (1.9-3.0 ms/field, `w stats`), not on the critical path. OBSERVED (code: `src\vr\vr_bridge.cpp:1085` only copies, 0.4 ms).
3. **Cost scales with prims per field.** Lag ~= prims above ~25k/field. Run 15 lag periods: fields 12840-14400 (t ~ 197-231 s) and 17040-18900 (t ~ 275-312 s) at 40-47k prims/field -> 22-25 ms/field (~70% speed); 7320-8640 and 10080-11500 at 25-27k -> 17-17.8 ms (~95%); 8760-10000, 11640-12840, 19080-20400 at 15-25k -> 16.7 ms. OBSERVED (frames.txt `shapes`, wall_ms).
4. **Our tap is a large share of that render thread**: `[skyo-tap] stats` tap ms/field mean 10.3 / 9.7 in the 40-47k windows (texture part 2.9), 6-7.5 at 23-27k. It runs inside GS `prim()` on the render thread (`external\ps2-native-recomp\runtime\src\gs\gs.cpp:1642`, 1464-1500), in series with the GS emulation. OBSERVED. Rest of the 24 ms (~13 ms) = GS emulation + present + submit copy: GUESS, not split by any counter.
5. **No interpreter fallback**: `interpreted` column = 0 for all 21730 frames (counts VU1 interpreted calls only; VU0 not counted). OBSERVED.
6. **SKYO_FAR is the multiplier**: FAR_BUILD.md:10 measured far x3.0-3.5 prims. Stock in these mission areas would be ~15k -> under the threshold. INFERRED, not run.
7. Run 14 was not lag-free either: 26 s of 104 s stretched, 17.0-17.9 ms fields at 25-27k prims (fields 4560-5760, 6960-7200). OBSERVED.

## Counters used
- frames.txt `wait_window_ms` = time in `ps2::post_present()`, i.e. the EE blocked because the render thread is >2 presents behind (`host\window.cpp:2132`, `gs.cpp:2844`). Does not say what the render thread was doing.
- `shapes` = GS prims drawn per frame (all, incl. 2D). `cpu_ms` = whole-process CPU.
- `tap ms/field` = time inside tap `prim()` incl. texture capture; excludes GS emulation and submit.

## Cheapest next experiment
Replay `games\skyo_vf\states\run_2026-12-13_01-24-59_f000000.inputs` flat (SKYO_VR off = tap off) with SKYO_FAR=8000 and PS2_FRAME_LOG: if fields 12840-14400 stay at 16.7 ms, the tap is the cost (fix: make the tap cheaper / move it off the render thread); if still ~24 ms, GS emulation of FAR prims is (fix: lower SKYO_FAR, e.g. 4000-5000). Replay may desync (unchecked).

## Render-thread split by replay (2026-12-13, build\inv_perf\)

Replay of owner run 15 pads (`run.sh`, `all.sh`, `ana.py` in `build\inv_perf\`; outputs `build\inv_perf\out\A..D\`), same exe as run 15 (native-skyo_vf, 01:13), SKYO_FAR=8000, FAR_VU0=0, NO_FOG=1, SKY_BAND=1, VR offscreen, speed limit on, runs one at a time.

### Findings (first)
1. **The replay reproduces the lag and is deterministic between our runs.** `[replay] DIFFERENT` at frame 195-210 (as in all earlier replays), but A and C have identical prims per field; profile vs owner: same lag window start (12840), prims ~15% lower (34.4k vs 40.7k mean), wall 19.8 vs 21.6 ms. OBSERVED.
2. **Split at ~42-43k prims (A, bins 12840-13080): wall 21.7-23.6 ms = tap 9.7-10.1 + rest 12.0-13.5.** Render-bound (wait_window 15.7-18.9, EE own time ~4.5 ms). OBSERVED (frames.txt, tap.txt). "rest" = GS emulation + GPU submit + present + VR submit copy; not split further (no counter). INFERRED.
3. **PS2_SCALE=1 (C) saves 1.5-2.8 ms/field in the hot bins** (21.7->20.2, 23.6->21.0, 23.1->20.3); lag mean 19.8 -> 18.3; lag ends ~400 fields earlier. Tap unchanged (8.2 vs 8.4). OBSERVED.
4. **B/D (SKYO_TAP= empty, tap off) are NOT valid isolation:** tap really off (0 `[skyo-tap] stats` lines) but the scene changes: 21k prims vs 34k in the lag window, renderer stops logging (137 vs 1535 `[skyo-vr]` lines). Wall 16.68 flat. Likely cause: without tap data the VR renderer never runs, so the game-FOV widening (`src\vr\vr_bridge.cpp:931`, game_fov_h/v) is not applied -> fewer prims culled in. GUESS. So "no tap" was only measured on a smaller scene.
5. Estimate (GUESS from 2+3): tap off at 43k -> ~13.5 ms; tap halved -> ~18.5; scale 1 alone -> ~21. Only removing/moving the tap gets under 16.7 at 43k.

### Tap code path (read)
- Per prim on the render thread (`runtime\src\gs\gs.cpp:1642` -> `prim()` 1464-1527): 2-3 `Clock::now()`, `fb::check`, a 248-byte record build + `vector::insert`, and for textured prims `snapshot()` (1225-1300): on a memo miss it walks every texture block to build the content key (`sh::mix` per block). Texture part = 2.9 ms of ~10.
- Moving it off-thread: records only need GS regs + vertex queue (copyable cheaply, the 248 B is already that); textures need VRAM at kick time, so `snapshot()` must stay or VRAM uploads must be replayed in order on our thread. Feasible: queue records + defer only the texture key/hash to the builder thread with a VRAM-epoch copy. Effort medium-high.
- PNR has no flag to skip GPU drawing of 3D prims (`gs.cpp:1652-1655` `gpu::draw` is unconditional after the tap; `PS2_DRAW_SKIP/RANGE` only work under tracing, 1038-1046). A new switch there is a small PNR patch.

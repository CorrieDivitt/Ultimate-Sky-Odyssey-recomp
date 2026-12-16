# Far land invisible in run 23 (2026-12-13)

## Findings
- **Cause:** `src\vr\vr_render.cpp` `record_farland` binds `far_vb_` (line 1668), then calls `record_sea` (line 1675), which binds `sea_vb_` (line 1603, a 6-vertex quad) and never puts `far_vb_` back. Every far-land `vkCmdDrawIndexed` (lines 1754, 1777) then fetches its vertices from the sea quad's buffer (indices far past its 6 vertices: out-of-bounds reads, undefined behaviour), so no land appears. The run-22 version (`vr_render.cpp.bak_20261213c_fartex` line 1421) re-bound `far_vb_` right after `record_sea`; the FAR_TEX change dropped that line.
- Only with FARSEA on (the default). The RING test pass (`overlay=true`) skips `record_sea`, so the builder's hand-over pictures (RING) were correct; that is why offscreen checks passed.
- **Proof (replay, same exe, field 8400, pose 0,-12,0,2500,0, TEX=0):** `docs\far_images\far_invisible_sea1_vs_sea0_8400.png`: left FARSEA on = only sea beyond the ring; right `SKYO_VR_FARSEA=0` = far land drawn. Raw: `build\inv_perf\out\fi_sea1`, `fi_sea0`, `fi_img_sea1`, `fi_img_sea0`.
- `docs\far_images\farland_8400_tex_vs_run22_far.png` ("the run-22 look" vs new) shows NO far land on either side: both halves came from the new build with the sea on.
- Log counters in run 23 do not disagree: during flight (t=25..51 s) chunks, groups and GPU time are all non-zero (e.g. lines 540-542, 0.064-0.13 ms). At t=52-53 the game is not in flight; `record_farland` returns early (line 1643), the chunk/texture counters keep the last drawn frame's values (they are only written at lines 1783-1784), while the GPU time is cleared every second (line 1796). The draws are recorded into the same eye render pass that the XR swapchain shows (`record_eyes`, line 1175; called at line 2568).

## Minimal fix (builder)
In `record_farland`, right after `if (sea_on_ && !overlay) record_sea(ms, proj, view, pc);` add
`vkCmdBindVertexBuffers(cmd_, 0, 1, &far_vb_, &zero);`. Workaround for now (no rebuild; the far sea is lost): `SKYO_VR_FARSEA=0`.

## Not verified
- Headset picture with the fix (only offscreen replay, 1000x900, fixed pose).
- TEX=1 path after the fix (the replays had TEX=0); which run the owner actually saw (the run23 log has TEX=0 from env).
- Whether the out-of-bounds reads did anything else on the GPU (no device-lost in the log).

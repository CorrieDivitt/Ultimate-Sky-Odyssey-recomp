# Tap cost and GS-skip, test build skyo_vf (2026-12-13, replay only, no headset)

Replay: `build\inv_perf\run.sh` (owner run-15 pads, SKYO_FAR=8000, FAR_VU0=0, NO_FOG=1, VR offscreen, speed limit on), 14500 fields, one run at a time. Script `build\inv_perf\all2.sh`, summary `sum.py`, outputs `build\inv_perf\out\A0,A1,A1p,A2,A3\`. Same exe for all (native-skyo_vf, 02:04).

## Findings (first)
1. **Records are identical with every switch.** `[skyo-tap] hash field 13000/13001/13002` (record count + FNV of all 248-byte records, textures included): 43235 / 43184 / 43159 records, `ba39021c5f4ce6ec / 27bcee4831f110f0 / fa2fe8a5f25682ee` in A0, A1, A2, A3. The VR eye image at field 13000 is **byte-identical** in A0, A1 and A2 (`cmp`), also the HUD panel. OBSERVED.
2. **FAST alone: lag window 19.09 -> 17.21 ms/field** (-1.9 ms; waitW 12.1 -> 6.2). Not fully under 16.7 (bins 12840-13560 still 17.3-18.4). OBSERVED.
3. **SKIP_GS3D removes the lag completely**: 16.7 ms (= the speed limiter) in every bin, wait_window 0.0. Its real headroom is hidden by the limiter (unmeasured; measure with the limiter off). **PS2_SCALE=1 on top (A3) is not measurable** here (16.7 = limiter). OBSERVED.
4. **SKIP_GS3D skipped 100% of the path-1 world triangles it classified** (every window line "N of N", main FRAME base 0x0): in this replay all world 3D is on one FRAME and none is on another. The flat window then shows no 3D. OBSERVED (log).
5. The tap's own clock cost is small: PROF (exact clocks on every prim) makes the run SLOWER (A1p wall 21.8), so per-prim clocks were part of the old cost (A0 -> A1 is the removal). PROF split at 34-39k prims/field (ms/field): fb::check 1.0-1.1, snapshot (texture key+hash+decode) 2.4-2.6, record build+append 3.0-3.5, field change 0.3-0.4, prim() total 7.7-8.8 (the 600-field windows around 12000-14400; early windows at 21-23k prims: 5.2-5.5). PROF itself adds clocks, so the sum includes its own overhead (A1p tap 9.1 vs 8.5 sampled in A1). OBSERVED.
6. Tap ms/field (lag window, 1560 fields): A0 8.18, A1 8.53 (FAST: sampled 1 in 16 prims, scaled: an estimate, not comparable digit for digit; A1p exact 9.10). The wall time, not these, is the comparison. Prims mean 34398 in all runs.

## Table (fields 12840-14400, wall ms/field; bins of 240 fields starting at the listed field)
| run | switches | 12840 | 13080 | 13320 | 13560 | 13800 | 14040-14400 | LAG mean | wait_window | tap ms | prims mean |
|---|---|---|---|---|---|---|---|---|---|---|---|
| A0 | FAST=0 | 21.8 | 21.2 | 20.5 | 18.6 | 16.9 | 16.7 | 19.09 | 12.1 | 8.18 | 34398 |
| A1 | FAST=1 | 18.4 | 18.0 | 17.3 | 16.7 | 16.7 | 16.7 | 17.21 | 6.2 | 8.53 (sampled) | 34398 |
| A1p | FAST + PROF | 25.5 | 24.7 | 23.8 | 21.7 | 19.5 | 17.7 | 21.82 | 17.9 | 9.10 | 34398 |
| A2 | FAST + SKIP_GS3D | 16.7 | 16.7 | 16.7 | 16.7 | 16.7 | 16.7 | 16.70 | 0.0 | 8.33 | 34398 |
| A3 | A2 + PS2_SCALE=1 | 16.7 | 16.7 | 16.7 | 16.7 | 16.7 | 16.7 | 16.70 | 0.0 | 8.40 | 34398 |
(A0 matches old A: 19.09 vs 19.8 owner-profile / earlier A 19.8; the same replay, run-to-run difference ~0.7 ms, not investigated.)

## The switches
| switch | default | what it does | log line (stderr, at the first prim) |
|---|---|---|---|
| `SKYO_TAP_FAST` | **1 in skyo_vf** (`kDefaults` in `src\vr\vr_bridge.cpp`; `=0` = old behaviour; unset in a build/env without the default = off) | no `Clock::now()` per prim: stats/times are sampled on 1 prim in 16 (scaled x16); `fb::check` skips span+add when FRAME/height equal the last prim's (add() deduped by the same key, same result); record buffer reserve 16 MB (was 4 MB, regrew to ~11 MB once) | `[skyo-tap] perf switches: SKYO_TAP_FAST=1 (...)` |
| `SKYO_TAP_PROF=1` | off | exact clocks on every prim; every SKYO_TAP_STATS (600) fields: `[skyo-tap] prof ...` fb::check / snapshot / record build / field change / prim() total ms per field | same line, `SKYO_TAP_PROF=1`; then `[skyo-tap] prof` lines |
| `SKYO_VR_SKIP_GS3D=1` | **off** | VR only: prims our tap classes as world 3D (path 1, triangle, not FST, no vertex Z >= 0xFFFF00, not flat Z+Q, not a feedback prim, FRAME base = the main base of the last 2 fields = the most common base of those prims) are recorded but `gpu::draw` is skipped (`kick()`, `g_skip_draw`). Same rule as the mesh builder (`src\vr\vr_mesh.cpp` path/type/FST/sat/flat tests). Not skipped: HUD, 2D, menus, sprites, feedback prims, sky-flat prims (zsame+qsame), anything on another FRAME. First 2 fields after start: nothing skipped (no main base yet) | `... SKYO_VR_SKIP_GS3D=1 (world 3D prims recorded, NOT drawn ...)` then every 600 fields `[skyo-tap] skip_gs3d: N of M path-1 triangles ... not drawn` |
| `SKYO_TAP_HASH=<field>` | off | verification: record count + FNV of the records of 3 fields from `<field>` | `[skyo-tap] hash field F records N fnv H` |

## Not checked / caveats
- The limiter (16.7 ms) hides how fast A2/A3 really are; the headset run needs the owner's judgement. Measure with the speed limit off to rank A2 vs A3.
- SKIP_GS3D applies in ALL fields, including menu / hangar / briefing: the 3D there is also not drawn in the flat window (VR still gets them: records kept, the panel path takes them). Pause/menu screens in the mirror may look empty. Not looked at.
- Sky: path-1 textured sky triangles with one Z and varying Q are skipped (they are "world" to the classifier, sky to the renderer); the flat window background is the clear colour. VR sky unchanged (eye image identical).
- No render-to-texture/readback use of the 3D area was looked for beyond the tap's feedback detection (`fb::check`, kept). If a later field sampled the main frame via a non-feedback route, only the flat mirror would be wrong, not VR.
- `SKYO_TAP_FAST=1` is in `kDefaults`, which is shared source: any other VR build rebuilt from this source gets it too (native-skyo_vr, skyo_vp were NOT rebuilt).
- FAST tap ms is a 1-in-16 sample estimate. PROF adds clocks, so its absolute ms are inflated.
- Replay desyncs at frame ~200 (known); numbers are comparable between these runs only.

## Files changed
Clone `external\ps2-native-recomp\runtime\src\gs\gs.cpp` (backup `gs.cpp.bak_20261213_perf` beside it, untracked in the clone), `src\vr\vr_bridge.cpp` (one default line; backup `.bak_20261213_perf`), `tools\pnr_patches\skyo_trial_and_tap.patch` regenerated with `git diff` from the clone (backup `.bak_20261213_perf`), `build\inv_perf\{all2.sh,sum.py}`. Image: `docs\far_images\perf_A0_A2_13000.png` (both eyes, 2000x900; A0 and A2 are byte-identical, one file).

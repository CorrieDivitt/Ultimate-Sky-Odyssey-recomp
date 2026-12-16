# Ground hole under the plane on the runway (slice step 2): findings

Verdict: **our renderer** drops the near ground prims. Cause (a), the `flat` skip in `src\vr\vr_mesh.cpp:130`. It is not the game's clip or cull.
The "hole" is the game's **sea-level plane** (texture tbp 3480, blue, about 80 m below, w about 80-98) showing through where the near ground (tbp 2148, olive, w about 2-25) is missing.

## Evidence (OBSERVED)
- Same field (3447/3448), same steering (`SKYO_VR_STEER_TEST=fixed:0,0`, wide clip 77.0 x 79.0 deg): the game's own picture shows olive ground in front of the plane, but our VR eye shows blue sea in the lower part.
  See `docs\ground_images\wideclip_p0_game_vs_vr.png` (left: the game's frame, right: our left eye).
- With the wide clip, the game emits the near-ground fan as 5 prims (tbp 2148, `[gs-draw] f3447 #2579-2583 n5 box -1626,150-2265,651`; `build\inv_ground\out\trace_p0wide\stderr.txt`).
  The box bottom is y = 651 on a 224-line screen: Y/w = 539/211.5 = 2.55. That is the line where the ground meets the near plane w = 1 (camera height about 2.5 units). The stock clip (tan 0.53) never reaches it.
  With the stock clip, the same fan is 2 prims ending at y = 224.9 (`trace_p0`).
- Near plane = 1.0 (0x28349C), so a vertex the game clips at w = 1 has Z = A/1 + B = 16,777,000 = **0xFFFF28**. That is at or above 0xFFFF00, so `vr_mesh.cpp:130` skips the whole prim as `flat`.
  Per-field log: `flat 5` / `flat 7` at fields 3427/3446 with steering at pitch 0 (wide clip). The owner's run 3 shows `flat` 2-5 per field on the runway.
- Looking 80 deg down (`fixed:0,1.396`), the ground is at w 2.2 or more and never reaches the near plane, so we skip 0 prims as flat (field 3445) and draw the ground (`build\inv_ground\out\fixed80\`).
  Head-pitch ramp: `docs\ground_images\vr_eye_pitch_ramp.png` (the hole comes and goes with pitch).
- Not the game: at pitch 80 the game draws only that ground quad plus the sea, with the stock clip as well as the wide one (`trace_p80`: 32 path-1 prims).
  Its own frames match our eyes there (`docs\ground_images\game_frames_p0_p23_p80.png`). The game's cull does not open a hole.

## Method
Replay of the owner's run-3 input (`games\skyo_vr\states\run_2026-12-12_16-24-55_f000000.inputs`, `--replay-continue`) using a copy of the 16:41 VR exe in `build\inv_ground\`.
Before divergence, flight state matched the owner's steer.log exactly: position 4790513510/4270330010 at frame 3489, mode 2, heading -45.0. Measurements used offscreen eyes (118 x 118 deg), `PS2_TRACE_DRAWS=3447` and `--frame-at`.

## Fix (for the builder)
In `vr_mesh.cpp`, do not treat Z at or above 0xFFFF00 as "flat" when the prim is textured with a valid Q: w comes from Q there.
More generally, skip only when all three Z values are saturated and equal, or test `Z > A + B` (above the near plane) instead of `>= 0xFFFF00`.
Put the change behind a switch (for example `SKYO_VR_NEAR_KEEP`, default 1, `0` = old skip). Then check `flat` is about 0 on the runway, and repeat the wide-clip p0 comparison above.

## Unverified
- The trace prints only the first vertex of each draw line, so the 0xFFFF28 Z of the clipped vertices is derived, not printed.
- GUESS: the 300-1033 `flat` skips per field late in run 3 (and perhaps the draw-distance complaint) are the same near-plane drop.

# Draw distance at altitude: flat vs VR (2026-12-12)

## Findings first
- **Verdict: SAME as the flat game (VR is not shorter).** At 552-633 m altitude (HUD ALT 1811-2078 ft) our eye render, cropped to the game's own frustum,
  shows the same fog, the same far rocks and the same horizon as the game's own picture at the same field. Where they differ, **ours shows MORE far
  geometry, not less** (field 8400: our eye shows rocks and an arch that the game's picture shows only from frame ~8460).
- **Cause of the short distance: the game itself.** Far plane 2000.0 (0x2834A0, docs\CAMERA_CULLING.md section 1), terrain chunk limit
  |dx|,|dz| < 0x3E80000 raw = 2000 m (CAMERA_CULLING section 3, a reading marked G there), and heavy blue distance fog. In VR the wide view (and looking down) shows more of that fog wall and the sea in front of it than the 70 x 56 deg flat screen does.
- (b) is refuted: the widened clip does not change what the game draws. Run A (pure flat) and run B (VR build, wide clip) give the same pictures pixel-for-pixel by eye at the same frames (same HUD values).
- (c) is not the cause of the draw distance: our far plane is 10000 m (vr_render.cpp:1328) against the game's 2000. The late `flat` skips (899-1076 per field at fields 8977-9341) come back in the replay, but only while the plane is close to the cliffs.
  Near the plane, nothing looks missing in our render (crop_9000.png). What they are (GUESS: Z >= 0xFFFF00, at the near plane) is not checked.
- (a) is refuted in the narrow sense: our renderer reproduces the fog (per-vertex F and FOGCOL, world.frag); the far rocks are the same blue as the game's.
- (d) not tested (no sign of rejected edge prims in the crops).

## Method (OBSERVED)
- The runtime records pads: `external\ps2-native-recomp\games\skyo_vr\states\run_2026-12-12_16-24-55_f000000.inputs` = the owner's run 3.
  Copied to `build\inv_draw\` with a snapshot of ps2run.exe (16:41 build) and replayed with `--replay ... --replay-continue --no-record`.
  `build\inv_draw\run.sh` A = flat (SKYO_VR unset); B = SKYO_VR=1 offscreen, `SKYO_VR_STEER_TEST=fixed:0,0`, `SKYO_VR_TEST_FOV=118,118`, eyes dumped every 300 fields.
- Determinism: A diverges at checkpoint 3375 (run 3 entered mode 2, so its cave/clip words were in the RAM hash); B diverges at 75 (wide clip from the start). The flight is the same in both: the HUD shows ALT 1811/1954/2059/2078 ft and the same TIME at frames 8400/8700/9000/9300 in A and B.
  PS2_PEEK at frame 9420 (A): A+0x38 = 0xFFFFFFFFFEC5051B, so altitude = 630 m.
- steer.log: field N = frame N (the `c 9000` line comes right after `v 9001`).

## Images (`docs\draw_images\`)
- `cmp_late.png`: per row: A flat game | B game picture (wide clip) | B left eye 118x118, frames 8400-9300.
- `crop_late.png`, `crop_9000.png`: flat game | our left eye cropped to the game's frustum (tan 320/450 x 240/450).
- `off8400.png`: game frame 8400 | game frame 8460 | our eye at field 8400. Ours shows the rocks about 60 frames before the game's picture does.

## Unverified / surprises
- Why our eye at field N shows far rocks that the game's picture at frame N does not. GUESS 1: the picture is captured a frame or more late (not likely 60 frames).
  GUESS 2: the game draws the cloud layer (k5) at a constant Z=320 (w ~1927) with depth testing, so the layer hides terrain between w 1927 and 2000.
  We draw that layer at infinity (docs\UNPROJECT_TEST.md k5), so in VR the far terrain shows through, and its pop-in at ~2000 is visible instead of being hidden.
- Which prims the `flat` skips are: not checked. A tap of field ~9000 is needed.
- Whether the owner's "poor draw distance" is the fog wall (the same in flat) or the pop-in of far rocks (which GUESS 2 could make worse in VR). Ask the owner.

## Possible fix (not done)
- Game side, behind a switch: raise the far value 0x2834A0 (and the terrain chunk limit). This costs more prims, and fog may hide the gain.
- Our side, behind a switch: depth-test the k5 cloud layer at its game depth (w ~1927) instead of drawing it at infinity, so the far edge fades as it does in the flat game.

## B125: SMART is off in Adventure
Game mode word 0x283F7C = 0 (missions): SMART falls back to MAX + the game fog (`SKYO_SMART_ADVENTURE=1` = as before). The DRAW DISTANCE row says "off in Adventure missions". docs\CAMERA_CONTROLS.md item 2.


## B126: the row does not offer SMART in an Adventure mission
`SKYO_SMART_ADVENTURE=0` (default; 1 = as before). When PC OPTIONS is opened from the pause screen of a running mission with the game mode word 0x283F7C == 0 (Adventure), the DRAW DISTANCE row skips SMART (LEFT/RIGHT go from 30 KM straight to MAX) and a saved SMART shows as MAX; the game already uses MAX there (B125). The saved value in `skyo_settings.ini` is NOT overwritten: it stays SMART, so Free Flight (mode 4) gets it back and offers it again. Only if the player changes the row while it is hidden is the new value saved.
Why the pause screen only: mode word 0 is also what the title and menu screens read (B125), so there the mode does not prove Adventure and the row still offers SMART; the pause context proves a mission is running. The B125 fallback in the game's drawing (SMART off whenever the word is 0) is unchanged. Log: `[skyo-smart] SKYO_SMART_ADVENTURE=0: PC OPTIONS opened at the pause screen, game mode 0: DRAW DISTANCE row does not offer SMART ...`.

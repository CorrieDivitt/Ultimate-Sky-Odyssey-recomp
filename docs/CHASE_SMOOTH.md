# Chase view above 60: can the in-between pictures be rebuilt? (I-23, 2026-12-16)

O = observed (code, log or dump), I = inferred, G = guess. Offline test. No renderer change; `src\`, `tools\` and the clone were not edited.
Scripts, dumps and full tables: `build\inv_chase\` (`run.sh`, `score.py`, `score2.txt`, `score_p2.txt`, `extra2.py`, `s1.png`).

## Verdict
**Yes for the aircraft body, the world and the shadow. No for fast-spinning propellers and some effects, which need a fallback.**
Draw the newest field. Move the world by the interpolated camera. Move the own aircraft by its own position and attitude, read from the game.
If the own aircraft is treated as part of the world it shakes by about 25 px (p50) and 90 px (p95), so separating it is a must.

## Method
- Two owner recordings replayed offscreen with copies of the saves, on a copy of the tagged test program of `OWN_PLANE.md` (wide VR clip, 11-33k prims a field).
  The replay of run 36 matched the owner's altitude log to 5 mm over the whole flight (O).
- 15 windows of 7-8 consecutive fields, 163-537 km/h: level and low at 6 m, climb-out, dive, turns, rolls up to 2.1 deg a field, a loop; camera modes 0 (13 windows), 1 and 3 (1 each).
  Plus 2 windows (modes 3 and 0) with a second aircraft type.
- Interpolation: field f+1 rebuilt from f and f+2. Extrapolation: f+2 from f and f+1. Both compared with the real field.
- Error = the largest corner error of a prim, at 2560x1440 with the original vertical view (55.8 deg, focal length 1360 px). Only corners on the screen count.
- The game rounds corners to 1/16 of a 640-wide pixel. The same world prims drawn with the REAL camera already differ by 0.22 px (p50) and 0.36 px (p95). That is the floor of this test.
- This is harder than the real job: the gap is two fields. For smooth motion, half a step from a real field should give about a quarter of the curve error (I).

## Where the poses come from (O)
| what | address | units |
|---|---|---|
| own aircraft position | 0x457240 / 248 / 250 | int64, 1/32768 m, Y down |
| own aircraft attitude | 0x4572C0, rows of 4 floats (side, down, nose) | |
| camera eye, view | `far_eye`, `view_pre` in `SkyoVrCamera` | already passed to the renderer |
- The pose that belongs to the prims of field f is the one at vblank f+1, the same rule as the camera. Checked: the hull's corners in aircraft axes then stay put to about 2 mm (the rounding at 15 m);
  one vblank earlier or later, the hull sits one field of travel off along the nose (1.4 m at 304 km/h).
- The bridge already reads the attitude and part of the position, for the dash and a log. It must be put in the per-field camera record, not read at draw time (I).
- The own aircraft's prims come from the draw source, actor 0x457230 (`OWN_PLANE.md`). That rule is the ground truth here: "body" = its prims minus the spinning nodes. Propeller disc, see-through effects and shadow are outside it and scored apart.

## Own aircraft body, without the propeller (px)
| method | interpolated p50 / p95 / worst | under 1 px | extrapolated p50 / p95 / worst | under 1 px |
|---|---|---|---|---|
| moved with the world | 24.8 / 90.4 / 204 | 0.7 % | 28.6 / 105 / 271 | 0.5 % |
| left in the camera frame (60 steps) | 2.1 / 11.2 / 34.6 | 27 % | same | same |
| matched corners | 0.22 / 0.46 / 7.3 | 99.6 % | 0.44 / 0.96 / 14.6 | 95.7 % |
| rigid fit from matched prims | 0.26 / 0.61 / 10.5 | 98.5 % | 0.31 / 0.89 / 10.5 | 96.2 % |
| **the game's own pose** | **0.26 / 0.61 / 10.5** | **98.5 %** | **0.30 / 0.89 / 10.5** | **96.3 %** |
- Second aircraft, game pose: 0.24 / 0.37 / 0.47 interpolated, 0.25 / 0.41 / 0.53 extrapolated; 100 % under 1 px.
- Hardest window (loop): p95 1.0 px interpolated, 2.0 extrapolated.
- Most of the rest is one window near the end of the flight (p95 5.0 px), where slow propeller blades turn and are counted as body.
- The fit and the game pose give the same numbers. The game pose needs no matching, so it is the simplest and can't pair wrongly.

## The other groups (px, p50 / p95 / worst; run 36 windows)
| group | on screen, not matched | method | interpolated | extrapolated |
|---|---|---|---|---|
| land | 6.7 % | camera only | 0.23 / 0.38 / 21.5; 99.9 % under 1 | 0.25 / 0.45 / 21.5; 99.9 % |
| buildings, ships, trees | 7.7 % | camera only | 0.23 / 0.42 / 16.9; 96.9 % | 0.25 / 0.52 / 17.6; 96.9 % |
| birds by the runway | 0 % | camera only | 0.22 / 0.35 / 0.5 | 0.23 / 0.43 / 0.6 |
| sky | 0 % | camera rotation only | 0.28 / 1.20 / 2.2; 87 % | 0.31 / 1.20 / 2.5; 88 % |
| sea, corners | 52 % | camera only | 1.04 / 12.7 / 24.9 | 1.06 / 12.6 / 24.5 |
| sea, main texture | - | drift against the world in one field | 0.05 / 0.15 typical | |
| sea, second layer | - | same | 0.2-0.5 / 0.8-2.5 | |
| own shadow | 0 % | camera only | 35 / 41 / 41 | 42 / 46 / 47 |
| own shadow | | matched corners | 0.20 / 0.23 / 0.23 | 0.40 / 0.46 / 0.47 |
| own shadow | | game pose | 0.2 level, 9.8 in a slight roll | same |
| wing-tip trails | 20 % | matched corners | 0.22 / 1.0 / 863; 95 % | 0.44 / 2.0 / 1731; 77 % |
| tip lights and exhaust flame | 1 % | game pose | 2.3 / 27 / 1549 | 2.2 / 27 / 1549 |
| propeller disc | 3 % | game pose | 2.3 / 67 / 346 | same |
| propeller hub and blades | 50 % | game pose / matched | 25 / 38 / 39, matched 11 / 18 / 19 | 25 / 38 / 39, matched 22 / 36 / 39 |
| rain and other sprites | 23 % | matched corners | 0.22 / 67 / 5526; 92 % | 0.44 / 74 / huge; 92 % |
- **Land, objects, sky:** the floor with the real camera is the same, so the interpolated camera adds almost nothing. The worst values are the same with the real camera too (I: wrong pairs; not traced).
  All but 5 of the object prims over 1 px in the 6 fields checked belong to one large object (bucket 0x10B).
- **Sea:** the corner error is not a picture error. The game re-cuts the sea grid each field, but the main texture stays put in the world. The second layer drifts 0.4-1.5 m a field by itself: let it step at 60.
- **Shadow:** only seen in the 2 low windows, 4 prims each. Matching by order was enough. Identified by shape (flat, under the aircraft), not by a source tag.
- **Propeller:** hub and blades turn about 47-61 deg a field (as far as can be seen; blades look alike, so the true angle is unknown).
  Matched corners cut straight across the circle: the blades shrink, and a disc that has turned half a turn collapses to a point. Use the aircraft's pose and let the spin step at 60, as today.
  The disc itself stays in place; only its rim points turn, so its error doesn't show if its picture is the same all round (I; not looked at).
- **Second aircraft:** it has a long two-blade propeller, not a disc. With the aircraft's pose only, the tips are up to 564 px off (p95 190); matched corners p95 65. So a big slow-looking propeller will visibly step at 60.
  A better fallback is to turn that node about its own axis by its angle per field, if the game's angle word can be read (not looked for).
- **Flame:** its length really flickers each field (up to 0.6 m). Pose only.
- 2-corner line prims (up to 4,000 a field) weren't scored; our renderer doesn't draw them.

## What a player would notice (I, not seen on a screen)
- Good: aircraft, land, buildings and horizon glide together. The aircraft doesn't shake against the world.
- Propeller, flame, second sea layer and rain still change 60 times a second. On a propeller that is hard to see, except slowly turning blades with the engine running down.
- If only the world is smoothed and the aircraft left in the camera frame: no shake in modes 1 and 3 (p50 0.00 px), but in mode 0 the aircraft steps by 2 px (p50) to 11 px (p95) in turns. That looks like judder.
- Extrapolation is nearly as exact in steady flight. Its weak spot is a sudden change (crash, hard stick): not tested.

## Recommended design (serves flat and VR)
1. World, sea, objects, birds: `D(s)` from the interpolated un-steered camera, as in `FRAME_RATE.md` section 4. Sky: rotation only.
2. Own aircraft (actor tag): newest mesh, placed by `pose(s) * pose(newest)^-1` in the world, then the same camera. Position straight line, attitude slerp.
3. Propeller, flame, tip lights: same as 2, no shape blending.
4. Shadow and trails: matched by order when the count and textures are equal; otherwise the newest mesh with the aircraft's movement only (no rotation).
5. Rain, splashes and sprites: newest, moved by the camera.
6. Cuts, mode changes, crash, respawn, missing aircraft: show the newest field unchanged.
- VR uses the same two transforms before the eye matrices; only the head pose is added per display frame. In first person the aircraft then moves with its own pose instead of "stays out of D" (I: needs the view lock and seat offsets applied as today).
- The per-field record needs two additions: the aircraft pose and the own-actor mark per prim.

## Not checked
- Nothing was drawn at 120 or 144 Hz. This is geometry, not the renderer's output.
- Errors aren't weighted by screen area, so "most of the screen" is by prim count.
- Runs had no headset, head steering 0, no right-stick orbit. An orbit changes the eye in the game, so `far_eye` should include it (I).
- Rival aircraft, explosions, splashes, the crash itself, missions with crowds, split view, replays. Moving objects other than the large 0x10B object weren't looked at one by one.
- The rate of the game's smoothed chase camera after a sudden stick reversal, beyond the windows above.
- The second recording's run ended early (field 13178 of 14910, return code 1, reason unknown). Its 2 windows were complete by then.

# Where the dash, stick, throttle and pedals should sit in each aircraft (I-12, 2026-12-15)

O = observed (measured in the model, a log line, or a replay picture), I = inferred, G = guess. No src\ change. Nothing here was seen in a headset.

**All numbers are in the frame of `skyo_vr_dash.ini`:** metres from the seated eye, x right, y up, z ahead, at world size 1.25. The plane is drawn 1.25 x its model size (O: log `world scale 1.250`), so model metres were multiplied by 1.25.

Files:
- Proposed numbers for today's seats: `build\inv_dash\skyo_vr_dash_proposed.ini`
- Variant with corrected seats for aircraft 4, 7 and 8: `build\inv_dash\skyo_vr_dash_proposed_seatfix.ini`
- Pictures: `docs\pilot_seat_images\i12_today_vs_proposed_*.png`
- Scripts: `build\inv_dash\` (`geo.py` model in the dash frame, `meas.py` measurements, `check.py <ini>` hidden-part test, `run2.sh` replay)

## Main findings
1. Aircraft 0-7 all have a modelled cockpit with a floor or deck. All but the Pulse jet also have an upright panel face; the Pulse jet has a painted slope. The Autogyro is an open frame with neither (O).
2. Today's single layout fits none of the nine (O). In 0, 1, 6 and 7 the gauges sit behind the panel face. In 2-5 they hang in front of it. In every aircraft the pedals are inside the body.
3. It still *looks* acceptable on a flat picture, because the dash is drawn over everything (`SKYO_VR_DASH_DEPTH=0`). In stereo the gauges would be at the wrong depth, "seen through" the panel (I). This may be what the owner noticed (G).
4. With the proposed ini, `check.py` finds no gauge, stick or lever hidden by the body at rest or at full travel in 0-7. The exceptions are grazing contacts, listed under "Limits".
5. Three seats are the real problem, and the ini cannot move a seat: Shinden-Kai, F4U and Autogyro (see "Seats").

## Seats: is the table seat the one used at run time?
- Aircraft 0-7: the log names the table row for each. The eye read back from RAM at the end of each run equals the table to the millimetre in all eight (O), e.g. Bf-109 (0, -0.540, -0.370). A wireframe of the measured model lines up with the Bf-109 picture.
- **Aircraft 8 (Autogyro): NO.** The code has no row for it and falls back to the old single seat 1.4 / -0.35 (`vr_bridge.cpp` `kSeats[8]`, log `aircraft 8 is not in the table`). That eye is on the skin of the nose, 2.7 model m ahead of the pilot. The PILOT_SEAT.md seat (-1.30 / 0.56) is not in use. Its pilot (node 10) is not hidden either.
- **Aircraft 4 (Shinden-Kai): the table itself is wrong.** Its seat was computed from node 19, which is the body. The head is node 20: top y -0.947, centre z 3.352 (O). The same rule gives SEAT_Z 3.42, SEAT_Y -0.16 instead of 3.44 / -0.36, so today's eye is 0.25 m too low. Cross-check: the cockpit is the Shinden's, and with that seat its floor (0.69 below) matches the Shinden's (0.68).
- **Aircraft 7 (F4U): very close to the panel.** The wall is 0.28-0.30 m ahead of the eye and there is 0.8 m free behind it. SEAT_Z -1.63 instead of -1.33 puts the wall at 0.65-0.67 m. This is a comfort choice, not an error in the table.
- PILOT_SEAT.md's unexplained 0.16 m up / 0.08 m back is explained: the run-15 pads move the right stick, which trims the eye (log `m2 fwd -0.08 m`). Runs here switch that off (`SKYO_VR_STICK_FWD_RATE=0`, `SKYO_VR_STICK_HEIGHT_RATE=0`). Earlier replay pictures that used these pads have the trim in them (I).

## Measurements (O; from the model nodes drawn at run time, pilot removed)
"Lean" = degrees the face leans back. "Wall" = distance left of centre (right is the same within 0.03). "Lowest view" = angle below level at which the body starts to hide the view straight ahead.

| # | aircraft | panel face: top / bottom (y, z) | lean | half width | coaming / windscreen foot | wall at stick and throttle height | floor or deck | lowest view | nose top |
|---|---|---|---|---|---|---|---|---|---|
| 0 | Bf-109 | (-0.05, 0.77) / (-0.91, 0.44) | 21 | 0.31 | y -0.05, z 0.77 | 0.47 at y -0.3, 0.42 at -0.6, 0.38 at -0.8 | -0.91 (z 0.1 to 0.44); seat -0.77 | -4 | -0.05 to -0.17 |
| 1 | Swordfish | (-0.11, 0.62) / (-0.77, 0.44) | 15 | 0.27 | y -0.05, z 0.65 | 0.40 at -0.3, 0.33 at -0.5, 0.30 at -0.6 | -0.77 | -1.5 | -0.03 to -0.11 |
| 2 | Pulse jet | no upright panel; painted slope (-0.30, 0.84) / (-0.53, 0.40) | 63 | 0.25 | y about -0.30, z 0.84 | 0.37 at -0.3, 0.30 at -0.5 | closed deck -0.54 | -14.5 | -0.27 to -0.70 |
| 3 | Shinden | (-0.22, 0.92) / (-0.67, 0.65) | 33 | 0.25 | y -0.20, z 0.91 | sloping ledge: 0.48 at -0.4, 0.40 at -0.5, 0.32 at -0.6 | -0.68 | -8 | -0.19 to -0.43 |
| 4 | Shinden-Kai, today's seat | (0.00, 0.92) / (-0.43, 0.65) | 33 | 0.25 | y 0.00, z 0.92 | ledge: 0.45 at -0.2, 0.37 at -0.3, 0.29 at -0.4 | -0.44 | **-0.5** | 0.00 to -0.19 |
| 5 | Stealth | (-0.18, 0.88) / (-0.65, 0.78) | 13 | 0.20 centre, 0.47 with side faces | y -0.16 to -0.20, z 0.88 | ledge: 0.46 at -0.5, 0.33 at -0.6 | sloping deck -0.63 to -0.81 | -10 | -0.15 to -0.50 |
| 6 | Me-262 | (-0.09, 0.63) / (-0.43, 0.50); below it a flat wall at z 0.53 | 21 | 0.2 top, 0.32 bottom | y -0.09, z 0.63 | 0.41 | -1.13 | -7.5 | -0.11 to -0.40 |
| 7 | F4U, today's seat | (-0.10, 0.30) / (-1.08, 0.30) | 2 | 0.2 top, 0.36 below | y -0.10, z 0.30 | 0.43 | -1.08 | -4.5 | -0.10 to -0.30 |
| 8 | Autogyro, PILOT_SEAT.md seat (not in use) | none | - | - | none | none | no tub; narrow body top -0.68 to -1.08, pod -1.4 | -18 | -1.02 to -1.23 |

Canopy frames: Bf-109 bow at z 0.39-0.47, roof 0.19 above; Swordfish frame at z 0.48-0.65, upper wing above; Pulse jet bow at z 0.31-0.39, windscreen frame 0.55-0.84; Shinden and Kai bow at z 0.41; Stealth posts at z 0.45-1.1, roof 0.77 above; Me-262 posts at z 0.33-0.67; F4U bow at z 0.28-0.31. The Autogyro has none.

## Today's layout, item by item (O: `check.py today.ini` and the pictures)
Nothing blocks the view over the nose in any aircraft.

| # | gauges | stick | throttle | pedals |
|---|---|---|---|---|
| 0 | 2-3 cm behind the panel face | foot inside the foot of the panel | good | inside the body, beyond the panel |
| 1 | 14 cm behind the face | foot 23 cm under the floor; top goes through the panel when pushed | half in the left wall | inside the body |
| 2 | float 5-14 cm in front of the slope, partly above its top edge | lower half under the deck (foot 45 cm below it) | under the deck | inside the body |
| 3 | float about 20 cm in front of the panel | foot 27 cm under the floor | half in the left ledge | inside the body |
| 4 | 1-6 cm in front of the panel, but on its lower half | lower half under the floor (foot 51 cm below it) | inside the left ledge | inside the body |
| 5 | float 16 cm in front of the panel | foot 21 cm under the deck | quarter in the left ledge | inside the body |
| 6 | 15 cm behind the panel | floats 18 cm above the floor; goes through the panel when pushed | good | beyond the wall |
| 7 | 40 cm behind the panel | all of it behind the panel wall | half behind the panel wall | behind the wall |
| 8 | in front of the nose skin, in the air | through the nose skin | through the nose skin | inside the nose |

## Proposed numbers (only the keys that change)
Gauges sit 2-4 cm in front of the face, with the same lean. Where `scale` is not 1 the four tile offsets are multiplied by it too, because `scale` changes the tile size but not the spacing. One `ctl_scale` sizes the stick, lever and pedals together; it is set so the top of the stick stays 20-48 cm below the eye (20 only in aircraft 4) with its foot on the floor.

| # | x | y | z | tilt | scale | stick x/y/z | thr x/y/z | ped x/y/z, travel | ctl_scale | other | reason |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | 0 | -0.20 | 0.69 | 21 | 1 | 0/-0.91/0.27 | -0.37/-0.58/0.25 | 0.16/-0.87/0.34, 0.03 | 0.7 | | panel face; stick on the floor before the panel foot (z 0.44) |
| 1 | 0 | -0.22 | 0.56 | 15 | 0.9 | 0/-0.77/0.24 | -0.30/-0.53/0.25 | 0.16/-0.74/0.34, 0.03 | 0.6 | offsets x 0.9 | closer panel, so smaller tiles; floor 0.77 below; wall 0.33 |
| 2 | 0 | -0.345 | 0.715 | 63 | 1 | 0/-0.54/0.26 | -0.25/-0.51/0.22 | parked: ped_z -60 | 0.4 | | on the painted slope; deck 0.54 below leaves room for a short stick and no foot well |
| 3 | 0 | -0.33 | 0.86 | 33 | 1.15 | 0/-0.68/0.36 | -0.33/-0.54/0.33 | 0.16/-0.64/0.54, 0.03 | 0.55 | offsets x 1.15 | panel farther away, so larger tiles; lever on the ledge |
| 4 | 0 | -0.12 | 0.83 | 33 | 1 | 0/-0.44/0.36 | -0.30/-0.33/0.33 | parked: ped_z -60 | 0.35 | | today's low seat: floor only 0.44 below |
| 4 fixed seat | as aircraft 3 | | | | | | | | | | same cockpit |
| 5 | 0 | -0.29 | 0.84 | 13 | 1 | 0/-0.72/0.38 | -0.36/-0.565/0.35 | 0.15/-0.75/0.58, 0.03 | 0.6 | | centre panel is only 0.40 wide, so no larger tiles |
| 6 | 0 | -0.20 | 0.565 | 21 | 0.85 | 0/-1.13/0.26 | -0.36/-0.62/0.25 | 0.17/-1.08/0.40, 0.03 | 0.95 | offsets x 0.85, stick_pitch 14 | deep tub, wall at z 0.53: less stick travel |
| 7 | 0 | -0.155 | 0.275 | 2 | 0.5 | 0/-1.08/0.13 | -0.38/-0.62/0.11 | 0.17/-1.03/0.18, 0.02 | 0.9 | offsets x 0.5, stick_pitch 8, thr_arc 25 | all that fits before a wall at 0.29 m |
| 7 fixed seat | 0 | -0.21 | 0.65 | 2 | 1 | 0/-1.08/0.34 | -0.38/-0.62/0.28 | 0.17/-1.03/0.52, 0.04 | 0.95 | stick_pitch 14 | normal distance |
| 8 fixed seat | 0 | -0.36 | 0.65 | 30 | 1 | 0/-0.92/0.32 | -0.28/-0.72/0.28 | 0.15/-1.04/0.70, 0.04 | 0.7 | | no panel: gauges and lever must float; kept below the view ahead |

## What the ini cannot do (needs code)
1. Seats: add a row for aircraft 8 (-1.30 / 0.56, pilot node 10, 149 prims), correct row 4 to 3.42 / -0.16, and consider row 7 at -1.63. Seat and layout must change together.
2. Hide one part. Aircraft 2 and 4 have no room for pedals; `ped_z = -60` parks them 60 m behind the player as a stopgap. A `ped_on` key is cleaner.
3. Separate sizes: one `ctl_scale` covers the stick, lever and pedals, so a short stick also means a small lever.
4. Follow the world size: the plane grows with the live world size (hold L3), the dash does not. These numbers fit 1.25 only (I, from the code).
5. Move the ACROBATIC POINTS counter: it belongs to `skyo_vr_hud.ini` (pitch -38) and hangs over the panel or stick in every cockpit.

## Limits and unverified
- Pictures are offscreen, left eye, 100 x 100 degrees, shortly after take-off in the run-15 mission (fields about 8370-8870). The "today" pictures are mostly still on the take-off run and the "proposed" ones just airborne (pitch -2 to +10 degrees), not trimmed level flight; the cockpit itself does not change with attitude. "Today" and "proposed" come from the same run, about 6 s apart.
- Comfort, reach, reading distance and stereo depth are untested (headset only). Gauges at 0.28-0.33 m in the F4U are probably too close to look at comfortably (G).
- Slots 0-2 are customisable. Only the parts on the replay's memory card were measured; another body or canopy may differ.
- Grazing contacts left by `check.py`: the Stealth lever plate (1 %) and its pedals at full travel (5 %), the Autogyro stick foot (7 %) and pedals at full travel (5 %).
- Picture sheet 4 (corrected seats) used env trims (`SKYO_VR_SEAT_Z` / `_Y`) and, for the Autogyro, a test patch that empties pilot node 10 (`1 01EF96F4 2 0`). The code for this does not exist yet.
- The node list drawn per aircraft came from the earlier i3 RAM dumps, not from these runs.
- `docs\MODELS.md` gives the quad vertex order as 0,1,3,2. For these models it is 0,1,2,3: the first order gives folded quads in over 99 % of cases for aircraft 1, 2, 6 and 7 (O). `tools\cxm_export.py` has the same error.
- `docs\MODELS.md` and `docs\NEAR_PARTS.md` say there is no cockpit opening or panel. That does not hold from the per-aircraft seats (O).

## B21 (builder, 2026-12-15): the per-aircraft layouts and the corrected seats are in the code (skyo_rg only; not tested in a headset)
O = seen in the offscreen runs of `build\inv_dash\` (replay of run 15, left eye, 100 x 100 degrees, right-stick trim off).

What changed:
- **Seats** (`vr_bridge.cpp`, `kSeats`): Shinden-Kai 3.42 / -0.16, F4U -1.63 / -0.03, Autogyro (aircraft 8) -1.30 / 0.56 with its pilot hidden. The old table is kept as `kSeatsOld`. `SKYO_VR_SEAT_V2=0` = the old three seats (Kai 3.44 / -0.36, F4U -1.33, Autogyro on the old single seat 1.4 / -0.35, pilot not hidden).
- **Autogyro pilot**: found by signature like the others, not by pool index: a bucket-0 node whose primitive list holds exactly 149 primitives in total, groups of any type (O: in the replay it is pool entry 10 = 12 type-3 prims + 137 of other types; list at 0x1EF96F2). The number is the one I-12 gave; a false hit by another 149-prim own-aircraft node is possible but none was seen (U).
- **Layouts**: `external\ps2-native-recomp\skyo_vr_dash.ini` now has a COMPLETE `[plane N]` section (all 28 keys) for aircraft 0-8 with the plane name in a comment, the numbers of `build\inv_dash\skyo_vr_dash_proposed_seatfix.ini`. UFOs (9-10) use the shared defaults. `[plane 4 oldseat]` and `[plane 7 oldseat]` are the "today's seat" layouts from `skyo_vr_dash_proposed.ini` (with `ped_on = 0` instead of `ped_z = -60` for 4). The runtime writes the same text when no ini exists (`vr_dash_default_planes.h`, generated from the shipped ini); the first run now also reads the file it just wrote.
- **How seat and layout belong together**: when the seat in use is not the v2 seat (`SKYO_VR_SEAT_V2=0`) for aircraft 4, 7 or 8, the section `[plane N oldseat]` is used instead of `[plane N]`; if it does not exist (aircraft 8: I-12 had no layout for that seat) the shared defaults are used. Other aircraft are not affected by the seat switch.
- **`ped_on`** (default 1; 0 = no pedals). Set to 0 for aircraft 2 and for 4 on the old seat; `ped_z = -60` is gone. With the v2 seat, aircraft 4 uses the Shinden layout and has pedals (O).
- **World size**: the whole dash frame (panel, tiles, stick, lever, pedals) is scaled about the seated eye by world size / 1.25 (`dash_base()`), so it is unchanged at 1.25 (O: log `dash x1.000`) and grows with the aircraft. Live: it reads the current world size each frame (hold L3). `SKYO_VR_DASH_WORLD=0` = fixed size as before.
- **Log line** at every aircraft change (and after an ini reload): `[skyo-vr] dash: aircraft N (name) | seat v2 table z .. y .. | ini section [plane N] (28 keys) | world size 1.250 (dash x1.000) | panel ...`.

Switches: `SKYO_VR_SEAT_V2=0` (old seats and old-seat layouts), `SKYO_VR_DASH_PLANES=0` (ignore every [plane] section: the shared layout), `SKYO_VR_DASH_WORLD=0` (no world-size following).

Checks (O):
- Pictures `docs\pilot_seat_images\b21_planes_1_*.png` to `_3_*.png` (all nine, left = I-12's proposed pictures, right = this build): they agree. Pulse jet has no pedals; Kai, F4U and Autogyro use the code's seats and the Autogyro pilot is gone.
- `check.py` on the shipped ini with the three corrected seats gives exactly the result of the seatfix ini (`build\inv_dash\check_b21.txt`); the only difference is that the pedals of aircraft 2 are no longer drawn. No gauge, stick or lever is hidden by the body; the grazing contacts of "Limits" remain (Stealth lever plate 1 %, Stealth and Autogyro pedals at full travel 5 %, Autogyro stick foot 7 %).
- `b21_planes_4_checks_worldsize_reload_switches.png`: Shinden at world size 1.25 and 2.0 (log `world size 2.000 (dash x1.600)`): the controls keep their place in the cockpit; hot reload of `[plane 3] y` -0.33 to -0.15: log `dash ini RELOADED` then a `dash:` line with `y -0.15`, the panel is higher in the picture; `SKYO_VR_SEAT_V2=0` for 4, 7, 8 (log `seat OLD table ... section [plane 4 oldseat]`, `[plane 7 oldseat]`, `defaults (no [plane 8 oldseat] section)`); `SKYO_VR_DASH_PLANES=0` (log `defaults (SKYO_VR_DASH_PLANES=0: sections ignored)`, shared layout).

Unverified: everything in the headset (comfort, reach, stereo depth, the Autogyro eye height); the world-size scaling at a different size was checked at the start-up setting 2.0 (`SKYO_VR_SCALE`), not by changing it live with L3; the F4U gauges at 0.65 m and the Autogyro open frame look as in I-12's pictures; the Autogyro pilot rule (149 prims) in other missions.

## Autogyro, corrected (I-13, 2026-12-15)

Replaces everything above, and the aircraft 8 row of PILOT_SEAT.md. O = observed, I = inferred. Aircraft frame: x right, y DOWN, z nose, model metres.

- **The grey bubble is its own node: node 1** (pool entry 1, record 0x3900A0, list 0x1EF5504 in the replay). One group of 20 type-11 quads, x -0.34..0.34, y -0.75..0.24, z 0.12..2.03 (O). It holds nothing else, so emptying its list hides only the bubble.
- It is drawn opaque, and it is visible from the inside: with it on, the outside view from the seat is fully blocked (O, bottom row of the comparison picture).
- **Node 10 is NOT a pilot: it is the rotor mast** (149 prims, narrow column under the rotor hub, z -1.68..-1.06; side view picture) (O shape, I name). The B21 rule "149 prims" therefore hides the mast. No pilot figure, seat or panel was found among the enabled nodes.
- Inside the bubble: an empty yellow tub (node 0) with side walls, nose wall and a floor at y 0.42 that looks black from above (O).
- **Seat: kSeats z 0.55, y -0.42** (eye at y -0.58; 1.25 m above the floor, about 0.19 m under the bubble top, nose about 1.85 m ahead, at world size 1.25). Chosen from the geometry, as there is no figure to measure.
- **Cheapest way**: the existing hide in `hide_pilot_after_build`, for aircraft 8 with the signature "exactly one group, type 11, count 20" instead of 149 prims. Only entry 1 matches among the enabled own-aircraft nodes in two RAM dumps (O). `pilot_list` mode 4 is tied to 149 in two places. Stop hiding node 10. The old restore on leaving first person then also covers the bubble.
- Translucent is not equally cheap: it needs the node's triangles recognised in vr_mesh.cpp and drawn blended after the world (I, not tried).
- **[plane 8] as tested**: y -0.36, z 0.65, tilt 20, stick_y -1.24, stick_z 0.36, stick_pitch 14, ctl_scale 1, thr_x -0.36, thr_y -0.62, thr_z 0.28, ped_x 0.16, ped_y -1.18, ped_z 0.85, ped_travel 0.05; other keys as shipped. Stick, lever and pedals stand in the tub in the picture; `check.py` was not run on them.
- Pictures (left eye, 100 deg): `docs\pilot_seat_images\i13_autogyro_ahead.png`, `_down45.png`, `_bubble_hidden_top_vs_drawn_bottom.png`, `_side_view_parts.png` (grey-blue = node 1, red = node 10, dots = new and old seat).
- Test: `build\inv_gyro\run.sh`, B21 exe copy, patch `1 01EF5506 2 0`, trims SEAT_Z 1.85 / SEAT_Y -0.98 on the B21 row, HIDE_PILOT=0.

Unverified: the headset view (eye height, looking sideways, back or up, where the mast and rotor are drawn); the live hide and restore in code; other missions.

### B23 (builder, 2026-12-15): the Autogyro seat and the bubble hide are in the code
- `kSeats[8]` = z 0.55, y -0.42; the 149-primitive rule is gone (node 10, the rotor mast, is drawn). `kHideParts[]` in `vr_bridge.cpp` is a per-aircraft list of parts hidden in first person by their primitive-list signature (groups, type, count); row 0 = aircraft 8, one group, type 11, 20 quads = the grey bubble (pool entry 1). It uses the pilot hide's machinery (zero the first group's count in mode 2, restore on leaving mode 2 or after 6 fields without a flight-loop build). More rows can be added for other planes.
- Switch `SKYO_VR_HIDE_BUBBLE=0`: bubble drawn. (Needs `SKYO_VR_HIDE_PILOT` on, which is the default with SHOW_PLANE.) Log: `hide part: Autogyro grey bubble (node 1) hidden in first person (pool entry 1, prim list 0x1EF5504; field N)` and `hide part: ... drawn again (why; field N)`.
- `[plane 8]` set to the tested numbers (ini and `vr_dash_default_planes.h`), other sections untouched.
- Checked (O, offscreen replay, left eye 100 deg, `docs\pilot_seat_images\b23_autogyro_*.png`): ahead, 45 deg down (stick, lever and pedals stand in the tub), 90 deg left (tub wall, a rotor blade tip), behind and up (the mast and rotor are behind and above: nothing in the way ahead), third person with the bubble drawn (camera mode 3). Hide log line seen at field 7319. Not seen live: the restore line on a view change (mode patched for the whole run); the headset.

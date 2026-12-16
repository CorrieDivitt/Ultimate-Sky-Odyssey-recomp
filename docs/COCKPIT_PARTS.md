# Which cockpit parts can be hidden one by one, aircraft 0-7 (I-14, 2026-12-15)

O = observed (model data, RAM dump, log or replay picture), I = inferred, G = guess. No src\ change. Nothing here was seen in a headset.
Aircraft 8 (Autogyro) and the UFOs are not covered.

**Frame of all numbers:** metres from the seated eye (today's v2 seats), x right, y up, z ahead, at world size 1.25.
**Coverage** = share of a window in which the part is the first thing the eye meets, from ray casting the model: wide = 40 deg left/right, 20 up/down; centre = 20 left/right, 10 up/down. Written wide / centre, in %. The glass and the propeller disc are see-through and are not counted.
Scripts and output: `build\inv_parts\` (`parts.py`, `vis.py` = every visible primitive, `scen.py` = what each option clears, `pool.py -a` = draw pool, `ident.py`, `bodyvar.py`, `canbox.py`, `mkpatch.py`).

## Main findings
1. **The windshield and canopy frame is separate from the body in all eight (O).** It has its own one or two nodes, so it can be hidden by emptying node lists, as the pilot is.
2. **All eight have glass, in one or two nodes of its own (O).** It is in draw bucket 0x14F, not in bucket 0x100 where `hide_pilot` looks. Hiding only the frame would leave faint panes of glass hanging in the air (I).
3. **Panel, coaming, side walls, floor and nose all share the one body node (O).** They can only be split by primitive. No gunsight exists in any of them (O, none in the visible primitives).
4. **The frame is what is worth hiding; the nose alone is not (O).** Hiding the frame clears 6 to 41 points of the wide window. Hiding nose and propeller clears 0 to 4 points, because the panel and frame stand in front of them.
5. Hiding the panel alone clears nothing: you then look into the inside of the nose (O). Panel and nose only make sense together.

## Parts per aircraft
Glass bounds are in the last column. "Body" = the fuselage node that must stay.

| # | aircraft | windshield + canopy frame: nodes (primitives), bounds | coverage | glass node (bucket 0x14F) |
|---|---|---|---|---|
| 0 | Bf-109 | 23 (50): x +-0.46, y -0.28..0.20, z 0.45..0.80 (windshield, 34 prims) and z -1.06..-0.51 (rear, 16); 24 (64): hood, z -0.51..0.47 | 23: 25.0 / 44.4; 24: 12.1 / 0 | 27 (9), windshield and rear, z -0.94..0.74; 28 (6), hood, z -0.45..0.42 |
| 1 | Swordfish | 11 (17): x +-0.40, y -0.27..0.17, z 0.20..0.66 | 11.8 / 5.3 | 15 (8), z 0.23..0.64 |
| 2 | Pulse jet | 23 (27): z 0.30..0.86 (11 prims) and z -1.09..-0.26 (rear, 16); 24 (2): roof rails, z -0.26..0.30 | 23: 36.8 / 28.9; 24: 1.1 / 0 | 26 (14), windshield and rear, z -1.09..0.86; 27 (4), hood, z -0.27..0.30 |
| 3 | Shinden | 2 (40): x +-0.50, y -0.41..0.21, z 0.41..0.92 (28) and z -0.90..-0.39 (rear, 12); 3 (30): hood, z -0.42..0.41 | 2: 33.4 / 30.1; 3: 9.4 / 0 | 13 (10), z -0.90..0.85; 14 (4), z -0.35..0.36 |
| 4 | Shinden-Kai | 2 (40): z 0.43..0.95 and rear; 3 (30): hood | 2: 32.8 / 28.9; 3: 13.1 / 0 | 14 (10), 15 (4) |
| 5 | Stealth | 4 (30), one piece: x +-0.95, y -0.84..0.84, z -1.21..1.48 | 30.3 / 31.4 | 14 (10), x +-0.86, y -0.67..0.63, z -1.05..1.36 |
| 6 | Me-262 | 1 (14): windshield, x +-0.40, y -0.36..0.17, z 0.53..1.14; 3 (14): hood, z -2.26..0.70 | 1: 6.9 / 9.7; 3: 3.8 / 2.8 | 2 (4), windshield, z 0.58..1.09; 4 (16), hood, z -1.40..0.67 |
| 7 | F4U | 4 (8): windshield, x +-0.44, y -0.43..0.35, z 0.67..1.30; 5 (16): hood, z -0.55..0.67 | 4: 5.6 / 10.1; 5: 1.6 / 0 | 2 (4), windshield, z 0.69..1.25; 3 (8), hood, z -0.44..0.66 |

| # | body node (prims) | panel face and coaming: primitive indexes, bounds | coverage | nose / cowling top | propeller |
|---|---|---|---|---|---|
| 0 | 59 (331) | 33, 34, 94, 98, 99: x +-0.47, y -0.91..-0.04, z 0.44..0.81 | 26.4 / 24.6 | 237 prims, z 0.44..3.53; hidden behind the frame's lower bar: 0 / 0 | blades 31 (63): 1.1 / 4.3; hub 34 (36): 0; disc 32 (48, bucket 0x14F) |
| 1 | 25 (153) | 103 (face), 9, 16 (sides), 2 (yellow coaming): x +-0.40, y -0.77..-0.03, z 0.44..0.66 | 22.8 / 17.0 | 72 prims, z 0.44..3.67: 1.2 / 4.4; engine 67 (120): 0.1 | blades 18 (40): 0.5 / 2.1; hub 21; disc 19 (80) |
| 2 | 62 (303) | 284 (slope), 86, 87 (sides), 283, 95 (lip): y -0.53..-0.26, z 0.39..0.86 | 2.3 / 0 | 113 prims, z 0.38..2.74: 0.8 / 0 | none ahead |
| 3 | 17 (371) | 363, 125: x +-0.27, y -0.67..-0.21, z 0.65..0.92 | 3.9 / 0 | 40 prims, z 0.89..5.47: 0.7 / 1.5; foreplanes 4, 5, 15, 16: 4.2 / 0 | behind |
| 4 | 18 (433) | 168, 142: same shape, z 0.67..0.95 | 3.6 / 0 | 40 prims: 0.9 / 1.4; foreplanes 5, 6, 16, 17: 4.3 / 0 | jet |
| 5 | 5 (338) | 252, 240, 251: x +-0.47, y -0.82..-0.15, z 0.54..0.89 | 17.0 / 1.9 | not visible over the panel: 0 / 0 | jet |
| 6 | 23 (304) | 253 (face), 94 (wall under it): x +-0.40, y -1.13..-0.09, z 0.50..0.63. The panel box is a loose piece of 4 prims, 41..253 | 17.1 / 10.9 | 162 prims: 0.1 / 0.4 | jets in wing nodes 19, 20 |
| 7 | 1 (259) | 51 (face), 55 (wall under it): x +-0.44, y -1.08..-0.10, z 0.65..0.67. The panel box is a loose piece of 4 prims, 51..54 | 12.9 / 6.1 | 102 prims, z 0.65..5.45: 1.4 / 5.8 | blades 25 (78): 2.5 / 8.9; hub 26; disc 0 (48) |

**Side walls and floor** (body node, 0 % of the forward window; only seen when looking down): 0: 274, 291, floor 286, 277, 93, 95. 1: 92, 93, floor 46. 2: 282, 285, deck 286. 3: 135, 136, floor 138. 5: 242, 249, 178, 179, floor 250. 6: 93, 95, floor 96. 7: 162-165, floor 161, 160. Not listed for 4 (same cockpit shape as 3, other index numbers). No reason to hide them.

**Struts and upper wing, Swordfish only:** node 46 (181) holds the upper wing AND the struts, as separate unconnected pieces: wing 0..116 (5.8 wide), slanted struts 44..48 and 49..58 (3.7), single-quad struts 59 and 60 (1.3), centre struts 141..156 and 157..180 (1.8). They split cleanly by piece. Hiding the whole node removes the upper wing, the outer struts and everything attached.

## What each option clears
Share of the window that is open sky or world, wide / centre, in % (O, ray cast; glass not counted).

| # | today | frame hidden | nose + propeller hidden | panel hidden | frame + nose + prop | frame + nose + prop + panel |
|---|---|---|---|---|---|---|
| 0 | 35 / 27 | 70 / 63 | 37 / 31 | 35 / 27 | 72 / 71 | 100 / 100 |
| 1 | 51 / 60 | 57 / 60 | 52 / 63 | 51 / 60 | 58 / 64 | 72 / 67 |
| 2 | 59 / 71 | 97 / 100 | 60 / 71 | 59 / 71 | 98 / 100 | 100 / 100 |
| 3 | 48 / 68 | 86 / 99 | 49 / 70 | 48 / 68 | 88 / 100 | 91 / 100 |
| 4 | 45 / 70 | 87 / 99 | 46 / 71 | 45 / 70 | 88 / 100 | 91 / 100 |
| 5 | 53 / 67 | 83 / 98 | 53 / 67 | 53 / 67 | 83 / 98 | 100 / 100 |
| 6 | 72 / 76 | 83 / 89 | 72 / 77 | 72 / 76 | 83 / 89 | 100 / 100 |
| 7 | 76 / 69 | 83 / 77 | 80 / 84 | 76 / 69 | 87 / 94 | 100 / 100 |

The Swordfish gains least from the frame: its upper wing and struts are the rest.

## Can shared parts be split, and how reliably?
- **By primitive index: exact, but per body.** In the customisable planes 0-2 the panel has other index numbers in other bodies: Bf-109 body 59: 33, 34, 94, 98, 99; body 22: 32, 33, 93, 97, 98; body 84: 35, 36, 95, 99, 100. Swordfish body 25 and 52: 2, 9, 16, 103; body 10: 2, 13, 20, 111. Pulse jet: the same in 22, 62 and 87 (O).
- **By position: the one to use.** The panel primitives have the same corner positions in every body variant of 0, 1 and 2 (O, matched to 1 mm). A rule on the corners in the seat frame therefore finds them whichever body is fitted. The same goes for the canopy: in planes 0-2 the nodes that lie wholly inside a box round the seat (x +-0.55, y above -0.45, z -1.3 to 1.0) are exactly the canopy parts, fitted or not (O): Bf-109 23, 24, 27, 28, 60, 61, 64, 65, 85, 86, 89, 90; Swordfish 11, 15, 26, 27, 31, 32, 53, 56; Pulse jet 23, 24, 26, 27, 63, 64, 66, 67, 88, 90, 91. Which of them belong to which hangar canopy was not worked out, and is not needed.
- **By texture:** not examined. **By strip:** there are none; the lists hold single triangles and quads (O).
- **The nose by position** ("every body primitive wholly ahead of the foot of the panel") works in all eight in the ray test, but 6 to 21 body primitives in aircraft 0, 1, 3-6 run past that line and stay. They are low hull sides, below the forward window when the panel is there.

## Recommended method (not built)
0. **End a list at count 0, not at type 0.** `tools\cxm.py` stops at type 0, but type 0 is a valid group (plain triangles) and the game stops at count 0. The tool therefore shows five glass nodes as empty (O: Bf-109 27, Pulse jet 26, Stealth 14, Me-262 2, F4U 2). No frame or body node fitted here has a type-0 group, so the coverage numbers are not affected.
1. **Frame and glass: empty the node lists, as `hide_pilot` does**, including its put-back when the camera leaves first person. Needed change: also accept bucket 0x14F.
2. **Recognise a node by its list address, not by a primitive count.** `list address - model base` equals the node's entry in the model's own list table. All bucket-0x100 entries in all 61 RAM dumps checked are identified this way (O). In the one case where the pool number had moved (Shinden-Kai pilot at pool 22, not 19), the logged list 0x1EF8A48 is still node 19's list (O). The node RECORD address moves with the pool number, so it must not be used.
3. **Panel and nose: make single primitives empty in the same RAM list** by setting all their corner numbers to the first one, and put the old numbers back afterwards. It uses the model's own data, so it is exact and needs no guessing in the renderer. See the F4U test below.
4. **Skipping in `vr_mesh.cpp` is second best** (I): it gets the finished triangles without node numbers, so it would have to recognise parts by position every frame, and close parts change with head and flaps.

## Options that make sense to a player
| option | hides | remarks |
|---|---|---|
| **Windshield: off** (the owner's request) | frame + hood + glass: 0: 23 24 27 28; 1: 11 15; 2: 23 24 26 27; 3: 2 3 13 14; 4: 2 3 14 15; 5: 4 14; 6: 1 2 3 4; 7: 2 3 4 5 (planes 0-2: by the box rule) | the best gain; leaves an open cockpit with its rim |
| **Propeller: off** | 0: 31 32 34; 1: 18 19 21; 7: 0 25 26 | small; own nodes, so nearly free to add. Planes 0 and 1 have other propeller nodes when customised |
| **Clear view: everything ahead off** | windshield + propeller + nose + panel | gauges float; opens a hole in front of the feet (see below), so it looks like a special mode, not a tidy cockpit |
| Swordfish only: **struts / upper wing off** | pieces of node 46 | only if the owner misses sky there |

Not worth offering: nose alone (0 to 4 points), panel alone (shows the inside of the nose).

## What you would see
- **Gauges without a panel:** they stay where they are and float in the air, because they are our own tiles, drawn over everything (`SKYO_VR_DASH_DEPTH=0`). See the F4U picture.
- **Holes:** hiding the frame opens none (I, from the ray cast: behind it there is only outside, body, propeller or wing). Hiding the panel alone shows the inner side of the nose in all eight, because the game draws both sides of a face (O in `docs\NEAR_PARTS.md`). Hiding panel and nose opens the aircraft in front of your feet: in the F4U the wing roots, a gap and the ground below show (O). The other aircraft were not run. Keeping the nose primitives below about the floor height would probably close it (G).
- Looking back: in 0, 2, 3, 4 and 5 the frame node also holds the part behind the head, so that goes too.
- The outside views keep the whole plane if the put-back of `hide_pilot` is reused (O for the pilot, I for these nodes).

## Proof pictures (offscreen, left eye, 100 x 100 degrees, run-15 replay)
Before = the earlier runs `build\inv_dash\out\d_0` and `d_5`; after = the same exe, inputs and settings plus place-1 patches that set each list's first count to 0. The RAM at the end of each "after" run has the counts at 0 (O).
- `docs\pilot_seat_images\i14_1_bf109_windshield_hidden.png`: Bf-109, nodes 23, 24, 27, 28. Frame and hood gone; panel, coaming, gauges, stick, walls and floor unchanged; no holes seen (O).
- `docs\pilot_seat_images\i14_2_stealth_windshield_hidden.png`: Stealth, nodes 4 and 14. All posts gone, body unchanged, no holes seen (O). Before and after are 8 and 23 fields apart (8372 / 8364, 8504 / 8481), so the flight differs slightly. For part of this run another helper's replay was running at the same time.
- In the Stealth picture a pale film with a straight edge remains on the right although the glass lists are empty. It moves and changes between frames, so it is not the canopy (O). It looks like a smoke or mist sprite (G).
- `docs\pilot_seat_images\i14_3_f4u_all_ahead_hidden.png`: F4U, nodes 0, 2-5, 25, 26 empty plus the panel and nose primitives of body node 1 made empty one by one. Primitive-level hiding works: walls, floor and wings are whole (O). The view ahead is clear and the gauges float. **It opens a hole:** where the nose was you see the inner ends of the wings with a gap between them and the ground through it (O).

## Limits and unverified
- Nothing was judged in a headset. The outside views were not run with these parts hidden.
- Coverage comes from the model with today's fitted parts (the replay's memory card). In planes 0-2 the other canopies, bodies and propellers were only checked for position, not for coverage. Swordfish wing variants were not checked.
- Coverage counts the propeller blades standing still; how the game draws them at speed was not checked.
- Whether the aircraft's ground shadow uses the same lists was not checked; it could lose the hidden parts in first person.
- The list-address rule was tested where the pool number had moved only on the one logged case (aircraft 4, entries 22 and 23).

## B24 (builder, 2026-12-15): the first-person "hide parts" view is in the code (scratch build skyo_rg only)
- **Two views, one control.** Each aircraft has "everything shown" (as before: pilot figure and Autogyro bubble hidden) and "modified" (also the parts of its `hide` list). Toggle: **short L3 press** on the pad (down and up within 0.7 s, right stick not moved; L3 + right stick stays world size / fog), **HOTAS button 4** (the owner's `hotas.ini` has `button4 = l3` added: free in the T.Flight map, buttons 1-3 and 9-12 are used; a short press = toggle, held with the hat = world size), **key F7** (GetAsyncKeyState, works without focus; `SKYO_VR_HIDE_PARTS_KEY=<virtual-key>` changes it, 0 = no key). Why L3: the game does not read it, our code only uses it together with a moved stick; R3 is already the view reset. The game never sees L3 while the feature is on. F9 (recentre), F1/F2/F5/F8/F11 (program) are taken.
- **Start state / switch:** `SKYO_VR_HIDE_PARTS` unset = on, starts "everything shown"; `=1` = on, starts modified; `=0` = no feature, no button, no key. Needs `SKYO_VR_SHOW_PLANE=1` (default). First person only: the outside views always get every part back.
- **Ini:** `hide = frame glass` in each `[plane N]` of `skyo_vr_dash.ini` (hot-reloaded) and in `vr_dash_default_planes.h` (planes 0-7; 8 has none: the bubble is hidden in both views). Names: `frame`, `glass`, `propeller` (aircraft 0, 1, 7), `struts` (Swordfish node 46 = upper wing AND struts, one node). Unknown names: logged and ignored; empty = nothing; no key = built-in frame + glass for 0-7. Read only while the dash or virtual stick is on.
- **Recognition:** pool entry (bucket 0x100 or 0x14F) -> node number = its list address's place in the model's own list table; the node's total primitive count (walk until count 0) must equal the table row (aircraft, node, prims) in `kHpRows` (`vr_bridge.cpp`), else the log says `node N NOT recognised ... left drawn`. Frame vs glass comes from the bucket. Rows for the fitted canopies of 0-2 and for 3-7 were checked against RAM dumps (counts all agree with the table above). The unseen hangar canopies of 0-2 (nodes 60 61 64 65 85 86 89 90 / 26 27 31 32 53 56 / 63 64 66 67 88 90 91) are accepted by node + count only (I, never seen fitted). Glass-bucket nodes of 0-2 in no row are logged and left drawn. Only parts whose model is the own bucket-0x100 model are touched.
- **Hide = first group's count 0** (as the pilot); put back on toggle, on leaving first person, on an aircraft change, when the ini list changes, after 6 fields without a flight-loop camera build (menu, results, hangar, pause) and a check that the list is still ours. Rewritten lists are never written to.
- **Log lines:** `hide parts: first-person view switched to MODIFIED / EVERYTHING SHOWN by <a short L3 press | the key | the scripted test press> (field N)`; `hide parts: aircraft N (Name): K part list(s) hidden in first person: frame: node 23, node 24; glass: node 27, node 28 (reason: ...; field N)`; `... K part list(s) drawn again, J already rewritten by the game (reason: ...; field N)`; `hide parts: aircraft N (Name) hide list from the ini: mask M`.
- **Test switch:** `SKYO_VR_HIDE_PARTS_TEST=<field>,<field>` = a scripted press at those fields.
- **Known limit:** the lists are in the model, shared by every aircraft of the same model: a rival aircraft of the same type would lose its frame and glass in the modified first-person view (not checked whether rivals exist). Aircraft 0-2: other body or canopy variants were not seen live.
- **Checked (O, offscreen, skyo_rg, left eye 100 deg):** sheets `docs\pilot_seat_images\b24_hide_parts_<0-7>_<name>.png` (shown / modified, ahead and 45 deg down; toggle by script at field 8600), plus `b24_hide_parts_third_person_after_toggle.png` (Swordfish, mode 3 after a toggle: whole plane, shadow on the ground). Hide log lines for all eight aircraft. No holes seen. Left over in the modified view: Swordfish upper wing and struts (option `struts`), Shinden-Kai wing stubs, the panel and tub. Pulse jet logs `glass-bucket node 31 (16 prims) not recognised: left drawn` (not a canopy node; harmless). The pale film of the Stealth picture of I-14 did not show. Ground shadow: only seen in the one third-person picture, which is the complete view; the shadow in first person was not examined.
- **Live restore (O):** replay of run 37 (`saves\states\run_2026-12-15_19-03-12`; the replay diverges from frame 15 on this exe, so it is a different flight: Swordfish, then Pulse jet) with scripted toggles at 3500 / 3900 / 8500 / 8800: hidden on entering first person, `drawn again` on toggle to shown, hidden again on toggle, `drawn again (camera left first person; field 9256)`, `(no flight-loop camera build for 6 fields ...; field 11583)`, a change of aircraft 1 -> 2 with its own hide line, 0 lists ever found rewritten. Log: `build\inv_b24\out\r37\stderr.txt`. Scripts: `build\inv_b24\` (`run.sh`, `run37.sh`, `sheet.py`).
- **Not verified:** a real L3 press, HOTAS button and F7 key (the test press shares the same function, `hp_toggle`); hot reload of the `hide` key and the unknown-name log; propeller and struts names in a run; the hangar canopy variants of 0-2; the headset; rival aircraft.

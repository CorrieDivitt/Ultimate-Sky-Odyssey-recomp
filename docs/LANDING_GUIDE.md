# The landing guide (yellow / orange / red stripes before the runway): in the Japanese trial, emptied out in retail (I50, 2026-12-16)

O = observed in code or data, I = inferred, G = guess. Static reading of the trial disc PCPX-96314 (ELF dated 30 Nov 2000, gp 0x28B6F0), the USA retail ELF
(`SLUS_201.34` 1.10, gp 0x289570) and the Sep 2000 prototype ELF. **No game run was made**, of the trial or of retail.

## Answer
- O: the trial has a routine set for it. Its own text calls it "the orange frames": "Follow the orange frames to land." The code's colours, the pulse and the gear message match the owner's screenshot (I: same thing).
- O: retail does not have the routine. The slots are still there, but empty: effect class 0xA1 has update 0x19BA50 and draw 0x1AFBC8, both a bare return, and no direct call that creates class 0xA1 was found.
  Object type 0x92 (0x17D6C0) is a short generic model routine instead of the guide. The prototype has the same generic / empty object routines for types 0x91 to 0x9E.
- So there is **no flag to turn on in retail**. The first version of this page said "not in retail"; that stands. It also called the stripes ground paint and the release unknown; both were wrong.

## How the trial does it (trial addresses)
| part | address | what it does |
|---|---|---|
| set-up at flight start | 0x1F7D20 (from 0x1410A0) | O: only if the aircraft index 0x28614C is 0, 1 or 2 and the stage 0x2850AC is 4 or 7. Creates object 0x91 (take-off help) and 0x92 (landing help). No test of the training mode here |
| landing help | 0x17E6B0 | O: a sequence by distance from the aircraft to the goal runway's centre (id at 0x3889E0): under 2200 "press the button to lower your landing gear", then the stripes, then under 1800 with the gear state set "follow the orange frames" (with the air brake and throttle buttons), and on stage 7 "the guide ends here". Going beyond 2500 resets it. On both stages the take-off point is more than 2500 from the goal runway, so it shows only on arrival |
| stripes, create | 0x17E828 to 0x17E97C | O: 25 effects of class 0xA1. Start at the runway centre, heading 135 degrees (stage 4) or 90 (stage 7), first step 200, then 60 apart; each step turns the path by pitch +0.8 / yaw +0.6 degrees (stage 4) or +0.6 / +0.9 (stage 7). Constants at 0x263D10 |
| stripe, update | 0x19D5B0 | O: colour red 255, blue 96, green 191 - 64 x sine, one cycle in 64 counts, each stripe 8.5 counts after the last: a wave from yellow to red-orange. Removed when the aircraft is more than 2500 from the goal runway |
| stripe, draw | 0x1B1A48 | O: one flat plate, 40 by 30, no texture, normal alpha blending (0x44); alpha rises from 0 at the runway end to 204 at the far end (128 = solid); skipped beyond 2000 from the view |
| button icons | 0x1F7DE0 (0x1F7E28, 0x1F8180) | O: pulsing pad buttons and sticks beside the message |
| message box | 0x1F83B0 | O: prints the text with the right button name for the pad set-up |

- I: this is a curved **path in the air**, not paint on the ground: it climbs to roughly 250 (stage 4) or 190 (stage 7) at about 1600 from the runway centre. Calculated from the constants, not seen.
- O: on stage 4 the heading (135) is the goal runway's own axis and the first step (200) is about half its length (about 396), so the path starts at the runway's end.
- I: units are metres and the 25 stripes appear one per game frame (the counter's increment was not read).
- O: the trial's in-flight tutorial messages belong to the same system: object 0x91 gives the take-off ones (throttle, ease the nose up, raise the gear), object 0x92 the landing ones.
- O: object 0x9E (0x17EB18, empty in retail; made by 0x137F28) is another trial-only routine that steers the aircraft's angles. Not followed up.

## Ways to show the game's own guide in the USA version
| way | verdict |
|---|---|
| a. change a word or flag in retail | Not possible (I, strong): nothing behind the flag |
| b. call a leftover routine in retail | Not possible: the leftovers are bare returns (O) |
| c. take the code from the player's own trial disc at set-up | Possible in principle, large and fragile (I): the routines must be moved to new addresses, every call and data address changed to its retail partner, and the game recompiled. Every player would need that rare disc |
| d. the trial's exact numbers and rules, through retail's own effect system | **Best (I).** Everything the stripes call still exists in retail (create 0x19EA80, remove 0x19EB70, runway position 0x1F11D0, distance 0x13F608, move 0x182B50, transform 0x19EF58, draw list 0x19C350), and class 0xA1 is free. Small to medium: about 250 instructions in the trial, as our own code behind a switch, off by default. Players need only the USA disc |

- Stage 4 starts at the same place and has the same goal runways (0x1001, 0x1002) in both versions (O). Stage 7 uses the same goal runway ids (0x1015, 0x1016) in both (O); the runway records' first corner coordinates are identical too.
- I: d would not touch flight, score or save code. It uses up to 25 effect slots; whether that crowds out other effects is unchecked.
- Faithful means stages 4 and 7 and three aircraft only. Other missions would need a heading and curve per runway, which the trial does not have: that would be our addition.
- Retail still has "Lower your landing gear." in English. The "orange frames" line was not found in retail: leave it out or translate it.

## What retail has in the same place
- O: training = mode word 0x283F7C == 3. Seven lessons, update functions in table 0x25BFF0: 0x14E870 (take-off, turn, landing), 0x14EE60, 0x14F360, 0x14F698,
  0x14F9C0 (carrier), 0x14FD40 (supply drop), 0x1501A8 (test flight in a special aircraft). Step counter 0x284278.
- O: lesson 0x14E870 runs the landing as text steps by distance to the airstrip (0x550D38): 2500 m, 2000 m, 1500 m. The 2000 m step is "Lower your landing gear."
  (skipped for aircraft 1, 8, 9, 10). It is plain text: no button name, no button icon.
- O: when the player is told to come in, the lesson writes the goal position 0x382428.., the goal runway id 0x3823E0 and the flag 0x283FAC = 1.
  Direct references found read 0x283FAC only in the lesson pass / fail test (0x15092C) and in the minimap (0x1D4D20). The goal position is read for drawing only by the minimap.
- O: from the seven lessons and the mode's update function, no direct call chain (5 levels deep) reaches the effect creator 0x19EA80 or the world quad routines (0x1B4010, 0x1B4160, 0x1B3918, 0x1B4260).
  Calls through pointers are not covered by this search.

## Where the stripes were looked for in retail (first search)
| place | result |
|---|---|
| Runway list (walker 0x1F0FF0 / 0x1F1008) | O: used by lookups (0x1F1060, 0x1F12A8) and the minimap (0x1D3B78). No world drawing found |
| Effect classes: draw table 0x266310, update table 0x266710 | O: real code in classes up to 0xA0, plus 0xF0 and 0xF3 (made by the weather code: grey line particles); the rest are empty. The Sep 2000 prototype (draw table 0x26BBD0) has the same list; only a few entries differ in code (0x54, 0x6A, 0x7C, 0x92 and stubs). Not every class was read in full |
| GIF tags for flat, untextured shapes (in data and in code) | O: the fixed-colour world ones are a light beam (0x1A2108), a yellow lamp glow (0x1A2448), a ring (0x1A4908), line effects and smoke / sky canvas (0x14A900); the others are the general model, land and sea routines. None read makes a row of separate stripes. A tag built in an unusual way would be missed |
| Colour constants (float, yellow / orange / red) | O: none forms a yellow-orange-red sequence |
| Models (OBJ 378, OBJJ 11) | O: the long flat ones have no yellow, orange or red vertex colours; the 20 m wide ones read are grey embankments (I: railway). Textures were not checked |
| Text (ELF, TEXT.DAT, USA_TXT.RES, both ELFs' Japanese) | O: no guide or button-style gear prompt. A few Japanese lines are left in TEXT.DAT (tanker found: "use the action button to request refuelling"; an instructor scolding), none about landing |

## The debug flag "12 RunWay Disp" is something else
- O: it is bit 0x10 of byte 0x3825CD (flag menu 0x1347A0). In the prototype the same flag prints the id and corner coordinates of the runway under the aircraft as text (0x1F4208).
- O: in retail that print routine is gone and no direct reader of the bit was found. Setting it should do nothing (I).

## Not checked
- Any run. The trial's pictures would need: its own recompiled build in a separate folder, then stage 4 flown (or replayed) back to within 2200 of the goal runway in aircraft 0 to 2.
- The names of stages 4 and 7 and of aircraft 0 to 2, and whether the trial's menu offers both stages.
- The exact sign of the climb, the gear field's meaning, and calls through pointers in retail.
- The Mar 2001 PAL review build and the full Japanese release: either may have the guide too.

## Recreated in our port (B53, 2026-12-16): `SKYO_LANDING_GUIDE`
Re-read of the trial's code (O = observed in code, same ELF as above; nothing was run in the trial). **Corrections to the table above:**
- O: the helper object's frame counter (+0x1A0) is incremented by the object loop (0x183D30) after every update, unconditionally. State 2 sets it to 0 at its end, so the first plate is made with counter 1 and the 25th with counter 25 (the state ends when the counter is 25 or more, after making that plate). So the plates' ids are n x 255 / 30 for n = 1 to 25: **8, 17, 25 ... 195, 204, 212**, not 0 to 204. The alpha therefore runs from 8 to 212 (of 128 = solid; values above 128 are over-bright on the GS, see "Differences").
- O: the colour counter of a plate (+0x24) starts at the plate's id on its first update and goes up by 1 after every update, unless the freeze flag (gp-0x5580 in the trial, 0x283F48 in retail) is set: that is the pulse (the plate's own update never changes it). Green = 191 - 64 x sin(2 pi x counter / 64), red 255, blue 96.
- O: the world's y axis is DOWN (aircraft on the take-off runway: y = -81, the goal runway: y = -220). The path's heading and the climb are both read from the same euler matrix as every other object (roll about z, then pitch about x, then yaw about y, row vectors; positive pitch makes the forward vector point to smaller y = UP; checked against an object in a retail RAM dump). So the path **climbs** 250 m (stage 4: -220 to -470) over its 25 plates. Heading 135 is exactly the goal runway 0x1001's axis (corner 0 to corner 1, +x and -z); stage 7's 90 is the axis of 0x1015 (+x).
- O: the goal position is the mean of the runway record's four corners (x, z) and the record's height (+0x48); all positions are integers in 1/32768 m. The distance is the 3-D distance with the 32-bit differences.
- O: each plate's drawing is a 40 (across) by 30 (along the path) quad at 1 m above the plate's point, colour (255, G, 96, alpha = its id) as the GS vertex colour and ALPHA = 0x44 (Cs x As + Cd x (1 - As)); skipped when its first corner is 2000 m or more deep along the camera axis. Stage 7's goal list has two runways (0x1015, 0x1016); the trial reads the id the mission wrote (retail: 0x3823E0).
- O: the trial creates the helper object at flight start only in the mission-mode case (game mode word 0) of the stage start (0x1410A0 in the trial, 0x140D48 in retail, both from the mode switch's case 0).
- O: state 4 (the "follow the orange frames" step) waits for: aircraft 8, 9, 10 no wait; aircraft 1 not waiting when its flag pointer's +0xA8 is 0; else the gear flag (+0x630 of the aircraft block, nonzero = down). The trial's helper object ends after 221 more frames in its last state, or at once when the crashed flag (+0x730 of the aircraft block) is set; the plates stay until the aircraft is more than 2500 m from the goal.

**Retail addresses (USA, SLUS_201.34 1.10), found by matching the trial's routines to the retail ones (inv50 function map) and checked in the retail RAM dump `build\flightstate\r6900`:** stage 0x282EA4 (dump: 4), aircraft index 0x283F24 (dump: 1), game mode word 0x283F7C (0 = mission mode), gear flag pointer 0x283F50 (+0xA8), freeze flag 0x283F48, effect pool free count 0x283ED0 (512 slots of 0x440; 496 free in the dump), aircraft block 0x375FA0 (+0x550 / +0x558 / +0x560 position x / y / z as int64, +0x630 gear, +0x730 crashed), goal runway id 0x3823E0 (dump: 0x1001), runway list: ring of nodes from 0x28BDC0 (+0 next, +8 record; record +0 id, corners at +8/+0x10, +0x18/+0x20, +0x28/+0x30, +0x38/+0x40, height +0x48).

**What it is in our port.** Route d was tried first and is **not usable as written**: retail's effect class 0xA1 has an empty update and an empty draw routine, so creating the 25 effects would draw nothing, and writing new guest code (about 250 MIPS instructions by hand, with the VU1 draw packet) was judged worse than the other way. So our port does the trial's rules itself and draws with our own renderer (`src\vr\vr_landing.h`, `vr_landing_render.inc`; the owner approved this fallback): no game effect slot is used (so the 512-slot effect pool cannot be crowded), no flight, score or save code is touched (the game's memory is only READ, except by the test-only teleport below). Once per game frame (the flight loop's camera build, system call 0xE0) `tick()` runs the trial's helper object (states 0 to 6 with the same distances 2200 / 1800 / 2500, the 25 plates one per frame, 200 then 60 apart, pitch / yaw steps, the colour wave, the removal at 2500) and our renderer draws the plates: flat untextured quads, normal alpha blending, depth-tested against the picture (land and far land), not depth-written, far to near, skipped from 2000 m, at the game's world positions (same transform as the far objects, so in flat and in VR they stay still in the world).
- Switch: `SKYO_LANDING_GUIDE` unset / 0 / off = nothing (one log line at start, no change in any picture or state). `trial` = mission mode (game mode 0), stage 4 or 7, aircraft index 0 to 2. `anyplane` = the same with any aircraft (our small extra). Other stages: never.
- Log lines (stderr, `[skyo-landing]`): the switch at start; `flight starts` (stage, aircraft, mode, goal id: the object is made or why not); `guide starts` / `guide created` (stage, aircraft, runway id, 25 plates, positions); `guide up` (every 600 ticks: the retail effect pool's free count); `guide removed` (count and reason); `first picture with the guide` (renderer).
- Test only: `SKYO_LANDING_TEST_TELEPORT=<m>[,<up>[,<from>[,<to>]]]` holds the aircraft's position that many metres along the heading from the goal (so a picture needs no 23 km flight). Not set by any launcher.
- Differences from the trial (the owner asked for them to be listed): (1) no text messages or button icons (stripes only), so the trial's states 4 and 5 do not wait for a message to end; (2) the helper object is made when our code sees a new flight (first flight tick, 3 s without flight, the aircraft jumping 300 m, or the crashed flag going down), not by the flight-start routine; (3) the object and plate updates run in the camera build, a fraction of a frame from the game's own object and effect loops, and plate updates run after the object's; the order of the two loops in the trial was not read; (4) the GS draws alpha above 128 as an over-bright extrapolation; our blend clamps at 1.0 (plates 16 to 25, alpha 136 to 212, are fully opaque colour, a little less bright than the GS's); (5) the GS's depth test / write for these plates was not read (they are in the game's sorted translucent list; we depth-test and do not write); the exact GS primitive of the quad was not read (we draw the rectangle as two triangles); (6) sin / cos are ours, not the VU0's polynomial; (7) the plates need the field's eye and view words (SKYO_VR_FARLAND on, which every flat and VR build has).

**Names and where to fly (USA game).** Stage 4 is the first mission (working name "First" in `docs\OPEN_WORLD.md`; start 146195, 130320; goal runways 0x1001 and 0x1002); stage 7 is "Resya" (the train mission; start 126375, 145882; goal runways 0x1015, 0x1016). The mission list order in TEXT.DAT is Towers of Terror, Over the Falls, S.O.S., Heart of the Mine, The Adventure Begins, Take the Low Road, The Labyrinth, The Desert Express, ...; if stage index = list position, stage 4 is "The Adventure Begins" and stage 7 "The Desert Express" (I: not proven, the match of "train" to The Desert Express fits). Aircraft index 0 to 2 are the three always-owned ones (Bf-109 CUSTOM, SWORDFISH Mk.I CUSTOM, PULSE JET "TEST TYPE"). **Correction:** 0x2850AC / 0x28614C in the table above are the trial's addresses; the USA game's are 0x282EA4 (stage) and 0x283F24 (aircraft). In Free Flight (game mode 4) the stage word changes in flight; the guide only exists in game mode 0, and a changed stage word is taken as a new start.

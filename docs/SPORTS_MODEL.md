# Sports Model: a third UFO (investigation I64, 2026-12-17)

Marks: **O** = observed (code read in SLUS_201.34, or a logged value in a hidden run), **I** = inferred from O, **G** = guess / proposal, not checked.
Runs: 6 hidden runs (skyo_flat_menu exe, own game dir, card copy), logs in `build\inv64\out\r1..r6\log.txt` (one line per game step).
Scripts: `build\inv64\` (`run.sh`, `ctl.py` = outside controller that writes the state once per step, `plan1-4.py`, `s1-s6.txt`, `ufo.inputs`).

## Answer

Yes, with one change to the hypothesis: no "twelfth entry" ever reaches the game. Our host keeps a **flag** ("Sports Model on") while the game's
choice stays the silver UFO (index 9), and while the flag is on, our code writes the aircraft's world velocity and angles **once per game step**.
The game then moves the plane itself and its own collision, crash, landing contact, HUD speed, engine sound input (RPM), camera and land streaming all keep working (O, runs r3-r6).

## Facts

### Motion (how the game moves the plane)
- O: silver UFO step = routine 0x1664A8 (table 0x2607C0). Order: 0x15E940 (sticks -> angles, saves old position at P+0x590) -> 0x159F28 (flight model + move + collision at the end point) -> 0x15AA48 (speed) -> 0x15AC38 (matrices) -> 0x157D88 (ground contact) -> 0x15A458 (A+0x10 = (position - old position) x 60).
- O: the flight model (0x155988 / 0x155328) starts from last step's real world velocity A+0x10 and adds force / mass (P+0x5EC) / 30, clamped to +-600 m/s per axis (0x155910). So **velocity has no other memory**: writing A+0x10/14/18 (0x457220/24/28, floats, m/s, Y down) before a step sets the motion of that step.
- O: mass P+0x5EC (0x37658C) = 1e30 and weight P+0x73C (0x3766DC) = 0, held every step, make all forces vanish (no gravity, lift, drag, wind, thrust). Both are written by the game only at flight start (0x154C70 -> 0x155FB8), so a new flight restores them (I).
- O: collision is tested at the end point only (no sweep).
- O: our host hook `skyo::landing::tick` runs from `skyo_vr_eye_hook` phase 0, which is called from the camera build after the aircraft step and before the next one (`src\vr\vr_bridge.cpp:1649`). It returns early unless `SKYO_VR` is set (`vr_bridge.cpp:1646`): see "Build outline".

### Run results (O, logged values)
| run | what | result |
|---|---|---|
| r1 | mode word set to 4 in the middle of a recorded mission + mass 1e30 | game broke 2-3 frames later (`break at 0x001EAAB4`, unmapped reads at 0xFFFFFFF0). Cause not separated (mode switch mid-mission or 1e30). Not used again. |
| r2 | wrong set-up (no flight end), wasted | stopped by me (my own process). |
| r3 | real Free Flight (end word 0x283FBC = 0x84000000, then `ff`; log: mode 4, stage 4, plane 9) | **hover 600 steps (10 s) at 161 m: position change 0.000 m, stall word P+0x660 = 0**; then at 150 m/s it hit a hill 400 m ahead: crash word 1, damage 0,8,27,100, game-over counter 0x284008 = 17. |
| r4 | climb 40 m/s to 681 m, hover 10 s, 150 m/s, 45 deg/s turn with -30 deg roll, 300, 470 m/s | hover exact (680.99 m for 600 steps). Measured speed = written speed: 150.2, 300.4, 470.1 m/s; HUD 1692 km/h at 470 m/s; stall word 0 all the time; RPM follows our throttle. Land-chunk "not resident" count rose to 2 only briefly. At 470 m/s level flight met rising land (height above ground 88 -> 5 m over 2 s) and the game crashed it at 0.5 m: **no pass-through**. |
| r5 | runway touch-down at 3 m/s, sit, lift; jump 56 km by writing position (A+0x30 and P+0x550); 300 m/s over sea; eased stop | touch-down: no damage, ground flag 1, ground timer 16; lift-off fine. Jump fine, land loaded. Stop 300 -> 0 in 3.8 s, smooth. With angles left to the game (after the test), heading drifted 0.33 deg/s. |
| r6 | sea touch at about 8.5 m/s | no ground flag on water; damage part 3 climbs about 0.6 per step from contact; crash after 164 steps (2.7 s). Writing "up" did not lift it once it touched. |

### Selection (code only, not run-tested)
- O: select handlers 0x11AA10 / 0x11C0C0 / 0x11C500 (0x11C2F0): owned mask 0x11C7B0, choice word 0x283F24 (gp-0x564C); 0x11C840 reads pad word 0x2843E8 (0x8000 left, 0x2000 right); 0x108320 only returns 0..10; Cross confirms, Triangle cancels.
- O: 0x11C8D8 runs every frame on the select screen and increments 0x282F60 (its only user): host can tell "select screen is up".
- O: name = 0x112F88(record 0x3825F0 + idx x 0xE4) -> text box at 0x54D0E0 built each frame; names from table at pointer 0x28463C (9 = `UFO "TYPE SILVER"`). Spec text is a picture: sprite table 0x2398D0, frame = plane index (0x10E8B8).
- O: the choice is saved: 0x114818 copies 0x283F24 -> 0x3825D8 (save + 0x58). Debug menu clamps 0..10 (0x13404C).

### Buttons in Free Flight (code only)
- O: Triangle (0x10) does nothing for UFOs (0x15F338 forces P+0x630 = 1 every step). Square/Cross = throttle up/down; L1/R1 rudder; L2/R2 HUD; Select camera; Start pause.
- I: Circle (0x20) is read only in Training (0x14FD3C, 0x14FF94), mission scripts (0x13BE24, 0x1450B8), routine 0x171A94 and object routine 0x17862C (smoke trail? in table 0x261D90). Not proven unused in Free Flight.

## Behaviour proposal (G)
- Throttle (Square/Cross or HOTAS throttle) = wanted speed along the nose, 0 = **hover**. Top speed 400 m/s (1,440 km/h) default; hard cap 470 m/s (tested). Acceleration 60 m/s2 (comfort: 20).
- Stick: pitch and turn the nose (no stall, no sink); roll follows turn rate, up to 30 deg (comfort: 0-10 deg, slower turn).
- Triangle = straight up, Circle = straight down, 30 m/s, eased (0.5 s). HOTAS: map to two free hat/buttons.
- Release of throttle: eased stop at 60 m/s2 (r5: smooth). Speed reported by the game's own HUD.
- Ground: soft vertical contact under 4 m/s is fine (r5). Water: keep a 1 m floor over water (r6: touching water = crash in 2.7 s), or accept it as a crash (owner).

## What breaks at high speed
- O: model clamp 600 m/s per axis; HUD speed 4 digits (to 9999 km/h); altimeter 5 digits.
- O: VR smoothing treats a camera move over 8 m per field as a cut (`src\vr\vr_smooth.h:165` `jump_m = 8.0`): 8 m x 60 = 480 m/s. **Above 480 m/s VR smoothing turns off**: this sets the cap (470 m/s). Raising `jump_m` would allow more (G).
- I: tunnelling: at 470 m/s one step = 7.8 m; collision is end-point only, so a ridge thinner than about 8 m could be skipped. Not seen in r4 (rising slope was caught). Proposal: own look-ahead of one step along the path (G).
- O/I: streaming kept up at 470 m/s over 10 km (count of missing chunks at most 2). Not tested for minutes at a time.
- G (not checked): wind/engine sound at 1,700 km/h; minimap at speed; open-world zone change at speed; chase-camera lag.
- O: map edge (x 0-160 km, z 0-280 km) starts the game's autopilot (0x15ED58, flag 0x283F10 = 1): our writes must stop while it is set.

## Landing, crash, water, refuel, retry, pause under own motion
- O: landing contact works (r5). Crash on land works (r3, r4); crash routine moves the plane itself, so **stop writing once P+0x730 (crash) is set**.
- O: water = slow sinking crash (r6).
- G: refuelling, pause and retry not run-tested. Pause: the flight step does not run, so writing nothing is right if we only write when the step counter 0x283FA0 has moved. Retry: new flight -> mass/weight restored by the game (I), the host flag survives (index stays 9).

## Build outline (not built, not checked)
Switch `SKYO_SPORTS_MODEL=0|1`, default **0** (off: nothing written, nothing drawn).
1. **Select screen** (pad filter, only while 0x282F60 changes and the choice is 9 or 10 and silver is owned, byte 0x3840FC & 0x80): a virtual entry between silver and gold. Right at silver -> swallow the press, flag on. Right at Sports -> flag off, pass -> gold. Left at Sports -> swallow, flag off (silver). Left at gold -> pass (-> silver), flag on. The game only ever sees 9 or 10, so the card and save never see a new index. Flag off whenever the choice is not 9.
2. **Name**: host overlay "SPORTS MODEL" over the name box and spec picture (simplest), or later a small syscall hook in place of 0x112F88's record pointer. Never rename record 9 (it is inside the saved block).
3. **Flight** (once per game step, from the same place as `landing::tick`, only when flag on, plane 9, mode 4, step counter moved, crash 0, autopilot flag 0): hold mass 1e30 and weight 0; set control gains P+0x500/504/508 to 0; write angles P+0x4B0/4B4/4B8 and velocity A+0x10/14/18 from our own small model; write throttle P+0x620 so RPM/sound follow; water floor 1 m.
4. When the flag goes off or the flight ends: stop writing (the game restores mass and weight at the next flight start).
5. Flat build: `landing::tick` runs only with `SKYO_VR` set; the flat build needs the same per-step call outside that test (check how the landing guide runs in flat12).
6. Missions: not in scope (flag ignored outside mode 4).

## Built (B65)

Switches (all env; the launchers set `SKYO_SPORTS_MODEL=1` for builds named *sports*, `-NoSportsModel` turns it off): `SKYO_SPORTS_MODEL` (master), `_LIST` (virtual entry after gold), `_NAME` (temporary name "SPORTS MODEL" on record 9 while shown), `_UPDOWN` (R2 up / L2 down), `_WATER` (1 m floor over sea), `_LIFTOFF` (3 m/s lift off the ground), `_COMFORT` (accel 20, vert 25, gentler turns), `_VMAX` (400, cap 470), `_ACCEL` (60), `_VERT` (50), `_FORCE` (test), `_LOG=<n>` (log every n steps).

Findings: Free Flight only (mode word 0x283F7C == 4, plane 9, flag on). Mass held 1e30, weight 0, stick gains 0; attitude words and world velocity written each step; all restored on crash, edge autopilot (the hold is taken again afterwards), leaving Free Flight. Sea level is y = 0, hag over sea = altitude; ground contact at hag about 1.0 m. R2/L2 are HUD buttons in Free Flight; Triangle does nothing for UFOs (game forces gear down every step). While the Sports Model flies the filter hides L2/R2 from the game. The select screen only reloads the 3D preview when the game itself moves the choice, so the entry is made by translating presses (Right at gold = game Left, flag on). Look: kind 3 = pale satin hull plus a torus ring of light in place of the three balls.
Limits: collision is end-point only (tunnelling possible at 400 m/s); the big title picture and specs stay the silver ones; the ring of light was not seen in pictures (hidden from above); the temporary name could persist if the game saved the card while the entry is shown.

## Built (B66)

Evidence and scripts: `build\sports\b66\` (this PC only).

- **Speed 800 m/s (2,880 km/h), acceleration 120 m/s2, up / down 100 m/s.** `SKYO_SPORTS_VMAX` (default 800, at most 1000), `_ACCEL` (120), `_VERT` (100). Measured (flat, over the sea, `e1`): 800.0 m/s real speed held (the game's own velocity word after the step, not our written value), HUD 2880 km/h, 6.5 s from throttle to top speed (log every 30 steps).
- **New finding (O): the game's flight model clamps the BODY-axis velocity at +-600 m/s per axis (routine 0x155910, P+0x470..0x478).** Before the fix the real speed stopped at exactly 600.0 whatever we wrote. Fix: `tools\pnr_patches\speed_cave` (2 edits of the ELF before translation: `lui at,0x4416 ; mtc1 at,f2` becomes `li v1,0xE3 ; syscall`, and `lui at,0xC416 ; mtc1 at,f1` becomes `neg.s f1,f2`) plus `tools\pnr_patches\skyo_speed_cap.patch` (runtime, kernel.cpp: system call 0xE3 answers f2 = `skyo_vr_speed_cap()`). The answer is 600.0 (the game's own value) always, except while the Sports Model flies: then 1.3 x the top speed (1040). Only the *sports builds carry the pnach (`SKYO_SPEED_PNACH=1` for others). Switch `SKYO_SPORTS_SPEEDCAP=0` = the answer stays 600.0 (then the top speed is 600).
- **VR smoothing cut.** `vr_smooth.h`: the cut distance (8 m per field) is replaced by `max(8, jump_extra)` where `jump_extra` is set only while the Sports Model holds the flight (default 1.7 x the top speed per field + 2 = 24.7 m; `SKYO_SPORTS_JUMP=<m>`, 0 = leave the 8 m) and cleared on release. Other aircraft never set it, so they are unchanged.
- **Sea floor at 100 m/s (`e2`):** R2 up to 100 m/s (reached in 1 s), L2 down 100 m/s, the 1 m floor held at alt 1.00 m for the rest of the run, also at 800 m/s over the sea; no crash.
- **Own saucer shape.** `vr_ufo.h` (`SKYO_SPORTS_SHAPE=0` brings back the B65 look): a surface of revolution about the silver hull's axis and centre, from a 18-point profile curve of our own (underside, rounded lip, one soft rise to a low rounded crown), smoothed by three corner-cuts, 144 profile points x 96 turns = 27,456 triangles, smooth normals, radius from the silver hull (5.0), height 2.15 above the rim, placed so the underside meets the ring of light (the ring is still B65's torus through the balls' places, glowing with power). No windows, no band, no dome. Satin material as B65. `vr_mesh.cpp`: the game's untextured own prims of the silver (TBP 0x1A40, tme 0: 120 window triangles + 11 aliens = 1,330 triangles) are left out too (held back, put back if the saucer is not used); floor disc and balls were already left out. First person (camera mode 2): nothing of the hull is drawn, as for the other UFOs. The game's shadow blob (a different prim) stays. The own plane casts no sun shadow in any aircraft (the sun maps are drawn from the land chunks only), so there is nothing to change there.
- **VR recentre (d).** `SKYO_VR_RECENTRE_FOLLOW` (default 1; 0 = as B65). `poll_events` now takes `XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING` for LOCAL, remembers its `changeTime`, and when the predicted display time has reached it sets the same flag as F9 (`recenter_now_`) and logs `recentre: the runtime re-zeroed the LOCAL space ...`. F9 is untouched. Only a real headset session can show it (offscreen and flat never get that event).
- **HOTAS button 7 = recentre (e).** New action name `recentre` in `hotas.ini` (`button7 = recentre`, Windows numbering; `config\hotas.ini` and the sports games' copies). `host\window.cpp` (runtime clone): one request per press, `ps2::skyo_request_recentre()` in system.cpp, `skyo_vr_request_recentre()` in the bridge sets `g.recentre_req`; the headset loop takes it like F9. Patch: `tools\pnr_patches\skyo_hotas_recentre.patch`. Not a pad button, so nothing else changes; button 4 (L3) untouched.

- **More B66 results (smoke level).** Other exes unchanged by md5 (`build\sports\b66\md5_after.txt`; ufo, vufo, fix, vfix, menu all identical to before). `SKYO_SPORTS_MODEL=0` flight on skyo_flat_sports: 26 of 26 status lines identical to skyo_flat_ufo. Far sea streaming at 800 m/s over 20 km: ring chunks missing max 3, mean 0.06. Runway crash at about 750 m/s ended in a normal crash (no pass-through seen; thin ridges under about 13 m were not tested: end-point collision). VR first person with smoothing on: 0 snaps with the raised cut; with `SKYO_SPORTS_JUMP=0` (old 8 m cut) nearly every field is a "camera jump" snap at speed, so the raise is needed.
- **Clipped fields (VR steering).** When the head is turned far enough that the game clips part of the silver (pass-2 triangle count under 1560), the fit is still done from 70 percent of the hull (circle fit for the centre, last ring height); below that the craft is left out of that field and the game's silver is NOT drawn (log: "the Sports Model's craft is left out in this field"). So at a sideways view of 90 degrees the saucer is simply not drawn (it is outside the game's picture); the silver no longer shows through. Not examined: a headset turn near 45 degrees.
- **Not captured:** the underside with the cyan ring in a picture (flat and VR chase cameras do not see the belly; steer-test values were ignored in x2); list entry by a pad press sequence (list code unchanged since B65).

# One map, one flight: what stops a free roam of the whole world (USA game)

O = observed in the game's code, data or a run. I = inferred. G = guess. Addresses are the USA game's (SLUS_201.34).
World: x 0-160 km (east is +x), z 0-280 km (north is +z). Positions are 64-bit whole numbers, 32768 = 1 m, Y down.

## Verdict

Nothing basic stops it. All mission areas lie on one map (O), terrain and objects load by position and not by mission (O),
and the game already has a mode that crosses areas in one flight: **Free Flight** (O, flown in a hidden run: four borders, no stop, no fade, no stall).
What stops a long flight is a per-mission boundary that turns the plane back by autopilot, plus fuel.

## 1. Areas (O unless marked)

Start = Adventure start, metres. Boundary in km. Goal = runway ids (section 6). Names are the game's internal working names.

| Stage | Working name | Boundary x / z | Start x, z | Goal |
|---|---|---|---|---|
| 0 | Sekicyu | 88-116 / 55-75 | 113638, 71639 | 1004, 1005 |
| 1 | Mizu no seichi | 63-88 / 59-79 | 87470, 60347 | not found by the scan |
| 2 | Kikyu | 74-92 / 42-60 | 90440, 57500 | 1006 |
| 3 | Matenrou | 116-128 / 68-80 | 117160, 73240 | 1010 |
| 4 | First | 129-151 / 129-152 | 146195, 130320 | 1001, 1002 |
| 5 | Doukutsu | 97-111 / 145-181 | 102182, 146820 | 1011 |
| 6 | Daikeikoku | 97-115 / 105-147 | 104868, 143845 (I: Free Flight value) | 1008, 1009, 100A |
| 7 | Resya | 99-129 / 141-155 | 126375, 145882 | 1015, 1016 |
| 8 | Touka | 59-65 / 207-225 | 60133, 223859 | 101D |
| 9 | Mori | 27-59 / 216-228 | 58011, 223359 | 1019, 101A |
| 10 | Kotei kiryu | 89-115 / 173-223 | 107721, 176219 | 101F |
| 11 | Kyodai sanmyaku | 59-91 / 219-227 | 88944, 223881 | 100C, 100D, 100E |
| 12 | Kakou ruto | 28-43 / 119-143 | 41330, 120638 | goes on to 15 |
| 13 | Keikoku | 35-60 / 141-152 | 59035, 146559 | goes on to 15 |
| 14 | Daibakuhu | 33-45 / 149-180 | 41520, 177915 | goes on to 15 |
| 15 | Virudoval | 23-36 / 140-152 | 34315, 146173 | 1020 |
| 16 | Kuuchu kyuyu | 101-117 / 83-112 | 109637, 110791 | 1014 |
| 17 | Kuubo | 93-104 / 141-151 | 102628, 146760 | not found by the scan |
| 18 | Free | none | 25530, 146160 | stub |
| 19 | Sekiranun | 126-162 / 35-41 | three: 102599, 146760; 28960, 218320; 64998, 81887 | 1012, 1013, 1017, 1018 |

Tables: boundaries 0x2374F0 (64 bytes a stage), names 0x248BD0, start routines 0x24CFA0, stage 19 starts 0x24F3E0.
Cross-check: the layout agrees with the two maps in `build\worldmap` (first mission at the east, the tower at the west).

**Stage 19 is the exception.** Its three starts are on the normal map, but its boundary and course are the strip at z 35-41 km.
I: one strip is used for three crossings (the fan map also draws three "off-map" corridors), entered by a jump in the mission
script. The jump itself was not found. The strip's boundary ends 2 km beyond the world's east edge.

## 2. Leaving the area

- O: one general routine (player update 0x15E940) tests two rectangles: inner 0x457188 (a warning) and outer 0x5071C0.
  Past the outer one the autopilot (0x15ED58) steers back; 0x283F10 = 1. It neither fails nor resets the flight.
- O: run: carrier mission, plane placed about 20 km south of its area: "AUTO PILOT", no fail.
- O: with both rectangles set to zero, the plane was placed at two airfields 37 and 66 km away: no autopilot, no fail.
- O: modes are 0 Adventure, 1 Target, 2 Sky Canvas, 3 Training, 4 Free Flight. Modes 0-3 use rectangles per stage.
  Free Flight uses a grid of 160 x 280 cells of 1 km (0x28BDD0); a negative cell is forbidden.
- I: no reset by route distance or height was found; the height side was not searched fully.

**Free Flight.** Each cleared mission opens its area (0x383FBC + stage; 0x3840BC for stage 19's three routes). Clearing sets of
missions adds linking areas, first in the east, then in the west (0x147890). Even fully open, parts of the open sea stay forbidden.
On entering another open area the game changes the stage number (0x282EA4) in flight and runs that area's set-up (0x147648).

**Borders, flown (O).** Free Flight, everything opened in memory, the plane flown by the game's own physics at 300-470 km/h with the
heading held by a script, starting a few km before each border:

| Border | Stage | Fail, reset, fade | Longest frame gap within 1.5 s |
|---|---|---|---|
| x 128 km, z 148 km | 4 to 7 | none | 35 ms, as elsewhere (typical 17) |
| x 99 km, z 148 km | 7 to 5 | none | 37 ms |
| x 97 km, z 148 km | 5 to 17 | none | 34 ms |
| x 92 km, z 50 km, coming from no area | 13 to 2 | none | 34 ms |

- Pictures 1 s before and after the first border look the same: terrain, snow, plane and panel go on.
- A fog or cloud value (0x284310) rose from 0 to about 40 over 8 s after the border at x 99 km. The other weather words watched, the music number
  (0x283BDC) and the fuel stayed as they were. Music is chosen by weather and time, not by area (0x147418). Sound was not listened to.
- Long gaps (0.4-0.8 s) came only when the script moved the plane to a distant place, while land loaded.

**Over cells of no area (O).** The stage number simply stays that of the last area, and the flight goes on. Any cell value of 0 or more works: the
value is stored (0x284014) and no reader was found. Negative cells call the autopilot. All-open, the game itself allows 16,329 of 44,800 cells.

**Two traps in the area search (0x147648).**
- O: area 18 has an empty rectangle. If its byte (0x383FBC + 18, card offset 0x1A4E) is set, the search gets stuck on it and the stage never
  changes again. Seen in the run; clearing that flag and restoring the rectangle cured it. Leave that byte 0.
- O: flying from no area into area 21 (the south-west corridor) does not change the stage, because the search leaves that rectangle loaded.
  Harmless as far as seen.

## 3. What ends a long flight (O, from code)

- Crash or damage 100. Fuel at 0 ends it only once the plane has stopped away from a goal runway (0x100870).
- Time limit: only Target and Sky Canvas. In the other modes the clock only counts, to one hour, and stays there.
- Fuel burns in Adventure. Free Flight has the game's own "Unlimited fuel" option (0x3840C0).
- Mission scripts can end a flight themselves: stage 10 has a fail at a fixed time under a condition (0x13B588). The per-stage
  scripts (table 0x24D020) were not all read.

## 4. What depends on the stage

| Thing | Follows | On arriving from elsewhere |
|---|---|---|
| Terrain, fixed objects | position | O: correct chunks and objects loaded at every place tried |
| Ground height | position | O: right at two distant airfields (within 1 m) |
| Models, textures | whole game (I) | present |
| Minimap | position | O: followed the plane |
| Set pieces (falling rocks, and so on) | many test mode 0 or a stage number | missing or idle (I) |
| Train (7), balloon (2), tanker (16), carrier pieces (17) | created by the mission's start routine | missing (I) |
| Sound bank, voices, briefing, music | stage (0x130FF8) | Adventure keeps the old ones (I); Free Flight has a shared bank |
| Wind | mission script or area | the old wind stays in Adventure (I) |
| Weather | mission in Adventure; in Free Flight, overcast is driven by 20 darkening gates (0x250E40, 20 point pairs; crossing one ramps overcast 0x284350 over 60 frames to 100, 30 or 0), not by weather zones; wind by altitude per current area (0x147A50) | Free Flight changes it on the way (O: checked in code 2026-12-18 (prompted by outside notes); see GAME_CLOCK.md) |

## 5. Number range and sea

- O: positions are 64-bit, so 280 km fits with room to spare. Not checked: rounding in routines that use 32-bit floats.
- O: all 2800 chunks exist; 1998 are plain sea. Beyond the edge there is no chunk and so no land or sea.
- O: the strip is chunks x 31-39, z 9. It touches the ordinary south coast's row on the map, but is another place in the story.

## 6. Landing

- O: the runway list (0x2367D0) holds every runway in every stage. 0x1F12F8 answers 0 none, 1 a runway, 2 a goal runway.
- I: so landing and take-off work at any runway. Only a goal runway completes a mission. No landing was flown.
- I: no refuelling on a runway was found; fuel comes from the train (stage 7), the tanker (stage 16) and the flight's start.

## 7. Smallest route to "fly anywhere"

Build on Free Flight, not Adventure.

1. S: open all areas and set "Unlimited fuel" (data words only).
2. S: set every grid cell to 0 or more after the game fills it. No area number is needed. Keep area 18's byte at 0.
3. S: keep a margin at the world's edge, so that the autopilot still turns the plane back there.
4. S-M: check the remaining borders, and listen to sound and music across them.
5. M: refuel when stopped on any runway, for those who want fuel on.
6. L: bring set pieces and moving things (train, balloon, tanker) into Free Flight.
7. M, optional: a way into the cave strip.

**Riskiest unknown:** the borders not flown yet, and what the owner hears and sees on a long flight with real controls.

## What was run, and its limits

First run: one flight, in Adventure, stage 17, from a copy of a card; the game's words were read and changed from outside.
- Good: the boundary results, two distant airfields, ground height.
- The plane was then placed at 60560, 223860 and the game called a crash. I: our jump caused it (the ground height was still that of
  the last place). After that the flight was over, so the later places show only that chunks and objects load.
- A fast move (about 500 m/s) over some 30 km began after the flight had ended and went on into the retry; the chunks kept up.
- In that first run the 3D picture was not looked at.

A second run flew Free Flight, as described in section 2. Its heading, throttle and level attitude were held from outside.

Note: the stage and aircraft words 0x2850AC and 0x28614C in `LANDING_GUIDE.md` are the trial disc's; they are marked there now.

## Built (B54, 2026-12-17): `SKYO_OPEN_WORLD=1`, Free Flight only
O = observed, I = inferred. Code: `openworld::tick` in `src\vr\vr_landing.h`, run once per game frame from the flight loop's camera build (the same call as the landing guide); the test script is `src\vr\vr_landing_test.h`. Off unless `SKYO_OPEN_WORLD` is set (not 0, not `off`); the test launchers (`flat09`, `run54`) set it to 1, `-NoOpenWorld` sets 0.

**What it does (plan step 2 of section 7).** Only while the game mode word 0x283F7C is 4 (Free Flight), every game frame it sets each negative byte of the 160 x 280 cell grid at 0x28BDD0 to 0. Nothing else is written: not the area flags (0x383FBC +), not area 18's byte (a warning line is logged if it is set; O: the test script sets all 20 flags, which is why the warning appears in the test logs), not the card (the grid is game memory only; the game rebuilds it itself at every area set-up, 0x146930 and 0x147270, and a refill that makes cells negative again is opened again on the next frame). Adventure, Target, Sky Canvas and Training (modes 0 to 3) are never touched; the log says `left Free Flight ... nothing is changed any more`.
- O (code, the game's own lookup 0x1F0E78): a position outside x 0 to 160 km or z 0 to 280 km answers -1 without reading the grid. So **at the map's outer edge the game's own autopilot (0x15ED58) still turns the aircraft back**; nothing of ours is involved.
- I: the 8 points tested ahead of the aircraft (0x15EB00 to 0x15EB44) are close to it (a few tens of metres), see the run below; there is no wide safety margin at the edge.

**Runs (O; flat build `skyo_flat_land`, hidden window, Free Flight forced as in section 2, the aircraft's position held for 100 frames and then flown by the game's physics at 250 to 480 km/h, heading east, level; logs `build\land54\out\{D,E}\stderr.txt`).**
- With the switch ON (D): `28471 forbidden cells of 44800 opened` at the start of the flight (= 44800 - 16329, the open count of the all-open Free Flight of section 2). East along z 110 km from x 140.5 to 144.2 km (the grid there is forbidden with the switch off, run E): autopilot word 0x283F10 stayed 0, the cell word showed 0, no stage change. From x 158.5 km: autopilot stayed 0 up to x 160.0 km; **at x 160.03 km (the first status line past the edge, cell off the map) the autopilot word went to 1.** (The test holds the aircraft's heading, so the turn itself was not flown; the flag is what the game sets before it steers.)
- With the switch OFF (E, same script): autopilot 1 from the first frame at x 140.5 km (cell value -1) and all the way (the old turn-back), and 1 at the edge too.
- I: the stage word stayed 4 over all of it (as in section 2: over cells of no area the stage word keeps that of the last area), so weather, music and the loaded set pieces are those of the last area; nothing was listened to.

**Not tested:** the other borders and areas of section 7 step 4; any long flight; sound; what the owner sees with a real aircraft turning at the edge; the minimap (the grid is also read at 0x1D2EFC for some other purpose, not identified: I: probably the map or the radar; the cells now read 0 there instead of -1).

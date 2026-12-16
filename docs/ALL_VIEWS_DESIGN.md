# Head steering + right-stick camera in every camera view: facts and design (2026-12-12)

Question: what does a design for "head steering + right-stick camera offset in all camera modes" need, and which design does the evidence support?
O = observed (code address / log value), I = inferred, G = guess. Static code read from `extracted\disc\SLUS_201.34` with `tools\camdis.py`
(capstone; R5900-only opcodes show as `.word`). Offline runs in `build\inv_views\` (copies of the 16:41 `native-skyo_vr` exe, identical by `cmp`).

## 1. The four player camera modes (O, code 0x1E2128..0x1E28C8)
Director 0x1E2A30: mode word 0x283FC0 (gp-0x55B0) -> jump table 0x27C070 -> 0x1E2B10 (mode 0), 0x1E2B2C (1), 0x1E2B3C (2), 0x1E2B4C (3).
Every mode writes the camera record 0x57A680 (+0x10 eye int64 xyz, +0x30 target int64, +0x00 up float, +0x50 roll, +0x54 "use up vector").
Offsets are aircraft-local, turned into world by 0x1834C8 with the attitude matrix A+0xB0 (rows side, down, nose; FLIGHT_STATE.md);
local +Z = nose, -Y = up; positions int64 in 1/32768 m (FLIGHT_STATE.md), so the floats are metres (I).

| mode | function | eye (local) | target (local) | up / roll | what it is (I) |
|---|---|---|---|---|---|
| 0 | 0x1E2528 | smoothed world point 0x44FBB0: first frame local (0,-20,-20); then 0x1E1DF8 moves it toward local (0, -k1*bank, -12 + speed term A'+0x614*gp-0x6874) by a factor gp-0x5E9C, and clamps it above the ground (0x168490 / 0x169090 terrain queries) | (0, 0, speed term) ahead of the nose | roll path (+0x54 = 0): world up 0x26C390 then rotZ(roll); roll = gp-0x56F4 (clamped +-90) driven by 0x1E1FE0 from a per-port stick halfword (gp-0x559C) | lagging chase camera, horizon-levelled with a stick-driven bank |
| 1 | 0x1E2128 | (0, -3, -10) | (0, -3, 0) | up = A+0xB0 rotate (0,1,0) (0x1CDA50), +0x54 = 1 | rigid chase, 10 m behind, 3 m up, rolls with the plane |
| 2 | 0x1E23F0 | (0, -1, 0) | (0, -1, 5) | as mode 1; also sets gp-0x5570 = 1 (0x284000; G: hide own aircraft) | first person (cockpit, 1 m above the centre) |
| 3 | 0x1E2210 | (0, -3, +10) | (0, -3, 0) | as mode 1 | rigid camera 10 m in FRONT looking back at the plane |

- Mode changes reset gp-0x56F8 (0x1E2B58), so mode 0 restarts its smoothed eye at (0,-20,-20) each time it is entered.
- Select cycles (mode+1)&3 only when gp-0x5568, gp-0x55F0, gp-0x5564 are 0 (0x100620-0x100660).
- **Mode word 0 is NOT "in flight"**: run 3 logged mode 0 during the menus at t=1-56 (SLICE_STEP2_RUN3.md), and CAM_E_FIRSTPERSON.md saw the title 3D in mode 0 turned by the hook.
- Run 3 mode sequence (steer.log `v` lines, `build\vr_owner\run3\steer.log`): 3309 mode 1, 3362 2, 4010 3, 4074 0, 4121 1, 4154 2, 5712 3, 5758 0, 5879 1, 5942 2. The flight starts in mode 1.

## 2. Why steering is mode-2 only today (O)
- The gate is ours: `src\vr\vr_bridge.cpp:208` `const bool fp = mode == 2 || allmodes() || test.kind != kTestNone;` with `SKYO_VR_STEER_ALLMODES=1` (`:138`) already lifting it.
- The cave is mode-agnostic: it is entered from both LookAt paths (jal at 0x1B55B4 in 0x1B5560 = up-vector path used by modes 1/2/3, and 0x1B56F8 in 0x1B5688 = roll path used by mode 0),
  and rotates 0x57A600 after LookAt about the camera's own eye (row 3 is 0). Same pnach words in `build\inv_views\game\patches.txt`.
- The only reason for the gate is that mode word 0 also covers title/menus (section 1).

## 3. Where a camera POSITION offset can go (O unless marked)
- Flight loop 0x100904: `jal 0x1E2A30` (director writes 0x57A680) -> `jal 0x1B53B8` (returns the current record pointer gp-0x577C, default 0x57A680; scripted cameras can switch it, 0x1B5398) -> **`jal 0x1B5718` at 0x100914**.
- 0x1B5718(record): `0x1B55D0(record+0x10)` copies the eye to 0x362800 (and the per-frame delta to 0x57A090); copies eye to the "current camera" record **0x57A820+0x10**; target-eye -> LookAt (0x1B5560 or 0x1B5688) with the eye fixed at the origin 0x26C3A0.
- Everything is drawn and culled relative to 0x57A820+0x10: terrain chunk loop 0x1DA148 subtracts 0x57A830/0x57A840 and rejects |d| > 2000 m (0x1DA190-0x1DA1DC); object code 0x1B8F6C, and ~50 other functions take 0x57A820 (raw lui/addiu scan, scratch `xr.py`).
  Then VU0 0xCB0 culls with view x clip (CAMERA_CULLING.md). So **moving the eye in the record before 0x1B5718 moves the picture AND the culling together** (I: no reader found that keeps an older eye).
- The view matrix translation route (row 3 of 0x57A600) is NOT usable: row 3 is 0 by design (world is camera-relative before the matrix), and culling uses 0x57A820, so a translation there would desync culling (I).
- Injection: redirect `jal 0x1B5718` at 0x100914 to a cave that adds an offset (world-space int64, or a local orbit computed in C++ by our bridge and written as words) to record+0x10 (and target +0x30 for a pure translation), then tail-jumps to 0x1B5718. This is only the flight loop's call; the other callers (0x10DC2C scripted, 0x1339E8, 0x1369F0) are untouched (I: their roles not checked).
- Ground: mode 0 clamps its own eye above the terrain; an offset added after that is NOT clamped (O: the clamp is inside 0x1E1DF8). Our orbit must clamp (e.g. call 0x168490/0x169090 the way 0x1E26D8 does, or limit pitch below the plane).

## 4. Side effects and coverage of steering in modes 0/1/3 (offline, O)
Two offscreen replays of the owner's run-3 pads (`build\inv_views\run.sh`, frames 0-6300, 118x118 deg eyes, fake head sweep +-90 yaw / +-30 pitch, 4 s, from field 3300):
`m2only` (default gate) and `allmodes` (`SKYO_VR_STEER_ALLMODES=1`). Compare script: scratchpad `cmp.py` on the two `steer.log`s.
- The replay is faithful: mode changes at the same frames as run 3 in both runs (3309 1, 3362 2, 4010 3, 4074 0, 4121 1, 4154 2, 5712 3, 5758 0, 5879 1, 5942 2).
- **Flight unchanged**: frames 3300-6300, per mode (fields): 0 (177), 1 (149), 2 (2565), 3 (110): max |d heading| 0.0000, |d pitch| 0.0000, |d posX|, |d posZ| 0.0000 m, with yaw words up to 1.571 rad (90 deg) in modes 0/1/3.
- **Coverage**: `m2only` NOT COVERED in modes 0/1/3 seconds 61-92% (as run 3). `allmodes`: 0.00% in every flight second of modes 0, 1, 2, 3.
  The only non-zero seconds in `allmodes` are pre-flight mode-0 seconds (t<55, words 0: menus/loading, 1.4-32%); they show that `ALLMODES` also steers the menus (`on 51/60 ... camera mode 0` at t=1).
- Pictures `build\inv_views\allmodes\sheet.png` (stereo pairs at fields 4040 mode 3, 4100 mode 0, 5800 mode 0, 5900 mode 1): terrain to both edges, no wedge; the aircraft leaves the view when the head turns away (rotation about the chase eye).
- write->first draw offscreen: mean 25-35 ms per mode (max 136 ms in a pre-flight second). No mode-specific latency. Run 3's 67-86 ms (headset) is not reproduced offline.
- Not checked: HUD markers (~40 functions take 0x57A600 and load it with 0x1CD408/0x1CD490, e.g. 0x10E64C, 0x15A6AC, 0x15D4E0: G: screen projection of markers, which then follow the steered view), sound listener (G: one of the 0x57A820 readers), replay recording.

### Latency in chase views (I)
The head rotation is applied about the game's own eye in every mode, and our anchor re-projection is rotation-only, which is exact at every depth. So the
67-86 ms write->first-draw of run 3 costs the same culling margin in chase views as in first person (at 300 deg/s, 25-45 ms beyond the 41.7 ms lead
= 7.5-13.5 deg of the 20 deg margin). What is new in chase views is near geometry (the aircraft at 10-20 m): a head TRANSLATION (6DoF) or a right-stick
TRANSLATION needs parallax, which a rotation-only re-projection does not give; our renderer does draw the mesh per eye with the head position, so this is fine
as long as the stick offset is applied game-side (culling) and the mesh is the game's.

## 5. Designs
- **(A) one rule for all modes** — head = rotation about the game's eye (the existing cave, gate lifted to "in flight"), stick = an eye offset in the record before 0x1B5718.
  Evidence for: the cave already works in all modes (0.00% NOT COVERED, flight identical); 0x57A820 makes picture and culling follow an eye offset without touching the matrix.
- **(B) per mode** — needed only for parameters, not mechanisms: first person has no "orbit centre" worth orbiting (eye 1 m above the plane), mode 0 has its own
  lag and ground clamp, modes 1/3 roll the camera with the aircraft (up = A+0xB0 row; G: a rolling chase horizon may be a comfort problem in VR).
- **(C) our own camera replacing the game's** — would have to re-do mode 0's lag, bank and ground clamp, scripted cameras (record pointer gp-0x577C, 0x10D980 lerp),
  event cameras (modes >3, 0x1E2A30 forces 8 / 0x1E) and Select. No evidence asks for it; it discards game content.

## Recommendation: (A) with per-mode parameters
1. Head: keep the cave as is; replace the `mode == 2` gate by **"in flight"**. Mode word 0 is not usable alone (menus). Candidate gate (I, not verified):
   the flight-loop call `jal 0x1B5718` at 0x100914 runs this frame (the new stick cave below stamps a frame counter word), and/or the Select-enable flags
   gp-0x5568 / gp-0x55F0 / gp-0x5564 = 0.
2. Stick: redirect `jal 0x1B5718` at **0x100914** to a cave that adds three int64 delta words to record+0x10 (eye) only, then tail-jumps to 0x1B5718.
   LookAt then re-aims at the game's own target, so an eye delta = an orbit about the target (aircraft for modes 1/3; a look-ahead point for mode 0).
   The bridge computes the delta at vblank from the record (eye - target) and RX/RY (0x284388 / 0x2843C8, already dead-zoned, unused by the game).
   In mode 2: G: a small eye offset (lean) or none; default none.
3. Comfort option per mode: world-up for modes 1/3 (write record+0x00 up) behind a switch, off by default until the owner tries it.

Switches (all default off unless stated): `SKYO_VR_STEER_ALLMODES` (exists; becomes "steer in every FLIGHT mode"), `SKYO_VR_STEER_FLIGHT_GATE=0` (debug: old mode-only gate),
`SKYO_VR_STICK_CAM=1` (stick orbit; 0 = cave adds zero), `SKYO_VR_STICK_CAM_MAX_DEG` / `_DIST`, `SKYO_VR_CHASE_LEVEL=1` (world up in modes 1/3), the stick deltas and gate in the `v` log line.

**Main risk:** the eye offset is not clamped by the game (mode 0's ground clamp runs before it, 0x1E1DF8), so an orbit below the plane can put the eye inside
terrain (holes, culled ground). Mitigate by clamping the orbit pitch and/or reusing the game's terrain query (0x168490 / 0x169090, as 0x1E26D8 does).
Second risk: the in-flight gate (which callers reach 0x1B5718 in menus/title is not checked).

## Next cheapest tests
1. Gate: `PS2_WATCH=57A830,8 PS2_WATCH_REGS=1` over a title frame and a flight frame: is the writer reached from 0x100914 in both? (decides the gate).
2. Stick cave offline: fixed delta words (e.g. 5 m left) in modes 0/1/3 with the replay: NOT COVERED, flight identical, pictures.

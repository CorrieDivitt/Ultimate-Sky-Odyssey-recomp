# Player aircraft flight state in EE RAM (2026-12-12)

Hypothesis tested: "The player aircraft's state lives in a struct in the aircraft array at 0x457210 (stride 0x700), and the HUD reads its values from there."
**Verdict: split.** The first half is CONFIRMED: the player is entry 0 of 0x457210, and it holds the position, velocity, attitude matrix and Euler angles.
The second half is REFUTED: the HUD reads a **second per-player struct at 0x375FA0 (stride 0x6210)**, and not 0x457210.
O = observed (static xref and/or RAM value), I = inferred, G = guess.

## Pointer path
- Camera director 0x1e2a30(a0 = idx): A = 0x457210 + idx*0x700 -> `*(0x283E58)`; P = 0x375FA0 + idx*0x6210 -> `*(0x283E5C)` (code 0x1e2a34-0x1e2a9c).
  Both callers (0x100904, 0x1339d0) pass idx = 0. At run time, 0x283E58 = 0x457210 at frames 6900 and 7200 (O).
- Physics 0x159f28(a0 = A, a1 = P) writes the P fields from A (O, static).
- HUD 0x1d1848 (calls 0x1d0698, 0x1d0c28, 0x1d1230) reads P = 0x375FA0 directly (lui 0x37 / addiu 0x5fa0), so the HUD shows player 0 only.
- Units option flag: 0x3825A4 (0 = metric, else imperial), read by the HUD (O).

## Units
- Position: int64, **32768 raw = 1 m** (HUD altitude = -Y/32768 via VU0 ITOF15 at 0x1d18dc, x3.281 for ft). World **Y points down**.
- Simulation step = 1/60 s: the per-frame position delta x 216 = km/h (0x15ac00-0x15ac20) and matches the HUD speed (see below).

## Table
| Field | Address | Type / units | Evidence | Status |
|---|---|---|---|---|
| Position X,Y,Z | A+0x30/+0x38/+0x40 (also P+0x550/558/560; previous frame at P+0x570..) | int64, 1/32768 m, Y down | 0x1834c8, 0x159fbc; P+0x550 = A+0x30 in all dumps | O |
| **Altitude (HUD ALT)** | -(A+0x38) or -(P+0x558) /32768; float copy at P+0x734 | m (ft = x3.281, 0x281CAC) | HUD 0x1d18d0; dumps 81.46 -> 88.48 m | O |
| Height above ground | P+0x5c4 | float m (ground Y in P+0x5b8, int64) | 0x15a2dc-0x15a2f8; 1.47 m on the runway -> 8.48 m | O |
| **Airspeed (HUD KNT)** | P+0x610 | float km/h (16-frame average); knots = /1.852 (0x281CD4) | 0x15ac20, HUD 0x1d1bec; 120.3 km/h vs 123.6 from position delta at 6900 | O |
| Speed per frame / per second | P+0x60c / P+0x614 (= A+0x08 / ~|A+0x10|) | float m/frame, m/s | 0x15abc8, 0x15ac24; 0.5691 m/frame = 34.1 m/s | O |
| Local velocity | A+0x00/04/08 | float m/frame (aircraft axes; +0x08 = forward) | A+0x08 == P+0x60c | O |
| World velocity | A+0x10/14/18 | float m/s, Y down | A+0x10 = -24.28 = per-frame dX x 60 /32768 at 6901 | O |
| **Vertical speed** | -(A+0x14) | m/s up | -0.0128 m/s matches the Y delta at 6901; -2.47 at 7200 (climb) | I (matches 1 delta pair) |
| **Attitude matrix** | A+0xb0 (copy at A+0xf0), 4x4 float | rows = aircraft axes in world: row0 = side, row1 = down, row2 = nose | used by 0x1834c8/0x182e50 local->world; row2 is parallel to the velocity | O |
| **Pitch** | A+0xa0 | float deg, + = nose up | 4.455 = asin(-row2.y); taildragger on the runway, then 2.48 deg climbing | O |
| **Heading (yaw)** | A+0xa4 | float deg | -45.0 = atan2(row2.x, row2.z) | O (value); which world axis is north is NOT checked |
| Roll | A+0xa8 | float deg (G) | 0.0 in every dump; wings level in this segment | I/G (not exercised) |
| Fuel | P+0x618 (cheat 0x3765BA = high half) | float, % (100 = full) | HUD gauge 0x1d20e0; 99.17 -> 98.57 | O |
| Throttle % | P+0x62c (bar /25 at 0x1d079c; blinks at 0 or 100) or P+0x620 | float 0..100 | both 100 in the demo | G |
| Engine RPM % | P+0x624 | float | 87.3 -> 97.2 while accelerating | G |
| HUD integer at 0x1d1d70 | P+0x660 | int | 0 in the demo | unknown |
| Gear / flaps | not found | | the triplane has fixed gear | not checked |

## Dynamic check (no presses, attract demo, which is a takeoff in this window)
Base build `build\pnr\build\native-skyo\ps2run.exe`, `PS2_DUMP` at frames 6900, 6901, 6960, 7020, 7200 (`build\flightstate\r<f>\ram.bin`).
Analysis: `py -3.11 -I build\flightstate\fs_analyse.py build\flightstate 6900 6901 6960 7020 7200` -> `build\flightstate\analysis.txt`.
The demo shows no HUD ("Demonstration" caption only), so no on-screen number was compared.

## Not checked
North and the compass mapping; the sign of roll; the throttle and RPM fields; the HUD compass/attitude icon code (0x1d0c28 reads P+0x694 and a
pointer at 0x283F50 = gp-0x5620); behaviour in missions other than the demo replay (the REPLAY may drive the aircraft differently from the flight model).

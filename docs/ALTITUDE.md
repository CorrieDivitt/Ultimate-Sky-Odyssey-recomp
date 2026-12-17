# Is there a height limit in Free Flight? (I62, 2026-12-17)

O = observed (game code, or a hidden flight's log), I = inferred, G = guess. Addresses: USA game SLUS_201.34, gp 0x289570.
Scripts and logs: `build\inv62\` (`d.py`, `who.py`, `gp.py`, `samp.py` = read-only sampler, `s*.txt` = flights, `out\r*\samp.txt`).

## Answer
Yes, a soft one: **the engine is faded out with height.** There is no wall and no turn back. One number sets it, and every mode uses the same code.

- O (code, 0x1550A8, called once, from the flight model at 0x1555A4): room = C - 5 x fuel% - height, with C = 3000 m (float at **0x281E08**).
  Under 500 m of room the throttle the engine gets is multiplied by room / 500; at 0 or less it's 0.
- So with a full tank: full power up to 2000 m, none from 2500 m. With a nearly empty tank: 2500 and 3000 m. Free Flight's unlimited fuel keeps the tank at 100 %, so it always has the lowest limit.
- O: this applies only when the start-type word 0x283FF8 is under 2; some mission starts set another value (not traced). The only reference found to 0x281E08 is the load at 0x1550C0.
- O: no test of the game mode, stage or aircraft type in that part, so missions have the same limit.

## The four ideas
| Idea | Result |
|---|---|
| (a) clamp or push down | None found in the player's flight code. Held well above the limit and released, the plane just fell, engine at 0. |
| (b) turn back | No: the area tests use x and z only (0x15E940, 0x184E78, 0x1F0E78). Autopilot word 0 in the r2-r4 flights. |
| (c) power falling with height | **Yes**, as above. The thinning air (0x154FF0) adds a gentle effect: 100 % at sea level, 78 % at 2500 m, 43 % at 8 km, lowest (26 %) at about 15.4 km; above that the game's formula wrongly rises again. |
| (d) something else | The plane stalls after the engine fades. No fail or end from height seen. Wind: in weather zones 13, 14 and 15 it's strongest above about 2000-2600 m (0x147A50, 0x13FA10); not flown. |

0x15E6F0 has a 2150 m test, but only under the flag 0x284030, which is set in Adventure's end sequence (0x1019BC, mode 0 only).

## Flights (Free Flight, stage 4, all with aircraft 2, the pulse jet, full tank; nose angle held by the script)
| Run | C | What happened (O) |
|---|---|---|
| r2, nose 15 up | 3000 | 100 % rpm and +15 m/s to 2000 m; 78 % at 2114 m, 63 % at 2189 m (formula: 77, 62); top about 2205 m, then stall and fall. rpm came back below 2000 m |
| r4, nose 8 up | 3000 | top about 2311 m at 37 % rpm, then sank and stalled |
| r2-r4, placed at 4000 m | 3000 | rpm 0, fell at about 17 m/s; nothing else |
| r4, nose 8 up | raised | 100 % rpm through 2500 m, +15.7 m/s at 3688 m when the script's climb ended |
| r4, placed at 8 km and 16 km, dived, levelled | raised | level flight at about 6.8 km (570 km/h) and 13.7 km (about 700 km/h), no end, no autopilot |
| r2, placed at 20 km without speed | raised | stalled fall for 25 s, no crash of the game |

Changing the one number while the game ran removed the limit: that was the trial.

**Failed runs.** r1 and r3 were stopped early (r1: placed without speed, nose up, so it only stalled; r3 still had aircraft 2). r5-r8 used the Me-262 (6) and the Swordfish (1), swapped in by writing
the aircraft number: the game called a crash at the first placement in all four. I: caused by our test, not by height. So **no slow / fast comparison was flown**, and there are no valid pictures from above the limit.
That other aircraft have the same limit is from code only: all 11 aircraft update routines call the same flight step (0x159F28), which calls the model (O).

## Above the limit
| Thing | Finding |
|---|---|
| Altimeter number | O (code): five digits, so right up to 99,999 ft (30.4 km). O (picture): 9842 ft shown at 3000 m |
| Height bar | O: shows height above GROUND, ends at 300 m (900 ft); no change |
| Minimap | **O (code): a missing limit.** The palette builder 0x1D4230 writes (height + 50) / 10.94 words from scratch memory 0x70001800, but has room for 256, reached at 2750 m. From about 8350 m it reaches the land and object drawing buffers (0x70002400), from 18.1 km the second buffer (0x70003200), from 27.9 km it leaves the 16 KB. I: those are refilled each time, so harm isn't certain. No harm seen in the logs up to 20 km; the picture wasn't checked |
| Positions | O: 64-bit. The height for the flight model uses the low 32 bits: wraps at 65.5 km |
| Horizon effect 0x1EF2D0 | O: the game leaves it out when the eye is above 2000 m, also today. What it looks like wasn't checked |
| Game's land and objects | O: near land only to the far distance (8-12 km by build); from higher up it's all our far land (I) |
| Our far land, sea, depth | O (source): far plane 350 km, distances in three dimensions, so no height limit found |
| Sun shadows | O (source): map zones go by horizontal distance and the box is fitted to the land's heights, not to the eye. I: fine |
| Clouds | I: drawn at infinity, so one never climbs through or above them |
| Sound | not checked. I: the engine no longer fades |

## Proposal (not built)
Switch `SKYO_FLIGHT_CEILING=<metres>`, off when unset. Next to `openworld::tick` in `src\vr\vr_landing.h`, each game frame:
- game mode word 0x283F7C == 4: write the value as a float to 0x281E08;
- any other mode: write 3000.0 once when leaving mode 4. The only known reader then sees the game's own number, so missions don't change (I, from code; not flown in a mission).
  The builder must check that no mission flight step can run between the mode change and the restore.

**Value: 8000.** With unlimited fuel: full power to 7000 m, none from 7500 m; that's about 850 m under the first minimap trouble (a zoom climb can overshoot).
That is three times today's height. Not unlimited: the minimap, and above 15 km the air formula.

To go higher, first limit the minimap count to 256. Idea, not tested: the five words 0x1D424C-0x1D425C hold two empty ones, so they can become div, convert, move, "a1 = 256", "v1 = min(v1, a1)".
It's a game code patch, so it needs a rebuild and would act in every mode; below 2750 m the result is the same.

## Not checked
Other aircraft in flight; a climb from 3.7 to 7.5 km without help; pictures, minimap, clouds and sound up high; VR; zones 13-15 wind; leaving Free Flight for a mission with the switch on.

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
| (d) something else | The plane stalls after the engine fades. No fail or end from height seen. Wind: in Free Flight areas 13, 14 and 15 (area word gp-0x599c = gp-0x66CC, not weather zones; checked in code 2026-12-18 (prompted by outside notes)) it's strongest above about 2000-2600 m (0x147A50, 0x13FA10); not flown. |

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

## Built (B61, branch `menus`, games skyo_flat_menu / skyo_vmenu)
O = observed in a run, I = inferred, G = guess.

**What it does**
- `SKYO_FLIGHT_CEILING=<metres>` (`src\vr\vr_landing.h`, namespace `ceiling`, next to `openworld`; called at every vblank from `skyo_vr_vblank`). In game mode 4 (Free Flight) it writes the value to 0x281E08, in every other mode the game's own 3000.0.
  Values of 3000 or less, 0 and "off" mean off. Log lines `[skyo-ceiling]`: the setting, every mode change (first 40), "Free Flight: 0x281E08 3000 -> 15000", "game mode 0: 0x281E08 15000 -> 3000 (the game's own)". Only what we raised is put back.
  Why vblank and not the flight loop's camera build: the restore must not wait for the next flight tick. O: the mode changed 4 -> 0 and the word went back to 3000 in the same vblank (23967 in run a2).
  Default in the two menu builds 15000 (launchers); `-NoHighFlight` = SKYO_FLIGHT_CEILING=0 = the game's limit.
- **Minimap palette builder 0x1D4230, made safe.** The route is a game code patch plus a small runtime hook (the existing code caves have no room for a clamp; the function has no spare words):
  `tools\pnr_patches\minimap_cave\SLUS-20134_CD213E68.pnach` turns the two nops at 0x1D424C / 0x1D4250 (straight line between `addiu v0,zero,1` and `div.s`) into `addiu v1,zero,0xE2 ; syscall`.
  The runtime patch `tools\pnr_patches\skyo_minimap_clamp.patch` (kernel.cpp, inside SKYO_VR_BUILD; copy in `build\wt_shadow_pnr`) answers system call 0xE2 by limiting `f12` (= height + 50 at that point) to 2800.0, which is n = 256 words. `SKYO_MINIMAP_CLAMP=0` makes it do nothing.
  Checked on the ELF (O): no jump, branch or data pointer goes to 0x1D424C / 0x1D4250 or into the function from outside except the one `jal` at 0x1D53D8; the two words are plain nops in a straight line, not delay slots; v1 is rewritten by the `mfc1 v1,f0` at 0x1D425C, and nothing else the syscall touches is live (it changes only f12).
  I: below 2750 m f12 is at most 2800.0 and is not changed, so the result is the same. Above: the game wrote n words (n up to 1370 at 15 km); now n = 256, as at 2750 m, and the second fill and the 64-word copy run as they do for n = 256.
  The difference from the unpatched code for n > 256 (G, not seen in a picture): the original filled all 256 table words with "below" and wrote the copy beyond the table; now entries 224-255 get the copy (palette words) too, as at exactly n = 256. Only ground between 2.4 and 2.75 km under a plane above 2.75 km could look different.
  Build: `SKYO_MINIMAP_PNACH=1` in `tools\build_skyo_flat.sh` / `build_skyo_vr.sh` (set by `build\menus\build_flat.sh` / `build_vr.sh`). `skyo_flat_light`, `skyo_vlight` and the shadow builds do not have it (md5 of their ps2run.exe unchanged).
  O: first use logged `[skyo-minimap] ... height + 50 = 3050.0 limited to 2800.0`; no crash in any run up to 14 km.

**Tests (flat, 1280 x 720, hidden; Pulse jet (aircraft 2), full tank, day clock 12:00; scripts `build\menus\b61\a1.txt`, `a2.txt`)**
| Check | Result |
|---|---|
| 3, 8, 14 km, placed (O) | Altimeter 9842 / 26247 / 45933 ft (= 3000 / 8000 / 14000 m). Sea, land, snow peak and sky draw at all three. Light clouds only at 3 km, none at 8 and 14 km (I: they are drawn at infinity). At 14 km the island is a flat tile with straight edges (far land, as expected from 14 km). The compass circle (the minimap) is drawn as at low height. Sun shadows: not visible in these pictures (the plane stalls over sea; not judged). Pictures: `build\menus\b61\a2_sheet_alt.png` |
| VR, 8 km (O) | skyo_vmenu, both eyes, the same scene, altimeter 26247 ft: `a4_vr_eyes_8km.png` |
| One unaided climb (O) | Placed at 2400 m, speed built up level, nose 8 degrees up, no help: engine 100 % through 3000 m and up to 5364 m (when the script ended), climbing +14.5 m/s at 4.4 km, +12.5 m/s at 5.4 km. With the game's own limit the engine is 0 from 2500 m (I62) |
| Mission after Free Flight, same session (O, with a caveat) | At the end the mode word was set back to 0 (the replay's mission mode): `[skyo-ceiling] game mode 4 -> 0` and 0x281E08 15000 -> 3000 in the same vblank. The flight step then ran with 3000: at 3953 m the engine rpm was 0 with the throttle at 100 and the plane fell (sampler column "ceil" 3000). Caveat: it is the replayed mission's flight, put back to mode 0 by the script, not a mission started from the menus |
| Slow / fast aircraft (NOT DONE) | The aircraft number can be changed in the recorded Select Aircraft screen (Swordfish = 1 seen in the sampler), but then the recorded flight crashes early and the test script's hand-over to Free Flight (`ff`: waits for the recorded flight's end bit 0x283FBC & 0x04000000) never comes; `ffnow` (forces it while the flight is alive, new test command) stopped the flight loop ("no flight tick for 30 s"). No second aircraft was flown above 3 km |
| Ceiling switch off (NOT DONE in a run) | Launcher `-NoHighFlight` gives SKYO_FLIGHT_CEILING = 0 (CheckOnly); the code path for "off" is the log line `SKYO_FLIGHT_CEILING off` and no writes |

**Not checked:** sound at height; wind zones 13-15; aircraft other than the Pulse jet; shadows in a moving plane above 3 km; whether the minimap picture itself changes above 2.75 km (the circle looked as before).

**Fault 37 (lightning glow, B61 check, limited effort):** strike at field 4106 of the 15:09 recording, skyo_vmenu, VR left eye, same camera as the old picture (`build\light\b59\v1_red_4108.png`): old = a straight glow column beside the slanted bolt; now (glow follow on) the glow starts on the bolt at its foot and leans with it, but the top of the bolt still sticks out on the right of the glow's centre by a few tens of pixels (O; `build\menus\b61\c_fault37_vr.png`). Better, not exact: fault 37 stays open (G: the ribbon's vertex middle per height bin is smoothed over 3 bins and 31 of 49 bins are filled, so the top bins are copied from the last filled one). In flat the bolt is outside the chase camera's view in that field, so no flat picture shows it.

## B63: ceiling 30000 and the density hold

- Launchers for `*ufo*` builds set `SKYO_FLIGHT_CEILING=30000` (`-NoHighFlight` = 0) and `SKYO_FLIGHT_DENSITY_HOLD=1` (`-NoDensityHold` = 0). The ceiling still applies in Free Flight only (mode 4); missions keep 3000.
- Density `0x154FF0` = ((P h - Q) h + R) S has its turning point at h = Q / (2P) = 15421 m (minimum 0.3213); above that the game's density rises again (thrust and lift grow). The hold (`vr_landing.h`, `namespace density`) writes P = 0, Q = 0, R = R - Q^2 / (4P) in mode 4 above h*, so density stays at the minimum; below h* - 100 m, or in any other mode, the game's own words are put back (`[skyo-density]` lines).
- Run `s3_alt` (flat, silver UFO, placed): at 20 km `[skyo-density] ... density held at its minimum (R 12250.0 -> 3213.3, P and Q 0)`; sea, land patches and sky draw at 20 and 28 km (pictures `s3_alt_a.png`); back below h*: `below the turning point: the game's own density words put back`. The unaided climb and the altimeter digits at 30.4 km were not read (HUD too small at the test scale).

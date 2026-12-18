# The game's time of day: how to change it while flying (2026-12-16)
O = observed, I = inferred, G = guess. Code read from the patched SLUS_201.34 (gp = 0x289570). Tests: hidden replays of a recording copy with the existing `skyo_flat2` exe
(flat only, no VR run) and words forced at every vblank through patches.txt. Scripts, logs, pictures: `build\inv_clock\`.

## Answer
**Writing the float 0x284324 once per field at vblank is enough.** Light, sky, fog colour, sea, land, objects and aircraft follow in the same field, and the flight path does not change (bit-identical).
Leave the weather words alone in the first version: mission scripts own them, and rain / snow change the flight.

## Words
| address | type | meaning | |
|---|---|---|---|
| 0x284324 | float, 0 <= t < 86400 | clock, seconds of the day | O |
| 0x284304 | float | clock rate, game seconds per FIELD (real time = 1/60) | O |
| 0x28435C / 0x284318 / 0x284348 | int | hour / minute / second, made from the clock by 0x1B2DC8 | O |
| 0x284350 | float 0..100 | overcast: greys and darkens sun and sky, thins the sun flare | O |
| 0x284338 | float 0..100 | scales sun and sky by (1 - x/100) | O code |
| 0x284310 | float 0..100 | haze: fog factor and far distance (docs\FOG.md) | O |
| 0x284328 | float 0..100 | rain: drops, sound, **more drag** | O |
| 0x284334 | float 0..100 | white flakes (G: snow), sound, **more drag** | O |
| 0x28434C | float (missions use 20) | lightning and thunder | O |
| 0x284344 | float, 100 = normal | air density: **flight** (0x155038); one mission writes 50 | O code |
| 0x284360 | float | another **drag** term (0x154FA0) | O code |

## Who moves the clock
- O: 0x1B0C60, called from the flight loop (0x100744), runs 0x1B1108 (lights and colours from the clock) and then 0x1B2DC8(rate) (clock += rate, wrap at 86400). Nothing needs triggering.
- O: mission init 0x1B0E70 sets 43200 and rate 0 when mode word 0x283F7C < 4, else rate 1/60 (real time). So in most missions the clock stands still. Mission scripts then set their own:
  18:00 at 12x (0x13B440), 15:50 at 8x (0x13D900), 16:30 at 1x (0x14F898), 16:48 and later 475x until 19:00 (0x14CC78), others fixed at 7:15, 8:00, 12:00, 19:00. One script (0x13C8DC) sweeps the clock itself.
- O: 0x1359A0 is the "Time Set" page of the developers' debug menu (entry 0x1359A0, index 8 of handler table 0x248F28, name table 0x248F00; 0x135A20 is its clock load, not the entry. Index 9 "Item Set" = 0x135AD0, toggles 0x81/0 in the 127 bytes from 0x3840F4; index 7 0x1357E8 = "Voice Chk". Checked in code 2026-12-18 (prompted by outside notes)) (pad buttons, +-60 or +-600 s per press). It writes the clock, then calls 0x1B2DC8(0) and 0x1B16F8: the same method as ours.
  The menu is called from 0x133FD4 (screen 0x133E88). Whether a player can reach it was not tested.
- O (checked in code 2026-12-18 (prompted by outside notes)): in Free Flight (mode 4) overcast 0x284350 is written every frame by 0x147068 (from the mode-4 frame routine 0x146990).
  Init 0x146FB0 (from mode-4 init 0x146820) builds 20 gate objects of 0x118 bytes (0x146688) from 40 points at 0x250E40 read as 20 pairs (0x40 bytes per pair).
  Each frame 0x1466E8 tests the player position 0x3764F0 (= 0x375FA0+0x550) against each gate; on the first hit the target is 0 if flag bit 1 (0x146808) is set,
  else 0.7 (0x281B04) for gates 0-3 and 1.0 for the rest, reached over 60 frames (0x1F18E0). Then 0x284320 = value and 0x284350 = (1 - value) x 100,
  so overcast goes to 100, 30 or 0. The pairs come in close couples (e.g. gates 0/1, 2/3, 8/9; I: entry and exit of a dark passage). gp-0x5990 = 1 on the dark (bit 1) branch, else 0; 0x147A50 reads it.

## Who reads the clock (all direct references, O)
- 0x1B1108 lights, ambient, sky. 0x1B1EC8 (hour 6..18) and 0x1B2968: sun / night-sky drawing. 0x1EF400: a brightness in an effect (G: cloud layer). 0x1D2004: prints the time on screen in modes 1 and 2 under a flag (I: debug).
- 0x16A178 houses and 0x17DE34 windmills: lit windows outside 06:00-18:00, decided **once, when the object appears**. Objects already present keep their windows.
- 0x147418 (mode 4) and 0x14AF80 (mode 1): I: **music choice** by time (6-9, 9-15, 15-18, night) and weather. A fast clock would change the tune often.
- 0x14CCA0 (one mission): sets the rate to 0 after 19:00. Nothing else.
- No time limit, spawn, score or record code reads it (O for direct references; a block copy would be missed). No direct code path to the save card found (I: not saved).
  A recorded game replay starts from its own clock (0x1E902C reads 0x58BD60).

## Tests (recording run_2026-12-13_01-24-59, flight from field 7320)
- O: rate 20 s per field for 4,482 flight fields = just over one full day: aircraft position equal to the unchanged run in every field. Fixed 17:30 and 22:00 over the same fields: also equal.
  In the rate run up to field 7850 the three random generators were equal as well.
- O, same field 8390 (K.png), light words from RAM:

| time | L0 (toward light 0, y down) | C0 | ambient | sky RGB |
|---|---|---|---|---|
| 12:00 | 0, -0.65, -0.76 | 0.64 0.64 0.64 | 0.07 0.07 0.07 | 160 180 255 |
| 17:30 | -0.95, 0.05, -0.31 | 0.39 0.28 0.14 | 0.05 0.15 0.19 | 150 90 50 |
| 19:00 | -0.93, 0.36, -0.11 | 0.25 0.25 0.45 | 0 0 0 | 5 5 25 |
| 22:00 | -0.48, 0.85, 0.21 | 0.25 0.25 0.45 | 0 0 0 | 5 5 25 |
| 05:30 | 0.95, 0.26, -0.17 | 0.25 0.25 0.45 | 0.03 0.04 0.06 | 35 39 63 |

- O: the game's wing lights come on by themselves in dark pictures, also under overcast at noon.
- O code: at 06:00 and 18:00 one fill light switches between its day and night direction in one step (I: a small jump in shading). The tables are hourly and blended, so 18:00 to 19:00 goes from orange to night.
- Weather, forced from field 1, compared to field 8400: overcast 100 = same path; lightning 20 = same path; **rain 100 and flakes 100 = different path from field 7731** (74 kt becomes 70 and 68 kt).
- O: this mission drives its own weather during flight (overcast 0 to 92, rain 1.4) and recomputes 0x284338 and 0x284310 from the overcast each field, so forcing those two had no effect here. They remain untested.

## Our renderer (src\vr)
- O: far land, far objects and the new sea read the light words 0x57A640.. / 0x57A050.. every field; no source line reads the clock. Far land and sea followed in S.png.
- O: sun glitter uses light 0 only and fades out below the horizon: no moon glitter at night (22:00: glitter 0.00).
- O: far houses and windmills always use the **day** windows (tools\farland\build_farobj.py, OVR), so at night they change when the near model takes over. Existing limit, more visible with a live clock.

## Recommended control (I)
1. Host clock T. Each vblank in flight: write T to 0x284324, then T += speed / 59.94, wrapped to [0, 86400). Never write NaN, a negative value or 86400 and above. Do not write the rate word.
2. Speeds: stop, 1x, 60x (a day in 24 min), 600x (2.4 min), 3600x (24 s, for showing off). Step +-1 hour; ease over about 1 s to hide the jump.
3. Mission time M for "back to the mission's time": before writing, compare the word with (last written + rate word). Equal: M += rate. Different: the mission set the clock, so take its value as M.
   "Back" = write M once, then stop writing. A new mission switches the control off.
4. Advance only in flight and not in pause: the game's own update seems to run in pause too (I, static). Switch off = no write at all.
5. Later, if wanted: overcast 0x284350 as a held value is harmless to the flight here, but the mission script ramps it back when released. Rain, flakes, air density and 0x284360 only with a clear "changes the flight" label.

## Not checked
VR build; pause; music change; other missions and modes (one mission tested); the 06:00 and 18:00 steps in motion; stars, moon and sun flare in a picture with open sky; results screen; long play at 3600x.

Pictures (not in git): `build\inv_clock\K.png` same view at 5 times, `L.png` accelerated day, `S.png` sea, `M.png` against the unchanged run, `W.png` weather.

## In VR (2026-12-16)
The clock control (Page Up / Page Down / Insert / Delete, SKYO_CLOCK_CTL) is on by default in the VR builds skyo_vr and skyo_next3 too; any window may have the focus, as for the other VR keys.
O: hidden VR replay, three scripted Page Ups at field 7400: day to night in the eye pictures (`build\main_build\ck1.png`), heading, height and speed equal to the run without keys in all 8500 fields. Not checked: headset, real key presses in VR.

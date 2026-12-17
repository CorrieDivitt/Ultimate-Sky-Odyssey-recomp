# Lightning in the original game (I55, 2026-12-17)

Reading and offline analysis only: SLUS_201.34 and existing RAM dumps. No run, no build, no picture of a bolt was looked at.
O = observed in code, data or a dump; I = inferred; G = guess. gp = 0x289570. Positions are 64-bit integers, 1 m = 32768, y down, sea at 0. Fields are 1/59.94 s.

## Answer
- **Random storm strikes (O, code): two short-lived drawn effects and one sound. No light, ambient, sky, fog or fade word is written** by the spawner (0x1B18E8), the updates or the draws. So land, sea and aircraft don't change (I for the screen).
- **But the game does have a full-screen flash (O, code), used only by scripted events**: word 0x28432C, drawn by 0x1B2EC8. The random strike never sets it.
- One mission script also draws a 400 m glowing disc on the ground under a vertical bolt (O).

## 1. Who strikes, and when
| source | condition | effect |
|---|---|---|
| A. general storm, 0x1B18E8, called once per field from 0x1B0C60 (0x1B0C98) | float 0x28434C >= 1 | bolt 0x1D + cloud 0x0C + thunder |
| B. mission script 0, 0x1371D0 (from its update 0x136C50) | overcast 0x284350 > 50 and bit 0 of 0x283A50; not 0x28434C | as A, plus ground disc 0x47 |
| C. scripted object, 0x16B278, event kind 100 (table 0x261F80, row 0: object group 32, animation step 2) | once | three bolts + cloud + **full-screen flash** + thunder |
| D. 0x17EA90, an object that starts effect 0x93 and sound 0x53 | aircraft within the object's radius | **full-screen flash** only, no bolt |

Timing of A (O): counter 0x283DE0 counts fields; a strike comes when it passes table[index] / int(setting x 0.15), table 0x26B340 = 512, 255, 128, index 0x283DE4 = random 0..2 chosen at the previous strike.
- Setting 20: 170, 85 or 42 fields (2.8, 1.4, 0.7 s). The first wait is always the long one.
- **Settings from 1 up to about 6.6 divide by zero (the code then executes a break). Never write them; use 0, or 7 and more.**
- At 0 (below 1) the thunder sounds are stopped and the counter stands still.
- Timing of B: counter 0x283A78, table 0x24D4D8 = 511, 255, 127 fields. Distance to the goal 500 to 23,500 m, aircraft less than 800 m above the goal point, and a z range (goal -22 km to +2 km).

Random numbers come from 0x1CEB50 (seed 0x283628). Forcing the setting to 20 in an earlier test left the flight path bit-identical (GAME_CLOCK.md).

## 2. Which missions
Script tables 0x24CFA0 (set-up), 0x24D020 (update). The current number is the stage word 0x282EA4 (I: indexes these tables; a dump with stage 17 has exactly script 17's weather).
| script | storm |
|---|---|
| 0 | source B, when overcast > 50 in the approach |
| 11 | 0x13C238 writes 20 while aircraft z is about 73.1 to 84.8 km, else 0 |
| 17 | set-up 0x13DCD8 writes 20: whole mission, with heavy rain and overcast 100 |
Other writers of 0x28434C: mission reset 0x1B0E70 (0) and the developers' menu 0x134704 ("Thunder"). No others by gp or lui address (O). In mode 4 with stage 17 the setting was 0 (O, 23 dumps): scripts don't set it there.

## 3. Place and life
- Place (O): 0x1CE4B8 with camera 0x457230 (pointer 0x283FE8): x = (random 0..31 - 16) x 50 m (-800 to +750), forward = 1000 + 40k m, k = 0..7 (1000 to 1280). Only x and z are kept; heights are fixed: bolt 800 m, cloud 840 m. Fixed in the world afterwards, so it doesn't follow the camera.
- Both live in the effect pool **0x3C7440, 512 slots of 0x440 bytes**:

| offset | meaning |
|---|---|
| +0x00 | flags: bit 31 = in use, bit 29 = created this field and not active yet, 0 = free (old contents stay until reused) |
| +0x08 | class: 0x1D bolt, 0x0C sprite cluster, 0x47 ground disc |
| +0x14 | draw routine: 0x1A1758, 0x19F820, 0x1A4908 |
| +0x24 | age in fields, +1 per field in the pool loop 0x19C168, stops while 0x283F48 is not 0 (O) |
| +0x2C | bolt variant 1..5 |
| +0x2D | bolt: 1 = long version; cluster: sprite group, **14 = the lightning cloud** |
| +0x100 / +0x108 / +0x110 | position x, y, z (64-bit) |
| +0x174 | bolt: yaw, turned to the camera every field |
| +0x178 | 90 = vertical (variants 1, 2) |
| +0x268 | bolt: size row 1 or 2 (random) |

- Life (O): bolt 8 fields (0.13 s), long version 64; cloud 11 fields; ground disc 8.

## 4. Drawing
**Bolt 0x1D** (update 0x188870, draw 0x1A1758)
- A flat sheet of 50 x 50 m textured quads, 800 x 350 m (rows at 0x267460), always turned to the camera about the vertical axis. Long version: 40 m quads, 10 x 4 = 400 x 160 m.
- Variants 1, 2: vertical, from about 800 m down to the sea, starting 45 or 90 m below the spawn point (I: direction). Variants 3, 4, 5: horizontal sheet in the cloud, 800 m wide.
- The vertical one doesn't look for land (O: no ground query), so it can end inside or in front of a hill (I).
- Colour (80, 100, 200) at 0x267450, alpha 128 - 16 x age (long: 128 - 2 x age), **additive** (ALPHA 0x48).
- Texture: TBP 0x2B58, 0x2B8C, 0x2BCC, 0x2BFC, 0x2C2C for variants 1..5 (0x2B28 is index 0, not used here), 128 x 64, 8-bit palette. TEX0 table 0x2673F0.
- Quads with a distance value of 2000 or more are skipped (0x1CDD78; unit not checked).

**Cloud 0x0C, group 14** (update 0x1862A0, draw 0x19F820): 56 camera-facing sprites of one generic puff type, spread over roughly 1300 m x 200 m x 700 m, placed through the generic sorted sprite list. No fade found, it is on for 11 fields. Blend and texture not decoded. Group data: pointer 0x283EC8, offset table entry 14.

**Ground disc 0x47** (update 0x18B9B8, draw 0x1A4908), source B only and only for vertical bolts where the ground is below about 180 m: fan of radius 400 m, 20 m above the ground found by 0x1375F8 (sea if none); centre (100, 150, 200), rim 0, alpha 128 - 16 x age, additive, no texture.

**Full-screen flash** 0x1B2EC8 (sources C and D): state word 0x28432C: set to 1 = start, the game makes it 2 while running, 0 = off. Counter n = 0x283DB0, 0 to 63 (about 1.07 s; stops counting while 0x283F48 is not 0, I: pause).
One sprite over the whole 640 x 224 field, colour (100, 100, 150), alpha 127 - 2n, additive (0x48). It brightens the finished picture evenly: no direction, no lights.

**Recognising them in our renderer:** read the pool (exact class, place, age) instead of guessing from primitives. Textures alone are weaker, because other effects could use the same page.

## 5. Sound
Names from the sound name table 0x247FA8 (4-byte pointers): 0x38 ThunderFar, 0x39 / 3A / 3B ThunderA / B / C, 0x3C ThunderNear, 0x3D ThunderNear2.
- A: vertical bolt = 0x3C; horizontal = 0x38 + k/2 (O). k is the distance step, but the nearest one gives "Far", so it isn't a distance scale in practice.
- B: 0x38 + k/2 for every bolt. C: 0x3D up to 11.5 km.
- **Started in the strike's own field, no delay, and the start call takes no volume, distance or pan** (0x1C9198 -> 0x1C8B20 writes the default 0x1000 to each) (O).
- The same sound isn't started again while it still plays (0x1C8D60). Last handle 0x283DD0.

## 6. Can it hit or push the aircraft?
- A and B: no. No spawner, update or draw of 0x1D, 0x0C, 0x47 reads or writes the aircraft apart from B reading its position (O). The pool itself is only walked by the update loop, the draw loop 0x1B0200 and the debug menu (I: so nothing else tests for a hit).
- Separate electric hazards do act on the aircraft, with sound 0xDA "Thunderbolt" and sparks (class 0x1E) on it: mission script 19 (0x13E8C0) below 1000 m, and the objects at 0x16A920 to 0x16B07C, which also turn it. They add a random amount to one of 8 floats at 0x37668C (I: damage). Not lightning strikes; leave them alone.

## 7. Strikes in existing material
- `build\inv_marker\out\*_ram.bin`: 11 dumps in stage 17, setting 20. Dead slots hold a vertical bolt (variant 1, row 2) at (96554, -800, 148646) and its cloud at -840, about 1.1 km from the aircraft (O). No dump has a live one: 149 dumps checked.
- **Recording run_2026-12-15_15-09-24 therefore contains natural strikes** (I, from the counter in two dumps: near fields 4406 and 5221, +-3).
- No stored eye picture of those fields remains.

## 8. What our renderer can use
1. Each vblank scan the 512 slots for class 0x1D with the alive flag. New slot, or smaller age = new strike. Take x, z, variant, age, +0x2D.
2. Light point: vertical = a line from 800 m to the sea at x, z; horizontal = an area at 800 m.
3. Class 0x47 alive = the game says where the ground is hit.
4. 0x28432C not 0 and n (0x283DB0) = the game's own screen flash.
5. 0x28434C = storm strength.
6. 0x283DD0 / the thunder ids, if the sound is to be delayed.
All reads; nothing has to be written to the game.

## 9. Build outline (proposal)
1. **Read and log** (switch, off by default): strike list with place, variant, field. Prove it on the recording above.
2. **Own flash**: one extra light (position, colour about (80, 100, 200) / 255, strength, age) for far land, near land, sea, clouds and aircraft, additive, falling off with distance. The game's 8 fields are very short; suggested 0.15 s fade, perhaps one weaker second pulse. Near land drawn by the game's own colours needs the light added in our shader.
3. **Bolt**: keep the game's sheet, add glow; reflection on the sea = the sheet mirrored at y = 0, blurred by the waves. End vertical bolts on the ground.
4. **Full-screen flash** (C, D): in VR scale or replace it.
5. **Thunder**: distance / 340 m/s gives 3 to 4 s at 1.0 to 1.3 km. Needs a hold on the sound start in A and B only: a separate step with its own switch. It must not touch the random numbers.
6. **Shadows**: later, vertical bolts only.

Setting: `lightning = off / reduced / full`, plus a strength 0..1 for the flash. Suggested: flat full (1.0), **VR reduced (0.35)**, with a slower rise (2-3 fields), no second pulse, at most one flash per second, and the full-screen flash capped. Off = the original look. Reduced should also scale the game's own flash (0x1B2EC8).
Safety (general rule, not from the game): keep under 3 flashes per second. The game's shortest gap is 0.7 s at setting 20, but higher forced settings go past it.

## 10. Forcing a strike for a test
- Best, natural: replay a **copy** of run_2026-12-15_15-09-24, dump fields 4400 to 4416 and 5216 to 5230.
- Any other replay: patches line `1 0028434C 4 41A00000` (setting 20); first strike 171 fields later. Already used in `build\inv_clock`.
- The screen flash alone: write 1 to 0x28432C **once**, not every field (that would restart it). Not tried.

## Not checked
The look on screen; blend and texture of the cloud; unit of the 2000 cut-off; mission names; which missions hold objects C and D; what the VR build does today with the full-screen flash (src\vr\vr_mesh.cpp gives a full-field sprite owner 254, so it may go to the HUD tiles); how near land could take an extra light.

---
# Built (B58, branch `lightning`, 2026-12-17)

O = observed in a run or picture, G = guess. Games: `skyo_flat_light`, `skyo_vlight` (runtime clone `build\wt_shadow_pnr`, new game names only; `native-skyo_flat_shadow`, `native-skyo_vshadow` and their games folders were byte-identical before and after: md5 over 810 files, same). Scripts, logs and labelled pictures: `build\light\` (`report\`).

## Gate A (O)
- **Strike log** (`vr_bridge.cpp`, `lightning_vblank`; read only; on with `SKYO_LIGHTNING_LOG=1` or any mode): each vblank scans the 512 pool slots for class 0x1D with bit 31 and logs a new slot or a smaller age: slot, variant, long flag, place, age, distance, ground under it (heightmap), 0x28432C, 0x283DB0, 0x28434C. The offsets of section 3 match (checked first on a dead slot of an inv_marker dump). In the recording of run_2026-12-15_15-09-24 it logs 19 strikes in fields 3121-4921, 4406 among them (the one the owner's notes expect: 4406 +-3).
- **Does the original bolt show (O, flat, `report\a_orig_4400.png`, strike at 4406)**: yes, as a thin white-blue sheet in the sky left of the aircraft for about 6 fields (4406-4412); the land, sea, aircraft and rain do not change (mean picture brightness 79.4 before, 79.4-80.3 during). The log's place (1255 m away, horizontal variant 3) fits the picture. The replay says DIFFERENT at frame 15 (as in earlier runs) but the strikes repeated bit for bit in every run of the same build.
- **The game's own full-screen flash in VR (O, `report\vr_game_flash_4290.png`)**: forced with the new test command `setw 28432C 1` (once, `vr_landing_test.h`). The whole picture in both eyes goes lilac (mean 179 against about 100). The flash is the `fade_add` pair of `vr_mesh.cpp`, applied over the world in each eye and over the panel: it does reach the HUD panel (panel mean 27.5 with the flash; 19.2 with the cap below, so I think the tiles are tinted too; a flash-free panel was not dumped for comparison).
- The bolt is where the log says in both flat and VR (VR both eyes: `report\vr_eyes_4409.png`).

## Gate B
| item | state |
|---|---|
| 3 light | done: `SKYO_LIGHTNING=0 / reduced / full` (default 0), `SKYO_LIGHTNING_STRENGTH` (default 0.35 reduced, 1.0 full), `SKYO_LIGHTNING_GAIN` (default 1.3), `SKYO_LIGHTNING_RADIUS` (900 m). One extra light, colour (80,100,200)/255, `1 / (1 + (d / R)^2)` of the distance d to the bolt (vertical: the nearest point of the line from 800 m to the ground; horizontal: the point at 800 m). Reaches the far land, the near land and objects (the game's own prims), the far objects, the sea, aircraft and the see-through prims (blend 1: clouds, rain, haze) through the shadow pipelines. Not lit: the sky, additive prims, the HUD. About 0.15 s (9 fields) fade. |
| 4 bolt | glow done for the vertical variants only (two enlarged faint copies of the game's own triangles); horizontal variants got a grid pattern from the overlapping copies and have no glow (the game's sheet is untouched). Sea: the body is lit and a reflection streak of the bolt is drawn (O, `report\sea_final_glow.png`). **Not done: ending vertical bolts on the ground** (the heightmap is read and logged, and is the bottom of the light line; the game's sheet is not cut: the depth test hides what lies under the land). |
| 5 defaults | flat full, VR reduced (launchers). Reduced: strength 0.35, rise over 3 fields, no second pulse; full: rise 1 field, one second pulse 0.45 about 5 fields later. At most one of our flashes per second (O: of the 19 bolts of fields 3121-4921, 15 got a light; 4 were logged `light skipped (less than 1 s ...)`: 3336, 4149, 4363, 4706). Reduced also scales the game's own full-screen flash by the strength (O: eye mean 179 -> 116). Off leaves it as it is. |
| 6 switches | launchers `-NoLightning` (flat and VR); live key **Shift+F8** (`SKYO_LIGHTNING_KEY`, virtual-key code, 0 = none; F8 was free, F11 is the flat full screen). |

Design notes: the light rides on the shadow pipelines (`far_sh`, `world_sh`, `sea_sh` shaders, `shadow_common.glsl` `lt_light`), because only those carry the eye-relative position. While a flash is on and the sun shadows give nothing (off, sun under the horizon, first drawing) the same pipelines run with strength 0 and no map read (`sh_lt_only`), so lightning needs `SKYO_VR_LAND_OWN=1` (our land); the launchers set it. The three map images get their layout once (barrier) when `SKYO_LIGHTNING` is not 0. The light is timed one field after the pool scan (`SKYO_LIGHTNING_DELAY`, default 1) so that it starts with the bolt (O: with 0 the light was one picture early).

## Checks (O)
- **Off = shadow build**: flat, run51 parked fields 3800-4800 (every 100, 11 fields), `skyo_flat_shadow` against `skyo_flat_light` with `SKYO_LIGHTNING=0` (shadows started off, smoothing off): 0 differing pixels in 11 of 11 (final exe).
- **On/off pictures**: flat, same strike 4406, aircraft + land + rain (+ sea in `sea_final_glow.png`): storm day (the recording's clock): `report\flat_glow.png`; dusk 16:30 and night (clock forced) `report\flat_dusk_night.png`; VR both eyes `report\vr_eyes_4409.png` (off / reduced / full: eye mean 82.9 / 88.6 / 92.6; taken before the horizontal glow was dropped, w_final after it: reduced 88.3). Sea at dusk over the open sea: `report\sea_final_glow.png` (the streak and the lit water).
- **Brightness per field** (mean 0..255 of the flat picture, 1600 x 900, `report\brightness_*.txt`, plots `flat_brightness_*.png`): storm day, strike at 4406 (bolt first seen in the picture of 4406 / 4407): off 79.4 -> 80.2 (the bolt alone) at 4407; full 95.2, 88.7, 88.1, 84.7 at 4407, 4409, 4411, 4413, back to 78.8 at 4416 (about 9 fields = 0.15 s); reduced 83.8, 84.9, 82.3, 80.5 (peak at 4409, +4.9 after the 3-field rise; about 0.3 of full). Night: 27.9 -> 43.1 (full). Dusk: 65.5 -> 80.3. Over the sea at 16:30: off 104.8, full 118.1.
- **GPU (VR offscreen 3472 x 3472 per eye, rain recording to field 5300, 17 flashes in the run)**: whole eye pass per one-second window, mean of window means / median p95: off 4.641 / 5.029 ms, reduced 4.634 / 5.046, full 4.618 / 5.122. So no cost is visible at window level (limit 0.5 ms p95 during a flash); one picture's p95 inside a flash was not separated (G: the flash adds a few arithmetic operations per pixel on pipelines that are already in use).
- **Validation (flat)**: `validation messages 0` in the flat runs (the flash path, the strength 0 path, blend 1 variants included). The VR offscreen log has no validation counter.
- `-CheckOnly` of both launchers with `-Build skyo_flat_light` / `skyo_vlight`: all files True, `SKYO_LIGHTNING = full` / `reduced`, `0` with `-NoLightning`.

## Not done / open
- Ending vertical bolts on the ground (above). Thunder, shadows from lightning (not asked).
- The sea streak shows in one scene only (open sea, dusk); a calm night sea and the near coast were not looked at. The streak width follows the wave roughness (G).
- Glow of vertical bolts shows a faint grid at the peak (viewed, `sea_final_glow.png` lower left).
- Strength 1.0 on land is strong (the hill turns snow-blue: mean +15 of 80); tune with `SKYO_LIGHTNING_GAIN` / `_STRENGTH`.
- The sky is not lit (the game's own flash does that). The scene's HUD is not lit. VR in the headset: not run (offscreen only).
- The heightmap loader runs only with the landing guide on (launchers set `SKYO_LANDING_GUIDE=any`); without it the bolt's bottom is the sea (logged `no heightmap yet`).

---
# B59 (branch `lightning`, 2026-12-17): four fixes

O = observed in a picture or log. Pictures: `build\light\b59\`. Switches (all default on; `SKYO_LIGHTNING=0` leaves everything as it was, checked below).

1. **Glow (FAULT 31), done (O).** The enlarged copies of the game's sheet are gone. `lt_build_glow` (vr_mesh.cpp) takes the vertices of the game's bolt sheet (TBP 0x2B58 / 0x2B8C vertical, 0x2BCC / 0x2BFC / 0x2C2C horizontal), finds its centre and frame (up from the camera matrix, right across the line of sight) and draws our own untextured additive mesh with a vertex alpha of (1 - s^2)^3: vertical = a soft strip (60 m half width, a fainter 3.2 x wider one, soft at both ends) plus a soft pool at the foot; horizontal = two soft ellipses over the sheet. No texture, so no tile border and no grid (`b59\t2b_crop.png`, `t3b_sea_crop.png`, `v1_red_4108.png`, `v1_red_4409.png`). `SKYO_LIGHTNING_GLOW=0` = none, `_GLOW_AMP` (0.30), `_GLOW_W` (60 m). **Left as it is: the game's own sheet has a straight faint edge (its transparent tile border; visible in the off pictures too, `v1_off_4108.png`, `t2b_crop.png`).** It is not ours and not cut (it is the game's alpha).
2. **Sea under a horizontal bolt (FAULT 32), done (O, `t3_sea.png`).** `sea_sh.frag`: variants 3-5 give only a broad faint sheen (wide angle, 0.22 of the strength, no point); vertical bolts keep the streak, but the foot now has a width of its own (50 m, so no hard apex) and the streak fades in over 120 m; a vertical bolt that ends on land more than a few metres above the sea gives no sea streak.
3. **Sky (FAULT 33), done (O).** A disc of our own in the sky list (rotation only, no depth, so land and sea cover it, nothing at the horizon) round the bolt's direction, alpha a Gaussian of the angle (sigma 0.42 rad, zero at 63 degrees), colour (100, 120, 230), strength `SKYO_LIGHTNING_SKY` (default 0.16, 0 = no sky light) times the flash intensity (so it follows the strength setting, the one-flash-per-second limit and the reduced VR level). Weaker than the bolt.
4. **Bolt ends at the ground (item 4), done for vertical bolts over land (O).** The bridge sends the ground under a vertical strike (heightmap `up_wide`, only more than 2 m above the sea) for the life of the bolt (12 fields, long 68); the mesh builder cuts the game's sheet triangles at that world height (Sutherland-Hodgman, uv and colour interpolated). `SKYO_LIGHTNING_CUT=0` = not cut. Needs the heightmap (landing guide on, as before). Over the sea nothing is cut. In the picture the bolt ends at the foot of the hill (`v1_red_4108.png`); the game's own picture (off) looked the same there because the hill hides the foot by depth, so the cut is visible only where the sheet would hang in the air over lower ground (G: not seen in a picture).

Test aid: `[skyo-lightning] GPU single eye passes` (vr_render.cpp) = the timestamp of single eye passes inside a flash against the rest.

## B62: FAULT 37, the glow along the VISIBLE bolt (`SKYO_LIGHTNING_GLOW_FOLLOW`)
- Cause (O): the bolt sheet is a ribbon whose vertices run straight up (the middle of the vertices per height moves only -1..6 m), but the bolt you see is the bright line INSIDE its texture, which wanders by up to 140 m across the sheet; so the B61 glow (ribbon middle) stood in a straight column beside the bolt's upper half. The old note "31 of 49 height bins filled" is only about where the ribbon has vertices (guess: it did not matter).
- The texture (128 x 64) is white in colour; the bolt's shape is in its ALPHA channel (the game's blend is Cs * As + Cd). That is why the first try with colour alone found the ribbon middle again.
- Method (every field a bolt is drawn, from run-time data only, nothing stored): the bridge keeps a copy of the small textures that arrive while the lightning is on (`lt_texture_note`, memory only); every bolt triangle is sampled over its barycentric grid (24 x 24), each sample takes its texel through the triangle's UVs (clamped), weight = (brightness x alpha)^3, and the sample's 3D place is projected from the eye onto the glow's plane (so a bolt that leans towards or away from us lands where it is drawn). Per height bin the glow centre is the weighted mean; the strip's length is the extent of the visible line (samples above 10 % of the peak weight). Cost: about 30,000 samples per field while a bolt is up (not measured separately; no change in the pacing lines).
- Switch: `SKYO_LIGHTNING_GLOW_FOLLOW` 1 (default) = the visible line; 2 = the ribbon middle (B61); 0 = the straight strip (B59). If the texture copy or the line is not found the ribbon middle is used and the log says `NOT FOUND`.
- Log: `glow path (field N): VISIBLE LINE used from the bolt texture <hash> ..., centre offset X to Y m; visible line minus ribbon middle at 5 heights (m): ...` (once per strike). Strike at field 4106 (the owner's picture): -140 m at the top, +79 m at the bottom; strike at 3121 (other texture): +112 m at the top, -44 m at 50 to 75 %.
- O, pictures `build\menus\b62\c_fault37_new.png` (offscreen VR, fixed view toward the bolt, left eye): strike at 4106 and the strike at 4149 (leans the other way): the new glow lies round the bolt from its foot to its top; the old one is an upright band that the bolt's upper part leaves (A) or that lies to one side of it (B). A hard vertical edge beside the glow (guess: the edge of the sky light) is there in both and was not touched.

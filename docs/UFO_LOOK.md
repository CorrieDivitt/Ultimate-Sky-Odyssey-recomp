# Making the two UFOs look better (I63, 2026-12-17)
O = observed in the game's data or a recorded field, I = inferred, G = guess. Scripts and pictures: `build\inv63\` (not in git). Nothing in `src\` was changed.

## Answer
**Yes: option B.** Both hulls are shapes turned round one axis, 24 straight pieces per turn. What reaches our renderer fits the model file to 4 mm, in the same order, so the hull can be rounded at run time and drawn with a real per-pixel reflection. No game data needs to be stored. The balls under the hull can glow blue with the engine.

## 1. Shape (O, model file `OBJJ.AMD` slots 9 and 10; y down, metres)
| | silver (9) | gold (10) |
|---|---|---|
| hull | node 12: 1,560 triangles (brim, cabin wall, 12 windows, dome) | node 1: 408 triangles |
| underneath | node 11: floor disc 144 + **3 balls** of 224 | node 0: **8 half balls**, 56 each |
| aliens | nodes 0-10: 11 figures of 110 | nodes 2-12: the same 11 |
| windows | 120 see-through triangles, untextured, half dark | none |
| size | 10.0 m across, 3.5 m high | 10.0 m across, 5.3 m high with the balls |
- 24 pieces per turn: a 15 degree corner at each, edge middles 4.3 cm inside the true circle. Rings are slightly oval (silver up to about 2 %, gold's dome 3 to 6 %); the rounding keeps that.
- The dome is **not see-through** on either. Only silver's windows are; gold's aliens can't be seen from outside.
- No part spins or moves against the hull (O: one pose fits hull and balls in 6 silver and 7 gold fields, worst corner 4 mm).
- 9 and 10 exist only in `OBJJ.AMD` (O: no vertex match in `OBJ.AMD`).
- Format correction (O): a CXM primitive is vertices, **normals, colour, UVs**. `docs\MODELS.md` and `tools\cxm.py` have another order.

## 2. How the game makes it shiny (O, prims of fields 4700-7600)
1. Lit pass: TBP 0x1A40, 512 x 256, colour x light per corner.
2. Second pass, hull only (1,560 / 408 triangles): TBP 0x2710, 128 x 128, TFX 3, ALPHA 0x44, second context (PRIM bit 0x200). A white texture whose alpha (47..121) is a **cloud picture**. Gold = yellow corner colour (7C 6D 00).
- UV = 0.5 x the model's own normal (z, x) + one offset per field, to 4 decimals. **The view direction isn't in it**: the clouds are painted on from above and slide along, so it never looks like a mirror.
- Both passes rebuilt from the records look the same as the game's picture, judged by eye (`check_silver.png`, `check_gold.png`). The balls and the floor get pass 1 only, which is why they look black.

## 3. What our renderer gets
- **Recognise:** aircraft word 0x283F24 = 9 or 10, the own tag (record byte +124; SMOOTH_MOTION.md: both UFOs tagged at 1.08..6.01 m), and the triangle counts above. If any check fails, draw as today.
- **Positions:** yes, back to model space through the aircraft's pose or a fit. **Normals:** not in the prims. From the second pass: n.z = -2(s - s0), n.x = 2(t - t0); the sign of n.y and the offset from the triangle's plane. Or read the normals from the loaded model in the game's memory (I: cleaner; address not looked up).
- **Balls:** the connected parts of the own hull batch with no second pass that aren't centred on the axis. Silver: radius 0.70, 2.28 m from the axis, at 90, -31 and -149 degrees. Gold: radius 1.05, 3.04 m from the axis, every 45 degrees.
- **Other uses (O):** the mission briefing draws the same UFO; that is a menu picture and wouldn't change. Not seen: rivals, hangar, replay.

## 4. Options
Costs are guesses (G); nothing was built or timed.
| | look | risk | GPU per eye | work |
|---|---|---|---|---|
| A same mesh, new reflection | real metal, but the corners in the outline stay | low | 0.05-0.15 ms | 1 session |
| **B rounded mesh + A** | round outline, calm reflections | low to medium: recognising it, windows, smoothing class | 0.05-0.2 ms | 1-2 sessions |
| C = B + own parts (rim bead, seams, hull mirrored in itself) | most detail, less the game's own design | medium: taste | 0.1-0.3 ms | 2-3 sessions |
- **Rounding** (`refine.py`): angle and radius are interpolated instead of x and z, plus a curve along the profile where the normals agree. 16 pieces per triangle: 1,560 -> 24,960 and 408 -> 6,528, largest move along the profile 7.5 cm. No cracks (O: both hulls keep their number of closed edges; silver's 264 open edges were open before). The hull is rigid, so this is done once per flight; after that only the pose changes.
- **Reflection:** the sea shader's sky function (horizon and zenith colour, sun glow) + the game's cloud texture + our sun direction for the highlight + sea or land colour with haze below the horizon. The shadow map could switch the highlight off under a cliff.
- **Gold:** true gold under a blue sky turns grey, so the mock-up mirrors brightness more than colour. That is a choice of taste.
- **VR:** both eyes must use their own eye position. Use the own-aircraft smoothing class. Blur the reflection with distance (shimmer).
- **First person:** the original game and the flat build show a clear view, no hull (O, pictures). The VR build does draw the own UFO in first person (SMOOTH_MOTION.md), which fits the grey shell the notes mention (I). Leaving both hull passes out in camera mode 2 should clear it (I, not tried); a window frame or rim could be put back later.

## 5. Propulsion glow
- **Ball:** lit from inside, blue, whiter in the middle near full power. **Halo:** light scattered along the view ray up to the first surface, a closed formula, no billboard, so it's right in both eyes. **Hull:** each ball as a small light plus its mirror image. **Ground and sea:** a blue pool that fades out with height, gone by about 25 m.
- **Strength:** p = RPM 0x3765C4 / 100 (it already lags the throttle 0x3765C0); glow = 0.06 + 0.94 p^1.6, eased over about 0.4 s, never faster than 2 per second. No pulsing, no noise.
- **Boost:** no boost word is confirmed in our notes. Triangle ramps 0x3765CC to 100 or 0 (HOTAS_INPUT.md: gear, flaps or boost, G). Until that's settled: full at 100 % RPM.
- Switch: `SKYO_UFO_GLOW=0|1`, default 0.

## 6. "Sports Model"
`mock_sports.png`: a closed lens with a low top set forward, a longer tail and one flush ring of light. Made from formulas in `glow.py`, not copied from anything. Same shader with a rougher metal. It replaces the own hull draw, so it needs no slot in the game's files for its look.

## 7. Other planes
The method needs the second pass only for normals. The reflection suits bare-metal hulls (G: Me-262, pulse jet, perhaps the F4U); the rounding only suits round bodies, with a curve from the normals. The Stealth should stay matt. The earlier recordings (one aircraft) have no second pass; the others weren't recorded.

## Build outline (each part behind its own switch, default off, off = byte-identical)
1. `SKYO_UFO_LOOK=0|1|2` (0 today, 1 = A, 2 = B). In `vr_mesh.cpp`, collect own prims with TBP 0x1A40 / 0x2710, check the counts, log one line when it takes over.
2. Build the rounded hull once, keep it in model space, drop the game's two hull passes from the world list, draw with the pose. Windows and aliens stay the game's.
3. New shader pair; sky, sun and fog values from what the sea already gets.
4. Glow: ball shading, halo, hull light; then the ground pool in the land and sea shaders.
5. Own-plane shadow: keep casting from the game's prims.

## Not checked
The headset; cost; a build; rivals, hangar and replay; dusk, night and cloud (the sky colours come from the game, so they should follow, I); the address of the model in memory; the boost word; the flat picture's smoothing class for a hull of our own.

## Pictures (`build\inv63\`, this PC only)
`flat_build_today.png` = real pictures of our flat build (storm mission). `mock\mock_{silver,gold}_{chase,side}.png`, `mock_glow_{below,behind}.png`, `mock_sports.png` = mock-ups. They use the real mesh, the game's noon light values, a made-up sky with the game's cloud texture, and a software renderer.
The "today" panels at noon weren't compared with a noon picture: both free-flight test runs stopped before one. The real noon gold may be less green.
Trap for later runs: patch values are hexadecimal, so aircraft 10 is `1 00283F24 4 A`. `10` means aircraft 16, and the game ran wild. With the UFO the recorded flight doesn't end, so the test script's `ff` waits forever.

## Built (B63)

- **Switches.** `SKYO_UFO_LOOK=0|1|2` (default 0 in old builds, 2 in `skyo_flat_ufo` / `skyo_vufo` through the launchers; 0 = the game's own draw, nothing held back). `SKYO_UFO_GLOW=0|1` (default 1 through the launchers). Launcher switches `-NoUfoLook` (also turns the glow off), `-NoUfoGlow`, `-NoDensityHold`, `-NoHighFlight`. Tuning (env): `SKYO_UFO_POOL`, `SKYO_UFO_HALO`, `SKYO_UFO_HULL_LIGHT`, `SKYO_UFO_CONTRAST` (1.5).
- **Recognition (CPU, `src\vr\vr_ufo.h`).** Aircraft word 0x283F24 = 9 or 10, own tag, flight, pass-2 count 1560 / 408, pass-1 count 2376 / 856 (gold in flight also showed 912 = 856 + 56: accepted, one more 56-triangle piece; the build still found 8 round balls and gave nothing back), every pass-2 triangle has its pass-1 twin, round balls found by sphere fit (3 / 8), hull is a body of revolution (silver variances 0.58 / 4.32 / 4.31, gold 5.19 / 2.57 / 5.11). Any doubt = the game's draw as today, one log line `[skyo-ufo] ... NOT used ... <why>` per distinct reason.
- **Hull.** Every hull triangle is cut 4 x 4 (silver 24960, gold 6528 triangles) with radius / angle / height interpolated round the axis and the normals smoothed (35 degree threshold); balls cut 3 x 3 and projected onto their fitted sphere. Rebuilt every field (about 0.5 - 2 ms), not once per flight.
- **Shading (`ufo.frag`).** Per pixel reflection of the game's own sky colours (horizon / zenith from the field), cloud texture (the game's TBP 0x2710 alpha), our sun, ground below the horizon (made-up land or sea tone), Fresnel metal (silver darker, gold richer), contrast curve. Drawn at the place of the game's hull in the world list, so the silver's see-through windows still blend. Each eye has its own eye position in the UBO.
- **First person.** Camera mode 2: the hull and the pieces underneath are left out (log `first person (camera mode 2): ... left out`); modes 0, 1, 3 draw it.
- **Glow.** Balls: dark shell plus blue emission, strength = eased rpm (0.06 at idle to 1.0 at rpm 100, tau 0.4 s). Halo: an eye-facing additive quad per ball. A little light on the hull. Pool: blue light on land and sea under the plane that fades out by 25 m height (in the shadow shader, `pool_light`).
- **Not touched:** the own-plane sun shadow (the game's shadow blob and the land receiving shadows are as before; the hull itself does not receive sun shadows).

## B64 (fault 38 gold look, fault 39 halo)
- **Fault 38 (gold looks see-through).** Not a hole, a blend or a depth fault: checked in flat runs at night, 19.7 to 28 km, nose up and down, and from below. The hull is a closed surface (log `hull topology`: 0 open edges for gold; silver has 264 open edges = its windows), it is drawn opaque with depth written, a flat test colour (`SKYO_UFO_DEBUG=1`) shows one solid body, and leaving out the game's 1210 untextured own prims (`SKYO_UFO_DIAG=2`) changes nothing. What does look like glass is the shading: in the gold shader the Fresnel term rises to 1.0 at grazing angles, so the rim and the lower bowl show the mirrored sky and melt into the background (blue-grey skin round dark gold; at night the rim is the sky colour). Fix: gold keeps a share of that rise, `SKYO_UFO_RIM` (default 0.25, 1.0 = B63; silver unchanged). Evidence is the A/B pictures (`build\ufo\b64\rim_ab.png`), not a log line. 912 vs 856 pass-1 triangles is the same count on the ground and in flight (856 + 56), not related. Not reproduced exactly as the owner flew (stick camera, clock speed).
- **Fault 39 (halo).** `SKYO_UFO_HALO` default 1.0 -> 0.3 (0 = no halo), quad 5 -> 3.2 ball radii, core 0.9 -> 0.75, white share 0.65 -> 0.12 (blue). The balls and the rpm build-up are as before.
- **Test switches (off by default):** `SKYO_UFO_DIAG=1` log of the own-tagged prims of a UFO field (2 = also leave out the own untextured TBP 1A40 prims), `SKYO_UFO_DEBUG=1` front/back faces in colour, 2 = flat white.

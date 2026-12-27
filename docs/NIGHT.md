# Night lighting: how it works today and what is worth building (I247, 2026-12-26)

## In short, for the owner
- **Night today.** The original lights the land with blue moonlight that rises in the east at 18:00, stands overhead at midnight and sets in the west at 06:00. We follow that on land, woods and objects.
- **Our moon is in the wrong place.** We hang it low in the north-north-east, all night, so the light on the hills does not come from the moon you see. The sea has no moonlight path either.
- **Lit windows exist only on 123 stone houses**, in five places; the largest is the mine village. They look lit, but they light nothing around them. The wooden towns beside two runways stay dark.
- **I found no runway lights, lamps or lighthouses.** The planes do have red and green wing lights.

**Best order**
1. **One moon (small job).** The moon stands where the light comes from, lays a glittering path on the sea, and lights the plane from the right side. Seen in every clear night flight.
2. **Glowing windows (small to medium).** A soft warm glow round each lit window. Villages stay visible from much further away.
3. **Warm light on the ground beside the lit houses (medium).**
4. **Moon shadows (medium).** Beautiful, but shadows can make valleys too dark to fly, so they must stay weak.
5. **Lit windows in the dark towns (medium).** Adds something the original does not have.

**Where you would see it:** Free Flight at night, mission 3 (the mine, 19:00) and mission 10 (starts 18:00, dark after about 5 minutes).

**What you decide:** see section 5. Nothing is built; no picture of the new look exists yet.

---
# Details
O = observed (code, data, log, picture), I = inferred, G = guess. No game was run. Scripts and sheets: `build\i247\`.

## 1. Night today
### The game
Routine 0x1B1108, tables read from the disc's program (`lights.py`), checked against logged light words at 19:00 and 22:00 (O).

| | night value |
|---|---|
| table hours 19 to 5 | sun colour 0.25 0.25 0.45, **ambient 0**, sky 5 5 25. Blended from the 18:00 values until 19:00 and to the 06:00 values from 05:00 |
| light 0 (the sun) | below the horizon: -21 deg at 19:00, -74 at midnight. Reaches only faces that look down |
| **light 1 = the moonlight** | colour 0.30 0.40 0.60, 15 deg per hour: +x horizon at 18:00, overhead at 00:00, -x horizon at 06:00. By day this light is a fill light; it switches in one step at 06:00 and 18:00 |
| light 2 (fill) | keeps a fixed angle to the sun: 46 deg high at 19:00, 11 at 22:00, below the horizon from 23:00 |

+x is east (I: the 17:30 sun stands at -x).

Light on flat ground, and the moon's share (computed, `hours.py`):

| hour | 19 | 20 | 21 | 22 | 0 | 2 | 4 | 5 |
|---|---|---|---|---|---|---|---|---|
| red / green / blue | .26 .28 .48 | .29 .34 .56 | .31 .38 .60 | .31 .40 .61 | .30 .40 .60 | .26 .35 .52 | .15 .20 .30 | .08 .10 .16 |
| moon's share | 33 % | 54 % | 71 % | 86 % | 100 % | 100 % | 100 % | 100 % |

With no ambient, whatever the moon does not reach late at night is black apart from the fill light.

### When it is night
- Mission 3: fixed 19:00 (O). Mission 10: 18:00 at 12 times speed (O), so 19:00 after 5 minutes (I).
- **Possibly mission 12:** starts at 07:15, but its script moves the clock itself, with 04:45 and 07:15 as its two times (O constants; I that part of it is dark). The docs count only two night missions.
- Another routine (0x14C934) runs from 16:48 to 19:00; which mode uses it was not traced.
- Free Flight: any hour, also with the clock keys.
- Houses and windmills count 18:00 to 06:00 as night, decided once when they appear (O).

### Our renderer at night (O in code)
| part | today |
|---|---|
| land, far objects, woods | the game's three lights, so right |
| sky | night colours, stars, Milky Way, our moon (disc and glow) |
| moon's place | the game's own where it draws one (one log: SSW, 1.7 deg high), else fixed NNE, 17 deg (`vr_clouds.inc`). Neither is where light 1 comes from |
| cloud light and cloud shadows | light from our moon's place; no cloud shadows at night |
| sun-shadow maps | off (they follow light 0). Contact darkening stays on |
| sea | no glitter at night; the mirrored sky contains no moon |
| **the plane** | **small fault (I from code):** at night the shading and the plane's own shadow use light 0, "the moon" in the comment. It shines from below. Should be light 1 (`vr_plane.inc:135`, `plane_light.glsl`) |

## 2. Light sources on the disc
| source | count and place | at night |
|---|---|---|
| **stone houses**, type 1, models 859, 860, 862-865 | 123 (O): mine villages (31,18) 71, (29,18) 30, (30,18) 7; (16,19) 6; (26,27) 6; (26,37) 3 | texture 309 becomes 336, drawn unlit, windows painted lit |
| windmills, type 168 | 15 | texture 298 becomes 337: dark walls, **no lit window** |
| wooden and half-timbered houses, textures 290 / 293 | 165 object records, nearly all in (25,36) and (31,36), the squares of runways 0x1015 / 0x1016 and 0x101C | windows painted, no night version: dark |
| other objects with painted windows (297, 258, 311, 315) | 36 records | dark |
| buildings that are part of the land (textures 95, 367, 413, 422, 424, 437, 1501) | near runways; not counted | dark |
| lava (textures 753, 815, 891) | the lava valley, about chunks (6..10, 31..35) | lit like rock by us, so it dims at night (I) |
| plane's wing lights | red and green sprites, texture 0x2D23 | come on by themselves in the dark; light nothing |
| lightning | `LIGHTNING.md` | already lights land, sea and objects |
| runway lights, lamps, lighthouses, fires | none found in the object textures, nor in the 100 land pictures looked at (all 1,699 were only sorted by colour) | - |

**Recognising the windows.** Texture 336 has 11 groups of lit panes on nearly black walls. "Bright and warm" (red over 130 and 1.25 x blue) finds them with no false hit: 4.4 % of the picture, mean colour 175 136 77. So the player's own data gives position, size and colour; no art is shipped. For the dark towns we would write down the window rectangles by hand.

**Positions.** Mapping the 11 groups onto the models gives **1,583 lit window groups** in the world, 5 to 73 m above the house's origin. Most at once: 953 within 2.3 km, 584 within 500 m, 126 within 100 m. All data is there at start-up. Distance from the middle of each group to the nearest runway centre: 0.6 km for the largest (0x1010), 1.3 to 4.7 km for the others (single houses not measured).

Sheets: `object_textures.png` (window textures), `land_warm.png`, `land_walls_at_runways.png`. They show game art: keep them local.

## 3. Our means
Costs are guesses (G), both eyes.

| # | what | how it would work here | near / far | risk | ms |
|---|---|---|---|---|---|
| A | **One moon** | sky moon, cloud light, plane and sea glitter take light 1. The sea shader already has a glitter term: at night give it the moon's direction and a weak cool colour | all distances | low. The low moon at 19:00 will look different from the original's in missions that draw one | about 0 |
| B | **Window glow** | one soft additive sprite per window group, at its world place, facing the eye, hidden by hills, fading by angle to the wall. Never smaller than about a pixel, dimmed to match | one method for our far houses and the game's near ones; brings back the villages past 5 km, where the windows average away today | low to medium: shimmer in VR; a house that appeared before 18:00 keeps day walls, so fade the glow in from 18:00 | under 0.1 |
| C | **Light on the ground, precomputed** | as `vr_contact.inc`: per house a small picture from above, summed from its own windows, looked up by our land shader | near and far land (both ours); fades out at 1.5 to 2.5 km like the contact pictures | low to medium: slopes and terraces in the mine need the height test that contact darkening has | under 0.1 |
| D | many live lights in `lt_light` | the shader holds one lightning and one round pool; hundreds need a list per grid square | would also reach near objects and the plane | medium; every land pixel pays | 0.2 to 0.5 |
| E | **Moon shadows** | feed light 1 to the existing shadow maps. The shaders subtract "light 0" in several places: exchange lights 0 and 1 for them at night | land, houses, trees, plane; same reach as by day | **medium: the moon is 71 to 100 % of the light after 21:00, so day strength (0.8) would turn valleys black.** About 0.3 to 0.4 at most (G); fade in from 5 to 15 deg moon height | as by day, 0.5 to 0.7 |
| F | cloud shadows by moonlight | same map, other direction | all | low; little seen | about 0 |
| G | windows mirrored in water | streaks, as lightning has | the lit villages stand 41 to 810 m up; no sea at the mine | poor value | - |
| H | lit windows in the dark towns | window rectangles for textures 290 and 293, also in the shader for the game's near draws | both | medium: near draws are found by texture only | under 0.1 |
| I | lava glows | do not dim bright warm texels of the lava textures | near and far land | low; check the original look first | about 0 |

All work in flat and VR. B and E need a look in the headset for shimmer. The new sea and our land must be on (they are by default).

## 4. Ranking and first step
| rank | item | effect | work |
|---|---|---|---|
| 1 | A one moon | every clear night view, strongest over sea | small |
| 2 | B window glow | the mine and four hamlets; much further visible | small to medium |
| 3 | C light on the ground | the same places, under 1.5 km | medium |
| 4 | E moon shadows, weak | hills, houses, trees after about 20:00 | medium |
| 5 | H dark towns lit | landings at two towns | medium |
| 6 | I lava, F cloud shadows | few places | small |
| no | D many live lights, G reflections | cost or value | |

**First step: A.** Then B and C together, since both come from the same window list.
- Switch for A: `SKYO_VR_NIGHT_MOON` (0 = today's picture). For B and C: `SKYO_VR_NIGHT_GLOW`, `SKYO_VR_NIGHT_POOL` (strength 0 to 1; 0 = today).
- A leaves the land's brightness exactly as it is: only the moon's place, the sea, clouds and plane change. B and C only add light near houses. So landings and missions keep today's visibility; the game's own state is not touched.
- Fade A with the moon's height and with overcast, as the sun glitter does. No moon under a closed sky.
- Test places: Free Flight over open sea at 20:00 and 00:00 (A); the mine at 19:00 (B, C).

## 5. The owner's decisions
1. **Moon's path:** follow the game's light (rises east, overhead at midnight; recommended), or stay low where it is easier to see from the cockpit? Around midnight it is out of view overhead.
2. In missions where the game draws its own moon: keep its place (recommended), or move it to the light?
3. How strong may the moon's path on the sea be?
4. Window glow: subtle or clearly visible? Colour as painted (warm yellow), or more orange?
5. Should the towns that are dark in the original get lit windows?
6. Moon shadows: wanted at all, given that night gets darker in places?
7. Invented lights (runway lamps)? The original has none; I would leave them out unless wanted as a separate option.

## 6. Not checked
- Any picture of the proposals; all costs, strengths and work sizes; the headset.
- Mission 12's darkness and the user of 0x14C934.
- Whether the original draws lava unlit. How many land-mesh buildings have windows.
- Whether near houses hide the glow sprites correctly (their depth comes from the game's own draws).
- The plane's light from below: read in code, not picked out in a picture.

## 7. B246 step 1, built: one moon (2026-12-27)
- `SKYO_VR_NIGHT_MOON` (default on; 0 = as B245). The moon stands where light 1 comes from while light 1 is moonlight (its z is exactly 0 then): up in the east at 18:00, highest at midnight, down in the west at 06:00. `SKYO_VR_MOON_TILT` (default 30, 0..60) leans the path to the south; `SKYO_VR_MOON_GLITTER` (default 1) scales the path on the sea. The land's light is not touched.
- Drawn moon and land light differ by the tilt: 0 degrees at rise and set, 30 at midnight. Seen in the hill pictures at 21:00 and 00:00: the land shows no one-sided shading that contradicts it (moonlight from overhead lights slopes alike).
- The game's own moon fan is left out whenever ours is in charge. There is no fixed moon any more while the switch is on.
- The sea's glitter term takes the moon when the sun gives none. Clouds are lit from its side. The glow is in the sky function, so the sea mirrors it.
- The plane at night: our added light now comes from the drawn moon, weak (self-shadow 45 % of the day's, highlights small). Most of the blue light on the plane's underside is the game's own colouring (light 0 below the horizon) and is unchanged.
- The game's light steps at 18:00 and 06:00 are visible (seen, `build\b246\tmp\jump.png`): at 18:00 east-facing cliffs switch to side light; at 06:00 the land goes from nearly black to lit. Not changed.
- Not tested: overcast, `SKYO_VR_SKY_MOON=0`, missions 3, 10 and 12, cost.

## 8. B246 step 2, built: window glow (`SKYO_VR_NIGHT_WINDOWS`, default 1; 0 = off)

- `src/vr/vr_nightwin.inc`, `shaders/nightwin.vert/.frag`. At start the bright warm panes of the night wall texture AIM 336 (from the player's `farobj.bin`; nothing shipped) are mapped onto the 123 stone houses, a row of windows split into single ones: 22 panes, 2848 glows in 6 map squares.
- One screen-facing sprite per glow, pulled toward the eye so its own wall does not cut it, depth tested (hills, trees, houses and the plane hide it), drawn after the game's world. Alpha-blended toward the window's own colour, so it cannot run to white. Never smaller than 1.6 pixels radius (dimmed to match), fades out from 10 to 18 km (or the PC draw limit).
- On while the game clock is outside 06:00-18:00 (the far copies' night walls), with a 3 s fade at the switch. Independent of far copy / near object, so nothing changes at the hand-over. No light on the ground; wooden towns stay dark. No mist is applied to the glow.
- Any allocation or pipeline failure switches off only the glow (`SKYO_VR_NIGHT_WINDOWS_FAILTEST=1` simulates it).

## 9. The light step at 06:00 / 18:00: plan, not built

- Only light 1 steps (day fill light <-> moon); the sun, the third light, the sun colour and the ambient come from hourly tables and are blended already.
- Fade through: scale light 1's colour by f(clock), 1 outside 17:48-18:12 (and 05:48-06:12), 0 at 18:00 / 06:00. A pure function of the clock, no memory, no write to the game; the moon's light then comes up from the horizon together with the moon. No second light slot is needed.
- What we light ourselves (land incl. the near ring with own land, far objects, forest, clutter, rivers, sea, shadows, ground detail): one CPU-side scale of the light words the shaders get (`far_light[16..18]`).
- What the game lights (near objects, the player's plane, near land without own land): the renderer only has finished vertex colours, no normals. It needs the same scale applied to the light colour rows as they are sent to VU1 (our runtime's copy, not game memory). Where the game does that (VU1, VU0 or both, per draw type) has to be established first. Building only our half would show a seam and a change at the far copy / game object hand-over.

## B254: window glow after review (2026-12-27)

- The glow takes the PC OPTIONS fog and draw limit like the far objects (at STOCK, 2000 m, nothing floats beyond the drawn land).
- Strength by the game clock: up over 18:00-18:20, down over 06:00-06:20. Near houses choose their wall texture when they appear, the far copies switch at once: in those minutes a wall and its glow can still disagree (a house that appeared before 18:00 keeps day walls until it appears again; one that appeared before 06:00 keeps lit walls).
- Pull toward the eye at most 3 m (an oblique wall can now cut part of a wide halo). The SMART mist is still not applied to the glow.
- A memory shortage switches off only the glow.

## B257: the sunrise / sunset wash goes over the same minutes

The game adds a grey wash over the whole picture (a full-screen additive sprite, about 34/255 when looking towards the sun) from 06:00 on the dot, and drops it at 18:00: seen as the land going pale in one step. While a flare is drawn, its additive fade is now scaled by a smoothstep of the hour over `SKYO_VR_NIGHT_BLEND` minutes on each side of 06:00 and 18:00 (`vr_render.cpp`, sun fade copies; 0 = the game's step). Other times and other fades are as before. `SKYO_VR_SUN_LOG=1` prints the wash colour and factor.

Note: the fade copies have a fixed blend factor, so the alpha scaling of FAULT 19 (`SKYO_VR_SUN_OCCLUDE`, `SKYO_VR_FLARE_STRENGTH`) does not act on this wash; only the flare itself is cut. Not changed.

## B259: the wash factor is applied where the fade is built

- `add_fade_draws` (`vr_mesh.cpp`) scales the game's additive full-screen sprite, so the eyes, the flat window, the HUD panel, the gauge tiles and the banner get the same factor, once.
- The game's additive sprites arrive summed and the wash has no colour of its own to be told apart by (0e0e0e to 222222 seen), so while the game's flash word 0x28432C is set nothing is scaled.
- Log with `SKYO_VR_SUN_LOG=1`: `[skyo-sun] wash field N: add r g b x F (flash word 0|set)`.

## B260 (in b259): near houses and windmills change their walls by the clock (`SKYO_VR_NIGHT_NEAR`, default 1; 0 = as the game draws them)
- The game picks a house's or windmill's wall texture once, when the object appears, so what stood there before 18:00 kept day walls. Now our copy of the near draws takes the walls the clock asks for, as the far copies do (`vr_nightnear.inc`). The game's memory is not touched. Owner scripts: `-NoNightNear`.
- Log: `[skyo-night] NEAR WALLS field N: near copies with day walls are drawn with night walls: T triangles in D draws, P without texture` (and the reverse after 06:00). The line is written when the state changes, so `P` can be 0 in that first frame.
- Checked (hidden runs): 17:40 to 18:18 at 60x and 05:50 to 06:20, village, flat; one VR run (both eyes); windmills, set from 17:00 to 18:01 in place; validation flat and VR without new messages.

## B259: the night switches follow the clock control (`SKYO_VR_NIGHT_CLOCK`, default 1; 0 = as before)
- Fault found (also in b257): with the clock control on (Page Up / Page Down / Insert, PC OPTIONS), the game's time word holds the mission's own time at the point where our far record reads it, so far night walls, window glow and near walls never switched while the sky went dark. The record now takes the control's shown time.

## B261: the wash runs one way only (same switch, `SKYO_VR_NIGHT_BLEND`)
- Measured looking west: the game keeps drawing the wash after 18:00 (grey 0.117, flare drawn, its direction is the sun below the horizon). It does not drop it at 18:00 as the B257 text above says. The B257 factor went to 0 at 18:00 and back to 1 by 18:10, so the veil returned after sunset; in the morning it came in before 06:00.
- Now the factor falls to 0 over the blend minutes before 18:00, stays 0 until 06:00 and rises over the minutes after. Daytime is unchanged. Only a grey additive sum up to 0.16 counts as the wash; `SKYO_VR_NIGHT_BLEND=0` = the game's own wash at all hours.

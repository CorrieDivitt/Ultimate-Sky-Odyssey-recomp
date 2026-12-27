# How the scenery on the ground could look better (I225, 2026-12-26)

## In short, for the owner
The buildings, windmills and trees look pasted onto the ground, mainly for one reason: **the hills cast shadows, but nothing standing on the ground does.** There is also no darkening where a wall meets the ground. Better textures would show less, because the scenery already has the sharper ones.

Best order:
1. **Repair two things on nearby scenery (small job).** As far as I can tell from the code, nearby buildings do not get dark when a hill's shadow falls on them, although the same buildings do while they are far away. Nearby trees are drawn blocky, while far trees are smooth.
2. **Give buildings, windmills and trees a sun shadow (medium job).** This is the change you would notice most.
3. **Darken the ground around each building (medium job).** Also helps at night and at dusk, when there is no sun shadow.

After those: finer surface detail close by, trees that move in the wind, and a rounder windmill.

**The windmills in the mine:** that mission is flown at night, so sun shadows change nothing there. Step 3 and a better windmill would.

Pictures to judge the direction (**mock-ups made outside the game**, using the game's own land and buildings; top = today, middle = shadows, bottom = shadows and darkening):
- `build\i225\keep\mockup_windmill_today_step1_step2.png`
- `build\i225\keep\mockup_town_today_step1_step2.png`

In the game the shadow edges will be softer than in these pictures. "Today" is also rebuilt, so compare the three with each other, not with the game.

**What you decide:** whether you like the direction, and how strong the shadows and the darkening should be.

---
# Details
O = observed (data, code, picture), I = inferred, G = guess. No game was run. Scripts: `build\i225\` (`census.py`, `filt2.py`, `scene.py`, `mock.cpp`).

## 1. What the objects are (O, `farobj.bin`)
| | |
|---|---|
| models / placed objects | 242 / 930, in 88 of 802 land chunks; about 108,000 triangles for the whole map |
| triangles per model | 6 to 1,744; median 112; half lie between 53 and 221. Counted per placed object, the median is 71 |
| textures | 46, from 64x64 to 512x256, for all 930 objects |
| most objects around one object | 116 (16,000 triangles) within 2.3 km per axis; 213 (24,000) within 8 km |
| light | the game's three lights and ambient, per corner. On average 40 % of a model's triangles have one normal for the whole face |
| painted shading | nearly none in the corner colours, except the windmill and the forest blocks. A few textures fade to dark at the bottom |

| object | size (m) | triangles | texels per metre, original (4x with the pack) |
|---|---|---|---|
| windmill (866), 15 placed | 86 x 86 x 168 | 114 | **0.7** (2.6) |
| stone house (864), 34 | 74 x 74 x 69 | 18 | 2.0 (7.8) |
| stone house (860), 41 | 23 x 38 x 29 | 18 | 4.1 (16) |
| wooden house (543), 36 | 17 x 30 x 14 | 48 | 7.2 (29) |
| two conifers (666), 85 | 21 x 17 x 20 | 24 | 6.1 (24) |
| forest block (328), 137 | 782 x 337 x 329 | 222 | 0.5 (2) |
| stone bridge (521), 15 | 104 x 20 x 53 | 142 | 5.2 (21) |

Some buildings are not objects but part of the land mesh (`OBJECT_POPIN.md`). They already cast shadows.

## 2. What our renderer does today
| | far copies (ours) | near objects (the game's, under about 2.3 km) |
|---|---|---|
| 4x textures | yes | yes, by content key |
| smoothing, mip-maps, 16x anisotropic | yes | buildings: requested linear, so yes (O for one building texture, 258; I for the rest). **Trees (321): no, nearest texel, no mip-maps** (O, recorded draws) |
| soft leaf edges (coverage) | yes | **no** (I): needs an unblended draw; the game draws these with blending on |
| receive hill shadows | yes | **no** (I, below) |
| cast shadows | **no** (O) | **no** (O) |
| contact darkening | no | no |
| day and night walls | yes (B194) | yes, the game's own |

**Why near objects miss the hill shadows.** `vr_render.cpp`, `record_list`: the shadow is applied only if `k.blend == 0`. All 948 recorded triangles with building texture 258 and all 432 with tree texture 321 have the blend bit set (attributes 0x7D / 0x7B, ALPHA 0x44), which `blend_mode` turns into blend 1. I found nothing later that resets it. So a house in a hill's shadow should be dark in our far copy and turn bright at the hand-over. **Not seen in a picture yet.** `a2c_draw` has the same condition.

**Why objects cast nothing.** `vr_shadow.inc`, `sh_draw_chunk` draws only land chunks into the three sun maps.

## 3. Visible faults
| fault | evidence |
|---|---|
| objects do not touch the ground: no shadow, no dark foot | O: `today_game_windmills_night.png`, windmill plinths |
| walls evenly bright at night | O: same picture; the game draws night walls unlit |
| large blurred stains instead of masonry on the windmill | O: same picture, right windmill; 1.5 m per original texel |
| angular tower, cap and thin flat blades | O: model and picture |
| trees are crossed flat cards | O: model sheet `docs\obj_images\objects_textured_sheet.png` |
| repeated looks: 34, 41 and 36 copies of the same houses; all windmills alike | O: counts |
| blocky near trees | I: from the filter; no close picture exists |

**Pictures a later run should take** (day, clear, about 13:00 to 15:00, 100 to 300 m away and again at 2 to 3 km):
1. a windmill by day, chunk (26,27); 2. the town in chunk (25,36); 3. conifers and a forest block, chunks (27,35) and (12,55); 4. a stone bridge, chunk (6,36); 5. one house in a hill's shadow just before and just after the hand-over at 2.3 km (proves or refutes option 1).

## 4. Options, ranked by effect for the work
Frame time is for both eyes and is a guess (G) unless marked. For comparison, today's shadows cost 0.5 to 0.7 ms (O, `SHADOWS.md`).

| # | option | what you see, from where | work | risk | ms | far / near |
|---|---|---|---|---|---|---|
| 1 | Repair near objects: hill shadows, smooth trees | no brightness jump at 2.3 km; calmer, smoother trees under 2 km | small | low | 0 to 0.1 | near |
| 2 | Objects cast sun shadows | shadows beside every house, mill, bridge and tree, to about 3 km | medium | medium | 0.1 to 0.4 | both |
| 3 | Contact darkening on the ground | objects stand on the ground; also at night; under about 1.5 km | medium | low | under 0.1 | both |
| 4 | Fine surface detail | grain on walls and roofs instead of blur, under about 300 m | medium | medium: must stay subtle | 0.1 to 0.3 | both |
| 5 | Trees: movement in the wind, fuller crowns | swaying tops under about 1 km | medium | medium | under 0.1 | both, with take-over |
| 6 | Rounder windmill, then a few other landmarks | round tower and cap, thicker blades, under about 1 km | medium to large | medium: must match what the plane hits | about 0 | both, with take-over |
| 7 | Relief from light per pixel | stones and beams catch the sun, under about 500 m | large | high: light is already painted into the textures | 0.2 to 0.5 | both |
| 8 | Small extras: glow on the ground below lit windows, window glint, more chimney smoke | life in the towns, mostly at night, under 2 km | small each | low; adds things the original lacks | under 0.1 | both |

### How each works here
1. **Near repair.** Treat a blended draw as opaque when its texture and corner alpha are fully opaque; it then takes the shadow path. For tree texture 321: linear filter, mip-maps and the coverage edge of the far copy. Risk: a blue fringe from the texture's transparent texels (`OBJECT_POPIN.md` O5), so keep the half-opacity test.
2. **Cast shadows.** The object vertices already have the land's format and chunk frame, so the caster can draw them. Our records cast also where the game draws the object, so **no object identity is needed**.
   - The near map has about 2.4 m per texel (20 km over 8,192): too coarse for a 20 m house. Add a fourth map about 3 km wide (4,096 squared: 0.7 m, 64 MB).
   - Today a blocker 8 m or less above the ground counts as a "roof" and gets half strength (0.4 against 0.8), rising to full at 40 m. House shadows would come out faint (I), so the object map needs its own rule.
   - Trees need a cut-out caster shader. Leave out set pieces that move or collapse (types 36-44, 48, 51, 66, 169). Turning blades need a redraw every frame; without that, let the mill cast without blades.
   - No sun, no shadow: before 06:45 and after 17:15, so missions 3 and 10 gain nothing.
3. **Contact darkening.** The builder computes, once and on the player's PC, a small top-down darkness picture per model from its shape. We lay it on our own land, which we draw near and far. Darkening the foot of the walls too needs the height above ground in the shader. Screen-space methods are not advised in VR: the eyes disagree at edges.
4. **Detail.** One neutral grey grain, made by our own code, laid on by world position. That works for far copies and near draws alike; choose near draws by texture key so moving things are left out.
5. **Trees.** Wind strength and direction are known (`WIND.md`). Sway needs the height above the root, which near draws do not carry, so it needs the take-over below. Keep it under about 1 m: the game's own tree-top hit test does not move.
6. **Windmill.** The blades are solid (O, `WINDMILLS.md`); whether the plane is tested against the exact model was not checked. New shapes must stay on the old outline. Our own model would contain no game art; its texture still comes from the player's disc.
7. **Relief.** Near draws arrive with the light baked in. A ratio, as used for shadows, could change it.
8. **Extras.** Positions come from our records. The mine already has the game's own smoke.

### Reaching the game's near objects
- **By texture key** (works today for the 4x pack): enough for 1 and 4.
- **By placing something beside them:** enough for 2, 3 and 8.
- **Take-over** (needed for 5 and 6): drop the game's near draws by texture key and draw our copy at every distance. The tree texture is used only by trees among the placed objects (O, 253 records). The windmill's day texture is also used by a tower (887), so both would be taken over together. Risks (I): something not in our records that shares the texture would vanish; the near forest models (up to 1,557 triangles) must be added to our file.

### Better textures
The pack already covers all object textures except the undecoded entry 292. It is made on the player's PC from their disc, so no game art is shipped. An 8x pack would mostly add invented detail (G). A hand-made windmill texture would be our own art and could be shipped.

## 5. How others did it
- **RTX Remix** (modernises old PC games) finds objects in the captured drawing by a hash of their data, as our texture key does. Its guide warns that old games often give unstable hashes for world geometry, partly because of culling, and that replacing a model changes only the picture: collisions still use the original. Both warnings apply to options 5 and 6. https://docs.omniverse.nvidia.com/kit/docs/rtx_remix/latest/docs/howto/learning-assets.html
- **OpenGOAL** (PC port of a PS2 series) takes replacement textures from the player's folder during its decompile step and keeps the original where none exists. https://opengoal.dev/docs/usage/texture_replacement ; its November 2024 report mentions replaced models: https://opengoal.dev/blog/progress-report-nov-2024

## 6. The mock-ups
Real land, placed objects, 4x textures, and the game's 12:00 light words. Exact ray-traced shadows at strength 0.8, darkening within 22 m; no haze, sea or aircraft.
Share of the picture more than 20 % darker than "today": windmill 1.4 % with shadows, 2.1 % with both; town 3.9 % and 9.5 %.

## 7. Not checked
- Any picture of option 1's faults; near building textures other than 258 (only 12 recorded fields from two moments were available).
- All frame times and distances in section 4. The look in the headset. Night with contact darkening.
- The shape the game uses for collisions with buildings, trees and windmills.

## Built (B229)

Steps 1 and 2 are built, in flat and VR, each with its own switch (default on). Code: `build\wt_scene`; details: `docs\SHADOWS.md` there, last section. Exes: `build\b229\exe`; start with `build\b229\run.ps1` (VR) or `run_flat.ps1`. `-OldNear` and `-NoObjShadows` switch the two off.

- Step 1's assumption was confirmed before building: in the shadow debug picture the land was on the shadow path and the near windmill and houses were skipped (`build\b229\proof\A_before_debug2_near_windmill_is_skipped.png`).
- **Cast shadows reach 1.1 to 1.4 km**, not the 3 km of the step 2 wording: a map 3 km wide reaches 1.5 km from the viewer. At 2 to 3 km there are none unless `SKYO_VR_OBJSHADOW_KM=6` and `SKYO_VR_OBJSHADOW_SIZE=8192` are set (256 MB instead of 64 MB).
- Cost on the RTX 4090, both eyes at 3472 x 3472, offscreen: about 0.1 ms with the GPU at its faster clock, about 0.3 ms at the slower one; redrawing the object map about 0.04 ms, only after 90 m of movement.
- Not done: windmill blades cast nothing; untextured parts of near objects (some trunks and walls) still take no hill shadow; no contact darkening (step 3).
- Not checked: how the shadows look in motion (shimmer, the fade edge while approaching), a bridge picture, the headset itself.

## Built (B230)

The rest of the sun-shadow look, in flat and VR, same defaults. Code: `build\wt_scene` (new file `src\vr\vr_contact.inc`); switches: `docs\SHADOWS.md` there, last section. Exes: `build\b230\exe`; start with `build\b230\run_flat.ps1` or `run.ps1`. Pictures: `build\b230\pairs\` (left = as B229, right = B230).

- **Darkening where objects meet the ground** (step 3), day, night and overcast; independent of the SHADOWS row. `-NoContact` switches it off.
- **Object shadows reach 2.2 to 2.8 km** (6 km map, 0.73 m per texel as before). `-ShortShadows` = as B229.
- **Windmill blades and waterwheels cast turning shadows.**
- There is no high / medium / low shadow setting in the menu; the reach follows `SKYO_VR_SHADOW_NEAR_SIZE` (8192 default: 6 km; 4096: 3 km; smaller: 1.5 km).
- Cost on the RTX 4090, both eyes 3472 x 3472, offscreen, B229 + B230 together: town by day +0.35 ms, at night +0.0 to +0.1 ms, beside windmills +0.4 to +0.5 ms (two repeats each).
- Not checked: the headset itself, shimmer in continuous motion, a bridge and a waterwheel picture, the fallback when the GPU refuses the 8192 map.

# Graphics plan: lighting, shadows, sea, sky, particles, post-processing (I-18, 2026-12-15)

O = observed, I = inferred, G = guess. Nothing in `src`, `tools` or the clone was changed and nothing was built for the game. Work folder: `build\inv_gfx\`.
Helper replays (muted, hidden, offscreen, save copies, skyo_vf exe): `d1` (run-15 pads, field 8400, 12:00), `s1` (run-32 pads, field 7440, 17:51), `f1` (run-32 pads, field 4320, flare dump).

## Findings first
1. **The land can be relit properly; light is not baked in.** The game computes land colour as base colour x (3 lights + ambient). We hold base colour, normal and the live lights separately, so new light can replace the old one without doubling.
   This holds only for land drawn from our disc data. The 3x3 chunks nearest the player (4 km each) are still the game's own triangles, with light already multiplied in and no normals.
2. **The game's first light L0 is its sun (O, f1).** The flare's star and L0 have the same direction: azimuth -105.4, elevation -7.0 deg, both. At 17:50 the game's sun is **below the horizon** and still lights and flares. New shadows and glitter need a clamped sun height.
3. **The sea glow is not a reflection of the sun (O, s1).** At field 7440 the glow lies straight ahead while the sun is 127 deg away from the camera heading. This supports the WATER.md lattice measurement.
4. **There is a real sea bed in the disc data (O).** 7,500-28,500 land vertices per scene lie below sea level, the deepest 142-464 m. Depth colour and a soft shoreline need no new data.
5. **No post-processing is possible yet (O).** The eye image is drawn straight into the 8-bit sRGB headset image, and depth is thrown away (`vr_render.cpp:664-705`, depth storeOp DONT_CARE). Bloom, tone mapping, screen-space AO and soft particles share one prerequisite: a float colour target plus readable depth.
6. **The renderer has room (O).** Run 42 at 3472x3472 per eye, MSAA 8x: whole eye pass 2.6 ms mean, about 4.1 ms worst, of 8.33 ms at 120 Hz. I: about 4 ms is free. These are our timestamps; the SteamVR compositor's share is not measured.
7. **See-through effects blend in linear light, the PS2 blended in gamma** (FLAT_RENDERER.md: the plane shadow is too light). The float target (candidate 3) must solve this too: draw the game's prims in gamma space first, or correct their alpha. Decide this before tuning the sea, smoke or shadows.

## 1. What the game draws, per system
Sources: prim dumps `out\d1\prims.txt`, `out\s1\prims.txt` and older ones (`build\inv_gfx\prims.py`), register tallies of three tap dumps (`tapkinds.py`).

| system | prims (O unless marked) | what we do now |
|---|---|---|
| land | textured triangles, normal blend, depth tested; vertex colour = base x light | near 3x3 ring: the game's prims. Beyond: our mesh with the same formula |
| sea | in draw order: an untextured black sheet (colour 0x80000000, about 100 m below the surface, same extent); two layers of texture 0x3480 (alpha 0x5F, then 0x46); one additive glow 0x1A40 | game's patch +-2.4 km, our copy of the layers beyond, our copy of the glow |
| sky and clouds | background colour sprite + 120-235 textured triangles at constant Z 320, alpha 0x67-0xB2 | drawn at infinity. One flat background colour, no gradient, no sun disc |
| aircraft shadow | a soft round dark blob under the plane (visible at 8400). I: the 16 untextured 0x59000000 prims near plane distance in an older dump are of this kind | drawn; too light in our renderer (FLAT_RENDERER.md) |
| land, tree, building shadows | none seen | none |
| trails, plane lights, propeller, spray, smoke | additive or blended textured quads, many with alpha test on, TBP 0x2D23 (red/green pairs: I wing lights), 0x2EEF, 0x2A64 (G effects). Not separated by name | drawn as ordinary world prims, hard edges where they cut land |
| rain | 12-22 PATH3 **points** between the 3D runs (HUD_CLASSIFY.md; I: rain or particles) | **dropped**: `vr_mesh.cpp:760` skips non-PATH1, `:761` skips points, lines and sprites |
| trees | alpha-tested quads (0x2FD7, 0x2FC7 in the 9000 dump) | alpha-to-coverage edges |
| lens flare | 8 lines + 8 fans, additive, after the 3D | redrawn at infinity per eye |
| full-screen effects | additive and subtractive fade sprites; in demos a radial blend of the previous frame (0x8C0/0x0) | fade kept; the radial blend is excluded |

Not identified: snow, fire and explosions. No recording used here is known to contain them.

## 2. What the renderer knows
| data | have it? |
|---|---|
| position | yes, view space in metres for every PATH1 prim; world space through the camera matrix 0x57A600 and eye 0x57A830 |
| depth | drawn, then discarded (finding 5) |
| normals | land: from the disc, per vertex. Placed objects: from the disc models. Aircraft and other live prims: none; derivable per face (hard facets) or by welding vertices |
| sun and time | L0..L2 0x57A640, colours 0x57A050, ambient 0x57A080, clock 0x284324, weather 0x284350 / 0x284338; 24-hour tables 0x26AE60 (sun), 0x26AFF0 (ambient), 0x26B170 (sky). The lights are read at each field already; clock, weather and tables are not used by the renderer (I) |
| light separable? | land and disc objects: yes, exactly. Live prims: no. A ratio (wanted light / game light) can darken them for shadows, but highlights need the aircraft's materials |
| shadow casters | land: yes, whole map. Aircraft: its live prims, if complete. In first person hidden parts must still cast |
| water depth | yes (finding 4) |

I: lights 1 and 2 turn with the clock too, so the game's "fill" is not a constant sky light. New light should keep the sum near the game's level, or missions change brightness.

## 3. Settings that exist today
`SKYO_VR_RES`, `_MSAA` (up to 8), `_ANISO`, `_LODBIAS`, `_A2C`, `_MIPS`. Run 42 already used 1.40 / 8x / 16x / -0.5 / on / on, so **the cheap settings are spent**. Remaining: RES about 1.6 (I: pixel cost x1.3) and draw-distance LOD ranges. For flat, the same settings apply once the renderer has a window (FLAT_RENDERER.md).

## 4. Candidates, ranked
Gain is my judgement from the mock-ups (G). GPU class for both eyes at run-42 size, all G: low < 0.3 ms, mid 0.3-1 ms, high > 1 ms. Effort: S about a day, M a few days, L a week or more of builder work.

| # | change | data | gain | GPU | art risk | stereo | effort |
|---|---|---|---|---|---|---|---|
| 1 | **New sea**: world-fixed waves, sky reflection, sun glitter, depth colour, shore foam | have all | very high | mid | medium: brighter and livelier than the original | yes; waves fixed in the world, no screen-space reflections | M |
| 2 | **Sun shadows**: land on land, land on sea, aircraft on land; with per-pixel sun | have; needs our land in the near ring | very high in valleys and at low sun | mid | medium: valleys get darker; needs a fill level setting | yes: one shadow map serves both eyes | L |
| 3 | **Float target + readable depth**, then tone mapping and light bloom | have | low alone, unlocks 5, 7, 9 | mid (MSAA 8x resolve) | low if the curve is neutral | yes; bloom per eye, small | M |
| 4 | **Baked ambient occlusion** for land, stored in the far-land file | have | medium | low | low | yes: stored, so both eyes agree | S-M |
| 5 | **Soft particles** and higher-quality trails | needs 3 and a classifier | medium, near land and water | low | low | yes | M |
| 6 | **Sky gradient and sun disc** from the game's own sky colour | have | medium | low | medium | yes, at infinity | S |
| 7 | **Rain points restored** | in the tap records, dropped today | medium in rain missions | low | none: it restores the original | yes: points have depth (Z 321 may mean "far"; check) | S |
| 8 | **Aircraft highlights and sky reflection** | normals by welding; no materials | medium in outside views | low | medium: wood and cloth must stay dull | yes; highlights differ per eye, as in reality | M |
| 9 | **Better clouds** (soft layered, later volumetric) | only the flat layer; needs new art | medium-high | mid to high | high | layered yes; volumetric is costly and shimmers | M / L |
| 10 | **Distance haze**, thin, blue | have | medium: adds scale | low | **the owner asked for no fog**: off by default, owner decides | yes | S |
| 11 | **Flat: HDR / 10-bit output** | needs 3 and the flat window | medium on an HDR screen | low | low | not for the headset: we get 8-bit sRGB images | S after 3 |
| 12 | **Flat: temporal anti-aliasing** | needs motion vectors | low: MSAA 8x + supersampling is enough on this PC | mid | blur | avoid in VR | L |
| 13 | **Lightning** (added 2026-12-16, owner request): flash lights land, sea, clouds and aircraft from the bolt; brief shadows; glowing bolts with a reflection on the sea; thunder delayed by distance | U: how the game draws the bolt and flash, and whether our far land and sea follow it. Known: the setting 0x28434C (GAME_CLOCK.md) | high in storms | low to mid | medium: must suit the original | comfort: full-view flashes; softer in VR, with a reduce / off setting | S to check the original, M for the rest (shadows need 2) |

Screen-space AO and screen-space reflections are not recommended for VR: the two eyes see different results at edges.

### Suggested order
1. Sea (1) with the sky gradient (6) that it reflects. Self-contained; it replaces existing sea code and has its own switch.
2. Rain points (7): small, and it repairs something missing.
3. Near ring drawn by our land, at first with unchanged light. The comparison test `SKYO_VR_FARLAND_RING` already draws it (mean difference 1.3-3.8 levels, FAR_TEX.md). Dropping the game's land triangles needs a safe way to recognise them.
4. Shadows (2) with baked AO (4) on top.
5. Lightning (13): check what the original does at the start of the lighting work; build it after the shadows.
6. Float target (3), then soft particles and bloom.

## 5. The two parked faults
- **Sea sheen turns with the head.** Cause: the glow lattice keeps a fixed offset to the camera yaw (O, WATER.md B14), and that camera is steered by the head (I). Finding 3 shows it is not tied to the sun. A new sea would replace the game's black sheet, both 0x3480 layers, the 0x1A40 glow, and our far-sea and wash copies.
  Its glitter comes from the sun and each eye's position, so **the fault goes by design** (I; not seen in the headset). It also removes the patch-edge and fit-rejection problems. Risk: the classifier must not drop other 0x1A40 prims; the existing density rule separates them.
- **Oversized flare.** O at field 4320, in true angles: the star rays span about 4 deg, but the ghosts of one texture (0x2EA3) together span 31 x 32 deg. I: this was designed for a 71 deg wide game picture. A new sea does **not** fix it.
  Replace it with our own flare from L0: small star and glow, ghosts off or much smaller in VR, hidden when land covers the sun (needs a depth test), and no flare when the sun is below the horizon. The simple step is a size and strength setting on the existing flare prims (effort S).

## 6. Mock-ups (offline; NOT the game and NOT our renderer)
- `build\inv_gfx\MOCKUP_sea.png`, `build\inv_gfx\MOCKUP_land_light.png`; full-size pictures in `build\inv_gfx\mock\`.
- Made by `mock.cpp`, a CPU renderer fed with `farland.bin` (real land, normals, textures) and the camera, lights and clock from RAM dumps (`scene.py`). Run: `python scene.py <run> x.scn [sun elevation]`, `mock.exe farland.bin x.scn mock\x`, `python final.py`.
- Check of the reference picture against the real build (field 8400, mean RGB): ground 97/94/65 vs 95/92/64, left cliff 39/38/37 vs 39/38/37, right hill 68/78/53 vs 72/81/58.
- Limits: no aircraft, trees, clouds or objects (only the aircraft's shadow). "Reference" sea pictures are a flat mean colour without the game's texture and glow, so they look poorer than the game: compare with the one real sea picture. The noon sea uses the sunset flight's position with the noon lights. Sunset sun raised from -7 to +5 deg. Brightness values were chosen by eye. Shadows are probably too dark. CPU time says nothing about GPU cost.

## Not checked
- The RAM dumps were taken a few fields after the pictures they are compared with, so camera angles are approximate (the 127 deg is good to a few degrees, I).
- GPU costs and efforts above (G). Any of this in the headset. Wave motion (the mock-up is a still).
- Which missions have rain, snow, storms, fire; whether the PATH3 points are rain. Night sea and moon. Light tables under bad weather with the new light.
- Caves and tunnels: shadows there would remove the sun; the game may rely on its light reaching inside.
- Rivers and lakes above sea level: whether the game has any and how it draws them.
- Cost for the game side: the near ring would still be built by the game, so the CPU load stays.

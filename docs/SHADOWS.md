# Sun shadows on land: can our land mesh replace the game's 3x3 chunks? (I53, 2026-12-17)

O = observed (code, recorded data), I = inferred, G = guess. Reading and offline analysis only: no game run, no build, no source change.
Scripts: `build\inv_shadow\` (`landtag.py`, `more.py`, `shad.py`, `copl.py`, `hash.py`, `cast.py`, `sweep.py`, `roof.py`). Data: the 567 tagged field dumps of I-20 and the chase work
(`build\inv_own\out\*\own`, `build\inv_chase\out\*\own`), which hold the DMA return address (ra) of every primitive.

## Verdict
**Yes.** The game's land can be recognised exactly, by who draws it, and our mesh holds the same triangles. Drop the game's land, draw ours, and shade it with the sun light taken out where the sun is blocked.

## 1. Recognising the game's land
- **Rule: a prim is land when its VIF1 DMA started with ra in 0x1DA148..0x1DC900** (the terrain code).
- O (ELF scan): the terrain draw 0x1DA148 has one caller (0x1D9430), its block dispatcher 0x1DA4B0 has one caller (0x1DA340), and the 16 draw routines are reached only through the table at 0x26E350. Nothing else draws through them.
- O: eight ra values occur (0x1DAEAC, 0x1DB16C, 0x1DB434, 0x1DB5EC, 0x1DB8AC, 0x1DBBA8, 0x1DBEB4, 0x1DC0BC). Land is one unbroken run of prims per field in the 408 fields with land out of 432 examined (`hash.py`).

Check against the triangles decoded from SO.MPD, 11 fields from 5 recordings, views 0, 2 and 3, up to 1,500 land and 2,500 other prims sampled per field:

| | result (O) |
|---|---|
| tagged prims that lie on one decoded land triangle | **100.00 %** in all 11 fields (94-98 % vertex for vertex, the rest are clipped pieces) |
| tagged prims that are not land (false positives) | 0 found |
| untagged prims equal to a land triangle | 0 for every source except the sorted effect list 0x19C974: 65 of 1,919 (TBP 0x2C64, 1.1-2.2 km away, see-through, full white) |
| decoded land in view that the game did not draw | 0.0 % in 3 fields, 0.5 % and 0.9 % in 2 (big triangles 2-5 km away; I: my matching tolerance, as no 60 m cell was left without game land) |

- The 65 prims share one or two corners with land, rarely three. I: scenery anchored to the land, not land. They keep being drawn.
- O: all land prims have one state: modulate, ALPHA 0x44, TEST 0x50000, vertex alpha 128, depth written. Our L0 uses the same state (FAR_TEX.md).
- O: land textures and UVs do not change between fields f and f+2 (4 pairs, 47-100 textures, UV moved in at most 0.21 % of triangles; I: wrong pairs). So no animated river or waterfall in the land was met there.
- **Roads, rivers, caves, tunnels, runway ground:** whatever is in the chunk is land by this rule and is in our mesh too. Runway slabs, buildings, bridges and trees come from the model drawer (0x1C06D4, 0x1C087C, 0x1AFFAC, ...) and stay the game's.
  Not checked: a tagged recording inside a cave or tunnel. By the code the rule doesn't depend on the place.
- A geometric rule (match against decoded triangles) also works but is slower and has a tolerance. Texture address doesn't work: 16-53 land addresses per recording hold several different textures.

### Where the tag goes
The own-aircraft hook (`own_dma`, `tools\pnr_patches\skyo_trial_and_tap.patch` and `skyo_own_range.patch`) already posts a tag in order through the threads into record bytes +124..127. It returns early unless the packet is 15 quadwords.
Add before that test: ra in the land range = land on, else land off; post only on a change (two posts a field). Use bit 1: `smooth::own_prim` (`vr_smooth.h`) tests bit 0 only, but `own_dma` overwrites the whole word, so the two must be merged. The same patch must reach the VR and the flat runtime trees.

### What breaks
| fault | effect | guard |
|---|---|---|
| land prim missed | the game's triangle and ours in the same place: flicker between lit and shadowed | count tagged prims per field; log a field in flight with 0 |
| something else dropped | an object is missing | not seen in the data; switch off to compare |
| our texture not streamed in yet | **a hole**: `record_farland` skips the group (`vr_render.cpp`, `miss_tex`) | keep the game's land prims in their own draw list (`mesh.land_game`) and decide per frame: if any ring group isn't ready, or `far_valid` is 0, draw the game's list |
| menus, hangar, replays without far data | `record_farland` returns early | the same test must drive both choices |
| decals on the ground | flicker | O: the aircraft's own shadow is a flat untextured quad about 10 x 10 m, 0.20 m above the land (2 fields), from list 0x19C974. Enough for a reversed 32-bit depth buffer (I) |
| flat object faces on the land | flicker | O: of about 6,600 roughly level object triangles with land below (9 fields, within 1.5 km), 1 lies within 5 cm of the land and 3 within 20 cm |

### The alternative: keep the game's land and darken it
Ratio = shadowed light / game light, in `world.frag`. It needs the normal, which game prims don't carry: from screen derivatives it gives hard facets on smooth-shaded land, and per-pixel light isn't possible.
Not needed for land. It **is** the method for near objects, trees and the aircraft (hard-facet normals are acceptable there). A full-screen depth lookup isn't available: depth is MSAA 8x and discarded after the pass.

## 2. Light and sun
- O: read every vblank in `vr_bridge.cpp:2359-2361` from 0x57A640 (directions), 0x57A050 (three colours), 0x57A080 (ambient); carried in `Mesh::far_light`; used by `far_write_lights` (`vr_render.cpp:3010`), the sea (`vr_sea.inc:379`) and the flare (`sun_elevation_factor`).
- O: land colour = base x (L0 + L1 + L2 + ambient). A shadow removes **only the L0 part**. No doubling, and the two fill lights soften it:

| light | sun share on flat ground | full shadow keeps | strength 0.7 keeps |
|---|---|---|---|
| 12:00 clear | 60 % | 40 % | 58 % |
| runs 50-53 (the owner's mission) | 43 % | 57 % | 70 % |

- **Correction: the sun crosses the horizon at 17:15, not 17:50.** Fit of the GAME_CLOCK table (height = 0.802 cos(hour angle) - 0.155, error under 0.003): 10 deg at 16:23, 5 deg at 16:49, 0 at 17:15, -7 at 17:50; up again at 06:45. Highest 40.3 deg. At 17:50 it is already 7 deg below.
- Clamp: shadow direction never lower than 4 deg (highest land 2,827 m gives 40 km shadows at 4 deg); strength fades from full at 5 deg to 0 at 0 deg (I, to be judged by eye).
- **After sunset and at night:** strength 0, so the picture is the game's. No moon shadows.
- **Storm:** L0 dims by itself (one recording has C0 0.36 instead of 0.64), so shadows weaken. Also fade with the overcast word 0x284350 (0..100): strength x (1 - overcast / 100). Our bridge doesn't read that word yet.
- **Caves:** the game lets its sun shine inside, as it tests nothing. O: much land lies over 10 m under other land: 38 % of polygons in the sea-cave chunk, 70 % in the cave strip (z 9), 28 % around the crater, 6 % around the landing area. With true shadows these lose all sun light.
  Give them their own strength (`_ROOF`, start at 0.5) and show the owner.

## 3. What can cast
| caster | data | note |
|---|---|---|
| land, whole map | `farland.bin`, all 802 chunks, 5.64 M triangles | yes |
| disc objects, trees far away | `farobj.bin` models | yes, with their cut-out textures |
| near objects and trees | the game's prims | only those inside the game's (widened) view are in the mesh: shadows of things **behind** the camera would pop. Cast from the disc models instead, also where the game draws the object; moving ones from live prims |
| own aircraft | live prims with the own tag | O: first person hides the pilot, sometimes frame / glass / propeller by owner choice, so the shadow has gaps there. Cut-off parts behind the eye: unknown. Use the interpolated own pose (`view_own`) as the picture does, or the shadow shakes against the wing |
| the game's own shadow blob | class 3 test in `vr_mesh.cpp` (outside views) | must be dropped when our aircraft shadow is on. In first person the test exists but isn't stored |

## 4. Method
Two parts. Both are made once per frame, in world coordinates, before the eye passes, so both eyes and the flat window read the same data and nothing follows the head.

**A. Mountain shadows: a "shadow height" map.** Draw the land top-down into a height map. Then sweep it towards the sun by doubling: 8-10 passes of `top = max(top(x), top(x + n d) - n tan(el))`. Each cell then holds the height below which a point is in shadow.
- Any surface (land, sea, objects, aircraft) asks one question: is my height below it? One texture read.
- The soft edge comes from the height difference, wider with distance. The map is fixed to the world grid: no shimmer, no crawl.
- The clock stands still in most missions (GAME_CLOCK.md), so the sweep runs only when the sun moved more than about 0.05 deg or the local map re-centres.
- O, offline test, 8 x 8 km in 2 places, 3 suns (40, 15 and 30 deg), compared with a 5 m height field, cell = mean of the finer heights:

| cell | wrong at the edges and elsewhere | wrong away from edges | false shadow |
|---|---|---|---|
| 10 m | 0.3-1.0 % of land | 0.01-0.06 % | 0.00 % |
| 20 m | 0.8-3.2 % | 0.02-0.10 % | up to 0.01 % |
| 40 m | 1.4-6.3 % | 0.03-0.17 % | up to 0.01 % |

- Limit: one height per place, so a rock arch or cave roof is a solid block. The reference has the same limit, so this test doesn't measure it.
- Maps: near 2048 x 2048 at 10 m (20 km, moves in whole cells), far at 40 m for the whole map (4000 x 7000).

**B. Near detail: a cascaded shadow map**, 3 cascades (about 150 m, 600 m, 2.5 km), 2048 each, D32, centred on the **aircraft / game eye, not the head**, snapped to whole texels, size fixed. Filter 3 x 3 up to 5 x 5 with fixed (not per-pixel random) offsets. Final sun = min(A, B). B fades into A at its edge.
This gives trees, buildings, aircraft and cave mouths. Snapping uses the camera of the sampled (interpolated) time.

Rejected: ray tracing (not needed, heavier), screen-space shadows (differ per eye), one big shadow map (too coarse near or too big).

### Budget (RTX 4090, both eyes 3472 x 3472, MSAA 8x)
O today: whole eye pass 2.6-2.7 ms mean over a flight (runs 46 and 52), worst one-second mean 4.2-4.5 ms, worst p95 4.5-4.9 ms, of 8.33 ms at 120 Hz. Far land 336k triangles: 0.047 ms (FAR_TEX.md). All figures below are targets (G).

| part | budget | basis |
|---|---|---|
| near ring from our mesh instead of the game's prims | about 0 | same triangles (O, 57k median, 130k most per 3x3) |
| shadow height: sweep near / far | 0.2 ms / 1 ms, only on change; spread the far one over frames | 10 x 4 M and 8 x 28 M cells |
| shading with one read | 0.15 ms | |
| 3 cascades | 0.4 ms | at most 130k land triangles in 3x3 chunks, plus objects |
| filter in the eye pass | 0.4 ms | |
| **total** | **under 1 ms mean, 1.3 ms p95** | |

Measure with GPU timestamps (the pool behind `[skyo-far] GPU time`): one pair around the shadow passes, plus the whole eye pass with the switch on and off over the same recording and fields, nothing else running. CPU: the existing `record ms`.

## 5. First build
Ask: are the mountain shadows right and soft enough? No cascades yet.
1. Runtime hook: land tag. 2. Mesh: `land_game` list. 3. Renderer: ring from our L0, with the fall-back of section 1. 4. Shadow height maps and the sun factor in `far.vert` / `far.frag`. Pass the L0 part separately to the fragment shader.
5. The same factor for the sea (glitter and body), far objects, and near objects / aircraft by the ratio. Without this, a lit house stands in a dark valley.

| switch | values |
|---|---|
| `SKYO_VR_LAND_OWN` | 0 = the game's land (today), 1 = ours in the ring |
| `SKYO_VR_SHADOW` | 0 (default) / 1; needs LAND_OWN=1 |
| `SKYO_VR_SHADOW_STRENGTH` | 0.8 (was 0.7 until B59: the owner found the shadows slightly too faint; `skyo_flat_shadow` and `skyo_vshadow` stay at 0.7) |
| `SKYO_VR_SHADOW_SOFT` | edge width factor, 1 |
| `SKYO_VR_SHADOW_ROOF` | strength under other land, 0.5 |
| `SKYO_VR_SHADOW_MIN_EL` | 4 deg |
| `SKYO_VR_SHADOW_OBJ` | 0 / 1: the ratio on the game's prims |
| `SKYO_VR_SHADOW_DEBUG` | 1 = tint: shadow red, game land blue |

All off = the original look; pictures must be identical to the parent build. One live key for shadows on / off.

Compare (flat, hidden, same recording, switch off / own land / own land + shadow):
- run-15 pads, field 8400 (known RING comparison) and 9000: own land without shadow must stay within FAR_TEX's 1.3-3.8 levels.
- run51 recording: 4988-7498 (first person), 13430-13760 (sea cave), 13500 / 13740 (shore).
- run-32 pads: 5500, 6960 (dusk: shadows must be gone below the horizon).
- Clock control on one scene: 12:00, 16:20, 16:50, 17:15, 22:00.
- Crossing a chunk border: no one-frame hole (count pixels of the clear colour).

Second build: cascades (trees, buildings, aircraft), and the game's blob dropped. Third: per-pixel sun and baked ambient occlusion.

## Lightning (side question, partly answered)
O (0x1B18E8, static): when 0x28434C >= 1, a counter (interval from a table at 0x26B340, divided by the setting) starts a strike.
It spawns two effects through 0x19EA80 (types 0x1D, with a random variant 1-5, and 0xC) at a random place up to 800 m left or right and 1,000-1,280 m ahead, 800 m above (I: relative to the camera), and starts one of the sounds 0x38-0x3D. Below 1 it stops the sounds.
O: this routine writes no light and no sky colour. I: land, sea and our far land don't flash in the original. Not followed: what 0x19EA80 draws for these types, and whether the effect itself changes a light.

## Not checked
Tagged recordings in caves, tunnels, over rivers, at night, in rain; free flight; replay and demo modes. GPU cost of any shadow work. The look: no picture was made. Whether our L0 in the ring adds draw-call cost on the CPU. Texture streaming at mission start. The 0.056 UV difference (CHUNK_DECODE.md). The overcast word as a shadow fade.

---
# Method test (I54, 2026-12-17)

Offline only: no game run, no source change. Scripts in `build\inv54\` (`export.py` first, then `st2.cpp`; `sum2.py` prints the tables). O = observed in this offline test, I = inferred, G = guess.

**Verdict: use (b), the sun depth map, but at 8192 with a box fitted to the sun angle, both sides drawn.** It replaces section 4A.
- Under roofs (b) is clearly better. On cliffs it is better at low sun and about equal at 40 deg. On open ground it is better at 40 and 15 deg and about equal at 5 deg.
- A **4096** map with a bias that is free of stripes loses to the height map on open ground at 15 and 5 deg.

## How it was tested
- Truth: rays toward the sun through all 5,635,541 decoded land triangles of the map (no skirts, both sides block). Casters have no distance limit.
- Tracer check (O): 10 of 10 hand cases right (wall 10 m high, sun 45 and 5 deg; a roof slab); 0 disagreements with a brute-force test over every triangle on 403 real points (15 deg).
- Receivers: up to 120,000 random points per place, above sea level, facing the sun. Points hidden behind another surface were left out (40 % of the cave strip's roofed area, 20 % of the crater's).
- Places: sea cave chunk (26,37); cave strip x 30-33, z 9; crater x 5-7, z 34-36; landing area 4 x 4 km round runway 0x1001 (133275, 149524); mountain chunk (16,55).
- Sun: path fitted to the game's light table. 40 deg is noon; 15 and 5 deg are the mean of morning and evening.
- Cliff = steeper than 45 deg. Roof = other land more than 3 m above the point, whatever its slope.
- (a) as in section 4A, but 10 m cells over the whole caster range, which is kinder than the design (40 m cells outside 20 km).
- (b) 20 km wide. "square" = 20 x 20 km across the sun's direction. "fitted" = 20 km x (20 km x sin(el) + 3.3 km x cos(el)): 15.4, 8.4 and 5.0 km high at 40, 15 and 5 deg.
- Bias for (b): receiver moved along its flat face normal by 2 x (|n.u| x texel u + |n.v| x texel v), plus 0.15 m; filter 3 x 3 with bilinear compare; no bias in the caster pass.

## Scores (O): mean of the 5 places
False % / missed % / mean light error %. A point counts as shadow when under half lit; light error is the mean difference of the lit share, so it also sees partial stripes.

| | sun | (a) height 10 m | (b) 4096 square | (b) 4096 fitted | (b) 8192 square | (b) 8192 fitted |
|---|---|---|---|---|---|---|
| open | 40 | 0.00 / 0.42 / 0.42 | 0.00 / 0.23 / 0.30 | 0.00 / 0.20 / 0.25 | 0.00 / 0.12 / 0.16 | **0.00 / 0.11 / 0.14** |
| | 15 | 0.03 / 0.58 / 0.61 | 0.01 / 1.12 / 1.17 | 0.01 / 0.73 / 0.78 | 0.01 / 0.70 / 0.72 | **0.00 / 0.45 / 0.47** |
| | 5 | 0.10 / 0.69 / **0.80** | 0.01 / 2.55 / 2.50 | 0.01 / 1.42 / 1.41 | 0.00 / 1.68 / 1.63 | 0.00 / 0.85 / 0.85 |
| cliff | 40 | 0.09 / 1.39 / 1.48 | 0.23 / 1.82 / 2.22 | 0.21 / 1.76 / 2.10 | 0.10 / 1.24 / 1.43 | **0.10 / 1.18 / 1.34** |
| | 15 | 0.46 / 0.91 / 1.37 | 0.13 / 1.58 / 1.98 | 0.13 / 1.39 / 1.63 | 0.09 / 0.88 / 1.09 | **0.07 / 0.73 / 0.88** |
| | 5 | 0.29 / 0.95 / 1.24 | 0.06 / 1.02 / 1.25 | 0.05 / 0.79 / 0.92 | 0.03 / 0.55 / 0.65 | **0.02 / 0.42 / 0.48** |
| roof | 40 | 4.92 / 0.27 / 5.19 | 0.19 / 3.20 / 3.30 | 0.18 / 3.13 / 3.19 | 0.10 / 1.56 / 1.82 | **0.09 / 1.53 / 1.77** |
| | 15 | 4.13 / 0.12 / 4.25 | 0.11 / 0.27 / 0.58 | 0.09 / 0.24 / 0.49 | 0.08 / 0.13 / 0.29 | **0.06 / 0.10 / 0.26** |
| | 5 | 3.99 / 0.03 / 4.02 | 0.09 / 0.12 / 0.30 | 0.04 / 0.09 / 0.18 | 0.03 / 0.08 / 0.16 | **0.03 / 0.05 / 0.10** |

Share of all points that are wrong and more than 10 m (along the surface) from a true shadow edge:

| | (a) 40 / 15 / 5 deg | (b) 8192 fitted 40 / 15 / 5 deg |
|---|---|---|
| open | 0.16 / 0.14 / 0.30 % | 0.01 / 0.11 / 0.16 % |
| cliff | 0.39 / 0.46 / 0.59 % | 0.47 / 0.24 / 0.06 % |
| roof | 3.49 / 3.80 / 3.69 % | 0.39 / 0.02 / 0.01 % |

- (a) wrongly darkens 16-28 % of the **sunlit** points under roofs, more than 30 m from any true edge.
- The means hide places where (a) wins: sea cave cliffs (missed at 40 deg: a 1.2 %, b 1.8 %; at 15 deg 0.4 against 1.4 %), landing area cliffs at 15 deg (0.4 against 1.0 %) and open ground at 5 deg (0.7 against 1.6 %).
- (b)'s remaining error is nearly all missed shadow: the normal offset makes shadows start a few metres away from their caster and loses small ones.

## Bias: what happens with less
- No bias, one tap: 23-34 % of open ground falsely dark.
- Offset factor 1: the yes/no scores look better than factor 2, but 25-41 % of sunlit open ground is partly striped. Seen in the picture too.
- Factor 1.5: 1.6-4.7 % striped. **Factor 2: 0.04 % or less on open ground, 0.1-0.5 % on cliffs.** Under roofs up to 4.5 %.
- Comparing each tap with the receiver's own plane gives sharper contact but stripes 1-10 % of sunlit open ground. Not recommended alone.

## Winding, single-sided land, leaks
- O: winding is consistent: the stored normal is on the same side of the face in effectively all triangles.
- O: drawing only one side leaks. Cave strip, sun 15 deg morning, 8192 fitted: missed shadow with sun-facing sides only: open 32 %, cliff 45 %, roof 56 %. With sides facing away only: 4 %, 2 %, 13 %. Crater roofs with sides facing away only: 6 %.
- O: drawing both sides brings these down to the table's level. Use cull mode none, so "cull front faces" is not available as a bias trick here.
- O: in rooms from which no sky is seen, at most 0.6 % of points are sunlit in the truth (crater, 40 deg). I: real openings or small gaps in the land; not examined.

## Cost
| | (a) | (b) 8192 fitted |
|---|---|---|
| memory | 16 MB near + 112 MB far (32-bit), plus a work copy of each | 256 MB (32-bit depth); 512 MB with a second map for blending. 4096: 64 / 128 MB |
| rebuild | 8-12 passes over 4 M + 28 M cells; draw of the heights only when the map moves | one depth draw. Triangles in the box (O, 4 places): 76-252 k at 40 deg, 88-339 k at 15, 188-480 k at 5, in 21-78 chunks |
| GPU time (G) | 0.2 ms near, 1 ms far | 0.2-0.5 ms |
| clock runs | sweep again | draw again |
| plane travels | shift by whole cells, sweep again | shift by whole texels, draw again |

Casters reach 32 km toward the sun at 5 deg, so (b) needs land chunks that far away at full detail, or a coarser level there (not tested).

## Recommended settings
- 8192 x 8192, D32, 20 km wide, height fitted as above with its centre at 1,200 m above the sea. Texels: 2.4 m wide, and 1.9 / 1.0 / 0.6 m the other way at 40 / 15 / 5 deg.
- Both sides drawn, depth clamp on, no raster bias. Receiver offset factor 2 on the flat face normal, plus 0.15 m.
- Axes from the sun direction only, centre on the aircraft, snapped to whole texels.
- Redraw when the aircraft is 2 km from the centre, or the sun has moved 0.05 deg. A moving sun turns the texel grid, so edges can step by a texel (I): blend old and new map over about a second.
- Softness: start with the fixed 3 x 3 filter, about 5-7 m. Next step: read the blocker's distance from the map and widen the filter by 0.009 x distance (the sun's real size: 9 m at 1 km), limited to about 8 texels. The offset must grow with the filter. Not tested.
- Roofs no longer need their own method; `SKYO_VR_SHADOW_ROOF` stays as a taste setting.
- The near cascades (section 4B) are still needed for contact shadows, trees, buildings and the aircraft.

## Pictures (local only, viewed)
`build\inv54\cave.png` (sun 40) and `valley.png` (sun 15). Order: truth, (a) / (b) 4096 square, (b) 4096 fitted / (b) 8192 fitted. Plain colours, no textures.
- Cave mouth: (a) puts the whole water surface and the sunlit wall in shadow. (b) follows the true line, blurred; 8192 is clearly closer. The camera was picked by a search that favours places where (a) is wrong, so it shows the fault, not its frequency.
- Mountain: (a) keeps crisp edges; (b) is close but loses a few small shadows (a step on the near ridge, hollows in a far wall).

## Corrections and surprises
- I53's "landing area" in `roof.py` is chunks x 35-37, z 31-33. Runway 0x1001 is in chunk (33,37). So "6 % under other land" is for another place; round the runway roofed area is 0.07 of 17.6 km2.
- The mountain chunk (16,55) holds about 11 km2 of roofed surface, 80 % of it with no view of the sky: a large closed space inside the mountain. It was picked as a valley by its height range; the picture shows a ridge. No separate open valley was scored.

## Not checked
- **Riskiest: land outside the map.** (b) covers 10 km round the aircraft; the design of (a) had a 40 m map for the whole world. Land beyond 10 km needs a second, wider sun depth map (for example 80 km at 8192, 10 m texels) or its shadows stop at a visible line. Not scored.
- Levels of detail. O (`vr_render.cpp:1904`): the renderer draws full detail to 20 km, level 1 to 45 km. So receivers inside the 20 km map are full detail as tested. Casters past 20 km and all land in a wider map may be simplified: not tested.
- Whether the caster draw can use land chunks outside the view without loading trouble.
- Objects, trees, aircraft and cut-out textures as casters. Steps between map updates. GPU times. Triangles seen from their back side as receivers. The quad split (0,1,2)(0,2,3) is taken from our land builder.

Next cheapest test (offline, same program): score an 80 km sun depth map on land 10-40 km away, with receivers and casters on the levels from `farland.bin` that the renderer shows there.

# Far maps test (I54 follow-up, 2026-12-17)

Offline only. Program: `build\inv54\st3.cpp` + `st3_main.inc`, tables by `sum3.py`. O / I / G as above.

**Verdict: three sun depth maps (20 km, 80 km, whole world), all drawn with the same land levels the picture shows.** The seam at 10 km is not visible in still pictures, even with a hard switch. The important rule is the levels, not the blend.

## How it was tested
- Five eye positions (landing area, sea cave, open valley, crater rim, mountain ridge), 300 and 1,000 m above the ground, all round, 0.05 deg per point. One point is about 1.75 headset pixels at an assumed 35 pixels per degree.
- Land drawn by the renderer's rule: full detail to 20 km, level 1 to 45 km, level 2 beyond (chunk centre distance), skirts included.
- Truth: rays through that same drawn land. So this scores the maps, not the simplification.
- "Wrong" = share of sun-facing land points with the wrong shadow. "Thick" = wrong patches at least 0.15 deg (about 5 pixels) across in both directions: what an eye would notice. "Striped" = sunlit points partly darkened away from any shadow.

## Scores (O): wrong % / thick %, offset factor 2 plus 5 m (80 km) or 15 m (world), drawn levels

| distance | sun | 80 km, 4096 | 80 km, 8192 | whole world, 8192 |
|---|---|---|---|---|
| 10-20 km | 40 | 1.3 / 0.23 | 1.0 / 0.12 | 1.5 / 0.32 |
| | 15 | 3.3 / 0.34 | 2.2 / 0.10 | 4.2 / 0.74 |
| | 5 | 5.0 / 0.25 | 3.1 / 0.09 | 6.9 / 0.78 |
| 20-40 km | 40 | 0.9 / 0.03 | 0.7 / 0.01 | 1.2 / 0.09 |
| | 15 | 2.3 / 0.10 | 1.4 / 0.02 | 3.2 / 0.28 |
| | 5 | 4.2 / 0.05 | 2.5 / 0.00 | 5.8 / 0.18 |
| 40-100 km | 40 | not covered | not covered | 0.8 / 0.11 |
| | 15 | not covered | not covered | 2.1 / 0.07 |
| | 5 | not covered | not covered | 2.9 / 0.08 |

- With no map beyond 40 km, 2.0 / 6.3 / 12.3 % of that land is wrong at 40 / 15 / 5 deg (worst view 7.5 % thick).
- For scale: simplified land itself puts 13 % of the points at 20-40 km on the other side of light and dark, against full-detail land. The maps add far less than that.

## Map levels must equal drawn levels (O)
80 km map at 8192, factor 2, at 15 deg:

| the map was drawn with | 10-20 km wrong / thick / striped | 20-40 km wrong / thick / striped |
|---|---|---|
| the drawn levels | 2.2 / 0.10 / 0.3 % | 1.4 / 0.02 / 0.1 % |
| the drawn levels of a place 2 km back | 2.6 / 0.14 / 1.0 % | 2.9 / 0.21 / 2.2 % |
| level 1 everywhere | 9.1 / 2.50 / 9.0 % | 1.6 / 0.07 / 0.2 % |
| full detail everywhere | 4.9 / 1.28 / 4.2 % | 28 / 6.5 / 37 % |

A larger offset doesn't repair a mismatch (full detail, plus 15 m: still 22 % wrong at 20-40 km).
**Rule: choose each chunk's level from the centre of the maps, not from the eye, and change levels only when the maps are redrawn.**

## Offset that doesn't stripe (O, drawn levels)
- Factor 1.5: 0.8-5.6 % striped. Factor 2 plus 0.15 m: up to 0.9 % (80 km), 2.0 % (world).
- **80 km at 8192: factor 2 plus 5 m: 0.15 % or less. World: factor 2 plus 15 m: 0.8 % or less.** The extra metres don't raise the wrong share.
- Factor 3 raises the wrong share by 10-37 % for no gain.

## The seam
- O: at 8-10 km the 20 km and 80 km (8192) maps disagree on 0.4 / 1.9 / 1.6 % of points at 40 / 15 / 5 deg, thick 0.03 / 0.29 / 0.04 %. With an 80 km map at 4096: 0.7 / 2.8 / 4.3 %. Straight to the world map: 0.9 / 3.3 / 7.5 %.
- O, pictures viewed at headset scale: I could not find the seam at 10 km or at 40 km, with a hard switch or any blend. `build\inv54\seam10.png`, `seam10v.png` (valley, mostly in shade, so weak evidence), `seam40.png`.
  Order: truth, hard switch / 0.5 km, 1 km blend / widest blend (2 km at 10 km, 5 km at 40 km), the same with the blend band in red. In `seam40.png` the 80 km map covers most of the picture.
- I: the blend is for movement, when shadow edges cross the seam. Use 2 km (8 to 9.9 km) and 5 km (35 to 39.9 km), measured from the centre of the maps. Both maps are read only inside the band.

## Beyond the second map
Use a third map of the whole world rather than a fade: 8192, box fitted round 160 x 280 km, texels up to about 39 m. A fade would remove correct shadows in plain view, as there is no fog to hide it.
Two maps only (20 km + world) also works, with 3-9 times more thick errors at 10-20 km. It is the cheap fallback.

## Open valleys in the near map (O)
Mean light error %, (a) height map 10 m against (b) 8192 fitted, factor 2:

| place | sun | open | cliff | roof |
|---|---|---|---|---|
| valley at (48000..52000, 220000..224000), floor 400 m, sides to 760 m | 40 | 0.29 / 0.18 | 1.01 / 1.35 | 49.5 / 2.4 |
| | 15 | 0.69 / 0.57 | 0.74 / 0.84 | 37.1 / 0.9 |
| | 5 | 0.03 / 0.08 | 0.04 / 0.08 | 0.1 / 0.1 |
| valley at (62000..66000, 214000..218000), no roofs | 40 | 0.02 / 0.04 | 0.17 / 0.36 | - |
| | 15 | 0.82 / 1.32 | 1.83 / 5.27 | - |
| | 5 | 0.22 / 0.43 | 0.05 / 0.23 | - |

So in an open valley without roofs (a) is the better one. (b) misses thin shadows: on the second valley's cliffs (0.9 km2) it misses 11 % at 15 deg in the morning, against 4 %. The choice of (b) rests on roofs, caves and low-sun cliffs. The near cascades (section 4B) should recover this close to the aircraft (I).

## Settings
| map | size | covers | offset | blend to the next |
|---|---|---|---|---|
| near | 8192, 20 km | 0-10 km | factor 2 + 0.15 m | 8-9.9 km |
| middle | 8192, 80 km (4096 if memory matters) | 10-40 km | factor 2 + 5 m | 35-39.9 km |
| world | 8192, whole map | beyond 40 km | factor 2 + 15 m | none |

- All: fitted box, both sides, 3 x 3 filter, snapped to whole texels, no bias in the caster pass.
- Memory: 256 MB each, 768 MB together (576 MB with the middle one at 4096), plus copies for blending during a redraw.
- Redraw all three and change the land levels in the same frame: after 2 km of travel or 0.05 deg of sun movement. The whole drawn land is the caster set; each map draws the part that falls in its box. O: 461-772 k triangles in all for the five places, so 0.3-1 ms for the three maps (G), only on a redraw; they can be spread over frames if they are then switched together.

## Not checked
- Movement: crossing the seam and the moment of a redraw, when levels and shadows change together. **This is now the riskiest part.**
- Softening by blocker distance across the seam. Objects and trees. Shadows on the sea. GPU time. Other level distances than 20 / 45 km.

Next cheapest test: the first build with a seam tint and a key that forces a redraw, flown on a recording.


## Gate A: the ring drawn with our own land (B55, branch `shadow`, 2026-12-17)
Switch `SKYO_VR_LAND_OWN=1` (default 0). Tests: flat build `skyo_flat_shadow`, parent `skyo_flat_parent` (125ea37 sources, runtime without the tag), recordings run51, dusk (14-12 13-52), rain (15-12 15-09). O = observed in these runs, I = inferred.

### What is built
- Tag (O): record bit 1 = land, from the VIF1 DMA return address 0x1DA148..0x1DC900; sticky, separate from bit 0, set or cleared at every VIF1 DMA start whatever its qwc, cleared at every GIF DMA start (`tools\pnr_patches\skyo_land_tag.patch`). `SKYO_LAND_TAG_CHECK=1` checks every DMA against the raw address: 19.77 M VIF1 DMAs, 244.8 M prims, 187.7 M tagged land: **0 mismatches** (run51, 14000 frames).
- Mesh (O): tagged land prims go to `Mesh::land_game` (with the world-list position kept); non-land prims untouched. Per-field hash of prims and vertices, switch on with the game's land against switch off: **13818 of 13818 fields identical** (no prim dropped); with our land forced, 13814 of 13818 (4 fields differ, none after field 1100 in a flight field; not looked at further).
- Our land (O): new file `build\farland\farland_ring.bin` (version 3, built by `build_farland.py --split-skirts`; `farland.bin` untouched). Each group is [triangles][skirt side 0][1][2][3]; the ring draws L0 with lift 0 (no depth bias) and leaves out the 12 m flaps on a side that faces another ring chunk; outward sides keep theirs. 38.3 M skirt triangles left out over run51 (all frames).
- Source (O): one source per frame for ring and eyes; ours only when far textures are on, the file is version 3, it is a flight field, all textures are resident (latched), the light words are not zero, and no ring chunk holds odd triangles. Each change and each change of reason is logged (`[skyo-land] ... land source ... ->`).

### Odd triangles (O)
48,487 triangles in 68 of 802 chunks (list per chunk: `build\shadow\odd_chunks.tsv`, not in git) use stream ops 0x65..0x6F with an absolute texture index above the chunk's table (329, 336, 339, ...). Today they are drawn in a flat mean colour. Decoding them needs the game's handling of those textures (probably dynamic or global textures): I judged it not reasonable and did not try (I). So the rule 'ring keeps the game's land while such a chunk is in it' is on.
**Consequence (O): run51 centre chunk (26,37) holds 20 of them, and so do (24,35) 50, (25,35) 250, (26,35) 100, (26,34) 205. Around this airport and the sea cave the production rule never uses our land** (`land source (start) -> GAME'S: ring chunk (26,37) holds 20 untextured / undecodable triangles`, no change for the whole run). Our land is tested here only with `SKYO_VR_LAND_SRC=own` (forces ours).
Seen (O, field 13430 forced own): a plain dark brown wall, a few metres high, covering the fence at the lower left, that the game's picture does not have. I (not proven) it is these 20 flat-coloured triangles. This is why the rule is needed.
Design decision for the coordinator: (1) keep the rule (no sun shadow on the land in 68 chunks, all of them on the game's land), or (2) hybrid: mark the odd group in the file, skip it in our ring, and draw only the game's prims that match odd triangles (geometric match at mesh time). Not built.

### Numbers (flat, one eye, 1600x900, smooth motion off for the byte tests; difference = mean abs per channel on 0..255, p99, worst)
- a. Switch off against parent, 16 fields of run51: 9 identical; the rest mean 0.000..0.214, worst 21 (sea / timing noise; with smooth motion ON and new-sea time not fixed, differences of 1..10 occur between two runs of the SAME build, so that setting is not usable for byte tests).
- Switch on with game source (`SRC=game`) against off: same hashes; pictures mean 0.000..0.290, worst 26 (same noise).
- b. Forced own, run51, 16 fields: mean 0.185..2.161, p99 2..24 (field 13430 worst 171, the wall above). Border sequence 6691..6711 (ring 6 to 9 chunks): mean 0.17..0.22, no hole, no double land.
- c. Parked aircraft field 4400 / 4800: mean 0.52, p99 6, worst 62 (texture filtering at the edges of the land); the plane's shadow and wheels at the same height (viewed).
- d. Dusk 5 fields: mean 0.014..0.506, worst 71; rain 5 fields: mean 0.40..0.65, worst 42 (viewed dusk field 9500: same).
- e. No river / road / tunnel recording: not tested.
- Source changes after loading: 0 in all runs. Fields with 0 tagged land while ring chunks resident: 0. Lost fields against the untouched run: 0 (13818 landf lines in each). Validation messages: 0.
- Cost, far land GPU mean (both eyes label, flat draws one): dusk 0.227 -> 0.278 ms (+0.05), rain 0.112 -> 0.204 (+0.09); whole eye pass 0.407 -> 0.424, 0.375 -> 0.357 (the game's land is not drawn). CPU record: +0.004 and +0.010 ms. Both under 0.3 / 0.2.

### Not tested
`far_write_lights` fallback at night (no recording), VR (`skyo_vshadow` not built, flat gate not passed as a production gate because of the odd rule), smooth motion on (a different run-to-run noise), river / tunnel, outside views other than third person and the first person of run51.

### For Gate B
- The land is a separate list with its own tag; shadows must treat the game's land as the caster while an odd chunk is in the ring (68 chunks), our L0 otherwise.
- Contact heights hold with lift 0 (plane shadow at 0.20 m stays on the land).
- Flat-mode stats: `print_far_stats` now runs in the flat build (stderr) and the far-land timestamp pair of the unused second eye is written empty.


## Gate A, second round: odd triangles stay the game's, production rule (B55, 2026-12-17)
Follows I56 (docs\FAR_TEX.md, end): texture index >= 328 are not tagged land, the game draws them from its see-through list. O = observed, I = inferred.

### What changed
- Ring file: the 'odd' group of each chunk (texture index >= 328, with its skirts) carries a flag (4th tint byte = 1, version 3). `farland_ring.bin` rebuilt (669.1 MB, same 48,487 odd triangles, `farland.bin` untouched). The ring draws our L0 WITHOUT that group; the game's own prims for them stay in the world list (they are not land-tagged). Far chunks (not in the ring) still draw the group in the chunk's mean colour (item 2, real textures, is NOT done: see below).
- The rule 'the ring keeps the game's land while an odd chunk is in it' is removed. Source reasons left: textures off / no far land / file not version 3 / SRC=game / no flight field / textures not resident / light words zero.
- `tools\build_skyo_vr.sh`: `skyo_vshadow` joins the `skyo_vland` conditions; new `SKYO_VR_PNR_DIR=<clone>` builds in a given runtime clone (the main clone has no land tag patch).

### Depth limit 0x2834A0 (O, the line `[skyo-far] field N: 0x2834A0 = ...` every 600 fields, all runs)
In flight it is 11,200 to 12,000 m (run51 11,600 to 12,000; dusk 11,600; rain 11,200); 2,000.00 m only in menus / loading (the ELF value). Not the 11,762 of the RAM dump exactly, but the same order. The ring's 9 chunks reach up to about 17 km from the aircraft (corner of the far chunk), so sheets in the far corner of a ring chunk can lie beyond the limit.
Consequence (I, by construction): in the ring we draw nothing for odd groups and the game draws what it queues, so nothing is drawn twice, and what the game drops beyond the limit is also not drawn by us (same as the game's own picture). It is NOT shown by a picture at the limit: no recorded flight has a river or sheet there. Far chunks outside the ring draw the mean-colour group, so a sheet can change from the game's textured one (ring) to a mean-colour one (far) at the ring's edge (as before this change). Item 2 would fix that.

### Numbers, production rule (no forced source), flat build, run51 + dusk + rain + scripted flight
- Source: `land source (start) -> OURS: far textures resident` at field 3495 (run51), 3964 (dusk), 2955 (rain, flight); 0 changes after that. VR smoke: menu (GAME'S) to OURS at field 3490, 1 change, none after.
- Tag against raw address: 0 mismatches (19.77 M DMAs). Fields with 0 tagged land while ring chunks are resident: 0 in run51, dusk, rain. In the scripted flight 436 fields (10375 to 10810): the 'Game Over' screen, black in both runs; the ring words stay stale there. The pictures are identical to the switch-off run.
- Switch off against parent (smooth motion off, sea time fixed with SKYO_VR_SEA_SUBFIELD=0), run51, 16 of 16 fields: outside the sea (blue pixels dilated by 2, below the horizon) 12 fields have 0 differing pixels, 3 have 1 to 19 pixels at 1 level, and field 7000 (51 % sea at a grazing angle) has 1141 pixels, worst 18. Inside the sea mean 0.00 to 0.43, worst 21 (glitter; 5 of 16 fields were shown at a different present of the same field, t differs by 1). I: the rest is the sea animation (glitter), which is not exactly repeatable run to run; land and objects are byte-identical.
- Production against switch off, run51, 16 fields (smooth off): mean 0.36 to 2.16, p99 3 to 15, worst 86. Field 13430 (worst 171 with the forced rule: the wall) is now mean 1.5, worst 72; the fence and the building are the game's and look the same (viewed). Border sequence 6691..6711: mean 0.17 to 0.22, no hole or double land (forced-rule run; the production rule differs only in the odd group). Parked aircraft 4400 / 4800: mean 0.52, worst 62, shadow and wheels as before (viewed).
- Dusk 5 fields mean 0.02 to 0.49, worst 67; rain 5 fields 0.40 to 0.65, worst 42 (same as forced). The scripted flight (night, rain, coast and rock; free flight with the aircraft held in place): 17 fields mean 0.00 to 0.63, worst 33; its places (22,12), (21,13) hold 671 / 1264 odd triangles (rivers), at night, no difference larger than 33.
- Smooth motion ON, run51, 16 fields: mean 0.5 to 7.3, worst 184. This is the noise floor of that setting (two runs of the same build differ by 0.8 to 6.5 mean at the same fields: B55 first round, par1 against par2), so it cannot judge the land. 4400 / 4800 (parked, nothing moves) are 0.52 as with smooth off.
- Cost, far land GPU mean / whole eye pass (flat, one eye): run51 0.194 -> 0.314 / 0.554 -> 0.434 ms; dusk 0.225 -> 0.270 / 0.403 -> 0.409; rain 0.115 -> 0.210 / 0.375 -> 0.365. CPU record +0.014, +0.005, +0.011 ms. VR (offscreen, both eyes, run51 to field 7200): far land 0.498 -> 0.474, whole eye pass 1.106 -> 0.906 ms, CPU record 0.064 -> 0.077 ms. All under 0.3 ms / 0.2 ms.
- VR smoke (`skyo_vshadow`, SKYO_VR=1 offscreen): both eyes dumped at fields 4400, 6300, 7000, mean difference to the switch-off run 0.36 / 0.37 / 0.59 (worst 149 on sea glitter), viewed at 7000 (both eyes, sea, cockpit, coast): the same. 0 validation messages.

### Not done / not tested
- Item 2 (far sheets with real textures, SKYO_VR_FAR_SHEETS): NOT started. It needs a new builder pass (chunk vertex alpha, the three light types 0x4x / 0x6x / 0x8x), the 17 textures from EFCIMAGE.CXG in the far texture set, the live UV scroll words (0x283FA0, 0x3671A0 + 16 k, 0x2836B8) carried to the renderer, a blended two-sided back-to-front pass after the opaque land. I judged it larger than two attempts of this task; it does not hold up the rest.
- No daytime river, road or tunnel recording; the one flight with rivers in the ring is at night. A picture AT the depth limit: none.
- Night / dusk with zero light words (`far_write_lights` fallback): not forced.
- skyo_vshadow only offscreen, no headset; it was built in `build\wt_shadow_pnr` (flat patches present in that runtime, dormant without SKYO_FLAT), not in the main clone.

---
# Gate B round 3 (B57, 2026-12-17, branch shadow)

O = observed in a run, G = guess. Scripts and logs in `build\shadow` (`chain57_*.sh`, `b57_*.py`); pictures in `build\shadow\b57\`. Run recording: run51 (`run_2026-12-16_15-43-58`).
`build_flat.sh` and `build_vr.sh` in `build\shadow` now run `src\vr\build_shadow_shaders.py` first (the shaders are not compiled by the game build).

## Changes
- **Edge strength (SKYO_VR_SHADOW_EDGE, default 1, 0 = the old single-texel way).** The roof / land strength is averaged over the blocked taps only where the filter says partly shadowed. Fully lit pixels need no strength (as before). Fully shadowed pixels (lit = 0) keep the single lookup. In between the two are blended by smoothstep(0, band, lit), band = SKYO_VR_SHADOW_EDGE_BAND, default 0.1 (band 0 = the average everywhere, the I57 way), so there is no jump where the cases meet.
  O: debug view 3 (strength used), test sun el 9, run51 field 6300: the roof-strength teeth are gone with EDGE=1 at band 0 and at 0.1; the two differ in 26,365 pixels of 1.44 M, only 57 by more than 30 (sum of channels). I looked at the crop (`b57\edge_crop.png`): no visible step at the band.
- **First drawing in slices (SKYO_VR_SHADOW_SLICES, default 6 per map, the world map 4).** The chunk lists of the three maps are made once (sun, centre and levels fixed at the first slice); each picture then draws about 1/6 of one map's triangles (equal triangle counts) and the first slice of a map clears it. No shadow data is used until the last slice is in, then the 1 s fade. 16 slices, 1.7 M triangles.
  O (flat, real sun): slice GPU time max 1.54 / 1.65 ms (the slices that clear a map), the rest 0.07-0.92 ms; the whole first drawing 6.4-6.6 ms spread over 16 pictures (about 0.27 s at 60 Hz). VR offscreen: 15 of 16 slices timed, max 0.44 ms (the first, clearing, slice was not read back).
  O: later redraws (centre moved 2 km, sun moved 0.05 deg): 0.5-1.2 ms in flat and VR runs at the real sun, 1.45 ms at the 8 deg test sun. None over 2 ms.
- Test-only: `SKYO_VR_SHADOW_KEY_TEST="field,field"` calls the same toggle function as Shift+F10 at that field; the landing test script has `setf <hex address> <float>` (held every tick: the game's clock and weather for pictures).

## Measurements
- **VR offscreen 3472 x 3472 per eye, run51, 7200 frames, whole eye pass GPU (median of 60 one-second windows: mean / p95)**:

| | off | EDGE=0 | EDGE=1 |
|---|---|---|---|
| real sun (el 30) | 3.68 / 4.21 | 4.20 / 4.83 | 4.35 / 4.92 |
| test sun el 8, worst case | 3.64 / 4.17 | 4.27 / 4.96 | 4.37 / 4.96 |

  So shadows add 0.5-0.7 ms mean and 0.6-0.8 ms p95 (limit 1.3 ms p95): inside. EDGE=1 costs 0.15 ms mean more than EDGE=0 (0.10 at the low sun), p95 the same within noise. Per-window p95 values are over about 60 pictures each, so these p95 are rough. Validation: no message in the VR logs; flat logs print 0.
- **Shadows off at start** (SKYO_VR_SHADOW_START=0) against the Gate A exe (`ps2run_flat_gateA.exe.bak`), same recording, 16 fields: **identical** on 3800-5700 (includes the parked 3800-4800); 5900 differs in 18 pixels (max 1), 6100 and later 387 to 314,000 pixels (max 6-24). I: replay noise as in B56 (the replay reports DIFFERENT at frame 1500 in both runs); not proven.
- **Sea cave** (run51 13430-13760, real sun, 1600 x 900, mean grey of the cave mouth at 13680): off 44.3, on EDGE=1 44.0, EDGE=0 44.0, roof strength 0.7 (no weaker roof) 44.0; at 13760 62.8 / 62.8 / 62.8 / 62.6. So at the real sun (el 30) the cave mouth hardly changes (0.3 of 255 levels) and the weaker roof strength makes no visible difference. Debug view 3 (13680) shows the roof strength only on small patches at the mouth, the rest full strength. G: a test with a low sun would show the roof rule better; not done.
- **Live key:** `SKYO_VR_SHADOW_KEY_TEST=4000,5600` with START=0: log "sun shadows ON at field 4000", first drawing 16 slices, "shadows active" at field 4006, "OFF at field 5600". Same function as the key; the key itself was not pressed.

## Pictures with the real sun, no override (item 4; flat 1280 x 720, `build\shadow\b57\mission6_off_07_10.png`, `mission13_off_07_10.png`)
How reached: no mission could be started hidden (no known way to start one from a script; the recorded flow ends in the forced Free Flight of `vr_landing_test.h`, game stage 4). So: Free Flight forced by the script, the aircraft held at mission checkpoints (inv58 `markers.json`), the game's clock held at 12:00 (sun 40.3 deg, the game's own light, no shadow override) and its overcast word at 0 (mission 6 places) or 100 (mission 13 places; `setf 284350`). Mission 13's own dimming and mission 6's haze are NOT reproduced. The views are the checkpoints' heights, hovering ("STALL"), a few hundred metres from cliff faces: most of the picture is rock wall.
Share of pixels more than 20 % darker than the unshadowed picture (G: my threshold), and the mean change of the picture's brightness, against the same field with shadows off:

| spot | 0.7: >20 % darker, mean change | 1.0: >20 % darker, mean change |
|---|---|---|
| M6 field 9280 | 0.2 %, -1.3 % | 3.4 %, -1.9 % |
| M6 9480 | 3.6 %, -1.7 % | 5.3 %, -2.4 % |
| M6 9660 | 1.2 %, -1.5 % | 2.7 %, -2.2 % |
| M13 9720 | 10.9 %, -6.3 % | 29.4 %, -9.0 % |
| M13 9990 | 25.0 %, -13.0 % | 25.5 %, -18.6 % |
| M13 10060 | 3.6 %, -2.6 % | 3.7 %, -3.7 % |

- **Seen by the builder (viewed the pictures):** without comparison I could not see shadows in the three mission 6 views (strength 0.7 or 1.0): rock walls with a busy texture. Mission 13 field 9990 at strength 1.0: a dark band on the left wall with a sharp border reads as a shadow without comparison; at 0.7 it is faint. The other two mission 13 views: no visible difference at either strength. So: shadows are visible without comparison only where a large part of the view is in shadow and strength is 1.0.
- VR eye pair in mission 6: NOT obtained. CORRECTION (coordinator): `vr_mission6_off_on.png` shows the clock at 00:00.03 in a night sky, so there was no sun there (the VR run did not hold the clock); its 2.3 % difference is not shadow. Field 9164 on and off are identical. Replaced by the daytime pair below (B57 follow-up).

## Not done (budget)
- Item 7: 60 consecutive frames at a shadow edge (crawl, flicker, popping) and a crossing of the 8-10 km blend. The dense dump (fields about 10188-10278 of the script flight, strength 1.0) was made but there is no matching off baseline and I did not analyse it; the raw dumps were deleted.
- Item 5 with a low sun (roof rule); the key itself (only the test switch).

## B57 follow-up checks (coordinator's three)
1. **VR daytime pair: done** (`build\shadow\b57\vr_day_m13_off_on.png`). skyo_vshadow, 3472 x 3472 eyes, clock held at 12:00 (the picture shows TIME 12:00.00), weather words held (overcast 100, rain / flakes / haze 0), parked at 41933 1093 145154 heading 0, strength 0.7, shadows started off and turned on by `SKYO_VR_SHADOW_KEY_TEST=9300` (toggle logged at field 9334, first drawing complete 9362, active 9363). Dump off at field 9290, on at 9410 (the fade done). Both eyes show the same dark patch on the left wall: 30.4 % / 30.3 % of each eye's pixels more than 20 % darker, centroid x 1527 / 1526, y 1464 / 1464. So the shadow is in the same place in the world in both eyes. Rain was still drawn (the rain word did not stop it).
2. **Motion: NOT done (one try).** Flat, same clock, 0.5 m per field north along that wall, shadows on / off. The dumps are not consecutive fields (longest consecutive run 5), so 61 dumped fields were used (gaps 1-3). The on/off ratio map is dominated by the HUD, the aircraft, the rain and a picture-time difference between the two runs, and the wall is in shadow over the whole stretch (no edge crossing it), so the "flips" numbers are not a measure of the shadow. I saw no popping in the six crops (`b57\motion_edge_6crops.png`), but this is not evidence. A fair test needs a stretch with an edge in plain view and the same picture times in both runs.
3. **Ordinary views: NOT done.** The script (`b57_ord.txt`) crashed the aircraft at the second spot at 12:00 (`Game Over`; guess: the placed height is inside the mountain) and the 15:30 views came after the crash. Only one valid view: 12:00, spot 34736 1622 135630 heading 180, 169 m above ground, clear: 0.3 % (0.7) / 0.6 % (1.0) of pixels more than 20 % darker; no visible shadow. `b57\ordinary_views.png`, top row only is valid. A rerun needs spots with known ground height.

## Shadow memory with the shadows off (B94, `SKYO_VR_SHADOW_FREE`, default 0 since B95)

**B95 (owner decision: shadows must not need a restart): the default is 0 = the behaviour, the log and the SHADOWS row's help line exactly as before B94** (the maps are allocated with `SKYO_VR_SUN_SHADOWS=1` whatever the SHADOWS row says, turning SHADOWS on later works at once, no `SKYO_VR_SHADOW_FREE` log line, the help line is the row's own). The B94 code stays behind the switch: `SKYO_VR_SHADOW_FREE=1` (environment or `saves\skyo_settings.ini`) gives what is described below.

The three sun depth maps (3 x 8192 x 8192 D32, 768 MB) used to be allocated whenever `SKYO_VR_SUN_SHADOWS=1`, also with the SHADOWS row / `SKYO_VR_SHADOW_START` off. Now, when the shadows are off at start-up, `create_shadow` makes three 16 x 16 stand-ins (the shadow descriptor set needs valid views; with the shadows off no map is read) and logs `[skyo-shadow] SKYO_VR_SHADOW_FREE: ... NOT allocated (skipped about 768 MB ...)`. Turning SHADOWS on later (menu row or Shift+F10) is then ignored with a log line, and the row's help line says "OFF is at once; ON needs a restart (memory was freed)". `SKYO_VR_SHADOW_FREE=0` = the old allocation. The flat build uses the same renderer code and the same switch. Also applies when only the lightning light runs on the shadow pipelines (the sun shadows off).

## Scenery takes part (B229: `SKYO_VR_NEARFIX`, `SKYO_VR_OBJSHADOW`), VR and flat

Both are on by default, follow the SHADOWS row / Shift+F10 for everything that is a shadow, and need `farobj.bin` (without it the picture is as before). Why: `docs\SCENERY_LOOK.md`.

- `SKYO_VR_NEARFIX` (0 = as before): the game draws its near objects blended, so they never took the hill shadows. A near draw whose texture is a placed object's (recognised by the content key of the pixels, the RGB of alpha-0 texels set to black) and whose corners are fully opaque now takes them when the texture is fully opaque. Near trees (texture 321) are drawn with our far copy's texture (linear, mips, coverage edge, cut at half opacity) and lit as if facing up, like the far copy; this part also works with the shadows off. The aircraft, sky, HUD, effects and water are never matched. Log: `[skyo-obj] NEARFIX ON`, then one line per object texture met.
- `SKYO_VR_OBJSHADOW` (0 = as before): buildings, windmills, bridges and trees cast sun shadows. A fourth sun depth map holds our placed records only (also where the game draws the object itself): `SKYO_VR_OBJSHADOW_KM` (default 3) wide around the eye, `SKYO_VR_OBJSHADOW_SIZE` texels (default 4096 = 0.73 m each, 64 MB; half the near land map's size when that is set smaller). Shadows fade out between 0.36 and 0.46 x the width (1.1 to 1.4 km at 3 km). `SKYO_VR_OBJSHADOW_KM=6` with `SKYO_VR_OBJSHADOW_SIZE=8192` keeps the texel size, moves the fade to 2.2 to 2.8 km and takes 256 MB. No roof rule: always the full strength. Trees cast through their cut-out. Left out: set pieces that move or collapse (types 36-44, 48, 51, 66, 169), waterfalls (52), the waterwheel (56) and the windmill blades. Redrawn when the eye has moved 90 m or the land maps were redrawn. Log: `[skyo-shadow] OBJSHADOW ON`, then `OBJSHADOW drawing N: ... objects, ... triangles` and its GPU time.

## Scenery, second part (B230: `SKYO_VR_CONTACT`, object shadow reach, `SKYO_VR_OBJSHADOW_BLADES`), VR and flat

- `SKYO_VR_CONTACT` (default 1; 0 = off), `SKYO_VR_CONTACT_STRENGTH` (default 0.45): darkening on our land round every placed object that casts (`vr_contact.inc`, `shaders\far_sh.frag`). The darkness pictures are made at start from the player's own `farobj.bin` (about 0.6 to 0.9 s, 22 MB). Darkest at the wall, gone after 5 to 22 m by the object's height (forest blocks 10 m); only where the object touches or nearly touches the ground; never on water or at sea level; inside a sun shadow it is reduced (to about half in full shadow); fades out 1.5 to 2.5 km from the eye. **Independent of the SHADOWS row** (also at night, in overcast and with shadows off), but it needs the shadow pipelines: `SKYO_VR_SUN_SHADOWS=1`, our own land and the ring file (the beta's defaults). The walls themselves are not darkened. Log: `[skyo-contact] CONTACT built: ...`.
- Object shadow reach: the default now follows the land's near map (`SKYO_VR_SHADOW_NEAR_SIZE`): 8192 (default) = 6 km wide, 8192 texels, fading out 2.16 to 2.76 km (272 MB); 4096 = 3 km / 4096; smaller = 1.5 km / 2048. `SKYO_VR_OBJSHADOW_KM` / `_SIZE` still override. A refused size or allocation halves the size (at most 3 km).
- `SKYO_VR_OBJSHADOW_BLADES` (default 1; 0 = as B229): windmill blades and waterwheels, at the angle they are drawn with, into their own 2048 map fitted round the ones in reach (16 MB), redrawn when an angle changes (GPU 0.02 ms). Follows the SHADOWS row. Log: `[skyo-shadow] OBJSHADOW blades ON`.

## Sky and land lift (B234), VR and flat
See `docs\SKY.md`. Switches: `SKYO_VR_SKY` (default 1; 0 = as before), `SKYO_VR_SKY_HAZE` (0.12), `SKYO_VR_LAND_LIFT` (0.4; 0 = off), `SKYO_VR_STORM_GLITTER` (1 = sun glitter under a grey sky as before), `SKYO_VR_SKY_EXPOSURE` (1). The sea, far land, far objects, forests and the game's fog colour follow the sky.

## B259: the depth maps are allocated when the shadows are first switched on

- Shadows off at start (`SKYO_VR_SHADOW_START=0`, or lightning light without sun shadows): the three maps are 16 x 16 stand-ins; about 768 MB of graphics memory is not used.
- First switch on (PC OPTIONS or Shift+F10): the full maps are allocated at the start of a picture, after the device is idle. They are kept after switching off again.
- Not enough memory: the shadows stay off and the log says so; switching them on again retries.
- `SKYO_VR_SHADOW_LAZY=0` = allocate at start as before. `SKYO_VR_SHADOW_FREE=1` (B94) is unchanged.
- Object and windmill-blade shadow maps are as before: with shadows off at start they exist only after a restart (B242).

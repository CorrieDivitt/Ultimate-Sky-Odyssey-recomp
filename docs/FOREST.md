# Forests with real tree crowns (B232)

## In short, for the owner
- **Forests are in the game now** (flat and VR): tree crowns on every forest, 25 million trees, with sun and object shadows, wind sway and three levels. Off: `-NoForest` (`SKYO_VR_FOREST=0`).
- Run it: `build\b232\run_flat.ps1` (flat) or `build\b232\run.ps1` (VR). `-ForestLevel 2` or `1` = lighter, `-NoForestSway` = still trees.
- Pictures from the game, "off | on": `build\b232\pics\game_*.png`; a low flight over a wood: `build\b232\out\series\pic\`.

## Measured in the game (flat 3840 x 2160, RTX 4090, 2026-12-26), whole eye pass in ms
| place | off | level 3 (default) | level 2 | level 1 |
|---|---|---|---|---|
| typical wood | 1.19 | 4.03 (+2.8) | 3.60 (+2.4) | 2.63 (+1.4) |
| densest place on the map | 1.60 | 6.63 (+5.0) | 4.75 (+3.2) | 3.36 (+1.8) |

Graphics memory: 193 MB for the trees. Cost includes shadows. VR cost is not measured.

## Changes made for the game (the sections below give the first design; where they differ, this holds)
- Data: 25,153,603 trees, `forest.bin` 203 MB. Block sides and steep slopes get clumps; grass-coded dark foliage (lum < 48) counts as forest; conifer share 4 to 45 %, fewer on slopes.
- Colour: the ground texture's mean hue with the spot's local brightness; variation towards yellow-green only.
- Light: the painted ground's own light (a face looking up) shaped by the leaf normal, so dusk, night and overcast follow the land; daylight gain held back by 23 %.
- Code: `src\vr\vr_forest.inc`, `shaders\forest*`, `build_forest_shaders.py`, `tools\farland\build_forest.py`, `forest_shapes.py` (worktree `build\wt_forest`, not committed). Tree data is `build\b232\data\forest.bin` (`SKYO_VR_FOREST_FILE`).
- The installer step is still only described.

## Known flaws and not checked
- Trees have no collision: flying very low, the plane passes through the crowns.
- Close up (under about 50 m) the leaves are large flat cards.
- At some places (chunk near 91125 61500) the crowns are about 20 to 30 % lighter than the painted ground; elsewhere within about 13 %.
- Dark jungle conifers may stand in rows on steep slopes (seen offline).
- Not checked in the game: runways, caves, buildings and roads for stray trees; motion at 60 fps; the headset; VR speed.

## B233: the woods that still looked like before (build\b233)
**Cause (O):** the crowns were placed only on ground the disc codes as forest (0x3xx) and on 38 textures. Most painted woods are coded "mixed" (0) and use other textures: 957 km2 of canopy-pictured ground had no crowns (tex 14 418 km2, 1 231, 257 77, ...). Drawing was not the cause of the near gaps.
**Fix:** `build_forest.py` FOREST_REV 3: lists `CANOPY` (wood ground whatever the code says), `RIM` (painted banks: trees only where they hang on a wood and are not level), `GAIN` (olive woods 685 / 689 / 729 raised by 1.3). Every listed picture was looked at. Left out: the plains round the woods (2, 4, 25, 339, 425, 499, 510), scrub (854, 941, 964, 968), rock.
**Far crowns** (`SKYO_VR_FOREST_FAR`, default 1; 0 = B232 distances): level 3 to 16 km (level 2 12 km, level 1 9 km); 16-triangle cap to 4.5 km, then a 5-triangle cap; from 3.5 to 5 km only the covering subset; from 8.5 to 10.5 km one in four of those, widened. Far crowns keep their lit and shaded sides.
`SKYO_VR_FOREST_TINT=1` (test): each detail step in its own colour.
Old single card trees are unchanged: model 666 (85 records, 11 chunks, 20 m high), 328 (137 records, 8 chunks) and 337 (31, 6 chunks; both have large bounding radii and were not looked at).

## What is made (O = observed, G = guess)
Tools: `tools\farland\build_forest.py`, `tools\farland\forest_shapes.py` (own code, numpy only). File formats are written at the top of `build_forest.py`; both files carry a version and a check against the ring file.

| number | value (O) |
|---|---|
| trees in all | 25,153,603 |
| forest ground | 930 km2 by code 0x3xx, plus code-0 ground under 38 forest textures |
| trees within 0.5 / 1 / 2 / 4 / 8 km, densest place | 34 k / 93 k / 269 k / 906 k / 3.0 M |
| the same, typical forest place (median) | 7 k / 29 k / 115 k / 406 k / 1.27 M |
| `forest.bin` | 203 MB (8 bytes per tree, 23 k squares of 250 m, shapes, leaf pictures) |
| `ground.bin` | 5.9 MB (one byte per land triangle, in the ring file's order) |
| build time | 187 to 196 s on 8 of 16 threads |
| crown top above the painted surface | mean about 2.5 m broadleaf, 3.1 m conifer; single leaves up to about 1.4 m more |

### Placement rules
- A fixed blue-noise pattern over the world (one trunk per 56 m2, never closer than 6 m). Size, turn, tone, kind and height come from the position, so they are the same on every PC and every run.
- Ground: code 3 (forest). Ground that the pattern cannot use: other ground beside it at the same height or higher (roads, runways, grass, water have other codes), anything with land more than 3 m above it (caves, roofs), placed houses and other objects, sea level.
- Rim of a raised block: trees there stay if the ground drops away, so the crowns hang over the edge.
- Sides of blocks: foliage clumps strewn over every steep forest face, about one per 17 m2; only those near the ground have trunks. Many banks are painted with foliage but coded grass: a steep face that hangs on forest and has a dark green texture counts too.
- Kinds: 3 broadleaf, 2 conifer (conifer share follows how dark and blue the forest texture is), 3 for block sides.
- Colour: the painted colour of the ground at that spot (vertex colour x texture, about 5 m round the tree, half mixed with the texture's mean), kept in a 256-colour table. Light is applied while drawing, so day, dusk and night follow the land. No snow forest exists on the map (all 38 textures looked at).
- No rule for course markers: crowns stay within a few metres of ground the plane already hits.
- Checked in the data: no tree within 100 m of any of the 40 runway points in `smartfog_clear_zones.csv`.
- Other forest models: 666 (85 records, clumps of card conifers, texture 321) are single trees; they are not replaced.

## Shapes and leaf pictures
All made by code. One 512 x 512 atlas with 7 smaller levels that keep the leaf coverage: two leaf tufts, one conifer spray, one closed leaf tile. Every kind has four detail steps, one vertex list per step, so one instanced draw mixes all kinds.

| step | used at (top level) | triangles per tree | what it is |
|---|---|---|---|
| near | 0 to 230 m | 320 | 150 creased leaf cards over a dark inner body (conifer: 11 tiers of sprays) |
| middle | 230 to 750 m | 92 | 36 larger cards |
| far | 750 to 2400 m | 35 | closed lumpy dome, no cut-out |
| very far | 2400 to 6800 m | 16 | 6-sided cap; from 2000 to 3200 m three trees in four shrink into the ground and the rest widen; 5200 to 6800 m the rest sink into the painted ground |

Every tree changes step at its own distance (+-12 %), so no line moves over the forest.

## Drawing design for part 2
**Buffers, loaded once:** trees (device-local vertex buffer, instance rate, `R16G16B16A16_UINT`), shapes (storage buffer, read by `gl_VertexIndex + kind * verticesPerStep`), colour table (uniform), atlas. About 160 MB of video memory.

**Culling (CPU):** per 250 m square: frustum test (box from its `lowest` / `highest`), nearest and farthest distance -> the one or two steps it needs; `vkCmdDraw(verticesPerStep, count, 0, first)`, front to back. Beyond 3200 m + 250 draw only the first `n0` trees of a square (the far subset is sorted first). About 1000 squares are tested; a GPU pass is not worth it.

**Vertex shader:** position in the square + the square's origin relative to the eye; per-tree hashes for turn, tone, step distance; trees outside the step collapse to a point. One distance for both eyes (the middle eye), so both eyes show the same trees. Nothing turns with the head.
- Light: the land's own formula (`Lights`, set 2) with the leaf normal; the first light wraps: `(n.L + 0.12) / 1.12`, times 1.12.
- Saturation 1.2 about the grey of the painted colour.
- Shadows received: 4 taps of the three land maps per vertex in our own include (`shadow_common.glsl` uses screen derivatives, so it cannot be used in a vertex shader). The object map with 4 m extra bias.

**Fragment shader:** atlas x colour x inner shade. Cut-out steps use alpha-to-coverage (sharpened, as `far_sh.frag` tint.a 4); a card seen nearly edge-on raises its threshold (`abs(dot(faceNormal, view))` from 0.38 down to 0.08). Change of step: cross-fade by coverage over +-8 % of the distance. Then `own_fog` and `smart_fog_apply` as on the land. Beyond 3 to 6 km the colour moves to the plain painted colour.

**Ground between the crowns:** forest groups of the land are darkened to 0.6 near, back to 1.0 by 3500 m. Put the share in `pc.tint.r` of textured groups whose texture is in the forest list of `ground.bin` (`tint.r` is unused for textured groups; `q.y` is NOT free, the vertex shader adds it to the height). No per-triangle data is needed.

**Shadows cast:** into the object map of B229 / B230, with the very-far shape (16 triangles): all trees to 1.5 km, the far subset to 3 km. It is redrawn only when that map is.

**Sway (optional, `SKYO_VR_FOREST_SWAY`, default 1):** near and middle steps only; offset along the game's wind (three floats at 0x579E40, `docs\WIND.md`), amplitude `min(0.35 m, 0.012 x speed)` x height in the crown, 0.6 to 1.1 Hz with a phase from the position; time = game field count, so it stops in pause and is equal in both eyes.

**Switches:** `SKYO_VR_FOREST` (default 1; 0 = as today, nothing loaded; also off without `forest.bin`, with a wrong ring check, or without `SKYO_VR_LAND_OWN`). `SKYO_VR_FOREST_LEVEL`: 3 as above; 2: steps at 150 / 500 / 1600 m, gone by 4500 m; 1: no near step, 300 / 1200 m, gone by 2500 m. VR is not tuned yet.

**Log lines wanted:** `[skyo-forest] ON: N trees, S squares, MB`; once a minute squares drawn, trees and triangles per step, GPU time.

### Cost, flat, top level
Triangles are counted by the offline drawing (in view, 70 degrees); times are **guesses**.

| view | near | middle | far | very far | all |
|---|---|---|---|---|---|
| 40 m over a wood | 0.21 M | 0.33 M | 0.11 to 0.42 M | 0 to 0.08 M | 0.6 to 1.0 M |
| 500 m | 0 to 0.02 M | 0.35 to 0.42 M | 0.31 to 0.83 M | 0.06 M | 0.7 to 1.3 M |
| 2 km | 0 | 0 | 0.4 to 1.6 M | 0.16 to 0.6 M | 0.6 to 2.2 M |
| densest place on the map, 600 m | 0 | 0.52 M | 1.8 M | 1.95 M | 4.3 M |

G: 1.5 to 3.5 ms of GPU time at 3840 x 2160 with MSAA 4x (most of it leaf pixels near; vertices about 1 ms in the densest place). The budget is about 4 ms. **Measure it before adding variety.** If it is over: shorter very-far range first, then near step to 150 m, then fewer near cards. VR (two eyes, 3472 x 3472) will need level 2 or 1 (G).

### Where part 2 hooks in (line numbers of `build\wt_scene`, 2026-12-26 12:30; they will move)
| place | what |
|---|---|
| new `src\vr\vr_forest.inc`, `shaders\forest.vert` / `.frag`, `build_forest_shaders.py` -> `vr_forest_spv.h` | all the new code |
| `vr_render.cpp` 238 (`create_farobj();`) and 242 | `create_forest()` after the shadows, which make the set layouts |
| `vr_render.cpp` 2830 `far_file_path()` | `forest.bin` and `ground.bin` are beside the ring file |
| `vr_render.cpp` 3118 `fo_upload_step` | upload step for trees and atlas |
| `vr_render.cpp` 4643, after `record_farobj` in `record_farland` | `record_forest(proj, view, pl, overlay, shf)`; same frustum planes `pl`; not in the RING overlay pass |
| `record_farland`, the textured L0 groups | `tint.r` = ground shade for forest textures |
| `shaders\far_sh.frag` and `far.frag`, textured path | use `tint.r` |
| `vr_shadow.inc` 163 `sh_obj_frame` | tree casters into the object map; also include them in its height range |
| `vr_shadow.inc`, set 3 layout (`create_shadow`, 558) | add `VK_SHADER_STAGE_VERTEX_BIT` |
| `vr_render.cpp` 4745 (`print_farobj_stats`) | statistics |
| `vr_mesh.cpp` / `.h` `MeshState` | the wind vector and field count for the sway |
| `src\vr\build_replay.sh`, `tools\linux\build_linux.sh` | only if they list source files one by one (check) |

## Installer step (described, not changed)
After the `farland` step of `tools\beta\build_beta.ps1`, like `smartmist`: step `forest`, skipped with `-NoFarLand`; input hash = `build_forest.py`, `forest_shapes.py`, the ring file; outputs `build\farland\forest.bin` and `ground.bin`:
```
python tools\farland\build_forest.py --ring build\farland\farland_ring.bin --mpd <disc>\SO.MPD --farobj build\farland\farobj.bin --out-dir build\farland
```
Same language and dependency as the other farland tools. `-NoFarLand` and the id list at the top of the script need the new id. The Linux scripts run no farland tool today (no match for "farland" in `tools\linux`), so nothing changes there unless that is added.

## Offline drawing (how the pictures were made)
`build\b232\render\`: `scene.py` (land from the ring file, 4x pack textures, `ground.bin`, `forest.bin`), `forest_render.cpp` (software drawing with the rules above), `run.py name scene x z azimuth distance height 1.06 0.6`. Mean colour of the changed pixels, today against new, was within about 6 of 255 per channel at 40 to 2000 m in the first test place.

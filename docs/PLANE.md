# The player's plane in the outside views (B241)

## In short
- **Phase 1 (2026-12-26): tried outside the game; nothing in the game is changed yet.**
- **Sharper paint** works: the game's 512 x 256 paint is enlarged 4 times by our own calculation on the player's PC (about 0.3 s per paint, once). Stripe, camouflage and lettering edges are crisp; no halos. Very small lettering gets sharper but stays unreadable.
- **Better light** works: clearly better in the evening and at night (the plane was a murky shape, now it can be read, and night is still dark). At noon the change is small on purpose.
- Pictures (before | after): `build\b241\pics\` (`paint_*`, `view_*`, one overview per tried plane: `sheet_*`).
- Cockpit view, menus and hangar stay as they are.

## Switches planned for phase 2 (not built yet)
| variable | default | meaning |
|---|---|---|
| `SKYO_VR_PLANE_PAINT` | 1 | strength 0..1 of the paint work; 0 = the game's own texture |
| `SKYO_VR_PLANE_LIGHT` | 1 | strength 0..1 of the added light; 0 = the game's light only |
Expected log lines: `[skyo-plane] SKYO_VR_PLANE_PAINT 1.0 | SKYO_VR_PLANE_LIGHT 1.0`, then in an outside view `[skyo-plane] paint <hash> 512x256 enlarged in N ms`.

## Phase 2, applied and run in game (2026-12-26, build\b241)
- In `build\wt_forest` (not staged): `vr_plane.h`, `vr_plane.inc`, `paint_up.h`, `shaders\plane_light.glsl`, `build_plane_shaders.py`, `vr_plane_spv.h`, and edits in `vr_mesh.h/.cpp`, `vr_bridge.cpp`, `vr_render.cpp`. The copy in `build\b241\src\phase2` is the older, unfixed one.
- Found in game: the plane's opaque faces are drawn with the game's blending ON (opaque by their alpha), so the plane's draws are blend 0 or 1, and the shader leaves pixels with alpha below 127 (glass, propeller disc) as the game draws them.
- The plane shaders are made from the current `world` / `world_sh` shaders: run `python build_plane_shaders.py` in `src\vr` after a change to those (`build.sh` does not do it).
- Pictures (off | on): `build\b241\pics\ig_noon.png`, `ig_evening.png`, `ig_night.png`, `ig_cockpit.png`, `ig_plane2.png`, `ig_vr.png` (top off, bottom on).
- Cost, flat 4K, one pair, hidden window: 87 presents/s and GPU fence wait 9.4 ms both off and on. No longer frame when the sharp paint arrives.
- Not checked: the speedrun ghost, a headset.

## What the game delivers (read from our renderer's input, wt_forest)
- **No normals.** A vertex in a primitive record is 40 bytes: x, y, z, s, t, q, u, v, colour, fog; all used (`vr_mesh.cpp` `read_vert`). The renderer's `Vertex` is position, uv, colour, fog (`vr_mesh.h`). The colour is already lit.
- **Substitute:** smooth normals rebuilt from the plane's own triangles (weld corners, average neighbours within 60 degrees, winding does not matter). Against the normals in the disc's model: median error 3 to 4 degrees; 90 % of the surface within 10 to 15 degrees on two planes, within 42 on a third. `src\normals.py`, `src\probe.py`.
- Textured faces of the model carry the colour 178 (1.39 x), so the paint without light = texture x 178/128.
- The plane's draws: `Draw::own == 1` (actor 0x457230, `OWN_PLANE.md`). Cockpit view uses the same draws: told apart by the mesh's camera mode (2 = first person). Menus and hangar use another actor, so they are not tagged. Glass and the propeller disc are see-through draws and are not touched.
- **The tag exists only when smooth motion is available** (`skyo_vr_smooth_available`). The owner's flat settings have it on; phase 2 must not depend on that.

## Method
- Paint (`src\paint_up.h`, plain C++, ready for the renderer): Catmull-Rom 4x; back-projection; no new colour outside the neighbouring texels (no halos); smoothing along edges except at hair lines and small lettering; steepening across edges; grain of about 2 %. The mean colour of a texel block moves by about 1 of 255.
- Light (`src\plane_light.h`): soft light from above (new sky's colour) and from below (warm), added only where the game's own light is weak; a soft sun highlight; the sky mirrored at flat angles.

## Weak points
- The test picture is our own small renderer, not the game: no cast shadows, trees or clouds; plain ground; the "before" light is computed from the disc's hourly tables and the model's normals, not measured from a game picture. The light direction at night is assumed.
- The paint the game mixes from the player's choices was not reproduced: tested on the disc's own skins and on one camouflage of our own.
- Not seen in the game, in motion or in a headset.

## Phase 2: places in the code (build\wt_forest\src\vr)
| file | change |
|---|---|
| new `vr_plane.h` | the two switches; `paint_up.h`; a worker thread for the enlargement; rebuilt normals |
| `vr_mesh.h` | `Vertex`: one packed normal (uint32), zero elsewhere |
| `vr_mesh.cpp` | after the world list is built (around line 2250 to 2330): rebuild normals over the `own == 1` triangles, only if flight and mode != 2; line 1686 `own_on`: also true when a plane switch is on |
| `vr_bridge.cpp` | `skyo_vr_smooth_available` (line 4082) also true when a plane switch is on, so that the runtime tags the plane |
| `vr_render.cpp` | `feed()` (about line 1909): keep the pixels of 512x256 textures; draw loop (about line 1970 to 2035 and the pipeline key at 2000): for `own == 1`, opaque, mode != 2, not the ghost pass: take the enlarged paint when ready, and the plane pipeline (new key bit); vertex layout: attribute 4 |
| `shaders\world_sh.frag`, `world_sh.vert` | plane variant: `plane_light.h` line for line after the sun-shadow ratio; lights from `ShU` (bound also when shadows are off), sky from `skyu` |
| `build_shaders.py` / `build_shadow_shaders.py` | build the variant |

Left alone: aircraft that our renderer already draws in its own way.

## Cost (estimates, not measured in the game)
Paint: 0.25 to 0.35 s on 4 cores once per paint, about 11 MB video memory each, nothing per frame. Normals: under 0.5 ms per field on the mesh thread. Light: under 0.1 ms graphics time (only the plane's pixels).

## Repeat the test
`python paint.py`, `python views.py`, `python sheets.py` in `build\b241\src` (builds: `paint_tool.cpp`, `render.cpp` with `x86_64-w64-mingw32-clang.exe -x c++ -std=c++17 -O3 -static`, render with `-I` `build\wt_forest\src\vr`). Reads only `extracted\disc\EDAT`.

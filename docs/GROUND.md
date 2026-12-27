# The ground up close (B240)

## In short, for the owner
- Three changes to the ground, each with its own switch: hide the repeating pattern, add fine detail near the plane, shade valleys.
- **State: in the game (build `build\b240`), flat and VR, ready for you to fly.** Not committed. Each part has a switch: `-NoGroundVary`, `-NoGroundDetail`, `-NoValleyShade`.
- With all three off the picture is the same as B239's within run-to-run noise (measured).
- Cost at flat 3840 x 2160 on the RTX 4090: +0.17 to +0.18 ms per frame (two places, two runs each).
- In-game pictures, off | on: `build\b240\pics\ig_*.png`. Older offline pictures: `build\b240\pics\<place>_<height>m.png`.
- Clear gain: grass, rock and fields. Small gain: sand (desert), runway and town ground. Snow gets no detail.

## Honest weak points
- Motion was only measured (frame-to-frame change while flying low rose 4 %), not watched. The headset was not tried; VR was checked with one offscreen both-eyes picture.
- On bare rock from 1500 m and up the valley shading and patches give a lumpy, dimpled look (the old picture shows the texture's grid there instead). Judge it; `-NoValleyShade` removes the lumps' shading.
- Irregular sampling covers about 63 % of the land area. Banded textures (banks, borders, roads), directional cliffs, lava and clouds stay as they are, so their repeat stays.
- The large soft patches make single places up to about 10 of 255 lighter or darker than before. Over the whole map the average is unchanged.
- At eye height the game's own picture (16 cm per point, 4x pack) is still soft; the detail lies on top of it.
- Forest crowns do not follow the ground's new patches (no mismatch seen in the one wood picture).

## Design
Shared maths: `build\b240\src\ground_common.glsl` (compiles with glslc through `check.frag` and with g++ through `cxx_glsl.h`, so the offline pictures use the same code).
| | how | switch (strength, 0 = off) |
|---|---|---|
| repeat | three copies of the texture at random offsets on a 47 m triangle grid fixed to the world, mean and contrast kept; plus soft patches of 97 to 1270 m, nearly only brightness (a very slight move to yellow-green or brown, never to blue) | `SKYO_VR_GROUND_VARY` |
| detail | our own tiling pictures (grass, rock, sand; none on snow; `make_detail.py`, 3 x 512 x 512, tone + slope), two sizes each, three planes for walls, lit from the sun; full to 250 m, gone at 1100 m | `SKYO_VR_GROUND_DETAIL` |
| valleys | height against its surroundings (100 and 350 m) from `heightmap.bin`, 50 m cells (`build_valley.py`); darkest 0.82, lightest 1.11 | `SKYO_VR_VALLEY_SHADE` |

### Which textures may be sampled irregularly (`classify.py`)
From the picture itself: at least 32 x 32, opaque, opposite edges meet, no whole rows or columns that differ in brightness or hue, no large features, not directional, not periodic, not lava or cloud (disc codes 8, 9), at least 0.3 km2 in the world. Tree-canopy pictures (`CANOPY` of `build_forest.py`) may have patches. Five ids are excluded by eye (127, 148, 191, 192, 248). Result: 190 of 1699 textures, 63.2 % of the land area. Everything that fails stays exactly as today.
Kind (grass, rock, sand, snow, wood) from the mean colour and the disc's ground code; on mixed textures the shader picks grass or bare by the greenness of each point.

### Measured offline
- Mean colour, plain against irregular sampling, on the 16 treated textures of one place: change under 0.5 of 255, contrast within 1 % (`out\mean.txt`). Not measured for all 190.
- Detail pictures: mean exactly 128 in every channel.
- Shimmer stand-in (`src\alias.py`: how far one sample per pixel is from four, grey levels of 255, before -> after): grass 50 m 2.2 -> 3.0, grass 300 m 3.1 -> 3.3, rock 50 m 2.3 -> 3.0. Most of it follows the higher contrast; rock is the one to watch in motion (its bump strength was lowered once for this).

## Rebuild the pictures (in `build\b240\src`)
`survey.py`, `classify.py`, `spots.py`, `make_detail.py ..\out\detail.bin`, `build_valley.py <heightmap.bin> ..\out\valley.bin`, `g++ -O2 -std=c++17 -static -o ground_render.exe ground_render.cpp`, then `python run.py grass|rock|sand|snow|field [heights] [--w 2560]`.

## In the game (phase 2)
- Code (worktree `build\wt_forest`, unstaged on top of the staged sky): `src\vr\vr_ground.inc`, `shaders\ground.glsl`, `shaders\ground_common.glsl`, `tools\farland\build_ground.py`; edits in `vr_render.cpp`, `far.frag`, `far_sh.frag`, and the rebuilt `vr_shaders_spv.h`, `vr_shadow_spv.h`. No new compiled files and no Windows-only calls, so `tools\linux\build_linux.sh` needs no change.
- Data (built on the player's PC from the disc): `ground_tex.bin`, `ground_detail.bin` (4 MB of picture memory with mips), `valley.bin` (36 MB). Found beside the far land file, or in `SKYO_VR_GROUND_DIR`.
- If video memory is short, the ground feature alone stays off with one log line (tried with the test aid `SKYO_VR_GROUND_TEST_NOMEM=1`).
- Build: `build\b240\build.sh` (data, shaders, VR and flat). Run: `build\b240\run_flat.ps1`, `run.ps1`.
- Log: `[skyo-ground] ON: vary 1.00 ... | 1699 textures listed, valley map 3200 x 5600`, in flight `[skyo-ground] drawn from field N`.
- Vulkan validation: the same messages as B239 (push constant range, image layout, query reset; none from the ground).

## Installer step (described, not changed, not tested)
After the forest data step (`docs\FOREST.md`, which makes `ground.bin`) in `tools\beta\build_beta.ps1`: step `ground`, skipped with `-NoFarLand`; input hash = `build_ground.py`, `build_forest.py` (imported), the ring file, `ground.bin`, `heightmap.bin`; outputs `build\farland\ground_tex.bin`, `ground_detail.bin`, `valley.bin`:
```
python tools\farland\build_ground.py --ring build\farland\farland_ring.bin --ground build\farland\ground.bin --heightmap build\farland\heightmap.bin --out-dir build\farland
```
Only numpy, like the other farland tools. `-NoFarLand` and the id list at the top of the script need the new id. The launcher needs no setting: the game looks beside the far land file.

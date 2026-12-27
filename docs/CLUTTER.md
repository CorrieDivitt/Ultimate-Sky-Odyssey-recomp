# Bushes, stones, grass tufts; rivers (B243)

## In short, for the owner
- **In the game** (worktree `build\wt_forest`, not staged; program in `build\b243`). Your headset has not seen it yet.
- Bushes, grass tufts, desert shrubs and stones near the ground. Rivers are our own moving water with the sky in it; the game's river is left out. Tall waterfall sheets are the game's, as before.
- Switches: `SKYO_VR_CLUTTER` (0..2, 0 = off), `SKYO_VR_RIVERS` (0..1, 0 = off); run scripts `-NoClutter`, `-NoRivers`.
- Cost, flat 4K over grass, two pairs: clutter off 2.69 / 2.68 ms, on 3.10 / 3.10 ms (+0.4 ms, GPU time of the eye pass). Rivers' own cost not measured.

## Build and run
```powershell
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/build/b243/build.sh"
& "F:\Sky Odyssey\build\b243\run_flat.ps1"
```
VR: `run.ps1`. Log: `[skyo-clutter] ON: amount 1.00 ...`, `[skyo-river] ON: strength 1.00, 1016094 vertices ...`.
The code in `build\b243\src\phase2` is the first version and is out of date: do not run `apply_edits.py` again.

## Checked in the game (hidden runs, pictures in `build\b243\out\game`)
- Starts; both ON lines. With the validation layer: no crash; the only message left is "query not reset" on a two-query timer pool (our new code creates no query pool).
- Off | on: grass 30 m, desert 30 and 100 m (`pair_*.png`); river low and from 300 m: banks meet the land, not doubled, no gaps seen, game triangles gone.
- A town and a runway with nothing on them; evening; night; 5 pictures in a row while flying (no popping seen); one VR both-eyes picture.
- Pause replay: "clouds caught up" only at the start, not at any pause. Tree shadows at a wood edge look the same as b241.
- Not checked: a cave, briefing table and map, the 4 Free Flight runways one by one, a blue-green river, falls in the river squares, motion in the headset.

## Keep-free rules (checked offline on the real land)
- The 38 records of the game's runway list (quad + 250 m), 2 mission points and 3 more places with runway surface (700 m); every placed object (its radius + 25 m, + 60 m more in towns); only natural-ground textures; nothing within 14 m (tufts 7 m) of any other texture or a step; only the top surface (meant to keep caves and roofs free).
- Measured: nearest item to a runway surface 104 to 782 m at the places checked; nearest item outside a building footprint 25 m or more. Road textures: none found among the eligible ones by eye.

## Weak points
- From 100 m up the bushes are small dark dots; on grass they are subtle.
- River flow direction is not in the far land file: it runs along the channel; on flat rivers the sense is a guess.
- The river's banks are found on a 4 m grid against the land, so shallow edge and foam are approximate. About 340,000 triangles of water are drawn when a river square is in view.
- The game's river triangles are recognised by texture page (0x2C54, 0x2C64) within the 22 river squares.
- Briefing and replay views were not considered.

## A. Clutter (`SKYO_VR_CLUTTER`, 0..2, default 1; 0 = off, nothing loaded)
Code: `vr_clutter_gen.h`, standard C++ only, the same in the offline pictures and in the game. It holds placement, shapes and leaf pictures. No new data file and no build step.
- Input: `farland_ring.bin` (triangles, colours, textures), `ground.bin` (ground codes), `ground_tex.bin` (B240: texture kind and "may vary"). No art of the game is stored.
- Where: only textures that pass B240's natural-ground test, plus scrub 854/941/964/968 and fields 298/300/371/128. Never on forest, snow, lava, cloud, blue ground, under 2.5 m above the sea, on slopes over about 57 degrees, within 2.5 to 5 m of other ground, or under another surface (only the top surface).
- Groups: a soft field over tens of metres picks places for groups; each group has its own count, spread and stretch; a few single items between.
- Colour: the ground's own, averaged over about 10 m, then nudged (bushes darker and olive, stones greyer, tufts close to the ground). It follows B240's soft patches and valley shade.
- Distances (each item its own, 70 to 100 % of): bushes 1500 m, stones 700 m, tufts 300 m; over the last quarter it shrinks into the ground.
- No collision.

## B. Rivers and waterfalls
### How they are drawn today (from `FAR_TEX.md`, code)
| what | textures (triangles) | near the plane | far (ours) |
|---|---|---|---|
| brown / blue-green river | 336 (7,328), 337 (1,443) | the game's see-through list; 64 x 64 texture scrolling, unlit | one flat unlit colour (`far_sh.frag`, tint.a = -1) |
| pale lake water | 339, 340 (22,406) | the game's; lit, see-through | blended colour over the bed |
| falling water and mist sheets | 342 to 345 (16,214, 9 chunks) | the game's; two layers scrolling | the builder drops their vertex alpha |
| sea and Labyrinth falls | object sheets (type 52) and effect objects (foam 139, mist 110, pool 0x67 / 0x68) | the game's | type 52 ours; mist and foam actors to 4 km |

Decided: rivers drawn by us; tall sheets left; other falls unchanged.

## Rebuild the pictures (in `build\b243\src`)
`python spots_c.py`, `g++ -O2 -std=c++17 -static -o clutter_render.exe clutter_render.cpp`, `python run.py grass 30 100 300`; rivers: the same compile as `water_render.exe`, `python water_run.py river 110`; `python mock_fall.py`. Needs B240's `out` (detail, valley, texture classes) and B232's `ground.bin`.

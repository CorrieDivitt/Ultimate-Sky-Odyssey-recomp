# Shallow water at the edges of lakes (I224, 2026-12-26)

O = observed, I = inferred, G = guess. Findings only, no code changed. Pictures: `build\i224\keep` (1-3 VR offscreen, 4 flat).

## Verdict
- The turquoise that disappeared is B190 (`SKYO_VR_SEA_ROOF`), but it was not the band along the lakes' banks: it was the water under the overhanging banks beside the Low Road cave and in the cave itself (O).
- The band along the open banks is the same now as with the 0.4.0 sea code. It was always thin, about 3 m (O).
- That this is what the owner meant is inferred (I): it is the only shallow-looking water that changed on the path they flew.

## What decides the look (O, code)
- `sea.frag`: colour = mix(deep, turquoise, exp(-depth / 9 m)). Depth comes from a map with one value per 40 m cell (land = 0). It does not depend on camera distance or height; time of day changes the colours only (I, from the code).
- The lake beds are mostly deep or have no ground, so the band is only the blend between a land cell and a deep cell.
- Between 0.4.0 (0048bc9) and 88097cf only B190 (f15c9a9) touched the sea code. The land-water changes (B188, B189, B191, B192) act on other textures; none of their squares holds these lakes.

## Measured
- Offline map, the six lakes at sea level near the cave (x 101000-107500, z 146300-151700): band area inside the water 37025, 32275, 44400, 35900, 33075 m2 with and without B190 (no change); the cave lake 46625 -> 46300 m2 (-1 %). In the cave lake 39 of 348 bank cells changed.
- Straight-down pictures, same camera, 350 m up (sheet 1): over the lakes west of the cave lake about 0.01 % of the picture changes on water. At the overhang the turquoise pixels fall from 37266 to 22724 (-39 %), beside the mouth from 11725 to 4179 (-64 %).
- Owner's own path of 2026-12-25 (z 150160 to 151760, sheet 3): share of the water that looks shallow 78 % without B190, 0.8 % with it. On the way to the mouth: 1.3 % and 0.5 %.
- Sea coast west of the lakes (x 98900-101300): 4.6 % and 4.6 %.
- Older program b176 (sea code = 0.4.0): pictures equal today's program with `SKYO_VR_SEA_ROOF=0` to 0.00 % of the pixels.
- Game's own sea (`SKYO_VR_SEA=0`): one dark blue up to the bank, no shallow band at all in these lakes.
- Flat: the lakes' banks look the same with the rule on and off (sheet 4; the plane had crashed in that run, the camera moved on). The overhang and the cave were not pictured in flat.

## Recommended fix (not built)
- Keep B190. Switching it off brings back the white line and the flat turquoise cave.
- Not the "<= 12 cells is not a roof" rule: the overhang pools are 11 and 15 cells, and what comes back is a saw-toothed white edge in 40 m steps (sheet 1, #18).
- Instead add a real band: a separate lake tint in the bed texture (a new channel, body colour only), 1 at a bank and fading over 20-40 m. Only in enclosed water (connected areas of up to about 5000 cells, measured on the map before the roof step), and only beside cells that are still land after the roof step, so the cave mouth gets no line.
- Do not do it by changing the depth values: the foam uses the same depth and would grow from under 2 m to about 10 m wide (I, calculated).
- Open coasts: outside the enclosed areas, so unchanged by construction. Two square data gaps (110000 and 10000 cells) also count as enclosed: the size limit keeps them out.
- Own switch; the width is a matter of taste for the owner. This goes beyond 0.4.0: it is a new look, not a repair.

## Not checked
Headset; a real Low Road flight (pictures use the Labyrinth save's light with a placed camera); other times of day and weather; mountain lakes with the game's pale water (textures 339 / 340); the release 0.4.0 program itself.
A small difference on grass between the two switch settings (0.1-1.4 % of the pixels, average zero) is noise from a different start field of the shadows (I).

## Wider lake edge (B225)

Built in `build\wt_view`, owner has not seen it. Setting `SKYO_VR_SEA_LAKE` = width in metres over which the turquoise fades from the bank. 0 = off = default (today's picture); up to 60. Needs the new sea on quality high (the normal case). Flat and VR.

- Colour only: depth values, foam, waves and glitter are untouched.
- Distance to the bank: from the far land's own waterline sampled every 5 m, exact distance transform, stored every 10 m (8 tiles of 4 km, 1.4 MB, about 0.2 s once at start-up, only when the setting is above 0). The outer edge wanders 0.7 to 1.3 of the width with a world-fixed noise.
- Enclosed water only: water areas (on the 40 m map, before the roof rule) of up to 5000 cells (`SKYO_VR_SEA_LAKE_CELLS`). The map has 15 areas: the open sea, two square data gaps (110000 and 10000 cells) and 12 lakes of at most 1676 cells, so any limit from 1700 to 9900 gives the same. All the larger lakes are the group near the Low Road cave. No tint within a 40 m cell of the open sea, and it dies out towards cells the roof rule changed.
- Lakes above sea level (the game's own pale water, textures 339 / 340) are not part of the new sea and get no band.
- Checked in VR offscreen (`build\b225\pics`): smooth, no steps, steady under a moving camera; off equals the B224 program (largest difference 1 of 255, the same as two runs of B224); at width 45 no water pixel differs on the sea coast or inside the cave. Sea GPU time with 45 m: 0.437 ms against 0.434 ms without (medians in one run, both eyes); the first two seconds read 0.05 ms higher with the band.
- Test aid: `SKYO_VR_SEA_LAKE_BLINK=N` switches the band off in every second stretch of N frames and logs both GPU medians.
- Suggestion: 45 m. 15 m barely shows from 150 m; 30 m is clear but modest. Not checked: headset, flat pictures, a real flight, heights above 150 m, the Linux build.

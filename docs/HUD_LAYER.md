# HUD layer (slice step 3): does "PATH3 = HUD/2D, PATH1 = 3D" hold? (2026-12-12)

Hypothesis: "Every HUD/2D prim arrives via PATH3 (or PATH2) and every 3D world prim via PATH1, so filtering by path separates them cleanly."
**Verdict: REFUTED as stated; holds in flight with three fixes.** In every flight field tapped, the HUD is exactly the PATH3 prims drawn
after the last PATH1 prim, and no 3D leaks into it. But (1) PATH3 also carries the clear sprite, menu backgrounds drawn *behind* the 3D,
full-screen fade/dim sprites, the radial feedback fan and (attract demo) 14 depth-tested points in the middle of the 3D; (2) PATH1 also
carries 2D: the intro movie is 172,800 PATH1 POINTs; (3) the GS frame-buffer alpha after a PATH3-only render is **not coverage**
(proved below), so "render PATH3 into a target with alpha" does not give a usable alpha by itself.

## Findings (OBSERVED unless marked)
Method: copy of the VR exe in `build\inv_hud\` (no code change), flat replay of the owner's run 3 (`build\inv_hud\run.sh`) or the attract
demo (`run_attract.sh`), `SKYO_TAP=<dir> SKYO_TAP_SHADOW=1 SKYO_TAP_FEEDBACK=1 SKYO_TAP_FRAMES=f-f+1` (dump mode; without
`SKYO_TAP_SHADOW` every texture snapshot is the same blank hash on the GPU path). Analysis `tools\hud_layer.py` (new; uses the
`tools\tap_analyse.py` rasteriser). Logs `build\inv_hud\out\an_<field>.txt`, images `build\inv_hud\out\img\`.

1. **Draw order per field is always: PATH3 pre | PATH1 3D | PATH3 post** (`runs.py`):
   | field | scene | pre p3 | p1 | post p3 | notes |
   |---|---|---|---|---|---|
   | 2400 | main menu | 12 (all) | 0 | - | all 2D |
   | 2550 | aircraft select | 6 | 2125 (plane) | 36 | pre = clear + full-screen background (tbp 1a44, A 0x3c: grid, big name, specs, shadow) |
   | 2850 | briefing map | 4 | 2270 (3D map + plane) | 116 | post = minimap, text box |
   | 3000 | pause (CONTINUE/RETRY/EXIT) | 1 | 2902 | 188 | post starts with a full-screen dim, then HUD + menu |
   | 3150 | mission start | 1 | 6368 | 190 | post includes a large animated text wipe (in PNR's picture too) |
   | 3450, 4050, 7200, 9150 | training flight | 1 | 4185 / 3993 / 1558 / 2416 | 251 / 215 / 238 / 182 | post = complete HUD, messages, WARNING |
   | 9426 | attract demo | 1 | 3555 + 938 | 10 | 14 p3 POINTs (z 321) *between* the p1 runs; post = feedback fan + caption |
   - Path-1 sprites/lines: **0 in all run-3 fields** (also 0 in the whole `build\inv_draw\B` run-3 log). The "~330 path-1 non-triangles"
     of SLICE_STEP1 are **342 path-1 LINEs in the attract demo** (field 9426: grey A 0x3c lines with perspective Z 67k-110k, depth-tested): a 3D
     effect (GUESS: rain/streaks), belongs to the world. The 172,800 per field at fields 1074-2221 are the **intro movie** (MOVIE\OP.PSS, IPU):
     a 720x240 grid of untextured PATH1 POINTs, Z 0 (`out\a1200`, `docs\hud_images\a1200_shown.png`).
2. **PATH3-post render vs PNR's picture** (`docs\hud_images\sheet_flight.png`, columns: PNR | PATH1 only | post matte | coverage):
   compass, clock, ALT, altitude tape, throttle, speed (opaque gold and translucent dial styles), message boxes and WARNING are all there;
   no terrain, sky or aircraft. Only the field's first prim (the full-screen clear sprite, opaque, Z 0, rgba = sky colour) must be excluded.
3. **Frame-buffer alpha is not coverage** (`docs\hud_images\stack_3450.png`, bottom rows): field 3450 pixel (70,30): prim #4342 (compass disc,
   FST T8 tbp 0x2710, TCC 0) writes 0x80ff8080; prim #4367 (compass bezel sprite, TCC 1, transparent texel) then leaves the colour but writes
   **A = 0** (`(Cs-Cd)*As+Cd` stores As). So the compass interior reads as transparent in the GS alpha. HUD alphas written are 0x80/0x7f/0xa0
   (A > 0x80 also occurs: 160 on the bezel/dial textures). A coverage alpha must be computed, not read.
   Difference matte (same prims over black and over white, `matte()` in `hud_layer.py`) gives a correct coverage for all `(Cs-Cd)*As+Cd`
   prims: HUD coverage is 18-32k of 143k pixels per flight field; images above.
4. **Blend modes in the HUD**: all post prims `(Cs-Cd)*As+Cd` (As from texture or vertex) except one fixed pair every field:
   full-screen untextured sprites `(Cs-0)*As+Cd` (additive, white) and `(0-Cs)*As+Cd` (subtractive, white), between Z-only sprites
   (ATE NEVER, AFAIL ZB_ONLY). In flight their A is 0 (no-op); **pause: the subtractive one has A 0x52 (field 3000 #2905)** = the screen dim.
   GUESS: the same pair does fades (not caught at a non-zero additive A). These act on the 3D below: they are global, not HUD.
5. **Other screen-space effects**: the radial feedback fan = 4 PATH3 TRIFAN FST CT24 prims (tbp 0x8c0 = the other frame buffer, `fbk 1`),
   drawn after the 3D (field 9426 #4512-4515), already dropped by decision. G-force fan 0x129698: not seen in these fields; path not measured
   (INFERRED PATH3: EE-built, and 0x129bf0 next to it is a GIF DMA site, docs\GIF_SOURCE.md).
6. **Menus**: the 3D previews (aircraft select plane, briefing map) are PATH1; their 2D sits both behind (pre) and in front (post).
   Main menu / title: all PATH3. Movie: PATH1 points. So the panel in menus/movies should show the whole picture, not a HUD layer.
7. Field offset: XYOFFSET Y alternates 0x7908/0x7900 (half a line) between fields 3450/3451 for both paths; a HUD target should ignore the parity.

## Recommended build approach for step 3 (RECOMMENDATION)
Draw the HUD in **our** renderer from the tap records, not in PNR:
- The records already reach `vr_mesh.cpp` (`path != 1` counted and dropped at `src\vr\vr_mesh.cpp:133`), with TEX0/CLAMP/TEX1/ALPHA/TEST/
  SCISSOR/XYOFFSET and FST UVs; their textures are already handed over for every path (`gs.cpp:1284`, path-independent).
- Select: PATH≠1 prims after the field's last PATH1 prim; drop `fbk` (feedback) prims, Z-only sprites (ATE NEVER + ZB_ONLY) and the
  full-screen add/sub pair (turn its A into a global fade/dim on world + panel). Fields with no PATH1 (menus) and movie fields: show the
  whole picture (either all records flat, or PNR's picture via the 2D copy of docs\XR_COEXIST.md).
- Render 640x224 field coordinates into e.g. 1280x896 RGBA (Y x4, sharper than PNR's 2x), cleared to (0,0,0,0), blend colour
  `Cs*As + Cd*(1-As)`, alpha `As + Ad*(1-As)` (As = min(A,128)/128): a premultiplied target; submit as an `XrCompositionLayerQuad`
  (premultiplied flag) or draw into the eyes. Ignore the XYOFFSET Y parity. ~200-250 prims per field: negligible cost; no GPU->CPU copy.
- PNR alternative (not recommended, INFERRED): skipping PATH1 in `kick()` (`gs.cpp:1636-1642`) changes the game's own picture, so a second
  render needs a second VRAM/target and the GS alpha still is not coverage (two passes black/white or a shader change in `gs.wgsl`) plus
  the ~1 ms readback per field.

## Risks / not checked
Missions other than training (3D target markers, rings, arrows may be PATH1 or mid-3D PATH3); fades with non-zero additive A; the G-force
fan's path; whether the 14 mid-3D PATH3 points (attract) exist in player flight; GS details the matte ignores (A > 0x80 doubling, colour clamp,
DATE). The Python renderer is approximate (nearest sampling, no lines/points).

## Images (`docs\hud_images\`)
`survey_sheet.png` (run-3 replay every 150 frames), `sheet_flight.png`, `sheet_menus.png`, `sheet_effects.png` (3150, 9426),
`stack_3450.png` (GS alpha as coverage fails at the compass), `a1200_shown.png` (intro movie field drawn by PATH1 points).

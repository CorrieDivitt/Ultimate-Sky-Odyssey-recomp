# World scale: game units per metre (2026-12-12)

Hypothesis: "The current scale makes the world too small by a measurable ratio; the Swordfish model span / 13.86 gives the factor (±3%, cross-checked by length / 11.07)."
**Verdict: REFUTED as stated (premise fails).** O = observed, I = inferred, G = guess.

## Findings first
1. **1 render (view-space) unit = 1 game metre** (the metre of the game's own physics and HUD), to ~1%. Two independent routes agree:
   - Motion (O): camera translation per field fitted from the tapped prims, fields 6898->6902 (`build\tap\lag_6900.txt`):
     |t| = 0.569, 0.571, 0.576, 0.574 units/field. Player position delta 6900->6901 (`build\flightstate\analysis.txt`): 73.257 x 256 raw
     = 18754 raw = **0.5723 m/frame** (32768 raw = 1 m, HUD ALT/km/h use the same metre: docs\FLIGHT_STATE.md). Ratio 1.00 +-0.6%.
   - Model (O): the parked demo triplane at field 6420 (player craft, `build\tap\run6420`), unprojected exactly as `src\vr\vr_mesh.cpp` does:
     both wheels have a vertical extent of **0.767 / 0.769 units** (world up from RAM 0x57A600). OBJJ slot 1 wheel nodes 22/23: diameter
     **0.771 model units** (`build\models\obj\objj_1.obj`). So model units = view units (scale 0.996), no placement scale.
   - Also O: view matrix 0x57A600 is orthonormal (row/column norms 1.0000), and v2s 0x57A970 is x = 2048 + 450 X/z, y = 2048 + 211.5 Y/z,
     the same FX/FY the renderer uses (`ram_6420.bin`, `ram_6900.bin`). Attitude matrix A+0xb0 rows are unit length (frame 6900).
2. **Renderer now:** `SKYO_VR_SCALE` (metres per game unit, `src\vr\vr_bridge.cpp:17-24`, default **1.0**), applied in
   `src\vr\vr_mesh.cpp:190`. IPD comes from OpenXR in metres. So the headset already shows the world at 1 game metre = 1 m.
3. **The Swordfish route cannot work as framed.** The menu's 13.86 m / 11.07 m are the real Fairey Swordfish's published specs
   (13.87 m span; length 10.87 m or 11.07 m by source). No player-craft model in OBJJ.AMD is that big: max X extents (all variant parts
   included) are 10.77, 11.40, 11.27, 10.87, 10.87, 13.37 (delta jet), 12.82, 12.06, 10.75 units for slots 0-8; slot 1 (stacked
   biplane/triplane wing sets) has 10.22-unit wings and is 8.13 long. If the Swordfish is slot 0, 1 or 2 (G: which slot is not known),
   the game models it at about **0.74-0.82 of real size**, and the drawn demo triplane (~9.5 units span, ~7.7 long) is ~1.3x a real Fokker Dr.I (I).
   The game's aircraft are not to one real-world scale; the menu numbers are not model dimensions.

## Recommendation
- Keep **SKYO_VR_SCALE = 1.0** as the geometrically correct value (HUD altitude, speed and distances then match what is seen).
- If the owner wants the Swordfish to look its real size: `SKYO_VR_SCALE = 13.86 / (Swordfish span in units)`, i.e. ~1.22-1.36 once the
  slot is known. This is a taste choice; it makes the whole world (terrain, altitude feel) that much bigger than the game's own metres.
- Set per process: `$env:SKYO_VR_SCALE = "1.25"` (read once at start; logged as "world scale %.3f m per game unit").

## Not checked
- Which OBJJ slot / variant set is the Swordfish Mk.I, and its span as drawn (no tap of it exists).
- That the demo triplane's wheels are nodes 22/23 (I: the only 0.77 wheel in slot 1; the other wheel is 0.439).
- Ground-height route (weak, not used): at 6900 the camera is 1.0 m above the aircraft origin along its up axis, HAG P+0x5c4 = 1.47 m,
  so ~2.46 m expected; the near-terrain plane fit gives 1.81-2.24 units (sloped / non-flat terrain).

## Tools and outputs
`tools\scale_measure.py`, `tools\scale_view.py` (new, own code); `build\inv_scale\` (triplane_6420_view.txt, wheels_6420.txt, tri6420_*.png, objj1_*.png).

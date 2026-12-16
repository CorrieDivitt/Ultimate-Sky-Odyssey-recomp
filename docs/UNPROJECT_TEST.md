# Unprojection test: can one GS field be turned back into camera space and re-rendered per eye?

Dump: `%USERPROFILE%\Documents\PCSX2\snaps\Sky Odyssey_SLUS-20134_20261212005033.gs.zst` (flight; 4 fields). Field 1 used for renders.
Tools (own code, pure Python; no numpy/PIL installed on this PC):
- `tools\unproject_load.py`: parses the dump with `tools\gsdump_kinds.py` and caches prims per field (kind numbers = GS_DUMP_ANALYSIS.md).
- `tools\unproject_test.py`: projection fit, cross-kind checks, software re-render (flat colour per kind, 1/w Z-buffer).

```powershell
python -I "F:\Sky Odyssey\tools\unproject_load.py" "$env:USERPROFILE\Documents\PCSX2\snaps\Sky Odyssey_SLUS-20134_20261212005033.gs.zst" "F:\Sky Odyssey\build\unproject\prims.json"
python -I "F:\Sky Odyssey\tools\unproject_test.py" "F:\Sky Odyssey\build\unproject\prims.json" "F:\Sky Odyssey\build\unproject" 1 --elf
```

## Verdict: CONFIRMED for the visible world (k1..k6, k9, k10 by Q; k7, k8 by Z), with two caveats
1. k5 (sky/cloud layer): position from Q (w 1379..1792), but it must be depth-tested at its constant Z=320 (w ~1927, far), not at its Q depth.
2. Polygons are clipped to the 640x224 screen before the GS (vertices at x=-0.1 / 639.9, y=224.2 with correct 1/w).
   Anything outside the original view is missing: any eye move or turn shows holes at the screen border (2.6 px at the bottom corners for a 3.2 cm IPD shift; ~39 px column for 5 deg yaw).

## Projection (OBSERVED fit; values match ELF constants)
`x_gs = 2048 + fx*X/w`, `y_gs = 2048 + fy*Y/w` (GS coords, 1/16 px, y in FIELD lines), `Q = 1/w`, `Z = A/w + B`.
- cx, cy = 2048, 2048 in GS coords (window: 320, 112 / 111.5 after XYOFFSET 1728, 1936.0 / 1936.5). ELF 0x2834a4/0x2834a8 = 2048.0, 2048.0.
- **fx = 450** (ELF 0x283484 = 450.0, times 0x283488 = 1.0). Fit: 14 square "diamond" quads in k6 (tree parts, horizontal on screen) give fx 448.3..451.1 (median 449.8) with diagonals at 89.8..90.2 deg.
  Not 320 and not 641: 0x26C300 = 320 is the clip half-width, not the focal length. Horizontal FOV = 2*atan(320/450) = 70.8 deg.
- **fy = 211.5 field lines** (= 450 * 0.47, ELF 0x28348c = 0.47; 423 frame lines). Fit: median angle between tree axes and the ground normal is 0.08 deg at 211.5, 0.6..0.7 deg at 200/230, 3.4 deg at 150.
- **Depth**: Z = A/w + B with near = 1.0 (0x28349c), far = 2000.0 (0x2834a0), Zmax = 16777000 (0x283498): A = Zmax*far/(far-near) = 16,785,393, B = -Zmax/(far-near) = -8392.7.
  Textured kinds: Q/Zderived agree to 3e-4 (k1..k4, k6, k9, k10). k7: within 8 % (stale Q); k8: stale Q (use Z).
- Field: the game does NOT shift vertices per field (raw y equal across fields for ~92 % of vertices, the rest moved with the camera); the half line is only XYOFFSET Y 1936.0/1936.5.
- Camera at the dump: pitch ~4.8 deg up (ground normal (0, -0.996, 0.084)), roll ~0; ~2.4 units above the flat foreground ground.

## Per-kind results (field 1)
| kind | depth | result |
|---|---|---|
| k1, k2, k3, k4 | Q | consistent; ~1050 cross-kind shared vertices per field: depth identical except ~13 pairs at w ~1900 near the horizon (0.1..1 %, GUESS: chance coincidences of sub-pixel-dense far vertices) and ~10 on the screen border |
| k5 sky | Q for position, Z for test | Q puts it at 1.4..1.8 km; Z=320 puts it behind everything. Needs the split above |
| k6 trees | Q | crossed/diamond quads come out square and at 90 deg; axes parallel to ground normal |
| k7 | Z | degenerate triangles (all 3 vertices at one screen point, Z differing by 1..2): draw nothing |
| k8, k9, k10 | Z / Q / Q | a horizontal plane 77..83 units below the camera (same normal as the ground), fully hidden by terrain in the original (0 visible px). GUESS: sea-level plane; the HUD says ALT 267 ft = 81 m. Shows through only where the clipped foreground ends (±2 m views) |

No kind needs its own matrix; no 2D-projected shadows or screen-space billboards were found in this field.

## Renders (`build\unproject\`, 640x448, field 1 line-doubled; magenta = nothing drawn)
| file | vertex error | magenta px in lower 45 % |
|---|---|---|
| `field1_orig.png` | 0.0 px (max, all world vertices) | 0 |
| `field1_ipd_left_3p2cm.png`, `field1_ipd_right_3p2cm.png` (±0.032 units) | | 0 (k8 shows through ~120 px at the border) |
| `field1_left_2m.png`, `field1_right_2m.png` (±2 units) | | 117 / 133 (+ ~7400 px of the hidden plane in a corner wedge) |
| `field1_yaw_5deg.png` | | 6465 (right-border column, ~39 px) |
The original render matches the PCSX2 PNG layout (canyon walls, trees left and right, ground, horizon). No cracks between kinds inside the image in any view.

## 60 Hz or 30 Hz: 60 Hz
k1+k2 vertices matched by prim order (same counts in all fields): camera-space shift per field 0->1, 1->2, 2->3 = 0.163, 0.164, 0.165 units (mostly -Z),
and 0.327 / 0.329 over two fields. Only ~30 of 9708 vertices are unchanged between consecutive fields. So the camera moves every field, evenly.
(0.163 units/field * 60 = 9.8 units/s; the HUD shows 17 kt = 8.7 m/s. GUESS: 1 unit ~ 1 m.)

## Not checked
- Only one dump, one scene (low, slow, almost level). Steep bank, cockpit/own-plane geometry, effects, other missions untested.
- Whether fx/fy change at runtime (other views, zoom, the widescreen patch); the fit is from this field only.
- Units-per-metre (needed for IPD) is a guess (speed and altitude agree to ~12 % and ~2 %).
- Textured rendering not done; per-vertex fog/colour not used.

Fit and motion scripts: `python -I "F:\Sky Odyssey\tools\unproject_fit.py" 1` and `python -I "F:\Sky Odyssey\tools\unproject_motion.py"`.
(The grid fit inside `unproject_test.py` uses a cruder tree cost and is flat/uninformative; use `unproject_fit.py`.)

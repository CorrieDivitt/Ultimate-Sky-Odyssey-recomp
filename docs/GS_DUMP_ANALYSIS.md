# GS dump analysis: draw kinds in flight and menu, Q/Z per vertex

Tool: `tools\gsdump_kinds.py` (own code; the packet reader and GIF decode follow
`F:\ValkyrieProfile2\VP2S_Recomp\tools\pcsx2_gsdump.py`, MIT, The Bozos and VP2S_Recomp contributors).
Freeze-blob layout from PCSX2 `pcsx2/GS/GSState.cpp` `GSState::Freeze` (state version 9).
Outputs: `build\gsdump\<stamp>_analysis.txt` (all settings, uploads, register changes, per-transfer list),
`<stamp>_kinds.json` (exact per-kind settings and statistics), `<stamp>_kinds.png` (wireframe of the first field, one colour per kind).

```powershell
python -I "F:\Sky Odyssey\tools\gsdump_kinds.py" "$env:USERPROFILE\Documents\PCSX2\snaps\Sky Odyssey_SLUS-20134_20261212005033.gs.zst" "F:\Sky Odyssey\build\gsdump" --png
```

## Which dump is which (OBSERVED)
| dump | content | decided by |
|---|---|---|
| `...20261212004956` | **menu** (title menu: logo, ADVENTURE ... EXIT) | 48 prims, all SPRITE, no 3D; PCSX2's PNG beside it shows the menu |
| `...20261212005033` | **flight** (canyon, ground, HUD; no cockpit model visible) | 17282 prims, perspective TRIFAN/TRI with varying Z and Q; PNG shows flight with HUD |

## Frame structure (OBSERVED)
- Both dumps span 4 vsyncs; each vsync gets a full redraw (flight: 4319/4321/4321/4321 prims per vsync).
- **Field rendering at 60 Hz**: FRAME alternates FBP 0x46 / 0x0 (FBW 10 = 640 px, CT32), XYOFFSET Y alternates 0x7900 / 0x7908
  (half-line offset), primitives span 640 x 224. ZBUF ZBP 0x8c, Z24, ZTST GEQUAL (bigger Z = nearer), never masked.
- One render target per field. **No render-to-texture**: no TEX0 TBP equals a frame or Z buffer address (textures live at 0x1a40 and above).
  The only mid-frame state change besides FRAME is SCISSOR_1 to (24..151, 12..71) for the last ~30 HUD prims (minimap inside the compass), then back.
- **Heavy per-frame texture streaming**: flight uploads 635,712 qwords (~10 MB) over 4 fields; menu 338,492 qwords (~5.4 MB).
  The same TBP 0x1a40 is reloaded between draws (512x256 T8, 128x128 T8), so texture contents change mid-frame at a fixed address.
- **GIF path is not recorded**: every transfer has path byte 3. Modern PCSX2 sends all paths through `GSgifTransfer` -> `Transfer<3>`
  (`pcsx2/GS/GS.cpp`). PATH1/2/3 split cannot be measured from these dumps.
- GIF tags: flight 13,543 PACKED + 1,624 IMAGE, 0 REGLIST; menu 1,160 PACKED + 1,024 IMAGE.
  Flight 3D packets are mostly `PRE=1 PRIM=0x7d regs (TEX0_1, CLAMP_1, [ST, RGBAQ, XYZF2] x4)`: one quad (4-vertex fan) per tag with its own TEX0
  (4836 tags), `PRIM=0x7b (TEX0, CLAMP, [ST,RGBAQ,XYZF2] x3)` single triangles (2624), and `(ST,RGBAQ,XYZF2)` continuations (1899).
  GUESS: a per-polygon TEX0 in every tag looks like a generic per-face packet builder; whether VU1 or the EE writes it can't be told from the dump.
- Filtering: bilinear (MMAG/MMIN=1) or nearest, MXL=0 (no mipmaps). FBA 0, DTHE 0, COLCLAMP 1, PABE 0. FOGCOL 0xd59ca0 (= the clear colour, lavender sky).

## Draw kinds (one field; key = PRIM type, IIP/TME/FGE/ABE/AA1/FST/CTXT, TEX0 PSM/TCC/TFX/CPSM, CLAMP, TEX1 filter, ALPHA, TEST, FBA, FRAME, ZBUF)
Counts are per dump (two fields per FBP); kinds that differ only by FBP are merged here. Exact settings: `build\gsdump\*_kinds.json`.
Triangle count = GS kicks (a 4-vertex fan = 2). "What it is" is a GUESS from bbox, colour and the screenshot.

### Flight (`005033`): 23 kinds per field
| kind | prim | tex | other settings | tris (2 fields) | Z range (24-bit) | guess |
|---|---|---|---|---|---|---|
| k0 | SPRITE | - | ZTE ALWAYS, Z=0, colour 0xd59ca0 | 2 | 0 | colour + Z clear |
| k1 | TRIFAN | T8, CLAMP 2/2 | IIP FGE ABE (Cs-Cd)As+Cd, 25 textures | 5160 | 0..3,059,015 | terrain (bulk) |
| k2 | TRI | T8, CLAMP 2/2 | as k1, 17 textures | 1312 | 29..49,682 | terrain/objects as single tris |
| k3 | TRIFAN | T8, CLAMP 2/0 | as k1 | 340 | 1..38,589 | far hills (region-clamp variant) |
| k4 | TRIFAN | T8, CLAMP 0/2 | as k1 | 216 | 1..37,302 | far hills/cliffs |
| k5 | TRIFAN | T8 | as k1, alpha 0x67, **Z constant 320** | 122 | 320 | sky/cloud layer |
| k6 | TRIFAN | T8 | ATE GREATER, no fog effect (F=255) | 220 | 22,637..233,584 | trees (alpha-tested) |
| k7 | TRIFAN | none | ATE GREATER, dark grey | 68 | 23,000..215,476 | tree trunks/bases |
| k8 | TRIFAN | none | gouraud, black, fog | 238 | 1..31,827 | near ground darkening/shadow |
| k9 | TRIFAN | T8, TCC=0 | vertex alpha 0x46-0x5f | 440 | 1..83,041 | near-ground detail overlay |
| k10 | TRIFAN | T8 | **additive** (Cs-0)As+Cd | 182 | 1..49,025 | ground haze/highlight |
| k11 | SPRITE | - | ATE NEVER AFAIL=ZB_ONLY, ZTE ALWAYS, Z=1 | 4 | 1 | Z reset before HUD |
| k12/k13 | SPRITE | - | full screen, alpha 0, additive / subtractive | 2+2 | 0xfffffe | fade/flash passes (no-op at alpha 0) |
| k14..k19, k21, k22 | SPRITE, TRIFAN, TRISTRIP, TRI | none | 2D, Z 0xfffffb..0xffffff, Q constant | 212 | flat | HUD panels, gauges, needles, compass ring |
| k15 | SPRITE | T4, FST (UV) | | 112 | flat | HUD font/digits |
| k17, k20 | SPRITE/TRIFAN | T8, FST | k20 under SCISSOR | 8 | flat | HUD icons; compass/minimap image |

Grouped by what a renderer would need: 3D world 10 kinds (k1..k10) that reduce to about 4 shader families
(textured+fog+blend, same+alpha test, untextured+fog, additive); 2D HUD 9 kinds (sprites, fans, strips, T4/T8 fonts);
4 utility passes (clear, Z reset, 2 fades).

### Menu (`004956`): 6 kinds per field
| kind | prim | settings | prims (field) | guess |
|---|---|---|---|---|
| k2 | SPRITE | untextured, ZTE ALWAYS, Z=0 | 1 | clear |
| k3 | SPRITE | T8, FST, blend | 1 | logo 640x148 (uploaded every field as a 640x295 T8) |
| k4 | SPRITE | ATE NEVER AFAIL=ZB_ONLY, Z=1 | 1 | Z reset |
| k5 | SPRITE | T4, FST, blend | 7 | menu text |
| k6, k7 | SPRITE | full screen untextured blend, 2 alpha variants | 1+1 | fade |

## Q and Z (OBSERVED unless marked)
- **Z is present and varies on every 3D primitive** (XYZF2, 24-bit, ZTST GEQUAL). 3D textured kinds have 36..2962 distinct Z values each.
- **Textured 3D prims use STQ (FST=0) with per-vertex Q**: Q from 0.0005 to 0.183, thousands of distinct values per kind; no Q of 1.0 on 3D prims.
- **Z is an exact affine function of Q** on textured 3D prims: correlation 1.000000 in k1, k2, k3, k4, k6, k9, k10 with the same fit,
  `Z = 16,786,4xx * Q - 8,391` (all kinds within 0.01 %). INFERRED: Q = 1/w, Z = A/w + B, so camera depth is `w = A / (Z - B)` with
  A ~ 1.6786e7, B ~ -8391; at Z=0 (far clamp) w ~ 2000 game units, at max Q w ~ 5.5.
- **Untextured 3D prims (k7, k8) carry no per-vertex Q** (packed RGBAQ keeps a stale Q: k8 has 2 distinct Q values, k7 12), but they carry Z,
  so depth is recoverable from Z with the same A, B (INFERRED: assumes they go through the same projection; k7's own Z-vs-stale-Q fit is 0.997).
- Exceptions: k5 (sky/cloud) has **constant Z = 320** with varying Q: its depth comes from Q, not Z. HUD and clears have constant Z and Q.
- Fog F per vertex (0..255) on all fogged 3D kinds; F=255 (no fog) on k6/k7.
- XYOFFSET (1728, 1936.0 / 1936.5); SCISSOR 0..639 x 0..223 except the minimap block.

## Not checked / caveats
- GIF path per transfer (not in the dump); which VU1 program produced which packet.
- The kind key splits on CLAMP and alpha FIX; a different key gives a different count.
- Labels in the "guess" columns come from screen position and colour, not from game code.

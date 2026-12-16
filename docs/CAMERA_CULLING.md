# Camera, projection and culling in SLUS_201.34 (retail USA, CRC CD213E68)

Source: recompiled C++ in `build\f1\gen\` (function names = EE addresses) and the ELF. gp = 0x289570 (set at 0x100008).
Tools: `tools\camrefs.py` (address xrefs from the generated C++ -> `build\camera\xrefs.tsv`), `tools\camdis.py` (float dump).
O = observed in code/data; I = inferred; G = guess.

## 1. Projection constants (O)
| Address | Section | Value | Role |
|---|---|---|---|
| 0x26C300 / 0x26C304 | .data | 320.0 / 240.0 | half-width / half-height of the CLIP frustum (pixels at distance d) |
| 0x26C308, 0x26C30C | .data | 50.0, 16777000 | not used by 0x1b58f8 (G: other projection users) |
| 0x283484 | .sdata (variable) | 450.0 | d = projection distance (focal). Written at runtime by 0x1511d8 and 0x151360 (G: zoom) |
| 0x283488 | .sdata | 1.0 | horizontal screen scale (only screen/viewport matrices) |
| 0x28348C | .sdata | 0.47 | vertical screen scale (field rendering; 450*0.47 = 211.5) |
| 0x283490 | .sdata | 1.0 | multiplies both scales (G: zoom factor) |
| 0x283494 / 0x283498 | .sdata | 1.0 / 16777000 | Z-buffer range for the viewport matrix |
| 0x28349C / 0x2834A0 | .sdata | 1.0 / 2000.0 | near / far of the clip matrix. 0x2834A0 is written by 0x1b1700 and read by ~90 draw functions |
| 0x2834A4 / 0x2834A8 | .sdata | 2048 / 2048 | screen centre (GS offset) |

`0x1b5b78` (flight; callers 0x100114, 0x10dc34, 0x1339d0, 0x136a00) and `0x1b5c10` (same but d from 0x282C74 = 1500.0; caller 0x131990)
call `0x1b58f8(d, hs*zoom, vs*zoom, cx, cy, zmin, zmax, near, far; a0=0x57A970, a1=0x57A9F0, a2=0x57AA30)`. It builds three matrices:
- **0x57A970 view->screen**: perspective with d, scaled by 0x283488/0x28348C, offset 2048. Copy of [0] and [5] at 0x57A140.
- **0x57A9F0 view->clip** (used for culling): x scale = near/(320*near/d) = d/320, y = d/240, z/w from near/far (standard -w..w).
  **0x283488 and 0x28348C do NOT enter it** (O, 0x1b5a44-0x1b5abc). Frustum half-angles: atan(320/450) = 35.4 deg, atan(240/450) = 28.1 deg.
- **0x57AA30 clip->screen viewport**: 320*hs, 240*vs, centre 2048, Z (zmin..zmax).
This explains the owner's FOV tests: 0x283488 alone rescales the image but not the clip frustum; 0x26C300 moves the clip bound.
Screen and clip agree horizontally (both 320/450 at hs=1): there is **no horizontal guard band** (I).

## 2. View matrix (O unless marked)
- **0x57A600** = view matrix (world-relative-to-camera -> view), 64 bytes. Built every frame by:
  - `0x1b53e8 LookAt(out, eye, target, up)`;
  - `0x1b5560(eye, target, up)`: LookAt into 0x57A600 then `0x1cdb48(0x579FC0, 0x57A600)` (G: inverse / camera matrix);
  - `0x1b5688(eye, target, f12=roll)`: LookAt with fixed up 0x26C390, then `0x1cd828` = rotZ(roll) on 0x57A600, then 0x1cdb48.
  - Both called from `0x1b5718(camstruct)`: eye = 0x26C3A0 (static; G: origin, the world is drawn camera-relative), target = float(target-eye).
    If camstruct+0x54 != 0 the up vector is camstruct+0x00 (path 0x1b5560), else roll = camstruct+0x50 (path 0x1b5688).
  - Other LookAt callers: 0x131a0c (with the d=1500 projection) and 0x1546f4 (fixed constants, G: menu/title).
- **Camera struct 0x57A680** (static): +0x00 up vector (float), +0x10/18/20 eye (int64, 1/256 units), +0x30/38/40 target (int64),
  +0x50 roll (float), +0x54 up-vector flag. Passed to 0x1b5718 at 0x10091c, 0x10dc2c, 0x1339e8, 0x1369f0.
- **Camera director 0x1e2a30**: mode = gp-0x55B0 = **0x283FC0** (< 41, jump table 0x27C070); mode functions 0x1e2528, 0x1e2128,
  0x1e2210, 0x1e22f8, 0x1e23f0, 0x1e24d8 and inline cases write 0x57A680 from the aircraft at *(0x283E58) (array 0x457210, stride 0x700, I).
  Orbit angle int at 0x283FA0 (G). Scripted camera: 0x10d980 lerps 0x57A680 toward a target camera at 0x5504C8.. written by the
  event interpreter 0x11ccc0 / 0x11d390 (jump table 0x2740F0).
- So the camera orientation is its own state (eye/target/roll in 0x57A680 -> matrix 0x57A600), separate from the aircraft attitude
  (it is computed from it). Which mode is first-person and whether it uses the up-vector path was NOT checked.

## 3. Culling (O)
- VU0 routine **0xCB0** (overlay group 3): transforms the 8 corners of an AABB (min in vf16, max in vf23) by local->clip (vf28-31),
  CLIP + FCOR; visible unless all corners are outside one plane. No angle/cone test.
- local->clip is always built as `0x57A0C0 = view 0x57A600 x clip 0x57A9F0` (vcallms 0x728), then `0x57A000 = 0x57A0C0 x 0x579F80`.
- Users of the 0xCB0 test: **terrain** `0x1da008` (called per sub-block by the chunk loop `0x1da148`, 8 sub-blocks of 0x20 bytes, bbox at
  +0x00..+0x14), **objects** `0x1b90b0` (bbox at obj+0x30/+0x40), `0x1ce340` (22 callers 0x19f650..0x1af910), `0x1ce268`, `0x129eb0`.
  -> Terrain and object culling share one frustum (same 0x57A600 and 0x57A9F0) (O).
- Extra bounds: terrain chunk loop rejects a chunk when |dx| or |dz| (int, camera-relative) >= 0x3E80000 (G: reading of 0x1da1a8-0x1da1d8).
  Far = 2000.0 in the clip matrix; ~90 draw functions also read 0x2834A0 (G: per-model distance or fog). Not traced.
- VU1 also clips with 0x57A000/0x57AA30 (I, from 0x1d9e58 uploads; VU1 code not read).

## 4. What to hook (I)
- Head rotation: post-multiply 0x57A600 just before `0x1cdb48(0x579FC0, 0x57A600)` in 0x1b5560 (jal at 0x1b55b4) and 0x1b5688 (jal at
  0x1b56f8). Every draw/cull rebuilds view x clip from 0x57A600, so rendering and culling follow. Rotation helpers: 0x1cd828 rotZ,
  0x1cd860 rotX, 0x1cd898 rotY (G: axis names from the ZXY order of VU0 entry 0x9D0 -> 0x838/0x878/0x8C0).
- Wider culling: patch the clip matrix only (0x26C300/0x26C304, or write 0x57A9F0 [0] and [5] after 0x1b58f8), keep 0x57A970/0x57AA30.
  Note the "0x26C300 alone" case would change clip but not screen: that is exactly a culling margin. In the native port, write our own clip.

## 5. PCSX2 test patch (UNTESTED)
`build\camera\SLUS-20134_CD213E68_camyaw_TEST.pnach`: 9-word cave in the zero padding 0x225750-0x225770 (between .text end 0x22574C and
.vutext 0x225780, inside the loaded segment, no xrefs) that calls rotY(0.5 rad) on 0x57A600 and then jumps to 0x1cdb48; both
`jal 0x1cdb48` (0x0C0736D2 at 0x1B55B4 and 0x1B56F8) become `jal 0x225750` (0x0C0895D4). Expected: the view is turned ~29 deg sideways in all
camera modes and terrain/objects are culled to the turned view (no empty wedge).

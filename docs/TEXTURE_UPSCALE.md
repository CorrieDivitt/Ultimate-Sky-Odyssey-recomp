# Better textures: inventory, identity, upscalers, storage (2026-12-15)

O = observed, I = inferred, G = guess. No game run was needed: disc files, `build\farland\farland.bin` and one existing texture dump of a replay (202 textures).
Scripts: `build\inv_tex\scripts\`. Downloads: `build\inv_tex\dl\`. Contact sheet (contains game art, never publish): `build\inv_tex\out\contact_sheet.png`.

## Verdict
**Workable: build a 4x texture pack on the player's PC from their own disc, look replacements up by the existing content hash, keep the original when there is no match.**
Start with land (1,699 textures) and objects (135). Upscaler: PBRify V4 (CC0, made for 2000s game textures) looked best on land. Plane skins, sky / map and partly filled HUD textures need
another route (below). Not proven yet: the look in the headset, and a small inference program that can be shipped for PBRify.

## 1. Inventory
| set | source | count and sizes | alpha | offline? |
|---|---|---|---|---|
| land | `SO.MPD` chunks, T8 / T4 + palette | 1,699 distinct, 38.3 M texels; 1,044 at 128x128, 537 at 128x256, 41 at 256x256, rest small (O) | all opaque except one 2x1 (O) | yes, `build_farland.py` already does it (O) |
| objects, trees, sea, effects | `EDAT\IMAGE.AIM` | 144 non-empty entries with an image or palette: 135 decode, 9 do not (1, 2, 4, 7, 8, 65, 292, 301, 303); 6.4 M texels; 32x32 to 512x512 (O) | 77 opaque, 7 cut-out, 51 graded (O) | yes for 135 |
| effects / particles (name: G) | `EFCIMAGE.CXG` | 123 index images, 16x16 to 128x128 (O) | mostly in alpha | packets found; 12 matched the dump (O) |
| gauges | `GAGE.AIM` | 92 index images, 32 to 128 px; duplicates (O) | graded | yes; 4 matched (O) |
| plane base skins (I) | `IMAGEJ.AIM` | 11 of 512x256 T8 (O) | | yes |
| plane paint layers (I) | `IMAGEJ2.AIM` | exactly 77 raw RGBA 512x256 pictures, 58 distinct: grey panel lines, dirt (O) | graded | yes, raw |
| menus, system text, logo | `MENU0/1`, `SYSIME`, `PT_ED`, `LOGO` `.AIM` | up to 640x480, T4 / T8 (O) | mixed | packets found |
| pictures, briefings | `PIC16`, `PIC256`, `PICITEM`, `PICSUM`, `BRIEFING` `.DAT` | 53 + 130 full-screen 640x448, 34 of 256x256, 78 of 96x67, 135 briefing images (O) | | packets found |

`SPACE.DAT` is all zeros (DISC_INVENTORY). Sky / cloud textures were not identified by file.
Tiling: opposite edges match closely (edge step < 1.6 x mean texel step) on 1,485 of 1,697 land textures in u and 963 in v (O). The wrap / clamp flag per draw group is in `farland.bin`.

Run-time dump, 202 textures: **85 equal a land texture and 27 an `IMAGE.AIM` texture texel for texel** (O; alpha-0 colours ignored for the second). Of the other 90:
26 have the same index picture as a whole packet in the effect, gauge, menu, system or skin files (palette not compared; small simple images can match by chance), 3 menu textures hold a packet in part,
and the other 61 have no reliable match (many are the cases in section 2).

## 2. Identity
- O: the key is a content hash: size + `hash64` of the decoded RGBA (`gs.cpp:1474-1477`, inside `snapshot()`, `:1426`). The texture is handed over once per hash (`gs.cpp:1485`), received in `vr_bridge.cpp:1990`,
  looked up in `tex_` (`vr_render.cpp:1146`, stored `:1154`). The VRAM address is not in this hash (it is only in the inner cache key).
- O: a Python port of that hash reproduced 40 of 40 file names of the dump. So a pack builder can compute the run-time keys offline. This holds for a given hash function: freeze it, and store its version in the pack.
- O: the far land does NOT use this path: `farland.bin` textures are used by index. Near and far must get the same replacement, or the hand-over will show.
- Breaks lookup:
  - **Plane skins** (512x256): about 7 detailed skins in the dump match no disc image, and 2 plain ones share one `IMAGEJ.AIM` index picture with different palettes (O). I: the game mixes `IMAGEJ2` layers and the player's colours at run time, so hashes are open-ended.
  - **A 512x512 map- or sky-like picture**: 28 variants in one replay; between variants sometimes only the palette changes, sometimes the indices too (O). What it is: not identified.
  - **Partly filled textures** (HUD atlas, menu text): the PS2 texture size is a power of two, so leftovers of older uploads around the image enter the hash (O in the pictures; I as the cause).
    They need a lookup by the uploaded payload or by the used rectangle.
- Not checked: palette changes of the land by mission or time of day (the land lighting is done per vertex, FAR / CHUNK docs, so none is expected, I).

## 3. Upscalers and licences (read at the source unless noted)
| tool / weights | licence | redistribute? |
|---|---|---|
| Real-ESRGAN code | BSD-3-Clause | yes |
| Real-ESRGAN weights (x4plus) | released in the same repository, **no separate statement**; training recipe names DF2K + OST picture sets, whose terms I did not check | unclear: let the player download from the official release |
| realesrgan-ncnn-vulkan (portable exe, 45 MB zip with models) | MIT badge on its page; ncnn BSD-3 | exe yes; models as above |
| **PBRify V4 (DAT2), SPAN v4, NormalV3** | **CC0** (LICENSE file and release text; author says trained on ambientCG / PolyHaven textures) | **yes** |
| spandrel (model loader) | MIT (architecture code keeps its own licences) | yes |
| UltraSharpV2, GameUp (same author) | CC BY-NC-SA | avoid |
| xBRZ | GPLv3 with named exceptions (from header copies) | only as a separate GPL program; made for pixel art, not tried |
| Lanczos + sharpening | our own code | yes |
| bc7enc_rdo (BC7 encoder) | MIT / public domain, bc7e Apache-2.0 | yes, not tried |

Measured on the RTX 4090 with 100 land textures (every 17th, 2.31 M texels, 16-texel border), scaled by texels to all land:
| | 100 textures | all land (I) | peak VRAM |
|---|---|---|---|
| PBRify V4, PyTorch | 30.9 s | about 8.5 min | 1.24 GB |
| PBRify SPAN v4, PyTorch | 1.1 s | about 20 s | 0.32 GB |
| Real-ESRGAN x4plus, ncnn Vulkan, with PNG files | 5.8 s | about 1.6 min | not measured |

CPU, 8 threads, one 128x128: V4 3.7 s (all land about 2.4 h), SPAN 0.1 s (about 4 min). Modest GPU (G, 5 to 10 times slower): V4 45 to 90 min, SPAN a few minutes.

## 4. Trial (4x; grass, rock, cliff, tree, plane skin, gauge, HUD buttons, font)
- **Look (my view of one sheet, the owner decides):** V4 gives convincing grass and rock; it also invents detail (light speckle on rock). Real-ESRGAN is smoother and blurs grass. SPAN is grainy. Lanczos only sharpens the blur.
  HUD: V4 damages small digits ("65" on the gauge), SPAN smears small text, Real-ESRGAN has the cleanest letters but changed a button symbol. For the HUD use Lanczos, or redraw it.
- **Colour:** mean shift: Real-ESRGAN up to -19.5 levels (rock), V4 at most 2.5, SPAN at most 5.1. Adding back the low-frequency difference brings the mean to within 0.6 for all (O). Always do this.
- **Seams:** edge step relative to the mean texel step, rock u / v: source 1.15 / 0.94; V4 without border 1.84 / 1.69, with 16 texels of wrapped border 0.97 / 0.96. Grass stays a little worse (1.56 / 1.63 against 1.14 / 1.13).
  Wrap only the axes that repeat: the cliff's v axis does not (source 1.72, V4 2.66 with wrapping).
- **Alpha:** upscale colour and alpha separately, after filling the colour of transparent texels from their neighbours. Tree coverage at the cut-out: 0.332 before, 0.330 to 0.332 after. No colour fringe seen on the sheet.
- **Mips:** tree coverage over 5 levels with plain box mips: source 0.332 to 0.312, V4 0.333 to 0.312. Contrast at the original's texel size falls: rock 36.7 to 32.0 (V4), 25.6 (Real-ESRGAN); grass 22.5 to 19.2 (V4).
  So distant land will look slightly softer unless the mips from the original size down are made from the original texture. That is easy and also keeps the far view unchanged: recommended.

## 5. Storage, loading, VRAM
Land only, with mips (arithmetic):
| | 2x | 4x |
|---|---|---|
| BC7 (1 byte / texel) | 204 MB | 816 MB |
| RGBA8 | 816 MB | 3.3 GB |

Objects add about 136 MB at 4x BC7. Today's RGBA8 land is 198 MB.
- Pack (proposal): one git-ignored file beside `farland.bin`: header with hash version, builder version and disc ID; a table hash -> size, format, mip offsets; also the land index -> entry; BC7 blocks with all mips. PS2 alpha stays 0..128.
- Renderer work (O from the code): `upload_texture` is RGBA8 only and makes mips by blits (`vr_render.cpp:876-885`), which BC7 cannot do. It does have a path for ready-made mips (`chain`). BC7 needs the format, block-size copies and the
  device feature. Game textures stop at a 3 GB cap (`:1147`) and would show white, so RGBA8 at 4x is not an option. UVs are normalised, so a larger image needs no mesh change (I).
- Load on a background thread and swap in when ready; the original shows until then. One off switch.
- Plane skins: upscale at run time, in the background, with a fast method (SPAN took about 10 ms per small texture on the 4090), and cache by hash. Not tried in the game.

Normal and detail maps:
- NormalV3 runs and gives plausible relief (last column of the sheet). The land has smooth normals and three live light directions, so the light side exists (CHUNK_DECODE). Missing: tangents (can be derived in the pixel shader), a second BC5
  texture (another 816 MB at 4x, or 204 MB at 2x) and shader work. The textures have light and shadow painted in, so relief lit from another side can look wrong. Realistic as a later, weak, optional effect.
- A small tiling detail texture close to the ground is cheaper: one fetch and almost no memory. Try it first. Not tried.

## Proposed order
1. Pack for land + objects at 4x with V4, BC7, own low mips, behind a switch; owner compares in the headset.
2. Make V4 shippable: convert to ONNX or ncnn and compare with this output. PyTorch is several GB. Fallbacks: SPAN, then Lanczos.
3. Plane skins at run time. 4. HUD by used rectangle. 5. Detail texture, then normal maps.

## Not checked
- Look in motion and in the headset; shimmer; anisotropy with 4x textures.
- **Edges between two different land textures** (grass to rock transitions): each is upscaled alone, so lines may show where they meet. Check this first in step 1.
- BC7 encoding time and quality; ONNX / ncnn conversion of PBRify; AMD and Intel GPUs. DirectML is in maintenance mode (its README points to Windows ML on Windows 11 24H2 and later).
- The terms of the picture sets behind Real-ESRGAN; whether PBRify's CC0 claim is complete beyond the author's word.

## Sources
- https://github.com/xinntao/Real-ESRGAN (LICENSE, docs/Training.md, release v0.2.5.0) ; https://github.com/xinntao/Real-ESRGAN-ncnn-vulkan ; https://github.com/Tencent/ncnn
- https://github.com/Kim2091/PBRify_Remix ; https://github.com/Kim2091/Kim2091-Models/releases/tag/4x-PBRify_UpscalerV4
- https://pypi.org/project/spandrel/ ; https://github.com/richgel999/bc7enc_rdo ; https://sourceforge.net/projects/xbrz/ ; https://github.com/microsoft/DirectML

SHA-256 of the downloads: ncnn zip `abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d`; V4 safetensors `a00fa50116895a9b766aeb012edad0a14d66f3afda65539efc0f6fc28c991ba2`;
SPAN v4 `d1f1fa1af7a5ab23fcf143e75aac4951e6c52d56bf77d9ccd4d004a4831d0461`; NormalV3 `b0a18270da765f02eaae3c228203bee0677fc28b2854a562515e4aae9c61223b`.

## Run the trial again
```powershell
Set-Location "F:\Sky Odyssey\build\inv_tex"
python scripts\match.py
python scripts\samples.py
python ..\..\tools\helper_run.py -- "F:\Sky Odyssey\build\inv_tex\dl\torch312\v\Scripts\python.exe" -I "F:\Sky Odyssey\build\inv_tex\scripts\up.py"
python ..\..\tools\helper_run.py -- "F:\Sky Odyssey\build\inv_tex\dl\torch312\v\Scripts\python.exe" -I "F:\Sky Odyssey\build\inv_tex\scripts\sheet.py"
```

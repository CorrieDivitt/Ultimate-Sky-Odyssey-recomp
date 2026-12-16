# Texture pack (offline half of the 4x texture upscale), 2026-12-16

Tools in `tools\texpack\` build a **texture pack** from the player's own disc data: land and object textures upscaled 4x, BC7, full mip chain, looked up by the renderer's texture key.
The pack, the work files and every picture live under `build\` (git-ignored; they are derived from the disc and show game art: never commit or publish them).
The renderer half (reading the pack, BC7 upload, background load, off switch) is a separate job: section 3 is written for it. Background and measurements of the models: `docs\TEXTURE_UPSCALE.md`.

## 1. Usage
Python: the venv of the trial, `build\inv_tex\dl\torch312\v` (Python 3.12, torch 2.11 + cu128, spandrel, numpy, scipy, pillow). It is called `$py` below. Models: `build\inv_tex\dl\pbrify\` (sha256 checked by the script).
Sources it reads: `build\farland\farland.bin`, `build\farland\farobj.bin` (made by `tools\farland`), `extracted\disc\EDAT\IMAGE.AIM`.

```powershell
Set-Location "F:\Sky Odyssey"
$py = "F:\Sky Odyssey\build\inv_tex\dl\torch312\v\Scripts\python.exe"
# 1. once: build the BC7 encoder DLL (needs git and an x86-64 g++); fetches bc7enc_rdo (MIT) into build\texpack_dl\
powershell -NoProfile -File tools\texpack\build_bc7.ps1
# 2. build the pack (about 25 min on an RTX 4090 when the PC is otherwise idle; resumable: run the same line again to continue)
python tools\helper_run.py -- $py -I tools\texpack\build_pack.py --model v4 --strength 0.7 --out "F:\Sky Odyssey\build\texpack\skyo_tex_v4_s70.pack"
# 3. check it and write the contact sheets
python tools\helper_run.py -- $py -I tools\texpack\verify_pack.py "F:\Sky Odyssey\build\texpack\skyo_tex_v4_s70.pack" --sources --run-dump "F:\Sky Odyssey\build\inv_flare\out\texd" --sheet "F:\Sky Odyssey\build\texpack\contact.png" --alpha-sheet "F:\Sky Odyssey\build\texpack\alpha.png"
```
`build_pack.py` options: `--model v4|span|lanczos` (V4 = PBRify V4 DAT2, SPAN = PBRify SPAN v4, lanczos = no AI: Lanczos plus a mild unsharp mask), `--strength 0..1`
(blend of the network result with a plain Lanczos 4x upscale; 1 = pure network; both are colour-corrected to the original first), `--only land|obj`, `--limit N`, `--bc7-uber 0..4`, `--bc7-partitions`, `--threads`, `--device cpu|cuda`, `--no-pack`.
Work files: `build\texpack\work\<pipeline>_<model>_s<strength>_u<uber>_p<partitions>\<key>.lv`; changing model, strength or BC7 settings starts a new folder.
GPU use is capped at 38 % of the card's memory (9.3 GB on 24 GB); measured peak 1.2 GB.
Other tools: `seam_test.py` (real terrain patches, seam metrics, comparison sheet), `bc7_quality.py` (PSNR and speed of BC7 settings), `patches.py` (the offline terrain renderer), `texlib.py` (readers, key, BC7, `Pack` reader class).

## 2. What the builder does to every texture
1. Source: land textures from `farland.bin` (1,699), every IMAGE.AIM entry the decoder reads (135 of 344) decoded raw (alpha-0 colours kept: they are part of the run-time key); the 45 far-object textures are checked against `farobj.bin`.
   Identical textures (same key) share one entry: 1,810 entries.
2. Repeating axes: an axis wraps when a draw group of the far land uses the texture with REPEAT on it, or (land and objects) when its opposite edges join as smoothly as neighbouring texels (ratio < 1.6).
   Wrapped axes are padded 16 texels by wrapping before the network, the others by replicating the edge. Textures with a side under 8 texels use Lanczos only.
3. Colour: transparent texels take the colour of their nearest opaque neighbour; network at fp32-safe bf16 (fp16 gives NaN on every input; a NaN result falls back to fp32, then to Lanczos); crop; low-frequency colour correction (4x box average = source texel, smoothed difference added back);
   blend with a plain Lanczos upscale by `strength`.
4. Alpha: upscaled separately (bicubic; cut-out masks that hold only 0 and 128 get a steepened edge so they stay crisp), colour untouched by it.
5. Mips: level 0 = 4x; level 1 = box filter of level 0; level 2 = the ORIGINAL texture; levels 3 and up = box mips of the original (colour weighted by alpha when the texture has alpha). The far view therefore stays exactly as it was.
6. BC7 with bc7enc_rdo (uber level 1, 32 partitions, linear weights), 8 threads.

## 3. Pack format, version 1 (little endian)
Header, 256 bytes: `0 "SKTP"`, `4 u32 format version (1)`, `8 u32 hash version (1)`, `12 u32 builder version`, `16 u32 n_aim`, `20 u32 n_entries`, `24 u32 n_keys`, `28 u32 n_land`, `32 u32 n_obj`,
`36 u64 off_keys`, `44 u64 off_entries`, `52 u64 off_land`, `60 u64 off_obj`, `68 u64 off_aim`, `76 u64 off_data`, `84 u64 file_size`, `96 32 bytes source sha256`, `128 32 bytes text "<model>/<pipeline>"`, `160 f32 strength`, `164 u32 upscale factor (4)`, rest zero.
- **Source hash**: sha256 over the records `<QHHBB` (key, width, height, wrap u, wrap v) of all entries sorted by key: it identifies the decoded source content (the same disc gives the same value).
  The renderer should refuse a pack whose hash version it does not know, and may compare the source hash with one it computes from the textures it has seen.
- **Key table** at `off_keys`: `n_keys` x 12 bytes `{u64 key, u32 entry}`, sorted ascending by key (unsigned). This is the lookup used by the near path.
- **Entry table** at `off_entries`: `n_entries` x 32 bytes `{u16 w0, h0 (original size), u16 w, h (4x size), u8 nmips, u8 flags, u16 0, u64 data offset (absolute), u64 data size, u32 crc32 of the data}`.
  flags: bit0 has alpha (not every texel 128), bit1 wrapped in u when upscaled, bit2 wrapped in v, bit3 cut-out alpha (only 0 and 128).
- **Index tables** `{u64 key, u32 entry}` x 12 bytes; entry `0xFFFFFFFF` = no texture (key 0): `land` at `off_land` (index = texture index of `farland.bin`, the far land), `obj` at `off_obj` (index = texture table index of `farobj.bin`, far objects),
  `aim` at `off_aim` (index = IMAGE.AIM entry number 0..343, 135 present). The far path looks up by index, the near path by key: both give the same entry for the same texture.
- **Data**: per entry the mip levels one after the other, level `l` has size `max(1, w >> l) x max(1, h >> l)` (w, h = the 4x size), `nmips = log2(max(w, h)) + 1`, so the last level is 1x1. Each level is BC7 blocks, 16 bytes per 4x4 block,
  rows of `ceil(width / 4)` blocks, `ceil(width/4) * ceil(height/4) * 16` bytes (a 1x1 or 2x2 level is one block). Entries start 16-byte aligned. Level 2 is the original size (w0, h0).
  Vulkan: `VK_FORMAT_BC7_UNORM_BLOCK`, upload every level from the file (no blit-made mips); the same sampler as for the RGBA8 original, no sRGB conversion (the pixels are the PS2 texel colours as the RGBA8 path holds them).
- **Pixels**: RGB as the original. **Alpha = round(PS2 alpha * 255 / 128)**: 128 becomes 255 (the RGBA8 path keeps 0..128, so scale the same way as it does when sampling: a pack texel of 255 is the same as an original 128).
- **The key (hash version 1)**: `mix(fnv(fnv(1469598103934665603, u32 w), u32 h), hash64(RGBA bytes, w*h*4))` over the texture exactly as `gs.cpp snapshot()` hands it to the renderer in shadow mode (alpha 0..128, alpha-0 colours as decoded);
  the reference implementation is `skyo_key` in `tools\texpack\bc7wrap.cpp`, checked against all 202 file names of a recorded run.
- UVs are normalised, so no mesh change. Keep the original until the pack texture has loaded, and keep the original when a key is not in the pack.

## 4. Licences
| part | licence |
|---|---|
| PBRify V4 and SPAN v4 weights | CC0 (author's LICENSE file, release text) |
| spandrel (loader) | MIT |
| bc7enc_rdo, commit `b9438627eef73a1157e84201b6fa6eb2ffd6d9f0`, https://github.com/richgel999/bc7enc_rdo (downloaded with git into `build\texpack_dl\`) | MIT or public domain, author's choice; only `bc7enc.cpp` and `bc7decomp.cpp` are used (not `bc7e.ispc`, which is Apache-2.0, nor LodePNG, nor the `ispc.exe` binary in that repository) |
| torch, numpy, scipy, pillow | BSD-3 / BSD / BSD / HPND |
| `tools\texpack\*` | own code |
| the pack and its pictures | derived from the owner's disc: not redistributable, never commit |

## 5. Results (this machine: RTX 4090, 16 threads, other helpers running)
**Seams between different land textures** (`seam_test.py`, 6 real terrain patches picked where two very different textures meet, each rendered from the real triangles of `farland.bin` with the group's wrap mode, trilinear; 30 m wide near the ground, 400 m wide at flying height):
mean |colour step| between neighbouring pixels across a texture-to-texture boundary and across a restart of the same texture, divided by the step inside textures, upscaled render divided by the same ratio of the original render ("excess"; 1.0 = no added seam):
near the ground V4 strength 0.7: boundary 0.55 (max 0.69), restart 0.57 (max 0.64); strength 1.0: 0.45 / 0.48; plain Lanczos 4x: 0.90 / 1.0; at flying height all 0.97 to 1.01 (max 1.006 at 0.7).
Values below 1 mean the added detail raises the step inside textures more than the step at the joins. Detail at the border of non-repeating axes (200 random land textures, V4 minus Lanczos, outer 8 texels of the 4x image against the interior): median 0.87, 90th percentile 1.10 (88 axes);
repeating axes 1.00 / 1.15 (312 axes); a few outliers (max 2.3 and 4.8). By eye (`build\texpack\strengths\patch*_near.png`) the joins look like the original's. **No seam fix was needed, so none was built** (an edge fade would be the next step if the headset shows lines).
Not covered: lighting (the renderer lights per vertex; the patches are unlit albedo x vertex colour), oblique views, motion.

**BC7** (`bc7_quality.py`, 24 land textures + 6 alpha textures, V4 level 0, 14 M texels): uber 0 / 0 partitions 43.6 dB RGB (land); uber 1 / 32 partitions **44.6 dB**, alpha 54 dB, 7 M texels per second with 8 threads; uber 2 to 3 / 64: 44.8 dB, 5 M texels per second. Minimum single texture 40.9 dB.
Eye check (`build\texpack\bc7q\bc7_crops.png`, source | 3 settings, 3x zoom on grass, forest, rock): no visible difference. Chosen: uber 1, 32 partitions.

**Build** (V4, strength 0.7, whole pack, run while other helpers kept the PC busy): 1,810 entries, 43.7 M source texels, 19 min total (network and prep 18.4 min, BC7 5.9 min overlapped on the CPU), peak VRAM allocated 3.98 GB, pack 933 MB.
Verified by `verify_pack.py`: 0 problems; all 1,699 land keys recomputed from `farland.bin` equal the table; every entry's crc32 matches and levels 0 and 2 decode; **112 of the 202 textures of a recorded run are answered by the pack** (the same 112 that equal a land or object texture, see `TEXTURE_UPSCALE.md` section 1).
Alpha: coverage (alpha >= 128) original against 4x for 8 cut-out and graded entries within 0.001 to 0.005; `build\texpack\alpha.png`.

Pictures (game art, local only): `build\texpack\strengths\compare_sheet.png` (rows = 6 real terrain patches; left five columns near the ground: original, plain Lanczos 4x, V4 at 0.4, 0.7, 1.0; right five columns the same at flying height),
`build\texpack\contact.png` (96 entries of the pack), `build\texpack\alpha.png`, `build\texpack\bc7q\bc7_crops.png`, `build\texpack\strengths\metrics.json` and `patch*_near.png` / `patch*_high.png`.
Strength choice (my view; the owner decides): 1.0 gives the sharpest but most contrasty, "cracked" rock and grass; 0.4 is hardly better than plain Lanczos; **0.7** keeps the original's look with real added detail, so it is the pack built. Build other strengths with `--strength`.
At flying height there is no difference at all by design (levels 2 and up are the original).

## 6. Not checked
Anything in the renderer or headset (BC7 upload, load time, VRAM at run time with 933 MB, shimmer, anisotropy); lit and oblique views; plane skins, HUD, effects, sky (not in this pack); a V4 inference build that can be shipped (the builder needs the PyTorch venv);
AMD / Intel GPUs; the pack's mip level 1 and the wrap decision of object textures were judged only by the numbers above; CPU-only build time (`--device cpu`, V4 about 2.4 h by the trial's estimate, SPAN about 4 min, `--model lanczos` seconds).

## 7. HUD and menu pack (2026-12-16)
Owner's choice: "option 3" of the HUD art sheet = 4xTextureDAT2 with the original's colours put back (`docs\HUD_UPSCALE.md`). Tools (own code): `hudsrc.py` (decodes the 146 textures of GAGE, SYSIME, PT_ED, MENU0, MENU1 `.AIM`, the same 146 as HUD_UPSCALE.md),
`hud_upscale.py` (the method of the sheet: network on the bled colour, `tone()` colour fix, alpha apart + `edge()`; it reproduces the sheet's option 2 and 3 pixel for pixel, checked on 5 textures), `hud_pack.py` (builder), `hud_keys.py` (key check), `hud_sheets.py` (sheets, mock-up), `verify_pack.py --hud`.
**Pack format: version 1 unchanged.** Differences in use only: model text `hud/<model>_h1`, builder version 101, `strength` 0, `land` / `obj` tables empty, the `aim` table holds the 146 sources in decode order (index = line in `<pack>.names.txt`, a plain text list of name, key, size), sizes need not be powers of two
(mip level `l` has size `max(1, (4w) >> l)`; level 2 is the original size, level 1 a box mean of level 0, levels 3 and up box means of the original with colour weighted by alpha; the unbled original colours are kept at level 2 and up).

```powershell
Set-Location "F:\Sky Odyssey"
$py = "F:\Sky Odyssey\build\inv_tex\dl\torch312\v\Scripts\python.exe"
# one pack per model (about 5 min on the RTX 4090; resumable; weights are read from build\inv_hud\dl, sha256 checked)
python tools\helper_run.py -- $py -I tools\texpack\hud_pack.py --model o3 --out "F:\Sky Odyssey\build\texpack\skyo_hud_o3.pack"
python tools\helper_run.py -- $py -I tools\texpack\hud_pack.py --model o2 --out "F:\Sky Odyssey\build\texpack\skyo_hud_o2.pack"
& $py -I tools\texpack\verify_pack.py "F:\Sky Odyssey\build\texpack\skyo_hud_o3.pack" --hud
& $py -I tools\texpack\hud_sheets.py --o2 build\texpack\skyo_hud_o2.pack --o3 build\texpack\skyo_hud_o3.pack --out build\texpack\hud_sheets --mock
& $py -I tools\texpack\hud_keys.py --tex-dump "F:\Sky Odyssey\build\texpack\rundump\r1"
```
`--model o1|o2|o3|plain` is the setting (o1 = the two measured dials GAGE:703b0 and GAGE:163b0 redrawn from shapes and Arimo Bold (OFL, `build\inv_hud\dl\font`), everything else o2; checked to run, no pack built); `--weights DIR`, `--photos land|same`, `--plain FILE`, `--joins FILE`.
Photographs and maps (13: nine PT_ED stage strips, the title photograph MENU0:2e820, the old map MENU0:e9c60, the weather sky MENU1:3a0, the island map MENU1:248460) use the land method (PBRify V4, CC0, strength 0.7, edge padding) in every HUD pack.
Result: 146 entries, 146.7 MB per pack (BC7 uber 2, 64 partitions), 6.87 M source texels, build 316 s (o3) / 143 s (o2). `verify_pack.py --hud`: 0 problems; 146 keys recomputed from the disc equal the table; worst BC7 colour error of the original-size level 5.9 of 255 (a 32x32 icon); worst colour drift of the 4x level reduced against the source 14.4 (a 32x32 icon with thin lines; most are under 8).

**Licence of the weights (read this before any release).** The tool neither ships nor bundles any weights: it only reads files the owner downloaded (`build\inv_hud\dl`, sha256 in `HUD_UPSCALE.md`). 4xTextureDAT2_otf is labelled CC BY 4.0 by its author, but it was trained on textures of a commercial game, so that label is doubtful: **a public release must not include
a pack made with o3, nor the weights, nor a download link the project owns.** The clean fallback is **o2** (Real-ESRGAN x4plus-anime: BSD-3-Clause code, no separate statement for the weights, so the player downloads them from the official release himself), or `plain` (own bicubic code, no weights). Photographs use PBRify V4 (CC0).
A pack is derived from the owner's disc and is never published in either case.

**Textures that look worse than the original and get the plain enlargement** (`hud_plain.txt`, from the contact sheets `build\texpack\hud_sheets\sheet_00..25.png`, one row per texture: original smooth | o2 | o3):
GAGE:14e30 (o3, o1: the blue dashes of the throttle bar break into dotted fragments), MENU1:47220 (weather icon cloud turns into a rock), MENU1:47b60 (o3: umbrella canopy scribbled), MENU1:293360 (32x32 cloud noise gets invented white veins). Seen and kept, with remarks: SYSIME:24fb0 ("NOW LOADING" paper) o2 draws extra scratch lines, o3 is nearer the original;
the 9 PT_ED strips and the photographs gain grain and fine rock detail from V4 (invented, but it is the land look the owner chose); the unreadable small print on the dials stays unreadable in both (as before). 21 of the 26 sheets were looked at in full (00 to 14, 16, 17, 19, 22, 24, 25); sheets 15, 18, 20, 21, 23 (menu text and weather drawings of the same kinds) were only seen as part of the numbers (drift list), not by eye.
Mock-up of the HUD of one recorded gameplay field at 3440x1440 (sprites of key-matched textures only): `hud_sheets\mock_orig.png`, `mock_o2.png`, `mock_o3.png`.

**Strips that belong together.** `hud_pack.py` can show a texture the real 16 neighbouring texels of a strip that continues in another texture (`hud_joins.txt`, `hud_upscale.with_context`). Test on real textures cut in two halves (SYSIME:1ac30, SYSIME:4beb0, GAGE:703b0): the join step of the two upscaled halves with the real neighbour equals that of the whole texture (dial: 7.18 against 7.17; without the neighbour 10.6).
No real join was needed: a search for pairs whose edges continue found none; all sliced texts and banners lie inside one texture, which the network sees whole. HUD draws never repeat (no wrap; UVs stay inside 0..1 in the recorded draws), so every axis is a clamp axis and no texture is wrapped.

### Run-time keys (the renderer half)
Data: 37 recorded SKYO_TAP dump folders (3.75 M textured prims, 189 textures, `hud_keys.py`) and one texture dump of a full recorded run (`run_flat2.sh`, exe `native-skyo_flat2`, a copy of `run_2026-12-15_19-03-12`, `SKYO_VR_TEX_DUMP`, 30000 frames, 381 more textures of up to 512x512; no draw counts, 1024-wide textures are not dumped).
- **Rule (observed on all 50 sources that were seen, 31 by key, 19 by crop):** the game's texture is the whole power-of-two window (TW x TH) at the TBP the image was uploaded to. A source whose two sides are powers of two (69 of the 146) is exactly the texture: **the key hits**.
  A source with another size (77 of the 146: 296x108, 640x295, 256x217, 560x200, ...) lies in the top-left corner of a larger texture (512x128, 1024x512, ...); the rest of that texture is whatever else the GS memory holds there, so **the key misses**.
- **Hits by key:** 13 textures, **136,992 draws (96.7 % of the draws of matched textures)**: gauge pieces, SYSIME digits / compass ring / altitude tape / NOW LOADING / icons, 8 more by the texture dump. All in gameplay and loading screens.
- **Misses (crop):** 16 textures with draws (3.3 %, **4,684 draws**; 71 texture variants in the texture dump, 19 sources): the menu screens (MENU0 title logos, button lists, SYSIME:103b0 and 3bfb0 pop-ups). One source appears in up to 15 different game textures (MENU0:74d60), because the leftovers around it differ.
  In all 71 the key of the top-left w0 x h0 corner equals the source key (checked), clamp mode is region clamp (WMS = WMT = 2) with the used rectangle in the CLAMP register.
- **Not sources of this pack (35,019 draws of 49 textures through GIF path 2 / 3, never in the 146):** boot logos (Activision, Future Creates, copyright text), the 1024x1024 T4 font atlas (the text of messages; its top part holds the font, the rest is garbage), 1024x256 24-bit frame copies, the 512x512 cloud / sea picture, "Training mode" pages: they have no entry and are drawn as they are
  (they need their own source files: LOGO.AIM, the font file, the PIC files; not done). Textures drawn through path 1 are 3D (land, objects, effects), covered by `skyo_tex_*.pack` or not at all.
- Not yet seen at all in any dump: 96 of the 146 sources (menu screens, other planes' dials); the rule above predicts them.

**The lookup the renderer needs.** Keep the exact-key lookup, then add a second try for every texture that misses and is larger than a pack entry: for each distinct pack size (w0, h0) with w0 <= w, h0 <= h and ceil_pow2(w0) = w and ceil_pow2(h0) = h (about 25 sizes, from the entry table), compute `skyo_key(w0, h0, top-left crop)` and look it up (a hit means: this texture is that entry, in its top-left corner).
Cost: one hash of a crop per new texture (once per texture, the renderer already hashes the whole texture). Then draw with the pack texture and **scale the UVs by (w / w0, h / h0)** (the pack texture holds only the w0 x h0 image, normalised UVs of the game refer to the whole window); the clamp region stays inside the image. The mip levels need no change (level 2 is the original size).
Alternatives (by source address, palette and rectangle) are not needed for these 146: no palette variant was found (0 textures with the same index picture and another palette), and the sub-rectangle is always at (0, 0). If a later run finds one, add a CLUT-independent key (hash of the index picture) as a third try.

### Not checked (HUD pack)
The look in the game, in motion, in the flat window or the headset (the HUD is first drawn into a 1280x896 picture in VR, so the 4x detail may not show; see HUD_UPSCALE.md); BC7 upload of non-multiple-of-4 mips in the renderer; the UV rescale of cropped textures in the renderer;
that the needle still points at the redrawn ticks (model o1 only; o1 was run on three textures, no pack built); texture variants of screens no dump visited (96 sources unseen); alpha-0 colour handling when a draw ignores alpha (TCC = 0): levels 0 and 1 use bled colours; the 5 sheets named above; the weather screen at its real size; textures of the 1024-wide kind were not in the texture dump (only in the TAP dumps).

## 8. The renderer half (game `skyo_tex`, 2026-12-16)

Code: `src/vr/vr_texpack.h` (header only; the runtime's CMake lists only three source files), hooks in `vr_render.cpp` and one line in `vr_flat_render.inc`. Build and run: `tools\build_skyo_flat.sh` with `SKYO_FLAT_GAME=skyo_tex`, `tools\play_skyo_flat.ps1 <run> -Build skyo_tex`. Packs are on only in `skyo_tex`; other games and the VR build do nothing unless a switch names a pack.

### Switches (all default as stated, all logged at start in `[skyo-tex] settings:`)
- `SKYO_VR_TEXPACK=<file>|0` land and objects pack (`skyo_tex_v4_s70.pack`); `SKYO_VR_TEXPACK_HUD=<file>|0` HUD pack (`skyo_hud_o3.pack`). Default in `skyo_tex`: `<texpack folder next to the far-land file>\...`. A missing, old (format or hash version), truncated, garbage or damaged-entry pack gives a `[skyo-tex] ... UNUSABLE: <why>` / `CRC32 mismatch` line and the original textures; the game always starts.
- **F10 toggles all packs** (`SKYO_VR_TEXPACK_KEY=<virtual-key>`, 0 = no key; `SKYO_VR_TEXPACK_START=0` starts off). F10 is not used by the runtime (F1, F2, F5, F8, F9, F11 are) or by our own keys. Read with `GetAsyncKeyState`, so it works without window focus. Each toggle logs `[skyo-tex] TOGGLE (key|test script) at field N: packs now ON/OFF`. Both texture sets stay loaded; switching back is instant. Risk, not tested with a real key: in a plain SDL window F10 may open the Windows menu mode; set another key then.
- `SKYO_VR_TEXPACK_MB` (3072) video memory for pack textures; `SKYO_VR_TEXPACK_FRAME_MB` (8) upload per frame; `_CRC=0` skips the per-entry CRC32; `_LOG_S` (5) log period; `_VERIFY=N`, `_SCRIPT="field:t,..."`, `_REPORT=<file>` are test tools. Test only: `_TEST_READ_DELAY_MS=N` (the loader sleeps N ms before every file read), `_TEST_CORRUPT_SLOT=<slot>` (flips a byte of that entry after reading).

### Design
- **Threads.** One loader thread (below-normal priority) reads, CRC-checks and queues entries; the render thread only copies ready entries into the staging buffer (at most 8 MB per frame) and records the copy into the frame's own command buffer. The loader's file reads take only the pack file's own mutex, which the render thread never takes after start (open and tables, 1.2 ms for the 890 MB pack); the queue mutex is never held across a read. A texture that is not ready is drawn with the original, then switches. Nothing waits for a load.
- **Lookup.** Near textures: exact key first (binary search of 1810 keys; the runtime already hashes each new texture once, the pack does not hash it again), then, for a miss that has pack sizes of its window (about 25 sizes), the crop lookup of section 7: only the top-left rectangle is copied to the loader thread, which hashes each candidate crop (0.2 ms per job, 152 jobs and 130 MB in a whole mission, 8 ms on the loader, 89 MB copied by the render thread in total). Results, including misses, are memoised per texture. Far land: by index from `farland.bin` (size and key checked at the first use, one hash per far texture; loaded when first drawn); far objects: by index, size and the `.aim` table cross-checked, preloaded. Because both far and near use the same BC7 image per entry, the hand-over from far to near shows no change.
- **Video memory.** Images are pooled by size; budget `SKYO_VR_TEXPACK_MB`, over it the least recently drawn entries (not used for 90 frames) are evicted and later reloaded from disk. Whole mission at the default budget: 379 entries, 257 MB resident (all of the land and objects the mission draws; the whole land pack is 890 MB).
- **Shaders** (`world.frag`, `world.vert`, `far.frag`, `vr_shaders_spv.h` regenerated with `build_shaders.py`): pack alpha is stored as round(PS2 alpha x 255 / 128), so the shader scales it by 128/255 before the game's alpha test and blend (flag bit 23 of the world push constant; `tint.g` in the far shader). The crop lookup passes the UV scale in `p.z/p.w`. Samplers, wrap modes, anisotropy are those of the original draw.
- **HUD.** The HUD pass is drawn at 2x (2560x1792 panel); the pack textures replace the game's by exact key (13 textures, 96.7 % of the gameplay draws). Crop hits are menu textures only. **Menus, the pause screen, title and loading screens are drawn by the runtime's own renderer: the crop-type entries (MENU0, MENU1, the SYSIME pop-ups, the non-power-of-two sources used there) have no effect, as have all pack entries that are not drawn in 3D flight.** Nothing visible for the 21 crop textures that were registered: none was drawn in flight, so the UV rescale of the crop lookup is NOT seen in a picture.

### Checks (final exe, RTX 4090, replay of recordings, other helpers were running on the machine)
- **Packs off = skyo_flat3**: byte-identical (0 of 4,953,600 pixels) at fields 7324, 7440, 7800 (recording C, 3440x1440, `SKYO_FLAT_SMOOTH=0`). VR path, switch off, field 8400: panel, panelA and eyes byte-identical to the earlier main output; packs on: eyes differ by at most 6/255, panel by the HUD pack.
- **Pictures** (`build\tex1\pics\`, not in git): land, rock, wood and HUD dials, digits, compass sharper; no seams, holes or colour shifts seen. Far land (by design) and the 1.8 % of draws of textures that are not in the pack (32x32 and 64x64 effects, 512x256 plane skins, sky) are unchanged.
- **Hit rates, whole mission (recording A, 18,900 frames):** near 323 textures: 152 exact + 31 crop in the pack (22.4 M draws, 95.9 %), 140 not in the pack (0.97 M draws, 4.1 %; 19 no candidate size, 121 a size fits but the hash is not in the pack: 32x32 / 64x64 / 16x16 effect sprites 0.8 M, 512x256 plane skins, 128x128 and 512x512 variants). Far land 1699 of 1699 and far objects 45 of 45 matched, 0 rejected. `VERIFY`: 323 textures re-hashed, 0 keys differ.
- **Sharp after take-off:** the first 2 s window that draws land uploads 160-170 entries (about 70 MB) and has 1000-1600 draws (0.3 %) still on the original; the next window has none.
- **Time (3440x1440, vsync off, no limiter, 9000 frames, alternating):** interval mean / p99 / longest in ms: A off 3.20 / 5.4 / 26.8, A on 2.91 / 4.5 / 7.2, B off 4.35 / 8.2 / 31.5, B on 5.28 / 11.3 / 43.8. The machine was shared with other helpers (the B pair is slower for both), so packs-on is not measurably different: the spread between two runs of the same setting is larger than the difference. Render-thread feed and upload cost: mean 0.06-0.11 ms per window, max 4 ms per frame. The earlier 956 ms frame (run `tm_on2`, another helper's heavy runs on the same disk) is not in the render path: that window shows feed+mesh upload max 0.87 ms, record max 0.59 ms, fence wait 0, so the stall was outside the render path (most likely the game thread waiting for the loaded disk; main has since merged `nodiskwait` for that kind of freeze; not proven for this frame).
- **Shimmer, 4 consecutive pictures in flight** (recording A, GS fields 4452-4458, 1280x720, off above, on below: `pics\\shimmer_4.png`): the mean absolute change from picture to picture in the ground crop is 13.18 / 12.86 / 12.38 with packs off and 13.23 / 12.92 / 12.44 on (the aircraft and rain move); no extra flicker or crawling on the ground or the wooden building. 1280x720 is the size where the dump tool keeps consecutive pictures; not 3440x1440.
- **Slow disk, `_TEST_READ_DELAY_MS=500`:** 288 entries loaded in 144 s (500 ms each), 90 still queued at the end; the longest frame was 23.4 ms and the interval mean 4.25 ms (p99 8.0): no frame waited for the loader; 11.8 M draws used the original meanwhile.
- **Whole mission with validation layers** (`SKYO_FLAT_VALIDATE=1`, 41,340 presents): 0 validation messages. 17 scripted toggles (every 630 fields) logged. **Eviction:** `_MB=100`: 296 evictions, 148 reloads, resident held at 99.5 MB, picture continues; and with 100 MB over a longer run 635 evictions, 447 reloads. **Damaged entry that is drawn:** `_TEST_CORRUPT_SLOT=642` (a 128x128 land texture with 1.4 M draws): `CRC32 mismatch ... entry 642 (128x128): damaged data, kept the original texture`, 1 crc failure, the game kept running with the original. (The `_REPORT` file still lists such an entry as `exact`.)
- **Bad packs:** truncated (`file size 300000000 bytes, the header says 933241472`), format version 2, garbage (`magic is not SKTP`), missing: log line, originals, the run ends normally.

### The light dots on tree edges
At 8x in a very dark forest (`pics\z_trees2.png`) the pack picture has faint grey dots along some card edges that the original does not show. Entries 1753-1758 (128x128, almost opaque) carry a 2-texel white border (luma 250 against 80 inside) **in the original too** (pack level 2 equals the original; the same 2-texel border at level 2, 8 texels at level 0). So the builder did not add it: the pack is faithful, but at 4x the border is sampled sharper where a card's UV reaches 0 or 1. No pack change was made. If it ever shows on the screen, fix it in the renderer (clamp UVs half a texel inside) rather than in the pack.

### HUD scale
`SKYO_VR_HUD_PANEL_SCALE` 3 and 4 at 3440x1440 (`pics\hs_dial.png`, `hs_digits.png`): no visible gain over 2. Cost at 4: panel 5120x3584. Default stays 2.

### Not checked
A real keyboard press of F10 in a visible window; a headset; AMD or Intel GPUs; missions other than the two recordings; the UV rescale of the crop lookup in a picture; VR live toggle (the key is read in `feed()`, the same code, not run in VR); eye-pass GPU time on the pack-on VR run (0.65 ms on against 0.67 ms off, offscreen replay, 1 frame dumped).

## 9. VR build `skyo_next4` (2026-12-16)
`skyo_next4` = skyo_next3 flags + `SKYO_TEX_BUILD` (branch `vr4`; `tools\build_skyo_vr.sh`, now also usable from a worktree: it takes the runtime clone and OpenXR from the main repo). Packs are ON by default; F10 toggles live; `SKYO_VR_TEXPACK=0` / `SKYO_VR_TEXPACK_HUD=0` switch one pack off, a missing pack = one `[skyo-tex] ... UNUSABLE ... Original textures are used` line. The pack folder is `<project>\build\texpack\`, found from `SKYO_VR_FARLAND_FILE` or (added for this build, the launcher sets none) from the exe's place.
Checks (offscreen replays, recordings in `build\recordings` copied, 1000x900 eyes unless stated, `build\vr4\`; pictures `build\vr4\pics\`):
- Packs off vs skyo_next3: eyes byte-identical at fields 4750 and 5000, panels byte-identical at every field with the same number. Eyes at 5750-7000 differ only in the water / sky band, by the same amount as two runs of skyo_next3 differ from each other (clock-driven), so not the packs.
- Packs on: pack textures on 99 % of the near draws (`draws pack 16.9 M / original 0.42 M` over the mission); land, runway, dial faces, throttle, HUD digits and compass use packs; the dash body and cockpit frame stay original (diff pictures `heat_eyes_5000.png`).
- Whole mission (18,720 fields, validation layer loaded, proven by the loader log): 0 messages; one frame over 28 ms (field 1068, 33 ms, thread CPU, menu loading). GPU whole-eye-pass mean at 3472x3472: skyo_next3 1.72 / 1.77 ms, skyo_next4 1.75 / 1.75 ms. Video memory (GPU total used, rise during the run): next3 2.84 GB, next4 3.09 GB (packs resident 250-260 MB).
- Not checked: headset, shimmer in motion, F10 in VR.

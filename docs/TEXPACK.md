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

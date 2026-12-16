# Tap texture capture in default GPU mode: upload shadow + content-keyed cache (2026-12-12)

Bar (recorded before the test, Skeptic 5): canyon frames 6800-7000, GPU mode (PS2_GS unset). PASS only if tap mean <= 4 ms and p95 <= 8 ms,
a locked 60 fps (vs tap off, same frames), and the re-render of field 6900 no worse than TAP_PROTOTYPE's (mean |d| <= ~3).

**Verdict: FAIL as written, on the re-render criterion only.** Cost: PASS by a wide margin. Picture: 41 of the 42 textures of fields 6898-6903
are byte-identical to the soft-GS prototype's; the 42nd is a texture read from the **frame buffer** (TBP 0x0 / 0x8C0, CT24, 1024x256), and an
upload shadow cannot hold it. That one texture makes the re-render mean |d| 63.2. OBSERVED unless marked GUESS.

## Step 0 (offline, PCSX2 flight dump `...20261212005033.gs.zst`, `tools\upload_repeat.py`, output `build\texcache\step0.txt`)
4 fields (+ a partial 5th): 406 host->local uploads per field (2483 KiB), 366 distinct payloads per field, 18 CLUT loads (5 distinct keys).
Repeated from the field before, same destination + same bytes: field 1 406/406, field 2 404/406 (2478/2483 KiB), field 3 406/406. CLUT keys 5/5 every field.
Most bytes go to one slot reused within a field (0x1A40, 512x256 T8, 4 different payloads per field), so a page "generation" counter would
change every field. The key therefore uses content ids per 256-byte block instead (below). Step 0 was favourable, so step 1 was built.

## Design (gs.cpp, `namespace skyo_shadow` + `skyo_tap::snapshot`; off unless `SKYO_TAP` and `SKYO_TAP_SHADOW` are set; acts only when the CPU rasteriser is off)
- At TRXDIR=0 the upload is opened; `feed_image` bytes (the same ones that go to `gpu::image_data`) are buffered; when complete: one fast 64-bit
  hash (4-lane multiply-rotate, own code), payload kept by hash (5.7 MB store after 7400 frames).
- Per 256-byte GS block: a block fully covered by a full-word upload (CT32/16/T8/T4, Z) gets id = hash(payload, destination, place in the upload)
  and a lazy writer (the bytes are copied into the CPU memory only when a texture that uses the block misses the cache). Partly covered blocks
  (and CT24/T8H/T4HL/T4HH) are written at once and their id chained. Local->local copies: materialise all, copy, fresh ids (2555 seen, all before flight).
- CLUT loads: the CPU fill into our own `g_clut`, then a hash of it (`g_clut_id`).
- Snapshot key = TEX0 (without CLD) + TEXA + CLUT id + w/h + ids of the texture's blocks; persistent cache; a one-entry memo skips the key when
  TEX0/TEXA/CLUT and the upload epoch are unchanged. Decode on a miss is the old per-pixel `read_pixel` loop (not optimised; misses are rare).
  Mip levels ignored (as before). No UV-extent decode.
- Stats: `[skyo-tap] shadow ...` line; 6th column of `SKYO_TAP_TIMES` = shadow ms (included in tap ms).

## Results (windowed, GPU, no input, attract demo, `--frames 7400`, one run at a time)
| frames 6800-7000 (201 fields) | tap off (`build\tapcost\shadow_off`) | tap + shadow (`build\tapcost\shadow_on`) |
|---|---|---|
| wall ms/frame mean / p95 / max | 16.686 / 16.73 / 16.74 | 16.685 / 16.73 / 16.74 |
| frames > 25 ms after frame 4000 | 0 | 0 |
| tap ms/field mean / p95 / max | - | **1.19 / 1.30 / 3.81** (of it shadow 0.63, texture 0.2) |
| decodes per field | - | 0.0-0.2 (max 23 in one field) |
Window thread 174-191 ms/s with the tap vs ~101 ms/s without (not saturated). EE cycles at frame 6906 = 33,981,650,916 (same as TAP_PROTOTYPE).

Re-render (`tools\tap_analyse.py render`, dump run `build\texcache\run6900`, frames 6898-6903, GPU + shadow):
- shadow data vs this run's `shown_6902`: **mean |d| 63.21**, median 50, p95 195 (FAIL). Picture: right geometry and textures, darkened towards the edges.
- Cause: 4 TRIFAN prims per field (attr 0x15D, ALPHA 0x44, vertex alpha 0 at the centre, 0x70 at the edges) sample the other display buffer
  (TEX0 0x2281288C0 / 0x228128000) = a full-screen radial blend of the previous frame. GPU-rendered; never uploaded.
- Diagnostic (scratch, not the bar): the same shadow data with only that texture swapped for the soft-GS prototype's: mean |d| 4.00. The prototype's
  own data vs the same GPU picture: also 4.00 (vs its soft picture: 2.55). So the 4.00 vs 2.55 gap is GPU vs soft picture, not the cache.

## Not checked / surprises
- Whether the frame-buffer blend exists outside the attract demo (the PCSX2 player-flight dump had no TBP equal to a frame buffer, GS_DUMP_ANALYSIS).
- The dump-mode GPU run panicked at shutdown (wgpu "Parent device is lost" after a 3077 ms present), after reaching its frame limit; the last
  prims file lost its tail. The measure-mode runs exited cleanly.
- Picture on screen not looked at during the timing runs.

## Commands (Git Bash)
```bash
python -I tools/upload_repeat.py "$HOME/Documents/PCSX2/snaps/Sky Odyssey_SLUS-20134_20261212005033.gs.zst"
cd "/f/Sky Odyssey/external/ps2-native-recomp/build/native-skyo_tap" && PATH="$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin:$PATH" ninja ps2run
cd "/f/Sky Odyssey/build/tapcost"
bash run.sh shadow_on 7400 SKYO_TAP=mem SKYO_TAP_NODUMP=1 SKYO_TAP_SHADOW=1 SKYO_TAP_STATS=100 "SKYO_TAP_TIMES=F:/Sky Odyssey/build/tapcost/shadow_on_fields.txt"
bash run.sh shadow_off 7400
python -I seg.py shadow_on/frames.txt shadow_on_fields.txt 100
# dump run for the re-render (then: python -I tools/tap_analyse.py render build/texcache/run6900 6900 build/texcache/render 0)
cd "/f/Sky Odyssey/external/ps2-native-recomp" && SKYO_TAP="F:/Sky Odyssey/build/texcache/run6900" SKYO_TAP_FRAMES=6898-6903 SKYO_TAP_SHADOW=1 timeout 600 \
  ./build/native-skyo_tap/ps2run.exe --disc games/skyo_tap/disc.iso --window --no-record --game-dir games/skyo_tap --memcard "F:/Sky Odyssey/build/texcache/run6900/card.ps2" --frames 6906
```

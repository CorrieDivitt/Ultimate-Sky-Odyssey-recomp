# SKYO_TAP cost per field, GPU build, PS2_GS=both, no file dump (2026-12-12)

Hypothesis (skeptic's kill threshold): "the tap costs <= ~8 ms per field once the PPM/file dump is removed".
**Verdict: REFUTED in the canyon flight scene** (frames 6800-7000: tap mean 12.1-15.8 ms/field, p95 15.9-16.3, max 22.3), confirmed only in the
lighter orbit scene (6200-6700: mean 3.8-4.4, p95 <= 4.5). Almost all of the tap's time is the texture snapshot (whole-texture decode + byte-wise
FNV hash); prim records cost ~0.2-0.3 ms/field, the camera read < 0.001 ms. Separately, **PS2_GS=both alone** (tap off) drops the game from
60 fps to 13-18 fps in flight and 26 fps on the title menu. OBSERVED unless marked GUESS.

## Build
`build\native-skyo_tap` reconfigured with wgpu + SDL2 (own runtime, `PS2_SHARED_RUNTIME=0`); `build\native-skyo` untouched.
The first port.sh call kept the old CMake cache (no GPU); deleting `.port-config` + `CMakeCache.txt` in `build\native-skyo_tap` forced the
reconfigure. Result: `ps2run.exe` 38.86 MB, `build.ninja` has `-DPS2_GPU`, `SDL2_DIR` = third_party/sdl2. Log `build\pnr\port_tap_gpu.log`.
```bash
# Git Bash
cd "/f/Sky Odyssey/external/ps2-native-recomp"
rm -f build/native-skyo_tap/.port-config build/native-skyo_tap/CMakeCache.txt
export PATH="$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin:$PATH" CXX=x86_64-w64-mingw32-clang++.exe PS2_SHARED_RUNTIME=0
bash scripts/port.sh skyo_tap games/skyo_tap/disc.iso --native-only --no-explore
```

## Patch (runtime/src/gs/gs.cpp, namespace skyo_tap; off unless the env vars are set; patch file regenerated)
- `SKYO_TAP_NODUMP=1` (with `SKYO_TAP` set to anything): measure mode. Every field (unless `SKYO_TAP_FRAMES`), the same 248-byte prim
  records go into a vector (cleared per field), textured prims call the same `snapshot()` (decoded textures kept in a map by content hash,
  flushed past 512 MB), and at each EE vblank the same RAM words as `ram_<f>.bin` are copied into a struct. No files, no PPM.
- `SKYO_TAP_STATS=<n>` (default 600): every n fields one `[skyo-tap] stats` line (tap ms/field mean/p95/max + worst frame, texture part,
  prims, decodes, texture store MB) and one `[skyo-tap] camera read` line (EE thread). `SKYO_TAP_TIMES=<file>`: one line per field
  (frame, tap ms, texture ms, prims, decodes).
- Timing = steady_clock around each `prim()` call (render/window thread) and around the `snapshot()` call; 2-3 clock reads per prim
  (GUESS: < 0.3 ms/field of the total at ~4800 prims).

## Method
Windowed runs (`--window --no-record --frames N`, fresh memory card, no input: boot, OP movie, title, attract demo), one at a time, with
`PS2_FRAME_LOG` (per-frame wall ms) and `PS2_PRESENT_LOG` (window-thread load per second). Helper: `build\tapcost\run.sh`; summariser
`build\tapcost\seg.py`. Outputs in `build\tapcost\<run>\` (stderr.txt, frames.txt, logs\). Prim counts per frame match across runs
(e.g. 6800-6900: 4770 / 4779 / 4779), so the same frames are the same scenes. Scene names from docs\TAP_PROTOTYPE.md (6420 orbit view
of the parked triplane, 6900 canyon) are INFERRED to hold here (same frame numbers, same prim counts as PNR headless; not looked at).

| Frames | Scene (prims/field) | A: GPU, tap off | B: both, tap off | C: both + tap | tap ms/field (C) mean / p95 / max | decodes/field |
|---|---|---|---|---|---|---|
| 0-1000 | boot logos (2) | 16.7 ms (60 fps) | 16.8 | 17.2 (28 frames > 25 ms per 500) | 3.6 / 6.7 / 12.3 | 1 |
| 1500-4000 | OP movie (172,800) | 16.7 | 16.7 | 22.8 (44 fps) | 5.75 / 6.0 / 7.4 | 0 |
| 4500-6000 | title/menu (11) | 16.7 | 38.4 (26 fps) | 52.9 (19 fps) | 14.1 / 14.8 / 27.9 | 4.7 |
| 6200-6700 | orbit (~3000) | 16.7 | 55.6-57.8 (17-18 fps) | 59.8-62.1 (16-17 fps) | 3.8-4.4 / 4.0-4.5 / 27.7 | 11-13 |
| 6800-6900 | canyon (4779) | 16.7 | 62.7 (16 fps) | 74.7 (13 fps) | 12.1 / 15.9 / 22.3 | 34.7 |
| 6900-7000 | canyon (4198) | 16.7 | 66.2 (15 fps) | 82.6 (12 fps) | 15.8 / 16.3 / 21.2 | 45.0 |

(Columns A-C = mean wall ms per emulated frame from PS2_FRAME_LOG.) Of the tap time in the canyon, texture = 11.9 / 15.5 ms, i.e. prims
~0.25 ms. Camera read at vblank: mean 0.0000 ms, max 0.0002 ms every 300 vblanks.
Window thread: A 92-102 ms/s rendering (~1.6 ms/field); B and C 999-1000 ms/s (saturated) from the title screen on.
Hitches: A max 26 ms (movie start), 0 frames > 25 ms from 4000 on; C single spikes 141-280 ms (frames ~5500-7000); B one 151 ms spike at
~6400 near three vu-live compiles.
Run-time compiles: B (first run to reach flight) 3 vu-live batches (2+3+1 VU1 programs, 1.3-1.8 s each, at +157-161 s); C and A loaded those 6
from `games\skyo_tap\vu1-live` and compiled nothing; ee-live: 0 translations in every run.

## Why the texture part is large (GUESS, not tested)
`snapshot()`'s cache key includes `g_vram_gen`, bumped on every TRXDIR write, and the cache is cleared each field, so every texture used after
an upload is decoded and hashed again (35-45 per canyon field; ~3.3 ms for the single movie/logo texture). A dirty-range key or a cheaper
hash would cut this; that is a design change, not measured here.

## Not checked
Picture on screen in any run (headless reading of logs only); tap cost in default GPU mode (snapshot needs the CPU VRAM copy = PS2_GS=both);
player-controlled flight / missions; whether the 2 runs that ended "window closed" (SDL_QUIT at frames 4981 and 6986) were closed by a person.

## Owner flight run (tap on, no dump, timing summary in the log)
Runs at ~13-19 fps in menus/flight because of PS2_GS=both (see table). The `[skyo-tap] stats` lines land in
`F:\Sky Odyssey\build\tapcost\owner\logs\ps2run_*.log`.
```powershell
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
New-Item -ItemType Directory -Force "F:\Sky Odyssey\build\tapcost\owner" | Out-Null
$env:PS2_GS = "both"; $env:SKYO_TAP = "mem"; $env:SKYO_TAP_NODUMP = "1"; $env:SKYO_TAP_STATS = "300"
$env:SKYO_TAP_TIMES = "F:\Sky Odyssey\build\tapcost\owner\fields.txt"; $env:PS2_FRAME_LOG = "F:\Sky Odyssey\build\tapcost\owner\frames.txt"
.\build\native-skyo_tap\ps2run.exe --disc games/skyo_tap/disc.iso --window --no-record --game-dir games/skyo_tap --memcard "F:\Sky Odyssey\build\tapcost\owner\card.ps2"
Remove-Item Env:PS2_GS, Env:SKYO_TAP, Env:SKYO_TAP_NODUMP, Env:SKYO_TAP_STATS, Env:SKYO_TAP_TIMES, Env:PS2_FRAME_LOG
```

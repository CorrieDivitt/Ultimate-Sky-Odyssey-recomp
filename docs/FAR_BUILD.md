# SKYO_FAR: run-time switchable far distance, test build skyo_vf (2026-12-13)

Built and replayed offline (run-3 pads, offscreen, field 9000, NO_FOG=1 in all). NOT run in the headset. Main build `native-skyo_vr` / `games\skyo_vr` / `native-skyo_vp` untouched.
Images: `docs\far_images\far_ABCD_9000.png` (left eye, A / B / C / D), flat shots `flat_?_9000.png`. Raw: `build\inv_far\out\{A,B,C,D,A2,C2}\` (stderr.txt, frames.txt, vu0\), script `build\inv_far\run_vf.sh`, `stats.py`.

## Findings first
- **The patches work and take effect (log proof).** Cave installed, `0x2834A0` reads 2000 (A) / 6000 (B, C) / 8000 (D); VU0 micro memory holds 6000 x2 and 7000 x1 only in C/D (in B it still holds 2000 x2, 3000 x1).
- **B (game far + chunk range only) is enough for the draw distance.** Drawn terrain-like prims reach w = 6000 in B (max bin 6050-6100) and C, 8000 in D (8050-8150); objects too (max 6100 / 8100). So the VU0 hard-coded 2000.0 does NOT cap anything we can see: **the VU0 patch (C) is not needed.** B and C numbers are identical (same prims counts).
- **CORRECTION (2026-12-16, fault 24, `docs\OBJECT_POPIN.md` O7): the VU0 2000.0 DOES cap something visible.** It caps the game's SORTED (see-through) draw path: object nodes whose texture is AIM 325..335 (draw layers 0x45..0x4F; vines, some trees) go through VU0 0x338 / 0x460 and the sort tables 0x19C350 / 0x19C3B0, and every polygon whose nearest corner is 2000 m or more deep along the game camera's axis is dropped there (VU0 returns 3000, the table has 2400 slots). Terrain and all other object textures use the direct (unsorted) paths and are not capped, which is what the measurement above saw. So the VU0 patch (C) was not needed for terrain and opaque objects, but those see-through objects stop at 2000 m depth in B. Our far copy of them draws exactly the polygons the game drops (`SKYO_VR_FAROBJ_SORTCUT`).
- **C costs two VU0 misses**: C/D record 6 VU0 programs, A/B 4 (extra: `694125FD6D68CE9D_0338`, `71B5012CA16A6B33_0460`: the patched routines, now interpreter-run since the code key changed). Frame time with C was only 17.6 ms vs 16.7 (A) measured alone, so the interpreter cost is small here, but it buys nothing. Do not fold those in; use SKYO_FAR_VU0=0.
- **Cost of far (what the owner pays):** drawn prims/field 5355 shapes (A) -> 16327 (B/C, x3.0) -> 18955 (D, x3.5) at the field-9000 stretch (frames 6000-9000 mean). Mesh build 0.3-0.56 ms (A) -> 0.9-1.8 ms (B/C) -> 1.0-1.9 ms (D) per field. Frame wall time (offscreen, one run alone, 3000 frames 6000-9000): A 16.7 ms, C 17.6 ms. (Runs A-D at once: 16.7 / 20.8 / 21.0 / 22.1 ms, contaminated by running 4 together; only the alone figures count.) GPU cost in the headset not measured.
- **Where terrain ends (case D, far 8000):** big prims (longest edge >= 40 m, a guess for terrain) reach w up to ~8100 in every window sampled and p99 is 7200-8000: the loaded chunk grid did NOT cut it before the far limit in this replay (the flight path is over open sea / cliffs; the grid edge would be 4000-8000 m from the aircraft depending on position within its chunk, I). So the grid edge was not reached in D; whether it shows in other places (chunk border near the aircraft) is unchecked. The screenshot at 9000 (low over a cliff top, camera looking at the cliff) shows no visible edge in A-D: the picture does not show the far horizon, so it does not prove anything about the edge; the w statistics do.
- A, stock check: 99% of both classes < 2050 m (bins are 50 m), >2000 m only a sliver (vertex perspective), as expected.
- NO_FOG every 600 meshes: A forced 2.2-2.9 M prims per 600 fields, "left as sent" = 0 in every window of every run; K=0.03000. So nothing silently fails the K*Z check at far 2000-8000 (skeptic's concern: not seen).
- Big caveat: our far fog "NO_FOG" sets F=255 so far terrain is drawn with no fog; the horizon is then a hard line to the far plane / far limit. Sky layer unaffected.

## What was built
| Item | Where |
|---|---|
| `SKYO_FAR=<m>` (0/unset = stock, clamp 30000) and `SKYO_FAR_VU0=0/1` (default 1) | `src\vr\vr_bridge.cpp` `far_vblank()`; written every vblank into RAM only if SKYO_FAR>0 AND the cave is installed |
| game-side hooks (pnach, stock values written in so unset = stock behaviour) | `tools\pnr_patches\far_cave\SLUS-20134_CD213E68.pnach`: words 0x225744 (far base float, stock 2000.0) and 0x225748 (chunk range, stock 0x07D00000 = metres<<16); 0x1B1768/0x1B176C `lui at,0x22 ; lwc1 f1,0x5744(at)`; 0x1DA16C `lui t1,0x22`, 0x1DA174 `lw t1,0x5748(t1)` with the displaced `move fp,zero` placed on the nop at 0x1DA2BC (fp first read at 0x1DA318; no branch targets 0x1DA174 or 0x1DA2BC, whole-text scan) |
| VU0 words | host writes ELF-RAM words 0x22DA78 / 0x22DC40 = far, 0x22DCF0 = far + 1000 (before the mode-init upload; read back from micro memory: 6000 x2, 7000 x1) |
| host far plane | `vr_render.cpp` both sites: max(10000, 2 x SKYO_FAR) x world scale; log `[skyo-far] host far plane` |
| NO_FOG log | `vr_mesh.cpp`: every 600 meshes forced / left / K (the once-only line stays) |
| depth statistics | `vr_mesh.cpp`: every 600 meshes `[skyo-far] w stats`: prims/field, build ms, per class (small = objects?, big = terrain?) n, p99, max, count over 2000 m. Classes are a guess (edge >= 40 m). Always on (cheap), logs only |
| readback log | `vr_bridge.cpp`: at start (SKYO_FAR, FAR_VU0, cave YES/NO, with a warning if SKYO_FAR is set on a non-skyo_vf ELF) and every 600 fields (0x2834A0, RAM words, VU0 micro-memory counts) |
| clone | `memory.cpp`: `skyo_vu0_code_ptr()` (read-only); `tools\pnr_patches\skyo_trial_and_tap.patch` regenerated from the clone (`git diff`, backup `.bak_20261213_far`) |
| build | `tools\build_skyo_vr.sh` adds the far pnach when `SKYO_VR_GAME=skyo_vf` or `SKYO_FAR_PNACH=1` (backup `.bak_20261213_far`); backups of the edited src files `.bak_20261213_far` |
With SKYO_FAR unset the skyo_vf exe writes nothing; its ELF carries the cave with stock values (A: all words 2000 / 0x07D00000 / 3000, same as stock). Not compared byte-for-byte against skyo_vp pictures (not run).

## Going past the loaded 3x3 chunk grid (reading only, nothing implemented, U)
- Grid: 3x3 resident slots, 4000 m chunks; slot tables wanted 0x57AC80 / resident 0x585CC0, 12 bytes per row (3 words); the picker 0x1D9780 uses the aircraft position / 4000 (0xFA0); 0x1D9910 frees the actors of a slot (actor records 0x700 bytes, one pool 0x460040..+0xAF000 = ~400 actors for all slots) and the slot's terrain buffer is addressed `slot << 10` + 0x3C.... Making it 5x5 means: the slot loops (0x1D9370, 0x1D9780, 0x1D9910 constants 3, 0xC, 2), every table sized for 9 entries (wanted/resident/terrain buffers/actor pool, all static arrays in .bss next to other data, so enlarging needs a relocation of those arrays = a bigger patch, no free space), a per-slot terrain buffer of the same size x25/9, and how a slot is filled (disc read of SO.MPD / SPACE.DAT per chunk, or RAM copy) was NOT traced: that is the real cost (disc streaming time per chunk, hitching) and decides feasibility. Actors/objects share the same pool, so 5x5 can overflow it. Not recommended before the owner confirms the 3x3 edge is what they see.
- Cheaper than 5x5: check first (offline replay with the aircraft near a chunk edge) whether the edge is seen at 8000 at all.

## Owner headset run (SteamVR, test build skyo_vf; the owner can set several switches at once)
```powershell
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
$out = "F:\Sky Odyssey\build\vr_owner\run14"; New-Item -ItemType Directory -Force $out | Out-Null
$env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json"
$env:SKYO_FAR = "8000"; $env:SKYO_FAR_VU0 = "0"; $env:SKYO_VR_NO_FOG = "1"
Start-Process -Wait -FilePath ".\build\native-skyo_vf\ps2run.exe" -ArgumentList "games/skyo_vf/patched/SLUS_201.34 --disc games/skyo_vf/disc.iso --window --game-dir games/skyo_vf --memcard games/skyo_vf/skyo_vf.ps2 --patches games/skyo_vf/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:XR_RUNTIME_JSON, Env:SKYO_FAR, Env:SKYO_FAR_VU0, Env:SKYO_VR_NO_FOG
```
Log should say: `[skyo-far] SKYO_FAR=8000.0 m ..., cave installed: YES`; `[skyo-far] host far plane 16000...`; every 600 fields `0x2834A0 = 8000.00 m` (less 10 x visibility in bad weather) and `w stats` lines with big max < ~8100. (Memory card: a new `skyo_vf.ps2`, a new save; copy a save if wanted.) Compare: SKYO_FAR=0 (or unset) = the stock distance in the same exe.

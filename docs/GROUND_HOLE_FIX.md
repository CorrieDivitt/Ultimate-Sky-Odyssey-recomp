# Ground-hole fix (SKYO_VR_NEAR_KEEP) and new logging (2026-12-12)

Cause and evidence: `docs\GROUND_HOLE.md`. Status: built, checked offline by replaying the owner's run-3 pads. NOT yet run with the headset.

## What changed
- `src\vr\vr_mesh.cpp`: the old rule "skip a prim if any vertex Z >= 0xFFFF00" is now behind **`SKYO_VR_NEAR_KEEP`** (default 1; `0` = the old rule, identical output to the previous build).
  With 1: a textured prim is never dropped for saturated depth (w comes from Q, as before). An untextured prim is dropped only when all three Z are saturated (w = A/(Z-B), about 1.0 for 0xFFFF28, is fine for one or two vertices).
  The second skip (constant Z and Q on all three vertices) is unchanged.
- Logging (always on with SKYO_VR; the per-second line `[skyo-vr]   flat skips per mesh this second: ...`):
  - flat skips per mesh by cause: `saturated depth (Z>=0xFFFF00)` and `constant Z and Q`; `kept with a saturated vertex` (prims the fix keeps); `SKYO_VR_NEAR_KEEP=n`.
  - the same line counts XR frames per second: `not rendered (shouldRender 0)`, `session not focused`, `session not running ... ms`.
  - `steer.log` `v` lines end with `| alt <m> kmh <km/h>` (ALT = -(A+0x38)/32768, A = 0x457210; speed = float at 0x375FA0+0x610). Earlier columns unchanged.
  - Shutdown: the window thread ends the process with `_Exit`, which skipped our atexit hook (run 3 had no shutdown lines). `system.cpp` now calls `skyo_vr_halt()` after `[ee] stopped after ...`, which logs `emulation halted (...)` and joins the VR threads. `SKYO_VR_EXIT_JOIN=0` turns that off. Needs the PNR patch (`tools\pnr_patches\skyo_trial_and_tap.patch`, regenerated; backup `.bak_20261212_nearkeep`).
- Files: `src\vr\vr_mesh.cpp/.h`, `vr_internal.h`, `vr_bridge.cpp/.h`, `vr_render.cpp` (backups `*.bak_20261212_nearkeep`), PNR `runtime\src\system.cpp` (in the patch).

## Check (OBSERVED, offline replay of run 3, build\inv_ground\out\nk0 / nk1, script build\inv_ground\run_nk.sh)
- Field 3489 (mode 2, runway; position 4790513510 / 4270330010, alt 81.46 m, matches the owner's steer.log): our left eye, wide clip, 118 x 118 deg, head fixed forward.
  `docs\ground_images\near_keep_f3489_off_left_on_right.png`: **left NEAR_KEEP=0 shows the blue hole, right NEAR_KEEP=1 shows olive ground, no hole.** Same pair at fields 6000 (hillside) and 9000 (flight, alt 634 m): identical to the eye; no stretched or spiky triangles near the camera.
- Flat skips per mesh per second (mean over the seconds in range):

| Range | NEAR_KEEP=0 saturated / constant Z,Q | NEAR_KEEP=1 saturated / constant Z,Q / kept with saturated vertex |
|---|---|---|
| runway, fields 3426-3720 | 2.6 / 3.2 | **0.0** / 3.3 / 2.5 |
| late flight, 8400-9100 | 0.0 / 762 | 0.0 / 772 / 0.0 |
| late flight, 8900-9100 | 0.0 / 878 | 0.0 / 865 / 0.0 |

- **Surprise (refutes a GUESS in GROUND_HOLE.md and SLICE_STEP2_RUN3.md):** the 300-1000 `flat` skips per field late in flight are NOT saturated depth (0 even with the old rule). They are the "constant Z and Q" kind. The fix does not touch them. What those prims are is unchecked.
- Game unchanged: both runs end at the same cycle count (44776032020 cycles at frame 9100), so the game's own work is identical. Mesh build mean 0.21 ms (0) vs 0.22 ms (1).
- `[skyo-vr] emulation halted (frame limit reached): stopping the VR threads`, then `shutdown requested ...` and `shutdown: threads joined` appear (offscreen run).
- Flat build (SKYO_VR unset): `skyo_vr_halt` returns at once and nothing else is reached; not run separately.

## Build and run (owner, PowerShell)
```powershell
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/tools/build_skyo_vr.sh"
```
SteamVR running, Steam Frame connected and on, then:
```powershell
$out = "F:\Sky Odyssey\build\vr_owner\run4"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
if (-not $env:XR_RUNTIME_JSON) { $env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json" }
$env:SKYO_VR = "1"
$env:SKYO_SKIP_INTRO = "2"      # "1" = keep the frame limiter, "" / unset = normal boot (docs\INTRO_SKIP.md)
$env:SKYO_VR_NEAR_KEEP = "1"    # "0" = the old behaviour (hole comes back)
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
$env:PS2_FRAME_LOG = "$out\frames.txt"
$env:SKYO_VR_STEER_LOG = "$out\steer.log"
Start-Process -Wait -FilePath ".\build\native-skyo_vr\ps2run.exe" -ArgumentList "games/skyo_vr/patched/SLUS_201.34 --disc games/skyo_vr/disc.iso --window --game-dir games/skyo_vr --memcard games/skyo_vr/skyo_vr.ps2 --patches games/skyo_vr/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:SKYO_VR, Env:SKYO_SKIP_INTRO, Env:SKYO_VR_NEAR_KEEP, Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE, Env:PS2_FRAME_LOG, Env:SKYO_VR_STEER_LOG
Remove-Item Env:XR_RUNTIME_JSON -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
What to do: start a mission or free flight, look down at the runway from the cockpit before take-off, then fly a minute and close the window normally.
**ONE question:** on the runway, looking down, is there olive ground under the plane (no blue patch), and does it look right (no stretched triangles) in flight?

If it worked, `stderr.txt` has per second `flat skips per mesh this second: saturated depth (Z>=0xFFFF00) 0.0, ... (SKYO_VR_NEAR_KEEP=1)`, `kept with a saturated vertex` above 0 on the runway, `steer.log` `v` lines ending `| alt 81.46 kmh 0.1` (on the runway; numbers vary), and at the end `[ee] stopped after ...`, `[skyo-vr] emulation halted (window closed): stopping the VR threads`, `shutdown: threads joined`. `not focused` is above 0 only while the headset is off or the dashboard is open.

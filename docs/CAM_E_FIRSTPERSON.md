# Camera test E in first person: windowed GPU build for the owner (2026-12-12)

Gate from HYPOTHESES.md "Skeptic 8": owner player flight in FIRST PERSON with camera test E active, logging the camera mode and the
writers of the view matrix. OBSERVED unless marked GUESS / INFERRED.

## What was built (separate dirs; native-skyo, _tap, _sharp, _aot, _camE untouched)
- Game dir `external\ps2-native-recomp\games\skyo_camE_gpu\` (disc.iso = hard link; vu0/vu1 + empty entries.txt copied from `skyo_aot`,
  so it has the same 173 VU1 / 9 VU0 compiled programs). Exe `build\native-skyo_camE_gpu\ps2run.exe` (GPU/wgpu, SDL2.dll beside it).
- Pnach: `tools\pnr_patches\camE_yawword\SLUS-20134_CD213E68.pnach` = section E of `tools\pnach\SLUS-20134_CD213E68.pnach` except the
  cave loads the yaw from the float at **0x225774** (`lui at,0x22; lwc1 f12,0x5774(at)`, default 0x3F000000 = 0.5 rad) instead of an
  immediate. Translated as `c.f[12] = ld32(0x225774)` (`generated\skyo_camE_gpu\unit_0049.cpp` L_00225750). 12 patches, all in the exe.
- Runtime switches (our patch, off unless set; `tools\pnr_patches\skyo_trial_and_tap.patch` regenerated, README updated):
  - `SKYO_CAME_YAW=<rad>`: written to 0x225774 at every vblank. `0` = yaw off (identity rotation). Unset = 0.5 rad (~28.6 deg).
  - `SKYO_CAMLOG=<file>`: mode word 0x283FC0 at each vblank (line on change); distinct (ra, pc) of stores to 0x57A600..0x57A63F per frame
    (line only when the set changes); status line every 600 frames (mode, yaw, row 0 of 0x57A600). Uses PNR's write-watch hook without
    printing each write (PS2_WATCH itself prints ~20-48 lines per frame and allows only one range). Ignored if PS2_WATCH is set.
- Build: Git Bash, `bash scripts/port.sh skyo_camE_gpu games/skyo_camE_gpu/disc.iso --native-only --no-explore --pnach "<that pnach>"`
  (PATH/CXX as in PNR_WINDOWED_BUILD.md); log `build\camE_owner\port_camE_gpu.log` ("12 patches, 12 of them in the executable", exit 0).
  Side effect: the shared runtime `build\runtime-native-3903301636` was rebuilt (2 files) with the new switches (off by default).

## Offline checks (`build\camE_owner\`)
| run | result |
|---|---|
| `off_on` headless 7200 frames, yaw unset | 0x57A600 row0 at 7200 = (-0.2108, 0.2606, -0.9422) = the earlier camE result; camlog `yaw 0.5000` |
| `off_zero` headless, `SKYO_CAME_YAW=0` | row0 = (0.2667, 0.2606, -0.9279) = the earlier UNPATCHED baseline. So the switch turns the yaw fully off |
| `off_win` window 135 s, 2x sharp + field fix | `[skyo-field] SKYO_FIELD_FIX on`, `[skyo-camlog] writing`, PS2_FRAME_LOG 6421 lines; demo frames 16.68 ms mean (60 fps) with the log on; frame 6000 (mode 16) shows the aircraft pushed to the right edge, terrain to both edges; 0 new VU1 recordings |
| `ps_test` the PowerShell block below, killed after 40 s | env, quoting and log paths work |
Writers seen (both runs): LookAt internals ra 0x1B54A4/0x1B5504/0x1B5518/0x1B552C, roll path ra 0x1B56E0 + rotZ 0x1B56F0, up-vector path
ra 0x1B55AC, and **ra 0x00225768 = our cave's rotY call** in every frame with a camera (title 3D, demo modes 10-16). No other writer.
Surprise: the title-screen 3D (mode 0, frames 4260-6128) is also turned by the hook.

## Which mode is first person, and how to get there
- `0x100640..0x10065C` (unit_0000.cpp:1320-1329): if pad word 0x2843A0 has bit 0x100, mode 0x283FC0 = (mode + 1) & 3 (only when the flags
  gp-21864, gp-22000, gp-21860 are 0, i.e. INFERRED: normal player flight, not replay/event).
- Bit 0x100 of 0x2843A0 = **SELECT** (run `build\camE_owner\padmap`: --press select at 5300 -> 0x100 at 5301; l2 -> 0x1, r1 -> 0x8, left -> 0x8000).
- Jump table 0x27C070: mode 0 -> 0x1E2528, 1 -> 0x1E2128, 2 -> 0x1E23F0, 3 -> 0x1E2210 (patched ELF words).
  - Mode 1: eye = aircraft-local (0,-3,-10), target (0,-3,0); mode 3: eye (0,-3,+10), target (0,-3,0); both use the aircraft's up.
  - **Mode 2: eye (0,-1,0), target (0,-1,5) = at the aircraft looking forward = first person** (INFERRED from code: local +Z = forward
    because mode 1 is then the chase view behind). Demo mode 14 calls the same 0x1E23F0 and its picture (frame 5400) shows no aircraft.
  - Mode 0: a smoothed camera with a -20 offset (GUESS: default chase).
- PNR keys: Select = **Tab** or **Backspace** (`host\keymap.cpp:192`); on a game controller the Back/View/Select button.
- GUESS: the starting view of a flight is not always mode 0 (the mission start copies the mode from a table, 0x1335F8). Press Select until
  the aircraft disappears and you look forward from the plane; the log confirms with `mode 2`.

## Owner run (PowerShell, one block)
```powershell
$out = "F:\Sky Odyssey\build\camE_owner\run1"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
$env:SKYO_CAMLOG = "$out\camlog.txt"; $env:PS2_FRAME_LOG = "$out\frames.txt"
# Optional comparison: remove the # on the next line for a run WITHOUT the turn (then use $out ...\run2 above)
# $env:SKYO_CAME_YAW = "0"
Start-Process -Wait -FilePath ".\build\native-skyo_camE_gpu\ps2run.exe" -ArgumentList "games/skyo_camE_gpu/patched/SLUS_201.34 --disc games/skyo_camE_gpu/disc.iso --window --game-dir games/skyo_camE_gpu --memcard games/skyo_camE_gpu/skyo_camE_gpu.ps2 --patches games/skyo_camE_gpu/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE, Env:SKYO_CAMLOG, Env:PS2_FRAME_LOG
Remove-Item Env:SKYO_CAME_YAW -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
What to do: start a free flight; in flight press **Select** (Tab or Backspace on the keyboard) until you see from the cockpit (no plane in view);
fly about 2 minutes; make a few turns to the left and to the right; then close the window.
Proof the switches took effect: `run1\stderr.txt` has `[skyo-camlog] writing ...` and `[skyo-field] SKYO_FIELD_FIX on`; `camlog.txt` shows
`mode 2` and `ra 00225768` during flight.

**ONE question:** In first person, is the view turned about 30° with terrain and objects drawn to both edges, and does the plane still fly where you steer?

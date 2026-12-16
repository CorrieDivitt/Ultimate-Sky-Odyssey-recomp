# Slice step 2: the head steers the game camera

Status: built and checked offline (no headset on the build PC). The OpenXR path compiles but was NOT run. Owner run needed (end of this file).

## What it does
The game now draws, and culls for, where the player looks. Our XR thread publishes the predicted head orientation; the EE thread writes two floats at each
vblank; a small code cave rotates the game's view matrix by them. The clip is widened so both eyes plus a margin fit in what the game draws.
Our renderer builds the mesh (view-space of the steered camera) and composes each eye as `eye_from_world * local_from_mesh * anchor(mesh)`, where `anchor`
is the rotation that undoes the game's steering for that field, so the latest head pose corrects prediction error (re-projection of our mesh).

## Game side (facts, V = verified by the calibration run `build\step2\calib`)
- View matrix 0x57A600 is built by LookAt (callers 0x1b5560 / 0x1b5688); both then `jal 0x1CDB48` (transpose into 0x579FC0), at 0x1B55B4 and 0x1B56F8.
  Both calls are redirected to the cave at **0x225750** (12 words; `tools\pnr_patches\steer_cave\SLUS-20134_CD213E68.pnach`, applied by `tools\build_skyo_vr.sh`).
- Cave: `M_post = M_pre * Sy(a) * Sx(b)` using the game's own rotY (0x1CD898) and rotX (0x1CD860). Words (float radians) **0x1F9CC8 = yaw a**, **0x1F9CCC = pitch b**
  (zero padding between libc functions, before the syscall stubs at 0x1F9D00; default 0 = identity, so the patched game without us is unchanged).
- Convention (V): row vectors, `v_view = v_world * M`; view axes x right, y down, z forward. a > 0 turns the camera left. Pitch sign +1 (the Sx*Sy order and pitch sign -1 were rejected: residuals 0.15 and 0.59 against 2e-7 for the model).
- **Translation row (row 3) of 0x57A600 is exactly 0** (V, calib log): the world is camera-relative, so "view-space mesh + anchor rotation" is exactly the world-space mesh.
- Clip: 0x26C300 (half-width, stock 320) and 0x26C304 (half-height, stock 240) are widened each vblank. Changing them alone widens only the clip bound; the screen map
  stays fx = 450, fy = 211.5 (V, logged: `projection fx 450.0 fy 211.5`). So no change to 0x283488. GS 12-bit range limits the half angle to atan(2048/fx) = 77.6 deg horizontally
  and 84 deg vertically; we cap at 0.95 of that (77.0 x 83.8). Game FOV wanted = headset FOV of the larger eye + 20 deg margin each side (`SKYO_VR_GAMEFOV_DEG`, `SKYO_VR_GAMEFOV_MARGIN_DEG`).
- Only first person (camera mode word 0x283FC0 == 2) is steered, unless `SKYO_VR_STEER_ALLMODES=1`. Never in menus/title: the old hook's mode-0 steering is gone under VR.
- When the head samples stop (XR thread stall), the last steering and the widened clip are HELD (not snapped back to the stock view).

## Prediction (60 Hz fields, display 120 Hz on the Steam Frame)
HeadSample = quaternion predicted at `predictedDisplayTime + extra` (extra = lead - runtime horizon), plus angular velocity (4 ms finite difference); the EE thread extrapolates by sample age.
Lead default `SKYO_VR_LEAD_FIELDS` = 2.5 fields = 41.7 ms. Measured write-to-first-draw latency is logged (offline: 36 ms). Runtime horizon is measured with
XR_KHR_win32_convert_performance_counter_time when offered, else assumed one display period.

## Deviations from the brief (please judge)
1. The pre-hook matrix is not copied inside the cave (no room). It is derived exactly: `view_pre = view_post * S^T` (`SkyoVrCamera.view_pre`). Roll is not implemented.
2. Horizontal game FOV capped at 154 deg total (77 deg half) by the GS range, versus 158 wanted (headset 118 + 2 x 20 margin). Vertical 158 fits.
3. Lead default 2.5 fields is a first guess; the log prints the measured latency so it can be tuned.
4. Wide clip raises the work: about 10000 drawn prims per field in the demo scene versus about 2900-4750 in step 1 (the game still ran at 16.68 ms per frame offscreen). Cost at the headset is unmeasured.

## Switches
| Variable | Meaning |
|---|---|
| `SKYO_VR` | unset: flat build unchanged (verified: 60 fps, no `[skyo-vr]` lines) |
| `SKYO_VR_STEER` | default 1 with `SKYO_VR=1`; `0` = step-1 behaviour (stock clip, no steering) |
| `SKYO_VR_STEER_ALLMODES` | 1 = steer in every camera mode (default: first person only) |
| `SKYO_VR_GAMEFOV_DEG` | `h[,v]` total game FOV; default headset FOV + 2 x margin, capped |
| `SKYO_VR_GAMEFOV_MARGIN_DEG` | default 20 |
| `SKYO_VR_LEAD_FIELDS` | default 2.5; 0 = no prediction |
| `SKYO_VR_STEER_LOG=<file>` | one `v` line per vblank (words, clip, aircraft heading/pitch/position) and one `c` line per field |
| `SKYO_VR_STEER_TEST=calib:a,b` / `fixed:a,b` | calibration/test words |
| `SKYO_VR_OFFSCREEN=1` + `SKYO_VR_FAKE_HEAD=sweep|snap`, `SKYO_VR_FAKE_YAW/PITCH/PERIOD_S`, `SKYO_VR_FAKE_FROM_FIELD`, `SKYO_VR_FAKE_MIN_PRIMS` (default 2000), `SKYO_VR_DUMP_AT_S`, `SKYO_VR_OFF_HZ`, `SKYO_VR_COVERAGE=n` | offline test harness; the fake head starts when the camera mode is not 0 and the mesh has enough prims |

## Per-second log (new lines, besides step 1's)
`steer: on N/M fields (stale head S, not first person P; camera mode m) | words yaw mean|max, pitch ... | head now yaw/pitch | lead asked .. ms (runtime horizon ..), write->first draw mean/max ms | game clip WxH px = half-angles .. (GS cap ..) | game FOV asked | projection fx fy | NOT COVERED by the game's clip (eye pixels, 2 eyes): mean/p95/max, frames >1%`
`cadence: display frames per mesh 1:n 2:n ... | XR calls ms mean/max: begin locate acquire+wait-image release end wait` (the 120 Hz / 60 Hz histogram and separate begin/end timing).
`image check` (offscreen with `SKYO_VR_COVERAGE`): eye pixels at the clear colour. Exit logs `shutdown requested` and `shutdown: threads joined`.

## Offline evidence (`build\step2\`, offscreen 118 x 118 deg eyes, attract demo, fake head sweep yaw +-90, pitch +-30, 4 s period, 10000 frames)
Run order: the runs must be sequential; two at once distort timing.
| Run | Frustum miss, head moving (2 eyes) | Notes |
|---|---|---|
| steer OFF (step 1) | 85.5% mean (85.9% still, 96.9% at 90 deg) | stock clip 35.4 x 28.1 deg half angles |
| steer ON, lead 2.5, margin 20 | 0.069% mean; 10 frames over 1% (all in two seconds at the demo start when the head sample was stale; steering held then) | in flight: 0.00%, 0 frames over 1% |
| steer ON, lead 0 | 0.000% | the metric is geometric: it does not include prediction error, which the anchor re-projection corrects |
| steer ON, margin 0, lead 0 | 8.4% mean, 2151 of 2420 frames over 1%, worst 21% | shows the margin matters and the metric catches holes |
- Game frames from frame 6400: mean 16.683 ms, p99 16.74 (60 fps held). Occasional single stalls of 120-370 ms occurred in some runs, also in steer-off runs (not caused by steering).
- Gameplay side effects: aircraft heading, pitch and position (A+0xa4, +0xa0, +0x30, +0x40) are identical (max diff 0.0000 deg, 0.000 m over 3822 demo fields) between steer ON, steer OFF, lead 0 and across two runs (`tools\step2_gameplay.py`). The steering does not change flight.
- Images: `docs\step2_images\snap_sheet.png`: top row steer ON (head 0, +89, +90, +90, back to +32 deg yaw), bottom row steer OFF (step 1: the small window and an edge sliver). With steering the world is drawn all over the left eye at 90 deg.
  The camera-fixed sky is drawn in the steered scene (clouds visible in the +90 images), not head-locked.
- Calibration run: median residual 2e-7 over static fields; flight residual 0.009 is the real camera motion.
- Hole metric is analytic per eye (16 x 16 rays against the game's drawn frustum) plus, offscreen, a read-back of clear-colour pixels (includes real sky, so it is an upper bound).

## Unverified
- The real XR path (SteamVR, Steam Frame): not run. The 120 Hz cadence, prediction horizon measurement, and the xr call timings are logged but only seen offscreen (zeros).
- Visual pop-in at edges and whether the lead of 2.5 fields feels right.
- Bit-equality of the unsteered view matrix vs the unpatched game (the cave with zero words is rotY(0) and rotX(0) = identity; flat run shows no `[skyo-vr]` lines and 16.68 ms frames).
- Flight at the real headset FOV cost; whether other camera modes (chase) should steer.

## Build and run (owner, PowerShell)
```powershell
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/tools/build_skyo_vr.sh"
```
SteamVR running, Steam Frame connected and on, then:
```powershell
$out = "F:\Sky Odyssey\build\vr_owner\run3"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
if (-not $env:XR_RUNTIME_JSON) { $env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json" }
$env:SKYO_VR = "1"
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
$env:PS2_FRAME_LOG = "$out\frames.txt"
$env:SKYO_VR_STEER_LOG = "$out\steer.log"
Start-Process -Wait -FilePath ".\build\native-skyo_vr\ps2run.exe" -ArgumentList "games/skyo_vr/patched/SLUS_201.34 --disc games/skyo_vr/disc.iso --window --game-dir games/skyo_vr --memcard games/skyo_vr/skyo_vr.ps2 --patches games/skyo_vr/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:SKYO_VR, Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE, Env:PS2_FRAME_LOG, Env:SKYO_VR_STEER_LOG
Remove-Item Env:XR_RUNTIME_JSON -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
(The steer log is large, about 10 MB per 5 minutes; leave out the `SKYO_VR_STEER_LOG` lines if you prefer.) To compare with step 1 run once more with `$env:SKYO_VR_STEER = "0"`.
What to do: free flight, press **Select** (Tab or Backspace) until first person (the aircraft is gone), fly level for about a minute, then turn your head fast 90 degrees left and right and up and down. F9 recentres.

**ONE question:** When you turn your head quickly, is the world drawn all around where you look, with no empty wedge or objects popping in at the edges?

Send back `F:\Sky Odyssey\build\vr_owner\run3\stderr.txt`. If it worked it contains: `steering on (SKYO_VR_STEER=0 turns it off): cave words 0x1F9CC8 (yaw) 0x1F9CCC (pitch) ... lead 41.7 ms`,
`game FOV wanted ...` and `game clip ... half-angles 77.0 x ..`, `recentred`, then each second `steer: on N/M fields (stale head 0, not first person 0; camera mode 2)` with `words yaw mean|max` growing when you turn,
`NOT COVERED ... mean ~0%`, `cadence: display frames per mesh` (expect mostly 2 at 120 Hz), and at exit `shutdown requested` / `shutdown: threads joined`.
If the camera mode in the log is not 2 the steering is off by design (`not first person` counts up): press Select again.

# Slice step 1: the game's 3D world rebuilt per eye, head-tracked, in the Steam Frame via SteamVR (2026-12-12)

Status: **built and checked without a headset; the headset part is untested** (no SteamVR / headset was running on this PC, and
starting SteamVR was not done). Everything below marked "checked" was seen in files or pictures on this PC; "not checked" needs the owner's run.

## What was built
```
PNR render thread (gs.cpp, SKYO_TAP memory mode)           our code, src\vr\
  kick() -> skyo_tap::prim: 248-byte record per prim  ->   vr_bridge.cpp  skyo_vr_submit_field(records, camera words)   (memcpy, ~0.03 ms)
  snapshot(): new texture (content hash, RGBA)        ->   skyo_vr_texture(hash, w, h, rgba)                          (only when new)
  vblank (EE thread): 0x57A600 / 0x57A970 words       ->   camera ring, read at the end of the field (field f uses vblank f+1)
                                                           builder thread: vr_mesh.cpp  records -> triangles (unproject) + draw list
                                                           renderer thread: vr_render.cpp  OpenXR + Vulkan, own thread, headset rate
```
- **Unprojection** (docs\UNPROJECT_TEST.md): `X = (x/16 - cx) * w / fx`, `Y = (y/16 - cy) * w / fy`, `Z = w`; `w = 1/Q` for textured prims, `w = A/(Zgs - B)` for
  untextured ones (Q is stale there); fx, fy, cx, cy, A, B are read from the camera words 0x57A970 of that field (450, 211.5, 2048, 2048, 16785392, -8391.7).
  Mesh axes: x right, y up, -z forward, metres (`SKYO_VR_SCALE` metres per game unit, default 1).
- **Which prims**: GIF path 1 (VU1), triangles / strips / fans, not FST, not flat (constant Z and Q), not feedback. Counted and skipped (logged per second):
  path != 1 (HUD, clear sprites), non-triangle prims (sprites, lines), FST, flat, feedback (the ALPHA 0x44 radial fan, TBP overlapping FRAME/DISPFB).
- **Draw order / state**: the game's order within the field; consecutive prims with identical state are merged into one draw. Reproduced per prim: TEX0 TFX/TCC
  (modulate / decal / highlight), vertex colour (flat when IIP = 0), fog (FGE, per-vertex F, FOGCOL), alpha test (ATE/ATST/AREF; NEVER+FB_ONLY = colour without depth;
  NEVER+ZB_ONLY = depth only), depth test/write (ZTE/ZTST/ZMSK; GEQUAL = nearer wins, reversed Z with D32), colour mask all-ones = no colour write, CLAMP wrap
  (region modes approximated), TEX1 mag filter (nearest / linear + mips + anisotropy 8), alpha blend by the ALPHA register for these equations:
  `(Cs-Cd)*As+Cd`, `Cs*As+Cd`, `Cd-Cs*As`, `Cs*As`, with As or FIX; anything else is drawn as `(Cs-Cd)*As+Cd` and logged once (`unsupported (logged once)`).
- **Sky layer** (textured, one constant Z, Q varies): drawn first with no depth, rotation only (no head translation, no IPD): at infinity. Logged as `sky` prims per field.
- **Background**: the field's first full-screen opaque sprite (the game's clear colour = the sky) is the clear colour of both eyes; `SKYO_VR_BG_DARK=1` for a dark grey instead.
- **Head tracking**: LOCAL space; each eye's pose from `xrLocateViews` at the predicted display time; the mesh sits where the head was at the last recentre (position and yaw only).
  Recentre: 1.2 s after the session is FOCUSED, and on **F9** (any window, polled by the XR thread). The game camera is NOT steered (no yaw hook).
- **Textures**: uploaded to Vulkan only when new (content hash from the tap's upload-shadow cache), mip chain by blits, kept for the run (3 GB cap, logged).
- **Stale world**: no new field for `SKYO_VR_STALE_S` (2 s) -> the world is hidden (menu / movie / pause), shown again with the next field.
- **XR loop**: own thread, `xrWaitFrame` paced; never driven by PNR's window thread. Session end / loss / no headset: VR switches off, the game keeps running flat.
- Not in this step (as specified): HUD / 2D layer, cockpit, head steering, widened clip.

## Switches
| Variable | Effect |
|---|---|
| `SKYO_VR=1` | everything on (also implies `SKYO_TAP=mem`, `SKYO_TAP_NODUMP`, `SKYO_TAP_SHADOW`, `SKYO_TAP_FEEDBACK`). Unset / `0` = flat, nothing compiled in runs |
| `XR_RUNTIME_JSON` | per process; the run block sets it to SteamVR's json when it is unset. No registry change |
| `SKYO_VR_SCALE` | metres per game unit (default 1) |
| `SKYO_VR_WAIT_S` | seconds to keep asking for a headset (default 20) |
| `SKYO_VR_RES` (1.0), `SKYO_VR_MSAA` (4), `SKYO_VR_MIPS` (1) | eye image size factor, MSAA samples, mip maps |
| `SKYO_VR_STALE_S` (2), `SKYO_VR_BG_DARK`, `SKYO_VR_CLEAR` | stale timeout, dark background, clear grey |
| `SKYO_VR_OFFSCREEN=1` | no headset: two fixed eyes into images (test mode) |
| `SKYO_VR_DUMP=<dir>`, `SKYO_VR_DUMP_FIELDS=a,b,..`, `SKYO_VR_DUMP_EVERY=n` | offscreen only (also used when no headset answers): side-by-side PPM `eyes_<field>.ppm` |
| `SKYO_VR_TEST_POSE=yaw,pitch,x,y,z`, `SKYO_VR_TEST_FOV=h,v`, `SKYO_VR_TEST_IPD` | offscreen head pose / fov / IPD |

## Files
- Ours: `src\vr\vr_bridge.h` (the interface), `vr_bridge.cpp`, `vr_mesh.h/.cpp`, `vr_render.cpp`, `vr_internal.h`, `shaders\world.vert/.frag`,
  `vr_shaders_spv.h` (generated: `python -I src\vr\build_shaders.py`), `vr_replay.cpp` + `build_replay.sh` (offline test harness),
  `tools\build_skyo_vr.sh`, `tools\ppm2png.py`.
- PNR patch (single source of truth, regenerated): `tools\pnr_patches\skyo_trial_and_tap.patch` (+ README). VR part: `CMakeLists.txt` (compiles `src\vr` into the runtime only when
  `SKYO_VR_DIR` is set), `gs.cpp` (`skyo_getenv`, `g_vr` hooks: renderer start, texture hand-over, field end, camera ring, quieter feedback log). Checked: `git apply --check` on a clean b33a00b tree.
- Build dir `external\ps2-native-recomp\build\native-skyo_vr` (own runtime copy), game dir `games\skyo_vr` (vu0/vu1 copied from `skyo_aot`, same disc as a hard link).
  The other build dirs and the shared runtime were not touched.
- Licences: OpenXR loader + Vulkan rows added to `docs\LICENCES.md`.

## Checked on this PC (no headset)
- Build: `build\native-skyo_vr\ps2run.exe` builds (log `build\vr_build\port_vr.log`); `src\vr\build_replay.sh` builds the harness. `git apply --check` of the patch on a clean tree: OK.
- **Flat, SKYO_VR unset**: 1800 frames, 16.665 ms mean, p95 17.2, 0 frames over 25 ms (60 fps), no `[skyo-` line from the VR code (`build\vr_build\flat\`).
- **SKYO_VR=1, no headset** (active runtime = Virtual Desktop): `xrGetSystem = XR_ERROR_FORM_FACTOR_UNAVAILABLE`, asks again for `SKYO_VR_WAIT_S`, then
  "VR is off for this run ... The game keeps running flat.", exit 0, 60 fps (`build\vr_build\noheadset*\stderr.txt`).
- **Offline picture check** (`SKYO_VR_OFFSCREEN=1`): replaying the saved tap of field 6900 (`vr_replay.exe`, `build\vr_replay\out\eyes_6900.png`) and live in the game
  (attract demo, 7300 fields, 3D world every field): the rebuilt world matches the game's own picture (terrain, textures, sky layer, trees, aircraft, fog),
  without the HUD, "Demonstration" caption and radial blur. Pairs: `build\vr_build\offscreen3\cmp_6000.png`, `cmp_7100.png` (game | our left eye).
  A head turned -25 deg and moved 0.6 m shows the world as a window in space with parallax (`build\vr_replay\out\eyes_6900_pose.png`).
- Cost with the feed on (offscreen mode, attract demo, fields 4500-7200): game frame mean 16.682 ms, p95 16.72, max 16.77 (flat 16.665). Submit (copy) 0.03 ms,
  mesh build 0.1 ms, tap + textures as in docs\TAP_TEXCACHE.md. Renderer CPU per frame ~2 ms (offscreen, 4x MSAA, both eyes). 94-99 textures = 35 MB on the GPU after 7000 fields.
- Per field in flight: ~4000-4500 records, ~4400 drawn triangles in ~130-190 draws + ~10-20 sky draws, 4 feedback prims dropped per field.

## NOT checked (needs the headset)
OpenXR session / swapchain with SteamVR (the earlier spike reached `xrCreateSession`, this code adds swapchains, frame loop and layers), the formats and refresh rates SteamVR offers,
stereo scale and comfort, recentre, frame pacing of 60 Hz fields at the headset rate (mesh is re-used 1-2 times per field), judder, GPU cost at the real eye size,
SteamVR's behaviour at game exit. Also unverified: blend equations other than the four above; the Z-fighting of layered decals (no bias is added); sprites / lines on path 1
are not drawn (up to ~330 per field in some scenes, counted as `non-triangle` in the log).

## Known limits of this step (by design)
The mesh is the game's own view frustum (about 71 x 56 degrees, clipped by the game before it reaches us): outside it you see the sky colour, and a head turn shows the window's edge.
That is the guard-band / steering problem of step 2. The world is also re-anchored to the aircraft every field (the mesh is in the game camera's frame).

## Run 1 fix (2026-12-12; docs\SLICE_STEP1_RUN1.md): quick menu invisible at frame 0, Guide button
- `SKYO_VR=1` (or `SKYO_MENU_EARLY=1`): `gpu::present_again()` presents a black surface with the menu overlay when nothing has been presented yet (was: returned false, black window).
  Log `[skyo-vr] menu shown on a black surface (nothing was presented yet)`. Without either variable: unchanged.
- `SKYO_VR=1`: the controller's Guide button no longer opens the quick menu; log `[skyo-vr] Guide button ignored (frame N) from "<name>" (<type>, GUID <guid>, instance <n>)` once per press.
  F1 and Select+Start still open it. The log also shows which controller sent it, and at start-up `[skyo-vr] controller: "<name>" type <t> GUID <g> port <n>` for each controller taken.
  (The owner's pad is an "Xbox One Elite 2 Controller", GUID 0300938d5e040000000b000000007200, in port 1; SteamVR / Steam Input may add a virtual one.)
- Checked on this PC: flat run, SKYO_VR unset: 900 frames, 16.67 ms mean (60 fps), no `[skyo-` line, no menu. `SKYO_MENU_EARLY=1` + a virtual pad pressing Guide at frame 2
  (`PS2_PAD_SCRIPT`, `build\vr_build\menu\guide.txt`): `quick menu opens ... at frame 2`, then `menu shown on a black surface`, no GPU error, game waits (killed by timeout).
  `SKYO_VR=1` (no headset, SKYO_VR_WAIT_S=3) + the same Guide press: `Guide button ignored (frame 2) from "ps2run virtual controller 0"`, the menu did not open, VR off, game ran flat to 900 frames.
  Logs: `build\vr_build\menu\`.
- NOT checked: that the panel is actually visible on screen (no screenshot taken; only the code path and the log), and a real Guide press from the owner's pad / SteamVR.

## Run it (owner)
Build (only if you want to rebuild; the exe is already built), PowerShell:
```powershell
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/tools/build_skyo_vr.sh"
```
Run: SteamVR running with the Steam Frame connected and the headset on, then:
```powershell
$out = "F:\Sky Odyssey\build\vr_owner\run1"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
if (-not $env:XR_RUNTIME_JSON) { $env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json" }
$env:SKYO_VR = "1"
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
$env:PS2_FRAME_LOG = "$out\frames.txt"
Start-Process -Wait -FilePath ".\build\native-skyo_vr\ps2run.exe" -ArgumentList "--disc games/skyo_vr/disc.iso --window --game-dir games/skyo_vr --memcard games/skyo_vr/skyo_vr.ps2" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:SKYO_VR, Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE, Env:PS2_FRAME_LOG
Remove-Item Env:XR_RUNTIME_JSON -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
What to do: start a free flight in first person (press **Select**: Tab or Backspace on the keyboard, until the aircraft is gone from view), fly a minute, look around
(left, right, up, down; lean forward and back a little). F9 recentres. Close the game window when done.

**ONE question:** In the headset, do you see the game world in 3D around you at a believable scale, staying put when you move your head?

Please send back `F:\Sky Odyssey\build\vr_owner\run1\stderr.txt`. If it worked it contains, in this order:
`[skyo-vr] SKYO_VR on`, `OpenXR runtime: SteamVR/OpenXR ...`, `view config 0: recommended ...`, `swapchain formats offered ...`, `swapchains: 2 x ...`,
`renderer ready: headset, eye image ...`, `headset session running`, `recentred: ...`, `IPD from OpenXR: ~60-65 mm`, then one line per second
`[skyo-vr] t=..s xr ~90 fps of ~90 Hz (...) | fields/s ~60 meshes/s ~60 ... | textures: ... missing-texture draws 0`. In menus and movies it says `world hidden`.
If it did not: the line after `OpenXR:` names the step (`xrGetSystem ... VR off`, `renderer failed: <call> failed: ...`) and the game window keeps running flat.

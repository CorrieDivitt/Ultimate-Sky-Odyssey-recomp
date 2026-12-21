# All views: head steering in the flight loop, right-stick camera, live world size, analog pad (build, 2026-12-12)

Status: built into `build\native-skyo_vr`, checked offline by replaying the owner's run-3 pads. NOT yet run with the headset.
O = observed, I = inferred, G = guess. Design: `docs\ALL_VIEWS_DESIGN.md`, `docs\STEER_GATE.md`, `docs\ORBIT_CAVE_TEST.md`, `docs\RIGHT_STICK.md`, `docs\GROUND_HOLE_FIX.md`.

## What changed
Files: `src\vr\vr_bridge.cpp/.h` (all logic), PNR clone (in `tools\pnr_patches\skyo_trial_and_tap.patch`, regenerated, now 11 files, `git apply --check` passes on a clean b33a00b tree):
`runtime\src\kernel.cpp` (two system calls + terrain calls), `runtime\src\system.cpp` (pad filter call), `runtime\src\iop\sio2.cpp` (analog pad);
`tools\pnr_patches\steer_cave\SLUS-20134_CD213E68.pnach` (the cave), `tools\build_skyo_vr.sh` (`SKYO_VR_GAME=<name>` builds a test copy beside the real exe). Backups `*.bak_20261212_allviews`.

### 1. Head steering in modes 0-3, flight loop only (`SKYO_VR_STEER_ALLMODES`, default 1; 0 = the old mode-2-only rule, the old code path untouched)
- **Mechanism (O).** The flight loop's `jal 0x1B5718` (at 0x100914) now calls a 12-word cave at **0x1F9CD0** (zero padding after the two angle words; the only two zero runs of 48+ bytes in the text are this and the old 0x225750 cave).
  The cave wraps the call in two private system calls, 0xE0 (before) and 0xE1 (after), handled by the runtime (`kernel.cpp` -> `skyo_vr_eye_hook`). The game itself never calls 0xE0 / 0xE1 (the generated code has only our two sites).
- **Why this works in the AOT build (corrects the ORBIT_CAVE_TEST caveat, O).** The pnach is applied to the ELF by `scripts\port.sh` BEFORE the translation (`27 patches, 27 of them in the executable`), so the generated code calls the cave:
  `generated\skyo_vr\unit_0000.cpp` at L_00100914 calls `unit_003E(c, 138u, ...)` = 0x1F9CD0, which does `c.r[3] = 224; syscall(c, ...)`. No interpreter. The scratch test only failed because its exe was translated from the unpatched ELF.
- **Why system calls, not more MIPS (I).** No room for a longer cave (see above); the offset needs int64 math, sin/cos and the game's terrain query, which the host does easily. A system call costs about nothing (frame time below).
- **Steering moved to the host.** With the all-views gate the steering cave's words (0x1F9CC8 / 0x1F9CCC) stay 0, so the game's LookAt leaves the exact unsteered matrices; at phase 1 the host saves them, then writes `view * S(a, b)` into 0x57A600 and its transpose into 0x579FC0
  (the same S as `vr_steer.h`; the first build logs that 0x579FC0 is exactly the transpose: `max |M - transpose(M')| = 0`). Compared with the VU0 cave (`SKYO_VR_STEER_ALLMODES=0`, same fixed 46/20 deg head, fields 3100-3500): view matrices differ by at most 2e-7, flight state identical.
  Reason: a frozen screen can then be put back EXACTLY unsteered (below).
- **Frozen screens (O).** At each vblank the bridge sees whether the flight loop built a camera in the last interval. No build for 2 vblanks while 0x57A600 still holds our steered matrix = a frozen screen: the saved exact unsteered 0x57A600 / 0x579FC0 are written back and the renderer is told a = b = 0 for that field
  (ring entry corrected: the renderer's `view_pre` stays consistent). steer.log `u` lines: `u 2968 built 0 frozen 2 restored 1`. Any other builder (title / hangar / briefing: caller 0x10DC24) gets no head angles at all because the cave is not on its path.
- Result (O): with `SKYO_VR_STEER_TEST=fixed:0.8,0.35` (46 deg yaw, 20 deg pitch, every field) fields 2040-3060 (title, menus, **hangar 2580-2640, briefing map 2700-2820, CONTINUE/RETRY/EXIT 3000-3060**): **18 of 18 flat pictures byte-identical to steering off** (both with the widened clip words; `docs\allviews_images\gate_menus_steer_off_vs_on.png`).
  Before the restore the menu's 3D cursor moved (STEER_GATE.md). The intro camera (3077-3309) and flight go through 0x100914 and are steered.
  Side effect that is NOT steering (O): the widened clip words (written every vblank while a head sample is fresh, as in mode 2 before) change a few pixels of hangar / briefing / flight pictures against the stock clip (0.01% of pixels in the briefing, up to 0.1% in flight, same as before this build).

### 2. Right-stick camera (`SKYO_VR_STICK_CAM`, default 1)
- **Input.** `system.cpp latch_pads()` calls `skyo_vr_pad_filter` on port 1 after the quick-key/replay hook: it reads the right stick (the PC stick as SDL / keyboard already map it in `host\window.cpp`) and L3, and hands the game RX = RY = 0x80 and no R3 (R3 does nothing in the game but skip the intro: RIGHT_STICK.md). Dead zone 0.2 (`SKYO_VR_STICK_DEADZONE`).
  Only the copy the game gets is changed (`apply` is untouched: a replay holds a port's state only on its event frames, learned the hard way: forcing `apply` broke the replay).
- **Offsets (kept per mode 0-3 across mode switches).** In the flight-loop build (phase 0), BEFORE `0x1B5718` copies the eye to 0x57A820 (so picture, culling and drawing all follow; ORBIT_CAVE_TEST.md measured exactness, no accumulation):
  - modes 0, 1, 3: stick left/right = orbit of the eye about the aircraft position (A+0x30..0x40, A = pointer at 0x283E58) about the vertical axis, 90 deg/s at full deflection (`SKYO_VR_STICK_ORBIT_DEG_S`); stick up/down = eye-to-aircraft distance x0.5..x3 (`_DIST_MIN/_MAX`), 0.7 e-folds/s (`_DIST_RATE`); up = closer. Stick right = the eye moves to the aircraft's right (G on screen; the log's `side` column, the eye's move along the attitude matrix row 0 A+0xB0, is + for stick right; that row being the aircraft's right comes from FLIGHT_STATE.md). `SKYO_VR_STICK_INVERT_X/Y=1` flip.
  - mode 2 (first person): stick up/down moves the eye along the nose axis (target - eye), +-0.5 m (`_FWD_MAX`), 0.5 m/s; left/right does nothing. Up = forward.
  - Other camera modes (events, 8 / 0x1E) and a camera record other than 0x57A680 are untouched.
- **Ground clamp (O).** The game's own routine (0x1E26D8) calls `0x168490(x, y + margin, z)` and, if that is non-zero, `0x169090(y)` = the surface height and sets y = surface - margin. So 0x168490 is "is this point below the terrain" (verified: it returns 1 only for the eye 3 m down on the runway, 0 elsewhere). We call both through the runtime (`skyo_call_guest64`, a nested guest call like an interrupt handler) at the offset eye, only while an offset is active (no calls, no game change at offset 0).
  Rule (y points down): highest allowed y = max(ground - 1.5 m (`SKYO_VR_EYE_MARGIN`), the game's own eye y) and never closer than 0.3 m (`SKYO_VR_EYE_HARD_MARGIN`) to the ground. The "game's own eye" term keeps first person on the runway (cockpit 2.46 m above the ground at rest) from being pulled around.
  Not clamped (U): the sea (the query's behaviour over water is unknown).
- Log: stderr once a second `[skyo-vr]   camera offsets (mode m): m0 yaw .. deg x.. | m1 .. | m2 fwd .. m | m3 .. | stick x y | world size s | flight-loop builds n, eye moved n, clamped n, lowest clamped eye above ground .. m, eye under terrain (probe) n | unsteered views restored n`;
  steer.log one `o <field> <mode> yaw <deg> k <x> fwd <m> moved <m> clamped <0/1> ground <0/1> clear <m> under <0/1/-1> side <m>` line per build with an offset.

### 3. Live world size (`SKYO_VR_SCALE_LIVE`, default 1; start value `SKYO_VR_SCALE`, now default **1.25**, was 1.0)
- (B125: with `SKYO_CAM_UNIFIED=1`, the default, L3 + stick is zoom / height in the outside views and the world-size shortcut below is gone; docs\CAMERA_CONTROLS.md.) L3 held + right stick up/down: world size x or / 1.2 per second (`SKYO_VR_SCALE_RATE`), range 0.5-2.0, stick up = bigger; the camera ignores the stick meanwhile and L3 is not passed to the game while held (`SKYO_VR_L3_SWALLOW=stick`: only while the stick is pushed). The meshes are built with the new value (`world_scale()` is atomic). Log `[skyo-vr] world size now 1.369 m per game unit (was ..)` at most twice a second.
- **Does the game use L3? (O, the R3 method of RIGHT_STICK.md).** Base build, replay with L3 held in every other 120-field block (`inputs\l3.inputs`) vs the recording: flight state (heading, pitch, position, altitude) identical in all 4500 fields, flat pictures identical from field 1740 on (all 66 later ones); the only differences are 1140-1680 = the intro skipped sooner (L3 acts as "any button" in the intro, like R3). So L3 has no use in menus or flight.
  New build, same input: flight identical and the pictures at 1140-1680 equal the unpressed recording (the L3 never reached the game).

### 4. Analog pad (`SKYO_PAD_ANALOG`, default 1 when SKYO_VR is on; 0 = as before)
`sio2.cpp`: the pad starts as 0x73 and the game's set-mode command (0x44) keeps it analog (the 4-byte change of the scratch exe). O: `pad is in analog (id 73)` from field 6; with the left stick forced (`inputs\lx.inputs`) the game word LX 0x2843C0 goes 45, 67, 78 ... 89 (proportional, as RIGHT_STICK.md) and the flight departs from the D-pad recording at field 3771 (heading up to 6.9 deg different by 4500).
The D-pad stops steering in flight (owner accepted).

## Checks (offline; run-3 pads, `--replay-continue`; scratch `build\inv_allviews\`, script `run.sh`, tools `tools\cmpex.py`, `tools\cmpv.py`; offscreen 118 x 118 deg eyes, fake head sweep from field 3300)
| check | result (O) |
|---|---|
| all switches off (STEER_ALLMODES=0 STICK_CAM=0 SCALE_LIVE=0 PAD_ANALOG=0 SCALE=1.0) vs the previous exe, fields 0-3500 | **58 of 58 flat pictures identical; flight state max diff 0 in 3500 fields**; the only `v`-line difference is the clip words of field 10 (the renderer's FOV is not ready yet; timing) |
| flat build (SKYO_VR unset), new vs previous exe, 3500 fields | **58 of 58 pictures identical** |
| gate: hangar / briefing / pause menu, steer fixed 46/20 deg vs off | 18 of 18 identical (above) |
| flight modes 0 / 1 / 3 (and 2) with head sweep: NOT COVERED by the game's clip | **0.00% in every flight second** (4 runs: no stick, orbit+far, orbit+near, eye 3 m down); non-zero only in seconds 0-50 (title / menus, eye FOV wider than the unsteered game view, as in STEER_GATE.md) |
| stick: orbit right + far (0.6, 0.6 -> 45 deg/s, k up), orbit left + close (-0.7, -1) | modes 0/1/3 yaw to 132 / 112 / 83 deg and k 0.5-2.8 in the first (move up to 59 m), mode 2 +-0.50 m; **flight state identical to no stick in 3201 fields (3100-6300)** in all 3 variants |
| eye vs terrain | with the probe (the game's query at the FINAL eye), eye under terrain in **0 of 3236** builds in all four runs (also the no-offset baseline); with the eye forced 3 m down in every build (`SKYO_VR_EYE_TEST_DY=3`) the clamp acted in 1186 of 3236 builds (clearance 1.5 m), 0 under terrain. Runway, mode 2, field 3489 / 3900: `docs\allviews_images\ground_clamp_3m_down.png` (left no offset, right 3 m down + clamp: olive ground, no hole; a strip of sea at the very bottom edge of the 118 deg picture = the game's near plane at 1 m, at 1.5 m height; a headset view does not reach it) |
| scale | L3 + stick up for 100 fields: 1.25 -> 1.69, down 100 fields -> 1.29, logged; L3 not seen by the game (above) |
| analog | above |
| cost (6300-field runs, fields 3400-6300, two runs side by side) | previous exe: wall 16.77 ms/field, EE cpu 29.85 ms; new exe with the stick on all the time (terrain calls in clamp range): 16.79 / 30.25 ms (60 fps held; the cpu column is noisy, +0.4 ms is inside it) |

Pictures: `docs\allviews_images\stick_orbit_dist.png` (columns no stick / orbit right + further / orbit left + closer; rows fields 4040 mode 3, 4100 mode 0, 5800 mode 0, 5900 mode 1; head sweep running; left eye): the aircraft is seen from the side and from further or closer, no holes, terrain to the edges.

## Not verified (read before the headset run)
- Everything on the headset: feel, speed, the sign of left/right (log `side` + only), whether 90 deg/s and x0.5-3 suit, whether the rolling horizon of modes 1/3 is comfortable (see ALL_VIEWS_DESIGN.md).
- HUD markers, the sound listener (readers of 0x57A820) with an offset, missions with markers, the results screens, replay viewer, a real pause in mid-flight (the 2968 menu is the nearest), other callers of 0x1B5718 (0x1339E0, 0x1369E8).
- A flight loop that runs at 30 fps (the "frozen" rule waits 2 vblanks for that reason; not tested).
- The sea (no clamp known), terrain under a far orbit (the query may say "no terrain" there), eye offsets at the exact tile borders.
- Only run-3's 3000 fields of flight (modes 0: 412, 1: 149, 2: 2565, 3: 110 builds).
- The terrain functions are called with the eye of the record (record 0x57A680 only); a side effect of 0x168490 on the game's own state is excluded only by "flight state identical in 3201 fields".
- A stray empty-ish folder `F:\f\Sky Odyssey\docs\allviews_images` was created by a path slip of mine (the images were moved to `F:\Sky Odyssey\docs\allviews_images`); the tool refused the removal: please delete `F:\f` yourself (it holds nothing else).

## Switches (all env vars; "0" = off)
| variable | default | effect |
|---|---|---|
| `SKYO_VR_STEER_ALLMODES` | 1 | head steering in the flight loop's camera, modes 0-3 (0: mode 2 only, old path) |
| `SKYO_VR_STICK_CAM` | 1 | right stick = camera offset; the game gets RX/RY 0x80 and no R3 |
| `SKYO_VR_SCALE_LIVE` | 1 | L3 + right stick up/down = world size, L3 hidden from the game |
| `SKYO_VR_SCALE` | 1.25 | start world size (m per game unit) |
| `SKYO_PAD_ANALOG` | 1 in VR runs | pad is analog (0x73) |
| tuning | | `SKYO_VR_STICK_ORBIT_DEG_S` 90, `_DIST_RATE` 0.7, `_DIST_MIN/_MAX` 0.5/3, `_FWD_RATE` 0.5, `_FWD_MAX` 0.5, `_DEADZONE` 0.2, `_INVERT_X/_Y`, `SKYO_VR_EYE_MARGIN` 1.5, `SKYO_VR_EYE_HARD_MARGIN` 0.3, `SKYO_VR_SCALE_RATE` 0.2, `SKYO_VR_L3_SWALLOW=stick` |
| tests only | | `SKYO_VR_STICK_TEST="from-to:rx,ry[,l3];..."` (-1..1, ry < 0 = up), `SKYO_VR_EYE_TEST_DY=<m>` (eye down), `SKYO_VR_EYE_PROBE=1` (ask the game whether the final eye is under terrain) |

## Build and run (owner, PowerShell)
```powershell
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/tools/build_skyo_vr.sh"
```
(already built into `build\native-skyo_vr` by the builder; rebuild only after changes). SteamVR running, Steam Frame connected and on, then:
```powershell
$out = "F:\Sky Odyssey\build\vr_owner\run5"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
if (-not $env:XR_RUNTIME_JSON) { $env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json" }
$env:SKYO_VR = "1"
$env:SKYO_SKIP_INTRO = "2"             # docs\INTRO_SKIP.md
$env:SKYO_VR_STEER_ALLMODES = "1"      # "0" = head steering in first person only
$env:SKYO_VR_STICK_CAM = "1"           # "0" = right stick not used
$env:SKYO_VR_SCALE_LIVE = "1"          # "0" = no live world size
$env:SKYO_VR_SCALE = "1.25"            # start size
$env:SKYO_PAD_ANALOG = "1"             # "0" = digital pad (the D-pad steers again)
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
$env:PS2_FRAME_LOG = "$out\frames.txt"
$env:SKYO_VR_STEER_LOG = "$out\steer.log"
Start-Process -Wait -FilePath ".\build\native-skyo_vr\ps2run.exe" -ArgumentList "games/skyo_vr/patched/SLUS_201.34 --disc games/skyo_vr/disc.iso --window --game-dir games/skyo_vr --memcard games/skyo_vr/skyo_vr.ps2 --patches games/skyo_vr/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:SKYO_VR, Env:SKYO_SKIP_INTRO, Env:SKYO_VR_STEER_ALLMODES, Env:SKYO_VR_STICK_CAM, Env:SKYO_VR_SCALE_LIVE, Env:SKYO_VR_SCALE, Env:SKYO_PAD_ANALOG, Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE, Env:PS2_FRAME_LOG, Env:SKYO_VR_STEER_LOG
Remove-Item Env:XR_RUNTIME_JSON -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
What to do: start a mission or free flight. Pad: LEFT stick flies (the D-pad no longer steers). Cycle the camera with Select as usual (modes 1 chase, 2 first person, 3 front, 0 lagging chase). Turn your head in every view; push the RIGHT stick left/right (orbit) and up/down (distance; in first person only forward/back); hold L3 and push the right stick up/down to change the world size; open the pause menu once.
**ONE question:** in the chase views, does the right stick orbit and zoom the way you want (and which direction feels wrong: left/right or up/down)?

If it worked, `stderr.txt` has at start `[skyo-vr] all views: head steering ... ON ... right-stick camera ON ... world size ON ... analog pad ON`, `0x579FC0 vs 0x57A600 after the first flight-loop camera build: max |M - transpose(M')| = 0 -> transpose`,
once a second in flight `camera offsets (mode m): ... stick x y | world size ... | flight-loop builds n, eye moved n ...` (moved > 0 while you push), `world size now ...` while L3 is held, and after the pause menu `steer.log` has `u <field> built 0 frozen 2 restored 1 a .. b ..`. The renderer line still has `NOT COVERED ... mean 0.00%` in flight.

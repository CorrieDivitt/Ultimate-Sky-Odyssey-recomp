# Placeholder cockpit (slice step 4 build, 2026-12-12)

Status: built into a TEST build (`external\ps2-native-recomp\build\native-skyo_vc\ps2run.exe`, game dir `games\skyo_vc`), checked offline by replaying the owner's run-3 pads with offscreen eyes.
`native-skyo_vr` and `native-skyo_vh` were NOT rebuilt or touched. NOT run with the headset. Images in `docs\cockpit_images\` are not checked by anyone but me.
O = observed, I = inferred, G = guess. Design: `docs\HYPOTHESES.md` ("Skeptic 8" design rules, "Owner answers 2"). Builds on `docs\HUD_PANEL_BUILD.md` (flight gate, panel).

## What changed (files)
- `src\vr\vr_cockpit.h` (new, header only): `cockpit_enabled()` (`SKYO_VR_COCKPIT`) and `build_cockpit()`: 148 flat-shaded untextured triangles in one draw. Axes: metres, +x right, +y up, -z forward, origin = the pilot's eye (the game's first-person eye point).
  Parts: a tub with a rim (coaming) 24 cm below the eye and about 1 m wide, walls leaning in to a floor, the fuselage side falling away outside the rim (painted red), a rear bulkhead, a seat back and headrest behind the head, a dashboard in front (shroud 17-20 cm below eye level, a tilted instrument face with a bezel, a blank dark centre display and two blank dials), and a short painted nose / cowl ahead of the shroud (to 2 m).
  Faces are shaded once by their normal against a fixed light (flat), nothing else.
- `src\vr\vr_bridge.h / .cpp`: `SkyoVrCamera.eye_fwd_m` (appended at the end of the struct); the first-person stick offset (the eye's move along the view direction, after the ground clamp) is written into the per-field ring entry by the flight-loop camera build (`rig_offset_eye`), repeated for a field with no build (as the steering angles are), and reset at each vblank. The flight gate of step 3 (`flight_note`, `skyo_vr_fill_steer`) now also runs when `SKYO_VR_COCKPIT` is on (it ran only with `SKYO_VR_HUD`).
- `src\vr\vr_mesh.h / .cpp`: `Mesh.fl_known / fl / eye_fwd_m` (plain copies of the camera words, mesh scale applied to the offset; no change to what is built).
- `src\vr\vr_render.cpp`: cockpit buffer, per-frame show decision and log lines, the cockpit draw in each eye (after the world, before the fade), the HUD panel in the eyes depth-tested when the cockpit is shown. Nothing of this exists when the switch is off.
- Backups `src\vr\*.bak_20261212_cockpit` (= the HUD-panel state). The PNR clone and `tools\pnr_patches\skyo_trial_and_tap.patch` are NOT touched (the patch includes our header from `src\vr`; the new field is at the end of the struct). `tools\build_skyo_vr.sh` unchanged (`SKYO_VR_GAME=skyo_vc`).

## How it works
1. **Anchor.** The cockpit is drawn in the "anchor frame": the game camera BEFORE our steering hook (the same frame the world is rotated back into with `Mesh.anchor`, then placed at the head position of the recentre: `local_from_mesh_`). It never uses `A+0xb0` and never the head pose, so it turns, banks and pitches with the aircraft while the head moves freely inside it. World and cockpit come from the same mesh, so there is no relative lag between them.
2. **Stick offset in first person.** The right stick moves the game's eye forward / back by up to +-0.5 game m (+-0.625 m at world size 1.25). The cockpit must stay on the aircraft, so its place is shifted by that move: cockpit z = seat z + `eye_fwd_m` (O: log line `eye moved forward by -0.625 m (taken out of the cockpit's place)`). Consequence (physical, not a bug): pulling the eye back 0.6 m puts the seat back and headrest in front of it; pushing forward puts it past the dash, looking at the nose (`stick_back_none_forward.png`).
3. **Shown when** the newest mesh is camera mode 2 (`0x283FC0`, recorded at the vblank before the field), AND the flight-loop gate says flight (a flight-loop camera build in the last 3 vblanks), AND the world is not stale. Hidden in chase views (modes 0, 1, 3), menus, hangar, briefing, pause, movies. A log line `cockpit SHOWN / hidden at field N (camera mode m, flight gate ...)` at each change.
4. **Depth.** Opaque, depth test and write on, in the eye's depth buffer after the world (reversed Z, near plane 5 cm; nothing sits nearer than 0.3 m). With `SKYO_VR_HUD_TARGET=eyes` the HUD panel quad is then drawn with a depth test whenever the cockpit is shown, so `SKYO_VR_HUD_DIST` puts it in front of or behind the cockpit (it is also tested against the world: world geometry nearer than the panel hides it; none seen in flight). With `target=quad` (default) the XR quad layer stays on top of everything (known, accepted).
5. The cockpit is drawn before the game's fade, so the fade covers it with the world.

## Switches (env vars; off = previous behaviour, byte-identical, see checks)
| variable | default | effect |
|---|---|---|
| `SKYO_VR_COCKPIT` | 0 | master. 0 / unset: no buffer, no draw, no pipeline, no log line; eye and flat dumps identical to `native-skyo_vh` |
| `SKYO_VR_COCKPIT_Y` | 0 | metres, + moves the cockpit UP relative to the game's eye point (seat tuning) |
| `SKYO_VR_COCKPIT_Z` | 0 | metres, + moves the cockpit FORWARD (away from you) |
| `SKYO_VR_COCKPIT_SCALE` | 1 | size of the cockpit about the eye point (0.05-20) |
| `SKYO_VR_COCKPIT_TEST_ANYMODE` | 0 | test only: any camera mode counts as first person (to test the flight gate offline) |
Log: at start `[skyo-vr] cockpit: ON ... 148 triangles ...`; once a second `cockpit: shown in X of Y display frames this second | newest mesh: field N camera mode M flight yes/no, eye moved forward by .. m`.

## Checks (offline; run-3 pads, `--replay-continue`, offscreen 118 x 118 deg eyes, 1000 x 900 per eye, IPD 64 mm; scratch `build\inv_cockpit\`, `run.sh`, `cmp.py`; images `docs\cockpit_images\`)
| check | result (O) |
|---|---|
| builds | `vr_replay` syntax build clean (one old unused-field warning); `build_skyo_vr.sh` with `SKYO_VR_GAME=skyo_vc`: exit 0 |
| shown only in first person in flight | digital-pad replay 3400-9300: SHOWN at 3363 (mode 2), hidden at 4011 (mode 3), SHOWN 4155, hidden 5713 (mode 3), SHOWN 5943 ... ; in the whole title / menu / intro part (fields 0-3300, modes 0 and 1) 0 of ~33 frames per second shown |
| flight gate alone (mode forced: `ANYMODE=1`, fields 0-3200) | SHOWN exactly at 2954-2969 and from 3077 (the two flight-flagged stretches), hidden in main menu, hangar 2550, briefing 2850 and the pause menu 2970-3076 |
| fixed to the aircraft across banks | fields 4500 / 5150 / 6300 / 6830 / 8870 with view roll 0 / +16 / +28 / -23 / +46 deg (from the view matrix) and a still head: the dash, rim and nose are at the same screen place in all five while the horizon turns (`bank_sheet.png`); the blank display's pixel count 8096 / 8105 / 8102 / 8104 (left eye) varies by < 0.1 % |
| head moves inside it | fake head sweep +-70 deg yaw, +-40 deg pitch, 8 dumps (`head_sweep_sheet.png`): the cockpit is a fixed object seen from the moving head; no slivers or holes (an earlier floor / wall gap was found in the first pictures and fixed) |
| stereo disparity | the dial edges at ~0.7 m: left eye x = 377, right eye x = 350 = **27 px**; predicted focal 300 px x 0.064 m / 0.70 m = 27 px. Second row: 28 px. `stereo_pair_4500.png` |
| z-fighting | none seen at full resolution (inset / bezel layers are 4-12 mm apart at 0.7 m; float depth 32 bit, reversed Z) |
| stick offset | `SKYO_VR_STICK_TEST` (stick down / up from field 3400): log `eye moved forward by -0.625 m` and `+0.625 m` (0.5 m x 1.25 world size, as the steer.log `fwd` column); with +0.625 m the red nose top spans 5 deg to 14 deg below the horizon (picture: 26-74 px below the centre at 300 px focal; predicted atan(0.12/1.375)=5.0, atan(0.12/0.475)=14.2 deg). `stick_back_none_forward.png` |
| HUD against the cockpit (`target=eyes`) | panel at 0.45 m: over the cockpit; 0.85 m: cut by the dash; 1.8 m (default): behind it (the lower HUD parts, speed dial and throttle, partly hidden behind the shroud / nose). `hud_depth_0.45_0.85_1.8.png` |
| seat switches | `COCKPIT_Y=0.1 Z=0.15 SCALE=1.3` moves and resizes it as expected (`seat_offset_vs_default.png`) |
| **switch off = identical** | `SKYO_VR_COCKPIT` unset on the new exe vs the `native-skyo_vh` exe, fields 0-9300: **155 of 155 flat pictures identical, 21 of 21 dump files identical** (eyes, panel, panel coverage at 2550 / 3000 / 3450 / 4500 / 6300 / 7200 / 9150). With the cockpit ON: 155 of 155 flat pictures still identical (the game is untouched), the two menu eye dumps (2550, 3000) identical (nothing drawn), the five flight eye dumps differ by design |
| frame time | game wall ms per field, fields 3450-3990 (4 runs in turn): cockpit off 16.683 / 16.685, on 16.684 / 16.686. Over fields 3400-6300 (one run each): vh 16.717, new off 16.686, new on 16.794 (median 16.66 / 16.66 / 16.65). Renderer record time per second (offscreen, includes the GPU wait), flight seconds: off 0.63 / 1.02, on 0.65 / 0.96 ms; menu seconds 0.32 / 0.32. One earlier pair showed 0.65 vs 2.1 ms in the long runs, which did not repeat in the repeated pairs (machine noise: its menu seconds were affected too, with the cockpit hidden). **No change above 0.5 ms** |
| `SKYO_VR_HUD=0` + cockpit on | works (cockpit SHOWN at 3363, gate runs without the HUD) |

## Not checked / open
- **Headset (never run):** scale and comfort (the owner's question), the seat height and distance (G: eye 24 cm over the rim, dash shroud 17 cm below the eye, 0.62-1.1 m ahead), the nose size, whether the world scale 1.25 makes the cockpit feel too small or large relative to the world (the cockpit is real size and does not follow `SKYO_VR_SCALE`; use `SKYO_VR_COCKPIT_SCALE`).
- The game's first-person eye point (aircraft-local (0,-1,0)) is not a measured pilot position: the cockpit is placed around it by guess; the seat switches exist for this.
- Moving the eye back with the stick (range +-0.625 m) puts the seat back / headrest (at 0.30 m) in front of the eye; forward puts you past the dash. Pulling back by more than ~0.25 game m hides the view behind the seat back. If that is unwanted: smaller `SKYO_VR_STICK_FWD_MAX`, or the seat back removed.
- HUD default placement (1.8 m, centred at head height) is partly behind the cockpit with `target=eyes`; raise `SKYO_VR_HUD_Y` or use the quad layer. With `target=quad` the panel always covers the cockpit (known).
- The depth test of the HUD panel also tests against the world (not only the cockpit): world geometry nearer than the panel hides HUD pixels. None seen in the replay.
- 30 fps flight loop, the ground clamp's effect on the offset (the cockpit uses the actual move after the clamp), the pause detected 2 fields late (the cockpit stays 2 fields into a pause), attract-demo modes 10-16 (cockpit not shown there: mode must be 2), the intro camera (mode 0: not shown).
- Replays used the digital pad for the bank pictures (`SKYO_PAD_ANALOG=0`: the recorded flight); the VR default is analog.
- Whether the game draws anything of the aircraft in mode 2 other than via 0x284000 is unchanged (the aircraft is not drawn in mode 2).

## Build and run (owner, PowerShell)
Already built (`native-skyo_vc`). To rebuild after a change (leaves the other two builds alone):
```powershell
$env:SKYO_VR_GAME = "skyo_vc"
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/tools/build_skyo_vr.sh"
Remove-Item Env:SKYO_VR_GAME
```
SteamVR running, Steam Frame connected and on, then (run 7):
```powershell
$out = "F:\Sky Odyssey\build\vr_owner\run7"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
$env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json"
$env:SKYO_VR = "1"
$env:SKYO_SKIP_INTRO = "2"
$env:SKYO_VR_COCKPIT = "1"             # "0" = no cockpit (as native-skyo_vh)
$env:SKYO_VR_COCKPIT_Y = "0"           # metres, + = cockpit up (try -0.1 .. 0.1)
$env:SKYO_VR_COCKPIT_Z = "0"           # metres, + = cockpit forward (try -0.2 .. 0.2)
$env:SKYO_VR_COCKPIT_SCALE = "1"       # 1 = real size
$env:SKYO_VR_HUD = "1"
$env:SKYO_VR_HUD_TARGET = "eyes"       # the HUD panel drawn into the eyes, depth-tested against the cockpit ("quad" = XR quad layer, always on top)
$env:SKYO_VR_HUD_DIST = "1.8"; $env:SKYO_VR_HUD_SIZE = "1.8"; $env:SKYO_VR_HUD_Y = "0.1"
$env:SKYO_VR_HUD_LOCK = "seat"
$env:SKYO_VR_STEER_ALLMODES = "1"; $env:SKYO_VR_STICK_CAM = "1"; $env:SKYO_VR_SCALE_LIVE = "1"; $env:SKYO_VR_SCALE = "1.25"; $env:SKYO_PAD_ANALOG = "1"
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
$env:PS2_FRAME_LOG = "$out\frames.txt"
$env:SKYO_VR_STEER_LOG = "$out\steer.log"
Start-Process -Wait -FilePath ".\build\native-skyo_vc\ps2run.exe" -ArgumentList "games/skyo_vc/patched/SLUS_201.34 --disc games/skyo_vc/disc.iso --window --game-dir games/skyo_vc --memcard games/skyo_vc/skyo_vc.ps2 --patches games/skyo_vc/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:SKYO_VR, Env:SKYO_SKIP_INTRO, Env:SKYO_VR_COCKPIT, Env:SKYO_VR_COCKPIT_Y, Env:SKYO_VR_COCKPIT_Z, Env:SKYO_VR_COCKPIT_SCALE, Env:SKYO_VR_HUD, Env:SKYO_VR_HUD_TARGET, Env:SKYO_VR_HUD_DIST, Env:SKYO_VR_HUD_SIZE, Env:SKYO_VR_HUD_Y, Env:SKYO_VR_HUD_LOCK, Env:SKYO_VR_STEER_ALLMODES, Env:SKYO_VR_STICK_CAM, Env:SKYO_VR_SCALE_LIVE, Env:SKYO_VR_SCALE, Env:SKYO_PAD_ANALOG, Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE, Env:PS2_FRAME_LOG, Env:SKYO_VR_STEER_LOG
Remove-Item Env:XR_RUNTIME_JSON -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
(The memory card `games\skyo_vc\skyo_vc.ps2` is created on the first run: a new card.) What to do: start a training mission or free flight, press **Select** until you see from the cockpit (camera mode 2; the aircraft is not drawn), fly a minute with some banks and turns, look around and down, push the right stick up / down once (the view moves forward / back through the cockpit), then Select to a chase view (the cockpit disappears) and open the pause menu once.
**ONE question:** In first person, does the cockpit feel solid and stay put around you when the plane banks and turns?

If it worked, `stderr.txt` has `[skyo-vr] cockpit: ON ... 148 triangles ...`, `cockpit SHOWN at field N (camera mode 2, flight gate flight)` when you enter first person, `cockpit hidden at field N (camera mode 1 / 3 / 0 ...)` in chase views and `... NOT flight` in menus / pause, and once a second `cockpit: shown in 3x of 3x display frames this second | newest mesh: ... camera mode 2 flight yes, eye moved forward by x m`. If the cockpit never shows: check `cockpit hidden` lines for the mode and gate they name.

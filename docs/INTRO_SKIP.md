# Intro skip (testing aid): SKYO_SKIP_INTRO

Status: built and measured headless and in a window run on the build PC. The SKYO_VR path was compiled (the build is the VR build), not run with a headset.

**B149:** PC OPTIONS > GAME > INTRO SKIP = OFF / ON writes `SKYO_SKIP_INTRO` = 0 / 2 to `saves\skyo_settings.ini`; default ON; acts from the next start. A file value of 1 shows as ON and is kept until the row is changed.

## What it does
Boot goes: logos (Activision, Cross, XAX, Future Creates, legal text; about 940 fields) -> intro movie (about 3100 fields) -> "Press START" -> title menu (NEW GAME / LOAD GAME).
With `SKYO_SKIP_INTRO` set, the runtime presses Start for you and the game is on the title menu at field ~1220. The switch is off by default: unset or `0` means no code path runs, no log line, same pictures.
Not changed: game logic, the Guide / quick menu behaviour, the VR hooks.

## How (approach 1, input injection; nothing in the game's code)
- PNR has `--press frame:button` and `--replay x.inputs`; the replay files carry state hashes and a start savestate, so they are not a boot script, and `--press` is a command-line list with no hand-back. So: `skyo_skip_intro()` in `runtime\src\system.cpp`, called at each vblank next to `apply_presses()`.
- It sets the Start bit on pad 1 (6 fields down, every 20 fields) from field 900 until field 1500, then releases and stops (log: `pad handed back`). The player's first input after that is not eaten.
- Facts (measured, frame dumps `build\intro_skip\`): the logos ignore the pad (Start+Cross pulsed from field 10 did nothing until ~940). The first Start after the logos skips the intro movie. On the "Press START" screen Start goes on to the title menu. On the title menu Start does nothing, so the game waits there (NEW GAME highlighted); Cross there would take NEW GAME, so the code never presses Cross.
- The stop field is fixed (1500), not read from game memory. Boot is deterministic (same menu picture, hash-identical, headless and in a window run, `frame_01400`).
- Logos cannot be skipped by the pad. Mode 2 therefore also turns off the window run's frame limiter (`host\window.cpp pace()`, the same as `PS2_NO_LIMIT`) until field 1500: the game sees the same fields but they go by in wall time as fast as the PC can. The sound plays out of step during that second or two. An EE-side patch of the logo states (approach 2) was not made.

## Switch
| Variable | Meaning |
|---|---|
| `SKYO_SKIP_INTRO` | unset / `0` off. `1` Start pulses. `2` pulses + frame limiter off until the hand-back field |
| `SKYO_SKIP_INTRO_FROM` | first field of pulsing, default 900 |
| `SKYO_SKIP_INTRO_UNTIL` | hand-back field, default 1500 |
| `SKYO_SKIP_INTRO_PERIOD` | fields between pulses, default 20 (min 7) |

Log lines: `[skyo-skip] SKYO_SKIP_INTRO=N on: ...`, `[skyo-skip] field F: Start down` per pulse, `[skyo-skip] field 1500: pad handed back (X s since the first field)`.

## Measured
| Run | Title menu (NEW GAME / LOAD GAME) | Wall time to field 1500 |
|---|---|---|
| unset (before) | movie ends ~field 4200, "Press START" ~4300, menu only after a manual Start, so ~4350 or later (72 s at 60 fps) | 25 s (60 fps paced) |
| `=1` | field ~1220 (20.3 s) | 25.29 s |
| `=2` | field ~1220 (same picture) | **1.64 s** (window run, RTX 4090) |
Saved by `=1`: about 3100 fields (52 s) and the manual Start. `=2` brings wall time to the menu from ~72 s to ~1.5 s. Switch unset: frames 200, 400, 600, 800 are byte-identical to the build before this change, and the log has no `[skyo-skip]` line.
Pictures: `docs\step2_images\intro_skip_title_menu.png` (the menu, window run, mode 2, field 1400); contact sheets `build\intro_skip\m1_sheet.png` (mode 1), `base_sheet.png`, `long_sheet.png` (before).

## Files
`external\ps2-native-recomp\runtime\src\system.cpp`, `runtime\include\ps2\system.hpp`, `host\window.cpp` (all in `tools\pnr_patches\skyo_trial_and_tap.patch`, backup `...patch.bak_2026-12-12_introskip`), `tools\pnr_patches\README.md`. Build script unchanged.

## Not verified
- With the headset (SKYO_VR=1): compiled, but not run; the VR renderer thread during the fast-forward is untested. Try `=1` first if `=2` upsets it.
- A memory card with a save: the title menu may default to something else; Start still does nothing there by the game's design as seen with a blank card.

## Build and run (owner, PowerShell)
```powershell
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/tools/build_skyo_vr.sh"
```
```powershell
$out = "F:\Sky Odyssey\build\intro_skip\owner"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
if (-not $env:XR_RUNTIME_JSON) { $env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json" }
$env:SKYO_VR = "1"
$env:SKYO_SKIP_INTRO = "2"      # "1" = keep the frame limiter, "" / unset = normal boot
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
Start-Process -Wait -FilePath ".\build\native-skyo_vr\ps2run.exe" -ArgumentList "games/skyo_vr/patched/SLUS_201.34 --disc games/skyo_vr/disc.iso --window --game-dir games/skyo_vr --memcard games/skyo_vr/skyo_vr.ps2 --patches games/skyo_vr/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:SKYO_VR, Env:SKYO_SKIP_INTRO, Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE
Remove-Item Env:XR_RUNTIME_JSON -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
If it worked `stderr.txt` has `[skyo-skip] SKYO_SKIP_INTRO=2 on: ...`, about 30 `Start down` lines, and `field 1500: pad handed back (~2 s since the first field)`; the window shows NEW GAME / LOAD GAME within a couple of seconds and stays there. If the window is minimised or the headset not ready, wall time may differ. ONE question: does the title menu come up and wait for you, and does your first Start/Cross work?

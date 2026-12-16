# Slice step 1, owner run 1 (SteamVR + Steam Frame): why everything stayed black

Owner's report (fact): SteamVR saw it as a VR game, but the headset and the PC game window stayed black. The PC window showed nothing
from the start (no logo, no movie), and the owner closed the window to end the run.

Logs: `build\vr_owner\run1\stderr.txt` (the same as `external\ps2-native-recomp\games\skyo_vr\logs\ps2run_2026-12-12_14-58-54.log`), `frames.txt`.

## Verdict
None of (a)-(d) as stated. **The PNR quick menu opened at frame 0 because of the controller's Guide button, and it paused the game for 70.7 s.
The menu panel could not be drawn because no game picture existed yet, so the window stayed black.** The game reached frame 35 (the boot screens)
and the owner closed the window. The VR renderer itself worked (SteamVR session, 120 fps), but it never got a field to draw.

## Observed (stderr.txt line numbers)
- l.22: `[menu] the quick menu opens (the controller's Guide button) at frame 0; the game waits`. This comes before `[skyo-vr] SKYO_VR on` (l.47),
  so the VR code wasn't running yet. Code: `host\window.cpp:1178-1179` (any Guide button-down opens the menu), `:989`.
- While the menu was open, menu input arrived: `resolution switched live to 3x`, then `4x`, then `1x` (each took 8.7-19 s of shader compiles),
  then `[menu] the quick menu closes (Start) after 70.7 s; the game goes on`.
- Why the window showed nothing: with the WebGPU present, the menu is drawn only by `gpu::present_again()` (`window.cpp:963`), and that returns
  without presenting if nothing has been presented yet: `if (!g_have_previous) return false;` (`runtime\src\gs\gpu\gpu.cpp:6844`).
  At frame 0 nothing has been, so the panel was never shown.
- VR side: l.48-65: SteamVR/OpenXR 2.19.7, swapchains 2 x 2480x2480 (format 43), `headset session running`, states 1 to 5 (FOCUSED), IPD 61.8 mm, recentred.
  l.66 to the end: 79 lines `t=1s..79s xr ~120 fps of 120 Hz`, `wait 0.01`, and **`fields/s 0.0 ... prims/field 0 ... textures received 0` on every line.**
- frames.txt: only 35 game frames. Frame 4 took 8680 ms (`wait_window_ms` 8679), which matches the `1x` shader compile of 8680 ms. Frames 5-35 ran
  at 16.5 ms. The last disc read was `\EDAT\LOGO.AIM`, then `[ee] halted: window closed`. 13 prims drawn in total, so no 3D field ever happened.
- No crash: it ended normally (`stopped after 35 frames ... window closed`). EE threads were waiting on ordinary semaphores (normal for a game at the boot screens).
- The earlier builder runs (14:39-14:51, no controller input) have no `quick menu opens` line.

## Inferred (not proven)
- Headset black: it got 0 fields in the whole run, so there was nothing to draw except the background/clear colour. The renderer loop was not stalled
  (wait 0.01 ms, 120 fps). Whether the clear colour it showed is black when no field has arrived was not checked in code.
- The resolution changes and the Start press were probably made blind by the owner (pressing buttons on a black screen), not on purpose.
- Where the Guide press came from is unknown: the owner pressing the Xbox button (for example for the Steam/SteamVR overlay) or Steam/SteamVR
  sending it. One Guide button-down is enough.

## Still unknown
- What sent the Guide event at start-up.
- Whether the step 1 world appears in the headset: the game never got as far as 3D.

## Cheapest next step
Builder fix (two small changes, each behind a switch that turns it off):
1. `gpu.cpp present_again()`: when no picture has been presented yet, present a cleared surface with the overlay, so the menu can be seen.
2. When `SKYO_VR=1`, the Guide button should not open the quick menu (SteamVR uses the system button). F1 / Select+Start still open it. Log the ignored press.
Then one owner run with ONE question: "Does the game window show the logo and intro as usual, and does the headset show the world once you are flying?"
Before that, ask the owner: did they press the Xbox / Guide button right after starting?

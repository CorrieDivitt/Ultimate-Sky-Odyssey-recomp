# Steering outside flight: what ALLMODES changes, and a gate signal (2026-12-12)

Question: with head steering in ALL camera modes, does anything visibly break outside flight, and does flight gameplay or the HUD change?
O = observed, I = inferred, G = guess. All runs offline in `build\inv_gate\` (copy of `build\inv_views\ps2run.exe` + its patched ELF, identical by `cmp`),
replaying the owner's run-3 pads (`run_2026-12-12_16-24-55_f000000.inputs`, `--replay-continue`), offscreen eyes 118x118 deg. Script: `build\inv_gate\run2.sh <tag> [VAR=..]`
(`FR=<frames>`), compare `build\inv_gate\tools\cmpshots.py`, sheets `build\inv_gate\tools\sheet.py`. Flat pictures = the runtime's `--frames-dir` output every 60 frames.

## A premise that did not hold (O)
The fake head (`SKYO_VR_FAKE_HEAD=sweep`) never moves in mode 0: `src\vr\vr_render.cpp:1526` waits for `mesh_->mode != 0`. In the ALLMODES sweep run (`on`)
the yaw/pitch words are 0.000 in every frame < 3309 (`on\steer.log`). So the earlier "ALLMODES also steers the menus" (ALL_VIEWS_DESIGN.md section 4) only showed the
gate open, never a non-zero rotation in menus. To test menus I used `SKYO_VR_STEER_TEST=fixed:0.8,0.35` (46 deg yaw, 20 deg pitch, every mode, every frame;
`fix\steer.log`: `v 100 0 0.800000 0.350000`), which is what ALLMODES does with a head held turned.

## Runs
| tag | settings | frames |
|---|---|---|
| off | `SKYO_VR_STEER=0` | 9400 |
| on | `SKYO_VR_STEER_ALLMODES=1`, sweep 60/30 deg | 9400 |
| m2 | default (mode-2 gate), sweep | 3400 |
| fix | `SKYO_VR_STEER_TEST=fixed:0.8,0.35` | 4200 |
| watch, wA, wB | m2 + `PS2_WATCH` on 0x57A830 / stack slots 0x1FFFB30 / 0x1FFFB90 | 4200 / 3400 |

`off` vs `m2`: flat pictures identical 0-3360 (O).

## Per screen (flat picture `m2` vs `fix`, same frame; sheet `docs\gate_images\menus_default_vs_steered.png`, screens `screens_identified.png`)
| frames | screen | flat picture with steering | verdict |
|---|---|---|---|
| 0-1020 | logos, legal | identical | PASS |
| 1080-1500 | title + clouds + "Press START" | identical (0x1B5718 does run, see below) | PASS |
| 1740-2100 | NEW GAME / LOAD GAME | identical | PASS |
| 2220-2400 | control type, main menu | identical | PASS |
| 2460-2520 | training menu (rotating plane), lesson list | identical | PASS |
| 2580-2640 | SELECT AIRCRAFT (hangar) | **the 3D aircraft leaves the picture**; text and arrows stay | FAIL |
| 2700-2820 | lesson briefing: 3D map with runway and plane, 2D minimap + text | **3D map turns, plane leaves**; 2D unchanged | FAIL (backdrop is the content) |
| 2940 | NOW LOADING | identical | PASS |
| 3000-3060 | CONTINUE/RETRY/EXIT over the HUD (G: pause menu, mode word 0) | **the 3D yellow-wing cursor behind CONTINUE moves off to the top right**; background turns | FAIL |
| 3120-3300 | mission intro camera, "Take off" | 3D turns, HUD identical | PASS (backdrop) |

Eye render (`docs\gate_images\eyes_default_vs_steered.png`): with steering the briefing map and the intro fill the eyes (default: a small window); the title
has no mesh in the eyes (black) in both.

## Gate signal, verified with log lines (O)
Callers of 0x1B5718 (static scan): 0x100914 (flight loop), 0x10DC24, 0x1339E0, 0x1369E8. Watch of the slot where 0x1B5718 saves `ra` (`sd ra,0x30(sp)`):
- `wA\stderr.txt`: value `0010DC2C` (call at 0x10DC24) in frames **1181-2899** (n=1704): title 3D, menus, hangar, briefing.
- `wB\stderr.txt`: value `0010091C` (call at 0x100914) in frames **2954-2966 and 3077-3399** (n=336): mission start, intro, flight.
- `watch\stderr.txt` (0x57A830 eye copy): no write at all in **2967-3076** = the CONTINUE/RETRY/EXIT menu: the camera is not updated; the last
  (already steered) matrix is reused, which is why its 3D cursor moves. The cave runs only inside 0x1B5718, so no gate on words can undo this (I).

So "0x100914 called this frame" separates hangar/briefing/title (0x10DC24) from flight (O). It does NOT fix the pause-style menu (I: a frozen steered matrix;
G: the same would happen today when pausing in mode-2 flight, not tested).

## Flight
- Gameplay: `off` vs `on` (sweep, all modes), 9400 frames: heading, pitch, posX, posZ identical in every frame (max diff 0) (O, `steer.log`).
- HUD (`docs\gate_images\flight_off_vs_steered.png`, modes 2/3/0/1): compass, timer, ALT, speed, throttle/fuel gauges, text boxes identical; only 3D moves.
  No world-projected markers/rings appear in Training 1 (O), so those are untested.
- Camera modes seen: 0, 1, 2, 3 only; mode 8 / 0x1E never occurred (O). Scripted cameras: the intro (3077-3309) goes through 0x100914 and is steered (O).

## Not reached
Results / mission end, replay viewer, a real pause in mode-2 flight, attract demo, missions with markers, 0x1339E0 / 0x1369E8 callers (and the one-off writer pc 0x133778 at frame 2923).

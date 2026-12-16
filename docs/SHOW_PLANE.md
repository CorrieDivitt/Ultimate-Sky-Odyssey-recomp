# Own aircraft in first person (SKYO_VR_SHOW_PLANE): test build, 2026-12-12

O = observed, I = inferred, G = guess. Exe: `external\ps2-native-recomp\build\native-skyo_vp` (game dir `games\skyo_vp`). `native-skyo_vr` was NOT rebuilt.
Scratch, scripts and pictures: `build\inv_showplane\` (`run.sh <tag> <exe dir> <game> <frames> VAR=..`). Pictures: `docs\showplane_images\`.

## Mechanism (O, patched ELF `games\skyo_vp\patched\SLUS_201.34`, capstone)
- Flight loop: `0x100904 jal 0x1E2A30` (camera dispatcher) -> `0x10090C jal 0x1B53B8` -> `0x100914 jal 0x1F9CD0` (our cave: syscall 0xE0, LookAt 0x1B5718, syscall 0xE1) -> `0x10091C jal 0x1000C0` (draw pass).
- The dispatcher clears word **0x284000** (gp-0x5570) every pass (`0x1E2AA8 sw zero`). The mode-2 camera 0x1E23F0 sets it to 1 (`0x1E24CC`).
- Draw pass readers: `0x12A59C` (flag != 0: skip `0x128FB0`, which kicks a GIF packet at 0x2D4480) and `0x12A170` (draw-bucket loop 0x12A168 starts at bucket 1 instead of 0).
  So **0x284000 = "hide the own aircraft"** is confirmed; bucket 0 is the own aircraft (O: clearing the flag draws it, picture A).
- Other readers, not studied: `0x100238` (guards `0x15C3A8(0x457210)`, which also tests mode == 2 itself), `0x1A55DC` / `0x1AE074` (object handlers in the table at 0x266428 / 0x26653C; skip a block when set), `0x1E2F84`.
- Fix: in syscall 0xE1 (after the camera build, before the draw pass) the host writes 0x284000 = 0 when mode 0x283FC0 == 2. `src\vr\vr_bridge.cpp` `show_plane_after_build`. No pnach / PNR change.
  The object handlers above see 0 in the next pass too (I; effect unknown, nothing odd seen in pictures).
- Note (O): in phase 1 the hook's `record` argument is garbage (a0 after 0x1B5718 returned, e.g. 0x7E), so phase 1 must not test it.

## Where the eye sits (O pictures, I numbers)
- Mode-2 eye = aircraft-local (0,-1,0) for every craft. In the run-3 plane (yellow parasol monoplane; G: OBJJ slot 2, pilot node 133 at z 1.20..1.71, y -0.74..-0.19, y down)
  the eye is ~1.4 m BEHIND the pilot and ~0.3 m above his helmet: picture A shows the wing ahead/above, struts, wheels, cowling and the back of the pilot's head.
- Pilot positions differ per craft (model z of the pilot node: slot 0 -0.6..-0.1, slot 1 -0.2..0.4, slot 3 3.0..3.5, slot 5 5.5..6.0, slot 7 -1.6..-0.8), so one seat offset fits one craft.
- `SKYO_VR_SEAT_Z=1.4 SKYO_VR_SEAT_Y=-0.35` (metres forward / up along the aircraft, eye AND target moved) puts the eye at the run-3 pilot's head (picture F: pilot's back and arms just below).

## Near plane (O)
- Game near plane = float 0x28349C = 1.0 (far 0x2834A0 = 2000), read only by the projection setup (0x1B5BCC, 0x1B5C64). With the eye at the seat and near 1.0 the parasol wing overhead is NOT drawn (picture C);
  our renderer dropped nothing (log `saturated depth 0.0`), so the game does not emit prims nearer than 1 m.
- `SKYO_VR_GAME_NEAR=0.1` (host writes 0x28349C every vblank) -> wing underside, fittings, struts, cockpit rim drawn (pictures D, E). The renderer takes A/B from the game's projection matrix, so depths follow.
  Side effect (O, D vs C same field): distant terrain looks foggier with near 0.1 (G: the game's fog depends on the projection). Applied in menus too.
- Our renderer's near plane: 0.05 m (`vr_render.cpp` `projection(.., 0.05f, ..)`); `SKYO_VR_NEAR_KEEP` not involved.

## Pilot node: NOT done
Not found how to skip one node. Lead (O): bucket entries are 64-byte records at 0x3BC380 + 64*index (index list at 0x2D48F0, counts 0x2D44D0, starts 0x2D4630), drawn by 0x1B9210 / 0x1B97E0 / 0x1B99A8 / 0x1B9758.
Canopy glass: this plane has no closed canopy; not checked on another craft.

## Checks (offline, run-3 pads, offscreen 118x118 deg eyes)
| check | result (O) |
|---|---|
| switch off (`skyo_vp`, final exe) vs `native-skyo_vr`, 4200 fields | 70 of 70 flat shots and 2 of 2 eye dumps byte-identical |
| SHOW_PLANE=1 + SEAT + GAME_NEAR=0.1 + fake head sweep, 7200 fields | no crash, ran to field 7200 at 16.7 ms/field; `show plane: 0x284000 cleared in mode 2 (field 3361 ...)` |
| pictures | `docs\showplane_images\showplane_sheet.png` (A-F, left eye), `eyes_3500_showplane_on.png` (A, both eyes) |

## Switches (all default off)
`SKYO_VR_SHOW_PLANE=1`, `SKYO_VR_SEAT_Y=<m up>`, `SKYO_VR_SEAT_Z=<m forward>`, `SKYO_VR_GAME_NEAR=<game m>`. Log lines: `[skyo-vr] SKYO_VR_SHOW_PLANE=1: ...`, `[skyo-vr] show plane: 0x284000 cleared ...`,
`[skyo-vr] first-person seat offset: ...`, `[skyo-vr] SKYO_VR_GAME_NEAR: ...`. Backup: `src\vr\vr_bridge.cpp.bak_20261212_showplane`.

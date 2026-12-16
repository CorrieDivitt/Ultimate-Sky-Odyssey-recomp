# Close parts of the own plane vanish as the head moves (owner run 9): findings and fix, 2026-12-12

O = observed, I = inferred, G = guess. Exe: `external\ps2-native-recomp\build\native-skyo_vp` (rebuilt 23:05; `native-skyo_vr` NOT rebuilt).
Scratch, scripts, raw dumps: `build\inv_nearparts\` (`run.sh`, `split.sh <tag> <eye yaw> <eye pitch> <game yaw> <game pitch> <field> VAR=..`, `prims.py`).
Picture: `docs\nearparts_images\nearparts_before_after.png`. Reference exe of run 9: `build\native-skyo_vp_ref\` (copy, in the clone).

## Verdict: the GAME drops the triangles, not our renderer (O)
The game does not clip a triangle that crosses its near plane: it drops the WHOLE triangle when a vertex is nearer than the near plane (0x28349C) or behind the camera.
Which triangles that hits depends on where the steered game camera points, so big close triangles (wing underside, cabane struts, the fuselage top under the eye) come and go with the head.

Method: run-3 pads replayed to field 3500 (mode 2, runway), run-9 settings (SHOW_PLANE=1, SEAT_Z=1.4, SEAT_Y=-0.35, GAME_NEAR=0.1, COCKPIT=0), offscreen eyes 80 x 80 deg.
The EYE pose was held fixed and only the GAME camera was steered (`SKYO_VR_STEER_TEST=fixed`), so any change in the picture is a change in what the game emits.
- Eye 60 deg left: game camera at 60 deg left vs 40 deg left: the black wing underside is missing in its left part and the wing's yellow top shows through (picture A vs B). Both runs are inside the game's clip (60 x 60 deg half-angles, `v 3500` line).
- Per-triangle dump (new diagnostic `SKYO_VR_PRIM_DUMP=<field>,<file>`, `out\c_L60_*.prims`), triangles matched in the unsteered frame: every near triangle that has a vertex with w < 0.1 or w <= 0 in the other camera is absent there
  (60->40: 19 + 8 of 27; 60->80: 44 + 52 of 96; 40->60: 16 + 3 of 19). No emitted vertex ever lies on the near plane (min w 0.118-0.177): nothing is clipped, it is dropped.
  Example: underside triangle idx 3950 (rgba 010101), vertices w 0.095 / 0.440 / 1.462 in the 40-deg camera -> not emitted.
- Even with game = eye (A) a wedge of the wing underside is missing; looking forward (D) the fuselage top under the eye is missing (its rear vertices are 0.4 m BEHIND the eye),
  so the "open cockpit" with the pilot's arms seen in run 9 is that hole. The decking sits 0.15-0.22 game m below the eye (prim dump `out\e_0_0_pb.prims`).
- Ours ruled out (O): `vr_mesh.cpp` skips at field 3500: saturated-depth 0; the 5-36 "constant Z and Q" skips per field (also in run 9 stderr) are degenerate
  single-point untextured prims (Q 1.0, far away), not plane parts. Our near plane 0.05 m is below the game's 0.1 game m (x1.25). The widened clip covers the eye (NOT COVERED 0.00%).

## Fix: SKYO_VR_PULLBACK=<game m> (default off)
`vr_bridge.cpp` `pullback_after_build` (phase 1 of the flight-loop camera build, after the steering, mode 2 only): adds D to the view matrix translation z (0x57A600 [14], 0 in the stock game).
The game camera then sits D behind the real eye on its own view axis: everything in front of the eye has w >= D, so nothing visible crosses the near plane.
`vr_mesh.cpp` reads the field's own view translation from `cam->view[12..14]` and takes it off every 3D vertex (not the sky). Frozen screens get the unmoved matrix back (`g_pb_last`).
0x579FC0 is left as the game made it (G: its users want the orientation only; not checked).
- O: with D = 1.0 the wing underside is complete for game cameras 40 / 60 / 80 deg left (C), the struts are whole looking up 70 deg (F), the fuselage top under the eye is drawn (E).
- O: no back-face culling by the game (the yellow wing top shows from below in B), so moving the game camera back does not change which faces are drawn.
- Visible consequence (O; CORRECTED B21: wrong, aircraft 0-7 have a modelled cockpit with floor and panel, see COCKPIT_LAYOUT.md): the model has no cockpit opening; with the fix the closed fuselage top fills the lower view (E). Owner's call.
- Still dropped (I): triangles with a vertex more than D behind the eye plane (e.g. long panels when looking backwards). D = 2 would cover more (untested).

## Checks (quick)
| check | result |
|---|---|
| build | `SKYO_VR_GAME=skyo_vp tools\build_skyo_vr.sh`, rc 0 (log `build\inv_nearparts\build2.log`); includes the coordinator's right-stick range edit (vr_bridge.cpp:210, untouched) |
| switch off vs run-9 exe, 4200 fields, fixed steer | 7 / 7 flat shots and 18 / 18 eye + panel dumps byte-identical |
| PULLBACK=1.0 + fake head sweep, 7200 fields | no crash; `emulation halted (frame limit reached)`, `shutdown: threads joined` |

Log lines when on: `[skyo-vr] SKYO_VR_PULLBACK=1.00: first-person game camera moved back ...`, `[skyo-vr] pull-back: view z translation 1.000 written (field ...)`,
`[skyo-vr] pull-back seen in the mesh of field ...: view translation 0.000 0.000 1.000 taken off the depth`. Steer log `c` lines show `... 0 0 1 1` as the last view row.
Backups: `src\vr\vr_bridge.cpp / vr_mesh.cpp / vr_mesh.h / vr_render.cpp .bak_20261212_nearparts` (vr_render.cpp unchanged).

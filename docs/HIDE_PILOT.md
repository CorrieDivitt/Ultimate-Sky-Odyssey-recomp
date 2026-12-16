# Hide the pilot figure in first person (SKYO_VR_HIDE_PILOT), 2026-12-12

O = observed, I = inferred, G = guess. Exe: `external\ps2-native-recomp\build\native-skyo_vp` (rebuilt; `native-skyo_vr` NOT rebuilt).
Run-10 exe kept: `build\native-skyo_vp_run10\` (in the clone). Scratch: `build\inv_pilot\` (`run.sh <tag> <exe dir> <frames> VAR=..`, outputs `out\`).
Pictures: `docs\pilot_images\pilot_before_after.png` (left = pilot drawn, right = hidden), `pilot_lookdown_before_after.png`.

## Mechanism (O, patched ELF, capstone)
- Draw-pool entries: 512 x 64 bytes at 0x3BC380. +0 flags, +4 = bucket + 0x100, +8 = node record, +0xC = the node's primitive list, +0x10 = its CXM model header.
- 0x129FA8 (called from the draw pass, 0x12A5B0) sorts active entries into buckets (counts 0x2D44D0, starts 0x2D4630, index list 0x2D48F0).
- 0x12A168 draws each entry of a bucket: 0x1B9210 (matrix) then 0x1B9758 / 0x1B97E0 / 0x1B99A8 (and 0x1B9868 for flag 0x20000).
  Each walks the list as `u16 type, u16 count, ...` and **stops at the first count 0**. So one pool entry = one model NODE. The hypothesis holds: per-node draw.
- The bucket lists are built inside the draw pass, i.e. AFTER our hook (syscall 0xE1), so editing them from the hook does not work. The fix edits the model's list instead.

## Which node is the pilot (O, model data: OBJJ.AMD + all of OBJ.AMD)
Rule: a node list with exactly 64 primitives = 21 of type 3 (triangles) + 43 of type 11 (quads), using 66 distinct vertices, bbox 0.35-0.75 m on every axis.
It matches exactly 7 nodes in all models: OBJJ 0 n124, 1 n89, 2 n133, 3 n18, 5 n15, 6 n0, 7 n31 (two variants: 0.48x0.55x0.51 and 0.50x0.59x0.53). Nothing in OBJ.AMD.
OBJJ 4, 8 (no pilot figure) and the UFOs 9, 10 (96-prim aliens) do not match, so nothing is hidden on them.

## Fix (`src\vr\vr_bridge.cpp` `hide_pilot_after_build`, `hide_pilot_vblank`)
After each flight-loop camera build in mode 2 (after `show_plane_after_build`): scan the pool for bucket-0 entries (own aircraft), test each list with the rule above,
and set the first group's count of the match to 0 (original type / count saved). Put back when the camera build sees mode != 2, or when no build happened for 6 fields
(menus, hangar), and only if the word is still ours (type same, count 0). A mission load that rewrites the model triggers a new search.

## Checks (offline, run-3 pads, run-10 settings incl. SHOW_PLANE, SEAT, GAME_NEAR 0.1, PULLBACK 1.0)
| check | result (O) |
|---|---|
| build `SKYO_VR_GAME=skyo_vp tools\build_skyo_vr.sh` | rc 0 (log `build\inv_showplane\build_pilot.log`), includes the coordinator's FP_HEIGHT edit |
| HIDE_PILOT=0, new exe vs run-10 exe, 3800 fields | 6/6 eye + panel dumps and 6/6 flat shots byte-identical |
| HIDE on, 7200 fields | no crash (`shutdown: threads joined`); hide at 3361 / 4153 / 5941, restore at 4009 / 5711 (mode changes) |
| which node | pool entry 89, list 0x1F383F6, model 0x1EE7400, bbox 0.50 x 0.59 x 0.53 m |
| field 3550, eye pulled back 1.4 m by stick, pitch -15 | pilot's arms / body in front of the eye gone; 8264 -> 8157 prims (107 = 21 + 43 x 2) |
| at the seat (SEAT_Z 1.4) | pilot not visible with or without the fix (the closed fuselage top covers him; dumps identical) |
| FP height: `SKYO_VR_STICK_TEST=3550-3650:1,0` | steer `o` line `h` 0.000 -> 0.842 at field 3652 (rises) |

## Not checked (U)
Only the run-3 aircraft is in the recordings (bbox says it is an OBJJ 1/6/7-type pilot, a biplane in the pictures, not slot 2 as SHOW_PLANE.md guessed).
Other aircraft rest on the model-data rule. Other users of the primitive list (none seen besides the four draw routines) not searched. Pause in mode 2 restores after 6 fields (G: harmless).

## Switch
`SKYO_VR_HIDE_PILOT` (default = 1 when `SKYO_VR_SHOW_PLANE=1`, else no effect; `=0` draws the pilot). Log lines: `[skyo-vr] SKYO_VR_HIDE_PILOT=1: ...`,
`[skyo-vr] hide pilot: pilot node hidden in first person (...)`, `[skyo-vr] hide pilot: pilot drawn again (...)`, or `hide pilot: no pilot node found ...`.
Backup: `src\vr\vr_bridge.cpp.bak_20261212_pilot`.

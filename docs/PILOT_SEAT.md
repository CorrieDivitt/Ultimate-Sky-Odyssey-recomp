# Pilot hide + seat per aircraft (I3, 2026-12-14)

O = observed, I = inferred, G = guess. No src\ change. Exe `external\ps2-native-recomp\build\native-skyo_vf` (built defaults: SHOW_PLANE, HIDE_PILOT, SEAT 1.4/-0.35, GAME_NEAR 0.1, PULLBACK 1.0).
Scratch (scripts): `<scratch>\i3\` (`run_i3.sh`, `figs.py`, `eyes.py`, `k.py`, `ramnode.py`, `sheet.py`). Runs: `build\inv_perf\out\i3_*` (RAM at the end in `ram.bin`).
Pictures: `docs\pilot_seat_images\` A-D (left eye, 90 deg, field 7600).

## How the helper runs chose the plane (O)
Run-15 pad replay + two place-1 patches (held every frame) in the run's copy of patches.txt: `1 00283F24 4 <n>` (current aircraft index, gp-0x564C) and `1 00283FC0 4 2` (camera mode 2).
RAM at the end: 0x283F24 = n, mode 2, and the hide-pilot log names node 124/89/133/18/15/0/31 for n = 0/1/2/3/5/6/7: **aircraft index n = OBJJ slot n** (was a guess, now O for 0-7).
Model always at 0x1EE7400; pool entry i = node i (record 0x38FF50 + 0x150*i).

## K offset: zero (O)
Each node record +0xD0 = world rotation (rows equal the attitude ap+0xB0, max diff < 0.02) + translation relative to the aircraft position ap+0x30. In aircraft axes the pilot node's
translation equals its file origin exactly for slots 0, 1, 2, 3, 5 (e.g. Shinden node 18: (0,-0.100,2.550) both). So **model frame = aircraft frame (x right, y down, z nose), origin ap+0x30**.
The eye in our code is (0, -1 - SEAT_Y, SEAT_Z) in that frame (`vr_bridge.cpp:382-388`). Today's 1.4/-0.35 = slot 2's (Pulse jet) head; SEAT_PER_AIRCRAFT.md's "contradiction" is resolved: no offset.

## Table (aircraft frame, m; eye = head top + 0.11 down, head-cap centre + 0.07 forward = GUESS of the eye inside the head)
| n | aircraft | pilot node (prims) | head top y | head z | SEAT_Z | SEAT_Y | picture |
|---|---|---|---|---|---|---|---|
| 0 | Bf-109 | 124 (64) | -0.65 | -0.44 | -0.37 | -0.46 | B: canopy frame, panel |
| 1 | Swordfish | 89 (64) | -0.63 | -0.02 | 0.05 | -0.48 | C: upper wing, panel |
| 2 | Pulse jet | 133 (64) | -0.74 | 1.34 | 1.41 | -0.37 | B (same as today) |
| 3 | Shinden | 18 (64) | -0.97 | 3.12 | 3.19 | -0.14 | B, D |
| 4 | Shinden-Kai | **19 (37 = 8 tri + 29 quad, 36 verts, 0.48x0.36x0.51)** | -0.75 | 3.37 | 3.44 | -0.36 | B, C, D |
| 5 | Stealth | 15 (64) | -1.79 | 5.62 | 5.69 | 0.68 | B, D |
| 6 | Me-262 | 0 (64) | -0.96 | -1.03 | -0.96 | -0.15 | C |
| 7 | F4U | 31 (64) | -1.08 | -1.40 | -1.33 | -0.03 | B |
| 8 | Autogyro | none: node 10 (149 prims) is the rotor mast, not a pilot; the grey bubble is node 1 (1 group, type 11, 20 quads), hidden in first person (B23, `SKYO_VR_HIDE_BUBBLE`, docs\COCKPIT_LAYOUT.md "Autogyro, corrected") | - | - | 0.55 | -0.42 | seat inside the bubble: docs\pilot_seat_images\b23_autogyro_*.png (the earlier -1.30 / 0.56 row was wrong) |
| 9/10 | UFOs | 11 aliens (96 each) | - | - | open | open | C: eye at alien 0 is inside a grey structure: WRONG, keep stock eye |

## Answers
1. Why hide misses: the rule wants exactly 64 prims (21+43), 66 verts. Shinden-Kai's pilot is a different, smaller figure (node 19, 37 prims): log `no pilot node found` (runs i3_p4/s4/k4). Picture D: Kai today shows the pilot's shoulders/arms looking down; with node 19's count zeroed (patch `1 01EF8A4A 2 0`, RAM checked: 0x1EF8A48 = 3,0) they are gone. Slots 8-10 have no 64-prim figure (by design per owner). No plane has two pilot nodes; canopy and pilot are separate nodes (Kai canopy = nodes 3/15).
2. Why Shinden/Kai/Stealth fail: one seat (slot 2's) for all (A: Shinden/Kai eye 1.8-2 m behind the head inside the fuselage, Stealth 4.3 m behind; Bf-109/Swordfish eye 1.4-1.8 m AHEAD of the head, on the cowling). The stick reaches +-2.5 m at 0.5 m/s (`vr_bridge.cpp:246`): Stealth (+4.29 m) cannot be reached (O, arithmetic); Shinden/Kai need +1.8/+2.0 m (reachable but slow; Kai's pilot then fills the view: G). Not near clipping: with the per-plane seat, PULLBACK 1.0 and near 0.1 the canopy frames and panels draw in all 8 planes (B, C).
3. Cheapest design: offline table keyed by 0x283F24 (n 0-8): pilot node index + SEAT_Z/SEAT_Y; hide = zero the first count of pool entry `node`'s list, guarded by a prim-count check (64 or 37). SEAT_Z/Y env become a trim on top; stick offsets unchanged. Runtime alternative (node +0xD0 translation + list bbox) gives the same numbers but costs more code.

## Not checked (U)
Owner view in the headset; eye height comfort (0.11/0.07 are guesses); ground clamp (`vr_bridge.cpp:402`) may lift a seat lower than the stock eye while on the ground; missions other than run 15's; the RAM eye at the end read (0,-0.81,1.32) where (0,-0.65,1.40) was asked (unexplained, G: one-field lag at speed).

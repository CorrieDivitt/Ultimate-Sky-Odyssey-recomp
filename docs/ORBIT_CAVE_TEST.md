# Orbit / eye-offset cave: offline test (2026-12-12)

Question: does a fixed eye offset injected before 0x1B5718 (hook at the flight loop's `jal 0x1B5718`, 0x100914) move both the picture and the culling correctly, without accumulation or gameplay effects?
Bar: skeptic 9 rec 4 (pre-recorded). O = observed, I = inferred, G = guess.

**Verdict: PASS on accumulation, culling, flight state and the 0x57A090 delta. The ground condition fails only in the "3 m down" case, where the eye goes below the terrain (expected; this sizes the clamp).**

## Method (scratch, build\inv_orbit only)
- Copies of `build\inv_views\ps2run.exe` (same bytes, `cmp`), its patched ELF, patches.txt, card and the owner's run-3 inputs. Disc: `external\ps2-native-recomp\games\skyo_aot\disc.iso`.
- Problem (O): translated code calls 0x1B5718 directly (`recomp\codegen.cpp:365` `call_to`), so changing the jal in RAM does nothing. The main-loop function 0x100450..0x1009F0 is a thread entry
  (thread parameters at 0x2847E0 set at 0x100A34..0x100A78), so the dispatcher starts it. With `PS2_INTERP_RANGE=100000,1009F0` it runs in the interpreter, which reads RAM (`runtime\src\interp.cpp:399`).
  The hook `jal 0x100010` at 0x100914 and the cave go in as per-frame patches (place 1). The cave sits in `_start`'s body at 0x100010, which runs once at boot.
- Cave variants (`build\inv_orbit\gen_cave.py`, checked with capstone). The cave changes record+0x10 IN PLACE, then `j 0x1B5718`:
  `base` (no offset), `side` (+5 m world X), `down` (+3 m world Y; Y points down), `orbit` (eye rotated 90 deg about the target in XZ: e' = t + R90(e - t)),
  `dist` (e' = t + 1.5(e - t): +5.0 m in modes 1/3, +2.5 m in mode 2, +6..19 m in mode 0).
- `build\inv_orbit\run.sh <tag> <variant>`: as in `inv_views\run.sh` plus `SKYO_VR_STEER_ALLMODES=1` (fake head sweep from field 3300), `PS2_TRACK=57A090,7B8`
  (the record 0x57A680 eye and target, 0x57A090, 0x57A830). The `ground` run is `base` with `PS2_TRACK=3764F8,70` (P+0x558 plane Y, P+0x5B8 ground Y, P+0x5C4 height).
  Analysis: `ana.py`, `nc.py`, `sheet.py` in the same folder.
- Coverage (O): frames 3300-6300 give mode 0 177 fields, mode 1 149, mode 2 2565, mode 3 110. **The bar's ~600 fields per mode is not reachable with these inputs.**

## Results (O, all frames 3300-6300 against `base`, same run conditions)
| check | side | down | orbit | dist |
|---|---|---|---|---|
| eye - base eye | exactly (5,0,0) m every frame, all modes | exactly (0,3,0) | — | — |
| eye-target distance | — | — | equal to base (diff 0.000 m), all modes | ratio 1.49999..1.50000 every frame, all modes |
| target vs base | 0.0000 | 0.0000 | 0.0000 | 0.0000 |
| 0x57A830 = record eye | yes (max diff 0.0000) | yes | yes | yes |
| flight (heading, pitch, posX, posZ) vs base | Δ0 | Δ0 | Δ0 | Δ0 |
| NOT COVERED, flight seconds (t>52) | 0.00% except 1 stall second* | 0.00% | 0.00% | 0.00% |

- **No accumulation through mode 0's smoothing**: in every mode the offset eye stays a fixed function of the game's own eye that frame.
- `base` (interpreted main loop) against `inv_views\allmodes` (fully translated): flight Δ0 over 3001 frames, same mode frames.
  So the interpreter does not change the game.
- 0x57A090 delta: with a constant world offset it is identical to base (0 differing frames). With orbit/dist the largest per-frame |delta| inside a mode is 1.26/1.58 m (base 1.43).
  There are bigger jumps only on mode-change frames (cuts), and base has those too (e.g. 5758: 34.3/44.1 vs 25.4 m). No spikes otherwise.
- *`base` second 102 (mode 2) and `side` second 104 (mode 0) show NOT COVERED 3-4% mean. Those seconds ran only 32-36 fields, with write->first draw up to 322-335 ms:
  a host stall while three runs shared the machine. `base` has no offset, so this is not caused by the offset (I).
- Pictures: `docs\orbit_images\shots_all.png` (flat, steered; columns base/side/down/orbit/dist) and `docs\orbit_images\eyes_dump.png` (VR eyes).
  In side, orbit and dist there are no ground holes or missing terrain. The aircraft is seen from the side and from further away in modes 0/1/3.

## Ground ("3 m down", O)
- On the runway (plane Y -81.46, ground Y -80.00, height 1.46 m), the down-shifted eye is 0.63 m above the ground under the plane in mode 1, and **0.55 m BELOW it in mode 2** (817 mode-2 frames below).
- With the eye under the ground, the game draws no ground there. You see the sky and the mountain sides, or the **sea plane** under the terrain
  (`shots_all.png` down 3420/3900; `eyes_dump.png` down 4100 mode 0: water instead of runway).
  In mode 0 at 4100 the eye is under the terrain behind the plane, even though the ground under the plane is lower. A clamp must query under the EYE.
- The game's terrain query (O, 0x1E26D8, mode 0's clamp): it takes record 0x57A680+0x10 plus (a0, a1, a2) and calls 0x168490(x,y,z); if that returns non-zero,
  ground Y = 0x169090(eye y), and if ground-a1 < eye.y it writes record+0x18 = ground-a1. G: calling 0x1E26D8(0, margin, 0) in the cave after the offset would clamp our eye; this is untested.

## First person (mode 2) with an offset
- No aircraft model is visible in any mode-2 picture: dist (2.5 m behind), orbit (about 7 m to the side) or side (`shots_all.png` 3420/3900/6000; `eyes_dump.png` 6000).
  In modes 1/3 the same offsets show the plane. I: the aircraft is hidden in mode 2 (consistent with 0x284000 = 1, which is not checked).
  The head sweep could also have pointed the view away; this is not excluded frame by frame.

## Not checked
Sound listener and other 0x57A820 readers (only player A's flight words were compared), HUD markers, scripted cameras (other 0x1B5718 callers), changing offsets (stick motion), 600 fields per mode.
For production the hook must be translated (pnach through port.sh) and must not depend on PS2_INTERP_RANGE.

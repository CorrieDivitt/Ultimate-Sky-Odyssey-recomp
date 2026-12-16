# Which view matrix does the world draw use? (2026-12-12)

Hypothesis: "0x57A600 is written more than once per frame, so the vblank value is not the world's camera."
**Verdict: REFUTED.** 0x57A600 is written by ONE LookAt per frame, before the frame's VU1 (group-1) draws, and that value is the one
VU1 holds while the world is drawn. The 6420 "camera does not match the prims" result and the 6900 "-2.7 deg ground roll" were
**artefacts of our analysis** (tools\tap_analyse.py), not of the game. O = observed, I = inferred, G = guess.

## Instrumentation (clone `external\ps2-native-recomp\`, `runtime\src\gs\gs.cpp`, marked `SKYO_TAP camsrc`, off unless `SKYO_TAP_CAM=1` and `SKYO_TAP` set)
- At each tapped primitive: if EE RAM 0x57A600 / 0x57A0C0 (view x clip) / 0x57A000 (local -> clip) changed, a stderr line
  `[skyo-cam] f <field> seq <prim#> path <GIF path> <addr> <16 floats>`; at VU1 (path 1) prims where the path changed or 0x57A000 changed,
  VU1 data memory -> `vu1_<field>_<seq>.bin`. At each vblank in range: `[skyo-cam] vblank <f> mode <*0x283FC0> 57A600 <16 floats>`.
- Combined with PNR's own write watch `PS2_WATCH=57A600,40 PS2_WATCH_REGS=1` (memory.cpp; no rebuild). Single thread (`--frames-dir`), so
  stderr order = emulated order. Note: the watch's `pc` is stale in generated code; `ra` is the last call's return address.
- Runs (Git Bash, outputs in `build\camsrc\`):
```bash
cd "/f/Sky Odyssey/build/camsrc/run6420" && SKYO_TAP=. SKYO_TAP_FRAMES=6418-6423 SKYO_TAP_CAM=1 PS2_WATCH=57A600,40 PS2_WATCH_REGS=1 \
  ../../pnr/build/native-skyo_tap/ps2run.exe ../../pnr/games/skyo_tap/disc/SLUS_201.34 --disc ../../pnr/games/skyo/disc.iso \
  --memcard nopress.ps2 --frames 6426 --frames-dir shots --frame-every 1000 > out.txt 2> err.txt
# run6900: SKYO_TAP_FRAMES=6898-6903, --frames 6906.  vu6420: SKYO_TAP_FRAMES=6418-6421, --frames 6423, no PS2_WATCH (adds vu1_*.bin)
```
- Analysis: `tools\camsrc_vu1.py` (EE matrices found in VU1 memory), `tools\camsrc_seg.py` (rigid fit per seq segment),
  `tools\camsrc_ground.py` (flat-triangle normals vs matrix up), scratch `build\camsrc\q.py` (fixed VU1 slots).

## Results
1. **Writes per frame (O, err.txt).** Frames 6400-6426: every frame exactly 20 word stores to 0x57A600-63F: LookAt 0x1b53e8 (returns to
   0x1B56E0 = called from 0x1b5688, the roll path) then the rotZ rewrite (ra 0x1B56F0). Camera mode 0x283FC0 = **10**.
   Frames 6880-6906: one LookAt per frame (returns to 0x1B55AC = 0x1b5560, the up-vector path, 16 words); 480 earlier frames used the roll path.
   Mode = **14**. No other writer of 0x57A600 in either window.
2. **Order (O).** vblank f -> LookAt write of frame f -> first VU1 prim of field f (seq 1) -> ... -> vblank f+1. The 0x57A600 value at every
   VU1 prim of field f = the value read at vblank f+1. (tap naming: `prims_f` goes with `ram_{f+1}`.)
3. **VU1 holds that matrix (O).** In every `vu1_<f>_*.bin`, VU1 qw 1008 = EE 0x57A000 as logged at that prim, i.e. built from frame f's
   0x57A600 (x clip 0x57A9F0, x model 0x579F80). For the world, 0x57A000 = 0x57A0C0 (model = identity). Copies of the PREVIOUS frame's
   0x57A0C0 at qw 348..920 at seq 1 are leftovers of field f-1's last batches (they are overwritten by seq 96). One far object
   (seq ~2786-2813) is drawn with 0x57A000 = [-1.40625, ~0, ~0 ...] (camera-fixed: no view rotation) (O); G: sky/backdrop layer.
4. **6420 re-checked (O).** Prims seq 139-2579 (2440 prims, 1575 matched, depth 7..14): rotation 6419->6420 **0.7038 deg**, axis (0, .837, .548),
   resid median 0.001; RAM (vblank 6420->6421) 0.7033 deg same axis: **difference 0.0012 deg**. The camera-fixed far object (15 matched prims,
   depth 298..837) rotates 0.004 deg. tap_analyse `lag` fits all matched prims unweighted in one Horn fit; the 45 far vertices dominate the
   centred covariance, so it reported "0.002 deg" (I). That was the "prims are rigid" result.
5. **Ground roll re-checked (O).** Area-weighted normals of textured 3D triangles within 5/10 deg of world up, using the matrix of the same frame:
   6420 tilt 0.00 deg, roll diff +0.00 deg; 6900 tilt 0.01 deg, roll diff -0.00 deg (+0.18 deg at 20 deg window: slopes). So up in the prims =
   up in 0x57A600 to ~0.01 deg. The -2.7 deg came from the earlier ground-plane fit (I: it included non-flat terrain).
6. **6900:** prims vs RAM rotation agree to 0.002-0.007 deg (motion 0.005 deg/field: cannot separate offsets by rotation; the order in 2. does).

## Reliable camera source for the VR layer
- **0x57A600 as left by the LookAt of frame f (after the rotZ in the roll path), read any time between that write and vblank f+1** is the
  world camera of field f. Hook point: before `jal 0x1cdb48` at 0x1B55B4 (0x1b5560) and 0x1B56F8 (0x1b5688) — one call per frame.
- Per-object local->clip is 0x57A000 (uploaded to VU1 qw 1008 in this scene); a camera-fixed layer exists and must not get head rotation
  applied as world geometry (G: needs its own treatment).

## Not checked
VU1 microcode actually reading qw 1008 (I: from data, not code); absolute yaw (only relative yaw + write order); other camera modes than 10 and 14;
the identity of the camera-fixed object; PCSX2 timing (PNR only).

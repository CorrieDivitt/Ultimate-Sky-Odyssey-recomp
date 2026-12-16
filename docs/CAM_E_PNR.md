# Camera-yaw test and the black demo frame on PNR (2026-12-12)

Images and logs: `build\pnr_camE\` (baseline build untouched in `build\pnr\build\native-skyo`).

## Build (patched variant, separate output)
Git Bash, from `external\ps2-native-recomp` (PATH = llvm-mingw bin, CXX=x86_64-w64-mingw32-clang++.exe):
```bash
mkdir -p games/skyo_camE && cp -r games/skyo/vu0 games/skyo/vu1 games/skyo_camE/
bash scripts/port.sh skyo_camE "/f/Sky Odyssey/build/pnr/games/skyo/disc.iso" --native-only --no-explore \
  --pnach "/f/Sky Odyssey/build/pnr_camE/SLUS-20134_CD213E68_camyaw_TEST.pnach"
```
- Output: `build\pnr\games\skyo_camE\` (disc.iso is a hard link to the existing copy, no new 2.3 GB copy), `build\pnr\generated\skyo_camE\`,
  `build\pnr\build\native-skyo_camE\ps2run.exe`. Log `build\pnr_camE\port_camE.log`: "11 patches, 11 of them in the executable".
- The cave was translated as code: `generated\skyo_camE\unit_0049.cpp` label `L_00225750` (ra->t1, a0->t2, f12=0.5, rotY 0x1CD898 with
  a0=a1, then tail-jump to 0x1CDB48); both callers in `unit_002D.cpp` now enter it. rotY (0x1CD898) only clobbers t0, so t1/t2 survive.
- No source edits to the clone in this step.

## Runs (headless, software GS, no presses, 7200 frames, a frame every 30)
```bash
cd build/pnr_camE/base_nopress && PS2_PEEK=57A600,40 ../../pnr/build/native-skyo/ps2run.exe ../../pnr/games/skyo/disc/SLUS_201.34 \
  --disc ../../pnr/games/skyo/disc.iso --memcard nopress.ps2 --frames 7200 --frames-dir shots --frame-every 30
cd build/pnr_camE/cam_nopress && PS2_PEEK=57A600,40 ../../pnr/build/native-skyo_camE/ps2run.exe ../../pnr/games/skyo_camE/patched/SLUS_201.34 \
  --disc ../../pnr/games/skyo/disc.iso --memcard nopress.ps2 --frames 7200 --frames-dir shots --frame-every 30
```
Without presses the attract sequence is: intro FMV to ~4200, title, then the REPLAY demo (red triplane/biplane) from ~6150.

## Q1: does a yaw after LookAt turn picture and culling? VERDICT: confirmed (for terrain and the objects seen)
OBSERVED
- Patch took effect: 0x57A600 at frame 7200, base row0 = (0.2667, 0.2606, -0.9279), patched (-0.2108, 0.2606, -0.9421); row1 (0, 0.9627, 0.2705)
  -> (0.1297, 0.9627, 0.2373); the Y column is identical. Both rows are turned by 28.6-28.7 deg in the X/Z columns = 0.5 rad about camera Y.
  The two runs are in step (same Y column, same scene per frame).
- Pairs `build\pnr_camE\pairs\{base,cam}_nopress_0NNNN.png`, sheet `pairs\sheet_6120_7200.png`: the view is turned (aircraft moves from centre
  to the right edge) in all demo frames 6300-7200.
- Terrain fills the image to both edges in every patched frame; no empty/clear-colour wedge. Newly visible content on the turned side:
  the left canyon wall in 6900/7020, a tree group at the top left of 6600 (`pairs\cam_6900_6600_full.png`).
INFERRED / limits
- Frames are 30 apart, so short pop-in at the edges can't be judged from these. Not tested: horizontal FOV vs 29 deg (whether the turned-in side
  lies wholly outside the old frustum), camera modes other than the demo chase camera, pitch/roll offsets.

## Q2: why is run2 frame 4500 black with "Demonstration"? VERDICT: the game's own fade-in, not a PNR fault
OBSERVED (re-run with run2's input schedule, every 10 frames; `build\pnr_camE\q2\run2sched_044x0..04660.png`, `q2\sheet_4300_4650.png`)
- 4400 title dims, 4450-4490 "NOW LOADING" screen, 4500-4540 black scene with the caption at full brightness,
  then the scene fades in. Mean brightness of the upper 80 %: 4550 0.1, 4560 0.3, 4570 0.8, 4580 2.4, 4590 14.6, 4600 30.9.
- Cross pressed at 4600 (run2 schedule) ends the demo: 4610 scene and caption dim (18.4 / 21.9), 4620 black, 4630 "NOW LOADING", then title.
  This is why run2 never showed the demo in flight.
- Same black-then-fade at the demo start in the no-press run (6240 nearly black with caption, 6300 full scene).
- run2.log: no errors; REPLAY0.DAT and SO.MPD opened, then MENU0.AIM again (return to title).
INFERRED: the black frame is the gradual fade-in at the start of the demo; whether real hardware shows the same timing is not checked (no PCSX2 run).

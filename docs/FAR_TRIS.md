# Far "missing triangles" (owner run 14): investigation 2026-12-13, INCONCLUSIVE (budget used)

Scratch `build\inv_tris\` (run_vf.sh = inv_far script on the run-14 pads `rec14.inputs` + card snapshot; ana.py). Offline replays of skyo_vf, SKYO_FAR=8000, NO_FOG=1.
Images: `docs\far_images\tris_eye_6000.png`, `tris_eye_6000_zoom.png`, `tris_eye_6687.png`.

## Findings first
- OBSERVED: the holes reproduce offline. Field 6000 left eye: sky shows through the beach/sea on the right side, sawtooth (stair-step) edge, plus small
  sky specks at the left edge and near the cliffs (`tris_eye_6000_zoom.png`). The replay diverges from the owner's run at frame 15/135 (`[replay] DIFFERENT`) but
  tracks it closely (same flat-skip peaks at 6560-6750 in both logs).
- H1 REFUTED. Settings proven: B log `SKYO_FAR_VU0=0 ... 22DCF0 = 3000.0`, C log `SKYO_FAR_VU0=1 ... VU0 micro memory 8000 x2, 9000 x1`, both `0x2834A0 = 8000.00`.
  B and C w-stats are identical to the single prim in every 600-mesh window (e.g. mesh 6000: big n=12029615 in both). Code: draw fn 0x1C0C48 draws if VU0
  result (min w, or 3000 = rejected) <= far (0x1C0C90-0x1C0C9C), so with far 8000 and FAR_VU0=0 the 3000 marker can only ADD prims, never remove them.
- H3 (our drops) REFUTED for the dumped fields. SKYO_VR_PRIM_DUMP at 6687: only 508 prims skipped, all "constant Z and Q" alpha billboards at w 1984-1995 m;
  at 6000: 13 skipped, all fully degenerate (3 identical vertices, w 8018, Z=1). No terrain prim at 2-8 km skipped. Host depth is D32_SFLOAT reversed Z
  (vr_render.cpp:625, 751) with far 20000: precision is not a plausible cause.
- H4 PARTLY: VU1 group 1 trivially rejects all-out quads (FCOR, vu_group01.txt 0x0F8-0x150) and sends partly-out ones to a subroutine (0x15B0, probably a
  clipper, not read). Vertices pile up at w 8000-8025 with Z=000001 (217 vs ~65 per 25 m bin): the game clips at the far plane, it does not drop whole triangles there.
- GUESS (not proven): the holes are NOT at the far plane: from ~500 m altitude the hole sits ~11 deg below the horizon, i.e. ~2-3 km away, with cliffs
  behind it drawn. By my eye-to-game screen mapping the game DID send terrain prims (tbp 1a40, w 1.2-1.4 km) over that screen spot, which would point at our
  reconstruction; but that mapping ignores pullback/scale/seat offset and is unverified.

## Not checked
Chunk residency at that spot (other investigator); terrain LOD seams; stock-far picture of the same spot; flat game picture without fog.

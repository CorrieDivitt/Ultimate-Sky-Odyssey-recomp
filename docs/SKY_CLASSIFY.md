# Sky classifier test (2026-12-13): sky re-labelling is NOT the cause of the far holes seen offline

Switches (src\vr\vr_mesh.cpp, default off, skyo_vf build only; backup vr_mesh.cpp.bak_20261213_sky): `SKYO_VR_SKY_DEBUG=1` (old-sky prims with all w < 0.99*far -> world geometry, solid magenta),
`SKYO_VR_SKY_BAND=1` (old-sky prim stays sky only if Z == 320 (the measured cloud/sky Z) or all w >= 0.99*far; else normal world drawing). Replays: build\inv_tris\out\{sA,sB,sC} (SKYO_FAR=8000, FAR_VU0=0, NO_FOG=1, rec14 pads, 7300 frames). (sB_w / sC_w = first try with a w band 1200..2200: moved 80% of the clouds to the world, rejected.)

## Findings first
- Both switches took effect (log `[skyo-sky] SKY_DEBUG=.. SKY_BAND=..` every 600 meshes; A has no such line = off).
- Counters (sums over 600 fields; they count ONLY prims the old test `tme && same Z && Q differs` called sky): sky-classified 65k-204k (~110-340 per field); with w < 0.99*far: 98-100% of them;
  of those, Z == 320 : 117k-130k (about 80% of the total). So the old test's sky set is mostly the real sky dome/cloud layer, which has w << far too (Q puts it at ~1.4-1.9 km), so "w < far" does NOT separate terrain from sky.
- B (magenta): the WHOLE sky turns magenta (images), nothing on the mountains/terrain at fields 6000, 6600, 7200. No terrain-like magenta seen. So the debug mode can't distinguish sky from terrain by w alone; use Z.
- C (Z == 320 rule): non-320 prims moved to the world: 11k-69k per 600 fields (~20-115 per field); sky and clouds look identical to A at 6000, 6600, 7200 (no broken sky).
- The hole: A at field 6000 shows sky specks right of the beach and at the cliff base (sky_A_B_C_6000.png); C shows the SAME holes. So re-labelled prims are not what causes it. At 6600 and 7200 (inside the spike) A and C show no obvious hole at all, and the flat shot shows fog-covered mountains (game's own fog, so not comparable).
- Verdict: lead REFUTED for the 6000 hole (C fills nothing); the ~20-115 non-Z320 "sky" prims per field are a small side population (could be terrain; C now draws them as world, harmless in the pictures). The hole's cause remains open.

## Not checked
Whether those non-320 prims are terrain (no colour test separate from the sky ones: B magenta was swamped by the Z==320 set); a PATH1 prim dump of the hole at 6000 in the flat game picture; headset behaviour.

Images: docs\far_images\sky_A_B_C_6000.png, sky_A_B_C_flat_6600.png, sky_A_B_C_flat_7200.png (panels A | B | C | flat PNR shot).

# HUD classifier (skeptic 10 rec 1), 2026-12-12: run-3 flight PASS; attract demo FAIL only on the known feedback fan

Rule under test: "in flight, the PATH3 prims after the last PATH1 prim of a field are the HUD, and only the HUD".
Bar (refined by the coordinator BEFORE the windowed runs): a post prim fails if it is depth-tested with Z < 0xFFFF00, is feedback, is on a
non-main FRAME, or moves with steering. Post prims depth-tested at the Z ceiling (Z >= 0xFFFF00, GEQUAL) are the always-on-top HUD and pass.
O = observed, I = inferred.

## Verdict per window (O; `build\inv_hudclass\out\<tag>\fields.tsv`, every field of the window classified flight by the gate)
| window (fields) | flight fields | post per field | Z<0xFFFF00 depth-tested | feedback | non-main FRAME | moved by steering | verdict | image |
|---|---|---|---|---|---|---|---|---|
| run 3, 3450-3600 | 151 / 151 | p3x1 p1xN p3x251 | 0 | 0 | 0 | 0 of 151 fields | PASS | `class_w3450_f3500_matte_*.png` |
| run 3, 7200-7350 | 151 / 151 | p3x~250 | 0 | 0 | 0 | 0 | PASS | `class_w7200_f7250_matte_*.png` |
| run 3, 9150-9300 | 151 / 151 | p3x~180 | 0 | 0 | 0 | 0 | PASS | `class_w9150_f9200_matte_*.png` |
| attract, 6800-6950 | 151 / 151 | p3x10 | **4** | **4** (the same 4) | 0 | 0 | FAIL (known fan) | `class_a6800_f6850_matte_*.png` |
| attract, 26000-26150 (steer off only) | 151 / 151 | p3x10 | **4** | **4** (fan) | 0 | not measured | FAIL (known fan) | `class_a26000_f26050_matte_*.png` |
Run-3 windows and attract 6800: 0 PATH3 prims between PATH1 runs. **Attract 26000: 12-22 PATH3 POINTs between two PATH1 runs in every field**
(field 26000: untextured, (Cs-Cd)*As+Cd, A 0x14, ZTE GEQUAL, Z 321, spread over the screen 15..631 x 4..219; I: the mid-3D points of HUD_LAYER, a
particle/rain effect; they are not post prims, so the rule does not take them as HUD, but a path filter would lose them from the world). The add/sub pair is at A = 0 in every window field.
Steered attract 26000 (`out\a26000_on`): no data. The run stopped at frame 7413 with `[ee] stopped ... window closed` (not by this investigation, as far as I know).

The 4 failing prims in the attract demo (field 6800 seq 4645-4648; same in all 151 fields): TRIFAN, textured from TBP 0x8C0 (the other frame buffer),
`fbk 1`, (Cs-Cd)*As+Cd, A 0x70, Z 16,000,000 (0xF42400), GEQUAL: the radial previous-frame blend of docs\FEEDBACK_PRIMS.md (already dropped by decision).
The other post prims there: Z-only sprites (ZTST ALWAYS, Z 1), the add/sub pair (Z 0xFFFFFE, A 0), 2 caption sprites (TBP 0x1A40, Z 0xFFFFFF, box 64,197-578,213).
The attract demo shows no flight HUD, only that caption. The attract matte covers the whole screen because the fan is in it.

## Steering (O)
Steering on = `game\patches_steer.txt`: the cave's yaw/pitch words 0x1F9CC8 / 0x1F9CCC held at 0.8 / 0.35 rad every frame through a place-1 patch.
That is the stand-in for `SKYO_VR_STEER_TEST=fixed:0.8,0.35`, which only works with SKYO_VR=1, and SKYO_VR forces the memory-only tap (gs.cpp:1172), so no dump files.
Difference: no clip widening. The steering took effect: same field, PATH1 counts and x spread differ off/on (3500: 4184 vs 1031 prims; 7250: 1048 vs 1826;
9200: 2464 vs 1859; 6850: 4913 vs 1165; `p1diff.py`). Post prims: same count, type, TBP, attr and positions (minus XYOFFSET) in every field of every window (`diff.py`).
The replay reports `[replay] DIFFERENT ... checkpoint at 15` with the patch on (I: the patched RAM words change the checkpoint hash). The flight gate matched in both.

## Field parity (O, `w3450_off` 3450/3451)
All 251 post prims have **identical raw vertex XY**. XYOFFSET Y is 0x7908 then 0x7900, so "vertex minus XYOFFSET" differs by exactly 8 (0.5 line) between consecutive fields:
37,399 static prim pairs show y±8 over the 3450 window (16,023 at 7200, 24,553 at 9150; the rest are changing numbers/messages). So a HUD target should use raw XY
(or subtract a fixed offset), not XY minus each field's XYOFFSET, or the HUD will shake by half a line.

## Classification (O)
Gate = `PS2_WATCH=1FFFB90,4`, `0010091C` written that frame (0x1B5718 called from 0x100914). Run 3: flight frames 2954-3600, 2954-7350, 2954-9300 in the windows' logs
(4287 / 6237 writes; pause 2967-3076 excluded per docs\STEER_GATE.md). Attract: 6180-6950 (771 writes), so the attract demo goes through the same flight call.
Earlier partial dump (`out\rep3_off`, `rep2_off`, `rep_off`): 2550 hangar = PATH1 non-flight (p3x6 p1x2125 p3x36); 3000 pause = non-flight
(p3x1 p1x2902 p3x188, sub A 0x52); 2400 main menu = no PATH1; 2954-2966 / 3077-3084 flight with the subtractive sprite fading
(A 0x80->0x74, 0x05->0). Field 2850 and the title were not dumped. No class counts over a whole run: only windows were dumped.

## The long-dump crash (O)
- File-dump tap runs WITHOUT `--frames-dir` died with wgpu "Parent device is lost" (once "Buffer still mapped") after 1-900 dumped fields
  (frames 938, 2451-3452), on DX12 and Vulkan, with or without SHADOW or PS2_WATCH. The same run without the tap ran to the end (`out\ctl_notap`, exit 4).
- With `--frames-dir <dir> --frame-every 300` (as in the HUD study) all 10 windowed dumps ran to the end (`chain.log`). I: some readback state set up by `--frames-dir` keeps the tap's per-vblank `display()` readback (gs.cpp:1617) safe; NOT verified in code.
- **Memory mode (`SKYO_TAP_NODUMP=1` + SHADOW + FEEDBACK, the VR build's tap mode, no files), whole run-3 replay 0-9400: no crash, exit 4** (`out\mem_rep`).

## Method / files (scratch `build\inv_hudclass\`)
`run.sh` (switches TAPF, SHOTS, WATCH, NOTAP, MEMTAP, NOSHADOW, BACKEND), `chain.sh` + `win2.txt`, `classify.py`, `diff.py`, `p1diff.py`, `matte.py` (uses tools\hud_layer.py `matte`), `prune.py`.
Exe copy of `build\inv_hud\ps2run.exe`; game dir copy of `build\inv_gate\game` (ELF + patches identical to `games\skyo_vr` by `cmp`).

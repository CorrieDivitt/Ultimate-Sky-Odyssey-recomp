# PNR vertical jitter at PS2_SCALE=2 (2026-12-12)

Owner fact: `PS2_SCALE=2` + `PS2_LOOK=sharp` looks close to PCSX2 on the title menu but jitters up and down.

## Cause (PROVEN from code and headless frame dumps)
- The game draws its two display buffers with different XYOFFSET Y fractions: in our PNR run FBP 0x46 is drawn with fraction 8/16
  (n + 0.5) and FBP 0x0 with 0/16 (log lines `[skyo-field] ... shown FBP 0x46, XYOFFSET Y fraction 8/16` / `FBP 0x0, ... 0/16`,
  `build\fieldjitter\on\err.txt`). This matches the XYOFFSET 0x7900/0x7908 pair in `build\gsdump\20261212004956_analysis.txt:275-290`
  (the PCSX2 dump pairs them with the opposite buffers; that dump is another moment, not checked further).
- The display pass (`runtime\src\gs\gpu\gs.wgsl` `display`, row `gid.y / 2`) shows every field at the same height. At 2x, half a field
  line is exactly one inner row, so the half-line buffer appears one inner row (2 output rows of 896) higher: a 30 Hz bounce.
- Measured (title logo screen, frames 5000-5007, headless `--frames-dir`, display-pass readback 1280x896,
  script `tools\field_jitter_measure.py`): reference build `build\native-skyo` gives shifts 0,+2,0,+2,... output rows with
  MSE 0.00 at the best shift, i.e. the two fields are the same picture moved by exactly 2 rows.
- At 1x the fields are NOT a shifted copy (best shift 0, MSE 362): they sample different lines, so a shift cannot fix 1x (a weave would).
- Not proven: that the window's 50/50 field blend (`blit.wgsl`), which is symmetric, still shows the bounce. Guess: uneven presents
  (a picture shown twice or dropped) expose it. The fix removes the offset itself, so it should not matter.

## Fix (behind a switch, off by default)
`SKYO_FIELD_FIX=1`: gs.cpp `kick` notes the XYOFFSET Y fraction of the last shape drawn into each FRAME base; `present()`/`display()`
pass `fraction x scale / 16` (rounded down) inner rows in bits 8+ of display param 7; gs.wgsl moves the field down by that many.
Files: `runtime\src\gs\gs.cpp`, `gpu\gpu.hpp`, `gpu\gpu.cpp`, `gpu\gs.wgsl` (in `tools\pnr_patches\skyo_trial_and_tap.patch`).
Not applied in the experimental card path (`PS2_GPU_HW=1`). Build: `external\ps2-native-recomp\build\native-skyo_sharp`.

## Measurements (same frames 5000-5007, PS2_SCALE=2)
| Build / switch | Shift vs frame 5000 (output rows) | Vertical detail (mean abs row diff) |
|---|---|---|
| native-skyo (reference) | 0,+2,0,+2,0,+2,0,+2 | 2.466 |
| native-skyo_sharp, switch off | same; pixels bit-identical to reference | 2.466 |
| native-skyo_sharp, SKYO_FIELD_FIX=1 | 0,0,0,0,0,0,0,0 (MSE 0.00) | 2.465 / 2.466 |
With the switch on, each frame equals the switch-off frame moved down 2 rows (max pixel diff 0), or unchanged: sharpness is untouched.
At 1x the switch changes nothing (frames 5000-5003 bit-identical on vs off).

## Owner comparison (one question)
```powershell
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
# A: 2x sharp, no fix (expect the jitter you saw)
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; .\build\native-skyo_sharp\ps2run.exe --disc games/skyo/disc.iso --window --game-dir games/skyo --memcard games/skyo/skyo.ps2; Remove-Item Env:PS2_SCALE, Env:PS2_LOOK
# B: same with the fix
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; .\build\native-skyo_sharp\ps2run.exe --disc games/skyo/disc.iso --window --game-dir games/skyo --memcard games/skyo/skyo.ps2; Remove-Item Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX
```
ONE question: on the title menu (ADVENTURE ... EXIT), is B still sharp and has the up/down jitter gone?
Proof the switch is on in B: the log has `[skyo-field] SKYO_FIELD_FIX on: ... moved down 1 inner rows`.

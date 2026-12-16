# Feedback prims over the whole attract demo + Skeptic 6 re-score (2026-12-12)

Bar (Skeptic 6, HYPOTHESES.md, unchanged): feedback prim = TEX0.TBP0 range overlapping any FRAME/DISPFB range of the last 2 fields.
Cost unchanged (mean <= 4 ms, p95 <= 8 ms, locked 60 fps); accuracy: excluded + scored where feedback alpha = 0, no worse than the
prototype's data under the same mask vs the same GPU picture, +0.5. OBSERVED unless marked INFERRED/GUESS.

**Verdict: cost PASS; counts: 3 kinds (2 real, 1 likely false positive); accuracy FAIL as written (2.00 vs 1.00 + 0.5), but on a
10-pixel mask, which is degenerate (see below).**

## Counter (gs.cpp `skyo_tap::fb`, off unless `SKYO_TAP` + `SKYO_TAP_FEEDBACK=1`)
Every drawn prim: its FRAME range (FBP, FBW, PSM, height = SCISSOR.SCAY1+1) joins this field's list; a textured prim is feedback if
TBP0 + (TBW x TH in pages of its PSM) overlaps a FRAME range of this or the previous field (fields with prims), or DISPFB1/2
(height DH+1 / MAGV+1 + DBY). Byte 6 of the prim record = 1 for feedback. stderr: `[skyo-fb] field N feedback k of n prims | kinds`,
`[skyo-fb] new kind ...`, `[skyo-fb] summary ...` every SKYO_TAP_STATS fields. Range sizes are page-rounded estimates (not the UVs used).

## Whole attract cycle (windowed GPU, no input, `--frames 40000`, 675 s, exit 0; `build\tapcost\feedback_on\stderr.txt`)
| fields | per field | kind (ALPHA, PRIM, TBP0) |
|---|---|---|
| 4204, 23554, 34794 (1 field each, title appearing) | 514 of 517 | 0x44, TRIFAN, 0x1A40 (T8, 256x128) |
| 6180-18463 (12,284), 25553-29704 (4,152), 36765-39998 (3,234, run ended) | 4 | 0x44, TRIFAN, 0x8C0 / 0x0 alternating each field |
Totals at field 39795: 19,470 fields with feedback, 79,410 feedback prims, 3 kinds. No other kind anywhere (FMV, title, 2+ demo flights).
- 0x8C0/0x0 = the radial previous-frame blend (TEX0 0x2281288C0 / 0x228128000), in **every field** of every demo flight seen.
- 0x1A40 (INFERRED false positive): `build\texcache\run4204fb`: at 4204 the 514 title-glyph fans (attr 0x5D, vertex alpha 0x80) are
  flagged; at 4205 the same TBP/prims, same FRAME 0xA0046 scissor 223, are not. Fields 4202-4203 drew nothing, so the "previous field"
  was an earlier one (GUESS: an FMV FRAME 480 lines tall reaches 0x1B80 > 0x1A40). 0x1A40 is the host-upload slot (TAP_TEXCACHE).

## Cost (`build\tapcost\feedback_on_fields.txt`, frames.txt; earlier runs `shadow_on`, `shadow_off`)
| frames | wall mean / p95 / max ms | >25 ms | tap mean / p95 / max ms |
|---|---|---|---|
| 6800-7000 feedback on | 16.685 / 16.73 / 16.74 | 0 | 1.18 / 1.29 / 3.75 |
| 6800-7000 shadow on (earlier run) | 16.685 / 16.73 / 16.74 | 0 | 1.19 / 1.30 / 3.81 |
| 6180-18463 demo, feedback on | 16.683 / 16.73 / 16.96 | 0 | 1.06 / 1.44 / 5.89 |
Hitches (28 frames > 25 ms) only in FMV stretches (0-3400, 20400-23500, 31600-34600), tap ~5-6 ms there; the earlier shadow_on
run had the same in 0-4000 (7 vs 9 frames > 25 ms; shadow_off 1). Not a flight cost.

## Re-score of field 6900 (`tools\feedback_score.py`; tagged dump `build\texcache\run6900fb`; prototype `build\tap\run6900`;
picture `build\texcache\run6900\shown_6902.ppm` = the GPU picture of TAP_TEXCACHE; output `build\texcache\feedback\score_6900.txt`)
Tagged: 4 prims (seq 4184-4187); prim streams identical to the prototype's apart from texture hashes.
Feedback fans cover all 143,360 px; As 0..111; **As = 0 on 10 px only** (the fan centre).
| | mean |d| (n) |
|---|---|
| excluded, masked **[BAR]** | **2.00** (10 px) |
| prototype data, masked **[BAR ref]** | **1.00** (10 px) -> limit 1.50 -> **FAIL** |
| same with integer source alpha (GS-like; diagnostic `--int-alpha`) | 2.00 vs 2.00 (pass) |
| excluded, unmasked | 7.63 |
| prototype data, unmasked | 4.00 |
| including, shadow texture, unmasked | 63.21 |
| including, prototype texture, unmasked / masked | 4.00 / 1.00 |
Diagnostic masks (not the bar): As <= 8: 918 px, 2.11 vs 1.21; As <= 16: 3,298 px, 2.79 vs 1.79.
The 1.00 vs 2.00 gap on the 10 px comes from tap_analyse blending with float alpha (0 < As < 1 still moves the colour by 1); with integer
alpha it disappears. The mask is degenerate: the effect has As > 0 on 99.99 % of the screen, and leaving it out costs ~3.6 mean |d|.

## Surprises
- The GPU picture of frame 6902 differs between two identical runs (11 % of bytes, mean 2.65, max 124) though EE cycles match:
  scores against `run6900fb\shown_6902` are 10.46 / 7.55 unmasked. Only same-picture comparisons are valid.
- Dump-mode run again panicked at shutdown (wgpu), after the frame limit; files complete.

## Commands (Git Bash)
```bash
cd "/f/Sky Odyssey/external/ps2-native-recomp/build/native-skyo_tap" && PATH="$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin:$PATH" ninja ps2run
cd "/f/Sky Odyssey/external/ps2-native-recomp" && env PS2_FRAME_LOG="F:/Sky Odyssey/build/tapcost/feedback_on/frames.txt" PS2_PRESENT_LOG=1 SKYO_TAP=mem SKYO_TAP_NODUMP=1 \
  SKYO_TAP_SHADOW=1 SKYO_TAP_FEEDBACK=1 SKYO_TAP_STATS=600 "SKYO_TAP_TIMES=F:/Sky Odyssey/build/tapcost/feedback_on_fields.txt" timeout 900 ./build/native-skyo_tap/ps2run.exe \
  --disc games/skyo_tap/disc.iso --window --no-record --game-dir games/skyo_tap --memcard "F:/Sky Odyssey/build/tapcost/feedback_on/card.ps2" --frames 40000 2> "F:/Sky Odyssey/build/tapcost/feedback_on/stderr.txt"
SKYO_TAP="F:/Sky Odyssey/build/texcache/run6900fb" SKYO_TAP_FRAMES=6898-6903 SKYO_TAP_SHADOW=1 SKYO_TAP_FEEDBACK=1 timeout 600 ./build/native-skyo_tap/ps2run.exe \
  --disc games/skyo_tap/disc.iso --window --no-record --game-dir games/skyo_tap --memcard "F:/Sky Odyssey/build/texcache/run6900fb/card.ps2" --frames 6906
cd "/f/Sky Odyssey" && python -I tools/feedback_score.py build/texcache/run6900fb build/tap/run6900 build/texcache/run6900/shown_6902.ppm 6900 build/texcache/feedback [--int-alpha] [--thr N]
```

## Owner player-flight run (PowerShell; logs in `build\feedback_flight`)
```powershell
$out = "F:\Sky Odyssey\build\feedback_flight"
New-Item -ItemType Directory -Force $out | Out-Null
$env:SKYO_TAP = "mem"; $env:SKYO_TAP_NODUMP = "1"; $env:SKYO_TAP_SHADOW = "1"; $env:SKYO_TAP_FEEDBACK = "1"; $env:SKYO_TAP_STATS = "600"
$env:SKYO_TAP_TIMES = "$out\fields.txt"; $env:PS2_FRAME_LOG = "$out\frames.txt"
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
Start-Process -Wait -NoNewWindow -FilePath ".\build\native-skyo_tap\ps2run.exe" -ArgumentList '--disc games/skyo_tap/disc.iso --window --no-record --game-dir games/skyo_tap --memcard "F:/Sky Odyssey/build/feedback_flight/card.ps2"' -RedirectStandardOutput "$out\stdout.txt" -RedirectStandardError "$out\stderr.txt"
Remove-Item Env:SKYO_TAP, Env:SKYO_TAP_NODUMP, Env:SKYO_TAP_SHADOW, Env:SKYO_TAP_FEEDBACK, Env:SKYO_TAP_STATS, Env:SKYO_TAP_TIMES, Env:PS2_FRAME_LOG
Select-String -Path "$out\stderr.txt" -Pattern "\[skyo-fb\]" | Select-Object -Last 20
```
Start a mission promptly from the title (the attract demo has feedback in every field), fly >= 2 min, close the window.
ONE thing to look for: are there `[skyo-fb] field` lines with tbp 0x8C0/0x0 in your flight's frame range, and did you see a blur/glow at the screen edges then?

# PNR picture sharpness vs PCSX2 (2026-12-12)

Question: why PNR's windowed GPU build looks softer than PCSX2 at the same 640x448 native resolution, mostly in menus and mostly vertically.
Static reading of `external\ps2-native-recomp` (pinned b33a00b) plus PNR's own old frame dumps. No runs, no source edits.

## Cause (PROVEN from code and data)
1. **Sky Odyssey runs in field mode, and PNR shows each 224-line field line-doubled.**
   - `runtime\src\gs\gs.cpp:2614`: `halved = (SMODE2 & 3) == 3` (INT=1, FFMD=1).
   - `runtime\src\gs\gpu\gs.wgsl:545-548` (display pass): when halved, output row y reads source row `y / 2`. No per-field half-line shift.
   - Data: `external\ps2-native-recomp\games\skyo\shots\frame_00300/01500/03000.ppm` are 640x448 and **224 of 224 row pairs are identical**
     (checked with a script), so halved is true for this game.
   - The game draws alternate fields with a half-line Y offset (XYOFFSET 0x7900 / 0x7908), also in the menu
     (`build\gsdump\20261212004956_analysis.txt:275-290`; `docs\GS_DUMP_ANALYSIS.md:21`). The menu logo texture is 640x295 for a 640x148 sprite
     (`GS_DUMP_ANALYSIS.md:67`), so each field samples every other texture row.
2. **PNR then averages the current and previous fields 50/50 ("blend").**
   - `runtime\src\gs\gpu\gpu.cpp:6643-6644`: `blend = src.halved && g_have_previous && same size && !PS2_NO_DEINTERLACE`; passed as blit word 4 (`:6650`).
   - `runtime\src\gs\gpu\blit.wgsl:67, 138-156, 224-231, 284-290`: every look averages current and previous field pixel by pixel.
   - Effect: both fields are line-doubled *without* the half-line shift, then averaged, so each output line pair is the mean of two adjacent
     448-space lines. Vertical detail is that of 224 lines with a 2-tap box blur. A proper weave (rows of field A on even lines, field B on odd)
     would keep 448 lines of detail. **PNR has no weave mode.**
3. Smaller contributors (proven present, size of effect not measured):
   - Default look is `sharp_edges` (look 5; `host\keymap.hpp:44`; owner's `games\skyo\keys.ini` says `look = sharp_edges`): Catmull-Rom
     enlargement + light sharpening + FXAA-style edge smoothing (`blit.wgsl:101-199, 241-264`). The edge smoothing blends along slanted edges (text).
   - Non-integer scale: 640x448 into a 960x720 viewport (`gpu.cpp:6647-6649`, 4:3 fit of 962x720) = 1.5x by 1.607x.

## Guesses (NOT checked)
- PCSX2 at 1x with its default deinterlacing (Automatic) weaves or adaptively blends the two fields, so its 640x448 keeps both fields' rows. Not verified in PCSX2 source or settings.
- PS2_SCALE=2 should recover most vertical detail: each field is then rendered at 448 rows internally. Not tested.

## Existing switches (no rebuild needed)
| Switch | Code | Effect |
|---|---|---|
| `PS2_LOOK` = crisp, crisp_edges, soft, soft_edges, sharp, sharp_edges (0-5) | `host\window.cpp:1885-1888` | Enlargement filter for this run, not written to keys.ini. `sharp` = no edge smoothing; `crisp` = hard square pixels. F2 cycles it live (and writes keys.ini). |
| `PS2_SCALE` = 1-4 | `host\window.cpp:1893-1905` | Internal resolution. Also F1 quick menu. |
| `PS2_NO_DEINTERLACE` = 1 (any value) | `gpu.cpp:6643` | Turns the field blend off: one line-doubled field per picture. Expect a 1-line up/down jitter of text and edges at 60 Hz (fields are offset by half a line). Diagnostic, not a fix. |
| `PS2_SHARP_2D` = 0/1/2 | `gpu.cpp:5175-5177` | Filter of upscaled 2D art; only matters at PS2_SCALE > 1. |
| keys.ini `look`, `scale`, `sharp_2d` | `host\keymap.cpp:271-292` | Persistent forms of the above. |
No switch gives a true weave. No CRTC merge issue applies: only one read circuit is shown unless both are on with ALP 0xFF (`gs.cpp:102-129`).

## Owner comparison (one run per block; close the window between)
```powershell
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
# A: default (reference)
.\build\native-skyo\ps2run.exe --disc games/skyo/disc.iso --window --game-dir games/skyo --memcard games/skyo/skyo.ps2
# B: blend off (expect sharper lines but jitter)
$env:PS2_NO_DEINTERLACE = "1"; .\build\native-skyo\ps2run.exe --disc games/skyo/disc.iso --window --game-dir games/skyo --memcard games/skyo/skyo.ps2; Remove-Item Env:PS2_NO_DEINTERLACE
# C: 2x internal resolution, no edge smoothing
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; .\build\native-skyo\ps2run.exe --disc games/skyo/disc.iso --window --game-dir games/skyo --memcard games/skyo/skyo.ps2; Remove-Item Env:PS2_SCALE, Env:PS2_LOOK
```
ONE thing to look at: the title menu text (ADVENTURE ... EXIT). Is B sharp but jittering up/down, and is C as sharp as PCSX2 without jitter?

## VR relevance
The 2D/HUD layer comes from PNR's GS in our design. The softness is made in two places: the field blend (in the window blit,
`blit.wgsl`) and the line doubling (in the display pass, `gs.wgsl:545`). A VR compositor that reads PNR's display output inherits the
224-line limit. Options for later (decisions, not done): render at PS2_SCALE 2; or write a field-parity-aware weave (needs the field
parity from CSR FIELD, which the display pass does not use now). Any such change must sit behind a switch.

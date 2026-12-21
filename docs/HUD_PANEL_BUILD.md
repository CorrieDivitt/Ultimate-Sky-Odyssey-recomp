# Flight HUD on a panel, menus flat (slice step 3 build, 2026-12-12)

Status: built into a TEST build (`external\ps2-native-recomp\build\native-skyo_vh\ps2run.exe`, game dir `games\skyo_vh`), checked offline by replaying the owner's run-3 pads.
`build\native-skyo_vr` (the all-views build) is untouched. NOT run with the headset: the XR quad layer path (swapchain, layer, SteamVR alpha handling) has never executed.
O = observed, I = inferred, G = guess. Design: `docs\HUD_LAYER.md`, `docs\HUD_CLASSIFY.md`, skeptic 10 (`docs\HYPOTHESES.md`).

## What changed (files)
- `src\vr\vr_bridge.h/.cpp`: flight gate per field (`SkyoVrCamera.flight_valid / flight`, filled by `skyo_vr_fill_steer`). Flight = the flight loop's camera build (the cave around the call at 0x100914, system calls 0xE0/0xE1) happened in the interval that drew the field or in one of the 2 before (a 30 fps flight loop is covered; pause / menus have no build). Independent of the steering switches. Logs `[skyo-vr] game state: field N is FLIGHT ... / NOT flight ...` at each change.
- `src\vr\vr_mesh.h/.cpp`: `build_mesh` also builds the panel (`Mesh.panel`, `Mesh.fade`, `Mesh.flight`, `Mesh.hud`) from the records that were dropped before.
- `src\vr\vr_render.cpp`: panel render pass + image, quad-layer swapchain and pass, panel-in-each-eye path, fade in the eyes, offscreen dump `panel_<field>.ppm` / `panelA_<field>.ppm`, log lines.
- `src\vr\shaders\world.vert / world.frag` + regenerated `vr_shaders_spv.h` (new modes behind push constants that are 0 for the world: nothing changes for the world draws).
- `tools\hud_panel_compare.py` (the leftover from the stopped attempt: reviewed, kept, one line added), `tools\hud_panel_sheet.py` (new, picture helper).
- Backups `*.bak_20261212_hud2` next to each file (equal to the all-views state). The PNR clone and `tools\pnr_patches\skyo_trial_and_tap.patch` are NOT touched (the patch includes our header from `src\vr`; the new struct fields are at the end).

## How it works
1. Per field the builder reads every record. **Flight (or unknown) field:** the world meshes are built as before; PATH3 prims after the last PATH1 prim of the field, on the main FRAME (the most common FBP), excluding the field's first record, feedback prims (dropped before), go to the panel list. **Other fields (hangar, briefing, pause, menus, title):** no world mesh at all; every record of the main FRAME goes to the panel list, flat, with the GS depth test (a menu's 3D preview is drawn flat as the GS drew it).
2. Panel prims are drawn in game field pixels (640 x 224) with the RAW vertex minus the XYOFFSET rounded to whole lines (the alternating half-line parity is ignored). Sprites, triangles, lines and points (points capped at 4000 per field: the intro movie, 172,800 per field, shows black). Textures come by hash as before (`gs.cpp` hands them over for every path); FST UVs are divided by 2^TW x 2^TH of TEX0 (checked by a log line if the uploaded texture differs: never fired). STQ prims use clip w = 1/Q so S/T/Q interpolate as in the GS.
3. The panel pass renders into a cleared (0,0,0,0) 1280 x 896 RGBA8 UNORM image (x2, y4 of field pixels). Blending is done in gamma space as the GS does: normal blend = over (premultiplied colour, alpha = coverage via `As + Ad(1-As)`), additive/subtractive leave coverage alone, a prim without ABE writes alpha 1. Coverage never comes from the GS frame-buffer alpha. Only when the mesh changes (60 per second at most), ~0.03 ms CPU record time.
4. **Fade.** The full-screen untextured additive / subtractive sprite pair of the HUD list becomes a per-mesh fade colour (`Cs/255 * As/128`); it is drawn as a full-screen add / subtract over the world in each eye (approximation: added in linear light in the sRGB eye image) and over the panel (`+- fade x panel coverage`, exact gamma space), so the HUD fades with the world. The pair's depth writes are kept (colour off).
5. **Show.** `SKYO_VR_HUD_TARGET=quad` (the default until B122; since B123 the default is `eyes`, see below): the panel image is converted (to linear, premultiplied) into its own sRGB swapchain image each display frame and submitted as an `XrCompositionLayerQuad` after the projection layer, flags `BLEND_TEXTURE_SOURCE_ALPHA` (+ `UNPREMULTIPLIED_ALPHA` when `SKYO_VR_HUD_ALPHA=straight`). `=eyes` (default since B123): a textured quad drawn on top in each eye. In non-flight fields the eyes show no 3D (dark), only the panel.

### DEVIATION from the decided design (please judge): the HUD keeps the GS depth test among itself (`SKYO_VR_HUD_ZMASK`, default 1)
The decided rule was "ignore depth for these prims, drop Z-only sprites". First build did that and the **compass interior shows as a rotating blue diamond** instead of a disc: the game clips it with Z masks (Z-only sprites and Z writes of the bezel prims). Evidence: `docs\hud_panel_images\` (the python matte of `docs\hud_images\sheet_flight.png`, which keeps depth, shows the disc). So the panel depth buffer starts at 0 (the 3D's depth is not used, as decided) and the HUD prims' own depth test / write and the Z-only sprites are kept, in game order. `SKYO_VR_HUD_ZMASK=0` gives the decided rule back (diamond).

## Switches (env vars; each "off" = the previous behaviour)
| variable | default | effect |
|---|---|---|
| `SKYO_VR_HUD` | 1 | master. 0 = the all-views build's behaviour: no panel, no HUD records read, no new GPU objects (checked: 155/155 flat pictures and 7 eye dumps byte-identical to the all-views exe) |
| `SKYO_VR_HUD_TARGET` | eyes (B123; quad before) | `quad` = XR quad layer (the way back; launcher `-HudQuad`); `eyes` = panel drawn into each eye (offscreen runs show only this one; the quad layer is not drawn offscreen) |
| `SKYO_VR_HUD_DIST` | 1.8 | metres in front of the seat |
| `SKYO_VR_HUD_SIZE` | 1.8 | panel width in metres (height = width x 448 / 640): 53 deg wide at the defaults |
| `SKYO_VR_HUD_Y` | 0 | metres above the head position of the recentre (+ up) |
| `SKYO_VR_HUD_LOCK` | seat | `seat` = fixed in front of the recentre pose (the cockpit seat; head turns look around it); `head` = follows the head |
| `SKYO_VR_HUD_ALPHA` | premul | `straight` = unpremultiplied colour + `UNPREMULTIPLIED_ALPHA` flag (try if SteamVR shows a dark halo or a too dark panel) |
| `SKYO_VR_HUD_ZMASK` | 1 | see the deviation above |

## Results (offline; run-3 pads, `--replay-continue`, offscreen 118 x 118 deg eyes; scratch `build\inv_hudpanel2\`, `run.sh`/`run2.sh`; images `docs\hud_panel_images\`)
| check | result (O) |
|---|---|
| gate (flight / not flight) over the whole replay 0-9300 | 4 transitions only: not flight from field 0, FLIGHT 2954-2968, NOT flight 2969-3076 (pause menu), FLIGHT 3077 to the end (the same boundaries as `docs\HUD_CLASSIFY.md`; the pause is noticed 2 fields late by design). A field whose class is not in the ring yet keeps the previous field's class (counted in `g_fl_missed`, not logged) |
| **flight 3450 / 7200 / 9150: panel pictures** | complete HUD (compass with its disc and area-limit line, clock, ALT + tape, throttle, speed dial, message boxes, WARNING), no terrain / sky / aircraft: `docs\hud_panel_images\sheet_3450.png`, `sheet_7200.png`, `sheet_9150.png` (columns: PNR picture, panel over a checkerboard, |difference| x4), `panel_*_checker.png`, `panel_4050_checker.png`. Coverage 22 % / 12 % / 27 % of the picture at 3450 / 7200 / 9150 |
| coverage vs an independent reference | python difference-matte of `tools\hud_layer.py` (same field, flat replay, `build\inv_hud`): **IoU 0.957 / 0.971 / 0.964** at 3450 / 7200 / 9150 (mean |alpha difference| 0.004 / 0.006 / 0.007 of full scale; the panel covers ~1 % more pixels: 4x resolution and linear filtering). 7200 / 9150 measured with the pad in digital mode (the recorded flight; analog mode departs from the recording after field 3771) on the exe before the lines were added; 3450 re-measured with the final exe (same numbers) |
| flight 3450 / 7200 / 9150 against PNR's picture | opaque panel pixels away from PNR's edges (3 px): mean abs difference **4.8 / 3.4 / 4.9** of 255 (105k / 56k / 121k pixels). All opaque pixels incl. edges: 19.3 / 13.4 / 16.7 (text and digit edges: PNR's 448-line picture against our 4x field rendering, and the best-matching PNR frame can be up to 3 fields away so the clock digits differ). Not a bar |
| no HUD in the eyes (target quad), no 3D on the panel | eyes with the HUD on are **byte-identical** to the all-views build's eyes at 3450 / 7200 / 9150 (`eyes_*.ppm`); panel has no world pixels (coverage 0 outside the HUD, pictures above) |
| **panel identical with steering on vs off** | `SKYO_VR_STEER=0` against `SKYO_VR_STEER_TEST=fixed:0.8,0.35`: panel and coverage **byte-identical at fields 2958, 3080, 3450, 4050, 7200, 9150**; the eyes at 3450 differ (the steering took effect) |
| **menus 2400 / 2550 / 2850 / 3000 against PNR's flat picture** | mean abs difference (whole picture) **1.11 / 3.54 / 2.27 / 5.01** of 255 (bar <= 8); away from edges 0.72 / 1.46 / 1.44 / 0.17. Panels are fully opaque. `sheet_2400.png` .. `sheet_3000.png`, `panel_2550_menu.png`, `panel_2850_menu.png`, `panel_3000_pause.png`. The best PNR frame is -1 / +2 / +1 / +3 fields from the panel's field (the same offset is not constant: the comparison picks the best of -2..+4) |
| pause fade looks like flat | field 3000 (pause) is drawn natively flat, the subtractive sprite included: dim menu on black as in PNR (MAD 5.0, 0.17 away from edges). Fade in flight fields (the game's add / subtract pair with A != 0): 2958 sub 0.97 (fade-in from black: the HUD is dark with the world, `panel_2958_fade.png`), 3080 sub 0.02 |
| all HUD switches off against the all-views build | `SKYO_VR_HUD=0`: **155 of 155 flat pictures identical** (every 60th frame, 0-9300) and **7 of 7 eye dumps identical** (2400, 2550, 2850, 3000, 3450, 7200, 9150); with the HUD on: the flat pictures are the game's (not touched) and the three flight eye dumps are identical, the four menu eye dumps differ by design (no 3D in non-flight) |
| frame time (fields 3400-6300, 6300-field runs, wall ms/field = the game's frame period at 60 fps) | all-views exe: mean 16.684 (median 16.680) and 17.017 (16.720, one 132 ms stall); HUD exe (HUD on): 16.683 (16.680), 16.684 (16.680) before the lines and 17.028 (16.700, one 141 ms stall; the base run had the same kind of stall) after. EE cpu column 29.7-30.6 (base) vs 30.2-30.8 (HUD): inside its noise. Panel record time 0.01-0.05 ms per changed field, builder cost not measured separately. **No change above 0.5 ms** |
| `SKYO_VR_HUD_TARGET=eyes` offscreen | panel drawn into both eyes: flight 3450 (`eyes_3450_target_eyes.png`), pause 3000 (`eyes_3000_pause_target_eyes.png`, no 3D in the eyes), `SKYO_VR_HUD_LOCK=head` with other DIST / SIZE / Y (`eyes_3450_target_eyes_lock_head_small.png`) |
| texture size check, missing textures | 0 size mismatches (TW/TH normalisation of FST UVs right), 0 missing-texture draws in 154 per-second log lines |


## Not checked / open
- **Headset (never run):** the quad layer's swapchain, the layer submission, and above all **how SteamVR blends it** (premultiplied by default; if the panel looks too dark / has a dark halo try `SKYO_VR_HUD_ALPHA=straight`; if the layer is missing look for `HUD quad layer swapchain` and `xr` errors in the log). Panel size / distance / height are guesses (1.8 m wide, 1.8 m away, at head height, seat-locked).
- **Small text:** the owner's question (below). The panel is 1280 px for 53 deg = about 24 px per degree at the defaults; the small blue timer digits are ~28 panel rows high.
- Mission markers / rings / arrows (skeptic 10 rec 2): not covered; training has none. If markers are PATH3 prims they are on the panel (flat, not projected); if they are drawn between PATH1 prims they are lost.
- The G-force fan and the radial feedback prims are dropped (feedback rule); a vignette is a later step. Feedback false positives (title glyphs) would drop menu pieces: none seen in 2400-3000.
- Not implemented on the panel: scissor (SCISSOR register ignored), blends that read destination alpha (treated as opaque, logged once), textured lines, subtractive prims other than the fade pair clamp at 0 on the premultiplied panel, more than 4000 points (the intro movie shows a black panel; the movie is skipped with `SKYO_SKIP_INTRO`), region-clamp modes (logged once as before).
- The fade over the world in the eyes is added in linear light (an sRGB eye image), the panel's fade is exact: slight mismatch only at large fade values.
- Pause is recognised 2 fields late (the first 2 fields after the pause is chosen still show HUD + frozen 3D); a 30 fps flight loop was not tested (the gate allows 2 missing intervals).
- The replay with the analog pad (the default in VR builds) departs from the recorded flight after field 3771: fields 7200 / 9150 in the analog runs are a different moment than in the HUD study (same kind of picture). Coverage references used the digital-pad replay.
- The panel is rendered only when a new mesh arrives (60 per second at most); it is not re-projected with the head (the quad layer is, by the compositor, seat-locked).
- `skyo_vr_submit_2d` stays a no-op (not needed).
- The PNR clone / patch was not changed (nothing to regenerate).


## Build and run (owner, PowerShell)
Rebuild is not needed (the test build is already in `external\ps2-native-recomp\build\native-skyo_vh`). To rebuild after a change (leaves `build\native-skyo_vr` alone):
```powershell
$env:SKYO_VR_GAME = "skyo_vh"
& "C:\Program Files\Git\bin\bash.exe" "F:/Sky Odyssey/tools/build_skyo_vr.sh"
Remove-Item Env:SKYO_VR_GAME
```
SteamVR running, Steam Frame connected and on, then (run 6):
```powershell
$out = "F:\Sky Odyssey\build\vr_owner\run6"
New-Item -ItemType Directory -Force $out | Out-Null
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
$env:XR_RUNTIME_JSON = "C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json"
$env:SKYO_VR = "1"
$env:SKYO_SKIP_INTRO = "2"
$env:SKYO_VR_HUD = "1"                 # "0" = no panel (the all-views build's behaviour)
$env:SKYO_VR_HUD_TARGET = "eyes"       # B123 default "eyes" = the panel drawn into each eye; "quad" = an XR quad layer instead
$env:SKYO_VR_HUD_DIST = "1.8"; $env:SKYO_VR_HUD_SIZE = "1.8"; $env:SKYO_VR_HUD_Y = "0"
$env:SKYO_VR_HUD_LOCK = "seat"         # "head" = the panel follows the head
$env:SKYO_VR_STEER_ALLMODES = "1"; $env:SKYO_VR_STICK_CAM = "1"; $env:SKYO_VR_SCALE_LIVE = "1"; $env:SKYO_VR_SCALE = "1.25"; $env:SKYO_PAD_ANALOG = "1"
$env:PS2_SCALE = "2"; $env:PS2_LOOK = "sharp"; $env:SKYO_FIELD_FIX = "1"; $env:PS2_VU_LIVE = "0"; $env:PS2_EE_LIVE = "0"
$env:PS2_FRAME_LOG = "$out\frames.txt"
$env:SKYO_VR_STEER_LOG = "$out\steer.log"
Start-Process -Wait -FilePath ".\build\native-skyo_vh\ps2run.exe" -ArgumentList "games/skyo_vh/patched/SLUS_201.34 --disc games/skyo_vh/disc.iso --window --game-dir games/skyo_vh --memcard games/skyo_vh/skyo_vh.ps2 --patches games/skyo_vh/patches.txt" -RedirectStandardError "$out\stderr.txt" -RedirectStandardOutput "$out\stdout.txt"
Remove-Item Env:SKYO_VR, Env:SKYO_SKIP_INTRO, Env:SKYO_VR_HUD, Env:SKYO_VR_HUD_TARGET, Env:SKYO_VR_HUD_DIST, Env:SKYO_VR_HUD_SIZE, Env:SKYO_VR_HUD_Y, Env:SKYO_VR_HUD_LOCK, Env:SKYO_VR_STEER_ALLMODES, Env:SKYO_VR_STICK_CAM, Env:SKYO_VR_SCALE_LIVE, Env:SKYO_VR_SCALE, Env:SKYO_PAD_ANALOG, Env:PS2_SCALE, Env:PS2_LOOK, Env:SKYO_FIELD_FIX, Env:PS2_VU_LIVE, Env:PS2_EE_LIVE, Env:PS2_FRAME_LOG, Env:SKYO_VR_STEER_LOG
Remove-Item Env:XR_RUNTIME_JSON -ErrorAction SilentlyContinue
Set-Location "F:\Sky Odyssey"
```
(The memory card file `games\skyo_vh\skyo_vh.ps2` is created on the first run: a new card.) What to do: start a training mission (the HUD shows), fly a minute, open the pause menu once, then back out to the hangar / menus and look at them.
**ONE question:** Can you read the small timer digits under TIME without leaning in?

If it worked, `stderr.txt` has: `HUD panel: ON ... target XR quad layer ... 1.80 m wide ... locked to the seat`, `HUD quad layer swapchain: 1280x896, format ..., 3 images` (any count), `game state: field N is FLIGHT (HUD on the panel, 3D in the eyes)` when the flight starts and `... NOT flight (menu ...)` in menus / pause, and once a second `hud: field N is FLIGHT | panel: ~180-250 prims in ~30 draws (... Z-only 0 ...) | panel renders this second ~30-60 (record 0.0x ms mean ...) | target quad layer`. A failure shows as `renderer failed: ...` or `xrCreateSwapchain(HUD quad)`. If the panel is not visible but the log is as above: try `SKYO_VR_HUD_TARGET=eyes` (isolates the quad layer), then `SKYO_VR_HUD_ALPHA=straight`.

## B123 (2026-12-21): the panel in each eye by default
The VR menu flicker (old menu pictures for 1-3 frames around screen changes, the headset only, never in flat; docs\HYPOTHESES.md I113-I116) did not appear in the owner's run sr07 with `SKYO_VR_HUD_TARGET=eyes` (the launcher's -HudEyes), while it did with the quad layer; our own panel code was ruled out (I115), so the quad layer path (SteamVR / stream) is the suspect. Built-in default is now `eyes` (src\vr\vr_bridge.cpp default table, and the `HudCfg` default in vr_render.cpp for runs without the table). `SKYO_VR_HUD_TARGET=quad` (launcher `-HudQuad`) is the way back. Cost of `eyes`: the panel is drawn twice (once per eye) instead of once into a swapchain; the panel is part of the eye image, so SteamVR cannot reproject it separately and it is sharpened/blurred as the eye image is. Start-up log: `[skyo-vr] HUD panel: ON ... | target drawn into each eye (SKYO_VR_HUD_TARGET=eyes (default since B123) | quad (...))`.

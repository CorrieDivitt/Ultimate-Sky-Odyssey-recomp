# Menus and briefings in the flat version: GS picture or our own? (I61, 2026-12-17)

Question: can flat show its non-flight screens with our own renderer instead of the runtime's 1280x896 GS picture, without losing anything?
Short answer: **yes on every screen reached, after one small fix (fog), and with movies kept on the GS picture.** Some screens were not reached (list below).

## How it was measured
- One game run recorded every GS primitive of a field and the GS picture of the same field (picture = GS frame f+1 to f+3, best match).
  The real `vr_mesh` / `vr_render` code (copy of wt_light 074b8a2) then drew that field offline at 2560x1792. The result was averaged down to 1280x896 and compared.
- "Flat areas" = mean difference (0-255) away from edges. "Big" = share of those pixels more than 16 levels apart.
- Remaining differences on "equal" screens: sharper edges, and ours 0.1 to 1.9 levels brighter (guess: rounding in the GS).
- 12 hidden game runs; two were stopped early. Live check with a copy of the `skyo_vlight` exe (has the scissor fix): briefing field 2840 differs on 0.3 % of pixels, against 26.8 % without the fix.
- The fog fix was only tried offline, never in a running game.

## Screens

| Screen | Drawn as | Result | Flat areas / big |
|---|---|---|---|
| Intro movie and logos | 172,800 points per field | **MISSING in ours (black): keep the GS picture** | - |
| NOW LOADING | 2D | equal | 0.3 / 0 % |
| Title sky and logo, Press START, fades | 2D | equal | 0.6-1.4 |
| NEW / LOAD GAME | 2D | equal | 0.1 |
| Load list, confirm, complete | 2D | equal | 1.5 / 0.4 % |
| Mode choice, return-to-title question | 2D | equal | 0.2-0.5 |
| Adventure / stage main menu | 2D | equal | 1.2 / 1.7 % (thin grid lines) |
| Options (main page) | 2D | equal | 0.1 |
| Select aircraft | 3D + 2D | equal | 0.7-1.1 |
| Customize (wing, tail, engine) | 3D + 2D + lines | same content, **lines look different**: the GS picture breaks the grid and wires into dashes, ours are whole | 2.1 / 5.4 % |
| Mission map, mission title band | 2D | equal | 0.7-3.6 / up to 2.2 % (map detail) |
| Mission start menu | 2D | equal | 0.7 |
| Mission briefing, checkpoint-ring explanation | 3D land and plane + 2D | equal, **needs the scissor fix** (c273f33) | 1.1 / 0.3 % |
| Target: stage map, rules briefing | 2D / 3D | equal | 0.2-0.9 |
| Weather chart, flight question | 2D | equal | 0.8 |
| Sky Canvas stage choice | 2D | equal | 1.1 |
| Training menu, lesson list, lesson briefing | 2D / 3D | equal | 0.6-1.2 |
| Hangar menu, Special graphics, Aircraft | 2D / 3D | equal | 0.1-0.8 |
| Save: place, name, saving, complete; save replay? | 2D | equal | 1.2 |
| NEXT/RETRY/REPLAY/EXIT after a flight | 2D | equal | 0.02 |
| Pause (map or plain, with YES/NO) | 3D + HUD + 2D | **fog missing on the world behind** (big 5.4 %). Equal with the trial fix; needs the scissor fix too | fixed: 0.7-2.3 / 0.4 % |
| Game Over fading into its menu | 3D + fade | **fog missing**; equal with the trial fix | fixed: 0.9 / 0 % |
| Replay after Game Over, attract demo | flight | not menus. They carry 4 "previous frame" primitives per field (radial blur); ours lacks that blur (checked on the demo only) | - |
| Mission Clear results | flight field | already ours in flat; not judged here | - |

Text, drawing order, depth and the menu fades showed no difference in the fields viewed. The half-line interlace offset gave no visible shift.
Ours sits about half a game pixel (2 of 2560) left of the GS picture in most screens tested, so switching source mid-screen could show a tiny sideways step.

**Not seen:** Items, View Replay list and loading a replay, Free Flight menu, controller and sound option pages, Acrobatic Points and Background pages,
Sky Canvas rules and results, NEW GAME name and control type, aircraft award, memory-card errors, staff roll / ending, other movies, Game Over in caves or at night.

## The fog fault
Non-flight fields contain primitives with GS fog on, but `vr_mesh.cpp:329` sets `k.fge = 0` and `world.vert:22` sets `fog = 1.0` for the panel.
Trial (in `build\inv61\src\vr`, `SKYO_VR_MENU_FOG=1`, off by default): pass the vertex F value and FOGCOL through. VR menus have the same fault.

## Sides, top and bottom
Colours are the mean of the outer pixels, red/green/blue.

| Screens | Left edge | Right edge | Empty (black) inside the 4:3 picture |
|---|---|---|---|
| Mode choice, NEW/LOAD, questions, retry menus, Target map | black | black | wide on all four sides |
| Hangar menu, Hangar Aircraft, Options, Select aircraft | black apart from the title bar | same; Select aircraft has a grey plane drawing (29,28,34) | bottom 32 px on Options and Aircraft |
| Adventure, mission, Training menus | dark red bars (21-25,1,1) | nearly black, 5-16 | none |
| Customize | dark green grid (7,20,1) | (2,8,0) | none |
| Map | parchment (134,115,89) | blue band (10,11,38) | zoomed out: top 112, bottom 108 px |
| Briefings | land: brown (64,53,42) or green (29,53,4) | same family | black sky at the top |
| Loading | blue (0,0,47) | black | right about 119 px |
| Weather chart | black, white frame lines touch the edge | same | none |
| Title | blue (62,95,173) | (56,90,173) | none |
| Sky Canvas / Load and save / Special graphics | (168,116,57) / (43,34,21) / (35,86,142) | (197,156,110) / (90,78,64) / (131,153,178) | none |
| Pause | dark grey (37,38,40) | (35,37,39) | none |

### Options for the owner (mock-up: `build\inv61\sheets\sides_options.png`)
- **A. Plain black** (as now). Invisible on the black screens; a hard cut on title, map, briefing, photo screens.
- **B. Edge colour carried outwards, fading to black.** Best on loading, red/green/purple bars, zoomed-out map, briefings, pause.
  Shows streaks on title, Sky Canvas, load/save and the weather chart's white lines.
- **C. Soft dark blurred copy of the picture.** Best on title, Sky Canvas, load/save, Special graphics.
  Leaves faint blobs beside Select aircraft and Customize, and a visible step at the picture's edge.
- Suggestion: B everywhere, with C on the few full-photo screens. If one rule is wanted for all, B.

## Build outline
1. **Switches:** `SKYO_FLAT_MENU3D` (0 = today's GS picture, 1 = ours; off until tested), `SKYO_VR_MENU_FOG`, `SKYO_FLAT_SIDES` (0 black, 1 edge, 2 blur).
2. **Where:** `loop_flat()` in `vr_flat_render.inc` (667 `ours_ready`, 695 `ours`) gets a third source, "our menu panel". `feed()` (`vr_render.cpp:1346`) drops non-flight meshes in flat; let them in only with the switch on.
3. **Exceptions, per field, decided from the data rather than a screen list.** Use the GS picture when any of these is true:
   points over the 4000 limit (`vr_mesh.cpp:576`, the movie), any previous-frame primitive, any unsupported primitive, visible primitives on another buffer, or textures still uploading (`todo_` not empty; the first field after a jump was wrong offline for this reason).
   Ask for several good fields before switching to ours, go back at once on a bad one, hold the last picture on empty fields.
   Keep the GS drawing everything outside flight so the fallback always exists. This also covers the screens not seen, as far as their faults are of these kinds.
4. **Sharpness:** draw at the height of the 4:3 box in the window. The panel pass has no smoothing today; use 2x size (simple) or add a multisampled pass. 2D art keeps the game's own textures and filter.
5. **Cost:** measured live at 2560x1792: 0.10-0.12 ms GPU and 0.03 ms CPU per menu picture (no smoothing). The GS picture's cost stays.
6. **Risk to flight:** low if the flight gate and the GS skip rules are untouched (not tested). Watch pause and un-pause, where the picture changes between wide and 4:3.

Files: `build\inv61\` (trial source, scripts, labelled sheets in `sheets\`; local only, not in git).

## Built (B60, branch `menus`, games skyo_flat_menu / skyo_vmenu)

Switches (all default ON; "off" = exactly as skyo_flat_light / skyo_vlight):
- `SKYO_FLAT_MENU3D` (flat): our own menu picture, centred 4:3, 2560x1792 panel + mips, GS picture as the per-field fallback (3 good fields before ours, back at once on a bad field, empty fields hold the last picture; `SKYO_FLAT_MENU_GOOD`, `SKYO_FLAT_MENU_DX` = 0.5 game px sideways, `SKYO_FLAT_MENU_OTHERFB_MAX` = 64, `SKYO_FLAT_MENU_LOG=1` verbose).
- `SKYO_VR_MENU_FOG` (flat and VR): GS fog on non-flight fields.
- `SKYO_FLAT_SIDES` = black | edge | blur | auto (default auto); key Scroll Lock cycles (`SKYO_FLAT_SIDES_KEY`, test switch `SKYO_FLAT_SIDES_CYCLE_AT=presents`); auto data `SKYO_FLAT_SIDES_BUSY/_DARK/_LATCH/_LOG`.
- `SKYO_LIGHTNING_GLOW_FOLLOW` (fault 37).
- Launchers: `-NoSharpMenus` (flat: MENU3D=0, MENU_FOG=0, SIDES=black; VR: MENU_FOG=0).

Observed: menus run 6500 fields: ours used from field 1109 to 3489, GS during the movie (172800 points) and the first legal screens; hand-over to flight at mesh field 3495. Pair compare (GS vs ours, box only): same content, edge differences only (sharpness) plus animation. Flight pictures 3800..4800 step 100: identical to skyo_flat_light. All switches off: menus identical to skyo_flat_light. Validation messages 0. Cost: CPU record 0.03 ms mean (max 0.16), panel GPU 0.08-0.24 ms mean (max under 1 ms).
Assumptions: prims "on another buffer" (2 per menu field, always) are ignored up to 64; the half pixel shift is right to within 0.25 px (measured on 3 screens). Not done: pause, results, hangar, customize, briefing (no recording reaches them), top/bottom bars of a narrow window stay black.
Lightning: the texture route did not work (the bolt texture is 128x64, fit failed). Now the glow centre follows the middle of the bolt ribbon's own vertices per height. In the test recording the bolt is nearly vertical (offset -1..6 m), so the picture changed by only 52 pixels. A strongly slanted bolt was not seen: not verified.

## B61 (branch `menus`): what was checked live in skyo_flat_menu
O = observed, I = inferred. Recording: the owner's 15:09 flow (briefing, flight, pause, retry, pause with map, un-pause, results); 1280 x 720 window; pictures `build\menus\b61\` (local only).
- **Pause (O):** with `SKYO_FLAT_MENU3D=0` (GS picture) the world behind the pause is a flat grey (the GS emulation skips its 3D in flat). With our picture the sea, land, rain and plane are drawn behind the pause map, faded as the game does (`b1_pause_cmp.png`: mean difference 27 levels, 56 % of pixels differ by more than 16, all of it that missing world). So the GS picture was the poorer one there. Luminance across flight -> pause: 90.8 -> 78.0 -> 76.5 -> 75.7 (ours); GS 66.6 -> 66.3 -> 65.1.
- **Which screens (O):** the menu at fields 8754-8760 is Game Over (RETRY / REPLAY / EXIT, fading in over the crashed flight), the one at 12981 and 13000-13040 is the pause with the map. VR panel (skyo_vmenu, fields 2840 briefing, 8760 Game Over, 13000 pause) shows the briefing, the Game Over menu and the pause with the fogged world behind it (`b2_vr_panels.png`); the clip was not compared separately.
- **Consecutive fields at hand-overs (O, 15 hand-overs in the run):** no black flash found in the pictures taken (luminance of three before and three after each; the jumps are fades). Two small faults, both in the GS picture during a menu -> flight hand-over: (a) at the first flight start after NOW LOADING (fields 2950 and 8971-8974) one present shows only the HUD on black at the full window width, between 4:3 pictures (a size step of one present); (b) at un-pause (fields 13087-13090) one present shows the flight with no world (grey) before our flight picture takes over. Both are the GS picture with its 3D skipped, shown for a few presents until our picture is ready; not caused by the menu code (I; the GS-only run has the same source). Not fixed.
- **Results menu, hangar, customize, Game Over:** not reached by any recording this session (the 15:09 flow ends in a pause and a retry; NEXT/RETRY/REPLAY/EXIT after a flight, hangar and customize were not in it). Not compared.
- **Blur sides (B61):** the thumbnail is now blurred hard (3 box passes, 7 cells across, 3 down) and only the first 5 cells at the picture's edge keep the picture's own edge colour. Load Game, Select aircraft and the map: no letter or box shape recognisable in the sides (`b3_blur.png`). A 1 px dark column at the picture's edge (the 0.5 game px sideways shift left it uncovered) is removed by letting the side areas run 2 px under the picture (rebuilt; checked in a run: the pixels at the seam are 37 38 38 39 39 38 38 40, no dark column, left and right).
- **Validation (O):** with `SKYO_FLAT_VALIDATE=1` the recording gives 20 messages at the first flight field (render pass compatibility of the HUD tile passes, vr_render.cpp ~4339), in skyo_flat_menu AND in skyo_flat_light the same 20: not from the menus. Without the layer switch: 0 / 0.
- **Flight unchanged (O):** run51's recording, dumps at fields 3800..4800 step 100: 9 of 11 pictures byte-identical between skyo_flat_light and skyo_flat_menu; at 3900/4700 the two runs dumped different fields (3900 vs 3902, 4700 vs 4701), so those two were not compared.
- The old glow-texture route of the lightning (log line "not available, straight strip") and its code are removed; the glow follows the bolt ribbon's own vertices (`SKYO_LIGHTNING_GLOW_FOLLOW`, default 1).

## B62 (branch `fixes`, games skyo_flat_fix / skyo_vfix): validation, two single-picture faults
O = observed, I = inferred, G = guess. Pictures in `build\menus\b62\` (local only); recording = the owner's 15:09 flow, 1280 x 720 window.

**1. Vulkan validation (fixed).** The 20 messages were not about the tile passes. Text: `vkCmdBeginRenderPass(): pDependencies[0].srcStageMask is incompatible between VkRenderPass ...e8 and ...e7` and the same for the source / destination access masks, then `vkCmdDrawIndexed()` for the pipelines. The two render passes are the sun-shadow depth passes `sh_rp_` and `sh_rp_load_` (`vr_shadow.inc`, B57): the maps' framebuffers and pipelines are made with `sh_rp_`, a map drawn in slices continues with `sh_rp_load_`, and the two had different subpass dependencies (the layer treats that as "not compatible"). Fix: both get the same dependencies (the continuation's: extra source stage fragment shader + late fragment tests and access depth write; harmless on a pass that starts UNDEFINED). Nothing else changed.
- O: with `SKYO_FLAT_VALIDATE=1`, shadows switched off at field 3400, on at 4300, off at 8000, on at 9000 (test key), lightning (`SKYO_LIGHTNING=full`, strikes logged), landing guide (`any`), briefing, NOW LOADING, flight, pause with the map, un-pause, Game Over, retry: **layer ON, 0 messages** (before: 20 at the first flight field, same in skyo_flat_menu and skyo_flat_light). Two runs (31,254 and 31,424 presents) plus the final run (31,220).
- The shutdown line now says whether the layer was on: `validation layer ON, validation messages N` or `validation layer OFF, validation messages 0 (not counted: the layer was off)`.
- Offscreen VR: cheap, done. `SKYO_VR_VALIDATE=1` (default off) puts the layer and a debug messenger into the plain offscreen instance; the log line at the end is `[skyo-vr] offscreen shutdown: validation layer ON, validation messages N`. The headset (OpenXR) path is not covered: its instance is made by the runtime.

**2. Single-picture faults at hand-overs (fixed by holding the last good picture).**
- O (log, `SKYO_FLAT_PRES_LOG=1`): at both faults the mesh is already a flight mesh (flight 1, known 1, HUD, 13 to 35 world draws, `todo` empty) but the gate is still on PNR's picture for about 5 fields (gate needs `enter_n` flight fields in a row and our picture ready; the GS picture of those fields has no 3D, HUD only). (a) after NOW LOADING: presents 6862..6866 (mesh fields 2949..2954). (b) at un-pause: mesh fields 13087..13091. The same at the second flight start (8971) and the second un-pause (13193). So the guess (GS picture shown until ours is ready) is right (I); the faults are not in the menu code.
- Fix (`SKYO_FLAT_HOLD_MS`, default 300; 0 = off; `SKYO_FLAT_HOLD_MAX` presents, default 60): while the newest meshes are flight meshes, the gate is still on PNR and no menu picture is shown (or our picture is a flight mesh with no sky / world / land draws), the previous present's picture is shown again (it is still in `eyes_[0].images[0]`: our menu picture, with its sides, or our flight picture). A hold ends when ours is ready; it never lasts longer than the ms limit, and a hold that hit its limit is not started again until the picture is fine. Log: `hold ended: N presents, X ms (...)`, at shutdown `holds (B62): ...`.
- O (final run): 4 holds of 5, 5, 5 and 12 presents = 83 to 107 ms each (the 12-present one is the same length in time), none stopped by the limit; pictures `b2_hold_after.png`: p6862..6866 show the NOW LOADING picture, p30993..30997 the pause picture, then the flight with its world.
- O, skyo_flat_light, same recording: the same two faults (HUD on black for 4 to 5 presents after NOW LOADING at fields 2952..2955 and 8972..8976, and the world-less grey plane at un-pause, fields 13090..13091; `b2_hold_before_light.png`; skyo_flat_menu: `b2_hold_before_menu.png`). Not caused by the menu code.
- O, checks: flight pictures on run51's fields 3800..4800 step 100: 11 of 11 byte-identical to skyo_flat_menu (this time 3900 and 4700 were dumped at the same fields); menu pictures (same mesh field) identical to skyo_flat_menu in all 12 compared (fields 2943-2947, 8967-8970, 13081-13086); only the presents that were the faulty GS pictures differ (they are held pictures now). Cost: record world+HUD 0.13 ms mean in both, loop cpu 6.97 vs 6.98 ms.
- O, VR offscreen: `SKYO_VR_VALIDATE=1` with the staged shadow maps (16 slices, so the continuation pass is used), shadows off at 3400 and on at 4001, lightning: layer ON, 0 messages.
- Cost: nothing is drawn on a hold but one blit of the window-sized image that is already there.

**3. Fault 37 (lightning glow vs the visible bolt): see `docs\LIGHTNING.md`, section B62.**

## Movies (B117)

Movie fields (172,800+ GS points per field) are woven into one 720 x 480 texture and drawn as one quad: flat shows our own menu picture, VR the panel. Details, switches (SKYO_MOVIE_WEAVE / _CROP) and log lines: docs\MOVIES.md.

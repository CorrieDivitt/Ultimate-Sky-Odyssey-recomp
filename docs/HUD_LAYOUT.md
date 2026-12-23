# HUD layout: how it is captured, split and placed today, and a per-element "bubble" design (2026-12-13, investigator, static reading only)

O = observed (file:line, log, image), I = inferred, G = guess. Nothing was run.

## Verdict on the hypothesis
CONFIRMED in substance, with one correction: the run-8 "misplacements" are not bugs. The sphere code places tiles where its built-in defaults say; those defaults moved two elements away from where the game draws them.
- O `docs\sphere_images\eyes_3450_sphere.png`: the round gold **speed** dial sits LEFT and low, the ALT readout and tape sit RIGHT. The defaults are `speed` at yaw -30, `compass` at pitch -30 (`src\vr\vr_render.cpp:1921,1925`; also `build\vr_owner\run8\stderr.txt` lines 86-93, the same values).
- O the game draws the speed dial bottom RIGHT and the compass top LEFT (`docs\hud_panel_images\panel_3450_checker.png`).
- I the owner's "altimeter moved to the left" is the round speed dial (it looks like an altimeter), and "map moved to the bottom" is the compass default. The yaw sign is right: in `gauge_model` (`vr_render.cpp:2034-2046`), +yaw gives +x, which is right in a -z-forward frame, and each tile's normal points at the centre with no roll.

## 1. How the HUD pixels are obtained
- O Which prims: in a flight field, the PATH≠1 prims after the field's last PATH1 prim on the main FRAME, without the field's first record (the clear sprite) and without feedback prims (`docs\HUD_PANEL_BUILD.md:16`; the code is `src\vr\vr_mesh.cpp:374-445`, `add_panel_prim` at :213). Order per field is always PATH3 pre, then PATH1 3D, then PATH3 post (`docs\HUD_LAYER.md:16-24`). Outside flight (menus, pause, hangar) every record is drawn flat as a picture, depth included (`vr_mesh.cpp:429-439`).
- O The flight gate comes from the camera build of the flight loop, through syscalls 0xE0/0xE1 (`HUD_PANEL_BUILD.md:8`). The tiles are shown only when `mesh_->flight` is set (`vr_render.cpp:2024`).
- O The full-screen add/sub sprite pair is turned into a fade, Z-only sprites are kept for the compass masks (`SKYO_VR_HUD_ZMASK`, `vr_mesh.cpp:161-164`), and SCISSOR is ignored (`HUD_PANEL_BUILD.md:59`).
- O Resolution: the HUD is drawn in game field pixels (640x224) into a 1280x896 RGBA8 UNORM target, premultiplied, with gamma-space blending (`vr_render.cpp:1878-1885`, `kPanelW/H`). The tile rectangles are given in a 960x672 reference picture and normalised to UV (`vr_render.cpp:2011`).
- O Cost: the panel is re-rendered only when the mesh changes (60/s at most), with a record time of 0.01-0.05 ms, and the frame time showed no change above 0.5 ms (`HUD_PANEL_BUILD.md:18,49`). In quad mode the panel is also copied into the quad swapchain every display frame as one full-screen triangle (`record_quad`, `vr_render.cpp:2309-2329`). G: negligible on an RTX 4090; not measured.

## 2. The layouts today
**Panel** (the default since run 8: `SKYO_VR_HUD_LAYOUT=panel` in the built-in defaults, `src\vr\vr_bridge.cpp:23`; runs 20-23 logged `HUD layout: PANEL`, `build\vr_owner\run20..23\stderr.txt`):
- One `XrCompositionLayerQuad`, 1.8 m wide and 1.26 m tall, 1.8 m in front of the recentre pose (`vr_render.cpp:2605-2618`). Env vars: `SKYO_VR_HUD_DIST`, `_SIZE`, `_Y`, `_LOCK=seat|head` (`:2064-2074`).
- It covers 53 x 38 deg, so every gauge lies within about ±24 deg yaw and ±15 deg pitch (the angles are in section 3). I: this is why it feels close and crowded. Pixel density is about 24 px/deg (`HUD_PANEL_BUILD.md:56`).
- `seat` lock uses `local_from_mesh_`, the recentre pose: head position plus forward yaw (`vr_render.cpp:2412-2421`). The world and the plane are drawn in the same frame. I: so the panel moves with the plane and cockpit, not with the head. `head` lock follows the head (`:2566`).
- `TARGET=eyes` draws the same panel as a textured quad inside each eye (`:2294`).

**Sphere** (parked; `SKYO_VR_HUD_LAYOUT=sphere`; `vr_render.cpp:1906-2062`, `docs\SPHERE_HUD_BUILD.md`):
- 8 fixed rectangles (`default_gauges`, `:1918-1930`). Each is drawn in BOTH eyes (not as quad layers) as a quad on a sphere of radius 1.2 m around the seat eye point (`record_sphere_eye`, `:2047-2061`; the call is at `:1193`).
- Each tile faces the sphere's centre, no roll, linear sampling, drawn on top unless `SKYO_VR_HUD_SPHERE_DEPTH=1`.
- Tile size keeps the panel's angular size × `scale` (`:2040-2041`).
- In flight the quad layer is switched off (`:2577`). Menus and pause go back to the flat panel.
- Layout file: `SKYO_VR_HUD_LAYOUT_FILE` (default `skyo_vr_hud.ini` in the working directory; the live copy is `external\ps2-native-recomp\games\skyo_vr\skyo_vr_hud.ini`). It is re-read when its mtime changes, checked once a second (`poll_layout`, `:1991-1998`).
- Keys: `radius`, then per element `on`, `yaw`, `pitch`, `scale` (`:1954-1990`).
- Limits:
  - the rectangles cannot be edited;
  - unknown section names are rejected (`:1983`);
  - the tile UVs are written once in `create_sphere` (`:2009-2018`), so editable rects would also need a vertex/UV refresh on reload;
  - at most 16 elements (`kMaxGauges`, `:1909`; the overlay vertex buffer holds 128 vertices, and 9+6×16=105 fit, `:2124`);
  - HUD content outside the 8 rectangles is NOT shown in sphere mode.

## 3. HUD elements (training flight; `docs\hud_panel_images\panel_3450_checker.png`, `docs\hud_images\sheet_flight.png` at fields 3450/4050/7200/9150)
Rects are in the 960x672 picture, taken from the code (O). "Panel angle" is the element centre's yaw/pitch on today's 1.8 m / 1.8 m panel, computed by me (I).

| element | rect x0 y0 x1 y1 | panel angle (yaw, pitch) | notes |
|---|---|---|---|
| compass / minimap disc | 14 16 246 236 | -20, +12 | minimap drawn under SCISSOR (`GS_DUMP_ANALYSIS.md:24`); the game toggles it with **L2** (`HYPOTHESES-archive.md:563`) |
| clock (TIME + 2 timers) | 570 30 814 112 | +12, +15 | small blue digits about 28 panel rows high |
| aircraft icon ball | 814 36 916 136 | +22, +15 | |
| altitude (ALT, ft, tape, marker) | 745 134 932 414 | +20, +4 | at 7200 a label ("710") and a green bar appear inside the tape |
| speed (KNT readout + dial + %) | 752 416 936 652 | +21, -12 | dial style changes: opaque gold at 0 KNT, translucent at 29+ KNT; same place |
| throttle (icon + bar) | 14 402 104 656 | -24, -11 | the bar turns red / shorter; the game toggles it with **R2** |
| messages (purple box) | 158 425 720 620 | -2, -11 | box height grows with the number of lines; more than 5 lines never checked (`SPHERE_HUD_BUILD.md:24`) |
| warning (WARNING: AREA LIMIT) | 270 195 695 285 | 0, +6 | other warning texts never seen |

- Not covered by any rect: the mission-start text wipe (field 3150, `HUD_LAYER.md:23`); the G-force fan (dropped); mission markers, rings and arrows (unknown; the owner question in `docs\TRACKER.md:14` is still open); other aircraft (UFO, autogyro) and other missions.
- I: in the 4 training fields the positions do not move; only the contents change.
- U: whether the rects change with camera mode, aircraft or mission. Never observed.

## 4. Existing mechanisms we can reuse
- Layout ini, its parser and the 1 s mtime hot-reload (`vr_render.cpp:1940-1998`). This is the base.
- Pad filter `skyo_vr_pad_filter` (`src\vr\vr_bridge.cpp:733-792`): it already hides the right stick, R3 and L3 from the game, and L3 + right stick adjusts live values (world size, fog edge) with throttled log lines. R3 is reset.
- Keyboard: `GetAsyncKeyState(VK_F9)` recentre (`vr_render.cpp:2520`).
- PNR host: `host\switch_file.*` reads `switches.txt` but only PS2_* names (`switch_file.hpp:18-22`). `host\quickmenu.*` is the F1 window menu: a CPU-drawn 5x8-font picture on the flat window, never in the headset (`quickmenu.hpp:3-7`). I: neither fits the headset as it is. The quickmenu font/picture could serve a later in-headset label.
- No OpenXR controller actions exist in `src\vr` (no `xrCreateAction`). Input is the gamepad today, HOTAS later.

## 5. Design: per-element bubble with a user config
**Rendering (recommended):**
- One `XrCompositionLayerQuad` per enabled element. All of them use the existing panel swapchain, each with `subImage.imageRect` = the element's rect scaled to 1280x896, after the projection layer.
- I: this keeps the run-6 sharpness ("very sharp", compositor sampling at display rate). The tiles drawn into the eyes (today's sphere) resample twice.
- Layer budget: OpenXR guarantees at least 16 layers (G: `XR_MIN_COMPOSITION_LAYERS_SUPPORTED`; check `XrSystemGraphicsProperties.maxLayerCount` in the log). Projection + up to 14 elements + 1 remainder.
- Keep the eye-tile path as a fallback switch (`SKYO_VR_HUD_TARGET=eyes`). The eye path is also the only one that can depth-test against the cockpit.
- Pose per layer: seat frame (`local_from_mesh_`, ref yaw) × rotY(-yaw) × rotX(pitch) × translate(0, 0, -radius). The quad then faces the seat eye point. Optional `face = head` mode, G not needed.
- **Remainder element** `[other]`: the whole panel with the defined rects masked out, placed front-centre and on by default. It catches unknown content (mission text, markers, new warnings), so nothing silently disappears. In quad mode this needs a second swapchain or a masked copy pass: about 40 lines plus a shader flag.

**Config file** (`skyo_vr_hud.ini` in the game folder; same parser, extended):
```
radius = 2.0          # default metres for all elements
spread = 1.0          # multiplies every default yaw/pitch (quick "spread it more")
[speed]
on = 1
rect = 752 416 936 652   # source rect in the 960x672 HUD picture (new key)
yaw = 35
pitch = -19
radius = 2.0          # optional per element
scale = 1.0           # size factor (1 = same angular size as the original panel)
```
Unknown section names with a `rect` become new elements; at most 16.

**Defaults:** keep each element on the SAME side and in the SAME order as the game, spread outwards. This avoids run 8's swapped positions. Default yaw = panel angle × 1.7, pitch × 1.6, radius 2.0 m (G: comfort values, owner to judge):

| element | yaw | pitch |
|---|---|---|
| compass | -34 | +20 |
| clock | +21 | +25 |
| icon | +37 | +23 |
| altitude | +35 | +6 |
| speed | +35 | -19 |
| throttle | -40 | -18 |
| messages | 0 | -16 |
| warning | 0 | +9 |
| other | 0 | 0 |

I: checked against the rects' angular sizes at scale 1, these do not overlap.

**How the user edits it:**
- Step 1: the file with hot-reload, which already exists. Log every reload with the values.
- Step 2: an in-headset edit mode on the pad, read in `skyo_vr_pad_filter`. Suggested controls:
  - L3 + R3 together toggles edit mode (log line), only allowed while paused;
  - D-pad left/right picks an element, shown with a tint or frame;
  - right stick moves yaw/pitch;
  - L1/R1 scale, triangle on/off;
  - R3 saves back to the ini using the `write_default_layout` pattern.
- G: pausing during edit avoids fighting flight inputs. The design question for the owner is whether edit mode should work in flight.

**Size estimate (G):**
- extended parser, rects, spread, refresh on reload: ~80 lines;
- per-element quad layers: ~100 lines;
- remainder: ~60;
- edit mode: ~200.
Total about 450 lines in `vr_render.cpp` / `vr_bridge.cpp`, plus 1 shader flag. One builder session for steps 1 and 2 without edit mode, one more for edit mode.

## Risks
- Rects that change size or position: the message box grows with its line count; warnings of other widths; mission-specific HUD; other aircraft. All unknown. The remainder element and editable rects soften this.
- Overlaps: at spread 1.7 none at scale 1; larger scales can collide (the user can fix this).
- Readability: the source is 1280 px for 960 reference px (1.33x). Scaling an element above about 1.3 shows no extra detail. If text is soft, render the panel at 2560x1792 (G: cheap).
- Layer count limit on SteamVR: unverified. Sub-rect quad layers on SteamVR: unverified.
- The panel ignores SCISSOR; the minimap relies on Z masks (it works at 3450).
- The "seat eye point" is the recentre head position, not a per-aircraft seat.

## B16 (builder, 2026-12-14): the level-start banner no longer bleeds into the other tiles (run 33, FAULT 9)
- Cause (O, replay of run 33, fields 3811-3837, `docs\obj_images\b16_hud_start_before_after.png`): the "Take Off" banner is 8 wide textured strips of the HUD atlas (TBP 0x1A40, type 4, 360 field px wide at rest, up to 866 while it wipes in). They were part of the panel, so on the sphere layout their pieces showed in every tile they overlapped (compass, clock, icon, altitude). Older than B15: the same with `SKYO_VR_FLARE_WORLD=0`.
- Fix: textured triangles at least 200 field px wide go to `Mesh::banner`; the sphere layout draws them clipped to the warning tile, whose rectangle is now (235,170)-(730,310) of the 960 x 672 picture (was 270,195-695,285, which also cropped the final text); the flat panel draws them whole. `SKYO_VR_BANNER_TILE=0` = old. Log line `BANNER_TILE`.

## B17 (builder, 2026-12-14): the mission-results screen is shown whole (run 34, FAULT 10)
- Cause (O, replay of run 34 on skyo_rg, `docs\obj_images\b17_results_before_22305.png`, matches the owner's photo `run34_owner_results_cut.webp`): the "Mission Clear" results screen (Checkpoint Rings, Time Bonus, Total Points, grade) is drawn by the game while its flight loop still runs, so the field is classified FLIGHT and the panel is cut into the sphere gauge tiles; only the pieces that fall inside a tile rectangle show, the rest is lost. It is up in fields 21850-22317 (about 8 s); after that the game leaves flight mode and the NEXT / REPLAY / RETRY menu is the normal flat panel.
- What marks it (O, prim log of the replay): two full-field (0,0)-(640,224) alpha-blended black triangles (rgba 0x64000000) that appear in fields 21850-22317 only; no flight gauge is that big and blended (the "Take Off" strips are about 22 px tall, the fade pair is add/sub sprites).
- Fix: `add_panel_prim` counts alpha-blended, colour-writing prims of a flight field whose bbox is at least 560 x 180 field px (`MeshStats::fullscreen_prims`). While that count is above 0 the bridge treats the field as a full-screen 2D layer: `sphere_now()` is false (no gauge tiles) and the whole panel goes out as the one flat panel (the quad layer, or the eyes with SKYO_VR_HUD_TARGET=eyes), the same as menus. The banner strips are drawn whole then (no tile clipping). Flight gauges and the B16 banner are unchanged in every other field (`b17_results_gauges_still_3705.png`: gauges and the wiping "Take Off" strips in the warning tile as before).
- Switch: `SKYO_VR_FULLSCREEN_PANEL=0` = the old behaviour. Proof line: `[skyo-vr] FULLSCREEN_PANEL: field 21850: a full-screen 2D layer ... is up in flight: HUD tiles OFF, the whole panel drawn as one flat panel in front` (and `... is gone: gauge tiles back` at field 22318; capped at 12 lines).
- Also triggers for 2 fields at fields 7579 / 13226 (flight to menu transitions: one full-field blended prim); harmless (one short flat-panel frame pair), not looked at.
- Not verified: in the real headset (the replay is offscreen; the flat panel was checked with SKYO_VR_HUD_TARGET=eyes, the quad layer path is the one menus already use); the pause screen in flight, if any, is untested (not in this recording).
- Pictures: `b17_results_before_22305.png`, `b17_results_after_22305.png` (panel drawn into the eyes), `b17_results_panel_22305.png` (the panel image), `b17_results_gauges_still_3705.png`.

## B18 (builder, 2026-12-15): in-flight points / trick pop-ups are no longer cut (run 35, FAULT 12)
- Cause (O, replay of run 35 on skyo_rg, per-prim log `SKYO_VR_POPUP_DIAG`): the pop-ups are drawn by the game as HUD-atlas sprites (glyphs TBP 0x1A41 / 0x1A40) in the band between the warning tile (ends at picture y 310) and the message box (starts at y 425), where no gauge tile is. The sphere layout only shows what is inside a tile, so they were lost. Seen in this recording: "LOW ALT!  +20 /71.43 ft" (the aerobatic points for low flying, left of centre, picture x 28-320, y 360-415; fields 4146-4433, 8323-8502, 10087-10489) and "MISS!" (centre, fields 8475-8747). The slice that stayed in the throttle tile (its top edge is y 402) was shown as a stub ("LTI"). Pictures: `docs\obj_images\b18_popup_before_4300.png` / `b18_popup_after_4300.png` (LOW ALT line), `b18_popup_before_8600.png` / `b18_popup_after_8600.png` (MISS!).
- Fix (general rule, not a special case): in a flight field a panel prim that is at most 300 x 45 field px, whose centre lies in the band picture y 300-425, and of which less than 35 % lies inside any one gauge tile, goes to `Mesh::popup` (whole). The panel image is drawn as before; the sphere layout shows one more tile, "popup" (default yaw 0, pitch 11, scale 1.3, editable in `skyo_vr_hud.ini` as `[popup]`, hot-reloaded), whose picture rectangle is the bounding box of the pop-up prims of that field (+2 px). Nothing else is drawn by that tile; the other tiles and their rectangles are unchanged. Full-field prims (fade, B17 results dimmer), the B16 banner strips and the B15 flare never reach this rule (size limit, earlier branches).
- Switch: `SKYO_VR_POPUP_TILE=0` = the old behaviour (no popup tile; prims stay in the panel list). Proof line (capped at 8, one per ~120 fields): `[skyo-vr] POPUP_TILE: field N: K pop-up prims in no gauge tile (picture rect ...) drawn whole as the central 'popup' tile ...`. No such line with the switch at 0.
- Gauges unchanged (O): the eyes image at field 3705 is byte-identical with and without the switch (0 differing bytes; `b18_popup_gauges_unchanged_3705.png`). With the switch at 0 the log has no POPUP_TILE line.
- Other 2D elements that fall outside the tiles (O, from the prim log of the whole recording; NOT changed, listed for the next fix):
  1. "ACROBATIC POINTS" counter with its 5 digits (below the compass, picture x 30-232, y 236-297; present the whole flight, thousands of prims): never shown on the sphere. It would be wrong to move it to the centre, so the popup rule starts at y 300. It wants its own tile under the compass (or a taller compass tile).
  2. The cyan / green vertical bar and the three blue blocks right of the throttle bar (picture x 108-138, y 520-640): outside the throttle tile (x 14-104); never shown.
  3. Small text to the right of the compass / left of centre, picture x 187-234, y 273-300 (end of the "ACROBATIC POINTS" label) and some other 1-pixel sprites at field (20-160, 60-100): part of item 1 and radar details; not shown.
  4. "Game Over" and the like are inside the warning tile (fine). The mission-results screen (fields 16649-17062 of this recording) is the B17 full-screen layer (fine).
- Known small defects of the fix: a pop-up prim that overlaps a tile by under 35 % still leaves its overlapping sliver visible in that tile too (a few pixels at the throttle tile's top edge for "LOW ALT!"); a fading pop-up whose bounding box reaches into the message box (seen once, rect to y 443 at field 4267) can show a piece of the message box content twice.
- Not verified: in the real headset (replay is offscreen, the eyes were checked); tile size / height for other pop-ups ("CHECKPOINT BONUS!", the rest of the score overlay) not in this recording; fields after 10400 were not re-rendered (the log of the whole 18720-field run was only read before the fix).

### B18b (builder, 2026-12-15): the ACROBATIC POINTS counter and the bar beside the throttle are shown; pop-up sliver and rectangle fixed
- Counter (O, prim log + panel images): "ACROBATIC POINTS" label and its 5 digits sit under the compass (picture x 30-232, y 236-297), drawn the whole flight, in no tile, so never visible on the sphere. New tile `points` (picture rect 14,236-246,302; yaw 0, pitch -38.2, scale 1; `[points]` in skyo_vr_hud.ini). It is the owner's "aerobatic points" very likely, together with the LOW ALT / MISS! pop-ups.
- Bar beside the throttle (O): a thin vertical bar that changes colour (cyan, light green) plus three blue blocks, picture x 104-146, y 510-650, right of the throttle bar; it is drawn all flight. What it measures is NOT identified (the colour changes with the flight state; no label). New tile `thrbar` (rect 104,510-146,650; yaw -42.2, pitch -18.9; `[thrbar]` in the ini) placed so it sits beside the throttle tile at the same scale. The throttle tile itself was NOT widened (the dash also uses its rectangle).
- Both tiles are new entries; the older tiles, rectangles and positions are unchanged. Not in the dash list: with SKYO_VR_DASH on, compass and throttle move to the dash but these two stay on the sphere (owner can hide with `on = 0` in the ini).
- Switch `SKYO_VR_ACRO_TILE=0` = as before (no tiles). Proof lines (once each): `[skyo-vr] ACRO_TILE: tile 'points' drawn (picture rect 14,236-246,302, yaw +0.0 pitch -38.2) ...` and the same for 'thrbar'.
- Pop-up defects: `settle_popup` moves a pop-up (whole) up or down in the panel image until its bounding box touches no tile, so the LOW ALT sliver in the throttle tile and the reach into the message box are gone (log: `POPUP_TILE: ... the pop-up touched a gauge tile, moved N picture px`, capped 6). Side effect: while a pop-up fades in next to a tile it moves a few px per field (-1..-4 px seen at fields 4147-4152).
- Full replay of run 35 (18720 fields) on the final build: BANNER_TILE (field 3023), FULLSCREEN_PANEL on/off pairs (8746, 12974, 13141, 16619-17063 = results screen, shown whole: `b18b_results_16800.png`), POPUP_TILE lines as above, no errors. Pictures `b18b_after_4300_counter_lowalt.png` (counter, bar, LOW ALT whole), `b18b_after_8600_miss.png`, `b18b_after_3705_gauges.png`, `b18b_after_6835.png`, `b18b_results_16800.png`.
- B20 (owner decision): `thrbar` is hidden in first person (camera mode 2 in flight, the same test as the dash), still shown in the third-person views; `points` stays everywhere; `on = 0` in `[thrbar]` still hides it always. Switch `SKYO_VR_THRBAR_FP=1` = shown in first person too. Log: `[skyo-vr] THRBAR: bar tile HIDDEN (first person) at field N ...` / `SHOWN`, one line per change.
- Not verified: headset; the flare (B15) was not re-looked at in this run; the owner's real run may show other pop-ups; the meaning of the bar.

## B22 (builder, 2026-12-15): a tile shows only its own element's prims (run 37, FAULT 13: stray orange pieces in the middle of the view)
- Cause (O, replay of run 37 with the dash on, `docs\obj_images\b22_stray_*.png`; prim log `SKYO_VR_POPUP_DIAG`): the compass has a direction POINTER: a wide band of untextured orange (rgba 0x400080ff) triangles around / below the disc whose ends swing out past the disc as the heading changes (field px x -37..184, y 28..100 over the recording; the compass picture rectangle ends at 246 x 236). Every tile was cut out of ONE shared panel picture, so a piece that lay inside another tile's rectangle showed in that tile too:
  1. bottom middle = the pointer's lower pieces inside the `points` tile rectangle (14,236-246,302; pitch -38), fields e.g. 6208-6239, 6500, 7000-9250 (`b22_stray_bottom_middle_6500.png`);
  2. "top left" = the pointer's right-hand piece (picture x 219-276, y 180-240) inside the left end of the `warning` tile (rectangle starts at x 235, pitch +17, centre of the view), fields 6208-6239, 8708-8760, 9114-9169, 9441-9519, 13698-13774, 13938-14051 (`b22_stray_top_left_8730.png`, `_6220.png`). This is a reading of the owner's words ("top left of the screen"): the piece is at the top left of that tile, upper middle of the view; not confirmed by the owner.
  The older strays are the same kind: the compass rim's bottom pixels in `points` and `warning`.
- Fix (general): every flight-field panel prim gets ONE owner tile when the mesh is built (`Draw::owner`, `hud_owner()` in vr_mesh.cpp): (1) the compass owns picture x 0-256, y 0-236 (disc + pointer), (2) an untextured triangle drawn right after a compass prim and near it (the pointer's lower pieces) is the compass's, (3) otherwise the tile whose rectangle holds the prim's centre; full-field prims (depth / fade set-up) go into every tile's picture; the B16 banner goes to `warning`, the B18 pop-ups to `popup`. The renderer draws one picture per tile (11 pictures, 1280x896, from that tile's own prims only) and the sphere tiles and the dash tiles sample their own picture, so nothing from a neighbour can show. The shared picture is still drawn for the flat panel, menus, results screen and the dump.
- The compass and the throttle tiles are drawn with margins so their whole element shows: compass rectangle +14 left, +34 right, +70 below (the pointer), throttle +24 right, +16 below (the lever tip, which used to show only through the `thrbar` tile); the tile stays placed by the old rectangle (the quad's centre is shifted), on the sphere and on the dash. Result (`b22_stray_dash_compass_closeup_8730.png`): the pointer's pieces now show whole at the compass's lower corners, on the dash too.
- Switch: `SKYO_VR_TILE_OWNER=0` = the old shared picture (no margins either). Proof lines (capped at 8, one per ~1500 fields): `[skyo-vr] TILE_OWNER: ON: 11 tile pictures of 1280x896 ...` once, and `[skyo-vr] TILE_OWNER: field N: 150 HUD prims each given to ONE tile; 26 of them also overlapped another tile's rectangle (that piece no longer shows there); 11 tile pictures drawn`. With the switch at 0: `TILE_OWNER: OFF (SKYO_VR_TILE_OWNER=0)`.
- Scan (O, prim log of the whole run-37 replay, 19000 fields, prims that overlap two or more tile rectangles): compass rim / disc over `points` and `warning` (now the compass's), the pointer (compass's), two sprites astride altitude / speed (x 878-890, y 393-417: go to altitude), the throttle lever over throttle / thrbar (throttle's, lever tip now shown by the throttle margin), and a few huge faint (alpha 4/128) dark `1a40` rectangles over many tiles (now only in `warning`: a 3 % tint no longer laid over every tile). Nothing else.
- Regression (O): run 35 replay, field 4300: counter, LOW ALT pop-up, bar beside the throttle, gauges all present (`b22_regress_4300_counter_lowalt.png`).
- Not verified: headset; the owner's "top left" reading (above); fields of run 37 after 14100 were not re-rendered after the fix (the strays of that range were only seen in the prim log); a pop-up or message that begins in x 247-256 above y 236 would be given to the compass (none seen); thrbar / points content of other flights; ownership of a prim by its centre means a wide prim astride two tiles now shows in one tile only.

## B23 check of B22 (builder, 2026-12-15): banner, results screen, cost (run 35 replay, dash + cockpit on, current build, offscreen)
- "Take Off" banner (O): field 3100 `b23_check_eyes_3100.png` shows it whole in the warning tile (panel picture `b23_check_panel_3100.png`); `BANNER_TILE` line at field 3023. Nothing broken by B22.
- Mission results screen (O): `FULLSCREEN_PANEL` on at 16620, gone at 17064; the panel picture at field 16800 (`b23_check_panel_16800.png`) is pixel-identical to the pre-B22 `b18b_results_16800.png`. The offscreen eyes dump at 16800 is byte-identical with `SKYO_VR_TILE_OWNER=1` and `=0` (it shows the world only: the flat results panel is not drawn into the offscreen eyes in either case), so this check cannot show the headset's flat panel; the code path (`sphere_now()` false, whole panel) is unchanged by B22.
- Cost (O for CPU, not measured for GPU): the renderer has no GPU timestamps, so the per-second `panel renders this second N (record X ms mean ...)` line was used (CPU time to record the panel passes). Same replay, 7000 frames, flight lines only, 2 runs each: TILE_OWNER=0 0.035 and 0.037 ms; TILE_OWNER=1 0.076 and 0.106 ms (about +0.04 to +0.07 ms per panel; max single 0.52 ms). Far under 0.5 ms, so no per-region drawing was added. GPU cost not measured (11 passes of 1280x896 with about 250 prims in total; guess: well under 0.1 ms on the RTX 4090).

## B116: per-part on / move / resize from the menu (docs\PC_OPTIONS.md "B116")
- `skyo_vr_hud.ini` keys per part: `on`, VR `yaw pitch scale` (as before), flat `fx fy fscale` (offset in 960 x 672 picture px, size factor about the tile's centre; `flat::place_tile` extra arguments, defaults 0 0 1 = the old look). Section `[speedrun]` = the speedrun panel. PC OPTIONS page HUD edits them live and writes the file. SKYO_HUD_MENU=0: no page and no flat transforms.

## B154: the level-start banner shown whole (SKYO_BANNER_WHOLE)
- Fault: the banner ("Take Off") starts about three picture-widths wide and zooms in; the warning tile (235,170)-(730,310) cut it while it moved (the B16 clip). The game shows it whole up to the edge of its picture.
- Fix (default on): the banner has its own picture, twice the width of a tile (field x -320..960, the same texels per field px), placed as an extension of the warning tile (same position, size, on/off, also with a user scale). It is not a gauge: no HUD menu or ini entry. The banner is left out of the warning tile's picture. Flat and VR.
- Side effects: the banner may overlap gauges for a moment, as in the original.
- Not used in full-screen layers (results, map-piece scene), the panel layout, SKYO_VR_TILE_OWNER=0, SKYO_VR_BANNER_TILE=0.
- `SKYO_BANNER_WHOLE=0` = as before. Log lines: `SKYO_BANNER_WHOLE=1: ON` at start, `BANNER_WHOLE: field N: first banner drawn` at the first banner.
- Memory at panel scale 2: the picture 5120x1792 with mips and its depth buffer, about 82 MB of video memory, only with the switch on.

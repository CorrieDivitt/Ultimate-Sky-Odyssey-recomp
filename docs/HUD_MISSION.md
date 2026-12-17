# HUD2: GS scissor, mission / checkpoint / catch-all tiles, trick-letter group, sharper panel (builder, 2026-12-16)

O = observed, I = inferred, G = guess. Game name `skyo_next2` (exe `build\native-skyo_next2\ps2run.exe`, game folder `games\skyo_next2`). Test files and pictures: `build\hud2\` (not in git; the pictures show game art and stay there).
`skyo_next`, `skyo_hfr`, `skyo_vr` and the worktrees were not touched. Replays were offscreen, on copies of recordings; the real headset was not used.

## Switches and defaults
| switch | what | default in skyo_next2 | elsewhere |
|---|---|---|---|
| `SKYO_VR_HUD_CLIP=1` | every flight-field HUD prim is cut at its own GS SCISSOR | 1 | off |
| `SKYO_VR_HUD_MISSION=1` | tiles `mission`, `checkpoint`, `other`; the trick-letter group | 1 | off |
| `SKYO_VR_HUD_PANEL_SCALE=1..3` | panel image and tile pictures x N (1280x896 -> 2560x1792) | 2 | 1 |
| `SKYO_VR_HUD_PANEL_MIPS=0` | at scale > 1 the tile pictures get a mip chain (default on) | | |
Defaults come from `src\vr\vr_bridge.cpp` (`kHud2Defaults`, line `... (default next2)` in the first stderr line); an environment variable wins. The compile flag `SKYO_HUD2_BUILD` (1 only for the game name `skyo_next2`) and `SKYO_NEXT_BUILD` (1 for `skyo_next` and `skyo_next2`) are written to `src\vr\vr_build_flags.h` by `tools\build_skyo_vr.sh`. Building another name afterwards rewrites that file (the next skyo_next2 build then recompiles the VR files).

## 1. Clipping (O, proved)
- Cause: the game draws the minimap's marks (type 5 fans, rgba 800080ff orange, 80ff0000 red, 80ffff00 yellow, and the 800f80ff lines) under SCISSOR (24,12)-(151,71) of the 640x224 field. Our panel pass ignored the scissor. Prim log of recording 2026-12-15 16:59, 8800 fields, `build\hud2\out\c_off\diag.txt` (new `scissor` column of `SKYO_VR_POPUP_DIAG`): 32,319 logged prims carry that scissor; **30,400 of them have their whole box outside it** (e.g. x -2..-1 at y 52). These are the orange pieces; the game's own picture has none.
- Picture: field 4800, panel image, clip off / on beside the original frame: `build\hud2\clip_panel_4800.png` (the orange bar in the middle picture is gone in the right one, which matches the original). Panel images differ only there (630 px); fields 6220 and 8730 byte-identical.
- Fix: `Draw::sc` (field px) per panel draw, `vkCmdSetScissor` per draw (`panel_draw` in `vr_render.cpp`), x2 / x4 (x4 / x8) at scale 2. A prim with no pixel inside its scissor is dropped when the mesh is built, so it can not own, log or fill a tile. Flat (menu) fields are not clipped. The B22 compass margins were kept (not needed any more for the pointer; I did not take them back).
- Log: `[skyo-hud] HUD_CLIP: field N: 28 panel prims carry a GS scissor smaller than the field; 2 of them have no pixel inside it and are dropped`.
- B59 (I60): menu fields (mission briefing, round map, title, pause, results) were NOT clipped before; the briefing text ran out of its box and the map spilled. Now the same scissor applies to them: `SKYO_VR_MENU_CLIP` (default 1, 0 = as before; the minimap-owner rule stays flight-only). Offline trial: `build\inv60\trial_scissor.png`.
- Check in skyo_vlight (hidden, B59): recording 2026-12-13_01-24-59, fields 4300-7200, clip 0 against 1: the title / hangar fields (4300-4560) are identical; the first mission briefing (fields 5000-7200) now stops at its box and the round map stays in its circle, nothing missing (`build\light\b59\m1_menu_clip.png`, `m2_menu_clip.png`); flight field 4409: panel identical, eyes within the run-to-run noise. Pause and results screens were not reached by that run.

## 2-4. New tiles (picture rectangles in the 960x672 HUD picture; yaw / pitch / scale are defaults; `[mission]`, `[checkpoint]`, `[other]` in `skyo_vr_hud.ini` move, resize or switch them off (`on = 0`); the owner's file is only read, never written; the ini needs no change)
| tile | content | rect | yaw / pitch / scale | shown when |
|---|---|---|---|---|
| mission | TIME LIMIT + countdown, AUTO PILOT! / REFUELING!, weight icons | 300,36-564,108 | 0 / +21 / 1.2 | a prim centred in the rect exists (pitch 21 is below the owner's `warning` at +28 and above the line of sight) |
| checkpoint | "Checkpoint! n/ m" whole: the 8-px textured strips (type 4, 744 per field, picture y 540-650) and the n/ m glyphs (sprites 25-100 px tall at x 560-800, y 550-622, taken only when the strips are in the field) | 30,556-930,640 (the strips sweep out to x 30..930) | 0 / -22 / 1.0 | strips in the field |
| other | every prim with colour that no tile, pop-up, banner or group owns | 0,0-960,672 | 0 / 0 / 1.0 | such a prim exists |
- Radius is the ini's global `radius` (the owner's is 2.0 m); no per-tile radius was added.
- Trick letters: all sprites of the points counter's font (found as the first textured sprite wholly inside the counter) outside the counter go to ONE pop-up group when one letter centre is left of picture x 250; the pop-up tile shows the group's box (clamped to the picture). The letters fly in from every side, large, fading, partly outside the picture (O: 8-32 prims per field, box up to -478..598). The box centre moves while they fly, so the group drifts in the view during the fly-in; at rest it is as before. `settle_popup` is not applied to a group field.
- Not twice: each prim has ONE owner (or one list) at build time. Full-field colour prims (owner 254) and the game's fade are NOT put into the new tiles (a catch-all as big as the picture would become a lit rectangle); the new tiles' passes are skipped in fields with no prims for them. Fades, wipes (banner strips, >= 200 px) and full-screen layers (pause, results) go the old ways.
- Unknown-item log (once per kind, field, picture rectangle, TBP, texture hash, type, colour; at most 120 lines; not written while a full-screen layer is up): `[skyo-hud] other: first seen at field N: picture rect ...`. In whole replays only these appeared: the 2-px box outlines of "MISS!" / "Game Over" (picture 438,309-522,311 and 429,359-531,361, plain sprites; they land in `other`, i.e. in front of you, not at the warning tile where the text is; U: whether to join them to that tile) (O, final build `v_full`, whole recording 15:09: only those two lines). An earlier build also logged the pause buttons and the results screen; their prims are now kept out of the log when a full-screen layer is up in the same field.
- Proof lines: `[skyo-hud] HUD2: SKYO_VR_HUD_CLIP ON ... SKYO_VR_HUD_MISSION ON ... SKYO_VR_HUD_PANEL_SCALE 2 = ... 2560x1792`, `[skyo-hud] TILE 'mission' SHOWN for the first time at field N`, `... TRICK_GROUP: ...`, `... CHECKPOINT: ...`.

## 5. Panel scale
- Only the image size changes; tile UVs are normalised, so nothing moves or resizes. Quad swapchain, read-back, dumps follow. Tile pictures get 12 mip levels (blit chain per tile pass) so the 2.7x minification in the eyes stays calm; `SKYO_VR_HUD_PANEL_MIPS=0` = none.
- What it gives: the game's textures are drawn at 2x sample density with the GS's linear filter (smooth edges, no new detail). More only with upscaled textures (HUD_UPSCALE.md). Picture: `build\hud2\speed_scale2_4820.png`.
- Cost: see the table below (GPU timestamps around the panel passes, new in this build: the per-second line `hud: ... panel renders this second N (record X ms ..., GPU Y ms mean Z max, WxH image)`).

## Checks (offscreen replays of copies, `build\hud2\`)
- All new switches off (`t_none2`, field 8400, skyo_next2 exe): `panel` and `panelA` byte-identical to `build\main_build\out\main_none\dump`; `eyes` differ by at most 4/255 on 53,678 px (the known variation). Same result with the first build (`t_none`: eyes identical).
- Every readout of HUD_GAPS.md, original game beside both eyes: `build\hud2\readouts.png` (forced with the selector word, recording 16:59 fields 4800-5000: weights, AUTO PILOT!, REFUELING!, TIME LIMIT 7:00 and 3:00; each shows in the mission tile in both eyes; with `SKYO_VR_HUD_MISSION=0` the weights are missing: `n_s1_off.png`). Checkpoint n/ m (natural, recording 15:09): `ck_5380.png`, `ck_5318.png` (sweep), `hand_flight.png`. Trick letters (natural): `tr_7322.png` (off: letters scattered over compass, counter and view; on: one group). Take Off, Mission Clear, results, NEXT / REPLAY / RETRY, the following menu: `hand_flight.png`, `hand_results.png` (HUD2 on = off, in both directions; flight -> results -> menu -> back is in the recording). Pause (flat map + CONTINUE / RETRY / EXIT): `chk_12990.png`.
- Whole missions: recording 15:09 (18720 fields, banner, checkpoints, tricks, pause, results, menus) `y_on2` / `y_on1` / `y_off` / `y_orig`; recording 16:59 (10424 fields, tricks, Game Over) `x_*`. No stray or doubled parts seen in the dumped fields; the `other` log above is the full list of what the catch-all ever received.
- Validation layers (`v_forced`: forced AUTO PILOT at scale 2 with mips; `v_mission`: recording 16:59 to its end; `v_full`: recording 15:09 with results): no VUID / Validation Error in stdout or stderr (the loader log shows the layer loaded).

## Not checked
Headset (SteamVR accepting the 2560x1792 quad swapchain; the look of the mission tile at 2 m; the drift of the trick group); the dash / panel layout (`SKYO_VR_HUD_LAYOUT=panel`) with the new tiles; other aircraft and missions (the checkpoint strip rule assumes type-4 strips 30-90 px tall in picture y 540-650; the mission rect assumes the readouts' places seen in the forced run); long-message boxes; the pause screen of a free flight.

## For the flat mode (branch `flat`)
Take over: the scissor per prim (the same register, same inclusive rule); the one-owner routing with `other` as the remainder layer (and the rule that full-screen layers and fades are kept out); the checkpoint-strip and trick-group rules (they are prim classifiers, independent of VR); the deferred unknown-item log; the panel-scale idea (render the HUD at 2x of 640x224, then mips). The tiles themselves, `owner_mask` and the sphere placement are VR only.

## Cost (O; same recording 16:59, 10,500 fields, offscreen, 1800x1400 eyes, runs one after the other with nothing else running: `build\hud2\out\r_*`; panel-pass GPU time from timestamps, per rendered panel, flight fields)
| setting | CPU record (ms mean) | GPU (ms mean / max) |
|---|---|---|
| all HUD2 off, scale 1 (`r_off`) | 0.06 | 0.46 / 1.15 |
| clip + mission + tiles, scale 1 (`r_s1`) | 0.06 | 0.46 / 1.37 |
| scale 2, no mips (`r_s2n`) | 0.06 | 1.61 / 3.7 |
| scale 2 with mips (`r_s2m`, the skyo_next2 default) | 0.17 | 2.24 / 5.5 |
About 33 panels are rendered per second in the replay (up to 60 in play). So scale 2 with mips costs about 1.8 ms more GPU per panel than today: at 33 / s about 6 % of a second of GPU time, at 60 / s about 11 %, in frames that also draw the eyes. The numbers move with GPU clocks (G: the same runs measured 0.17 / 0.95 ms while other replays ran, i.e. at higher clocks); a headset run will tell. Cheaper options if needed (not built): draw each tile pass only inside its own rectangle; `SKYO_VR_HUD_PANEL_MIPS=0` (-0.6 ms); scale 1. Scale 1 costs nothing measurable. Memory at scale 2: 14 tile pictures of 2560x1792 (18 MB each, +33 % with mips).

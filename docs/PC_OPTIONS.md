# PC OPTIONS menu (B69)

An in-game menu for the settings of the PC port, in the game's own look (steel banner, grey list, white selected row, teal help bar).
Source: `src/vr/vr_options.h` (pages, values, input, settings file), `src/vr/vr_options_gpu.inc` (picture, live settings in the renderer), `src/vr/vr_optfont.h` (letters, Arimo, OFL).

## Open and close
- The pad's SELECT, the keyboard's Tab, or HOTAS button 8 (`config\hotas.ini`: `button8 = select`), in the pause screen (CONTINUE / RETRY / EXIT), on the game's OPTIONS page of a mode's menu, and (B108) on the game's other menu screens: mode select, hangar, aircraft select, customise, stage and mission menus, map, weather, briefing, results (NEXT / RETRY / REPLAY / EXIT), Game Over, the card save / load screens. `SKYO_OPT_ANYMENU=0` = pause and Options page only, as B107.
- B109: the hint chip "SELECT: PC OPTIONS" is drawn at 75 % of its B108 size (same anchor, top) so it clears the game's own banner and menu text; `SKYO_OPT_HINT_SCALE` (percent, 50..100, default 75; 100 = as B108).
- A small chip "SELECT: PC OPTIONS" shows at the top of all these screens.
- Not on the title (the legal screen, Press START, NEW GAME / LOAD GAME / EXIT), NOW LOADING, fades, movies, replays and the demo: SELECT is the game's there. How the screens are told apart (B108): the renderer sets a flag when the newest game picture is a menu picture (a non-flight picture with textured 2D prims that is not the title, a loading screen or a movie); the title is recognised by the title's own textures (legal screen, Press START, the logo at full strength; the mode select shows the same logo only ghosted); the screen must hold for 12 game fields (the Game Over and results menus run in the game's modal loop, word 0x282E8C = 1 with 0x283F48 = 0, which is not the pause) before SELECT is taken. In flat the pad is taken only while our own menu picture is shown (the picture that carries the board): on a screen the game draws itself (movies, `SKYO_FLAT_MENU3D=0`) SELECT stays the game's.
- Opened from a menu screen there is no flight behind it: the menu is on black (VR: the same board in front of you), TIME OF DAY and the live pause rows only work from the pause screen (the help bar says so), everything else (settings, QUIT GAME) works. Log: `PC OPTIONS opened at game frame N from the menu screen`, `game state at vblank N: ... -> context MENU`.
- Up / down move, left / right change a value, CROSS enters or changes, TRIANGLE goes back, SELECT closes (and saves). The game gets a neutral pad while the menu is open and until every button is up again.

## Pages
FLIGHT AIDS (landing guide, open world, high flight, B218 WIND = OFF (default) / ON, key `SKYO_WIND`: an arrow and a number for the wind on your aircraft, faint chevrons for rising or sinking air; achievements are paused while it is on; Sports Model), PICTURE (shadows, lightning, texture packs, smooth motion, UFO look, UFO glow),
VIEW (flat only: field of view, render scale, HUD size and width, sides, vsync), VR (VR only: HUD distance and size, world scale, hide cockpit parts, horizon lock, recentre; B210: MISSION BRIEFING = FLAT (default) / TABLETOP / INSIDE, key `SKYO_VR_BRIEFING` 0 / 2 / 1, docs\BRIEFING_VR.md),
TIME OF DAY (B71; clock speed, one hour later, mission time),
DISTANCE (B73; draw distance, fog, fog density),
GAME (B105, flat and VR, last in the list; B125: UNLOCK ALL PLANES = OFF / ON first, live, key `SKYO_UNLOCK_PLANES`, default OFF, turning it ON asks for CROSS to confirm; SAVE REPLAY QUESTION = SKIP / ASK, live, key `SKYO_SKIP_REPLAY_SAVE`, default SKIP; docs\QOL.md; B104 had it on FLIGHT AIDS; B106 added the row QUIT GAME on this page, B107 moved it to the top list between GAME and EXIT (the list reads FLIGHT AIDS, PICTURE, DISTANCE, VIEW, (VR), TIME OF DAY, GAME, QUIT GAME, EXIT; the GAME page is SAVE REPLAY QUESTION and BACK again): CROSS asks once ("Press CROSS again to quit. Progress since your last save is lost."), a second CROSS writes the memory card file and ends the program (flat and VR, from the pause screen and from the game's Options page); UP / DOWN / LEFT / RIGHT / TRIANGLE / SELECT withdraw the question (TRIANGLE only cancels while the question is armed; otherwise it closes the menu as before); log `[skyo-options] QUIT GAME chosen: the memory card file is written, the game ends`; `SKYO_QUIT_ITEM=0` hides the row; the page's EXIT row only closes the menu).

SPEEDRUN (B114, flat and VR, after GAME and before QUIT GAME; hidden with `SKYO_SPEEDRUN_MENU=0`): TIMER OFF / ON (key `SKYO_SPEEDRUN`, default OFF, live: OFF stops and clears the run and hides the panel; ON = engine + panel + start at Begin Mission), CATEGORY LEVELS / NG+ / ANY% (key `SKYO_SPEEDRUN_CATEGORY` = levels / ngplus / any, default LEVELS, live; a change clears the run), GHOST OFF / ON (key `SKYO_GHOST`, default OFF; OFF stops recording and hides the ghost at once, ON takes effect at the next flight start). Saved in saves\skyo_settings.ini like the other rows; the launcher switches -Speedrun / -Ghost (real environment) give the start values. B115: row GHOSTS (key SR_GHOSTS, hidden with `SKYO_GHOST_LIBRARY=0`) opens a submenu LEVELS / NG+ / ANY%: LEVELS = missions with ghosts, then one mission's ghosts (race one, USE FASTEST), best IL time and recent clears; NG+ / ANY% say coming later (docs\SPEEDRUN.md B115). The lists scroll like the pages; TRIANGLE goes up one level. B123: in category LEVELS the run starts when the level loads (not at the briefing), NG+ only at a real Begin Mission, and the panel hides when no run is running (`SKYO_SPEEDRUN_LEVEL_START` / `_BM_CONFIRM` / `_HIDE_IDLE`, default 1, 0 = B122; docs\SPEEDRUN.md "B123"). VR: the game's menu panel is drawn in each eye by default (`SKYO_VR_HUD_TARGET=quad` = the old XR quad layer; docs\HUD_PANEL_BUILD.md "B123").
The help bar says when a change shows: "Shown at once", "Applies on resume", "Applies at the next aircraft select", "Applies after a restart".

## Flight preview
Opened from the pause in flight, the last flight picture stays behind the menu (flat: full window width; VR: in stereo, the menu board in front of you), so shadows, FOV, sides, UFO glow ... can be seen at once.
The HUD is hidden while the menu is open. From the Options page there is no preview (black behind the board).

## Settings file
`saves\skyo_settings.ini` (next to the memory card; `SKYO_SETTINGS_FILE=<path>` moves it, `=none` turns file reading and writing off). Sections `[common]`, `[flat]`, `[vr]`; the keys are the environment variable names.
Priority: environment variable, then the file, then the built-in default. Read at the start of the program, before every other reader. The effective-settings line in the log marks each value `(file)`, `(env)` or `(default beta)`.
Written when the menu closes (temp file, then rename). Only the values you changed in the menu are written (the rest keep following the built-in defaults); delete the file to go back to the defaults.
The beta builds (`skyo_beta`, `skyo_flat_beta`) have the features as built-in defaults (landing guide any, open world, own land, sun shadows, lightning, ceiling 30000 m with the density hold, UFO look and glow, Sports Model); the launchers set none of them (only the `-No...` switches turn one off for a run).
The small VR files (`skyo_vr_viewlock.ini`, `skyo_vr_hud.ini`, `skyo_vr_dash.ini`) default to `saves\` in the beta, not the working directory.

## Switches
- `SKYO_PC_OPTIONS=0`: no menu, no hint, no file read, no pad hook (the game as before B69).
- `SKYO_SETTINGS_FILE=none`: no settings file.
- `SKYO_PC_OPTIONS_LOG=1`: logs the game state words the menu uses and every change.
- `SKYO_OPT_PAD_TEST=<from>-<to>:<hex>[,...]` (test only, B104): ORs those pad bits into the pad at those game fields before the menu sees it (Select 1, Start 8, Up 10, Right 20, Down 40, Left 80, Cross 4000); `<from>-<to>:=<hex>` sets the pad instead (a replay holds buttons). Lets a hidden replay open the menu, change a row and close it.

## Runtime patch
`tools\pnr_patches\skyo_pad_menu.patch` (the 13th patch, after `skyo_halt_guard`): after the pad filter in `latch_pads`, port 2 is made neutral while the menu is open and port 1 is handed over even on frames where the host changed nothing.
The symbol is weak, so a bridge without the menu still links.

## Not live
Sports Model (applies after a restart), UFO look (on resume; it is built into the mesh; "after a restart" if the build started with it off), hide cockpit parts (next first-person camera), the game's own settings.

## How the Options page is recognised
The pause is the game's own modal loop (words 0x282E8C = 1 and 0x283F48 != 0 at the vblank). The game has no state word for its Options page that we found (compared 5.7 MB of RAM at four moments); instead the renderer notes that the newest non-flight picture draws the OPTIONS banner texture (hash in `vr_options.h`, `kOptionsBannerTex`). Seen in the Sky Canvas mode's Options page; other modes' pages are not checked (the same routine is likely).
`SKYO_PC_OPTIONS_LOG=1` prints the state words and, for each new menu picture, its panel texture hashes (to find the marker again if a page is missed).

## Checked (B69, hidden replays, pictures in build\options\b69)
Flat: pause hint and menu over the frozen flight picture, navigation, no leak (CONTINUE stays), FOV live (preview widens), sides black after closing, Options page menu on black, game input back after closing.
VR (offscreen, both eyes): menu board in front of the frozen flight picture, HUD distance moves the board, the hint is in the panel picture.
Shadows: the toggle reaches the renderer (log line) but the stormy test scene shows almost no difference.
Not checked: a real headset, mission and Adventure pauses, other modes' Options pages, the GS-fallback menu picture (no hint there), UFO look / glow in a UFO flight.

## TIME OF DAY (B71)
The page with the keys of SKYO_CLOCK_CTL (docs\GAME_CLOCK.md), so that people find them: CLOCK SPEED (left / right: stop, 1X, 60X, 600X, 3600X; shows MISSION until a key or a row was used, and the time of day), ONE HOUR LATER (CROSS), MISSION TIME (CROSS: the mission's own time again).
The help line of each row names the key (Page Up / Page Down, Insert, Delete). The rows send the same events as the keys into the same code (`clock_vblank` in `vr_bridge.cpp`); the log says `menu: faster` etc.
Only from the pause screen of a flight (from the Options page the rows say so and do nothing). The change is applied when the flight resumes ("Shown when you resume": the frozen preview is the last picture the game drew and is not re-lit);
the clock does not run in the pause. The clock state is per flight and is never written to the settings file. `SKYO_CLOCK_CTL=0` hides the page.

## DISTANCE (B73)
Three rows, flat and VR, saved to the settings file like the others (the keys are the old environment names, so an environment variable still wins at the next start):
- DRAW DISTANCE (`SKYO_FAR`): STOCK (the game's 2000 m) / 4 / 8 / 12 / 20 / 30 km / MAX (B75; the default: the game at the beta's 12 km, nothing cut for our own passes = the picture as before B75; settings-file value `max`). Needs the far cave (the beta builds have it; the log line says so). The value is written into the game's far words at every vblank (`far_vblank`, docs\FAR_BUILD.md); STOCK writes the stock 2000 m back. The renderer's far plane and the edge fog's start / end follow it.
- FOG (`SKYO_VR_NO_FOG`): OFF (the beta default; 1) / ON (0 = the fog as the game draws it, recomputed for our near plane by FOG_FIX, docs\FOG.md). OFF also turns our edge fog off (when the far land is not drawn the edge fog would otherwise ignore NO_FOG).
- FOG DENSITY (`SKYO_VR_FOG_SCALE`): HEAVY 0.5 / NORMAL 1 / LIGHT 2 / THIN 4. Only when FOG is ON.
All three are "applies on resume" (the help bar says so): the fog is part of the vertices of each mesh and the draw distance is read by the game's next frame, so the frozen preview behind the menu does not change; the next picture of the flight does. They work in both builds (the mesh builder and the bridge are shared).
The old readers keep their static reads of the environment; the menu sets live overrides (`L_FAR`, `L_NOFOG`, `L_FOGSCALE` in `vr_options.h`) that `skyo_far_m()`, `no_fog()`, `fog_scale()` and `fog_edge()` ask first (-1 = never set, then the old code).
Switch: `SKYO_OPT_VIEW=0` hides the page and never sets the overrides (the old behaviour exactly). Log: at start `[skyo-options] DISTANCE page ...` (switch state, start values, whether the cave is there), on a change `draw distance now ...` / `fog now ...` / `fog density scale now ...` and the usual `[skyo-options] KEY = value`.

### B75: the page reaches our own passes
B73 changed only what the game draws (its far words and the vertex fog of its meshes). In the beta the picture is mostly ours (own land, far land, our sea, far objects), so the page showed almost nothing. Now those passes follow it too (flat and VR, both eyes the same, live on resume like the rest; switch `SKYO_OPT_VIEW_OWN=0` = the B73 behaviour exactly).
- FOG = ON: the far-land / own-land / far-object shaders (`far.*`, `far_sh.*`) and the sea shaders (`sea.frag`, `sea_sh.frag`) apply the game's own fog curve. The mesh builder (`vr_mesh.cpp`, `Mesh::own_fog_a / own_fog_b`) turns the game's numbers into F = clamp(a + b / d): a = K * (1/near) * S * B / 255, b = K * (1/near) * S * A / 255, with K = the game's fog constant (0x26E21C, follows visibility and weather), A and B = the game's depth mapping Z = B + A / w, S = FOG DENSITY (HEAVY 0.5, NORMAL 1, LIGHT 2, THIN 4), d = distance from the eye in game metres (radial). That is the same curve the game meshes get in their vertices, so land, objects and meshes join. Colour = the game's FOGCOL of the first fogged prim of the field (falls back to the clear colour; so it follows the time of day and the weather). Sky: unchanged. FOG = OFF: exactly the picture as before.
- DRAW DISTANCE (except MAX): the same shaders draw nothing beyond the chosen distance and fade the last 20 % into the fog colour; far-land chunks and far objects wholly beyond it are not even drawn. STOCK = 2000 m for our passes too. MAX (default) = no limit for our passes (and the game side stays at 12 km: `SKYO_FAR` unset or `max` = 12000 for the game); `SKYO_FAR=<number>` in the environment or the settings file limits our passes to that number (`SKYO_FAR=0` = 2000 m).
- Push constants: the far family layouts are now 128 bytes (org + fog; org was the shadow variant only), the sea uniform block has a `fogp` vec4. Cost: one length and a mix per pixel, nothing when FOG is OFF and the limit is MAX.
- Log: at start `[skyo-options] own passes (...) follow the DISTANCE page: ON (SKYO_OPT_VIEW_OWN=0 = off); draw limit at start N m`; when fog or limit change reaches the renderer: `[skyo-vr] own-pass fog ON range a..b m, colour r,g,b; draw limit N m (0 = none)` (or `fog OFF`).
- Not covered: the older host sea plane (SKYO_VR_SEA=0) and the game's sky, clouds and wash; the game's own meshes keep their vertex fog.

## B79: pause in our look in VR, live preview of rows (SKYO_PAUSE_OURS, SKYO_OPT_LIVE)
- VR pause (SKYO_PAUSE_OURS, default 1; 0 = as before): the held flight picture stays in the world (head-tracked, both eyes), the game's pause menu / map is drawn live on a 4:3 board (like the PC OPTIONS board, `vr_options_gpu.inc` pzv_*). The VR gauges are hidden while the board is up (as behind PC OPTIONS). Pause meshes are never adopted, so no flat flash.
- Live preview (SKYO_OPT_LIVE, default 1; 0 = rows act as before): the pause loops redraw the frozen scene every field, so the builder builds each valid pause field a second time as a flight picture (`Mesh::live`, `live_pause_build`). When a row changes (`Item::needs_step`) the first live mesh 3 fields later becomes the held background (`live_due`, log `[skyo-live] ADOPTED`).
- TIME OF DAY: the clock word is written at once in the pause and the game's light function 0x1B1108 runs once through a 4-word cave (`tools\pnr_patches\pause_cave`, syscall 0xE4, runtime patch `skyo_pause_step.patch`). Proven: 14:20 -> 21:20 changes the light behind the menu at once (VR and flat).
- Row table (menu over a pause): live now = TIME OF DAY rows, UFO LOOK (either way), UFO GLOW, DRAW DISTANCE (game meshes), and the rows of our own passes (shadows, texture packs, FOV, render scale, HUD, vsync, VR HUD). On resume = WORLD SCALE (picture identical in the live mesh: not proven live), HIDE COCKPIT PARTS, HORIZON LOCK, LANDING GUIDE, LIGHTNING (relabelled; set at the camera build / flight steps). Restart = SPORTS MODEL.
- Resume: the steer log (alt, speed, view words per field) of a moving flight with 4 rows changed in a pause equals the same replay without the menu for every field.

## B116: the HUD page (SKYO_HUD_MENU, default 1; 0 = no page, no flat part transforms: the B115 look)
- Where: top list FLIGHT AIDS, PICTURE, **HUD**, DISTANCE, VIEW, (VR), TIME OF DAY, GAME, SPEEDRUN, QUIT GAME, EXIT. Flat and VR.
- Page HUD: one row per HUD part with ON / OFF (COMPASS / MAP, CLOCK, AIRCRAFT ICON, ALTITUDE, SPEED, THROTTLE, MESSAGES, WARNING, POP-UPS, POINTS COUNTER, THROTTLE SIDE BAR, MISSION INFO, CHECKPOINT LINE, OTHER HUD, SPEEDRUN PANEL), then RESET ALL and BACK. MESSAGES, WARNING and MISSION INFO say "It carries mission instructions". "MOVED" shows on a part that is not at its default.
- CROSS on a part: SHOWN (OFF / ON, saved at once), EDIT, RESET (this part back to the game's look, its lines removed from the file), BACK.
- EDIT (only from the pause screen of a flight, there is a flight picture behind): the board hides, the HUD shows, a chip at the bottom shows the part's values and the keys. D-pad or left stick moves (speeds up while held), L1 / R1 sizes, CROSS (or SELECT) saves, TRIANGLE cancels. Flat: X / Y in HUD-picture pixels (960 x 672) and SIZE about the part's centre; VR: YAW / PITCH in degrees and SIZE.
- File: `skyo_vr_hud.ini` (the layout file the renderer already reads; path logged at start-up as `[skyo-hud] SKYO_HUD_MENU ON ... saved in <path>`). Keys per part section: `on` (both), flat `fx fy fscale`, VR `yaw pitch scale`. Comments and other keys stay; a value equal to the built-in look is removed. Our own saves are not re-read (`skip_mtime`), a hand edit is still picked up within a second.
- Speedrun panel = part `speedrun`: flat `fx fy fscale` (offset and size about its centre on top of SKYO_SPEEDRUN_HUD_POS / _SCALE, which stay the base); VR `yaw pitch` = offset in degrees from its place on the board, `scale` = size factor.
- Code: `src\vr\vr_hudcfg.h` (shared table, ini patcher), `vr_options.h` (page, pad, picture), `vr_render.cpp` (parser, `hud_publish`, `hud_shared_apply`, `panel_active` shows the HUD in EDIT), `vr_flat.h place_tile` (fx fy fs), `vr_flat_render.inc`, `vr_speedrun_gpu.inc`.
- Log: `[skyo-hud] EDIT started|saved|cancelled`, `SHOWN changed`, `RESET`, `RESET ALL`, `<part>: saved to <file>`.
- Not done: moving the popup tile's 'trick letters' group (it stays on the 4:3 box, only the transform is applied), the catch-all remainder picture (`flat_remainder`) is not moved, VR EDIT of the speedrun panel needs TIMER ON to be seen.

## B118: compact lists (SKYO_OPT_COMPACT, default 1; 0 = exactly as B117)
The empty band between the banner and the first row is gone: rows start right under the banner (first baseline 218, pitch 58 instead of 332 / 68) and 11 rows fit before the help bar (B117: 8, so the 10 / 11 row top list scrolled). Applies to the top list and every page list, the HUD page and SPEEDRUN > GHOSTS (gv 1). The GHOSTS lists with lines above the rows (LEVELS table, one mission, full-run notice) keep the old layout and scroll. Help text, hint chip and colours are unchanged. Start-up log: `SKYO_OPT_COMPACT ON ...`.

## B120: HUD part page shows the real ON / OFF

Bug (owner, run sr04, flat): on a HUD part's page, LEFT / RIGHT on SHOWN seemed to do nothing, though the list showed the new value after backing out. Cause: `hud_draw` (vr_options.h) took the part's ON value only for the list rows; for the SHOWN row it kept the default `on = true`, so "ON" was always lit while the value did change (and was saved). Fix: the SHOWN row reads the part's real value. Switch `SKYO_HUD_MENU_FIX` (default 1; 0 = as B119), logged at start-up as `[skyo-hud] SKYO_HUD_MENU_FIX ON ...`. Flat and VR share the drawing. EDIT, RESET and BACK are CROSS actions with no value, unchanged.


**B121** (owner request): on a HUD part page, CROSS on the SHOWN row no longer toggles; it does what BACK / TRIANGLE does (back to the HUD list, cursor on the part; the value is already saved on each change). LEFT / RIGHT still switch ON / OFF. Help line: "LEFT / RIGHT: ON or OFF. CROSS: done." EDIT, RESET, BACK and the other pages unchanged. Switch `SKYO_HUD_CROSS_BACK` (default 1; 0 = as B120, CROSS toggles), logged at start-up as `[skyo-hud] SKYO_HUD_CROSS_BACK ON ...`.

## B131: INVERT ORBIT X / Y
Two rows (keys `SKYO_CAM_INVERT_X`, `SKYO_CAM_INVERT_Y`; OFF / ON, default OFF, live) on the VIEW page (flat) and the VR page: reverse the right stick's orbit in the chase views 0 and 3 (docs\CAMERA_CONTROLS.md). Other B131 switches that have no row: docs\VR_SCENES.md.

## B133: no new rows
The HUD page's EDIT now shows the SPEEDRUN PANEL part (with a preview time when no run is on; `SKYO_SR_PANEL_IN_EDIT`, default 1) in flat and VR, so it can be moved and resized like the other parts. Other B133 switches have no row: docs\VR_SCENES.md.

## B126: DRAW DISTANCE without SMART in Adventure
At the pause screen of an Adventure mission (mode word 0x283F7C == 0) the DRAW DISTANCE row has no SMART step and shows MAX if SMART is saved; the saved setting is kept (see DRAW_DISTANCE.md). `SKYO_SMART_ADVENTURE=1` = as before. Free Flight and the other modes offer SMART.

## B149: INTRO SKIP
GAME page, after SAVE REPLAY QUESTION: INTRO SKIP = OFF / ON (key `SKYO_SKIP_INTRO` = 0 / 2, default ON, applies after a restart; docs\INTRO_SKIP.md). Not mirrored on the launcher's settings page.

## B151: hint in mission briefings, CONTROLS page
- The hint "SELECT: PC OPTIONS" is not drawn during a mission briefing (game word 0x282F10 not 0) nor for half a second after it. `SKYO_OPT_BRIEFING_HINT=1` shows it there again. Sky Canvas briefings use another game page and are not covered yet. Log: `mission briefing started / ended`.
- CONTROLS > GAMEPAD: docs\CONTROLS.md. With `SKYO_PAD_MAP` on, SELECT closes PC OPTIONS when released (holding it 5 seconds resets the gamepad buttons).


## B152: smaller text, CONTROLS > HOTAS
- PC OPTIONS text is smaller than the original: option rows 46 -> 40 px nominal (B153), title, help box and bottom line 46 -> 44 px in proportion (B152). `SKYO_OPT_FONT_SMALL=0` = the original size, `1` = rows at the B152 size too. The hint, messages, HUD and other menus are unchanged.
- CONTROLS > HOTAS: docs\CONTROLS.md.

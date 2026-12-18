# PC OPTIONS menu (B69)

An in-game menu for the settings of the PC port, in the game's own look (steel banner, grey list, white selected row, teal help bar).
Source: `src/vr/vr_options.h` (pages, values, input, settings file), `src/vr/vr_options_gpu.inc` (picture, live settings in the renderer), `src/vr/vr_optfont.h` (letters, Arimo, OFL).

## Open and close
- The pad's SELECT, the keyboard's Tab, or HOTAS button 8 (`config\hotas.ini`: `button8 = select`), in the pause screen (CONTINUE / RETRY / EXIT) or on the game's OPTIONS page of a mode's menu.
- A small chip "SELECT: PC OPTIONS" shows at the top of both screens.
- Up / down move, left / right change a value, CROSS enters or changes, TRIANGLE goes back, SELECT closes (and saves). The game gets a neutral pad while the menu is open and until every button is up again.

## Pages
FLIGHT AIDS (landing guide, open world, high flight, Sports Model), PICTURE (shadows, lightning, texture packs, smooth motion, UFO look, UFO glow),
VIEW (flat only: field of view, render scale, HUD size and width, sides, vsync), VR (VR only: HUD distance and size, world scale, hide cockpit parts, horizon lock, recentre),
TIME OF DAY (B71; clock speed, one hour later, mission time),
DISTANCE (B73; draw distance, fog, fog density).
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
- DRAW DISTANCE (`SKYO_FAR`): STOCK (the game's 2000 m) / 4 / 8 / 12 / 20 / 30 km. The beta's default is 12 km. Needs the far cave (the beta builds have it; the log line says so). The value is written into the game's far words at every vblank (`far_vblank`, docs\FAR_BUILD.md); STOCK writes the stock 2000 m back. The renderer's far plane and the edge fog's start / end follow it.
- FOG (`SKYO_VR_NO_FOG`): OFF (the beta default; 1) / ON (0 = the fog as the game draws it, recomputed for our near plane by FOG_FIX, docs\FOG.md). OFF also turns our edge fog off (when the far land is not drawn the edge fog would otherwise ignore NO_FOG).
- FOG DENSITY (`SKYO_VR_FOG_SCALE`): HEAVY 0.5 / NORMAL 1 / LIGHT 2 / THIN 4. Only when FOG is ON.
All three are "applies on resume" (the help bar says so): the fog is part of the vertices of each mesh and the draw distance is read by the game's next frame, so the frozen preview behind the menu does not change; the next picture of the flight does. They work in both builds (the mesh builder and the bridge are shared).
The old readers keep their static reads of the environment; the menu sets live overrides (`L_FAR`, `L_NOFOG`, `L_FOGSCALE` in `vr_options.h`) that `skyo_far_m()`, `no_fog()`, `fog_scale()` and `fog_edge()` ask first (-1 = never set, then the old code).
Switch: `SKYO_OPT_VIEW=0` hides the page and never sets the overrides (the old behaviour exactly). Log: at start `[skyo-options] DISTANCE page ...` (switch state, start values, whether the cave is there), on a change `draw distance now ...` / `fog now ...` / `fog density scale now ...` and the usual `[skyo-options] KEY = value`.

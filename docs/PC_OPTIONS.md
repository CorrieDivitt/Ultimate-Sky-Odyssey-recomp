# PC OPTIONS menu (B69)

An in-game menu for the settings of the PC port, in the game's own look (steel banner, grey list, white selected row, teal help bar).
Source: `src/vr/vr_options.h` (pages, values, input, settings file), `src/vr/vr_options_gpu.inc` (picture, live settings in the renderer), `src/vr/vr_optfont.h` (letters, Arimo, OFL).

## Open and close
- The pad's SELECT, the keyboard's Tab, or HOTAS button 8 (`config\hotas.ini`: `button8 = select`), in the pause screen (CONTINUE / RETRY / EXIT) or on the game's OPTIONS page of a mode's menu.
- A small chip "SELECT: PC OPTIONS" shows at the top of both screens.
- Up / down move, left / right change a value, CROSS enters or changes, TRIANGLE goes back, SELECT closes (and saves). The game gets a neutral pad while the menu is open and until every button is up again.

## Pages
FLIGHT AIDS (landing guide, open world, high flight, Sports Model), PICTURE (shadows, lightning, texture packs, smooth motion, UFO look, UFO glow),
VIEW (flat only: field of view, render scale, HUD size and width, sides, vsync), VR (VR only: HUD distance and size, world scale, hide cockpit parts, horizon lock, recentre).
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

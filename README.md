# Ultimate Sky Odyssey Recomp

Sky Odyssey (PS2, 2000, USA release `SLUS_201.34`) as a native Windows PC port, for a normal screen and for VR. The game's code is recompiled to a PC program, and our own Vulkan renderer draws the 3D world.

This is work in progress. Please consider it experimental for the time being.

**You need your own copy of the game.** This repository holds no disc image, game files, recompiled game code or game pictures, and it never will. Please don't ask for them or post them here.

## What works

**Picture and view**
- **VR:** every camera view in stereo, through SteamVR. It is tested on one headset, the Steam Frame. The game's menus are drawn inside each eye.
- **Flat screen:** any window shape up to ultrawide, with the gauges at the edges of the screen.
- **Smooth motion** above the original 60 pictures a second, in both versions. *(New in 0.5.0, flat only:* **even motion**, which keeps that movement steady at your screen's refresh rate; key M switches it.)
- Land and scenery drawn to the edge of the world, with a draw distance and fog you choose ([docs/DRAW_DISTANCE.md](docs/DRAW_DISTANCE.md)); one open world in Free Flight.

**New in the picture in 0.5.0** (what is marked * needs the far land, which is ticked by default at install)
- **Woods made of millions of 3D trees**\*, with bushes, stones and grass tufts. Choose how full in the launcher's **Graphics** tab (Forest: Off, Light, Normal, Full).
- **A new sky with real clouds** that shade the land. Choose how many in the **Graphics** tab (Clouds: None, Few, Normal, Many); key **N** steps through three cloud styles. Storms stay as they were.
- **Night:** a moon that rises and sets, stars, town windows that light up, and a smoother change at dusk and dawn.
- **Sun shadows**\* from the land, aircraft, buildings and turning windmills, with soft shading where walls meet the ground. Off on a new install: switch them on in the **Graphics** tab or under PC OPTIONS > PICTURE > SHADOWS.
- **Your plane** catches real light and shades itself, and its paint keeps its colour in bright sun. **Wing-tip trails** are softer and follow the light; they appear when the game's own would.
- **Ground** with finer detail\*, and **cliffs** with ledges and cracks (PC OPTIONS > PICTURE > CLIFFS: Off, Subtle, Strong).
- **Rivers and lakes** now reach the horizon in their own colour, lakes have shallow edges, and the **sea** has a new look.
- **Dark caves and a lamp**\* on your plane, with a low and a high beam (**H**, or hold the left stick click and press Triangle / Y). Each press steps through low, high and off. It never comes on by itself unless you switch on LAMP AUTOMATIC (PC OPTIONS > PICTURE).
- Waterfall foam, mist, surf, chimney smoke and air currents show from 4 km, and windmill blades no longer jump as you approach.

**Also in the picture**
- New birds and rain, optional sharper textures (a separate step that you build from your own disc), a sun that hides behind land, lightning that lights the land, and a day-night clock you can speed up, stop or set (PC OPTIONS > TIME OF DAY).
- A landing guide for any runway.
- Sharper full-frame intro movies ([docs/MOVIES.md](docs/MOVIES.md)); so far only the boot movie is confirmed sharp.

The 0.5.0 graphics need more graphics power than 0.4.0. Each of the big ones can be turned down or off ([release notes](docs/RELEASE_NOTES_0.5.0.md#good-to-know)). Version 0.5.1 fixes a crash on the GeForce GTX 1080 Ti and a game that did not start on some PCs ([notes](docs/RELEASE_NOTES_0.5.1.md)). Version 0.5.2 fixes single pictures in which the cockpit frame and the map jumped or flickered when the processor was busy ([notes](docs/RELEASE_NOTES_0.5.2.md)).

**Controls and VR cockpit**
- A seat, gauges and controls for each plane in VR, plus horizon lock and pitch lock.
- Right-stick camera, gamepad, keyboard, and HOTAS. See [Controls](#controls).
- **Briefings on a table** *(new in 0.5.0, VR only, off by default)*: PC OPTIONS > VR > MISSION BRIEFING: TABLETOP. Turn, tilt and zoom the map; INSIDE puts you in the scene instead.
- **Wind display** *(new in 0.5.0, off by default)*: PC OPTIONS > FLIGHT AIDS > WIND shows the wind on your aircraft, its strength and whether the air is rising or sinking.
- **Your own buttons:** set them in the launcher's **Controls** tab *(new in 0.4.0: gamepad, HOTAS, keyboard and mouse)*, or in the game under PC OPTIONS > CONTROLS, which has a page for the gamepad and one for a HOTAS or any other USB joystick, throttle or pedals ([docs/CONTROLS.md](docs/CONTROLS.md)).
- **The Sports Model:** a new aircraft added by this port, a third UFO for Free Flight. It is the extra entry after the last UFO on the Select Aircraft screen (offered in Free Flight only; in Adventure the list ends at the last UFO). It hovers at zero throttle, never stalls, flies straight up and down, has a warp drive to very high altitude, and lands softly ([controls](#controls)).

**Menus and settings**
- **PC OPTIONS:** the port's own settings menu, in the game's style. Press Select (Tab on the keyboard) in the pause screen, on the game's Options page or on most of the game's menu screens. Pages for flight aids, picture, draw distance, view, time of day, game, controls, speedrun and the HUD. It fits without scrolling, shows most changes at once and saves them ([docs/PC_OPTIONS.md](docs/PC_OPTIONS.md)).
- **HUD menu:** show, hide, move and resize each part of the HUD ([docs/HUD_LAYOUT.md](docs/HUD_LAYOUT.md)). *New in 0.5.0:* **HIDE ALL** clears the whole screen at once; switching it off brings your own layout back.
- **Quick save and quick load** from anywhere in a level, flat and VR ([docs/QOL.md](docs/QOL.md); keys in [Controls](#controls)).
- **Small conveniences** ([docs/QOL.md](docs/QOL.md)): an EXIT item on the title menu, QUIT GAME in PC OPTIONS, and an option (on by default) that skips the "save the replay?" question after a flight.

**Achievements** ([RetroAchievements](https://retroachievements.org)) *(new in 0.5.0, optional, off by default)*
- Log in with a free RetroAchievements account in the launcher's **Achievements** tab and switch **Earn achievements while playing** on. It works in flat and VR, with a pop-up when you earn one.
- Casual mode only: no hardcore and no leaderboards. RetroAchievements has approved the port for casual play. The landing guide, the far markers and the time of day control may stay on while you earn.
- Earning pauses while you use Unlock All Planes (until you restart the game), the Sports Model or the wind display (until the mission ends), and after loading an older quick save (until your next flight).
- Your list is in the launcher, and as text in the game under PC OPTIONS > ACHIEVEMENTS. How it works and what to report: [docs/BETA_TESTERS.md](docs/BETA_TESTERS.md#achievements-retroachievements).

**Speedrun timer and ghosts** ([docs/SPEEDRUN.md](docs/SPEEDRUN.md)) *(new in 0.3.0, still in testing, off by default; turn them on in PC OPTIONS > SPEEDRUN)*
- A timer panel with three categories (LEVELS, NG+ and ANY%), splits for each mission and NEW RECORD. LEVELS times a mission from when the level loads.
- Ghost racing against your saved flights, with a ghost library and a GHOSTS menu, in flat and VR. The ANY% New Game auto-start is not built yet, and LiveSplit output is untested.

**Install**
- A launcher that builds the game from your own disc, with a new look in 0.4.0: tabs for Install, Play, Controls, Graphics, Achievements *(0.5.0)* and Help, low-end defaults for new installs and a bug-report button ([docs/BETA_TESTERS.md](docs/BETA_TESTERS.md)).

Known faults and what comes next: [docs/STATUS.md](docs/STATUS.md).

## Where to start

The easiest way is the launcher in the [latest release](https://github.com/CorrieDivitt/Ultimate-Sky-Odyssey-recomp/releases/latest):

1. Download `SkyOdysseyBeta-<version>.zip` and unpack it into a folder of its own with a short path, such as `C:\SkyOdyssey` (not inside OneDrive).
2. Double-click **`Start Sky Odyssey Beta.cmd`**.
3. In the **Install** tab press **Browse** and pick your own USA disc image (one `.iso` file). Choose VR, flat or both, and press **Install**. The launcher makes the program from your disc on your PC; the first install takes about 20 minutes on a fast PC (longer on slower ones), needs about 6 GB free while it builds and keeps about 2.8 GB. Far land is optional (tick box), and new installs start on low-end settings you can raise in the launcher.
4. The **Play** tab starts the game; **Controls** and **Graphics** hold the settings. Press **Play**.

**Updating:** unzip the new version over your old folder (replace the files), start the launcher and press **UPDATE**. Your memory card, settings and buttons stay; **quick saves made before 0.5.0 will not load**. *(The launcher shows the UPDATE button from 0.4.0 on.)*

The release holds only our launcher and scripts, never the game. Full steps, requirements and how to report a problem: [docs/BETA_TESTERS.md](docs/BETA_TESTERS.md).

| You want to | Read |
| --- | --- |
| Install and play with the launcher (about 20 minutes, 2.8 GB; about 1.5 GB without the far land) | [docs/BETA_TESTERS.md](docs/BETA_TESTERS.md) |
| Build it by hand, for developers | [docs/BUILDING.md](docs/BUILDING.md) |
| Find the keys and buttons | [Controls](#controls), below |
| Help | [CONTRIBUTING.md](CONTRIBUTING.md) |
| See what is broken or planned | [docs/STATUS.md](docs/STATUS.md) |
| Learn how the game works inside | [docs/README.md](docs/README.md) |

## Controls

The game's own controls are unchanged: the pad, the keyboard and the HOTAS all do what the original game does. This chapter lists only what the port adds. VR means the SteamVR build (`skyo_beta`), flat means the window build (`skyo_flat_beta`).

PC OPTIONS is the port's own settings menu, drawn in the game's style. Each added key or button has a setting that turns it off.

### Keyboard

The keyboard plays the game's pad through `saves\keys.ini` (written the first time you start; edit it to change keys). The runtime's defaults:

| Keys | Pad button |
| --- | --- |
| Arrow keys | D-pad |
| W A S D | Left stick (fly) |
| I J K L | Right stick (the camera) |
| Space, Enter | Cross |
| E | Circle |
| Left mouse button | Square |
| Right mouse button | Triangle |
| Left Shift / F | L1 / R1 |
| Q / R | L2 / R2 |
| X / C | L3 / R3 |
| Esc | Start |
| Tab, Backspace | Select |

Keys the port adds:

| Key | What it does | Where |
| --- | --- | --- |
| Tab | Opens PC OPTIONS (the same as Select) | Pause screen, the game's Options page and (B108) the game's other menu screens (not the title, loading screens, movies, replays); flat and VR |
| F9 | Recentres the view on where you sit now | VR |
| F9 | In-game problem report: saves the picture you see, the log and a save of that moment in `saves\reports` ([docs/BETA_TESTERS.md](docs/BETA_TESTERS.md)). Shows REPORT SAVED for 2 seconds | Flat |
| Shift + F9 | The same report in VR (the picture is the left eye) | VR |
| F3 | Horizon lock on / off | VR, first-person flight only |
| F4 | Pitch lock on / off | VR, first-person flight only |
| F7 | Hides or shows the cockpit parts (frame, glass, propeller, struts) | VR, first-person flight |
| F6 | Smooth motion: off, then interpolate, then extrapolate, then off again | Flight; flat and VR |
| Shift + F6 | Smooth motion in the outside views (chase and the others) on / off. On by default | Flight; flat and VR |
| H | Cave lamp: each press low beam, high beam, off; hold half a second for off (or automatic, if LAMP AUTOMATIC is ON) | Flight; flat and VR |
| N | Next cloud style: loose groups, large groups (the default), medium groups | Flight; flat, and VR with the game window in front |
| M | Even motion on / off (works with smooth motion and vsync on) | Flat only |
| F12 | Landing guide on / off (remembered between runs) | Flight; flat and VR |
| Shift + F10 | Sun shadows on / off (needs the far land) | Flat and VR |
| F10 | Texture packs on / off (only does something if you built the texture packs) | Flat and VR |
| Shift + F8 | Lightning light on / off. It no longer also loads the quick save (it did before B101) | Flat and VR |
| F5 | Quick save: the whole game, from anywhere in a level (about 56 MB, the newest 20 are kept in `states\` beside the memory card). A message shows for 2 seconds: over the picture in flat, on the HUD board in VR | Flat and VR |
| F8 | Quick load of the newest quick save. Pilot, cockpit parts, the Sports Model and the day-night clock control are put right. A quick save made by another build is refused with a message | Flat and VR |
| Home | New look (birds, rain, new sea) all on / all off, to compare with the original | Flight; flat and VR |
| End | New sea on / off on its own (needs the far-land file) | Flight; flat and VR |
| Page Up / Page Down | Day-night clock faster / slower: stopped, 1x, 60x, 600x, 3600x | Flight; flat and VR |
| Insert | Jumps the clock one hour later | Flight; flat and VR |
| Delete | Back to the mission's own time | Flight; flat and VR |
| I J K L | The right-stick camera (see Gamepad) | Flight; flat and VR |
| Scroll Lock | Changes what is drawn in the side bars of a wide window: black, edge, blur, auto | Flat, menus only |

Notes:
- F3, F4, F6, F7, F9, F10, F12, Home, End, Shift + F8 and, in VR, F5 and F8 are read even when the game window is not in front (in flat, F5 and F8 need the window in front). The clock keys need the window in front in flat; in VR any window will do.
- The runtime keeps its own F1 (quick menu), F2 (picture look) and F11 (full screen; flat is borderless).
- Page Up, Page Down, Insert and Delete also have rows on the PC OPTIONS page TIME OF DAY. The page DISTANCE has the draw distance (stock 2 km up to 30 km) and the fog (off, on, how thick); `SKYO_OPT_VIEW=0` hides it.

### Gamepad

The game's own buttons are unchanged until you change them in PC OPTIONS > CONTROLS > GAMEPAD, for flat and VR together ([docs/CONTROLS.md](docs/CONTROLS.md)). The tables below show the defaults. The port adds the following.

| Button | What it does | Where |
| --- | --- | --- |
| Select | Opens PC OPTIONS (up / down move, left / right change a value, Cross enters, Triangle goes back, Select closes and saves). Everywhere else Select is still the game's | Pause screen, the game's Options page and (B108) the game's other menu screens (not the title, loading screens, movies, replays); flat and VR |
| Right stick, flat and VR | The chase views (the 1st and 3rd outside views; the same in flat and VR): left / right orbits round the aircraft, up / down moves the camera up / down round it. The 2nd outside view (locked to the aircraft): up / down = zoom, left / right = camera height, no L3 needed. First person, flat: looks around, and goes back straight ahead when you let go | Flight; flat and VR |
| L3 held + Triangle (Y) | Cave lamp: as H above | Flight; flat and VR |
| Right stick, briefing table | Left / right turns the table, up / down tilts it. R1 / R2 zoom in, L1 / L2 zoom out. A short press of L3 puts it back | Tabletop briefing; VR only |
| Right stick, VR first person | Up / down moves your eye forward / back (about half a metre), left / right moves it down / up | Flight; VR |
| L3 held + right stick up / down | Zoom in / out in the 1st and 3rd outside views (up = closer; flat and VR). World size is in PC OPTIONS > VR > WORLD SCALE now | Flight |
| L3 held + right stick left / right | Camera height in the 1st and 3rd outside views (right = up; flat and VR). The VR fog-edge shortcut is gone (the fog rows are in PC OPTIONS) | Flight |
| R3 (click) | Puts the camera back to the game's own view: default orbit, distance, height and first-person eye position. Not while L3 is held. The camera view you leave is remembered for each aircraft (saves\skyo_camera.ini), including which of the four views you used last | Flight |
| L3 (short press) | Hides or shows the cockpit parts | VR, first-person flight. Holding L3 for the chords or the stick does not trigger it |
| L3 held + D-pad left | Horizon lock on / off | VR, first-person flight |
| L3 held + D-pad right | Pitch lock on / off | VR, first-person flight |
| L3 held + D-pad up | Smooth motion: off, interpolate, extrapolate | First-person flight |
| L3 held + D-pad down | New look (birds, rain, new sea) all on / all off | Flight; flat and VR |
| L3 held + L1 | Quick save (on the press). The game does not see L1 while L3 is held | Anywhere; flat and VR |
| L3 held + R1, for half a second | Quick load of the newest quick save: hold both for half a second; the screen says HOLD TO LOAD... and then QUICK LOAD (let go sooner and nothing loads; let go and press again for another). The game does not see R1 while L3 is held | Anywhere; flat and VR |
| R2 / L2 | Sports Model: straight up / straight down (100 m/s). Going down with L2 slows near the ground or sea for a soft landing. The game does not see these two buttons while the Sports Model flies | Free Flight, Sports Model only |
| R2 and L2 together | Sports Model: ten times faster (1,000 m/s), in the direction of the button you pressed first | Free Flight, Sports Model only |
| Hold L2 for 2 s, then tap R2 | Sports Model warp drive: charge while L2 is held, then R2 lifts you 15,240 m (50,000 ft) in about 2 seconds. Level 2: keep holding L2 for 2 more seconds, until the ring of light is at its biggest, then tap R2 to go up to 90,000 ft in about 1 second | Free Flight, Sports Model only, on the ground or on the sea (within 3 m of it). Lifting more than 10 m, or letting go of L2 early or for more than 3 s, cancels |

The Sports Model is the extra entry after the last UFO on the Select Aircraft screen. Zero throttle makes it hover.

### Menus and screens

| Where | What | Switch |
| --- | --- | --- |
| PC OPTIONS, top list, row QUIT GAME (between GAME and EXIT) | Cross asks once ("press Cross again to quit; progress since your last save is lost"), a second Cross writes the memory card and closes the game; Up / Down / Triangle cancel. Pause screen, Options page and menu screens; flat and VR | `SKYO_QUIT_ITEM=0` hides it |
| Title menu, third item EXIT | Choose it (Cross, as for the other items): the memory card is written and the game closes. Flat and VR. With the switch at 0 the item stays and does nothing | `SKYO_QUIT_ITEM` (default 1) |
| After a flight | The "Do you want to save the replay?" screen is skipped (the game goes on as if you had answered No; the career save is not affected). Launcher: graphics tab, "Skip the save replay screen"; in game: PC OPTIONS (Select), GAME, SAVE REPLAY QUESTION: SKIP / ASK (live, saved to the same settings file; the last change wins); the settings file key is the switch | `SKYO_SKIP_REPLAY_SAVE` (default 1 in the beta; 0 = the original screen) |

### Camera, stage clear and HUD switches

| What | Switch |
| --- | --- |
| Invert the right-stick orbit of the chase views (PC OPTIONS rows INVERT ORBIT X / Y) | `SKYO_CAM_INVERT_X`, `SKYO_CAM_INVERT_Y` (default 0) |
| VR: stage clear fades to black while the camera zooms out, then the results / map-piece panel as a big quad | `SKYO_VR_MAPPIECE_VIEW` (default 1), `SKYO_VR_MAPPIECE_TIMEOUT_S` (4), `SKYO_VR_MAPPIECE_LOG` (1) |
| VR: crash view: 0 = as before, 1 = fade, 2 = still view (cockpit hidden) | `SKYO_VR_CRASH_VIEW` (default 2), `SKYO_VR_CRASH_LOG` (1) |
| Mission Clear digits stay on their lines | `SKYO_POPUP_SKIP_FULLSCREEN` (default 1) |
| Flat widescreen: no HUD flash when pausing | `SKYO_PAUSE_DIM_NOT_FULLSCREEN` (default 1) |
| Speedrun timer panel flush with the left edge | `SKYO_SR_PANEL_X` (default -14 picture px) |
| Moon: start-up line and a per-minute summary `[skyo-moon] last 60 s` | `SKYO_MOON_SKY` (default 1) |

Details: docs\VR_SCENES.md.

### Subtitle, crash view and pause switches

| What | Switch |
| --- | --- |
| Map-piece subtitle and "Earthquake!" lines stay in one piece (flat and VR) | `SKYO_TEXT_LINE_ONE_TILE` (default 1), `SKYO_TEXT_LINE_TBP` (0x1A41) |
| VR: the Labyrinth map-piece scene goes black (0.2 s out, 0.4 s in) only while the game camera moves fast, at most 5 s at a time; no fade on a plain mission clear; no head steering added in the scene | `SKYO_VR_MAPPIECE_VIEW` (1), `SKYO_VR_MAPPIECE_DPOS` (6), `SKYO_VR_MAPPIECE_DANG` (2), `SKYO_VR_MAPPIECE_CAP_S` (5), `SKYO_VR_MAPPIECE_NOSTEER` (1), `SKYO_VR_MAPPIECE_LOG` (1) |
| VR: the still crash view freezes the eye position too | `SKYO_VR_CRASH_VIEW` (2), `SKYO_VR_CRASH_FREEZE_POS` (1) |
| VR: speedrun panel turned 17 degrees left on the HUD board; hidden over the pause board / flat pause box where they overlap | `SKYO_VR_SR_PANEL_YAW` (-17), `SKYO_SR_PANEL_HIDE_IN_PAUSE` (1) |
| Speedrun panel visible (preview time) while it is edited on the HUD page, flat and VR | `SKYO_SR_PANEL_IN_EDIT` (1) |
| Flat: no flash of the pause UI on the corner tiles in the field before the pause screen | `SKYO_PAUSE_EARLY_HUD_FLAT` (1) |
| The pause over the gameplay (flat: gameplay at the sides; VR: the pause board over the held flight view) also when a mission pause has many map markers (up to 160 pause UI prims instead of 64) | flat `SKYO_PAUSE_UI_MAX`, VR `SKYO_PAUSE_UI_MAX_VR` (both 160; 64 = as before) |

Details: docs\VR_SCENES.md.

### Map-piece scene switch

| What | Switch |
| --- | --- |
| VR only: while the map-piece scene is up the whole 2D panel is the one seat-locked full-screen panel, so the spinning map image (spin-in and spin-out) is no longer cut across HUD tiles; flat unaffected | `SKYO_VR_MAPPIECE_PANEL` (1; 0 = B134) |

Details: docs\VR_SCENES.md.

### Far water and waterfall switches

| What | Switch |
| --- | --- |
| The far waterfalls (type 52 far objects, seen from beyond 2000 m, flat and VR) are white water like the game's near waterfall instead of the red image with a white glyph (AIM 333): they now use AIM 332 | `SKYO_VR_FAROBJ_TEXFIX` (1; 0 = B135, red) |
| Test switch: the VU0 far words (the game's 2000 m limit inside its VU0 programs) can follow SKYO_FAR, now also after a state load. It does NOT bring back the see-through water above the Labyrinth waterfall (that cap is the game's sort table, 2000 m), costs ~0.5 ms CPU, so it stays off | `SKYO_FAR_SORTED` (unset = follows `SKYO_FAR_VU0`, 0) |
| See-through water, foam and mist (effect classes 0x68 / 0x69: the water at the top of the first Labyrinth waterfall, the foam at its foot) are now drawn up to the draw distance instead of vanishing past 1.4 km (B139). `SKYO_FX68_DIST=<m>` (default follows SKYO_MARKER_DIST, 8000; 0 = as before); `SKYO_FX68_QUAD` / `SKYO_FX68_3D` / `SKYO_FX68_SORT` = 0 switch one part off. Flat and VR. Costs about 2 ms CPU near the waterfall. |
| The pool of water at the top of the first Labyrinth waterfall (effect class 0x67, record type 134) now shows from far away instead of filling in over the last few seconds (B143). The quad cut (stock 1800 m) and its sorted-list depth are raised, and for this one object type the game's actor spawn box (stock 2300 m, despawn 2500 m) is raised to 6000 m; every other object keeps the stock boxes. `SKYO_FX67_DIST=<m>` (default follows SKYO_FX68_DIST / SKYO_MARKER_DIST, 8000; 0 = as before), `SKYO_FX67_CUT` / `SKYO_FX67_SORT` = 0 switch one part off; `SKYO_POOL_SPAWN=<m>` (default 6000; 0 = as before), `SKYO_POOL_SPAWN_BOX` / `SKYO_POOL_SPAWN_DESPAWN` = 0 switch one part off. Flat and VR. No measurable CPU cost. |
| Fallback: skip every far-object group that uses one AIM texture id | `SKYO_VR_FAROBJ_SKIP_TEX` (0 = off; 333 hides the far waterfalls) |

Needs a rebuilt `build\farland\farobj.bin` (`tools\farland\build_farobj.py`; the beta set-up rebuilds an old file by itself since B144; an old file keeps the red image and the log says so). Details: docs\OBJECT_POPIN.md (O8).

### HOTAS (Thrustmaster T.Flight Hotas X)

On by default; set `SKYO_HOTAS=0` to turn it off. Change the axes and buttons in PC OPTIONS > CONTROLS > HOTAS, for flat and VR together. Any USB joystick, throttle or pedals can be used, several at once; the T.Flight Hotas X layout below is the default. Only the T.Flight Hotas X has been tested with real hardware. Your changes are kept in `saves\skyo_hotas.ini`; an edited `hotas.ini` from an earlier version is taken over once by the set-up. Details: [docs/CONTROLS.md](docs/CONTROLS.md).

| Control | What it does |
| --- | --- |
| Stick | Roll (left / right) and pitch (push forward = nose down) |
| Throttle lever | Sets the game's throttle directly (full forward = 100). Flight only |
| Twist | Rudder: past 40 % holds R1 (right) or L1 (left) |
| Hat (flight) | The right stick: the camera, as in the Gamepad tables |
| Hat (menus) | D-pad |
| Button 1 | Circle in flight, Cross (confirm) in menus |
| Button 2 | Airbrake (L1 and R1 together) |
| Button 3 | Landing gear (Triangle) |
| Button 4 | L3: a short press hides or shows the cockpit parts (VR); held with the hat it is zoom (up / down) and camera height (left / right) in the 1st and 3rd outside views |
| Button 5 | Horizon lock (VR, first-person flight only; nothing in menus) |
| Button 6 | Pitch lock (VR, first-person flight only; nothing in menus) |
| Button 7 | Recentre the VR view, like F9 |
| Button 8 | Select: opens PC OPTIONS in the pause screen, on the Options page and on the game's other menu screens |
| Button 9 | L2 |
| Button 10 | R2 |
| Button 11 | Quick save / quick load: a tap saves, holding it for half a second loads (the screen says HOLD TO LOAD...; Select is on button 8). With `SKYO_QUICKSAVE_FIX=0` it is Select again |
| Button 12 | Start (pause) |

In Free Flight with the Sports Model, buttons 9 and 10 are the down and up of the Sports Model, and the warp is button 9 held for 2 seconds, then a tap of button 10.

## Folders

| Folder | What it holds |
| --- | --- |
| `src/vr` | Our renderer, for VR and flat screen |
| `tools` | Build scripts, launchers, disc tools, the far-land and texture-pack builders, and our patches to the recompiler |
| `config` | HOTAS, HUD and cockpit settings |
| `spikes` | Small test programs |
| `docs` | Findings about the game, and notes on each part of the port |

`gamefiles/`, `extracted/`, `external/`, `build/` and `saves/` exist only on your PC. Git ignores them.

## Credits

The port is built on [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) by Samir Nuri and exoteric33. All borrowed code and its licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Our own code and notes are under the [MIT licence](LICENSE). It covers our work only, not the game, and not a program built from the game: that contains the game's own code, so don't share it.

Sky Odyssey belongs to its copyright holders. This is an unofficial fan project with no connection to them.

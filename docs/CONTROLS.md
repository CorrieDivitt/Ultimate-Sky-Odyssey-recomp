# Controls (B151 gamepad, B152 HOTAS)

PC OPTIONS > CONTROLS > GAMEPAD and > HOTAS. One set of each for flat and VR. The keyboard is unchanged (keys.ini, F1 menu).

## Page
- First the game's own actions (names from its Controller Settings screen, with the PS2 button), then the extras of the port, then FLY WITH (left / right stick), INVERT FLIGHT STICK X / Y, STICK DEAD ZONE (0 to 40 %, both sticks), RESET GAMEPAD TO DEFAULTS (asks), BACK.
- The four D-pad rows are named by the control type chosen in the game (Normal / Easy: ROLL / TURN; TYPE-A / TYPE-B: which way the nose goes).
- CROSS: press a button, trigger, stick click or paddle; it is taken on release. Holding one and pressing a second makes a combination (extras only). Nothing for 5 seconds: not changed. Cancel: hold B for 1 second, or Esc.
- SQUARE: no button (NONE).
- A button already in use: the two actions swap and a message says so.

## Always works inside PC OPTIONS
The physical D-pad, A (enter), B (back), Back, and the keyboard arrows, Enter and Esc. Holding Back for 5 seconds inside PC OPTIONS restores the default gamepad buttons.

## Defaults
| Action | Button |
|---|---|
| Increase throttle (Square) | X |
| Lower throttle (Cross) | A |
| Rudder left / right (L1 / R1) | LB / RB |
| Air brake (L1+R1) | LB+RB |
| Landing gear (Triangle) | Y |
| Action button (Circle) | B |
| Change camera (Select) | Back |
| Pause menu (Start) | Start |
| Show / hide radar, instruments (L2, R2) | LT, RT |
| D-pad | D-pad |
| Zoom / modifier (hold) | LS |
| Reset the view | RS |
| Hide cockpit parts (VR only) | LS tap |
| Horizon lock / pitch lock (VR only) | LS + D-left / D-right |
| Smooth motion / new picture | LS + D-up / D-down |
| Quick save / quick load (hold) | LS + LB / LS + RB |
| Quick menu | Back + Start |
| Recentre (VR), report, new sea, smooth outside views, clock faster / slower / hour / mission time, lightning, speedrun start / reset, full screen and picture look (flat) | none |

During a 3D mission briefing (VR; PC OPTIONS > VR > MISSION BRIEFING = TABLETOP or INSIDE): RS click (keyboard C with the default keys) or the keyboard's B switches TABLETOP / flat / INSIDE instead of resetting the view. With FLAT they are not touched. The gamepad's B button stays the game's.

## File
`skyo_gamepad.ini` beside the settings file (saves folder); only what differs from the defaults. Applied at once. Missing or damaged = defaults, with a `[skyo-padmap]` log line. `SKYO_PAD_FILE` overrides the path.

## Recordings
Recordings and quick-save replays hold PS2 pad words, so the bindings do not change them. An action given its own button stops answering its old chord from the live gamepad only.

## Switches
- `SKYO_PAD_MAP=0`: the fixed table as before and no CONTROLS page.
- `PS2_REAL_PADS=0`: no real controller or HOTAS is opened (test runs).

## HOTAS (B152)
PC OPTIONS > CONTROLS > HOTAS: any USB joystick, throttle or pedals, several at once. The page lists the devices (or NO USB DEVICE FOUND), TREAT AS JOYSTICK for a device the PC takes for a game controller, the axes (roll, pitch, throttle, rudder, camera left/right, camera up/down: device and axis, invert, dead zone; throttle FULL RANGE or CENTRED; a live bar), then the game's actions (flight and menus), then the extras, RESET HOTAS, BACK.
- CROSS on an axis row: move that axis well away from where it rests (the largest movement wins). CROSS on an action row: press a button or hat direction on any device; extras also take two controls of one device held together. SQUARE: none. Cancel: Esc, hold B on a gamepad, or wait 5 seconds.
- CENTRED throttle: push forward = INCREASE THROTTLE, pull back = LOWER THROTTLE.
- Two identical devices are told apart by serial number when they report one, else only by the order they appear in, which can change after unplugging.

Defaults (Thrustmaster T.Flight Hotas X; other sticks get the same layout as far as they have the controls; Windows button numbers):

| Control | In flight | In menus |
|---|---|---|
| 1 | Action (Circle) | Cross |
| 2 | Air brake | |
| 3 | Landing gear (Triangle) | Triangle (back; also listed on the MENUS: BACK row) |
| 4 | Zoom / modifier (L3) | |
| 5 / 6 | Horizon lock / pitch lock | |
| 7 | Recentre the headset | |
| 8 / 9 / 10 | Camera / radar / instruments | |
| 11 | Quick save (tap), quick load (held) | |
| 12 | Pause (Start) | Start |
| Hat | Camera (right stick) | D-pad |
| Axes | stick = roll and pitch, throttle lever (full range), twist = rudder | |

File: `skyo_hotas.ini` beside the settings file (saves folder), applied at once, kept by set-up and updates; damaged = defaults, with a `[skyo-hotasmap]` line. `SKYO_HOTASMAP_FILE` overrides the path. An edited `hotas.ini` is taken over once when `skyo_hotas.ini` does not exist yet (set-up first copies it to `saves\hotas_import_vr.ini` / `_flat.ini`; the VR one wins when they differ, both are kept). After that `hotas.ini` is not read.

Switches: `SKYO_HOTAS_MAP=0` = `hotas.ini` as before B152 and no HOTAS page. `SKYO_HOTAS=0` = no joystick input.

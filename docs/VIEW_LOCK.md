# B25: first-person horizon lock and pitch lock (2026-12-15)

O = observed, I = inferred, G = guess. Built and checked on the scratch build `skyo_rg` only (`external\ps2-native-recomp\build\native-skyo_rg`); `skyo_vf` and the owner's exe untouched. Not tried in the headset.

## What it does
Default: the view follows the plane 1:1 (as before). Two switches, each on or off, together or alone, first person only:
- **Horizon lock**: the view takes no ROLL from the plane (the world's horizon stays level). The view still looks where the nose points.
- **Pitch lock**: the view takes no PITCH from the plane (looks along the horizon, in the plane's heading). Roll is kept, unless horizon lock is on too.
- Both: the base is only the plane's heading. The head always moves freely on top of the base.

The eye stays at the seat. Only the base orientation changes. The own plane, cockpit, dash tiles, stick, throttle and pedals keep the plane's real attitude (they tilt around the player); the floating HUD panel / sphere tiles stay with the player's level view (the recentre frame). Camera modes 0, 1, 3 never see a lock.

## Design (code)
- `src\vr\vr_viewlock.h`: pure math. Input: the 3x3 of the game camera's UN-steered view matrix at each flight-loop camera build (`g_unst`, `skyo_vr_eye_hook` phase 1). Output R = B^T P (plane camera frame -> locked base frame B).
- The vblank gives the head's forward direction in the locked frame (as it always did in the anchor frame). At the build it is turned back into the plane camera frame (R^T) and becomes the steering words (a, b), so **the game's own camera (culling, far land, objects) looks exactly where the head looks**. With a lock on the clip frustum is widened to a square that holds the eyes' field in any roll (the plane camera and the head can differ by the plane's roll); capped by the GS range as before (half angle 77 deg horizontally).
- R goes with the field (ring record -> `SkyoVrCamera.lock_R` -> `Mesh.lock_r`). The mesh `anchor` = R * anchor_from_steered(a, b), so both eyes, the sky, the far land, the flare and everything else drawn in the game camera's frame take it automatically. The cockpit model (`cockpit_model`) and the dash / controls (`dash_base`) are multiplied by R (they follow the plane); the HUD panel and sphere tiles are not.
- Base frames, blended by the two eased amounts (0.3 s, smoothstep) with a quaternion slerp: plane (no lock); H = forward of the plane + level up; K = horizontal heading + roll of the plane; Y = horizontal heading + level up. Both amounts 0 = exactly the plane (R = identity, no code path change; pictures identical to before B25).

## Rule near vertical flight and loops (no sudden jumps)
- Forward direction f of the plane, up vector `ub` (horizon lock) and heading `psi` (pitch lock) are states.
- `ub`: carried along with f by projection (parallel transport, no twist about f). While |f.y| <= 0.9 (below 64 deg climb or dive) it is eased to the level up vector at <= 90 deg/s (an error smaller than 1.5 deg per field is closed at once, so the horizon is exact in normal flight). Above 64 deg it is HELD (still carried along with f). The sign of the ease is kept when the error is half a turn.
- `psi`: = heading of f while |f.y| <= 0.9, eased at <= 90 deg/s; held above 64 deg. The heading of f flips half a turn at the top of a loop, `psi` does not: after the top it turns the half turn at 90 deg/s (about 2 s).
- Consequences (by design): pitch lock in a loop: the view keeps the heading over the top and the plane's real roll is kept, then the heading eases round; horizon lock in a loop: the view follows the nose over the top (upside down while f is above 64 deg), then rolls upright at 90 deg/s once the nose is below 64 deg. Inverted level flight, either lock: the view looks along the nose, upright (horizon lock) or inverted (pitch lock only: roll is kept). Nothing jumps; the largest rate is 90 deg/s of the ease (+ the plane's own).
- With both locks off (and the amounts at 0) the state follows the plane with no limit, so switching a lock on never starts from an old error.

## Controls
| Where | Horizon lock | Pitch lock |
|---|---|---|
| Gamepad | hold L3 + D-pad LEFT | hold L3 + D-pad RIGHT |
| HOTAS (T.Flight Hotas X) | button 5 | button 6 |
| Keyboard | F3 | F4 |
- Only in first person flight; elsewhere a press does nothing (log line `press ignored`). In first person, D-pad left / right are removed from the pad word while L3 is held (the game never sees them); L3 itself is hidden from the game already (B24). A lock press does not trigger the hide-parts short press.
- HOTAS: hotas.ini names `horizon_lock` / `pitch_lock` (new, in `host\window.cpp`): each sends L3 + LEFT / L3 + RIGHT together; used in the context form `button5 = flight:horizon_lock menu:none` so menus see nothing. Copies of hotas.ini: `config\hotas.ini` and `external\ps2-native-recomp\games\skyo_rg\hotas.ini` (new file) have the two lines; `games\skyo_vf\hotas.ini` needs them added by hand (see the report) and ALSO a rebuild of that exe with the `window.cpp` change.
- Keys: `SKYO_VR_HORIZON_LOCK_KEY` / `SKYO_VR_PITCH_LOCK_KEY` = virtual-key code (0 = none).

## Switches
| Variable | Meaning |
|---|---|
| `SKYO_VR_VIEW_LOCK=0` | the whole feature and its controls off (as before B25) |
| `SKYO_VR_HORIZON_LOCK=0/1`, `SKYO_VR_PITCH_LOCK=0/1` | start state (beats the settings file) |
| `SKYO_VR_VIEW_LOCK_FILE=<path>` | settings file (default `skyo_vr_viewlock.ini` in the working directory; written when you press) |
| `SKYO_VR_VIEW_LOCK_TEST=<field>:<h\|p>,...` | scripted presses (first person only) |
| `SKYO_VR_VIEW_LOCK_LOG=<file>` | one line per camera build: plane and base yaw / pitch / roll, heading state, steering words |

## Log lines
`[skyo-vr] view lock (first person only): horizon lock ON|off, pitch lock ON|off (from env|file|default; ...)` at start; `[skyo-vr] view lock: HORIZON lock ON by <how> at field N (now horizon lock ..., pitch lock ...; eases over 0.3 s)` per change; `press ignored at field N (only in first person flight ...)`.

## Checks (offscreen, skyo_rg, run 37 replay of the owner's flight; scripts and logs in `build\inv_b25\`)
Run 37 has a real aerobatic stretch in first person: fields 10650-11520 (climb to 82 deg nose up with the heading turning half a turn, dive to -71 deg, roll to 88 deg). Pictures: `docs\pilot_seat_images\b25_view_lock_10760.png` (nose up 57 deg), `_11100.png` (dive 71 deg), `_11430.png` (banked 78 deg): no lock / horizon / pitch / both, left eye on top, right eye below (both eyes agree, nothing missing at the edges). In the banked field the horizon-lock pictures show a level horizon with the cockpit tilted around the player; in the steep climb the pitch-lock pictures look along the horizon, i.e. 60-80 deg down into the cockpit floor (expected: the nose is up).
| Check | Result (O) |
|---|---|
| Everything off (no lock, and `SKYO_VR_VIEW_LOCK=0`) vs the exe before B25 (`build\inv_b24\bin`), 4 dumps (fields 9290, 10760, 11100, 11430) | byte-identical (8 of 8 comparisons) |
| Third person (field 9290, camera mode 3) with horizon / pitch / both on | byte-identical to no lock (3 of 3): the lock never applies outside first person |
| Base roll with horizon lock (h and hp runs), 4600+ build samples with the lock fully on, more than 2.5 s after the last near-vertical moment | max abs base roll 0.0000 deg |
| Base pitch with pitch lock (p and hp runs) under the same conditions | max abs base pitch 0.0000 deg |
| Over ALL locked samples including the loop (horizon lock) | base roll up to 53 deg during the easing back upright after the top (by design: <= 90 deg/s); base pitch 0.00 with pitch lock at all times |
| Base heading change between two consecutive builds (<= 3 fields apart, |pitch| < 70) with pitch lock: | max 1.50 deg (= 90 deg/s x 2 fields); the plane's own heading changed up to 10.4 deg between two builds near the vertical |
| Loop through 82 deg nose up (the heading of the plane flips 180 deg) | held heading -48 deg, then eased at exactly 1.5 deg per field (90 deg/s), no jump; log `build\inv_b25\out\p\lock.log` |
| Synthetic loop 30 deg/s, pure pitch, and bank + climb, inverted, vertical + spin (`vr_viewlock.h` driven directly, 5 cases x 3 lock modes) | settled roll / pitch 0.0000 deg; largest base step per field 1.5-2.5 deg (inverted flat flight: 15 deg per field only during the 0.3 s switch-on ease of a half turn) |
| Fake head sweep (yaw +-80, pitch +-40, 3 s) over the whole aerobatic stretch, none / horizon / both locks | share of eye pixels outside the game's clip: 0.00 % in all three runs (2049 display frames each) |
| Scripted presses (5700 camera mode 0, 6000 h, 6300 p, 6600 h, 6900 p, 9290 mode 3) | 5700 and 9290 ignored with a log line; the others switch with the amounts easing 0 -> 1 in 10 builds (0.3 s); settings file written |
| No lock: R is exactly identity over the loop | max abs deviation 0 |

## Not checked (U)
- Headset: comfort, the 0.3 s ease, the 90 deg/s ease, whether the pitch-lock sweep after a loop top (heading half turn + roll together) is pleasant; recentre (R3 / F9) with a lock on (the recentre frame is the locked frame by construction, not run offscreen).
- The gamepad combination L3 + D-pad and the HOTAS buttons 5 / 6 (offscreen has no pad; only the scripted presses and the key path share the toggle code). F3 / F4 not pressed.
- Other aircraft than the one in run 37; other first-person fields with the dash on during a lock (dash tilting with the plane was seen only in the pictures above).
- skyo_vf: not touched; needs the same source (it shares `src\vr`) and a rebuild plus the hotas.ini lines.

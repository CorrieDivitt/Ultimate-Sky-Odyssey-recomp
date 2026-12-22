# B131: VR map-piece scene and crash view (VR only), pop-up / pause-dim fixes, orbit invert, speedrun panel

All switches are logged at start-up (`[skyo-scene]`, `[skyo-cam]`, `[skyo-moon]`, `[skyo-vr]`, `[skyo-speedrun]` lines).

## Map-piece scene / stage clear (`SKYO_VR_MAPPIECE_VIEW`, default 1; 0 = B130; VR only)
The game zooms its camera out after a stage clear and then puts a full-screen layer (dim + results / map piece) on the picture. Camera motion is bad in a headset, so:
1. Signal: end word 0x283FBC bit 0 (the speedrun clear signal, vr_speedrun.h) in flight in Adventure (game mode word 0x283F7C = 0). A new clear event starts the scene.
2. The eyes fade to black in 0.25 s; HUD, cockpit, dash and stick are hidden.
3. Fade in (0.5 s) when the game camera has stopped (eye position change < 0.03 m and orientation change < 0.25 deg per field for 10 fields (the game camera jitters by up to 0.12 deg per field when standing still)) AND the full-screen layer is up, or after `SKYO_VR_MAPPIECE_TIMEOUT_S` (default 4) seconds.
4. The full-screen panel is a x1.6 larger quad, seat-locked as the HUD quad (`SKYO_VR_HUD_SEAT`), the HUD tiles stay off. The pop-up mover is off in these fields (`SKYO_POPUP_SKIP_FULLSCREEN`).
5. The normal view is back when the layer has ended (3 fields), the flight ends, the clear word is cleared, or after 60 s.
Log: `[skyo-scene] MAPPIECE start / fade in / end`, and per 6 fields (`SKYO_VR_MAPPIECE_LOG`, default 1): `map f<field> st <state> clr <word> eye x y z dpos dang stable <n> fs <full-screen prims> fade <0..1>`.
A plain mission clear without a map piece takes the same path (fades in on the results screen).

## Crash view (`SKYO_VR_CRASH_VIEW`, default 2; 0 = B130, 1 = fade, 2 = still view; VR only)
Cause (build\inv_b18\report.md): after a crash the game's camera snaps and then rises and orbits the wreck; our horizon lock meets it and the cockpit spins. Crash signal: P+0x730 = 0x3766D0 != 0 in flight. End: fail screen (0x283FBC bit 0x20000000), flight ends, or the crash word goes back to 0 (retry).
Both modes hide the cockpit, dash and virtual stick for the crash.
- 1: fade to black in 0.3 s at the crash (HUD hidden too), back in over 0.3 s at the end.
- 2: the game camera's ROTATION is frozen at the crash (taken 2 fields after the crash word: the game's crash camera). Each field's world is turned by D (from the un-steered camera of that field to the frozen one, computed from the mesh's `view_pre`); the head steering is turned by D^T so that the game keeps drawing what you look at. The eye position still follows the game's camera (it rises). The eyes are black from the crash until the frozen frame is known (a few fields: the game's snap to the crash camera is never shown), then fade in over 0.25 s. At the end a 0.2 s fade hides the change back to the game's camera, then 0.3 s fade in. The HUD stays.
Log: `[skyo-scene] CRASH start / still view / end`; per 6 fields (`SKYO_VR_CRASH_LOG`, default 1): `crash f<field> st mode crash clr eye dang still D(diagonal) fade`.

## Other B131 changes
- `SKYO_POPUP_SKIP_FULLSCREEN` (default 1; 0 = B130): the B18 pop-up rule moves nothing while a full-screen layer is up (Mission Clear digits were moved off their lines).
- `SKYO_PAUSE_DIM_NOT_FULLSCREEN` (default 1; 0 = B130): the game's pause dim (one untextured black alpha < 128 SPRITE; the results dimmer is two triangles) is not a full-screen layer, so the HUD no longer jumps to the 4:3 box for 2 to 3 presents before the pause screen (flat widescreen; the VR sphere / panel switch uses the same flag).
- `SKYO_CAM_INVERT_X` / `SKYO_CAM_INVERT_Y` (default 0; PC OPTIONS INVERT ORBIT X / Y on the VIEW (flat) and VR pages, saved): reverse the right-stick orbit in the chase views 0 and 3. See CAMERA_CONTROLS.md.
- `SKYO_SR_PANEL_X` (default -14 HUD picture px; positive = right): the speedrun timer panel's shift, left places (ml / tl / bl) only: it sits flush with the screen edge now (was 14 px in).
- Moon: `[skyo-moon] SKYO_MOON_SKY=...` at start-up; once a minute `[skyo-moon] last 60 s: N fields detected, M triangles` (the launcher's log thinning never thins it).

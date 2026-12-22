# Camera controls, shake, moon, SMART in Adventure, plane unlock (B125)

Five owner reports of 2026-12-21 (flat 0.2.4 tester stream and the owner). Each change has its own switch; all are logged at start-up.

## 1. Camera controls: the same in flat and VR (`SKYO_CAM_UNIFIED`, default 1; 0 = as before B125)
Camera mode word 0x283FC0: 0 = first outside view ("lagging chase"), 1 = second (locked to the aircraft), 2 = first person, 3 = third (front / reversed). The A button order of the game is 0, 1, 2, 3.
| View | Right stick | L3 held |
| --- | --- | --- |
| 0 and 3 (`SKYO_CAM_VIEW3`, default 1) | left / right = orbit round the aircraft, up / down = camera up / down round it | up / down = zoom (up = closer), left / right = camera height (right = up) |
| 1 (`SKYO_CAM_VIEW2`, default 1) | up / down = zoom, left / right = camera height (no orbit) | the same, L3 not needed |
| 2 (first person) | unchanged: VR = eye forward / back and up / down, flat = look around | unchanged |
- Other views keep the old behaviour with `SKYO_CAM_VIEW2=0` / `SKYO_CAM_VIEW3=0` (view 0 has no switch of its own: `SKYO_CAM_UNIFIED=0`). Owner wording was "up / down = zoom, left / right = height" for view 1; if up / down = height feels more natural, it is a one-line swap (the `mode == 1` branch of `rig_offset_eye`).
- VR: L3 + stick no longer sets the world size or the fog edge (world size: PC OPTIONS > VR > WORLD SCALE; fog: the fog rows). The short L3 press (hide parts) and the L3 + D-pad chords are unchanged.
- One set of zoom limits for both: the flat one, x0.4 .. x4 (VR had x0.1 .. x15). Reason: the flat range was tuned on screen; 0.1 puts the eye inside the aircraft and 15 makes it a dot. The old VR limits stay with `SKYO_CAM_UNIFIED=0`. Rates: orbit 100 deg/s, elevation 55 deg/s, zoom 0.8 e-folds/s, height 1.5 m/s up to 15 m. The stick has the flat shape (dead zone 0.15, curve, 0.05 s smoothing) in VR too.
- The ground clamp and the sea clamp of the flat stick camera are used in VR now (`SKYO_FLAT_STICK_GROUND/_SEA` unset follow the unified switch).
- HOTAS hat (hat -> right-stick axes before the filter, `host\window.cpp`), keys I J K L (right stick), X = L3, C = R3 and HOTAS button 4 = L3 all reach the same filter, so they follow.
- SKYO_FLAT_STICK=vr (flat) keeps the old VR mapping.

### Saved view (`SKYO_CAM_SAVE`, default 1; 0 = nothing saved or restored; `SKYO_CAM_FILE` = other path)
- `saves\skyo_camera.ini` (flat and VR share it: the numbers mean the same), one `[aircraftN]` section per aircraft word 0x283F24: `mode` (the camera view used last) and `m0_ / m1_ / m3_` `yaw, el` (radians), `logk` (ln of the zoom factor), `h` (camera height, game metres).
- Written 1.5 s after the last change, at a flight start and when the aircraft changes (so a pause or leaving the flight does not lose it; pausing does not count as leaving).
- Restored at the first flight-loop camera build of a flight (a gap of more than half a second without builds, or another aircraft): the offsets come from the file, and the camera mode word is written to the saved view (the mission start had set the game's own). That first build is skipped, so for one field the old view shows. R3 resets the offsets (and that is saved too).

### B131: invert the orbit (`SKYO_CAM_INVERT_X`, `SKYO_CAM_INVERT_Y`, default 0)
PC OPTIONS rows INVERT ORBIT X and INVERT ORBIT Y (page VIEW in flat, page VR in VR; live, saved like the other rows). They reverse the right stick's left / right (X) and up / down (Y) ORBIT of the chase views 0 and 3 only. Zoom and height (L3 held, and view 1) and first person are unchanged. A variable of the same name in the environment wins over the saved value. Log: `[skyo-cam] SKYO_CAM_INVERT_X=0 SKYO_CAM_INVERT_Y=0 ...` at start-up. The older `SKYO_FLAT_STICK_INVERT_X/_Y` and `SKYO_VR_STICK_INVERT_X/_Y` (all stick uses) still work and combine with these.

## 2. SMART off in Adventure (`SKYO_SMART_ADVENTURE`, default 0; 1 = as before)
Owner decision after crashes in Adventure with SMART fog on. Game mode word 0x283F7C = 0 (the missions = Adventure; 4 = Free Flight; docs\LANDING_GUIDE.md, SPEEDRUN.md): `smart_selected()` and `smart_fog_on()` (vr_options.h) return false, MAX's distance and the game's fog stay. Log: `[skyo-smart] SKYO_SMART_ADVENTURE=0: game mode 0: SMART is OFF in Adventure`. The DRAW DISTANCE row's help says so. Other modes keep SMART.

## 3. Weaker first-person shake (`SKYO_SHAKE_FP_PCT` flat / `SKYO_VR_SHAKE_FP_PCT` VR, default 25)
The shake vector 0x57A0B0 (+0, +4, +8) is scaled in the steer cave (`skyo_vr_eye_hook` phase 0) when the camera mode is 2. It is the same counter (0x282EAC) for the Labyrinth quake, explosions (n = 40) and the engine rumble, so **every first-person shake is weaker**, not only the quake. Outside views unchanged. Test aid `SKYO_SHAKE_TEST=N`: writes the counter every 2 s in a flight; the log shows the vector before and after.

## 4. Moon (`SKYO_SKY_EQUALQ`, default 1; 0 = as before)
A textured triangle with all three Z = 0x140 (the sky layer) is sky even when its three Q are equal (before: dropped as "flat"; the 32-segment moon fan lost the two wedges on the horizontal diameter). Log once: `sky equal-Q triangle kept (moon fix)`; `SKYO_VR_FLATDIAG=1` logs the triangles.

## 5. Plane unlock off by default (item 5)
`SKYO_UNLOCK_PLANES` is no longer in the built-in table (it was `all`, the comment said default OFF), so a new game no longer gets every plane. PC OPTIONS > GAME > UNLOCK ALL PLANES (OFF / ON, live, flat and VR; OFF -> ON asks: CROSS arms the warning, CROSS confirms, any other input cancels; ON -> OFF needs no question). Turning it OFF puts back the bytes the writer set, unless the game saved in between. Planes that were already unlocked on a player's card stay unlocked. Dev launchers: `-UnlockPlanes`. Setting `SKYO_UNLOCK_PLANES=all` in the environment still works.

## 6. Sports Model entry only in Free Flight (`SKYO_SPORTS_FREEFLIGHT_ONLY`, default 1; 0 = as before)
See docs\SPORTS_MODEL.md (B125 note). In Adventure the Select Aircraft list ends at the last UFO as in the original game.

NOTE B128: OFF by default for 0.3.1: the owner saw the moon through the mine walls in VR with it on (still being investigated). With 0 the moon behaves as in 0.3.0 (a slice can be missing).

### B126: the moon's real cause (SKYO_FLAT_KEEP_UNTEX, default 0 since B128; 1 = this fix on)
The moon is an UNTEXTURED 32-triangle fan (tme 0, Z 0x4de..0x4e5, Q = 1). Untextured Q is always 1, so the flat rule's "equal Z and equal Q" test (vr_mesh.cpp) dropped every fan triangle whose three integer Z happened to be equal; which ones changes with the camera (a moving band, sometimes the whole moon). With SKYO_FLAT_KEEP_UNTEX=1 such a triangle is kept as a normal world triangle when it is untextured, not a rain line, has an area, no saturated Z, is in the main framebuffer and is farther than 20 m (w = A / (z - B)). `SKYO_SKY_EQUALQ` (B125, textured Z 0x140 sky rule) did not touch the moon and drew glow quads and a horizon band that were dropped before: its default is now 0 (`=1` = B125). `SKYO_VR_FLATDIAG=1` now logs the untextured equal-Z triangles too.

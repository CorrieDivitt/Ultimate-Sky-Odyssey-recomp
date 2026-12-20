# Night stars (FAULT 45, B97)

## Cause (I95, evidence F:\build\inv95)
The game's night stars are GS points: PATH3 (record byte 4 = 3), prim type 0, untextured, GS depth 321 (0x141), TEST 0x50000, vertex alpha 0x0d..0x11 of 0x80 (faint: about 10 % blend), colours per star.
Drawn by the game's 2D code (generated code 0x1B2968, loop 0x1B2BC8-0x1B2C8C) after the sky. They are screen-space points projected by the game's own camera for each field.
The old routing (B15..B96, `vr_mesh.cpp` HUD branch) sent every non-PATH1 prim after the field's last PATH1 prim to the HUD panel, which has no land depth: with the Sports Model (nothing is drawn after the stars) the stars showed over land and blinked; with
plane 1 (prims follow the stars) they were before the "last PATH1" cut and were dropped, so ordinary planes had no stars at all.

## B97 change (SKYO_VR_STARS, default 1; `vr_mesh.cpp` star_mode / is_star_prim / add_star_prim, `vr_render.cpp` after the sky list)
- Signature: PATH3, type 0, untextured, main frame buffer, flight field, first vertex z == 321. Recognised before the HUD routing, wherever the point sits in the record list.
- Mode 1 (default): each star becomes a small square (two triangles) in the steered view space at 100 m (the sun flare's space: screen pixel -> direction through the steered game camera), drawn with the sky's rotation-only matrix right after the sky list and BEFORE
  the far land, sea and world list, without depth. Painter's order: land, sea, clouds, the aircraft and the HUD all cover them. Blend and colour/alpha as the game's point (ALPHA register, vertex rgba). The same in flat and VR (both eyes: rotation only = infinity, no disparity).
- Mode 0: the star points are recognised and dropped (no stars). Mode 2: the old B96 routing exactly (the new block is skipped).
- `SKYO_VR_STAR_SIZE` (default 0.8): side of a star in game field pixels (angle 0.8 / 450 rad; about 1.8 px at 1280x720, 2.7 px at 1080p, 5.5 px at 4K). 1 = the size of the game's own point.
- Log: `[skyo-vr] STARS mode N ...` once; `[skyo-vr] STARS field F aircraft A: n star points drawn in the sky, m other untextured PATH3 points` for the first fields with stars and every 240 flight fields. `SKYO_VR_STAR_LOG=1`: every flight field; `=2`: also `[skyo-star]` per star (field-pixel position from the game's field centre, rgba).
- Can be set in saves\skyo_settings.ini like every other variable (`SKYO_VR_STARS=0`).

## Findings
- The game supplies stars only inside its own field of view (field x -320..+320, y -112..+112 px from the centre = about +-35 deg x +-28 deg): 10..18 stars per field in a turn, 17 with all in view. A wider view (VR, wide flat) has empty edges and stars appear at the edge of that window as the head turns. Not invented.
- The star set is world-fixed (positions move with the heading); the colour/alpha vary slowly with height (0x11 at 7,400 m, 0x0d at 1,000 m); none by day (0 per field in a day run).
- Nothing else matched: 0 other untextured PATH3 points in day and night runs (flat, planes 9, 1, 3). Rain is PATH1 lines, so it cannot match.

# Mission briefings in VR as 3D scenes (B193)

VR only. Chosen in PC OPTIONS > VR > MISSION BRIEFING: FLAT (default, the panel as released), TABLETOP (land 1.5 m long on a table) or INSIDE (1:1, at the game's eye, horizon level).
Saved as `SKYO_VR_BRIEFING` (0 / 2 / 1) in the `[vr]` section of the settings file; an environment variable of that name is the start value instead (test runs). A change in the menu acts at once (B210).
`SKYO_VR_BRIEFING_PLANE` (TABLE plane: 2.5 cm across by default since B217, 5.5 before, the same at every zoom until true scale is larger; `6cm` = that size, 1-20; a plain number = enlargement factor, 1-20), `SKYO_VR_BRIEFING_STILL=1` (INSIDE: stand still during each shot),
`SKYO_VR_BRIEFING_KEY` (default 0x42 = B; counts only with a window of ours in front or the headset session focused), `SKYO_VR_BRIEFING_PAD=0` (do not use R3).
While a briefing shows and the option is TABLETOP or INSIDE: B or pad R3 (keyboard C with the default keys) cycles TABLE -> flat -> INSIDE. A press holds for this session only, the saved option is not changed; choosing in the menu ends it. With FLAT there is no switching.
TABLETOP only (B214, VR; `SKYO_VR_BRIEFING_TURN=0` = off): right stick left / right turns the table, up / down tilts it (-25 to +55 degrees, back = top towards you); hold R1 / R2 to zoom in, L1 / L2 to zoom out (0.5 to 3 times, nothing closer than 25 cm).
The game does not get those buttons meanwhile; the text panel stays; each briefing starts in the normal position. B216: a short press of L3 (under 0.4 s, no other button, right stick at rest) brings turn, tilt and zoom back to normal in 0.25 s; it does not hide the windshield and frame then.
Test only: `SKYO_VR_BRIEFING_TURN_TEST="field:turn:tilt:zoom,..."`.
`SKYO_VR_BRIEFING_SMOOTH` (B208; default 1; 0 = the B206 motion): plane, objects and the INSIDE follow target are samples at the game field's number
and every display frame shows one point of that time, 1.5 fields behind, advancing with the predicted display time (`src/vr/vr_brief_smooth.h`).
Test only: `SKYO_VR_BRIEFING_POSELOG=1` (a line per field), `SKYO_VR_BRIEFING_TEST="field:look[:yaw:pitch],..."` (look 3 = from the game's own camera).

Code: `src/vr/vr_briefing.h` (reading the scene from EE memory, plane capture), `src/vr/vr_briefing.inc` (drawing), small hooks in
`vr_mesh.cpp`, `vr_bridge.cpp`, `vr_render.cpp`. No shader change. Log lines start with `[skyo-brief]`.

Briefing on screen = the word at 0x282F10 is not 0. Land, carrier: parsed from the CXM models in memory (vertex colours). Plane: only ever the capture (B206): this briefing's, else the last one of the same
aircraft, else hidden until captured. It is textured triangles
taken from the game's own prims while it stands still, from ONE view (the one with the most; views are not merged; the unbroken run of textured triangles may reach 2 m beyond the parsed model's box, so the nose is kept); until then the parsed model. Trail: the ring list at 0x282F10.
The 2D panel is the game's frame without the scene and the fade, drawn as three parts (text box, minimap, info table; `brief_prepare`), 0.775 of the
flat panel's angular size. TABLE: upright behind the table, just above the land. INSIDE: text 27 degrees below eye level, minimap 35 degrees left, table 38 right.
Anything the game would draw between field lines 90 and 150 is not shown in 3D.

Known: our land is about 3 times brighter than in the game's briefing picture (the plane's colours match).

B201 rules:
- Models: slot 0 land, 1 plane, 2 and 3 objects (carrier, ship, relief package, targets). A new model is read once more 10 fields later. A quick load ends the briefing and starts it anew.
- Plane capture uses the drawn eye (0x57A830), not the camera record's (they differ by up to 292 m on a Target page).
- INSIDE: the height limit counts only surfaces at or below the game's eye (roofs and tunnels do not lift the player), and acts on the goal before the smoothing. A shot aimed at an object follows it.
- TABLE: an object under 40 m that would be under 5.5 cm is shown 6 cm; bigger ones keep true scale.
- Fades (both looks): the game's own full-screen fade is followed; a new land (a mission's next part) is changed while the scene is black.

Seen in pictures (build\b201\sheet_missions.jpg): missions 5, 8, 10, 17, 21 and Target record 23; aircraft 0 and 3.
Open: the white air current of mission 10 is opaque and the INSIDE eye can be inside it; targets are white, not the game's red and blue; the tunnel on the table is a thin strip with the enlarged plane
poking through its roof; in INSIDE the text box can cover the plane.
Not checked: checkpoint / acrobatic / background pages and Sky Canvas; the headset; the B key itself; mission 13; Training.

B203 (`SKYO_VR_BRIEFING_PARTS`, default 1; 0 = as B201): textured parts of the land and objects, and pure white untextured ones, are drawn as the game draws them. Texture, blend and alpha are read from the game's own prims (log `[skyo-brief] part learned`);
until a part has been seen it is drawn as before. Colours are at our brightness (the land is 1.75 times the game's lit colour). Translucent parts go after the solid ones without depth write.
The air current of mission 10 is SOLID in the game (ABE with alpha 128, lit grey about 94); it stays solid here, grey (1.75 x that) and shaded, and in INSIDE the whole current fades out as the eye comes near (hidden within 20 m of its surface, whole from 45 m); the game itself shows the inside of the tube there.
Checked by picture with the final build (build\b203\sheet_brief.jpg): mission 10 TABLE, INSIDE and the eye-inside shot against the game's own picture; the Target page; Stormy Seas against B201 (plane 1876 triangles).
B204: the models' UV table is 8 bytes an entry (two floats), not 16 as vertex and colour entries are. B203 read it at 16, so every textured part was wrongly mapped. With that fixed the Target discs (number and rim), the Stormy Seas carrier and the mission 8 parachute match the game's picture (build\b203\sheet_brief.jpg). `SKYO_VR_BRIEFING_UVLOG=1` (log only, `[skyo-brief-uv]`) compares the game's UVs with ours.
B223 (`SKYO_VR_BRIEFING_RINGS`, default 1; 0 = as before): the mission 8 drop rings were white here and grey in the game. They are six pieces of the land model with vertex colour 204; the land's 1.75 brightness factor clipped them to white. In mission 8 only, faces of exactly that colour are drawn at 0.75 (grey, shaded). Other missions were not checked for such faces.

B216: the drawn eye (0x57A830) and the camera record can differ by whole turns of 2^32 raw (131072 m) in x and z after a flight; the plane's capture and the part matching take the difference modulo 2^32. Before, both failed in every briefing after the first flight.

# Flight graphics of the original that the VR HUD does not show (2026-12-16, investigator)

O = observed, I = inferred, G = guess. Main exe of 2026-12-15 23:07 (throwaway copy), built-in defaults, offscreen. Nothing was built or changed.

## Verdict
CONFIRMED for one group: in flight the sphere HUD draws tiles only, and four mission readouts at the top centre lie in no tile. They are lost.
The wider wording ("anything outside the tiles is lost") is not quite right: pop-ups, the banner and the results screen have their own rules and are kept.

## Method
- Replays of 11 recordings in `saves\states` and 2 older ones (copies) with `SKYO_VR_POPUP_DIAG` (every HUD prim not wholly inside one tile).
  `build\inv_hudgap\lost.py` applies the tile rules of `hud_owner` / popup / banner in `src\vr\vr_mesh.cpp` and lists the prims no tile owns.
- No recording reaches the missions that use the four readouts. So the game's own draw code was switched on by writing its selector word each field
  (`build\inv_hudgap\synth.sh`, `synth2.sh`; patches in the throwaway run folder only) in a replayed adventure flight.
  Compared: original picture (`SKYO_VR=0`), full panel image, left eye. The original and VR replays drift apart, so plane position and numbers differ a little.
- A forced readout proves where it is drawn and that VR drops it. It does not prove when the mission shows it.

## Missing in VR (O, `build\inv_hudgap\s4.png`: original | panel | left eye)
The selector is gp-0x5424 = 0x28414C, read at 0x144F38 (adventure flights; forcing it in a free flight drew nothing, `s2.png`). Rectangles in the 960 x 672 HUD picture.

| kind | selector, draw code | rectangle | set by (I: slot in the table at 0x24CFA0 = stage number) |
|---|---|---|---|
| three red weight icons | 1, 0x144C48 | 399,48-556,96 | slot 2 (I: weights left to attach) |
| "AUTO PILOT!" / "REFUELING!" | 2, 0x13A9E0 (gp-0x53D8 = 1 / 2) | 312,42-534,69 | slot 7, mid-air refueling |
| "TIME LIMIT" + countdown | 3, 0x13B790 (starts at 7:00) | 336,45-490,102 | slot 10 |
| "TIME LIMIT" + countdown | 4, 0x13BC78 (starts at 3:00) | 336,45-490,102 | slot 11 |

## Shown, with faults
- **"Checkpoint! 1/ 3"** (O, `s7.png`, recording 2026-12-15 15:09, fields 5314-5439): the words show in the messages tile, but the total ("3", picture x 741-757, y 570-603) is
  outside it (tile ends at x 720) and is lost: VR reads "1/". The words also lie over the ACROBATIC POINTS counter (messages tile pitch -32, points tile -38).
  While the words sweep in and out (about 17 fields each) pieces appear in the throttle, bar and speed tiles. The same prims occur in five of the recordings.
- Trick letters ("ROLL POINTS" and the like) fly in over the left side. While they fly they are split between the popup tile, the points tile and nothing
  (O, `s3.png` field 7330: "R", "P" in the points tile, "LL IO" in the popup, others gone). At rest the line is whole (field 7400).
- **Stray orange pieces are ours, not the game's** (O, `s3.png` field 4800, `s4.png`, `s2.png`): the original picture has none. The panel ignores SCISSOR, so the minimap's
  orange lines are not cut at the disc (I). One piece hangs in the warning tile, upper centre. This corrects B22 in HUD_LAYOUT.md, which took them for a compass pointer
  and widened the compass tile to show them.
- In the original, the minimap symbols and the small arrow on the rim are inside the disc; VR shows them.

## Shown
- "Game Over" and "MISS!" (O, `s3.png` field 9000); "LOW ALT!" (`s5.png`); large "AUTO PILOT" banner (`s5.png` field 23400), a different graphic from "AUTO PILOT!" above.
- "Take Off", "Mission Clear" + results: the rules B16 / B17 apply. The results panel image is whole (`s5.png`, fields 22200, 16800), but an offscreen eye can't show the flat panel.
- Message box, "WARNING: AREA LIMIT": inside tiles according to HUD_LAYOUT.md; not photographed again here.
- Checkpoint markers and rings: drawn as 3D objects in the world (COURSE_MARKERS.md), so not a HUD matter.

## Not seen in any recording (untested)
- "CHECKPOINT BONUS!", "ALTITUDE BONUS!", "SPECIAL BONUS!", "TURN / LOOP POINTS" (ELF 0x174798-0x1747F0): same overlay as LOW ALT (I: popup tile).
- "Drop successful!", "Not enough packages remaining.", "Drop already completed.", map-piece messages, "Invalid route" (USA_TXT.RES; same centred box routine 0x185CC0 as MISS!).
  I: text shown; the box behind a long line is wider than the popup limit (300 field px) and may go.
- "Earthquake! / The ravine walls are collapsing! / Head south to get out!!!" (3 lines). I: its top line may land in the warning tile, the rest in the popup.
- "Time up!" (0x14E32C) and target-mode score lines (0x14D7CC).
- Message-box texts (TEXT.DAT): engine fire, engine blown, fuel minutes left, out of fuel, water level rising, refueling talk, LAND AHEAD, WATER LANDING. I: messages tile. Boxes over 5 lines unchecked.
- "Packages remaining / Drop points remaining" (USA_TXT.RES): place unknown.
- No text or sign for wind or turbulence in flight was found in the strings (only sounds and briefing symbols). A pure picture sign could still exist.
- PATH3 prims drawn between the 3D prims are dropped before the HUD code and are not in this log.

## Proposal (not built)
1. New tile `mission`, rectangle 300,36-564,108, centred above the view: yaw 0, pitch about +20, 2 m, scale 1.2 (G, owner to judge; keep clear of `warning` at +28). Shown only in fields that have prims there. It holds all four readouts.
   In first person it stays on the sphere, not on the dash.
2. Catch-all tile `other`: what no tile owns (owner 255), as the flat mode's remainder layer does, straight ahead at 2 m. Do 3 first, or the stray orange pieces will fill it.
3. Apply SCISSOR to HUD prims. This removes the strays at the source; then take back the B22 compass margin.
4. Give all prims of one pop-up (letters, box, lines) to the popup tile as a group instead of one by one.
5. "Checkpoint!" line: give the wide textured strips and the digits at picture y 570-630 to one tile of their own (rectangle 270,564-765,636, yaw 0, pitch about -25) clear of the points counter.
6. World-tied markers: nothing to do now, they are already in the world at their real depth. None of the missing kinds has a world position.
Each behind its own switch.

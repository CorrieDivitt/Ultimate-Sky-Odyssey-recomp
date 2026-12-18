# Course markers (rings): where they come from, why they pop in, how to show them far (2026-12-14)

Static reading of the ELF `extracted\disc\SLUS_201.34` (listing `<scratch>\obj\full.txt`) plus a check of the
two existing RAM dumps. No game run made. O = observed in code/data, I = inferred, G = guess. gp = 0x289570.
Scratch: `<scratch>\i2\` (`rings.py` decodes all ring lists, `ptr.py`).

## Findings first
- **The rings are NOT gated by spawn distance. All rings of a course are created at once at course start; the pop-in is a draw cut at
  1800 m view depth (O, 0x1B3950).** The hypothesis is partly wrong: there is a per-course list, but no "few km" spawn check.
- **Source = ELF data, not EDAT (O).** 11 ring lists in the ELF, 0x30 bytes per record, read only by the spawner 0x14E0E8:
  | list | rings | x (m) | z (m) | alt (m) | spacing |
  |---|---|---|---|---|---|
  | 0x254D90 | 22 | 141816-143178 | 131155 | 576 | 50 m |
  | 0x2551E0 | 61 | 142378-143378 | 126700-127566 | 635 | 50 |
  | 0x255D80 | 41 | 140941-141941 | 132714-133314 | 476 | 58 |
  | 0x256560 | 41 | 145901-147111 | 132724-133167 | 734-824 | 80 |
  | 0x256D40 | 51 | 146084-147062 | 126799-127742 | 604 | 61 |
  | 0x257700 | 67 | 140886-141906 | 128781-129701 | 639 | 50 |
  | 0x2583C0 | 55 | 137624-138424 | 132721-133520 | 255 | 73 |
  | 0x258E40 | 73 | 141000-142372 | 125610-126140 | 691-833 | 70 |
  | 0x259C20 | 58 | 144691-145691 | 125368-126368 | 614 | 87 |
  | 0x25A730 | 129 | 144379-147152 | 134142-134771 | 812 | 66 |
  | 0x25BF90 | 1 | 79000 | 144000 | 255 | - |
  Record (O, 0x14E0E8): +0 = 0 (non-zero ends the list); +4 ring number (>0 normal, capped at 129; <0 kind 1, capped at 10; 0 kind 2);
  +8 previous, +0xC next ring number (a chain); +0x10/14/18 s32 x, y, z in whole metres (<<15 = 17.15 fixed; y negative = up);
  +0x20/24/28 f32 rotation in degrees. All 10 courses lie in one ~10 x 9 km area around chunks (34-36, 31-33) (I: world = metres as for chunks).
- **Which mode (O):** the lists are reached only through table 0x2547B0[stage] -> 0x14CEA8 (init: 0x14E050 clears the 130-entry ring table
  0x56D8B0, calls the course function, sets a timer 0x4650 frames for stage <= 9), called only from the game-mode switch 0x1336DC case
  **gp-0x55F4 == 2** (table 0x274980). Mode 0 is G adventure (O6: mode != 0 disables set-piece events). **O: mode 2 = Sky Canvas, not Target** (checked in code 2026-12-18 (prompted by outside notes)):
  the debug mode-name table 0x248DF0 reads 0 Adventure, 1 Point Check, 2 Sky Canvas, 3 Training, 4 Cruising (= Free Flight), and the 11 course names at 0x248C80
  (STRAIGHT LINE, TRIANGLE, DIAMOND, INFINITY, PENTAGON, HEART, CLOCK, CHAIN, SMILEY FACE, GOOD!, FREE CANVAS) match the 11 lists (FREE CANVAS = the 1-ring list, I).
  The rings are the Sky Canvas drawing course. Target mode (mode 1, "Point Check") uses other data: table 0x253CA0[gp-0x66CC] -> 9 arrays 0x251CC0..0x2537E0,
  0x38 bytes per entry, -1 at +4 ends, +4 actor id (177; 187/188/189 in some stages), +0x2C s16 target number; read by 0x149288 (init, from 0x14C5F8) and 0x149388 (frame, from 0x14C638).
  Both RAM dumps D2/D3 are mode 0, stage 4, with 0 ring objects and an empty ring table (O): consistent.
- **Spawn (O, 0x14E0E8):** for every record whose handle in 0x56D8B0[n]+0xC is not alive (0x1F2DF8 = handle table 0x297500 check),
  create object class **0x6A** via 0x19EA80 (pos = metres<<15, rot floats, kind, index) in the 512-slot object pool 0x3C7440 (0x440 B each;
  draw loop 0x1B0200 walks all 512, no distance test, O). Ring table entry: +0 number, +4 prev, +8 next, +0xC handle. Object +0x244 -> entry.
  No pool limit issue: at most 129 rings (+ the table caps at 130) out of 512 slots.
- **Update 0x192FB0 (class 0x6A):** pass test = distance to the player < 35.0 m (0x1930FC, via 0x13F608 on object +0x100/+0x108/+0x110, I = position);
  sound 0xE5/0xE6 = SE_SkyRing1/2 (sound-name table 0x247FA8 index 229/230); size +0x240 = 30 or 50 m, grows after a pass. No distance fade.
- **Draw 0x1AA1D8 -> 0x1B3918 (O):** a single textured quad (blue 38,50,255 at 0x269300; UV 1/64..63/64), size +0x240, oriented by the object matrix.
  0x1B3918 calls 0x1CDE50, which transforms the origin (0,0,0,1) at 0x2692F0 by the current matrix and returns **w (view depth)**, or the float at
  gp-0x68DC (0x282C94 = 3000.0) when w < 1 (behind the eye). Then `lui at,0x44E1` (1800.0) at **0x1B3950**: if 1800 <= depth, skip the draw.
  So rings vanish beyond **1800 m along the game camera's view axis** (I: this is the "few km" pop the owner sees, if the rings were in mode 2).
- **Shared:** 0x1B3918 also draws classes 0x60, 0x61, 0x66 (O; created by actor handlers 0x158E2C.., 0x179650..; G effects). Other users of 0x1CDE50
  have their own limits (0x15DB6C 2000, 0x1A869C 2000, 0x1A9F9C 1400, 0x1AA638 1800, 0x1B3AD4 1800); gp-0x68DC is read ONLY by 0x1CDE50 (O), and every
  caller treats "big" as far/culled (O), so raising it to a huge value is safe for all six.

## Recommended fix: (a) a run-time switch on the game's own cut (cheapest)
Same pattern as `tools\pnr_patches\far_cave\` (ELF patch before translation, value in a padding word, runtime writes it each vblank):
| Addr | New | Note |
|---|---|---|
| 0x22574C | 44E10000 (1800.0) | new ring-far word; stock value so "unset" = stock |
| 0x1B3950 | 3C010022 `lui at,0x22` | no branch lands on 0x1B3954 (O, scan) |
| 0x1B3954 | C420574C `lwc1 f0,0x574C(at)` | f0 = ring far |
| 0x282C94 (data) | e.g. 7149F2CA (1e30) | REQUIRED when ring far > 3000, else rings behind the eye (w<1) pass the test; data word, runtime write is enough |
Runtime (src\vr\vr_bridge.cpp next to far_vblank, switch e.g. `SKYO_RING_FAR=<m>`, off by default): write 0x22574C = m and 0x282C94 = 1e30 only when set;
log both read-backs. Keep ring far <= SKYO_FAR (G: the quad may still be clipped by the game far plane/VU1; not read). Side effect: classes 0x60/0x61/0x66 also draw farther (G harmless).

## (b) Host drawing (only if "to the horizon" beyond the game far is wanted)
Positions are fully known: static lists above (ELF), and live state from objects with draw pointer +0x14 == 0x1AA1D8 in pool 0x3C7440 (I: +0x100/+0x108/+0x110 = position,
64-bit loads; +0x240 size; +0x2C kind; +0x244 -> ring table). Missing for (b): the ring texture (GIF packet 0x26B3F0.., not decoded) and the rotation-to-matrix order. Not designed further.

## Not verified / for the owner
- Which mode the owner saw rings in. If in Adventure (mode 0) missions, those markers are something else: no other creator of class 0x6A exists (O, single site 0x14E1D0).
- No helper run: no known recording reaches mode 2. Next cheapest test: a recording of the owner starting a ring course, then a helper run with PS2_PEEK=283F7C,4 (mode)
  and the patch at e.g. 6000 m, comparing ring prims at w > 1800.
- "CHECKPOINT BONUS!" belongs to a score overlay (0x1F3DD0 kind 1, struct gp-0x5D44 +0x1C), not traced to the rings.

# I11 (2026-12-15): the mission checkpoint markers (mode 0) are a different object; why they pop in and the patch that shows them far

Replay of run 35 (`build\inv_marker\run35.sh`, a copy of skyo_rg from 2026-12-14 22:01), RAM dumps, code listing. O = observed, I = inferred, G = guess.

## Findings first
- **The markers are not class 0x6A (O).** They are class **0x92**: update 0x199280, draw 0x1ADDD0, made by the checkpoint actor 0x17EA90 (actor type 176).
  Positions come from one list per mission: table 0x24C838[stage, gp-0x66CC], 0x38 bytes per entry (+0 state 0 waiting / 1 spawned / 2 passed, +4 type,
  +8/+0x10/+0x18 x, y, z in metres, +0x30 pass radius). Stages 0-19 hold 0-22 markers each. Run 35 was stage 17, 3 markers (list 0x24C368).
- **Four limits hide them. All must be lifted; the old SKYO_RING_DIST patch touches none of them (O):**
  | # | Where | Limit | Measured as |
  |---|---|---|---|
  | 1 | 0x1416AC `lui s1,0x4E2`, spawner 0x141680 | 2500 m | box in world x and z around the aircraft; never despawned by distance |
  | 2 | VU0 routine 0x460, via 0x1CDD78 (constant at 0x22DC40) | 2000 | depth along the game camera's axis; returns 3000 when rejected |
  | 3 | 0x1B4054 `lui at,0x44FA`, quad routine 0x1B4010 | 2000 | the same depth |
  | 4 | 0x19C350, sort table for see-through quads: 2400 slots of 1 m, offset 400 | 2000 | the same depth; anything farther is silently not linked |
- **Why turning the head shows one (O):** our head steering turns the game's own camera (`vr_bridge.cpp` `steer_view`), and limits 2-4 use depth along that camera's axis.
  Field 4445, marker 2, true distance 2522 m: head straight depth 2337 = hidden; head 25 deg right depth 1775 = drawn (`i11_head_turn_same_field.png`, field 4408).
  This matches the owner's report. The head turn does not change limit 1 (O: the spawned list is the same in both runs).
- **Limit 4 also applies to the class 0x6A rings (I, code):** 0x1B3918 ends in the same 0x19C350, so SKYO_RING_DIST=8000 really gives about 2000 m, not 8000.
  This puts the run 29 "rings show from far away" result in doubt. Not run in mode 2.

## One more drop, in OUR code (small)
`vr_mesh.cpp` (`if (zsame && qsame)`, about line 683) drops any triangle whose three Z and three Q are equal. Markers face the camera, so with the head EXACTLY straight
10 of the 12 triangles of marker 1 were dropped (O, field 4416 prim dump) and it looked thin or nearly gone (field 4440). With the head 3 deg off all 12 are kept (O).
G: rare in the headset. Suggested: keep textured prims with a valid Q, behind a switch. I did not check what else the rule is there to catch.

## Recommended patch (ELF words before translation, plus two run-time words)
| Addr | New | Purpose |
|---|---|---|
| 0x1B4048 | 0C073794 | use 0x1CDE50 (depth of the first corner, no 2000 limit) instead of the VU0 routine |
| 0x1B4054 | 3C01001D | cut read from the word at 0x1CDDB0 |
| 0x1B4058 | C420DDB0 | `lwc1 f0,-0x2250(at)` |
| 0x1416AC | 3C11001D | spawn box read from the word at 0x1CDDB4 |
| 0x1416B4 | 8E31DDB4 | `lw s1,-0x224C(s1)`, runs once before the loop |
| 0x1CDDA0..AC | 3C0144F9 44810000 080670D4 46006329 | helper: clamp the sort depth to 1992, then jump to 0x19C350 |
| 0x1B412C | 0C073768 | markers call the helper |
| 0x1B3A74 | 0C073768 | class 0x6A rings call the helper (NOT exercised in a replay) |
| 0x1CDDB0 | 44FA0000 (2000.0) | marker cut, f32 m. On: e.g. 45FA0000 (8000.0) |
| 0x1CDDB4 | 04E20000 (2500 m) | spawn box, metres << 15. On: e.g. 0FA00000 (8000 m) |

- 0x1CDDA0..0x1CDE4C is an unused routine: no call, jump or pointer to it in the ELF (O, word scan). It is also wrong as written, so don't call it as it stands.
- Run time: write the two words each vblank only when the switch is set, and log them back. Also keep 0x282C94 = 1e30 ("behind the eye"; today written only when SKYO_RING_DIST > 3000).
- Highest useful cut is 0x2834A0 (11200 m with SKYO_FAR=12000): 0x1CDE50 treats anything beyond it as rejected (O, code).

## Proof (replays; patch words poked into RAM, code range 0x100000-0x1D0000 run in the interpreter)
| Run | Change | Markers drawn at field 4416 |
|---|---|---|
| r0 | none | 1 |
| r1 | none, head 25 deg right | 1 and 2 |
| r4 | limits 1-3 lifted, head 3 deg right | 1 (2 and 3 reach the game's draw packets but not the GS) |
| r6 | limits 1-4 lifted, head 3 deg right | 1, 2 and 3 (1.5, 2.5, 3.5 km), `i11_patch_before_after.png` |
| r9on | the exact table above, 8000 m | pixel-identical to r6 at 6 fields |
| r9off | the exact table above, stock values | pixel-identical to r0 at 6 fields |

r8 (limits lifted, flying through marker 1, fields 5000-5340, every 20): only the added far marker differs (3 fields, at most 41 pixels); the close pass is unchanged (`i11_close_pass_unchanged.png`).

## Not verified
- A translated (recompiled) build of the patch, its speed, and the headset.
- Other missions, first-person view (all proof is chase view, mode 0), markers beyond 3.5 km, and missions with up to 22 markers alive at once.
- 0x1B4010 has 17 call sites; its other quads also get the new cut and lose the off-screen rejection. No change seen in the fields compared.
- Early spawn: timers or sounds tied to the marker actor were not checked. Sort order among markers beyond 1992 m is not by depth.

# B19 (2026-12-15): the marker patch built in, `SKYO_MARKER_DIST`, ring distance, and the flat-triangle fix

Build: `SKYO_VR_GAME=skyo_rg SKYO_FAR_PNACH=1 bash tools/build_skyo_vr.sh` (builder scratch build; skyo_vf not touched). Backups `<file>.bak_20261215_b19`.
Pictures: `docs\obj_images\b19_markers_4way_4416.png`, `..._4way_4440.png`, `b19_markers_strip_4416.png` (rows: stock/8000 m x head straight/25 deg, both eyes), `b19_markers_run34_sheet.png`.

## What was changed
- `tools\pnr_patches\far_cave\SLUS-20134_CD213E68.pnach`: the 13 words of the I11 table, with STOCK data values (0x1CDDB0 = 44FA0000 = 2000.0, 0x1CDDB4 = 04E20000 = 2500 m) so unset = the original game.
- `src\vr\vr_bridge.cpp` (far block): `SKYO_MARKER_DIST=<m>` (unset/0 = stock; max 60000) writes 0x1CDDB0 = metres (f32) and 0x1CDDB4 = metres << 15 each vblank, and 0x282C94 = 1e30 when any of the two switches is > 3000.
  Log lines `[skyo-marker]` and `[skyo-ring]`: once at field 1 and again only when the text changes (ring line contains the mode word, so it also prints when the mode changes).
- `src\vr\vr_mesh.cpp`: `SKYO_VR_FLAT_KEEP` (default 1; 0 = old rule). The `zsame && qsame` skip now keeps a triangle if ALL hold: textured, Q finite and > 0, non-zero screen area, TBP 0x1A40 (marker texture), w = 1/Q > 20 m.
  `SKYO_VR_FLATDIAG=1` logs distinct flat textured prims; `[skyo-flatkeep]` logs the kept count (1st, then every 2000th).
  What the old rule dropped (flatdiag, run 35, 4800 fields): zero-area degenerate prims (all three vertices equal; textured and not) and small textured quads of TBP 0x2D23 (w about 28 m, Z rising: puffs near the aircraft). A first, wider rule (any flat textured prim with area) also kept
  HUD atlas prims with Q = 1 (w = 1): about 60 per field. Hence the narrow rule; the 0x2D23 puffs and the degenerates stay dropped exactly as before.
- No file in external\ps2-native-recomp was changed by hand: `skyo_trial_and_tap.patch` untouched.

## Results (recompiled build, replay run 35 = `run_2026-12-15_15-09-24`, scripts `build\inv_flare\run35_b18.sh`, outputs `build\inv_flare\out\m_*`, `g_*`)
- Patch installed (log, both unset and 8000): `marker patch installed: YES`; unset: `RAM draw cut 0x1CDDB0 = 2000.0 m, spawn box 0x1CDDB4 = 04E20000 = 2500 m`; 8000: `8000.0 m`, `0FA00000 = 8000 m`, behind-eye depth 1e+30. One line each per run.
- Markers beyond 2000 m, head straight vs turned 25 deg (SKYO_VR_TEST_POSE=0 / -25), field 4416 (strip picture): stock straight = no marker visible; stock 25 deg = markers 1 and 2; 8000 straight = markers 2 and 3 (marker 1 is outside the view at that heading); 8000 turned = markers 1, 2, 3.
  So the set drawn no longer depends on the head: every marker in the field of view shows at either heading. (PROVEN by pictures, markers are tiny at 2-4 km.)
- Pixel diff stock vs 8000, same head, fields 4400/4416/4440: 0-136 pixels, all in the thin band of the added markers (y 526-573). No other translucent/opaque object changed (PROVEN for those 3 fields x 2 headings only).
- Same game? Replays are not frame-exact (the log says "DIFFERENT ... frame 15" for every run, also unset-vs-unset), so a position diff is not meaningful. Full 18720-field runs, unset vs 8000: same events (results screens at fields 8746, 12973, 13140, 16619/16620, 17064 within +-2 fields; unset-vs-unset
  differs by the same +-2); all three marker states end as 2 (passed) in both; the mission ends. Plane position at the end was 0 in both (replay ends in a menu), so no mid-flight coordinates were compared. Passing a marker counting was NOT checked beyond "state 2 at the end".
- Early spawn: markers spawn when the aircraft is within 8000 m instead of 2500 m (box on x and z). Nothing in the game state compared differs; timers/sounds tied to the marker actor were not read. UNVERIFIED.
- Frame cost: frames.txt wall is capped at 16.7 ms (60 Hz) in both; the render-record time per second (VR log) averaged 1.23 / 1.70 ms (two unset runs) vs 1.91 ms (8000): inside the run-to-run noise; prims per field +1% (19.5-19.6k vs 19.8k). Offscreen on the PC, not the headset.
- Run 34 (`run_2026-12-14_21-36-32`, 24982 fields, 8000, head straight): ran to the end, exit 3 normally, results screens at 7578, 13226, 21851/22320; a marker ring is visible in the first-person picture (field 18000); HUD gauges, results panel and banner behaved as before.
- B16-B18 HUD: the HUD panel, banner and results panel appear and disappear as before in both replays (FULLSCREEN_PANEL lines, pictures). Not compared pixel by pixel.
- Object pool: not run with 22 markers. By code: at most 22 markers (largest stage list) plus rings (<= 129) in the 512-slot pool, as before; the spawn box only changes WHEN they spawn. NOT tested dynamically.

## Class 0x6A rings (SKYO_RING_DIST)
By code (listing): ring routine 0x1B3918 ends in `jal 0x19c350` at 0x1B3A74 with f12 = the depth (mov.s f12,f0 at 0x1B3954 path); the patch points that call at the helper which clamps f12 to 1992, so the sort table no longer drops them at 2000 m and SKYO_RING_DIST=8000 reaches past 2000 m
(the 0x1B3950 cut and the 0x282C94 value were already handled). NOT proven in a run: no replay reaches mode 2 rings. Clamping means rings beyond 1992 m are not depth-sorted among themselves.
## Not identical to stock when the switch is unset
The words are patched unconditionally: 0x1B4048 uses the 0x1CDE50 depth for marker quads (no VU0 off-screen rejection) and the sort helper clamps depth to 1992 (stock cut at 2000 for markers/rings). I11 proved pixel-identity at 6 fields; other 0x1B4010 quads (17 call sites) were not examined further.

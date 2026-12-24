# Sky Odyssey models (EDAT\*.AMD): format notes and cockpit findings

Status: first pass (one investigator, ~45 tool calls). OBSERVED = seen in bytes/renders; INFERRED = fits all data checked but not read from game code.

## Containers
- OBSERVED: `OBJ.AMD`, `OBJV.AMD`, `MOTION.AMD` = `ZP00` + u32 LE uncompressed size + zlib stream. Sizes match after inflate
  (OBJ 4440096, OBJV 157329, MOTION 239121). Tool: `tools\amd_unzp.py`.
- OBSERVED: `OBJJ.AMD` is NOT compressed. 11 fixed slots of 0x57800 bytes; each slot = u32 0x10, 12 zero bytes, then one CXM model at +0x10.
- OBSERVED: decompressed `OBJ.AMD` = 0x400 zero bytes, then a table of 672 u32 offsets (0 = empty slot) at 0x400..0xE80, then CXM models.
  378 slots are used. No names anywhere in the archives (no ASCII strings).
- OBJV / MOTION internal tables: start with a u32 offset table (OBSERVED), not decoded.

## CXM model (INFERRED from layout, validated by consistent parsing of all 3542 node lists in OBJ and coherent renders)
Header (u32 LE): +0 'CXM\0', +4 version (5/7/9/10), +0xC node count, +0x14 vertex offset (0x40), +0x18 normal offset,
+0x20 colour offset, +0x24 UV offset, +0x28 node-record offset, +0x2C primitive offset (all model-relative).
- Vertices / normals: float4 (w = 1). Colours: float4 (0..255 scale, 128 = 1.0). UVs: float2.
- Node record: 0x150 bytes. +4 = model-relative offset of the PARENT node record (0 = root). +0x110 = 4x4 float matrix, row-vector,
  translation in row 3 (local -> parent). Vertices are node-local. Applying the chain gives coherent aircraft (checked visually).
- Primitives: at +0x2C a u32 table (one per node) of model-relative offsets to that node's list. List = groups of
  `u16 type, u16 count, count * stride u16`, ended by a group with count 0 (corrected I170; not by type 0). Type bits: 8 = quad (4 verts, order 0,1,2,3 for the aircraft models: the order 0,1,3,2 gives folded quads in over 99 % of cases for aircraft 1, 2, 6, 7; corrected B21, I-12; tools\cxm_export.py still uses the wrong order) else triangle;
  1 = per-vertex UV index; 2 = per-vertex normal index (else 1); 4 = per-vertex colour index (else 1). Fields of one face, in the order on disc (corrected I170):
  corners, normal(s), colour(s), texture places (the last only with bit 1). `tools\cxm*.py` were not changed. The last node list in a model is followed by extra data (unknown).
- Axes (I170): in the game x is right, y is down, z is the nose. For y up, turn half a turn about the nose axis (negate x AND y); negating y alone mirrors the aircraft. Units look like metres (prop fighters ~12 m span).
- The launcher draws the Swordfish this way from the player's disc: `tools\beta\SkyoPlane.cs`.

## What is in each archive
- `OBJJ.AMD` = the player craft ("J" probably jiki, own craft: a GUESS from content). Slots (identity of 0-4 guessed from shape):
  0, 1, 2 = customisable planes with many alternative parts per node (wings/canopies/engines variants overlap; 123/96/123 drawn nodes),
  3, 4 = single-prop fighters (Shinden-like?), 5 = delta jet (F117-like), 6 = Me262-like twin jet, 7 = single-prop fighter (Bf109-like),
  8 = autogyro, 9 = UFO, 10 = UFO2.
  The retail ELF names craft: `Rocket, Shinden, F117, Me262, Ufo, Ufo2` (0x283150..0x283178) and parts
  `Body, Wing, Stabilizer, Engine, Propeller, Canopye, Tire` plus `IT_Bf109_*`, `IT_Twin_*`, `IT_Rocket_*` item names (file 0x179570..).
  Slot-to-name mapping NOT verified.
- `OBJ.AMD` = world objects (balloons, towers, bridges, rocks, trains, buildings...). Entries 0-412 rendered; no aircraft cockpit there. 413-671 not viewed.

## Cockpit findings
- Every piloted craft checked (OBJJ 0,1,2,3,5,6,7) has ONE small pilot node (64 prims, ~0.5 x 0.6 x 0.5 m: head, torso, arms forward)
  under the canopy, e.g. OBJJ 7 node 31, OBJJ 5 node 15, OBJJ 2 node 133.
- Canopies are separate nodes (often 2-3 chained segments per canopy variant), e.g. OBJJ 7 nodes 3/4/5.
- (Corrected B21, I-12: aircraft 0-7 DO have a modelled cockpit with floor/deck and, except the Pulse jet, an upright panel face; the Autogyro has none; see COCKPIT_LAYOUT.md. The next line is wrong.) No instrument panel, seat, stick or cockpit-tub node found: every node overlapping the cockpit volume around the pilot is the pilot,
  a canopy piece, the fuselage, a wing, or a wheel (OBJJ 2 node 135 = wheel under the fuselage).
  NOT checked: whether the fuselage mesh itself has inward-facing faces in the cockpit opening.
- UFO2 (OBJJ 10): 11 identical 96-prim figures (nodes 2-12) seated on the floor inside the dome; UFO (OBJJ 9): 2 such figures. These are the
  "seated aliens" interior.
- OBJJ 4 and 8 (autogyro): no pilot node found by the size filter (not looked at further).

## Tools / outputs
`tools\amd_unzp.py`, `tools\amd_list.py`, `tools\cxm.py` (parser), `tools\cxm_sheet.py` (contact sheets, `--nodes`), `tools\cxm_nodes.py`,
`tools\cxm_export.py` (OBJ with hierarchy), `tools\obj_view.py` (wireframe PNG with crop/highlight).
Outputs in `build\models\`: `*.bin` (decompressed), `OBJ_list.txt`, `obj\objj_0..10.obj`, `sheets\*.png`.

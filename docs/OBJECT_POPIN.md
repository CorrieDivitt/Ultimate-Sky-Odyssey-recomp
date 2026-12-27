# Static scenery objects: where they are stored, and drawing them far (O1, 2026-12-13)

Static reading + offline data only (no game run). O = observed (code/data), I = inferred, G = guess.
Scratch (not kept in repo): `<scratch>\obj\` (`census.py`, `ground.py`, `vert.py`, `recs.pkl`, `sheetA_000.png`).
Tools used: `build\inv_decode\cxl.py`, `build\inv_decode\eedis.py` (needs capstone: `C:\Python315\python.exe`, without `-I`), `tools\cxm.py`, `tools\cxm_sheet.py`, `build\models\OBJ.bin`.

## Findings first
- **Hypothesis PARTLY confirmed, with one premise wrong.** Each SO.MPD land chunk starts with a list of 0x30-byte placement records (O),
  but the models are NOT in the chunk: they are CXM models in `EDAT\OBJ.AMD` (O, all 242 referenced ids resolve), and the objects
  spawn at **~2.3 km per axis** from the aircraft, not at the 4-8 km chunk ring (O, code).
- **Record list (O, data + code 0x1D9490):** at chunk +0x0, up to 0x191 (401) records, ended by u16 +0 < 0 (0xFFFFFFFF). Rest of 0..0x4000 is zero;
  +0x4000..+0x8000 is a 128x128 byte grid (not objects; G: ground attribute/height map).
  | off | type | meaning |
  |---|---|---|
  | +0x00 | u16 | type (actor class); copied to desc+0x28; 0x182718 indexes table 0x264B38 (12 B/entry) with it |
  | +0x02 | s16 | model id = u32 index into decompressed OBJ.AMD (entries 256..927 = its 672 slots, so `slot = id - 256`); 0xFFFF = none (then table 0x264B38 entry +4 is the default, else the type code chooses) |
  | +0x04, +0x06 | u16 | parameters -> desc+0x34/+0x36 |
  | +0x08 | f32 | parameter -> desc+0x38 (+0x0C..+0x13 not read by 0x1D9490) |
  | +0x14 | f32 | always 1.0 in all 2254 records; not read by 0x1D9490 (G: scale) |
  | +0x18/1C/20 | f32 x,y,z | chunk-local metres, y negative = up (same frame as CXL); world = chunk*4000 + local |
  | +0x24/28/2C | f32 | rotation in DEGREES (values 0, +-90, 10 ...); -> actor +0xA0/A4/A8 (0x182A64). Axis order G (2nd = yaw from the +-90 values) |
- **Spawn rule (O, 0x1D9570-0x1D96B4):** for each resident slot whose wanted == resident: skip if spawn flag byte 0x3B9F50 + slot<<10 + index is set;
  spawn only if |aircraft.x - (chunk.x*4000 + rec.x)| < 0x8FC (2300 m) AND the same for z (square, up to 3.25 km on the diagonal). Position source:
  struct at 0x7210 + s1, +0x30/+0x40, 17.15 fixed (I: aircraft). Call 0x182718 -> 0x1832A0: allocate a 0x700-byte actor in the pool at 0x458040 (O);
  model via 0x182758 (id*4 into table gp-0x54F4, I = OBJ.AMD base), which instances the CXM nodes (0x150 B each).
  Despawn rule (distance or only when the slot changes via 0x1D9910) NOT checked.
- **Placement proof (O):** record positions vs the decoded CXL terrain height at the same x,z (all 163 chunks with records):
  type 0 (585 recs) median 0.5 m below the surface, type 1 (123) 1.0 m, type 144 (90) 0.0 m (range -7..+5), 168 (15) 2.5 m, 139 -2.1, 66 2.7.
  Example chunk (36,32): 6 records, type 0, model 666 (slot 410, 4-node pole/tower), y = -80.0 on ground near (1935, 2664).
- **Counts (O):** whole map **2254 records in 163 of 802 land chunks** (sea chunks: none). Max 116 in (31,18). 930 records carry a model
  (88 chunks, max 107 in (31,18); worst 3x3 window 209); 1324 have model 0xFFFF.
- **Kinds (O counts, I/G roles):** with a model and on the ground = static scenery (I): type 0 (561, trees 328/337 = slots 72/81, houses, poles, bridge 521/522),
  1 (123, small houses 860-868), 144 (90, trees 328/337), 37-44, 48-52, 56, 66, 165-169 (one-offs, models 258..920). Contact sheet confirms trees,
  houses, windmill (866 = slot 610), bridge (slot 265). No model id (G: AI actors or triggers, OUT of scope): 80 (257, 170-1100 m ABOVE ground: flyers),
  84/140/141 (hundreds of m up), 45 (158) / 33 (108) / 162 (167) / 110 (143) / 139 (156) / 126 (39, at y 0 = sea level: G ships). Not separated by code.
- **Model format (O):** OBJ.AMD CXM, already parsed by `tools\cxm.py` (verts, normals, colours, UVs, node matrices, tri/quad lists). 242 distinct
  placed models; **all 930 placed instances = 107,725 triangles for the whole map** (largest model 1744 tris). No LOD variants seen (G: none looked for).
  **Gap: textures.** 90% of placed-model prims have UVs, but CXM header +0x1C (texture table in CXL) is 0 in the models checked, and the prim lists
  carry no texture index: where object textures come from (stage-wide upload? OBJV.AMD? SPACE.DAT?) is NOT known.
- **Not every structure is an object (O):** some buildings/structures are baked into the CXL terrain (e.g. chunk (27,27) block (4,2): 1209 polys < 15 m;
  (24,15) 1069; (36,32) block (5,3) sub-metre cluster per CHUNK_DECODE). These are already in farland L0 (full detail to 14 km), only lost in L1/L2 grids.

## Feasibility and simplest design (I)
- Cost is trivial: ~108k tris total for the whole map (5.6M terrain); 242 models ~ a few MB. RTX 4090: no budget concern even drawing all, all the time.
- Design: `build_farland.py` (or a sibling) reads all chunk records with model != 0xFFFF and on-ground types, emits instanced CXM meshes (node chain flattened)
  + per-instance world matrix (pos + degrees rotation) into farland.bin (new section). Far pass draws an instance only when the game would not:
  outside the 2300 m square around the aircraft (the game's spawn rule) or in a non-resident chunk, with the same fade/hand-over as far terrain.
  Lighting: same run-time formula with model normals (I; object lights use other copies 0x57A150/0x57A190/0x57A5B0, CHUNK_DECODE).
- Blockers before building: (1) texture source for OBJ models; (2) rotation axis order/sign; (3) despawn rule (to know the hand-over band); (4) whether
  objects popping at ~2.3 km matches what the owner sees (premise said 4-8 km).

## Not verified
Despawn; rotation convention; record +0x0C..+0x13; type semantics; object texture source; that gp-0x54F4 is the OBJ.AMD base (I from the matching index range).

# O2 (2026-12-13): raising the game's own spawn radius, object textures, rotation, rings

Static reading + offline data only. O = observed, I = inferred, G = guess. ELF `extracted\disc\SLUS_201.34`, disassembler `build\inv_decode\eedis.py`.
Scratch: `<scratch>\obj\` (`d1d9490.txt`, `d182758.txt`, `xref.py`, `calls.py`, `pool.py`, `nodes.py`, `IMAGE.bin`).

## Findings first
- **Raising the radius is possible but the NODE pool, not the actor pool, limits it (hypothesis partly refuted).** Worst place on the map
  already needs 409 of the 512 model nodes at stock 2300 m (placed objects only); 461 at 3000 m, 562 at 4000 m, 586 at 5000 m. A model
  that does not fit loads with 0 nodes and the actor stays alive and INVISIBLE until it despawns (O, code below). Safe-ish: ~3000 m (G: depends on
  how many nodes the player craft / enemies hold, not measured). Beyond that only host-drawn objects (or relocating the node pool: large).
- **Despawn (O, 0x182CE8):** destroy (0x182E88) when |actor.x - aircraft.x| > 0x04E20000 (2500 m in 17.15 fixed) or |dz| > 2500 m; aircraft
  struct 0x457210 (+0x30 x, +0x40 z). Hysteresis 2300 spawn / 2500 despawn. 0x182E88 clears the spawn flag, so the record re-spawns when back
  in range: no thrash as long as despawn > spawn. 0x182CE8 is reached from 0x182D80 (common update: 0x182B50 transform, 0x182DB8 move,
  0x182CE8 range) which ~94 call/jump sites use (nearly every actor type, incl. type 80), and directly by types 0 and 1 (0x16A150, 0x16A24C).
  Also 0x1D9910(x,z) (chunk slot replaced) destroys every actor whose +0x1BA == slot and clears that slot's 1024 spawn flags.
- **Only the resident 3x3 ring is searched (O, 0x1D9490):** loops slots 0..2 x 0..2, skips a slot unless wanted (0x57AC80) == resident (0x585CC0),
  records from 0x3BC350[slot]. Ring centre = aircraft chunk (0x1D9780, no hysteresis, CHUNKS.md), so the ring edge is 4000-8000 m away per axis:
  R <= 4000 m is complete, larger R only partly. Records are read only for the ring.
- **Actor pool (O):** 400 actors (0x182600: sltiu 0x190; 0x700 B from 0x458040), free stack 0x44F868, count gp-0x54FC, shared with all actor kinds (O:
  every type goes 0x182718 -> 0x1832A0 -> alloc 0x182670). Placed records worst case (all types, incl. no-model): 167 @2300, 181 @3000, 194 @4000,
  218 @5000/6000 (100 m grid). If the pool is full, 0x1832A0 returns 0 before setting the flag, so it simply retries (O).
- **Node pool (O):** 512 nodes (0x182540: sltiu 0x200; 64 B each at 0x3BC380, instance 0x150 B at 0x38FF50 + i*0x150), free stack 0x44F460,
  count gp-0x5640. 0x182758 returns 0 (no nodes) if free < model node count; 0x1832A0 continues with 0 nodes (bgezl s3 at 0x183348) and sets the flag.
  Placed-model nodes, worst 3x3 window (200 m grid): 409 @2300, 410 @2500, 461 @3000, 562 @4000, 586 @5000; whole map 4826.
- **How to patch (I):** PNR recompiles the ELF, so immediates are baked into native code: change them with a pnach/ELF patch before the build
  (as `tools\pnr_patches\far_cave\`). Static: `slti v0,v0,0x8FC` at 0x1D95A4 and 0x1D95CC (change the immediate), and `lui v0,0x04E2`
  at 0x182D10, 0x182D1C, 0x182D40, 0x182D58 (change the immediate; keep despawn >= spawn + 200 m). Run-time switch would need a cave load like
  0x1DA16C (a free register + RAM word); not designed. Raising 0x182CE8 also keeps enemies / every other actor alive longer (shared routine).
- **Per-actor draw cut:** none in 0x182B50 (transform only) or the type 0/1 handlers (O); the draw path itself was NOT read (U). FAR_BUILD saw
  "small" prims to w 8100 with SKYO_FAR=8000 (class is a guess), so G: only the game far plane cuts objects.

## Q2 textures (O data match, I binding)
- `EDAT\IMAGE.AIM` (ZP00+zlib, 6,467,984 B) = 344 (offset,size) entries of GS upload packets (BITBLTBUF/TRXPOS/TRXREG, 8-bit + CLUT; sizes
  0x1510 / 0x4510 / 0x10510 / 0x20510). It is the object texture pack, as `IMAGEJ.AIM` pairs with `OBJJ.AMD` (ELF strings 0x273BA0/0x273BB0;
  IMAGE.AIM at 0x274766 in the same file list as OBJ.AMD 0x27482E).
- Texture index = **s16 at CXM node record +8** (node records at header +0x28, 0x150 B each). 0x182758 copies it into node-table +4 unless the
  caller passes an override (a2 >= 0). All 66 values used by OBJ models (0, 257..337) hit NON-empty IMAGE.AIM entries (O); e.g. model 666 -> 321,
  866 (windmill) -> 337, 860 -> 336. Type 1 (houses) swaps node +4 between 0x150 (336) and 0x135 (309, an unused-by-models non-empty entry) by
  time of day (0x16A178..0x16A224, gp-0x524C vs two thresholds): G = lit windows at night. Type 144 overrides with 0x141 (321).
  So: per-model-node, shared pack, overridable per type. NOT traced: how index -> TEX0/TBP (upload whole pack once? per index?) and entry 0.
  Next test: decode IMAGE.AIM entry 321/336 to PNG and compare with a tree/house screenshot (offline, cheap).

## Q3 rotation and static types
- Record rot (deg) -> actor +0xA0/A4/A8 = struct(actor+0x20)+0x80, x DEG->RAD const 0x26E270. Matrix built per mode actor+0x17C & 3; init writes
  0xA0000000 -> mode 0 = 0x1CD598 (VU0 micro, vcallms, order NOT decoded). Scalar mode 2 (0x1CD5F0), with 0x1EE8A8 = sin, 0x1EE8C8 = cos (G):
  rows (cb cc, cb sc, -sb) / (sa sb cc - ca sc, sa sb sc + ca cc, sa cb) / (ca sb cc + sa sc, ca sb sc - sa cc, ca cb), a=rot x, b=rot y, c=rot z:
  row-vector v*M = rotate X first, then Y, then Z (= column Rz*Ry*Rx). G: mode 0 is the same. Placed records use only y (and rarely x) so order barely matters.
- Static types (O, handlers via table 0x261B80[type] -> actor +0x18C): type 0 (0x16A0D8) and 1 (0x16A158): first frame set node flag 0x8000,
  then transform + range check only, no movement (1 = time-of-day texture swap). 144 (0x17CC48): state machine 0x17CE18 swapping models from table
  0x261800 (G: destructible tree states). Types 37-52, 56, 66, 165-169 not read.

## Q4 rings
- No record type found that is clearly a checkpoint ring. Type 80 (257 recs, no model, 170-1100 m up) runs only when gp-0x66CC == 10, clusters in
  chunks x 24-26 / z 44-51, and makes N children 400 m apart (0x174458, effect ids 0x27/0x28 via 0x19EA80): G = a formation/flock, not rings.
  ELF strings `SE_SkyRing1/2`, `CHECKPOINT BONUS` exist; G: rings come from mission data/script, not chunk records. If they are actors using
  0x182D80 they appear at <=2300-2500 m by the same rule; unknown. Next cheapest test: one run with a read-only dump of active actors
  (pool 0x458040, +0x17C != 0: +0x188 type, +0x30/+0x40 pos, +0x1BA slot) when a ring is in view.

# O3 (2026-12-13): offline decode of placed objects, proof against the game

O = observed, I = inferred, G = guess. Scripts (copies): `build\inv_obj3\` (`aim.py` IMAGE.AIM decoder, `cxmx.py` full CXM parser,
`sheet.py` software rasteriser, `build_objs.py` objects-only farland v2 file, `topdown.py`). Images: `docs\obj_images\`.

## Findings first
- **Geometry, position, scale, texture: CONFIRMED against the game (O).** Helper runs `obj3G` (SKYO_VR_FARLAND=0) and `obj3O`
  (objects-only farland file `build\inv_obj3\objects.bin` + SKYO_VR_FARLAND_RING=1, our copy painted over the game's), run-15 pads, field 8400,
  pose 0,-55,0,500,0: the 6 model-666 tree clusters of chunk (36,32) land on the game's trees pixel for pixel (`game_vs_ours_trees_8400.png`:
  diff = outline only). Scale +0x14 = 1.0 is consistent. **Mismatch: colour** (game trees near black, ours lit blue-grey: we used the far-land
  terrain lights; objects use other light copies, G 0x57A150/0x57A190/0x57A5B0). Houses there are NOT records (terrain or other actors).
- **Rotation: NOT proven.** All 6 records in view have rotation 0. The run-15 path only passes this airfield (no rotated record within 2300 m at any
  field; checked all owner steer logs). Mode 0 (VU0 0x1CD598) not decoded. Offline top-down of town (25,36) with yaw +/- (`town_25_36_topdown_yawsign.png`)
  does not decide it (L-shaped houses differ, terrain gives no footprint). Map: 437 of 930 placed models have rot 0; most others are pure yaw
  (+-90, 45, 180); type 0 model 879 (shrubs) has small x and z rotations too.
- **IMAGE.AIM (O):** each entry = GIF packet: BITBLTBUF/TRXPOS/TRXREG + image (PSMT8 or PSMT4) + 16x16 / 8x2 CT32 CLUT, all to the same TBP
  (0x1A40, CLUT 0x1B40) = one shared upload slot (I: uploaded per draw). Decodes with FAR_TEX's GS tables: 135 entries; 209 empty or other formats
  (entries 1, 2, 4, 7, 8, 65 ... and 292, used by one object model: not decoded). 321 = conifer sprites, 309 = day house walls, 336 = same with lit windows
  (night), 337 = windmill. `aim_sheet.png`, `aim_309/321/336/337.png`.
- **CXM corrections to MODELS.md (O, all 42,435 triangles of the 242 placed models in range):** prim fields are verts, normal(s), colour(s), UVs
  (UVs LAST; bit 1 = per-vertex normals, bit 2 = per-vertex colours); quads are a loop 0,1,2,3 (fan 0-1-2, 0-2-3), not strip order
  (strip split folds 99 % of quads). `objects_textured_sheet.png` = 60 most used models, textured, no holes.

## Which records to draw, and hand-over (O code 0x1D9490 + O2, host rule I)
- Static: types 0 and 1 (no movement), 144 (trees, may swap models via 0x261800: G destructible), 168 (windmill), 37-56, 66, 165-169 with a model.
- Resident ring = 3x3 int words, row stride 0xC: wanted 0x57AC80, resident 0x585CC0; slot s = row*3+col; word = chunk x | z<<8 (O).
  Spawn flag = byte 0x3B9F50 + s*0x400 + record index (O). Set when the actor is created (also when the node pool is full and the actor is
  invisible, O2), cleared on despawn (>2500 m) and when the slot is replaced (0x1D9910).
- Host rule (I): draw record i of chunk c unless c is resident in some slot s (wanted == resident) AND flag[s][i] != 0. Exact, no distance
  guess; the 2300/2500 box rule is only a fallback. G: one-frame latency between flag and the game's first drawn frame (not measured);
  node-pool-full actors would show a gap the game also has.

# O4 (2026-12-13): rotation order (mode 0), object lighting, airfield houses

Static reading + offline data only. O = observed, I = inferred, G = guess. Scratch: `<scratch>\obj\`
(`vu0dis.py` = VU0 micro disassembler reusing `tools\vu_disasm.py`; `tilt.py` slope test; `full.txt` = EE listing 0x100000-0x260000).

## Q1 rotation of placed actors: mode 0 = Z, then X, then Y (hypothesis order REFUTED; same axis conventions as the scalar path)
- O: 0x182B50 picks the routine by actor+0x17C & 3 (0 -> 0x1CD598, 1 -> 0x1CD540, 2 -> 0x1CD5F0, 3 -> 0x1CD730); placed actors init 0xA0000000 -> mode 0.
- O: 0x1CD598: vf15 = (deg at struct+0x80) * const 0x26E270, vf16..19 = matrix at 0x57AC30 (= identity: RAM `build\inv_decode\out\D2.ram`, set by 0x1CE018
  from 0x1000FC), `vcallms 0x9D0`, result rows -> struct+0x90 (actor+0xB0). VU0 micro (`games\skyo_vf\vu0\3CF2F49A18CB4283_09D0.bin`):
  0x9D0 calls 0x838 with angle z, then 0x878 with x, then 0x8C0 with y. Each builds R (rows) and does M = M * R (0x908: row_i' = row_i * R).
  sin/cos (0x6C0 + 0x5F8, Taylor + sqrt): vf14.x = sin a, vf14.y = cos a (|a| <= 180 deg).
  - Rz rows (c, s, 0) (-s, c, 0) (0, 0, 1); Rx rows (1, 0, 0) (0, c, s) (0, -s, c); Ry rows (c, 0, -s) (0, 1, 0) (s, 0, c).
  - **Matrix (row vectors, game frame, y down): M = Rz(z) * Rx(x) * Ry(y); world = v_model * M + (chunk*4000 + rec.pos)**, x = rec+0x24, y = +0x28, z = +0x2C.
    Column-vector form: M^T = Ry * Rx * Rz. The scalar path 0x1CD5F0 is Rx*Ry*Rz (same per-axis matrices, other order).
- I: only records with z != 0 AND (x or y) != 0 differ between the two orders: 16 of 930 placed-model records (10 xyz, 6 yz; e.g. (6,36) model 598,
  (26,37) model 879, (24,16) model 379). `build_objs.py` (O3, Rx*Ry*Rz) is right for the other 914.
- Yaw sign: use the game's matrix as is; the far-land renderer (`src\vr\vr_render.cpp` ~1699) draws chunk vertices in the game frame with the game's
  camera rotation, so no sign change is needed. Positive y-angle turns model +x toward world -z and +z toward +x. I (det(camera)=+1 not checked):
  with y down that is CLOCKWISE seen from above (so the "counter-clockwise" guess is likely wrong; not needed if the game matrix is used).
- Data check: slope test (`tilt.py`, 42 tilted records vs CXL terrain normal) does not separate the orders (median error 36 deg either way: shrub tilts do not
  follow the slope); the L-shaped houses were not re-tested (O3 showed the terrain gives no footprint). Proof of order rests on the VU0 code only.

## Q2 object lighting: SAME light data and (I) same formula as terrain
- O: every model node, before drawing (0x12A1F8 loop -> 0x1B9210 with node+8 = instance): local matrix = inst+0xD0 x ([inst+0x4C]+0x60) (0x1CDF58),
  then 0x1CD408(a0 = **0x57A640** light matrix, a1 = that local matrix, a2 = 0x57A970, a3 = 0x57A600, t0 = **0x57A050** colours): VU0 group 3 rotates
  the lights into the node's local frame; 0x1B8C88 sends VU0 vf1..vf13 (lights, C0..C2, ambient 0x57A080, const 0x26E210) to VU1 + MSCAL 0.
  The two branches on inst+0xA are identical. 0x57A150/0x57A190/0x57A5B0 are NOT used on this path (guess in O1/O3 dropped).
- O: static placed nodes (flag 0x8000, set by types 0/1) draw via 0x1B99A8: 0x1CD490 (0x57A9F0 x 0x57A600 -> 0x57A0C0, then local 0x579F80 -> 0x57A000),
  0x1B9C30 sends 0x57A000 + 0x57AA30 matrices + MSCAL 0x70 (VU1 entry 0x70*8), prims via command table 0x26CD00.
- I: VU1 code (vu_group01 0x3A8-0x420) shows the terrain formula: col = vcol * (C0 max(0,l.x) + C1 l.y + C2 l.z + A). Which VU1 program prims of table
  0x26CD00 run was NOT traced. CXM vertex colour of model 666 = 178 (not 128); normals axis-aligned per card.
- UNKNOWN why the game's trees are near black: not a different light block. Candidates (G): VU1 object program scales differently, normals not rotated
  by the record rotation in our build, GS state (TFX/TCC/alpha) of object prims. Host can read lights live at the same words as terrain
  (0x57A640/50/60, 0x57A050..0x57A080), but must rotate L into model space with the full instance matrix or n into world space.
- Next cheapest test: one helper run with the existing draw DIAG on a tree prim (field 8400): RGBAQ per vertex, TEX0 TFX/TCC, ALPHA; compare with ours.

## Q3 houses next to the run-15 airfield: terrain mesh (I)
- O: chunk (36,32) CXL has one dense cluster of small polys: 100 m cells (19,25) 740 + (19,26) 52 polys < 15 m, walls up to 9.5 m, y -80 (ground) to -91,
  i.e. world ~(145900-146000, 130500-130600) = CHUNK_DECODE's "sub-metre cluster" (145967..145993, 130575..130597). Neighbour chunks (35..37, 31..33): none.
- O: no float or 17.15 coordinates of that area in the ELF; int triplets with y = 0 at 0x237610.. (G: mission waypoints, not houses).
- I: the houses are baked into the terrain chunk: they appear with the chunk (3x3 ring, 4-8 km), not by the 2300/2500 m object rule, and our far land L0
  (to 20 km) already draws them. G until one picture: owner/helper should confirm these are the houses seen.

# O5 (2026-12-13): why the trees looked "near black (game) vs blue-grey (ours)"

O = observed, I = inferred. Runs (muted, hidden, run-15 pads, card copy): `build\inv_perf\out\o5G` (SKYO_VR_PRIM_DUMP=8400 -> `build\inv_obj3\o5\prims_8400.txt`),
`o5S` / `o5T` (scratch copy of run.sh + `--frames-dir shots --frame-at 8399/8400/8401`, PNR GS frames every 60 fields to 13000). No src\ edits.
- **Vertex colour formula = ours (O).** Flat-colour TBP 0x1A40 prims at field 8400 have rgba 0x38, 0x7B, 0x6A (24/30/26 triangles) = floor(178 x lit) for the
  model-666 normals +x, -y, -z with the CHUNK_DECODE lights (0.315, 0.694, 0.598). So: col = floor(vcol(178) x (sum C_k max(0, n.L_k) + A)), then GS modulate
  texel x col / 128 = exactly far.vert/far.frag. Hypotheses (a) normals and (c) other VU1 formula: refuted for these trees (rotation 0; same numbers).
- **The trees ARE dark (O):** texture 321 (PSMT8, CLUT 0x1B40) opaque texels mean (29.5, 30.8, 24.1), mostly (0..53) dark green. Interiors: tap (13.6,17.2,11.8),
  ours similar dark; both near black at 500 m. Fits the owner's "dark green, just dark" up close.
- **The blue-grey is an edge fringe (O):** zoom of `crop_8400.png`: our tree interiors match the tap; ours have a blue ring. The 43,776 alpha-0 texels of 321 are
  RGB (18, 148, 214). far.frag has no alpha test; linear + mip filtering mixes those blue texels into the edge with partial alpha. The tap renderer (TEST ATE honoured) shows no ring.
- GS ground truth NOT obtained: in run 15 the game camera never frames these trees (o5T sheet 8460-12900: ground / cockpit views). Tap renderer near-object colour: no fault found.
- Fix (I, not re-rendered): object textures: set RGB of alpha-0 texels to black (or dilate opaque neighbours) at build time, and add an alpha test in the object pass
  (discard when texel alpha < AREF; the game's TEST/AREF for tree prims not yet read).

# O6 (2026-12-13): type 144 LOD, no-model records, time of day, one-shot events, animated objects

Static only (no run). O = observed, I = inferred, G = guess. gp = 0x289570. Listing `scratchpad\obj\full.txt`; scripts `scratchpad\obj\o6\` (`m.py` ELF/RAM reader,
`hs.py`, `ids.py`, `ai.py`). RAM values from `build\inv_decode\out\D2.ram`/`D3.ram`.

## Q1 type 144 = distance LOD (not destruction, not time of day)
- O 0x17CE18: d = |actor pos - camera eye 0x57A820+0x10| (3D, 17.15 -> m via VITOF15; I: 0x1CEF88 = vector length), idx = int(d x 0.0025) (gp-0x71EC = 0.0025),
  i.e. **one LOD per 400 m**. 0x17CC48: on change, free model (0x183008) and, if idx < 5, load table 0x261800[variant*5 + idx] with texture override 0x141 (321).
  **idx >= 5 (d >= 2000 m): no model at all**, although the actor lives to 2500 m. First frame drops the record model and forces rot x/z = 0 (yaw only).
- O variant = rec+4 & 1 (data: model 328 <-> +4 = 0, 59 recs; 337 <-> +4 = 1, 31 recs). Table (O, ELF = RAM):
  | d (m) | 0-400 | 400-800 | 800-1200 | 1200-1600 | 1600-2000 | >= 2000 |
  |---|---|---|---|---|---|---|
  | variant 0 | 331 (1557 tris) | 330 (1401) | 329 (918) | 328 (222) | 327 (222, same verts as 328) | none |
  | variant 1 | 337 (260) | 335 | 334 | 333 | 332 (all 260 tris, identical verts) | none |
  Bounds (O, CXM units = m per O3): variant 0 x -413..368, y -329..0, z -186..151; variant 1 x -127..127, y -307..0, z -101..92. G: large conifer-forest blocks, not single trees.
- Host far shape: variant 0 -> 327 (= 328), variant 1 -> 332 (= 337). Note the LOD and the "none beyond 2000 m" follow the CAMERA eye, not the aircraft.
- O also: per-frame 0x17CEB0 tests the player (0x375FA0+0x550..) against a yaw-rotated box (0x261828/0x261840 per variant); inside -> random adds to player +0x6EC/+0x6F0/+0x6F8
  (I: buffeting) and 0x261820 handlers (0x17D158/0x17D4D0) test 21/18 collision points within 50/75 m (I: tree-top collision). Counter gp-0x5288 limits to 2. No model change there.

## Q2 no-model records: no table default; many spawn effect/AI objects
- O: table 0x264B38 (12 B) +4 = default model, +6 = texture override (0x1832A0 uses +4 when rec model < 0). **Every type used on the map has +4 = -1 except 144 (327 / 321)**,
  and all 144 records carry a model. So no no-model record gets a model from the table.
- O: many no-model handlers call 0x19EA80(class id, pos, rot, ...), a SEPARATE object pool (0x3C7440, 0x440 B each; per-class tables 0x266710 = update,
  0x266310 = draw). Class ids: 126 -> 0x7C and 110 -> 0x5C, both drawn by sprite code (0x1ABB98 / 0x1A6CD8 -> 0x1B4260, particle list): **I: particle emitters
  (126 at sea level = G spray/foam, not ships)**. 45/33 -> 0x0D, 46 -> 0x91, 47 -> 0x8F, 57 -> 0x8D, 80 -> 0x20, 84 -> 0x21, 133 -> 0x63/64/65, 134/135/139 -> 0x67/0x68,
  141 -> 0x6D/0x1E, 162 -> 0x94, 172 -> 0x98, 73/74 -> 0x25, 85 -> 0x27, 108 -> 0x5F, 143 -> 0xA0, 163 -> 0x9D, 164 -> 0x9C, 171 -> 0x97, 59 -> 0x86.
  Their draw routines are not sprite-only (U: some may draw models: not read). 140, 138, 81, 83 spawn nothing (G: triggers / zones).
- Practical (I): none of the 1324 no-model records is static scenery the host can pre-draw from SO.MPD + OBJ.AMD; leave them to the game.

## Q3 time of day
- O: gp-0x524C (0x284324) = **clock in seconds of day**: 0x1B2DC8 adds f12 and wraps at 86400 (gp-0x6C58); 0x1B110C converts clock/86400 (gp-0x6CB4) to an angle (I: sun / lights).
  D2/D3 dumps hold 43200.0 (noon).
- O type 1 (0x16A178), **only on the actor's first frame**: if 21600 (gp-0x71D0, 06:00) <= clock <= 64800 (gp-0x71CC, 18:00): every node texture := 309 (0x135) if the
  model's texture is 336, else 0 (G: entry 0 / untextured; models 859, 860 use 336). Outside that window: model texture (336, lit windows). So day = 309, night = 336.
- O type 168 windmill (0x17DE34), same window (gp-0x71A8/0x71A4 = 21600/64800): day -> texture 298 (0x12A), night -> 337 (0x151).
- I: far-land lighting reads the light words that 0x1B110C-area code derives from this clock, but does not read 0x284324 itself (src has no reference). Host rule: read float at
  0x284324 once per frame; pick 309/336 and 298/337 by the same inclusive window. Caveat: the game decides at spawn, so a house spawned before 18:00 keeps 309 after.

## Q4 destruction / persistent state: one-shot animated set pieces with a remembered list
- O: types 36-44, 48, 51, 66, 169 (13 handlers; calls at 0x16B39C ... 0x17E080) share a pattern (read in full for 40 = 0x16C9A8): id = rec+4; if gp-0x55F4 != 0 or id is one
  of 3 words at 0x550DE8 -> state 5 (no event); if id is in list 0x550C10 (30 x {used,id}; test 0x141448) -> state 250: 0x183BA0 = start animation id and jump to its last
  frame (final pose at once). Otherwise wait until the player is within rec+8 metres (600-1500 m in data), play animation rec+4 (0x183AB8, gp-0x55E4 anim table, node matrix mode 2),
  spawn effects (classes 0x19/0x4C/0x82/0x87/0x89, G smoke/dust), and when done add id to the list (0x141408). List cleared only by 0x1413D0 (one caller 0x140DF8, G: mission start).
- So: **state persists across despawn/respawn** (via the list, not the record or spawn flag). Records are never written outside the chunk loader (O xref of 0x3BC350; 0x169580 is a reader).
  0x182E88 always clears the spawn flag (actor+0x1BC), so killed actors do respawn when back in range. Whether types 0/1/144 can be shot: no damage path seen in their handlers (O 0/1/144).
- Gated (O): type 80 only when gp-0x66CC == 10; type 45 only when gp-0x66CC is 0x10 or 0x13 and gp-0x55F4 == 0.
- Host rule (I): for these types draw the rest pose unless rec+4 is in 0x550C10 (then the final animation frame, not decoded: simplest = do not host-draw that record).

## Q5 animated objects
- O windmill 168: each frame node instance (0x38FF50 + actor+0x1DA x 0x150) +0x80 (x angle, deg) -= rec+8 (0.5-2.0 deg/frame), wrapped to -180..180. Rest pose = CXM bind pose
  (angle from the model). For far drawing a static bind pose is fine (I); a host spin at rec+8 deg/frame about the node's x axis would match.
- I waterwheel 56 (0x170760): uses rec+4 and 0.5/180/360 wrap constants like 168 (G: rotates); not read in detail.

## Q6 types 37-56, 66, 165-169
- 36-44, 48, 51, 66, 169: one-shot animated set pieces (Q4), each model unique (records' rec+4 = their animation/event id). 168 windmill (animated, Q5). 56 waterwheel (G animated).
- 49, 52, 165, 166: no effects, no list (O); 52/165/166 use the common update 0x182D80 (I: static but not read). 45/46/47/57: no model, spawn effect classes (Q2).

# I1 (2026-12-14): dark far forests (type 144) and animation distance (windmill, waterwheel, one-shot set pieces)

O = observed, I = inferred, G = guess. No run, no src/tools edits. Scripts and numbers: `%TEMP%\claude\s\696428665973\scratchpad\i1\` (`tap2.py` register scan, `mips.py` / `bil.py` mip simulation,
`mdl.py` LOD models, `nodes.py` CXM nodes, `raw.py` MPD records). Listing `scratchpad\obj\full.txt`.

## Q1 dark far forests
- O (existing SKYO_TAP dumps, every `build\**\prims_*.bin`): all 33,765 textured path-1 prims with TEX0 TBP 0x1A40, PSMT8, 256x256, CBP 0x1B40 (= the object texture slot of 321) use one
  register set: attr 0x7D (ABE on), **TEX1 0x100000000 = MXL 0, MMAG nearest, MMIN nearest (no mips)**, **TEST ATE 1, ATST 6 GREATER, AREF 0** (pass alpha > 0), ALPHA 0x44 (normal blend), CLAMP 0 (repeat).
  Almost every other textured world prim uses MMAG/MMIN linear. (Assumption: these prims include type-144 draws; the dumps are not from the forest area.)
- O: our near copy (world pass) honours this: vr_mesh.cpp:527 filter = TEX1 bit 5 = 0 -> sampler f=0 (nearest, maxLod 0). Our far copy (vr_render.cpp record_farobj) binds sampler 4 (linear, mip linear, aniso)
  on a mip chain box-blitted from texels whose alpha-0 RGB is black, and far.frag discards t.a < 64. So near and far copies are filtered differently: our fault, not the game's data.
- O: texture 321 = 256x256, alpha only 0 (43,778) or 128 (21,758); opaque mean RGB (29.6, 30.8, 24.1). Models 328 / 337: one group, texture 321, vertex colour ~99, all normals straight up; same verts as 327 / 332 (O6).
- I (simulation, `bil.py`): luma of the drawn texels: game rule 29.7 at any distance (nearest keeps the mean); ours bilinear+mips+test 64: L0 28.9, L2 26.5, L4 23.1, L5 22.2 (-25 %), coverage 0.33 -> 0.26 (L5),
  0.12 (L6), 0 from L7 (forest vanishes). Alpha-weighted mips keep luma ~29 at every level. At 2.5 km the texel density (328: 0.75 texel/m, 337: 1.6) puts most pixels at L0-L2 (5-10 % darker),
  grazing views and 5+ km at L3-L6 (15-25 % darker).
- Verdict: (a) confirmed as a real difference, but it explains only ~5-25 % darkening; (b) refuted for geometry (same LOD verts as the game's 1.6-2 km LOD; vertex colour from the same CXM data);
  (c) not separately tested (same light formula as O5; normals all up). G: the main impression may be that the forest is intrinsically near black (texel 30 x lit 0.69 x vcol 99/128 = ~16/255) and the
  game never showed it beyond 2 km, nor without its fog (prims have FGE=1); in our no-fog view it reads as black blobs on lit far land.
- Fix (exact): in record_farobj bind `smp_sets_[0]` (nearest, no mips, repeat; = the game's TEX1/CLAMP) instead of `smp_sets_[4]`, and in far.frag for tint.a = 2 `discard` when `t.a < 0.5`
  (= ATST GREATER, AREF 0) instead of `< 64`. Optional sub-switch (VR shimmer at distance): alpha-weighted mips built on the host for object textures, with test at 64.
  If the owner still finds them too dark after that, it is the game's look; a brightness lift would be a design choice.

## Q2 animation distance
- O windmill 168 (handler 0x17DE10): state 0 (first frame only) picks texture 298/337 by the clock; every later update: 0x183DD0(actor, 0xC2) (G sound), then
  instance[actor+0x1DA].+0x80 -= actor+0x1AC, if < -180 add 360 (0x17DF04-0x17DF48); instances at 0x38FF50 + idx*0x150; then common update 0x182D80 (despawn).
  actor+0x1C4 = s16 list of the model's node instances, so +0x1DA = **node 11** of model 866. actor+0x1A8/0x1AA/0x1AC = rec+4/+6/+8 (I: matches every use below).
- O model 866: node 10 = root (46 tris), **node 11 = hub (48 tris), parent 10, pivot (local T) (-10.29, -135.04, -5.28)**, bind 3x3 rows (0.896,0.158,0.415) (-0.174,0.985,0) (-0.408,-0.072,0.91);
  blades = nodes 0, 6, 7, 8, 9 (children of 11) at local x ~ -16 spread in y-z (radius ~41). I: spin axis = node 11 local x (the hub axis); angle = -rate per update, start 0 (CXM +0x70..0x9C are 0; G the instance starts at 0).
  Rates rec+8 (deg/update): (30,18) idx 7..15: 1.5, 2.0, 1.5, 0.5, 1.5, 0.5, 0.5; (16,19) idx 2..5: 1.1, 1.5, 1.0, 1.5; (26,27) idx 1..3: 1.5, 1.0, 1.5; (26,37) idx 69: 1.5.
  build_farobj.py merges nodes by texture: the builder must emit node 11 + children 0,6,7,8,9 as a separate group with its pivot/bind matrix.
- O waterwheel 56 (0x170760): state 1 every update: if actor+0x1A8 (rec+4) == 1: actor+0xA0 += 0.5, else actor+0xA4 += 0.5; wrap > 180 -> -360. Rotates the WHOLE actor about the model origin.
  rec+4 = 1 -> model 529 (axle = model x: spokes in y-z, nodes at x = +-72.7) -> +0xA0 (I rot x); rec+4 = 2 -> model 530 (spokes in x-z) -> +0xA4 (I rot y). Records: (7,36) 21 / 28 / 35, (8,36) 5 / 23.
  rec+6 (actor+0x1AA) picks sound 0xBA/0xBB, played when |actor y - player y| <= 0x31FFFF and 0x183C48 < gp-0x738C (G sound range).
- Gate (I): both rotate only while the actor lives (spawn ~2.3 km, gone ~2.4 km); our far copy is static. So yes, the far copy can spin continuously: angle = -rate x N (windmill, node 11 local x about its pivot)
  or +0.5 x N (waterwheel, rot x or y before the placement yaw; rotation order Z, X, Y per O4), N = game updates. U: updates per field (30 or 60 Hz): measure first by reading instance+0x80 of a live windmill per field.
  Phase at hand-over: the game restarts at 0 on each spawn (G), so either write our angle into instance+0x80 (windmill) / actor+0xA0/0xA4 (waterwheel) on the actor's first frame (host RAM write,
  behind a switch), or accept a jump at ~2.3 km; on despawn, ours continues from the last read live angle.
- O one-shot types: trigger = `0x13F608(actor pos +0x30/38/40) < actor+0x1AC` (distance to player 0x375FA0+0x550/558/560 via 0x1CEF88), sites (lwc1 f1,0x1AC; c.olt.s f0,f1):
  0x16BFD0, 0x16C588, 0x16CB0C, 0x16D0A8, 0x16D624, 0x16DCB0, 0x16E354, 0x17E0B0 (plus other 0x1AC readers at 0x16B410, 0x16BAB4, 0x16E934, 0x16F040: not read; types not mapped site by site).
  rec+8 values: 100 (40 at (8,36) 22; 42 at (8,37) 0), 300, 400 (all type 48), 500-2000; rec+8 = 0 for 9 type-66 records (never by distance: event-driven, leave alone).
- Moving triggers out (I): the actor exists only to ~2.4 km, so the useful maximum is ~2200 m. Cheapest: host writes actor+0x1AC := max(rec+8, K) (K <= 2200) for live actors of types 36-44, 48, 51, 66, 169
  while their state is the waiting state, skipping rec+8 = 0 (behind a switch). Code patch alternative: replace each `lwc1 $f1, 0x1ac($sN)` with a load of a 2200.0 constant (all fire at 2.2 km; loses per-record radii).
  Mission risk (G): set pieces then finish earlier (end pose remembered in 0x550C10, so no persistent difference); the 100-400 m ones may be timed to the player passing: keep them unscaled
  or scale by a factor instead of a floor. Far-copy animation of one-shots before spawn needs the game's animation data (gp-0x55E4): not looked at.

# O7 (2026-12-16): see-through objects (vines) that vanished between our far copy and the game's own copy (fault 24)

Cause, from the game's code (`SLUS_201.34`, static): the game draws a see-through polygon only if its nearest corner is less than 2000 m deep along its camera axis.
- Draw nodes (0x3BC380, 0x40 bytes each, `+4` = layer value = AIM texture index): textures 325..335 (layers 0x45..0x4F) go through the SORTED path (0x1B9900 and 0x1B9AE8, tables 0x26CBC0 / 0x26CF80 / 0x26D0C0 / 0x26D200). Every polygon goes through the VU0 wrapper 0x1C0C28 (triangle, micro 0x338) or 0x1C1868 (quad, micro 0x460), which returns the smallest corner depth w (3000 if rejected: w >= 2000 via the constant 0x44FA0000, or outside the frustum). The sort tables have 2400 slots, slot = 2400 - int(d + 400), valid only for d < 2000. Some functions also compare d <= 2000.0 explicitly.
- All other layers (0..0x44, 0x50..0x57) use direct VIF paths with no depth test: they are not capped by the 2000.
- So a vine (texture 327) is drawn by the game only inside 2000 m, our far copy was hidden as soon as the game's actor existed (2300 m per axis): nothing was drawn between 2000 and about 2300 m. Head steering and the stick camera turn the axis, so the vines switched on and off with the view. (The old FAR_BUILD claim that the VU0 2000 caps nothing visible was true only for terrain and the unsorted objects.)
- Runtime proof (`SKYO_VR_FAROBJ_SORTCUT_CHECK=1`): the vine actor (type 0, chunk slot 4 rec 8) has a draw node with `+4` = 327; tree actors and other type 0 (269, 290..298) do not sit in 325..335.

The fix (`SKYO_VR_FAROBJ_SORTCUT`, default 1, 0 = old behaviour): while the game's actor of a record whose texture is 325..335 exists, ours draws exactly the polygons whose nearest corner (min over the 3 or 4 corners; a quad is kept together, as in the game) is at or beyond 2000 m, measured along the camera axis of THAT mesh field (`ms.far_m` column 2, `ms.far_eye`: the steered camera the game's culling used, not the display head pose; in-between smoothing pictures stay consistent). The limit is read from the code (2000.0, `SKYO_VR_FAROBJ_SORTCUT_M` to change, `SKYO_VR_FAROBJ_SORTCUT_MARGIN` for an overlap), not guessed.
- Per polygon, not per object: the rule in the game is per polygon, the test is CPU side on the baked vertices (no shader or buffer change), and only 72 records / 2500 triangles / 1259 polygons are involved. Consecutive drawn polygons are merged into runs, one draw per run.
- Not replicated: the game's frustum rejection (the VU0 returns 3000 outside the frustum): ours uses depth only, so a polygon outside the game's frustum but inside 2000 m is not drawn by us (it is off screen in the game's own view; with head turning it may be on screen in ours: not checked).
- Opaque parts keep the old hand-over. Type 144 keeps its own 2000 m rule. Off switch tested.
- Affected (all 34 models are fully sorted): type 0 model 879 (tex 327, the vine plant): 39 records, 936 triangles; type 49 (tex 328): 2 records, 34 triangles; type 52 (tex 333, 31 models): 31 records, 1530 triangles. Total 72 records, 2500 triangles, 1259 polygons. Trees (type 144, tex 321) are not affected.
- Switches: `SKYO_VR_FAROBJ_SORTCUT=0` off; `_SORTCUT_LOG=1` log of the polygon count per record when it changes; `_SORTCUT_CHECK=1` the draw-node proof above.

Checks (flat replay of the 16 Dec recording, hidden window, first person forced, stick fixed 0.55 left so the cave is on the camera axis; `skyo_flat7`):
- Before (SORTCUT=0): the cave mouth has no vines at fields 13462 / 13480 / 13520 (and a few at 13612..13640); with the fix they are there. Same field, equal present: the vine-green pixel count in the cave crop for fields 13595..13649 is 1681 -> 1886 (fix on, rising smoothly as more polygons move to the game), 537 -> 1398 (off, the old hole), brightness of those pixels 87.2 -> 86.6 (on) and 85.7 -> 87.5 (off); no step at any hand-over polygon (consecutive fields, no gaps).
- Per-record polygon counts fall one by one as the nearest corner passes 2000 m (e.g. chunk (26,37) rec 67: 12 of 12, then 0 of 12 over fields 13275..13343; rec 50: 11 of 12 at 13586 to 0 of 12 at 13626).
- Moving head (stick script) 13414..13760: vines present in every picture of the series.
- Cost: the CPU time to record the world (flat pacing line) is the same with the switch on and off (0.2 to 0.4 ms mean per 600 fields, differences inside the run-to-run noise); the extra draws are at most one per run of drawn polygons of at most 72 records.

## Note (2026-12-20): SKYO_ANIM_TRIGGER default off since 0.2.3
Default off since 0.2.3: it made mission events fire early (FAULT 49). The one-shot trigger distance is the game's own actor+0x1AC (plus the speed term for types 36, 37, 51, 66); forcing 2200 made the rockfalls in "The Adventure Begins" fire 550-700 m early. `SKYO_ANIM_TRIGGER=2200` still gives the old behaviour; the start-up log prints `[skyo-trigger] SKYO_ANIM_TRIGGER=<value>`.

# O8 (2026-12-22, B136): red far waterfall (type 52, AIM 333) -> white water (AIM 332)

Owner state `quick_2026-12-22_12-01-57_f009833`, flat, hidden, owner settings (`SKYO_FAR=max`); pictures in `build\b136\out`. O = observed, I = inferred.
- O: the red image with a white glyph in the far Labyrinth waterfall is far-object **type 52**: with `SKYO_VR_FAROBJ_TYPES` listing every type except 52 the red column is gone at field 9890 (`cmp_no52.png`). Type 52 = 31 records, 31 models, all of them with the single node texture AIM 333 (64x64 red with a white glyph; no other type uses 333). OBJ.AMD says 333 and the game's live actor of type 52 has draw-node layer 333 too (`SORTCUT_CHECK`), the texture override table 0x264B38 has no entry for type 52.
- O: the game's own near waterfall (field 10291, `SKYO_VR_FAROBJ=0`) is white with soft vertical streaks; with the far objects on the top part (ours, beyond 2000 m deep) was red and the body (game) white.
- O: the AIM entries 325..337 sit in RAM (the object texture block); the resident see-through ones (326, 327, 329-332, 334) upload to GS 0x27xx / 0x28E8 with their own CLUTs, entry 333 uploads to the shared slot 0x1A40. The GS draw trace (`PS2_TRACE_DRAWS`, field 10291, `SKYO_VR_SKIP_GS3D=0`) shows no draw with TBP 0x1A40 64x64 / 0x2750 / 0x2760 on the waterfall, and the flat picture is not made by the software GS (`PS2_DRAW_SKIP` / `PS2_TRACE_PIXEL` do nothing there), so **the game's own binding for layer 333 was NOT found**. The table of TEX0 words at 0x266000 (16 B per row, 332 = 0x266030 = TBP 0x2750) has for 333 a row at 0x266040 (TBP 0x2760, 128x64, CLUT 0x3C14); in the owner state GS memory 0x2760 holds unrelated data (a checkpoint "1" image), so that row is not the waterfall either.
- I (chosen by picture, not proven): AIM 332 is the white vertical-streak water texture (64x64) and matches the near waterfall's look; 329 / 326 (grey clouds) and 317 (brown slats, 128x64) do not. With 332 the far part and the game's near part of the waterfall match in colour at field 10291 (`b136_flat_crops_before_after.png`).
- Fix: `tools\farland\build_farobj.py` writes the record texture override 52 -> 332 (`TEXFIX = {52: 332}`; `--no-texfix` leaves it out), which adds AIM 332 as the 46th texture; models and the other 45 textures and all other records are byte-identical to the B135 file (checked). The loader applies the override like the ones of 144 / 1 / 168. `SKYO_VR_FAROBJ_TEXFIX` (default 1; 0 = type 52 keeps AIM 333, red) in the loader; `SKYO_VR_FAROBJ_SKIP_TEX=<AIM id>` (default 0 = off) skips far groups whose effective texture is that entry (333 with TEXFIX=0 hides the waterfalls; tested). Log: `[skyo-obj] TEXFIX ON ... 31 type 52 records ... draw AIM 332` (an old file without the override says so and keeps AIM 333).
- Files: `build\farland\farobj.bin` (new, 46 textures; the B135 file is kept as `farobj_b135.bin`). It is git-ignored and made from the owner's disc image; the beta zip does not ship it (`make_beta_zip.ps1` excludes `farobj`), the beta builder (`tools\beta\build_beta.ps1`, step "scenery") makes it with `build_farobj.py` on the user's PC, so a fresh build picks up the fix; an existing `farobj.bin` must be deleted or rebuilt.
- Checks: flat and VR offscreen, fields 9874 / 9890 / 10200 / 10291, TEXFIX 1 vs 0: the waterfall changes; elsewhere only a few hundred anti-aliased edge pixels of the ridge line differ by more than 24 levels (two runs of the same setting differ by about 40; cause not found, not at any object); the sorted-path hand-over (SORTCUT) is unchanged because 332 is in the 325..335 range. Not covered: waterfalls of other stages (no state), the night look.

## B139: class 0x68 / 0x69 see-through quads past 1400 m (SKYO_FX68_DIST)

Cause (code + RAM, `docs\HIDDEN_AT_DISTANCE.md`): the water at the top of the first Labyrinth waterfall (TBP 0x3048) and the foam at its foot are class 0x68 objects (draw routine 0x1A9BD0, per-quad builder 0x1A9F68; the second caller 0x1A9E38 shares the builder). The builder takes the first corner's depth (0x1CDE50) and drops the quad when it is above 1400.0; the draw routine also cuts the 3D distance at 1800 (a quad-count LOD that reaches 0 at 1800); the sorted-list insert 0x19C350 drops anything deeper than ~1999 m.
Patch (all in `tools\pnr_patches\far_cave`, applied to the ELF before translation, stock values in place = unchanged game): data words in the unused routine 0x1CDDA0..0x1CDE4C: 0x1CDDB8 quad cut (stock 1400.0), 0x1CDDBC 3D cut (1800.0), 0x1CDDC0 sort-depth clamp (1e30 = none); helper 0x1CDDC4 (`lui at,0x1D; lwc1 f0,0xDDC0(at); j 0x19C350; min.s f12,f12,f0`). Hooks: 0x1A9FA4/A8 and 0x1A9D34/38 read the cut from the data words (as the B19 marker cut does); 0x1AA198 `jal 0x19C350` -> `jal 0x1CDDC4`. The runtime writes the words every vblank (`[skyo-fx68]` log line on change, says whether the patch is installed).
Switches: `SKYO_FX68_DIST=<m>` (unset = SKYO_MARKER_DIST = 8000 by default; 0 = stock), `SKYO_FX68_QUAD`, `SKYO_FX68_3D`, `SKYO_FX68_SORT` (0 = that part stock; SORT on = clamp 1992). Not touched: class 0x67 (0x1A9AC8: its sort depth is a blend with the cut, raising it would push depths out of the sort window), 0x6C, 0x93, 0x94.
Measured (flat, state `quick_2026-12-22_12-01-57_f009833`, fields 10400..10700, `SKYO_DIAG_TEXW=3048`): TBP 3048 max view w 1399 (DIST=0) -> 2769 (DIST=8000), with SORT=0 2000; prims drawn over the window 3222 -> 57664 (more fields carry the pool). Pictures (build\b139\sheet_*.png, zoom.png): at 10500 / 10600 foam at the foot of the fall and a patchy white/blue see-through piece above the fall that the stock build does not draw; fields 10400 and 10690 unchanged. CPU (frames.txt average, fields 10400..10700): flat 16.4 -> 18.2 ms, VR offscreen 29.7 -> 31.8 ms. No crash, no sorting fault seen over the fall or mist.

## B143: the pool above the first Labyrinth waterfall (class 0x67, record type 134): SKYO_FX67_DIST, SKYO_POOL_SPAWN

Cause (dynamic proof, I153, test exes with a compare log): the pool (TBP 0x2f1f) is emitted by the class 0x67 routine 0x1A9A90 (one caller, `jal` at 0x1A9574 in the loop at 0x1A9528). Two gates stood in front of the water: (1) per quad the routine takes the near depth f0 from helper 0x1CDD78 and admits the quad only if f0 < 1800.0 (`lui at,0x44E1 ; mtc1 at,f12` at 0x1A9AC8/CC, `c.olt.s f0,f12` at 0x1A9AD0): this is the gradual fill (a quad shows when its nearest corner is within 1800 m, i.e. far view depth about 1930). (2) The routine is not called at all before the actor exists: the pool is the actor of record type 134 (map-wide 11 records, 1 per pool), spawned by 0x1D9490 when |dx| and |dz| to the aircraft are both < 2300 m (`slti v0,v0,0x8FC` at 0x1D95A4 and 0x1D95CC). Proof of gate (2): census log `[skyo-pool]` with `SKYO_POOL_SPAWN=0` on the owner approach replay (`quick_2026-12-22_15-35-25_f007002` + `build\inv_trace\ext.inputs`): type-134 actors alive 0 until field 7950 (nearest 2291 m); TBP 0x2f1f prims first appear at field 7947 (stock exe: also 7947); with the spawn box on (6000) the actor is alive at field 7020 (nearest 2946 m) and the pool prims are there from field 7005.
The blend: the quad's sort depth is `f0 + (cut - f0) * k` (0x1A9AF0..0x1A9B10), so raising the cut alone pushes the depth out of the sorted-list window (inserts drop depth >= ~1999): the control `SKYO_FX67_SORT=0` draws NO pool quad at all.

Patch (all in `tools\pnr_patches\far_cave`, stock values in place = unchanged game; words in the unused routine 0x1CDDD4..0x1CDE3F, 0x1CDE40 and on left alone):
- 0x1CDDD4 float quad cut (stock 1800.0; 0x1A9AC8/CC read it: `lui at,0x1D ; lwc1 f12,0xDDD4(at)`), 0x1CDDD8 float sort clamp (stock 1e30), helper 0x1CDDE4 (`lui at,0x1D ; lwc1 f0,0xDDD8(at) ; j 0x19C350 ; min.s f12,f12,f0`, same shape as B139's; `jal` at 0x1A9BA0).
- 0x1CDDDC int spawn box in metres for type 134 (stock 2300 = 0x8FC), helper 0x1CDDF4 (9 words) called at 0x1D959C and 0x1D95C4 (the old `bltzl/negu/slti` slots are now `jal`, nop, nop): it makes |diff| (v0 is the signed diff), loads the box 2300 for any type but 134 (`a0` is `lhu 0(record)`, untouched since 0x1D9560), the data word for 134, and returns `slt v0,v0,limit`. The `beql` after it is unchanged.
- 0x1CDDE0 despawn box (metres << 15, stock 2500 = 0x04E20000) for type 134, helper 0x1CDE18 (10 words) called at 0x182D08 and 0x182D38 in the despawn routine 0x182CE8 (the delay slots keep the existing `dsubu v1,v0,v1`; the x block continues at 0x182D10 `b 0x182D24`, the z block is `bnez / move v0,zero / b 0x182D78 / ld ra`): it makes max(a1,v1) = |diff|, picks the box by the actor type (`lhu 0x188(actor)` = `lbu 0x28` of the spawn struct) and returns `slt v0,limit,|diff|`. Other types get exactly 0x04E20000 (2500 m). The routine is shared by ~94 call sites; nothing else changes.
- The runtime writes the four data words at every vblank (`[skyo-pool]` log line on change; says whether the patch is installed). Despawn = max(2500, spawn + 200) m, so a spawned pool actor does not spawn and despawn in turn.
Switches: `SKYO_FX67_DIST=<m>` (unset = SKYO_FX68_DIST, then SKYO_MARKER_DIST = 8000 by default; 0 = stock cut and no sort clamp), `SKYO_FX67_CUT`, `SKYO_FX67_SORT` (0 = that part stock); `SKYO_POOL_SPAWN=<m>` (default 6000, max 20000; 0 = stock 2300 / 2500), `SKYO_POOL_SPAWN_BOX`, `SKYO_POOL_SPAWN_DESPAWN` (0 = that part stock). The record ring: only the resident 3x3 chunk ring is searched, so 6000 m is the limit that is always inside it for an aircraft at the chunk centre (see above).
Pools: type-134 actors take 1 actor slot each and NO model nodes (node use identical with and without the box in the same runs: 105 / 77 / 37 of 512; actors 32 / 26 / 16 of 400 with the box on vs 31 / 25 / 16 off, worst 35 of 400 at the owner view). Worst case on the map is the 11 records, so at most +11 actors.

Measured (flat, build\b143\out, owner settings, `SKYO_DIAG_TEXW=2f1f`):
- Owner far view (state `quick_2026-12-22_12-01-57_f009833`, fields 9834..10250): TBP 0x2f1f prims 0 (B142 exe) -> 413 fields with prims, max w 3686 (flat) / 3683 (VR offscreen, same 413 fields, same 52864 prims). Pictures `build\b143\pics\crop_base2_000900.png` / `crop_on2_000900.png` (flat, field 10246: dry brown basin vs blue water), `vr_crop_base_vs_on.png` (VR left eye, same field), full frames `owner_base_f10246.png` / `owner_on_f10246.png`, `vr_*_eyes_10246.png`.
- Approach replay (f7002 + ext.inputs, fields 7003..8350): first pool prims field 7947 (B142 exe, 402 fields, max w 1946) -> field 7005, 1027 of 1029 logged fields (the 2 without are the first 2 after the state load), max w 6143 (VR 1024 fields, 6141). Sheet `pics\sheet_approach.png` (top B142, bottom B143, fields 8202..8332): the pool is whole and larger, no sorting fault over the fall or the mist.
- Controls (same replay): all off (`SKYO_FX67_DIST=0 SKYO_POOL_SPAWN=0`) = stock (first 7947, 402 fields, sum n 20972 vs 20956, max w 1946); `SKYO_FX67_CUT=0` first 7774 (the actor is there early, the 1800 cut still gives the gradual fill); `SKYO_FX67_SORT=0` no pool quad at all; `SKYO_POOL_SPAWN=0` (= `_BOX=0`) first 7947, max w 2904, more quads; `SKYO_POOL_SPAWN_DESPAWN=0` actor alive 0 / 1 in turn at 7530 / 7710 (527 fields with prims, max w 3082: the spawn/despawn thrash the despawn word prevents); `SKYO_FX67_DIST=0` first 7773.
- Cost: frames.txt wall mean 16.68 ms in both (60 Hz paced), cpu column 19.53 -> 19.56 (fields 7100..8350), 19.50 -> 20.03 (owner view); shapes +0.1 %..+1 %. Gameplay unchanged: the eye position at field 8348 is the same (107400.6/7, -1810.1, 139652.9/139653.0) in the stock, all-off and patched runs. No crash (flat, VR offscreen, both states).
- The 0x225744 finding (not a fault of ours): `PS2_WATCH=225744,c` shows the same three words written once per field with the stock values (44FA0000, 07D00000, 44E10000; "was" 463B8000 = our 12000 m) by the runtime itself, always with the same guest pc: `apply_patches(false)` (runtime `system.cpp`, line 508: the pnach words, `place 1`, are written again at every field boundary, like a PCSX2 continuous patch) and our `skyo_vr_vblank` (line 515, the next call in the same boundary) writes our values again before the game runs. So the game never runs with the stock words, but a diagnostic that reads RAM between the two calls sees them (the f7900 reading of I153 was such a read). The B143 data words are re-applied the same way and rewritten the same way (installed YES in the log, and the tests above).
Not done: other 0x67 users or other record types' spawn boxes (a big spawn box needs nodes: see the node-pool findings above), ring wider than the 3x3 chunk ring.

## B189: land rivers and lakes cut at about 2 km (SKYO_LANDWATER_DIST)

Cause (I189, counters with the limits switched live): two cuts in series, both needed. (1) VU0 micro 0x338 / 0x460 rejects a polygon whose nearest corner is >= 2000 m (RAM words 0x22DA78, 0x22DC40, reject marker 0x22DCF0 = 3000).
(2) The sorted-list insert 0x19C408 drops depth >= ~1999. Some land water also compares with 2000.0 first (0x1DFFB4 / 0x1E10E4).

Switch `SKYO_LANDWATER_DIST=<m>`: unset = follows SKYO_FAR when > 2000 (live with the DISTANCE page), 0 = as before. It does three things together:
1. VU0 far words = max(this distance, SKYO_FAR) (`src\vr\vr_bridge.cpp` `landwater_vblank()`; rewritten after a state load; SKYO_FAR_VU0 / SKYO_FAR_SORTED keep their meaning).
2. 0x1CD960 = cut (stock 2000.0), read by 0x1DFFB4 / 0x1E10E4 (`lui at,0x1D ; lwc1 f0,0xD960(at)`). Not the sibling routines' `lwc1 f0,-0x60d0(gp)`: that word is SKYO_FAR whatever this switch says.
3. 0x1CD964 = sort-depth clamp (stock 1e30, 1992 = on), helper 0x1CD968 in front of 0x19C408 at the 40 land see-through sites: `if (f12 <= cut) f12 = min(f12, clamp)`. A VU0-rejected polygon carries far + 1000 > cut and is never clamped; the clamp is written only while the VU0 words are seen lifted.
Patch: `tools\pnr_patches\far_cave` ("B189"), in the unused routines at 0x1CD960..0x1CD984 (nothing in the ELF jumps, branches or points into 0x1CD8D0..0x1CDA4F).
Log: `[skyo-landwater]` (switch state; polygon arena peak; warning above 75 %, and the clamp is then left off). Test only: `SKYO_LANDWATER_TEST_OFF=<field>-<field>`.
Cost: with the VU0 words lifted, VU0 programs 0x338 and 0x460 have no compiled form and run in the interpreter (docs/FAR_BUILD.md).

## B203: chimney smoke, waterfall foam and mist from further away (SKYO_FX_SPAWN, SKYO_FX_SPAWN_MIST)

Land record types 172 (smoke), 139 (foam) and 110 (mist) only create an effect; they appeared at the spawn box of 2300 m (0x1D95A4 / CC) and left at 2500 m (0x182CE8).
`SKYO_FX_SPAWN=<m>` (default 4000 again since B215, 2026-12-25: with B212 the owner flew the falls at full speed with it; 0 = as the original, the default in B211 only; max 20000) moves 172 and 139; `SKYO_FX_SPAWN_MIST` (default 1 since B226) adds 110.
`SKYO_FX_SPAWN_SURF` (B226, default 1) adds 126, surf at the foot of rocks (mask bit 16). Both only when SKYO_FX_SPAWN is above 0; 0 = as before. Despawn = spawn + 200 m. At the STOCK draw distance nothing changes. Every other type keeps its distance.
Patch: `tools\pnr_patches\far_cave` ("B203"), a 64-bit type mask (bit = type - 110) and two boxes at 0x1CD988..0x1CD994 and two helpers 0x1CD998 / 0x1CD9E0 in front of B143's (unused routine space). The game must be translated again. Log lines `[skyo-fx]`; `SKYO_FX_LOG=1` lists every actor that appears.
Measured (build\b203, VR offscreen, replay of save f015431): the village plumes of fields 16164 / 16250 / 16465 / 16479 are there from 15433; 124 other actor spawns are the same (place within 8 m, field +-1); the replay drifts 1 m in height and 4 m sideways by field 16700.
Foam (save f009833): there from the first field instead of 10113 (picture: clear). Actors used worst 105 (100 with the switch off) of 400, effects 25 (18) of 512. CPU cost not measured.
Drawing distance (B203): the added plumes ARE drawn far out (a puff at 2.67 km, field 16620, only with the switch on). The others in that village are not to be seen at 1.8 to 2.2 km with the switch off or on (behind the bridge and the ground), so little changes on that approach.
STOCK draw distance checked in the flat exe: patch off, boxes 2300 / 2500, mask 0.

`SKYO_FX_SPAWN_TUBES` (B231, default 1; 0 = as before): stage 10's air-current tubes (record type 80, class 0x27) spawn at SKYO_FX_SPAWN metres and are drawn to that depth instead of 2000 m; their moving rings and round-map strips stay at the old 2300 m box. Same conditions as the others (SKYO_FX_SPAWN above 0, not at STOCK). The patched program changed, so quick saves of older builds are refused. Details: `LATE_OBJECTS.md` "Fix (B231)".

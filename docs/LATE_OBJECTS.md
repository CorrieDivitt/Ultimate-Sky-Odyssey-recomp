# Things that still appear late (I227, 2026-12-26)

O = observed, I = inferred, G = guess. Program b223 flat, owner settings, program tree b212. Each place: one saved flight, first-person view, same camera with the cut as it is and lifted from outside. Pictures: `build\i227\keep`.
All flights were teleported and held in place ("AUTO PILOT" in the pictures); no normal approach was flown. Flat only, VR not run.
Method: `build\i227\run.py`. `PS2_INTERP_RANGE=100000,260000` makes the game run its code from memory, so pokes to code words work (with compiled code only data words do).

## Struck off the "NOT covered" list of the internal list
| Item there | Why |
|---|---|
| 1 rivers, lakes, lava, falling water, fences (land) | B189: clamp at all 40 land see-through sites, on by default (O code). Lava / fences / falling water: no picture beyond 2 km (I) |
| 2 class 0x93 | Made only when the plane is inside the marker's radius (0x17EB38-0x17EB78, O). Never a distant object |
| 5 classes 0x67 / 0x68 / 0x69 | B139 / B143, foam spawn B215 (O code) |
| 10 smoke, foam | SKYO_FX_SPAWN=4000 (O code) |

## Still late, by how much a player would notice
| # | What | Where | Appears now at | Lifted | Fix size |
|---|---|---|---|---|---|
| 1 | **Air-current tubes** (record type 80, class 0x27; the review guessed "AI flyers") | stage 10 only, 257 records, x24-26 z44-51 | created at 2300 m per axis, drawn only under 2000 m depth | O: long white tubes appear; both cuts must go (spawn alone shows them to 2000 m) | medium: about 14 code words (I) + new translation |
| 2 | **Mist at the foot of the sea waterfall** (type 110) | (24,35): 13 emitters. 143 on the map, 88 of them under a roof or overhang | 2300 m per axis | O in a NORMAL run with SKYO_FX_SPAWN_MIST=1: white foam at 3.3 km instead of a flat blue panel | 0 code words: change the default |
| 3 | **Surf at the foot of the rocks** (type 126) | (35,34), 39 emitters | 2300 m per axis | O: small white rims at the rocks | 0 code words: one more bit (126 - 110 = 16) in the type mask, vr_bridge.cpp |
| 4 | Sparks in the storm tunnel (type 33, class 0x6C) | x32-39 z9 | 2300 m; drawn under 1800 m | O: a few more, short flashes at random places | leave |
| 5 | Lightning arcs in the lava valley (types 133, 141) | (8,33), (8,34) | 2300 m; 1800 m | not seen: rock in the way in every view | leave |

No clear difference seen: types 45, 46, 47, 84, 164, 171. Not judged: 162 (camera stood in a tree; 141 of 167 are under a roof or overhang). Types 57, 59, 163: at most one of 14 records can be seen from 3 km (height map).

## Game logic
- 110 and 126: the handlers (0x177488, 0x177938) only create the effect (O). Drawing already reaches 8000 m (marker patch).
- 80: push and sound start only when the plane is inside the tube (0x175068, geometric test, O code). But the actor also puts its strip on the round map (0x175A68), so strips show earlier there too (O), and at most 20 moving rings (class 0x20) are shared by all live tubes, so the near ones may get fewer (I).
- All three: the shared random numbers may be used in a different order, so recorded flights could drift slightly (seen with B203).

## Cost and drawing order
- Worst case from the records, 2500 -> 4200 m: mist 33 -> 39 emitters, surf 39 -> 39, tubes 29 -> 54 actors and 100 -> 194 of 512 effects. No frame-time conclusion: a held camera at one place, PC not known to be quiet.
- Tubes: past about 2 km they share one slot of the sort list, so crossing tubes may overlap in the wrong order. None seen in one picture. Mist and surf already use this path.

## Not checked
- The real stage 10: the stage number was forced into another flight.
- The storm tunnel from outside at 5 to 9 km: the game's map-edge autopilot turned the plane away (3 tries).
- Mission objects (0x13F118, 2500 m): two type 171 objects in the list that was read; their mission and look are unknown.
- The rare classes of row 9 in the review.

## Fix (B226, 2026-12-26): mist and surf from 4 km (rows 2 and 3)
- `SKYO_FX_SPAWN_MIST` and the new `SKYO_FX_SPAWN_SURF` are on by default (0 = as before; both need SKYO_FX_SPAWN above 0). Scripts `build\b226\run.ps1` / `run_flat.ps1`, switch `-NoSurfMist`. Uncommitted in wt_view; diff `build\away\b226.patch`.
- Handlers 0x177488 / 0x177938 (O, disassembly): make one effect (class 0x5C / 0x7C), set the actor's per-field routine to 0x182D80 (move and despawn only). Effect routines 0x18EA10 / 0x195C48 make and move particles; no sound, trigger or event call seen.
- Pictures (flat, plane held, 3.8 km, no code pokes): `build\b226\pics\sea.png`, `surf.png`.
- Speed (VR offscreen, quiet PC, one run each, emulation ms per field, median / 95 %; none over 16.7; no effect refused):

| Place | Off | On | Live effects of 512, peak off / on |
|---|---|---|---|
| Sea waterfall, 3.3 km | 2.92 / 3.30 | 2.96 / 3.43 | 19 / 35 |
| Rocks (35,34), 3.3 km | 3.21 / 3.56 | 3.42 / 3.76 | 34 / 69 |
| Falls of "Over the Falls" | 8.40 / 9.38 | 8.48 / 9.47 | 69 / 78 |

- Not checked: VR headset view, a flown approach, replay drift (shared random numbers), places other than these three.

## Fix (B231, 2026-12-26): stage 10's air currents from 4 km (row 1)
- `SKYO_FX_SPAWN_TUBES` (default 1; 0 = as before; needs SKYO_FX_SPAWN above 0; off at STOCK). `build\b231\run.ps1` / `run_flat.ps1`, switch `-LateTubes`. Code in `build\wt_scene` (vr_bridge.cpp, far_cave pnach "B231", OBJECT_POPIN.md), uncommitted.
- Chosen: new game code. The box of type 80 is an immediate in compiled code and the depth cut is `lui 0x44FA` in 0x1A36B0 (0x1A3704), so data alone cannot do it. 4 sites in the game, 2 of B203's words retargeted, data words and 5 helpers at 0x1CD180..0x1CD26F (unused block: no jump, branch, lui pair or data word points into it).
- Consequence: the patched program is new, so **quick saves made with older builds are refused**. Memory cards are not affected. The installer rebuilds by itself (its build key hashes tools\pnr_patches).
- Draw cut and boxes are raised only while the stage word 0x282EA4 is 10 (0x1A36B0 also draws classes 0x26 and 0x28).
- Push and sound (O, code): the game's inside test is unchanged, and a tube reaches at most 1975 m from its actor, less than the old 2300 m box, so the plane cannot be inside a tube that did not exist before.
- Rings and map strips (O): only tubes within 2300 m (0x17478C, 0x174700). A receding tube loses its strip and rings at 2300 m instead of 2500 m.
- Seen in the REAL mission 10 ("Blown Away", flat, hidden; reached through the menu with the mission number forced, plane then held in level flight): `build\b231\pics\tubes_before_after.jpg`. Two tubes alive at 2.5..3.9 km with the switch on, none with it off; no ring and no strip from them. Most live rings 18 of 20 near a tube; fewest free effects 456 of 512.
- Replays (I): a far-made tube is older when you reach it, so its rings start on other fields and draw the shared random numbers in another order: stage 10 recordings may drift, as with the other SKYO_FX_SPAWN changes. Ghosts (stored poses) and achievements: no code path found that reads these words (I).
- One reading of 228 free actors of 400 (usual 378..382) just after a teleport in one run; not seen again in the same run repeated. Cause unknown.
- Not checked: VR headset view, a flown approach, frame time, a recorded flight.

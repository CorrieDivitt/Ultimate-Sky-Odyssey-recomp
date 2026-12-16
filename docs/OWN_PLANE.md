# Telling the own aircraft from the rest, per prim (I-20, 2026-12-16)

O = observed, I = inferred, G = guess. Offscreen replays on a throwaway build (`build\inv_own\t\native-skyo_i20`); `src\`, `tools\` and the clone were not edited.
Scripts and dumps: `build\inv_own\` (`patch.py` = the diagnostic tags, `own.py`, `sweep.py`, `final.py`, `lst.py`, `pic.py`, `cuts.py`, `jit.py`).

## Verdict
**Yes for the opaque aircraft (hull, cockpit, propeller blades, control surfaces), by the draw source and not by geometry.**
**Open: own glass in first person (never seen in the dumps), own shadow, and whose smoke a smoke prim is.**

## The rule
A prim is own aircraft when the pool entry being drawn belongs to the **player's actor, address 0x457230**.
- O: the game draws one pool entry (one model node) at a time. It first sends a 15-quadword matrix packet, then batches of at most about 19 prims, each its own VIF1 DMA, and waits for the DMA before.
- O: at the matrix packet's DMA start, ra = 0x1B9298 and s0 = the node record; record + 0x4C = the actor. The tag holds until the next matrix packet.
- O: the actor was 0x457230 for all four aircraft run (Me-262, Swordfish, Shinden-Kai, F4U). It fits the known attitude matrix 0x4572C0 (= actor + 0x90).
- Trap (O): model batches can be 15 quadwords long too. Accept the packet as a matrix only with that ra.

**How it was checked.** "Catches 100 %" would be circular, as the rule defines "own". The independent checks are:
1. caught prims stay still in the un-steered plane camera while the world moves (table below);
2. no model prim outside the rule was both close (< 40 m) and still in fields with a real turn; what was left there was effect sprites;
3. painted pictures of the tags show the whole aircraft and nothing else (`a5350.png`, `b5160.png`, `b6330.png`).

## Residual motion between consecutive fields
Largest corner move per prim, pixels at 450 px per radian seen from the eye, view lock not applied. Prims matched by node, batch and UV.
| run | field pairs | own prims | p50 | p95 | p99 | max | under 0.5 px |
|---|---|---|---|---|---|---|---|
| Me-262, first person, owner run 42 pads, head still | 66 | 65,358 | 0.001 | 0.31 | 0.61 | 1.84 | 97.9 % |
| Swordfish, first person, fake head sweep +-70 / +-30 from field 4600 | 38 | 56,338 | 0.05 | 5.2 | 52 | 146 | 90.5 % |
| Shinden-Kai and F4U, first person | 26 | 25,250 | 0.00 | 1.3 | 6.1 | 21 | 89.3 % |
- O: in a turn of 2.2 deg a field (Me-262, field 7100) own prims moved 0.06 px (p50) and 0.27 px (max); terrain 10.5 px. So head steering and turns come out cleanly.
- O: the Swordfish tail is real motion plus some wrong pairs: propeller nodes p50 63 px and 5.5 px a field, a few nodes about 5 px (I: control surfaces).
- O: while taxiing (Shinden-Kai, 3730 and 4170) the whole aircraft shakes against its own camera: up to 8.5 mm, 17 px on the closest parts. Only 7-11 % of prims are then "still". The rule still catches them; a "has it moved?" test would not.
- The stick, gauges and panel needles are our own drawings, not game prims.

## Other rules
Share of own prims caught, and other prims wrongly caught (share of the rest).
| rule | first person | third person | problem |
|---|---|---|---|
| **actor 0x457230** | reference | reference | none seen |
| own model address | 96.6-100 %, 0 in flight | 98.4-100 % | misses the glass / disc list; after the crash the debris uses the same model (seen in the 2 crash pairs, where nothing is own) |
| bucket 0x100 / 0x14F | 100 %; 2,696 wrong after the crash (0.19 %) | 100 %; 8,116 wrong in a mode-0 scene without the player's actor (8.2 %) | debris and display aircraft share the bucket |
| all corners within 5.5 m | 90.9-99.9 %; up to 0.10 % wrong | 0-9 % | long wings, smoke, third person |
| does not move in the camera | 89-98 % | 60-100 % | fails on propeller, taxi shake and standing still |

## Glass and propeller disc
- O: bucket 0x14F is not drawn directly. Each face goes into a depth-sorted list that is drawn later, mixed with smoke and clouds (DMA ra 0x19C974). The matrix tag does not reach it.
- O: while an own entry fills the list, its nodes are handed out from one moving pointer. Remembering that address range, and then looking up the node being drawn (gp - 0x57D0), gave back the owner: the Swordfish disc in third person came out whole, 160 triangles in each of 9 fields.
- O: the range must be closed at the END of the entry's draw, not at the next matrix packet as in this test: otherwise later smoke and clouds fall into it (4,399 wrong prims in 33 first-person fields). Accepting node types 33 and 35 only removed those (types below 32 = effects).
- **O: in first person no own glass prim was found** in 69 fields with the hide-parts feature off (Swordfish, Shinden-Kai, F4U). Not explained. G: the game rejects faces this close before listing them. If glass does appear, the list rule above is needed, or it will shake.

## Shadow and smoke
- O: effects come only from the sorted list (node types 4, 5, 6), so "effect" against "model" is certain. Wing-tip trails start at the own wing and lie in the world.
- Which aircraft an effect belongs to is NOT known from the tag. I: leaving them with the world is right for trails.
- The own ground shadow was not found or identified. I: it lies on the ground, so it would count as world.

## Edge cases
| case | result |
|---|---|
| modes 0, 1, 3 (outside views) | rule works (O) |
| crash | the player's actor stops being drawn, debris gets other actors, the mode word stays 2 (O, run 42 from 12783): nothing is own, all is world. Right, as the camera has left the aircraft |
| hangar / display scene | another actor (0x458060) with bucket 0x100; the rule gives nothing (O). Harmless: no smoothing outside flight |
| other aircraft close by | none met. I: another actor address, so told apart even with the same model |

## Camera cuts (owner runs, `steer.log`)
Cut = mode change, more than 10 deg, or more than 8 m in a field.
- Run 42, first person: 2 of 8,587 fields (0.023 %): the switch into first person and the crash (36 deg).
- Run 40, first person: 2 of 2,495 (0.08 %), one of them a 180 deg turn at the crash / view change.
- Turn per field in run 42: p50 0.11, p99 2.3 deg.

## Arrival jitter
- O: run 42, vblank pacing (`frames.txt`, first person on): p1 16.63, p50 16.69, p99.9 16.85 ms; 0.03 % off by more than 2 ms; one stall of 159 ms.
- O: run 42, at 120 Hz: meshes shown for 2 display frames 95.3 %, 1: 2.4 %, 3: 2.2 %, 4 or more: 0.1 %.
- **Arrival at the renderer itself was not validly measured.** The one threaded replay (p50 16.9, p95 27, p99 82 ms) shared the PC with up to four other game runs and a build at low priority. Do not use it. Repeat on a quiet PC, or log it in an owner run.

## To build it
1. Emulation thread, at a VIF1 DMA start: work out "own / not own". Post it in order with the data to the VU1 thread, and on with the PATH1 packets to the prim tap; write it into an unused byte of the record (+124 to +127 are free). **Not tested:** the test ran everything on one thread (`PS2_ONE_THREAD=1`), where no queue is needed.
2. `vr_mesh.cpp`: own prims go into their own draws, kept out of the camera correction D; they stay at 60 Hz.
3. The list rule for glass and disc, with closed ranges and types 33 / 35.
4. Cut rule: also snap when own prims appear or vanish between two fields.

## Not checked
Bf-109, Pulse jet, Shinden, Stealth, Autogyro, UFOs; rivals; a real headset; the cost of the tag; whether the actor address can change between missions (same in all runs here); the replays of run 40 (other aircraft forced) and the F4U part are short.

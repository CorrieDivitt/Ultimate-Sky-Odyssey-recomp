# Per-aircraft seat from the pilot node (2026-12-13): static reading, INCONCLUSIVE (premise problem)

Scratch: `build\inv_seat\` (`pilot_pos.py`, `head.py`, `listoff.py`, `ram2.py`, `ram3.py`; run with `python -I`). No game run.

## Findings first
1. OBSERVED: the mode-2 eye is aircraft-local (0,-1,0) metres, target (0,-1,5), y down. Helper 0x1834C8 = `pos(ap+0x30, int64, 32768/m) + ftoi15((x,y,z,1) * M(ap+0xB0))`.
   Checked in RAM dump `build\flightstate\r6900\ram.bin` (mode 14, same 0x1E23F0): eye 0x57A690 = pos + R*(0,-1,0) exactly; M row3 (ap+0xE0) = (0,0,0,1), no translation.
2. OBSERVED: `src\vr\vr_bridge.cpp:382-388` adds `-(SEAT_Y + h) * row1(ap+0xC0) + SEAT_Z * row2(ap+0xD0)` to eye AND target. So SEAT_Z/Y are metres along the
   aircraft's nose / up axes relative to that (0,-1,0) eye. Eye local = (0, -1 - SEAT_Y, SEAT_Z); current = (0, -0.65, 1.4).
3. OBSERVED: the run-3 / default aircraft is OBJJ slot 1 = record index 1 "SWORDFISH Mk.I CUSTOM" (biplane): HIDE_PILOT's pilot list 0x1F383F6 - model 0x1EE7400 = 0x50FF6 = slot 1's
   pilot list offset; the demo RAM model at 0x1EE7400 has 101 nodes (slot 1) and pilot node 89's runtime local matrix = file (0,-0.228,-0.061). SHOW_PLANE.md's "slot 2" guess is wrong.
4. **CONTRADICTION**: in slot-1 model space the pilot head is at z ~ -0.04, head top y -0.63. If the model frame were the aircraft frame, the stock eye (0,-1,0) would be 0.37 m straight
   above the head and SEAT_Z ~0 would fit. But owner/pictures say SEAT_Z 1.4 fits (and picture A shows the pilot's head well ahead of the stock eye). The current values match SLOT 2's head
   (Z 1.32, Y -0.38) under the identity assumption: a coincidence, or the drawn model is offset ~+1.4 m along the nose from ap+0x30. NOT resolved statically.
5. OBSERVED (RAM): model root node 92's parent pointer = 0x57A820 (the camera-copy pseudo-node, identity matrices); node +0x30/+0x40 = local bbox max/min; +0xD0 (read by 0x1B9210 per node)
   is zero in the demo dump (plane hidden in mode 14). Where the aircraft transform enters the root matrix was not found (budget).

## Table: pilot head in MODEL space (y down, m; eye = head top + 0.12 = GUESS)
| slot / record | pilot node | head top y | head z | seat if model = aircraft frame (Z / Y) | seat if constant offset calibrated to slot 1 = 1.4 / -0.35 |
|---|---|---|---|---|---|
| 0 Bf-109 CUSTOM | 124 | -0.65 | -0.45 | -0.45 / -0.47 | 0.99 / -0.33 |
| 1 SWORDFISH | 89 | -0.63 | -0.04 | -0.04 / -0.49 | 1.40 / -0.35 |
| 2 PULSE JET | 133 | -0.74 | 1.32 | 1.32 / -0.38 | 2.76 / -0.24 |
| 3 SHINDEN | 18 | -0.97 | 3.11 | 3.11 / -0.15 | 4.55 / -0.01 |
| 5 Stealth | 15 | -1.79 | 5.60 | 5.60 / 0.67 | 7.04 / 0.81 |
| 6 Me-262 | 0 | -0.96 | -1.03 | -1.03 / -0.16 | 0.41 / -0.02 |
| 7 F4U | 31 | -1.08 | -1.42 | -1.42 / -0.04 | 0.02 / 0.10 |
No pilot: 4 SHINDEN-KAI (candidate canopy nodes 3/15/19 at z 3.1-3.8, y top -1.02); 8 AUTOGYRO (node 10, 149 prims, z -1.68..-1.06, y -1.67..-0.85, GUESS seat/pilot);
9/10 UFOs (seated aliens y -1.20..-0.44, around z 0; use the dome centre). Slot = record index is a GUESS (true for slot 1 only).

## Run-time read path (proposal, not built)
Pool 0x3BC380 (512 x 64 B), bucket-0 entries (+4 = 0x100), +8 node record, +0x10 model header (RAM, offsets absolutised: hdr+0x28 = node-record base).
The existing hide-pilot scan already finds the pilot entry; its node record +0x110 local matrix and parent chain (+4, stop at 0x57A820) give the pilot's model-space position.
Proposal `SKYO_VR_SEAT_AUTO=1` (off by default; fallback SEAT_Z/Y): seat = pilot head (model) + eye offset + K, where K = model-to-aircraft-frame offset. K must be measured first.

## Next cheapest test
One offline replay (run-3 pads, mode 2, plane shown): dump the pilot node's +0xD0 matrix and ap+0x30/0xB0/eye in the same field; or just PS2_PEEK the root node record during draw.
If the pilot's world position = pos + R*(head) then K = 0 and SEAT_Z 1.4 is explained otherwise.

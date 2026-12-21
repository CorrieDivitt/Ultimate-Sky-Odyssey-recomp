# Plane unlock: where the game keeps it (2026-12-13), INCONCLUSIVE

**B125 (2026-12-21): the unlock is OFF by default.** `SKYO_UNLOCK_PLANES=all` had been in the beta's built-in defaults, so every new game got all planes (and the game saved them to the card). Now: unset = off; PC OPTIONS > GAME > UNLOCK ALL PLANES (asks for CROSS to confirm); dev launchers `-UnlockPlanes`; the variable still works. Cards that were already unlocked stay unlocked. See docs\CAMERA_CONTROLS.md item 5.

Question: which RAM/save field says an aircraft is unlocked, its values, how many aircraft, safest unlock switch.
Verdict: **inconclusive** (budget used). The save layout and the aircraft table are found; the unlock field is NOT proven.
Scratch: `build\inv_unlock\` (card copies, extracted saves `x_*\BASLUS-20134SYS\user1..3`). Tools: scratchpad `mc.py` (card FS reader), `xref.py`, `dis.py`.

## OBSERVED
- Card save dir `BASLUS-20134SYS`: files `user1/2/3` (55760 = 0xD9D0 bytes each, identical to each other on every card checked), `BASLUS-20134SYS` (512 B), icons.
- The save file is a raw image of EE RAM at **0x382580** (save offset N = RAM 0x382580+N): RAM dump `build\flightstate\r6900\ram.bin` holds
  the same layout at 0x382580; code uses 0x382580 as a base 279 times; units flag 0x3825A4 = save+0x24 (FLIGHT_STATE.md).
- **11 aircraft records**, stride 0xE4, name at save+0x70+i*0xE4 (code: idx*0xE4 + 0x3825F0, e.g. 0x1033B0; loop bound `slti 0xb` at 0x128F78):
  0 Bf-109 CUSTOM, 1 SWORDFISH Mk.I CUSTOM, 2 PULSE JET "TEST TYPE", 3 SHINDEN, 4 SHINDEN-KAI, 5 Stealth Jet, 6 Me-262, 7 F4U CORSAIR,
  8 AUTOGYRO XG-1, 9 UFO "TYPE SILVER", 10 UFO "TYPE GOLD".
- Current aircraft index: gp-0x564C, saved at save+0x58 (0x133370..0x1333A0). New game (0x133B44): save+0x6C=1, +0xA3C=4, +0xA40=1, +0x1B48=1, byte +0x1BE5=0x81, index=1.
- New-game record init 0x155D68: for i<3 only, record fields name+0x94=1, +0x98=2 (+0xB4=1 for i=2); i>=3 all zero.
  But name+0x94/+0x98 are cycled by an option menu (0x1364D4, 0x1364F4), so they are per-plane SETTINGS, not proven unlock flags.
- 11 halfwords at **save+0x16F8 (RAM 0x383C78)**: owner card and older card all 0; attract-demo RAM = 1,1,1,1,1,1,1,1,1,1,0.
  Reader 0x117968: builds a mask starting 3, sets bit (i+2) for each nonzero halfword, count = last i+2 clamped to 11.
- Owner card vs older card (missions 1/2) differs at save+0x10/0x14 (128->100), 0x28 (0->1), 0x60 (0->4), 0xA68, 0xB08, 0xB8C, 0xBAE, 0xC4C,
  0x1A40, 0x1B5C, 0x1BA2 (0->0x81), 0x4112, 0x4138. No aircraft-record field changed.

## GUESS
- save+0x16F8 is the best unlock candidate (11 entries, all set in the demo) but it may be a mission/stage table; the 3+bits mask does not map cleanly to 11 planes.

## Next cheapest test
PS2_PEEK/poke on a replay: set 0x383C78..0x383C8C halfwords to 1 after the save loads, open the aircraft select screen, owner reports what lists.

## Select-screen gate (2026-12-13, inv_unlock2): FOUND (code reading; not yet run)
Owner run 18 refuted save+0x16F8 (0x383C78) as the unlock. The real gate is below. Scratch `build\inv_unlock2\` (`d.py` capstone disassembler, `imm.py`).

### OBSERVED (SLUS_201.34 code)
- Select-screen L/R handlers (0x11AAD4, 0x11C1C8, 0x11C5DC) do `mask = jal 0x11C7B0`, then `gp-0x564C = 0x11C9F8(cur, mask)`;
  0x11C9F8 -> 0x11C840 (pad bits 0x8000/0x2000 = left/right) -> 0x108320(cur, 11, mask, dir), which steps to the next index whose mask bit is set.
- **0x11C7B0 = owned-aircraft mask**: starts at 7 (aircraft 0,1,2 always), then ORs bit N if (byte & 0x80) at save base 0x382580+:
  bit3 SHINDEN +0x1BE3, bit4 SHINDEN-KAI +0x1BE4, bit5 Stealth +0x1B78, bit6 Me-262 +0x1B79, bit7 CORSAIR +0x1B7A,
  bit8 AUTOGYRO +0x1B7B, bit9 UFO SILVER +0x1B7C, bit10 UFO GOLD +0x1B7D. Mask is recomputed on every call (live RAM read).
- The game's own award routine 0x120E10 writes exactly `0x81` to these bytes (e.g. 0x120E50 `sb 0x81, 0x1BE3`, 0x1210B8 `sb 0x81, 0x1B7D`),
  plus "new" bits in save+0x4117 (2 bits per plane), driven by pending bits in gp-0x561C set by mission checks
  (0x144034.., 0x14AEA8, 0x14CFCC test `byte & 0xF == 0` = "not yet awarded"). Award screen 0x121188 writes no aircraft-record fields.
- Values: owner card and older cards: all 8 bytes 0x00 -> mask 7 (matches run 18: 3 planes). Attract-demo RAM (`build\flightstate\r6900\ram.bin`): all 8 = 0x81.
- Mode limits: at 0x11C1D4, if gp-0x55F4==3 the mask is cut to `&7` (or `&0x7F8` when gp-0x66CC==6); 0x1166E0 drops AUTOGYRO (`&0xFEFF`) in one path.

### What to write
- Byte **0x81** to RAM **0x3840F8..0x3840FD** (6 bytes) and **0x384163, 0x384164**, after the card save is loaded (the load overwrites 0x382580..), any time before/while on the select screen. One-shot is enough; holding is harmless.
- Expected: all 11 selectable (except in the gp-0x55F4==3 mode). Writing 0x81 also stops the game re-awarding those planes later.

### GUESS / risk
- UFOs (9,10) and AUTOGYRO may need data or stage conditions; not checked. If a save happens, the unlock is written to the card: test on a card COPY.
- Zero +0x94/+0x98 in records 3-10 is GUESSED to be normal for earned planes (the award path does not set them).

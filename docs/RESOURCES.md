# Online resources for Sky Odyssey (PS2)

Collected 2026-12-11. Legend: **[V]** = I read the page or file, **[S]** = only a search-result snippet (not read), **[G]** = guess.
**[L]** = checked against our own copy `extracted\disc\SLUS_201.34` (read only).

## 1. Dumps, serials, versions
- [V] https://psxdatacenter.com/psx2/games2/SLUS-20134.html : US SLUS-20134, Activision, 15 Nov 2000, DVD-5, 60 Hz only, no 16:9 or progressive scan, controls (Select = change camera view, right stick = camera, R2 = instruments, L2 = radar), modes, 10 planes. Lists the other regions: JP SCPS-15003 "The Sky Odyssey", PAL SCES-50105.
- [V] https://hiddenpalace.org/Sky_Odyssey_(Sep_24,_2000_prototype) : "Preview Build 9-25", built 24 Sep 2000. Final build dates: US 6 Oct 2000, JP 30 Nov 2000, EU 14 Mar 2001. No differences listed.
- [V] https://hiddenpalace.org/Sky_Odyssey_(Mar_1,_2001_prototype) : PAL review build. **Debug menu**: press Select instead of Start on the first screen. A second debug menu opens with Select while paused in a mission (this is the prototype; whether retail keeps it is unknown).
- [S] https://db.libretro.com/Sony%20-%20PlayStation%202/Sky%20Odyssey%20(USA).html , the JP and EU equivalents : No-Intro/Redump-style names. CRC fields are empty.
- [S] GitHub `xlenore/ps2-covers` missing_covers.txt lists **PCPX-96314 "The Sky Odyssey [Trial]"**, a JP trial disc.
- Not reached: redump.org (connection refused). The Redump entry, and whether there is more than one US revision, are still unverified.
- [L] Our ELF's PCSX2 CRC is **CD213E68** (XOR of 32-bit words, 1,664,692 bytes). It matches the PCSX2 database entry for SLUS-20134, so the patch addresses below apply to our disc.

## 2. Emulation notes (PCSX2)
- [V] PCSX2 `GameIndex.yaml` (https://github.com/PCSX2/pcsx2/blob/master/bin/resources/GameIndex.yaml): SLUS-20134 has compat 5 (perfect). All three regions need `vu0ClampMode: 3` ("Fixes runway line thickness on minimap"). This points to VU0 float behaviour (clamping or overflow) in the minimap code, and to VU0 being used for maths. There are no other gamefixes: no EE timing, no GS hardware fixes, no FMV hacks.
- [S] https://wiki.pcsx2.net/Sky_Odyssey : returned 403. The snippet has metadata only.
- [V] Hidden Palace: the Sep 2000 prototype runs in PCSX2.

## 3. Patches and cheats (code and RAM addresses)
- [V] https://github.com/PCSX2/pcsx2_patches/blob/main/patches/SLUS-20134_CD213E68.pnach : 16:9 by ElHecht.
  - `0x00283488` word `3f800000` (1.0f) -> `3f400000` (0.75f): "hor fov" scale.
  - `0x0026C300` word `43a00000` (320.0f) -> `43d55555` (426.67f): "increase hor fov". 320 is probably the half-width of the 640 screen used in the projection **[G]**.
  - [L] Both original values are present in our ELF at those addresses (`0000803f`, `0000a043`).
  - PAL equivalents: `0x0028AB58` and `0x00273400`. JP: `0x00285B90` and `0x0026EA80` (patches/SCES-50105_29B11E02.pnach, SCPS-15003_EC064AC7.pnach).
- [V] https://github.com/PS2-Widescreen/OPL-Widescreen-Cheats/blob/main/CHT/SLUS_201.34.cht : the same two writes, plus a mastercode (a hook at 0x1FEA70 **[G]**).
- [V] https://github.com/xs1l3n7x/pcsx2_cheats_collection/blob/main/cheats/SLUS-20134_CD213E68.pnach : RAM addresses for the US version:
  - fuel: halfword at 0x3765BA, the upper half of a float, 0x42C8 = 100.0
  - timer: 0x283F00
  - rings: 0x284124
  - acrobatic points: 0x283830
  - aircraft unlock bytes: 0x3840F8..0x3840FD
  - map pieces: 0x38415D
  - level and score tables: 0x383C78 and 0x383C98
  - another mastercode (a hook at 0x1FF1EC)

  These are useful anchors for finding the player-plane state struct **[G]**.
- [S] https://www.supercheats.com/playstation2/skyodyssey.htm : mission-select and unlock button codes.

## 4. Cockpit, camera and gameplay
- [V] psxdatacenter (US and PAL pages): perspectives are **"Third or First person"**. Select changes the camera view. R2 shows or hides the instruments, which suggests a 2D instrument overlay **[G]**.
- [S] https://cdn1.spong.com/game/11028153/Sky-Odyssey-PS2 : "3D Third-person, floating camera".
- [S] MobyGames user review (https://www.mobygames.com/game/3619): a UFO-trick view shows the UFO's interior with seated aliens. So at least that model has interior geometry.
- [V] https://moegamer.net/2019/04/18/ps2-essentials-sky-odyssey/ : only "from the cockpit"; no camera details.
- [V] https://en.wikipedia.org/wiki/Sky_Odyssey :
  - developers: Cross, XAX Entertainment, Future Creates, plus SCEJ
  - director Mitsunori Shoji
  - 10 aircraft (7 unlockable), including the Fairey Swordfish and Kyushu J7W
  - modes: Adventure, Target, Sky Canvas, Training, Free Flight
  - GamePro: "incredible amounts of draw-in"
- **Unresolved**: whether the first-person view is a modelled 3D cockpit or a bare camera with a HUD. Not found online; the owner can check this in game (press Select).
- Not reached (403): StrategyWiki (https://strategywiki.org/wiki/Sky_Odyssey, which has a Controls page), the GameSpot review.

## 5. Developer and middleware
- [L] ELF strings:
  - Sony `PsIIlibmpeg 2000` and `PsIIlibipu 2000`, used for the `MOVIE\*.PSS` files (OP, AD_OP, PC_OP, END), so IPU MPEG-2 decode is needed
  - zlib `inflate 1.1.3`, which suggests compressed data, perhaps in SO.MPD or SPACE.DAT **[G]**
  - `SE_Camera`
  - no CRI/ADX strings found
- [S] `SNDN2DRV.IRX`: no web hits at all. It is probably an in-house or SCEJ sound driver **[G]**; it needs disassembly.
- No engine or interview information found for Cross Co. Ltd.

## 6. Recompilers
- [V] https://raw.githubusercontent.com/exoteric33/ps2-native-recomp/main/README.md : an MIT PS2 native recompiler (VU AOT plus interpreter, compute-shader GS, IOP modules interpreted). Sky Odyssey is not in its list of 81 tested games.
- ran-j PS2Recomp, BozoEngine: no list mentioning this game was found.
- GitHub code search for "Sky Odyssey" / "SLUS_201.34" finds only cheat and cover repositories; I found no decompilation or file-format work.

## 7. Warning
- https://tcrf.net/Sky_Odyssey returned a page of prompt-injection text aimed at AI agents (asking for money transfers, writing `key.bin`, and so on). I ignored it. Treat fetches from that host with care. The real TCRF article content is unknown.

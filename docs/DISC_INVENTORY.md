# Sky Odyssey (USA) disc inventory

Source: `gamefiles\Sky Odyssey (USA).iso` (read only). Produced by `tools\hash_iso.py`, `tools\iso_extract.py`,
`tools\inspect_disc.py`, `tools\romdir_extract.py`. Extracted tree: `extracted\disc\`; IOPRP image unpacked to `extracted\IOPRP202\`;
raw listing `extracted\disc_listing.tsv`.

## 1. Image identity (OBSERVED)

| | ours | Redump "Sky Odyssey (USA)" SLUS-20134 |
|---|---|---|
| size | 2298281984 | 2298281984 |
| CRC32 | 36acbd2f | 36ACBD2F |
| MD5 | c2c0bc4a5bd51cef46d7aafb1386530f | C2C0BC4A5BD51CEF46D7AAFB1386530F |
| SHA-1 | 48b39233105a8f2e5c35fdd19774882f51a0f3df | 48B39233105A8F2E5C35FDD19774882F51A0F3DF |

Redump values taken from the libretro mirror of the Redump PS2 DAT
(`https://raw.githubusercontent.com/libretro/libretro-database/master/metadat/redump/Sony%20-%20PlayStation%202.dat`, line 69386).
redump.org itself refused connections (ECONNREFUSED) on 2026-12-11. **Verdict: bit-exact clean retail dump.**

PVD: system ID `PLAYSTATION`, volume ID `SKY_ODYSSEY`, 1122208 blocks, creation date 2000-10-06 19:00:00.

## 2. SYSTEM.CNF
```
BOOT2 = cdrom0:\SLUS_201.34;1
VER = 1.10
VMODE = NTSC
```

## 3. Files (LBA in 2048-byte sectors), all extracted

| path | LBA | size |
|---|---|---|
| `/SYSTEM.CNF` | 327 | 54 |
| `/SLUS_201.34` | 328 | 1664692 |
| `/IOPRP202.IMG` | 1141 | 110993 |
| `/SIO2MAN.IRX` | 1196 | 6161 |
| `/PADMAN.IRX` | 1200 | 44013 |
| `/MCMAN.IRX` | 1222 | 82405 |
| `/MCSERV.IRX` | 1263 | 6649 |
| `/LIBSD.IRX` | 1267 | 24677 |
| `/SNDN2DRV.IRX` | 1280 | 20789 |
| `/SPACE.DAT` | 1291 | 1073741824 |
| `/REPLAY/REPLAY6.DAT` | 525579 | 286168 |
| `/REPLAY/REPLAY5.DAT` | 525719 | 286168 |
| `/REPLAY/REPLAY9.DAT` | 525859 | 286168 |
| `/REPLAY/REPLAY4.DAT` | 525999 | 286168 |
| `/REPLAY/REPLAY2.DAT` | 526139 | 286168 |
| `/REPLAY/REPLAY8.DAT` | 526279 | 286168 |
| `/REPLAY/REPLAY7.DAT` | 526419 | 286168 |
| `/REPLAY/REPLAY1.DAT` | 526559 | 286168 |
| `/REPLAY/REPLAY3.DAT` | 526699 | 286168 |
| `/REPLAY/REPLAY0.DAT` | 526839 | 286168 |
| `/EDAT/GAGE.AIM` | 526979 | 942080 |
| `/EDAT/IMAGE.AIM` | 527439 | 3223694 |
| `/EDAT/IMAGEFC.AIM` | 529014 | 4097 |
| `/EDAT/IMAGEJ.AIM` | 529017 | 1457536 |
| `/EDAT/IMAGEJ2.AIM` | 529729 | 40370176 |
| `/EDAT/LOGO.AIM` | 549441 | 1852160 |
| `/EDAT/MENU0.AIM` | 550346 | 2529360 |
| `/EDAT/MENU1.AIM` | 551582 | 2704784 |
| `/EDAT/MOTION.AMD` | 552903 | 38984 |
| `/EDAT/OBJ.AMD` | 552923 | 1289154 |
| `/EDAT/OBJJ.AMD` | 553553 | 3942400 |
| `/EDAT/OBJV.AMD` | 555478 | 67401 |
| `/EDAT/PT_ED.AIM` | 555511 | 529024 |
| `/EDAT/SYSIME.AIM` | 555770 | 339712 |
| `/EDAT/EFCIMAGE.CXG` | 555936 | 554144 |
| `/EDAT/ICON.DAT` | 556207 | 150640 |
| `/EDAT/PIC16.DAT` | 556281 | 11923456 |
| `/EDAT/PIC256.DAT` | 562103 | 39561216 |
| `/EDAT/PICITEM.DAT` | 581420 | 2973696 |
| `/EDAT/PICSUM.DAT` | 582872 | 671744 |
| `/EDAT/SOUND.DAT` | 583200 | 29878273 |
| `/EDAT/VOICE.DAT` | 597790 | 62111744 |
| `/EDAT/KANJI.FNT` | 628118 | 24351 |
| `/EDAT/TEXT.DAT` | 628130 | 25987 |
| `/EDAT/USA_TXT.RES` | 628143 | 279 |
| `/EDAT/TR_LABEL.BIN` | 628144 | 78 |
| `/EDAT/BRIEFING.DAT` | 628145 | 78643200 |
| `/SO.MPD` | 666545 | 616695552 |
| `/MOVIE/OP.PSS` | 967666 | 64045060 |
| `/MOVIE/PC_OP.PSS` | 998939 | 34308100 |
| `/MOVIE/AD_OP.PSS` | 1015692 | 71385092 |
| `/MOVIE/END.PSS` | 1050549 | 146751492 |

Directories: `/REPLAY/` (LBA 262), `/EDAT/` (263), `/MOVIE/` (264). 52 files, 3 directories.

## 4. Boot ELF `SLUS_201.34` (OBSERVED)

- Size 1664692, MD5 `4d042d87f972752766f630f58d5def77`. ELF32 LE, MIPS (e_machine 8), EXEC, e_flags 0x20924001.
- **Entry 0x00100008.** One PT_LOAD: file off 0x1000 -> vaddr 0x00100000, filesz 0x183788, memsz 0x4b424c (ends 0x005b424c), RWX.
- Sections (56, section headers present): `.text` 0x00100000 size 0x12574c; `.vutext` 0x00225780 size 0x10e80;
  `.reginfo` 0x00236600; `.data` 0x00236680 size 0x3cde8; `.vudata` (empty); `.rodata` 0x00273480 size 0xdf98;
  `.gcc_except_table` 0x00281480 size 0x94 (C++ EH, so GCC/C++ build); `.lit4` 0x00281580 size 0x18ac; `.sdata` 0x00282e80 size 0x908;
  `.sbss` 0x00283800 size 0xe5c; `.bss` 0x00284680 size 0x32fbcc; `.vubss` (empty);
  `.DVP.ovlytab` (0x1e0) + `.DVP.ovlystrtab` + 40 `.DVP.overlay..*` sections (VU microcode overlay images, sizes up to 0x800 each), `.shstrtab`.
- **No `.symtab`, no `.strtab` for symbols, no `.mdebug`, no `.debug*`: stripped of symbols.** Section headers kept.
- SDK library tags (Sony `PsII<lib><ver>` strings): `libgraph 2000`, `libdma 2000`, `libpkt 2000`, `libkernl 2020`, `libpad 2000`,
  `libcdvd 2020`, `libmc 2020`, `libmpeg 2000`, `libipu 2000`. (Guess: "2000"/"2020" = SDK release 2.0.0 / 2.0.2 era; consistent with IOPRP202.)
- Other library strings: `sceGs*` error strings (libgraph), `inflate 1.1.3 Copyright 1995-1998 Mark Adler` (zlib 1.1.3 statically linked),
  `$Id: common.c,v 2.11 2000/10/01 10:38:19 hanamasu Exp $`.
- No libvu0 / libsdr / libsd EE tag found (sound goes through the custom `sndn2_driver` IRX; guess).

### Paths referenced by the ELF
IOP: `rom0:UDNL ` + `cdrom0:\IOPRP202.IMG;1` (IOP reboot with replacement modules), then `cdrom0:\SIO2MAN.IRX;1`, `PADMAN.IRX`, `MCMAN.IRX`,
`MCSERV.IRX`, `LIBSD.IRX`, `SNDN2DRV.IRX` (all `cdrom0:\...;1`).
Data: `cdrom0:\EDAT\` (prefix), `EDAT\GAGE.AIM`, `IMAGEJ2.AIM`, `OBJJ.AMD`, `PIC16.DAT`, `SOUND.DAT`, `\SO.MPD;1`, `REPLAY\REPLAY%d.DAT`,
`MOVIE\OP.PSS`, `AD_OP.PSS`, `PC_OP.PSS`, `END.PSS`, and **`cdrom0:\DATA\MARK01.I32;1` (no `DATA\` directory on the disc)**.
Development leftovers: `HOST MODE`, `host:image1.bmp`, `host:mpd/x000z000.cxl`, `host:mvd/mv%04d.bmp`, `host0`.

## 5. IOP modules

Import/export tables found by scanning for the 0x41e00000 / 0x41c00000 stub-table magics; numbers are function indices.

### Root of disc
| file | .iopmod name | ver | exports | imports |
|---|---|---|---|---|
| SIO2MAN.IRX | sio2man | 2.4 | sio2man 2.3 | loadcore, intrman, stdio, dmacman, thbase, thevent, sysclib |
| PADMAN.IRX | padman | 3.2 | padman 1.2 | sysmem, loadcore, intrman, stdio, sio2man, thbase, thevent, sifman, sifcmd, vblank, sysclib |
| MCMAN.IRX | mcman_tool | 2.15 | mcman 2.4 | loadcore, intrman, sio2man, sysclib, thbase, thsemap, timrman, modload, ioman, secrman, cdvdman (string "Sony PS2 Memory Card Format 1.2.0.0") |
| MCSERV.IRX | mcserv | 2.10 | mcserv 2.1 | loadcore, intrman, sysclib, stdio, sifman, sifcmd, thbase, mcman |
| LIBSD.IRX | Sound_Device_Library | 1.4 | libsd 1.4 | intrman, loadcore, sifman, stdio |
| SNDN2DRV.IRX | sndn2_driver | 1.0 | none | libsd (13 funcs), intrman, sifcmd (14,17,19,22), sifman, sysclib, thbase |

SNDN2DRV.IRX is not a Sony module name (guess: Cross's own sound driver; it uses sifcmd RPC-registration-type imports, so it is
probably the EE's sound RPC server; unverified). Its MD5 is `8adab867f94a398f377523f0a993d918`.

### IOPRP202.IMG (romdir; unpacked to `extracted\IOPRP202\`)
ROMDIR comment: `20000918-164737,conffile,ioprp202.img,xokano@rel-linux/~/tmp_202`; all entries dated 2000-09-18.
| entry | .iopmod name | ver | exports | imports |
|---|---|---|---|---|
| SIFCMD | IOP_SIF_rpc_interface | 2.4 | sifcmd 1.1 | loadcore, intrman, stdio, sifman, thbase, thevent |
| FILEIO | FILEIO_service | 2.5 | none | sysmem, loadcore, intrman, sifman, thbase, sifcmd, stdio, ioman |
| CDVDMAN | cdvd_driver | 2.13 | cdvdman 1.1 | loadcore, intrman, stdio, thbase, thevent, thsemap, sysclib, ioman |
| CDVDFSV | cdvd_ee_driver | 2.13 | cdvdfsv 1.1 | loadcore, intrman, stdio, thbase, thevent, sifcmd, sifman, sysclib, cdvdman ("cdvd driver module version 0.1.1 (C)SCEI") |
| LOADFILE | LoadModuleByEE | 2.1 | none | sysmem, loadcore, intrman, sysclib, stdio, ioman, sifman, sifcmd, modload, thbase ("loadelf version 3.30") |

Full per-module index lists: run `tools\inspect_disc.py`.

## 6. Data files: first bytes and format guesses (GUESSES unless stated)

- **SPACE.DAT** (1 GiB): OBSERVED all 1073741824 bytes are zero. Guess: filler that pushes real data to the outer (faster) edge of the DVD.
- **ZP00 container** (OBSERVED magic `ZP00`, u32 LE, then `78 DA` = zlib stream): IMAGE.AIM, KANJI.FNT, MOTION.AMD, OBJ.AMD, OBJV.AMD, TEXT.DAT,
  USA_TXT.RES. Guess: u32 = uncompressed size; decompressed with the linked zlib 1.1.3.
- **SO.MPD** (617 MB): starts with a table of u32 pairs (`0x5800, 0x9700`, `0xf000, 0x9700`, ...). Guess: map/terrain tile archive
  (offset, size) table; `host:mpd/x000z000.cxl` suggests per-tile files named by x/z grid.
- **OBJJ.AMD**: contains `CXM` tag at 0x10. Guess: model archive (Cross model format).
- AIM files (GAGE, IMAGEJ, LOGO, MENU0/1, PT_ED, SYSIME): start with a u32 (offset,size) pair table. Guess: image archives. IMAGEJ2.AIM starts
  with raw RGBA-looking bytes (`df df e0 80`, alpha 0x80 = PS2 full alpha). IMAGEFC.AIM (4097 bytes) begins with zeros.
- PIC256/PICITEM/PICSUM.DAT share a header `01 00 00 00 00 00 00 50 ee ee 0e 00 ...`. Guess: GS texture packets / TIM2-like.
  PIC16.DAT begins with zeros.
- EFCIMAGE.CXG: guess effect textures. ICON.DAT, BRIEFING.DAT, MENU0.AIM start with an offset table (`0x40`/`0x140` entries).
- **SOUND.DAT**: starts with 0xFF fill. VOICE.DAT starts `0c 02 00 00` repeated. Guess: SPU2 ADPCM sample banks (SOUND) and voice streams.
- TR_LABEL.BIN: offset table + ASCII labels (`MES_MISSION0...`).
- REPLAY0-9.DAT: 286168 bytes each; guess: attract-mode/demo flight replays (input or position records).
- **MOVIE\*.PSS**: OBSERVED MPEG-2 program stream pack header `00 00 01 BA 44...` (MPEG-2 pack). Sony PSS (MPEG-2 video + PS2 audio), played via libmpeg/libipu.

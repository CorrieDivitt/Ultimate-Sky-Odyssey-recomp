# Sky Odyssey prototypes: symbol check (2026-12-12)

Question: does any prototype on Hidden Palace ship an unstripped ELF? **Answer for the Sep 2000 build: no.** I could not get the Mar 2001 build.
Tool used: `tools\elfsyms.py` (`python -I tools\elfsyms.py <elf>`). It only reads the file.

## 1. Sep 24, 2000 prototype ("Preview Build 9-25", NTSC-U)
- Page: https://hiddenpalace.org/Sky_Odyssey_(Sep_24,_2000_prototype)
- The Hidden Palace file link returned **HTTP 404**. The MediaWiki API still lists it at 364,265,390 bytes, SHA-1 `d4a3182e5e210eb2e86d776a6f4c66099cb7dad2`.
- Downloaded instead from the page's external mirror. That copy is 364,265,390 bytes and its **SHA-1 matches** the Hidden Palace one.
- Local files: `extracted\proto\sep2000\sep2000.7z`, plus `PS2 - Sky Odyssey Preview Build 9-25.bin` (1,225,293,824 bytes, MODE1/2048 ISO) and `.cue`.
  The ELF and the IRX modules are in `extracted\proto\sep2000\disc\`.
- SYSTEM.CNF: `BOOT2 = cdrom0:\SLUS_201.34;1`, `VER = 0.5`, `VMODE = NTSC`.
- Executables on the disc: `SLUS_201.34` (1,712,764 bytes, dated 2000-09-24 06:34), `IOPRP202.IMG`, and the IRXs LIBSD, MCMAN, MCSERV, PADMAN, SIO2MAN, SNDN2DRV.

### Symbols
- `SLUS_201.34` has 56 section headers: .text, .vutext, .reginfo, .data, .rodata, .gcc_except_table, .lit4, .sdata, .sbss, .bss, the DVP overlays and .shstrtab.
  It has **no .symtab, no .strtab, no .mdebug and no .debug_\***. The ELF is **stripped**, with the same section layout as retail.
- Each IRX has a `.symtab` with just 1 symbol (the null entry) and no functions, so they are stripped too.
- **Partial substitute:** the proto keeps `assert()` strings that retail removed (`assertion "%s" failed: file "%s", line %d`).
  It holds 44 source-file names, for example `fl_main.c fl_grp.c fl_grp2-4.c fl_sea.c windy.c heap.c event.c training.c skysub.c dm_menu.c dm_obj.c cs_sys.c cs_unpress.c gousei.c warifu/warifu.c fl_pcsub.c fl_osub.c fl_efcon.c fl_ev_10/40/50.c`,
  plus one build path. Retail has 0 such names.

### How close it is to retail (`extracted\disc\SLUS_201.34`)
| | Sep 2000 proto | Retail 1.10 |
|---|---|---|
| file size | 1,712,764 | 1,664,692 |
| entry | 0x00100008 | 0x00100008 |
| e_flags | 0x20924001 | 0x20924001 |
| filesz / memsz | 0x18f360 / 0x49d84c | 0x183788 / 0x4b424c |
| .text | 0x12a4c4 | 0x12574c |
| .rodata | 0x12298 | 0xdf98 |
| .sdata | 0x1de0 | 0x908 |
| `$Id: common.c` | v2.10 2000/09/19 | v2.11 2000/10/01 |

The two builds are close: same entry, same toolchain flags and section set, and the same debug-menu strings. But the addresses differ (.text is about 19 KB larger in the proto), so proto addresses do NOT map directly onto retail. I found no SDK version strings in either ELF.

## 2. Mar 1, 2001 prototype (PAL review build)
- Page: https://hiddenpalace.org/Sky_Odyssey_(Mar_1,_2001_prototype). The API lists the file at 1,067,958,604 bytes, SHA-1 `76e5b31eec1165b02c0611fe6b3ad56ad94b671f`.
- The file link returned **HTTP 404**.
  The page links no external mirror, and searching archive.org found none. **I did not download it, so it is unchecked.**

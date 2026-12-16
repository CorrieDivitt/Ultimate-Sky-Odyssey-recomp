# VU microcode in SLUS_201.34: VU0 vs VU1

Source: `extracted/disc/SLUS_201.34` (read only). Tools: `tools/vu_overlays.py` (section/ovlytab parse + DMA/VIF walk of
`.vutext`), `tools/vutext_refs.py` (EE lui+addiu references into `.vutext`). Recompiled EE code: `build/f1/gen/`.

## How the microcode is stored (OBSERVED)
- `.vutext` = EE 0x225780..0x236600 (0x10e80 bytes). It is not raw code: it is a set of ready-made DMA source chains
  (DMAtag + VIFcodes + MPG blocks). The 40 `.DVP.overlay..*` sections are the MPG payloads inside those chains, each at most
  256 instructions (one MPG). `.DVP.ovlytab` (12-byte entries: name, EE address of payload, VU byte address) confirms this.
- They group into 11 programs ("groups" below); each group is one chain starting with a DMAtag.
- DMA channel handles: `func_0x1f79f0(n)` returns table[n] at 0x26fb40 = {0x10008000 (ch0 VIF0), 0x10009000 (ch1 VIF1), ...}.
  At 0x1b80f0..0x1b8104 the game stores GetChan(0) at gp-0x514c and GetChan(1) at gp-0x5174 (`bozo_013.cpp:7967-7974`).
- Every direct uploader does: load channel from gp global, `CHCR |= 0x40` (TTE), `func_0x1f7d40(chan, chain)` (DMA send).

## Table
| Grp | Overlay idx (ELF sec) | Chain head (EE) | VU byte range | Instr | Unit | Evidence | Uploaded from (EE pc) |
|---|---|---|---|---|---|---|---|
| 1 | 0-7 (15-22) | 0x225780 | 0x0000-0x3ef0 | 2014 | VU1 | ch1 global gp-0x5174; VIF BASE 0xd0 + MSCAL 0x439 (0x21c8) after MPGs; size > 4 KB | 0x1d9c84 |
| 2 | 8-15 (23-30) | 0x2296f0 | 0x0000-0x3fc0 | 2040 | VU1 | ch1; BASE + MSCAL 0x3e5 (0x1f28); > 4 KB | 0x19e8ac |
| 3 | 16-17 (31-32) | 0x22d730 | 0x0000-0x0ed0 | 474 | **VU0** | ch0 global gp-0x514c; fits 4 KB; E-bit layout matches vcallms targets | 0x1cbfd4 |
| 4 | 18-25 (33-40) | 0x22e630 | 0x0000-0x3d98 | 1971 | VU1 | ch1; BASE + MSCAL 0x20 (0x100); > 4 KB | 0x1b8a5c |
| 5 | 26-28 (41-43) | 0x232440 | 0x0000-0x1270 | 590 | VU1 | ch1; BASE + MSCAL 0x20; > 4 KB | 0x1b8aec |
| 6 | 29 (44) | 0x233700 (call tag) | 0x3fe0-0x4000 | 4 | VU1 | VU address 0x3fe0 is outside VU0's 4 KB micro memory | 0x1e61dc, 0x1e695c, 0x1e718c (via packet API 0x1f9978) |
| 7 | 30-31 (45-46) | 0x233800 (ret) | 0x0000-0x0878 | 271 | VU1 (inferred) | subroutine of chain 0x233700 (call addr patched by 0x1e6098 from table filled at 0x1e6048); same chain carries the 0x3fe0 MPG | table 0x1e6048 |
| 8 | 32-33 (47-48) | 0x234100 (ret) | 0x0000-0x0878 | 271 | VU1 (inferred) | as 7; differs from 7 in 9 instr | 0x1e6048 |
| 9 | 34-35 (49-50) | 0x234a00 (ret) | 0x0000-0x0890 | 274 | VU1 (inferred) | as 7 | 0x1e6048 |
| 10 | 36-37 (51-52) | 0x235300 (ret) | 0x0000-0x0890 | 274 | VU1 (inferred) | as 7; differs from 9 in 4 instr | 0x1e6048 |
| 11 | 38-39 (53-54) | 0x235d00 (ret; entered via next tags 0x235c00/0x235c80 that UNPACK 2 qw first) | 0x0000-0x0878 | 271 | VU1 (inferred) | as 7; differs from 7 in 18 instr | 0x1e6048 |

Totals: VU0 = 2 overlays / 474 instr. VU1 = 38 overlays / 7980 instr (6619 proven by channel or address, 1361 inferred).

Extra evidence for groups 6-11 (OBSERVED, `bozo_016.cpp:11384-11420`): the same packet builder (0x1e61xx) emits STCYCL 0x0404
and MSCAL 0x15a / 0x2ad; 0x2ad*8 = 0x1568 is above VU0's 0x1000, so that packet targets VU1. The DMA channel of the packet
send was NOT traced (budget).

## VU0 program (group 3) vs the 18 vcallms targets (bytes)
E-bit (end) instructions at 0x150 0x248 0x328 0x450 0x5a0 0x5b8 0x5e8 0x798 0x820 0x9c0 0xa00 0xa30 0xa50 0xa70 0xa90 0xc38
0xc48 0xc58 0xca0 0xeb0 0xec0. Targets right after an E-bit + delay slot: 0x160 0x338 0x460 0x5c8 0x9d0 0xa10 0xa40 0xa60 0xa80
0xaa0 0xc68 0xcb0; 0x0 is the start; 0x180 0x728 0x7b0 0x990 are inside programs (second entry points). **0xed0 is one past the
last uploaded instruction** (upload ends at 0xec8).

## SDK-sample check (GUESS)
No ASCII in `.vutext`. Groups 7-11 are five near-identical ~272-instr variants (likely one source assembled with different
switches); 1, 2 and 4 are ~2000-instr monoliths with resident code up to 0x3fxx. Nothing here identifies Sony sample code;
not compared against actual SDK sample binaries.

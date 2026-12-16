# Who builds the GIF packets in flight: VU1 (PATH1) vs EE (PATH2/PATH3)

Question: are the 3D world's GIF packets made by VU1 microcode (XGKICK) or by the EE?
Hypothesis tested: "The 3D world's GIF packets are produced by VU1 programs via XGKICK." **Verdict: confirmed (static), with one caveat below.**

Tools (own code, read only on the ELF): `tools\vu_disasm.py` (VU micro disassembler, listings `build\gifsrc\vu_groupNN.txt`,
summary `build\gifsrc\vu_summary.txt`), `tools\gif_tag_scan.py` (GIF tag words in files), `tools\ee_gif_refs.py`
(EE code forming 0x1000A0xx / 0x100030xx / VIF DIRECT codes; output `build\gifsrc\ee_gif_refs.txt`, has false positives
for "DIRECT": lui/ori pairs like 0x50ab4000 are float constants).

```powershell
python -I "F:\Sky Odyssey\tools\vu_disasm.py" "F:\Sky Odyssey\extracted\disc\SLUS_201.34" "F:\Sky Odyssey\build\gifsrc"
python -I "F:\Sky Odyssey\tools\gif_tag_scan.py" "F:\Sky Odyssey\extracted\disc\SLUS_201.34"
python -I "F:\Sky Odyssey\tools\ee_gif_refs.py" "F:\Sky Odyssey\extracted\disc\SLUS_201.34"
```

## VU groups (OBSERVED counts from `vu_summary.txt`; group numbers as in `VU_OVERLAYS.md`)
| grp | instr | XGKICK (VU addr) | DIV | FTOI4 | CLIP | what it seems to do |
|---|---|---|---|---|---|---|
| 1 | 2014 | 2 (0x1b68 vi6, 0x21d8 vi2) | 40 | 35 | 71 | 3D: transform 4 or 3 verts, DIV Q=1/w, ST*Q, RGBA*255 FTOI0, XYZ FTOI4, fog in w. **Emits the exact flight packet** (below) |
| 2 | 2040 | 2 (0x2050, 0x2cf8) | 43 | 42 | 41 | 3D transform+kick, different output layout (GUESS: other models/mode) |
| 3 (VU0) | 474 | 0 | 2 | 1 | 15 | VU0 micro subroutines (vcallms); no kick (VU0 cannot XGKICK) |
| 4 | 1971 | 2 (0x2280, 0x3998) | 53 | 50 | 15 | 3D transform+kick, other layout (GUESS: other mode) |
| 5 | 590 | 2 (0x0120, 0x0e70) | 11 | 8 | 15 | 3D transform+kick, small |
| 6 | 4 | 1 (0x3fe0 vi6) | 0 | 0 | 0 | bare "kick what the EE put in VU mem" stub (EE-built packet sent via PATH1) |
| 7-11 | 271-274 | 1 each (0x860/0x878 vi6) | 0 | 0 | 0 | no perspective; ITOF0/FTOI0, 32-qw writes per loop (GUESS: 2D or generated data) |

## Group 1 = the flight 3D packet (OBSERVED)
- Quad path `build\gifsrc\vu_group01.txt` 0x04b8-0x06e0: SQ 0/1/2(vi4) = tag (from input 1(vi1)) + TEX0 + CLAMP (from face data 13,14(vi3));
  then per vertex 3 qw at 3/4/-10, 6/7/-7, 9/10/-4, 12/13/-1 = ST*Q, RGBA (FTOI0 of colour*255), XYZF (FTOI4, F from MINIi of z*vf13);
  `IADDIU vi4,vi4,0xf` (15 qw); last tag gets `ISW.x vi5(=0x8001), -15(vi4)` (EOP). Triangle path uses 12 qw (`ISW.x ... -12(vi4)`).
  This is exactly the dump's `PRE PRIM=0x7d (TEX0,CLAMP,[ST,RGBAQ,XYZF2]x4)` (15 qw) and `PRIM=0x7b ... x3` (12 qw).
- Kick: MSCAL 0x439 -> 0x21c8 `IADDIU vi2,0` ... 0x21d8 `XGKICK vi2`, then vi2 toggles 0 / 0x200 (double-buffered output). 9 branches go to 0x21d8.
- The GIF tag templates are EE data: 0x26e630 (NLOOP1 PRE PRIM 0x7b NREG 11 regs TEX0,CLAMP,(ST,RGBAQ,XYZF2)x3)
  and 0x26e6c0 (PRIM 0x7d NREG 14). Found only in the ELF (3+3 hits), not in SO.MPD/SPACE.DAT.
- EE draw functions 0x1da518, 0x1da888, 0x1dac40, 0x1daed8, 0x1db198, 0x1db618, 0x1db8d8 (`bozo_015.cpp` ~15460-17050) each copy one template
  set (0x26e5d0..0x26e6f0, stride 0x30) into a VIF1 packet with STCYCL 0x0404, UNPACK V4-32 (0x6c04 8000, FLG/TOPS), MSCAL 0x469/0x23c/0x1ba/0x4cf
  (VU addr 0x2348, 0x11e0, 0xdd0, 0x2678): all are group-1 entry points (each starts with `XTOP vi1`). Group 1 is uploaded by 0x1d9c70 (chain 0x225780),
  called from main 0x100000 at 0x10012c and 0x100194.
- INFERRED: the EE supplies per-face data (positions, ST, colour, TEX0/CLAMP per face) and matrices; VU1 does transform, perspective divide and
  packet writing; the GS receives world triangles through **PATH1**.

## EE paths found (OBSERVED)
- GIF DMA ch2 handle stored at gp-0x5178 by 0x1b8110 is **never loaded** (no gp-relative read in `build\f1\gen`).
- Direct D2 register writes (0x1000A000 CHCR / A010 MADR / A020 QWC, plus GIF_MODE 0x10003010): ~20 sites incl. 0x1104c0-0x113fe4, 0x129bf0,
  0x12ed4c, 0x12f328, 0x19c570, 0x1b6394-0x1b6c20, 0x1b82b0-0x1b8960, 0x1d87a0, 0x1d9bec, 0x1e8064/0x1e8198, 0x1f61a4-0x1f63e8 (GS lib), 0x1f76f4-0x1f77c0 (DMA lib).
- 0x1d9bc8 = "send a0/a1 qwc on PATH3, CHCR 0x101". Called at 0x1da338 inside the per-chunk loop 0x1da1xx just before 0x1da4b0 dispatches the
  VU1 draw functions. INFERRED (GUESS on content): these PATH3 blocks are the per-chunk texture uploads (dump: TBP 0x1a40 reloaded between draws).
- VIF DIRECT: real candidates 0x1f6714 (0x50000006, GS-lib area) and 0x14b8ac (0x50000000 |...); most "DIRECT" hits are float constants. Not traced.
- No EE code builds 0x7d/0x7b tag words from immediates; the only source is the .data templates above.

## Per kind (flight)
- World terrain/objects (k1-k4, k6-k10): **VU1 group 1, PATH1** (OBSERVED layout match + EE call chain; that group 1 is resident in flight is INFERRED).
- Sky/cloud layer (k5, Z const 320): same 15-qw TEX0 quad layout -> GUESS group 1 too (Z override not located).
- Textures: GUESS EE PATH3 (0x1d9bc8 in the draw loop).
- HUD (2D sprites/fans, FST): **not determined**. Candidates: EE PATH3 senders, or group 6 kick stub / groups 7-11.
- Effects: not determined.

## Caveat
Groups 2, 4, 5 also transform+kick 3D. Which group is resident during flight was not proven by a run; the evidence for group 1 is that it alone
writes the 15-qw TEX0+CLAMP quad that fills the flight dump.

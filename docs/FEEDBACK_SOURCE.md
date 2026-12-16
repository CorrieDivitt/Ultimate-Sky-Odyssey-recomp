# Frame-buffer feedback effect: who builds it and what gates it (static, 2026-12-12)

Question: which EE code emits the full-screen TRIFAN feedback blend (PRIM 0x15D, ALPHA 0x44, vertex alpha 0 centre / 0x70 edges,
TEX0 0x2281288C0 / 0x228128000), and what gates it. Static only (no runs). Sources: recompiled C in `build\f1\gen\bozo_000.cpp`,
`bozo_003.cpp` (BozoEngine output of our ELF), cross-checked against raw ELF words with `build\feedback_static\rawcheck.py`.
gp = 0x289570 (OBSERVED: `bozo_000.cpp` l.27-37, 0x290000 + -0x6a90).

## Emitter (OBSERVED)
- **0x1293c0** = the fan builder. GIF tag hi word `lui 0xe0ae / ori 0xc000` (0x1293dc): PRE=1, **PRIM=0x15D**, NREG=14, REGS
  0x53535353531531 (RGBAQ,UV,XYZ2, RGBAQ,UV,XYZ2, then UV,XYZ2 x4) via 0x1b85b8. One fan: centre + 5 rim vertices (= 4 triangles; GUESS this is
  the dump's "4 prims"). Args: a0 = rim alpha, a1 = centre alpha (centre RGBA 0x80,0x80,0x80,a1). Centre XY (0x8000,0x8000), UV (320,112);
  rim XY 0x6bf0..0x9400 / 0x7900..0x8700, UV 0.5..639.5 / 0.5..223.5: a ~1:1 copy of a 640x224 buffer, rim X starts 1 px left (GUESS: smear).
- **0x1295b8** = the observed variant. Picks TEX0 by frame parity `[gp-0x5200]=0x284370 & 1`: 0 -> 0x2_2812_8000 (TBP 0), 1 -> 0x2_2812_88C0
  (ori 0x88c0 at 0x129618). Writes TEX0_1, CLAMP_1=0, **ALPHA_1 (0x42)=0x44** (0x129638/0x12963c), TEXA (0x3b)=0; then
  `a0=0x70, a1=0` and `jal 0x1293c0` at 0x129678. Exactly the dumped prim (rim 0x70, centre 0).
- **0x129698** = a second variant, same TEX0/ALPHA, alpha from a ramp `I=[gp-0x5bc4]=0x2839AC`: if `[0x376630] > 0` or `[gp-0x52c8]=0x2842A8 != 0`
  then I += 16 (cap 240), else I -= 4 (at <0: I=0, no draw). Calls 0x1293c0 with rim I>>1, centre I>>3 (0x1297a4-0x1297ac). Centre is never 0
  while drawn with rim 0x70, so **this is not the dumped prim**. GUESS: G-force grey-out/blur (ELF has debug flag string "G Force Cut", 0x17a6c8).
- 0x1297e0 and 0x129a40 also build the same TEX0 pair + ALPHA 0x44 but have **no jal callers and no pointer words** in the ELF (GUESS: dead or
  computed-address calls; not checked further).

## Gate (OBSERVED, main frame function 0x1000c0, ELF 0x100298-0x100310)
```
if [0x28400C] (gp-0x5564) != 0 : skip both
elif [0x283F80] (gp-0x55f0) != 0 : jal 0x1295b8            <- the observed effect
elif [0x283FBC] (gp-0x55b4) != 0 : skip
elif [0x283FF8] (gp-0x5578) < 2  : jal 0x129698; then 0x1d21f8 (if [0x382580+0x68]<2), 0x1d5248, 0x129080
```
So the observed effect runs **every field while 0x283F80 != 0**, and in those fields 0x129698, 0x1d21f8 and 0x1d5248 are skipped
(what 0x1d21f8/0x1d5248 draw: NOT checked).

## What 0x283F80 is (writers OBSERVED, meaning GUESS)
- Values 0/1/2. Read by ~35 functions (0x1000c0, 0x101020, 0x1332e0, 0x12c6d0, 0x1499f8, 0x14d610, 0x150e90, ...): a global mode flag.
- Non-zero writers: 0x101020 after L_101378 (=2 when input word s1 & 0x2000000, inside a pad-polling loop; cleared after L_1015b8 when ==2);
  0x10c380 at L_10c638 (=1, after 0x10cb80(3), 0x131790); 0x119830 after L_11989c (= [obj+0xc], menu task, pad 0x2843a0 bits 0x10/0x40);
  0x133e88 at L_133f28 (=1 if [0x2843a0]&0x100, =0 if &0x800). Zero writers: ~12 more sites (list via grep `0xffffaa10u` in `build\f1\gen`).
- GUESS (medium): 0x2843a0 is the pad edge-press word (0x800 START, 0x100 SELECT), and 0x283F80 is a **pause / frozen-frame menu state**:
  world update and part of the draw stop, and the fan keeps re-showing the previous frame with smeared edges. NOT proven; the attract-demo
  field 6900 having this effect argues it may also be a demo/replay or transition state.

## Confidence
- Emitter, constants, parity select, gate branch order: high (raw ELF matches the recompiled C).
- Meaning of 0x283F80 and of the 0x129698 ramp inputs: guess.

## Cheap runtime check (not run)
Re-run the existing run6900 command (CAMERA_SOURCE.md) with `PS2_WATCH=283F80,4 PS2_WATCH_REGS=1` instead of `57A600,40`.
Look for: a write of a non-zero value to 0x283F80 before field 6898 (and its `ra`), and no write back to 0 until after 6903.
If 0x283F80 is 0 throughout, the gate reading is wrong.

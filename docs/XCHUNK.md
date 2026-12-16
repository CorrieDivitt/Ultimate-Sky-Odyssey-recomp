# Extra terrain chunks beyond the 3x3 ring: de-risk (2026-12-13)

Experiment build `native-skyo_xc` / `games\skyo_xc` (separate game name; skyo_vf / skyo_vr / skyo_vp untouched). Offline replays only (run-3 pads
`build\inv_allviews\inputs\rec.inputs`, VR offscreen, SKYO_FAR=16000, SKYO_FAR_VU0=0, NO_FOG=1). No headset. O = observed, I = inferred, G = guess.
Scratch: `build\inv_xchunk\` (asm_cave.py, pnach\, build_xc.sh, run_xc.sh, sum.py, chunk_tex.py, chunk_tex_all.py, stack.py, out\X0 X3 P0 P1 P3, img\).

## Findings first
- **Q1 CONFIRMED: an extra call of 0x1DA148 draws a second copy of a resident chunk at the shifted place, textured, no crash, game state unchanged.**
  - Static (O, `build\inv_chunks\terr_dis.txt`, `build\inv_xchunk\d_9dc0.txt`): besides a0/a1/a2, 0x1DA148 reads the eye 0x57A830/0x57A840, the view/projection
    matrices 0x57A600/0x57A640/0x57A970/0x57AC30, the chunk header (+0x8000..+0x8024, 8x8 block lists +0x8100, block boxes +0x8600) and the far
    range word. It writes only: scratch matrix 0x579F80 + VU0 regs, gp-0x572C..-0x571C (chunk sub-pointers, rewritten every call), gp-0x5108 (= 1 if a
    block has +0xC >= 0; main loop 0x100188 then calls 0x1D9C70 + 0x1EF2D0, I: the sea/water pass), the packet pointers (double-buffered 3.5 KB packets in
    scratchpad 0x70002400/0x70003200, kicked by 0x1D9D00, so no shared packet space to overflow), the header fix-up flag (+0x8008 bit 0: **0x1DA148
    calls the fix-up 0x1D9F08 itself if the flag is clear**, so a raw chunk copied in by the host needs no extra call), and the GS texture area (below).
    gp-0x5104 (slot) is written by 0x1D9370 and never read via gp anywhere in .text (O, whole-text grep). No actor, collision, counter or spawn writes.
  - Test (O): 0x1D9370 rewritten (59 of 72 words, `build\inv_xchunk\asm_cave.py`, pnach `build\inv_xchunk\pnach\`): same 3x3 pass, then if the word at
    0x22574C != 0 a second pass over all resident slots with origin shifted by dx = (s8)word, dz = (s8)(word>>8) chunks. Word 0 = stock.
    X0 (word 0) vs X3 (dx=+3, copies 8-20 km east): 9437 frames each, both run to the end, 0 unmapped lines; shapes differ ONLY in frames 4010-4073
    (+31.5k max) and 5712-5757 (+35.5k); every other frame has identical shapes and the same last-frame count (7404), so the replay did not diverge.
    w stats big max 8.4-11 km (X0) -> 12.3 / 14.2 km (X3) in those windows. At 4040 the copies are hidden behind the valley wall (eye image byte-identical).
    P1 (dx=+1, copies overlap the ring): **picture `docs\far_images\xchunk_dx1_5740.png`** (top = word 0, bottom = dx+1): extra textured hills cut through
    the valley. Shapes 18.4k -> 46.4k at 5740.
- **Q2: raising kRamSize looks sufficient (static, O); in-RAM alternative is NOT possible.**
  - Every path 0x1DA148 uses goes through kRamSize: generated code loads `ld32/ld128` -> `fast()` (`a < kRamSize`, `runtime\include\ps2\memory.hpp`);
    the per-chunk texture upload is a GIF normal DMA with MADR = ptr & 0x0FFFFFFF (game side, 0x1D9C24) -> `dmac.cpp:81 source()` = `g_ram + (address &
    (kRamSize - 16))`; kseg mirrors `memory.cpp:364/380` mask with 0x1FFFFFFF then kRamSize-1. Geometry is copied by the CPU into scratchpad packets
    (VIF1 chain from SPR), so no VIF tag points into the chunk. No literal 32 MB mask found (grep `0x1FFFFFF|0x01FFFFFF|33554432|0x2000000`); the
    recompiler's `0x02000000` limits are code windows only (`recomp\eerecomp_gen.cpp:126-207`, `elf.cpp:64`). kRamSize must stay a power of two.
  - The game's stack (0x1FC0000, size 0x40000, crt0 0x100038) and heap (malloc everything 0x5B424C..0x1FC0000, 0x1F1BC8) are fixed, so a bigger
    kRamSize does not move them (O). GetMemorySize (syscall 0x7F, stub 0x1FA580) has no direct `jal` caller (O); an indirect call not checked.
  - Free heap (O, PS2_DUMP at frame 5800, P0, heap ctl 0x2974E0 walked): 29 blocks, **0.62 MB free, 25.42 MB used**, largest free 0x9F510 (652 KB).
    A land chunk is 655 KB mean, 1.13 MB max: no room for extra buffers inside 32 MB.
- **Q3: textures travel with each chunk; no residency problem (O data, I ordering).** Every land chunk carries its own texture upload (+0x8010..+0x8014;
  mean 326 KB, max 891 KB; 498 distinct sets over 802 land chunks), all to the same GS area starting at DBP 6720 (8-bit 128x128 + CT32 16x16 CLUTs).
  0x1DA148 uploads it (0x1B64B8 flush, then 0x1D9BC8 GIF DMA + wait) before the chunk's first visible block, so each chunk overwrites the area right
  before it draws. The tap snapshot at draw time therefore sees the right texture. Sea chunks have no upload.
- **Q4: no distance LOD; cost is already over budget for 5x5.** 0x1DA148 draws every block whose box passes the VU0 test (0x1DA008); the 16x16
  table +0x8200 is not read by it (O). Measured: a full 3x3 copy in view adds 31.5-35.5k shapes (X3) = ~3.5-4k per chunk (I, if all 9 were in view);
  base ring 14-23k drawn world prims/field (X0, w stats). Frame wall time in those spans: **16.7 -> 27.3 ms (4010-4073) and 16.7 -> 31.7 ms (5712-5757)**
  (frames.txt, same exe, sequential runs). Estimate (G: ~1/3 of the new annulus in view, 3.5-4k each): 5x5 ~35-45k prims/field, 7x7 ~60-80k.
  Tap alone at PERF_TAP's ~0.24-0.25 ms per 1k prims: 5x5 ~9-11 ms (under 16.7 alone, but X3 shows the whole pipeline lags at ~41-54k), 7x7 ~15-20 ms
  (tap alone at or over 16.7). Plus 0.33 MB mean texture upload per extra chunk per field (not measured separately).

## Recommended next step
Approach 1 is technically open (draw, textures, RAM all OK) but the cost blocks it: before any loader work, cut per-prim cost (tap/record + GS) or
add a far LOD of our own (e.g. draw only every other block row of far chunks, or host-side simplified far mesh). Cheapest next test: the same skyo_xc
replay with `SKYO_VR_SKIP_GS3D=1` and the speed limiter off, to split tap vs GS cost of the extra 31-35k prims.

## Not verified
Headset; GPU cost in VR; cost split tap/GS/texture upload; real host loading into RAM >= 32 MB (kRamSize not changed: runtime is read-only here);
indirect GetMemorySize callers; per-chunk prims of chunks that are not neighbours of the run-3 route; the sea pass trigger (gp-0x5108) side effects;
the skyo_xc VR renderer is a 16:19 snapshot of src\vr (`build\inv_xchunk\src_vr`), not the current one.

## Q5 cost split (2026-12-13, replays only, speed limit off)
Runs (same exe native-skyo_xc 16:22, `build\inv_xchunk\run_xc.sh`, 5900 frames, all with `PS2_NO_LIMIT=1` and `SKYO_TAP_TIMES=<out>\tap.txt`
(per-field tap ms, FAST 1-in-16 sampled)): **S0** word 0 + SKIP_GS3D=1; **S3** word 3 (dx+3) + SKIP_GS3D=1; **G3** word 3, GS drawing on; **S3w** = S3
repeated with PS2_WAIT_STATS=1 (printed nothing, see below; used as a repeat). Outputs `build\inv_xchunk\out\{S0,S3,G3,S3w}\`. Summary script
(scratch, not kept): per-window means of frames.txt and tap.txt. Shapes per frame identical to X0/X3 in every frame (replay did not diverge).

### Findings first
- **The runs are single-threaded (O).** `host\window.cpp:2132`: `threads = !PS2_ONE_THREAD && !PS2_TIME && frames_dir.empty()`; run_xc.sh passes
  `--frames-dir`, so the EE, VU, GS emulation and the tap all run on one thread. wait_window_ms is 0.00 in all 5900 frames of every xc run (the
  one-thread path writes 0.0, `window.cpp:1660`), vs 2431 non-zero frames in PERF_TAP's A0. So all xc wall times (X0/X3 above too) are a SUM of
  EE + tap, not the threaded runtime the owner runs.
- **SKIP_GS3D changes nothing measurable here (O).** skip_gs3d lines in S3: 100% of path-1 world triangles skipped. Yet G3 (drawing on) vs S3:
  W1 26.6 vs 27.6, W2 33.1 vs 33.8 (S3w 29.8) ms/field. GS drawing of the world is not a measurable cost in this set (noise ~4 ms at W2: S3 vs S3w).
- Window means (wall ms/field | tap ms/field | tap prims/field; W1 = 4010-4073, W2 = 5712-5757, C1 = 3946-4009 control):

| run | C1 wall/tap/prims | W1 wall/tap/prims | W2 wall/tap/prims |
|---|---|---|---|
| S0 (stock, skip) | 19.1 / 7.7 / 22.8k | 12.2 / 4.1 / 10.0k | 14.7 / 4.3 / 18.3k |
| S3 (dx+3, skip) | 19.0 / 7.7 / 23.3k | 27.6 / 12.1 / 41.0k | 33.8 / 15.4 / 53.0k |
| S3w (repeat) | 20.0 / 8.3 / 23.3k | 27.6 / 12.3 / 41.0k | 29.8 / 14.4 / 53.0k |
| G3 (dx+3, GS on) | 19.5 / 7.2 / 23.3k | 26.6 / 11.1 / 41.0k | 33.1 / 13.8 / 53.0k |

- **Cost of the extra prims (S3 - S0):** W1 +31.0k prims: wall +15.4 ms (0.50 ms/1k), tap +8.0 ms (0.26/1k), rest +7.4 ms (0.24/1k).
  W2 +34.7k: wall +15.1..+19.1 (0.43-0.55/1k), tap +10.1..+11.1 (0.29-0.32/1k), rest +5..+8 (0.14-0.23/1k). "Rest" = EE running the extra
  0x1DA148 calls + VIF/VU1 + GIF parsing (+ texture upload) on the same thread (I: not split further). Of the tap increase, the texture part
  (tex ms) is +1.4 (W1) / +3.0 (W2).
- **Stock is already over 16.7 ms here:** C1 (3x3 ring, 23k prims) 19.0-20.0 ms/field with the limit off (one thread).
- VR thread (separate, `[skyo-vr] t=` lines): mesh build 3.6-3.8 ms/mesh at 41-54k prims (1.9-2.1 at 23k), submit 0.45-0.6, record 2.6-3.3 per
  xr frame; fields/s fell to 29-37 in those seconds (it follows the emulation). Not the bottleneck (I: ~20-30% busy).
- **Extrapolation (I, linear, single-thread as measured):** wall ~ 19 ms at 23k + 0.46 ms per extra 1k. 5x5 (35-45k): ~25-29 ms; 7x7 (60-80k):
  ~36-45 ms. Tap alone (~1.5 + 0.26/1k): 5x5 ~10.6-13.2, 7x7 ~17-22 ms. **G (threaded, if tap overlaps EE perfectly, not measured):** EE side
  ~wall - tap = 11.4 ms at 23k + ~0.22/1k: 5x5 ~14-16 ms, 7x7 ~19-24 ms; render thread (tap) 5x5 11-13, 7x7 17-22. So 7x7 is over on BOTH sides;
  5x5 might fit only threaded. For 7x7 both the tap (record build, texture snapshot, fb::check; PERF_TAP's split on skyo_vf: ~40/30/13%, other
  build and replay, not this set) AND the EE-side cost of the extra 0x1DA148 passes must shrink by ~25-35% each; GS drawing and the VR mesh
  build are not where the time goes.

### Not verified
- Threaded wall time (the real case): needs the same replay WITHOUT `--frames-dir` (and without PS2_TIME). Not run (budget used).
- PS2_WAIT_STATS=1 printed nothing (I: its report is in post_present(), not called on the one-thread path).
- No SKYO_TAP_PROF run: the tap sub-split for this set is not measured; tap ms are FAST 1-in-16 samples.
- The EE-side "rest" was not split (EE code vs VU1 vs GIF parse vs texture DMA). GPU cost in the headset not measured.

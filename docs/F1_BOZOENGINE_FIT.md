# F1: can BozoEngine take Sky Odyssey?

Date: 2026-12-11. Investigator, one question. Hypothesis tested: "BozoEngine is general enough to recompile and run
Sky Odyssey; the gaps are limited to game-specific HLE (the sndn2 sound driver RPC) and do not include the core draw path."

**Verdict: REFUTED (partly supported).** The recompiler half holds: our ELF decodes completely and recompiles with 2
untranslated instructions. The runtime half does not: BozoEngine has, by design, no GS, VU1, VIF or GIF. Every game
draw has to be rebuilt natively by the port from the game's own data, and this is the largest gap, not a minor one.
The sound driver is a medium gap with a ready-made path. Library binding on a stripped ELF is a medium gap of its own.

The BozoEngine tree at `F:\ValkyrieProfile2\BozoEngine` is the owner's VP2S fork of engine 0.7.5 (see `runtime/app/xr.cpp`,
"VP2S fork (session 6)"), not a clean upstream release.

## 1. Recompiler (OBSERVED: run)

Prebuilt `F:\ValkyrieProfile2\VP2S_Recomp\build_usa\bozo_port\engine\recompiler\bozo-recomp.exe` was run read-only on
`extracted\disc\SLUS_201.34`. Output: `build\f1\` (`census.txt`, `recomp_log.txt`, `report.txt`, `gen\` 24 files, 23.6 MB).

- `decode: 300499 instruction words in .text [0x100000, 0x22574c)`, `196 distinct operations, 0 unknown words`.
- `functions: 5010 (0 from ELF function symbols, 5010 carved from code ...), 116 extra entries`; `mode code`.
- `jump tables: 174 (1915 entries)`; `jr through an unknown register value: 3` (0x217dd8, 0x2187b0, 0x218998; report.txt).
- **`untranslated: pmsubh x2`** at 0x1b7220 and 0x1b7300 (`gen/bozo_013.cpp:6625, 6714`, `bozo_unimplemented`), inside
  a pmulth/psraw 7/paddsw sequence (guess: colour conversion). Engine-level fix, small.
- Symbols are not needed to recompile: stripped ELFs use the code path (`BozoEngine/docs/specs/discovery.md` section 1-2;
  measured 0.9985 precision on CoN `.text`). `.vutext` / DVP overlays are excluded as code (`recompiler/README.md`,
  `src/program.*`).
- Instruction mix (census.txt): COP1 (mul.s 3224, ...), MMI (pextlw 109, paddh 74, ...), VU0 macro (vaddbc 401, lqc2/sqc2
  ~1900 each, qmtc2 678) all translate. **`vcallms` 80 + `vcallmsr` 1**: these are runtime calls
  (`recompiler/src/emitter.cpp:573-576`; `docs/specs/r5900.md:256`) to a native C++ version of each VU0 microprogram.
  No VU0 interpreter exists: `runtime/host/free_host.cpp:311` faults "no native program of the port's".
  Distinct targets in our code: 0x0, 0x160 (22 sites), 0x180, 0x338, 0x460, 0x5c8, 0x728 (15), 0x7b0, 0x990, 0x9d0, 0xa10,
  0xa40, 0xa60, 0xa80, 0xaa0, 0xc68, 0xcb0, 0xed0, plus one CMSAR0-indirect (grep of `gen/*.cpp`). The only engine
  programs are Twisted Metal: Black's (`runtime/libs/vu0.cpp:1`, `docs/coverage.md` section A).

## 2. Graphics (OBSERVED: code and docs)

- `README.md`: "No PS2 hardware at any level: no GS, no VU, no VIF/GIF, no DMA controller ... What the game draws goes to
  a native renderer".
- `docs/PLAN.md` section 3: "No DMA, VIF, GIF, GS, VU. The game's draw calls are hooked where the port's native renderer
  takes them ... A packet the game still builds and kicks is completed at once, unread".
- `runtime/libs/io.cpp:230`: `complete(...); // VIF0, VIF1, GIF: done at once (no DMA runs)`.
  `runtime/include/bozo/libs/io.h:12-18`: GIF/VIF, graphics DMA, VU1 memory and GS privileged registers are "retired".
- There is a game-agnostic native renderer (`runtime/render/renderer.cpp`, `mesh_draw.cpp`, texture packs), but its input
  is what the port submits. A port hook `dmaStarted` can read a transfer's source (`libraries.h:296-299`).
- What this cost VP2: `VP2S_Recomp/bozo/` is 28,574 lines of `native_*.cpp` (models, particles, UI sprites, text, glyphs,
  movie video, DoF, haze, flare ...), plus `port/` (vp2s_vu1_hle.cpp 1867, vp2s_models.cpp 1808, vp2s_ui.cpp 1703 ...).
  `VP2S_Recomp/docs/vp2_vu1.md`: "graphics VIF1 chains are dropped"; `vp2_models.md`: geometry exists only as prebuilt VIF
  packets, converted offline from the disc. VP2 also wrote native replacements per VU0 call site (`docs/vp2_vu0.md`).
- IPU/MPEG: libmpeg + libipu answered natively at the library call (FFmpeg, `runtime/libs/mpeg.cpp`), bit-exact picture
  into game memory. Showing that picture still goes through the game's GIF upload, which is dropped: the port draws it
  (VP2 has `bozo/native_movie_video.cpp`).

So for Sky Odyssey (custom VU1 microcode in 40 `.DVP.overlay` sections): terrain (SO.MPD), aircraft, effects, sky, HUD,
menus, fonts and movies must each be found in the game's EE structures and drawn natively. INFERRED: this is the bulk of
the port.

## 3. OS and libraries

- Kernel: syscall level, game-agnostic (`docs/specs/kernel.md:99-131`): "a stripped ELF's libkernel wrappers work with no
  symbol". Exception: `_InitSys` must be named or "a stripped ELF without that name faults at 116" (kernel.md:129-131).
  Our ELF links the full wrapper table (scan of `li v1,N; syscall`: 1..127 and negatives; scratchpad script), so use is unknown.
- Libraries (libcdvd, libmc, libpad, libgs, libdma, libmpeg, SIF RPC): answered **by function name**
  (`runtime/libs/sif.cpp:362-382` registers `sceSifRebootIop`, `sceSifLoadModule` ...). A stripped ELF needs a symbol map
  (`docs/specs/symbol-map.md`): `tools/symbolmap/bozo_symbolmap.py match game.elf --ref reference.elf`, which needs reference
  ELFs **with symbols** of a close SDK; it "never guesses". Our libs are SDK 2.0-era (libgraph 2000, libkernl 2020).
  No such reference ELF was located. Fallback: `reviewed` lines written by hand.
- Hardware registers: `io.cpp` models "the hardware registers TMB still loads and stores ... only what the game observes"
  (`io.h:1-3`). Sky Odyssey's direct register use is not surveyed.

## 4. IOP side

- No IOP. EE-level libraries answer pad/mc/cd (`docs/coverage.md` section B). sceSifLoadModule loads nothing unless a port
  `moduleLoader` supplies a native one (`sif.cpp:236-256`); IOP reboot returns 1 (`libraries.md:815`). So SIO2MAN, PADMAN,
  MCMAN, MCSERV, LIBSD and the IOPRP202 modules are covered by the EE-level libraries.
- **SNDN2DRV**: path exists. `tools/native_irx` relocates and statically translates an IRX to C++ with imports bound to
  native services, and its libsd imports reach the native libsd/mixer with no LIBSD image (`docs/native-irx.md`, "Offline
  pipeline", step 3). SNDN2DRV's imports (`tools\inspect_disc.py`): libsd [4,5,6,7,9,10,11,17,18,19,20,21,23]; intrman [6,9];
  sifcmd [14,17,19,22]; sifman [5,29]; sysclib [12,14]; thbase [4,6,20]. Every ordinal has a native case
  (`runtime/audio/libsd.cpp:673-700`; `runtime/native/compiled_libraries.cpp:1425-1470` intrman, `:1680` sifman 5/29,
  `:1685+` sifcmd 14/17/19/22, thbase 4/6/20 present). Not run.
- RPC: SNDN2DRV registers server **0x736e646e** with handler at .text 0x12c and buffer 0x3cc0 (`irx_disasm.py list`,
  .text 0xe8-0x100). EE side: bind at 0x2129f0 (call 0x1fc448 with a1 = 0x736e646e, client 0x375f00); RPC wrapper 0x2129a0
  calls 0x1fc5f8; its two callers use **fno 0x64 (from 0x20f458) and 0x65 (from 0x212860)** (`build\f1\gen\bozo_019.cpp`).
  INFERRED: 0x1fc448 = sceSifBindRpc, 0x1fc5f8 = sceSifCallRpc (72 callers), 0x1fbdd8 = sceSifInitRpc; names not proven.

## 5. VP2/TMB assumptions baked in

- No hardcoded game addresses found in kernel/sif/gs on a quick grep; the engine's rule is "implement a reusable SDK
  contract, not recognize a particular game" (`native-irx.md`). Game names in `runtime/`: TMB 70 lines/35 files, VP2 50/12
  (mostly comments; VP2S XR fork code in `app/window.cpp`, `app/xr.cpp`).
- Reference-matched behaviour: io model, CPCOND0, timing are tuned to TMB's observed use (`io.h:57-75`); the only built-in
  VU0 programs are TMB's; the sound driver model is 989SND. None blocks a second game outright; each is a place Sky Odyssey
  may hit an explicit fault.

## 6. Comparison: ran-j/PS2Recomp (https://github.com/ran-j/PS2Recomp, README)

"PS2Recomp: PlayStation 2 Static Recompiler (Experimental)". Runtime gives "basic GS/VU/file/system stubs"; IOP runs
original IRX modules on a virtual IOP kernel with HLE fallbacks. Stripped ELFs: Ghidra export script for a function map.
Limitations: "Performance is very bad for VU and GS", "Hardware emulation is partial and many paths are stubbed".
BozoEngine started as a fork of it (`docs/PLAN.md` section 1: that fork carried GS rasterizers, a VU1 interpreter/JIT and a
VIF1 interpreter, ~30,000 lines, all dropped from BozoEngine).

## 7. Gap list (cost guesses)

| Gap | Cost |
|---|---|
| Native renderer for every draw (terrain, aircraft, effects, sky, HUD, menus, fonts, movie picture) from the game's own structures; custom VU1 microcode must be read to know the vertex formats | **L** (largest; VP2's equivalent ~40k lines) |
| 18+ VU0 microprograms as native C++ (or native replacements of their callers) | M |
| Symbol map for a stripped SDK 2.0-era ELF (libgraph/dma/pad/mc/cdvd/mpeg/sif/_InitSys), needs a reference ELF with symbols or hand review | M |
| SNDN2DRV via native_irx + RPC 0x736e646e (fno 0x64/0x65); SOUND.DAT/VOICE.DAT through native libsd | S-M |
| Hardware-register accesses outside the TMB-tuned io model | S-M (unknown) |
| `pmsubh` in the recompiler (2 sites) | S |
| 3 unresolved `jr` | S |
| Missing `sceMpeg*` features the game might use | S-M (unknown) |

Top risk: the draw path. With GIF/VIF1 dropped, the game shows nothing until the port reconstructs each draw class from
game data, and the 40 custom VU1 overlays mean no reuse of VP2's or TMB's mesh code.

# PNR integration: where a VR layer can tap ps2-native-recomp (code reading only)

Date: 2026-12-12. Clone: `external\ps2-native-recomp\` at b33a00b (2026-12-11), with 2 local `PNR_TRIAL` edits
(`CMakeLists.txt` +3 lines, `runtime\src\system.cpp` +4 lines: build without wgpu). No builds or runs were done for this note.
All paths below are relative to the clone unless they start with a drive letter. OBSERVED = read in code; GUESS = inferred, not checked.

## Q1a. GIF stream: observe every primitive, divert 3D, keep 2D

OBSERVED
- `gif::transfer()` (`runtime\src\gs\gif.cpp:444`) is NOT where prims become visible. It runs on the emulation or vector thread,
  holds PATH3 under the mask and posts the bytes to the drawing thread (`out()`, gif.cpp ~301-327, `queue::post(kGif, ...)`).
- The drawing thread's `gif::render()` (gif.cpp:402) sets `gs::trace::g_path = path & 3` (gif.cpp:403) and walks the tags into
  `GsSink` -> `gs::write`, `gs::write_packed`, `gs::write_packed_run`, `gs::write_image` (gif.cpp:157-197).
- Every vertex goes through `vertex()` (`runtime\src\gs\gs.cpp:889-908`), which latches RGBA, Q, S, T, UV, X, Y, Z, F per vertex,
  then `kick(draw)` (gs.cpp:855-887). The PACKED fast path also uses `vertex()`/`kick()` inline (gs.cpp ~1108-1174).
- `kick()` is the single point where a complete primitive exists: `gs::g_state` (`State`, gs.hpp:36-44) holds PRIM, PRMODE,
  PRMODECONT, FOG, TEXCLUT, TEXA, FOGCOL, DIMX, DTHE, COLCLAMP, PABE and both contexts (`Context`, gs.hpp:32-34: TEX0, CLAMP, TEX1,
  TEX2, XYOFFSET, MIPTBP1/2, SCISSOR, ALPHA, TEST, FBA, FRAME, ZBUF), `queue[0..needed)` = the vertices, `clut[512]` = the loaded palette.
  The GIF path is `gs::trace::g_path` (gs.cpp:694). It then calls `raster::draw` (CPU) and/or `gpu::draw` (gs.cpp:862-865).
  The attribute word to use is `prmodecont & 1 ? prim : (prim & 7) | (prmode & ~7)` (as `trace::draw`, gs.cpp:798-799).
- There is already a per-primitive filter in exactly that spot: `trace::draw()` returns false to skip a prim (PS2_DRAW_RANGE /
  PS2_DRAW_SKIP, gs.cpp:784-839). A VR hook has the same shape.

Cleanest tap (needs a ~5-line patch in our PNR fork, behind a switch, off by default): in `kick()` before line 862,
`if (vr::hook && !vr::hook(s, s.queue, needed, trace::g_path)) { ++g_primitives; skip draw }`. The hook copies the prim and returns
false for 3D (divert) or true for 2D (PNR draws it). Texture uploads (`write_image`), local copies and CLUT loads still go through PNR.

Caveat (OBSERVED, gs.cpp:61-62, 389-394, 461-464): in the default GPU mode (`PS2_GS` unset = `Mode::primary`) `cpu_raster()` is false,
so uploads do NOT reach CPU-side `g_memory` and `g_state.clut` is NOT loaded. Draw-time CPU texture decode therefore needs
`PS2_GS=soft` (CPU only; the trial's build has no wgpu anyway) or `both`, or a patch that keeps CPU VRAM + CLUT updated while
skipping `raster::draw`.

## Q1b. Per-field hook for EE RAM, consistent with that field's prims

OBSERVED
- EE vblank: `vblank()` (`runtime\src\system.cpp:341`), at ~437-439: `path1_vblank_fence(); g_options.on_vblank(); path1_vblank_hand_on();`.
  The window/headless hosts set `on_vblank = post_present` (`host\main.cpp:701`), which posts `kPresent` with `frame_count()` and
  the display registers (gs.cpp:2051-2058) and blocks while more than 2 presents are in flight.
- Posts from the emulation thread go to the vector thread's ring when it runs (`queue::outbox()`, queue.cpp:143-146), and the vector
  thread forwards every non-VU message in order (`system.cpp` ~1359-1372, `default:` case). So kPresent(N) reaches the drawing thread
  after all GIF data (PATH1/2/3) the EE sent before that vblank. `kGif` payloads are copies (gif.cpp `out()`), not pointers into EE RAM.
- EE RAM: `ps2::g_ram` (`runtime\include\ps2\memory.hpp:22`, 32 MiB).

Tap: wrap `g_options.on_vblank` in our host: copy the words at 0x57A600, 0x57A970, 0x283484 (etc.) from `g_ram` into a slot keyed by
`frame_count()`, then call `post_present()`. On the drawing thread, the present callback (`render_pending` -> `on_present(regs)`,
gs.cpp:2098-2104; `g_present_frame = h.arg0`) closes the prim list for frame N; pair it with the RAM slot N. No PNR patch needed for
this part. GUESS: whether the RAM values at vblank N are the ones used to build field N's prims is a property of the GAME
(double-buffered matrices, one-frame lag) and must be checked with the unprojection test, not assumed.

## Q1c. Threads

OBSERVED (host\window.cpp:2099-2171, host\main.cpp:699-733, system.cpp ~1330-1380)
- Emulation thread (`BigStackThread`): EE code, IOP, posts to rings. Vector thread (`run_vu_thread`, off with PS2_NO_VU_THREAD): VIF1,
  VU1, GIF PATH scan, forwards to the drawing ring. Drawing thread = the host's MAIN loop calling `ps2::render_pending(...)`:
  owns `gs::g_state`, `kick()`, raster, present. One-thread mode (`PS2_ONE_THREAD`, `--frames-dir`, `PS2_TIME`): kick runs on the
  emulation thread.
- Constraints: the kick hook runs on the drawing thread inside a hot inlined loop (gs.cpp:853 comment: 0.15 ms/frame for a call);
  it must append to a buffer and never block. A blocked drawing thread stalls the game after 2 presents (gs.cpp:2057).
  A VR consumer (OpenXR loop at 90/120 Hz) must live on its own thread and take completed frame packets (prims + RAM slot + 2D image)
  through a lock-protected triple buffer. GUESS: running xrWaitFrame on the drawing thread would pace emulation to the headset.

## Q2. OpenGL/Vulkan OpenXR in the same process as PNR

OBSERVED
- Window: SDL2 (`host\window.cpp:1871` SDL_Init, :1917 SDL_CreateWindow). CPU picture path: SDL_Renderer (window.cpp:182-183,
  :1386 streaming texture). GPU path: `attach_gpu()` (window.cpp:199-245) passes the Win32 HWND to `ps2::attach_window` ->
  `gpu::attach_surface` (gs.cpp:1872-1881); wgpu-native creates its own instance/device (gpu.cpp:4980-5035); on Windows it tries
  D3D12 first, Vulkan first with PS2_GPU_HW=1, or PS2_GPU_BACKEND=vulkan|dx12 (gpu.cpp:5100-5120).
- Headless/no-present: `run_threads_headless` (host\main.cpp:699, PS2_THREADS=1) has no window; `render_pending(false, copy, ...)`
  gives each picture as CPU RGBA via a callback (system.cpp ~1401-1409: `gs::display` or `gs::copy_frame`). `gs::copy_frame` /
  `gs::display` are public (gs.hpp:123-127). Building without wgpu (the trial) = CPU GS only, no device at all.
- References: VP2 BozoEngine uses OpenGL with SDL3 (`F:\ValkyrieProfile2\BozoEngine\runtime\app\window.cpp:21,280`),
  `XR_KHR_opengl_enable` and `XrGraphicsBindingOpenGLWin32KHR` with wglGetCurrentDC/Context (`runtime\app\xr.cpp:90,106-108`).
  VibRibbonVR uses Vulkan (`XR_KHR_vulkan_enable2`, `XrGraphicsBindingVulkan2KHR`) on both PC and Quest
  (`F:\VibRibbonVR\Vib-Ribbon-VR\apps\common\xr_display.cpp:383,540`).

Recommended layout (GUESS, not tried): one process; our own host (fork of `host\main.cpp`'s threaded headless runner, not
window.cpp); PNR with the CPU GS only (no wgpu) drawing just the 2D layer; the 2D picture taken as CPU RGBA in the present callback;
our VR renderer on its own thread with its own GL 4.6 context (VP2 route) or Vulkan (VibRibbon route, also the Quest route),
uploading the 2D image as a texture and drawing the captured 3D prims per eye. wgpu next to GL is possible as separate devices, but
I found no GPU-side sharing of PNR's framebuffer (it would need D3D12/Vulkan external memory interop that PNR does not expose).

## Q3. hwcache.cpp and CPU texture decode

OBSERVED
- `runtime\src\gs\gpu\hwcache.cpp` is NOT a decoder. Its header (hwcache.hpp:3-10) says it is bookkeeping: per-8 KB-page sequence
  numbers bumped by writers, keyed by TEX0/CLUT fields (`Request`, hwcache.hpp:28-36); the decode itself is WGSL on the GPU, and
  hwcache.cpp:794 onward includes `<webgpu/wgpu.h>` (alpha-range shader, hwcache.wgsl). Off unless PS2_GPU_TEXSTAT / PS2_GPU_HW_CACHE.
  Its validity rule ("valid while no page it covers was written") is a reusable IDEA; the file depends on gs.hpp and wgpu.
- The reusable CPU decoder is in the software rasteriser: `gs::read_pixel` (gs.cpp:546-567; all PSMCT32/24/16/16S, PSMT8/4/8H/4HL/4HH,
  swizzle tables from `build_tables`, gs.cpp:151) plus `raster.cpp` `fetch()` (raster.cpp:57-84: CLUT lookup with CSA, 16-bit
  expansion with TEXA/AEM, `expand16` :50-56) and the CLUT loader `load_clut` (gs.cpp:436-494). Dependencies: `g_memory` (CPU GS VRAM),
  `g_state.clut`, `Setup` (raster.cpp, built ~438-443 from State). Decoding a whole texture = loop `fetch` over tw x th. Valid only
  when `cpu_raster()` is true (see Q1a caveat).

## Q4. Licences

OBSERVED
- PNR: MIT, "Copyright (c) 2026 Samir Nuri, Copyright (c) 2026 exoteric33" (`LICENSE`). Source files carry no per-file headers.
- Third-party text inside the paths read: `runtime\src\gs\gpu\gpu.cpp:1484-1500` contains an inflate derived from Mark Adler's puff.c
  (zlib licence). gs.cpp:642 mentions PCSX2 only as a behaviour reference (no code claim seen). hwcache.cpp:1-2 says "nothing here is
  taken from another emulator".
- Downloaded deps (per `docs\PNR_TRIAL.md:9`): wgpu-native MIT/Apache-2.0, SDL2 zlib. VP2 BozoEngine MIT (The Bozos);
  VibRibbonVR MIT (Vib-Ribbon VR contributors). Not checked: every other file in the clone.

## Risks
- Diverting 3D from the GS breaks any effect that reads the 3D framebuffer back (render-to-texture, downloads, the depth trip
  gs.cpp:1267) and leaves the 2D picture without a key: HUD pixels vs cleared background must be separated (alpha, or drawing the 2D
  prims ourselves too). GUESS.
- Patching an inlined hot function in a young, single-maintainer, AI-written codebase: keep the patch tiny and rebase-friendly.
- GPU mode does not keep CPU VRAM: texture capture forces soft/mirror mode or a patch.
- Toolchain: PNR uses GCC/Clang extensions (`[[gnu::always_inline]]`, `__builtin_ia32_pause`) and the trial builds with llvm-mingw;
  the OpenXR loader and our GL code must build there too (not checked). SDL2 (PNR) vs SDL3 (VP2 code): do not mix in one binary.

# ps2-native-recomp trial (2026-12-12)

Repo: https://github.com/exoteric33/ps2-native-recomp, commit `b33a00b495a58476b037090f9ff30070fd18a61c` (2026-12-11), shallow clone in
`F:\Sky Odyssey\external\ps2-native-recomp\` (git-ignored). Its `build\`, `games\`, `generated\` are junctions into `F:\Sky Odyssey\build\pnr\`.

## Licence (from its README and LICENSE)
- MIT (c) 2026 Samir Nuri, (c) 2026 exoteric33. Based on ps2-web-recomp (MIT).
- MPEG VLC tables adapted from Play! (BSD 2-clause, `runtime/src/ipu/NOTICE`).
- Downloaded at build time, not shipped: wgpu-native (MIT/Apache-2.0, pinned v29.0.1.1 + SHA-256), SDL2 2.32.10 (zlib, pinned SHA-256),
  DXC (optional). Not checked by me: the licences of those downloads beyond the README's statement.
- No BIOS used: the kernel is rebuilt in C++ (README "How it works"); confirmed in practice, none was asked for.

## What downloads / installs (NOT run)
- `scripts/setup.sh` fetches wgpu-native, SDL2 and DXC from GitHub release pages into `third_party\` (repo-local, SHA-pinned), and
  (without `--native-only`) clones emsdk. `scripts/bootstrap.ps1` installs tools system-wide with winget. `scripts/pnach.py` fetches
  PCSX2 patches only when asked. I ran none of these. No admin rights needed for the rest.
- Consequence: built WITHOUT wgpu (no GPU renderer, software GS only) and WITHOUT SDL2 (no window, no sound device, headless only).

## How it was built
- Toolchain already on this PC: llvm-mingw clang 22.1.8 at `%USERPROFILE%\.local\share\retcomm\toolchains\cmake-clang-v1\latest\bin`
  (CXX set to its `x86_64-w64-mingw32-clang++.exe`), CMake, Ninja, Git Bash, Python. No MSVC used.
- Disc: a COPY of the ISO at `build\pnr\games\skyo\disc.iso` (port.sh would otherwise hard-link the original).
- Command (Git Bash): `bash scripts/port.sh skyo "<copy>.iso" --native-only --rounds 3` after building `eerecomp`/`vurecomp`.
- Two trivial build fixes were needed for a build without wgpu (marked `PNR_TRIAL`):
  1. `runtime/src/system.cpp`: `#include "gs/gpu/hwdraw.hpp"` and `gs::gpu::hw::read_switches()` wrapped in `#ifdef PS2_GPU`
     (failed: `'webgpu/webgpu.h' file not found`).
  2. `CMakeLists.txt`: link `synchronization` to ps2runtime on WIN32 (failed: `undefined symbol: WaitOnAddress` / `WakeByAddressAll`).

## Results (OBSERVED)
- Recompile: `74 units written` (`build\pnr\port3.log`), 18 MB C++ in `build\pnr\generated\skyo`.
- Explore round 1: 3600 frames, `frame limit reached, 0 new entry points` (no missing code found) (`build\pnr\games\skyo\explore.log`).
- VU: `129 VU programs, 63 of them jump targets, the rest left to the interpreter`; 4 VU0 programs fell back to the interpreter
  ("unsupported control flow or pipeline plan"). 58 VU1 / 12 VU0 microprograms recorded.
- IOP: `IOPRP202.IMG` reboot; SIO2MAN, PADMAN, MCMAN, MCSERV, LIBSD, SNDN2DRV loaded and run on the IOP interpreter; EDAT files opened.
- Frames (software GS, PPM converted to PNG): `build\pnr\shots_png\` and `build\pnr\run2\png\`
  - 300: Cross logo; 1200: FMV (IPU decode); 2400/3600: Sky Odyssey title over clouds;
    3300: red biplane in flight over terrain, "Demonstration" caption (attract-mode demo, in-engine 3D);
    run2 3000/7200: title with "Press START button"; run2 4500: black with "Demonstration".
- Speed headless, software GS, no pacing: 3300 frames in 107 s (~31 fps); run2 7200 frames in 206.6 s (~35 fps).
- Input: a Start press at frame 2500 (run2) did NOT get past the title (frame 3000 still "Press START"). Cause not investigated.

## Not reached
- Windowed run, GPU (compute) renderer, sound: need wgpu-native + SDL2 downloads (owner approval).
- Player-controlled flight: menus not entered (input timing).

# Licences of what a Windows build from the PNR tree would ship

Checked 2026-12-12 against files on disk only (no downloads). Build inspected: `external\ps2-native-recomp\build\native-skyo\`
(Release, llvm-mingw clang 22.1.8, `PS2_WIN_STATIC=OFF`). Not legal advice.

## What the build actually contains

- Files in the build dir that would ship: `ps2run.exe` (38.8 MB) and `SDL2.dll` (same MD5 `d9f4ee95...` as `third_party\sdl2\bin\SDL2.dll`). No other DLL.
- `ps2run.exe` imports (llvm-objdump -p): `SDL2.dll` plus Windows system DLLs only (kernel32, user32, gdi32, opengl32, ntdll, combase,
  oleaut32, rpcrt4, setupapi, bcryptprimitives, ws2_32, userenv, shell32, winmm, `api-ms-win-crt-*` = UCRT). No `libc++.dll`,
  `libunwind.dll`, `wgpu_native.dll`: those are linked statically (`CMakeLists.txt:24` `-static-libgcc -static-libstdc++`;
  `:295` links `libwgpu_native.a`).
- Correction (v0.5.1): the player builds made since the achievements work DO import `libwinpthread-1.dll`. The installer copies it from the llvm-mingw
  it downloaded on the player's PC to beside each `ps2run.exe`. It is not in our zip.
- Loaded at run time if present (strings in exe, `runtime\src\gs\gpu\gpu.cpp:4953-4988`): `dxcompiler.dll` + `dxil.dll` (DXC) and
  `dcomp.dll`, `d3d12`/`dxgi` via wgpu. **DXC is not on disk** (no `third_party\dxc`); without it wgpu uses FXC (`d3dcompiler_47.dll`, part of Windows).
- `ps2run.exe` also statically contains `libps2game.a`, the C++ recompiled from the Sky Odyssey ELF (`PS2_GENERATED=.../generated/skyo`, 82 files; CMakeCache.txt:221).

## Table

| Component | Version | Licence | File evidence | Obligation when shipping binaries |
|---|---|---|---|---|
| ps2-native-recomp (runtime, host, recomp) | clone on disk | MIT (Samir Nuri, exoteric33) | `external\ps2-native-recomp\LICENSE`; README.md:454-461 | Include copyright + permission notice |
| Play! MPEG VLC tables | adapted | BSD-2-Clause (Jean-Philip Desjardins) | `runtime\src\ipu\NOTICE` | Reproduce notice in docs/binary distribution |
| puff (Mark Adler), rewritten in C++ | 2.3 | zlib | `runtime\src\gs\gpu\gpu.cpp:1485-1500` | Keep notice in source; mark as altered (done) |
| SDL2 | 2.32.10 | zlib | `third_party\sdl2\include\SDL2\SDL.h:1-20`, `SDL_version.h:61` (no LICENSE file in `third_party\sdl2`) | None mandatory for binaries; acknowledgment appreciated |
| wgpu-native (static in exe) | v29.0.1.1 (`wgpu-native-meta\wgpu-native-git-tag`) | **No licence file on disk.** Upstream is MIT OR Apache-2.0 (not verified here) | `third_party\wgpu-native\include\webgpu\webgpu.h:1-4` (BSD-3-Clause header) | Include MIT/Apache notice; plus notices of all statically linked Rust crates (list not on disk) |
| webgpu.h header | 2019-2023 | BSD-3-Clause | `webgpu.h:1-4` | Reproduce notice |
| LLVM libc++ / libunwind / compiler-rt (static) | llvm-mingw 22.1.8 | Apache-2.0 WITH LLVM-exception | `<toolchain>\LICENSE.TXT:1-220` | LLVM exception: embedded portions need no notice |
| mingw-w64 CRT (static startup code) | toolchain | mingw-w64 BSD-style + MIT + public domain parts | `<toolchain>\x86_64-w64-mingw32\share\mingw32\COPYING.MinGW-w64-runtime.txt` (file says notices are required in binary form) | Ship that COPYING text. Its LGPL part covers Wine-derived headers/IDLs only (lines 248-260) |
| winpthreads | toolchain | MIT + BSD-like | `COPYING.winpthreads.txt` | `ps2run.exe` imports `libwinpthread-1.dll` (see above): ship the notice if binaries are ever shipped. Our zip holds neither |
| DXC (dxcompiler.dll, dxil.dll) | v1.9.2609 if fetched | Microsoft terms | `scripts\fetch_dxc.sh:1-8` says redistribution has conditions | **Not present; don't ship** unless the terms are read |
| ps2sdk (AFL-2.0) | n/a | AFL-2.0 (not GPL-compatible per FSF) | Comments citing it in `runtime\src\iop\cdvd.cpp`, `disc.cpp`, `io.cpp`, `hw.cpp`, `mcfs.cpp`; 10 files | Comments say the code "follows" it (behaviour/tables), not that it was copied. **Unverified** |
| mymc (Ross Ridge) | n/a | public domain | `runtime\src\iop\mcfs.cpp:7` | None |
| MAME CHD code (Python tool) | n/a | BSD-3-Clause | `tools\ps2_disc_toolkit\containers.py:3-20` | Only if the tool ships |
| Icons/logo | n/a | covered by PNR MIT (assumed) | `assets\icon.*`, `logo.*` | Same as PNR |
| OpenXR loader (static `libopenxr_loader.a`) + headers, used by `src\vr` | 1.1.54 (copied from `F:\Pepsiman\...\psx_openxr_sdk-*`, no download) | Apache-2.0 OR MIT (Khronos; `external\openxr\LICENSE`) | `external\openxr\lib`, `external\openxr\include` | Include the licence text with a binary that contains the loader. Not yet in any shipped build (SKYO_VR builds are the owner's own) |
| Vulkan loader import lib (`vulkan-1.lib`) + headers, Vulkan SDK | 1.4.363.1 | Apache-2.0 (headers/loader) | `C:\VulkanSDK\1.4.363.1` | Linked dynamically (`vulkan-1.dll` comes with the GPU driver); nothing from the SDK is shipped |
| **Sky Odyssey recompiled code** (`generated\skyo`, in exe) | SLUS_201.34 | **Copyright Cross / Activision; no licence** | `CMakeCache.txt:221`, `libps2game.a` | **Can't be redistributed.** A public release would need the user to recompile from their own disc |

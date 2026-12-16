# PNR windowed GPU (wgpu) build (2026-12-12)

Result: **built, and a window opens.** wgpu picked the RTX 4090 on Direct3D 12; window title showed 60.0 fps after ~10 s.
What the window *showed* was not looked at (headless check only). The owner should confirm it.

## Downloads (owner-approved only, via the clone's own scripts)
Both scripts were read before running. They download from official GitHub releases, check a pinned SHA-256 before unpacking
(`scripts/fetch_lib.sh` `fetch_sha256`), delete the zip on a mismatch, and fetch nothing else (no `downloads\` hand-saved files existed).

| What | URL | Size (curl) | SHA-256 (pinned in script) | Verified |
|---|---|---|---|---|
| wgpu-native v29.0.1.1 | https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-windows-x86_64-gnu-release.zip | 14.81 MiB | `d471e3614733c1d4ddd61bfd19868356477d0d37bf531bf8c6cb64a7f579bd2a` (`scripts/fetch_wgpu.sh`) | yes (the script exits on a mismatch; it printed "wgpu-native v29.0.1.1 in ...") |
| SDL2 2.32.10 mingw devel | https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-devel-2.32.10-mingw.zip | 13.59 MiB | `f15cff5fca62ec9381a016ef1d42a95c638cd72d2f226ba5781c76fe43dbd1ac` (`scripts/fetch_sdl2.sh`) | yes (same; printed "SDL2 2.32.10 in ...") |

Unpacked to `external\ps2-native-recomp\third_party\wgpu-native\` (lib\libwgpu_native.a) and `third_party\sdl2\` (bin\SDL2.dll).
The zips are deleted by the scripts, so exact byte counts were not kept.

## Build
No CMake option is needed: `CMakeLists.txt:256` turns on `PS2_GPU` when `third_party/wgpu-native/lib/libwgpu_native.a` exists, and
`CMakeLists.txt:804-807` finds SDL2 in `third_party/sdl2`. `scripts/runtime.sh` keys the shared runtime folder on "gpu1", so a new
runtime was built (`build\runtime-native-3903301636`). No PNR source was changed; the local diff (PNR_TRIAL fixes + SKYO_TAP) is
unchanged, so `tools\pnr_patches\skyo_trial_and_tap.patch` was not regenerated.

```bash
# Git Bash, ~3 min (no exploring run)
cd "/f/Sky Odyssey/external/ps2-native-recomp"
export PATH="$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin:$PATH" CXX=x86_64-w64-mingw32-clang++.exe
bash scripts/fetch_wgpu.sh && bash scripts/fetch_sdl2.sh
bash scripts/port.sh skyo games/skyo/disc.iso --native-only --no-explore > "/f/Sky Odyssey/build/pnr/port_gpu.log" 2>&1
```
Output (`build\pnr\port_gpu.log`): `runtime: built 63 files in build/runtime-native-3903301636`, exit 0.
Checks: `build\native-skyo\CMakeCache.txt` has `SDL2_DIR=...third_party/sdl2/lib/cmake/SDL2`; `ps2run.exe` (38.9 MB) imports
`SDL2.dll` (copied beside it); the runtime's build.ninja has `-DPS2_GPU`.
Note: this replaced the headless `build\native-skyo\ps2run.exe`. `build\native-skyo_tap` and `native-skyo_camE` were not rebuilt
(but would pick up wgpu+SDL2 if reconfigured now, because the switch is "file exists").

## Smoke run (30 s, no input, killed)
Script: `<scratch>\smoke.ps1`; log `build\pnr\smoke_gpu\stderr.log`
(also `games\skyo\logs\ps2run_2026-12-12_10-27-50.log`).
```
[env] no PS2_ variable is set
[audio] sound device Speakers (Realtek USB Audio) (wasapi): 48000 Hz, 2 channels
[cpu] AMD Ryzen 7 7800X3D 8-Core Processor           : 8 cores, 16 logical processors, 63 GB RAM
[gpu] NVIDIA GeForce RTX 4090 () on Direct3D 12
[gpu] Direct3D 12 shader compiler: FXC (PS2_DX12_COMPILER=fxc|dxc picks)
[gpu] 10 shaders compiled in 5228 ms
[gpu] presenting with Mailbox (the surface offers Mailbox, Fifo, Immediate), frame latency default
[window] presenting through WebGPU
[mc] card in slot 1: games/skyo/skyo.ps2 (new, unformatted)
... IOP reboot, SIO2MAN/PADMAN/MCMAN/MCSERV/LIBSD/SNDN2DRV loaded, EDAT files found, \MOVIE\OP.PSS found
```
Window title (read from the process): t=10 s `SLUS-20134 | F1 = menu | ps2-native-recomp  60.3 fps  CPU 12%  GPU 0%  RAM 436 MB`;
t=30 s `60.0 fps  CPU 175%  GPU 4%  RAM 457 MB`. No error lines; no `[skyo-tap]` line (TAP off as intended).
The run wrote into `games\skyo\` (= `build\pnr\games\skyo`): `keys.ini`, `logs\`, `states\` (pad recording), `vu1-live\`, `ee-live\`, `skyo.ps2`.

## Launch the game windowed (owner)
```powershell
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
.\build\native-skyo\ps2run.exe --disc games/skyo/disc.iso --window --game-dir games/skyo --memcard games/skyo/skyo.ps2
```
Optional: `$env:PS2_SCALE = "2"` before it for 2x resolution; `$env:PS2_GPU_BACKEND = "vulkan"` to try Vulkan instead of D3D12.
Remove them again with `Remove-Item Env:PS2_SCALE` etc.

FPS readout: in the **window title** (fps, CPU, GPU, RAM, audio latency), updated each second (`host\window.cpp:1561`). Not in the log.

## Keys (defaults, `host\keymap.cpp:175-197`; written to `games\skyo\keys.ini`, editable there or in the F1 menu)
- Left stick W A S D; right stick I J K L; D-pad arrow keys
- Cross: Space / Enter; Circle: E / middle mouse; Square: left mouse; Triangle: right mouse
- L1: Left Shift / mouse X2; R1: F; L2: Q; R2: R; L3: X; R3: C
- Start: Esc; Select: Tab / Backspace
- F1 quick menu (controller: hold Select, press Start); F5 quick save, F8 quick load, F11 full screen, F2 picture style (README.md:238-243)
- Any SDL-known game controller works.

# Linux: build and start the flat-screen version

**Experimental.** So far it has been built and started on one setup only: Ubuntu 26.04 under WSL on Windows, with software Vulkan and a hidden window. It reaches the title menu there. Nobody has played it on a real Linux PC yet, so expect problems and please report them.

Flat screen only: there is no VR on Linux.

## What you need

- An x86-64 Linux PC.
- A graphics card and driver with Vulkan.
- Your own USA disc of the game, as an `.iso` file (MD5 `c2c0bc4a5bd51cef46d7aafb1386530f`). No game data comes with this project.
- A few GB of free space next to the project, and internet access for the two downloads in step 3.

## 1. Packages

On Ubuntu or Debian:

```bash
sudo apt install git clang cmake ninja-build python3 unzip curl libsdl2-dev libvulkan-dev mesa-vulkan-drivers libopenxr-dev
```

- The compiler must be clang; GCC does not work.
- `libopenxr-dev` is only used for its header files. The project was tried with the headers from the [Khronos OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK) (1.1.54), not with the package's. If you have those, set `SKYO_OPENXR_DIR` to the folder that holds `include/openxr/openxr.h`.
- With an NVIDIA card, use NVIDIA's own driver for Vulkan.

The package names for other distributions differ and have not been tried.

## 2. The project

```bash
git clone https://github.com/CorrieDivitt/Ultimate-Sky-Odyssey-recomp.git
cd Ultimate-Sky-Odyssey-recomp
```

## 3. Build

```bash
bash tools/linux/build_linux.sh "/path/to/Sky Odyssey (USA).iso"
```

The script does this:

1. Checks that the tools and your disc image are right.
2. Downloads [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) at one fixed commit and applies our patches.
3. Downloads wgpu-native, checked against a pinned SHA-256.
4. Records the game's vector programs from your disc. This builds a plain version first and runs it once without a window. The recording comes from the game, so it cannot be shipped.
5. Builds the flat version.

Your disc image is linked, not copied, so leave it where it is. Run the script again after a failure: finished parts are kept. If it says that the recompiler folder is not patched for this version (after an update, or after a failed patch), delete `external/ps2-native-recomp` and run it again. Your flat-screen HUD layout and view lock are kept in that folder: the script copies them to `saves/` before it tells you to delete it, and puts them back afterwards.

If the computer runs out of memory while compiling, run it with fewer jobs: `PS2_JOBS=4 bash tools/linux/build_linux.sh ...`

If you already have copies of the downloads, `SKYO_PNR_SOURCE` (a clone of ps2-native-recomp) and `SKYO_WGPU_DIR` (a wgpu-native folder) use them instead.

## 4. Start

```bash
bash tools/linux/play_linux.sh
```

Add `--fullscreen` for full screen. The window size is set with `SKYO_FLAT_W` and `SKYO_FLAT_H`.

The memory card is `saves/skyo_linux.ps2`; it is made on first use. Settings and key bindings are written next to it. The options are in the game, on the PC OPTIONS menu. F1 opens the quick menu.

## Build it yourself, on the PC that runs it

The program uses the system libraries of the PC that built it. One built on Ubuntu 26.04 needs GLIBC 2.43 and does not start on older systems. So copying a built program to another PC may not work.

## What works, what is untested

Seen to work (software Vulkan, hidden window): the build, the start, and the title menu.

Untested:

- A visible window and full screen, Wayland and X11 on a real desktop.
- Keyboard, gamepads, joysticks and HOTAS.
- Sound.
- Flying, missions, saving and loading.
- Speed, and any real graphics card.
- The OpenXR headers and packages exactly as listed in step 1.

Not there on Linux:

- VR.
- The launcher. The Windows installer and launcher are Windows only.
- RetroAchievements.
- The far land and far scenery. The Windows installer makes their data files; these steps do not. By hand, it should be the Python commands in [BUILDING.md](BUILDING.md), section 6, after extracting your disc with `tools/iso_extract.py` (needs numpy). This has not been tried on Linux.

## Reporting a problem

Say which distribution and graphics card you have, and attach the newest log from the `logs` folder next to the memory card (`saves/logs`). Do not attach the disc image or any game file.

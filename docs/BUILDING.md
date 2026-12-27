# Building from your own disc

**On Linux** (flat screen only, experimental), use [LINUX.md](LINUX.md) instead of the steps below.

**These steps have not been tried from start to finish on a clean PC.** They are written down from a PC where everything was set up over time. What was checked is marked. If a step is wrong, please report or fix it.

You need Windows 10 or 11, a graphics card with Vulkan, and your own USA disc of the game. Keep everything on one drive, because the build scripts link to the disc image instead of copying it.

## 1. Tools

- llvm-mingw (UCRT), CMake, Ninja, Python 3 and Git for Windows. The recompiler's `scripts\bootstrap.ps1` (step 3) installs them.
- The [Vulkan SDK](https://vulkan.lunarg.com/). We use 1.4.363.1; for another version, set the `VULKAN_SDK` variable.
- numpy for Python: `python -m pip install numpy`
- SteamVR, for the VR version.

## 2. This repository and your disc

```powershell
git clone https://github.com/CorrieDivitt/Ultimate-Sky-Odyssey-recomp.git
cd Ultimate-Sky-Odyssey-recomp
git config core.hooksPath tools/git_hooks
New-Item -ItemType Directory -Force gamefiles, extracted\disc, external, saves, build\farland
```

Put your disc image in `gamefiles` as `Sky Odyssey (USA).iso` and check it. The MD5 should be `c2c0bc4a5bd51cef46d7aafb1386530f`.

```powershell
Get-FileHash -Algorithm MD5 "gamefiles\Sky Odyssey (USA).iso"
python tools\iso_extract.py "gamefiles\Sky Odyssey (USA).iso" extracted\disc extracted\disc_listing.tsv
```

## 3. The recompiler, with our patches

We use [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) at one fixed commit, with thirty patches. One copy serves both the VR and the flat version. From here on, use Git Bash, starting in the project folder.

Checked on 2026-12-18 (B68, `build\beta_clean`): on a fresh clone of that commit, these twelve patches apply without errors in this order, and the result is byte-identical to the runtime tree the flown exes were built from (the only addition is `skyo_halt_guard`, which makes a plain build without the VR renderer compile; the VR and flat builds are not affected). The VR and flat exes were then built from that tree; see [BETA_BUILD.md](BETA_BUILD.md).

```bash
BASE=b33a00b495a58476b037090f9ff30070fd18a61c
P="$PWD/tools/pnr_patches"
git clone https://github.com/exoteric33/ps2-native-recomp.git external/ps2-native-recomp
( cd external/ps2-native-recomp && git checkout $BASE &&
  for p in skyo_trial_and_tap skyo_flat skyo_hitch skyo_f9 skyo_flat6 skyo_own_range skyo_flat8 skyo_land_tag skyo_minimap_clamp skyo_speed_cap skyo_hotas_recentre skyo_halt_guard skyo_pad_menu skyo_pause_step skyo_exfat skyo_quicksave skyo_qol skyo_speedrun_search skyo_rumble skyo_diag skyo_report skyo_input_probe skyo_pad_map skyo_hotas_map skyo_listen skyo_borderless skyo_ra_game skyo_linux skyo_vu0_calls skyo_log_lock skyo_night_blend; do git apply "$P/$p.patch"; done )
```

Then run `scripts/setup.sh --native-only` with `bash` inside that copy.

## 4. OpenXR

Both versions need the OpenXR headers and a static loader built with the same compiler (we use 1.1.54, from the [Khronos OpenXR SDK](https://github.com/KhronosGroup/OpenXR-SDK)):

- `external/openxr/include/openxr/` holds the headers
- `external/openxr/lib/libopenxr_loader.a` is the loader

Ours was copied from another project, so there is no tested recipe for building it yet.

## 5. Record the game's vector programs

The PS2's vector units run small programs that the build needs as files. They come from the game, so you record them from your own disc. Make a first, plain build and let it explore:

```bash
cd external/ps2-native-recomp
bash scripts/port.sh skyo_aot "../../gamefiles/Sky Odyssey (USA).iso" --native-only
```

You should end up with `games/skyo_aot/vu0`, `games/skyo_aot/vu1` and `games/skyo_aot/disc.iso`. If `disc.iso` is missing, link it: `ln "../../gamefiles/Sky Odyssey (USA).iso" games/skyo_aot/disc.iso`

Programs that were not recorded still run, only slower. To record more, play this build in a window (`port.sh` prints the command) and run the same line again with `--no-explore`. Background: [AOT_COVERAGE.md](AOT_COVERAGE.md).

## 6. Far land and scenery

In the project folder:

```powershell
python tools\farland\build_farland.py
python tools\farland\build_farland.py --split-skirts --out build\farland\farland_ring.bin
python tools\farland\build_farobj.py
python tools\farland\build_heightmap.py
python tools\farland\build_forest.py
python tools\farland\build_ground.py --ring build\farland\farland_ring.bin --ground build\farland\ground.bin --heightmap build\farland\heightmap.bin --out-dir build\farland
```

`farobj.bin` carries the builder's revision; after an update, run `build_farobj.py` again if the builder changed (the beta set-up does this by itself). They write the far land, the land with sun shadows, the scenery, the terrain heights for the landing guide, the forests and the ground detail (bushes, stones and river water need it) to `build\farland`, from your extracted disc files. The landing guide in caves needs one more file, which is made from a memory dump; without it, cave runways have no guide ([LANDING_GUIDE.md](LANDING_GUIDE.md)).

## 7. Build

In Git Bash, in the project folder:

```bash
# shadow shaders, once (and again after changing them)
python src/vr/build_shadow_shaders.py

# VR
bash tools/build_skyo_vr.sh

# flat screen
SKYO_FLAT_GAME=skyo_flat_light \
  SKYO_FLAT_SEED="$PWD/external/ps2-native-recomp/games/skyo_aot" bash tools/build_skyo_flat.sh
```

Other build names turn features on or off, mostly for tests. The scripts list them.

## 8. Play

The launchers ask for a save card. An empty file should do for the first start; the game then sees a blank card:

```powershell
New-Item -ItemType File saves\skyo_owner.ps2
```

VR: double-click `Play Sky Odyssey VR.cmd`.

Flat screen:

```powershell
powershell -ExecutionPolicy Bypass -File tools\play_skyo_flat.ps1
```

Each start writes its logs to a folder under `build`.

## 9. Sharper textures (optional)

The packs are made from your own disc with an AI upscaler. This needs a graphics card with CUDA and a few downloads: [TEXPACK.md](TEXPACK.md).

## Keys

| Key | What it does |
| --- | --- |
| F9 | Recentre the headset |
| F3, F4 | Horizon lock, pitch lock (VR, first person) |
| F6 | Smooth motion on or off |
| F7 | Hide the windshield and frame (VR, first person) |
| F10 | Sharper textures on or off |
| F11 | Full screen (flat) |
| F12 | Landing guide on or off |
| Shift+F8 | Lightning light on or off |
| Shift+F10 | Sun shadows on or off |
| Home, End | New sea, birds and rain together; new sea alone |
| Page Up, Page Down, Insert, Delete | The day and night clock ([GAME_CLOCK.md](GAME_CLOCK.md)) |

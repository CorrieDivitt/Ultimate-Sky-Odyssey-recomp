# Beta build: building the game on the tester's own PC from committed files (B68)

We never ship an exe: it contains code translated from the game. Each tester builds on their own PC from their own disc.
B68 (2026-12-18) rebuilt the two newest builds from committed files only, in a fresh folder, and compared them with the exes we fly.

## What was proven
- A fresh clone of ps2-native-recomp at b33a00b plus the patches of `tools\pnr_patches` (order in [BUILDING.md](BUILDING.md), twelve patches)
  is byte-identical to the runtime tree the flown exes were built from (`build\wt_shadow_pnr`, including its 6 uncommitted files), except for `skyo_halt_guard.patch` (new, B68).
- `skyo_vsports` (VR) and `skyo_flat_sports` (flat) built from that tree, this repository, the disc image and the same toolchain. The patched ELF and `patches.txt` are byte-identical to the flown build's.
- Regenerated from the disc: `farland.bin`, `farland_ring.bin`, `farobj.bin`, `heightmap.bin` are byte-identical to ours.
- The VU1 vector programs are NOT identical: see below.

## Steps (what a beta build script runs; paths relative to the project folder, Git Bash)
1. Check the disc (MD5 `c2c0bc4a5bd51cef46d7aafb1386530f`); `python tools\iso_extract.py <iso> extracted\disc extracted\disc_listing.tsv`; check `SLUS_201.34` (MD5 `4d042d87f972752766f630f58d5def77`).
2. Clone ps2-native-recomp into `external\ps2-native-recomp`, `git checkout b33a00b...`, `git apply` the twelve patches in order.
3. `bash scripts/setup.sh --native-only` in that folder (downloads wgpu-native, SDL2, DXC; builds the recompiler tools).
4. VU1 set: `bash scripts/port.sh skyo_aot <iso> --native-only` (plain build plus a 3600-frame boot exploration; about 5 minutes), then
   `python -I tools\vu_aot_synth.py extracted\disc\SLUS_201.34 games\skyo_aot\vu1 games\skyo_aot\vu1 --entries=tools\vu_aot_entries.txt`.
5. `python tools\farland\build_farland.py`, `... --split-skirts --out build\farland\farland_ring.bin`, `build_farobj.py`, `build_heightmap.py` (numpy; no `-I`, because numpy usually sits in the user's site-packages).
6. OpenXR headers and static loader in `external\openxr` (still copied from another project: no recipe yet).
7. `SKYO_VR_GAME=skyo_beta SKYO_VR_PNR_DIR=<clone> bash tools/build_skyo_vr.sh` and `SKYO_FLAT_GAME=skyo_flat_beta SKYO_FLAT_PNR=<clone> SKYO_FLAT_SEED=<clone>/games/skyo_aot bash tools/build_skyo_flat.sh`.
   The shader headers (`src/vr/*_spv.h`) are committed, so neither glslc nor `build_*_shaders.py` is needed.
8. Play with a launcher that sets the same settings as `play_skyo_vr.ps1` / `play_skyo_flat.ps1`.

## The VU1 vector programs
The explore step records only the programs a 3600-frame boot uses (58 VU1, 12 VU0). The synth step adds one image per overlay group and entry point (111 images).
Our own set also holds 16 entry points that only play recorded (jump targets read from data). Their offsets (no game data) are in `tools\vu_aot_entries.txt`; with `--entries=` the synth makes them too.
The result: the clean exe says `[vu] compiled in: 173 VU1 programs, 8 VU0 programs`; the exe we fly says 175 and 9. The 16 files with a real key add no program (our 185-file set also gives 173). The difference is
two VU1 programs (recorded as `EC4184E486EE582D_07A8` and `FA5899BD58500E21_0658` in our game folder) and one VU0 program (`F8A419A2630F49DB_0160`) that only play recorded; they cannot be made from the ELF.
A program that is missing runs in the interpreter, or is recorded by a window run into the game folder (`games\<game>\vu1`, `vu0`) and compiled in by the next `port.sh ... --no-explore`. The replay of B68 recorded 1 VU1 and 2 VU0 programs this way (the VU1 one is also missing from ours).

## Building with only the portable kit of ps2-native-recomp (no retcomm, no installed tools)
Tried 2026-12-18 (`scripts\portable.ps1 -Dir <folder>`; 283 MB download, 12 s here; llvm-mingw 20260908 = clang 23.1.1, CMake, Ninja, Python 3.13 embeddable, MinGit, BusyBox).
With only the kit's `env.ps1` PATH (`SKYO_RETCOMM=0`): clone and patch, `setup.sh`, `port.sh skyo_aot`, synth, `build_skyo_vr.sh` with `SKYO_VR_GAME=skyo_beta`: all work; the exe runs the replay with the same settings line and the same 173/8 VU programs; pictures are within the run-to-run noise.
The gaps, and what closed them:
- Vulkan SDK (CMake stops without `Lib\vulkan-1.lib`): the build needs only the headers and the import library. Khronos `Vulkan-Headers` (tag v1.4.363, `include\` as `Include\`) plus `vulkan-1.lib` made by `llvm-dlltool` from the export list of the driver's `vulkan-1.dll` (`tools\vulkan_def_from_dll.py`: `python vulkan_def_from_dll.py C:\Windows\System32\vulkan-1.dll vulkan-1.def`, then `llvm-dlltool -m i386:x86-64 -d vulkan-1.def -l Lib\vulkan-1.lib`). Built and ran. The scripts default `VULKAN_SDK` to `C:\VulkanSDK\1.4.363.1` when it is unset.
- glslc: not needed, the SPIR-V headers are committed.
- OpenXR loader: built from the public OpenXR-SDK release-1.1.54 source (`-DDYNAMIC_LOADER=OFF`) with the kit's llvm-mingw: `libopenxr_loader.a` (1.6 MB); the VR exe built and ran with it.
- numpy: the embeddable Python has none and no pip. The farland scripts need a Python with numpy (or a wheel fetched into the kit).

## Not in the committed files, so a beta build lacks it
- `cavemap.bin` (landing guide in caves; made from a memory dump). Log: `[skyo-landing] no cave layers`. Cave runways have no guide.
- The texture packs (`build\texpack`, optional, [TEXPACK.md](TEXPACK.md)).

## The single configuration: skyo_beta / skyo_flat_beta
Everything that the old build names switched is now switched by one name each, and the old names work as before.
- `tools\build_skyo_vr.sh`: `skyo_beta` reads every name-gated flag as `skyo_vsports` (`GAME_FLAGS`), and turns the minimap clamp cave on (`SKYO_MINIMAP_PNACH=0` = off). The speed cave follows from the name `*sports*` of the flags.
- `tools\build_skyo_flat.sh`: `skyo_flat_beta` has the flags of `skyo_flat8` (as `skyo_flat_sports` has), the speed cave and the minimap cave on.
- NOT done: the launchers `play_skyo_vr.ps1` / `play_skyo_flat.ps1` choose settings by the build name (`-like "*sports*"`, `-match "fix|ufo|sports"`, `*light*`, `*shadow*`, `*menu*`): a beta launcher must set the same settings for the beta names.

## Flags that depend on the game name
Compile flags written to `src/vr/vr_build_flags.h` by the build scripts (VR): `SKYO_NEXT_BUILD`, `SKYO_HUD2_BUILD`, `SKYO_SEA2_BUILD`, `SKYO_HITCH_BUILD`, `SKYO_SUN_BUILD`, `SKYO_TEX_BUILD` (1 for skyo_vr, skyo_next*, skyo_vland / vshadow / vlight / vmenu / vfix / vufo / vsports).
Flat: `SKYO_FLAT2_BUILD`, `SKYO_FLAT3_BUILD`, `SKYO_FLAT4_BUILD`, `SKYO_SUN_BUILD`, `SKYO_TEX_BUILD`, `SKYO_HITCH_BUILD`, `SKYO_FLAT6_BUILD`, `SKYO_SEA2_BUILD` (flags of the name skyo_flat8; the names skyo_flat_land / shadow / light / menu / fix / ufo / sports map to it).
Code caves (pnach files on the ELF): the far cave for the listed VR names; the speed cave for `*sports*`; the minimap cave only with `SKYO_MINIMAP_PNACH=1`.
Launchers: lightning, landing guide, open world, own land, sun shadows, ceiling 30000, UFO look, Sports Model are set by name patterns in the `.ps1` files.

## B70: the beta build script, the launcher and the zip (`tools\beta\`)
Testers get a zip of our own committed files and build on their PC; [BETA_TESTERS.md](BETA_TESTERS.md) is their guide. Nothing from the game is in the zip, and `make_beta_zip.ps1` fails if it finds any.
- `build_beta.ps1 -Iso <file>`: all steps above in one resumable script. No admin rights, no installed tools: the portable kit (copy of PNR's `scripts\portable.ps1`, MIT, in `tools\beta\vendor`) provides llvm-mingw, CMake, Ninja, Python, MinGit, BusyBox; the run uses ONLY these on the PATH and removes nearly every environment variable, so an installed Vulkan SDK, retcomm or Python cannot leak in. `VULKAN_SDK` is always set to the folder the script makes (`external\vulkan`: Khronos headers v1.4.363 + `vulkan-1.lib` from the driver's `vulkan-1.dll`); without `vulkan-1.dll` it stops with "update your graphics driver". `SKYO_RETCOMM=0` always.
- Steps and ids: iso, portable, extract, pnr, vulkan, openxr, numpy, setup, aot, synth, farland, build-vr, build-flat, stamp, then the hidden self-test (`selftest.ps1`). Each finished step leaves `build\beta\state\<id>.ok` holding the step's input key (hash of its inputs); a step is skipped when the key matches and its outputs are still there. `-Redo <id>`, `-Force`. One log per run in `build\beta\logs`.
- The clone is made by `git init` + `git fetch --depth 1 origin b33a00b...` (one commit) with `core.autocrlf=true` set in the repository BEFORE checkout. This matters: `skyo_hitch.patch` has CRLF lines and only applies to a CRLF working tree (the B68 checks were made that way; with `autocrlf=false` the third patch fails).
- numpy for the embeddable Python: the wheel `numpy-2.5.5-cp313-cp313-win_amd64.whl` (pinned SHA-256) is unpacked into `external\pydeps` and one line `..\..\pydeps` is added to `python313._pth` (the embeddable Python ignores PYTHONPATH when a `._pth` file exists). No pip. Downloads (Vulkan-Headers, OpenXR-SDK, the wheel) are checked against pinned SHA-256 values.
- The launcher (`SkyOdysseyBeta.ps1` / `.cmd`, WinForms) writes `saves\skyo_settings.ini` ([common] [flat] [vr], keys = env names) and starts the exe with only per-process variables: `SKYO_SETTINGS_FILE`, `SKYO_VR_FARLAND_FILE`, the two log paths, `SKYO_FLAT=1` (flat = which program mode), `XR_RUNTIME_JSON` (SteamVR from `HKLM\SOFTWARE\Khronos\OpenXR\1\AvailableRuntimes`, this process only; the system runtime setting is never changed). While the game code does not read the file yet (B69 not merged; the launcher looks for `SKYO_SETTINGS_FILE` in `src\vr\vr_bridge.cpp`), it hands the file's lines over as environment variables for that one process and says so; after B69 is merged this fallback switches itself off.
- Without `tools\vu_aot_entries.txt` the exe compiles in fewer VU1 programs (157 instead of 173, the file adds 16); the missing ones run in the interpreter. The owner approved publishing it (2026-12-18): the zip packs it by default (`make_beta_zip.ps1 -NoEntries` leaves it out); `build_beta.ps1` uses it when present.
- Measured on the owner's PC (fast, SSD): see `build\beta_test\NOTES.md`.

## B88: a smaller and faster install (2026-12-19, branch `view`)
Measured on the owner's PC (fast, SSD) from the zip of commit d56e011, VR + flat + far land: **314 s** (before: 491 s) and **2.1 GB** (before 5.1 GB), peak 3.1 GB. Self-tests 8 s + 8 s (before 19 s + 50 s). Step times, before (log of 2026-12-18) -> now:
iso 4 -> 4, portable 13 -> 13, extract 1 -> 0, pnr 3 -> 2, vulkan 1 -> 1, openxr 13 -> 12, numpy 2 -> 2, setup 11 -> 11, aot 64 -> 63, synth 0 -> 0, farland 229 -> 100, build-vr 40 -> 43, build-flat 40 -> 44.
- **farland.bin is no longer built.** The terrain heights (`heightmap.bin`) come from `farland_ring.bin` (byte-identical, md5 `131ceebc...`, checked). The far-land step makes `farland_ring.bin`, `farobj.bin`, `farland_seaskirt.bin` (the sea-level cliff faces of `build_seaskirt.py`, 1 s) and `heightmap.bin`; an older `farland.bin` in the folder is deleted. `Get-InstallState.FarBuilt` = ring + scenery + cliffs; `HeightsBuilt` = heightmap.
- **Batch size** of the albedo rasteriser (`build_farland.py`, `LIM`): 3,000,000 -> 200,000 pixels. Output byte-identical to the old way on the same input (`farland_ring.bin` md5 `7d5b54b3...`, all 802 chunks), 108 s -> 83 s.
- **`-NoFarLand`** (launcher: Far land tick off): the step `heights` runs `build_farland.py --split-skirts --heights-only` (no albedo maps, a temporary file, 5 s) and `build_heightmap.py` (15 s); the heightmap is byte-identical to the one from the full ring file. Without the far land the game runs: log lines `far land OFF`, `shadows OFF`, `far objects OFF`; PC OPTIONS hides SHADOWS, CLIFF FACES and the SMART step and says in MAX's help line that MAX is the game's own land only (`g_far_missing`, `SKYO_OPT_FAR_HIDE=0` keeps them; log line `[skyo-far] no far land: PC OPTIONS hides ...`). Adding the far land later (button or Install again): 105 s. The landing guide keeps its terrain check (heights are always made).
- **Disc files**: `iso_extract.py --only` unpacks only `SLUS_201.34`, `SO.MPD`, `EDAT\OBJ.AMD`, `EDAT\IMAGE.AIM` (0.6 GB, 0 s); `extracted\` is deleted after a successful install (`-KeepExtracted`) and unpacked again by `Ensure-Disc` when `synth` or the far-land step has to run (tested: `-Redo farland`). The `aot` key now uses the pinned MD5 of `SLUS_201.34`, not the file.
- **Leftovers deleted** after a successful install (`-KeepIntermediates` keeps them): `external\ps2-native-recomp\generated`, `build\native-skyo_aot`, `CMakeFiles`, `*.a`, `*.cpp`, `*.ninja`, `*.cmake`, `CMakeCache.txt`, `ninja.log` of the two game build folders, `games\*\shots`, `games\skyo_aot\explore_ram.bin`, `external\_download`. A rebuild works (`-Redo build-vr,build-flat`: 43 s + 41 s; it removes `games\<game>`, `generated\<game>` and `build\native-<game>` first anyway).
- **`-RemoveTools`** (launcher: Remove build tools tick): deletes `external\portable\llvm-mingw`, `cmake`, `mingit` (0.9 GB) after the install and writes `build\beta\state\tools.removed`; the `portable` step is skipped while that file exists and no step that uses the tools (pnr, vulkan, openxr, setup, aot, synth, build-*) is pending; otherwise portable.ps1 fetches the missing tools (10 s here).
- **Self-tests** 900 -> 240 frames (`selftest.ps1`, `SkyOdysseyBeta.ps1 -Frames`); both check lines (settings line, `[vu] compiled in`) are written within the first seconds.
- **Not done in B88**: the SMART mist map; done in B89 below.

## B89: the installer builds the SMART mist map (2026-12-19, branch `view`)
`farland_smartfog2.bin` is now made by the install, so testers get the same SMART look as the owner. New step **`smartmist`** (after `farland`, only without `-NoFarLand`; `-Redo smartmist`). It runs two scripts of `tools\farland` and needs only numpy:
- `survey_farland.py --ring farland_ring.bin --out-dir build\farland\smart_tmp`: a numpy port of the owner's offline survey (`build\inv79`: analyse.py, borders.py, raster_stats.py, make_map.py; not in the repository), cut down to what the mist map uses and reading the ring file (version 3: group records are 40 bytes, skirts are skipped by the same "vertex copied 12 m lower" rule as `build_seaskirt.py`). It writes `raster_class.npz` (class + highest surface per 25 m cell) and `bad_spots.csv` (gap seams, height seams, filler squares). The flood fill of the enclosed holes is a frontier version of the old repeated dilation (same result, same 3000-step cap). Dropped: pictures, albedo colour steps, the cut-wall / hole lists.
- `build_smartfog2.py --raster ... --spots ... --runways tools\farland\smartfog_clear_zones.csv`: unchanged except that `--runways` also reads a csv (one `x,z` per line, `#` comments). **`smartfog_clear_zones.csv`** (tracked, coordinates only) holds the 40 clear zones that came from the stage-4 RAM dump of the owner's game (38 of the 42 Free Flight runway first corners) plus the two mission starts; its header says where it came from.
- `smart_tmp\` (the survey files) is deleted at the end, also after a failure. `Get-InstallState.FarBuilt` now also needs `farland_smartfog2.bin`, so an install made before B89 shows "Build far land" once (the far-land step reruns too: its key covers `tools\farland`).
- **Proof**: the file built by the installer (fresh install from the zip of fb2bf75) has md5 `badc51de166f69108d9503c979d26894`, the same as the owner's `build\farland\farland_smartfog2.bin`. The survey outputs were also compared one by one against the old files: `hmax` 0 of 71.7 M cells differ, `cls` 0 differ, the 179 seam / filler rows equal and in the same order.
- Cost on the owner's PC (fresh install, both programs, far land on): `smartmist` **128 s** (survey 123 s, map 6 s; a second run adding the far land later to a flat-only install: survey 85 s, map 4 s, 89 s in all), install total 468 s (B88: 314 s; the other steps were a little slower in this run, aot 71 s against 63 s), install folder **2.09 GB** (the file is 6.4 MB; the survey files are gone). The hidden Play log (flat and VR) says `[skyo-smart] mist map ...\farland_smartfog2.bin: 1000 x 1600 texels of 200 m, corner (-20000, -20000) m`.
- `-NoFarLand -Build flat` fresh install: 179 s, 1.36 GB, self-test and hidden Play pass, no `smartmist` step, no map file (log: mist map not found, as in B88). Running the install again without `-NoFarLand` (the Build far land path): far land 103 s + `smartmist` 89 s, map md5 `badc51de...` again, 2.02 GB.
- Not checked: tester PCs slower than the owner's (the survey is single-threaded numpy, memory use not measured); a picture of SMART from the installed build (the file is byte-identical, so the look is the owner's).

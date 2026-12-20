#!/usr/bin/env bash
# Builds build/native-skyo_vr (own runtime copy of ps2-native-recomp + our VR renderer from src/vr) in the clone external/ps2-native-recomp.
# Needs: the clone with tools/pnr_patches/skyo_trial_and_tap.patch applied, games/skyo_aot (AOT VU set), llvm-mingw clang, VULKAN_SDK, external/openxr.
# Run from Git Bash:  bash "F:/Sky Odyssey/tools/build_skyo_vr.sh"      (docs/SLICE_STEP1.md, docs/SLICE_STEP2.md)
# SKYO_VR_GAME=<name> builds into build/native-<name> + games/<name> instead (default skyo_vr): a test build that leaves the owner's exe alone (docs/ALL_VIEWS_BUILD.md).
set -euo pipefail
GAME="${SKYO_VR_GAME:-skyo_vr}"
# B68: the beta configuration. skyo_beta = the skyo_vsports build under a name no feature depends on: every name-gated flag below is read from GAME_FLAGS (= skyo_vsports for skyo_beta,
# else the game name itself), so the old names behave as before. The minimap clamp cave is on for skyo_beta by default (SKYO_MINIMAP_PNACH=0 turns it off). docs/BETA_BUILD.md
GAME_FLAGS="$GAME"; [ "$GAME" = skyo_beta ] && GAME_FLAGS=skyo_vsports
[ "$GAME" = skyo_beta ] && SKYO_MINIMAP_PNACH="${SKYO_MINIMAP_PNACH:-1}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
# B68: SKYO_RETCOMM=0 = do not put the owner PC's retcomm toolchain first on the PATH (a tester's PC: the compiler comes from the PATH, e.g. the portable kit of ps2-native-recomp); CXX from the environment is kept
[ "${SKYO_RETCOMM:-1}" = 0 ] || export PATH="$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin:$PATH"
export CXX="${CXX:-x86_64-w64-mingw32-clang++.exe}"
export PS2_SHARED_RUNTIME=0          # own runtime copy: the other build dirs and the shared runtime stay untouched
export SKYO_VR_DIR="$ROOT/src/vr"    # makes CMakeLists.txt compile the VR renderer into the runtime (SKYO_VR_BUILD)
export VULKAN_SDK="${VULKAN_SDK:-C:\\VulkanSDK\\1.4.363.1}"
# since 2026-12-16 the main build (skyo_vr) has the skyo_next3 defaults too (owner decision after run48, docs/MAIN_BUILD.md)
# compile-time flag of the skyo_next test build (docs/NEXT_BUILD.md): src/vr/vr_build_flags.h (not in git) says SKYO_NEXT_BUILD 1 for that game name, 0 for every other; rewritten only when its content changes
FLAGS_H="$ROOT/src/vr/vr_build_flags.h"; WANT="#define SKYO_NEXT_BUILD $([ "$GAME_FLAGS" = skyo_vr ] || [ "$GAME_FLAGS" = skyo_next ] || [ "$GAME_FLAGS" = skyo_next2 ] || [ "$GAME_FLAGS" = skyo_next3 ] || [ "$GAME_FLAGS" = skyo_next4 ] || [ "$GAME_FLAGS" = skyo_next5 ] || [ "$GAME_FLAGS" = skyo_next6 ] || [ "$GAME_FLAGS" = skyo_next7 ] || [ "$GAME_FLAGS" = skyo_vland ] || [ "$GAME_FLAGS" = skyo_vshadow ] || [ "$GAME_FLAGS" = skyo_vlight ] || [ "$GAME_FLAGS" = skyo_vmenu ] || [ "$GAME_FLAGS" = skyo_vfix ] || [ "$GAME_FLAGS" = skyo_vufo ] || [ "$GAME_FLAGS" = skyo_vsports ] && echo 1 || echo 0)
#define SKYO_HUD2_BUILD $([ "$GAME_FLAGS" = skyo_vr ] || [ "$GAME_FLAGS" = skyo_next2 ] || [ "$GAME_FLAGS" = skyo_next3 ] || [ "$GAME_FLAGS" = skyo_next4 ] || [ "$GAME_FLAGS" = skyo_next5 ] || [ "$GAME_FLAGS" = skyo_next6 ] || [ "$GAME_FLAGS" = skyo_next7 ] || [ "$GAME_FLAGS" = skyo_vland ] || [ "$GAME_FLAGS" = skyo_vshadow ] || [ "$GAME_FLAGS" = skyo_vlight ] || [ "$GAME_FLAGS" = skyo_vmenu ] || [ "$GAME_FLAGS" = skyo_vfix ] || [ "$GAME_FLAGS" = skyo_vufo ] || [ "$GAME_FLAGS" = skyo_vsports ] && echo 1 || echo 0)
#define SKYO_SEA2_BUILD $([ "$GAME_FLAGS" = skyo_vr ] || [ "$GAME_FLAGS" = skyo_next7 ] || [ "$GAME_FLAGS" = skyo_vland ] || [ "$GAME_FLAGS" = skyo_vshadow ] || [ "$GAME_FLAGS" = skyo_vlight ] || [ "$GAME_FLAGS" = skyo_vmenu ] || [ "$GAME_FLAGS" = skyo_vfix ] || [ "$GAME_FLAGS" = skyo_vufo ] || [ "$GAME_FLAGS" = skyo_vsports ] && echo 1 || echo 0)"
# skyo_next3 (docs/HITCH.md): the block timer, log writer thread and disc image in memory are defaults there; a flag line is added only for that name, so the file of every other name is as before
if [ "$GAME_FLAGS" = skyo_vr ] || [ "$GAME_FLAGS" = skyo_next3 ] || [ "$GAME_FLAGS" = skyo_next4 ] || [ "$GAME_FLAGS" = skyo_next5 ] || [ "$GAME_FLAGS" = skyo_next6 ] || [ "$GAME_FLAGS" = skyo_next7 ] || [ "$GAME_FLAGS" = skyo_vland ] || [ "$GAME_FLAGS" = skyo_vshadow ] || [ "$GAME_FLAGS" = skyo_vlight ] || [ "$GAME_FLAGS" = skyo_vmenu ] || [ "$GAME_FLAGS" = skyo_vfix ] || [ "$GAME_FLAGS" = skyo_vufo ] || [ "$GAME_FLAGS" = skyo_vsports ]; then WANT="$WANT
#define SKYO_HITCH_BUILD 1
#define SKYO_SUN_BUILD 1"; fi
# texture packs on by default (docs/TEXPACK.md, VR section; vr_texpack.h): skyo_next4 and later, and the main build since run52
if [ "$GAME_FLAGS" = skyo_vr ] || [ "$GAME_FLAGS" = skyo_next4 ] || [ "$GAME_FLAGS" = skyo_next5 ] || [ "$GAME_FLAGS" = skyo_next6 ] || [ "$GAME_FLAGS" = skyo_next7 ] || [ "$GAME_FLAGS" = skyo_vland ] || [ "$GAME_FLAGS" = skyo_vshadow ] || [ "$GAME_FLAGS" = skyo_vlight ] || [ "$GAME_FLAGS" = skyo_vmenu ] || [ "$GAME_FLAGS" = skyo_vfix ] || [ "$GAME_FLAGS" = skyo_vufo ] || [ "$GAME_FLAGS" = skyo_vsports ]; then WANT="$WANT
#define SKYO_TEX_BUILD 1"; fi
# B69: the beta name has the shipped features as built-in defaults and the PC OPTIONS menu paths (vr_next.h SKYO_BETA_BUILD)
WANT="$WANT
#define SKYO_BETA_BUILD $([ "$GAME" = skyo_beta ] && echo 1 || echo 0)"
[ "$(cat "$FLAGS_H" 2>/dev/null)" = "$WANT" ] || printf '%s\n' "$WANT" > "$FLAGS_H"
# a worktree build (build/wt_*): the runtime clone and OpenXR are the main repo's (the worktree has no external/)
MAIN_ROOT="$ROOT"; [ -d "$ROOT/external/ps2-native-recomp" ] || MAIN_ROOT="$(cd "$ROOT/../.." && pwd)"
[ -n "${SKYO_OPENXR_DIR:-}" ] || export SKYO_OPENXR_DIR="$MAIN_ROOT/external/openxr"
# SKYO_VR_PNR_DIR=<clone>: build in this runtime clone instead (skyo_vshadow needs the tag patch of tools/pnr_patches/skyo_land_tag.patch, which the main clone does not have)
cd "${SKYO_VR_PNR_DIR:-$MAIN_ROOT/external/ps2-native-recomp}"
if [ ! -d games/$GAME/vu1 ]; then   # the game dir: the AOT VU set of skyo_aot, a hard link of the same disc image
  mkdir -p games/$GAME
  cp -r games/skyo_aot/vu0 games/skyo_aot/vu1 games/$GAME/
  : > games/$GAME/entries.txt
fi
# B98: the disc image: a hard link, or a verified copy where the file system has none (exFAT); also repairs a rerun after a failed copy
. "$ROOT/tools/skyo_link_iso.sh"
skyo_link_iso games/skyo_aot/disc.iso games/$GAME/disc.iso || exit 1
# the HOTAS mapping (docs/HOTAS_INPUT.md): a new game folder gets the main build's file (else the project's default); an existing file is never overwritten
if [ ! -f games/$GAME/hotas.ini ]; then
  if [ -f games/skyo_vr/hotas.ini ]; then cp games/skyo_vr/hotas.ini games/$GAME/hotas.ini; elif [ -f "$ROOT/config/hotas.ini" ]; then cp "$ROOT/config/hotas.ini" games/$GAME/hotas.ini; fi
fi
# the head-steering code cave (slice step 2, docs/SLICE_STEP2.md) is applied to the ELF: run the game with games/$GAME/patched/SLUS_201.34 --patches games/$GAME/patches.txt
# SKYO_FAR_PNACH=1 (or the game name skyo_vf, skyo_vr (main), skyo_rg) also applies the run-time switchable far-distance words/hooks (tools/pnr_patches/far_cave, docs/FAR_BUILD.md); the stock game result with SKYO_FAR unset
# the main build (skyo_vr), skyo_rg and skyo_hfr (smooth motion, docs/SMOOTH_MOTION.md) need the far cave too (docs/MAIN_BUILD.md); use another game name for a stock-ELF test build
EXTRA=()
if [ "${SKYO_FAR_PNACH:-0}" = 1 ] || [ "$GAME_FLAGS" = skyo_vf ] || [ "$GAME_FLAGS" = skyo_vr ] || [ "$GAME_FLAGS" = skyo_rg ] || [ "$GAME_FLAGS" = skyo_hfr ] || [ "$GAME_FLAGS" = skyo_hfr2 ] || [ "$GAME_FLAGS" = skyo_next ] || [ "$GAME_FLAGS" = skyo_next2 ] || [ "$GAME_FLAGS" = skyo_next3 ] || [ "$GAME_FLAGS" = skyo_next4 ] || [ "$GAME_FLAGS" = skyo_next5 ] || [ "$GAME_FLAGS" = skyo_next6 ] || [ "$GAME_FLAGS" = skyo_next7 ] || [ "$GAME_FLAGS" = skyo_vland ] || [ "$GAME_FLAGS" = skyo_vshadow ] || [ "$GAME_FLAGS" = skyo_vlight ] || [ "$GAME_FLAGS" = skyo_vmenu ] || [ "$GAME_FLAGS" = skyo_vfix ] || [ "$GAME_FLAGS" = skyo_vufo ] || [ "$GAME_FLAGS" = skyo_vsports ]; then EXTRA=(--pnach "$ROOT/tools/pnr_patches/far_cave/SLUS-20134_CD213E68.pnach"); fi
# B66: the body-velocity clamp cave (tools/pnr_patches/speed_cave, runtime patch skyo_speed_cap.patch): the *sports builds (or SKYO_SPEED_PNACH=1); 600.0 as in the game unless the Sports Model flies
[ "${SKYO_SPEED_PNACH:-0}" = 1 ] || case "$GAME_FLAGS" in *sports*) SKYO_SPEED_PNACH=1;; esac
[ "${SKYO_SPEED_PNACH:-0}" = 1 ] && EXTRA+=(--pnach "$ROOT/tools/pnr_patches/speed_cave/SLUS-20134_CD213E68.pnach")
[ "${SKYO_MINIMAP_PNACH:-0}" = 1 ] && EXTRA+=(--pnach "$ROOT/tools/pnr_patches/minimap_cave/SLUS-20134_CD213E68.pnach")   # docs/ALTITUDE.md: the minimap palette clamp (runtime patch skyo_minimap_clamp.patch)
# B79: the pause cave (tools/pnr_patches/pause_cave, runtime patch skyo_pause_step.patch, kernel.cpp system call 0xE4): on by default for the beta builds, SKYO_PAUSE_PNACH=0 = off
[ "$GAME_FLAGS" = skyo_beta ] || [ "$GAME" = skyo_beta ] && SKYO_PAUSE_PNACH="${SKYO_PAUSE_PNACH:-1}"
[ "${SKYO_PAUSE_PNACH:-0}" = 1 ] && EXTRA+=(--pnach "$ROOT/tools/pnr_patches/pause_cave/SLUS-20134_CD213E68.pnach")
# B103: the QOL cave (tools/pnr_patches/qol_cave, runtime patch skyo_qol.patch, kernel.cpp system calls 0xE5 / 0xE6, docs/QOL.md): the EXIT item of the title menu and the skipped replay-save screen; on by default for the beta builds, SKYO_QOL_PNACH=0 = off (no EXIT item, the original replay question)
[ "$GAME_FLAGS" = skyo_beta ] || [ "$GAME" = skyo_beta ] && SKYO_QOL_PNACH="${SKYO_QOL_PNACH:-1}"
[ "${SKYO_QOL_PNACH:-0}" = 1 ] && EXTRA+=(--pnach "$ROOT/tools/pnr_patches/qol_cave/SLUS-20134_CD213E68.pnach")
bash scripts/port.sh "$GAME" games/$GAME/disc.iso --native-only --no-explore --pnach "$ROOT/tools/pnr_patches/steer_cave/SLUS-20134_CD213E68.pnach" "${EXTRA[@]}"

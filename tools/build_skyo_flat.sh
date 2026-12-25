#!/usr/bin/env bash
# Builds the flat-screen build (SKYO_FLAT=1 runs it; docs/FLAT_MODE.md): game name skyo_flat in a runtime source tree that has
# tools/pnr_patches/skyo_trial_and_tap.patch AND tools/pnr_patches/skyo_flat.patch applied, with our renderer from src/vr.
# Run from Git Bash:   bash tools/build_skyo_flat.sh
# Linux (B183, the same command in a shell): needs clang++, cmake, ninja, python3, libsdl2-dev, libvulkan-dev, the OpenXR headers
# (SKYO_OPENXR_DIR) and the tree's third_party/wgpu-native (scripts/fetch_wgpu.sh, needs unzip). VULKAN_SDK and the OpenXR loader are not used.
# Variables (all optional):
#   SKYO_FLAT_PNR      the runtime source tree (default <repo>/external/ps2-native-recomp; a worktree build uses its own copy)
#   SKYO_FLAT_SEED     a game folder to copy the recorded vector programs (vu0, vu1), hotas.ini and the disc link from
#                      (default $SKYO_FLAT_PNR/games/skyo_vr, else games/skyo_aot)
#   SKYO_OPENXR_DIR    OpenXR headers + static loader (default <repo>/external/openxr; in a worktree: the main repo's)
#   VULKAN_SDK         the Vulkan SDK
set -euo pipefail
GAME="${SKYO_FLAT_GAME:-skyo_flat}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PNR="${SKYO_FLAT_PNR:-$ROOT/external/ps2-native-recomp}"
# B68: SKYO_RETCOMM=0 = do not put the owner PC's retcomm toolchain first on the PATH (a tester's PC: the compiler comes from the PATH, e.g. the portable kit of ps2-native-recomp); CXX from the environment is kept
[ "${SKYO_RETCOMM:-1}" = 0 ] || export PATH="$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin:$PATH"
[ "$(uname -s)" != Linux ] || CXX="${CXX:-clang++}"   # B183: Linux builds with the system's clang
export CXX="${CXX:-x86_64-w64-mingw32-clang++.exe}"
export PS2_SHARED_RUNTIME=0
export SKYO_VR_DIR="$ROOT/src/vr"
if [ -z "${SKYO_OPENXR_DIR:-}" ]; then
  if [ -d "$ROOT/external/openxr/lib" ]; then export SKYO_OPENXR_DIR="$ROOT/external/openxr"; else export SKYO_OPENXR_DIR="$(cd "$ROOT/../../external/openxr" && pwd)"; fi
fi
export VULKAN_SDK="${VULKAN_SDK:-C:\\VulkanSDK\\1.4.363.1}"
# skyo_flat_land (docs/LANDING_GUIDE.md, docs/OPEN_WORLD.md): the same build flags as skyo_flat8 (the landing guide and the open world are run-time switches, SKYO_LANDING_GUIDE and SKYO_OPEN_WORLD); SKYO_FLAT_FLAGS_AS=<game name> gives any other game name the flags of that one
FLAGS_GAME="$GAME"; { [ "$GAME" = skyo_flat_land ] || [ "$GAME" = skyo_flat_shadow ] || [ "$GAME" = skyo_flat_light ] || [ "$GAME" = skyo_flat_menu ] || [ "$GAME" = skyo_flat_fix ] || [ "$GAME" = skyo_flat_ufo ] || [ "$GAME" = skyo_flat_sports ] || [ "$GAME" = skyo_flat_beta ]; } && FLAGS_GAME=skyo_flat8; FLAGS_GAME="${SKYO_FLAT_FLAGS_AS:-$FLAGS_GAME}"; GAME_REAL="$GAME"; GAME="$FLAGS_GAME"
# compile-time flag of the skyo_flat2 build (docs/FLAT_MODE.md): src/vr/vr_build_flags.h (not in git) says SKYO_FLAT2_BUILD 1 for that game name, 0 for every other; rewritten only when its content changes
FLAGS_H="$ROOT/src/vr/vr_build_flags.h"; WANT="#define SKYO_NEXT_BUILD 0
#define SKYO_HUD2_BUILD 0
#define SKYO_FLAT2_BUILD $([ "$GAME" = skyo_flat2 ] || [ "$GAME" = skyo_flat3 ] || [ "$GAME" = skyo_tex ] || [ "$GAME" = skyo_flat4 ] || [ "$GAME" = skyo_flat4b ] || [ "$GAME" = skyo_flat5 ] || [ "$GAME" = skyo_flat6 ] || [ "$GAME" = skyo_flat7 ] || [ "$GAME" = skyo_flat8 ] || [ "$GAME" = skyo_sun ] && echo 1 || echo 0)
#define SKYO_FLAT3_BUILD $([ "$GAME" = skyo_flat3 ] || [ "$GAME" = skyo_tex ] || [ "$GAME" = skyo_flat4 ] || [ "$GAME" = skyo_flat4b ] || [ "$GAME" = skyo_flat5 ] || [ "$GAME" = skyo_flat6 ] || [ "$GAME" = skyo_flat7 ] || [ "$GAME" = skyo_flat8 ] || [ "$GAME" = skyo_sun ] && echo 1 || echo 0)
#define SKYO_FLAT4_BUILD $([ "$GAME" = skyo_flat4 ] || [ "$GAME" = skyo_flat4b ] || [ "$GAME" = skyo_flat5 ] || [ "$GAME" = skyo_flat6 ] || [ "$GAME" = skyo_flat7 ] || [ "$GAME" = skyo_flat8 ] || [ "$GAME" = skyo_sun ] && echo 1 || echo 0)
#define SKYO_SUN_BUILD $([ "$GAME" = skyo_flat5 ] || [ "$GAME" = skyo_flat6 ] || [ "$GAME" = skyo_flat7 ] || [ "$GAME" = skyo_flat8 ] || [ "$GAME" = skyo_sun ] && echo 1 || echo 0)
#define SKYO_TEX_BUILD $([ "$GAME" = skyo_flat5 ] || [ "$GAME" = skyo_flat6 ] || [ "$GAME" = skyo_flat7 ] || [ "$GAME" = skyo_flat8 ] || [ "$GAME" = skyo_tex ] && echo 1 || echo 0)
#define SKYO_HITCH_BUILD $([ "$GAME" = skyo_flat5 ] || [ "$GAME" = skyo_flat6 ] || [ "$GAME" = skyo_flat7 ] || [ "$GAME" = skyo_flat8 ] && echo 1 || echo 0)
#define SKYO_FLAT6_BUILD $([ "$GAME" = skyo_flat6 ] || [ "$GAME" = skyo_flat7 ] || [ "$GAME" = skyo_flat8 ] && echo 1 || echo 0)
#define SKYO_SEA2_BUILD $([ "$GAME" = skyo_flat8 ] && echo 1 || echo 0)"
# B69: the beta name has the shipped features as built-in defaults and the PC OPTIONS menu paths (vr_next.h SKYO_BETA_BUILD; 2 = flat)
WANT="$WANT
#define SKYO_BETA_BUILD $([ "$GAME_REAL" = skyo_flat_beta ] && echo 2 || echo 0)"
[ "$(cat "$FLAGS_H" 2>/dev/null)" = "$WANT" ] || printf '%s\n' "$WANT" > "$FLAGS_H"
GAME="$GAME_REAL"
cd "$PNR"
if [ ! -d games/$GAME/vu1 ]; then
  SEED="${SKYO_FLAT_SEED:-}"
  if [ -z "$SEED" ]; then if [ -d games/skyo_vr/vu1 ]; then SEED=games/skyo_vr; else SEED=games/skyo_aot; fi; fi
  mkdir -p games/$GAME
  cp -r "$SEED/vu0" "$SEED/vu1" games/$GAME/
  : > games/$GAME/entries.txt
fi
# B98: the disc image: a hard link, or a verified copy where the file system has none (exFAT); also repairs a rerun after a failed copy
SEED="${SKYO_FLAT_SEED:-}"
if [ -z "$SEED" ]; then if [ -d games/skyo_vr/vu1 ]; then SEED=games/skyo_vr; else SEED=games/skyo_aot; fi; fi
. "$ROOT/tools/skyo_link_iso.sh"
skyo_link_iso "$SEED/disc.iso" games/$GAME/disc.iso || exit 1
[ -f games/$GAME/hotas.ini ] || cp "$ROOT/config/hotas.ini" games/$GAME/hotas.ini
# the same code caves as the VR build: head-steering cave (it also carries the widened clip words) and the far cave (docs/FAR_BUILD.md)
# SKYO_MINIMAP_PNACH=1: the minimap palette clamp (tools/pnr_patches/minimap_cave, docs/ALTITUDE.md): needs the runtime patch skyo_minimap_clamp.patch (kernel.cpp system call 0xE2)
# B68: skyo_flat_beta = the skyo_flat_sports build under a name no feature depends on (minimap clamp cave on by default, SKYO_MINIMAP_PNACH=0 = off; speed cave on); docs/BETA_BUILD.md
[ "$GAME" = skyo_flat_beta ] && SKYO_MINIMAP_PNACH="${SKYO_MINIMAP_PNACH:-1}"
MM=(); [ "${SKYO_MINIMAP_PNACH:-0}" = 1 ] && MM=(--pnach "$ROOT/tools/pnr_patches/minimap_cave/SLUS-20134_CD213E68.pnach")
# B66: the body-velocity clamp cave (tools/pnr_patches/speed_cave, runtime patch skyo_speed_cap.patch): the *sports builds (or SKYO_SPEED_PNACH=1)
[ "${SKYO_SPEED_PNACH:-0}" = 1 ] || case "$GAME" in *sports*|skyo_flat_beta) SKYO_SPEED_PNACH=1;; esac
[ "${SKYO_SPEED_PNACH:-0}" = 1 ] && MM+=(--pnach "$ROOT/tools/pnr_patches/speed_cave/SLUS-20134_CD213E68.pnach")
# B79: the pause cave (tools/pnr_patches/pause_cave, runtime patch skyo_pause_step.patch, kernel.cpp system call 0xE4): on by default for skyo_flat_beta, SKYO_PAUSE_PNACH=0 = off
[ "$GAME" = skyo_flat_beta ] && SKYO_PAUSE_PNACH="${SKYO_PAUSE_PNACH:-1}"
[ "${SKYO_PAUSE_PNACH:-0}" = 1 ] && MM+=(--pnach "$ROOT/tools/pnr_patches/pause_cave/SLUS-20134_CD213E68.pnach")
# B103: the QOL cave (tools/pnr_patches/qol_cave, runtime patch skyo_qol.patch, docs/QOL.md): EXIT item on the title menu and the skipped replay-save screen; on by default for skyo_flat_beta, SKYO_QOL_PNACH=0 = off
[ "$GAME" = skyo_flat_beta ] && SKYO_QOL_PNACH="${SKYO_QOL_PNACH:-1}"
[ "${SKYO_QOL_PNACH:-0}" = 1 ] && MM+=(--pnach "$ROOT/tools/pnr_patches/qol_cave/SLUS-20134_CD213E68.pnach")
bash scripts/port.sh "$GAME" games/$GAME/disc.iso --native-only --no-explore \
  --pnach "$ROOT/tools/pnr_patches/steer_cave/SLUS-20134_CD213E68.pnach" --pnach "$ROOT/tools/pnr_patches/far_cave/SLUS-20134_CD213E68.pnach" "${MM[@]}"

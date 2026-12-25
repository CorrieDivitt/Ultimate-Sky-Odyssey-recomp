#!/usr/bin/env bash
# Linux build of the offline renderer test (src/vr/vr_replay.cpp): draws recorded fields offscreen, without the game or a headset.
# Needs clang++ and the Vulkan loader (libvulkan.so.1). Installs and downloads nothing.
#   SKYO_PNR_DIR=<patched ps2-native-recomp tree> [OUT=<dir>] bash tools/linux/build_replay.sh
# Optional: SKYO_OPENXR_INCLUDE, SKYO_VULKAN_INCLUDE (header folders), CXX, JOBS_FLAGS (e.g. -O1).
# Then:  SKYO_VR=1 SKYO_VR_OFFSCREEN=1 SKYO_VR_DUMP=<outdir> SKYO_SETTINGS_FILE=none <OUT>/vr_replay <tapdir> <field> ...
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
V="$ROOT/src/vr"
P="${SKYO_PNR_DIR:?set SKYO_PNR_DIR to the patched ps2-native-recomp tree}"
OUT="${OUT:-$ROOT/build/linux_replay}"
XR="${SKYO_OPENXR_INCLUDE:-$ROOT/external/openxr/include}"
[ -d "$XR/openxr" ] || { echo "no OpenXR headers at $XR (set SKYO_OPENXR_INCLUDE)"; exit 2; }
VK="${SKYO_VULKAN_INCLUDE:-/usr/include}"
[ -f "$VK/vulkan/vulkan.h" ] || { echo "no Vulkan headers at $VK (set SKYO_VULKAN_INCLUDE)"; exit 2; }
mkdir -p "$OUT/inc"
# only the two header folders, so that a Windows SDK include folder or /usr/include cannot bring in anything else
ln -sfn "$VK/vulkan" "$OUT/inc/vulkan"
ln -sfn "$VK/vk_video" "$OUT/inc/vk_video"
LIBVK="${SKYO_LIBVULKAN:--l:libvulkan.so.1}"
FLAGS=(-std=gnu++20 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers ${JOBS_FLAGS:--O1}
       -DSKYO_VR_BUILD -DPS2_GPU -I"$P/runtime/include" -I"$P/runtime/src" -I"$V" -I"$XR" -I"$OUT/inc")
OBJS=()
for src in "$V/vr_bridge.cpp" "$V/vr_mesh.cpp" "$V/vr_render.cpp" "$V/vr_replay.cpp" "$V/vr_xr_none.cpp" "$ROOT/tools/linux/vr_replay_stubs.cpp" \
           "$P/runtime/src/blocklog.cpp" "$P/runtime/src/skyo_diag.cpp" "$P/runtime/src/os.cpp"; do
    o="$OUT/$(basename "${src%.cpp}").o"
    echo "compile $(basename "$src")"
    "${CXX:-clang++}" "${FLAGS[@]}" -c "$src" -o "$o" 2> "${o%.o}.log" || { grep -m20 "error" "${o%.o}.log"; exit 1; }
    OBJS+=("$o")
done
"${CXX:-clang++}" "${OBJS[@]}" "$LIBVK" -lpthread -o "$OUT/vr_replay"
echo "built $OUT/vr_replay"

#!/usr/bin/env bash
# Builds the flat_window spike with the toolchain and link line of src/vr/build_replay.sh and spikes/xr_coexist/build.sh. Run from Git Bash.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
CXX="${CXX:-$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin/x86_64-w64-mingw32-clang++.exe}"
WGPU="$ROOT/external/ps2-native-recomp/third_party/wgpu-native"
VK="${VULKAN_SDK:-C:/VulkanSDK/1.4.363.1}"
OUT="$ROOT/build/inv_win"
mkdir -p "$OUT"
"$CXX" -std=c++20 -O2 -Wall -o "$OUT/flat_window.exe" "$HERE/main.cpp" -I"$WGPU/include" -I"$VK/Include" "$WGPU/lib/libwgpu_native.a" "$VK/Lib/vulkan-1.lib" \
  -static -lws2_32 -luserenv -lntdll -lsynchronization -lpthread -ladvapi32 -lshlwapi -lpathcch -lole32 -loleaut32 -lbcrypt -ld3dcompiler -lopengl32 -lgdi32 -luser32 -lwinmm -lm
echo "built $OUT/flat_window.exe"

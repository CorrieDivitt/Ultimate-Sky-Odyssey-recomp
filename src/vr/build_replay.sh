#!/usr/bin/env bash
# Builds src/vr's offline test harness (vr_replay.exe) with the llvm-mingw clang that PNR uses. Run from Git Bash.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
CXX="${CXX:-$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin/x86_64-w64-mingw32-clang++.exe}"
XR="$ROOT/external/openxr"
VK="${VULKAN_SDK:-C:/VulkanSDK/1.4.363.1}"
OUT="$ROOT/build/vr_replay"
mkdir -p "$OUT"
"$CXX" -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -o "$OUT/vr_replay.exe" "$HERE/vr_replay.cpp" "$HERE/vr_bridge.cpp" "$HERE/vr_mesh.cpp" "$HERE/vr_render.cpp" \
  -I"$HERE" -I"$XR/include" -I"$VK/Include" "$XR/lib/libopenxr_loader.a" "$VK/Lib/vulkan-1.lib" \
  -static -lws2_32 -luserenv -lntdll -lsynchronization -lpthread -ladvapi32 -lshlwapi -lpathcch -lole32 -loleaut32 -lbcrypt -lgdi32 -luser32 -lm
echo "built $OUT/vr_replay.exe"

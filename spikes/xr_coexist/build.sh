#!/usr/bin/env bash
# Builds the xr_coexist spike with the llvm-mingw clang that PNR uses (docs/PNR_TRIAL.md). Run from Git Bash.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$HERE/../.."
CXX="${CXX:-$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin/x86_64-w64-mingw32-clang++.exe}"
WGPU="$ROOT/external/ps2-native-recomp/third_party/wgpu-native"
XR="$ROOT/external/openxr"
VK="${VULKAN_SDK:-C:/VulkanSDK/1.4.363.1}"
OUT="$ROOT/build/spikes/xr_coexist"
mkdir -p "$OUT"
"$CXX" -std=c++20 -O2 -o "$OUT/xr_coexist.exe" "$HERE/main.cpp" \
  -I"$WGPU/include" -I"$XR/include" -I"$VK/Include" \
  "$XR/lib/libopenxr_loader.a" "$WGPU/lib/libwgpu_native.a" "$VK/Lib/vulkan-1.lib" \
  -static -lws2_32 -luserenv -lntdll -lsynchronization -lpthread -ladvapi32 -lshlwapi -lpathcch -lole32 -loleaut32 -lbcrypt -ld3dcompiler -lopengl32 -lgdi32 -luser32 -lm
echo "built $OUT/xr_coexist.exe"

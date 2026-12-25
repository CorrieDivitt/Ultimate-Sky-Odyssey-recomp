#!/usr/bin/env bash
# Linux (B181): the key-table test and the window test (test_keys.cpp, test_window.cpp). No game, no generated code; the window is hidden.
#   SKYO_PNR_DIR=<patched tree> SKYO_PNR_BUILD=<its CMake build folder, configured with SKYO_VR_DIR, wgpu-native and any PS2_GENERATED folder> bash tools/linux/test_window.sh
# Installs and downloads nothing. SDL_VIDEODRIVER=x11|wayland picks the window system.
# The window is hidden, except with PS2_WINDOW_HIDDEN=0. On Wayland use 0: a hidden surface gets no frame callbacks, so the present call never returns.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
P="${SKYO_PNR_DIR:?set SKYO_PNR_DIR to the patched ps2-native-recomp tree}"
B="${SKYO_PNR_BUILD:?set SKYO_PNR_BUILD to its CMake build folder}"
OUT="${OUT:-$B/skyo_tests}"
mkdir -p "$OUT"
CXX="${CXX:-clang++}"
SDLFLAGS=$(sdl2-config --cflags)

"$CXX" -std=gnu++20 -Wall -Wextra $SDLFLAGS -I"$ROOT/src/vr" "$ROOT/tools/linux/test_keys.cpp" $(sdl2-config --libs) -o "$OUT/test_keys"
"$OUT/test_keys"

H=CMakeFiles/ps2run.dir/host
OBJS=("$H/window.cpp.o" "$H/keymap.cpp.o" "$H/quickmenu.cpp.o" "$H/stretch.cpp.o")
ninja -C "$B" -j "${JOBS:-6}" ps2runtime "${OBJS[@]}" > "$OUT/ninja.log"
"$CXX" -std=gnu++20 $SDLFLAGS -I"$P/host" -I"$P/runtime/include" -I"$ROOT/src/vr" -c "$ROOT/tools/linux/test_window.cpp" -o "$OUT/test_window.o"
(cd "$B" && "$CXX" "$OUT/test_window.o" "${OBJS[@]}" libps2runtime.a "$(sed -n 's/^PS2_WGPU_DIR:PATH=//p' CMakeCache.txt)/lib/libwgpu_native.a" \
    $(sdl2-config --libs) -lvulkan -ldl -lpthread -lm -o "$OUT/test_window")

cd "$OUT"
SKYO_VR=1 SKYO_FLAT=1 SKYO_SETTINGS_FILE=none PS2_WINDOW_HIDDEN="${PS2_WINDOW_HIDDEN:-1}" PS2_MUTE=1 PS2_REAL_PADS=0 SKYO_FLAT_W=800 SKYO_FLAT_H=450 timeout -s KILL 30 ./test_window > window.log 2>&1 && rc=0 || rc=$?
grep -E "skyo-flat\] (window handle|Vulkan device|swapchain |shutdown:|pacing)|renderer failed|SDL|\[test\]|test-window" window.log || true
echo "window test: exit code $rc (log $OUT/window.log)"
[ $rc = 0 ] || exit $rc
SKYO_VR=1 SKYO_FLAT=0 SKYO_SETTINGS_FILE=none timeout -s KILL 30 ./test_window > vr.log 2>&1 && rc=0 || rc=$?
grep -E "OpenXR|VR is off|renderer (failed|thread finished)" vr.log || true
echo "VR message test: exit code $rc (log $OUT/vr.log)"
exit $rc

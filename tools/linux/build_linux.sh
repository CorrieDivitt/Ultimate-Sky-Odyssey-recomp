#!/usr/bin/env bash
# Linux: builds the flat-screen version from your own USA disc image. Step by step: docs/LINUX.md.
#   bash tools/linux/build_linux.sh "/path/to/Sky Odyssey (USA).iso"
# It does what the Windows installer does for the flat version: gets the recompiler at its pinned commit and applies our patches, records the
# game's vector programs from your disc (one run without a window), then builds. The disc image is linked, never copied or changed.
# A second run keeps what is already done. Variables (all optional):
#   SKYO_PNR_DIR      where the patched recompiler goes (default external/ps2-native-recomp)
#   SKYO_PNR_SOURCE   a clone of ps2-native-recomp you already have, instead of downloading it
#   SKYO_WGPU_DIR     a wgpu-native folder (include, lib) you already have, instead of downloading it
#   SKYO_OPENXR_DIR   the folder that holds include/openxr/openxr.h (default external/openxr, else /usr)
#   PS2_JOBS          parallel compile jobs (default: ninja's choice; lower it if the PC runs out of memory)
#   SKYO_SKIP_MD5=1   do not check the disc image's MD5
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
GAME=skyo_flat_beta
say() { echo "== [linux] $*"; }
die() { echo "[linux] $*" >&2; exit 1; }

[ "$(uname -s)" = Linux ] || die "this script is for Linux; on Windows use the installer (docs/BETA_TESTERS.md)"
[ $# = 1 ] || die "usage: bash tools/linux/build_linux.sh /path/to/your/disc.iso"
[ -f "$1" ] || die "no such file: $1"
case "$1" in *.iso|*.ISO) ;; *) die "the disc image must be an .iso file" ;; esac
ISO="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"

# the pins and the patch list are the Windows installer's own (tools/beta/beta_common.ps1)
beta() { tr -d '\r' < "$ROOT/tools/beta/beta_common.ps1"; }
BASE="$(beta | sed -n "s/^ *PnrBase *= *'\([0-9a-f]*\)'.*/\1/p")"
URL="$(beta | sed -n "s/^ *PnrUrl *= *'\([^']*\)'.*/\1/p")"
ISO_SIZE="$(beta | sed -n "s/^ *IsoSize *= *\([0-9]*\).*/\1/p")"
ISO_MD5="$(beta | sed -n "s/^ *IsoMd5 *= *'\([0-9a-f]*\)'.*/\1/p")"
PATCHES="$(beta | sed -n "/^ *Patches *= *@(/,/) *$/p" | grep -oE "'skyo_[a-z0-9_]+'" | tr -d "'")"
[ -n "$BASE" ] && [ -n "$URL" ] && [ -n "$PATCHES" ] || die "cannot read the pins in tools/beta/beta_common.ps1"

PNR="${SKYO_PNR_DIR:-$ROOT/external/ps2-native-recomp}"
XR="${SKYO_OPENXR_DIR:-}"
if [ -z "$XR" ]; then if [ -f "$ROOT/external/openxr/include/openxr/openxr.h" ]; then XR="$ROOT/external/openxr"; else XR=/usr; fi; fi
WGPU="$PNR/third_party/wgpu-native"

# ---- what is needed: report everything that is missing at once
miss=()
for tool in git clang++ cmake ninja python3 sdl2-config md5sum; do command -v "$tool" > /dev/null || miss+=("the program '$tool'"); done
[ -f /usr/include/vulkan/vulkan.h ] || [ -n "${VULKAN_SDK:-}" ] || miss+=("the Vulkan headers (package libvulkan-dev)")
[ -f "$XR/include/openxr/openxr.h" ] || miss+=("the OpenXR headers: $XR/include/openxr/openxr.h (package libopenxr-dev, or set SKYO_OPENXR_DIR)")
if [ ! -f "$WGPU/lib/libwgpu_native.a" ] && [ -z "${SKYO_WGPU_DIR:-}" ]; then
  command -v unzip > /dev/null || miss+=("the program 'unzip' (for the wgpu-native download)")
  command -v curl > /dev/null || miss+=("the program 'curl' (for the wgpu-native download)")
fi
if [ ${#miss[@]} -gt 0 ]; then printf '[linux] missing: %s\n' "${miss[@]}" >&2; die "install what is listed (docs/LINUX.md, step 1), then run this again"; fi

# ---- the disc
[ "$(stat -L -c %s "$ISO")" = "$ISO_SIZE" ] || die "this is not the expected USA disc image (size is not $ISO_SIZE bytes)"
if [ "${SKYO_SKIP_MD5:-0}" != 1 ]; then
  say "checking the disc image"
  [ "$(md5sum < "$ISO" | cut -d' ' -f1)" = "$ISO_MD5" ] || die "this is not the expected USA disc image (MD5 is not $ISO_MD5)"
fi

# ---- the recompiler with our patches
# Some patch files mix LF and CRLF lines. The recompiler's files are LF in git, so on Linux a CR left in a patch makes git apply fail:
# each patch is applied from a stream without the CRs. The patch files themselves are not changed (Windows uses them as they are).
list=()
for p in $PATCHES; do list+=("$ROOT/tools/pnr_patches/$p.patch"); done
list+=("$ROOT/tools/linux/skyo_linux_mem.patch")
for f in "${list[@]}"; do [ -f "$f" ] || die "a patch file is missing: $f"; done
KEY="$BASE $(cat "${list[@]}" | tr -d '\r' | md5sum | cut -d' ' -f1)"
# B231 (as B227 in tools/beta/build_beta.ps1): the flat game keeps the player's HUD layout (PC OPTIONS, page HUD) and view lock in its working folder, which
# is the recompiler folder: before you are told to delete it they are copied to saves/, and put back into the new one.
OWN=(skyo_vr_hud.ini skyo_vr_viewlock.ini)
save_own() {
  local n
  for n in "${OWN[@]}"; do
    [ -f "$PNR/$n" ] || continue
    mkdir -p "$ROOT/saves" && cp -f "$PNR/$n" "$ROOT/saves/keep_flat_$n" && say "copied your $n to saves/keep_flat_$n"
  done
}
restore_own() {
  local n
  for n in "${OWN[@]}"; do
    [ -f "$ROOT/saves/keep_flat_$n" ] && [ ! -e "$PNR/$n" ] || continue
    mv "$ROOT/saves/keep_flat_$n" "$PNR/$n" && say "kept your $n"
  done
}
if [ "$(cat "$PNR/.skyo_linux_patched" 2> /dev/null)" != "$KEY" ]; then
  [ ! -e "$PNR" ] || save_own
  [ ! -e "$PNR" ] || die "$PNR exists but is not patched for this version: delete or rename it, then run this again"
  say "getting ps2-native-recomp ${BASE:0:7}"
  mkdir -p "$(dirname "$PNR")"
  git -c safe.directory='*' clone --quiet --no-checkout -c core.autocrlf=false "${SKYO_PNR_SOURCE:-$URL}" "$PNR"
  git -C "$PNR" -c advice.detachedHead=false checkout --quiet "$BASE"
  say "applying ${#list[@]} patches"
  for f in "${list[@]}"; do
    sed 's/\r$//' "$f" | git -C "$PNR" apply --whitespace=nowarn - || die "patch failed: $(basename "$f") (delete $PNR before the next try)"
  done
  printf '%s\n' "$KEY" > "$PNR/.skyo_linux_patched"
fi

restore_own   # also puts back what a run that stopped half way left in saves/

if [ ! -f "$WGPU/lib/libwgpu_native.a" ]; then
  if [ -n "${SKYO_WGPU_DIR:-}" ]; then
    say "copying wgpu-native"
    mkdir -p "$WGPU" && cp -r "$SKYO_WGPU_DIR/." "$WGPU/"
  else
    say "downloading wgpu-native (checked against the recompiler's pinned SHA-256)"
    (cd "$PNR" && sh scripts/fetch_wgpu.sh)
  fi
  [ -f "$WGPU/lib/libwgpu_native.a" ] || die "no $WGPU/lib/libwgpu_native.a"
fi

# ---- the game's vector programs (vu0, vu1): they are game data, so each player records them from the own disc
AOT="$PNR/games/skyo_aot"
if [ ! -f "$AOT/.skyo_recorded" ]; then
  say "translating the game and recording its vector programs (runs it once without a window; several minutes)"
  (cd "$PNR" && env -u SKYO_VR_DIR -u SKYO_RA_SOURCES bash scripts/port.sh skyo_aot "$ISO" --native-only)
  n=$(find "$AOT/vu1" -name '*.bin' | wc -l)
  [ "$n" -gt 10 ] || die "the recording run made only $n vector programs: see $AOT/explore.log"
  say "making the vector programs that the run does not reach"
  python3 -I "$ROOT/tools/vu_aot_synth.py" "$AOT/disc/SLUS_201.34" "$AOT/vu1" "$AOT/vu1" "--entries=$ROOT/tools/vu_aot_entries.txt" > "$AOT/synth.log"
  : > "$AOT/.skyo_recorded"
fi

# ---- the flat build
say "building the flat version ($GAME)"
mkdir -p "$PNR/games/$GAME"
ln -sfn "$ISO" "$PNR/games/$GAME/disc.iso"
env -u SKYO_RA_SOURCES SKYO_FLAT_GAME="$GAME" SKYO_FLAT_PNR="$PNR" SKYO_FLAT_SEED="$AOT" SKYO_OPENXR_DIR="$XR" bash "$ROOT/tools/build_skyo_flat.sh"
[ -x "$PNR/build/native-$GAME/ps2run" ] || die "the build made no program"
say "not made by this script: the far land, and with it the forests (docs/LINUX.md)"
say "done. Start the game with:  bash tools/linux/play_linux.sh"

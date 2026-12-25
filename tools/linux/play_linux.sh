#!/usr/bin/env bash
# Linux: starts the flat-screen version built by tools/linux/build_linux.sh (docs/LINUX.md).
#   bash tools/linux/play_linux.sh [--fullscreen] [more ps2run options]
# Variables (optional): SKYO_PNR_DIR (as at build time), SKYO_CARD (memory card file), SKYO_FLAT_W, SKYO_FLAT_H (window size).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PNR="${SKYO_PNR_DIR:-$ROOT/external/ps2-native-recomp}"
GAME=skyo_flat_beta
[ -x "$PNR/build/native-$GAME/ps2run" ] || { echo "no program in $PNR: build first (bash tools/linux/build_linux.sh <disc.iso>)" >&2; exit 1; }
mode=--window
if [ "${1:-}" = --fullscreen ]; then mode=--fullscreen; shift; fi
CARD="${SKYO_CARD:-$ROOT/saves/skyo_linux.ps2}"
mkdir -p "$(dirname "$CARD")"
CARD="$(cd "$(dirname "$CARD")" && pwd)/$(basename "$CARD")"
export SKYO_FLAT=1 SKYO_FLAT_W="${SKYO_FLAT_W:-1280}" SKYO_FLAT_H="${SKYO_FLAT_H:-720}"
cd "$PNR"
exec "build/native-$GAME/ps2run" "games/$GAME/patched/SLUS_201.34" --disc "games/$GAME/disc.iso" $mode --game-dir "games/$GAME" \
  --memcard "$CARD" --patches "games/$GAME/patches.txt" "$@"

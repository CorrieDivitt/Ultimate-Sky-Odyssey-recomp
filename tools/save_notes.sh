#!/usr/bin/env bash
# Saves the working notes into their own git repo, build/notes.git, which has no remote and stays on this PC.
# Run from Git Bash:  bash tools/save_notes.sh "message"
set -euo pipefail
cd "$(dirname "$0")/.."
G=(git --git-dir=build/notes.git --work-tree=.)
[ -d build/notes.git ] || git init -q --bare build/notes.git
shopt -s nullglob
"${G[@]}" add -f CLAUDE.md .claude docs/HYPOTHESES*.md docs/HANDOFF*.md docs/TRACKER.md docs/GO_PUBLIC.md docs/OWNER_FLIGHT_RUN1.md docs/dashboard.html 2>/dev/null
if "${G[@]}" diff --cached --quiet; then echo "Notes: nothing new to save."; exit 0; fi
"${G[@]}" -c core.hooksPath=/dev/null commit -q -m "${1:-Save notes}"
"${G[@]}" log --oneline -1

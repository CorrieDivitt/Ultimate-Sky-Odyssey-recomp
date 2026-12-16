# AOT coverage: can a run need no clang and do no run-time compile? (2026-12-12)

Question (Skeptic 4 kill criterion (c)): "code compiled at run time can't be removed by an AOT/explore pass".
Verdict: **(c) is NOT tripped.** Run-time compiling can be switched off, everything recorded so far folds into the AOT build,
and the attract demo ran with 0 VU1 programs outside the build. Not proven: full static coverage of VU1 jump targets (see "Gaps").
OBSERVED unless marked INFERRED.

## How PNR does it (code, b33a00b)
- Switches: `PS2_VU_LIVE=0` and `PS2_EE_LIVE=0` turn the run-time compilers off (`host/main.cpp:1002-1031`; both are on by default
  only in a window). With VU live off, a VU1 program the build lacks runs in the **interpreter** (correct, slower); clang is never looked for.
- Clang lookup (`runtime/src/live_build.cpp:336-352`): `PS2_VU_CXX`, `compiler\` next to the exe, then **`PS2_LIVE_DEFAULT_CXX` = the absolute
  path of the compiler the runner was built with** (`CMakeLists.txt:136`), then `CXX`, then PATH. So stripping PATH alone does NOT hide clang
  on this PC; the switch is the reliable way.
- VU1 program key = hash of the code reachable from the entry (`runtime/src/vu_micro.cpp:1409-1410`), not the whole 16 KB.
  vurecomp recomputes the VU1 key from the file content (`recomp/vurecomp_gen.cpp:1333`), so the file name's key is only a label.
- Fold-back path: a window run records every VU1/VU0 program the build lacks into `games\<game>\vu1|vu0` (`host/main.cpp:972-981`);
  `port.sh <game> <iso> --no-explore` compiles that folder into the build (`scripts/port.sh` step 5). The vu1-live DLL cache is never
  fed back; the .bin recordings are.
- VU0 is never live-compiled (`vurecomp_gen.cpp:1328`, "unsupported VU0 live-library request"); 5 VU0 programs are interpreter-only by
  design ("unsupported control flow or pipeline plan").
- EE: `entries.txt` is empty in skyo and skyo_tap; explore found 0 new entry points; `windows.py` lists no code windows (no
  "code windows" line in `build\pnr\port_aot.log`); ee-live translated nothing in any run. INFERRED: the EE code is fully static.

## Static enumeration vs recordings (tools\vu_bin_images.py, tools\vu_aot_synth.py)
74 distinct VU1 recordings (games\skyo, skyo_tap, skyo_camE) are only **7 distinct 16 KB images**:
| image | resident overlays (docs\VU_OVERLAYS.md groups) | recorded entries |
|---|---|---|
| 0e832963 | group 1 (ovl 0-7) + stub 29 @0x3fe0 | 30 |
| cf486352 | group 2 (8-15) + 29 | 21 |
| 381cc06f, 50698396, 9de8227e | group 4 (18-25) + 29 (differ in residue above 0x3d98) | 13 + 2 + 2 |
| b21f5a08 | group 9 (34-35) + 29, rest zero | 4 (0000 0078 0878 3FE0) |
| 517288cf | group 10 (36-37) + 29, rest zero | 2 (0078 0878) |
- **Groups 5, 7, 8, 11 were never seen in any run.** Group 3 is VU0.
- Of the 68 group 1/2/4 entries, only 3 are E-bit program starts or MSCAL targets and 3 are IADDIU-from-vi0 constants; the rest are
  **JR targets taken from data** (tables uploaded by the EE). So the entry set can NOT be derived from `.vutext` alone.
- Synthesized for the build: each VU1 group image on zeroed memory + stub, at every E-bit start, MSCAL target and recorded entry
  (111 images), so groups 5/7/8/11 have at least their program starts compiled. INFERRED: a synthesized program is used only when the
  same reachable code runs (key match), so it cannot change behaviour.

## Build (separate dirs; native-skyo, _tap, _sharp, _camE untouched)
`games\skyo_aot\`: hard link of `games\skyo\disc.iso`, union of all vu1/vu0 recordings + the 111 synthesized, empty entries.txt.
```bash
# Git Bash
cd "/f/Sky Odyssey/external/ps2-native-recomp"
export PATH="$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin:$PATH" CXX=x86_64-w64-mingw32-clang++.exe
bash scripts/port.sh skyo_aot games/skyo_aot/disc.iso --native-only --no-explore > "/f/Sky Odyssey/build/pnr/port_aot.log" 2>&1
```
Result: `182 VU programs, 81 of them jump targets`; runner says `compiled in: 173 VU1 programs, 9 VU0 programs` (was 58 recorded VU1 before).
All 74 recorded keys appear in `generated\skyo_aot\vu1_*.cpp` (grep, 0 missing). Exe: `build\native-skyo_aot\ps2run.exe`.
Side effect: port.sh rebuilt 3 files of the SHARED runtime `build\runtime-native-3903301636` (sources had changed since its last build).

## Runs (PATH stripped of llvm/mingw/clang, `PS2_VU_LIVE=0 PS2_EE_LIVE=0`, fresh `PS2_VU_RECORD`/`PS2_VU0_RECORD` dirs = miss detectors)
| run | dir | result |
|---|---|---|
| window, 9000 frames | `build\aot_run\` | **closed by a window-close event at frame 4288** (not my timeout; not by me). Before that: 0 VU1 misses, 0 interpreted VU1 calls in frames.txt; OP movie frames 900-3600 at ~22 ms/frame (~45 fps), boot/title 16.7 ms. VU0 rec: 1 (an interpreter-only one). |
| window, 10000 frames | `build\aot_run2\` | closed by a window-close event at frame 878 (~15 s). 0 misses. |
| headless, 7800 frames | `build\aot_run3\` | ran to the limit in 87 s. **0 VU1 recordings** (no program outside the build), no `vu-live`/`ee-live` line, no misses.txt, no EE halt. VU0 rec: the 4 known interpreter-only programs. Shots 6600-7800: attract demo, red triplane over canyon/grass, "Demonstration" caption, renders normally. |
| headless, all VU1 interpreted | `build\aot_run4_interp\` | `PS2_VU_INTERPRET=1`: 7800 frames in **300 s (~26 frames/s)** vs 87 s compiled (same frame count, same `[pace]` line, so same game path). Bound on the cost of a VU1 miss: correct but ~3.4x slower overall; a missed heavy flight program would likely drop below 60 fps (INFERRED, not split per segment). |

60 fps in a window was NOT measured for the demo (both window runs were closed early). Headless GPU ran ~90 frames/s unpaced.

## Gaps (what the attract demo does not cover)
- Player flight (cockpit/HUD, other planes, missions, free flight, weather, night, replays, menus beyond the title): the 16 programs
  live-compiled in earlier window runs (title/menus/briefing/first player flight) ARE now in the build, but no player-flight run of this build was made.
- Groups 5, 7, 8, 11 and any JR target not yet recorded: would run in the interpreter, not need clang, but may cost speed (row aot_run4_interp).

## Owner check (one question: does player flight record any VU1 program and stay at 60 fps?)
```powershell
Set-Location "F:\Sky Odyssey\external\ps2-native-recomp"
New-Item -ItemType Directory -Force "F:\Sky Odyssey\build\aot_owner\vu1","F:\Sky Odyssey\build\aot_owner\vu0" | Out-Null
$env:PS2_VU_LIVE="0"; $env:PS2_EE_LIVE="0"
$env:PS2_VU_RECORD="F:\Sky Odyssey\build\aot_owner\vu1"; $env:PS2_VU0_RECORD="F:\Sky Odyssey\build\aot_owner\vu0"
$env:PS2_FRAME_LOG="F:\Sky Odyssey\build\aot_owner\frames.txt"
.\build\native-skyo_aot\ps2run.exe --disc games/skyo_aot/disc.iso --window --game-dir games/skyo_aot --memcard games/skyo_aot/skyo_aot.ps2
Remove-Item Env:PS2_VU_LIVE,Env:PS2_EE_LIVE,Env:PS2_VU_RECORD,Env:PS2_VU0_RECORD,Env:PS2_FRAME_LOG
```
Look for: files in `build\aot_owner\vu1` after 2+ minutes of player flight (0 = full AOT for that flight), and the fps in the window title.
Any file there is folded in by copying it to `games\skyo_aot\vu1` and running the port.sh line above again.

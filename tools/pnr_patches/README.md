# Patches to ps2-native-recomp

Base: exoteric33/ps2-native-recomp commit b33a00b (MIT).

- `skyo_trial_and_tap.patch`: two build fixes (PNR_TRIAL: a PS2_GPU ifdef in system.cpp, and linking synchronization in CMakeLists.txt), plus the SKYO_TAP primitive/texture/camera tap.
  The tap is OFF unless the env vars SKYO_TAP / SKYO_TAP_CAM are set. See docs\TAP_PROTOTYPE.md and docs\CAMERA_SOURCE.md.
  Measure mode (2026-12-12): SKYO_TAP_NODUMP=1 (with SKYO_TAP set) captures prims + texture snapshots + RAM camera words into memory only,
  every field, no files; SKYO_TAP_STATS=<n> prints a timing summary every n fields (default 600), SKYO_TAP_TIMES=<file> one line per field.
  Off unless those env vars are set. See docs\TAP_COST_GPU.md.
  Texture cache (2026-12-12): SKYO_TAP_SHADOW=1 (with SKYO_TAP set) in default GPU mode only (PS2_GS unset): host->local uploads and
  CLUT loads go to a lazy CPU shadow keyed per 256-byte GS block by a content hash; texture snapshots use a persistent content-keyed cache
  plus a one-entry memo. Adds a `[skyo-tap] shadow` stats line and a 6th column (shadow ms) to SKYO_TAP_TIMES. Off unless those env vars
  are set. See docs\TAP_TEXCACHE.md.
  Feedback counter (2026-12-12): SKYO_TAP_FEEDBACK=1 (with SKYO_TAP set) flags prims whose TEX0 range (TBP0 + TBW x TH pages) overlaps a FRAME
  range drawn in this or the previous field, or DISPFB1/2. Counted every field; stderr `[skyo-fb] field ...` per field with any,
  `[skyo-fb] new kind ...` per new (ALPHA, PRIM type, TBP0), `[skyo-fb] summary ...` every SKYO_TAP_STATS fields; byte 6 of the prim record = 1.
  Off unless those env vars are set. See docs\FEEDBACK_PRIMS.md.
  Field jitter fix (2026-12-12): SKYO_FIELD_FIX=1 (any value but 0) records, per FRAME base, the XYOFFSET Y fraction of the last shape drawn
  there (gs.cpp kick), and the display pass (gs.wgsl `display`, bits 8+ of param 7) moves a halved field down by fraction x scale / 16 inner
  rows (rounded down: 0 at 1x). Removes the 2x up/down bounce from the game's half-line field offset. stderr `[skyo-field]` for the first 8
  shown buffers. Off unless set; with it off the pictures are bit-identical to before. Touches gs.cpp, gpu.hpp, gpu.cpp, gs.wgsl.
  See docs\PNR_FIELD_JITTER.md. Build dir: build\native-skyo_sharp.
  Camera log + yaw switch (2026-12-12): SKYO_CAMLOG=<file> turns on the write watch on the view matrix 0x57A600..0x57A63F without printing
  each write (memory.cpp watch_hit): per frame the distinct (ra, pc) of the writes; a line only when that set changes, a line per change of
  the camera mode word 0x283FC0 (read at vblank), and a status line every 600 frames (mode, yaw word, row 0 of 0x57A600). Ignored while
  PS2_WATCH is set. SKYO_CAME_YAW=<rad> writes that float to 0x225774 at every vblank (system.cpp vblank -> skyo_camlog_vblank); only the
  yaw-word variant of camera test E (`camE_yawword\SLUS-20134_CD213E68.pnach`, cave loads f12 from 0x225774, default 0.5) reads it.
  Both off unless set. Note: with SKYO_CAMLOG set every guest store takes the watched path (slower). See docs\CAM_E_FIRSTPERSON.md.
  Build dir: build\native-skyo_camE_gpu (game dir games\skyo_camE_gpu).

Apply with: `git -C external\ps2-native-recomp apply ..\..\tools\pnr_patches\skyo_trial_and_tap.patch`
  VR feed (2026-12-12, docs\SLICE_STEP1.md): SKYO_VR=1 (only in builds made with SKYO_VR_DIR=<repo>\src\vr, which CMakeLists.txt then compiles into the
  runtime with SKYO_VR_BUILD) implies SKYO_TAP=mem + SKYO_TAP_NODUMP + SKYO_TAP_SHADOW + SKYO_TAP_FEEDBACK (gs.cpp skyo_getenv), starts the renderer thread of
  src\vr (own OpenXR/Vulkan thread, never the window thread), sends each new texture (content hash, RGBA) and, at the end of every field, the field's
  248-byte prim records + the camera words read at vblank f+1 to src\vr\vr_bridge.h. Without SKYO_VR_BUILD or without SKYO_VR the code is not compiled /
  not run (same pictures as before). Build: `bash tools\build_skyo_vr.sh` -> build\native-skyo_vr (game dir games\skyo_vr, copy of skyo_aot).
  Menu at frame 0 + Guide (2026-12-12, docs\SLICE_STEP1.md): gpu.cpp present_again(): with nothing presented yet and SKYO_VR=1 or SKYO_MENU_EARLY=1, it presents a
  black surface with the quick-menu overlay (encode_present skips the blit; log `[skyo-vr] menu shown on a black surface`); otherwise unchanged. host\window.cpp: with SKYO_VR=1
  the controller's Guide button does not open the quick menu (log `[skyo-vr] Guide button ignored (frame N) from "<name>" (type, GUID, instance)`); F1 and Select+Start still do.
  With SKYO_VR=1 each controller taken at start is logged `[skyo-vr] controller: "<name>" type .. GUID .. port ..`. Both read the env directly (no SKYO_VR_BUILD needed).
  Head steering (2026-12-12, docs\SLICE_STEP2.md): two more hooks, both inside SKYO_VR_BUILD and doing nothing unless SKYO_VR is set: system.cpp vblank() calls
  skyo_vr_vblank(g_frames, g_ram) (src\vr\vr_bridge.cpp) right after the camlog hook: it writes the head-steering words into EE RAM (the rotY / rotX angles of the code cave at
  0x1F9CC8 / 0x1F9CCC and the clip half width / height 0x26C300 / 0x26C304) for the camera the game builds in that field; gs.cpp vr_field_end() calls skyo_vr_fill_steer(&cam), which adds the
  words written for that field (and the pre-steering view matrix) to the camera record. The code cave itself is a PCSX2-style pnach applied to the ELF by scripts\port.sh:
  `tools\pnr_patches\steer_cave\SLUS-20134_CD213E68.pnach` (12 words at 0x225750 + the two hooks at 0x1B55B4 / 0x1B56F8; tools\build_skyo_vr.sh passes it). Run the VR build with
  `games/skyo_vr/patched/SLUS_201.34 ... --patches games/skyo_vr/patches.txt`. SKYO_VR_STEER=0 leaves the words at 0 (identity) and the clip words at their stock values.
  Checked: `git apply --check` of skyo_trial_and_tap.patch on a clean b33a00b tree.
  Intro skip (2026-12-12, docs\INTRO_SKIP.md): SKYO_SKIP_INTRO=1 pulses Start on pad 1 (from field 900 to 1500, every 20 fields; knobs SKYO_SKIP_INTRO_FROM / _UNTIL / _PERIOD) so boot goes
  logos -> (intro movie skipped) -> title menu (NEW GAME / LOAD GAME) at field ~1220 instead of ~4350 + a manual Start; =2 also turns the window run's frame limiter off until field 1500
  (runtime system.cpp skyo_skip_intro(), skyo_skip_fast(); host\window.cpp pace()). Unset/0 = nothing (no log line, same pictures). Log lines `[skyo-skip] ...`. Works with and without SKYO_VR.

- Near-keep / shutdown (docs\GROUND_HOLE_FIX.md): system.cpp calls `skyo_vr_halt()` (src\vr\vr_bridge.cpp) after the "[ee] stopped after" line, because the window thread ends the process with _Exit and skips atexit. `SKYO_VR_EXIT_JOIN=0` turns it off; nothing happens unless SKYO_VR is on.

- All views (docs\ALL_VIEWS_BUILD.md, 2026-12-12): three more hooks, all inside SKYO_VR_BUILD / SKYO_VR: `runtime\src\kernel.cpp` handles the private system calls 0xE0 / 0xE1 (the camera cave around the flight
  loop's camera build, `steer_cave\SLUS-20134_CD213E68.pnach` at 0x1F9CD0) by calling `skyo_vr_eye_hook` (src\vr\vr_bridge.cpp), and runs the game's terrain functions 0x168490 / 0x169090 as nested guest calls
  (`skyo_call_guest64`); `system.cpp latch_pads()` calls `skyo_vr_pad_filter` (right stick / R3 / L3 are ours: the game gets neutral); `runtime\src\iop\sio2.cpp`: SKYO_PAD_ANALOG (default 1 when SKYO_VR is on,
  0 = as before) starts the pad in analog mode and keeps the game's set-mode command from putting it back to digital.
  Switches: SKYO_VR_STEER_ALLMODES, SKYO_VR_STICK_CAM, SKYO_VR_SCALE_LIVE, SKYO_PAD_ANALOG (each 0 = off); the rest in docs\ALL_VIEWS_BUILD.md. `tools\build_skyo_vr.sh` takes SKYO_VR_GAME=<name> for a test build beside the real one.

- HOTAS v1 (2026-12-13, docs\HOTAS_INPUT.md): `SKYO_HOTAS=1` (host\window.cpp hotas_* block; mapping `hotas.ini` in the game dir, `SKYO_HOTAS_INI` overrides; `SKYO_HOTAS_LOG=<file>` raw axes/buttons every 0.25 s;
  `SKYO_HOTAS_TEST_THROTTLE=<0..100>` test override of the lever). Needs `ps2::read_guest_u32` / `ps2::skyo_flight_state` (runtime system.cpp / system.hpp; flight state from src\vr `skyo_vr_in_flight`).
  Test-only: `SKYO_HOTAS_TEST_LIVE_FROM=<frame>` (system.cpp latch_pads) lets the host pad reach the game during a replay from that frame. Unset = no change.

- Render-thread speed-ups (2026-12-14, docs\SMOOTHNESS_VISUALS.md I4b; gs.cpp, in namespace skyo_shadow): three fixes, each on unless `PS2_GS_<NAME>=0`, identical output with each on or off.
  `PS2_GS_CLUT_MEMO=0` off: a CLUT load with the same parameters and the same ids of its source blocks reuses the remembered 16/256 values (128-entry memo) and rehashes only if a slot changed.
  `PS2_GS_BLOCKCOPY=0` off: a 256-byte GS block lying wholly inside an upload is built from the upload with a per-layout swizzle table (checked against the page tables at first use) instead of write_pixel per pixel;
  `PS2_GS_BLOCKCHECK=1` (debug) also runs the per-pixel path on each block and counts mismatches. `PS2_GS_SMALL=0` off: no clock reads around the shadow's data/finalize/clut (the shadow ms column of SKYO_TAP_TIMES reads 0 unless `SKYO_SHADOW_TIME=1`), `skyo_vr_wants_data()` asked once per field.
  `PS2_GS_PERF_LOG=<file>` (debug): per field the hash of the prim records (they carry the decoded texture content hashes), the CLUT id, and every 100 fields a hash of the whole shadow memory; used to prove identical output (cmp of the files).
  `[gs-perf]` line after each `[skyo-tap] shadow` stats line shows the switches and counters. Regenerated with: `git -C external\ps2-native-recomp diff HEAD -- <the 11 source files>` (CMakeLists.txt host/window.cpp runtime/include/ps2/system.hpp runtime/src/gs/gpu/{gpu.cpp,gpu.hpp,gs.wgsl} runtime/src/gs/gs.cpp runtime/src/iop/sio2.cpp runtime/src/kernel.cpp runtime/src/memory.cpp runtime/src/system.cpp) > tools\pnr_patches\skyo_trial_and_tap.patch; `git apply --check` on an extracted clean b33a00b tree passes.

- B19 (2026-12-15): far_cave pnach now also holds the mission-marker (class 0x92) patch with stock values; run-time switch SKYO_MARKER_DIST=<m> (docs\COURSE_MARKERS.md B19).
- B26 hfr (2026-12-16): the patch also holds runtime/src/dmac.cpp and runtime/src/gs/queue.hpp (own-aircraft tag for SKYO_VR_SMOOTH, docs\SMOOTH_MOTION.md): 13 source files now.

- Hitch / slow disk (2026-12-16, docs\HITCH.md, `skyo_hitch.patch`; applies on top of skyo_trial_and_tap.patch, `git apply --check` passed on the files as they were before): new `runtime/include/ps2/blocklog.hpp`, `runtime/src/blocklog.cpp` (block timer `SKYO_BLOCK_LOG`, log writer thread `SKYO_ASYNC_LOG`, test sleep `SKYO_TEST_SLOW_DISK`), `runtime/src/disc_ram.{hpp,cpp}` (`SKYO_DISC_RAM`); hooks in `disc.cpp`, `host/window.cpp` (frames.txt through the writer, frame timer, thread mark, shutdown), `host/main.cpp` (shutdown, crash kick), `quick_keys.inc` (recorder), `vu_micro.cpp` (new VU1 program file), `iop/sio2.cpp` (card write timed only), `CMakeLists.txt` (two sources). Nothing happens unless the variables are set; the VR build sets them as defaults for the name skyo_next3 only. The flat runtime needs this one patch (and the same three variables as defaults in its own settings).

- `skyo_f9.patch` (2026-12-16, after skyo_hitch.patch): in VR a plain F9 only recentres the headset; the runtime's problem report (half a second of standstill and a beep) is on Shift+F9. SKYO_F9_REPORT=1 = as before. The flat game is unchanged.
- skyo_flat5 (2026-12-16): `skyo_hitch.patch` applied unchanged on the flat runtime tree `build\wt_flat_pnr` (on top of skyo_trial_and_tap + skyo_flat; backups `*.bak_20261216_flat5hitch`); the resulting runtime diff is the same patch, no new patch file needed.
- skyo_flat6 (2026-12-16, docs\FLAT_MODE.md fault 23, `skyo_flat6.patch`; applies on top of skyo_trial_and_tap + skyo_flat + skyo_hitch, `git apply --check` passed on the files before it): `runtime/src/system.cpp` (`skyo_ee_query_begin/end`: the EE clock does not advance during a terrain query of our camera, `SKYO_FLAT_EE_HOLD`; `SKYO_EE_LOG=1` per-field line) and `runtime/src/kernel.cpp` (`skyo_terrain_query` calls them). Nothing happens unless `SKYO_FLAT_EE_HOLD` is set (the skyo_flat6 build sets it from src\vr); backups `*.bak_20261216_flat6`.

- `skyo_own_range.patch` (2026-12-16, branch vr5, skyo_next5; applies AFTER `skyo_trial_and_tap.patch`, `patch --binary -p1` in the runtime tree because gs.cpp has CRLF line endings; `--dry-run` passes on the flat runtime tree `build\wt_flat_pnr` too): the own-aircraft tag (SKYO_VR_SMOOTH) is kept through every 15-quadword DMA started from the model-batch senders `0x1B9E28..0x1BF100` (fault 23: the Me-262's ailerons, return address 0x1BC594, were treated as world). `SKYO_VR_OWN_RANGE=0` = the old four-address exemption. `SKYO_OWN_RA_LOG=1` = one stderr line per new (return address, actor, tag) of a 15-quadword DMA. Touches `runtime/src/gs/gs.cpp` only. Line endings (2026-12-16): the file is stored with LF only and `.gitattributes` says `tools/pnr_patches/*.patch -text`, so git no longer changes it. `git apply` works on the CRLF gs.cpp as it is (checked on a fresh copy of b33a00b, VR list and flat list, own_range last); `patch --binary` needs the added lines of the patch to end in CRLF (convert a temporary copy, do not commit that).

- `skyo_flat8.patch` (2026-12-16, docs\FLAT_MODE.md fault 26; applies LAST, after `skyo_own_range.patch`, on the flat runtime tree only; `git apply` checked on a fresh local clone of b33a00b): `host/window.cpp` only. F11 (and the quick menu's full-screen entry) toggles a window with a title bar and borderless full screen over the whole monitor: SDL's desktop full screen first, the borderless window made by hand if SDL's did not take. A requested window that does not fit the work area starts in full screen; the first F11 gives a window of 75 % of the work area, centred. Log lines `[window] key F11 received`, `[window] F11: before / after the toggle` (monitor, work area, window, borders, mode), `[window] keyboard focus gained / lost`, and a `[window] start` line (flat build). Test aid: `PS2_TEST_WINDOW` items `key:F11` (a synthetic F11 key through the event queue) and `log`. Backup `host/window.cpp.bak_20261216_flat8`.

- `skyo_land_tag.patch` (2026-12-17, B55, Gate A of the sun shadows, docs\SHADOWS.md; applies LAST, after `skyo_flat8.patch`; made with git diff on the tree with all earlier patches committed): `runtime/src/dmac.cpp` and `runtime/src/gs/gs.cpp`: record tag bit 1 = the primitive comes from the terrain code (VIF1 DMA return address 0x1DA148..0x1DC900), sticky, separate from bit 0 (own aircraft), cleared at every GIF DMA start; env `SKYO_LAND_TAG_CHECK=1` compares it with the raw address for every DMA and logs the mismatch count (`[skyo-landtag]`).

- `skyo_hotas_recentre.patch` (2026-12-17, B66; applies LAST, made with git diff on the runtime clone `build\wt_shadow_pnr` with all earlier patches in place): `host/window.cpp`, `runtime/include/ps2/system.hpp`, `runtime/src/system.cpp`. A HOTAS button mapped `buttonN = recentre` (hotas.ini, Windows numbering) calls `ps2::skyo_request_recentre()` once per press, which calls `skyo_vr_request_recentre()` (src\vr\vr_bridge.cpp) in VR builds: the renderer then recentres exactly as F9 does. Log lines `[hotas] button 7 = recentre ...` (config parse), `[hotas] recentre button pressed`, `[skyo-vr] recentre requested by a HOTAS button`, `[skyo-vr] recentre: HOTAS button (same path as F9)`. Without the name in hotas.ini nothing changes; builds without SKYO_VR_BUILD do nothing.

- `speed_cave\SLUS-20134_CD213E68.pnach` and `skyo_speed_cap.patch` (2026-12-17, B66, docs\SPORTS_MODEL.md): the game's flight model clamps the body-axis velocity at +-600 m/s per axis (routine 0x155910). The pnach (used by `build_skyo_flat.sh` / `build_skyo_vr.sh` for game names containing `sports`, or `SKYO_SPEED_PNACH=1`) replaces the clamp's constant load with `syscall 0xE3` (4 words at 0x155910..0x155928); `skyo_speed_cap.patch` (runtime/src/kernel.cpp, applies after the minimap patch) answers it with f2 = `skyo_vr_speed_cap()` while the Sports Model flies, else 600.0 (the original value). So every other build behaves as before.

- `skyo_halt_guard.patch` (2026-12-18, B68; applies LAST, after `skyo_hotas_recentre.patch`): `runtime/src/system.cpp` only. The call `skyo_vr_halt(...)` at the end of `run()` is now inside `#ifdef SKYO_VR_BUILD`. Without it a plain runtime build (no `SKYO_VR_DIR`: the exploring build of `port.sh skyo_aot`, BUILDING.md step 5) fails with "use of undeclared identifier skyo_vr_halt". The VR and flat builds define SKYO_VR_BUILD, so their code is unchanged.
- B68 patch order (twelve, checked on a fresh clone of b33a00b: the result equals the runtime tree build\wt_shadow_pnr of the flown exes, byte for byte, plus the halt guard): skyo_trial_and_tap, skyo_flat, skyo_hitch, skyo_f9, skyo_flat6, skyo_own_range, skyo_flat8, skyo_land_tag, skyo_minimap_clamp, skyo_speed_cap, skyo_hotas_recentre, skyo_halt_guard.

- `skyo_quicksave.patch` (2026-12-20, B101; applies LAST in the beta list, after `skyo_exfat.patch`): quick save / quick load anywhere in a level, switch `SKYO_QUICKSAVE_FIX` (default 1; 0 = as before; the Shift + F8 fix in `host\window.cpp` stays on either way). `runtime\src\system.cpp` (`skyo_qs`: the hooks before / after a state is serialized and after one is loaded, the pad refresh, the build id, the card guard, `skyo_quick_request` and `skyo_quicksave_fix`), `quick_keys.inc` (the hooks, the id file `<state>.skyo`, the refusal of a state of another build, `quick::load` re-applies the patches like `load_state`, the message hook, one request for one key press), `host\window.cpp` (Shift + F8 is no quick load, HOTAS `quick` button, test key push `SKYO_QUICK_TEST_SDLKEY`), `runtime\src\iop\sio2.cpp` / `.hpp` (the first card write after a quick load copies the card file to its backups folder). The bridge side is `src\vr\vr_bridge.cpp` (`skyo_vr_qs_*`, pad chords, key poll). See docs\QUICKSAVE.md.
- `skyo_exfat.patch` (2026-12-20, B98; applies LAST in the beta list, after `skyo_pause_step.patch`): `scripts/fetch_wgpu.sh`, `fetch_sdl2.sh`, `fetch_dxc.sh` only: `tar -xf` becomes `tar -xmf` (do not restore file times; exFAT and some external drives make `tar -xf` fail with "Can't restore time", exit 1). No other change; checked on a fresh archive of b33a00b with the whole list (docs\BETA_BUILD.md B98). `fetch_win_cross.sh` (Linux cross build, `tar -xf`) is not used by the Windows install and is left alone.

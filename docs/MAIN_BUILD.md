# Main build (native-skyo_vr) = the confirmed skyo_vf, settings built in (2026-12-15)

Start: double-click `Play Sky Odyssey VR.cmd` in the project root (any current directory). It calls `tools\play_skyo_vr.ps1`, which checks the files
(exe, patched ELF, disc, patches.txt, farland.bin, farobj.bin, save), refuses a second copy while ps2run runs, clears leftover SKYO_*/PS2_*, and starts
`build\native-skyo_vr\ps2run.exe` with the shared save `saves\skyo_owner.ps2`. Logs: `build\vr_owner\run_<date>_<time>\` (frames.txt, steer.log, stderr.txt, stdout.txt).

## What is built in (src\vr\vr_bridge.cpp, `kDefaults`, priority-101 constructor)
Every setting of run 40 is a default now: the old run-11 list (HUD sphere instead of panel, fog off, far land, far sea, seat table, scale 1.25, PS2_SCALE=2, PS2_LOOK=sharp,
SKYO_FIELD_FIX=1, PS2_VU_LIVE=0, PS2_EE_LIVE=0, ...) plus SKYO_FAR=12000, SKYO_FAR_VU0=0, SKYO_VR_SKY_BAND=1, SKYO_VR_SKIP_GS3D=1, SKYO_UNLOCK_PLANES=all,
SKYO_VR_FAROBJ=1, SKYO_RING_DIST=8000, SKYO_MARKER_DIST=8000, SKYO_ANIM_TRIGGER=2200. An environment variable that is set (even to 0) wins; each feature keeps its off switch
(SKYO_VR_FAROBJ=0 shown to work). SKYO_VR_DEFAULTS=0 = no defaults; SKYO_VR=0 = the flat game. The first stderr line `[skyo-vr] effective settings ...` lists every setting with (default) or (env).
SKYO_VR_FARLAND_FILE is not set: the exe searches `build\farland\farland.bin` (and `farobj.bin` beside it) from the clone and from its own folder.
SteamVR: if XR_RUNTIME_JSON is unset and `C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json` exists, the constructor sets it in this process only
(SKYO_VR_STEAMVR=0 = leave the system runtime; a value you set yourself is kept). Registry and system runtime are never touched.

## Not set by run 40 (so not defaults; reported, not changed)
- SKYO_HOTAS is NOT set by the old script: run 40 had HOTAS input OFF (no `[hotas]` lines in its stderr). Still off in the main build. `config\hotas.ini` was copied to `games\skyo_vr\`.
- SKYO_PAD_ANALOG, PS2_SCALE, PS2_LOOK, SKYO_FIELD_FIX, PS2_VU_LIVE, PS2_EE_LIVE came from the built-in list in run 40 too (same values; see run40 stderr line 1).

## Game folder and build
`tools\build_skyo_vr.sh` now applies the far_cave pnach for skyo_vr and skyo_rg as well as skyo_vf. `games\skyo_vr` got the 4 extra VU1 programs that skyo_vf recorded
(vu1 now identical to skyo_vf), hotas.ini; patches.txt and the patched ELF are byte-identical to skyo_vf's. Build: `bash tools/build_skyo_vr.sh` (main), `SKYO_VR_GAME=skyo_rg` first as the scratch check.
Go back: `build\native-skyo_vr\ps2run.exe.bak_20261215_premain` is the previous main exe (copy over ps2run.exe); `games\skyo_vr\patches.txt.bak_20261215_premain` and `patched.bak_20261215_premain\` are the old patch files.
`play_skyo_vr.ps1 -Build skyo_vf` starts the untouched old test build with explicit settings.

## Checks (helper replay, muted and hidden, offscreen; build\main_build\replay.sh, 8500 fields of owner run 15 pads, dump of field 8400)
main (no settings) vs vf (launcher's settings): the dumped pictures `eyes_8400.ppm`, `panelA_8400.ppm`, `panel_8400.ppm` are byte-identical; the shared effective-setting values agree;
`[skyo-*]` log lines agree except timing (field numbers a few fields apart) and the farland path text. Evidence: `build\main_build\out\{main_none,vf_explicit}\`.

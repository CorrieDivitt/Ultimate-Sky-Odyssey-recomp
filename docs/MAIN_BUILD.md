# Main build (native-skyo_vr) = the confirmed skyo_vf, settings built in (2026-12-15)

Start: double-click `Play Sky Odyssey VR.cmd` in the project root (any current directory). It calls `tools\play_skyo_vr.ps1`, which checks the files
(exe, patched ELF, disc, patches.txt, farland.bin, farobj.bin, save), refuses a second copy while ps2run runs, clears leftover SKYO_*/PS2_*, and starts
`build\native-skyo_vr\ps2run.exe` with the shared save `saves\skyo_owner.ps2`. Logs: `build\vr_owner\run_<date>_<time>\` (frames.txt, steer.log, stderr.txt, stdout.txt).

## What is built in (src\vr\vr_bridge.cpp, `kDefaults`, priority-101 constructor)
Every setting of run 40 is a default now: the old run-11 list (HUD sphere instead of panel, fog off, far land, far sea, seat table, scale 1.25, PS2_SCALE=2, PS2_LOOK=sharp,
SKYO_FIELD_FIX=1, PS2_VU_LIVE=0, PS2_EE_LIVE=0, ...) plus SKYO_FAR=12000, SKYO_FAR_VU0=0, SKYO_VR_SKY_BAND=1, SKYO_VR_SKIP_GS3D=1, SKYO_UNLOCK_PLANES=all,
SKYO_VR_FAROBJ=1, SKYO_RING_DIST=8000, SKYO_MARKER_DIST=8000, SKYO_ANIM_TRIGGER=0 (off since 0.2.3: 2200 made mission events fire early, FAULT 49). An environment variable that is set (even to 0) wins; each feature keeps its off switch
(SKYO_VR_FAROBJ=0 shown to work). SKYO_VR_DEFAULTS=0 = no defaults; SKYO_VR=0 = the flat game. The first stderr line `[skyo-vr] effective settings ...` lists every setting with (default) or (env).
SKYO_VR_FARLAND_FILE is not set: the exe searches `build\farland\farland.bin` (and `farobj.bin` beside it) from the clone and from its own folder.
SteamVR: if XR_RUNTIME_JSON is unset and `C:\Program Files (x86)\Steam\steamapps\common\SteamVR\steamxr_win64.json` exists, the constructor sets it in this process only
(SKYO_VR_STEAMVR=0 = leave the system runtime; a value you set yourself is kept). Registry and system runtime are never touched.

## Not set by run 40 (so not defaults; reported, not changed)
- SKYO_HOTAS: run 40 had HOTAS input OFF (no `[hotas]` lines). **Since 2026-12-15 it is a built-in default (`SKYO_HOTAS=1`) in the main build**; `SKYO_HOTAS=0` = off, and `tools\play_skyo_vr.ps1 -NoHotas` sets that for one run (main build only; `-Build skyo_vf` unchanged). See the HOTAS section below.
- SKYO_PAD_ANALOG, PS2_SCALE, PS2_LOOK, SKYO_FIELD_FIX, PS2_VU_LIVE, PS2_EE_LIVE came from the built-in list in run 40 too (same values; see run40 stderr line 1).

## Game folder and build
`tools\build_skyo_vr.sh` now applies the far_cave pnach for skyo_vr and skyo_rg as well as skyo_vf. `games\skyo_vr` got the 4 extra VU1 programs that skyo_vf recorded
(vu1 now identical to skyo_vf), hotas.ini; patches.txt and the patched ELF are byte-identical to skyo_vf's. Build: `bash tools/build_skyo_vr.sh` (main), `SKYO_VR_GAME=skyo_rg` first as the scratch check.
Go back: `build\native-skyo_vr\ps2run.exe.bak_20261215_premain` is the previous main exe (copy over ps2run.exe); `games\skyo_vr\patches.txt.bak_20261215_premain` and `patched.bak_20261215_premain\` are the old patch files.
`play_skyo_vr.ps1 -Build skyo_vf` starts the untouched old test build with explicit settings.

## Checks (helper replay, muted and hidden, offscreen; build\main_build\replay.sh, 8500 fields of owner run 15 pads, dump of field 8400)
main (no settings) vs vf (launcher's settings): the dumped pictures `eyes_8400.ppm`, `panelA_8400.ppm`, `panel_8400.ppm` are byte-identical; the shared effective-setting values agree;
`[skyo-*]` log lines agree except timing (field numbers a few fields apart) and the farland path text. Evidence: `build\main_build\out\{main_none,vf_explicit}\`.

## HOTAS on by default (2026-12-15)
`kDefaults` in `src\vr\vr_bridge.cpp` has `{"SKYO_HOTAS","1"}`; the host code (PNR `host\window.cpp` `hotas_init`, called from `open_window`) reads the variable at window start, after the priority-101 constructor; empty or `0` = off. Mapping: `hotas.ini` in the game dir (`games\skyo_vr\hotas.ini`, identical to `config\hotas.ini`; `SKYO_HOTAS_INI` overrides). Log lines when on: `SKYO_HOTAS=1(default)` in the first stderr line, `[hotas] SKYO_HOTAS on ...`, `[hotas] mapping loaded from <ini>`, then `[hotas] OPENED "T.Flight Hotas X" ...` (device present) or `[hotas] no matching device found (yet); hot-plug is watched`.
Gamepad with HOTAS on (code reading, PNR `host\window.cpp`; not tested with a device):
- (a) no matching device: `g_hjoy` is null, so no axis, button, hat, twist or lever is read (`:1042`, `:1076`); sticks stay 0x80, `thr_lever = -1` makes the throttle loop send nothing (`:1093-1119`). The pad is untouched. Side effects: SDL background joystick events are allowed (hint, `hotas_init`), and `hotas.ini` is written with the default mapping if missing.
- (b) unplugged in play: `SDL_JOYDEVICEREMOVED` -> `hotas_close` clears `g_hjoy` (`:986`, `:1746`); from the next pass it is case (a). At most the old values for the part of a pass before the event.
- (c) both connected, only the pad used: sticks and buttons: the larger deflection wins, buttons are ORed (`:1080-1085`), so a HOTAS stick resting beyond its 5 % dead zone is sent past the game's own dead zone and beats a smaller pad deflection. **The lever keeps overriding the pad's throttle**: the pad's Square/Cross act only while held (`:1119`); when released, the loop drives the game's throttle (0x3765C0) back to the lever position in flight (`:1093-1119`). Twist beyond 0.40 sends L1/R1 unless the pad already holds L1/R1.
Go back: `build\native-skyo_vr\ps2run.exe.bak_20261215_prehotas` (previous main exe); or run with `-NoHotas` / `SKYO_HOTAS=0`.
Replay checks (`build\main_build\out\{hotas_on,hotas_off,hotas_off2}\`, 8500 fields, muted, hidden, offscreen; no HOTAS plugged in, only the Xbox pad): on = `SKYO_HOTAS=1(default)` + `[hotas]` lines + ini loaded from `config\hotas.ini` (via `SKYO_HOTAS_INI`) + `no matching device`; off = no `[hotas]` lines, `SKYO_HOTAS=0(env)`. Field 8400 pictures: on and off2 byte-identical to `main_none`; the first off run differed in `eyes_8400.ppm` only (88 kB of 5.4 MB, max 4/255, timing-dependent: the pipeline cache and field numbers differ between runs; `panel` files identical). A replay owns port 0, so this proves only no crash, no render change and the log lines, not pad or HOTAS input.

## Confirmed
Owner run 42 (2026-12-15): everything works: the flight, the HOTAS, unplugging it during play, and the gamepad alone. Known-good exe: `build\native-skyo_vr\ps2run.exe.good_run42`.

## Main = the run48 version since 2026-12-16 (owner decision)
`build\native-skyo_vr\ps2run.exe` is now a byte copy of the skyo_next3 exe flown in run 48 ("it was smooth"): new sea, smooth motion, birds, rain, gamma-space blending (docs\NEXT_BUILD.md), mission readouts (docs\HUD_MISSION.md), no disk waits (docs\HITCH.md).
The log therefore says `(default next)`, `(default next3)`. The game folder `games\skyo_vr` is unchanged; it keeps the full HOTAS mapping (horizon lock, pitch lock, button 4 = L3), which `games\skyo_next3\hotas.ini` lacks.
`tools\build_skyo_vr.sh` gives skyo_vr the same compile flags, so a later rebuild keeps these defaults (not rebuilt yet; a rebuild also compiles in the one extra VU1 program in games\skyo_vr\vu1).
Go back: copy `ps2run.exe.good_run42` (same file as `ps2run.exe.bak_20261216_prenext3`) over `ps2run.exe`. This exe is kept as `ps2run.exe.good_run48`.

## Main = the run50 version since 2026-12-16 (owner decision)
`build\native-skyo_vr\ps2run.exe` is a byte copy of the skyo_next3 exe flown in run 50 (md5 a154f03f...). New against run48: F9 only recentres (Shift+F9 = problem report), clock keys in VR (docs\GAME_CLOCK.md), sun and flare hidden by land and a smaller flare (docs\SUN_FLARE.md). `games\skyo_vr` is unchanged.
Go back: copy `ps2run.exe.good_run48` over `ps2run.exe`. This exe is kept as `ps2run.exe.good_run50`.

## Main = the run52 version since 2026-12-16 (owner decision)
`build\native-skyo_vr\ps2run.exe` is a byte copy of the skyo_next6 exe flown in run 52 (md5 d9d0e97d...). New against run50: texture packs on by default (docs\TEXPACK.md), moving wing parts and wing-tip lights stay attached (docs\SMOOTH_MOTION.md, fault 23), see-through scenery such as vines no longer vanishes about 2 km away (docs\OBJECT_POPIN.md, O7). `games\skyo_vr` is unchanged.
`tools\build_skyo_vr.sh` gives skyo_vr the same compile flags; the main build has not been rebuilt from source since.
Go back: copy `ps2run.exe.good_run50` over `ps2run.exe`. This exe is kept as `ps2run.exe.good_run52`.

## Main = the run53 version since 2026-12-16 (owner decision)
`build\native-skyo_vr\ps2run.exe` is a byte copy of the skyo_next7 exe flown in run 53 (md5 05ef3742...). New against run52: calmer shore foam, none of the static in caves (docs\NEW_SEA.md, `SKYO_VR_SEA_FOAM_STYLE`), and the minimap speck rule (docs\MINIMAP_MARKER.md, `SKYO_VR_MINIMAP_OWNER`). `games\skyo_vr` is unchanged.
`tools\build_skyo_vr.sh` gives skyo_vr the same compile flags; the main build has not been rebuilt from source since.
Go back: copy `ps2run.exe.good_run52` over `ps2run.exe`. This exe is kept as `ps2run.exe.good_run53`.
The default flat build is skyo_flat8 (flown as flat08), which also fixes F11 (docs\FLAT_MODE.md, fault 26).

## Main = the run56 version since 2026-12-17 (owner approved it in the headset)
`build\native-skyo_vr\ps2run.exe` is a byte copy of the skyo_vlight exe flown in run 56 (md5 d59b2960...). New against run53: landing guide on any runway (docs\LANDING_GUIDE.md, F12), open world in Free Flight (docs\OPEN_WORLD.md), our own land with sun shadows (docs\SHADOWS.md, Shift+F10), lightning (docs\LIGHTNING.md, Shift+F8), repaired briefing screen (docs\HUD_MISSION.md).
Unlike before, these are NOT all built-in defaults: `tools\play_skyo_vr.ps1` sets SKYO_LANDING_GUIDE, SKYO_OPEN_WORLD, SKYO_VR_LAND_OWN, SKYO_VR_SUN_SHADOWS, SKYO_LIGHTNING and the land file `farland_ring.bin`. Starting the exe by hand leaves them off.
The exe was built in the runtime copy `build\wt_shadow_pnr`, which has `skyo_land_tag.patch`. `external\ps2-native-recomp` does NOT have that patch: rebuilding skyo_vr there gives a build without working own land and shadows, until the patch is applied.
`games\skyo_vr` is unchanged (patched ELF and patches.txt identical to skyo_vlight's). Checked: a hidden start with the launcher's settings reached the briefing with the right picture; flight was not repeated in the main folder.
Go back: copy `ps2run.exe.good_run53` over `ps2run.exe` AND use the launcher switches `-NoLanding -NoOpenWorld -NoShadows -NoLightning` (the old exe ignores the new settings anyway). This exe is kept as `ps2run.exe.good_run56`.
The default flat build is now skyo_flat_light (flown as flat12; copy `ps2run.exe.good_flat12`). The previous one: `-Build skyo_flat8`.

## Flat main = skyo_flat_fix since 2026-12-17 (owner flew fix01: "it looked good")
Sharp menus with our renderer and the colour fade at the sides (docs\MENUS.md), the Free Flight height limit at 15 km (docs\ALTITUDE.md), the minimap clamp, no Vulkan validation messages, the last good picture held at hand-overs, the lightning glow along the bolt. Kept as `ps2run.exe.good_fix01`. Previous: `-Build skyo_flat_light`.
VR main is still run56 (skyo_vlight): the menu, altitude and fix changes have not been flown in VR yet.

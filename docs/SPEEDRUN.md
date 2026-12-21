# Speedrun timer, auto-splits and ghost replays (plan, 2026-12-21)

Status (v0.3.0-beta): the timer, panel, categories, ghosts, ghost library and the ghost in VR / all views are built (sections B112 to B122 below); the text above is the original plan. Not built: the ANY% New Game auto-start, full-run ghosts. LiveSplit output is untested.

## What runners use (speedrun.com, game o1yzk2dq)
- Full game: real time (RTA), no load removal. Individual levels (ILs): the game's own mission time, no pausing.
- Any%: from the New Game input to the HUD disappearing on landing at Eden. AC%: to the Maximus landing (Great Falls route). Swordfish Any%: as Any%. All Planes: to the reward screen of the last plane unlock. NG+: from Begin Mission on The Adventure Begins to Eden.
- Missions: 15 main missions, then a branch (A Tight Squeeze / The Valley of Fire / The Great Falls), then Maximus.
- No public split list exists, no autosplitter exists. Splits on Twitch = LiveSplit's window captured by OBS; Twitch itself carries no split data.
- Emulator runs are restricted because emulators load faster: our port's loads are short too (fairness note for runners).
- Top runs: Any% 46:33 https://youtu.be/1YYjSnJHeMY, 47:04 console https://youtu.be/idMhF8XiX9Y; AC% https://www.youtube.com/watch?v=nj-FkscS3T0; NG+ https://youtu.be/PY9WCR8Sc24; Swordfish https://youtu.be/UqtqezrmwDo; All Planes https://youtu.be/LHrVMCi5sWI; tutorial https://www.youtube.com/watch?v=37CMvBYzjw4. Runner Discord: https://discord.gg/BQ6H4TGXeQ

## Game signals (static, need one logging run to confirm)
| Event | Signal |
|---|---|
| Flight start + mission ID | 0x1332E0 runs; stage 0x282EA4, mode 0x283F7C; timer 0x283F00 zeroed |
| Mission clear ("HUD disappears") | 0x283FBC bit 0 (set at 0x140BB0) |
| Fail / retry / quit | 0x284008, end-word bits (which is RETRY vs EXIT: to test) |
| Mission time | 0x283F00, frames (1/60 s), pause excluded, cap 60:00 |
| Replay / demo (ignore) | 0x283F80 != 0 |
| New Game | no flag: hook career init 0x133A28 from the menu caller 0x114DA4 |
| Loading / movies | picture fingerprints (as the menu detection) |
| Plane unlock | owned bytes become 0x81 (PLANE_UNLOCK.md) |
| Quick load | hook skyo_vr_qs_loaded; restores 0x283F00 |

## Steps (each behind its own switch)
1. R-SR1: hidden logging run of the signals above through a clear, a retry, a Game Over, a New Game (helper, when the owner is not playing).
2. SKYO_SPEEDRUN (default 0): timer engine in skyo_vr_vblank; RTA from New Game, split on each mission clear, IL time from 0x283F00; split file per category in saves\ (PB and golds); quick load marks the run "practice".
3. Timer overlay: small own canvas, flat and VR panel; on/off and position in PC OPTIONS.
4. SKYO_LIVESPLIT (default 0): send starttimer / split / reset / pause game time to \\.\pipe\LiveSplit, so streamers keep their LiveSplit + OBS layout (this is the "Twitch" part).
5. Stretch: export .lss split files; therun.gg works through LiveSplit already.

## Ghost replays (exploratory)
- Game replays store pad input and re-simulate, so they can't run beside a live flight.
- Path: record our own plane pose per mission frame to a PC file (by stage / mode / aircraft); draw the player's plane again at the ghost pose with the existing re-pose math. Saved or disc replays can be turned into ghosts by playing them once with the recorder on.
- Prototype: SKYO_GHOST (default 0), flat chase view, one opaque ghost. v1 limit: same aircraft only.

## B112 (2026-12-21): auto-start at Begin Mission and the on-screen timer (both default OFF, need SKYO_SPEEDRUN=1)
- `SKYO_SPEEDRUN_AUTOSTART` 0 = keys only | 1 "run" = Begin Mission starts a run if none is running (later missions split into it) | 2 "mission" = every Begin Mission resets and starts. Signal: the game's disc search `[cdvdfsv] search \EDAT\PICITEM.DAT;1` (not the fileio open): runtime patch `tools\pnr_patches\skyo_speedrun_search.patch` (cdvdfsv.cpp) calls `skyo_vr_file_open`, the vblank poll acts on it; ignored while the demo flag 0x283F80 != 0. Log: `[skyo-speedrun] AUTOSTART ...`; with `SKYO_SR_LOG=1` also `[skyo-sr] ... EVENT PICITEM.DAT read` (field of every read). Numpad * / keep working.
- `SKYO_SPEEDRUN_HUD=1`: own 448x160 picture (vr_speedrun_gpu.inc), redone at most 10 times a second, one quad in the eye pass (flat window, VR HUD board) and, flat, over our menu picture. `SKYO_SPEEDRUN_HUD_POS` = tl tc tr ml mr bl bc br or "x,y" in HUD picture pixels (960x672); default ml (left edge, y 316: under the points counter, above the throttle bar). `SKYO_SPEEDRUN_HUD_SCALE` = percent. Shown only while a run is running and PC OPTIONS is closed.
- Launchers: `-Speedrun` (timer + HUD + autostart), `-SpeedrunMode run|mission|manual` (default run), `-SrLog`, `-LiveSplit`.

## B113 (2026-12-20): ghost prototype (`SKYO_GHOST=1`, default off, independent of `SKYO_SPEEDRUN`)
- Record: in every non-demo flight, each time the mission timer 0x283F00 advances, the plane pose (0x457240 position s64/32768 m, 0x4572C0 attitude; same words as `own_pos` / `own_att`) is stored. Key = stage 0x282EA4, mode 0x283F7C, aircraft 0x283F24. Flight start = timer 0 -> nonzero or timer goes down.
- Save: on a clear (0x283FBC 0 -> bit 0) with no quick load in the flight and a timer lower than the stored ghost's (or none): `saves\ghosts\stage<S>_mode<M>_plane<A>.ghost` (`SKYO_GHOST_DIR` = test folder). Format (vr_ghost.h): 32-byte header `SKYG`, version 1, stage, mode, aircraft, count, clear timer, 0; then 52-byte samples (u32 timer, f32 pos[3], f32 att[9]).
- Play / draw: loaded at flight start; the pose for the current timer is interpolated and published per field; the FLAT renderer draws the own-aircraft prims again (`own == 1`) at that pose with the Rown / town re-pose math (vr_render.cpp `ghost_prepare`). Opaque (`SKYO_GHOST_ALPHA` is read and logged only). Chase / outside views only; not drawn in first person; hidden within `SKYO_GHOST_NEAR_M` (15 m) of the camera. VR: not drawn. Test aid `SKYO_GHOST_TEST_OFFSET="x,y,z"` (game metres, world axes, Y down).
- Launchers: `-Ghost`. Log lines `[skyo-ghost]`.

## B114 (2026-12-21): runs end with the mission, NEW RECORD, ghost time, categories, PC OPTIONS page SPEEDRUN
Owner design: an individual-level run is timed by the GAME's mission timer 0x283F00 (speedrun.com "timed in game"), not by real time from Begin Mission.
- Run kinds (`run.kind`, state `full_kind`): **mission** (category LEVELS) and **full** (NG+, ANY%, or `SKYO_SPEEDRUN_END_ON_MISSION=0` = B113 behaviour).
- `SKYO_SPEEDRUN_CATEGORY` = levels (default) | ngplus | any (PC OPTIONS row CATEGORY, live; a change clears the run). LEVELS: mission run. NG+: full run, starts at Begin Mission when none runs (stage only logged), real time with loads normalised, continues over missions, fail / RETRY / EXIT do not end it, split per first clear of a stage, ends by Numpad / (or `SKYO_SPEEDRUN_FINAL_STAGE=<stage>`: that stage's clear stops it; default none, the number is not verified). ANY%: as NG+ but starts only with Numpad * (New Game is not detected yet).
- Mission run: big time = the mission timer (m:ss.ff, 0 until it starts: briefing and loading do not count); small second line `RTA` = real time from Begin Mission (log: "rta"). It STOPS at clear (after the split), FAIL (end word 0xA0000000), pause EXIT (0xC0000000), RETRY (0x84000000 / 0xA4000000 from the fail menu; a new run starts at once: log `START ... (start: retry)`; the retry from the fail menu only if the run failed and no EXIT came since). Stopped = frozen time in the result colour (gold cleared, red failed, grey quit) + tag CLEARED / FAILED / QUIT, until the next start. Numpad * and Begin Mission always start a new run at 0. `SKYO_SPEEDRUN_END_ON_MISSION=0` = B113.
- NEW RECORD (`SKYO_SPEEDRUN_NEW_RECORD`, default 1): at a clear, mission timer < the loaded ghost's clear time (ghost on) else < best IL of the stage (no pause in the flight); not in practice runs; no stored best = nothing to beat. Panel: gold bar "NEW RECORD  -x.xx s"; log `NEW RECORD ...`.
- Ghost time (`SKYO_SPEEDRUN_GHOST_TIME`, default 1): panel line `GHOST m:ss.ff` (the loaded ghost's clear time; `GHOST: none yet` when none). A live gap is not built.
- Load normalisation (`SKYO_SPEEDRUN_LOAD_MS`, default 1000; 0 / off = real): FULL runs only. Loading screens inside the run (renderer picture class, 3 fields on / 20 fields off debounce) each count this long; the shown time is real minus (real - allowance) per load. Logs `LOAD n ...` and at STOP "rta ..., shown time ... (loads normalised: n load(s) x s -> y s)". Briefing time counts as real time. The ghost and IL times come from the mission timer, so a longer briefing never affects them.
- Menu: PC OPTIONS page SPEEDRUN (TIMER, CATEGORY, GHOST; docs\PC_OPTIONS.md), `SKYO_SPEEDRUN_MENU=0` hides it and makes HUD / AUTOSTART need their own switches again (B113). With the menu on, `SKYO_SPEEDRUN=1` also means panel + autostart "run" unless `SKYO_SPEEDRUN_HUD` / `_AUTOSTART` are set. Launchers: `-Speedrun`, `-Ghost` as before (real environment: start value of the rows); `-SpeedrunMode manual` = AUTOSTART 0.
- Later: RECORDS view in the page; New Game start (ANY%); see-through / VR ghost.

## B115 (2026-12-21): ghost library and the SPEEDRUN > GHOSTS menu (levels first)
`SKYO_GHOST_LIBRARY` (default 1; 0 = B114: one fastest file per key, no GHOSTS row), logged at start-up with the folder. New header `src\vr\vr_ghost_lib.h`; the SKYG v1 format is unchanged.
- **Folder** (`SKYO_GHOST_DIR`, default `saves\ghosts`): `levels\stage<SS>[_<mission name>]\plane<A>\<YYYY-MM-DD_HH-MM-SS>_<m-ss-ff>.ghost`. Every cleared flight without a quick load is saved (not only the fastest). Another game mode: `stage<SS>_mode<M>`, no name. Stage / mode / aircraft / time are read from the file header, so renaming folders or files is safe (the date comes from the file name, else the file's time stamp). Mission names come from the PDF table (stage 4 verified by code, 12-14 and 17 agree with play; stages 3 and 15 have no English title: number only); `SKYO_GHOST_NAMES=0` = numbers only.
- **Keep**: `SKYO_GHOST_KEEP` (default 50) per mission + aircraft; the oldest ghosts beyond it are deleted, never the fastest and never the selected one; each deletion is logged.
- **Migration**: at start-up the B113 / B114 files `stage<S>_mode<M>_plane<A>.ghost` in the ghost folder are moved into the layout (log `migration: moved ...`; dated by their file time).
- **Selection**: `levels\selected.ini`, `[selected]` `stage17_mode0_plane2=<file name>`; no entry = the fastest. At each flight start (also a RETRY) the selected ghost is loaded; if its file is gone the fastest is used and the log says so. The folder is read (headers only) at the flight start, at menu open (worker thread) and after a save; never per frame.
- **Menu** (PC OPTIONS > SPEEDRUN > GHOSTS): LEVELS / NG+ / ANY% (NG+ and ANY%: "coming later: full-run ghosts"). LEVELS lists the missions with ghosts (name, aircraft, best time, count; scrolls like the other lists). A mission shows USE FASTEST and its ghosts (time, date, tags BEST / SELECTED), the best IL time (from skyo_speedrun.ini) and the last five clear times. CROSS on a ghost races it from the next flight start. TRIANGLE / BACK go up one level.
- **Panel**: `GHOST m:ss.ff (chosen)` when the raced ghost is not the fastest. NEW RECORD compares with the stage's fastest time (fastest ghost or best IL, the lower); a clear that only beats the chosen ghost shows a silver-blue bar `BEAT CHOSEN GHOST -x.xx s` (log `BEAT CHOSEN GHOST`).
- Log lines: `[skyo-ghost] SKYO_GHOST_LIBRARY ...`, `migration: ...`, `library scan (...)`, `ghost loaded: ... CHOSEN in the menu`, `saved ... (the new fastest | not the fastest: kept in the library)`, `library: deleted the oldest ghost ...`, `menu: SELECTED / USE FASTEST ...`.

## B119 (2026-12-21): aircraft names in the ghost library, menus and logs
- Aircraft id (RAM 0x283F24) to name, from the game's own aircraft table (11 records, name text at save + 0x70 + id x 0xE4; read from a RAM dump, `build\flightstate\r6900\ram.bin`), shortened: 0 Bf-109, 1 Swordfish, 2 Pulse Jet, 3 Shinden, 4 Shinden Kai, 5 Stealth Jet, 6 Me-262, 7 F4U Corsair, 8 Autogyro, 9 UFO Silver, 10 UFO Gold. Id 2 = Pulse Jet is confirmed by the owner; the others rest on the table only (the same order as `docs\PLANE_UNLOCK.md` and the OBJJ slots in `PILOT_SEAT.md`). Any other id: `plane <A>`.
- Folders are `plane<A>_<Name>` (`plane2_Pulse_Jet`). At start-up plain `plane<A>` folders are renamed (a folder whose new name exists is merged file by file; nothing is deleted; log `aircraft folders: renamed ...`). Reading takes any folder name (the ids come from the file headers) and `selected.ini` (keys use the id, values file names) needs no change.
- GHOSTS rows, the page header and the hint line show `PULSE JET` instead of `PLANE 2` / `AIRCRAFT 2`; the log line `record start: ... aircraft 2 (Pulse Jet)`. The speedrun panel never showed the plane.
- Switch: `SKYO_GHOST_NAMES` (default 1) now covers aircraft too; 0 = `plane <A>` everywhere and no rename. Logged at start-up (`aircraft folder names (B119): ...`).

## B122 (2026-12-21): the ghost in VR and in every view, with a distance fade
Reason: in VR the ghost was saved and loaded but never drawn (`ghost_prepare` was only called from the flat frame code); the first-person view skipped it in flat too.
- **VR**: `ghost_prepare(a4, pre)` is called in the OpenXR frame and the offscreen VR frame before `record_eyes`. One model matrix `D * G * a4` (the ghost's pose in mesh space, the same chain as the world) is shared by both eyes; each eye only adds its own eye-from-mesh-space prefix (the same prefix its world view uses), so the ghost is one object in the world, not an overlay. `SKYO_GHOST_VR` (default 1; 0 = B121, no ghost in VR; log `VR: the ghost is not drawn (SKYO_GHOST_VR=0, as B121)`).
- **All views**: no mode-2 skip. `SKYO_GHOST_ALL_VIEWS` (default 1; 0 = first person draws no ghost, log `ghost not drawn: first-person view (SKYO_GHOST_ALL_VIEWS=0 ...)`). First person has no own-aircraft prims to copy when `SKYO_VR_SHOW_PLANE=0` (the flat default): while a ghost is loaded the bridge then clears the game's show-plane word 0x284000 in mode 2 (as SHOW_PLANE=1 does; log `first person with a ghost loaded: the game draws the aircraft`) and the renderer leaves the player's own aircraft prims (own tags 1-4) out of the normal pass, so only the ghost shows them. VR (SHOW_PLANE=1) draws the player's plane in first person already and is unchanged.
- **Fade** (alpha, not a stipple): distance `dist` in game metres from the viewer = the ghost's origin in each eye's space (VR: head / eye, mean of the two eyes; flat: the camera), divided by the world scale. alpha = smoothstep(`SKYO_GHOST_FADE_NEAR_M`, `SKYO_GHOST_FADE_FAR_M`, dist): 0 at or below NEAR (not drawn below 0.4 %), 1 at or beyond FAR. Defaults 8 m / 30 m (the Bf-109-class wingspan is about 10 m: invisible when it overlaps the cockpit or is within a wingspan, solid from about three wingspans; the chase camera sits about 12 m behind the player, so a ghost overlapping the player's plane there is about 25-35 % visible). Alpha < 1: the ghost pass uses the normal alpha-blend pipeline and the existing fixed-alpha path of `world.frag` (flag bit 17, `q.y` = alpha, alpha-to-coverage off); depth write as the game set it; no shader change. Translucent prims of the plane (canopy) take the same fade alpha. `SKYO_GHOST_FADE` (default 1; 0 = B121: opaque, hard cut at `SKYO_GHOST_NEAR_M` default 15).
- **`SKYO_GHOST_NEAR_M`**: still a hard cut (not drawn closer than this). Unset: 15 with the fade off (B121), none with the fade on. Set: always applies, on top of the fade.
- **Log** (`[skyo-ghost]`): start-up line `B122: SKYO_GHOST_VR ... | SKYO_GHOST_ALL_VIEWS ... | SKYO_GHOST_FADE ... invisible within .. m, fully visible beyond .. m ...`; `ghost drawn: view N, dist X m, alpha A (field F, flat | VR, both eyes ...)` at the first draw of a flight and `ghost drawn: view N (first time in this view) ...` for each other view; `ghost draw summary (running | flight ended)`: frames drawn, min .. max distance, min .. max alpha, frames per view (first after 300 drawn frames, then every 1800).
- Checked (offscreen VR, flat; Pulse Jet, stage 17 recording, ghost 60 / 20 / 5 m ahead by `SKYO_GHOST_TEST_OFFSET`): flat chase and first person, VR both eyes in chase and first person; each switch at 0 by log. Pictures `build\b122\out\...`. Not checked in the headset.

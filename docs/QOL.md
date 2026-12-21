# Quality-of-life changes (B103, 2026-12-20)

Two small changes, each with its own switch. Both are guest code caves (a few words of the program, no game data in the repository: `tools\pnr_patches\qol_cave`) plus two system-call handlers in the runtime (`tools\pnr_patches\skyo_qol.patch`, kernel.cpp). The caves only reach a build when the build script puts them in (see "Who gets it").

## 1. No "save the replay?" question after a flight: `SKYO_SKIP_REPLAY_SAVE`
- Default 1 in the beta (launcher: "Skip the "save replay?" screen after a flight", written to `saves\skyo_settings.ini` as `SKYO_SKIP_REPLAY_SAVE`, section `[common]`; and, since B104, the PC OPTIONS row SAVE REPLAY QUESTION: SKIP / ASK on the page GAME, live: the next flight end follows it; the menu and the launcher share the file, the last change wins). 0 = exactly as the original (ASK).
- B104: the runtime reads the variable at every call of system call 0xE6 (it was read once before); the menu sets it with the other rows. Log at the next flight end: `[skyo-qol] the replay-save screen is entered (... SKYO_SKIP_REPLAY_SAVE=0): shown as in the original` (ASK) or `=1 ... skipped` (SKIP).
- How: the only entry to the replay scene is `jal 0x100D50` at 0x1015F4 in the game's main loop, run when a flight has ended. It becomes `jal 0x1F9D50` (the delay slot now loads the system call number; the original delay slot's store `sw zero,-0x5534(gp)` moves into the cave, so it still runs first on both paths). The cave (unused library stubs 0x1F9D50..0x1F9D6C): `syscall 0xE6`; `beqz v1`; the store; then either `jr ra` (skip: back behind the original call) or `j 0x100D50` (switch 0: the scene exactly as before, ra unchanged). A fixed `nop` in the program could not follow a run-time switch; the cave can.
- Check: `[skyo-qol] the replay-save screen is entered (call N, field F, ra 0x001015FC, SKYO_SKIP_REPLAY_SAVE=1): skipped ...` once per flight end (the first 6 are logged). ra 0x1015FC proves it is the call site of 0x1015F4.
- Two lessons (both seen in the first tries, not shipped): (a) the first stub chosen (0x1F9E30) is also called by the program's start-up code: a scan of the WHOLE program for `jal` / `j` / data words (not the first 40 hits) is needed; the stubs 0x1F9D50..0x1F9DDF, 0x1F9DF0 are referred to by nothing. (b) The program is translated ahead of time: only code that a `jal` / `j` / branch reaches exists in the exe. A `jr v1` to the scene, or a `jr ra` whose delay slot is the first word of the next (used) stub, stopped the game with "missing code at 0x...". Caves therefore use static jumps only, and a call that a patch removes (the original `jal 0x100D50`) must be kept as a static `j` somewhere in the cave.

## 2b. QUIT GAME in PC OPTIONS (B106, moved B107)
- Row QUIT GAME in the TOP list of PC OPTIONS, between GAME and EXIT (B106 had it on the page GAME; B107 moved it; named so because the list's EXIT means "close this menu"). First CROSS: the row shows "(CROSS AGAIN TO QUIT)" and the help bar "Press CROSS again to quit. Progress since your last save is lost."; a second CROSS quits; UP, DOWN, LEFT, RIGHT, TRIANGLE (cancel only) or SELECT cancel. Works wherever PC OPTIONS opens (pause screen, the game's Options page, since B108 the game's other menu screens), flat and VR.
- Quit = the same path as the title EXIT: `ps2::flush_memory_card()` then `ps2::halt("quit from PC OPTIONS")` (vr_bridge.cpp, no guest patch); changed settings are written first. VR threads are stopped by the halt as for any exit. Log: `[skyo-options] QUIT GAME asked: ...`, `[skyo-options] QUIT GAME chosen: the memory card file is written, the game ends`, then `[ee] halted: quit from PC OPTIONS`.
- `SKYO_QUIT_ITEM=0` (the title menu's switch) also hides this row.

## 2. EXIT on the title menu: `SKYO_QUIT_ITEM`
- A third item, EXIT, below LOAD GAME (the picture is the game's own EXIT from its mode menu; it is in the picture page set that is loaded at the title: seen in the screenshots). Choosing it (Cross, with the game's blink) writes the memory card file and ends the program, no question: log `[skyo-qol] EXIT chosen on the title menu`, `[mc] card file written` (when the card changed), `[ee] halted: quit from the title menu`, exit code 0; the VR threads stop through the usual `skyo_vr_halt`. Triangle on the title menu still goes where it went before.
- How: item count 2 -> 3 in three places (cursor wrap 0x114C54, list draw 0x114C74, blink draw 0x114CF4); a new 3-entry list in the empty gap at 0x236620 (`NEW GAME` row 0, `NEW GAME` strip row 1 = LOAD GAME, EXIT picture); the old "nothing chosen" branch 0x114D1C now makes system call 0xE5 through the cave at 0x1F9DF0 and then rejoins the menu code. Cursor wrap, NEW GAME and LOAD GAME were checked in scripted runs.
- B108: SELECT opens PC OPTIONS on the game's other menu screens too (so QUIT GAME and the settings are reachable from the mode select, hangar, aircraft select, stage menus, results ...), not on the title, loading screens, movies, replays or the demo. `SKYO_OPT_ANYMENU=0` = pause and Options page only (as B107). Details: docs\PC_OPTIONS.md "Open and close".
- `SKYO_QUIT_ITEM=0` at run time cannot remove the item (the list is in the program's words): it stays, and choosing it does nothing, the menu task goes back to the selection phase (log line once). To have no item at all build with `SKYO_QOL_PNACH=0` (this also leaves the replay question as in the original).
- Not changed: the default cursor (LOAD GAME when a save exists, else NEW GAME).

## Who gets it
Beta builds (`skyo_beta`, `skyo_flat_beta`) build the cave in by default (`SKYO_QOL_PNACH=0` = not). It is a change of the program's words, so a build made before B103 lacks it: the testers' installer rebuilds both exes when it runs again (`tools\pnr_patches` is part of the build key; the new runtime patch `skyo_qol` is in the patch list), but it does NOT need the long vector-program step. The in-tree flown exes need `bash tools/build_skyo_vr.sh` and `build_skyo_flat.sh` (about a minute each).

## Switch summary
| Switch | Default | Off means |
| --- | --- | --- |
| `SKYO_SKIP_REPLAY_SAVE` | 1 (beta) | the original "save the replay?" question |
| `SKYO_QUIT_ITEM` | 1 | the EXIT item stays but does nothing |
| `SKYO_QOL_PNACH` (build time) | 1 for the beta names | no cave: no EXIT item, original replay question |

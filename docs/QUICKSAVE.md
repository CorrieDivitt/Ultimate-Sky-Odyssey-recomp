# Quick save / quick load anywhere in a level (B101, 2026-12-20)

The runtime already saves and loads the whole machine: F5 saves, F8 loads the newest (`states\` beside the memory card, 56 MB each, the newest 20 kept; about 0.02 s to save, 0.2 s to load). Investigation I97b showed that this restores a flight exactly (the first pass and the loaded pass are the same to the printed digit) and that our own state in `src\vr` went stale. B101 closes that. One switch for everything below except item 1: **`SKYO_QUICKSAVE_FIX`** (default 1; 0 = exactly as before B101). The first lines of the log say `[skyo-quick] SKYO_QUICKSAVE_FIX=1 ...` (runtime, at the first frame) and `[skyo-quick] SKYO_QUICKSAVE_FIX=1 in the bridge: ...`.

## Controls (also in the README tables)

| Control | Does |
| --- | --- |
| F5 | quick save (flat and VR; in VR also without the window in front: the bridge polls the key like F3, F4, F6, F7) |
| F8 | quick load of the newest quick save (same). **Shift + F8 is the lightning switch and no longer loads** (item 1, stays on whatever the switch says) |
| Gamepad L3 + L1 | quick save, on the press |
| Gamepad L3 + R1, held 0.5 s | quick load, once per press. The screen says HOLD TO LOAD... from the first field of the press, then QUICK LOAD when the hold is complete. A shorter press loads nothing, the message goes away at once and the log says `[skyo-quick] L3 + R1 let go after N fields (hold 30)` |
| HOTAS button 11 (`button11 = quick` in `hotas.ini`) | a tap saves, held 0.5 s loads (HOLD TO LOAD... shows once the button has been down 0.25 s, so a quick tap shows nothing; a slower tap flashes it, then QUICK SAVE; the log says `HOTAS button 11 let go after N ms (hold 500 ms)`). Select is still button 8, so nothing is lost; with the switch at 0 the word `quick` means `select` |

L3 + L1 / L3 + R1 are new chords: the other L3 chords are the four D-pad directions, the right stick, a short press (hide parts) and R3 (docs\RIGHT_STICK.md, README). While L3 is held with L1 or R1 the game does not get L1 / R1 (its rudder) and the short-L3 hide-parts toggle does not fire. L3 is readable as a modifier: the bridge sees the raw pad word before it swallows L3.

A message shows for 2 seconds: "QUICK SAVE", "QUICK LOAD", "NO QUICK SAVE YET - PRESS F5" or the failure text. Flat: a chip in the 4:3 board over the flight picture. VR: the same board on the HUD (seat-locked). It uses the PC OPTIONS bitmap (`SKYO_PC_OPTIONS=0` = no message; the window title and the tone of the runtime stay), and it is only drawn in flight (in the pause and menus the hint chip has the place; the title and the tone still tell).

## What a state holds, and what we do about our own state

A state holds the machine, not our native side. The design rule: **a state always holds the game's own values; our values are put on top while the game runs.**

1. Sports Model (`vr_sports.h`): while it flies, mass is 1e30, weight 0 and the three stick gains 0 in the game's memory. Before the serializing the originals go back (`qs_before_save`), after it ours again. On a load the model is dropped WITHOUT `release()` (`qs_loaded`: it would write the old craft's mass into whatever the state holds) and takes hold again from the loaded memory when the flag, Free Flight and aircraft 9 are there. Chosen over saving flag + originals in a side file because it needs no new file, works for a state loaded into another process with another flag, and cannot leave a Sports state in a non-Sports world. A state of an older exe (saved while the model held the craft, mass 1e30) is put right from the originals the process knows, if it knows them; a new process cannot.
2. Hidden pilot and F7 cockpit parts (`vr_bridge.cpp`): the lists' count words are 0 while hidden. Before the serializing the real counts go back, after it zero again; on a load the lists are forgotten (nothing is written) and found and hidden again at the next first-person camera build.
3. Day / night clock control (`SKYO_CLOCK_CTL`): on a load it is switched off, the loaded clock runs (log: `[skyo-clock] ... a state was loaded: the clock control is off`). Page Up / Page Down / Insert start it again. Reset rather than saved, because its "mission's own time" (the value Delete returns to) cannot be restored from the state.
4. Pads: both ports are marked changed at a load (`skyo_qs::mark_pads_changed`), so the next frame hands the game the real pad, and a stick or button held at the saved moment does not stay.
5. Our smooth-motion history, the landing guide, far land, sea, textures: reset themselves after a jump (I97b: O).

## Build safety

`quick::load` now does what `load_state` does: `program_after_load()` and `apply_patches(false)` before the first frame. Each quick save gets a side file `<state>.skyo` with an id of the build: the hash of the patched program that booted (the code caves are in it) and the set of the run's patches (order does not matter, so the flat and the VR exe, which list the same patches in another order, agree). A quick load with a different id is **refused** (log `[skyo-quick] REFUSED: ...`, message "This quick save is from another build. Save again with F5"); one with no id file (made by an older exe) is loaded with a log line. Refused rather than patched over: the state brings back the old build's data words (far base, caves, tables) and only the every-frame patches could be put back, so a half-new memory could crash later or fly wrong. A save is cheap to make again. `skyo_qs::build_id()`.

## Career safety (the memory card)

A load never writes the card (that was already so). The game's career data is a raw copy of EE memory from 0x382580 (docs\PLANE_UNLOCK.md), so after a quick load to an older moment the game's NEXT own save writes that older career over the card. The runtime already keeps copies of the card file (`<card>.backups\`, first write of a run, then at most every 15 minutes). B101 adds: a quick load writes the card file up to date at once and the first card write after it copies the file to the backups folder first, whatever the time since the last copy (`iop::sio2::force_next_backup`; log `[skyo-quick] card guard ...`, then `[mc] backup of the card file before it is replaced`). **Tested (2026-12-20, `F:\build\b101`, O):** on the recording of 15 Dec 15:09 (a mission whose end saves to the card: 910 page writes) with a quick state made 1,800 frames before that save and a COPY of the card in which two unused bytes of the career pages (255, 274) were set to a newer value (ECC fixed): after a quick load and the replay to the mission end, the game's own save wrote the older RAM value back over both (card before the save 1, after 0). So **yes, the game's own save after a quick load overwrites newer progress** (of the slot it saves). The card before that save was kept in `card.backups` (equal to the copy with the newer bytes). A second test, with newer data in pages the save does not touch (another file of the card), kept it: only the file the game saves is affected. With the switch at 0 the second card write of a run (within 15 minutes of the first) is NOT copied first (observed: one backup in the run; with the switch at 1 two).

## Test hooks (not for players)

`PS2_TEST_KEYS=<frame>:<save|load>` (runtime), `SKYO_QUICK_TEST_SDLKEY=<frame>:<f5|f8|shift+f8>` (pushes the key into the window's event queue), `SKYO_QUICK_PAD_TEST=<from>-<to>:<hex pad bits>` (ORs pad bits into the pad at those fields).

## Not done / limits

Switch `SKYO_QUICKLOAD_HINT` (default 1; 0 = exactly as B101: no HOLD TO LOAD... message, no let-go lines; logged at start). B102 checks: the owner's recording of 20 Dec (`quick_..._f008006.state` with its `.inputs`, replayed with the test switch `SKYO_QUICK_REPLAY_HOLD=1`, which hands the bridge the recorded pad words between the recorded events as a held button gives them live) shows the hint from field 8188 and `let go after 6 / 11 / 13 fields` for the three short presses. The HOTAS tap / hold is untested without the device. A state is 56 MB and is not compressed. The message is not drawn over the pause screens or menus. Saving in the pause or in a menu was not tested.

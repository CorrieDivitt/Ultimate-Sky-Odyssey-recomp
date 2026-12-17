# The orange runway marker outside the minimap (FAULT 25; I51, 2026-12-16)

O = observed, I = inferred, G = guess. No source was changed. Pictures and scripts: `build\inv51\` (not in git, they show game art).

## Answer
- **It was our fault, not the game's.** The game draws the marker far outside the map on purpose and cuts it off with a GS scissor. Our HUD capture ignored the scissor.
- **The existing cut (`SKYO_VR_HUD_CLIP=1`, HUD_MISSION.md) removes it.** The owner's logs show it ON in VR runs 46, 48 to 51 and flat runs flat02, flat04, flat05. Earlier runs have no such line.
- **A tiny leftover remains with the cut on:** a sliver one game pixel wide can show in the wrong tile for a few fields (below). It is far too small to be the T the owner described.

## What bounds the marker in the game (O, code of the retail ELF)
| item | where | value |
|---|---|---|
| map centre | 0x1D5B50 | field pixel (88, 42) |
| map scale | 0x1D3690 | 64 px = 2000 m, height x 0.47; so the round map shows 2000 m |
| which runways are drawn | 0x1D3B78, limit 0x7CFFFFF | one corner within **4000 m** on each axis: twice the map's radius. No clamp, no hide at the edge |
| scissor | set at 0x1D5478, reset at 0x1D5B78 | x 24 to 151, y 12 to 71: the square around the round map |
| round mask | built by 0x1D4418, depth 0xFFFFFF0 | ring from radius 64 to 92 px. The marker's depth is lower, so it fails the depth test there |
- I: the two belong together. The square's corners are 90.5 px from the centre, just inside the ring's 92, so nothing can show outside the round map. Without the scissor, everything beyond 92 px appears.

## Pictures (O, replay of one recording, VR build skyo_next6)
The runtime's own frame and our HUD picture were saved in the same run, so they show the same moment.

| field | marker box, field px | runtime's own picture | ours, cut off | ours, cut on |
|---|---|---|---|---|
| 6300 | x 141-169, y 32-33 | short piece, ends at the rim | same | same |
| 6652 | x 164-193, y 19-31 | no marker | orange T right of the map | no marker |
| 7074 | x 196-225, y 16-28 | no marker | whole T, about 3.8 km away | no marker |
- In the headset view with the cut off, the T floats near the middle of the view (the catch-all tile). With the cut on it is gone.
- Flat build skyo_flat6, fields 6652 and 7074: no marker outside the map.
- Two more replays with our renderer off (one also with an empty patch list) show no marker outside either. They drifted from the recording (score 180 against 0), so they are not the same moment.

## The four hypotheses
- H1 (the original does it too): refuted by the runtime's own pictures.
- H2 (our HUD capture drops something): **confirmed**, it is the scissor. The round depth mask was already kept.
- H3 (a patch of ours): refuted as the cause. One switch, the cut, makes the difference with the same patches; no patched word lies in the minimap code.
- H4 (the runtime): refuted for this fault. Line thickness (the PCSX2 note) was not compared with a console.

## Other minimap items
- O: everything drawn between the scissor's set and reset is affected the same way: runway markers, the translucent orange route band, thin orange lines, and red and yellow marks. All are cut by the same switch.
- O: the orange arrow on the rim is drawn after the reset, at a fixed distance from the centre. It is meant to sit there.

## The leftover sliver (O, skyo_flat6, recording of run flat04)
- From field 11312 a route band piece (x 151-194) touches the last column inside the scissor. Its centre is right of the compass tile, so `hud_owner()` gives it to the tile `other`, which has no round mask.
- Seen in the pictures of fields 11313, 11317 and 11321: an orange tick a few pixels tall, away from the map. The log of flat04 has the same two lines (fields 11312 and 11488).

## Smallest fix (not built)
1. `add_panel_prim()` in `src\vr\vr_mesh.cpp`: a prim whose scissor is the minimap's (24,12 to 151,71) always goes to the compass tile (`route_prim(out, pi, 0)`), where the round mask also applies. Suggested switch: `SKYO_VR_MINIMAP_OWNER`, 0 = as now. In the three prim logs checked, flight prims had only this scissor or the full field.
2. Make the cut the default in every build: `hud_clip()` is off unless the build name is on a list. In the main tree's scripts, plain `skyo_flat`, `skyo_flat7`, `skyo_next5` and `skyo_next6` are not on it (the helpers' worktrees do list the last three). `SKYO_VR_HUD_CLIP=0` stays the off switch.

## Not checked
- The headset, and which build the owner last saw the fault in.
- Screens outside flight in VR (pause, briefing): the cut covers flight fields only.
- The sliver in VR pictures, and the proposed fix itself.

## The leftover tick, fixed (B52, branch sea2, skyo_next7 / skyo_flat8; O = observed)
- **Change:** `add_panel_prim()` in `src\vr\vr_mesh.cpp`: with `SKYO_VR_HUD_CLIP` on, a prim whose GS scissor is the minimap's (24,12 to 151,71, i.e. 24,12,152,72 after the +1) now always goes to the compass tile (`route_prim(out, pi, 0)`), where the round mask applies. Switch `SKYO_VR_MINIMAP_OWNER` (0 = as before, the code default; 1 = on, default only in skyo_next7 and skyo_flat8, set by `vr_bridge.cpp`). Log: the `[skyo-hud] HUD_CLIP` line gains "SKYO_VR_MINIMAP_OWNER on: 22 of them carry the minimap scissor and go to the compass tile" (field 2944; 18 at fields 5945 and 8946: flight prims with this scissor are 18 to 22 of the 22 to 24 clipped ones, so the premise of the proposal holds, O).
- **Check (O, replay of the recording of run flat04, 1600x900, crop of the pictures `build\sea2\pics\minimap_check.png`, rows skyo_flat7 / skyo_flat8 / skyo_flat8 with the switch 0):** the orange tick above the beach is there in skyo_flat7 at fields 11315 and 11317 and in skyo_flat8 with the switch 0 at 11317; it is gone in skyo_flat8 with the switch on at 11315, 11317 and 11321. At 11321 no run shows it (the tick comes and goes). Field 11313 has no picture in the skyo_flat8 run (the dump list hit other presents), so 11315 stands in for it.
- **Not checked:** the headset (VR path is the same code, not looked at in pictures), other scissors, fields outside this recording.

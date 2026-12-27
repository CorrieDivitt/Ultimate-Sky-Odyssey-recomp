# Windmill blades that jump on approach (I222, 2026-12-26)

O = observed, I = inferred, G = guess. Findings only, nothing changed. Evidence: `build\i222\keep\` (angle tables `angles_*.txt`: windmill, field, distance m, drawn angle mod 90, sharpness, game angle; log lines `anim_*.txt`; pictures). Scripts: `build\i222\*.py`.

## Answer
The jumps found are all made by OUR far copy (`vr_render.cpp`, `fo_angle` / `fo_anim_update`; `vr_bridge.cpp`, `far_anim_vblank`). The game's own blades turn without a break from their appearance to the plane passing them.

Mission: Heart of the Mine (stage 3), chunk (30,18), seven windmills (records 7-12, 15) around x 120900, z 73500. The four blades repeat every 90 degrees, so a jump looks like 45 degrees at most.

1. **Hand-over (always, once per windmill).** O: the game creates its windmill when |dx| and |dz| are under 2300 m, with angle 0. Ours runs from the start of the program with an unrelated angle. The owner's flat run (`b220\owner\2026-12-26_00-25-51`): seven jumps within 232 fields (3.9 s).
2. **The turning speed is re-estimated (repeats about once a second per live windmill).** O: `fo_upf_` is the mean of all samples and is multiplied by ALL fields since the start (or the last live reading). One pause while a windmill is live gives one bad sample (0.177), then the mean creeps back 0.589, 0.726, 0.794 ... and every step throws all windmills that are still far. It stays wrong for the rest of the session. O: 12 owner runs of 25 December have such a drifted mean, but there it came after the windmills of that approach had already changed over, so it would only show on a later approach in the same session. His latest b220 run has no drift. So it is NOT proven that this is what he saw.
3. **Dead actors are read (after windmills have been removed once: flying back, a loaded state; I: retry).** O: destroyed actors keep their record number, and `far_anim_vblank` does not check that the actor is alive. Ours then takes a frozen, wrong angle. During the overlap both copies are drawn: eight blades for about 9 fields (`handover_two_crosses.jpg`; the extra cross is at 113 degrees = dead slot 48).

## Pictures measured (flat, 120 m/s, 3800 m to 300 m)
| run | result |
|---|---|
| default, no pause | one jump per windmill at 2280-2470 m; steady before and after |
| pause while windmill 10 is live | windmill 7 alone: about 15 more jumps of 10-42 degrees between 2968 and 2294 m |
| same pause, SKYO_VR_FAROBJ_ANIM_UPF=1 | the repeats go (4 marks, noise level); hand-over stays |
| SKYO_VR_FAROBJ=0 | no windmill beyond the hand-over, no jump after it |
| SKYO_VR_FAROBJ_ANIM=0 | far blades stand still, then the hand-over |
| SKYO_VR_SMOOTH=0 | as default: smooth motion is not the cause (it moves the camera only) |
| SKYO_VR_FAROBJ_OVERLAP=0 | no double cross, but one picture without a windmill |
| VR, with the pause | the log shows the same faults 1 and 2 (pictures not measured) |

## The original game
O: no reset while visible. The windmill does not exist beyond 2300 m, appears at angle 0 and turns at a fixed rate; removed beyond 2500 m.

## Blades are solid
O: plane held in the blade circle of windmill 10: crash at blade angle 108.5; entered between two blades: 131 steps unharmed, then crash at 18.0 (the same place mod 90). So the near picture must keep the game's angle.

## Waterwheel and others (code only)
Waterwheels (type 56, five records, chunks (7,36) and (8,36)) use the same code: all three faults apply. Other far objects stand still in our copy.

## Proposed fix (drawing only)
- Advance our angle by the game's own step count, one step at a time; drop the measured mean.
- Ignore dead actors (I: actor+0x17C is cleared by the destroy routine 0x182E88; check it first).
- Before the hand-over, run our blades slightly faster or slower so that they are at 0 (mod 90) when the plane reaches 2300 m. Risk: a sudden speed or course change leaves a small jump; the slow windmills (0.5 degrees a step) need the longest run-up. The waterwheel's symmetry must be checked first.

## Open
- The owner sees jumps "all the way in". Not reproduced below about 2280 m: there only the game's copy is drawn, and it was steady.
- "Worse in flat": no cause found.

## Fix (B222)
Branch view (`build\wt_view`), `vr_render.cpp` (`fo_phase_update`, `fo_symmetry`), `vr_bridge.cpp` (`far_anim_vblank`). Drawing only. `SKYO_VR_FAROBJ_PHASE=0` = the old behaviour. Exes and owner scripts `build\b222`.

- Our angle advances by the game's step count (0x283FA0) at the record's rate; no measured mean.
- Destroyed actors are ignored. Proven: destroy routine 0x182E88 clears the spawn flag (0x182EF0) and actor+0x17C (0x182EF4); node count +0x1B8 stays.
- The game's windmill cannot be hidden with what exists (captured prims carry no object identity, only tags for the own aircraft and the land), so the fallback: before the game creates it, ours turns at 0.5 to 1.5 x normal so that it is at the game's start angle when the plane gets there. The game creates it when |dx| and |dz| to the plane are under 2300 m (seen: 2290 to 2300).
- Symmetry from the model at start: windmill 90 deg (hand-made blades, up to 2.5 m off each other); both waterwheel models 360 deg (paddles repeat, other parts do not), so a wheel may need up to 12 s of approach.

| hand-over step, flat 120 m/s (deg, windmills 10 11 12 9 15 8 7) | |
|---|---|
| switch 0, from pictures | 42 28 21 40 31 35 22 |
| fix, from pictures (pictures 6 fields apart) | 2.5 1 0 0.5 2 2 4 |
| fix, angle difference in the log: straight, pause, fly back and again | 0.6 at most |
| fix, log: 250 m/s / VR / one waterwheel | 1.0 / 0.5 / 0.5 |

Pictures from 2300 to 300 m (every third field, smooth motion on) show steady blades; single samples off by 6 to 16 deg in the tables are the measuring (HUD and another windmill over the blades; two checked by eye). The jumps "all the way in" the owner saw are still not reproduced.

Limit: a sharp turn or a big speed change in the last seconds before 2300 m leaves a step (45 deg at most).

# Status, 2026-12-16

## Tested by playing

| Part | State |
| --- | --- |
| VR in all camera views | Works (SteamVR, Steam Frame headset, RTX 4090) |
| Flat screen, wide and ultrawide | Works |
| Smooth motion above 60 | Works in VR first person and in the flat version's outside views |
| Far land and scenery, no fog | Works |
| New sea, birds, rain, sun behind land | Works |
| Sharper textures (4x) | Works in both; you make the pack from your own disc |
| HOTAS (T.Flight Hotas X) | Works |

Only one PC has been used so far. AMD and Intel graphics cards and other headsets are untested.

## Known faults

- **Ghost wings (VR, first person):** the Me-262's moving wing flaps and wing-tip lights float beside the wing, because smooth motion treats them as scenery. A fix for all planes is being made.
- **Vines by the sea cave pop in and out:** about 2 km away neither the game nor our far copy draws them. A fix is being made.
- **Low camera over the sea (flat):** the game dropped to half speed. Fixed here (`skyo_flat6`), not yet tested by a player.
- **Saving in the flat version** can pause the picture for about 0.6 seconds.

## Planned

1. Sun shadows and better light on land ([GRAPHICS_PLAN.md](GRAPHICS_PLAN.md)).
2. A settings menu ([PC_FEATURES.md](PC_FEATURES.md)).
3. Smooth motion in the outside views in VR ([SMOOTH_OUTSIDE.md](SMOOTH_OUTSIDE.md)).
4. Widescreen pause screen, an on-screen clock, lit windows at night, quality presets.
5. A setup that builds the game from a player's disc without any command line.
6. Later: the headsets' own hardware (Steam Frame without a PC, Quest 3).

## Good places to help

- Follow [BUILDING.md](BUILDING.md) on a clean PC and fix whatever it gets wrong.
- Play on AMD or Intel graphics, or with another headset.
- Play adventure mode from start to finish. Most testing so far was short flights.
- Try a joystick or HOTAS other than the T.Flight Hotas X (`config/hotas.ini`).
- The European and Japanese releases: every address in the docs is for the USA release.
- File formats and game logic: [README.md](README.md) lists what is understood so far.

# Status, 2026-12-17

## Tested by playing

| Part | State |
| --- | --- |
| VR in all camera views | Works (SteamVR, Steam Frame headset, RTX 4090) |
| Flat screen, wide and ultrawide | Works |
| Smooth motion above 60 | Works in VR first person and in the flat version's outside views |
| Far land and scenery, no fog | Works |
| New sea, birds, rain, sun behind land | Works |
| Sharper textures (4x) | Works in both; you make the pack from your own disc |
| Sun shadows of mountains and canyons | Works in both. Trees, buildings and aircraft do not cast them yet |
| Lightning that lights up land, sea and sky | Works in both, softer in VR, with an off switch |
| Landing guide on any runway | Works in both (F12) |
| One open world in Free Flight | Works; the edge of the map still turns you back |
| HOTAS (T.Flight Hotas X) | Works |

Only one PC has been used so far. AMD and Intel graphics cards and other headsets are untested.

## Known faults

- **Foam along the shore:** calmer since the latest builds, and no longer like static in caves, but the shoreline still needs work. Set aside for now ([NEW_SEA.md](NEW_SEA.md)).
- **Saving in the flat version** can pause the picture for about 0.6 seconds.

## Planned

1. Sharper menus and mission briefings in the flat version. Being built.
2. A much higher altitude limit in Free Flight ([ALTITUDE.md](ALTITUDE.md)).
3. A settings menu ([PC_FEATURES.md](PC_FEATURES.md)).
4. Smooth motion in the outside views in VR ([SMOOTH_OUTSIDE.md](SMOOTH_OUTSIDE.md)).
5. Widescreen pause screen, an on-screen clock, lit windows at night, quality presets.
6. A setup that builds the game from a player's disc without any command line.
7. Later: the headsets' own hardware (Steam Frame without a PC, Quest 3).

## Good places to help

- Follow [BUILDING.md](BUILDING.md) on a clean PC and fix whatever it gets wrong.
- Play on AMD or Intel graphics, or with another headset.
- Play adventure mode from start to finish. Most testing so far was short flights.
- Try a joystick or HOTAS other than the T.Flight Hotas X (`config/hotas.ini`).
- The European and Japanese releases: every address in the docs is for the USA release.
- File formats and game logic: [README.md](README.md) lists what is understood so far.

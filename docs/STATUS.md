# Status: version 0.5.1-beta

## Tested by playing

| Part | State |
| --- | --- |
| VR in all camera views | Works (SteamVR, Steam Frame headset, RTX 4090) |
| Flat screen, wide and ultrawide | Works |
| Smooth motion above 60, with even motion in flat | Works |
| Far land and scenery, no fog | Works |
| Forests, sky and clouds, night and moon, sun shadows, plane light | Works in both |
| New sea, rivers and lakes, birds, rain, sun behind land | Works |
| Dark caves with the lamp, stronger cliffs, HIDE ALL | Tried in flat and in VR (Steam Frame) |
| Table-top briefings (VR only), wind display | Work |
| Achievements (casual mode, optional) | Work |
| Sharper textures (4x) | Works in both; you make the pack from your own disc |
| Lightning that lights up land, sea and sky | Works in both, softer in VR, with an off switch |
| Landing guide on any runway | Works in both (F12) |
| One open world in Free Flight | Works; the edge of the map still turns you back |
| HOTAS (T.Flight Hotas X) | Works |

Only one PC has been used for playing so far; short automatic tests also ran on a GTX 1080 Ti and a GTX 1650. AMD and Intel graphics cards and other headsets are untested.

## Known faults and limits

- **VR speed:** in dense woods the frame rate can fall well below the headset's rate, even on an RTX 4090. Lower Forest, sun shadows or the resolution.
- **Flat, full screen:** the very heaviest places may still stutter now and then.
- **Caves:** not every mission with a cave has been flown with the new cave light.
- **Foam along the shore** still needs work ([NEW_SEA.md](NEW_SEA.md)).
- **Saving in the flat version** can pause the picture for a moment.
- Some objects still appear late at long draw distances.
- There can be a short slowdown in the mine.
- In Sky Canvas briefings the PC OPTIONS hint still shows for about a second.
- Some testers' crashes point at the NVIDIA shader compiler. 0.5.1 fixes one such crash, found on a GTX 1080 Ti; if yours still crashes, please send the logs.
- The Controls tab was tested mostly with virtual devices; two identical USB controllers can swap places after unplugging.
- In the cockpit view the ghost shows only its landing gear; in flat first person with a ghost loaded, your own shadow and trails are hidden.
- Only the boot movie is confirmed sharp.
- The ANY% New Game auto-start is not built yet; LiveSplit output is untested.
- Sports Model steep dives with a long draw distance can slow the game for a moment; dotted white patterns can show on far islands; the first minute of the first start can stutter.

## Next

Cockpits, and a round of VR testing of the newest graphics.

## Good places to help

- Follow [BUILDING.md](BUILDING.md) on a clean PC and fix whatever it gets wrong.
- Play on AMD or Intel graphics, or with another headset.
- Play adventure mode from start to finish. Most testing so far was short flights.
- Try a joystick or HOTAS other than the T.Flight Hotas X (`config/hotas.ini`).
- The European and Japanese releases: every address in the docs is for the USA release.
- File formats and game logic: [README.md](README.md) lists what is understood so far.

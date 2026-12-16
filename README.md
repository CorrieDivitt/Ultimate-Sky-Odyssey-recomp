# Ultimate Sky Odyssey Recomp

Sky Odyssey (PS2, 2000, USA release `SLUS_201.34`) as a native Windows PC port with full stereo VR. Work in progress, private.

- Every camera view in stereo VR, through SteamVR (made for the Steam Frame headset).
- Land drawn to the edge of the world, with no fog and no pop-in.
- A seat, gauges and controls for each plane; horizon lock and pitch lock; HOTAS support (Thrustmaster T.Flight Hotas X).

**You need your own copy of the game.** The repository holds no disc image or recompiled game code. Some notes mention pictures that are not included, because they show the game. `gamefiles/`, `extracted/`, `external/`, `build/` and `saves/` stay on the local PC and are ignored by git.

## Folders

| Folder | What it holds |
| --- | --- |
| `src/vr` | Our VR renderer |
| `tools` | Build script, launcher, far-land builder, and our patches to the PS2 recompiler |
| `config` | HOTAS, HUD and cockpit settings |
| `docs` | Findings about the game and notes on each part of the port |

Credits and licences of the projects we build on: `THIRD_PARTY_NOTICES.md`.

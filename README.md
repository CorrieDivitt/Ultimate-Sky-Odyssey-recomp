# Ultimate Sky Odyssey Recomp

Sky Odyssey (PS2, 2000, USA release `SLUS_201.34`) as a native Windows PC port, for a normal screen and for VR. The game's code is recompiled to a PC program, and our own Vulkan renderer draws the 3D world.

This is work in progress. There is no ready-made download: you build it on your PC from your own disc.

**You need your own copy of the game.** This repository holds no disc image, game files, recompiled game code or game pictures, and it never will. Please don't ask for them or post them here.

## What works

- **VR:** every camera view in stereo, through SteamVR. It is tested on one headset, the Steam Frame.
- **Flat screen:** any window shape up to ultrawide, with the gauges at the edges of the screen.
- **Smooth motion** above the original 60 pictures a second, in both versions.
- Land and scenery drawn to the edge of the world, with no fog.
- New sea, sharper textures made from your own disc, and a sun that hides behind land.
- A seat, gauges and controls for each plane in VR, plus horizon lock and pitch lock.
- Right-stick camera, gamepad, and HOTAS (Thrustmaster T.Flight Hotas X).

Known faults and what comes next: [docs/STATUS.md](docs/STATUS.md).

## Where to start

| You want to | Read |
| --- | --- |
| Build and run it | [docs/BUILDING.md](docs/BUILDING.md) |
| Help | [CONTRIBUTING.md](CONTRIBUTING.md) |
| See what is broken or planned | [docs/STATUS.md](docs/STATUS.md) |
| Learn how the game works inside | [docs/README.md](docs/README.md) |

## Folders

| Folder | What it holds |
| --- | --- |
| `src/vr` | Our renderer, for VR and flat screen |
| `tools` | Build scripts, launchers, disc tools, the far-land and texture-pack builders, and our patches to the recompiler |
| `config` | HOTAS, HUD and cockpit settings |
| `spikes` | Small test programs |
| `docs` | Findings about the game, and notes on each part of the port |

`gamefiles/`, `extracted/`, `external/`, `build/` and `saves/` exist only on your PC. Git ignores them.

## Credits

The port is built on [ps2-native-recomp](https://github.com/exoteric33/ps2-native-recomp) by Samir Nuri and exoteric33. All borrowed code and its licences: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Our own code and notes are under the [MIT licence](LICENSE). It covers our work only, not the game, and not a program built from the game: that contains the game's own code, so don't share it.

Sky Odyssey belongs to its copyright holders. This is an unofficial fan project with no connection to them.

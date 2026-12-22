# PC features for the flat version, and how to offer the settings (I-19, 2026-12-15)

O = observed in code or files, I = inferred, G = guess. Static reading only: nothing was built or run. "PNR" = `external\ps2-native-recomp`.
Sizes: small = one builder task, medium = a few tasks, large = its own line of work. All sizes are I.

## Short answer
- PNR already has a good base: an in-game menu (F1, or Select + Start) that pauses the game and works with keys, mouse and controller; keyboard remapping; quick saves; full screen; rumble; crash and problem reports.
- Missing: volume, controller remapping, monitor choice, exclusive full screen, a VSync choice for players, any aspect besides 4:3 and 16:9, a field of view setting, presets, and one place for our own settings.
- Recommended settings UI: **both**, from one settings file. An in-game Dear ImGui panel for everything (built on the quick menu's existing pause and input code), and a small launcher for what must happen before the game starts (disc, first build, flat or VR).
- Biggest obstacle to a normal install: the program contains code translated from the game, so it can't be shipped. Each player's PC has to build it from their disc, and our build is not yet possible from a disc alone.

## 1. What exists now
| Feature | State | Evidence (O unless marked) |
|---|---|---|
| Window | Resizable, opens at 960x720 (1280x720 with `--widescreen`), centred | `host\window.cpp:2290,2299` |
| Full screen | Borderless desktop only (`FULLSCREEN_DESKTOP`); F11 or menu. No exclusive mode, no monitor choice; size and mode are not saved | `window.cpp:1252,2290`; no `SDL_GetNumVideoDisplays` / `SDL_SetWindowDisplayMode` in the file |
| VSync | Automatic: Mailbox, then Immediate, then Fifo. Only a developer variable, `PS2_PRESENT_MODE` | `runtime\src\gs\gpu\gpu.cpp:6238-6257` |
| Resolution | PNR renderer: 1x to 4x, live from the menu, saved as `scale` | `window.cpp` `menu_command` (Command::scale), `keymap.cpp:162` |
| Our renderer | Eye size 1.4x, MSAA 8, anisotropic 16, as environment variables read at start | `src\vr\vr_render.cpp:392,568,621` |
| Aspect | 4:3 or 16:9 only, in the present pass. `--widescreen` also tells the game's system settings the TV is 16:9 | `gpu.cpp:3712,6551,6651,6859`; `runtime\src\kernel.cpp:702` |
| Field of view | No setting. Two known game words: 0x283488 (image scale) and 0x26C300 (clip width) | `docs\CAMERA_CULLING.md:26`, `docs\RESOURCES.md:21-26` |
| Keyboard, mouse | Full layout; the mouse can push a stick, with speed, invert and dead zone | `host\keymap.hpp:34-46`, `saves\keys.ini` |
| Key remapping | In the menu (Change keys), swaps conflicts, writes the file; also hot-reloaded on focus | `window.cpp:552,1406` |
| Controller | Any controller SDL2 knows, hot-plug, two ports, extra layouts from `gamecontrollerdb.txt`. Buttons fixed in code: **no remapping** | `window.cpp:74-82,2257` |
| HOTAS | One device opened by name or GUID, mapping in `hotas.ini`, hot-reloaded, no UI | `window.cpp:989`, `config\hotas.ini` |
| Rumble | Sent to controllers; `PS2_RUMBLE=0` turns it off, `=1` forces it on. Unset: on, but off automatically in hidden or offscreen helper runs (`PS2_WINDOW_HIDDEN=1` / `SKYO_VR_OFFSCREEN`); log line `[pad] rumble to controllers: ...` (B132, patch `skyo_rumble`). No strength setting. The game does set up vibration | `window.cpp:258-276`, `docs\RIGHT_STICK.md:62` |
| Crash report depth | The crash lines in the log now show up to 24 stack frames (module + offset, and the function name for our own program), the thread's name and id, so a crash inside a graphics driver DLL (`nvgpucomp64.dll`, `nvoglv64.dll`, `nvwgf2umx.dll`, `vulkan-1.dll`) shows who called it. `SKYO_CRASH_FRAMES=<n>` (default 24, at most 64; 0 = the old 8). Start-up log line `[crash] stack depth: ...` (B134, patch `skyo_diag`). Test: `PS2_CRASH_TEST=emu:access` (an existing switch) | `host\crash.cpp`, `runtime\src\skyo_diag.cpp` |
| Thread names | Every thread of ours is named (`SetThreadDescription`, looked up so an older Windows still runs) and logs `[threads] <name> id <tid>` once; the crash report names the crashing thread from it. `SKYO_THREAD_NAMES=0` turns the new names and lines off (the old names stay). Start-up line `[threads] thread names and ids in the log: ...` (B134, patch `skyo_diag`) | `runtime\src\skyo_diag.cpp`, `runtime\src\system.cpp enter_thread` |
| Pipeline log | One log line each time a shader module or pipeline is built (wgpu render / compute, and the Vulkan ones of our renderer): `[skyo-pipe] #N <backend> <kind> key <hash> frame <n> thread "<name>" (id <tid>) <ms> ms`; after 200 lines only a summary per minute (`[skyo-pipe] last 60 s: ...`). `SKYO_PIPE_LOG=0` = off. The launcher's log thinning never thins `[crash]`, `[threads]` and `[skyo-pipe]` lines. Start-up line `[skyo-pipe] a line per shader / pipeline built ...` (B134, patch `skyo_diag`). No change to the game or the pictures | `runtime\src\skyo_diag.cpp`, `hwdraw.cpp`, `gpu.cpp`, `vr_render.cpp` |
| Far waterfalls | B136: the far copy of the waterfalls (far-object type 52, beyond the game's 2000 m) is drawn with AIM 332 (white water) instead of AIM 333 (red image with a white glyph). `SKYO_VR_FAROBJ_TEXFIX=0` = old red; `SKYO_VR_FAROBJ_SKIP_TEX=<AIM id>` skips far groups with that texture (fallback). Needs a farobj.bin built by the B136 `build_farobj.py` (log line `[skyo-obj] TEXFIX`); B144: the beta set-up rebuilds an older file (`docs\BETA_BUILD.md`). Flat and VR | `docs\OBJECT_POPIN.md` O8 |
| VU0 far words | B137: `SKYO_FAR_SORTED=1` (else `SKYO_FAR_VU0`) writes the far words into the VU0 micro memory itself every vblank, so it holds after a state load (log `VU0 micro memory far words 2000 -> 12000`). Measured: no change to the water pool above the first Labyrinth waterfall, +0.5 ms CPU, 2 interpreter-run VU0 programs: default off. The real 2000 m cap is the game's sort-table insert (0x19C408, slot = 2400 - (w + 400)). Flat and VR | `docs\FAR_BUILD.md` B137 |
| See-through effects 0x68 / 0x69 distance | B139: `SKYO_FX68_DIST=<m>` (unset = `SKYO_MARKER_DIST`, so 8000; 0 = stock 1400 / 1800 m) raises the quad cut (stock 1400) and the 3D cut (stock 1800) of the class 0x68 draw routine and keeps quads past the ~2000 m sort window in the farthest slot (clamp 1992); `SKYO_FX68_QUAD`, `SKYO_FX68_3D`, `SKYO_FX68_SORT` (each 0 = that part stock). Needs the far_cave pnach (B139 words); log `[skyo-fx68]`. Flat and VR. About +2 ms CPU at the Labyrinth waterfall. See `OBJECT_POPIN.md` B139. |
| Pool water above the first Labyrinth waterfall (class 0x67, record type 134) | B143: `SKYO_FX67_DIST=<m>` (unset = `SKYO_FX68_DIST`, then `SKYO_MARKER_DIST`, so 8000; 0 = stock 1800 m) lifts the per-quad cut (0x1A9AC8, stock 1800) and clamps the sorted-list depth (1992, helper 0x1CDDE4); `SKYO_FX67_CUT`, `SKYO_FX67_SORT` (each 0 = that part stock). `SKYO_POOL_SPAWN=<m>` (default 6000; 0 = stock 2300 spawn / 2500 despawn) raises the actor spawn box (0x1D9490) and the despawn box (0x182CE8, spawn + 200 m) for record / actor type 134 ONLY; `SKYO_POOL_SPAWN_BOX`, `SKYO_POOL_SPAWN_DESPAWN` (each 0 = that part stock; despawn 0 with a big spawn box makes the actor spawn and despawn in turn). Needs the far_cave pnach (B143 words); log `[skyo-pool]` (settings, and a census every 30 fields on change / 600: type-134 actors, actor and node pool use). Flat and VR. See `OBJECT_POPIN.md` B143. |
| Sound | Default device, 48 kHz stereo, mute variable only. **No volume** (no gain code in `window.cpp` or `stretch.*`) | `window.cpp:2332-2334` |
| Save states | F5 / F8 and the menu; newest 20 kept; written by a worker thread | `runtime\src\quick_keys.inc:1-30,1078` |
| Memory card | Backups (10 kept), damage check and repair | PNR `README.md`, "Saves and checks" |
| Screenshots | No player key. F9 writes a problem report folder, with states and a log | `window.cpp:1719`, `quick_keys.inc:1084` |
| Crash reports | Local report with stack, written to the log | `host\crash.cpp:41-79` |
| Intro skip | Yes, `SKYO_SKIP_INTRO=2` | `docs\INTRO_SKIP.md` |
| Language | `--language` / `PS2_LANGUAGE` exist, for discs with several languages | `kernel.cpp:696-702` |

**The quick menu** (`host\quickmenu.cpp:110-114`): Resume, Save, Load, Look, Resolution, Text filter, Overscan, Full screen, Show keys, Change keys, Quit.
It is a picture made on the CPU with a built-in 5x8 ASCII font (`quickmenu.cpp:11-13`), laid over the window by PNR's present pass (`overlay.hpp`). It is not in the game's picture, and nothing in `src\vr` draws it, so it is not visible in the headset (I).

**Settings files:** `keys.ini` beside the memory card (keys, mouse, look, scale, text filter, pace: `keymap.hpp:34-46`, `window.cpp:2262`), `hotas.ini`, `skyo_vr_hud.ini`, `skyo_vr_dash.ini`, plus well over 100 `SKYO_*` environment variables. The HUD and dash files reload while playing (`vr_render.cpp:2864,3168`). Most `SKYO_*` values are read once into statics (about 50 such reads in `src\vr`).

**`app\` and `Start.cmd`:** a PowerShell 5.1 + WinForms app (3,522 lines, plus `ui.cs`). It downloads portable build tools (about 312 MB), builds from a disc image, lists games, plays, makes a shortcut, applies patches and updates itself. `server\report-inbox` is empty here. `web\` is the page for PNR's browser build; we don't use it.

### Two traps in our own settings (O)
1. **Menu choices for resolution and look are lost at the next start in the main build.** `vr_bridge.cpp:32` sets `PS2_SCALE=2` and `PS2_LOOK=sharp` as defaults. PNR then treats both as forced (`window.cpp:2266,2272`): `look` is not written (`:1246`), and the saved `scale` is ignored.
2. **`SKYO_VR=0` is not "our game without a headset".** The defaults code returns early (`vr_bridge.cpp:60-61`), so the flat game also loses intro skip, HOTAS, the field-jitter fix, 2x resolution, the long draw distance and the unlocked planes.

## 2. What the reference projects offer
| Source | What | Language, size | Licence | Use |
|---|---|---|---|---|
| Vib-Ribbon VR `apps\launcher\launcher.cpp` | Disc picker with a check against known discs; Display, Controls and About tabs; play on monitor or headset; writes the game's save file | C++, 802 lines, Dear ImGui v1.92.9b + SDL3 static; exe 3.3 MB | MIT | **Best launcher base** |
| Vib-Ribbon VR `tools\package\build-release.ps1`, `docs\RELEASING.md`, `.github\workflows\ci.yml` | One-command zips, checksums, notices, CI | PowerShell, YAML | MIT | Copy the process |
| BozoEngine `runtime\app\panel.cpp`, `video_settings.cpp`, `input_bindings.cpp` | In-game settings window (F2): mode, render scale, anti-aliasing, widescreen, rumble strength, mouse, bindings; `video.ini` | C++, 810 + 627 + 632 lines, ImGui v1.92.7 + SDL3 + OpenGL 3 | MIT | **Best in-game pattern**; its SDL3 and OpenGL parts need changing |
| Pepsiman `src\RepsiMan\psxrecomp\runtime\launcher` | RmlUi launcher shown in the game window before boot | C++, 1,310 lines, RmlUi + FreeType + OpenGL 3.3 | Framework: **PolyForm Noncommercial**. RmlUi: MIT | Ideas only |
| recomp-ui | Not on disk: `pepsiman-vr\framework_pins.txt` says `<missing>` | - | not checked | None |
| PNR `app\` | First build from a disc, with progress and error texts | PowerShell + C# | MIT | Reuse the build steps and portable tools |

## 3. In-game menu, launcher, or both
| | Extend the quick menu | Dear ImGui panel in the game | Launcher only |
|---|---|---|---|
| Cost | Small per entry | Medium once, then small per entry | Small to medium |
| Live changes | Yes | Yes | No: restart to see a change |
| Looks | Pixel font, ASCII only, lists | Sliders, tabs, scalable fonts | Same as ImGui |
| Controller | Yes, done | Navigation is built into ImGui; the remap page is ours | Possible, less expected |
| VR | Its picture can be shown on a panel | Draw into a texture, show it on the panel | Hard to reach with a headset on |
| First run with no game built | No | No | **Yes, the only option** |

Does ImGui fit? (O, in the v1.92.9b source already fetched by Vib-Ribbon VR) It ships backends for SDL2, Vulkan and WebGPU, and the WebGPU one has a wgpu-native switch. PNR uses SDL2 and wgpu-native; our renderer is Vulkan 1.1 with ordinary render passes (`vr_render.cpp:308,705`), which the Vulkan backend accepts. So it fits whichever renderer draws the flat picture. Not compiled or tried here.

**Recommendation: both, in this order.**
1. **One settings file and one settings object in code** (medium). Values from the file, with environment variables still winning for tests. Each value is marked live or "next start". This fixes both traps above, and everything else depends on it.
2. **In-game ImGui panel** (medium). Keep the quick menu's pause, input blocking and key capture (`window.cpp:1342-1440,1534`). Draw ImGui into a texture: the flat window shows it as an overlay, and VR can later show the same texture on a panel.
3. **Small launcher** (medium) from Vib-Ribbon's: choose the disc, build, Play flat or Play VR, plus a few settings needed before start. Same toolkit, same file.

Stopgap: volume, VSync and 16:9 can go into the quick menu first if the owner wants them soon.

Can be changed live: volume, rumble, HUD, camera, FOV (G), full screen, VSync (PNR can reconfigure its surface), PNR resolution. Needs buffers rebuilt: our renderer's resolution and anti-aliasing. Next start: flat or VR, graphics API, far-land files.

## 4. Ranked feature list
### Must
| Feature | Status |
|---|---|
| Flat mode with our full settings, no headset needed | Medium to large; depends on the renderer choice (I-15) |
| One settings file + in-game settings menu | Medium (menu shell exists) |
| First-run disc set-up and build | Large (section 5) |
| Resolution scale | Exists in PNR's renderer; small to medium in ours |
| 16:9 with correct FOV and culling | Small to medium: known patch words, shape switch exists |
| Windowed, borderless, monitor choice, remembered | Borderless exists; the rest small |
| VSync choice | Small |
| Volume and mute | Small (one gain in the audio callback) |
| Controller support, hot-plug | Exists |
| Controller remapping | Small to medium |
| Keyboard controls + remapping | Exists; flight with keys is all-or-nothing on the stick, so add smoothing: small |
| Skip intro | Exists; needs to be on in flat mode: small |
| Normal saves with backups | Exists |

### Should
| Feature | Status |
|---|---|
| Ultrawide 21:9 and 32:9 | Medium: free aspect in the present pass, FOV words, HUD placement, full-screen effects |
| FOV slider | Medium: culling must follow (the 0x26C300 word) |
| Frame rates above 60 | Large; I-16 owns this |
| HUD scale and position | Medium: gauges are already separate in our VR path; the flat path has none |
| Mouse flight with sensitivity and curve | Small to medium: mouse-to-stick exists, never tuned for flying |
| Rumble strength / off | Small |
| HOTAS in the menu, other sticks and presets | Medium: one device, ini only |
| Camera options (invert, speed, distance, hide frame, horizon lock) | Small to medium: exist for VR as variables and buttons |
| Graphics presets (Original, Enhanced, Ultra) | Small once the settings file exists |
| Pause when the window loses focus | Small |
| Screenshot key | Small |
| Quick saves | Exists; loading with our renderer running is unchecked |

### Nice
| Feature | Status |
|---|---|
| Save manager (choose card, restore a backup) | Medium |
| Accessibility: hold/toggle, larger HUD, colour choices, reduced camera motion | Small each once settings exist |
| Multi-monitor surround | Follows from ultrawide; several views at once is large |
| Exclusive full screen | Small to medium; little gain over borderless (I) |
| Output device choice | Small |
| Menu languages | Medium. The game itself is the USA disc; other languages would need other discs |
| Problem report sent by the player | Medium; ours must not go to PNR's inbox |

## 5. A first-time player today
There is no player route. Following the repository, someone with only a disc image must:
1. Clone PNR at commit b33a00b and apply our patch by hand (`tools\pnr_patches\README.md`).
2. Install llvm-mingw, CMake, Ninja, Python 3, Git Bash **and the Vulkan SDK**, and supply OpenXR headers and a static loader (`CMakeLists.txt:143-163`). PNR's portable tools include neither Vulkan nor OpenXR.
3. Build the tools, then the game. `tools\build_skyo_vr.sh` expects `games\skyo_aot` to exist already, with its recorded vector programs.
4. Extract the disc (`tools\iso_extract.py`) and make the far-land files: `build_farland.py` and `build_farobj.py` need numpy and default to fixed paths on this PC (`:448-449`, `:157-160`).
5. Provide a save card: the launcher refuses to start without `saves\skyo_owner.ps2` (`play_skyo_vr.ps1`).

**Times and sizes (O, this 8-core PC):** far land 110 s (`build\farland\build_v2.log`) for a 669 MB file; far objects 13 MB; disc 2.3 GB; game folder in PNR 2.4 GB (the disc is a hard link here; on another drive it is a second copy). The compile steps in `.ninja_log` add up to 949 s across all cores, so roughly 1 to 2 minutes here and perhaps 5 to 10 on a 4-core PC (I). No clean start-to-finish build has been timed.

### Biggest obstacles, in order
1. **The finished exe can't be given out.** `ps2run.exe` contains C++ translated from the game (`docs\LICENCES.md`), and PNR's README says the same about sharing builds. The far-land files are also game data. So the download holds our source plus a set-up program, and the player's PC does the build.
2. **The recorded vector programs.** The fast build uses 189 recorded files in `games\skyo_vr\vu1`, which are game code. `docs\AOT_COVERAGE.md` finds the entry points can't all be derived from the disc. Likely way out (I): ship only the list of entry addresses and cut the programs from the player's own disc. Without them it still runs, but slower.
3. **Vulkan SDK and OpenXR needed to compile.** Ship our renderer as a prebuilt library, or include the import library, headers and loader (I; check licences).
4. **No set-up program of our own.** PNR's app does most of the job, but not our patch, far land or saves. Its self-update fetches PNR's own code and would probably overwrite our changes (I), and its "Send a report" goes to PNR's author. Turn both off in anything we release.
5. **Fixed paths, numpy, required save card.** Small fixes: relative paths, a bundled numpy (or a C++ port), and an empty card made at first start.
6. Unsigned downloads that compile and run a program may trigger Windows warnings or virus scanners (G).

Target flow (I): unzip, start the launcher, choose the disc, the launcher checks it against the known hash, 300 to 400 MB of tools are downloaded, about 5 to 10 minutes of building with a progress bar, Play.

## 6. Not checked
- Nothing was run. The present mode actually used, rumble, 16:9 and mouse flight in this game are unverified.
- Whether the FOV words cover every camera and cutscene, and how the HUD reacts to a wide picture.
- Quick load while our renderer runs, and whether the headset picture keeps updating while the quick menu holds the game.
- Dear ImGui with our compiler (llvm-mingw).
- The game's own options menu (sound, vibration, controls): menus drawn as pictures were not looked at.
- The legal remarks are judgement, not legal advice.

## B142: pause screen with many map markers (flat)
- The widescreen pause (gameplay at the sides, `SKYO_PAUSE_OURS`) accepted at most 64 pause UI prims. A mission pause whose map box holds many waypoint markers (71 prims, about 6 per marker) fell back to the game's boxed 4:3 picture with blurred sides. `SKYO_PAUSE_UI_MAX` (flat, default 160; 64 = as before B142) raises the limit. B144: VR had the same refusal (blurred pause); `SKYO_PAUSE_UI_MAX_VR` (default 160; 64 = as in B143) is its limit. Log: `[skyo-pause] SKYO_PAUSE_UI_MAX=160` (flat) or `SKYO_PAUSE_UI_MAX_VR=160` (VR) at start-up, `NO-FIT ... reason=ui>limit ... (limit N)` if refused.

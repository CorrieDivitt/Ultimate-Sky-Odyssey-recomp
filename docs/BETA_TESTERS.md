# Sky Odyssey beta: how to test it (for testers)

This beta runs the PS2 game Sky Odyssey as a native Windows program, with a flat-screen mode and a VR mode (SteamVR).
**There is no ready-made program to download.** The program contains code translated from the game, so nobody may hand it out.
You make it on your own PC from your own disc, once. The launcher does this for you.

## What you need

- Your own copy of the game: the **USA** disc of Sky Odyssey (disc code SLUS-20134), as **one `.iso` file** of 2,298,281,984 bytes.
  The launcher accepts only that image (MD5 `c2c0bc4a5bd51cef46d7aafb1386530f`); other regions, compressed images (.chd, .cso, .bin/.cue) and other dumps are refused with a message.
- Windows 10 or 11, 64-bit. No administrator rights are needed, and nothing is installed into Windows.
- A graphics card and driver with Vulkan (NVIDIA, AMD or Intel; a driver from the last few years is fine). If the build says "Vulkan is not installed", update the graphics driver.
- About **6 GB** free disk space in the folder you unpack into while installing (up to about 3.8 GB is used on the way and about 2.8 GB stays; see "Disk use" below).
- An internet connection for the first install: it downloads about 0.3 GB of build tools and a few small libraries (from GitHub and PyPI; the files are checked against fixed checksums).
- For VR: SteamVR (the headset connected as usual). Not needed for the flat-screen version.
- Time: the first install takes about 20 minutes with the far land and clearly less without it on a fast PC; allow longer on a slower one.
- Version 0.5.0 draws much more than 0.4.0 and needs more graphics power and graphics memory for it. The new things can be turned down or off (see the settings below). It has been played on one PC with an RTX 4090 and the Steam Frame only; short automatic tests also ran on a GTX 1080 Ti and a GTX 1650.

## Steps

1. Unpack `SkyOdysseyBeta-<version>.zip` into a folder **of its own with a short path**, for example `C:\SkyOdyssey`.
   (Long paths can break the compiler. Do not use a folder inside OneDrive.)
2. Double-click **`Start Sky Odyssey Beta.cmd`**. The launcher window opens. (If Windows shows a blue "protected your PC" box, press More info, then Run anyway: the file is a plain text script, you can read it.)
   A black console window opens first and goes to the task bar when the launcher window is up; leave it there, it shows any error.
   Open the zip with Extract All first: starting the file from inside the zip does not work (the launcher says "unzip first").
   The launcher has six tabs: **Install**, **Play**, **Controls**, **Graphics**, **Achievements** and **Help**. It opens on Install the first time, and on Play once the game is installed.
3. **Disc** (Install tab): press Browse and choose your `.iso`. The launcher checks it and says so in green or red.
4. **Install**: choose VR and flat, VR only, or Flat only, then press **Install**. A progress bar shows the steps (**Show details** gives the full text). You can close the window or stop (Cancel) at any time; pressing Install again continues where it stopped.
   Two ticks belong to the install:
   - **Far land (recommended, about 1.3 GB and most of the install time)**, ticked by default: the far terrain, the far scenery, the sea-level cliffs, the mist map of the SMART step, and the data for the forests, ground detail and cave light. Untick it to save the space and time (you then get no new woods, ground detail, sun shadows, cave darkness or lamp). The game then runs without it: the land is drawn only as far as the game draws it, and the PC OPTIONS menu hides SHADOWS (sun shadows of the land), CLIFF FACES and the SMART step of DRAW DISTANCE (they need the far land). The landing guide still checks the terrain (its heights are always made).
     You can add the far land later: the **Build far land** button appears under the install box while it is missing (pressing Install with the tick set does the same).
   - **Remove build tools after install** (off by default): deletes the compiler, CMake and Git of the install (about 0.9 GB). Installing again or updating downloads them again when a step needs them.
   At the end the launcher starts the program once without a window as a self-test (a few seconds).
   When the install has finished it also deletes its unpacked disc files (`extracted`), its downloads and the build leftovers; they are made again if a later step needs them.
5. **Settings** (saved in `saves\skyo_settings.ini`):
   - **Play** tab: flat screen or VR headset. Flat: full screen, or a window with its size and a **Borderless** switch. VR: SteamVR or the system's default OpenXR runtime. Below: Skip the intro, and Skip replay save screen.
   - **Controls** tab: your gamepad, HOTAS / joystick, keyboard and mouse. Click the box next to an action, then press the button or key you want. **Restore defaults** puts one device back. The tab works once the game is installed and is locked while the game runs. The gamepad and HOTAS settings are the same ones as in the game under PC OPTIONS (Select) > CONTROLS (`docs\CONTROLS.md`).
   - **Graphics** tab: the choices below, or a quick choice: Runs on most PCs, Balanced or Best picture.
   The in-game PC OPTIONS menu (SELECT in the pause screen) changes the same file. The last change wins: what you change in the menu is not undone by the launcher, and the launcher re-reads the file whenever its window comes to the front.
6. Press **Play**. The first start is slow while the game builds its caches; the first minute can stutter.

## Updating to a new version

You can update in the same folder. Your memory card, settings and buttons stay where they are. **Quick saves made before 0.5.0 will not load** (the game says so), so save to the memory card before you update.
1. Close the game and the launcher.
2. Unzip into the place where your `SkyOdysseyBeta` folder is, so the new `SkyOdysseyBeta` folder goes over the old one, and choose **Replace the files**. If Windows never asks about replacing files, it went into a different folder (Extract All suggests a new one: change the path it shows).
3. Start the launcher. From 0.4.0 on it notices that the installed game is older, opens the Install tab with **Update ready**, and the button says **UPDATE**. Press it. Only the parts that changed are made again, so it is usually quicker than a first install. Until then Play still starts the older version.

It is wise to keep a copy of your `saves` folder first. If an update goes wrong, unzip into a new folder, copy `saves` into it and press Install. `SKYO_BETA_UPDATE_NOTICE=0` (a Windows environment variable) turns the notice off.

## The settings and their defaults (B90)

A **new** settings file starts on mostly low-end choices (clouds Normal and forest Light are the exceptions), so the beta runs on a modest PC. Raise them one at a time. A settings file that already exists keeps your choices (the launcher only writes what you change; the quick choice **Runs on most PCs** sets all the speed choices to the values below).

| Choice | Default | Other choices |
|---|---|---|
| Draw distance (`SKYO_FAR`) | STOCK (the game's own 2 km) | 4, 8, 12, 20, 30 km, SMART (needs far land), MAX |
| Sun shadows (`SKYO_VR_SHADOW_START`) | Off | On (needs far land) |
| Clouds (`SKYO_VR_CLOUD_AMOUNT`) | Normal | None, Few, Many (Runs on most PCs: None) |
| Forest (`SKYO_VR_FOREST_LEVEL`) | Light | Off, Normal, Full (needs far land; Runs on most PCs: Off) |
| Cliff faces (`SKYO_FAR_SKIRT_SEA`) | Off | On (needs far land) |
| Lightning light (`SKYO_LIGHTNING`) | Off | Low, Full |
| Smooth motion (`SKYO_VR_SMOOTH`) | Off | On |
| UFO look and glow (`SKYO_UFO_LOOK`, `SKYO_UFO_GLOW`) | Off | On |
| Texture packs (`SKYO_VR_TEXPACK_START`) | Off | On |
| Disc in memory (`SKYO_DISC_RAM`) | Off | On (keeps the 2.3 GB disc image in memory: smoother loading, needs 8 GB free) |
| VR sharpness (`SKYO_VR_RES`) | 1.0 | 1.2, 1.4, 1.6 |
| VR edge smoothing (`SKYO_VR_MSAA`) | 2x | Off, 4x, 8x |
| VR texture detail (`SKYO_VR_ANISO`) | 4x | Off, 8x, 16x |
| Flat: window / full screen | full screen (borderless) at your desktop's size | Window: a movable window of the size you choose. If it does not fit with its title bar, you get the largest window of that shape that fits, and the launcher shows the size. **Borderless** (`SKYO_FLAT_BORDERLESS`): no title bar, any size up to the whole screen; such a window cannot be dragged. F11 switches to full screen and back. |
| Flat: edge smoothing (`SKYO_FLAT_MSAA`) | 2x | Off, 4x, 8x |
| Flat: render scale (`SKYO_FLAT_SCALE`) | 1.00 | 0.50 to 2.00 |
| Flat: texture detail (`SKYO_FLAT_ANISO`) | 4x | Off, 8x, 16x |

The far land is ticked by default at install. Of the things that need it, the forests and the cave light are on from the start; long draw distances, sun shadows and cliff faces wait until you choose them.

Three more settings are only in the game, under PC OPTIONS > PICTURE: **CLIFFS** (Off / Subtle / Strong, default Strong), **CAVE LIGHT** (default On; takes effect after a restart) and **LAMP AUTOMATIC** (default Off: the lamp only comes on when you switch it on). The quick choices do not change them.

Your save card is `saves\skyo_card.ps2` inside the install folder; the launcher makes an empty one if it is missing. Keep a copy of it if you care about your progress, because this is a beta.
The launcher never changes the system's OpenXR runtime or any Windows setting; the SteamVR choice only applies to the game process it starts.

## Achievements (RetroAchievements)

New in 0.5.0. It is optional and **off** until you switch it on.

**To switch it on**
1. Make a free account at [retroachievements.org](https://retroachievements.org) if you do not have one.
2. Open the launcher's **Achievements** tab and log in. This also fetches the list.
3. Switch **Earn achievements while playing** on, then press Play. It works in flat and VR.

The WIND display (PC OPTIONS > FLIGHT AIDS > WIND, off by default) shows the wind on your aircraft: an arrow, its strength, and small chevrons for rising or sinking air. Achievements are paused while it is on, until that mission ends.

When you earn one, a message pops up in the game. The list is in the Achievements tab, and as text only in the game under PC OPTIONS > ACHIEVEMENTS. The PC OPTIONS menu now shows more rows.

**What to know**
- Casual mode only: nothing counts as hardcore and there are no leaderboards.
- Earning pauses once you switch **UNLOCK ALL PLANES** on, until you close the game and start it again.
- Earning pauses while you fly the **Sports Model**, until the mission ends.
- Earning pauses after you load an older quick save (one made before 0.5.0, or while earning was off), until your next flight.
- If an unlock cannot be sent before you close the game (for example the internet is down), it is lost. Earn it again later.
- **Shinden** and **Shinden-Kai** cannot unlock on a save card that already has every aircraft. A new career fixes that.
- The launcher contacts retroachievements.org only when you press **Log in** or **Refresh**. The game contacts it only while earning is on.
- Your password is not saved. This PC keeps a sign-in token, encrypted for your Windows account. **Log out** deletes it.

**Problems with achievements in this PC version: report them to us, not to RetroAchievements.** Use **Make bug report** in the Help tab and say: flat or VR, the name of the achievement, what you did, whether you saw a pop-up, whether it shows on the website, and whether you had loaded a quick save. Never send your password.

## What to try in 0.5.0

Woods, clouds, night, sun shadows, rivers and lakes, caves with the lamp (H, or left stick click + Triangle / Y), HIDE ALL on the HUD page, the wind display, and in VR the table-top mission briefing. All keys and buttons: the [README](../README.md#controls). Known faults: [STATUS.md](STATUS.md).

## What the beta does not have yet

- The landing guide inside caves, and the sharper texture packs (both need data this install cannot make).
- A few vector programs that only come from playing the game run in a slower mode at first.

## If the launcher does not start (B90)

The launcher keeps a log in the **`logs` folder next to `Start Sky Odyssey Beta.cmd`** (the folder you unzipped, the install folder): **`logs\launcher.log`**, with the last three logs kept, `launcher_transcript.log` and, if PowerShell itself failed, `launcher_stderr.txt`. Only if that folder cannot be written (for example a read-only folder), the log is in `%LOCALAPPDATA%\SkyOdysseyBeta` (paste that into the Explorer address bar) and its first lines say `FALLBACK`. It starts with your PowerShell and Windows versions, the execution policy, whether the file came from the internet, free disk space and your graphics card (no user name: it is replaced by `<user>` and `~`).
- Nothing happens at all: look for the black console window in the task bar; it shows the error and the log path and waits for a key. Also check you unzipped the whole zip first.
- A window "Something went wrong" appears: the same text is in the log. The launcher window stays open.
- The console window now says in plain words what failed and lists the files to send. Please send **all of** `launcher.log`, `launcher_stderr.txt` and `launcher_probe.txt` from the `logs` folder, and a screenshot or photo of the console window. `launcher.log` starts with a block of lines beginning `cmd:` (launcher version, Windows version, code page, folder, and a one-line PowerShell test) that is written before the launcher starts. If the window says "PowerShell itself fails to start on this PC", Windows PowerShell is broken or blocked on this PC and the launcher cannot run; send the files anyway. `launcher_stderr.txt` holds the full error with every nested error (code 9 = the launcher could not even start; code 1 = it stopped with a message).
- If you cannot explain what the black window says, set `SKYO_BETA_START_OLD=1` (a Windows environment variable) to start the launcher the way version 0.2.0 did.
- Please send `launcher.log` (and `launcher_stderr.txt` from the same `logs` folder if it exists) to the tester contact. In the launcher's **Help** tab the **Copy log** button puts the launcher log, the last install log, the last game start log and your settings on the clipboard (paste it into a message); **Open log folder** opens the folder.
- If the new launcher window gives you trouble: **Help > Use the old window** brings back the earlier one (a button there returns to the new one). After two failed starts of the new window the old one opens by itself. `SKYO_BETA_OLDUI=1` (a Windows environment variable) forces the old one.

## Reporting a problem

0. For a quick report press **Copy log** and paste it into your message.
1. In the **Help** tab press **Make bug report**. A small window asks what happened, what you expected, how often, flat or VR, and lets you add up to 5 pictures (.png or .jpg, 20 MB together). Every answer is optional; Cancel makes nothing. It also lists your last 10 starts of the game with a **CRASHED** mark; the newest crashed one is preselected if it is among the last 3, otherwise the newest. After the game crashes the launcher asks by itself whether to make a report about that run (once).
2. **Make report** writes a zip into the `reports` folder of the install and opens that folder. **Nothing is sent anywhere; the launcher never uploads anything.** A message then offers **Open GitHub issue page**: your browser opens a new issue with your text, the version, flat/VR and your graphics card filled in. **Issues are public.** You must drag the zip into the page yourself and press the submit button yourself (GitHub accepts at most 25 MB per file). Or send the zip to whoever gave you the beta.
   The zip holds: your answers (`description.txt`) and pictures, the launcher log (`logs` folder), the text logs of the chosen start and of the newest one (a long log keeps its first 1000 lines and its end), the last install logs, `saves\skyo_settings.ini`, the version stamp (which version and which patches), a list of your Windows version, graphics card, driver and OpenXR runtimes, `launcher_stderr.txt` and `launcher_probe.txt`, and the in-game report you picked (see below; its text files at most 6 MB, the picture at most 20 MB more). A file that cannot be read is listed in `info.txt` and the report is made anyway.
   Only `.txt`, `.log`, `.ini`, `.png`, `.jpg` and text `.inputs` (the recording of your controller) files ever go in. Save states, memory cards, disc images and all other files stay on your PC; `info.txt` names what was left out.
   In the text files the install folder is written as `<install>`, your Windows user folder as `~`, your user and PC name as `<user>` and `<pc>`, and the folder names of other full paths as `<folder>` (the drive letter and the file name stay; paths under Windows, Program Files and ProgramData, the part of a Steam path from `steamapps` on, and standard folders such as `~\AppData\Local` stay readable). This is a filter and can miss something, and file names, pictures and what you type are not checked beyond it: **open the zip and read it before you share it.**
3. If the install itself fails, send the report too: it includes the install log. Run Install again first; it often just needs a second try after a network hiccup.

### Mark the moment in the game (F9)

When you see something wrong, press **F9** (flat) or **Shift + F9** (VR; plain F9 recentres the view there). The game goes on; after a moment **REPORT SAVED** shows for 2 seconds. A folder `saves\reports\<date>_<time>_f<frame>` then holds `picture.png` (flat: your window; VR: the left eye), `info.txt`, `log.txt`, a recording of your controller, and a save of that moment. The save files stay on your PC: they never go into the report zip.

### The private zip with the quick save

If the developer may need to replay your problem, tick **Also make a private zip with the quick save of this moment** in the **Make bug report** window (off by default; it works only when a saved moment with a quick save is chosen). A second file, `PRIVATE_do_not_post_SkyOdysseySave_<date>_<time>.zip`, is then made in `reports\private`. It holds that moment's save state and controller recording, **your memory card** and parts of the game, and a short `README.txt`. Its save states and cards are not filtered, so names may remain in them.

**Do not attach it to the public issue and do not post it anywhere public.** It stays on your PC; the launcher sends nothing. Send it only to the developer, and only if asked. The public report and the GitHub text only say `Private quick save: yes, available on request` (with the file name) or `no`.

In the **Make bug report** window, the list "Add a moment you marked" shows your last 10 of these. The newest one of the chosen start is preselected; pick **none** to leave it out.

`info.txt` and the log line `[skyo-report] saved ...` say where the picture came from: `window`, `left eye`, or `ps2 output (reason)`. The last is the game's own picture without our 3D world; it is used when ours cannot be had (for example a headset runtime that does not let the eye pictures be copied).

| Variable (the game) | 0 means |
|---|---|
| `SKYO_REPORT_PIC` | the picture is the PS2-side one, as before |
| `SKYO_REPORT_PIC_XR` | VR: the eye pictures are not asked to be copyable (the headset is set up exactly as before; the report then holds the PS2-side picture) |
| `SKYO_REPORT_ASYNC` | the game waits up to half a second for the picture, as before |
| `SKYO_REPORT_PNG` | `picture.png` is not compressed |
| `SKYO_REPORT_MSG` | no REPORT SAVED message |

### Bug report switches (B145)

Environment variables, set in the window that starts the launcher. Each is on by default; 0 gives the earlier behaviour.

| Variable | 0 means |
|---|---|
| `SKYO_BETA_REPORT_FORM` | no dialog: the zip is made at once |
| `SKYO_BETA_REPORT_RUNPICK` | no run list or crash marks: only the run folder changed last |
| `SKYO_BETA_LOG_HEAD` | long logs keep their end only |
| `SKYO_BETA_CRASH_OFFER` | no question after a crash |
| `SKYO_BETA_REPORT_PRIVACY` | only the earlier name filter (other folder names stay readable) |
| `SKYO_BETA_REPORT_ISSUE` | no GitHub message after the zip |
| `SKYO_BETA_REPORT_MOMENT` | no list of in-game reports: the newest one goes in, whichever start it is from (6 MB in all) |
| `SKYO_BETA_REPORT_PRIVATE` | no private-zip checkbox and no `Private quick save` line (B147) |

## What the game logs and how big it gets (B126)

Each time you press Play the launcher makes a folder `runs\<date>_<time>_<vr|flat>` with that start's logs. They are kept small:
- `stderr.txt` (the game's own log; the main file for diagnosis): about 3 to 15 MB while the game runs; when the game closes the launcher thins it to about 1 MB per 2 hours. Lines that repeat every second (picture statistics) keep their first 3 and every 20th; one-off lines, warnings, errors, crash lines, the first 300 and the last 400 lines stay in full. A table of what was thinned is at the top of the file.
- `frames.txt` (frame times): about 8 MB per hour while the game runs; afterwards a per-minute summary, every frame over 100 ms, and the last 3000 frames in full: about 0.1 MB.
- `steer.log` (a per-field steering trace, about 70 MB per hour): **not written** in the beta any more.
- `pause_nofit_dump.txt`: at most 200 KB per start (once per start, only if the pause screen shows a fault).
- `saves\logs\ps2run_<date>.log` (the game's own copy of the log, the newest 10 are kept by the game): thinned in the same way as `stderr.txt` when the game is closed or at the next start.
- `launch.txt`, `stdout.txt`: a few KB.
- Old runs: only the newest 10 `runs` folders stay; at the next start the launcher deletes older ones (the line "log clean-up: old runs ..." is in `launcher.log`). Only folders named like `2026-12-21_10-27-42_flat` are touched.
- Typical total for a long evening of play: about 2 to 5 MB per run, at most about 50 MB for ten runs.

Switches, set as environment variables in the window that starts the launcher (the dev launchers `tools\play_skyo_*.ps1` keep every log in full):

| Variable | Default | Meaning |
|---|---|---|
| `SKYO_LOG_QUIET` | 1 | 0 = keep `stderr.txt` in full |
| `SKYO_FRAMES_LOG` | compact | `full` = keep every frame in `frames.txt` |
| `SKYO_VR_STEER_LOG` | not set | any value but 0 = write `steer.log` again (developer trace) |
| `SKYO_PAUSE_NOFIT_DUMP_KB` | 200 | size cap of `pause_nofit_dump.txt` in KB, 0 = no cap |
| `SKYO_BETA_KEEP_RUNS` | 10 | how many `runs` folders stay |
| `SKYO_VR_TEX_EVICT` | 1 | B127: 0 = game textures stay on the graphics card for good (B126: after about 33 minutes the 3 GB cap was hit and later textures drew white) |
| `SKYO_VR_TEX_CAP_MB` | 3072 | video memory the textures may use (test: 900 makes the old problem show within minutes with EVICT=0) |
| `SKYO_VR_TEX_HOST_MB` | 0 (auto) | memory (RAM) for the copies the game's textures are made again from; auto = at least the GPU budget of the game textures (about 2.6 GB in a long session at the default cap). A number above 0 sets it, below 0 turns host copies off |
| `SKYO_VR_TEX_IDLE_S` | 3 | a texture must be unused this long before it is freed |
| `SKYO_VR_TEX_LOG_S` | 0 | seconds between the `texture memory at ...` lines in `stderr.txt` (0 = every 60 s for ten lines, then every 10 minutes) |

If the game is killed or the PC loses power, the thinning happens at the next start instead. Make bug report takes the chosen run folder (thinned or not).

## Drives: NTFS, exFAT, FAT32 (B98)

The install folder can be on an NTFS drive (best) or an exFAT drive (external disks are often exFAT). A FAT32 drive is refused with a message: files stop at 4 GB, there are no hard links, and the build writes many small files.
- On exFAT nothing needs to be set up by hand: tools unpack without file times (tar `-m`; if `tar.exe` still fails the .NET unpacker takes over), git is told that this install's two folders are safe (environment variables for this run only; your git settings are never changed), and where a hard link of the disc image is impossible the image is copied instead (checked for the right size).
- The copies cost space: the 2.3 GB disc image exists once in `gamefiles\` and once in each of three game folders, so an exFAT install needs about 7 GB more than an NTFS one (allow about 13 GB; the installer checks).
- The log (`build\beta\logs`) starts with the install drive's file system, free space and whether hard links work, and says for each disc image whether a hard link or a copy was made.
- Reports from exFAT testers are welcome: please attach that log.

## Disk use

Measured for VR and flat together: about 3.8 GB at most while installing, and about 2.8 GB kept with the far land. Estimated: about 1.5 GB kept without the far land, and about 1.8 GB kept with the far land after "Remove build tools".

The disc image is not counted: it is linked into the install folder when it is on the same drive (no extra space), otherwise it is copied (2.3 GB more). Most of the space goes to the build tools and the far land data; 0.5.0 adds the forest, ground and cave data to the latter.

## Command line (optional)

```powershell
powershell -ExecutionPolicy Bypass -File tools\beta\build_beta.ps1 -Iso "D:\Games\Sky Odyssey (USA).iso"
powershell -ExecutionPolicy Bypass -File tools\beta\SkyOdysseyBeta.ps1 -NoGui -Action Status
```

`build_beta.ps1 -Build vr` or `-Build flat` builds one program only; `-Redo build-vr` repeats one step; `-NoSelfTest` skips the hidden start. Details: [BETA_BUILD.md](BETA_BUILD.md).
Clean-up and far land (B88): `-NoFarLand` (no far land), `-KeepExtracted` (keep the unpacked disc files), `-KeepIntermediates` (keep the build leftovers), `-RemoveTools` (delete llvm-mingw, CMake and Git afterwards).
The launcher has the same options without a window: `SkyOdysseyBeta.ps1 -NoGui -Action Install -Iso "..." [-NoFarLand] [-RemoveTools]`.

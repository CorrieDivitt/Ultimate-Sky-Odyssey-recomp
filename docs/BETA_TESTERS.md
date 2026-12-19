# Sky Odyssey beta: how to test it (for testers)

This beta runs the PS2 game Sky Odyssey as a native Windows program, with a flat-screen mode and a VR mode (SteamVR).
**There is no ready-made program to download.** The program contains code translated from the game, so nobody may hand it out.
You make it on your own PC from your own disc, once. The launcher does this for you.

## What you need

- Your own copy of the game: the **USA** disc of Sky Odyssey (disc code SLUS-20134), as **one `.iso` file** of 2,298,281,984 bytes.
  The launcher accepts only that image (MD5 `c2c0bc4a5bd51cef46d7aafb1386530f`); other regions, compressed images (.chd, .cso, .bin/.cue) and other dumps are refused with a message.
- Windows 10 or 11, 64-bit. No administrator rights are needed, and nothing is installed into Windows.
- A graphics card and driver with Vulkan (NVIDIA, AMD or Intel; a driver from the last few years is fine). If the build says "Vulkan is not installed", update the graphics driver.
- About **6 GB** free disk space in the folder you unpack into while installing (measured on a test run: 3.1 GB at the peak, 2.1 GB stay; see "Disk use" below).
- An internet connection for the first install: it downloads about 0.3 GB of build tools and two small libraries (from GitHub and PyPI; the files are checked against fixed checksums).
- For VR: SteamVR (the headset connected as usual). Not needed for the flat-screen version.
- Time: the first install took about 5 minutes on a fast PC (5 min 14 s with VR, flat and the far land; about 3 min without the far land); allow 30 to 60 minutes on a slower one.

## Steps

1. Unpack `SkyOdysseyBeta-<version>.zip` into a folder **of its own with a short path**, for example `C:\SkyOdyssey`.
   (Long paths can break the compiler. Do not use a folder inside OneDrive.)
2. Double-click **`Start Sky Odyssey Beta.cmd`**. The launcher window opens. (If Windows shows a blue "protected your PC" box, press More info, then Run anyway: the file is a plain text script, you can read it.)
3. **Disc**: press Browse and choose your `.iso`. The launcher checks it and says so in green or red.
4. **Install**: choose VR and flat, VR only, or Flat only, then press **Install**. A progress bar and a text box show the steps. You can close the window or stop (Cancel) at any time; pressing Install again continues where it stopped.
   Two ticks belong to the install:
   - **Far land (recommended, about 0.7 GB, a few minutes)**, ticked by default: the far terrain, the far scenery and the sea-level cliffs. Untick it to save the space and about 2 minutes. The game then runs without it: the land is drawn only as far as the game draws it, and the PC OPTIONS menu hides SHADOWS (sun shadows of the land), CLIFF FACES and the SMART step of DRAW DISTANCE (they need the far land). The landing guide still checks the terrain (its heights are always made).
     You can add the far land later: the **Build far land** button appears under the install box while it is missing (pressing Install with the tick set does the same).
   - **Remove build tools after install** (off by default): deletes the compiler, CMake and Git of the install (about 0.9 GB). Installing again or updating downloads them again when a step needs them.
   At the end the launcher starts the program once without a window as a self-test (a few seconds).
   When the install has finished it also deletes its unpacked disc files (`extracted`), its downloads and the build leftovers; they are made again if a later step needs them.
5. **Settings** (saved in `saves\skyo_settings.ini`): VR or flat to play; flat: window or full screen and the resolution; VR: SteamVR or the system's default OpenXR runtime; HOTAS on or off; sun shadows; lightning light.
6. Press **Play**. The first start is slow while the game builds its caches; the first minute can stutter.

Your save card is `saves\skyo_card.ps2` inside the install folder; the launcher makes an empty one if it is missing. Keep a copy of it if you care about your progress, because this is a beta.
The launcher never changes the system's OpenXR runtime or any Windows setting; the SteamVR choice only applies to the game process it starts.

## What the beta does not have yet

- The landing guide inside caves, and the sharper texture packs (both need data this install cannot make).
- The mist of the SMART step of DRAW DISTANCE (it needs a map file, `farland_smartfog2.bin`, that this install does not make yet: SMART then looks like MAX). The cliff faces (CLIFF FACES row) are made.
- A few vector programs that only come from playing the game run in a slower mode at first.

## Reporting a problem

1. Press **Make bug report**. It makes a zip in the `reports` folder of the install and opens that folder. **Nothing is sent anywhere.**
2. Send the zip to whoever gave you the beta, together with a few words: what you did, what you saw on the screen, what you expected.
   The zip holds: the text logs of your last game start, the last install log, `saves\skyo_settings.ini`, the version stamp (which version and which patches), and a list of your Windows version, graphics card, driver and OpenXR runtimes.
   It does **not** hold your save card, the disc, pictures or any game data. Your user name and folder names are replaced by `~` or `<user>` in the text. Open the zip and read it before you send it if you like.
3. If the install itself fails, send the report too: it includes the install log. Run Install again first; it often just needs a second try after a network hiccup.

## Disk use (measured, B88)

On the owner's PC, from the zip, VR and flat: **3.1 GB at the peak and 2.1 GB after the clean-up with the far land; 1.2 GB if "Remove build tools" is ticked too; 1.5 GB without the far land (0.6 GB with the tools removed).**
The disc image is not counted: it is linked into the install folder when it is on the same drive (no extra space), otherwise it is copied (2.3 GB more).
Before B88 the same install took 5.1 GB (without the disc image): the unpacked disc 2.2 GB, farland.bin 0.7 GB, and leftovers of the build.
Where the 2.1 GB are: build tools 1.0 GB (llvm-mingw 0.74, CMake 0.15, Git 0.10, Python and others 0.03), far land and terrain heights 0.8 GB (heights alone 0.14), the translated game, recompiler and the two programs 0.3 GB, libraries 0.07 GB.

## Command line (optional)

```powershell
powershell -ExecutionPolicy Bypass -File tools\beta\build_beta.ps1 -Iso "D:\Games\Sky Odyssey (USA).iso"
powershell -ExecutionPolicy Bypass -File tools\beta\SkyOdysseyBeta.ps1 -NoGui -Action Status
```

`build_beta.ps1 -Build vr` or `-Build flat` builds one program only; `-Redo build-vr` repeats one step; `-NoSelfTest` skips the hidden start. Details: [BETA_BUILD.md](BETA_BUILD.md).
Clean-up and far land (B88): `-NoFarLand` (no far land), `-KeepExtracted` (keep the unpacked disc files), `-KeepIntermediates` (keep the build leftovers), `-RemoveTools` (delete llvm-mingw, CMake and Git afterwards).
The launcher has the same options without a window: `SkyOdysseyBeta.ps1 -NoGui -Action Install -Iso "..." [-NoFarLand] [-RemoveTools]`.

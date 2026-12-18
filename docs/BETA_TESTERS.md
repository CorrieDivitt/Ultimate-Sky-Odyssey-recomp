# Sky Odyssey beta: how to test it (for testers)

This beta runs the PS2 game Sky Odyssey as a native Windows program, with a flat-screen mode and a VR mode (SteamVR).
**There is no ready-made program to download.** The program contains code translated from the game, so nobody may hand it out.
You make it on your own PC from your own disc, once. The launcher does this for you.

## What you need

- Your own copy of the game: the **USA** disc of Sky Odyssey (disc code SLUS-20134), as **one `.iso` file** of 2,298,281,984 bytes.
  The launcher accepts only that image (MD5 `c2c0bc4a5bd51cef46d7aafb1386530f`); other regions, compressed images (.chd, .cso, .bin/.cue) and other dumps are refused with a message.
- Windows 10 or 11, 64-bit. No administrator rights are needed, and nothing is installed into Windows.
- A graphics card and driver with Vulkan (NVIDIA, AMD or Intel; a driver from the last few years is fine). If the build says "Vulkan is not installed", update the graphics driver.
- About **8 GB** free disk space in the folder you unpack into (measured on a test run: see "Disk use" below).
- An internet connection for the first install: it downloads about 0.5 GB of build tools and two small libraries (from GitHub and PyPI; the files are checked against fixed checksums).
- For VR: SteamVR (the headset connected as usual). Not needed for the flat-screen version.
- Time: the first install took about 6 to 10 minutes on a fast PC; allow 30 to 60 minutes on a slower one.

## Steps

1. Unpack `SkyOdysseyBeta-<version>.zip` into a folder **of its own with a short path**, for example `C:\SkyOdyssey`.
   (Long paths can break the compiler. Do not use a folder inside OneDrive.)
2. Double-click **`Start Sky Odyssey Beta.cmd`**. The launcher window opens. (If Windows shows a blue "protected your PC" box, press More info, then Run anyway: the file is a plain text script, you can read it.)
3. **Disc**: press Browse and choose your `.iso`. The launcher checks it and says so in green or red.
4. **Install**: choose VR and flat, VR only, or Flat only, then press **Install**. A progress bar and a text box show the steps. You can close the window or stop (Cancel) at any time; pressing Install again continues where it stopped.
   At the end the launcher starts the program once without a window as a self-test.
5. **Settings** (saved in `saves\skyo_settings.ini`): VR or flat to play; flat: window or full screen and the resolution; VR: SteamVR or the system's default OpenXR runtime; HOTAS on or off; sun shadows; lightning light.
6. Press **Play**. The first start is slow while the game builds its caches; the first minute can stutter.

Your save card is `saves\skyo_card.ps2` inside the install folder; the launcher makes an empty one if it is missing. Keep a copy of it if you care about your progress, because this is a beta.
The launcher never changes the system's OpenXR runtime or any Windows setting; the SteamVR choice only applies to the game process it starts.

## What the beta does not have yet

- The landing guide inside caves, and the sharper texture packs (both need data this install cannot make).
- A few vector programs that only come from playing the game run in a slower mode at first.

## Reporting a problem

1. Press **Make bug report**. It makes a zip in the `reports` folder of the install and opens that folder. **Nothing is sent anywhere.**
2. Send the zip to whoever gave you the beta, together with a few words: what you did, what you saw on the screen, what you expected.
   The zip holds: the text logs of your last game start, the last install log, `saves\skyo_settings.ini`, the version stamp (which version and which patches), and a list of your Windows version, graphics card, driver and OpenXR runtimes.
   It does **not** hold your save card, the disc, pictures or any game data. Your user name and folder names are replaced by `~` or `<user>` in the text. Open the zip and read it before you send it if you like.
3. If the install itself fails, send the report too: it includes the install log. Run Install again first; it often just needs a second try after a network hiccup.

## Disk use (measured, `build\beta_test\NOTES.md` has the numbers)

The disc image is linked into the install folder when it is on the same drive (no copy), otherwise it is copied (2.3 GB more). The unpacked disc files take about 2.2 GB, the tools about 1 GB, the translated game and the builds the rest.
After a successful install you may delete `external\_download` and `extracted` to save space; the install will unpack them again if you ever press Install again.

## Command line (optional)

```powershell
powershell -ExecutionPolicy Bypass -File tools\beta\build_beta.ps1 -Iso "D:\Games\Sky Odyssey (USA).iso"
powershell -ExecutionPolicy Bypass -File tools\beta\SkyOdysseyBeta.ps1 -NoGui -Action Status
```

`build_beta.ps1 -Build vr` or `-Build flat` builds one program only; `-Redo build-vr` repeats one step; `-NoSelfTest` skips the hidden start. Details: [BETA_BUILD.md](BETA_BUILD.md).

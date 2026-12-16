# Helping out

## Game content stays out

Never commit or post anything that comes from the game: disc images, files from the disc, save cards, recompiled code, long disassembly listings, screenshots, video, sound, or textures (upscaled ones too). Input recordings stay out as well.

A check blocks the common cases. Turn it on once in each clone:

```powershell
git config core.hooksPath tools/git_hooks
```

It can't recognise everything, so look at what you commit.

Short facts are fine: addresses, file layouts, what a function does, and the few words a patch changes.

## Making a change

1. Work on a branch and open a pull request.
2. Give every change in behaviour its own switch (a `SKYO_...` environment variable), so it can be turned off when something breaks. With the switch off, the picture should be the same as before.
3. Say what you tested and what you didn't: VR, flat screen, which mission, which graphics card.
4. Changes to the recompiler go in as a patch file in `tools/pnr_patches`, not as a copy of its source.

By sending a change you agree that it is released under the [MIT licence](LICENSE). Name the source and licence of any code you didn't write yourself, and add it to [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Writing down findings

Findings live in `docs`. Keep what you saw apart from what you think. Many notes use these marks: **O** observed, **I** inferred, **G** guess.

Facts about the game should come from your own disc. Addresses are for the USA release, `SLUS_201.34`.

## Reporting a fault

Say which build, which plane, which mission and which camera view, and what you saw. For a picture fault, describe it in words.

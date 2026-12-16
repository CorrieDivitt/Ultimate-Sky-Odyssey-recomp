# HUD, gauge, button and text art at 4x

## HUD (2026-12-16, investigator)
O = observed, I = inferred, G = guess. No game run. Scripts: `build\inv_hud\up\scripts\`; sheet (game art, never publish): `build\inv_hud\hud_options.jpg`.

### Verdict
**Best: redraw the dials from measured shapes, and use the Real-ESRGAN line-art model (x4plus-anime) with the original's colours for the rest.** My view of one sheet; the owner decides.

| rank | method | good | bad |
|---|---|---|---|
| 1 | shapes (dials) + line-art model (rest) | even ticks, smooth rings, true digits, no invented letters in the dials | a small table per dial; ticks slightly stronger than the original |
| 2 | line-art model + original colours, all art | straight edges, clean buttons, works without tables | dial ticks uneven; unreadable small print becomes bars; tiny specks in some letters |
| 3 | TextureDAT2 + original colours, all art | ticks a little better than 2, good green triangle | heavier dark outlines, some wobble; slow model type |
| - | B (x4plus), owner's earlier pick | | ragged ticks, smeared print, red and blue too strong |

### What was tried (O, same samples: 2 dials, buttons, help box, digits, compass letters, compass ring, throttle)
- B made to match the original exactly when reduced: the jagged steps come back. Rejected.
- Local edge sharpening of the colours: halos and broken thin lines. Rejected.
- Colour fix that works: each output pixel takes the colour error of nearby original texels that have its own colour. Red and blue arcs return to the original hue and edges stay put.
- SwinIR classical and NomosUniDAT2-box: copy the jagged steps. HFA2k: soft, with glow around text. Text2HD (2x twice): wrong colours, dotted patterns.
- Outline solver (a sharp two-level shape that reduces to the original): letters slightly wavy; the line-art model was better.
- xBRZ: not run. The Python package is AGPL-3.0 and xBRZ itself is GPLv3, so it could only ship as a separate program. "Upscale twice then reduce" was not run either.

### How the dial redraw works
1. Upscale with the line-art model. Around the measured centre take the median along the circle: rings, arcs and bezel become smooth.
2. Draw the ticks at the measured count and radius. Draw the numbers with Arimo Bold (OFL) at the original place and height; the numbers are typed into a table by hand.
3. Unreadable print is copied from the original, only smoothly enlarged. No letters are invented.

### The textures (O: decoded offline with palettes from the disc; duplicates removed per file, so a few repeat between files)
| file | count | content |
|---|---|---|
| `GAGE.AIM` | 37 | 20 dials (128x128), 11 plane icons, 3 throttle bars (32x128), 3 levers |
| `SYSIME.AIM` | 22 | digits, compass letters and ring, altitude tape, warnings, banners, gear / flap icons |
| `PT_ED.AIM` | 11 | results table, stage names, 9 photo strips |
| `MENU0.AIM` / `MENU1.AIM` | 31 / 45 | menu text, title, map, help boxes / weather screen |
| total | **146** | 32 of them are one colour + alpha (plain text or masks) |

- Shape redraw is realistic for **20 dials + 2 compass rings** (22). 15 of the 20 dials show exactly 60 ticks; 2 brown ones (0x23b0, 0xc3b0) measure 61 and need a look; 3 green ones show no tick ring, only rings and digits. 2 dials are done.
- The 3 throttle bars are plain rectangles and could follow (I). Redrawing the text with a font is not realistic now: the typefaces are not identified, and another font would change the look.
- Line-art model: about 110 others (I). About 13 are photos or maps and belong with the land / object method.
- The message-box font ("Let's begin by taking off") was not found in these files. It still needs a source.

### Size on the screen
- A dial texel covers about 1.33 pixels of the 960x672 HUD picture (estimated from one panel image), so a dial is about 365 px at 2560x1440, 550 px at 3840x2160 and about 190 px in the headset (G: 20 pixels per degree).
- At 1440p and 4K the differences are plain. In the headset estimate the options look nearly the same; even ticks are the main visible gain.
- **In VR the HUD is first drawn into a 1280x896 picture** (HUD_LAYOUT.md), about 1.8 pixels per dial texel. 4x art cannot show more than that unless the picture is made larger. Check the flat window's HUD path for the same limit.
- 4x art shown smaller needs mips, or it will shimmer (I).

### Licences
| item | licence | note |
|---|---|---|
| Real-ESRGAN x4plus and x4plus-anime | BSD-3-Clause repository | no separate statement for the weights: let the player download them from the official release |
| 4xTextureDAT2_otf, 4xNomosUniDAT2_box, 4xHFA2k | CC BY 4.0 by the author | read at the release pages, except 4xHFA2k (openmodeldb.info only). Credit needed; TextureDAT2 was trained on textures of a commercial game, so its CC BY claim is doubtful |
| SwinIR | Apache-2.0 | |
| Text2HD | CC BY-SA 4.0 | |
| Arimo font | OFL 1.1 | may be shipped |
| dial redraw, colour fix | our own code | may be shipped |

Speed: the 8 samples took under 1 s with the line-art model and about 4 s with TextureDAT2, at most 0.6 GB of VRAM, on a busy RTX 4090.

### Not checked
- The look in the game, in motion and in the headset; the other 18 dials; photos and briefing files; the lookup of partly filled textures (TEXTURE_UPSCALE.md, section 2).
- That the needle still points at the redrawn ticks. The centre was measured on the texture, to about a quarter texel.

### Downloads (`build\inv_hud\dl\`, SHA-256)
- RealESRGAN_x4plus.pth (v0.1.0) `4fa0d38905f75ac06eb49a7951b426670021be3018265fd191d2125df9d682f1`
- RealESRGAN_x4plus_anime_6B.pth (v0.2.2.4) `f872d837d3c90ed2e05227bed711af5671a6fd1c9f7d7e91c911a61f155e99da`
- 4xTextureDAT2_otf.safetensors `5851f91a4c95d803c919dd279a9353e32b212495cf54c5fbc868eed23b9f068b`
- 4xNomosUniDAT2_box.safetensors `de1dba444c7971d6eeec5ca0221295cd26d6b488f937bf9436b5e53effd2dc3c`
- 4xHFA2k.pth `35dfd9f6e9d2d264f0e79c6a054798a5e71b1c752bd8b668786c01ebd62fe2b0`
- SwinIR_classical_DF2K_x4.pth `4e78e33f22c1aa8a773db0cf4a7381bae97c2362c717f155439ebc690cbd9215`
- 2x_Text2HD_v1.pth `1aeb4f5816fa2fd302a2c8aef49c3252cc14a5e22c4d9359f5c266a823ceb269`
- Arimo.ttf (Google Fonts) `e43898b143ec826ac8cb4034816458a7047fbe0836558de2a1f8c6223ae3e0ca`
- xbrz.py-1.0.2.tar.gz `578b40122ee5a69ee4eb8a7b55317f6004173fe01f24e9ead39ec92a09072a15`: not installed or used (pip may have run its set-up step to read the metadata).

Sources: github.com/xinntao/Real-ESRGAN, github.com/Phhofm/models, github.com/JingyunLiang/SwinIR, github.com/starinspace/StarinspaceUpscale, github.com/google/fonts, openmodeldb.info, pypi.org/project/xbrz.py

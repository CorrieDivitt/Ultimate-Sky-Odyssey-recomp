# Movies (B117)

The game plays its movies (OP, AD_OP, END, PC_OP; progressive MPEG-2, 30 fps) with the IPU and draws every **field** as W x H2 PATH1 *points*
(OP.PSS: 720 x 240 = 172,800 points, each with its own xyz and RGBA). Fields alternate between two buffer halves: y 0..239 = a frame's EVEN rows,
y 256..495 = its ODD rows; a 30 fps frame = an even field, then the next odd one (I111, verified: weave vs the source 46-53 dB).

Before B117 the renderer dropped the points of a field with more than 4000 (VR: black panel; flat: the PNR/GS picture, a 640 centre crop, line-doubled,
~4 fields late, 32 black rows at the bottom).

## What B117 does (`src/vr/vr_movie.h`, `vr_mesh.cpp: movie_weave`, `vr_render.cpp: movie_step`, `vr_flat_menu.inc`)
- Mesh builder: a non-flight field with >= 100,000 records and >= 100,000 PATH1 points on the main frame buffer is a movie field. The points are written
  into a scratch 720 x 512 buffer; the layout is checked (x from 0, all W x H2 points present, rows from y 0 or from y >= 128, at most 16 stray points).
  Valid: the half goes into `skyo::movie` (even rows / odd rows of a W x 2*H2 frame; an odd field completes the frame only when its field number is the
  even field's + 1), the points are skipped in the main loop, and the mesh gets ONE textured quad over the whole panel (640 x 224 field px) with
  the texture key `skyo::movie::kTexHash`. Not valid: logged (`[skyo-movie] ... a movie field in a layout that is not known`, max 8 lines) and the old path stays.
- Renderer thread (`feed`): `movie_step` makes the one 720 x 480 RGBA texture at the first frame and overwrites the same image in place (staging copy between two
  barriers) whenever a newer frame was published. Linear sampling, clamped, decal.
- Flat: the menu verdict accepts a movie mesh (`m.movie`), so our own menu picture (the 4:3 box) is shown instead of the GS fallback; it is drawn again only when the
  movie texture has a new frame. VR: the panel (same place and size as the menu picture) shows the quad.

## Switches
- `SKYO_MOVIE_WEAVE` (default 1; 0 = as B116). Logged at start-up (`[skyo-movie] B117: ...`).
- `SKYO_MOVIE_CROP` 0 (default: the full 720 columns shown at 4:3, SAR 8:9) | 1 (the console look: centre 640 columns, u 40/720..680/720).
- `SKYO_MOVIE_FILTER` is read and logged but NOT built (Lanczos + CAS would need a new shader pass; not a small change in the present pipeline).

## Log lines
`[skyo-movie] field N: movie layout 720 x 480 (a field of 240 rows, ...)` once per layout, `movie texture 720x480 created`, every 300 frames
`N fields seen, M frames woven, 0 fields without their even partner, 0 with a missed even field` (the last two should stay 0).

## Checked (hidden, muted): boot movie OP.PSS
Flat weave vs GS fallback, VR panel texture, full 3100-field movie in VR and flat without errors; the weave pairing never missed. AD_OP, END, PC_OP: not played in the
hidden runs (the title could not be driven past NEW GAME with the pad aids); their layout falls back to the old path when it does not match.

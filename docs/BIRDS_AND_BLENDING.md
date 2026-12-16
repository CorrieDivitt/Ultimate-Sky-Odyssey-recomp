# Missing birds (fault 15) and light shadow (fault 14) (investigator I-21, 2026-12-16)

O = observed (log, dump, pixel values), I = inferred, G = guess. "Reference" = PNR's picture with `SKYO_VR=0`. Nothing in `src\`, `tools\` or the clone's shared sources was changed.
Throwaway build: game `skyo_i21`, sources `build\inv_fx\src\vr` (a copy of `src\vr` taken 2026-12-15 about 23:42, before the builder's current edits).

## Verdicts
- **Fault 15: confirmed, with a second cause.** The equal-Z-and-Q rule drops most birds. The few birds that did show were wrongly taken for the sky layer and drawn at infinity.
- **Fault 14: confirmed.** Our eye image is blended in linear light; blending the stored values brings the shadow to the reference.

## Fault 15: birds
- O, field 7800 prim dump: the bird texture (TBP 0x2A60) has 112 triangles = 56 birds, every one with equal Z and equal Q, real area, 41 to 60 m away. All are dropped.
- O, other fields: some birds have Q values that differ in the last digit (0.016482411 / 0.0164824091). They pass the drop rule, then `sky = tme && zsame && !qsame` makes them sky. Fits the 1 to 5 birds that are seen, and their changing number (I).
- O: for these prims Z is exactly the depth that belongs to Q (`Z = A*Q + B`, relative error below 0.0001; target marker layers below 0.0085, which is under 1 Z unit).

### What the old rule was for
`docs\COURSE_MARKERS.md` B19: zero-area prims, and HUD atlas prims with Q = 1 (about 60 per field) that a wider rule let in. B19 therefore kept only TBP 0x1A40 beyond 20 m. Texture addresses differ per mission, so a TBP test can't cover birds. B19 also left the "0x2D23 puffs" dropped without showing that they were unwanted.

### Proposed rule
In the `if (zsame && qsame)` block, also keep the triangle when all hold: textured, Q finite and > 0, area not 0, 1/Q > 2 m, and `|Z - (A*Q + B)| <= max(4, 2 % of it)`.
A prim with Q = 1 fails the 2 m test; zero-area prims fail the area test. Right after `bool sky = ...`: set `sky = false` when the three Q differ by at most 0.01 % and Z fits Q in the same way. Switch `SKYO_VR_FLAT_KEEP_3D`.

### What else it affects
Also dropped or sent to the sky until now (O, log `[skyo-flat3d]`, two recordings):
| TBP | what | blend |
|---|---|---|
| 0x2A74, 0x2DA3, 0x2AA4 | layers drawn at the target markers, 1.4 to 7.5 km | additive / alpha |
| 0x2CBC to 0x2CC8 | smoke or dust puffs, 80 to 500 m (I: from colour and pictures) | alpha |
| 0x2D23 | green additive glow 9 to 28 m away; I: a navigation light, not a puff | additive |
| 0x2D0D, 0x2710, 0x2FC7, 0x2FD7, 0x1A40 near | not identified | alpha |
| 0x235C, 0x1AC8, 0x1CA0 and others | single tiny far triangles that went to the sky | - |

With only this rule on, at most 0.2 % of pixels change by more than 8 levels at fields 9000, 11400 and 12600. No HUD prims appeared in the world in the fields looked at (the two-fix pictures of both recordings).

## Fault 14: blending
Same field, same patches (7800, RGB means):
| patch | reference | ours now | gamma-space |
|---|---|---|---|
| shadow, darkest part beside the tail | 27 26 18 | 51 50 33 | 29 28 19 |
| shadow, middle | 40 39 27 | 60 59 41 | 41 41 29 |
| shadow, edge | 64 61 42 | 77 74 51 | 64 62 43 |
| ground beside it (opaque) | 96 91 64 | 98 93 66 | 98 93 66 |
| sky with cloud layer | 161 180 250 | 164 182 252 | 162 181 252 |

Mean difference from the reference in the shadow area: 17.1 now, 3.5 with gamma-space blending.

### Which targets are sRGB
- Eye images (swapchain, MSAA image, offscreen images): sRGB format and views; `world.frag` and `far.frag` convert to linear at the end, so blending and MSAA resolve are linear.
- HUD quad layer: sRGB swapchain. It is one opaque write, so nothing in it blends.
- HUD panel and tile images, all textures: UNORM, already blended as on the PS2. HUD content doesn't change; only the panel drawn into an eye does (edges, dim backgrounds).

### Smallest fix
Keep the sRGB **swapchain format** (the compositor must still decode it), but draw the eye pass through **UNORM views** and switch off the shader conversion. Switch `SKYO_VR_GAMMA_BLEND`.
Lines of `vr_render.cpp` on 2026-12-16 (the builder is editing the file, so they move):
1. New `rt_format_` (UNORM twin of `format_`) for the render pass (669), the MSAA image (753) and the eye views (761).
2. `srgb_ = false` for the eye pass after the format choice (388) and in the offscreen path (711). This also drops the `pow(x, 2.2)` on the clear colour (1309).
3. Eye swapchain: add `XR_SWAPCHAIN_USAGE_MUTABLE_FORMAT_BIT` (406).
4. New `quad_srgb_` for the HUD quad (3713); its format and views stay as they are.

If the runtime refuses the flag: resolve into our own UNORM image and `vkCmdCopyImage` it into the swapchain image (needs the transfer-destination usage). Not built.

### What changes
- **Opaque colours:** the same up to rounding (the sRGB encode undoes the shader's conversion exactly). Opaque ground is identical to 0.1 level.
- **Far land:** both shaders use the same flag, so near and far keep matching where they are opaque. Not measured at a seam.
- **MSAA and alpha-to-coverage edges:** averaged on stored values, so edges between dark and bright get a little darker (trees, wires against the sky). I.
- **All see-through effects change**, towards the reference where that could be checked:
| effect | change | status |
|---|---|---|
| plane shadow | darker | O, matches |
| smoke at the plane (run 35, field 4000) | weaker, as in the reference | O, by eye |
| faint smoke / haze over dark sea and cliffs | a grey veil disappears | O; reference flew another path, not comparable |
| clouds | slightly darker | O, matches |
| sun rays | clearly stronger | O; no reference at that field |
| sea (layers and glitter) | 92 97 101 becomes 98 116 132: bluer and brighter | O; no reference at that view |
| lens flare glow, sea wash, spray, cockpit glass | additive brighter, alpha darker on dark ground | I |
- **Owner-approved colours:** opaque land, aircraft and gauges stay. The **sea and the sun rays do not** stay the same, so the owner must judge them again. B16's alpha correction for the wash (`world.frag` bit 20) was made for linear blending; it should be harmless but may be unnecessary (I).

## Pictures (`build\inv_fx\`)
- `birds_7800.jpg`, `birds_nohud_7800.jpg`: reference, ours now, ours fixed.
- `shadow_7800.jpg`: reference, ours now, gamma-space.
- `smoke_4000.jpg`: smoke and shadow of the second recording.
- `sea_12600.jpg`, `rays_11400.jpg`: before and after only.
- `fields_ref_off_both.jpg`, `run35_ref_off_both.jpg`: overview sheets (left reference, middle now, right both fixes). In flight the reference run flies another path, so only the runway rows are comparable.

## Not checked
- SteamVR accepting the mutable-format flag with UNORM views on an sRGB swapchain. The headset path was compiled, never run.
- Frame cost of the new rule (a few comparisons per flat triangle) was not measured.
- Runs with the far land / sea seam in view, night, cave, sea wash and spray close up, and cockpit glass.
- Gamma-space blending alone was only run to field 7830. At later fields its effect is the difference between "both fixes" and "keep rule only".

## Seen on the way
- Rain is visible in the reference and missing in ours (second recording, fields 3600 to 4440). Cause not looked into.
- The same recording flies differently in the reference and in our build after take-off (field 9000: 382 ft against 435 ft), so in-flight fields can't be compared pixel by pixel.

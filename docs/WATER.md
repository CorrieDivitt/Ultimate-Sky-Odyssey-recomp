# Water: the textured patch vs the flat blue (owner run 30)

O = observed (file:line, value, picture), I = inferred, G = guess. No source changed, no build. Helper replays only (muted, hidden, offscreen).

## Verdict: confirmed, plus one bug of ours
- The textured patch that moves with the plane is **the game's own sea**: a translucent, textured plane at y = 0 drawn only in a
  square of about 2.4 km half-width around the player. The flat blue outside it is **our host far sea** (SKYO_VR_FARSEA), a single flat colour.
- Bug (O): our far sea never picks up the game's sea colour, because it looks for TBP **3480 decimal (0xD98)** while the sea's TBP is **0x3480**.
  So it always draws the fallback colour 50,95,140, which is much lighter than the game's sea.

## Evidence
- Our far sea (O): `src\vr\vr_render.cpp:2147-2190` `record_sea` draws one 800 km quad, 1 m below y = 0, UV 0 and one colour:
  `SKYO_VR_FARSEA_RGB`, else the mean of the game sea texture x vertex colour, else the fallback 50,95,140. There is no texture, no scroll and no lighting.
  The draw order is sky, then far land + far sea, then the game's world (`vr_render.cpp:1242-1249`). So the game's sea blends over our far sea.
- Colour lookup bug (O): `src\vr\vr_mesh.cpp:470` has `(tex0 & 0x3FFF) == 3480`. The prim dump prints TBP in hex (`vr_mesh.cpp:460`, `%llx`) and shows `tbp 3480`
  = 0x3480 (476 prims at field 5800), and 0 prims with `tbp d98`. Both logs say `FARSEA colour 50,95,140 = FALLBACK ... hash 0000000000000000`
  (`build\vr_owner\run30\stderr.txt:614`; replay `build\inv_perf\out\water_c\stderr.txt`).
- The game's sea (O, tap records `build\inv_fog\A\tap\prims_8999-9001.bin`, stock far; prim dump `build\inv_perf\out\water_a\prims_5800.txt`, SKYO_FAR 12000):
  - TEX0 0x4007900199307480: TBP 0x3480, PSMT8 64x64, CLUT 0x3C80, TCC 0, modulate. PRIM 0x7D: triangle fan, Gouraud, textured, fog, **alpha blend**.
    ALPHA 0x44 = Cs*As + Cd*(1-As). Vertex colour 0x46505050 at field 5800 (alpha 70/128 = 55 %) and 0x5F636363 at field 9000: it changes with place or time (I).
  - It is one horizontal plane (fit residual 0.5 m; at alt 288 m the plane is 291.7 m below the eye). Triangle edges are about 250 m long.
    The texture repeats every ~120 m (median, 100-160).
  - Extent: the horizontal radius goes up to 3395 m at SKYO_FAR = 12000. That is the corner of a ~2400 m half-width square (2400 x 1.414 = 3394) (I).
    So the patch does **not** grow with SKYO_FAR. With the stock far plane (2000 m) it is cut at w = 2000.
  - Animation (O): the same texture hash in 3 fields running, so no CLUT or texture swap seen. The UVs change every field (t +0.013 per field at one vertex),
    but the plane also moved. Pulling the scroll apart from the flight would need the eye position (not done).
  - Second layer (O): 145-179 prims of TBP 0x1A40 lie in the same plane (radius 301-3613 m, vertex alpha 0x59). In the stock tap they use ALPHA 0x48 = additive.
    I: this layer is probably the "wind/weather" streaks the owner sees. Its texture is not decoded.
  - Sea chunks in SO.MPD (O): all 1998 sea chunks hold an empty `CXL` header (all table pointers 0x8E00); 424 distinct contents, I: placement records only.
    So the sea surface is not chunk geometry. It is a separate renderer (the prototype's `fl_sea.c`; the retail ELF has no such string).
- Picture `docs\obj_images\water_layers_5600_magenta_vs_natural.png` (left eye, field 5600, the plane banked, cockpit off). Left: far sea forced to magenta;
  the game's patch turns purple (it is translucent over our layer), with a solid magenta band beyond its edge up to the coast. Right: normal colours.
  The patch is dark navy, (26-32, 49-54, 76-78); the band beyond it is flat (50,95,140). The patch also gets lighter toward its edge.
  Raw: `build\inv_perf\out\water_a` (magenta, cockpit on), `water_b` (magenta), `water_c` (normal). The replays stay in sync with run 30: steer positions are identical at 5600/5800/5950.

## Fix options (ranked)
1. **Our code only, cheap: correct the colour.** Change the test at `vr_mesh.cpp:470` to `0x3480`. Then compute the far-sea colour as the game's blend over what lies under it,
   i.e. tex_mean x vc x a + under x (1 - a). Better still, take it from the measured patch pixels. Cost: about 1 h. Risk: low.
   It stays flat, so a texture edge remains, but the colour step goes. Put it behind a switch (e.g. `SKYO_VR_FARSEA_MATCH`, `0` = old).
2. **Our code only, medium: texture the far sea with the game's own sea.** Bind the game texture (hash at TBP 0x3480) on the far quad.
   - UV: world-anchored, repeating every ~120 m (measure the exact period and the scroll from the dump and steer.log). Use the same vertex colour and alpha over our base colour.
   - Optionally add the 0x1A40 additive layer.
   - Add distance fade or mip filtering, so 120 m tiles don't shimmer out at 100+ km.
   - Cut a hole (or depth-bias) where the game's patch is, so the two don't double-blend.

   Cost: 1-2 days. Risk: medium. The UV phase must match at the border, or there is a seam. Sea colour that varies by place or time must be followed live.
3. **Game side: enlarge the game's sea grid** to the far land radius. That means finding the sea renderer (no strings in retail; static search from the TEX0/0x3480 upload) and its 2400 m extent.
   Cost: days. Risk: high (VU/GS load, a fixed grid size, fog). Not our code only.
- Blending at the border (a radial fade of the patch alpha near 2.4 km) helps 1 and 2. It can be done in our code, because the tap gives each sea vertex's distance.

## Not checked
- The exact scroll speed and direction. Whether the sea vertex colour or alpha changes with the stage or time of day (0x46 vs 0x5F seen).
- The 0x1A40 layer's texture and UVs. What the stock game shows under the translucent sea in open water (the clear colour or the sky, I).
- The headset look. The edge brightening in the picture may be the 0x1A40 layer or the game's vertex colours (G).

## B13 (builder, 2026-12-14): options 1 + 2 built on skyo_rg, replay-proven, not owner-tested
- Facts found while measuring (O, `SKYO_VR_SEA_DIAG=1` dumps the sea vertices in world coordinates): the game's sea is TWO translucent layers of the same texture (vertex colour/alpha 0x5F505050, then 0x46505050), each a 300 m lattice
  in a square of +-2400 m around the eye (both layers; the grid moves with the eye). Layer 2 (0x46): clean affine UVs, repeat 100 m, scroll ~0. Layer 1 (0x5F): repeat 150 m with a +-0.1 tile wave on top (phase wobbles field to field), so its map is the mean one.
  Plane world y about 0.1..0.5 m (not 0). The 0x1A40 "streak" layer in the plane is one stretched sun-glitter texture (repeat ~2.4 x 4.5 km, per-vertex colours, additive, r < ~3.6 km): NOT reproduced.
- Step 1 (SKYO_VR_FARSEA_FIX=0 = old): hex test 0x3480 fixed; flat colour = mean(texture) x vertex colour = 15,31,51 (was the fallback 50,95,140).
- Step 2 (SKYO_VR_FARSEA_TEX=0 = flat only): flat colour plane under everything, plus the game's two layers (same texture, same vertex colour and alpha, same blend) drawn by us OUTSIDE the +-2400 m square (3 m overlap), UV maps measured live per layer, 21x21 grid with cells growing away from the eye.
  Mips + the B9 anisotropic sampler. Switches: SKYO_VR_FARSEA_FIX, SKYO_VR_FARSEA_TEX, SKYO_VR_FARSEA_HALF (patch half-width), SKYO_VR_FARSEA_DROP, SKYO_VR_SEA_WASH=0 (test: do not draw the game's own additive wash over the sea).
- Result (pictures docs\obj_images\b13_water_*.png): the light-blue band is gone; the far sea is the same dark textured water out to the horizon; with SKYO_VR_SEA_WASH=0 the patch edge is invisible. With the wash kept, a lighter lavender wash ends at the patch edge, so a brightness step remains there.

## B14 (builder, 2026-12-14): the glitter wash continued to the horizon, replay-proven on skyo_rg, not owner-tested
- Measured (O, `SKYO_VR_SEA_DIAG=1` replay of run 30; log lines `FARSEA WASH captured`): the 0x1A40 layer is ONE 128x128 texture (RGB all white, alpha only: a "sun pillar", `b14_wash_texture_rgb_alpha.png`, bright band along the v = 0 row, pillar narrowing toward v = 1),
  TFX modulate, TCC 1, additive, repeat/repeat, linear. It is drawn on a 12 x 8 lattice, 4400 x 2400 m (u 0..0.9845, v 0..0.992), UV an exact affine map of the world plane (fit rms 0.00002 UV).
  The lattice is NOT world-anchored: it keeps a fixed offset in the game camera's yaw frame (centre ~1.48 km ahead, within 7-10 deg of the camera heading in 8 fields over 270 deg of turn) and turns with the camera. v = 0 is the FAR edge (about 2.7-3.7 km), where the bright band ends abruptly: that is the "square".
  Plane world y = -2.3 m (sea plane -0.1 to 0.5 m; y is down-positive, so 2.3 m above the sea). Colour: ONE vertex colour for every vertex of a field (no per-vertex variation); its alpha changes with the camera heading (0x33 .. 0x62, peak near heading -99 deg in the x/z angle; tint changes too, e.g. 33735e61, 3b806c6f, 48808080).
- Built (SKYO_VR_FARSEA_WASH=0 = B13 state): the game's UV map (eye-relative metres) and the lattice's UV extent are fitted each field (vr_mesh.cpp); record_sea draws 120 cells around the lattice out to 536 km, vertex UVs clamped to the lattice's edge (the edge texels continue), the game's vertex colour, blend (additive), sampler wrap flags, depth test, no depth write, after our two sea layers. Fits older than 3 fields are not used (the lattice turns with the camera).
- Cost (O, replay, 1000x900 per eye, both eyes): whole eye pass +0.01 to +0.017 ms (0.281 vs 0.265 ms at the last logs). Pictures `b14_wash_before_after_*.png` (top: normal, bottom: brightened x3, before = left, after = right).
- Debug only: `SKYO_VR_TEX_DUMP=<dir>` writes every uploaded texture up to 512x512 as `<hash>.ppm` and `<hash>_a.pgm`.
- Guess (G): the owner may find the extended band too grey or too uniform out to the horizon; the continuation is the clamp of the game's edge texels (the designers' mesh was cut by the stock far plane). The lateral/near sides are clamped too (faint).

## B16 (builder, 2026-12-14): the visible line at the old edge of the sheen — replay-proven on skyo_rg, not owner-tested (run 33, FAULT 8)
- Cause of the line (O, numbers from the replay of run 33, field 6700, `b16_wash_far_edge_zoom.png`): B14 clamped the extension's UV to the lattice edge, which is v = 0.0 and u = 0.0 exactly. The game's wrap flags are REPEAT with a linear filter, so a sample at exactly 0 blends the texture's last row (dark) with its first (the bright sun band): the strip beyond the far edge was about half as bright as the band just inside it. Measured at the horizon: strip 133 / band 197 (sRGB, B14) against 188 / 195 (B16). Fix: the extension's clamp is moved half a texel inside such an edge (`SKYO_VR_WASH_INSET=0` = off).
- Also found (O): the lattice has a seam strip (7% of its vertices have UV offset +1.074, -0.124: the vertex index wraps); these are the "outliers" of the fit. They are not reproduced when the game's own prims are replaced (see below); G: the seam strip is an artefact of the game, the continuation is cleaner without it.
- Draw order (I): B14 drew the extension before the world, so the game's translucent sea layers (drawn later) covered it inside +-2.4 km. B16 draws the whole wash after the world (`SKYO_VR_WASH_FULL=0` = B14): the game's wash prims are held back (`Mesh::wash_game`) and our copy of the lattice (the fitted UV map over the game's rectangle) plus the extension is drawn as one plane, depth-tested against the world, additive. This fills parts of the lattice the game does not draw (its own culling), and removes double-adding. The game's own prims are the fallback when no fit exists (partly drawn lattice at the level start, rejected fit).
- Tiny alpha (O): a texel alpha of 1/255 x the vertex alpha 52/128 is 0 on the GS (8-bit), but in the linear-light blend it adds a faint tint (about +10 sRGB levels on the dark sea) with sharp edges. world.frag bit 20 (wash only) takes 1.0 off the alpha. Shader regenerated.
- Other 0x1A40 planar prims (the 80 x 80 m repeat set that made "fit REJECTED" at fields 11427-11699 and could take the wash's slot in the fit): only triangles with a UV density below 4e-6 per m2 (the wash is 9e-8) count as wash now; the others stay in the world draws. A partly drawn lattice (level start, looking away) takes the full lattice's UV extent once a full one has been seen (u 0..0.9845, v 0..0.992).
- Debug (not for play): `SKYO_VR_WASH_DEBUG=1` (game lattice red / ours green), `=2` solid cells, `=3` UV colours; `SKYO_VR_WASH_ONLY=1|2` (rectangle only / extension only); `SKYO_VR_WASH_LOG=n`, `SKYO_VR_WASH_OUT=field` (outlier vertices).
- Pictures: `docs\obj_images\b16_wash_*.png`.
- U: the owner's own line may be a different one (the lateral edges are faint in the replay); the strip under the plane stays dark by design (the texture is zero at the near edge, 300 m ahead).

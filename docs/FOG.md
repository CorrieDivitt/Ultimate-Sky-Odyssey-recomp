# Distance fog: how the game computes it, and why it is heavier in VR (2026-12-13)

## Findings first
- **H1 CONFIRMED (OBSERVED).** The game's per-vertex fog byte is **F = min(255, floor(K x Z))**, Z = the 24-bit GS depth of the vertex, K = 0.03.
  Z is made by the game's projection, and Z scales with the near value 0x28349C. **SKYO_VR_GAME_NEAR=0.1 makes Z 10x smaller, so F is 10x smaller: the fog starts at ~180 m instead of ~1000 m.**
  Same replayed frame 9000 (ALT 2059 ft): terrain at 1000-1100 m gets F = 223 (12% fog) with stock near, F = 22 (91% fog) with near 0.1.
- **H2 REFUTED, by reading the code (not measured in the headset).** `src\vr\shaders\world.frag:53-56` does `c*F + FOGCOL*(1-F)` in 0-255 gamma space, before the sRGB conversion. That is the GS formula (the GS divides by 256, not 255: under 0.4% difference).
  Fog is interpolated perspective-correct (Vulkan smooth), but the GS interpolates in screen space. GUESS: this only shows on large triangles that span a big depth range.
- **H3 not measured (GUESS).** Flat: the k5 cloud layer is depth-tested at Z = 320, which hides terrain beyond w ~1930. There F is already 0-10 (the fog colour). In VR we draw k5 at infinity, so terrain out to 2000 m shows as a fog-coloured outline against the clouds.

## Where fog is computed (OBSERVED unless marked)
- PCSX2 flat flight dump (`...20261212005033.gs.zst`, `build\inv_fog\fogfit.py`, output `fogfit_pcsx2.txt`): for 21,928 fogged vertices, F/Z has median 0.02984 and p95 0.03000.
  F - 0.03*Z is between -0.94 and 0 (so floor). F = 255 for every vertex with Z >= 8501, and F < 255 for every vertex with Z <= 8499.
- K lives in the vector at **0x26E210** = (4095, 4095, 16777000, **K at 0x26E21C**). It is written every frame by **0x1B1700** (called from 0x1B0C60, which is called from 0x100744):
  `K = clamp((100 - vis) * 20.0 * 2^-16, min *0x2828D8 = 0.001, max *0x2828DC = 0.03)` and `far 0x2834A0 = 2000.0 - 10*vis`, with vis = float at 0x284310 (gp-0x5260; 0 in this flight, so K = 0.03 and far = 2000).
  The multiplier 20.0 is `lui 0x41A0` at 0x1B1714. The 2000.0 is `lui 0x44FA` at 0x1B1768.
  Other code that uses the 0x26E210 vector: 0x19ED74, 0x19EF48, 0x1B8C9C, 0x1B8D24, 0x1CD410, 0x1D9DDC (GUESS: they upload it to VU1, where F = K*Z is made; the VU1 code was not read).
- Near 0x28349C is read only at 0x1B5BCC and 0x1B5C64 (projection set-up). Fog end = far (Z = 0 there, so F = 0). Fog start = where Z = 255/K = 8500, which is w ~ 993 m with near 1.0.

## Measurement (OBSERVED): `build\inv_fog\run.sh A|B`
- Flat replay of the owner's run 3 (same exe and inputs as DRAW_DISTANCE.md). Tap SKYO_TAP file mode, fields 8999-9001. B adds the per-frame patch `1 0028349C 4 3DCCCCCD` (0.1f).
- Proof the patch took effect: the clip matrix 0x57A9F0 (`ram_9000.bin`) has z row (1.001, -2.001) in A and (1.0001, -0.20001) in B.
- `tapfog_9000.txt`: 2307 / 2309 prims, FOGCOL 0xFFB4A0 in both. Mean F by w: A = 255 below 1000 m, 223 / 153 / 94 / 53 / 20 at 1050 / 1250 / 1450 / 1650 / 1850 m.
  B = 236 / 173 / 117 / 96 at 150 / 250 / 350 / 450 m, 22 at 1050 m, 9 at 1450 m. F/Z median: 0.0298 (A), 0.0283 (B), so K is unchanged and Z is 1/10.
- Image `docs\fog_images\near_A_vs_B_9000.png`: the game's own picture, same frame and HUD values. In B the rocks are almost entirely fog.
  B is also what our VR renderer receives, because it uses the game's F. The clouds disappear in B's flat picture (not examined).

## Changes to put behind a switch (ranked)
1. **SKYO_VR_FOG_FIX=1 (renderer, no game change).** In `vr_mesh.cpp` (~line 460, 3D world prims, not `sky`), replace `o.fog = F/255` with
   `o.fog = clamp(K * Z * (1.0/game_near) * S / 255, 0, 1)`: Z = the vertex's 24-bit Z, K = 0.03 (better: the float at 0x26E21C read at vblank), game_near = the value written to 0x28349C.
   Expected: the same fog as the flat game (a smooth curve, because Z has full precision). Risk: low. Prims whose F is not K*Z (k5 clouds: F 29-113 at Z = 320) must be left alone, so restrict it to prims where F is about K*Z*near.
   Optional **SKYO_VR_FOG_SCALE=S** (1 = flat). S > 1 is lighter fog that starts further out. GUESS: S = 2 starts it at ~1330 m. It is always full fog at 2000 m.
2. **Game side (alternative): scale K by 1/near.** Change `lui 0x41A0` at 0x1B1714 to 0x4348 (20 -> 200), and the clamps 0x2828D8 / 0x2828DC to 0.01 / 0.3.
   Risk: medium. Other readers of 0x2828D8 / DC were not checked. It also changes the flat picture shown by the VR build.
3. Fog end beyond 2000 m: raise far (0x1B1768 `lui 0x44FA`). This costs prims, and the 2000 m terrain chunk limit (CAMERA_CULLING section 3) still applies. Not first.

## Not verified
- The VU1 code that computes F (only the F = K*Z relation was seen, in the output). F in the VR build itself (we measured flat + the same near write; VR applies it at vblank in the same way, `vr_bridge.cpp:787-790`).
- Headset look of change 1. Whether the owner's "worse in VR" is fully explained (very likely: 91% vs 12% fog at 1 km).

## B76: SKYO_FOG_MODEL (default 1; 0 = exactly B75) - one fog function (2026-12-19)
- Decision (owner, 2026-12-18): fog like the original game's, in proportion to the chosen draw distance D. Original (game code 0x1B1700): vis = float 0x284310, K = clamp((100 - vis) * 20 / 65536, 0.001, 0.03), far_s = 2000 - 10 * vis,
  Z = 16777000 * (far_s - w) / (w * (far_s - 1)), clear share = clamp(K * Z / 255). Here w = d * 2000 / D, d = STRAIGHT-LINE distance from the world-fixed eye, D = the DRAW DISTANCE row (STOCK 2000, MAX 30000). Share = clamp(a + b / d),
  a = K * B / 255, b = K * A * (D / 2000) / 255, A = 16777000 * far_s / (far_s - 1), B = -16777000 / (far_s - 1). The share is 0 at the limit d = D * far_s / 2000: nothing is drawn beyond (hard cut, no extra fade).
- Evaluated per pixel at every frame: world.frag / world_sh.frag (the game's meshes; a prim whose vertex F is the game's K * Z is marked o.fog = -1 at mesh build, the shader takes `mpos` and the push constant `fm`), far.frag, far_sh.frag, sea.frag, sea_sh.frag (own passes, `fogp`; bit 24 of the colour word = hard limit). Blend in gamma space everywhere (the sea used linear light in B75). Trees and the sky / cloud layer (F not K * Z) keep the game's F.
- Live: DRAW DISTANCE and FOG read at every draw (vr_bridge.cpp fog_model()), also behind the open PC OPTIONS menu. FOG DENSITY row hidden (the item stays in the table so an old saved value loads and is ignored).
- Switches: SKYO_FOG_MODEL=0 = B75 (all of the below act as before). Under model 1: SKYO_VR_FOG_EDGE, SKYO_VR_FOG_RADIAL, SKYO_VR_FOG_START/END, SKYO_VR_FOG_SCALE (and the menu density), the B75 a + b/d curve for our passes: NOT applied. SKYO_VR_FOG_FIX only decides which prims are checked (default 1), SKYO_VR_NO_FOG / the FOG row: OFF = no fog from the model.
  SKYO_OPT_VIEW=0 or SKYO_OPT_VIEW_OWN=0 = model off. SKYO_FOG_TEST_VIS=<0..100> = TEST ONLY, replaces the game's vis in the function (never set in a launcher).
- Log: `[skyo-fog] SKYO_FOG_MODEL=1 active: draw distance D .., vis .. (K, far): fog starts (1%) .. m, half .. m, full (99%) .. m, nothing drawn beyond .. m` on every change of D, FOG or vis (steps of 5).
- Game far word with weather (vr_bridge.cpp far_vblank): the cave writes base D to 0x225744 (game far = D - 10 * vis, absolute; from code, NOT seen with weather: a vis poked by a test script is overwritten by the game before it computes K and far, the word stayed D in the replay), the chunk range 0x225748 = D << 16 and the VU0 clip words D / D + 1000 (none of these follow vis). Our limit D * far_s / 2000 = D - D * vis / 200 is <= the game's far for D >= 2000, so the game's meshes never end before the fog is full; the part of them between our limit and the game's far is cut by the shader.

## B77 (2026-12-19): ON -> OFF fog fix, MAX meaning, change log, hold / split fixes
- **SKYO_FOG_OWN_LIVE** (default 1; 0 = B76): with the fog model in charge, our own passes no longer use the fog curve baked into a held mesh (`own_fog_a/b`, B75); FOG = OFF acts at once behind the menu (flat replay build\b77: outside-menu change 506 px / max 12 in B76, 4111 px / max 289 in B77; OFF -> ON unchanged, 0 px difference). Game meshes, sea and far objects already took the live model (push constants / own_view); VR uses the same code (ovl_vr_hold only holds the mesh, the fog is live).
- **MAX in metres** (read from the code): game far word 12000 m (`kMaxGameFar`: terrain range and VU0 reject marker); our own land / far land / sea: no limit of their own (far plane 350 km, sea 400 km, far objects `SKYO_VR_FAROBJ_DIST` 40 km). With FOG ON the fog function's hard end is D = 30000 m for MAX (own_limit_m() = 0 -> D 30000), so nothing is drawn beyond 30 km; with FOG OFF: no end. The game's own prims stop at 12 km, but the far land / far objects take over from there, so the fog's D = 30000 is where drawing ends. No value changed; the logs now say it.
- **Log**: every change of the DRAW DISTANCE / FOG rows (`[skyo-options] KEY = val (...) | field N, PC OPTIONS OPEN|closed, context pause|options page|flight / none`), every change of the fog model and of the own-pass fog (`[skyo-fog]`, `[skyo-vr] own-pass fog`) with the same `[field N, ...]`, no cap (SKYO_FOG_LOG_CAP=1 brings the old 80 / 40 line caps back).
- **SKYO_FLAT_HOLD_SKY** (flat, default 1; 0 = B76): a valid own craft (`mesh_->ufo.valid`, Sports / UFO) counts as content in the B62 hold test (`has3d`), so a climb with only sky is presented, not held for up to 305 ms. The HUD is NOT counted: a HUD-only field is exactly what the B62 hold exists for.
- **SKYO_FLAT_HOLD_SPLIT** (default 1; 0 = B76; flat and VR, in the builder thread, vr_bridge.cpp `split_step`): a game frame longer than a field of EE time arrives as a HEAD field (>= 500 world prims, no HUD panel) and a small TAIL field (HUD, at most a quarter of the head's world prims, at most 2 fields later). The two are joined into one mesh built from the head's records followed by the tail's (records are self-contained, 248 bytes). After the first tail, the next heads (within 3 fields of the last tail) wait for their tail instead of being published alone. Only flight meshes; a normal field, a pause / menu field, a sky-only climb and a field that lacks the HUD for good are never touched. Log `[skyo-split]`.
- **EE speed**: PS2_EE_SPEED=200 NOT made the default: see the B77 report (stock-plane flight drifts: 2089 of 9000 steer-log fields differ from 100; two runs at 100 are identical).

## B78 (2026-12-19): FOG row removed, pause screen in our look (flat)
- **FOG row removed** from the PC OPTIONS DISTANCE page (only DRAW DISTANCE stays). STOCK step = the original game's fog (B76 function, D = 2000 m); every other step has NO fog function and ends in the soft fade of the own passes: `own_view()` sets the limit D and the fog/clear colour; far.frag `own_fog()` and sea.frag (and the _sh variants) fade the last 20 % of D into that colour and discard beyond D. Own land, far land, far objects and own sea get it; game-drawn meshes (world.frag, fm.y = 0) get no fade and end hard at the game's own cut (its far word = D; MAX 12000 m). At MAX there is no limit and no fade. A saved `SKYO_VR_NO_FOG=0` is ignored. `SKYO_OPT_FOG_ROW=1` (default 0) brings the row and the B76 behaviour back.
- Log: `[skyo-fog] B78 [...] draw distance D : fog IN EFFECT|NONE: why`, at the start and on each change.
- **Pause in our look** (`SKYO_PAUSE_OURS`, default 1; 0 = as before; flat only so far; `SKYO_PAUSE_LOG=1` prints the rule per 20 fields): during the game's pause the held flight frame is presented in our look (full width), the game's pause UI is drawn on top in the 4:3 box. UI/HUD rule: the flight HUD is the 2D prims after the last PATH1 prim in flight fields; in a pause field the UI is the tail beyond the shortest flight-HUD signature that prefixes it (rule B, Free Flight: 6 prims), or, when a black sprite alpha < 128 and >= 600x200 follows that HUD, everything after it (rule A, mission: dim + map + 17 prims). No match = the game's boxed picture as before (log FALLBACK).

## B80: SMART draw distance (sea-level skirts and mist map)

- DRAW DISTANCE step SMART (between 30 KM and MAX; settings value `SKYO_FAR=smart`; `SKYO_OPT_SMART=0` hides it). As MAX, plus the parts below.
- Skirts: `SKYO_FAR_SKIRT_SEA=1|0` (unset = on under SMART). Data `farland_seaskirt.bin` beside the ring file (`SKYO_FAR_SKIRT_FILE`), built by `tools/farland/build_seaskirt.py` (reads the ring file only). Not drawn when the eye is below `SKYO_FAR_SKIRT_ALT` (default 1500 m): from low the cut reads as a natural cliff.
- Mist map: `SKYO_FOG_SMART=1|0` (unset = on under SMART only if kSmartFogDefault; it is false). Data `farland_smartfog.bin` (`SKYO_FOG_SMART_FILE`), built by `tools/farland/build_smartfog.py`. World-position driven (shader include `smartfog.glsl`), not eye distance.
- Log: `[skyo-smart] DRAW DISTANCE SMART | map skirts to the sea: ON | mist map: off`.
- Test aid: script command `snap <n> <label>`.

## B81: gap closing after B80
- DRAW DISTANCE row, save and read-back checked in a hidden flat run (30 KM -> SMART -> MAX -> back, saved, restart reads SMART; SKYO_OPT_SMART=0 hides the step and a saved "smart" falls back to MAX). The row's help text was cut off at the box edge (it was too long); shortened.
- Skirt altitude gate: the hard gate at SKYO_FAR_SKIRT_ALT (1500 m eye height) popped a whole slab into view (west wall, 1480 m vs 1520 m). Now the faces fade in over `SKYO_FAR_SKIRT_BAND` metres above it (default 500; 0 = the B80 hard gate): far.frag / far_sh.frag multiply the alpha by `pc.org.w` (0 = off, only the skirt draw sets it); the plain face is drawn blended while fading.
- B79 and B80 VR pictures of the low a1 scene (both eyes, yaw 0 and 25) are pixel-identical: the grey rock slab at the right edge (a rock buttress in the map's own geometry near x 29 km, z 152 km) and the lighter rectangle in the sky (not traced; cloud sprite layer, U) are B79 behaviour, not SMART.
- Flat noise: B79 against B79 differs in about 10 000 pixels (sea animation, max 25 of 255, and +-1 elsewhere); B80 and B81 against B79 are within that.

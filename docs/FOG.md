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

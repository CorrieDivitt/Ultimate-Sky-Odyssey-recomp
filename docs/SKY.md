# The new sky (B234, clouds B236-B239)

## In short
- **What you see.** A sky that is deep blue overhead at noon, golden towards the sun in the evening, with a sun you can look at; loose groups of middling and large heaped clouds with wide blue gaps and a very faint veil, drifting with the wind, with shadows on land, woods and sea; a closed dark deck in a storm; at night stars, a Milky Way, a moon and moonlit clouds.
- **The owner's choice (B238, 2026-12-26):** "loose groups". B239 makes it the default and polishes it lightly (far clouds more solid and lower in contrast, undersides less even, flatter bases). Number, size and place of the clouds, night, shadows and sky colours are as chosen.
- **What follows the sky.** Distant land, objects, forests and water, and the sea's mirror picture (clouds included).
- **The game's own faint cloud triangles** are not drawn while the new clouds are on; its moon is left out while ours is drawn in its place. Its weather, time, wind and visibility are unchanged.
- **Player's option "Clouds"** in the launcher, Graphics tab, flat and VR: None, Few, Normal (default, the chosen amount), Many. Fair weather only; storms and overcast stay the game's.

## Switches
| environment variable | default | meaning |
|---|---|---|
| `SKYO_VR_SKY` | 1 | 0 = the single clear colour as before; also turns off the clouds, stars, moon and sun |
| `SKYO_VR_CLOUDS` | 1 | 0 = no new clouds; the game's own cloud triangles are drawn again |
| `SKYO_VR_CLOUD_SHADOWS` | 1 | 0 = no cloud shadows |
| `SKYO_VR_LAND_LIFT` | 0.4 | brighter dark tones by day; 0 = off (independent of `SKYO_VR_SKY`) |
| `SKYO_VR_STORM_GLITTER` | 0 | 1 = sun glitter on the sea also under a grey sky (as before) |
| `SKYO_VR_CLOUD_AMOUNT` | 2 | the "Clouds" option (settings file, section [common]): 0 none, 1 few, 2 normal, 3 many. Read at start |
| `SKYO_VR_SKY_MOON` | 1 | 0 = a moon only where the game draws one |
| `SKYO_VR_SKY_HAZE` | 0.12 | thin haze at great distance (0 = none) |
| `SKYO_VR_SKY_EXPOSURE` | 1 | brightness of the sky colours |
| `SKYO_MOON_ZTOL` | 128 | depth tolerance of the game's moon test (16 = as before B239) |
| `SKYO_VR_CLOUD_VARIANT` | 1 | trial only: 0 = as first chosen, 1 = polished, 2 = polished + faint high streaks |
| `SKYO_VR_TEST_ALLOC_FAIL` | unset | test only: `clouds`, `blades`, `forest_video`, `forest_stage`, `forest_read` = that allocation or read fails |

`SKYO_VR_SKY=0 SKYO_VR_LAND_LIFT=0 SKYO_VR_STORM_GLITTER=1` gives the picture from before the sky. The game's `SKYO_VR_STARS=0` also turns our stars off.
Removed in B239 (final build): the trial looks, `SKYO_VR_CLOUD_LOOK` / `_LOOKS_KEY` / `_LOOK_CYCLE`, `SKYO_VR_CLOUDS_B236`, `SKYO_VR_CLOUD_SIZE` / `_COVER` / `_DEBUG` / `_SHADOW_STRENGTH`.
The b239 comparison scripts (`build\b239\run_flat.ps1`, `run.ps1`; same code as final, rebuilt with the moon fix): `-CloudVersion Chosen|Polished|Streaks`, key N (`-NoLookKey` off), `-Clouds`. The final ones (`build\b239\final\`): `-Clouds` and the off switches only.

Log: `[skyo-sky] SKYO_VR_SKY ON | ..`, `[skyo-cloud] SKYO_VR_CLOUDS ON | cloud shadows ON | amount 2 .. | version 1 | ..`, in flight `[skyo-sky] new sky drawn from field N` and `[skyo-cloud] first picture ready ..`.

## B242 (code review fixes)
- The N key is gone (Windows-only calls; broke the Linux build). `SKYO_VR_CLOUD_VARIANT` stays. The b239 comparison build still has the key.
- Too little graphics memory switches off only the feature that asked (clouds, blade shadows, forest), with one log line.
- "Clouds: None" does not make the large pictures; the first grey sky makes them (one short stall).
- Shadows off at start: no object and blade shadow maps (switching shadows on in game gives object shadows only after a restart; one log line says so).
- Forest and clouds: new installs, and settings files without the entries, have Clouds Normal and Forest Light (the game's own default is now level 1). "Runs on most PCs" is Clouds None, Forest Off. A fresh install shows Quick choice "Custom".
- The forest's atlas and small buffers also only switch off the forest (test: `forest_atlas`, `forest_small`).
- A pause no longer resets the clouds. Sky and cloud pipelines are made at start.
- The wider moon tolerance applies only to the moon's own colour (5fdeffff).

## Files of the sky
- New: `src\vr\vr_sky.h`, `vr_sky.inc`, `vr_clouds.inc`; `src\vr\shaders\sky.vert`, `sky.frag`, `sky_common.glsl`, `cloud.comp` (fair weather), `cloud_storm.comp` (the deck under a closed grey sky).
- Changed for the sky: `vr_render.cpp`, `vr_sea.inc`, `vr_bridge.cpp`, `vr_mesh.cpp` (moon fix); shaders `far.frag`, `far_sh.frag`, `world.frag`, `world_sh.frag`, `sea.frag`, `sea_sh.frag`, `forest.frag`; `build_shaders.py`; generated `vr_shaders_spv.h`, `vr_sea_spv.h`, `vr_forest_spv.h`. Several of these also carry other work of the same period (forests, shadows).
- Launcher option: `tools\beta\beta_common.ps1`, `launcher_core.ps1`, `launcher_wpf.ps1`, `launcher_window.xaml`, `SkyOdysseyBeta.ps1`.
- `build.sh` does not build shaders: run `build_shaders.py` and `build_sea_shaders.py` after a shader change.

## How it works
- **Sky colour** (`vr_sky.h`): colour ramps by elevation for day, golden hour, dusk and night, blended by the sun's height and the angle from the sun; then the game's overcast and haze words.
- **One place for the colour in a direction:** `sky_common.glsl` (`sky_colour`, `sky_full` = with clouds, `cloud_shade`).
- **Clouds:** a "cloud field" picture from above (2048 x 2048 over 48 km) holds which clouds there are (two grids of cell sizes, gathered into 10-20 km groups, each cloud nine round puffs). The march through the layer (3300-5200 m) takes shape from the field and breaks the edges with 3D noise. The result goes into pictures by direction (6144 x 1536), a few strips a frame; a finished picture fades in. Both eyes see the same clouds. More clouds (Many, or a partly grey sky) also widens the groups.
- **Heights:** highest land 2828 m, the game's own ceiling 3000 m; the clouds start at 3300 m and thin out for a plane that climbs to them (2950-3280 m camera height).
- **Cloud shadows:** a 1024 x 1024 map over one 48 km period, remade when the light or the amount changes. Faded out at low sun and under a closed deck.
- **Night:** our stars replace the game's points. Where the game draws a moon (an untextured fan) ours takes its place; elsewhere ours hangs low in the north-north-east.
- **Sun:** the game's light 0.

## The overcast word 0x284350 (proof)
Read from the game's code (`0x1B1108`, instructions `0x1B13E8`-`0x1B14F0`, disassembly `build\b234\out\dis_1b1108.txt`): with o = word / 100, both the sun colour and the sky colour become `colour x (1 - o) + luminance x 0.8 x o` (luminance weights 0.299, 0.587, 0.114 at `0x26B330`), then both are multiplied by `1 - dim / 100` (`0x284338`). The sky colour of that sum is what the game passes on as its clear colour (`0x1B1664`-`0x1B1688`).
Check against the sky table `0x26B170`: noon is (160,180,255), luminance 182.6; overcast 100 gives 146; with dim 30, 102. 102,102,102 is what a storm mission shows.

## Cost (flat 3840 x 2160, one noon view, one run each, whole eye pass, mean)
Clouds off 3.3-3.5 ms; loose groups as they are now (B239, polished) 3.86 ms (p95 4.3, highest frame 5.4): about 0.55 ms for the clouds.

## Open
- The polish is slight: far clouds more solid and softer; the underside change is hard to see.
- Not checked: a cave (no recording reaches one); a real storm or evening mission (the weather and time words were forced in a day mission); what the game's own sky list holds on every stage (by construction: textured = cloud layer, untextured = moon); the VR view and its notice in the headset; the launcher clicked by a person; the old launcher window's layout.
- "All old" against `build\b234\merge`: the same within run-to-run noise (two runs of one build also differ by a few pixels), so not proven pixel for pixel.
- **B239 moon fix:** away from the middle of the view some sectors of the game's moon fan failed the B130 test (corner depths more than 16 apart), stayed in the world list and showed as large pale wedges over our moon. Tolerance now 128 (`SKYO_MOON_ZTOL=16` = as before). It only showed with our moon on.

## Pictures
`build\b239\pics\`. Scripts: `build\b239\tools\`, `build\b239\final\tools\`.

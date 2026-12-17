# Documentation

Start with [STATUS.md](STATUS.md) and [BUILDING.md](BUILDING.md).

Most of the other files are working notes, written while the work was going on. Some describe older test builds, and a later note can correct an earlier one. When you read them:

- **O** = observed, **I** = inferred, **G** = guess.
- `F:\Sky Odyssey` is the project folder on the PC where the port is made.
- "The owner" is the person who started the project and flies the test runs. "run 42" is a numbered test flight.
- "PNR" is ps2-native-recomp. "The clone" is our patched copy of it.
- Pictures and files under `build\` are not in this repository, because they show or come from the game.
- Addresses are for the USA release, `SLUS_201.34`.

## The port: how its parts work

- [FLAT_MODE.md](FLAT_MODE.md): Flat-screen version: settings, HUD, smooth motion, stick camera
- [MAIN_BUILD.md](MAIN_BUILD.md): Main VR build and its built-in settings
- [NEXT_BUILD.md](NEXT_BUILD.md): New picture work in VR and its keys
- [ALL_VIEWS_BUILD.md](ALL_VIEWS_BUILD.md): VR in every camera view
- [SMOOTH_MOTION.md](SMOOTH_MOTION.md): Smooth motion, first person
- [SMOOTH_OUTSIDE.md](SMOOTH_OUTSIDE.md): Smooth motion, outside views
- [HITCH.md](HITCH.md): Why a slow disk no longer freezes the game
- [FAR_LAND.md](FAR_LAND.md): Drawing the land beyond what the game keeps
- [FAR_TEX.md](FAR_TEX.md): Textures and lighting of the far land
- [FAR_BUILD.md](FAR_BUILD.md): The far-distance patch
- [NEW_SEA.md](NEW_SEA.md): The new sea
- [PICTURE_FIXES.md](PICTURE_FIXES.md): Birds, see-through blending, rain
- [SUN_FLARE.md](SUN_FLARE.md): Sun and lens flare
- [TEXPACK.md](TEXPACK.md): 4x texture packs
- [HUD_UPSCALE.md](HUD_UPSCALE.md): 4x HUD and menu art
- [HUD_MISSION.md](HUD_MISSION.md): Mission readouts
- [HUD_PANEL_BUILD.md](HUD_PANEL_BUILD.md): HUD on a panel in VR
- [SPHERE_HUD_BUILD.md](SPHERE_HUD_BUILD.md): HUD gauges around you in VR
- [VIEW_LOCK.md](VIEW_LOCK.md): Horizon lock and pitch lock
- [HIDE_PILOT.md](HIDE_PILOT.md): Hiding the pilot in first person
- [SHOW_PLANE.md](SHOW_PLANE.md): Showing your own plane in first person
- [COCKPIT_PLACEHOLDER.md](COCKPIT_PLACEHOLDER.md): The placeholder cockpit
- [GROUND_HOLE_FIX.md](GROUND_HOLE_FIX.md): The hole in the ground under the plane
- [INTRO_SKIP.md](INTRO_SKIP.md): Skipping the intro for tests

## The game: what we found inside

- [DISC_INVENTORY.md](DISC_INVENTORY.md): Files on the disc, checksums
- [CHUNKS.md](CHUNKS.md): Land squares: map size and loading
- [CHUNK_DECODE.md](CHUNK_DECODE.md): Land file format
- [MODELS.md](MODELS.md): Model file format
- [OBJECT_POPIN.md](OBJECT_POPIN.md): Placed scenery: storage and distances
- [CAMERA_CULLING.md](CAMERA_CULLING.md): Camera, projection and culling
- [CAMERA_SOURCE.md](CAMERA_SOURCE.md): Which camera the world is drawn with
- [RIGHT_STICK.md](RIGHT_STICK.md): What the right stick does
- [STEER_GATE.md](STEER_GATE.md): Telling flight from menus
- [FLIGHT_STATE.md](FLIGHT_STATE.md): The plane's state in memory
- [GAME_CLOCK.md](GAME_CLOCK.md): Time of day and weather
- [FOG.md](FOG.md): Distance fog
- [FAR_DISTANCE.md](FAR_DISTANCE.md): Draw distance
- [DRAW_DISTANCE.md](DRAW_DISTANCE.md): Draw distance high up
- [COURSE_MARKERS.md](COURSE_MARKERS.md): Course rings and markers
- [WATER.md](WATER.md): The original water
- [OWN_PLANE.md](OWN_PLANE.md): Telling your own plane apart
- [COCKPIT_PARTS.md](COCKPIT_PARTS.md): Cockpit parts of each plane
- [PLANE_UNLOCK.md](PLANE_UNLOCK.md): Where unlocked planes are stored
- [VU_OVERLAYS.md](VU_OVERLAYS.md): Vector unit programs
- [GIF_SOURCE.md](GIF_SOURCE.md): Who builds the graphics packets
- [FEEDBACK_SOURCE.md](FEEDBACK_SOURCE.md): The screen feedback effect
- [MINIMAP_MARKER.md](MINIMAP_MARKER.md): The runway marker on the minimap
- [LANDING_GUIDE.md](LANDING_GUIDE.md): The landing guide in the Japanese trial version
- [WORLD_SCALE.md](WORLD_SCALE.md): World scale
- [PROTOTYPES.md](PROTOTYPES.md): Prototype builds
- [RESOURCES.md](RESOURCES.md): Other sources on the web

## Plans and designs

- [GRAPHICS_PLAN.md](GRAPHICS_PLAN.md): Lighting, shadows, sea, sky
- [PC_FEATURES.md](PC_FEATURES.md): PC features and a settings menu
- [FRAME_RATE.md](FRAME_RATE.md): Frame rates above 60
- [FLAT_RENDERER.md](FLAT_RENDERER.md): Choice of renderer for the flat version
- [FLAT_WINDOW.md](FLAT_WINDOW.md): One window for two renderers
- [COCKPIT_DESIGN.md](COCKPIT_DESIGN.md): Cockpits and gauges in VR
- [ALL_VIEWS_DESIGN.md](ALL_VIEWS_DESIGN.md): VR in every camera view
- [TEXTURE_UPSCALE.md](TEXTURE_UPSCALE.md): Upscaling the textures
- [LICENCES.md](LICENCES.md): Licences a finished build would carry

## Older reports and tests

Kept because other notes refer to them.

[AOT_COVERAGE](AOT_COVERAGE.md), [BIRDS_AND_BLENDING](BIRDS_AND_BLENDING.md), [CAM_E_FIRSTPERSON](CAM_E_FIRSTPERSON.md), [CAM_E_PNR](CAM_E_PNR.md), [CHASE_SMOOTH](CHASE_SMOOTH.md), [COCKPIT_LAYOUT](COCKPIT_LAYOUT.md), [F1_BOZOENGINE_FIT](F1_BOZOENGINE_FIT.md), [FAR_INVISIBLE](FAR_INVISIBLE.md), [FAR_TRIS](FAR_TRIS.md), [FEEDBACK_PRIMS](FEEDBACK_PRIMS.md), [GROUND_HOLE](GROUND_HOLE.md), [GS_DUMP_ANALYSIS](GS_DUMP_ANALYSIS.md), [HOTAS_INPUT](HOTAS_INPUT.md), [HUD_CLASSIFY](HUD_CLASSIFY.md), [HUD_GAPS](HUD_GAPS.md), [HUD_LAYER](HUD_LAYER.md), [HUD_LAYOUT](HUD_LAYOUT.md), [LAG_RUN15](LAG_RUN15.md), [LAG_RUN17](LAG_RUN17.md), [NEAR_PARTS](NEAR_PARTS.md), [ORBIT_CAVE_TEST](ORBIT_CAVE_TEST.md), [PERF_TAP](PERF_TAP.md), [PILOT_SEAT](PILOT_SEAT.md), [PNR_FIELD_JITTER](PNR_FIELD_JITTER.md), [PNR_INTEGRATION](PNR_INTEGRATION.md), [PNR_SHARPNESS](PNR_SHARPNESS.md), [PNR_TRIAL](PNR_TRIAL.md), [PNR_WINDOWED_BUILD](PNR_WINDOWED_BUILD.md), [SEAT_PER_AIRCRAFT](SEAT_PER_AIRCRAFT.md), [SKY_CLASSIFY](SKY_CLASSIFY.md), [SLICE_STEP1](SLICE_STEP1.md), [SLICE_STEP1_RUN1](SLICE_STEP1_RUN1.md), [SLICE_STEP1_RUN2](SLICE_STEP1_RUN2.md), [SLICE_STEP2](SLICE_STEP2.md), [SLICE_STEP2_RUN3](SLICE_STEP2_RUN3.md), [SMOOTHNESS_VISUALS](SMOOTHNESS_VISUALS.md), [TAP_COST_GPU](TAP_COST_GPU.md), [TAP_PROTOTYPE](TAP_PROTOTYPE.md), [TAP_TEXCACHE](TAP_TEXCACHE.md), [UNPROJECT_TEST](UNPROJECT_TEST.md), [XCHUNK](XCHUNK.md), [XR_COEXIST](XR_COEXIST.md)

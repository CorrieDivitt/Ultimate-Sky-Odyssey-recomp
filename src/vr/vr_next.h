// Compile-time flag of the skyo_next test build (docs\NEXT_BUILD.md). tools\build_skyo_vr.sh writes vr_build_flags.h (not in git) with
// "#define SKYO_NEXT_BUILD 1" for the game names skyo_next / skyo_next2 and 0 for every other game name; without the file the flag is 0.
#pragma once
#if defined(__has_include)
#if __has_include("vr_build_flags.h")
#include "vr_build_flags.h"
#endif
#endif
#ifndef SKYO_NEXT_BUILD
#define SKYO_NEXT_BUILD 0
#endif
#define SKYO_NEXT_BUILD_ON (SKYO_NEXT_BUILD != 0)
// SKYO_HUD2_BUILD (docs\HUD_MISSION.md): 1 only for the game name skyo_next2 (which is also a SKYO_NEXT_BUILD): the HUD clip, the mission / checkpoint / catch-all tiles and the 2x panel image are ON by default there, OFF in every other build.
#ifndef SKYO_HUD2_BUILD
#define SKYO_HUD2_BUILD 0
#endif
#define SKYO_HUD2_BUILD_ON (SKYO_HUD2_BUILD != 0)
// SKYO_HITCH_BUILD (docs\HITCH.md): 1 only for the game name skyo_next3 (a SKYO_NEXT_BUILD and SKYO_HUD2_BUILD too): the block timer, the log writer thread and the disc image in memory are ON by default there
// (SKYO_BLOCK_LOG, SKYO_ASYNC_LOG, SKYO_DISC_RAM = 0 each switches one off), OFF in every other build.
#ifndef SKYO_HITCH_BUILD
#define SKYO_HITCH_BUILD 0
#endif
#define SKYO_HITCH_BUILD_ON (SKYO_HITCH_BUILD != 0)
// SKYO_FLAT2_BUILD (docs\FLAT_MODE.md): 1 only for the game name skyo_flat2 (tools\build_skyo_flat.sh writes it). With SKYO_FLAT=1 the HUD2 work (clip, mission tiles, 2x HUD pictures) and the new picture work (birds, rain, new sea, blending in gamma space) are ON by default there, OFF in every other build.
#ifndef SKYO_FLAT2_BUILD
#define SKYO_FLAT2_BUILD 0
#endif
#define SKYO_FLAT2_BUILD_ON (SKYO_FLAT2_BUILD != 0)
// SKYO_FLAT3_BUILD (docs\SMOOTH_OUTSIDE.md): 1 only for the game name skyo_flat3 (which is also a SKYO_FLAT2_BUILD): smooth motion in every view (SKYO_VR_SMOOTH=1, SKYO_VR_SMOOTH_OUTSIDE=1) is ON by default there; SKYO_FLAT_SMOOTH=0 = neither. OFF in every other build.
#ifndef SKYO_FLAT3_BUILD
#define SKYO_FLAT3_BUILD 0
#endif
#define SKYO_FLAT3_BUILD_ON (SKYO_FLAT3_BUILD != 0)
// SKYO_FLAT4_BUILD (docs\FLAT_MODE.md): 1 only for the game name skyo_flat4 (which is also a SKYO_FLAT3 / SKYO_FLAT2 build): the HUD side gauges go to the window's edges (SKYO_FLAT_HUD_SAFE default 0) and the right-stick camera is ON in flat
// (SKYO_FLAT_STICK=1; 0 = off, vr = the VR mapping). OFF in every other build.
#ifndef SKYO_FLAT4_BUILD
#define SKYO_FLAT4_BUILD 0
#endif
#define SKYO_FLAT4_BUILD_ON (SKYO_FLAT4_BUILD != 0)
// SKYO_SUN_BUILD (docs\SUN_FLARE.md "FAULT 19"): 1 only for the game name skyo_sun (which is also a SKYO_FLAT4 build): the sun occlusion (SKYO_VR_SUN_OCCLUDE=1) and the smaller flare (SKYO_VR_FLARE_SIZE=0.6) are ON by default there, OFF / 1.0 in every other build.
#ifndef SKYO_SUN_BUILD
#define SKYO_SUN_BUILD 0
#endif
#define SKYO_SUN_BUILD_ON (SKYO_SUN_BUILD != 0)
// SKYO_FLAT6_BUILD (docs\FLAT_MODE.md fault 23): 1 only for the game name skyo_flat6 (a skyo_flat5 plus): the stick camera's ground search asks far fewer terrain questions (SKYO_FLAT_GROUND_FAST=0 = the old search) and the
// questions do not use the game's EE time (SKYO_FLAT_EE_HOLD=0 = they do). OFF in every other build.
#ifndef SKYO_FLAT6_BUILD
#define SKYO_FLAT6_BUILD 0
#endif
#define SKYO_FLAT6_BUILD_ON (SKYO_FLAT6_BUILD != 0)
// SKYO_SEA2_BUILD (docs\NEW_SEA.md "Shore foam style", docs\MINIMAP_MARKER.md): 1 only for the game names skyo_next7 and skyo_flat8: the calm shore foam (SKYO_VR_SEA_FOAM_STYLE=1) and the minimap prims' owner rule
// (SKYO_VR_MINIMAP_OWNER=1) are ON by default there; every other build leaves both at 0 (as before).
#ifndef SKYO_SEA2_BUILD
#define SKYO_SEA2_BUILD 0
#endif
#define SKYO_SEA2_BUILD_ON (SKYO_SEA2_BUILD != 0)
// B69 SKYO_BETA_BUILD (docs\PC_OPTIONS.md): 1 = the game name skyo_beta (VR), 2 = skyo_flat_beta (flat), 0 = every other name. The beta names have the shipped feature set as built-in defaults (vr_bridge.cpp kBetaDefaults),
// which the settings file (saves\skyo_settings.ini) and the environment override, and they look for their small settings files in saves\ instead of the working directory.
#ifndef SKYO_BETA_BUILD
#define SKYO_BETA_BUILD 0
#endif
#define SKYO_BETA_BUILD_ON (SKYO_BETA_BUILD != 0)

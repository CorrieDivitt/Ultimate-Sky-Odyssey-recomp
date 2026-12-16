// Compile-time flag of the skyo_next test build (docs\NEXT_BUILD.md). tools\build_skyo_vr.sh writes vr_build_flags.h (not in git) with
// "#define SKYO_NEXT_BUILD 1" for the game name skyo_next and 0 for every other game name; without the file the flag is 0.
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

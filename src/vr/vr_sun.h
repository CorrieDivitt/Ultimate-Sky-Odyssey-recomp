// Sun flare settings (docs\SUN_FLARE.md "FAULT 19"). Own code.
//   SKYO_VR_SUN_OCCLUDE   1 = the flare (star, glow, ghosts) and the additive fade are cut by the depth of our finished 3D picture (land, far land, objects, aircraft),
//                         scaled by the free fraction of a small disc round the sun (measured with occlusion queries, one fraction for both eyes, smoothed over about 0.1 s)
//                         and switched off below the horizon (L0). Default: 1 in the skyo_sun build, 0 elsewhere.
//   SKYO_VR_FLARE_SIZE    scale of the star and the ghosts about the sun (default 0.6 in skyo_sun, 1.0 elsewhere)
//   SKYO_VR_FLARE_GHOST_DEPTH  1 (default) = ghosts cut by depth like the star, 0 = ghosts over everything (still scaled by the free fraction)
//   SKYO_VR_FLARE_STRENGTH  multiplier of the flare's and the fade's alpha (default 1.0)
// With occlusion off, size 1 and strength 1 the flare is drawn exactly as before (no code of this feature runs).
#pragma once
#include "vr_next.h"
#include <cstdio>
#include <cstdlib>

namespace skyo {
struct SunCfg {
    bool occlude = false;
    bool ghost_depth = true;   // SKYO_VR_FLARE_GHOST_DEPTH (default 1): the ghosts and rings (textured prims) are cut by depth like the star; 0 = drawn over everything, still scaled by the free fraction
    float size = 1.0f, strength = 1.0f;
    bool active() const { return occlude || size != 1.0f || strength != 1.0f; }
    static const SunCfg &get() {
        static const SunCfg c = [] {
            SunCfg x;
            const char *o = std::getenv("SKYO_VR_SUN_OCCLUDE");
            x.occlude = o && *o ? !(o[0] == '0' && !o[1]) : SKYO_SUN_BUILD_ON;
            if (const char *g = std::getenv("SKYO_VR_FLARE_GHOST_DEPTH")) if (*g) x.ghost_depth = !(g[0] == '0' && !g[1]);
            x.size = SKYO_SUN_BUILD_ON ? 0.6f : 1.0f;
            if (const char *v = std::getenv("SKYO_VR_FLARE_SIZE")) if (*v) x.size = static_cast<float>(std::atof(v));
            if (const char *v = std::getenv("SKYO_VR_FLARE_STRENGTH")) if (*v) x.strength = static_cast<float>(std::atof(v));
            if (!(x.size > 0.0f)) x.size = 0.01f;
            if (x.size > 8.0f) x.size = 8.0f;
            if (!(x.strength >= 0.0f)) x.strength = 0.0f;
            if (x.strength > 8.0f) x.strength = 8.0f;
            std::fprintf(stderr, "[skyo-sun] SUN_OCCLUDE %s (SKYO_VR_SUN_OCCLUDE), FLARE_SIZE %.3f (SKYO_VR_FLARE_SIZE), FLARE_STRENGTH %.3f (SKYO_VR_FLARE_STRENGTH), GHOST_DEPTH %d (SKYO_VR_FLARE_GHOST_DEPTH)%s\n", x.occlude ? "ON" : "OFF", x.size, x.strength, x.ghost_depth ? 1 : 0, x.active() ? "" : ": flare drawn as before");
            return x;
        }();
        return c;
    }
};
}  // namespace skyo

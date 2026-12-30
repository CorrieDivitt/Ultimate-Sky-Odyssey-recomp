// Sky Odyssey VR: the runtime-facing side of the VR renderer (see vr_bridge.h). Cheap copies on the calling thread; a builder thread turns
// a field's records into a mesh; the renderer thread (vr_render.cpp) draws the newest mesh at the headset's rate.
#include "vr_sky.h"   // B234
#include "vr_bridge.h"
#include "vr_nightblend.h"   // B252 SKYO_VR_NIGHT_BLEND
#include "vr_cave.h"   // B273 SKYO_VR_CAVE_SKY
#include "vr_plane.h"   // B241
#include "vr_probe.h"    // B150 SKYO_INPUT_PROBE
#include "vr_padmap.h"   // B151 SKYO_PAD_MAP: the gamepad bindings
#include "vr_hotasmap.h"  // B152 SKYO_HOTAS_MAP: the joystick bindings
#include "vr_report.h"   // B146: the picture of an in-game report
#include "ps2/system.hpp"
#include "ps2/skyo_diag.hpp"   // B134: SKYO_THREAD_NAMES
#include "ps2/blocklog.hpp"   // SKYO_BLOCK_LOG / SKYO_ASYNC_LOG: the runtime's block timer and log writer (docs/HITCH.md)

#include "vr_internal.h"
#include "vr_cockpit.h"
#include "vr_viewlock.h"
#include "vr_smooth.h"
#include "vr_next.h"
#include "vr_mesh.h"
#include "vr_briefing.h"   // B193 (docs\BRIEFING_VR.md)
#include "vr_landing.h"   // SKYO_LANDING_GUIDE (docs\LANDING_GUIDE.md)
#include "vr_wind.h"   // B218 SKYO_WIND: the WIND display
#include "vr_sports.h"    // B65 SKYO_SPORTS_MODEL (docs\SPORTS_MODEL.md)
#include "vr_options.h"   // B69 the PC OPTIONS menu and the settings file (docs\PC_OPTIONS.md)
#include "vr_ghost.h"   // B113 SKYO_GHOST (docs\SPEEDRUN.md "Ghost replays")
#include "vr_speedrun.h"   // B111 SKYO_SPEEDRUN / SKYO_LIVESPLIT (docs\SPEEDRUN.md)
#ifdef SKYO_RA_BUILD   // B166: RetroAchievements (src/ra); only with tools/pnr_patches/skyo_ra_game.patch and SKYO_RA_SOURCES set at build time
#include "ps2/memory.hpp"
#include "../ra/skyo_ra_game.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <atomic>
#include "vr_dash.h"
#include <mutex>
#include <map>
#include <set>
#include <chrono>

#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetModuleFileNameA(void *, char *, unsigned long);
#else
#include "vr_os.h"
#endif

// ---- Built-in defaults = the owner's "run 11" settings (2026-12-12), so this VR build runs correctly with no SKYO_* env vars set.
// Every variable that is NOT set in the environment gets the value below, before any other code reads it (priority-101 constructor, so it runs
// before the runtime's own static initialisers); a variable that IS set (even to 0) is left alone. SKYO_VR=0 = the flat game, and then nothing here is applied.
// SKYO_VR_DEFAULTS=0 = no built-in defaults at all (the old behaviour: every setting from the environment).
namespace {
struct DefEnv { const char *name, *value; };
const DefEnv kDefaults[] = {
    {"SKYO_VR", "1"}, {"SKYO_SKIP_INTRO", "2"}, {"SKYO_VR_HUD", "1"}, {"SKYO_VR_HUD_LAYOUT", "sphere"}, {"SKYO_VR_HUD_TARGET", "eyes"}, {"SKYO_VR_COCKPIT", "0"},
    {"SKYO_VR_SHOW_PLANE", "1"}, {"SKYO_VR_HIDE_PILOT", "1"}, {"SKYO_VR_SEAT_TABLE", "1"}, {"SKYO_VR_SEAT_Z", "1.4"}, {"SKYO_VR_SEAT_Y", "-0.35"}, {"SKYO_VR_GAME_NEAR", "0.1"}, {"SKYO_VR_PULLBACK", "1.0"}, {"SKYO_VR_FOG_FIX", "1"}, {"SKYO_VR_FOG_WATER", "1"}, {"SKYO_VR_WATER_LIGHT", "1"}, {"SKYO_VR_NO_FOG", "1"}, {"SKYO_VR_FOG_EDGE", "1"}, {"SKYO_VR_FOG_RADIAL", "1"}, {"SKYO_VR_FARLAND", "1"}, {"SKYO_VR_FARSEA", "1"}, {"SKYO_VR_FARLAND_TEX", "1"}, {"SKYO_VR_FARLAND_MAP", "1"}, {"SKYO_VR_FARLAND_LIGHT", "1"},
    {"SKYO_VR_STEER_ALLMODES", "1"}, {"SKYO_VR_STICK_CAM", "1"}, {"SKYO_VR_SCALE_LIVE", "1"}, {"SKYO_VR_SCALE", "1.25"}, {"SKYO_PAD_ANALOG", "1"},
    {"SKYO_TAP_FAST", "1"}, {"PS2_SCALE", "2"}, {"PS2_LOOK", "sharp"}, {"SKYO_FIELD_FIX", "1"}, {"PS2_VU_LIVE", "0"}, {"PS2_EE_LIVE", "0"},
    // main build (docs\MAIN_BUILD.md): the rest of what the owner-confirmed run 40 (tools\play_skyo_vr.ps1 -Build skyo_vf) set by hand
    {"SKYO_FAR", "max"}, {"SKYO_FAR_VU0", "0"}, {"SKYO_VR_SKY_BAND", "1"}, {"SKYO_VR_SKIP_GS3D", "1"}, {"SKYO_VR_FAROBJ", "1"}, {"SKYO_VR_FAROBJ_NIGHT", "1"},
    {"SKYO_RING_DIST", "8000"}, {"SKYO_MARKER_DIST", "8000"}, {"SKYO_ANIM_TRIGGER", "0"},
    // 2026-12-15: HOTAS input (Thrustmaster T.Flight Hotas X, hotas.ini in the game dir) on by default; SKYO_HOTAS=0 = off (read by the PNR host code at window start, after this constructor)
    {"SKYO_HOTAS", "1"},
};
// SKYO_FLAT=1 (docs\FLAT_MODE.md): the flat-screen build starts from the same table, then these entries replace the VR-only ones, so the game is seen through the ORIGINAL camera:
// no seat offsets, no pull-back, no hidden pilot or shown plane, no right-stick camera move, no live world size, no view lock, world scale 1 (metres per game unit), the game's near plane as VR sets it (SKYO_VR_GAME_NEAR 0.1).
// Far land, far objects, far distance, fog and the rest stay as in VR. A variable that is set in the environment still wins.
const DefEnv kFlatDefaults[] = {
    {"SKYO_VR_SHOW_PLANE", "0"}, {"SKYO_VR_HIDE_PILOT", "0"}, {"SKYO_VR_SEAT_TABLE", "0"}, {"SKYO_VR_SEAT_Z", "0"}, {"SKYO_VR_SEAT_Y", "0"}, {"SKYO_VR_PULLBACK", "0"},
    {"SKYO_VR_STICK_CAM", "0"}, {"SKYO_VR_SCALE_LIVE", "0"}, {"SKYO_VR_SCALE", "1"},
};
const DefEnv kFlatExtra[] = {   // settings that are not in kDefaults and are switched off in the flat build
    {"SKYO_VR_VIEW_LOCK", "0"}, {"SKYO_VR_DASH", "0"}, {"SKYO_VR_VSTICK", "0"}, {"SKYO_VR_HIDE_PARTS", "0"}, {"SKYO_VR_COCKPIT", "0"},
};
// The skyo_flat2 build only (compile-time flag SKYO_FLAT2_BUILD from tools\build_skyo_flat.sh), only with SKYO_FLAT=1: the HUD2 work and the new picture work are ON by default. SKYO_FLAT_HUD2=0 = none of the HUD ones,
// SKYO_FLAT_PIC=0 = none of the picture ones; a variable that is set (even to 0) always wins. Smooth motion is not part of it (out of scope for flat).
const DefEnv kFlat2HudDefaults[] = {{"SKYO_VR_HUD_CLIP", "1"}, {"SKYO_VR_HUD_MISSION", "1"}, {"SKYO_VR_HUD_PANEL_SCALE", "2"}};
const DefEnv kFlat3SmoothDefaults[] = {{"SKYO_VR_SMOOTH", "1"}, {"SKYO_VR_SMOOTH_OUTSIDE", "1"}, {"SKYO_VR_SMOOTH_ADAPT", "1"}};   // skyo_flat3 only (docs\SMOOTH_OUTSIDE.md); SKYO_FLAT_SMOOTH=0 = neither
const DefEnv kFlat2PicDefaults[] = {{"SKYO_VR_FLAT_KEEP_3D", "1"}, {"SKYO_VR_GAMMA_BLEND", "1"}, {"SKYO_VR_RAIN", "1"}, {"SKYO_VR_SEA", "1"}};
bool flat_env_on() {
    const char *v = std::getenv("SKYO_FLAT");
    return v && *v && !(v[0] == '0' && !v[1]);
}
const char *flat_value(const char *name) {
    for (const DefEnv &d : kFlatDefaults) if (!std::strcmp(d.name, name)) return d.value;
    return nullptr;
}
// The skyo_next test build only (docs\NEXT_BUILD.md; compile-time flag SKYO_NEXT_BUILD from tools\build_skyo_vr.sh): the new picture work and the smooth motion are ON by default. Every other build: none of these is set (all 0).
const DefEnv kNextDefaults[] = {{"SKYO_VR_SMOOTH", "1"}, {"SKYO_VR_FLAT_KEEP_3D", "1"}, {"SKYO_VR_GAMMA_BLEND", "1"}, {"SKYO_VR_RAIN", "1"}, {"SKYO_VR_SEA", "1"}};
// The skyo_next2 build only (docs\HUD_MISSION.md; compile-time flag SKYO_HUD2_BUILD): the HUD clip at the game's scissor, the mission / checkpoint / catch-all tiles, a 2x panel image.
const DefEnv kHud2Defaults[] = {{"SKYO_VR_HUD_CLIP", "1"}, {"SKYO_VR_HUD_MISSION", "1"}, {"SKYO_VR_HUD_PANEL_SCALE", "2"}};
const DefEnv kSea2Defaults[] = {{"SKYO_VR_SEA_FOAM_STYLE", "1"}, {"SKYO_VR_MINIMAP_OWNER", "1"}};   // SKYO_SEA2_BUILD only (docs\NEW_SEA.md, docs\MINIMAP_MARKER.md)
// The skyo_next3 build only (docs\HITCH.md; compile-time flag SKYO_HITCH_BUILD): the block timer, the log writer thread, the disc image in memory (runtime: ps2/blocklog.hpp, disc_ram.cpp).
const DefEnv kHitchDefaults[] = {{"SKYO_BLOCK_LOG", "1"}, {"SKYO_ASYNC_LOG", "1"}, {"SKYO_DISC_RAM", "1"}};
void put_env(const char *n, const char *v) {
#ifdef _WIN32
    _putenv_s(n, v);
#else
    setenv(n, v, 1);   // callers skip variables that have a value; a set but empty one gets the default, as on Windows
#endif
}
// SteamVR for this process only (the system's OpenXR runtime setting and the registry are never touched): if XR_RUNTIME_JSON is unset and the SteamVR
// runtime file exists, set it before the OpenXR loader starts. SKYO_VR_STEAMVR=0 = leave the runtime choice to the system.
bool steamvr_runtime_default(std::string &path) {
    const char *on = std::getenv("SKYO_VR_STEAMVR");
    if (on && on[0] == '0' && !on[1]) return false;
    const char *cur = std::getenv("XR_RUNTIME_JSON");
    if (cur && *cur) return false;
    const char *cand[] = {"C:\\Program Files (x86)\\Steam\\steamapps\\common\\SteamVR\\steamxr_win64.json"};
    for (const char *c : cand) if (std::FILE *f = std::fopen(c, "rb")) { std::fclose(f); path = c; return true; }
    return false;
}
// B69: the beta names (SKYO_BETA_BUILD 1 = skyo_beta, 2 = skyo_flat_beta) have the features the launchers used to switch on by name as built-in defaults: landing guide for any runway, open world, our own land (the ring file is searched
// next to farland.bin), sun shadows, full lightning, ceiling 30000 m with the air density hold, UFO look and glow, the Sports Model. Environment and the settings file (saves\skyo_settings.ini) override them.
const DefEnv kBetaDefaults[] = {
    {"SKYO_LANDING_GUIDE", "any"}, {"SKYO_OPEN_WORLD", "1"}, {"SKYO_VR_LAND_OWN", "1"}, {"SKYO_VR_SUN_SHADOWS", "1"}, {"SKYO_LIGHTNING", "full"},
    {"SKYO_FLIGHT_CEILING", "30000"}, {"SKYO_FLIGHT_DENSITY_HOLD", "1"}, {"SKYO_UFO_LOOK", "2"}, {"SKYO_UFO_GLOW", "1"}, {"SKYO_SPORTS_MODEL", "1"}, {"SKYO_VR_SEA_WASHCELL", "1"}, {"SKYO_SKIP_REPLAY_SAVE", "1"}, {"SKYO_QUIT_ITEM", "1"},
};
__attribute__((constructor(101))) void apply_default_env() {
#if SKYO_BETA_BUILD == 2
    if (!(std::getenv("SKYO_FLAT") && *std::getenv("SKYO_FLAT"))) put_env("SKYO_FLAT", "1");   // B69: the flat beta exe starts flat by itself (SKYO_FLAT=0 = no)
#endif
    const char *off = std::getenv("SKYO_VR_DEFAULTS");
    if (off && off[0] == '0' && off[1] == 0) return;
    const char *vr = std::getenv("SKYO_VR");
    if (vr && vr[0] == '0' && vr[1] == 0) return;   // the flat game: untouched
    // B69: SKYO_SETTINGS_FILE (default saves\skyo_settings.ini; none = off): SKYO_FLAT is read from the environment first (the launcher sets it), then [common], then [flat] or [vr].
    // B69: the settings file first, before every other reader (env > file > built-in): its values go into the environment, the lines below see them as set and say (file)
    skyo::opt::load_settings(skyo::landing::cfg::memcard_dir(), flat_env_on());
    std::string line = "[skyo-vr] effective settings (built-in main-build defaults = run 40; an env var overrides, SKYO_VR_DEFAULTS=0 = no defaults; (default) or (env) per setting):";
    const bool flat = flat_env_on();
    if (flat) line = "[skyo-flat] effective settings (built-in main-build defaults with the flat-build replacements; an env var overrides; (default) or (env) per setting):";
    if (SKYO_BETA_BUILD_ON) {
        for (const DefEnv &d : kBetaDefaults) {
            const char *cur = std::getenv(d.name);
            const bool set = cur && *cur;
            const char *dv = (!std::strcmp(d.name, "SKYO_LIGHTNING") && !flat_env_on()) ? "reduced" : d.value;   // VR: reduced (the launcher's old value), flat: full
            if (!set) put_env(d.name, dv);
            line += std::string(" ") + d.name + "=" + (set ? cur : dv) + (set ? skyo::opt::src_tag(d.name) : "(default beta)");
        }
        // small settings files in saves\ (beside the settings file / the memory card), not in the working directory (B68: a stray skyo_vr_viewlock.ini there turned the horizon lock on)
        std::string sd = skyo::opt::fd().path;
        if (sd.empty()) sd = skyo::landing::cfg::memcard_dir();
        const size_t sl = sd.find_last_of("\\/");
        sd = sl == std::string::npos ? std::string() : sd.substr(0, sl + 1);
        if (!sd.empty() && !flat_env_on()) {
            const struct { const char *name, *file; } fl[] = {{"SKYO_VR_VIEW_LOCK_FILE", "skyo_vr_viewlock.ini"}, {"SKYO_VR_HUD_LAYOUT_FILE", "skyo_vr_hud.ini"}, {"SKYO_VR_DASH_FILE", "skyo_vr_dash.ini"}};
            for (const auto &x : fl) if (!(std::getenv(x.name) && *std::getenv(x.name))) { put_env(x.name, (sd + x.file).c_str()); line += std::string(" ") + x.name + "=" + sd + x.file + "(default beta)"; }
        }
    }
    for (const DefEnv &d0 : kDefaults) {
        DefEnv d = d0;
        if (flat) if (const char *fv = flat_value(d.name)) d.value = fv;
        if (flat && SKYO_FLAT4_BUILD_ON && !std::strcmp(d.name, "SKYO_VR_STICK_CAM")) {   // skyo_flat4: the right-stick camera is ON in flat (SKYO_FLAT_STICK=0 = off, vr = the VR mapping)
            const char *fs = std::getenv("SKYO_FLAT_STICK");
            d.value = fs && (!std::strcmp(fs, "0") || !std::strcmp(fs, "off")) ? "0" : "1";
        }
        const char *cur = std::getenv(d.name);
        bool set = cur && *cur;
        // SKYO_VR_SEAT_Z / _Y are trims on top of the per-aircraft seat table: default 0 while the table is on; the old single seat (1.4 / -0.35) only with SKYO_VR_SEAT_TABLE=0
        const char *tb = std::getenv("SKYO_VR_SEAT_TABLE");
        const bool table_on = !(tb && tb[0] == '0' && !tb[1]);
        if (!set && table_on && (!std::strcmp(d.name, "SKYO_VR_SEAT_Z") || !std::strcmp(d.name, "SKYO_VR_SEAT_Y"))) { line += std::string(" ") + d.name + "=0(trim, table on)"; continue; }
        if (!set) put_env(d.name, d.value);
        line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default)");
    }
    // B265: in the VR build the smooth motion reaches the outside views by default (owner: better with it; flat has its own default below). SKYO_VR_SMOOTH_OUTSIDE=0 = off, Shift + F6 toggles.
    if (!flat && SKYO_BETA_BUILD == 1) {
        const char *cur = std::getenv("SKYO_VR_SMOOTH_OUTSIDE");
        const bool set = cur && *cur;
        if (!set) put_env("SKYO_VR_SMOOTH_OUTSIDE", "1");
        line += std::string(" SKYO_VR_SMOOTH_OUTSIDE=") + (set ? cur : "1") + (set ? skyo::opt::src_tag("SKYO_VR_SMOOTH_OUTSIDE") : "(default beta VR)");
    }
    if (SKYO_NEXT_BUILD_ON) for (const DefEnv &d : kNextDefaults) {
        const char *cur = std::getenv(d.name);
        const bool set = cur && *cur;
        if (!set) put_env(d.name, d.value);
        line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default next)");
    }
    if (SKYO_HUD2_BUILD_ON) for (const DefEnv &d : kHud2Defaults) {
        const char *cur = std::getenv(d.name);
        const bool set = cur && *cur;
        if (!set) put_env(d.name, d.value);
        line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default next2)");
    }
    if (SKYO_SEA2_BUILD_ON) for (const DefEnv &d : kSea2Defaults) {   // skyo_next7 / skyo_flat8: the calm shore foam and the minimap owner rule (0 = the old behaviour)
        const char *cur = std::getenv(d.name);
        const bool set = cur && *cur;
        if (!set) put_env(d.name, d.value);
        line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default sea2)");
    }
    // B176: VR too (skyo_beta): the queries pushed heavy scenes over one field of game time = true slow motion in the mine while looking to the side (docs/FLAT_MODE.md fault 23, build/b175)
    if (((flat && SKYO_FLAT6_BUILD_ON) || (!flat && SKYO_BETA_BUILD == 1)) && !(std::getenv("SKYO_FLAT_EE_HOLD") && *std::getenv("SKYO_FLAT_EE_HOLD"))) {   // skyo_flat6: the stick camera's terrain queries do not use the game's time (runtime system.cpp; 0 = they do)
        put_env("SKYO_FLAT_EE_HOLD", "1");
        line += flat ? " SKYO_FLAT_EE_HOLD=1(default flat6)" : " SKYO_FLAT_EE_HOLD=1(default VR B176)";
    }
    if (SKYO_HITCH_BUILD_ON) for (const DefEnv &d : kHitchDefaults) {
        const char *cur = std::getenv(d.name);
        const bool set = cur && *cur;
        if (!set) put_env(d.name, d.value);
        line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default next3)");
    }
    if (flat && SKYO_FLAT3_BUILD_ON) {
        auto sw3 = [](const char *n) { const char *v = std::getenv(n); return !(v && v[0] == '0' && !v[1]); };
        if (sw3("SKYO_FLAT_SMOOTH")) for (const DefEnv &d : kFlat3SmoothDefaults) {
            const char *cur = std::getenv(d.name);
            const bool set = cur && *cur;
            if (!set) put_env(d.name, d.value);
            line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default flat3)");
        }
    }
    if (flat && SKYO_FLAT2_BUILD_ON) {
        auto sw = [](const char *n) { const char *v = std::getenv(n); return !(v && v[0] == '0' && !v[1]); };
        if (sw("SKYO_FLAT_HUD2")) for (const DefEnv &d : kFlat2HudDefaults) {
            const char *cur = std::getenv(d.name);
            const bool set = cur && *cur;
            if (!set) put_env(d.name, d.value);
            line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default flat2)");
        }
        if (sw("SKYO_FLAT_PIC")) for (const DefEnv &d : kFlat2PicDefaults) {
            const char *cur = std::getenv(d.name);
            const bool set = cur && *cur;
            if (!set) put_env(d.name, d.value);
            line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default flat2)");
        }
    }
    if (flat) {
        for (const DefEnv &d : kFlatExtra) {
            const char *cur = std::getenv(d.name);
            const bool set = cur && *cur;
            if (!set) put_env(d.name, d.value);
            line += std::string(" ") + d.name + "=" + (set ? cur : d.value) + (set ? skyo::opt::src_tag(d.name) : "(default)");
        }
        line += skyo::opt::file_summary();
        skyo::opt::start_line("%s\n", line.c_str());   // no OpenXR in the flat build: XR_RUNTIME_JSON is left alone
        return;
    }
    std::string xr;
    if (steamvr_runtime_default(xr)) { put_env("XR_RUNTIME_JSON", xr.c_str()); line += " XR_RUNTIME_JSON=" + xr + "(default: SteamVR, this process only; SKYO_VR_STEAMVR=0 = system runtime)"; }
    else { const char *c = std::getenv("XR_RUNTIME_JSON"); line += std::string(" XR_RUNTIME_JSON=") + (c && *c ? c : "(unset: system runtime)") + (c && *c ? "(env)" : ""); }
    {   // not defaults, only shown: the farland file (searched next to the exe / project when unset) and the optional log files
        const char *ff = std::getenv("SKYO_VR_FARLAND_FILE");
        line += std::string(" SKYO_VR_FARLAND_FILE=") + (ff && *ff ? ff : "(search: <project>\\build\\farland\\farland.bin)") + (ff && *ff ? "(env)" : "(default)");
    }
    line += skyo::opt::file_summary();
    skyo::opt::start_line("%s\n", line.c_str());
}
}   // namespace

namespace skyovr {
Shared g;
FlatShared g_flat;

// The world size (metres per game unit): SKYO_VR_SCALE at the start (default 1.25 since the all-views build, 1.0 = the game's metres, docs\WORLD_SCALE.md);
// SKYO_VR_SCALE_LIVE (default on) lets the owner change it while L3 is held and the right stick is pushed up / down (skyo_vr_pad_filter, below).
std::atomic<float> g_world_scale{0.0f};
float world_scale() {
    float s = g_world_scale.load(std::memory_order_relaxed);
    if (s > 0.0f) return s;
    const char *v = std::getenv("SKYO_VR_SCALE");
    float f = v && *v ? static_cast<float>(std::atof(v)) : 1.25f;
    if (!(f > 0.0f)) f = 1.25f;
    float zero = 0.0f;
    g_world_scale.compare_exchange_strong(zero, f);
    return g_world_scale.load(std::memory_order_relaxed);
}

bool steer_enabled() {
    static const bool on = [] {
        const char *v = std::getenv("SKYO_VR_STEER");
        return !(v && v[0] == '0' && v[1] == 0);   // default ON when SKYO_VR is on
    }();
    return on;
}

float lead_total_ms() {
    static const float ms = [] {
        const char *v = std::getenv("SKYO_VR_LEAD_FIELDS");
        const float f = v && *v ? static_cast<float>(std::atof(v)) : 2.5f;
        return std::fmax(0.0f, f) * (1000.0f / 60.0f);
    }();
    return ms;
}

std::mutex g_test_m;
std::map<std::uint64_t, std::shared_ptr<const Mesh>> g_test_meshes;
std::vector<std::uint64_t> g_test_fields;
namespace {
struct Raw {
    std::vector<std::uint8_t> bytes;
    std::uint32_t count = 0;
    SkyoVrCamera cam{};
    bool has_cam = false;
    bool full = false;
};
std::mutex g_raw_m;
std::condition_variable g_raw_cv;
Raw g_raw;
std::thread g_builder, g_renderer;
std::atomic<bool> g_started{false};

// B77 (SKYO_FLAT_HOLD_SPLIT, default 1; 0 = as B76; docs\FOG.md "B77"): FAULT 38a. When one game frame needs more than a field of EE time, its draw list is cut by the vblank and reaches us as two fields:
// a HEAD (the world, no HUD) and a small TAIL (the HUD and the rest of the craft, almost no world). Drawn one by one they blink (HUD, craft). The records are self-contained (248 bytes each),
// so the two halves are joined into ONE mesh built from the head's records followed by the tail's (the order the game drew them in; the head's camera): one complete picture.
// Rule: only flight meshes (flight_known && flight, HUD list valid). HEAD = at least 500 world prims and no HUD panel prim. TAIL = HUD panel prims and at most a quarter of the head's world prims, at most 2 fields after a head.
// So a normal field (world + HUD), a pause / menu field (not flight), a climb with only sky (comes after a complete field, not after a head) and a field that only lacks its HUD for good (no tail ever follows) are never touched.
// Once a tail has been seen, the next heads (within 3 fields of the last tail) are not published alone but wait for their tail (at most one more field); anything else coming first publishes the head as it was.
struct SplitSt {
    std::vector<std::uint8_t> head_bytes;
    std::uint32_t head_count = 0, head_prims = 0;
    SkyoVrCamera head_cam{};
    bool head_has_cam = false, have_head = false, held = false, tail_seen = false;
    std::uint64_t head_field = 0, last_tail_field = 0, n_merged = 0, n_held = 0, n_flushed = 0, n_craft = 0;
    std::shared_ptr<Mesh> head_mesh;
    std::uint32_t last_full_prims = 0;   // B86: world prims of the last complete picture published (a joined pair, a field with a camera build and 500+ world prims)
    bool last_bg_ok = false;
    std::uint32_t last_bg = 0;           // B86: the clear colour of that picture
    std::uint64_t n_head_alone = 0, n_lone_tail = 0, n_pair_rule = 0, n_ratio = 0, n_log = 0, n_bg_fixed = 0;
};
// B86 (FAULT 43): SKYO_SPLIT_LOG=1 (default 0): one line per flight field (head / tail / neither, prims, has_bg, bg, nobuild, why); rate-limited (the first 200, every anomaly up to 3000 lines, then every 60th).
// SKYO_SPLIT_TAIL_RATIO=<r> (default 0.25 = B85: a tail has at most r x the head's world prims; 0 or 0.25 plus SKYO_SPLIT_PAIR=0 = B85 exactly).
// SKYO_SPLIT_PAIR (default 1; 0 = B85): a field that has HUD panel prims, follows a waiting head by 1 or 2 fields and had NO camera build of its own (Mesh::nobuild) is that head's tail whatever its size (at most SKYO_SPLIT_PAIR_MAX x the head's prims, default 1.0);
// and a lone tail (the same kind of field with no head: a head the game never sent) is not published (the eyes keep the picture before it) and a no-build flight field never carries its own clear colour to the eyes (the last complete picture's is used).
int split_log_level() { static const int lv = [] { const char *v = std::getenv("SKYO_SPLIT_LOG"); return v && v[0] >= '1' && v[0] <= '2' && !v[1] ? v[0] - '0' : 0; }(); return lv; }   // 2 = every field (test runs)
bool split_log_on() { return split_log_level() > 0; }
bool split_pair_on() { static const bool on = !flat_env_on() && !(std::getenv("SKYO_SPLIT_PAIR") && std::getenv("SKYO_SPLIT_PAIR")[0] == '0' && !std::getenv("SKYO_SPLIT_PAIR")[1]); return on; }
float split_tail_ratio() { static const float r = [] { const char *v = std::getenv("SKYO_SPLIT_TAIL_RATIO"); const float f = v && *v ? static_cast<float>(std::atof(v)) : 0.25f; return f > 0.0f ? f : 0.25f; }(); return r; }
float split_pair_max() { static const float r = [] { const char *v = std::getenv("SKYO_SPLIT_PAIR_MAX"); const float f = v && *v ? static_cast<float>(std::atof(v)) : 1.0f; return f > 0.0f ? f : 1.0f; }(); return r; }
void split_log_line(SplitSt &S, const Mesh &m, const char *kind, const char *why, bool anomaly) {
    if (!split_log_on()) return;
    ++S.n_log;
    if (!(split_log_level() == 2 || S.n_log <= 200 || (anomaly && S.n_log <= 3000) || S.n_log % 60 == 0)) return;
    std::fprintf(stderr, "[skyo-splitlog] field %llu: %s prims %u hud_draws %zu has_bg %d bg %u,%u,%u nobuild %d: %s\n", static_cast<unsigned long long>(m.field), kind, m.st.prims, m.panel.size(), m.has_bg ? 1 : 0,
                 m.bg_rgba & 255u, (m.bg_rgba >> 8) & 255u, (m.bg_rgba >> 16) & 255u, m.nobuild ? 1 : 0, why);
}
bool split_enabled() { static const bool on = !(std::getenv("SKYO_FLAT_HOLD_SPLIT") && std::getenv("SKYO_FLAT_HOLD_SPLIT")[0] == '0' && !std::getenv("SKYO_FLAT_HOLD_SPLIT")[1]); return on; }
// returns: mesh may be replaced by the joined one; flushed = a held head to publish BEFORE mesh; hold_this = do not publish mesh (it is a head waiting for its tail)
void split_step(SplitSt &S, Raw &r, std::shared_ptr<Mesh> &mesh, std::shared_ptr<Mesh> &flushed, bool &hold_this) {
    const bool fl = mesh->hud && mesh->flight_known && mesh->flight;
    int c = 0, pair_by = 0;   // 1 head, 2 tail; B86: pair_by 1 = by the size ratio (B85), 2 = by timing and content (no camera build of its own)
    if (fl) {
        const bool hud_has = !mesh->panel.empty();
        if (!hud_has && mesh->st.prims >= 500) c = 1;
        else if (hud_has && S.have_head && static_cast<double>(mesh->st.prims) <= static_cast<double>(split_tail_ratio()) * static_cast<double>(S.head_prims)) c = 2, pair_by = 1;
        else if (hud_has && S.have_head && split_pair_on() && mesh->nobuild && mesh->field > S.head_field && mesh->field - S.head_field <= 2 &&
                 static_cast<double>(mesh->st.prims) <= static_cast<double>(split_pair_max()) * static_cast<double>(S.head_prims)) c = 2, pair_by = 2;
    }
    if (S.have_head) {
        const bool near_ok = mesh->field >= S.head_field && mesh->field - S.head_field <= 2;
        if (c == 2 && near_ok) {
            std::vector<std::uint8_t> cat;
            cat.reserve(S.head_bytes.size() + r.bytes.size());
            cat.insert(cat.end(), S.head_bytes.begin(), S.head_bytes.end());
            cat.insert(cat.end(), r.bytes.begin(), r.bytes.end());
            auto m2 = std::make_shared<Mesh>();
            build_mesh(cat.data(), S.head_count + r.count, S.head_has_cam ? &S.head_cam : nullptr, world_scale(), *m2);
            if (!S.head_has_cam) m2->field = mesh->field;
            const std::uint32_t tail_prims = mesh->st.prims, tail_hud = static_cast<std::uint32_t>(mesh->panel.size());
            m2->field = mesh->field;   // the picture of the later field: the panel is re-recorded, and the field order stays
            S.tail_seen = true, S.last_tail_field = mesh->field, ++S.n_merged, S.n_craft += m2->ufo.valid ? 1 : 0;
            if (S.n_merged <= 12 || S.n_merged % 100 == 0)
                std::fprintf(stderr, "[skyo-split] joined field %llu (head %u world prims, no HUD) + field %llu (tail %u world prims, %u HUD draws) -> one mesh: %u world prims, %zu HUD draws, craft %s; %llu joined (%llu with our craft valid), %llu heads waited, %llu heads published alone so far (SKYO_FLAT_HOLD_SPLIT=0 = off); B86: %llu joined by ratio, %llu by the pair rule, %llu lone tails dropped, %llu no-build clear colours replaced\n",
                             static_cast<unsigned long long>(S.head_field), S.head_prims, static_cast<unsigned long long>(mesh->field), tail_prims, tail_hud, m2->st.prims, m2->panel.size(), m2->ufo.valid ? "valid" : "n/a",
                             static_cast<unsigned long long>(S.n_merged), static_cast<unsigned long long>(S.n_craft), static_cast<unsigned long long>(S.n_held), static_cast<unsigned long long>(S.n_flushed), static_cast<unsigned long long>(S.n_ratio + (pair_by == 1)), static_cast<unsigned long long>(S.n_pair_rule + (pair_by == 2)), static_cast<unsigned long long>(S.n_lone_tail), static_cast<unsigned long long>(S.n_bg_fixed));
            if (pair_by == 2) ++S.n_pair_rule; else ++S.n_ratio;
            { char w[200]; std::snprintf(w, sizeof w, "TAIL joined to the head of field %llu (%u prims) by the %s rule -> %u prims, clear colour of the head", static_cast<unsigned long long>(S.head_field), S.head_prims, pair_by == 2 ? "PAIR (no camera build, within 2 fields)" : "RATIO", m2->st.prims); split_log_line(S, *mesh, "tail", w, pair_by == 2); }
            S.last_full_prims = m2->st.prims, S.last_bg_ok = m2->has_bg, S.last_bg = m2->bg_rgba;
            mesh = m2;
            S.have_head = false, S.held = false, S.head_mesh.reset(), S.head_bytes.clear();
            return;
        }
        { char w[160]; std::snprintf(w, sizeof w, "the head of field %llu (%u prims) gets no tail: %s", static_cast<unsigned long long>(S.head_field), S.head_prims, near_ok ? "this field is not a tail (HUD missing, too big, or it had a camera build)" : "more than 2 fields later"); split_log_line(S, *mesh, "headlost", w, true); if (fl && S.head_mesh) ++S.n_head_alone; }
        if (S.held) { flushed = S.head_mesh; ++S.n_flushed; if (S.n_flushed <= 12 || S.n_flushed % 300 == 0) std::fprintf(stderr, "[skyo-split] head of field %llu waited for a tail that did not come (field %llu is %s): published alone (%llu so far)\n", static_cast<unsigned long long>(S.head_field), static_cast<unsigned long long>(mesh->field), fl ? "not a tail" : "not a flight field", static_cast<unsigned long long>(S.n_flushed)); }
        S.have_head = false, S.held = false, S.head_mesh.reset(), S.head_bytes.clear();
    }
    if (c == 1) {
        S.head_bytes = std::move(r.bytes), S.head_count = r.count, S.head_cam = r.cam, S.head_has_cam = r.has_cam;
        S.have_head = true, S.head_field = mesh->field, S.head_prims = mesh->st.prims, S.head_mesh = mesh;
        if (S.tail_seen && mesh->field >= S.last_tail_field && mesh->field - S.last_tail_field <= 3) { S.held = true, hold_this = true, ++S.n_held; }
        if (!mesh->nobuild && mesh->has_bg) S.last_bg_ok = true, S.last_bg = mesh->bg_rgba;
        split_log_line(S, *mesh, "head", S.held ? "head: 500+ world prims, no HUD; HELD for its tail" : "head: 500+ world prims, no HUD; published at once (no tail seen in the last 3 fields)", false);
        return;
    }
    if (!fl) return;   // (not a flight field: no log line)
    if (split_pair_on() && mesh->nobuild) {
        // B86: a flight field with no camera build of its own that was not joined. A SMALL one with HUD is a lone tail (its head never came): not published. Any other keeps the last complete picture's clear colour.
        const bool hud_has = !mesh->panel.empty();
        if (hud_has && S.last_full_prims > 0 && static_cast<std::uint64_t>(mesh->st.prims) * 5 <= static_cast<std::uint64_t>(S.last_full_prims) * 3) {
            hold_this = true, ++S.n_lone_tail;
            split_log_line(S, *mesh, "neither", "LONE TAIL (no camera build, HUD, under 60% of the last complete picture, no head waiting): NOT published (SKYO_SPLIT_PAIR=0 = published)", true);
        } else {
            const bool had = mesh->has_bg;
            if (S.last_bg_ok) mesh->has_bg = true, mesh->bg_rgba = S.last_bg; else mesh->has_bg = false;
            if (had && S.last_bg_ok && mesh->bg_rgba != S.last_bg) ++S.n_bg_fixed;
            split_log_line(S, *mesh, "neither", "no-build field, not a tail: published, clear colour of the last complete picture", false);
        }
        return;
    }
    if (!mesh->nobuild && mesh->st.prims >= 500) {
        S.last_full_prims = mesh->st.prims;
        if (mesh->has_bg) S.last_bg_ok = true, S.last_bg = mesh->bg_rgba;
    }
    split_log_line(S, *mesh, "neither", mesh->panel.empty() ? "no HUD, under 500 world prims" : "has HUD but no head waiting (a complete field, or a tail whose head is gone)", false);
}

// B79 (SKYO_OPT_LIVE, default 1; 0 = none of this): the live pause mesh. A pause mesh with a valid pause rule (vr_mesh.cpp) is built a second time from the same records as a FLIGHT picture (Mesh::live): the pause redraws the whole frozen scene every
// field (I75), so this is a new flight field made with the game's state of now and our settings of now, while the flight stays frozen. The camera is the pause's (frozen view matrix and projection, read at the vblank); the steering / view-lock words that are baked into that frozen view
// are those of the last flight camera build, so the head-tracked anchor stays the same as the held picture's. Built for the first field of each pause (a probe: the help lines) and for the fields from a change of a row (g_live_since) on.
struct LiveSt { SkyoVrCamera fl_cam{}; bool have = false, was_pause = false; std::uint64_t built = 0, rejected = 0; };
void live_pause_build(const Raw &r, Mesh &mesh) {
    static LiveSt L;
    if (mesh.flight_known && mesh.flight && r.has_cam && r.cam.valid && r.cam.steer_valid) { L.fl_cam = r.cam; L.have = true; }
    const bool pz = mesh.pause_valid && L.have && r.has_cam && r.cam.valid;
    if (!pz) { L.was_pause = false; return; }
    const std::uint64_t since = skyo::opt::g_live_since.load();
    const bool probe = !L.was_pause;
    L.was_pause = true;
    const bool window = since && mesh.field >= since && mesh.field <= since + 240;
    if (!probe && !window) return;
    SkyoVrCamera c2 = r.cam;
    c2.flight_valid = 1, c2.flight = 1, c2.built_valid = 0, c2.built = 1;
    c2.steer_valid = L.fl_cam.steer_valid, c2.steer_a = L.fl_cam.steer_a, c2.steer_b = L.fl_cam.steer_b, c2.clip_w = L.fl_cam.clip_w, c2.clip_h = L.fl_cam.clip_h, c2.t_write_ns = L.fl_cam.t_write_ns;
    std::memcpy(c2.view_pre, L.fl_cam.view_pre, sizeof c2.view_pre);
    c2.lock_on = L.fl_cam.lock_on, std::memcpy(c2.lock_R, L.fl_cam.lock_R, sizeof c2.lock_R);
    c2.eye_fwd_m = L.fl_cam.eye_fwd_m, c2.seat_fwd_m = L.fl_cam.seat_fwd_m, c2.eye_up_m = L.fl_cam.eye_up_m, c2.seat_up_m = L.fl_cam.seat_up_m;
    auto lm = std::make_shared<Mesh>();
    LiveBuild &lb = live_build();
    lb.on = true, lb.hud_cut = static_cast<int>(mesh.pause_hud_n);
    build_mesh(r.bytes.data(), r.count, &c2, world_scale(), *lm);
    lm->field = mesh.field;
    { std::uint64_t cs = 0; for (const Vertex &v : lm->verts) cs += (v.rgba & 255u) + ((v.rgba >> 8) & 255u) + ((v.rgba >> 16) & 255u); mesh.live_rgb_sum = cs / (lm->verts.empty() ? 1 : lm->verts.size()); }   // test log: mean vertex colour sum
    ++L.built;
    if (L.built <= 6 || L.built % 200 == 0)
        std::fprintf(stderr, "[skyo-live] live pause mesh %llu for pause field %llu (%s) [mean vertex rgb sum %llu]: %u world prims, %zu world draws, %zu HUD draws, built in %.1f ms (the pause mesh itself: %u PATH1 prims in its panel)\n", static_cast<unsigned long long>(L.built), static_cast<unsigned long long>(mesh.field),
                     probe ? "first field of the pause" : "after a change", static_cast<unsigned long long>(mesh.live_rgb_sum), lm->st.prims, lm->world.size(), lm->panel.size(), static_cast<double>(lm->built_ns) / 1e6, mesh.st.prims);
    mesh.live = std::move(lm);
}

// B86 (SKYO_PAUSE_EARLY_HUD, default 1; 0 = B85; VR only): the fields just before a pause starts (the game is paused but still counts as flight: no camera build in the field's interval) carry the pause UI among their 2D prims: B85 hid the central pop-up tile, but
// a yellow CONTINUE button still showed on another tile. In such a field, when the mesh before it showed no pop-up, the HUD / 2D parts (panel, banner, the tile statistics) are those of the previous mesh, one field late; the world, sky and the rest stay this field's.
// Not applied to a joined split frame, and only when the previous mesh has a HUD of its own (a head published alone has none: then this field's own stays).
// B133 (SKYO_PAUSE_EARLY_HUD_FLAT, default 1; 0 = B132): the same for the flat build (the pause UI's buttons / map pieces showed in the corner tiles and on the 4:3 box for one present before the pause screen: owner's "flicker of the map in the corners")
bool early_hud_flat_on() { static const bool on = !(std::getenv("SKYO_PAUSE_EARLY_HUD_FLAT") && std::getenv("SKYO_PAUSE_EARLY_HUD_FLAT")[0] == '0' && !std::getenv("SKYO_PAUSE_EARLY_HUD_FLAT")[1]); static bool logged = false; if (!logged && flat_env_on()) { logged = true; std::fprintf(stderr, "[skyo-pause] SKYO_PAUSE_EARLY_HUD_FLAT=%d (1 = the fields just before a pause keep the previous field's HUD in the flat build too; 0 = B132)\n", on ? 1 : 0); } return on; }
bool early_hud_on() { static const bool on = (!flat_env_on() || early_hud_flat_on()) && !(std::getenv("SKYO_PAUSE_EARLY_HUD") && std::getenv("SKYO_PAUSE_EARLY_HUD")[0] == '0' && !std::getenv("SKYO_PAUSE_EARLY_HUD")[1]); return on; }
bool early_hud_swap(Mesh &m, const Mesh &prev) {
    if (!m.nobuild || !m.flight || !m.hud || !prev.hud || !prev.flight || prev.panel.empty()) return false;
    if (popup_tile() && !prev.popup.empty() && prev.st.popup_prims > 0) return false;   // the mesh before showed a pop-up (a mission message, a trick score): that HUD stays as this field has it
    auto take = [&](const std::vector<Draw> &src, std::vector<Draw> &dst) {
        dst.clear();
        for (Draw d : src) {
            if (static_cast<std::size_t>(d.first) + d.count > prev.verts.size()) continue;
            const std::uint32_t nf = static_cast<std::uint32_t>(m.verts.size());
            m.verts.insert(m.verts.end(), prev.verts.begin() + d.first, prev.verts.begin() + d.first + d.count);
            d.first = nf;
            dst.push_back(d);
        }
    };
    take(prev.panel, m.panel);
    take(prev.banner, m.banner);
    take(prev.banner_wide, m.banner_wide);
    m.popup.clear(), std::memset(m.popup_rect, 0, sizeof m.popup_rect);
    m.owner_mask = prev.owner_mask, m.cp_seen = prev.cp_seen, m.trick_group = prev.trick_group;
    m.st.hud_prims = prev.st.hud_prims, m.st.hud_unsupported = prev.st.hud_unsupported, m.st.hud_zonly = prev.st.hud_zonly, m.st.hud_other_fb = prev.st.hud_other_fb, m.st.hud_never = prev.st.hud_never, m.st.hud_points = prev.st.hud_points;
    m.st.fullscreen_prims = prev.st.fullscreen_prims, m.st.popup_prims = 0, m.st.banner_prims = prev.st.banner_prims, m.st.owned_prims = prev.st.owned_prims, m.st.owner_split = prev.st.owner_split;
    m.st.clip_dropped = prev.st.clip_dropped, m.st.minimap_owned = prev.st.minimap_owned, m.st.clip_prims = prev.st.clip_prims;
    m.st.mission_prims = prev.st.mission_prims, m.st.checkpoint_prims = prev.st.checkpoint_prims, m.st.other_prims = prev.st.other_prims, m.st.trick_prims = prev.st.trick_prims;
    return true;
}

void builder_main() {
    skyo_diag::name_thread("skyo vr builder");  // B134
    std::vector<std::uint8_t> work;
    for (;;) {
        Raw r;
        {
            std::unique_lock<std::mutex> l(g_raw_m);
            g_raw_cv.wait(l, [] { return g_raw.full || g.stop.load(); });
            if (g.stop.load()) return;
            r.bytes.swap(g_raw.bytes);   // take the buffer; the producer re-allocates (or gets it back below)
            r.count = g_raw.count;
            r.cam = g_raw.cam;
            r.has_cam = g_raw.has_cam;
            g_raw.full = false;
        }
        // B327: never read more records than the buffer holds (this happened after a hand-back that replaced a waiting field, see below)
        if (static_cast<std::size_t>(r.count) * SKYO_VR_REC_BYTES > r.bytes.size()) {
            static unsigned n_short = 0;
            const std::uint32_t fit = static_cast<std::uint32_t>(r.bytes.size() / SKYO_VR_REC_BYTES);
            if (++n_short <= 12 || n_short % 500 == 0) std::fprintf(stderr, "[skyo-vr] RECORD COUNT %u is more than the %u records in the buffer: cut to that (%u times so far)\n", r.count, fit, n_short);
            r.count = fit;
        }
        // B86 TEST ONLY (SKYO_SPLIT_TEST_FRAC=<0..1>, never set by a launcher): makes the half-rate split frame of FAULT 43 offscreen: every second big flight field is dropped, the others are cut into a HEAD (the first FRAC of the records, camera build) and a TAIL (the rest,
        // with the HUD; no camera build; the next field number), as the game's vblank cut does at half rate.
        auto process = [&](Raw &r) {
        auto mesh = std::make_shared<Mesh>();
        build_mesh(r.bytes.data(), r.count, r.has_cam ? &r.cam : nullptr, world_scale(), *mesh);
        if (!r.has_cam) mesh->field = g.newest_field.load();
        if (skyo::opt::live_on()) live_pause_build(r, *mesh);   // B79
        if (!mesh->flight && r.has_cam)
            if (const auto bs = skyo::brief::find(mesh->field)) {
                skyo::brief::capture_plane(r.bytes.data(), r.count, &r.cam, world_scale(), *bs);   // B193: the textured plane of the 3D briefing
                skyo::brief::capture_parts(r.bytes.data(), r.count, &r.cam, world_scale(), *bs);   // B203: texture / blend of the textured and white parts of land and objects
            }
        g.feedback_dropped += mesh->st.feedback;
        g.build_ns_sum += mesh->built_ns;
        g.flat_sat_sum += mesh->st.flat_sat, g.flat_other_sum += mesh->st.flat_other, g.near_kept_sum += mesh->st.near_kept;
        ++g.meshes_built;
        if (!g_test_fields.empty()) {
            ps2::blk::Lock<std::mutex> tl(g_test_m, "g_test_m");
            for (std::uint64_t a : g_test_fields) if (mesh->field == a || mesh->field == a + 1) g_test_meshes[mesh->field] = mesh;
        }
        static SplitSt split_st;   // B77
        std::shared_ptr<Mesh> flushed;
        bool hold_this = false;
        const Mesh *const built_mesh = mesh.get();   // B86: a joined pair is a new mesh
        if (split_enabled()) split_step(split_st, r, mesh, flushed, hold_this);
        static std::shared_ptr<const Mesh> prev_pub;   // B86: the mesh published before this one
        if (flushed) {
            prev_pub = flushed;
            ps2::blk::Lock<std::mutex> l(g.m, "g.m");
            g.latest = std::move(flushed);
            g.latest_time = Clock::now();
        }
        if (!hold_this) {
            if (early_hud_on() && prev_pub && mesh.get() == built_mesh && early_hud_swap(*mesh, *prev_pub)) {
                static unsigned n_swap = 0;
                ++n_swap;
                if (n_swap <= 12 || n_swap % 100 == 0) std::fprintf(stderr, "[skyo-vr] PAUSE_EARLY_HUD: field %llu: no camera build and the mesh before it (field %llu) showed no pop-up: its HUD / 2D tiles are those of that mesh, one field late (%u HUD prims; %u times so far; SKYO_PAUSE_EARLY_HUD=0 = this field's own)\n",
                                                   static_cast<unsigned long long>(mesh->field), static_cast<unsigned long long>(prev_pub->field), mesh->st.hud_prims, n_swap);
            }
            prev_pub = mesh;
            ps2::blk::Lock<std::mutex> l(g.m, "g.m");
            g.latest = std::move(mesh);
            g.latest_time = Clock::now();
        }
        {   // give the allocation back so the producer's next copy needs no allocation
            ps2::blk::Lock<std::mutex> l(g_raw_m, "g_raw_m");
            // B327 (SKYO_RAW_HANDBACK_FIX, default 1; 0 = as before): when a NEW field already waits there, its records stay. Swapping them out gave the old records the new field's camera words and count
            static const bool fix = [] { const char *v = std::getenv("SKYO_RAW_HANDBACK_FIX"); const bool k = !(v && v[0] == '0' && !v[1]);
                std::fprintf(stderr, "[skyo-vr] hand-back repair %s (SKYO_RAW_HANDBACK_FIX; 0 = as before)\n", k ? "ON" : "off"); return k; }();
            // how often a new field was already waiting (each one is a fault avoided; with the switch off, a fault): at most one log line per second
            static unsigned long long n_waiting = 0, n_logged = 0;
            static Clock::time_point logged_at{};
            if (g_raw.full) ++n_waiting;
            if (n_waiting != n_logged && Clock::now() - logged_at >= std::chrono::seconds(1)) {
                std::fprintf(stderr, "[skyo-vr]   hand-back: a new field was already waiting %llu times since the last such line (%llu in all)\n", n_waiting - n_logged, n_waiting);
                n_logged = n_waiting;
                logged_at = Clock::now();
            }
            if ((!fix || !g_raw.full) && g_raw.bytes.capacity() < r.bytes.capacity()) g_raw.bytes.swap(r.bytes);
        }
        };
        static const float test_frac = [] { const char *v = std::getenv("SKYO_SPLIT_TEST_FRAC"); return v && *v ? static_cast<float>(std::atof(v)) : 0.0f; }();
        if (test_frac > 0.0f && test_frac < 1.0f && r.count >= 1000 && r.has_cam && r.cam.built_valid && r.cam.built) {
            static std::uint64_t k = 0;
            if (k++ & 1) continue;
            const std::size_t stride = r.bytes.size() / r.count, nh = static_cast<std::size_t>(static_cast<float>(r.count) * test_frac);
            Raw h, t;
            h.bytes.assign(r.bytes.begin(), r.bytes.begin() + nh * stride), h.count = static_cast<std::uint32_t>(nh), h.cam = r.cam, h.has_cam = true;
            t.bytes.assign(r.bytes.begin() + nh * stride, r.bytes.end()), t.count = r.count - static_cast<std::uint32_t>(nh), t.cam = r.cam, t.has_cam = true;
            t.cam.built = 0, t.cam.field = r.cam.field + 1;
            if (k <= 3) std::fprintf(stderr, "[skyo-split] TEST: SKYO_SPLIT_TEST_FRAC=%.2f: field %llu cut into a head of %zu and a tail of %u records (stride %zu bytes)\n", static_cast<double>(test_frac), static_cast<unsigned long long>(r.cam.field), nh, t.count, stride);
            process(h), process(t);
            continue;
        }
        process(r);
    }
}

}  // namespace
bool smooth_own_wanted() { return smooth::available() || skyo::plane::wanted(); }
namespace smooth {
bool exe_is_hfr() {
    char b[1024] = {};
    return GetModuleFileNameA(nullptr, b, sizeof b - 1) && std::strstr(b, "skyo_hfr");
}
}  // namespace smooth
namespace {
void smooth_push(const SkyoVrCamera *cam) {   // SKYO_VR_SMOOTH (docs\SMOOTH_MOTION.md): one camera pose per submitted field, with its arrival time
    smooth::PoseIn in;
    bool fin = true;
    for (int i = 0; i < 16; ++i) fin = fin && std::isfinite(cam->view_pre[i]);
    for (int i = 0; i < 3; ++i) fin = fin && std::isfinite(cam->far_eye[i]);
    in.ok = cam->valid && cam->steer_valid && cam->far_valid && cam->mode_valid && fin;
    in.mode = cam->mode;
    in.flight = !(hud_enabled() && cam->flight_valid && !cam->flight);
    in.lock_on = cam->lock_on != 0;
    in.eye_reused = cam->far_reused != 0;
    for (int i = 0; i < 3; ++i) in.eye[i] = cam->far_eye[i];
    in.scale = world_scale();
    in.seat_fwd = std::isfinite(cam->seat_fwd_m) ? cam->seat_fwd_m : 0.0f, in.seat_up = std::isfinite(cam->seat_up_m) ? cam->seat_up_m : 0.0f;
    std::memcpy(in.view_pre, cam->view_pre, sizeof in.view_pre), std::memcpy(in.lock_r, cam->lock_R, sizeof in.lock_r);
    if (cam->own_valid) in.own_ok = true, std::memcpy(in.own_pos, cam->own_pos, sizeof in.own_pos), std::memcpy(in.own_att, cam->own_att, sizeof in.own_att);
    static const smooth::Config cfg = smooth::config_from_env();
    const double ns = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count());
    smooth::history().push(cam->field, ns, in, cfg);
}

void renderer_thread() {
    skyo_diag::name_thread("skyo vr renderer");  // B134
    g.state = kStarting;
    renderer_main();
    if (g.state.load() != kFailed) g.state = kFailed;   // returned = not running any more
}
}  // namespace
}  // namespace skyovr


// ================================================================================================ slice step 2: steering (EE thread)
namespace skyovr {
namespace {
// EE RAM addresses (docs\SLICE_STEP2.md): the cave's two angle words live in padding between two library functions (no code or data uses them),
// the clip half width / height are the game's own .data floats, the rest are read only.
constexpr std::uint32_t kYawWord = 0x1F9CC8, kPitchWord = 0x1F9CCC, kClipW = 0x26C300, kClipH = 0x26C304;
constexpr std::uint32_t kMode = 0x283FC0, kFocal = 0x283484, kHs = 0x283488, kVs = 0x28348C, kZoom = 0x283490, kAircraft = 0x457210, kHudP = 0x375FA0;
constexpr float kDeg = 3.14159265358979f / 180.0f;

struct SteerRec {
    std::uint64_t frame = ~0ull;
    float a = 0, b = 0, w = 0, h = 0;
    std::uint32_t mode = 0, valid = 0;
    std::uint64_t t_ns = 0;
    float seatfwd = 0;   // B11: the part of the eye move along the view direction that is the per-aircraft SEAT (game metres); the dash / controls frame is the seated eye, so only fwd - seatfwd is taken out
    float up = 0, seatup = 0;   // B12 SKYO_VR_CTL_FIXED: the eye move along the camera up axis (game metres; + = up) in total / the seat part of it; the controls take out only up - seatup (the stick-right / hat trim o.h)
    float fwd = 0;   // slice step 4: the eye's move along the view direction made by the right stick in first person (game metres), written by the flight-loop camera build
    float lockR[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // B25: the view lock's rotation (plane camera frame -> locked base frame, OpenXR axes, row-major); identity when lock_on is 0
    std::uint32_t lock_on = 0;
    std::uint32_t built = 1;   // B85 (SKYO_PAUSE_EARLY_POPUP): 1 = the flight loop built the camera in this field's interval (1 also when not known: steering gate off)
};
SteerRec g_ring[8];
std::mutex g_ring_m;
std::FILE *g_steer_log = nullptr;   // also the "log is open" flag; the lines go through g_steer_out
ps2::alog::Out g_steer_out;       // SKYO_ASYNC_LOG: written by the runtime's log writer thread (the EE thread never waits for the disk); off: written at once as before
std::mutex g_steer_log_m;   // the EE thread (v lines) and the render thread (c lines) share the file: one fwrite per line
bool g_steer_log_tried = false;
float g_stock_w = 0, g_stock_h = 0;
bool g_steer_init = false;
// the last values written from a fresh head sample: kept (not reset to "no steering") when the head samples stop for a while, so that a stall of the
// XR thread leaves the camera where it was instead of snapping it back to the narrow stock view
struct Held { bool have = false; float a = 0, b = 0, w = 0, h = 0; } g_held;

std::int64_t host_ns() { return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count(); }

enum TestKind { kTestNone, kTestCalib, kTestFixed };
struct SteerTest { TestKind kind = kTestNone; float a = 0, b = 0; };
SteerTest steer_test() {
    static const SteerTest t = [] {
        SteerTest r;
        const char *v = std::getenv("SKYO_VR_STEER_TEST");   // calib:<a>,<b> (alternate fields steered / not) or fixed:<a>,<b>   (radians)
        if (v && !std::strncmp(v, "calib:", 6)) r.kind = kTestCalib, std::sscanf(v + 6, "%f,%f", &r.a, &r.b);
        else if (v && !std::strncmp(v, "fixed:", 6)) r.kind = kTestFixed, std::sscanf(v + 6, "%f,%f", &r.a, &r.b);
        return r;
    }();
    return t;
}
// SKYO_VR_STEER_ALLMODES (all-views build: default 1): head steering in the camera modes 0-3, only for the camera the flight loop builds (call at 0x100914; the
// cave around it hands the angles over, docs\ALL_VIEWS_BUILD.md). 0 = the old rule: the words are written at every vblank in camera mode 2 only, whoever builds the camera.
bool allmodes() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_STEER_ALLMODES"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// ---- B25 SKYO_VR_VIEW_LOCK (default 1; 0 = no feature, no controls, exactly as before B25; docs\VIEW_LOCK.md): first-person horizon lock and pitch lock.
// The state is the two wishes (g_vl_h, g_vl_p); the math is in vr_viewlock.h. At every flight-loop camera build (skyo_vr_eye_hook phase 1) the plane camera's un-steered view matrix gives the rotation R
// (plane camera frame -> locked base frame); the head direction (given in the locked frame by the vblank) is turned back into the plane camera frame to steer the game's camera, and R goes to the renderer in the ring record.
bool vl_enabled() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_VIEW_LOCK"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
std::atomic<bool> g_vl_h{false}, g_vl_p{false};
std::atomic<int> g_vl_mode{-1};   // the camera mode word at the last vblank (2 = first person)
bool g_vl_init = false;
std::string g_vl_file;
vl::State g_vl_state;
float g_req_fa[3] = {0, 0, -1};   // the head's forward direction in the (locked) anchor frame, OpenXR axes, from the last fresh head sample (vblank)
bool g_req_fa_valid = false;
float g_used_lockR[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // the last flight-loop build's lock rotation (OpenXR axes)
std::uint32_t g_used_lock_on = 0;
double g_vl_amt = 0;               // the larger eased lock amount (0..1) of the last build
std::uint64_t g_vl_last_build_frame = 0, g_vl_builds = 0;
std::FILE *g_vl_log = nullptr;
bool g_vl_log_tried = false;
void vl_save() {
    if (g_vl_file.empty()) return;
    if (std::FILE *f = std::fopen(g_vl_file.c_str(), "w")) {
        std::fprintf(f, "# Sky Odyssey VR view lock (first person), written when you change it. 1 = on.\nhorizon_lock = %d\npitch_lock = %d\n", g_vl_h.load() ? 1 : 0, g_vl_p.load() ? 1 : 0);
        std::fclose(f);
    }
}
void vl_init() {
    if (g_vl_init) return;
    g_vl_init = true;
    if (!vl_enabled()) { std::fprintf(stderr, "[skyo-vr] SKYO_VR_VIEW_LOCK=0: no horizon / pitch lock, no controls for it\n"); return; }
    const char *fp = std::getenv("SKYO_VR_VIEW_LOCK_FILE");
    g_vl_file = fp && *fp ? fp : "skyo_vr_viewlock.ini";
    bool h = false, p = false;
    const char *src = "default";
    if (std::FILE *f = std::fopen(g_vl_file.c_str(), "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            int v = 0;
            if (line[0] == '#') continue;
            if (std::sscanf(line, " horizon_lock = %d", &v) == 1) h = v != 0, src = "file";
            else if (std::sscanf(line, " pitch_lock = %d", &v) == 1) p = v != 0, src = "file";
        }
        std::fclose(f);
    }
    if (const char *e = std::getenv("SKYO_VR_HORIZON_LOCK")) if (*e) h = e[0] != '0', src = "env";
    if (const char *e = std::getenv("SKYO_VR_PITCH_LOCK")) if (*e) p = e[0] != '0', src = "env";
    g_vl_h = h, g_vl_p = p;
    std::fprintf(stderr, "[skyo-vr] view lock (first person only): horizon lock %s, pitch lock %s (from %s; settings file %s; SKYO_VR_VIEW_LOCK=0 turns the feature off). Gamepad: hold L3 + D-pad LEFT = horizon lock, L3 + D-pad RIGHT = pitch lock; HOTAS buttons mapped to horizon_lock / pitch_lock; keys F3 = horizon lock, F4 = pitch lock\n",
                 h ? "ON" : "off", p ? "ON" : "off", src, g_vl_file.c_str());
}
}  // namespace
}  // namespace skyovr

namespace skyovr {
namespace {
void open_steer_log() {
    if (g_steer_log_tried) return;
    g_steer_log_tried = true;
    if (const char *p = std::getenv("SKYO_VR_STEER_LOG")) {
        g_steer_log = std::fopen(p, "w");
        g_steer_out.adopt(g_steer_log, false, "steer.log");
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_STEER_LOG %s: %s\n", p, g_steer_log ? "writing" : "CANNOT OPEN");
        if (g_steer_log) std::fprintf(stderr, "[skyo-vr]   (log columns: v <frame> mode a b W H focal hs vs | heading pitch posx posz | alt (m, -(A+0x38)/32768) kmh (HUD struct P+0x610) of the player aircraft; c <field> = the camera record)\n");
    }
}
// one line per vblank: the words written and the player aircraft's state (heading A+0xa4, pitch A+0xa0, position A+0x30 / A+0x40)
void steer_log_v(std::uint64_t frame, std::int32_t mode, float a, float b, float W, float H, float d, float hs, float vs, const std::uint8_t *ram) {
    if (!g_steer_log) return;
    float hdg = 0, pit = 0;
    std::int64_t px = 0, pz = 0, py = 0;
    float kmh = 0;
    std::memcpy(&hdg, ram + kAircraft + 0xA4, 4);
    std::memcpy(&pit, ram + kAircraft + 0xA0, 4);
    std::memcpy(&px, ram + kAircraft + 0x30, 8);
    std::memcpy(&pz, ram + kAircraft + 0x40, 8);
    std::memcpy(&py, ram + kAircraft + 0x38, 8);
    std::memcpy(&kmh, ram + kHudP + 0x610, 4);
    char line[320];
    const int n = std::snprintf(line, sizeof line, "v %llu %d %.6f %.6f %.2f %.2f %.2f %.4f %.4f | %.4f %.4f %lld %lld | alt %.2f kmh %.1f\n", static_cast<unsigned long long>(frame), mode, a, b, W, H, d, hs, vs, hdg, pit,
                                static_cast<long long>(px), static_cast<long long>(pz), -static_cast<double>(py) / 32768.0, kmh);
    ps2::blk::Lock<std::mutex> l(g_steer_log_m, "g_steer_log_m");
    if (n > 0) g_steer_out.write(line, static_cast<std::size_t>(n));
}
}  // namespace
}  // namespace skyovr

// ================================================================================================ all views (docs\ALL_VIEWS_BUILD.md)
// 1. head steering only in the camera the flight loop builds (the cave at 0x1F9CD0, tools\pnr_patches\steer_cave, calls system calls 0xE0 / 0xE1 around the
//    jal 0x1B5718 of the flight loop, return address 0x100914): phase 0 copies the head angles into the steering cave's words, phase 1 zeroes them again;
//    every other caller of the camera build (title, hangar, briefing: 0x10DC24) therefore draws unsteered. A frozen screen (no build for a while, the
//    CONTINUE / RETRY / EXIT menu) still holds the last steered view matrix: it is replaced by the unsteered one (rig_finalize_prev).
// 2. right stick = camera offset (orbit / distance in modes 0, 1, 3; forward / back in mode 2), added to the eye of the camera record before 0x1B5718 copies it
//    to the culling record 0x57A820, with a ground clamp through the game's own terrain query.
// 3. L3 + right stick up / down = world size.
namespace skyovr {
namespace {
bool env_on(const char *name, bool def) {
    const char *v = std::getenv(name);
    if (!v || !*v) return def;
    return !(v[0] == '0' && v[1] == 0);
}
float env_f(const char *name, float def) {
    const char *v = std::getenv(name);
    return v && *v ? static_cast<float>(std::atof(v)) : def;
}
struct StickSeg { std::uint64_t from, to; float rx, ry; bool l3; };
struct RigCfg {
    bool fp_height = true, stick_cam = true, scale_live = true, l3_always = true, probe = false, inv_x = false, inv_y = false, orbit = false;   // orbit: SKYO_VR_STICK_ORBIT=1 = the old left / right = orbit
    float seat_y = 0.0f, seat_z = 0.0f;   // SKYO_VR_SEAT_Y / _Z (test, default 0): first-person eye (and target) moved up / forward along the aircraft's axes, game metres (docs\SHOW_PLANE.md)
    float height_rate = 1.5f, height_max = 15.0f, orbit_deg_s = 90.0f, dist_rate = 0.7f, dist_min = 0.1f, dist_max = 15.0f, fwd_rate = 0.5f, fwd_max = 2.5f, margin_m = 1.5f, hard_m = 0.3f, scale_rate = 0.18232f, dz = 0.2f, test_dy_m = 0.0f;
    std::vector<StickSeg> script;
};
const RigCfg &rig_cfg() {
    static const RigCfg c = [] {
        RigCfg r;
        r.stick_cam = env_on("SKYO_VR_STICK_CAM", true);
        r.fp_height = env_on("SKYO_VR_STICK_FP_HEIGHT", true);   // first person: stick left / right = eye up / down (owner 2026-12-12)
        std::fprintf(stderr, "[skyo-vr] right stick in first person: up / down = forward / back, left / right = %s (same limit as SKYO_VR_STICK_FWD_MAX)\n", r.fp_height ? "eye UP / DOWN along the aircraft (SKYO_VR_STICK_FP_HEIGHT=0 off)" : "nothing");
        r.scale_live = env_on("SKYO_VR_SCALE_LIVE", true);
        { const char *v = std::getenv("SKYO_VR_L3_SWALLOW"); r.l3_always = !(v && !std::strcmp(v, "stick")); }   // "stick": L3 is hidden from the game only while the stick sets the size
        r.probe = env_on("SKYO_VR_EYE_PROBE", false);
        r.inv_x = env_on("SKYO_VR_STICK_INVERT_X", false), r.inv_y = env_on("SKYO_VR_STICK_INVERT_Y", false);
        r.orbit = env_on("SKYO_VR_STICK_ORBIT", false);
        r.height_rate = env_f("SKYO_VR_STICK_HEIGHT_RATE", r.height_rate), r.height_max = env_f("SKYO_VR_STICK_HEIGHT_MAX", r.height_max);   // game metres per second / limit (x world size in the eyes)
        std::fprintf(stderr, "[skyo-vr] right stick (chase views 0, 1, 3): %s | up / down = distance | R3 click = view reset (not while L3 is held)%s\n",
                     r.orbit ? "left / right = ORBIT (SKYO_VR_STICK_ORBIT=1, the old behaviour)" : "left / right = camera HEIGHT: stick RIGHT = camera UP, left = down (SKYO_VR_STICK_INVERT_X=1 flips)", "");
        std::fprintf(stderr, "[skyo-vr]   height rate %.2f game m / s, limit +-%.2f game m (SKYO_VR_STICK_HEIGHT_RATE / _MAX; x the world size in the headset), ground clamp as before\n", r.height_rate, r.height_max);
        r.orbit_deg_s = env_f("SKYO_VR_STICK_ORBIT_DEG_S", r.orbit_deg_s);
        r.dist_rate = env_f("SKYO_VR_STICK_DIST_RATE", r.dist_rate);
        r.dist_min = env_f("SKYO_VR_STICK_DIST_MIN", r.dist_min), r.dist_max = env_f("SKYO_VR_STICK_DIST_MAX", r.dist_max);
        r.fwd_rate = env_f("SKYO_VR_STICK_FWD_RATE", r.fwd_rate), r.fwd_max = env_f("SKYO_VR_STICK_FWD_MAX", r.fwd_max);
        r.margin_m = env_f("SKYO_VR_EYE_MARGIN", r.margin_m), r.hard_m = env_f("SKYO_VR_EYE_HARD_MARGIN", r.hard_m);
        r.scale_rate = std::log(1.0f + env_f("SKYO_VR_SCALE_RATE", 0.2f));   // fraction per second
        r.dz = env_f("SKYO_VR_STICK_DEADZONE", r.dz);
        r.test_dy_m = env_f("SKYO_VR_EYE_TEST_DY", 0.0f);   // test only: moves the eye this many metres down (+) before the ground clamp
        r.seat_y = env_f("SKYO_VR_SEAT_Y", 0.0f), r.seat_z = env_f("SKYO_VR_SEAT_Z", 0.0f);
        if (r.seat_y != 0.0f || r.seat_z != 0.0f) std::fprintf(stderr, "[skyo-vr] first-person seat offset: %.2f m up, %.2f m forward along the aircraft (SKYO_VR_SEAT_Y / SKYO_VR_SEAT_Z)\n", r.seat_y, r.seat_z);
        // SKYO_VR_STICK_TEST="3400-3600:rx,ry[,l3];..." scripts the stick (-1..1, ry < 0 = up) and L3 for the fields in range (offline tests: the recorded pads have none)
        if (const char *t = std::getenv("SKYO_VR_STICK_TEST")) {
            const char *q = t;
            while (*q) {
                unsigned long long f = 0, e = 0;
                float x = 0, y = 0;
                int l3 = 0, used = 0;
                if (std::sscanf(q, "%llu-%llu:%f,%f,%d%n", &f, &e, &x, &y, &l3, &used) < 5) {
                    used = 0;
                    l3 = 0;
                    if (std::sscanf(q, "%llu-%llu:%f,%f%n", &f, &e, &x, &y, &used) < 4) break;
                }
                r.script.push_back({f, e, x, y, l3 != 0});
                q += used;
                while (*q == ';' || *q == ' ') ++q;
            }
            std::fprintf(stderr, "[skyo-vr] SKYO_VR_STICK_TEST: %zu scripted stick segments\n", r.script.size());
        }
        return r;
    }();
    return c;
}

// B125 (docs\\CAMERA_CONTROLS.md): the right stick in the outside views is the same in flat and VR.
//   SKYO_CAM_UNIFIED (default 1; 0 = every view as before B125). View 1 (locked to the plane): the stick alone = zoom (up / down) and camera height (left / right), no orbit, no L3. Views 0 and 3: the stick = orbit (left / right) and up / down round the
//   plane; L3 held: up / down = zoom, left / right = camera height. SKYO_CAM_VIEW2 / SKYO_CAM_VIEW3 (default 1 each; 0 = that view as before). First person is never touched. VR: L3 + stick no longer sets the world size / fog edge (PC OPTIONS has both).
//   SKYO_CAM_SAVE (default 1; 0 = nothing saved or restored): per aircraft (word 0x283F24) the offsets of views 0, 1, 3 and the last camera view, in skyo_camera.ini (SKYO_CAM_FILE overrides the path), written 1.5 s after the last change and when a flight ends.
bool cam_env(const char *n) { return env_on(n, true); }
bool cam_unified() {
    static const bool on = [] {
        const bool o = cam_env("SKYO_CAM_UNIFIED");
        std::fprintf(stderr, "[skyo-cam] SKYO_CAM_UNIFIED=%d: right stick in the outside views %s (SKYO_CAM_VIEW2=%d, SKYO_CAM_VIEW3=%d)\n", o ? 1 : 0,
                     o ? "= orbit in views 0 / 3, L3 + stick up / down = zoom, L3 + stick left / right = camera height; view 1 (locked): stick = zoom + height; no world-size / fog-edge L3 shortcut" : "as before B125",
                     cam_env("SKYO_CAM_VIEW2") ? 1 : 0, cam_env("SKYO_CAM_VIEW3") ? 1 : 0);
        return o;
    }();
    return on;
}
// B131 (B14): SKYO_CAM_INVERT_X / SKYO_CAM_INVERT_Y (default 0; PC OPTIONS rows INVERT ORBIT X / Y, which put the value into the environment): reverse the right-stick ORBIT of the chase views 0 and 3 (left / right = yaw round the aircraft, up / down = elevation). Read live. Zoom / height (L3, view 1) and first person are not touched.
bool cam_invert(const char *n) { const char *v = std::getenv(n); return v && (v[0] == '1' || v[0] == 'o' || v[0] == 'O'); }
void cam_invert_log() {
    static bool done = false;
    if (done) return;
    done = true;
    std::fprintf(stderr, "[skyo-cam] SKYO_CAM_INVERT_X=%d SKYO_CAM_INVERT_Y=%d (PC OPTIONS INVERT ORBIT X / Y; default 0 = off): invert the right stick's orbit (left / right, up / down) in the chase views 0 and 3 only\n", cam_invert("SKYO_CAM_INVERT_X") ? 1 : 0, cam_invert("SKYO_CAM_INVERT_Y") ? 1 : 0);
}
bool cam_save_on() {
    static const bool on = [] { const bool o = cam_env("SKYO_CAM_SAVE"); std::fprintf(stderr, "[skyo-cam] SKYO_CAM_SAVE=%d: per-aircraft camera view %s\n", o ? 1 : 0, o ? "saved to skyo_camera.ini and restored at flight start" : "not saved"); return o; }();
    return on;
}
// is the unified stick in use in this camera mode?
bool cam_uni_mode(int mode, const RigCfg &c) {
    static const bool v2 = cam_env("SKYO_CAM_VIEW2"), v3 = cam_env("SKYO_CAM_VIEW3");
    if (!cam_unified() || !c.stick_cam || flat::StickCfg::get().mode == 2) return false;   // SKYO_FLAT_STICK=vr asks for the old VR mapping
    return mode == 0 || (mode == 1 && v2) || (mode == 3 && v3);
}

// ---- state (all touched on the EE thread only, except the stick atomics: the pad filter also runs on the EE thread, so these are for the logs of other threads)
std::uint64_t g_frame = 0;                        // vblank counter at the last skyo_vr_vblank
float g_req_a = 0, g_req_b = 0;                   // the head angles the camera built after the last vblank gets (written by skyo_vr_vblank)
float g_used_a = 0, g_used_b = 0;                 // the angles the last flight-loop camera build used
float g_used_seatfwd = 0;                         // B11: seat part of g_used_fwd
float g_used_up = 0, g_used_seatup = 0;           // B12
float g_used_fwd = 0;                             // slice step 4: the forward move of the eye (first person) of the last flight-loop camera build, game metres
std::uint64_t g_build_cnt = 0, g_seen_cnt = 0;    // flight-loop camera builds (phase 1 calls), and the count at the previous vblank
bool g_have_steered = false;                      // the matrices below are what the last build left in RAM
float g_steered[16];                             // 0x57A600 after the last flight-loop build (as we left it, steered)
float g_unst[16], g_unst_t[16];                   // the same as the game's LookAt left them (unsteered: the cave words stay 0 in the all-views mode), for frozen screens
int g_frozen = 0;                                 // vblanks in a row without a flight-loop build while the steered view is still in RAM
int g_t_state = 0;                                // 0x579FC0 = transpose(0x57A600)?  0 unknown, 1 yes, -1 no
std::uint64_t g_restores = 0;
bool g_pb_last = false;                           // SKYO_VR_PULLBACK: the last flight-loop build's view matrix was moved back (a frozen screen gets the unmoved one back)
float g_stick_x = 0, g_stick_y = 0;               // dead-zoned right stick for the camera (y: + = down), 0 while L3 holds it for the world size
// skyo_flat4 flat mapping (flat::StickCfg): the stick after dead zone, curve and low-pass (g_fs_*: all of it, g_stick_x / _y / _d: routed by L3), the first-person look angles (game steering words a: + = look left, b: + = look down)
float g_fs_x = 0, g_fs_y = 0, g_stick_d = 0;
float g_u_x = 0, g_u_y = 0;   // B125: the shaped right stick (dead zone, curve, low-pass) for the unified outside views; y > 0 = down. g_u_l3: L3 held
bool g_u_l3 = false;
bool g_fs_l3 = false;
float g_look_a = 0, g_look_b = 0;
std::uint64_t g_look_frame = ~0ull, g_fs_resets = 0;
bool fmap_on() { return flat::StickCfg::get().mode == 1 && rig_cfg().stick_cam; }   // the flat mapping of the right stick is in use (skyo_flat4, SKYO_FLAT=1, SKYO_FLAT_STICK not 0 / vr, SKYO_VR_STICK_CAM not 0)
struct ModeOff { double yaw = 0, logk = 0, fwd = 0, h = 0, el = 0; };   // el: skyo_flat4 flat mapping, radians the camera is raised (+) / lowered round the aircraft, on top of the game's own angle   // h: metres the eye is raised (+ = up; chase views, not in orbit mode)   // per camera mode 0-3; yaw: + = the eye moves to the aircraft's right (rear camera), logk = ln(distance factor), fwd: metres (mode 2)
ModeOff g_off[4];
struct ThrMemo { bool ok = false; double hi = 0; std::uint64_t frame = 0; int mode = -1; };   // skyo_flat6: the elevation at which the stick camera's eye last touched the ground
ThrMemo g_thr;
std::uint64_t g_thr_hits = 0;
std::uint64_t g_last_build_frame = ~0ull;
// statistics for the per-second line
std::uint64_t g_offs_builds = 0, g_offs_clamped = 0, g_builds_total = 0, g_under = 0;
double g_min_clear_m = 1e9;
std::uint32_t g_last_mode = 0;

template <class T> T rd(const std::uint8_t *ram, std::uint32_t a) { T v; std::memcpy(&v, ram + a, sizeof v); return v; }
template <class T> void wr(std::uint8_t *ram, std::uint32_t a, T v) { std::memcpy(ram + a, &v, sizeof v); }
constexpr std::uint32_t kView = 0x57A600, kViewT = 0x579FC0, kRecord = 0x57A680, kAircraftPtr = 0x283E58;   // gp - 0x5718 (gp = 0x289570)
constexpr double kUnit = 32768.0;   // record units per metre
// ---- SKYO_VR_SEAT_TABLE (default 1; 0 = the single seat of SKYO_VR_SEAT_Z / _Y as before; docs\PILOT_SEAT.md): first-person seat and pilot node per aircraft, keyed by the aircraft index at
// 0x283F24 (= OBJJ slot). seat_z / seat_y in the aircraft frame as the old SEAT_Z / SEAT_Y (eye = (0, -1 - seat_y, seat_z), y down, z nose; model frame = aircraft frame, K = 0). Slots 8-10
// (autogyro, UFOs) are not in the table: the old single seat and the signature search for the pilot. Pilot node = pool entry = node index of the figure (64 prims, Shinden-Kai 37).
constexpr std::uint32_t kAircraftIdx = 0x283F24;
struct SeatRow { const char *name; float z, y; int node, node2; int prims = 0; };   // prims > 0: the pilot is found by its total primitive count instead of the 64-prim figure rule (B21: Autogyro, 149)   // node2: a second pilot node (Shinden-Kai: node 20 = head with goggles, 23 prims = 13 + 10; the face fills the view from the seat), else -1
// B21 seat table v2 (SKYO_VR_SEAT_V2, default 1; docs\COCKPIT_LAYOUT.md): Shinden-Kai from the head node 20 (3.42 / -0.16), F4U moved back to -1.63 / -0.03 (the panel wall 0.65 m ahead, not 0.29), Autogyro row 8 (-1.30 / 0.56, pilot node 10 = 149 prims).
// kSeatsOld (SKYO_VR_SEAT_V2=0) = the table as before B21: rows 0-7 only, aircraft 8 on the old single seat 1.4 / -0.35.
const SeatRow kSeats[9] = {{"Bf-109", -0.37f, -0.46f, 124, -1}, {"Swordfish", 0.05f, -0.48f, 89, -1}, {"Pulse jet", 1.41f, -0.37f, 133, -1}, {"Shinden", 3.19f, -0.14f, 18, -1},
                           {"Shinden-Kai", 3.42f, -0.16f, 19, 20}, {"Stealth", 5.69f, 0.68f, 15, -1}, {"Me-262", -0.96f, -0.15f, 0, -1}, {"F4U", -1.63f, -0.03f, 31, -1}, {"Autogyro", 0.55f, -0.42f, 1, -1}};   // B23: seat inside the grey bubble (node 1), see kHideParts
const SeatRow kSeatsOld[8] = {{"Bf-109", -0.37f, -0.46f, 124, -1}, {"Swordfish", 0.05f, -0.48f, 89, -1}, {"Pulse jet", 1.41f, -0.37f, 133, -1}, {"Shinden", 3.19f, -0.14f, 18, -1},
                              {"Shinden-Kai", 3.44f, -0.36f, 19, 20}, {"Stealth", 5.69f, 0.68f, 15, -1}, {"Me-262", -0.96f, -0.15f, 0, -1}, {"F4U", -1.33f, -0.03f, 31, -1}};
bool seat_v2_on() {
    static const bool on = [] {
        const bool o = env_on("SKYO_VR_SEAT_V2", true);
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_SEAT_V2=%d: %s\n", o ? 1 : 0, o ? "seat table v2: Shinden-Kai 3.42 / -0.16, F4U -1.63, Autogyro row 8 (0.55 / -0.42 inside the bubble, bubble hidden)" : "the old three seats (Shinden-Kai 3.44 / -0.36, F4U -1.33, Autogyro on the old single seat)");
        return o;
    }();
    return on;
}
bool seat_table_on() {
    static const bool on = [] {
        const bool o = env_on("SKYO_VR_SEAT_TABLE", true);
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_SEAT_TABLE=%d: %s\n", o ? 1 : 0, o ? "first-person seat and pilot node per aircraft (0x283F24), SKYO_VR_SEAT_Z / _Y are trims on top" : "one seat for all aircraft (SKYO_VR_SEAT_Z / _Y), pilot found by signature");
        return o;
    }();
    return on;
}
// the table row of the current aircraft, or null (table off, index outside 0-7); logs one line when the aircraft changes
const SeatRow *seat_row(const std::uint8_t *ram) {
    if (!seat_table_on()) return nullptr;
    static std::int32_t last = -12345;
    const std::int32_t i = rd<std::int32_t>(ram, kAircraftIdx);
    const bool v2 = seat_v2_on();
    const SeatRow *r = i >= 0 && i < (v2 ? 9 : 8) ? &(v2 ? kSeats : kSeatsOld)[i] : nullptr;
    if (i != last) {
        last = i;
        if (r) std::fprintf(stderr, "[skyo-vr] seat table: aircraft %d %s: pilot node %d%s, seat z %.2f y %.2f (aircraft frame, m; field %llu)\n", i, r->name, r->node, r->node2 >= 0 ? " + head node 20" : "", r->z, r->y, static_cast<unsigned long long>(g_frame));
        else std::fprintf(stderr, "[skyo-vr] seat table: aircraft %d is not in the table: the old single seat (SEAT_Z / SEAT_Y env) and the pilot signature search (field %llu)\n", i, static_cast<unsigned long long>(g_frame));
    }
    return r;
}

// B11 SKYO_VR_CTL_SEAT (default 1; 0 = the old frame: the dash panel and the virtual controls hang on the STOCK eye, i.e. 3.2 m behind the seat in the Shinden): they hang on the seated eye
bool ctl_seat_anchor() {
    static const bool on = [] {
        const bool o = env_on("SKYO_VR_CTL_SEAT", true);
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_CTL_SEAT=%d: dash panel and virtual controls %s\n", o ? 1 : 0, o ? "hang on the per-aircraft SEATED eye (the seat move is not taken out of their frame)" : "hang on the stock eye (old behaviour)");
        return o;
    }();
    return on;
}

// B12 SKYO_VR_CTL_FIXED (default 1; 0 = old): the dash panel and the virtual controls stay fixed in the cockpit (the seated eye) when the right stick / hat trim moves the eye UP or down (o.h); before only the forward trim was taken out
bool ctl_fixed_on() {
    static const bool on = [] {
        const bool o = env_on("SKYO_VR_CTL_FIXED", true);
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_CTL_FIXED=%d: dash panel and virtual controls %s\n", o ? 1 : 0, o ? "stay fixed in the cockpit (the camera trim up/down is taken out of their frame, as the forward trim)" : "move with the camera height trim (old behaviour)");
        return o;
    }();
    return on;
}

float dead(float v, float dz) {
    const float a = std::fabs(v);
    if (a <= dz) return 0.0f;
    const float o = std::fmin(1.0f, (a - dz) / (1.0f - dz));
    return v < 0 ? -o : o;
}

bool g_dbg_on = std::getenv("SKYO_FLAT_STICK_DBG") != nullptr;
void log_o_line(std::uint64_t frame, int mode, double yaw_deg, double k, double fwd, double moved_m, int clamped, int ground, double clear_m, int under, double side_m, double h, double el_deg = 0.0) {
    open_steer_log();
    if (!g_steer_log) return;
    char line[290];
    int n = std::snprintf(line, sizeof line, "o %llu %d yaw %.2f k %.3f fwd %.3f moved %.3f clamped %d ground %d clear %.3f under %d side %.3f h %.3f", static_cast<unsigned long long>(frame), mode, yaw_deg, k, fwd, moved_m,
                          clamped, ground, clear_m, under, side_m, h);
    if (fmap_on() && n > 0 && n < 250) n += std::snprintf(line + n, sizeof line - static_cast<std::size_t>(n), " el %.2f", el_deg);
    if (n > 0 && n < 288) line[n++] = '\n';
    ps2::blk::Lock<std::mutex> l(g_steer_log_m, "g_steer_log_m");
    if (n > 0) g_steer_out.write(line, static_cast<std::size_t>(n));
}

// skyo_flat4b (docs\FLAT_MODE.md, "Stick camera and the ground"): the game's terrain functions find the surface that is near the point they are given. Asked from a point
// 40 m under a runway on a plateau, 0x168490 / 0x169090 gave the sea at y = 0 instead of the runway (fault 21): the eye was "clamped" 40 m under the runway. So the surface is
// searched from above: from y0 (the aircraft's / the game's height, above the ground) in steps of 2 m until a point is below the terrain; if y0 is already below (a hill), up
// until it is clear, and the last point below is used. SKYO_FLAT_STICK_GROUND=0: the old single query at the eye.
bool stick_ground_on() {
    static const bool on = [] {
        const char *v = std::getenv("SKYO_FLAT_STICK_GROUND");
        const bool o = v && *v ? !(v[0] == '0' && !v[1]) : (fmap_on() || (cam_unified() && rig_cfg().stick_cam));
        std::fprintf(stderr, "[skyo-flat] SKYO_FLAT_STICK_GROUND=%d: stick camera %s\n", o ? 1 : 0, o ? "finds the ground from above, stops the elevation winding up under it and aims at the aircraft from the clamped eye" : "old ground query at the eye");
        return o;
    }();
    return on;
}
bool stick_sea_on() {
    static const bool on = [] {
        const char *v = std::getenv("SKYO_FLAT_STICK_SEA");
        const bool o = v && *v ? !(v[0] == '0' && !v[1]) : (fmap_on() || (cam_unified() && rig_cfg().stick_cam));
        std::fprintf(stderr, "[skyo-flat] SKYO_FLAT_STICK_SEA=%d: stick camera eye %s\n", o ? 1 : 0, o ? "stays 1.5 m above the new sea's plane (not lower than the aircraft)" : "no sea clamp");
        return o;
    }();
    return on;
}
// skyo_flat6 (docs\FLAT_MODE.md fault 23): the game's terrain functions run on the emulated EE, so every query costs game time. SKYO_FLAT_GROUND_FAST (default ON in the skyo_flat6 build, 0 = the
// old search of skyo_flat4b / 5) searches the same 2 m grid with far fewer queries: the points below y0 + j * 2 m (j = -40 .. 40) are "below the terrain" from one j on (a height field),
// so the first such j is found by bisection (open sea: one query says there is nothing within 80 m below), starting from where the ground was a moment ago at a nearby point
// (two queries when the guess is right). The result is the same grid point, so the same surface height, as the old linear search. SKYO_FLAT_GROUND_CHECK=1 (test only) runs the old search too and counts differences.
bool ground_fast_on() {
    static const bool on = [] {
        const char *v = std::getenv("SKYO_FLAT_GROUND_FAST");
        const bool o = v && *v ? !(v[0] == '0' && !v[1]) : (SKYO_FLAT6_BUILD_ON || SKYO_BETA_BUILD == 1);   // B176: VR (skyo_beta) too
        std::fprintf(stderr, "[skyo-flat] SKYO_FLAT_GROUND_FAST=%d: stick camera ground search %s\n", o ? 1 : 0, o ? "reuses the last height nearby and bisects (few terrain queries)" : "steps 2 m at a time (old)");
        return o;
    }();
    return on;
}
bool ground_check_on() { static const bool on = std::getenv("SKYO_FLAT_GROUND_CHECK") != nullptr; return on; }
bool ground_log_on() { static const bool on = std::getenv("SKYO_FLAT_GROUND_LOG") != nullptr; return on; }
std::uint64_t g_tq = 0, g_tq_searches = 0, g_gc_n = 0, g_gc_bad = 0, g_gc_old_q = 0, g_gc_new_q = 0;
struct GndMemo { std::int64_t x = 0, z = 0, g = 0; std::uint64_t frame = 0; bool ok = false; };
GndMemo g_gm[8];
unsigned g_gm_next = 0;
int tq(SkyoTerrainFn terrain, void *ctx, int op, std::int64_t x, std::int64_t y, std::int64_t z, std::int64_t *out) { ++g_tq; return terrain(ctx, op, x, y, z, out); }
bool ground_find_old(SkyoTerrainFn terrain0, void *ctx, std::int64_t x, std::int64_t z, std::int64_t y0, double margin_m, std::int64_t *g) {
    auto terrain = [&](void *c, int op, std::int64_t xx, std::int64_t yy, std::int64_t zz, std::int64_t *o) { return tq(terrain0, c, op, xx, yy, zz, o); };
    const std::int64_t step = static_cast<std::int64_t>(2.0 * kUnit), mg = static_cast<std::int64_t>(margin_m * kUnit);
    std::int64_t dummy = 0, y = y0;
    if (terrain(ctx, 0, x, y + mg, z, &dummy)) {
        std::int64_t last = y;
        int i = 0;
        for (; i < 40; ++i) {
            y -= step;
            if (!terrain(ctx, 0, x, y + mg, z, &dummy)) break;
            last = y;
        }
        if (i >= 40) return false;
        y = last;
        if (!terrain(ctx, 0, x, y + mg, z, &dummy)) return false;
    } else {
        int i = 0;
        for (; i < 40; ++i) {
            y += step;
            if (terrain(ctx, 0, x, y + mg, z, &dummy)) break;
        }
        if (i >= 40) return false;
    }
    return terrain(ctx, 1, x, y, z, g) != 0;
}
bool ground_find_fast(SkyoTerrainFn terrain, void *ctx, std::int64_t x, std::int64_t z, std::int64_t y0, double margin_m, std::int64_t *g) {
    const std::int64_t step = static_cast<std::int64_t>(2.0 * kUnit), mg = static_cast<std::int64_t>(margin_m * kUnit);
    int last = 99;   // the j of the last query (its state is what the surface height query reads)
    auto below = [&](int j) { std::int64_t d = 0; last = j; return tq(terrain, ctx, 0, x, y0 + j * step + mg, z, &d) != 0; };
    int a = -41, b = 41;   // a: the largest j known not below, b: the smallest j known below (outside -40 .. 40 = not known yet)
    // a guess from a nearby result of the last few fields: the first j whose point is below
    const GndMemo *best = nullptr;
    double bd = 30.0 * kUnit * 30.0 * kUnit;
    for (const GndMemo &m : g_gm) {
        if (!m.ok || g_frame - m.frame > 8) continue;
        const double dx = static_cast<double>(m.x - x), dz = static_cast<double>(m.z - z), d2 = dx * dx + dz * dz;
        if (d2 < bd) bd = d2, best = &m;
    }
    if (best) {
        const double jd = std::ceil((static_cast<double>(best->g - mg - y0)) / static_cast<double>(step));
        const int jp = static_cast<int>(std::fmax(-39.0, std::fmin(40.0, jd)));
        if (jp - 1 >= -40) {
            if (below(jp - 1)) b = jp - 1;
            else {
                a = jp - 1;
                if (below(jp)) b = jp; else a = jp;
            }
        } else if (below(jp)) b = jp;
        else a = jp;
    } else if (below(0)) b = 0;
    else a = 0;
    if (b > 40 && !below(40)) return false;   // nothing within 80 m below (the open sea): the old search stepped 40 times to find that out
    if (b > 40) b = 40;
    if (a < -40) { if (below(-40)) return false; a = -40; }   // below the terrain 80 m up: the old search gave up too
    while (b - a > 1) {
        const int m = a + (b - a) / 2;
        if (below(m)) b = m; else a = m;
    }
    if (last != b) below(b);   // the surface height query reads the state the last query left
    const std::int64_t y = y0 + b * step;
    ++g_tq_searches;
    if (tq(terrain, ctx, 1, x, y, z, g) == 0) return false;
    GndMemo &m = g_gm[g_gm_next++ & 7u];
    m.x = x, m.z = z, m.g = *g, m.frame = g_frame, m.ok = true;
    return true;
}
bool ground_find(SkyoTerrainFn terrain, void *ctx, std::int64_t x, std::int64_t z, std::int64_t y0, double margin_m, std::int64_t *g) {
    if (!ground_fast_on()) return ground_find_old(terrain, ctx, x, z, y0, margin_m, g);
    if (!ground_check_on()) return ground_find_fast(terrain, ctx, x, z, y0, margin_m, g);
    const std::uint64_t q0 = g_tq;
    std::int64_t g1 = 0, g2 = 0;
    const bool f1 = ground_find_fast(terrain, ctx, x, z, y0, margin_m, &g1);
    const std::uint64_t q1 = g_tq;
    const bool f2 = ground_find_old(terrain, ctx, x, z, y0, margin_m, &g2);
    g_gc_new_q += q1 - q0, g_gc_old_q += g_tq - q1, ++g_gc_n;
    if (f1 != f2 || (f1 && g1 != g2)) {
        if (++g_gc_bad <= 20) std::fprintf(stderr, "[skyo-gnd] MISMATCH f %llu x %lld z %lld y0 %lld: fast %d %lld old %d %lld\n", static_cast<unsigned long long>(g_frame), static_cast<long long>(x), static_cast<long long>(z), static_cast<long long>(y0), f1, static_cast<long long>(g1), f2, static_cast<long long>(g2));
    }
    *g = g2;
    return f2;
}

// ---- B125 SKYO_CAM_SAVE: per aircraft the offsets of the outside views and the last camera view (docs\\CAMERA_CONTROLS.md)
struct CamRec { bool valid = false; int mode = -1; ModeOff off[4]; };
CamRec g_cam_tab[16];
int g_cam_ac = -1;
bool g_cam_loaded = false, g_cam_dirty = false;
std::uint64_t g_cam_dirty_frame = 0;
std::string g_cam_path;
const std::string &cam_path() {
    if (g_cam_path.empty()) {
        const char *e = std::getenv("SKYO_CAM_FILE");
        if (e && *e) g_cam_path = e;
        else {
            std::string sd = skyo::opt::fd().path;
            if (sd.empty()) sd = skyo::landing::cfg::memcard_dir();
            const size_t sl = sd.find_last_of("\\/");
            g_cam_path = (sl == std::string::npos ? std::string() : sd.substr(0, sl + 1)) + "skyo_camera.ini";
        }
    }
    return g_cam_path;
}
void cam_load() {
    if (g_cam_loaded) return;
    g_cam_loaded = true;
    int n = 0, ac = -1;
    if (std::FILE *f = std::fopen(cam_path().c_str(), "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, f)) {
            int a = 0, m = 0;
            double v = 0;
            char key[32];
            if (line[0] == '#' || line[0] == ';') continue;
            if (std::sscanf(line, " [aircraft%d]", &a) == 1) { ac = a >= 0 && a < 16 ? a : -1; if (ac >= 0) { g_cam_tab[ac].valid = true; ++n; } continue; }
            if (ac < 0) continue;
            CamRec &r = g_cam_tab[ac];
            if (std::sscanf(line, " mode = %d", &m) == 1) { r.mode = (m >= 0 && m <= 3) ? m : -1; continue; }
            if (std::sscanf(line, " m%d_%31[a-z] = %lf", &m, key, &v) == 3 && m >= 0 && m <= 3 && m != 2 && std::isfinite(v)) {
                ModeOff &o = r.off[m];
                if (!std::strcmp(key, "yaw")) o.yaw = std::fmax(-3.15, std::fmin(3.15, v));
                else if (!std::strcmp(key, "el")) o.el = std::fmax(-1.6, std::fmin(1.6, v));
                else if (!std::strcmp(key, "logk")) o.logk = std::fmax(std::log(0.1), std::fmin(std::log(15.0), v));
                else if (!std::strcmp(key, "h")) o.h = std::fmax(-30.0, std::fmin(30.0, v));
            }
        }
        std::fclose(f);
    }
    std::fprintf(stderr, "[skyo-cam] %s: %d aircraft sections read\n", cam_path().c_str(), n);
}
void cam_flush(const char *why) {
    if (!g_cam_dirty) return;
    g_cam_dirty = false;
    if (std::FILE *f = std::fopen(cam_path().c_str(), "w")) {
        std::fprintf(f, "# Sky Odyssey camera view per aircraft (flat and VR share it), written by the game (SKYO_CAM_SAVE=0 turns it off). yaw / el in radians, logk = ln(distance factor), h = camera height in game metres.\n");
        for (int a = 0; a < 16; ++a) {
            const CamRec &r = g_cam_tab[a];
            if (!r.valid) continue;
            std::fprintf(f, "\n[aircraft%d]\nmode = %d\n", a, r.mode);
            for (int m : {0, 1, 3}) std::fprintf(f, "m%d_yaw = %.5f\nm%d_el = %.5f\nm%d_logk = %.5f\nm%d_h = %.4f\n", m, r.off[m].yaw, m, r.off[m].el, m, r.off[m].logk, m, r.off[m].h);
        }
        std::fclose(f);
        const CamRec &c = g_cam_tab[g_cam_ac >= 0 ? g_cam_ac : 0];
        std::fprintf(stderr, "[skyo-cam] saved %s (%s): aircraft %d mode %d | view0 yaw %.1f el %.1f x%.2f h %.1f | view1 x%.2f h %.1f | view3 yaw %.1f el %.1f x%.2f h %.1f\n", cam_path().c_str(), why, g_cam_ac, c.mode,
                     c.off[0].yaw * 57.29578, c.off[0].el * 57.29578, std::exp(c.off[0].logk), c.off[0].h, std::exp(c.off[1].logk), c.off[1].h, c.off[3].yaw * 57.29578, c.off[3].el * 57.29578, std::exp(c.off[3].logk), c.off[3].h);
    } else std::fprintf(stderr, "[skyo-cam] could not write %s\n", cam_path().c_str());
}
void cam_vblank(std::uint64_t frame) {   // every vblank: the debounced write (a flight that ends, a pause: no camera build comes to do it)
    if (g_cam_dirty && frame - g_cam_dirty_frame >= 90) cam_flush("1.5 s after the last change");
}
// at every flight-loop camera build of the outside modes, before the stick is applied. true = the camera mode word was just written: skip this build (the record belongs to the old view).
bool cam_flight_tick(std::uint8_t *ram, std::int32_t mode) {
    if (!cam_save_on()) return false;
    cam_load();
    const std::int32_t ac = rd<std::int32_t>(ram, kAircraftIdx);
    if (ac < 0 || ac >= 16) return false;
    const bool gap = g_last_build_frame == ~0ull || g_frame - g_last_build_frame > 30;   // the flight loop did not build for half a second: a new flight (retry, next mission) or a pause that ended
    bool start = false;
    if (ac != g_cam_ac) {
        if (g_cam_ac >= 0) { cam_flush("aircraft changed"); }
        g_cam_ac = ac, start = true;
        for (int m = 0; m < 4; ++m) g_off[m] = g_cam_tab[ac].valid ? g_cam_tab[ac].off[m] : ModeOff{};
        std::fprintf(stderr, "[skyo-cam] aircraft %d: %s\n", ac, g_cam_tab[ac].valid ? "view restored from the file (offsets of the outside views)" : "no saved view yet");
    } else if (gap) { cam_flush("flight start"); start = true; }
    CamRec &r = g_cam_tab[ac];
    if (start && r.valid && r.mode >= 0 && r.mode <= 3 && r.mode != mode) {
        wr<std::int32_t>(ram, kMode, r.mode);
        std::fprintf(stderr, "[skyo-cam] flight start (field %llu, aircraft %d): camera view %d -> %d (the last one used with this aircraft; the game's own was %d)\n", static_cast<unsigned long long>(g_frame), ac, r.mode, r.mode, mode);
        return true;
    }
    bool ch = !r.valid || r.mode != mode;
    for (int m : {0, 1, 3}) ch = ch || r.off[m].yaw != g_off[m].yaw || r.off[m].el != g_off[m].el || r.off[m].logk != g_off[m].logk || r.off[m].h != g_off[m].h;
    if (ch) {
        r.valid = true, r.mode = mode;
        for (int m : {0, 1, 3}) r.off[m] = g_off[m];
        g_cam_dirty = true, g_cam_dirty_frame = g_frame;
    }
    return false;
}

// phase 0: add the stick offset of the current camera mode to the eye of the camera record (before 0x1B5718 copies it to 0x57A820, which culling and drawing read)
void rig_offset_eye(std::uint8_t *ram, std::uint32_t record, SkyoTerrainFn terrain, void *ctx) {
    const RigCfg &c = rig_cfg();
    ++g_builds_total;
    const std::uint64_t tq0 = g_tq, ts0 = g_tq_searches;
    if (record != kRecord) return;   // a scripted camera record: untouched
    const std::int32_t mode = rd<std::int32_t>(ram, kMode);
    if (mode < 0 || mode > 3) return;
    g_last_mode = static_cast<std::uint32_t>(mode);
    if (cam_flight_tick(ram, mode)) { g_last_build_frame = g_frame; return; }   // B125 SKYO_CAM_SAVE
    {   // SKYO_FLAT_STICK_STATE=1 (test only): the aircraft's position at each camera build, to compare flight with and without the stick
        static const bool st = std::getenv("SKYO_FLAT_STICK_STATE") != nullptr;
        if (st) {
            std::uint32_t a0 = rd<std::uint32_t>(ram, kAircraftPtr);
            if (a0 < 0x100000 || a0 > 0x1FF0000) a0 = kAircraft;
            std::fprintf(stderr, "[skyo-state] f %llu %lld %lld %lld\n", static_cast<unsigned long long>(g_frame), static_cast<long long>(rd<std::int64_t>(ram, a0 + 0x30)), static_cast<long long>(rd<std::int64_t>(ram, a0 + 0x38)), static_cast<long long>(rd<std::int64_t>(ram, a0 + 0x40)));
        }
    }
    double dt = g_last_build_frame == ~0ull ? 0.0 : std::fmin(0.1, static_cast<double>(g_frame - g_last_build_frame) / 60.0);
    g_last_build_frame = g_frame;
    ModeOff &o = g_off[mode];
    const bool fmap0 = fmap_on();
    const flat::StickCfg &fc = flat::StickCfg::get();
    const bool uni = cam_uni_mode(mode, c);   // B125: the unified outside-view stick (flat and VR)
    const bool fmap = fmap0 || uni;           // from here on "the flat camera maths" (elevation, ground from above, target turned with the eye)
    if (uni) {
        const double ix = (fmap0 ? fc.inv_x : c.inv_x) ? -1.0 : 1.0, iy = (fmap0 ? fc.inv_y : c.inv_y) ? -1.0 : 1.0, rad = 3.14159265358979 / 180.0;
        const double ux = ix * g_u_x, uy = iy * g_u_y;   // uy > 0 = stick down
        auto zoom = [&] { o.logk = std::fmax(std::log(fc.dist_min), std::fmin(std::log(fc.dist_max), o.logk + uy * fc.dist_rate * fc.speed * dt)); };   // one set of limits for flat and VR: the flat's 0.4 .. 4 (VR had 0.1 .. 15)
        auto height = [&] { o.h = std::fmax(-c.height_max, std::fmin(c.height_max, o.h + ux * c.height_rate * dt)); };   // stick right = camera up
        if (mode == 1) zoom(), height();   // the camera locked to the plane: zoom + height only, no L3 needed, no orbit
        else if (g_u_l3) zoom(), height();
        else {
            cam_invert_log();
            const double ox = cam_invert("SKYO_CAM_INVERT_X") ? -1.0 : 1.0, oy = cam_invert("SKYO_CAM_INVERT_Y") ? -1.0 : 1.0;   // B131: the orbit only
            o.yaw += ox * ux * fc.orbit_deg_s * fc.speed * rad * dt;
            if (o.yaw > 3.14159265358979) o.yaw -= 6.28318530717959;
            if (o.yaw < -3.14159265358979) o.yaw += 6.28318530717959;
            o.el -= oy * uy * fc.elev_deg_s * fc.speed * rad * dt;   // stick up = the camera rises
        }
    } else if (fmap0) {   // skyo_flat4: left / right = orbit round the aircraft, up / down = the camera up / down round it, L3 + up / down = distance; first person has no eye offset (it looks around by steering, skyo_vr_vblank)
        if (mode != 2) {
            const double ix = fc.inv_x ? -1.0 : 1.0, iy = fc.inv_y ? -1.0 : 1.0, rad = 3.14159265358979 / 180.0;
            o.yaw += ix * g_stick_x * fc.orbit_deg_s * fc.speed * rad * dt;
            if (o.yaw > 3.14159265358979) o.yaw -= 6.28318530717959;
            if (o.yaw < -3.14159265358979) o.yaw += 6.28318530717959;
            o.el -= iy * g_stick_y * fc.elev_deg_s * fc.speed * rad * dt;   // stick up (y < 0) = the camera rises
            o.logk = std::fmax(std::log(fc.dist_min), std::fmin(std::log(fc.dist_max), o.logk + iy * g_stick_d * fc.dist_rate * fc.speed * dt));   // L3 + down = further, up = closer
        }
    } else if (c.stick_cam) {
        const double sx = (c.inv_x ? -1.0 : 1.0) * g_stick_x, sy = (c.inv_y ? -1.0 : 1.0) * g_stick_y;   // sy > 0 = stick down
        if (mode == 2) {   // first person: up = forward; right = up (along the aircraft's up axis), both within +-fwd_max; SKYO_VR_STICK_FP_HEIGHT=0: left / right does nothing
            o.fwd = std::fmax(-c.fwd_max, std::fmin(c.fwd_max, o.fwd - sy * c.fwd_rate * dt));
            if (c.fp_height) o.h = std::fmax(-c.fwd_max, std::fmin(c.fwd_max, o.h + sx * c.fwd_rate * dt));
        } else {
            if (c.orbit) {
                o.yaw += sx * c.orbit_deg_s * 3.14159265358979 / 180.0 * dt;
                if (o.yaw > 3.14159265358979) o.yaw -= 6.28318530717959;
                if (o.yaw < -3.14159265358979) o.yaw += 6.28318530717959;
            } else {   // right = up
                o.h = std::fmax(-c.height_max, std::fmin(c.height_max, o.h + sx * c.height_rate * dt));
            }
            o.logk = std::fmax(std::log(c.dist_min), std::fmin(std::log(c.dist_max), o.logk + sy * c.dist_rate * dt));   // down = further, up = closer
        }
    }
    if (mode == 2) {   // B12 test only: SKYO_VR_TEST_TRIM_H / SKYO_VR_TEST_TRIM_FWD (metres) set the first-person up / forward trim as the stick would
        static const float th = env_f("SKYO_VR_TEST_TRIM_H", 0.0f), tf = env_f("SKYO_VR_TEST_TRIM_FWD", 0.0f);
        if (th != 0.0f) o.h = th;
        if (tf != 0.0f) o.fwd = tf;
    }
    const bool probe = c.probe;
    const SeatRow *row = mode == 2 ? seat_row(ram) : nullptr;
    const bool old_seat = !row && mode == 2 && seat_table_on();   // aircraft outside the table (autogyro, UFOs): today's seat 1.4 / -0.35
    const float seat_y = c.seat_y + (row ? row->y : old_seat ? -0.35f : 0.0f), seat_z = c.seat_z + (row ? row->z : old_seat ? 1.4f : 0.0f);   // table seat + env trim (the stick offsets o.fwd / o.h are separate: they limit only the trim)
    const bool seat = mode == 2 && (seat_y != 0.0f || seat_z != 0.0f || o.h != 0);
    if (o.yaw == 0 && o.logk == 0 && o.fwd == 0 && o.h == 0 && o.el == 0 && c.test_dy_m == 0.0f && !probe && !seat) return;
    std::int64_t e[3], t[3], p[3];
    for (int i = 0; i < 3; ++i) e[i] = rd<std::int64_t>(ram, record + 0x10 + 8 * i), t[i] = rd<std::int64_t>(ram, record + 0x30 + 8 * i);
    std::uint32_t ap = rd<std::uint32_t>(ram, kAircraftPtr);
    if (ap < 0x100000 || ap > 0x1FF0000) ap = kAircraft;
    p[0] = rd<std::int64_t>(ram, ap + 0x30), p[1] = rd<std::int64_t>(ram, ap + 0x38), p[2] = rd<std::int64_t>(ram, ap + 0x40);
    double n[3] = {static_cast<double>(e[0]), static_cast<double>(e[1]), static_cast<double>(e[2])};
    double seat_dv[3] = {0, 0, 0};   // B11: the seat part of the eye move (record units)
    const bool gnd = stick_ground_on() && fmap && mode != 2;
    const double slide_deg = std::clamp(env_f("SKYO_FLAT_STICK_SLIDE_DEG", 30.0f), 0.0f, 80.0f);
    bool tgt_after = false;   // gnd: the target is turned after the ground clamp
    double tgt_cs = 1.0, tgt_sn = 0.0, tgt_hx = 0.0, tgt_hz = 1.0, tgt_el0 = 0.0, tgt_dgame = 0.0;
    double seat_dy = 0.0;   // y change (record units) of the seat itself (table + trim, not the stick): the ground clamp does not lift the eye above this
    if (mode == 2) {
        double f[3] = {static_cast<double>(t[0] - e[0]), static_cast<double>(t[1] - e[1]), static_cast<double>(t[2] - e[2])};
        const double len = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (len > 1.0)
            for (int i = 0; i < 3; ++i) n[i] += f[i] / len * o.fwd * kUnit;
        if (seat) {   // seat offset: eye AND target move by the same vector (view direction unchanged); rows of the attitude matrix A+0xB0: row1 = down, row2 = nose
            std::int64_t tn[3];
            for (int i = 0; i < 3; ++i) {
                const double dv = (-(static_cast<double>(seat_y) + o.h) * rd<float>(ram, ap + 0xC0 + 4 * i) + static_cast<double>(seat_z) * rd<float>(ram, ap + 0xD0 + 4 * i)) * kUnit;
                if (i == 1) seat_dy = -static_cast<double>(seat_y) * rd<float>(ram, ap + 0xC0 + 4 * i) * kUnit + static_cast<double>(seat_z) * rd<float>(ram, ap + 0xD0 + 4 * i) * kUnit;
                n[i] += dv;
                seat_dv[i] = dv - (-static_cast<double>(o.h) * rd<float>(ram, ap + 0xC0 + 4 * i)) * kUnit;   // B12: the SEAT part only: the stick / hat height trim o.h is a trim, it is not part of the seated frame
                tn[i] = t[i] + static_cast<std::int64_t>(std::llround(dv));
            }
            for (int i = 0; i < 3; ++i) wr<std::int64_t>(ram, record + 0x30 + 8 * i, tn[i]);
        }
    } else if (o.yaw != 0 || o.logk != 0 || (fmap && o.el != 0)) {
        const double k = std::exp(o.logk), phi = -o.yaw;   // phi: rotation about the vertical axis (y points down; + = clockwise seen from above)
        const double d[3] = {static_cast<double>(e[0] - p[0]), static_cast<double>(e[1] - p[1]), static_cast<double>(e[2] - p[2])};
        const double cs = std::cos(phi), sn = std::sin(phi);
        double r[3] = {d[0] * cs + d[2] * sn, d[1], -d[0] * sn + d[2] * cs};
        double el_delta = 0.0, hdx = 0.0, hdz = 1.0;   // skyo_flat4: the elevation change actually made and the horizontal direction of the eye (the target is turned with the eye: the aircraft stays where it is on the screen)
        if (fmap && o.el != 0) {   // skyo_flat4: raise / lower the camera round the aircraft in its vertical plane (the distance is kept): the angle above the aircraft = the game's own + the offset, never beyond elev_max (or the game's own, if that is beyond)
            static double hx = 0.0, hz = 1.0;   // the last horizontal direction of the eye from the aircraft (when the eye is straight above / below it)
            const double hl = std::sqrt(r[0] * r[0] + r[2] * r[2]), len = std::sqrt(hl * hl + r[1] * r[1]);
            if (len > 1.0) {
                if (hl > 1e-3 * len) hx = r[0] / hl, hz = r[2] / hl;
                const double el0 = std::atan2(-r[1], hl), emax = fc.elev_max_deg * 3.14159265358979 / 180.0;
                double el1 = std::fmax(std::fmin(-emax, el0), std::fmin(std::fmax(emax, el0), el0 + o.el));
                if (gnd && terrain && el1 < el0 - 1e-4) {   // the ground: find the elevation at which the eye on this arc touches it, and let the wanted one go no more than slide_deg under that (the eye is then slid along the ground and the aircraft looked up at); beyond it the offset does not wind up
                    const double kk = k;
                    auto eye_below = [&](double el) {
                        const double h2 = len * std::cos(el);
                        const std::int64_t x = p[0] + static_cast<std::int64_t>(std::llround(kk * hx * h2)), z = p[2] + static_cast<std::int64_t>(std::llround(kk * hz * h2));
                        const double y = static_cast<double>(p[1]) + kk * (-len * std::sin(el));
                        std::int64_t g = 0;
                        if (!ground_find(terrain, ctx, x, z, std::min(e[1], p[1]), c.margin_m, &g)) return false;
                        return y > static_cast<double>(g) - c.margin_m * kUnit;
                    };
                    g_thr.ok = false;
                    if (eye_below(el1)) {
                        double hi = el0, lo = el1;
                        bool done = false;
                        if (ground_fast_on() && g_thr.mode == mode && g_frame - g_thr.frame <= 4 && g_thr.frame <= g_frame) {
                            // skyo_flat6: the elevation where the eye touches the ground moves little from one field to the next: look at a +-1 degree bracket round the last one first
                            const double dl = 3.14159265358979 / 180.0, L = std::fmax(el1, g_thr.hi - dl), H = std::fmin(el0, g_thr.hi + dl);
                            if (L < H && eye_below(L)) {
                                if (!eye_below(H)) {
                                    lo = L, hi = H;
                                    for (int it = 0; it < 9 && hi - lo > 0.1 * dl; ++it) { const double mid = 0.5 * (hi + lo); if (eye_below(mid)) lo = mid; else hi = mid; }
                                    done = true;
                                    ++g_thr_hits;
                                } else if (H >= el0) hi = el0, done = true;   // the game's own eye is already under
                            }
                        }
                        if (!done && !eye_below(hi)) {
                            for (int it = 0; it < 9; ++it) { const double mid = 0.5 * (hi + lo); if (eye_below(mid)) lo = mid; else hi = mid; }
                        }
                        g_thr.ok = true, g_thr.hi = hi, g_thr.frame = g_frame, g_thr.mode = mode;
                        const double floor_el = hi - slide_deg * 3.14159265358979 / 180.0;
                        if (el1 < floor_el) el1 = floor_el;
                    }
                }
                if (el1 != el0 + o.el) o.el = el1 - el0;   // at the limit: no wind-up
                const double h2 = len * std::cos(el1);
                r[0] = hx * h2, r[2] = hz * h2, r[1] = -len * std::sin(el1);
                el_delta = el1 - el0, hdx = hx, hdz = hz;
            }
        }
        if (fmap && gnd) {   // the target is turned after the clamp, by the elevation the eye really has (below)
            tgt_after = true, tgt_cs = cs, tgt_sn = sn, tgt_hx = hdx, tgt_hz = hdz;
            tgt_el0 = std::atan2(-d[1], std::sqrt(d[0] * d[0] + d[2] * d[2])), tgt_dgame = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        } else if (fmap) {   // the game looks at a target (the aircraft in modes 1 and 3, a point ahead of it in mode 0): turn it about the aircraft by the same yaw and elevation, so an orbit really goes round the aircraft
            double q[3] = {static_cast<double>(t[0] - p[0]), static_cast<double>(t[1] - p[1]), static_cast<double>(t[2] - p[2])};
            const double q0 = q[0] * cs + q[2] * sn, q2 = -q[0] * sn + q[2] * cs;
            const double a = q0 * hdx + q2 * hdz, u = -q[1], ce = std::cos(el_delta), se = std::sin(el_delta);
            const double a2 = a * ce - u * se, u2 = a * se + u * ce;
            const double perp = -q0 * hdz + q2 * hdx;   // the part across the vertical plane of the eye stays
            q[0] = a2 * hdx - perp * hdz, q[2] = a2 * hdz + perp * hdx, q[1] = -u2;
            for (int i = 0; i < 3; ++i) wr<std::int64_t>(ram, record + 0x30 + 8 * i, p[i] + static_cast<std::int64_t>(std::llround(q[i])));
        }
        for (int i = 0; i < 3; ++i) n[i] = static_cast<double>(p[i]) + k * r[i];
    }
    if (mode != 2 && o.h != 0) n[1] -= o.h * kUnit;   // y points down: up = smaller y
    if (c.test_dy_m != 0.0f) n[1] += static_cast<double>(c.test_dy_m) * kUnit;
    int clamped = 0, ground = 0, under = -1;
    double clear_m = -999.0;
    if (terrain && (o.yaw != 0 || o.logk != 0 || o.fwd != 0 || o.h != 0 || o.el != 0 || c.test_dy_m != 0.0f || probe || seat)) {
        // as mode 0's own clamp (0x1E26D8): ask whether the point `margin` below the eye is under the terrain; if so the surface height gives the highest allowed y.
        std::int64_t g = 0, dummy = 0;
        const std::int64_t nx = static_cast<std::int64_t>(std::llround(n[0])), ny = static_cast<std::int64_t>(std::llround(n[1])), nz = static_cast<std::int64_t>(std::llround(n[2]));
        const bool found = gnd ? ground_find(terrain, ctx, nx, nz, std::min(e[1], p[1]), c.margin_m, &g)   // the surface found from above (skyo_flat4b)
                               : tq(terrain, ctx, 0, nx, ny + static_cast<std::int64_t>(c.margin_m * kUnit), nz, &dummy) && tq(terrain, ctx, 1, nx, ny, nz, &g);
        if (found) {
            ground = 1;
            // y points down: the eye must not be lower (larger y) than the ground minus the margin; where the game's own eye already sat lower than that margin it may stay
            // that low but never lower; and never closer to the ground than the hard margin
            double cap = std::fmax(static_cast<double>(g) - c.margin_m * kUnit, static_cast<double>(e[1]));
            if (row) cap = std::fmax(cap, static_cast<double>(e[1]) + seat_dy);   // table seat: clamp only the extra from the stick, not the seat (a low seat on the ground stays)
            cap = std::fmin(cap, static_cast<double>(g) - c.hard_m * kUnit);
            if (n[1] > cap) n[1] = cap, clamped = 1;
            clear_m = (static_cast<double>(g) - n[1]) / kUnit;
            g_min_clear_m = std::fmin(g_min_clear_m, clear_m);
        }
        if (probe) {   // test only: is the final eye still under the terrain? (the game's query at the eye itself)
            under = terrain(ctx, 0, static_cast<std::int64_t>(std::llround(n[0])), static_cast<std::int64_t>(std::llround(n[1])), static_cast<std::int64_t>(std::llround(n[2])), &dummy) ? 1 : 0;
            g_under += static_cast<std::uint64_t>(under);
        }
    }
    if (mode != 2 && fmap && stick_sea_on() && (o.yaw != 0 || o.logk != 0 || o.h != 0 || o.el != 0)) {   // the new sea: its plane is at the game's sea level (world y 0, the plane up to 0.3 m above it, docs\NEW_SEA.md): the eye stays 1.5 m above it, unless the aircraft itself is lower
        const double cap = std::fmax(-(static_cast<double>(c.margin_m) + 0.3) * kUnit, static_cast<double>(p[1]));
        if (n[1] > cap) n[1] = cap, clamped |= 2;
    }
    if (tgt_after) {   // the target (the aircraft, or the look-ahead point of mode 0) is turned about the aircraft by the yaw and by the elevation the CLAMPED eye has: the aircraft stays in the picture
        double hx2 = tgt_hx, hz2 = tgt_hz;
        const double dx = n[0] - static_cast<double>(p[0]), dz = n[2] - static_cast<double>(p[2]), hl = std::sqrt(dx * dx + dz * dz);
        if (hl > 0.01 * kUnit) hx2 = dx / hl, hz2 = dz / hl;
        const double el_f = std::atan2(-(n[1] - static_cast<double>(p[1])), hl), el_delta = el_f - tgt_el0;
        double q[3] = {static_cast<double>(t[0] - p[0]), static_cast<double>(t[1] - p[1]), static_cast<double>(t[2] - p[2])};
        {   // nearer than the game's own camera: the aim point (the game's modes 1 / 3 look 3 m above the aircraft) keeps its visual angle, else the aircraft drops out of the bottom of the picture
            const double dn = std::sqrt((n[0] - static_cast<double>(p[0])) * (n[0] - static_cast<double>(p[0])) + (n[1] - static_cast<double>(p[1])) * (n[1] - static_cast<double>(p[1])) + dz * dz);
            const double sc = tgt_dgame > 1.0 * kUnit ? std::fmin(1.0, dn / tgt_dgame) : 1.0;
            for (double &v : q) v *= sc;
        }
        const double q0 = q[0] * tgt_cs + q[2] * tgt_sn, q2 = -q[0] * tgt_sn + q[2] * tgt_cs;
        const double a = q0 * hx2 + q2 * hz2, u = -q[1], ce = std::cos(el_delta), se = std::sin(el_delta);
        const double a2 = a * ce - u * se, u2 = a * se + u * ce, perp = -q0 * hz2 + q2 * hx2;
        q[0] = a2 * hx2 - perp * hz2, q[2] = a2 * hz2 + perp * hx2, q[1] = -u2;
        for (int i = 0; i < 3; ++i) wr<std::int64_t>(ram, record + 0x30 + 8 * i, p[i] + static_cast<std::int64_t>(std::llround(q[i])));
    }
    const std::int64_t ex = static_cast<std::int64_t>(std::llround(n[0])), ey = static_cast<std::int64_t>(std::llround(n[1])), ez = static_cast<std::int64_t>(std::llround(n[2]));
    if (ex != e[0] || ey != e[1] || ez != e[2]) {
        wr<std::int64_t>(ram, record + 0x10, ex), wr<std::int64_t>(ram, record + 0x18, ey), wr<std::int64_t>(ram, record + 0x20, ez);
        ++g_offs_builds;
        g_offs_clamped += static_cast<std::uint64_t>(clamped);
    }
    if (mode == 2) {   // slice step 4: the move of the eye along the view direction (after the ground clamp), for the cockpit: it stays on the aircraft while the eye moves
        const double f[3] = {static_cast<double>(t[0] - e[0]), static_cast<double>(t[1] - e[1]), static_cast<double>(t[2] - e[2])};
        const double len = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
        if (len > 1.0) {
            g_used_fwd = static_cast<float>(((static_cast<double>(ex - e[0])) * f[0] + (static_cast<double>(ey - e[1])) * f[1] + (static_cast<double>(ez - e[2])) * f[2]) / len / kUnit);
            g_used_seatfwd = static_cast<float>((seat_dv[0] * f[0] + seat_dv[1] * f[1] + seat_dv[2] * f[2]) / len / kUnit);
            // B12: the same for the camera up axis = the aircraft's up (minus its down row 0xC0.., made orthogonal to the view direction)
            {
                double u[3] = {-static_cast<double>(rd<float>(ram, ap + 0xC0)), -static_cast<double>(rd<float>(ram, ap + 0xC4)), -static_cast<double>(rd<float>(ram, ap + 0xC8))};
                const double fh[3] = {f[0] / len, f[1] / len, f[2] / len};
                const double d = u[0] * fh[0] + u[1] * fh[1] + u[2] * fh[2];
                for (int i = 0; i < 3; ++i) u[i] -= d * fh[i];
                const double ul = std::sqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
                if (ul > 0.3) {
                    const double mv3[3] = {static_cast<double>(ex - e[0]), static_cast<double>(ey - e[1]), static_cast<double>(ez - e[2])};
                    g_used_up = static_cast<float>((mv3[0] * u[0] + mv3[1] * u[1] + mv3[2] * u[2]) / ul / kUnit);
                    g_used_seatup = static_cast<float>((seat_dv[0] * u[0] + seat_dv[1] * u[1] + seat_dv[2] * u[2]) / ul / kUnit);
                }
            }
            ps2::blk::Lock<std::mutex> l(g_ring_m, "g_ring_m");
            SteerRec &r = g_ring[g_frame & 7u];
            if (r.frame == g_frame) r.fwd = g_used_fwd, r.seatfwd = g_used_seatfwd, r.up = g_used_up, r.seatup = g_used_seatup;
        }
    }
    const double mv = std::sqrt(std::pow(static_cast<double>(ex - e[0]), 2) + std::pow(static_cast<double>(ey - e[1]), 2) + std::pow(static_cast<double>(ez - e[2]), 2)) / kUnit;
    // the move along the aircraft's own right axis (first row of its attitude matrix A+0xB0: side), metres: + = the eye moved to the aircraft's right (log only)
    double side_m = 0.0;
    {
        const float sx = rd<float>(ram, ap + 0xB0), sy = rd<float>(ram, ap + 0xB4), sz = rd<float>(ram, ap + 0xB8);
        side_m = (static_cast<double>(ex - e[0]) * sx + static_cast<double>(ey - e[1]) * sy + static_cast<double>(ez - e[2]) * sz) / kUnit;
    }
    if (ground_log_on() && g_tq != tq0) std::fprintf(stderr, "[skyo-gnd] f %llu m%d queries %llu searches %llu bracket_hits %llu clamped %d ground %d\n", static_cast<unsigned long long>(g_frame), mode, static_cast<unsigned long long>(g_tq - tq0),
                                                       static_cast<unsigned long long>(g_tq_searches - ts0), static_cast<unsigned long long>(g_thr_hits), clamped, ground);
    if (ground_check_on() && g_gc_n && g_frame % 600 == 0) std::fprintf(stderr, "[skyo-gnd] check f %llu: %llu searches compared, %llu different; terrain queries: fast %llu, old %llu\n", static_cast<unsigned long long>(g_frame), static_cast<unsigned long long>(g_gc_n), static_cast<unsigned long long>(g_gc_bad), static_cast<unsigned long long>(g_gc_new_q), static_cast<unsigned long long>(g_gc_old_q));
    log_o_line(g_frame, mode, o.yaw * 180.0 / 3.14159265358979, std::exp(o.logk), o.fwd, mv, clamped, ground, clear_m, under, side_m, o.h, o.el * 180.0 / 3.14159265358979);
    if (g_dbg_on) {   // SKYO_FLAT_STICK_DBG=1: the game's eye / target, the aircraft, ours (metres, relative to the aircraft)
        std::int64_t t2[3];
        for (int i = 0; i < 3; ++i) t2[i] = rd<std::int64_t>(ram, record + 0x30 + 8 * i);
        const std::int64_t e2[3] = {ex, ey, ez};
        auto m = [&](std::int64_t v, int i) { return static_cast<double>(v - p[i]) / kUnit; };
        std::int64_t ag = 0;
        const bool agok = terrain && ground_find(terrain, ctx, p[0], p[2], p[1], 1.5, &ag);
        if (g_frame % 30 == 0) std::fprintf(stderr, "[skyo-dbg] f %llu aircraft altitude above the ground %.1f m (found %d)\n", static_cast<unsigned long long>(g_frame), agok ? static_cast<double>(ag - p[1]) / kUnit : -1.0, agok ? 1 : 0);
        std::fprintf(stderr, "[skyo-dbg] f %llu m%d game eye %.2f %.2f %.2f tgt %.2f %.2f %.2f | ours eye %.2f %.2f %.2f tgt %.2f %.2f %.2f | ac y %.2f nose %.2f %.2f %.2f | clamp %d clear %.2f\n", static_cast<unsigned long long>(g_frame), mode,
                     m(e[0], 0), m(e[1], 1), m(e[2], 2), m(t[0], 0), m(t[1], 1), m(t[2], 2), m(e2[0], 0), m(e2[1], 1), m(e2[2], 2), m(t2[0], 0), m(t2[1], 1), m(t2[2], 2),
                     static_cast<double>(p[1]) / kUnit, rd<float>(ram, ap + 0xD0), rd<float>(ram, ap + 0xD4), rd<float>(ram, ap + 0xD8), clamped, clear_m);
    }
}

void steer_view(const float *pre, float a, float b, float *out) {   // view_post = view_pre * S (every row's x, y, z part), as the steering cave does in VU0; skyo_vr_fill_steer inverts it
    const R3 st = steer_matrix(a, b);
    for (int i = 0; i < 4; ++i) {
        const float *row = pre + i * 4;
        float *o = out + i * 4;
        for (int j = 0; j < 3; ++j) o[j] = row[0] * st.m[0 * 3 + j] + row[1] * st.m[1 * 3 + j] + row[2] * st.m[2 * 3 + j];
        o[3] = row[3];
    }
}

// at a vblank (all-views steering): the camera of the interval that just ended. Corrects what the renderer is told about it (the ring entry of the previous
// field) and puts the unsteered view back when the screen froze with a steered one in RAM.
bool frozen_tag_on() { static const bool on = [] { const char *v = std::getenv("SKYO_VR_FROZEN_TAG"); return !(v && v[0] == '0' && !v[1]); }(); return on; }   // B85 (default 1; 0 = B84)
void rig_finalize_prev(std::uint64_t frame, std::uint8_t *ram) {
    const bool built = g_build_cnt != g_seen_cnt;
    g_seen_cnt = g_build_cnt;
    if (g_dbg_on && built) {
        const float *v = reinterpret_cast<const float *>(ram + kView);
        std::fprintf(stderr, "[skyo-dbg] view f %llu: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f\n", static_cast<unsigned long long>(frame), v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14], v[15]);
    }
    float ua = 0, ub = 0;
    int restored = 0;
    bool keep_lock = built;   // B25: the view lock's rotation of the build stays with the view that is still on screen
    if (built) {
        ua = g_used_a, ub = g_used_b, g_frozen = 0;
    } else if (g_have_steered && std::memcmp(ram + kView, g_steered, 64) == 0) {   // nobody rebuilt the view: the steered one is still in RAM
        keep_lock = true;
        ++g_frozen;
        if (g_frozen >= 2) {   // not a 30 fps pass of the flight loop: a frozen screen
            if (frozen_tag_on()) ua = g_used_a, ub = g_used_b;   // B85 (SKYO_VR_FROZEN_TAG): the steered view was still in RAM while this field was drawn: its world is anchored with the angles that were in it (the restore below is for the next field)
            if (std::fabs(g_used_a) + std::fabs(g_used_b) > 1e-6f || g_pb_last) {   // the exact matrices the game's LookAt made
                std::memcpy(ram + kView, g_unst, 64);
                if (g_t_state == 1) std::memcpy(ram + kViewT, g_unst_t, 64);
                ++g_restores;
                restored = 1;
            }
            g_have_steered = false;
        } else {
            ua = g_used_a, ub = g_used_b;
        }
    }
    {
        ps2::blk::Lock<std::mutex> l(g_ring_m, "g_ring_m");
        SteerRec &r = g_ring[(frame - 1) & 7u];
        if (r.frame == frame - 1 && r.valid == 1) {
            r.a = ua, r.b = ub, r.built = built ? 1u : 0u;
            if (keep_lock && g_used_lock_on) { std::memcpy(r.lockR, g_used_lockR, sizeof r.lockR); r.lock_on = 1; } else { const float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; std::memcpy(r.lockR, id, sizeof r.lockR); r.lock_on = 0; }
            if (!built) r.fwd = g_used_fwd, r.seatfwd = g_used_seatfwd, r.up = g_used_up, r.seatup = g_used_seatup;   // no build in this interval (a 30 fps flight loop, a frozen screen): the view on screen is still the last built one
        }
    }
    if (g_steer_log && (built || restored || g_frozen == 1)) {
        char line[120];
        const int n = std::snprintf(line, sizeof line, "u %llu built %d frozen %d restored %d a %.6f b %.6f\n", static_cast<unsigned long long>(frame - 1), built ? 1 : 0, g_frozen, restored, ua, ub);
        ps2::blk::Lock<std::mutex> l(g_steer_log_m, "g_steer_log_m");
        if (n > 0) g_steer_out.write(line, static_cast<std::size_t>(n));
    }
}

// once per second (60 fields): the camera offsets of the four modes, the stick, the world size
void rig_second_log(std::uint64_t frame, const std::uint8_t *ram) {
    if (frame % 60 != 0) return;
    const RigCfg &c = rig_cfg();
    bool any = g_off[0].yaw != 0 || g_off[0].logk != 0 || g_off[1].yaw != 0 || g_off[1].logk != 0 || g_off[2].fwd != 0 || g_off[3].yaw != 0 || g_off[3].logk != 0;
    if (!any && g_stick_x == 0 && g_stick_y == 0 && g_offs_builds == 0 && g_restores == 0) return;
    const std::int32_t mode = rd<std::int32_t>(ram, kMode);
    std::fprintf(stderr, "[skyo-vr]   camera offsets (mode %d): m0 yaw %.1f deg x%.2f | m1 yaw %.1f x%.2f | m2 fwd %+.2f m | m3 yaw %.1f x%.2f | stick %.2f %.2f | world size %.3f | flight-loop builds %llu, eye moved %llu, clamped %llu, lowest clamped eye above ground %.2f m, eye under terrain (probe) %llu | unsteered views restored %llu%s\n",
                 mode, g_off[0].yaw * 57.29578, std::exp(g_off[0].logk), g_off[1].yaw * 57.29578, std::exp(g_off[1].logk), g_off[2].fwd, g_off[3].yaw * 57.29578, std::exp(g_off[3].logk),
                 g_stick_x, g_stick_y, world_scale(), static_cast<unsigned long long>(g_builds_total), static_cast<unsigned long long>(g_offs_builds),
                 static_cast<unsigned long long>(g_offs_clamped), g_min_clear_m > 1e8 ? -1.0 : g_min_clear_m, static_cast<unsigned long long>(g_under), static_cast<unsigned long long>(g_restores), c.stick_cam ? "" : " (SKYO_VR_STICK_CAM=0)");
    g_min_clear_m = 1e9;
}
// skyo_flat4: once per second while the flat mapping has something to say (offsets, stick, look)
void rig_flat_second_log(std::uint64_t frame) {
    if (frame % 60 != 0 || !fmap_on()) return;
    const bool any = g_off[0].el != 0 || g_off[1].el != 0 || g_off[3].el != 0 || g_off[0].yaw != 0 || g_off[1].yaw != 0 || g_off[3].yaw != 0 || g_off[0].logk != 0 || g_off[1].logk != 0 || g_off[3].logk != 0 || g_look_a != 0 || g_look_b != 0 || g_fs_x != 0 || g_fs_y != 0;
    if (!any) return;
    std::fprintf(stderr, "[skyo-flat] stick: x %.2f y %.2f L3 %d | outside m0 orbit %.1f el %.1f x%.2f | m1 orbit %.1f el %.1f x%.2f | m3 orbit %.1f el %.1f x%.2f | first person look %.1f deg right %.1f deg up | R3 resets %llu (field %llu)\n",
                 g_fs_x, g_fs_y, g_fs_l3 ? 1 : 0, g_off[0].yaw * 57.29578, g_off[0].el * 57.29578, std::exp(g_off[0].logk), g_off[1].yaw * 57.29578, g_off[1].el * 57.29578, std::exp(g_off[1].logk), g_off[3].yaw * 57.29578, g_off[3].el * 57.29578, std::exp(g_off[3].logk),
                 -g_look_a * 57.29578, -g_look_b * 57.29578, static_cast<unsigned long long>(g_fs_resets), static_cast<unsigned long long>(frame));
}

// ---- slice step 3 (docs\HUD_PANEL_BUILD.md): is a field a flight field? The flight loop's camera build (the cave around the call at 0x100914: system calls 0xE0 / 0xE1) happened
// in the interval that drew it, or in one of the 2 before (a flight loop that runs at 30 fps builds every second interval). Menus, hangar, briefing, pause: no build.
struct FlightRec { std::uint64_t frame = ~0ull; std::uint8_t flight = 0; };
FlightRec g_fl_ring[8];
std::mutex g_fl_m;
std::uint64_t g_fl_seen = 0, g_fl_last_build = ~0ull, g_fl_flight_fields = 0, g_fl_menu_fields = 0, g_fl_missed = 0;
int g_fl_state = -1, g_fl_hold = 0;

void flight_note(std::uint64_t frame) {   // at vblank `frame`: classifies field frame - 1 (the one that just ended)
    if (frame == 0) return;
    const bool built = g_build_cnt != g_fl_seen;
    g_fl_seen = g_build_cnt;
    if (built) g_fl_last_build = frame;
    const bool flight = g_fl_last_build != ~0ull && frame - g_fl_last_build <= 2;
    {
        ps2::blk::Lock<std::mutex> l(g_fl_m, "g_fl_m");
        g_fl_ring[(frame - 1) & 7u] = {frame - 1, static_cast<std::uint8_t>(flight ? 1 : 0)};
    }
    (flight ? g_fl_flight_fields : g_fl_menu_fields)++;
    skyo::spd::g_flight_now.store(flight ? 1 : 0);   // B124 SKYO_SPEEDRUN_EARLY_PANEL: the engine reads the newest class (it runs at the next vblank, before this call)
    if (static_cast<int>(flight) != g_fl_state) {
        g_fl_state = flight ? 1 : 0;
        std::fprintf(stderr, "[skyo-vr] game state: field %llu is %s (flight-loop camera build %s; flight fields so far %llu, other %llu)\n", static_cast<unsigned long long>(frame - 1),
                     flight ? "FLIGHT (HUD on the panel, 3D in the eyes)" : "NOT flight (menu / hangar / briefing / pause: the game's flat picture on the panel, no 3D)", built ? "seen" : "not seen for 1-2 intervals",
                     static_cast<unsigned long long>(g_fl_flight_fields), static_cast<unsigned long long>(g_fl_menu_fields));
    }
}
// ---- SKYO_VR_SHOW_PLANE (test, default 0; docs\SHOW_PLANE.md): draw the player's own aircraft in first person (camera mode 2).
// The game's camera dispatcher (0x1E2A30, called at 0x100904) clears the word 0x284000 every flight-loop pass and the mode-2 camera (0x1E23F0) sets it to 1
// (0x1E24CC). The draw pass 0x1000C0 (called at 0x10091C, after our cave at 0x100914) reads it: 0x12A59C skips 0x128FB0 and 0x12A170 starts the draw-bucket loop
// at bucket 1 instead of 0 (bucket 0 = the own aircraft, by test). Clearing it here, after the camera build and before the draw pass, draws bucket 0 in mode 2.
// Other readers (0x1A55DC, 0x1AE074: object handlers in the table 0x266428.., run before the next camera build) then see 0 too (not checked what they skip).
bool show_plane_on() {
    static const bool on = [] {
        const char *v = std::getenv("SKYO_VR_SHOW_PLANE");
        const bool o = v && v[0] == '1';
        if (o) std::fprintf(stderr, "[skyo-vr] SKYO_VR_SHOW_PLANE=1: own aircraft drawn in first person (word 0x284000 cleared after each mode-2 camera build)\n");
        return o;
    }();
    return on;
}
std::uint64_t g_sp_cleared = 0;
void show_plane_after_build(std::uint8_t *ram, std::uint32_t record) {
    const bool ghost_plane = !show_plane_on() && skyo::ghost::plane_wanted();   // B122 SKYO_GHOST_ALL_VIEWS: first person with a ghost loaded: the game draws the aircraft (the renderer hides the player's own copy; the ghost pass uses it)
    if (!show_plane_on() && !ghost_plane) return;
    constexpr std::uint32_t kHidePlane = 0x284000;   // gp - 0x5570
    (void)record;   // in phase 1 a0 no longer holds the record (0x1B5718 has returned): the word is global, so no record test
    if (rd<std::int32_t>(ram, kMode) != 2) return;
    if (rd<std::int32_t>(ram, kHidePlane) == 0) return;
    wr<std::int32_t>(ram, kHidePlane, 0);
    if (ghost_plane) { static bool gl = false; if (!gl) { gl = true; std::fprintf(stderr, "[skyo-ghost] field %llu: first person with a ghost loaded: the game draws the aircraft (word 0x284000 cleared); the player's own copy is not shown, the ghost is made from it (SKYO_GHOST_ALL_VIEWS=0 turns this off)\n", static_cast<unsigned long long>(g_frame)); } }
    if (g_sp_cleared++ == 0 || g_sp_cleared % 3600 == 0)
        std::fprintf(stderr, "[skyo-vr] show plane: 0x284000 cleared in mode 2 (field %llu, %llu times so far)\n", static_cast<unsigned long long>(g_frame), static_cast<unsigned long long>(g_sp_cleared));
}
// ---- SKYO_VR_HIDE_PILOT (default = on when SKYO_VR_SHOW_PLANE=1; =0 shows the pilot; docs\HIDE_PILOT.md): hide the pilot figure of the own aircraft in first person.
// The draw pass's bucket loop (0x12A168) draws one 64-byte entry (pool 0x3BC380, 512 entries; +4 = bucket + 0x100, +0xC = the node's primitive list, +0x10 = its CXM model)
// per model NODE; every draw routine (0x1B9758 / 0x1B97E0 / 0x1B99A8 / 0x1B9868) walks the list as `u16 type, u16 count, ...` and stops at the first count 0.
// The pilot node is found from the model data, not by index: the only nodes in OBJJ.AMD / OBJ.AMD with exactly 64 primitives = 21 of type 3 + 43 of type 11
// over 66 vertices are the pilot figures (OBJJ slots 0/1/2/3/5/6/7; docs\HIDE_PILOT.md). In mode 2 the first group's count of that list is set to 0 (the node draws
// nothing); it is put back when the camera leaves mode 2, or when no flight-loop camera build was seen for 6 fields (menus, hangar).
bool hide_pilot_on() {
    static const bool on = [] {
        const char *v = std::getenv("SKYO_VR_HIDE_PILOT");
        const bool o = v && *v ? v[0] == '1' : show_plane_on();
        if (show_plane_on() || (v && *v))
            std::fprintf(stderr, "[skyo-vr] SKYO_VR_HIDE_PILOT=%d: %s\n", o ? 1 : 0,
                         o ? (show_plane_on() ? "the pilot node of the own aircraft is not drawn in first person" : "has no effect without SKYO_VR_SHOW_PLANE=1 (the game hides the whole plane)")
                           : "the pilot is drawn in first person");
        return o && show_plane_on();
    }();
    return on;
}
// B12 SKYO_VR_HIDE_HEAD (default 1; 0 = leave the Shinden-Kai head marker node drawn, the old B11 state)
bool hide_head_marker_on() {
    static const bool on = [] {
        const bool o = env_on("SKYO_VR_HIDE_HEAD", true);
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_HIDE_HEAD=%d: Shinden-Kai head-marker node (one group of 4 quads, 8 cm cube, beside the figure) %s in first person\n", o ? 1 : 0, o ? "is hidden" : "stays drawn (old)");
        return o;
    }();
    return on;
}
// B23 SKYO_VR_HIDE_BUBBLE (default 1; 0 = bubble drawn): per-aircraft list of OTHER model parts hidden in first person by their primitive-list signature (exactly `groups` groups, all of `type`,
// `count` primitives in total), the way the pilot is. Aircraft 8 (Autogyro): node 1 = the grey bubble, one group of 20 type-11 quads (docs\COCKPIT_LAYOUT.md). Add rows for other planes later.
struct HidePart { int aircraft, groups, type, count; const char *name; };
const HidePart kHideParts[] = {{8, 1, 11, 20, "Autogyro grey bubble (node 1)"}};
const HidePart *g_part = nullptr;   // the part signature searched for on this pass (set by hide_pilot_after_build)
bool hide_bubble_on() {
    static const bool on = [] {
        const bool o = env_on("SKYO_VR_HIDE_BUBBLE", true);
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_HIDE_BUBBLE=%d: Autogyro grey bubble (node 1, 20 quads) %s in first person\n", o ? 1 : 0, o ? "is hidden" : "stays drawn");
        return o;
    }();
    return on;
}
struct PilotPatch { std::uint32_t list = 0, model = 0; std::uint16_t type = 0, count = 0; bool part = false; };
PilotPatch g_pilot[600];
int g_pilot_n = 0;
std::uint64_t g_pilot_last_build = 0, g_pilot_hides = 0, g_pilot_restores = 0;
constexpr std::uint32_t kRamMask = 0x01FFFFFFu, kPool = 0x3BC380;
bool ram_ok(std::uint32_t a, std::uint32_t n) { return a >= 0x100000u && a + n <= 0x02000000u; }
// The pilot signature on a node's primitive list (EE address `list`, CXM header at `model`); out: bbox of its vertices (model units, metres).
bool pilot_list(const std::uint8_t *ram, std::uint32_t list, std::uint32_t model, float *bb, int kai = 0) {
    list &= kRamMask, model &= kRamMask;
    if (!ram_ok(list, 4) || !ram_ok(model, 0x30)) return false;
    std::uint32_t p = list, n3 = 0, n11 = 0;
    int ng = 0;
    std::uint16_t idx[64 * 4];
    int ni = 0;
    for (int g = 0; g < 8; ++g) {
        if (!ram_ok(p, 4)) return false;
        const std::uint16_t t = rd<std::uint16_t>(ram, p), c = rd<std::uint16_t>(ram, p + 2);
        p += 4;
        if (c == 0) break;
        if (kai == 5) {   // B23 part signature: exactly g_part->groups groups, all of g_part->type, g_part->count prims in total
            if (!g_part || t != g_part->type || ++ng > g_part->groups) return false;
        } else if (kai != 4 && t != 3 && t != 11) return false;
        if (t > 15) return false;
        const int nv = (t & 8) ? 4 : 3, w = nv + (t & 1 ? nv : 0) + (t & 2 ? nv : 1) + (t & 4 ? nv : 1);
        (t == 3 ? n3 : n11) += c;
        if (kai == 4) {   // B21 Autogyro pilot (node 10, 149 prims in groups of any type, e.g. 3 / 9 / 11): total count only, no vertex test (n3 / n11 then hold the type 3 / the other counts)
            if (n3 + n11 > 149 || !ram_ok(p, 2u * w * c)) return false;
            p += 2u * w * c;
            continue;
        }
        if (kai == 5) {
            if (n3 + n11 > static_cast<std::uint32_t>(g_part->count) || !ram_ok(p, 2u * w * c)) return false;
            p += 2u * w * c;
            continue;
        }
        if (n3 > 21 || n11 > 43 || !ram_ok(p, 2u * w * c)) return false;
        for (int i = 0; i < c; ++i, p += 2u * w)
            for (int k = 0; k < nv; ++k) idx[ni++] = rd<std::uint16_t>(ram, p + 2u * k);
    }
    if (kai == 5) { bb[0] = bb[1] = bb[2] = 0.0f; return g_part && ng == g_part->groups && static_cast<int>(n3 + n11) == g_part->count; }
    if (kai == 4) { bb[0] = bb[1] = bb[2] = static_cast<float>(n3) + 1000.0f * static_cast<float>(n11); return n3 + n11 == 149; }   // bb carries n3 + 1000 * n11 for the log line
    if (kai == 2) { bb[0] = bb[1] = bb[2] = 0.0f; return n3 == 13 && n11 == 10; }   // Shinden-Kai's head node (bbox not checked: small)
    const bool sig64 = n3 == 21 && n11 == 43, sig37 = kai == 1 && n3 == 8 && n11 == 29;   // 64 prims / 66 verts, or Shinden-Kai's smaller figure: 37 prims (8 + 29) / 36 verts
    const bool sigcube = kai == 3 && n3 == 0 && n11 == 4;   // B12: Shinden-Kai's head marker: ONE group of 4 quads (type 11), a cube of about 8 cm (the tan square that stays at the head's place when the body nodes are hidden)
    if (!sig64 && !sig37 && !sigcube) return false;
    std::sort(idx, idx + ni);
    const int nu = static_cast<int>(std::unique(idx, idx + ni) - idx);
    if (!sigcube && nu != (sig64 ? 66 : 36)) return false;
    std::uint32_t vb = rd<std::uint32_t>(ram, model + 0x14);
    vb = (vb & kRamMask) > model ? (vb & kRamMask) : model + vb;   // relocated pointer or model-relative offset
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (int i = 0; i < nu; ++i) {
        const std::uint32_t a = vb + 16u * idx[i];
        if (!ram_ok(a, 12)) return false;
        for (int k = 0; k < 3; ++k) { const float f = rd<float>(ram, a + 4u * k); lo[k] = std::fmin(lo[k], f), hi[k] = std::fmax(hi[k], f); }
    }
    for (int k = 0; k < 3; ++k) {
        bb[k] = hi[k] - lo[k];
        if (!(sigcube ? bb[k] > 0.05f && bb[k] < 0.12f : bb[k] > 0.35f && bb[k] < 0.75f)) return false;
    }
    return true;
}
void pilot_restore(std::uint8_t *ram, const char *why) {
    for (int i = 0; i < g_pilot_n; ++i) {
        const PilotPatch &q = g_pilot[i];
        if (rd<std::uint16_t>(ram, q.list) == q.type && rd<std::uint16_t>(ram, q.list + 2) == 0) wr<std::uint16_t>(ram, q.list + 2, q.count);   // only if still ours
    }
    bool any_part = false;
    for (int i = 0; i < g_pilot_n; ++i) any_part = any_part || g_pilot[i].part;
    if (any_part) std::fprintf(stderr, "[skyo-vr] hide part: %s drawn again (%s; field %llu)\n", g_part ? g_part->name : "part", why, static_cast<unsigned long long>(g_frame));
    if (g_pilot_n && (g_pilot_restores++ < 8 || g_pilot_restores % 100 == 0))
        std::fprintf(stderr, "[skyo-vr] hide pilot: pilot drawn again (%s; field %llu; %llu times)\n", why, static_cast<unsigned long long>(g_frame), static_cast<unsigned long long>(g_pilot_restores));
    g_pilot_n = 0;
}
void hide_pilot_after_build(std::uint8_t *ram) {
    if (!hide_pilot_on()) return;
    g_pilot_last_build = g_frame;
    if (rd<std::int32_t>(ram, kMode) != 2) { if (g_pilot_n) pilot_restore(ram, "camera left first person"); return; }
    bool ok = g_pilot_n > 0;   // still hidden (a mission load rewrites the model: then search again)
    for (int i = 0; i < g_pilot_n; ++i) ok = ok && rd<std::uint16_t>(ram, g_pilot[i].list) == g_pilot[i].type && rd<std::uint16_t>(ram, g_pilot[i].list + 2) == 0;
    if (ok) return;
    g_pilot_n = 0;
    const SeatRow *row = seat_row(ram);
    g_part = nullptr;   // B23: this aircraft's hide-part row (kHideParts), searched on its own pass
    if (row == &kSeats[8] && hide_bubble_on()) g_part = &kHideParts[0];
    const bool partmode = g_part != nullptr;
    const bool nopilot = row == &kSeats[8];   // the Autogyro has no pilot figure (node 10 is the rotor mast): only the parts
    // table on: only the table's pool entry (= node index), guarded by the prim signature; else every bucket-0 entry
    // B11: the pool index of a node is NOT fixed (run 29: Shinden-Kai's figure was entry 22, the table says 19: the pool holds other entries before it, which depends on the mission / what was loaded). So every
    // bucket-0 entry is tested by the prim signature (as without the table); the table's node numbers are only the hint in the log. Shinden-Kai: the head (13 + 10 prims) only counts within 3 entries of the figure (8 + 29).
    const bool kai = row && row->node2 >= 0;
    int kai_body = -1;
    float kai_t[3] = {0, 0, 0};   // the figure's node translation (aircraft frame): the head marker must sit within 0.6 m of it
    for (int pass = 0; pass < (kai ? 3 : 1); ++pass)
    for (std::uint32_t e = 0; e < 512 && g_pilot_n < 4; ++e) {   // every bucket-0 entry (the own aircraft) of the draw pool
        if (pass >= 1 && kai_body < 0) continue;
        if (pass == 1 && std::abs(static_cast<int>(e) - kai_body) > 3) continue;
        const std::uint32_t a = kPool + 64u * e;
        if (rd<std::uint32_t>(ram, a) == 0 || rd<std::int32_t>(ram, a + 4) != 0x100) continue;
        const std::uint32_t list = rd<std::uint32_t>(ram, a + 0xC) & kRamMask, model = rd<std::uint32_t>(ram, a + 0x10) & kRamMask;
        bool dup = false;
        for (int i = 0; i < g_pilot_n; ++i) dup = dup || g_pilot[i].list == list;
        float bb[3];
        if (nopilot && !partmode) continue;
        if (dup || !pilot_list(ram, list, model, bb, partmode ? 5 : !kai ? 0 : pass == 0 ? 1 : pass == 1 ? 2 : 3)) continue;
        const std::uint32_t nrec = rd<std::uint32_t>(ram, a + 8) & kRamMask;
        if (kai && pass == 2) {   // the head marker: near the figure's node (any pool index)
            if (!ram_ok(nrec, 0x110) || !hide_head_marker_on()) continue;
            float d2 = 0;
            for (int k = 0; k < 3; ++k) { const float dd = rd<float>(ram, nrec + 0xD0 + 48 + 4 * k) - kai_t[k]; d2 += dd * dd; }
            if (d2 > 0.36f) continue;
        }
        if (kai && pass == 0) {
            kai_body = static_cast<int>(e);
            if (ram_ok(nrec, 0x110)) for (int k = 0; k < 3; ++k) kai_t[k] = rd<float>(ram, nrec + 0xD0 + 48 + 4 * k);
        }
        PilotPatch &q = g_pilot[g_pilot_n++];
        q.list = list, q.model = model, q.type = rd<std::uint16_t>(ram, list), q.count = rd<std::uint16_t>(ram, list + 2);
        q.part = partmode;
        wr<std::uint16_t>(ram, list + 2, 0);
        if (partmode) std::fprintf(stderr, "[skyo-vr] hide part: %s hidden in first person (pool entry %u, prim list 0x%X; field %llu)\n", g_part->name, e, list, static_cast<unsigned long long>(g_frame));
        else if (g_pilot_hides++ < 8 || g_pilot_hides % 100 == 0)
            std::fprintf(stderr, "[skyo-vr] hide pilot: pilot node hidden in first person (pool entry %u%s, node record 0x%X, prim list 0x%X, model 0x%X, bbox %.2f x %.2f x %.2f m; field %llu; %llu times)\n",
                         e, row && static_cast<int>(e) != row->node && static_cast<int>(e) != row->node2 ? " - NOT the table's node, found by signature" : "", rd<std::uint32_t>(ram, a + 8), list, model, bb[0], bb[1], bb[2], static_cast<unsigned long long>(g_frame), static_cast<unsigned long long>(g_pilot_hides));
    }
    if (const char *te = std::getenv("SKYO_VR_HIDE_PILOT_TEST_ENTRIES"); te && *te && g_pilot_n > 0) {   // B12 test only: also zero these pool entries (comma list), to see which node is the head
        for (const char *q = te; *q && g_pilot_n < 590;) {
            char *end = nullptr;
            const std::uint32_t e0 = static_cast<std::uint32_t>(std::strtoul(q, &end, 10)); q = end;
            std::uint32_t e1 = e0;
            if (*q == '-') e1 = static_cast<std::uint32_t>(std::strtoul(q + 1, &end, 10)), q = end;
            for (std::uint32_t e = e0; e <= e1 && e < 512 && g_pilot_n < 590; ++e) {
                const std::uint32_t list = rd<std::uint32_t>(ram, kPool + 64u * e + 0xC) & kRamMask;
                if (ram_ok(list, 4) && rd<std::uint16_t>(ram, list + 2) != 0) { PilotPatch &p = g_pilot[g_pilot_n++]; p.list = list, p.model = 0, p.type = rd<std::uint16_t>(ram, list), p.count = rd<std::uint16_t>(ram, list + 2); wr<std::uint16_t>(ram, list + 2, 0); }
            }
            if (*q == ',') ++q; else if (*q) break;
        }
    }
    static bool diag2_done = false;
    if (!diag2_done && row && ((g_pilot_n > 0 && row->node2 >= 0) || row->prims > 0) && env_on("SKYO_VR_HIDE_PILOT_DIAG2", false)) {   // B12 diagnosis: every bucket-0 node near the Kai figure: groups, vertex box, node record matrix (translation in the aircraft frame)
        diag2_done = true;
        for (std::uint32_t e = 0; e < 512; ++e) {
            const std::uint32_t a = kPool + 64u * e;
            if (rd<std::uint32_t>(ram, a) == 0 || rd<std::int32_t>(ram, a + 4) != 0x100) continue;
            const std::uint32_t list = rd<std::uint32_t>(ram, a + 0xC) & kRamMask, rec = rd<std::uint32_t>(ram, a + 8) & kRamMask, model = rd<std::uint32_t>(ram, a + 0x10) & kRamMask;
            if (!ram_ok(list, 4) || !ram_ok(rec, 0x110) || !ram_ok(model, 0x30)) continue;
            char gs[200]; int gl = 0; gs[0] = 0;
            std::uint32_t p = list;
            for (int g = 0; g < 8 && ram_ok(p, 4) && gl < 150; ++g) { const std::uint16_t t = rd<std::uint16_t>(ram, p), c = rd<std::uint16_t>(ram, p + 2); gl += std::snprintf(gs + gl, 50, " [t%u x%u]", t, c); p += 4; if (!c || (t != 3 && t != 11)) break; const int nv = (t & 8) ? 4 : 3, w = nv + (t & 1 ? nv : 0) + (t & 2 ? nv : 1) + (t & 4 ? nv : 1); p += 2u * w * c; }
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};   // vertex box over the first group's indices (model units)
            {
                std::uint32_t q = list + 4;
                const std::uint16_t t = rd<std::uint16_t>(ram, list), c = rd<std::uint16_t>(ram, list + 2);
                std::uint32_t vb = rd<std::uint32_t>(ram, model + 0x14);
                vb = (vb & kRamMask) > model ? (vb & kRamMask) : model + vb;
                if (c && (t == 3 || t == 11 || t == 1 || t == 9)) {
                    const int nv = (t & 8) ? 4 : 3, w = nv + (t & 1 ? nv : 0) + (t & 2 ? nv : 1) + (t & 4 ? nv : 1);
                    for (int i = 0; i < c && ram_ok(q, 2u * w); ++i, q += 2u * w)
                        for (int k = 0; k < nv; ++k) { const std::uint32_t va = vb + 16u * rd<std::uint16_t>(ram, q + 2u * k); if (!ram_ok(va, 12)) continue; for (int m = 0; m < 3; ++m) { const float v = rd<float>(ram, va + 4u * m); lo[m] = std::fmin(lo[m], v), hi[m] = std::fmax(hi[m], v); } }
                }
            }
            std::fprintf(stderr, "[skyo-vr] hide pilot DIAG2: pool %u list 0x%X rec 0x%X groups%s | vbox lo %.2f %.2f %.2f hi %.2f %.2f %.2f | t %.2f %.2f %.2f\n", e, list, rec, gs, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2], rd<float>(ram, rec + 0xD0 + 48), rd<float>(ram, rec + 0xD0 + 52), rd<float>(ram, rec + 0xD0 + 56));
        }
    }
    static std::uint64_t none_logged = 0;
    if (g_pilot_n == 0 && row && none_logged < 3 && env_on("SKYO_VR_HIDE_PILOT_DIAG", false)) {   // B11 diagnosis: what the pool holds at the table's nodes and around them
        for (int e = row->node - 2; e <= (row->node2 > row->node ? row->node2 : row->node) + 2; ++e) {
            if (e < 0 || e >= 512) continue;
            const std::uint32_t a = kPool + 64u * static_cast<std::uint32_t>(e);
            const std::uint32_t list = rd<std::uint32_t>(ram, a + 0xC) & kRamMask;
            std::uint32_t p = list, n3 = 0, n11 = 0, other = 0;
            for (int g = 0; g < 8 && ram_ok(p, 4); ++g) { const std::uint16_t t = rd<std::uint16_t>(ram, p), c = rd<std::uint16_t>(ram, p + 2); p += 4; if (!c) break; (t == 3 ? n3 : t == 11 ? n11 : other) += c; if (t != 3 && t != 11) break; const int nv = (t & 8) ? 4 : 3, w = nv + (t & 1 ? nv : 0) + (t & 2 ? nv : 1) + (t & 4 ? nv : 1); p += 2u * w * c; }
            std::fprintf(stderr, "[skyo-vr] hide pilot DIAG: pool %d: w0 0x%X bucket 0x%X rec 0x%X list 0x%X model 0x%X prims t3 %u t11 %u other %u\n", e, rd<std::uint32_t>(ram, a), rd<std::uint32_t>(ram, a + 4), rd<std::uint32_t>(ram, a + 8), list, rd<std::uint32_t>(ram, a + 0x10) & kRamMask, n3, n11, other);
        }
    }
    if (g_pilot_n == 0 && none_logged++ < 3)
        std::fprintf(stderr, "[skyo-vr] hide pilot: no pilot node found in the own aircraft (field %llu; aircraft without a pilot figure, or the pool not filled yet)\n", static_cast<unsigned long long>(g_frame));
}
void hide_pilot_vblank(std::uint8_t *ram) {
    if (g_pilot_n && g_frame > g_pilot_last_build + 6) pilot_restore(ram, "no flight-loop camera build for 6 fields");
}
// ---- B24 SKYO_VR_HIDE_PARTS (default 1; 0 = no feature, no button; 1 = on, starts with "everything shown"; unset = 1; docs\COCKPIT_PARTS.md "B24"): first-person "hide parts" view, per aircraft.
// Two first-person views: "everything shown" (the plane as drawn today, pilot figure and Autogyro bubble hidden) and "modified" (also the parts named by `hide = ...` in the aircraft's [plane N] section of
// skyo_vr_dash.ini: frame glass propeller struts). One control flips them: a short press of L3 (gamepad; HOTAS button mapped to l3), the key F7, or SKYO_VR_HIDE_PARTS_TEST=<field list> in tests.
// Parts are found like the pilot: a bucket-0x100 / 0x14F pool entry whose list address minus the model base is the node's entry in the model's list table (so the pool index does not matter), and the
// node's total primitive count must equal the table's (aircraft, node, prims): nothing else can ever be hidden. Hidden = the first group's count of the node's list is set to 0 (the draw routines stop at count 0),
// put back when toggled, when the camera leaves first person (outside views are always complete), when the aircraft / ini list changes, after 6 fields without a flight-loop camera build, or when the game rewrote the list.
// The node numbers and counts come from docs\COCKPIT_PARTS.md (model data; no game data in this file). Canopy rows have no fixed bucket for the unseen customised parts (0 = either); the bucket decides frame (0x100) or glass (0x14F).
constexpr unsigned kHpFrame = 1, kHpGlass = 2, kHpProp = 4, kHpStruts = 8;
const char *const kHpNames[4] = {"frame", "glass", "propeller", "struts"};
struct HpRow { int aircraft, node, prims; unsigned bucket; int kind; };   // kind 0 = canopy (frame / glass by the bucket), 1 = propeller, 2 = struts and upper wing (Swordfish node 46)
const HpRow kHpRows[] = {
    // 0 Bf-109: fitted canopy 23 24 | 27 28 (O); the other two hangar canopies 60 61 | 64 65 and 85 86 | 89 90 are only known from the model (I)
    {0, 23, 50, 0x100, 0}, {0, 24, 64, 0x100, 0}, {0, 27, 9, 0x14F, 0}, {0, 28, 6, 0x14F, 0},
    {0, 60, 39, 0, 0}, {0, 61, 65, 0, 0}, {0, 64, 14, 0, 0}, {0, 65, 8, 0, 0}, {0, 85, 9, 0, 0}, {0, 86, 53, 0, 0}, {0, 89, 16, 0, 0}, {0, 90, 10, 0, 0},
    {0, 31, 63, 0x100, 1}, {0, 32, 48, 0x14F, 1}, {0, 34, 36, 0x100, 1},
    // 1 Swordfish
    {1, 11, 17, 0x100, 0}, {1, 15, 8, 0x14F, 0}, {1, 26, 34, 0, 0}, {1, 27, 20, 0, 0}, {1, 31, 10, 0, 0}, {1, 32, 3, 0, 0}, {1, 53, 34, 0, 0}, {1, 56, 32, 0, 0},
    {1, 18, 40, 0x100, 1}, {1, 19, 80, 0x14F, 1}, {1, 21, 36, 0x100, 1}, {1, 46, 181, 0x100, 2},
    // 2 Pulse jet
    {2, 23, 27, 0x100, 0}, {2, 24, 2, 0x100, 0}, {2, 26, 14, 0x14F, 0}, {2, 27, 4, 0x14F, 0},
    {2, 63, 22, 0, 0}, {2, 64, 4, 0, 0}, {2, 66, 22, 0, 0}, {2, 67, 8, 0, 0}, {2, 88, 16, 0, 0}, {2, 90, 26, 0, 0}, {2, 91, 12, 0, 0},
    // 3 Shinden, 4 Shinden-Kai, 5 Stealth, 6 Me-262, 7 F4U (canopy; the F4U also its propeller)
    {3, 2, 40, 0x100, 0}, {3, 3, 30, 0x100, 0}, {3, 13, 10, 0x14F, 0}, {3, 14, 4, 0x14F, 0},
    {4, 2, 40, 0x100, 0}, {4, 3, 30, 0x100, 0}, {4, 14, 10, 0x14F, 0}, {4, 15, 4, 0x14F, 0},
    {5, 4, 30, 0x100, 0}, {5, 14, 10, 0x14F, 0},
    {6, 1, 14, 0x100, 0}, {6, 3, 14, 0x100, 0}, {6, 2, 4, 0x14F, 0}, {6, 4, 16, 0x14F, 0},
    {7, 4, 8, 0x100, 0}, {7, 5, 16, 0x100, 0}, {7, 2, 4, 0x14F, 0}, {7, 3, 8, 0x14F, 0},
    {7, 0, 48, 0x14F, 1}, {7, 25, 78, 0x100, 1}, {7, 26, 72, 0x100, 1},
};
std::atomic<unsigned> g_hp_mask[11];       // hide list per aircraft (set by the renderer from the dash ini; defaults below)
std::atomic<int> g_hp_set[11];             // 1 = the ini gave this aircraft a list
std::atomic<bool> g_hp_mod{false};         // the toggle: false = everything shown, true = modified
bool g_hp_init = false;
int hp_env() {   // 0 = feature off, 1 = on / start with everything shown, 2 = on / start modified
    static const int v = [] {
        const char *e = std::getenv("SKYO_VR_HIDE_PARTS");
        const int r = e && *e ? (e[0] == '0' ? 0 : e[0] == '1' ? 2 : 1) : 1;
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_HIDE_PARTS=%s: %s\n", e && *e ? e : "(unset)", r == 0 ? "OFF: no hide-parts view, the button and the key do nothing" : r == 2 ? "ON, first person starts with the MODIFIED view (parts of the ini's hide list hidden); toggle: short L3 press, key F7" : "ON, first person starts with EVERYTHING SHOWN; toggle: short L3 press (gamepad; HOTAS button mapped to l3), key F7 (needs SKYO_VR_SHOW_PLANE=1)");
        return r;
    }();
    if (!g_hp_init) {
        g_hp_init = true;
        for (int i = 0; i < 11; ++i) g_hp_mask[i] = i <= 7 ? (kHpFrame | kHpGlass) : 0u, g_hp_set[i] = 0;
        g_hp_mod = v == 2;
    }
    return v;
}
bool hp_on() { return hp_env() != 0; }
void hp_toggle(const char *how, std::uint64_t field) {
    if (!hp_on()) return;
    const bool m = !g_hp_mod.load();
    g_hp_mod = m;
    std::fprintf(stderr, "[skyo-vr] hide parts: first-person view switched to %s by %s (field %llu); applied at the next flight-loop camera build, first person only\n", m ? "MODIFIED (hide list hidden)" : "EVERYTHING SHOWN", how, static_cast<unsigned long long>(field));
}
struct HpPatch { std::uint32_t list = 0, model = 0; std::uint16_t type = 0, count = 0; int node = 0, kind = 0; };
HpPatch g_hp[48];
int g_hp_n = 0, g_hp_air = -1;
unsigned g_hp_want = 0;
std::uint64_t g_hp_last_build = 0, g_hp_next_search = 0, g_hp_changes = 0;
bool hp_model_node(const std::uint8_t *ram, std::uint32_t model, std::uint32_t list, int *node) {   // the node number of `list` in the model's own list table, -1 if it is none
    if (!ram_ok(model, 0x30) || std::memcmp(ram + model, "CXM", 4) != 0) return false;
    const std::uint32_t nn = rd<std::uint32_t>(ram, model + 0xC);
    std::uint32_t po = rd<std::uint32_t>(ram, model + 0x2C) & kRamMask;
    po = po > model ? po : model + po;
    if (nn == 0 || nn > 1024 || !ram_ok(po, 4 * nn)) return false;
    for (std::uint32_t i = 0; i < nn; ++i) {
        std::uint32_t t = rd<std::uint32_t>(ram, po + 4 * i) & kRamMask;
        t = t > model ? t : model + t;
        if (t == list) { *node = static_cast<int>(i); return true; }
    }
    return false;
}
int hp_prims(const std::uint8_t *ram, std::uint32_t list) {   // total primitives of a list (groups until the first count 0, as the game draws), -1 if it does not parse
    std::uint32_t p = list;
    int tot = 0;
    for (int g = 0; g < 16; ++g) {
        if (!ram_ok(p, 4)) return -1;
        const std::uint16_t t = rd<std::uint16_t>(ram, p), c = rd<std::uint16_t>(ram, p + 2);
        p += 4;
        if (c == 0) return tot;
        if (t > 15) return -1;
        const int nv = (t & 8) ? 4 : 3, w = nv + (t & 1 ? nv : 0) + (t & 2 ? nv : 1) + (t & 4 ? nv : 1);
        if (!ram_ok(p, 2u * w * c)) return -1;
        tot += c, p += 2u * w * c;
    }
    return -1;
}
const char *hp_aircraft_name(int a) { static const char *const n[11] = {"Bf-109", "Swordfish", "Pulse jet", "Shinden", "Shinden-Kai", "Stealth", "Me-262", "F4U", "Autogyro", "UFO silver", "UFO gold"}; return a >= 0 && a < 11 ? n[a] : "?"; }
void hp_restore(std::uint8_t *ram, const char *why) {
    if (!g_hp_n) return;
    int back = 0, gone = 0;
    for (int i = 0; i < g_hp_n; ++i) {
        const HpPatch &q = g_hp[i];
        int node = -1;
        if (hp_model_node(ram, q.model, q.list, &node) && node == q.node && rd<std::uint16_t>(ram, q.list) == q.type && rd<std::uint16_t>(ram, q.list + 2) == 0) wr<std::uint16_t>(ram, q.list + 2, q.count), ++back;   // only if still ours
        else ++gone;
    }
    ++g_hp_changes;
    std::fprintf(stderr, "[skyo-vr] hide parts: aircraft %d (%s): %d part list(s) drawn again, %d already rewritten by the game (reason: %s; field %llu)\n", g_hp_air, hp_aircraft_name(g_hp_air), back, gone, why, static_cast<unsigned long long>(g_frame));
    g_hp_n = 0, g_hp_want = 0;
}
void hp_search(std::uint8_t *ram, int ac, unsigned want, const char *why) {
    struct Hit { std::uint32_t list, model; int node, kind, prims; unsigned bucket; bool wanted; };
    Hit hits[96];
    int nh = 0;
    for (std::uint32_t e = 0; e < 512 && nh < 96; ++e) {
        const std::uint32_t a = kPool + 64u * e;
        const std::uint32_t bucket = rd<std::uint32_t>(ram, a + 4);
        if (rd<std::uint32_t>(ram, a) == 0 || (bucket != 0x100 && bucket != 0x14F)) continue;
        const std::uint32_t list = rd<std::uint32_t>(ram, a + 0xC) & kRamMask, model = rd<std::uint32_t>(ram, a + 0x10) & kRamMask;
        int node = -1;
        if (!ram_ok(list, 4) || !hp_model_node(ram, model, list, &node)) continue;
        const int prims = hp_prims(ram, list);
        for (const HpRow &r : kHpRows) {
            if (r.aircraft != ac || r.node != node) continue;
            if (r.prims != prims || (r.bucket && r.bucket != bucket)) {
                std::fprintf(stderr, "[skyo-vr] hide parts: aircraft %d node %d NOT recognised (prims %d, bucket 0x%X; expected %d / 0x%X): left drawn\n", ac, node, prims, bucket, r.prims, r.bucket);
                break;
            }
            const unsigned bit = r.kind == 0 ? (bucket == 0x100 ? kHpFrame : kHpGlass) : r.kind == 1 ? kHpProp : kHpStruts;
            hits[nh++] = Hit{list, model, node, bit == kHpFrame ? 0 : bit == kHpGlass ? 1 : bit == kHpProp ? 2 : 3, prims, bucket, (want & bit) != 0};
            break;
        }
        if (nh < 96 && ac <= 2 && bucket == 0x14F) {   // customisable aircraft: a glass-bucket node of the own model that is in no row
            bool known = false;
            for (const HpRow &r : kHpRows) known = known || (r.aircraft == ac && r.node == node);
            if (!known) std::fprintf(stderr, "[skyo-vr] hide parts: aircraft %d glass-bucket node %d (%d prims) is not recognised: left drawn\n", ac, node, prims);
        }
    }
    std::uint32_t own = 0;   // the own aircraft's model: the one of the bucket-0x100 hits (the glass bucket may also hold other models)
    for (int i = 0; i < nh && !own; ++i) if (hits[i].bucket == 0x100) own = hits[i].model;
    std::uint32_t nodes_of[4][16] = {};
    int cnt[4] = {0, 0, 0, 0};
    g_hp_n = 0;
    for (int i = 0; i < nh && g_hp_n < 48; ++i) {
        const Hit &h = hits[i];
        if (!h.wanted) continue;
        if (!own || h.model != own) { std::fprintf(stderr, "[skyo-vr] hide parts: aircraft %d node %d is in another model than the own bucket-0 parts: left drawn\n", ac, h.node); continue; }
        bool dup = false;
        for (int k = 0; k < g_hp_n; ++k) dup = dup || g_hp[k].list == h.list;
        if (dup) continue;
        HpPatch &q = g_hp[g_hp_n++];
        q.list = h.list, q.model = h.model, q.type = rd<std::uint16_t>(ram, h.list), q.count = rd<std::uint16_t>(ram, h.list + 2), q.node = h.node, q.kind = h.kind;
        wr<std::uint16_t>(ram, h.list + 2, 0);
        if (cnt[h.kind] < 16) nodes_of[h.kind][cnt[h.kind]] = static_cast<std::uint32_t>(h.node);
        ++cnt[h.kind];
    }
    g_hp_air = ac, g_hp_want = want;
    char buf[300];
    int n = 0;
    buf[0] = 0;
    for (int k = 0; k < 4; ++k) {
        if (!(want & (1u << k))) continue;
        n += std::snprintf(buf + n, sizeof buf - static_cast<std::size_t>(n), "%s%s: ", n ? "; " : "", kHpNames[k]);
        if (!cnt[k]) n += std::snprintf(buf + n, sizeof buf - static_cast<std::size_t>(n), "none found");
        else for (int j = 0; j < cnt[k] && j < 16; ++j) n += std::snprintf(buf + n, sizeof buf - static_cast<std::size_t>(n), "%snode %u", j ? ", " : "", nodes_of[k][j]);
        if (n > 250) break;
    }
    ++g_hp_changes;
    std::fprintf(stderr, "[skyo-vr] hide parts: aircraft %d (%s): %d part list(s) hidden in first person: %s (reason: %s; field %llu)\n", ac, hp_aircraft_name(ac), g_hp_n, buf, why, static_cast<unsigned long long>(g_frame));
    if (g_hp_n == 0) g_hp_next_search = g_frame + 30;   // nothing found (pool not filled yet, or no such part): try again in half a second
}
void hp_after_build(std::uint8_t *ram) {
    if (!hp_on() || !hide_pilot_on()) return;
    g_hp_last_build = g_frame;
    const int ac = rd<std::int32_t>(ram, kAircraftIdx);
    const bool fp = rd<std::int32_t>(ram, kMode) == 2;
    unsigned want = 0;
    if (fp && g_hp_mod.load() && ac >= 0 && ac <= 7) want = g_hp_mask[ac].load();
    if (g_hp_n) {
        bool ok = ac == g_hp_air && want == g_hp_want;
        for (int i = 0; i < g_hp_n && ok; ++i) ok = rd<std::uint16_t>(ram, g_hp[i].list) == g_hp[i].type && rd<std::uint16_t>(ram, g_hp[i].list + 2) == 0;
        if (ok) return;
        hp_restore(ram, !fp ? "camera left first person" : !g_hp_mod.load() ? "toggled to everything shown" : ac != g_hp_air ? "aircraft changed" : want != g_hp_want ? "the hide list of the ini changed" : "the game rewrote the model (mission load / restart)");
    }
    if (!want || g_frame < g_hp_next_search) return;
    hp_search(ram, ac, want, g_hp_changes == 0 || g_hp_air != ac ? "modified view" : "modified view (searched again)");
}
void hp_vblank(std::uint8_t *ram) {
    if (g_hp_n && g_frame > g_hp_last_build + 6) hp_restore(ram, "no flight-loop camera build for 6 fields (menu, results, hangar, pause)");
}
// ---- SKYO_VR_PULLBACK=<game m> (default 0 = off; docs\NEAR_PARTS.md). The game drops a whole triangle of the aircraft model when one of its vertices is nearer than its
// near plane (or behind the camera): it does not clip it. Close parts of the own plane then vanish depending on where the head points. In first person (mode 2) the
// flight-loop camera is moved BACK by D along its own (steered) view axis: D is added to the z of the view matrix's translation row (0x57A600 [14], 0 in the stock game)
// after the steering. Everything in front of the real eye then has w >= D in the game's projection; vr_mesh.cpp reads D back from the field's view matrix and
// subtracts it from the depth, so the picture is drawn from the real eye. 0x579FC0 (the game's inverse / transpose) is left as the rotation the game made.
float pullback_m() {
    static const float d = [] {
        const char *v = std::getenv("SKYO_VR_PULLBACK");
        float r = v && *v ? static_cast<float>(std::atof(v)) : 0.0f;
        if (!(r > 0.0f && r < 20.0f)) r = 0.0f;
        if (r > 0.0f) std::fprintf(stderr, "[skyo-vr] SKYO_VR_PULLBACK=%.2f: first-person game camera moved back %.2f game m along its view axis (view matrix z translation); the renderer takes it off the depth\n", r, r);
        return r;
    }();
    return d;
}
std::uint64_t g_pb_count = 0;
void pullback_after_build(std::uint8_t *ram) {
    g_pb_last = false;
    const float d = pullback_m();
    if (d <= 0.0f) return;
    if (rd<std::int32_t>(ram, kMode) != 2) return;
    g_pb_last = true;
    float tz = rd<float>(ram, kView + 14 * 4);
    tz += d;
    wr<float>(ram, kView + 14 * 4, tz);
    if (g_pb_count++ == 0 || g_pb_count % 3600 == 0)
        std::fprintf(stderr, "[skyo-vr] pull-back: view z translation %.3f written (field %llu, %llu builds so far)\n", tz, static_cast<unsigned long long>(g_frame), static_cast<unsigned long long>(g_pb_count));
}
// B25: the view lock at one flight-loop camera build (phase 1: g_unst = the plane camera's view matrix, un-steered)
void vl_build(const std::uint8_t *ram) {
    vl_init();
    const std::int32_t mode = rd<std::int32_t>(ram, kMode);
    const bool fp = mode == 2;
    double M[9];
    bool fin = true;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) M[i * 3 + j] = g_unst[i * 4 + j], fin = fin && std::isfinite(g_unst[i * 4 + j]);
    if (!fin) return;
    vl::Params p;
    p.want_h = fp && g_vl_h.load(), p.want_p = fp && g_vl_p.load();
    const std::uint64_t df = g_vl_last_build_frame && g_frame > g_vl_last_build_frame ? g_frame - g_vl_last_build_frame : 1;
    g_vl_last_build_frame = g_frame;
    p.dt = std::fmin(0.1, std::fmax(1.0 / 120.0, static_cast<double>(df) / 60.0));
    if (!fp) { g_vl_state.a_h = g_vl_state.a_p = 0, g_vl_state.init = false; }   // not first person: nothing locked, the state starts again from the plane when we come back
    const vl::Result o = vl::step(g_vl_state, M, p);
    ++g_vl_builds;
    g_vl_amt = fp ? std::fmax(o.a_h, o.a_p) : 0.0;
    float a = g_used_a, b = g_used_b;
    if (fp && o.active) {
        static const float sg[3] = {1, -1, -1};
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) g_used_lockR[i * 3 + j] = static_cast<float>(o.R[i * 3 + j]) * sg[i] * sg[j];   // game axes -> OpenXR axes (as anchor_from_steered)
        g_used_lock_on = 1;
        if (g_req_fa_valid) {   // the head's direction in the locked frame -> the plane camera's frame (R^T), then the steering words that make the game camera look that way
            float pd[3];
            for (int j = 0; j < 3; ++j) pd[j] = g_used_lockR[0 * 3 + j] * g_req_fa[0] + g_used_lockR[1 * 3 + j] * g_req_fa[1] + g_used_lockR[2 * 3 + j] * g_req_fa[2];
            steer_from_forward(pd, a, b);
            const float lim = 89.0f * kDeg;
            b = std::fmax(-lim, std::fmin(lim, b));
            g_used_a = a, g_used_b = b;
        }
    }
    if (!g_vl_log_tried) {
        g_vl_log_tried = true;
        if (const char *lp = std::getenv("SKYO_VR_VIEW_LOCK_LOG")) {
            g_vl_log = std::fopen(lp, "w");
            std::fprintf(stderr, "[skyo-vr] SKYO_VR_VIEW_LOCK_LOG %s: %s\n", lp, g_vl_log ? "writing" : "CANNOT OPEN");
            if (g_vl_log) std::fprintf(stderr, "[skyo-vr]   (columns: L frame mode wantH wantP amountH amountP | plane yaw pitch roll | base yaw pitch roll | heading psi | hold | steer a b, degrees)\n");
        }
    }
    if (g_vl_log) {
        const double d = 180.0 / 3.14159265358979;
        std::fprintf(g_vl_log, "L %llu %d %d %d %.3f %.3f | %.2f %.2f %.2f | %.3f %.3f %.3f | %.2f | %d | %.3f %.3f\n", static_cast<unsigned long long>(g_frame), static_cast<int>(mode), p.want_h ? 1 : 0, p.want_p ? 1 : 0, o.a_h, o.a_p,
                     o.pl_yaw, o.pl_pitch, o.pl_roll, o.b_yaw, o.b_pitch, o.b_roll, o.psi * d, o.hold ? 1 : 0, g_used_a * d, g_used_b * d);
        std::fflush(g_vl_log);
    }
}
}  // namespace
}  // namespace skyovr

// B125 (I123): the game's shake vector 0x57A0B0 (xyz floats, written by 0x1B0348 from the counter int16 0x282EAC) is added to the look direction at the next camera build. In first person (camera mode 0x283FC0 == 2) the eye-target distance is 5 instead of 10,
// so the same offset turns the view 2-4 times more. Scaled here, in the steer cave right before the build. Applies to EVERY first-person shake that uses the counter (quake, explosions, engine rumble), not only the Labyrinth quake.
// SKYO_SHAKE_FP_PCT (flat, default 25) / SKYO_VR_SHAKE_FP_PCT (VR, default 25): percent of the original offset; 100 = as before. SKYO_SHAKE_TEST=N (default off): writes the counter 0x282EAC = N every 2 s in a flight (a test aid) and logs the vector before / after.
static void shake_fp_scale(uint8_t *ram, uint32_t record) {
    using namespace skyovr;
    static const float pct = [] {
        const bool flat = flat_env_on();
        const char *e = std::getenv(flat ? "SKYO_SHAKE_FP_PCT" : "SKYO_VR_SHAKE_FP_PCT");
        float p = (e && *e) ? static_cast<float>(std::atof(e)) : 25.0f;
        if (p < 0.0f) p = 0.0f;
        if (p > 100.0f) p = 100.0f;
        std::fprintf(stderr, "[skyo-shake] %s=%.0f%% of the first-person shake (100 = as the game; the same counter also drives explosions and rumble, so those are weaker in first person too)\n", flat ? "SKYO_SHAKE_FP_PCT" : "SKYO_VR_SHAKE_FP_PCT", p);
        return p;
    }();
    static const int test_n = [] { const char *e = std::getenv("SKYO_SHAKE_TEST"); return (e && *e) ? std::atoi(e) : 0; }();
    static float last_out[3] = {0, 0, 0};
    static bool applied_logged = false;
    static std::uint64_t test_next = 0;
    if (record != 0x57A680u) return;
    const std::uint32_t cam = rd<std::uint32_t>(ram, 0x283FC0u);
    if (test_n > 0 && g_frame >= test_next) {   // every 120 fields (~2 s at 60 Hz)
        test_next = g_frame + 120;
        const std::int16_t n = static_cast<std::int16_t>(test_n);
        std::memcpy(ram + 0x282EACu, &n, 2);
        std::fprintf(stderr, "[skyo-shake] SKYO_SHAKE_TEST=%d: counter 0x282EAC written at field %llu (camera mode %u)\n", test_n, static_cast<unsigned long long>(g_frame), cam);
    }
    float v[3];
    std::memcpy(v, ram + 0x57A0B0u, 12);
    const bool nz = v[0] != 0.0f || v[1] != 0.0f || v[2] != 0.0f;
    const bool same_as_ours = v[0] == last_out[0] && v[1] == last_out[1] && v[2] == last_out[2];
    if (cam == 2u && pct < 100.0f && nz && !same_as_ours) {
        const float k = pct / 100.0f;
        const float o[3] = {v[0] * k, v[1] * k, v[2] * k};
        std::memcpy(ram + 0x57A0B0u, o, 12);
        last_out[0] = o[0], last_out[1] = o[1], last_out[2] = o[2];
        static int nlog = 0;
        if (nlog < 12 && (!applied_logged || test_n > 0)) { ++nlog; std::fprintf(stderr, "[skyo-shake] first person: shake vector %.4f %.4f %.4f -> %.4f %.4f %.4f (x%.2f)%s\n", v[0], v[1], v[2], o[0], o[1], o[2], k, applied_logged ? "" : " [first time: the scaling applies]"); }
        applied_logged = true;
    } else if (test_n > 0 && nz && !same_as_ours) {
        static int nlog2 = 0;
        if (nlog2 < 12) { ++nlog2; std::fprintf(stderr, "[skyo-shake] camera mode %u (not first person) or 100%%: shake vector %.4f %.4f %.4f left as is\n", cam, v[0], v[1], v[2]); }
    }
}
extern "C" int64_t skyo_vr_eye_hook(int phase, uint8_t *ram, uint32_t record, SkyoTerrainFn terrain, void *ctx) {
    using namespace skyovr;
    if (!skyo_vr_enabled() || !ram) return 0;
    const bool hand = allmodes() && steer_enabled();   // all-views steering: the cave words stay 0 (the game's LookAt makes the exact unsteered matrices), the head angles are applied here after the build
    if (phase == 0) {
        skyo::wind::tick(ram, g_frame);   // B218 SKYO_WIND: the wind on the aircraft, once per game step (read only)
        skyo::landing::tick(ram, g_frame);   // SKYO_LANDING_GUIDE: the guide's rules, once per game frame (nothing unless the switch is on)
        skyo::sports::flight_step(ram, g_frame, terrain, ctx);   // B65 SKYO_SPORTS_MODEL: the Sports Model's attitude and velocity, once per game step (nothing unless the switch is on)
        g_used_a = hand ? g_req_a : 0.0f, g_used_b = hand ? g_req_b : 0.0f;
        g_used_fwd = 0.0f, g_used_seatfwd = 0.0f, g_used_up = 0.0f, g_used_seatup = 0.0f;
        shake_fp_scale(ram, record);   // B125: first-person shake weaker (SKYO_SHAKE_FP_PCT / SKYO_VR_SHAKE_FP_PCT); SKYO_SHAKE_TEST=N test aid
        rig_offset_eye(ram, record, terrain, ctx);
        return 0;
    }
    ++g_build_cnt;
    std::memcpy(g_unst, ram + kView, 64);
    std::memcpy(g_unst_t, ram + kViewT, 64);
    if (g_t_state == 0) {   // is 0x579FC0 the transpose of 0x57A600 (steering and the unsteered view of a frozen screen need both)?
        float m = 0;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) m = std::fmax(m, std::fabs(g_unst[i * 4 + j] - g_unst_t[j * 4 + i]));
        g_t_state = m < 1e-4f ? 1 : -1;
        std::fprintf(stderr, "[skyo-vr] 0x579FC0 vs 0x57A600 after the first flight-loop camera build: max |M - transpose(M')| = %.2g -> %s\n", m,
                     g_t_state == 1 ? "transpose (both are steered / restored together)" : "NOT the transpose: head steering of the flight-loop camera is OFF (use SKYO_VR_STEER_ALLMODES=0)");
    }
    g_used_lock_on = 0;
    if (hand && g_t_state == 1 && vl_enabled()) vl_build(ram);   // B25: may replace g_used_a / g_used_b (the head direction seen from the plane camera) and sets the lock rotation for the renderer
    if (hand && g_t_state == 1 && (std::fabs(g_used_a) + std::fabs(g_used_b) > 0.0f)) {
        float st[16];
        steer_view(g_unst, g_used_a, g_used_b, st);
        std::memcpy(ram + kView, st, 64);
        float stt[16];
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j) stt[i * 4 + j] = st[j * 4 + i];
        std::memcpy(ram + kViewT, stt, 64);
    } else {
        g_used_a = g_used_b = 0.0f;
    }
    if (hand && g_t_state == 1) pullback_after_build(ram); else g_pb_last = false;   // SKYO_VR_PULLBACK (default off)
    std::memcpy(g_steered, ram + kView, 64);
    g_have_steered = true;
    g_frozen = 0;
    show_plane_after_build(ram, record);   // SKYO_VR_SHOW_PLANE (test)
    hide_pilot_after_build(ram);           // SKYO_VR_HIDE_PILOT (on with SHOW_PLANE)
    hp_after_build(ram);                   // B24 SKYO_VR_HIDE_PARTS
    return 0;
}

extern "C" int skyo_vr_in_flight() { return skyovr::g_fl_state; }   // SKYO_HOTAS
extern "C" float skyo_vr_sports_size() { return skyo::sports::g_warp_size.load(); }   // B95
extern "C" float skyo_vr_sports_glow() { return skyo::sports::g_warp_glow.load(); }   // B67
extern "C" float skyo_vr_speed_cap() { return skyo::sports::g_speed_cap.load(); }   // B66
extern "C" int skyo_vr_probe_xr_pop() { return skyo::probe::pop_xr(); }   // B150 SKYO_INPUT_PROBE (read only)
extern "C" int skyo_vr_probe_options_open() { return skyo::opt::g_open.load() ? 1 : 0; }
extern "C" void skyo_vr_request_recentre() { skyovr::g.recentre_req.store(1); std::fprintf(stderr, "[skyo-vr] recentre requested by a HOTAS button (same as F9)\n"); }   // B66

// ---- SKYO_FLAT (docs\FLAT_MODE.md): the runtime's host code and GS thread talk to the flat renderer through these
extern "C" int skyo_flat_enabled(void) { return skyovr::flat::Settings::get().on ? 1 : 0; }
extern "C" void skyo_flat_window_size(int *w, int *h) {
    const skyovr::flat::Settings &s = skyovr::flat::Settings::get();
    if (w) *w = s.win_w;
    if (h) *h = s.win_h;
}
extern "C" void skyo_flat_window_handle(void *hwnd, void *hinstance, int w, int h) {
    skyovr::g_flat.win_w = w, skyovr::g_flat.win_h = h;
    skyovr::g_flat.hinst = hinstance;
    skyovr::g_flat.hwnd = hwnd;
    std::fprintf(stderr, "[skyo-flat] window handle received: %p, %d x %d\n", hwnd, w, h);
}
#ifndef _WIN32
// Linux (B181): the window's size after a resize, 0 x 0 while minimised (vr_host_sdl.h; Wayland's surface does not report a size itself)
extern "C" void skyo_flat_window_resized(int w, int h) { skyovr::g_flat.win_w = w, skyovr::g_flat.win_h = h; }
#endif
extern "C" int skyo_flat_picture_in(const uint32_t *rgba, uint32_t w, uint32_t h, uint32_t tag) {
    if (skyovr::g_started.load() && skyovr::g.state.load() == skyovr::kFailed) {   // the flat renderer could not start (or died): the host shows PNR's picture itself
        if (static const char *to = std::getenv("SKYO_VR_TEST_FAIL_DUMP"); to && *to && rgba && w && h && w <= 4096 && h <= 4096) {   // TEST ONLY (B284): the host's picture, one in 120, overwritten
            static unsigned n = 0;
            if (n++ % 120 == 0) if (std::FILE *f = std::fopen(to, "wb")) { std::fprintf(f, "P6\n%u %u\n255\n", w, h); for (std::uint32_t i = 0; i < w * h; ++i) std::fwrite(&rgba[i], 1, 3, f); std::fclose(f); }
        }
        return 0;
    }
    if (!rgba || !w || !h || w > 4096 || h > 4096) return 1;
    skyovr::g_flat.pic.put(rgba, w, h, tag);
    return 1;
}
extern "C" int skyo_flat_skip3d(uint64_t field) {
    using namespace skyovr;
    if (g_started.load() && g.state.load() == kFailed) return 0;   // B284: our renderer is gone: the game's picture is what is shown (flat window, or the desktop window in VR), so it draws its 3D world again
    if (!flat::Settings::get().on) return 1;   // the VR build: as before (SKYO_VR_SKIP_GS3D alone decides)
    const bool want = g_flat.skip_want.load(std::memory_order_acquire);
    g_flat.hist.note(field, want);
    g_flat.asked_field.store(field, std::memory_order_relaxed);
    if (want) ++g_flat.skip_fields; else ++g_flat.draw_fields;
    return want ? 1 : 0;
}

static int pad_filter_inner(uint16_t *buttons, uint8_t *axes, uint64_t frame) {   // the right stick / L3 / R3 part (before B24 this was skyo_vr_pad_filter)
    using namespace skyovr;
    if (!skyo_vr_enabled() || !buttons || !axes) return 0;
    const RigCfg &c = rig_cfg();
    if (!c.stick_cam && !c.scale_live) return 0;
    static std::uint64_t last_frame = ~0ull;
    static bool have_last = false;
    static std::uint16_t last_b = 0;
    static std::uint8_t last_x = 0, last_y = 0;
    float rx = (static_cast<int>(axes[0]) - 128) / 127.0f, ry = (static_cast<int>(axes[1]) - 128) / 127.0f;
    bool l3 = (*buttons & 2u) != 0;
    {   // test only: SKYO_VR_STICK_TEST_NOPAD=1 = the pad's own right stick and L3 count for nothing outside the scripted segments (the recordings of the owner carry his own stick and hat moves)
        static const bool nopad = env_on("SKYO_VR_STICK_TEST_NOPAD", false);
        if (nopad) rx = ry = 0.0f, l3 = false;
    }
    for (const StickSeg &sg : c.script)
        if (frame >= sg.from && frame <= sg.to) rx = sg.rx, ry = sg.ry, l3 = sg.l3;
    const float rxd = dead(rx, c.dz), ryd = dead(ry, c.dz);   // ry > 0 = down
    const double dt = last_frame == ~0ull ? 1.0 / 60.0 : std::fmin(0.1, static_cast<double>(frame - last_frame) / 60.0);
    last_frame = frame;
    const bool uni_any = cam_unified() && c.stick_cam && flat::StickCfg::get().mode != 2;   // B125: L3 + stick is zoom / height now; the VR world-size and fog-edge shortcuts are gone (PC OPTIONS > VR > WORLD SCALE and the fog rows have them)
    const bool size_old = c.scale_live && l3;
    const bool size_mode = size_old && !uni_any;
    if (size_mode && ryd != 0.0f) {   // world size: stick up = bigger
        const float before = world_scale();
        const float after = std::fmax(0.5f, std::fmin(2.0f, before * std::exp(-ryd * c.scale_rate * static_cast<float>(dt))));
        if (after != before) {
            g_world_scale.store(after);
            static std::uint64_t last_log = 0;
            if (frame - last_log >= 30) std::fprintf(stderr, "[skyo-vr] world size now %.3f m per game unit (was %.3f; L3 + right stick up/down, field %llu)\n", after, before, static_cast<unsigned long long>(frame)), last_log = frame;
        }
    }
    if (size_mode && rxd != 0.0f && fog_edge()) {   // L3 + right stick left / right = fog start / end together (x0.97 / x1.03 per 1/10 s at full deflection)
        fog_edge_init();
        const float s0 = g_fog_start.load(), e0 = g_fog_end.load(), f = std::exp(rxd * 0.3f * static_cast<float>(dt));
        const float far_m = fog_far_m();
        const float e1 = std::fmin(far_m, e0 * f), s1 = std::fmax(200.0f, std::fmin(e1 - 1.0f, s0 * f));
        if (e1 != e0 || s1 != s0) {
            g_fog_start.store(s1), g_fog_end.store(e1);
            static std::uint64_t last_log = 0;
            if (frame - last_log >= 30) std::fprintf(stderr, "[skyo-vr] fog edge start %.0f end %.0f (L3 + right stick left/right, field %llu)\n", s1, e1, static_cast<unsigned long long>(frame)), last_log = frame;
        }
    }
    g_stick_x = size_mode || !c.stick_cam ? 0.0f : rxd;
    g_stick_y = size_mode || !c.stick_cam ? 0.0f : ryd;
    const bool fmap = fmap_on();
    if (fmap || uni_any) {   // skyo_flat4 flat mapping: own dead zone, a gentle curve, and a low-pass so that the digital sources (keys I J K L, the HOTAS hat: full deflection) ramp up and down instead of jumping
        const flat::StickCfg &fc = flat::StickCfg::get();
        auto shape = [&](float v) { const float d = dead(v, static_cast<float>(fc.dz)); return d == 0.0f ? 0.0f : std::copysign(std::pow(std::fabs(d), static_cast<float>(fc.curve)), d); };
        static float sx = 0.0f, sy = 0.0f;
        const float k = fc.tau > 1e-4 ? 1.0f - std::exp(-static_cast<float>(dt) / static_cast<float>(fc.tau)) : 1.0f;
        sx += (shape(rx) - sx) * k, sy += (shape(ry) - sy) * k;
        if (std::fabs(sx) < 1e-3f) sx = 0.0f;
        if (std::fabs(sy) < 1e-3f) sy = 0.0f;
        g_u_x = sx, g_u_y = sy, g_u_l3 = l3;   // B125: the same shaped stick for the unified outside views (flat and VR)
        if (fmap) {
            g_fs_x = sx, g_fs_y = sy, g_fs_l3 = l3;
            g_stick_x = sx, g_stick_y = l3 ? 0.0f : sy, g_stick_d = l3 ? sy : 0.0f;   // L3 held: up / down = the distance (left / right still orbits)
        }
    }
    {   // R3 click (bit 0x4, as L3 is 0x2) = view reset to the defaults (distance, height, orbit, first-person offset), on the press only, never while L3 holds the world size
        static bool r3_last = false;
        static unsigned long long r3_test = ~0ull;
        static bool r3_init = false;
        if (!r3_init) { r3_init = true; if (const char *t = std::getenv("SKYO_VR_STICK_TEST_R3")) r3_test = std::strtoull(t, nullptr, 10); }   // test only: a scripted press at this field
        const bool r3 = c.stick_cam && ((*buttons & 4u) != 0 || frame == r3_test);
        if (r3 && !r3_last && !l3) {
            for (ModeOff &m : g_off) m = ModeOff{};
            skyo::sports::g_r3_req = true;   // B74 SKYO_SPORTS_R3SNAP: the Sports Model's chase point goes back behind the craft too (taken at its next step; ignored when it does not fly)
            g_look_a = g_look_b = 0.0f, ++g_fs_resets;   // skyo_flat4: first person looks straight ahead at once
            if (fog_edge()) { float fs, fe; fog_edge_defaults(&fs, &fe); g_fog_start.store(fs), g_fog_end.store(fe); std::fprintf(stderr, "[skyo-vr] fog edge start %.0f end %.0f (R3 reset to defaults)\n", fs, fe); }
            std::fprintf(stderr, "[skyo-vr] view reset at field %llu (R3: distance, height, orbit and first-person offset back to the defaults)\n", static_cast<unsigned long long>(frame));
        }
        r3_last = r3;
    }
    std::uint16_t nb = *buttons;
    std::uint8_t n0 = axes[0], n1 = axes[1];
    if (c.stick_cam) n0 = n1 = 0x80, nb = static_cast<std::uint16_t>(nb & ~4u);   // R3 and the right stick are ours
    if (size_old && (c.l3_always || ryd != 0.0f)) nb = static_cast<std::uint16_t>(nb & ~2u);   // L3 does not reach the game while it holds the world size
    if (fmap) nb = static_cast<std::uint16_t>(nb & ~2u);   // skyo_flat4: L3 (the distance modifier) never reaches the game; the game has no use for it in flight
    *buttons = nb, axes[0] = n0, axes[1] = n1;
    const bool changed = !have_last || nb != last_b || n0 != last_x || n1 != last_y;
    have_last = true, last_b = nb, last_x = n0, last_y = n1;
    return changed ? 1 : 0;
}

// B24: the hide-parts toggle. Gamepad: a SHORT press of L3 (down and up within 0.7 s, the right stick not moved meanwhile: L3 + right stick stays world size / fog edge; the game does not read L3, and it never sees it with
// SKYO_VR_HIDE_PARTS on). HOTAS: map a free button to l3 in hotas.ini (button4 = l3). Keyboard: F7 (GetAsyncKeyState, works without window focus). Test: SKYO_VR_HIDE_PARTS_TEST=<field>[,<field>...] = a press at those fields.
#ifdef _WIN32
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState(int vKey);
#endif

// B25: the view lock controls. A press does something only in first person flight (camera mode 2, flight loop running); elsewhere nothing happens (and nothing is swallowed).
//   gamepad: hold L3 + D-pad LEFT = horizon lock, L3 + D-pad RIGHT = pitch lock (the D-pad is swallowed while L3 is held in first person; the game never sees L3 with hide parts on). HOTAS: hotas.ini names
//   horizon_lock / pitch_lock send exactly those two buttons together. Keys F3 / F4 (GetAsyncKeyState, any window focus; SKYO_VR_HORIZON_LOCK_KEY / SKYO_VR_PITCH_LOCK_KEY = virtual-key code, 0 = none).
//   Test: SKYO_VR_VIEW_LOCK_TEST=<field>:<h|p>[,...] toggles at those fields. The state is kept in the settings file (SKYO_VR_VIEW_LOCK_FILE, default skyo_vr_viewlock.ini in the working directory).
extern "C" __attribute__((weak)) int skyo_replay_active() { return 0; }   // the runtime defines the real one (system.cpp)
namespace skyovr {
namespace {
std::atomic<bool> g_lt_button{false};   // B151: the lightning switch from a gamepad button (taken at the next vblank)
bool g_vl_combo = false;   // set while L3 + a lock direction is held: the hide-parts short-press must not fire
// B151: an action that was given a button of its own no longer answers its old chord of the live gamepad (a replay's words and the keyboard / HOTAS keep it)
bool pad_moved(int action, unsigned chord_bits) { return skyo::padmap::chord_moved(action, static_cast<std::uint16_t>(chord_bits), skyo_replay_active() != 0); }
bool vl_first_person() { return g_vl_mode.load() == 2 && g_fl_state != 0; }
void vl_toggle(int which, const char *how, std::uint64_t field) {   // 0 = horizon, 1 = pitch
    if (!vl_enabled()) return;
    if (!vl_first_person()) {
        static std::uint64_t last = 0;
        if (field - last > 60) std::fprintf(stderr, "[skyo-vr] view lock: %s ignored at field %llu (only in first person flight; camera mode %d)\n", how, static_cast<unsigned long long>(field), g_vl_mode.load());
        last = field;
        return;
    }
    std::atomic<bool> &w = which == 0 ? g_vl_h : g_vl_p;
    w = !w.load();
    std::fprintf(stderr, "[skyo-vr] view lock: %s %s by %s at field %llu (now horizon lock %s, pitch lock %s; eases over 0.3 s)\n", which == 0 ? "HORIZON lock" : "PITCH lock", w.load() ? "ON" : "off", how, static_cast<unsigned long long>(field),
                 g_vl_h.load() ? "ON" : "off", g_vl_p.load() ? "ON" : "off");
    vl_save();
}
// returns 1 when it removed bits from the pad word
int vl_pad(std::uint16_t *buttons, std::uint64_t frame) {
    static bool init = false, h_last = false, p_last = false, kh_last = false, kp_last = false;
    static int vk_h = 0x72, vk_p = 0x73;   // F3, F4
    static std::vector<std::pair<unsigned long long, char>> tests;
    g_vl_combo = false;
    if (!vl_enabled()) return 0;
    if (!init) {
        init = true;
        vl_init();
        if (const char *k = std::getenv("SKYO_VR_HORIZON_LOCK_KEY")) vk_h = std::atoi(k);
        if (const char *k = std::getenv("SKYO_VR_PITCH_LOCK_KEY")) vk_p = std::atoi(k);
        if (const char *t = std::getenv("SKYO_VR_VIEW_LOCK_TEST"))
            for (const char *q = t; *q;) {
                char *end = nullptr;
                const unsigned long long v = std::strtoull(q, &end, 10);
                if (end == q || *end != ':') break;
                const char c = end[1];
                if (c == 'h' || c == 'p') tests.push_back({v, c});
                q = end + 2;
                while (*q == ',' || *q == ' ') ++q;
            }
        if (!tests.empty()) std::fprintf(stderr, "[skyo-vr] SKYO_VR_VIEW_LOCK_TEST: %zu scripted presses\n", tests.size());
    }
    const bool l3 = (*buttons & 2u) != 0, left = (*buttons & 0x80u) != 0, right = (*buttons & 0x20u) != 0;
    const bool ch = l3 && left, cp = l3 && right;
    int swallowed = 0;
    const bool ch_on = ch && !pad_moved(skyo::padmap::kHorizon, 0x82u), cp_on = cp && !pad_moved(skyo::padmap::kPitch, 0x22u);
    if (ch_on && !h_last) vl_toggle(0, "gamepad L3 + D-pad left / HOTAS horizon_lock", frame);
    if (cp_on && !p_last) vl_toggle(1, "gamepad L3 + D-pad right / HOTAS pitch_lock", frame);
    h_last = ch, p_last = cp;
    if ((ch || cp) && vl_first_person()) {
        g_vl_combo = true;
        if (ch_on || cp_on) *buttons = static_cast<std::uint16_t>(*buttons & ~0xA0u), swallowed = 1;   // the game does not see LEFT / RIGHT while L3 is held in first person
    }
    if (vk_h) { const bool k = (GetAsyncKeyState(vk_h) & 0x8000) != 0; if (k && !kh_last) vl_toggle(0, "the key F3", frame); kh_last = k; }
    if (vk_p) { const bool k = (GetAsyncKeyState(vk_p) & 0x8000) != 0; if (k && !kp_last) vl_toggle(1, "the key F4", frame); kp_last = k; }
    for (const auto &t : tests) if (frame == t.first) vl_toggle(t.second == 'h' ? 0 : 1, "the scripted test press", frame);
    return swallowed;
}

// SKYO_VR_SMOOTH live toggle (docs\SMOOTH_MOTION.md): off -> interpolate -> extrapolate -> off. Keyboard F6 (any window focus; SKYO_VR_SMOOTH_KEY = virtual-key code, 0 = none) and, in first person flight,
// the gamepad chord L3 + D-pad UP (the D-pad up is swallowed while L3 is held there). SKYO_VR_SMOOTH_KEYS=0 = no live toggle. F8 is the runtime's quick load, F9 the recentre, F7 hide parts, F3 / F4 view locks.
void smooth_cycle(const char *how, std::uint64_t field) {
    std::atomic<int> &m = smooth::mode_atomic();
    const int nm = (m.load() + 1) % 3;
    m = nm;
    std::fprintf(stderr, "[skyo-smooth] %s: mode %s (%d) at field %llu\n", how, nm == 0 ? "OFF" : nm == 1 ? "INTERPOLATE" : "EXTRAPOLATE", nm, static_cast<unsigned long long>(field));
}
int smooth_pad(std::uint16_t *buttons, std::uint64_t frame) {
    if (!smooth::available() || !smooth::keys_enabled()) return 0;
    static bool init = false, c_last = false, k_last = false;
    static int vk = 0x75;   // F6
    if (!init) {
        init = true;
        if (const char *k = std::getenv("SKYO_VR_SMOOTH_KEY")) vk = std::atoi(k);
        std::fprintf(stderr, "[skyo-smooth] live toggle: key %s (Shift + that key: outside views on / off, SKYO_VR_SMOOTH_OUTSIDE now %d) | gamepad L3 + D-pad UP in first person | SKYO_VR_SMOOTH_KEYS=0 turns it off | start mode %d (SKYO_VR_SMOOTH)\n", vk ? "F6 (virtual-key code 117; SKYO_VR_SMOOTH_KEY changes it)" : "none", smooth::outside_on() ? 1 : 0, smooth::mode_atomic().load());
    }
    int swallowed = 0;
    {   // SKYO_VR_SMOOTH_SCRIPT=<frame>:<cycle|outside>[,...] (test only): the same two actions as F6 and Shift + F6, at the given emulation frames (for hidden-window replays; the key polling itself is not exercised)
        static std::vector<std::pair<std::uint64_t, int>> sc;
        static bool parsed = false;
        if (!parsed) {
            parsed = true;
            if (const char *e = std::getenv("SKYO_VR_SMOOTH_SCRIPT"))
                for (const char *c = e; *c;) {
                    char *end = nullptr;
                    const unsigned long long f = std::strtoull(c, &end, 10);
                    if (end == c || *end != ':') break;
                    const bool ou = !std::strncmp(end + 1, "outside", 7);
                    sc.push_back({f, ou ? 1 : 0});
                    c = end + 1;
                    while (*c && *c != ',') ++c;
                    if (*c == ',') ++c;
                }
        }
        static std::size_t next = 0;
        while (next < sc.size() && frame >= sc[next].first) {
            if (sc[next].second) {
                const int nv = smooth::outside_on() ? 0 : 1;
                smooth::outside_atomic().store(nv);
                std::fprintf(stderr, "[skyo-smooth] (test script) outside views %s at field %llu (SKYO_VR_SMOOTH_OUTSIDE)\n", nv ? "ON" : "OFF", static_cast<unsigned long long>(frame));
            } else {
                smooth_cycle("(test script) the key F6", frame);
            }
            ++next;
        }
    }
    const bool chord = (*buttons & 2u) != 0 && (*buttons & 0x10u) != 0 && vl_first_person();
    const bool chord_on = chord && !pad_moved(skyo::padmap::kSmooth, 0x12u);
    if (chord_on && !c_last) smooth_cycle("gamepad L3 + D-pad up", frame);
    c_last = chord;
    if (chord) g_vl_combo = true;
    if (chord_on) *buttons = static_cast<std::uint16_t>(*buttons & ~0x10u), swallowed = 1;
    if (vk) {
        const bool k = (GetAsyncKeyState(vk) & 0x8000) != 0;
        if (k && !k_last) {
            if (GetAsyncKeyState(0x10) & 0x8000) {   // Shift + F6: smooth motion in the outside views (chase and the others) on / off (docs\SMOOTH_OUTSIDE.md)
                const int nv = smooth::outside_on() ? 0 : 1;
                smooth::outside_atomic().store(nv);
                std::fprintf(stderr, "[skyo-smooth] Shift + the key F6: outside views %s at field %llu (SKYO_VR_SMOOTH_OUTSIDE)\n", nv ? "ON" : "OFF", static_cast<unsigned long long>(frame));
            } else {
                smooth_cycle("the key F6", frame);
            }
        }
        k_last = k;
    }
    return swallowed;
}
// The new picture work, live (docs\NEXT_BUILD.md): key Home or the gamepad chord L3 + D-pad DOWN (in flight) = birds + rain + new sea all on / all off; key End = the new sea alone.
// The blending space (SKYO_VR_GAMMA_BLEND) is chosen with the swapchain at start and cannot be switched live: it stays as it was started (every log line says so). The keys exist only when
// some of the switches is on, in the skyo_next build, or with SKYO_VR_PIC_KEYS=1; SKYO_VR_PIC_KEYS=0 removes them. SKYO_VR_PIC_KEY / SKYO_VR_SEA_KEY = virtual-key code (0 = none).
void pic_log(const std::string &how, std::uint64_t field) {
    PicState &p = pic();
    std::fprintf(stderr, "[skyo-pic] %s at field %llu: birds %s, rain %s, new sea %s | blending in gamma space: %s, fixed at start (it cannot be switched live)\n", how.c_str(), static_cast<unsigned long long>(field),
                 p.keep.load() ? "ON" : "off", p.rain.load() ? "ON" : "off", p.sea.load() ? "ON" : "off", p.gamma ? "ON" : "off");
}
void pic_all(const char *how, std::uint64_t field) {
    PicState &p = pic();
    const bool sea_ok = g_sea2_active.load();
    const bool on = !(p.keep.load() || p.rain.load() || (sea_ok && p.sea.load()));
    p.keep = on, p.rain = on;
    if (sea_ok) p.sea = on;
    else if (on) std::fprintf(stderr, "[skyo-pic] the new sea has no resources in this run (no far land?): only birds and rain switch\n");
    pic_log(std::string(how) + (on ? ": NEW PICTURE ON" : ": NEW PICTURE OFF (the old look)"), field);
}
void pic_sea(const char *how, std::uint64_t field) {
    PicState &p = pic();
    if (!g_sea2_active.load()) { std::fprintf(stderr, "[skyo-pic] %s at field %llu: the new sea has no resources in this run: ignored\n", how, static_cast<unsigned long long>(field)); return; }
    p.sea = !p.sea.load();
    pic_log(std::string(how) + (p.sea.load() ? ": NEW SEA ON" : ": NEW SEA OFF (the game's own sea)"), field);
}
int pic_pad(std::uint16_t *buttons, std::uint64_t frame) {
    if (!pic().avail) return 0;
    static bool init = false, c_last = false, k_last = false, s_last = false;
    static std::vector<std::pair<unsigned long long, char>> tests;   // SKYO_VR_PIC_TEST="frame:a,frame:s,...": scripted presses for replays (a = new picture as a whole, s = sea alone)
    static int vk_all = 0x24, vk_sea = 0x23;   // Home, End
    if (!init) {
        init = true;
        if (const char *k = std::getenv("SKYO_VR_PIC_KEY")) vk_all = std::atoi(k);
        if (const char *k = std::getenv("SKYO_VR_SEA_KEY")) vk_sea = std::atoi(k);
        std::fprintf(stderr, "[skyo-pic] live toggles: new picture (birds + rain + new sea) = key %s or gamepad L3 + D-pad DOWN in flight | new sea alone = key %s | SKYO_VR_PIC_KEYS=0 removes them\n",
                     vk_all ? "Home (virtual-key code 36; SKYO_VR_PIC_KEY changes it)" : "none", vk_sea ? "End (virtual-key code 35; SKYO_VR_SEA_KEY changes it)" : "none");
        pic_log("start state", frame);
        if (const char *t = std::getenv("SKYO_VR_PIC_TEST"))
            for (const char *q = t; *q;) {
                char *end = nullptr;
                const unsigned long long v = std::strtoull(q, &end, 10);
                if (end == q || *end != ':') break;
                if (end[1] == 'a' || end[1] == 's') tests.push_back({v, end[1]});
                q = end + 2;
                while (*q == ',' || *q == ' ') ++q;
            }
        if (!tests.empty()) std::fprintf(stderr, "[skyo-pic] SKYO_VR_PIC_TEST: %zu scripted presses\n", tests.size());
    }
    int swallowed = 0;
    const bool chord = (*buttons & 2u) != 0 && (*buttons & 0x40u) != 0 && g_fl_state == 1;
    const bool chord_on = chord && !pad_moved(skyo::padmap::kPicture, 0x42u);
    if (chord_on && !c_last) pic_all("gamepad L3 + D-pad down", frame);
    c_last = chord;
    if (chord) g_vl_combo = true;
    if (chord_on) *buttons = static_cast<std::uint16_t>(*buttons & ~0x40u), swallowed = 1;
    if (vk_all) { const bool k = (GetAsyncKeyState(vk_all) & 0x8000) != 0; if (k && !k_last) pic_all("the key Home", frame); k_last = k; }
    if (vk_sea) { const bool k = (GetAsyncKeyState(vk_sea) & 0x8000) != 0; if (k && !s_last) pic_sea("the key End", frame); s_last = k; }
    for (const auto &t : tests) if (frame == t.first) { if (t.second == 'a') pic_all("the scripted test press", frame); else pic_sea("the scripted test press", frame); }
    return swallowed;
}

// ---- SKYO_CLOCK_CTL (docs\GAME_CLOCK.md): a day / night clock control. The game's clock is the float 0x284324 (seconds of the day); the game derives light, sky, fog, sea and objects from it every field.
// We write our own clock T there once per flight vblank (then T += speed / 59.94) after the player's first key press; nothing is written before that. The rate word 0x284304 and the weather words are NEVER written.
// Keys: Page Up faster / Page Down slower along stop, 1x, 60x, 600x, 3600x; Insert = one hour later (eased over about 1 s); Delete = back to the mission's own time (written once, then we stop writing).
// A shadow M of the mission's own clock is kept (before each write: the word equals what we wrote plus the rate = the game stepped it, M += rate; else a script set it, M = the word). Off again on a new mission / retry
// (the clock word at flight re-entry is not what we left, apart from the game's own steps during the gap); T holds in pause (nothing is written outside flight). Default: on in skyo_flat4 (flat) and in the VR builds skyo_vr / skyo_next3, off elsewhere.
constexpr std::uint32_t kClock = 0x284324, kClockRate = 0x284304;
bool ck_cfg() {
    static const bool on = [] {
        const char *v = std::getenv("SKYO_CLOCK_CTL");
        const bool o = v && *v ? !(v[0] == '0' && !v[1]) : (flat::Settings::get().on ? SKYO_FLAT4_BUILD_ON : SKYO_HITCH_BUILD_ON);
        std::fprintf(stderr, "[skyo-clock] SKYO_CLOCK_CTL=%d%s: %s\n", o ? 1 : 0, v && *v ? " (env)" : " (default)", o ? "Page Up / Page Down = clock speed (stop, 1x, 60x, 600x, 3600x), Insert = one hour later, Delete = the mission's own time again; nothing is written until the first key" : "off");
        return o;
    }();
    return on;
}
struct ClockState {
    bool active = false, was_flight = false, have_w = false;
    double T = 0, M = 0, last_w = 0, pend = 0, speed = 0;
    int idx = 0;
    std::uint64_t gap = 0, writes = 0, last_log = 0;
    std::vector<int> ev;   // 1 faster, 2 slower, 3 hour later, 4 back to the mission
    bool tod_dirty = false;   // B79: an event of this round changed the time of day itself (3 hour later, 4 mission time): in the pause the clock word is written at once and the game's light function runs once (SKYO_OPT_LIVE)
} g_ck;
std::atomic<bool> g_light_req{false};   // B79: set by clock_vblank_inner in the pause; the pause loop's cave (system call 0xE4, tools\pnr_patches\pause_cave) takes it: skyo_vr_pause_step
const double kCkSpeeds[5] = {0.0, 1.0, 60.0, 600.0, 3600.0};
double ck_wrap(double x) { x = std::fmod(x, 86400.0); if (x < 0) x += 86400.0; if (!(x >= 0.0 && x < 86400.0)) x = 0.0; return x; }
void ck_fmt(double t, char *b, std::size_t n) { const int s = static_cast<int>(ck_wrap(t)); std::snprintf(b, n, "%02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); }
#ifdef _WIN32
extern "C" __declspec(dllimport) void *__stdcall GetForegroundWindow();
extern "C" __declspec(dllimport) unsigned long __stdcall GetWindowThreadProcessId(void *, unsigned long *);   // B193
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId();
#endif
void clock_pad(std::uint64_t frame) {
    if (!ck_cfg()) return;
    static bool init = false;
    static bool last[4] = {false, false, false, false};
    static std::vector<std::pair<unsigned long long, int>> tests;   // SKYO_CLOCK_TEST="field:pu|pd|ins|del,..." (scripted presses for replays)
    static std::size_t next = 0;
    if (!init) {
        init = true;
        if (const char *t = std::getenv("SKYO_CLOCK_TEST"))
            for (const char *q = t; *q;) {
                char *e = nullptr;
                const unsigned long long f = std::strtoull(q, &e, 10);
                if (e == q || *e != ':') break;
                int k = !std::strncmp(e + 1, "pu", 2) ? 1 : !std::strncmp(e + 1, "pd", 2) ? 2 : !std::strncmp(e + 1, "ins", 3) ? 3 : !std::strncmp(e + 1, "del", 3) ? 4 : 0;
                if (k) tests.push_back({f, k});
                q = e + 1;
                while (*q && *q != ',') ++q;
                if (*q == ',') ++q;
            }
        if (!tests.empty()) std::fprintf(stderr, "[skyo-clock] SKYO_CLOCK_TEST: %zu scripted presses\n", tests.size());
    }
    while (next < tests.size() && frame >= tests[next].first) g_ck.ev.push_back(tests[next++].second);
    const bool flat_on = flat::Settings::get().on;
    // flat: only while our window has the focus (the window of the game); VR: any focus, as the other VR keys
#ifdef _WIN32
    if (flat_on && (!g_flat.hwnd || GetForegroundWindow() != g_flat.hwnd)) { for (bool &b : last) b = false; return; }
#else
    if (flat_on && !skyo_window_focused()) { for (bool &b : last) b = false; return; }
#endif
    const int vks[4] = {0x21, 0x22, 0x2D, 0x2E};   // Page Up, Page Down, Insert, Delete
    for (int i = 0; i < 4; ++i) {
        const bool k = (GetAsyncKeyState(vks[i]) & 0x8000) != 0;
        if (k && !last[i]) g_ck.ev.push_back(i + 1);
        last[i] = k;
    }
}
// the events (keys 1..4; the PC OPTIONS menu sends 11..14 = the same numbers + 10, only for the log line). In flight at the vblank, and in the pause while the menu opened from it is open (state only: nothing is written to the
// game's clock but the Delete write of the mission's own time; the held time T is written when the flight goes on, so the clock never runs in the pause).
void ck_events(std::uint64_t frame, std::uint8_t *ram, double rate) {
    ClockState &c = g_ck;
    for (int e0 : c.ev) {
        char b[16];
        const bool menu = e0 >= 10;
        const int e = e0 % 10;
        const char *src = menu ? (e == 1 ? "menu: faster" : e == 2 ? "menu: slower" : "menu: one hour later") : (e == 1 ? "Page Up" : e == 2 ? "Page Down" : "Insert");
        if (e == 4) {
            if (c.active) {
                wr<float>(ram, kClock, static_cast<float>(c.M));
                c.active = false, c.pend = 0, c.tod_dirty = true;
                ck_fmt(c.M, b, sizeof b);
                std::fprintf(stderr, "[skyo-clock] field %llu: %s: back to the mission's own time %s (written once, we stop writing)\n", static_cast<unsigned long long>(frame), menu ? "menu: MISSION TIME" : "Delete", b);
            }
            continue;
        }
        if (!c.active) {
            c.active = true, c.T = c.M, c.have_w = false;
            c.idx = e == 1 ? 2 : e == 2 ? 1 : 0;
            c.speed = e == 3 ? std::fabs(rate) * 59.94 : kCkSpeeds[c.idx];
            if (e == 3) { c.idx = 0; for (int i = 0; i < 5; ++i) if (std::fabs(kCkSpeeds[i] - c.speed) < std::fabs(kCkSpeeds[c.idx] - c.speed)) c.idx = i; }
        } else if (e == 1) { c.idx = std::min(4, c.idx + 1), c.speed = kCkSpeeds[c.idx]; }
        else if (e == 2) { c.idx = std::max(0, c.idx - 1), c.speed = kCkSpeeds[c.idx]; }
        if (e == 3) c.pend += 3600.0, c.tod_dirty = true;
        ck_fmt(c.T, b, sizeof b);
        std::fprintf(stderr, "[skyo-clock] field %llu: %s: clock %s, speed %gx%s (mission's own time %.0f s)\n", static_cast<unsigned long long>(frame), src, b, c.speed, e == 3 ? ", one hour later over about 1 s" : "", c.M);
    }
    c.ev.clear();
}
void clock_vblank_inner(std::uint64_t frame, std::uint8_t *ram) {
    ClockState &c = g_ck;
    const bool fl = g_fl_state == 1;
    const double w = static_cast<double>(rd<float>(ram, kClock)), rate = static_cast<double>(rd<float>(ram, kClockRate));
    const bool wok = std::isfinite(w) && w >= 0.0 && w < 86400.0;
    if (!fl) {
        if (c.was_flight) c.gap = 0;
        c.was_flight = false, ++c.gap;
        if (!c.ev.empty()) {
            if (skyo::opt::g_open.load() && skyo::opt::g_ctx.load() == skyo::opt::kCtxPause && wok) {   // B71: the menu opened from the pause
                if (!c.active) c.M = w;
                c.tod_dirty = false;
                ck_events(frame, ram, rate);
                if (c.active && !c.have_w) c.last_w = w, c.have_w = true;   // so that the check at the flight's return sees the held mission clock, not a new mission
                if (c.tod_dirty && skyo::opt::live_on()) {   // B79 (SKYO_OPT_LIVE): the new time of day shows behind the open menu: the clock word is written now (the hour in one step, no easing), and the game's light function runs once in the pause loop (cave, 0xE4)
                    if (c.active) {
                        if (c.pend > 0.0) c.T = ck_wrap(c.T + c.pend), c.pend = 0.0;
                        wr<float>(ram, kClock, static_cast<float>(c.T));
                        c.last_w = c.T, c.have_w = true;   // the flight's return then sees our clock, as after a normal flight vblank of ours (the game steps it by `rate` once before the next check)
                    }
                    g_light_req.store(true);
                    char b[16];
                    ck_fmt(c.active ? c.T : rd<float>(ram, kClock), b, sizeof b);
                    std::fprintf(stderr, "[skyo-live] field %llu: TIME OF DAY changed in the pause: the clock word is now %s, the light function will run once in the pause loop\n", static_cast<unsigned long long>(frame), b);
                }
            } else if (!c.active) c.ev.clear();   // a key outside flight does nothing (no mission clock to start from)
        }
        return;
    }
    if (!wok) return;
    if (!c.was_flight) {   // flight (re)entered
        if (c.active) {
            double d = std::fabs(w - c.last_w);
            d = std::fmin(d, 86400.0 - d);
            if (d > std::fabs(rate) * static_cast<double>(c.gap + 8) + 1.0) {
                c.active = false, c.pend = 0, c.ev.clear();
                std::fprintf(stderr, "[skyo-clock] field %llu: a new mission or a retry (the clock is %.0f s, we left %.0f s): the control is off, the mission's own clock runs\n", static_cast<unsigned long long>(frame), w, c.last_w);
            } else {
                std::fprintf(stderr, "[skyo-clock] field %llu: flight again after %llu fields (pause): our clock goes on at %s\n", static_cast<unsigned long long>(frame), static_cast<unsigned long long>(c.gap), "the held time");
            }
        }
        c.was_flight = true;
    }
    // the mission's own time
    if (c.active && c.have_w) {
        double d = std::fabs(w - ck_wrap(c.last_w + rate));
        d = std::fmin(d, 86400.0 - d);
        if (d < 0.05) c.M = ck_wrap(c.M + rate); else c.M = w;
    } else {
        c.M = w;
    }
    ck_events(frame, ram, rate);
    if (!c.active) return;
    wr<float>(ram, kClock, static_cast<float>(c.T));
    c.last_w = c.T, c.have_w = true, ++c.writes;
    double step = c.speed / 59.94;
    if (c.pend > 0.0) { const double s = std::fmin(c.pend, 60.0); c.pend -= s, step += s; }   // 3600 s over 60 fields
    c.T = ck_wrap(c.T + step);
    if (frame - c.last_log >= 60) {
        c.last_log = frame;
        char b[16];
        ck_fmt(c.T, b, sizeof b);
        std::fprintf(stderr, "[skyo-clock] field %llu: clock %s speed %gx (mission's own time %.0f s, %llu writes)\n", static_cast<unsigned long long>(frame), b, c.speed, c.M, static_cast<unsigned long long>(c.writes));
    }
}
// B71: what the PC OPTIONS menu shows (TIME OF DAY page): published after every vblank (the time shown includes the hours still to come: T + pend)
void clock_vblank(std::uint64_t frame, std::uint8_t *ram) {
    if (!ck_cfg()) { skyo::opt::g_clk_on.store(false); return; }
    clock_vblank_inner(frame, ram);
    const float w = rd<float>(ram, kClock);
    const int act = g_ck.active ? 1 : 0, idx = g_ck.idx, sec = static_cast<int>(g_ck.active ? ck_wrap(g_ck.T + g_ck.pend) : (std::isfinite(w) ? ck_wrap(static_cast<double>(w)) : 0.0));
    const bool was_on = skyo::opt::g_clk_on.exchange(true);
    const bool ch = !was_on || act != skyo::opt::g_clk_active.load() || (act && idx != skyo::opt::g_clk_idx.load()) || (sec / 60 != skyo::opt::g_clk_sec.load() / 60);
    skyo::opt::g_clk_active.store(act), skyo::opt::g_clk_idx.store(idx), skyo::opt::g_clk_sec.store(sec);
    if (ch && skyo::opt::g_open.load()) skyo::opt::g_version.fetch_add(1);
}
}  // namespace
}  // namespace skyovr
// B79: the pause loops' draw call goes through a 4-word cave (tools\pnr_patches\pause_cave) that issues system call 0xE4 first (runtime patch skyo_pause_step.patch, kernel.cpp). 1 = the runtime runs the game's light function 0x1B1108 now (from the clock word we wrote).
extern "C" int skyo_vr_pause_step(uint8_t *ram) {
    (void)ram;
    if (!skyo::opt::live_on() || !skyovr::g_light_req.exchange(false)) return 0;
    skyo::opt::g_live_since.store(std::max<std::uint64_t>(1, skyo::opt::g_field.load()));
    std::fprintf(stderr, "[skyo-live] pause loop: the light function 0x1B1108 runs now (game field %llu): the pause fields from field %llu on are lit by the new time\n", static_cast<unsigned long long>(skyo::opt::g_field.load()), static_cast<unsigned long long>(skyo::opt::g_field.load() + 3));
    return 1;
}
namespace skyovr {
namespace {
void clock_menu_cmd(int e) { if (ck_cfg()) g_ck.ev.push_back(e + 10); }
void quit_menu_cmd() {   // B106: PC OPTIONS > GAME > QUIT GAME: as the title menu's EXIT (tools\pnr_patches\skyo_qol.patch, system call 0xE5): the memory card file is written, the program ends (the halt also stops the VR threads: skyo_vr_halt)
    ps2::flush_memory_card();
    ps2::halt("quit from PC OPTIONS");
}
struct QuitMenuHook { QuitMenuHook() { skyo::opt::g_quit_cmd = &quit_menu_cmd; } } g_quit_menu_hook;
struct ClockMenuHook { ClockMenuHook() { skyo::opt::g_clock_cmd = &clock_menu_cmd; } } g_clock_menu_hook;
}  // namespace
}  // namespace skyovr

// B69: port 2 neutral while the menu is open (a second pad reaches the game on port 2), and the ports the runtime must hand over this frame (bit 0 = port 1 even when the host changed nothing, bit 1 = port 2)
extern "C" unsigned skyo_vr_pad_menu(uint16_t *buttons2, uint8_t *axes2) { return skyo::opt::pad2(buttons2, axes2) | skyo::sports::take_force_apply(); }   // B149: the cheat's Left reaches the game even when the host's pad did not change

// B101 (SKYO_QUICKSAVE_FIX, default 1; 0 = off: no chords, no key poll, no hooks; docs\QUICKSAVE.md): quick save / quick load from the controller and, in VR, from the keyboard without the window in front.
//   L3 + L1 = quick save (on the press). L3 + R1 held 0.5 s (30 fields) = quick load (once; let go and press again for another). While L3 is held with L1 or R1 the game never sees L1 / R1 (they are its rudder), and the
//   short-L3 hide-parts toggle does not fire (g_vl_combo, as for the L3 + D-pad chords). No other chord of ours uses L1 / R1 (L3 + D-pad 4 ways, L3 + right stick, a short L3, R3 are the others).
//   VR only: F5 / F8 (not with Shift: Shift + F8 is the lightning switch) are polled with GetAsyncKeyState, as F3 / F4 / F6 / F7 are, so they work with any window in front. The window's own F5 / F8 stay; the runtime
//   takes two requests of one key within 0.3 s as one. Test only: SKYO_QUICK_PAD_TEST=<from>-<to>:<hex buttons>[,...] ORs those pad bits into the pad at those fields (L3 = 2, R3 = 4, L1 = 400, R1 = 800).
extern "C" __attribute__((weak)) void skyo_quick_request(int) {}   // the runtime defines the real one (system.cpp); the offline test harness (build_replay.sh) has none
namespace skyovr {
namespace {
bool qs_hint_on() {   // B102: SKYO_QUICKLOAD_HINT (default 1; 0 = as B101: no HOLD TO LOAD message, no let-go log lines)
    static const bool on = [] { const char *v = std::getenv("SKYO_QUICKLOAD_HINT"); return !(v && v[0] == '0' && !v[1]); }();
    return on;
}
bool qs_env_on() {
    static const bool on = [] { const char *v = std::getenv("SKYO_QUICKSAVE_FIX"); return !(v && v[0] == '0' && !v[1]); }();
    return on;
}
int quick_pad(std::uint16_t *buttons, std::uint64_t frame) {
    struct Test { unsigned long long from, to; unsigned mask; };
    static bool init = false;
    static std::vector<Test> tests;
    static bool save_last = false, load_last = false, load_fired = false, f5_last = false, f8_last = false;
    static std::uint64_t load_from = 0;
    if (!qs_env_on()) return 0;
    if (!init) {
        init = true;
        if (const char *t = std::getenv("SKYO_QUICK_PAD_TEST"))
            for (const char *q = t; *q;) {
                char *e = nullptr;
                const unsigned long long a = std::strtoull(q, &e, 10);
                if (e == q || *e != '-') break;
                const unsigned long long b = std::strtoull(e + 1, &e, 10);
                if (*e != ':') break;
                const unsigned long m = std::strtoul(e + 1, &e, 16);
                tests.push_back({a, b, static_cast<unsigned>(m)});
                while (*e && *e != ',') ++e;
                q = *e == ',' ? e + 1 : e;
            }
        std::fprintf(stderr, "[skyo-quick] SKYO_QUICKSAVE_FIX=1 in the bridge: L3 + L1 = quick save, L3 + R1 held 0.5 s = quick load%s; %zu scripted pad test span(s)\n",
                     flat::Settings::get().on ? "" : ", F5 / F8 polled without the window in front (VR)", tests.size());
        std::fprintf(stderr, "[skyo-quick] SKYO_QUICKLOAD_HINT=%d (default 1; 0 = no HOLD TO LOAD... message and no let-go lines)\n", qs_hint_on() ? 1 : 0);
    }
    for (const Test &t : tests) if (frame >= t.from && frame <= t.to) *buttons = static_cast<std::uint16_t>(*buttons | t.mask);
    if (!flat::Settings::get().on) {   // VR: the keys without the window in front (the window's own handling stays; the runtime joins two requests of one press)
        const bool shift = (GetAsyncKeyState(0x10) & 0x8000) != 0;
        const bool f5 = (GetAsyncKeyState(0x74) & 0x8000) != 0, f8 = (GetAsyncKeyState(0x77) & 0x8000) != 0 && !shift;
        if (f5 && !f5_last) { std::fprintf(stderr, "[skyo-quick] key F5 polled (field %llu): quick save\n", static_cast<unsigned long long>(frame)); skyo_quick_request(0); }
        if (f8 && !f8_last) { std::fprintf(stderr, "[skyo-quick] key F8 polled (field %llu): quick load\n", static_cast<unsigned long long>(frame)); skyo_quick_request(1); }
        f5_last = f5, f8_last = f8;
    }
    const bool l3 = (*buttons & 2u) != 0, l1 = (*buttons & 0x400u) != 0, r1 = (*buttons & 0x800u) != 0;
    const bool qs_moved = pad_moved(skyo::padmap::kQSave, 0x402u), ql_moved = pad_moved(skyo::padmap::kQLoad, 0x802u);
    const bool cs = l3 && l1 && !r1 && !qs_moved, cl = l3 && r1 && !l1 && !ql_moved;
    if (cs && !save_last) { std::fprintf(stderr, "[skyo-quick] pad chord L3 + L1 (field %llu): quick save\n", static_cast<unsigned long long>(frame)); skyo_quick_request(0); }
    save_last = cs;
    if (cl && !load_last) {
        load_from = frame, load_fired = false;
        if (qs_hint_on()) {   // B102: from the first field of the chord
            std::fprintf(stderr, "[skyo-quick] L3 + R1 down (field %llu): HOLD TO LOAD... shown\n", static_cast<unsigned long long>(frame));
            skyo::opt::toast("HOLD TO LOAD...", 5, 700);
        }
    }
    if (!cl && load_last && !load_fired && qs_hint_on()) {   // B102: let go (or L1 added) before the hold was over
        std::fprintf(stderr, "[skyo-quick] L3 + R1 let go after %llu fields (hold 30)\n", static_cast<unsigned long long>(frame - load_from));
        skyo::opt::toast_clear(5);
    }
    if (cl && !load_fired && frame - load_from >= 30) { load_fired = true; std::fprintf(stderr, "[skyo-quick] pad chord L3 + R1 held 0.5 s (field %llu): quick load\n", static_cast<unsigned long long>(frame)); skyo_quick_request(1); }
    load_last = cl;
    if (l3 && (l1 || r1)) {
        g_vl_combo = true;   // the short-L3 hide-parts toggle must not fire for this press
        const unsigned eat = (l1 && !qs_moved ? 0x400u : 0u) | (r1 && !ql_moved ? 0x800u : 0u);
        if (!eat) return 0;
        *buttons = static_cast<std::uint16_t>(*buttons & ~(qs_moved || ql_moved ? eat : 0xC00u));   // the game does not see L1 / R1 (its rudder) while the chord is held
        return 1;
    }
    return 0;
}
}  // namespace
}  // namespace skyovr

namespace skyovr {
namespace {
// B151: the extra actions on buttons of their own (PC OPTIONS > CONTROLS > GAMEPAD). The window thread says which are held (padmap), the presses are taken here, on the EE thread, once per game frame.
void pad_actions(std::uint64_t frame) {
    namespace pm = skyo::padmap;
    static std::uint64_t last = 0, load_from = 0;
    static bool load_fired = false;
    const std::uint64_t now = pm::enabled() || skyo::hotasmap::enabled() ? pm::live().held_all.load() : 0ull, edge = now & ~last;
    const auto held = [&](int a) { return ((now >> a) & 1u) != 0; };
    const auto pressed = [&](int a) { return ((edge & (1ull << a)) != 0); };
    const bool was_load = ((last >> pm::kQLoad) & 1u) != 0;
    last = now;
    skyo::cave::g_pad_lamp_own.store(held(pm::kCaveLamp));   // B274: a button of its own
    if (held(pm::kQLoad) && qs_env_on()) {   // held 30 fields, as the chord
        if (!was_load) { load_from = frame, load_fired = false; if (qs_hint_on()) skyo::opt::toast("HOLD TO LOAD...", 5, 700); }
        else if (!load_fired && frame - load_from >= 30) { load_fired = true; std::fprintf(stderr, "[skyo-padmap] field %llu: quick load (its button, held 0.5 s)\n", static_cast<unsigned long long>(frame)); skyo_quick_request(1); }
    } else if (was_load && !load_fired && qs_hint_on()) skyo::opt::toast_clear(5);
    if (!edge) return;
    for (int a = 0; a < pm::kActCount; ++a)
        if (pressed(a)) std::fprintf(stderr, "[skyo-padmap] field %llu: %s pressed (its button)\n", static_cast<unsigned long long>(frame), pm::def(a).key);
    if (pressed(pm::kHorizon)) vl_toggle(0, "its gamepad button", frame);
    if (pressed(pm::kPitch)) vl_toggle(1, "its gamepad button", frame);
    if (pressed(pm::kHideParts)) hp_toggle("its gamepad button", frame);
    if (pressed(pm::kSmooth) && smooth::available()) smooth_cycle("its gamepad button", frame);
    if (pressed(pm::kSmoothOut) && smooth::available()) { const int nv = smooth::outside_on() ? 0 : 1; smooth::outside_atomic().store(nv); std::fprintf(stderr, "[skyo-smooth] its gamepad button: outside views %s\n", nv ? "ON" : "OFF"); }
    if (pressed(pm::kPicture) && pic().avail && g_fl_state == 1) pic_all("its gamepad button", frame);
    if (pressed(pm::kSeaNew) && pic().avail) pic_sea("its gamepad button", frame);
    if (pressed(pm::kQSave) && qs_env_on()) skyo_quick_request(0);
    if (pressed(pm::kRecentre)) g.recentre_req.store(1);
    if (ck_cfg()) for (int k = 0; k < 4; ++k) if (pressed(pm::kClockFast + k)) g_ck.ev.push_back(k + 1);   // as Page Up / Page Down / Insert / Delete
    if (pressed(pm::kLightning)) g_lt_button.store(true);
    if (skyo::spd::on()) {
        if (pressed(pm::kSrStart)) skyo::spd::detail::do_start(skyo::spd::detail::eng(), frame, "gamepad button: reset and start");
        if (pressed(pm::kSrReset)) skyo::spd::detail::do_reset(skyo::spd::detail::eng(), frame, "gamepad button: reset");
    }
}
}  // namespace
}  // namespace skyovr
extern "C" int skyo_vr_padmap_state(uint32_t down, int esc, uint32_t ms) {   // B151, the window thread, once per pass: 0 off, 1 map, 2 PC OPTIONS open (| 4: some button differs from the defaults), 3 capture
    namespace pm = skyo::padmap;
    static bool init = false;
    if (!init) {
        init = true;
        std::string path;
        if (const char *e = std::getenv("SKYO_PAD_FILE")) path = e;
        if (path.empty()) {
            std::string at = skyo::opt::fd().path;
            if (at.empty()) at = skyo::landing::cfg::memcard_dir();
            const size_t sl = at.find_last_of("\\/");
            if (!at.empty()) path = (sl == std::string::npos ? std::string() : at.substr(0, sl + 1)) + "skyo_gamepad.ini";
        }
        pm::load(path);
    }
    {   // B152: a capture of the HOTAS page (Esc or the gamepad's B held cancel it): the game and the menu get nothing
        namespace hm = skyo::hotasmap;
        if (hm::enabled() && hm::capture_step(esc != 0, (down & pm::cB) != 0, ms)) { pm::release_held(); return 3; }
    }
    if (!pm::enabled()) return 0;
    if (pm::capture_step(down, esc != 0, ms)) { pm::release_held(); return 3; }
    if (skyo::opt::g_open.load()) { pm::release_held(); return 2 | (pm::live().nonstock.load() ? 4 : 0); }
    return 1;
}
// B152 SKYO_HOTAS_MAP, the window thread, once per pass: every joystick in, what the game gets out. 0 = the host reads hotas.ini as before.
extern "C" int skyo_vr_hotas_step(const SkyoHotasIn *in, SkyoHotasOut *out) {
    namespace hm = skyo::hotasmap;
    if (!hm::enabled() || !in || !out) return 0;
    static bool init = false;
    if (!init) {
        init = true;
        std::string path;
        if (const char *e = std::getenv("SKYO_HOTASMAP_FILE")) path = e;
        if (path.empty()) {
            std::string at = skyo::opt::fd().path;
            if (at.empty()) at = skyo::landing::cfg::memcard_dir();
            const size_t sl = at.find_last_of("\\/");
            if (!at.empty()) path = (sl == std::string::npos ? std::string() : at.substr(0, sl + 1)) + "skyo_hotas.ini";
        }
        hm::load(path, in->game_dir ? in->game_dir : "", in->ini_override ? in->ini_override : "", in->quick_ok);
    }
    skyo::padmap::set_hotas_held(hm::eval(*in, *out, skyo::opt::g_open.load()));
    return 1;
}
extern "C" void skyo_vr_padmap_apply(int port, uint32_t phys, int back_late, const int *axis, const int *trig, int *out) {
    skyo::padmap::Out o;
    skyo::padmap::apply(port, phys, back_late != 0, axis, trig, o);
    out[0] = o.word, out[1] = o.l2, out[2] = o.r2;
    for (int i = 0; i < 4; ++i) out[3 + i] = o.axis[i];
    out[7] = static_cast<int>(o.host);
}
extern "C" void skyo_vr_padmap_other(uint32_t word) { skyo::padmap::live().other_word.store(word); }
extern "C" int skyo_vr_padmap_quick_chord() { return !skyo::padmap::enabled() || skyo::padmap::snapshot().b[skyo::padmap::kQuickMenu] < 0 ? 1 : 0; }

extern "C" int skyo_vr_pad_filter(uint16_t *buttons, uint8_t *axes, uint64_t frame) {
    using namespace skyovr;
    if (!skyo_vr_enabled() || !buttons || !axes) return 0;
    if (skyo::opt::pad(buttons, axes, frame)) { skyo::brief::turn_clear(); return 1; }   // B69: the PC OPTIONS menu is open (or was just closed and a button is still down): the game gets a neutral pad, none of the filters below run
    int br_sw = 0;   // B193: R3 switches the briefing's look while a 3D briefing is possible; the game never sees it then
    {
        static bool r3_last = false;
        const bool r3 = (*buttons & 4u) != 0;
        if (r3 && skyo::brief::g_possible.load() && skyo::brief::cfg().pad) {
            if (!r3_last) skyo::brief::toggle("pad R3", frame);
            *buttons = static_cast<std::uint16_t>(*buttons & ~4u), br_sw = 1;
        }
        r3_last = r3;
    }
    if (skyo::brief::turn_pad(*buttons, axes)) br_sw = 1;   // B214: TABLE turned / zoomed: the right stick and L1 / L2 / R1 / R2 are ours then
    pad_actions(frame);   // B151: the extra actions on their own gamepad buttons
    clock_pad(frame);   // SKYO_CLOCK_CTL (docs\GAME_CLOCK.md): key polling; the clock is written at the vblank
    int vl_sw = br_sw | vl_pad(buttons, frame);   // B25: view lock presses (L3 + D-pad), first person only
    vl_sw |= smooth_pad(buttons, frame);   // SKYO_VR_SMOOTH: F6 / L3 + D-pad up
    vl_sw |= pic_pad(buttons, frame);   // docs\NEXT_BUILD.md: Home / End / L3 + D-pad down
    vl_sw |= quick_pad(buttons, frame);   // B101: L3 + L1 = quick save, L3 + R1 held 0.5 s = quick load; F5 / F8 polled in VR
    if (skyo::cave::lamp_on()) {   // B274: LS held + Y (Triangle) works the lamp; the game does not see Triangle (landing gear) meanwhile
        const bool chord = (*buttons & 2u) != 0 && (*buttons & 0x1000u) != 0 && !pad_moved(skyo::padmap::kCaveLamp, 0x1002u);
        skyo::cave::g_pad_lamp.store(chord);
        if (chord) g_vl_combo = true, *buttons = static_cast<std::uint16_t>(*buttons & ~0x1000u), vl_sw |= 1;
    }
    vl_sw |= skyo::sports::pad(buttons, axes, frame);   // B65 SKYO_SPORTS_MODEL: the list entry, R2 / L2 and the stick for the Sports Model
    if (!hp_on()) { const int r0 = pad_filter_inner(buttons, axes, frame); return r0 | vl_sw; }
    static bool l3_last = false, moved = false, key_last = false, init = false;
    static std::uint64_t l3_from = 0;
    static std::vector<unsigned long long> tests;
    static int key_vk = 0x76;   // F7
    if (!init) {
        init = true;
        if (const char *t = std::getenv("SKYO_VR_HIDE_PARTS_TEST")) for (const char *q = t; *q;) { char *end = nullptr; const unsigned long long v = std::strtoull(q, &end, 10); if (end == q) break; tests.push_back(v); q = *end == ',' ? end + 1 : end; }
        if (const char *k = std::getenv("SKYO_VR_HIDE_PARTS_KEY")) key_vk = std::atoi(k);   // virtual-key code; 0 = no key
        std::fprintf(stderr, "[skyo-vr] hide parts toggle: short L3 press%s%s | game never sees L3 | %zu scripted test press(es)\n", key_vk ? ", key with virtual-key code " : "", key_vk ? std::to_string(key_vk).c_str() : " (key off: SKYO_VR_HIDE_PARTS_KEY=0)", tests.size());
    }
    const bool l3 = (*buttons & 2u) != 0;
    if (l3 && !l3_last) l3_from = frame, moved = false;
    if (l3 && (std::abs(static_cast<int>(axes[0]) - 128) > 24 || std::abs(static_cast<int>(axes[1]) - 128) > 24 || g_vl_combo || skyo::brief::g_l3_taken.load())) moved = true;   // B216: a TABLE briefing: L3 is the table's
    if (!l3 && l3_last && !moved && frame - l3_from <= 42 && !pad_moved(skyo::padmap::kHideParts, 2u)) hp_toggle("a short L3 press", frame);
    l3_last = l3;
    if (key_vk) {
        const bool k = (GetAsyncKeyState(key_vk) & 0x8000) != 0;
        if (k && !key_last) hp_toggle("the key", frame);
        key_last = k;
    }
    for (unsigned long long t : tests) if (frame == t) hp_toggle("the scripted test press", frame);
    const int r = pad_filter_inner(buttons, axes, frame);
    if (*buttons & 2u) { *buttons = static_cast<std::uint16_t>(*buttons & ~2u); return 1; }   // the game never sees L3
    return r | vl_sw;
}

// B24: the renderer (dash ini, hot-reloaded) tells the bridge each aircraft's `hide` list. Names: frame glass propeller struts (a bit each); an unknown name returns 0.
extern "C" unsigned skyo_vr_hide_part_bit(const char *name) {
    for (unsigned i = 0; i < 4 && name; ++i) if (!std::strcmp(name, skyovr::kHpNames[i])) return 1u << i;
    return 0;
}
extern "C" void skyo_vr_set_hide_parts(int aircraft, unsigned mask, int from_ini) {
    using namespace skyovr;
    if (aircraft < 0 || aircraft > 10 || !hp_on()) return;
    mask &= 15u;
    if (g_hp_mask[aircraft].load() != mask) std::fprintf(stderr, "[skyo-vr] hide parts: aircraft %d (%s) hide list %s: mask %u (frame=1 glass=2 propeller=4 struts=8)\n", aircraft, hp_aircraft_name(aircraft), from_ini ? "from the ini" : "default", mask);
    g_hp_mask[aircraft] = mask;
    g_hp_set[aircraft] = from_ini;
}

extern "C" const std::uint8_t *skyo_vu0_code_ptr();   // runtime/src/memory.cpp (clone patch): the VU0 micro (code) memory, read-only

namespace ps2 { extern std::uint8_t g_vu0_code[4096]; namespace vu { void code_changed(int unit); } }   // B137: the runtime's VU0 micro memory (this file is compiled into the runtime)
namespace skyovr {
// SKYO_FAR=<game metres> (0 / unset = the stock game; docs\FAR_BUILD.md): the far distance of the game (stock 2000 m), run-time switchable in a build made with
// tools\pnr_patches\far_cave (the skyo_vf test build). SKYO_FAR_VU0=0 leaves the VU0 micro-program constants (2000.0 x2, reject 3000.0) alone (default 1).
static constexpr float kMaxGameFar = 12000.0f;   // B75: DRAW DISTANCE = MAX: the game side stays at the beta's 12 km
float skyo_far_m() {
    { const int lv = skyo::opt::live(skyo::opt::L_FAR); if (lv >= 0) return lv > 0 ? std::min(static_cast<float>(lv), 30000.0f) : 0.0f; }   // B73: the PC OPTIONS menu (DISTANCE page); -1 = never set (SKYO_OPT_VIEW=0 or untouched)
    static const float v = [] { const char *e = std::getenv("SKYO_FAR"); if (e && (!std::strcmp(e, "max") || !std::strcmp(e, "smart"))) return kMaxGameFar; const float f = env_f("SKYO_FAR", 0.0f); return f > 0.0f ? std::min(f, 30000.0f) : 0.0f; }();   // B75: "max" = the beta's built-in 12 km for the game
    return v;
}
// B75: the draw limit of OUR passes. DRAW DISTANCE = MAX (the default; SKYO_FAR unset or "max"): none. A number: that number (the menu row or the settings file; SKYO_FAR=0 = STOCK = 2000 m). SKYO_OPT_VIEW_OWN=0: none.
float own_limit_m() {
    if (!skyo::opt::view_on() || !skyo::opt::view_own_on()) return 0.0f;
    const int lv = skyo::opt::live(skyo::opt::L_VLIM);
    if (lv >= 0) return static_cast<float>(lv);
    static const float v = [] { const char *e = std::getenv("SKYO_FAR"); if (!e || !*e || !std::strcmp(e, "max") || !std::strcmp(e, "smart")) return 0.0f; const float f = env_f("SKYO_FAR", 0.0f); return f > 0.0f ? std::min(f, 30000.0f) : 2000.0f; }();
    return v;
}
// B76: SKYO_FOG_MODEL (default 1; 0 = B75). The ORIGINAL fog (game code 0x1B1700): vis = float 0x284310 (0..100), K = clamp((100 - vis) * 20 / 65536, 0.001, 0.03), far_s = 2000 - 10 * vis,
// Z = 16777000 * (far_s - w) / (w * (far_s - 1)) (near 1), clear share = clamp(K * Z / 255), w = distance. Here w = d * 2000 / D (D = the chosen draw distance, 30000 for MAX), so every distance of the
// original is stretched by D / 2000; the share is 0 at d = D * far_s / 2000 = the limit. K * Z = K * (B + A / w): share = clamp(kk * B + kk * A * (D / 2000) / d), kk = K / 255.
std::atomic<float> g_fog_vis{0.0f};
std::atomic<float> g_night_glow{0.0f};   // B254
float night_glow_k() { return g_night_glow.load(); }
namespace {
float fog_vis_now() {
    static const float test = [] { const char *e = std::getenv("SKYO_FOG_TEST_VIS"); return e && *e ? static_cast<float>(std::atof(e)) : -1.0f; }();   // TEST ONLY (build checks): a fixed vis instead of the game's; never set in a shipped launcher
    float v = test >= 0.0f ? test : g_fog_vis.load();
    if (!(v >= 0.0f)) v = 0.0f;
    return std::min(v, 100.0f);
}
}  // namespace
// B77: SKYO_FOG_LOG_CAP=1 brings back the old cap of 80 / 40 lines (default: every change is logged, no cap)
static bool fog_log_uncapped() { static const bool v = !(std::getenv("SKYO_FOG_LOG_CAP") && std::getenv("SKYO_FOG_LOG_CAP")[0] == '1'); return v; }
bool fog_row_hidden() { return !skyo::opt::fog_row_shown(); }
bool fog_stock_step() { const float l = own_limit_m(); return l > 0.0f && l <= 2000.5f; }
FogModel fog_model() {
    FogModel m;
    m.inv_scale = 1.0f / std::max(0.01f, world_scale());
    static int state = -1;
    static float last_d = -1.0f, last_vis = -100.0f;
    static int nlog = 0;
    const bool on = skyo::opt::fog_model_on();
    const bool row_hidden = on && fog_row_hidden();
    // B78: with the FOG row hidden (default) the saved / env / menu FOG value is ignored: fog only at the STOCK step
    const bool off = row_hidden ? !fog_stock_step() : (skyo::opt::live(skyo::opt::L_NOFOG) >= 0 ? skyo::opt::live(skyo::opt::L_NOFOG) != 0 : fog_off_now());
    const float lim = own_limit_m();
    {   // B78: one line at the start and at every change of the draw distance or of the fog state, saying what is in effect and why
        static float s_d = -2.0f; static int s_f = -1;
        const int fe = (on && !off) ? 1 : 0;
        if (s_d != lim || s_f != fe) {
            s_d = lim, s_f = fe;
            char dtxt[96]; if (lim > 0.0f) std::snprintf(dtxt, sizeof dtxt, "%.0f m%s", static_cast<double>(lim), lim <= 2000.5f ? " (STOCK)" : ""); else std::snprintf(dtxt, sizeof dtxt, "MAX (no limit of our own; the game's far word %.0f m)", static_cast<double>(kMaxGameFar));
            const char *why = !on ? "the fog model is off (SKYO_FOG_MODEL=0 / page off): the B75 paths"
                            : row_hidden ? (fe ? "STOCK step: the original game's fog (the fog function with D = 2000 m)" : "no fog function at this step (FOG row removed, SKYO_OPT_FOG_ROW=0; a saved FOG value is ignored); the draw limit ends in the soft fade of the last 20 % in our own passes (game meshes end at the game's own cut)")
                            : (fe ? "FOG row on (SKYO_OPT_FOG_ROW=1): FOG = ON" : "FOG row on (SKYO_OPT_FOG_ROW=1): FOG = OFF");
            std::fprintf(stderr, "[skyo-fog] B78 [%s] draw distance %s: fog %s: %s\n", skyo::opt::where_text().c_str(), dtxt, fe ? "IN EFFECT" : "NONE", why);
        }
    }
    const float D = lim > 0.0f ? lim : 30000.0f;   // MAX (no limit for our passes): the fog ends at 30 km
    const float vis = fog_vis_now();
    if (on && !off) {
        const float K = std::min(0.03f, std::max(0.001f, (100.0f - vis) * 20.0f / 65536.0f)), fs = 2000.0f - 10.0f * vis, kk = K / 255.0f;
        const float A = 16777000.0f * fs / (fs - 1.0f), B = -16777000.0f / (fs - 1.0f);
        m.active = true, m.a = kk * B, m.b = kk * A * (D / 2000.0f), m.limit = D * fs / 2000.0f;
        if ((state != 1 || last_d != D || std::fabs(vis - last_vis) >= 5.0f) && (nlog < 80 || fog_log_uncapped())) {
            auto at = [&](float s) { return s > m.a ? m.b / (s - m.a) : 0.0f; };   // distance where the clear share is s
            std::fprintf(stderr, "[skyo-fog] SKYO_FOG_MODEL=1 active [%s]: draw distance D %.0f m%s, vis %.1f%s (K %.5f, far %.0f m): fog starts (1%%) %.0f m, half %.0f m, full (99%%) %.0f m, nothing drawn beyond %.0f m\n", skyo::opt::where_text().c_str(), static_cast<double>(D), lim > 0.0f ? "" : " (MAX: the fog function ends at 30000 m; the game's own far word is 12000 m)", static_cast<double>(vis),
                         std::getenv("SKYO_FOG_TEST_VIS") ? " (TEST OVERRIDE)" : "", static_cast<double>(K), static_cast<double>(fs), static_cast<double>(at(0.99f)), static_cast<double>(at(0.5f)), static_cast<double>(at(0.01f)), static_cast<double>(m.limit));
            ++nlog, state = 1, last_d = D, last_vis = vis;
        }
    } else if (state != (on ? 0 : 2) && (nlog < 80 || fog_log_uncapped())) {
        std::fprintf(stderr, "[skyo-fog] [%s] %s\n", skyo::opt::where_text().c_str(), on ? "SKYO_FOG_MODEL=1, FOG = OFF: no fog from the model (the game's meshes get none; our passes keep the draw limit)" : "fog model off (SKYO_FOG_MODEL=0, or the DISTANCE page / own passes off): the B75 fog paths apply");
        ++nlog, state = on ? 0 : 2, last_vis = -100.0f;
    }
    return m;
}
namespace {
// B137: SKYO_FAR_SORTED (default: follows SKYO_FAR_VU0) = the VU0 far words (2000.0 x2, reject 3000.0) follow SKYO_FAR, so the game's sorted-polygon path (micro 0x338 / 0x460 / 0x500 / 0x5B0, the list 0x19C408)
// keeps polygons deeper than 2000 m (the see-through water above the Labyrinth waterfall). The words are written into the VU0 micro memory itself at every vblank (not only into the RAM copy of the program), so it also holds after a state load.
bool far_vu0() { static const bool on = [] { const char *e = std::getenv("SKYO_FAR_SORTED"); return e && *e ? env_on("SKYO_FAR_SORTED", true) : env_on("SKYO_FAR_VU0", true); }(); return on; }
const char *far_vu0_src() { const char *e = std::getenv("SKYO_FAR_SORTED"); return e && *e ? "SKYO_FAR_SORTED" : "SKYO_FAR_VU0"; }
std::uint32_t fbits(float f) { std::uint32_t u; std::memcpy(&u, &f, 4); return u; }
int vu0_count(const std::uint8_t *code, std::uint32_t bits) {
    int n = 0;
    for (int i = 0; i < 4096; i += 4) { std::uint32_t w; std::memcpy(&w, code + i, 4); if (w == bits) ++n; }
    return n;
}
// B137: rewrite the VU0 micro-memory far words (stock 2000.0 x2 + reject 3000.0 x1, or the values written last) to far / far + 1000. Needed because a state load restores the micro memory of the save.
// B189: why = the switch named in the log; saved = a value a loaded state may carry (the RAM word of the save), 0 = none.
float g_lw_vu0 = 0.0f;   // B189: the far value SKYO_LANDWATER_DIST needs in the VU0 words this field (0 = none)
void far_vu0_micro(std::uint64_t frame, float fm, const char *why = nullptr, float saved = 0.0f) {
    static float cur = 2000.0f;   // what the micro memory is believed to hold now
    static int nlog = 0;
    std::uint8_t *vc = ::ps2::g_vu0_code;
    const float cands[3] = {2000.0f, cur, saved};
    for (int k = 0; k < 3; ++k) {
        const float c = cands[k];
        if (k >= 1 && (c == 2000.0f || c < 1.0f)) continue;
        if (c == fm) { if (vu0_count(vc, fbits(c)) == 2 && vu0_count(vc, fbits(c + 1000.0f)) == 1) return; continue; }   // already there
        const int n = vu0_count(vc, fbits(c)), nr = vu0_count(vc, fbits(c + 1000.0f));
        if (n != 2 || nr != 1) continue;   // not (this) program
        for (int i = 0; i < 4096; i += 4) {
            std::uint32_t w; std::memcpy(&w, vc + i, 4);
            if (w == fbits(c)) { const std::uint32_t v = fbits(fm); std::memcpy(vc + i, &v, 4); }
            else if (w == fbits(c + 1000.0f)) { const std::uint32_t v = fbits(fm + 1000.0f); std::memcpy(vc + i, &v, 4); }
        }
        ::ps2::vu::code_changed(0);
        cur = fm;
        if (nlog++ < 30) std::fprintf(stderr, "[skyo-far] field %llu: VU0 micro memory far words %.0f -> %.0f m (x2) and reject %.0f -> %.0f (x1) written (%s on; repeats after a state load or a re-upload of the program)\n", static_cast<unsigned long long>(frame), static_cast<double>(c), static_cast<double>(fm), static_cast<double>(c + 1000.0f), static_cast<double>(fm + 1000.0f), why ? why : far_vu0_src());
        return;
    }
}
// B189 SKYO_LANDWATER_DIST=<metres> (unset = follows SKYO_FAR when > 2000; 0 = as before): land rivers and lakes are drawn across the whole loaded land ring. Three things, always together:
// the VU0 far words (their own value V = max(this distance, SKYO_FAR), so a rejected polygon's marker V + 1000 stays above every compare), the cut word 0x1CD960 (stock 2000.0; 0x1DFFB4 / 0x1E10E4
// and the helper in front of 0x19C408 at the 40 land see-through sites) and the sort-depth clamp 0x1CD964 (stock 1e30; 1992 = the farthest slot instead of dropped), written ONLY while the VU0 words
// are seen lifted. Needs the far_cave pnach (B189 words). The log also follows the game's polygon arena (cursor gp-0x55FC, base gp-0x569C, end gp-0x5274); above 75 % the clamp is left off.
void landwater_vblank(std::uint64_t frame, std::uint8_t *ram, float far_m, float saved) {
    static const bool set = [] { const char *e = std::getenv("SKYO_LANDWATER_DIST"); return e && *e; }();
    static const float env = set ? std::min(std::max(env_f("SKYO_LANDWATER_DIST", 0.0f), 0.0f), 30000.0f) : 0.0f;
    static unsigned long long off_from = 0, off_to = 0;   // test only: SKYO_LANDWATER_TEST_OFF=<field>-<field> acts as 0 in those fields (before / after pictures in one run)
    static const bool toff = [] { const char *e = std::getenv("SKYO_LANDWATER_TEST_OFF"); return e && std::sscanf(e, "%llu-%llu", &off_from, &off_to) == 2; }();
    const float dist = toff && frame >= off_from && frame <= off_to ? 0.0f : set ? env : far_m;
    const bool cave = rd<std::uint32_t>(ram, 0x1CD968) == 0x3C01001Du && rd<std::uint32_t>(ram, 0x1CD96C) == 0xC420D960u && rd<std::uint32_t>(ram, 0x1CD980) == 0x08067102u &&
                      rd<std::uint32_t>(ram, 0x1DFFB8) == 0xC420D960u && rd<std::uint32_t>(ram, 0x1E10E8) == 0xC420D960u && rd<std::uint32_t>(ram, 0x1DC9C0) == 0x0C07365Au && rd<std::uint32_t>(ram, 0x1E187C) == 0x0C07365Au;
    // the arena: sampled at every field boundary, peak kept
    static std::uint32_t peak = 0, peak_size = 0, logged = 0;   // the fullest sample (the size differs between flight and the menus)
    static bool warned = false;
    bool full = false;
    {
        const std::uint32_t base = rd<std::uint32_t>(ram, 0x283ED4), end = rd<std::uint32_t>(ram, 0x2842FC), cur = rd<std::uint32_t>(ram, 0x283F74);
        if (base >= 0x100000u && end > base && end <= 0x2000000u && end - base >= 0x10000u && cur >= base && cur <= end) {
            const std::uint32_t used = cur - base;
            const std::uint32_t size = end - base;
            full = used > size / 4u * 3u;
            if (!peak_size || static_cast<std::uint64_t>(used) * peak_size > static_cast<std::uint64_t>(peak) * size) peak = used, peak_size = size;
            if (full && !warned) { warned = true; std::fprintf(stderr, "[skyo-landwater] WARNING field %llu: the game's polygon arena is over 75 %% full (%u of %u bytes); the land water sort clamp is left off while it is\n", static_cast<unsigned long long>(frame), used, size); }
        }
        const std::uint32_t permille = peak_size ? static_cast<std::uint32_t>(static_cast<std::uint64_t>(peak) * 1000u / peak_size) : 0u;
        if (peak && (permille >= logged + 15u || (frame % 600 == 0 && permille > logged))) { logged = permille; std::fprintf(stderr, "[skyo-landwater] field %llu: polygon arena peak %u of %u bytes (%.1f %%)\n", static_cast<unsigned long long>(frame), peak, peak_size, 100.0 * peak / peak_size); }
    }
    const bool want = dist > 2000.5f && cave;
    static bool mine = false;   // the RAM / micro words hold our value
    const bool other = far_vu0() && far_m > 2000.5f;   // SKYO_FAR_VU0 / SKYO_FAR_SORTED already lift the words to SKYO_FAR
    float v = 2000.0f;
    bool lifted = false;
    g_lw_vu0 = 0.0f;
    const std::uint8_t *vc = skyo_vu0_code_ptr();
    if (want) {
        v = other ? far_m : std::max(dist, far_m);
        g_lw_vu0 = v;
        if (!other) {
            wr<float>(ram, 0x22DA78, v), wr<float>(ram, 0x22DC40, v), wr<float>(ram, 0x22DCF0, v + 1000.0f);
            if (vc) far_vu0_micro(frame, v, "SKYO_LANDWATER_DIST", saved);
            mine = true;
        }
        lifted = vc && vu0_count(vc, fbits(v)) == 2 && vu0_count(vc, fbits(v + 1000.0f)) == 1;
    } else if (mine || saved > 2000.5f) {   // the menu went back to STOCK (B195: or a state saved at MAX was loaded at STOCK): put the stock words back (when SKYO_FAR_VU0 is on, its own code has done it)
        mine = false;
        if (!far_vu0()) {
            wr<float>(ram, 0x22DA78, 2000.0f), wr<float>(ram, 0x22DC40, 2000.0f), wr<float>(ram, 0x22DCF0, 3000.0f);
            if (vc) far_vu0_micro(frame, 2000.0f, "SKYO_LANDWATER_DIST", saved);
        }
    }
    const float cut = lifted ? std::min(dist, v) : 2000.0f, clamp = lifted && !full ? 1992.0f : 1.0e30f;
    if (cave) wr<float>(ram, 0x1CD960, cut), wr<float>(ram, 0x1CD964, clamp);
    static std::string last;
    char buf[700];
    std::snprintf(buf, sizeof buf, "SKYO_LANDWATER_DIST=%.0f m (%s; 0 = as before), land water patch installed: %s; VU0 far words lifted: %s (%.0f / %.0f); cut 0x1CD960 = %.0f (stock 2000), sort clamp 0x1CD964 = %g (stock 1e30; 1992 = on)%s",
                  static_cast<double>(dist), set ? "SKYO_LANDWATER_DIST" : "follows SKYO_FAR", cave ? "YES" : "NO", lifted ? "YES" : "NO", static_cast<double>(lifted ? v : 2000.0f), static_cast<double>(lifted ? v + 1000.0f : 3000.0f),
                  static_cast<double>(cut), static_cast<double>(clamp), dist > 2000.5f && !cave ? "; SKYO_LANDWATER_DIST has NO effect on this build" : "");
    if (last != buf) { last = buf; std::fprintf(stderr, "[skyo-landwater] field %llu: %s\n", static_cast<unsigned long long>(frame), buf); }
}
// writes the far words at every vblank (cheap, and it keeps them if the game ever re-uploads the VU0 program from its RAM copy) and logs at start and every 600 fields
void far_vblank(std::uint64_t frame, std::uint8_t *ram) {
    const float far_m = skyo_far_m();
    static bool started = false;
    const float saved_vu0 = rd<float>(ram, 0x22DA78);   // B189: read before anything writes it
    const std::uint32_t w1768 = rd<std::uint32_t>(ram, 0x1B1768), w1da16c = rd<std::uint32_t>(ram, 0x1DA16C);
    const bool cave = w1768 == 0x3C010022u && w1da16c == 0x3C090022u;
    if (!started) {
        started = true;
        std::fprintf(stderr, "[skyo-far] SKYO_FAR=%.1f m (0 = stock), VU0 far words (set by %s; SKYO_FAR_SORTED, else SKYO_FAR_VU0) = %d, cave installed: %s (ELF words 0x1B1768 = %08X, 0x1DA16C = %08X; installed = 3C010022 / 3C090022)%s\n", far_m, far_vu0_src(), far_vu0() ? 1 : 0,
                     cave ? "YES" : "NO", w1768, w1da16c, (far_m > 0.0f && !cave) ? "; SKYO_FAR has NO effect on this build (not a skyo_vf ELF)" : "");
    }
    {   // B73: the DISTANCE page of the PC OPTIONS menu: the log line proves the switch and the start value, and every later change
        static int last_live = -2;
        const int lv = skyo::opt::live(skyo::opt::L_FAR);
        if (last_live == -2) std::fprintf(stderr, "[skyo-options] DISTANCE page (draw distance, fog): %s; start values SKYO_FAR=%.0f m (0 = stock 2000), SKYO_VR_NO_FOG=%s, SKYO_VR_FOG_SCALE=%s; draw distance %s\n", skyo::opt::view_on() ? "ON (SKYO_OPT_VIEW=0 hides it)" : "OFF (SKYO_OPT_VIEW=0)",
                                           far_m, std::getenv("SKYO_VR_NO_FOG") ? std::getenv("SKYO_VR_NO_FOG") : "unset", std::getenv("SKYO_VR_FOG_SCALE") ? std::getenv("SKYO_VR_FOG_SCALE") : "unset", !skyo::opt::view_on() ? "stays as set at the start (page off)" : cave ? "can change at run time (far cave installed)" : "has NO effect on this build (no far cave)");
        else if (lv != last_live) std::fprintf(stderr, "[skyo-options] draw distance now: game far word %.0f m (0 = stock 2000), our passes limit %.0f m (0 = none = MAX, fog then ends at 30000 m), written to the game at every vblank from field %llu [%s]%s\n", far_m, own_limit_m(), static_cast<unsigned long long>(frame), skyo::opt::where_text().c_str(), cave ? "" : " (no far cave: no effect)");
        if (last_live == -2) std::fprintf(stderr, "[skyo-options] own passes (own land, far land, sea, far objects) follow the DISTANCE page: %s (SKYO_OPT_VIEW_OWN=0 = off); draw limit at start %.0f m (0 = none = MAX)\n", skyo::opt::view_on() && skyo::opt::view_own_on() ? "ON" : "OFF", own_limit_m());
        last_live = lv;
    }
    if ((far_m > 0.0f || skyo::opt::live(skyo::opt::L_FAR) >= 0) && cave) {   // after a menu change back to STOCK the stock values are written again (2000 m)
        float fm = far_m > 0.0f ? far_m : 2000.0f;
        float fm_chunk = fm;   // B87: the value written to the terrain chunk range 0x225748 (= fm unless SKYO_FAR_ALT_CAP_MODE=terrain)
        {   // B86 EXPERIMENT (SKYO_FAR_ALT_CAP=<metres>, default unset = off; SKYO_FAR_ALT_FROM=<altitude m> default 6000): above that altitude (float 0x3766D4, game metres) the game's OWN far word is capped at the cap value (our far land still draws beyond),
            // to test whether the game's prims per frame and the half rate drop at height. 500 m hysteresis; the state is logged at each change.
            static const float cap = env_f("SKYO_FAR_ALT_CAP", 0.0f), from = env_f("SKYO_FAR_ALT_FROM", 6000.0f);
            static bool capped = false, said = false;
            if (cap > 0.0f && !said) { said = true; std::fprintf(stderr, "[skyo-far] SKYO_FAR_ALT_CAP=%.0f m is ON (experiment): above %.0f m the game's far word is capped\n", static_cast<double>(cap), static_cast<double>(from)); }
            if (cap > 0.0f) {
                const float alt = rd<float>(ram, 0x3766D4);
                const bool want = capped ? alt > from - 500.0f : alt > from;
                if (want != capped) {
                    capped = want;
                    std::fprintf(stderr, "[skyo-far] SKYO_FAR_ALT_CAP: field %llu: altitude %.0f m (threshold %.0f m): the game's far word is now %.0f m%s (SKYO_FAR_ALT_CAP unset = off)\n", static_cast<unsigned long long>(frame), static_cast<double>(alt), static_cast<double>(from), static_cast<double>(capped ? std::min(fm, cap) : fm), capped ? " (CAPPED)" : " (uncapped)");
                }
                if (capped) {
                    // B87: SKYO_FAR_ALT_CAP_MODE=terrain (default unset = the whole cap): only the terrain chunk range 0x225748 takes the cap; the far word 0x225744 and the VU0 words stay at the draw distance
                    static const bool terrain_only = [] { const char *m = std::getenv("SKYO_FAR_ALT_CAP_MODE"); return m && std::strcmp(m, "terrain") == 0; }();
                    static bool said_mode = false;
                    if (!said_mode) { said_mode = true; std::fprintf(stderr, "[skyo-far] SKYO_FAR_ALT_CAP_MODE=%s: %s\n", terrain_only ? "terrain" : "(unset)", terrain_only ? "only the terrain chunk range 0x225748 is capped; far word and VU0 words stay at the draw distance" : "the far word, the chunk range and the VU0 words are all capped"); }
                    fm_chunk = std::min(fm, cap);
                    if (!terrain_only) fm = fm_chunk;
                }
            }
        }
        wr<float>(ram, 0x225744, fm);                                             // far base, read by 0x1B1768 (far = base - 10 * visibility)
        wr<std::uint32_t>(ram, 0x225748, static_cast<std::uint32_t>(fm_chunk) << 16);    // terrain chunk range (stock 2000 << 16)
        if (far_vu0()) {
            wr<float>(ram, 0x22DA78, fm), wr<float>(ram, 0x22DC40, fm);         // VU0 micro-program: the "2000.0" limit (two LOI words)
            wr<float>(ram, 0x22DCF0, fm + 1000.0f);                                // the "rejected" marker (stock 3000.0) must stay above far
            far_vu0_micro(frame, fm);                                              // B137: and the VU0 micro memory itself
        }
    }
    landwater_vblank(frame, ram, far_m, saved_vu0 > 2000.5f && saved_vu0 <= 30000.0f ? saved_vu0 : 0.0f);   // B189
    // SKYO_RING_DIST=<metres> (unset/0 = stock 1800 m; docs\COURSE_MARKERS.md): the course-ring (and classes 0x60/0x61/0x66, same routine 0x1B3918) draw cut. Needs the skyo_vf ELF patch (0x1B3950 = 3C010022).
    // SKYO_MARKER_DIST=<metres> (unset/0 = stock; B19): the mission checkpoint markers (class 0x92): draw cut 0x1CDDB0 (stock 2000.0) and spawn box 0x1CDDB4 (stock 2500 m << 15); needs the far_cave pnach (B19 words).
    {
        static const float ring_m = [] { const float f = env_f("SKYO_RING_DIST", 0.0f); return f > 0.0f ? std::min(f, 1.0e6f) : 0.0f; }();
        static const float mark_m = [] { const float f = env_f("SKYO_MARKER_DIST", 0.0f); return f > 0.0f ? std::min(f, 60000.0f) : 0.0f; }();   // 60000 m << 15 still fits the signed 32-bit box
        const bool rcave = rd<std::uint32_t>(ram, 0x1B3950) == 0x3C010022u && rd<std::uint32_t>(ram, 0x1B3954) == 0xC420574Cu;
        const bool mcave = rd<std::uint32_t>(ram, 0x1B4048) == 0x0C073794u && rd<std::uint32_t>(ram, 0x1B4054) == 0x3C01001Du && rd<std::uint32_t>(ram, 0x1B4058) == 0xC420DDB0u &&
                           rd<std::uint32_t>(ram, 0x1416AC) == 0x3C11001Du && rd<std::uint32_t>(ram, 0x1416B4) == 0x8E31DDB4u && rd<std::uint32_t>(ram, 0x1B412C) == 0x0C073768u &&
                           rd<std::uint32_t>(ram, 0x1CDDA0) == 0x3C0144F9u && rd<std::uint32_t>(ram, 0x1CDDAC) == 0x46006329u;
        if (ring_m > 0.0f && rcave) wr<float>(ram, 0x22574C, ring_m);
        if (mark_m > 0.0f && mcave) {
            wr<float>(ram, 0x1CDDB0, mark_m);
            wr<std::uint32_t>(ram, 0x1CDDB4, static_cast<std::uint32_t>(mark_m) << 15);
        }
        if ((ring_m > 3000.0f && rcave) || (mark_m > 3000.0f && mcave)) wr<float>(ram, 0x282C94, 1.0e30f);   // "behind the eye" depth (stock 3000.0), read only by 0x1CDE50
        static std::string last_ring, last_mark;
        char buf[900];
        float rf = 0, rb = 0, mc = 0; std::memcpy(&rf, ram + 0x22574C, 4); std::memcpy(&rb, ram + 0x282C94, 4); std::memcpy(&mc, ram + 0x1CDDB0, 4);
        const std::uint32_t mbox = rd<std::uint32_t>(ram, 0x1CDDB4);
        std::snprintf(buf, sizeof buf, "SKYO_RING_DIST=%.1f m (0 = stock), ring-cut patch installed: %s (ELF 0x1B3950 = %08X, 0x1B3954 = %08X; installed = 3C010022 / C420574C), RAM ring far 0x22574C = %.1f, behind-eye depth 0x282C94 = %g; mode gp-0x55F4 (0x283F7C) = %u%s",
                      ring_m, rcave ? "YES" : "NO", rd<std::uint32_t>(ram, 0x1B3950), rd<std::uint32_t>(ram, 0x1B3954), rf, rb, rd<std::uint32_t>(ram, 0x283F7C),
                      (ring_m > 0.0f && !rcave) ? "; SKYO_RING_DIST has NO effect on this build" : "");
        if (last_ring != buf) { last_ring = buf; std::fprintf(stderr, "[skyo-ring] field %llu: %s\n", static_cast<unsigned long long>(frame), buf); }   // only on change
        std::snprintf(buf, sizeof buf, "SKYO_MARKER_DIST=%.1f m (0 = stock), marker patch installed: %s (ELF 0x1B4048 = %08X, 0x1B4054 = %08X, 0x1416AC = %08X, 0x1416B4 = %08X, 0x1B412C = %08X; installed = 0C073794 / 3C01001D / 3C11001D / 8E31DDB4 / 0C073768), RAM draw cut 0x1CDDB0 = %.1f m (stock 2000), spawn box 0x1CDDB4 = %08X = %.0f m (stock 04E20000 = 2500), behind-eye depth 0x282C94 = %g; class 0x6A rings share the sort helper (0x1B3A74 = %08X)%s",
                      mark_m, mcave ? "YES" : "NO", rd<std::uint32_t>(ram, 0x1B4048), rd<std::uint32_t>(ram, 0x1B4054), rd<std::uint32_t>(ram, 0x1416AC), rd<std::uint32_t>(ram, 0x1416B4), rd<std::uint32_t>(ram, 0x1B412C), mc, mbox,
                      static_cast<double>(mbox >> 15), rb, rd<std::uint32_t>(ram, 0x1B3A74), (mark_m > 0.0f && !mcave) ? "; SKYO_MARKER_DIST has NO effect on this build" : "");
        if (last_mark != buf) { last_mark = buf; std::fprintf(stderr, "[skyo-marker] field %llu: %s\n", static_cast<unsigned long long>(frame), buf); }
    }
    // B139 SKYO_FX68_DIST=<metres> (unset = follows SKYO_MARKER_DIST; 0 = stock 1400 / 1800 / no sort clamp): the class 0x68/0x69 see-through quads (waterfall-top water, TBP 0x3048):
    // quad cut 0x1CDDB8 (stock 1400.0, SKYO_FX68_QUAD=0 leaves it), 3D cut 0x1CDDBC (stock 1800.0, SKYO_FX68_3D=0), sort-depth clamp 0x1CDDC0 (stock 1e30; SKYO_FX68_SORT=0 leaves it; 1992 = quads past
    // the sort window go to the farthest slot instead of being dropped). Needs the far_cave pnach (B139 words). Docs OBJECT_POPIN.md.
    {
        static const float fx_m = [] { const char *e = std::getenv("SKYO_FX68_DIST"); if (e && *e) { const float f = env_f("SKYO_FX68_DIST", 0.0f); return f > 0.0f ? std::min(f, 30000.0f) : 0.0f; } const float m = env_f("SKYO_MARKER_DIST", 0.0f); return m > 0.0f ? std::min(m, 30000.0f) : 0.0f; }();
        static const bool q_on = env_on("SKYO_FX68_QUAD", true), d3_on = env_on("SKYO_FX68_3D", true), sort_on = env_on("SKYO_FX68_SORT", true);
        const bool fcave = rd<std::uint32_t>(ram, 0x1A9FA4) == 0x3C01001Du && rd<std::uint32_t>(ram, 0x1A9FA8) == 0xC421DDB8u && rd<std::uint32_t>(ram, 0x1A9D34) == 0x3C01001Du &&
                           rd<std::uint32_t>(ram, 0x1A9D38) == 0xC422DDBCu && rd<std::uint32_t>(ram, 0x1AA198) == 0x0C073771u &&
                           rd<std::uint32_t>(ram, 0x1CDDC4) == 0x3C01001Du && rd<std::uint32_t>(ram, 0x1CDDCC) == 0x080670D4u && rd<std::uint32_t>(ram, 0x1CDDD0) == 0x46006329u;
        if (fcave) {
            wr<float>(ram, 0x1CDDB8, fx_m > 0.0f && q_on ? fx_m : 1400.0f);
            wr<float>(ram, 0x1CDDBC, fx_m > 0.0f && d3_on ? fx_m : 1800.0f);
            wr<float>(ram, 0x1CDDC0, fx_m > 0.0f && sort_on ? 1992.0f : 1.0e30f);
        }
        static std::string last_fx;
        char buf[700];
        float a = 0, b = 0, c = 0; std::memcpy(&a, ram + 0x1CDDB8, 4); std::memcpy(&b, ram + 0x1CDDBC, 4); std::memcpy(&c, ram + 0x1CDDC0, 4);
        std::snprintf(buf, sizeof buf, "SKYO_FX68_DIST=%.1f m (unset = SKYO_MARKER_DIST, 0 = stock), QUAD=%d 3D=%d SORT=%d, class 0x68 patch installed: %s; RAM quad cut 0x1CDDB8 = %.1f (stock 1400), 3D cut 0x1CDDBC = %.1f (stock 1800), sort clamp 0x1CDDC0 = %g (stock 1e30; 1992 = on)%s",
                      static_cast<double>(fx_m), q_on ? 1 : 0, d3_on ? 1 : 0, sort_on ? 1 : 0, fcave ? "YES" : "NO", static_cast<double>(a), static_cast<double>(b), static_cast<double>(c),
                      (fx_m > 0.0f && !fcave) ? "; SKYO_FX68_DIST has NO effect on this build" : "");
        if (last_fx != buf) { last_fx = buf; std::fprintf(stderr, "[skyo-fx68] field %llu: %s\n", static_cast<unsigned long long>(frame), buf); }
    }
    // B143 SKYO_FX67_DIST=<metres> (unset = follows SKYO_FX68_DIST / SKYO_MARKER_DIST; 0 = stock 1800 / no sort clamp) and SKYO_POOL_SPAWN=<metres> (default 6000; 0 = stock 2300 / 2500): the class 0x67 see-through quads (the pool above the first
    // Labyrinth waterfall, TBP 0x2f1f, routine 0x1A9A90, record type 134): per-quad cut 0x1CDDD4 (stock 1800.0, SKYO_FX67_CUT=0 leaves it), sort-depth clamp 0x1CDDD8 (stock 1e30; SKYO_FX67_SORT=0 leaves it; 1992 = on), and for record
    // type 134 ONLY a bigger actor spawn box 0x1CDDDC (metres, stock 2300; SKYO_POOL_SPAWN_BOX=0 leaves it) with a despawn box 0x1CDDE0 (metres << 15, stock 2500, = spawn + 200 m; SKYO_POOL_SPAWN_DESPAWN=0 leaves it). Needs the far_cave
    // pnach (B143 words). Every other actor type keeps 2300 / 2500 exactly. Log lines [skyo-pool]. Docs OBJECT_POPIN.md.
    {
        static const float fx67_m = [] {
            const char *e = std::getenv("SKYO_FX67_DIST");
            if (e && *e) { const float f = env_f("SKYO_FX67_DIST", 0.0f); return f > 0.0f ? std::min(f, 30000.0f) : 0.0f; }
            const char *e2 = std::getenv("SKYO_FX68_DIST");
            if (e2 && *e2) { const float f = env_f("SKYO_FX68_DIST", 0.0f); return f > 0.0f ? std::min(f, 30000.0f) : 0.0f; }
            const float m = env_f("SKYO_MARKER_DIST", 0.0f); return m > 0.0f ? std::min(m, 30000.0f) : 0.0f; }();
        static const bool c67_on = env_on("SKYO_FX67_CUT", true), s67_on = env_on("SKYO_FX67_SORT", true);
        static const float pool_m = [] { const float f = env_f("SKYO_POOL_SPAWN", 6000.0f); return f > 0.0f ? std::min(f, 20000.0f) : 0.0f; }();
        static const bool pb_on = env_on("SKYO_POOL_SPAWN_BOX", true), pd_on = env_on("SKYO_POOL_SPAWN_DESPAWN", true);
        const bool pcave = rd<std::uint32_t>(ram, 0x1A9AC8) == 0x3C01001Du && rd<std::uint32_t>(ram, 0x1A9ACC) == 0xC42CDDD4u && rd<std::uint32_t>(ram, 0x1A9BA0) == 0x0C073779u &&
                           // B203: the four jal sites may call the fx helpers 0x1CD998 / 0x1CD9E0, which go on to B143's for every other type
                           (rd<std::uint32_t>(ram, 0x1D959C) == 0x0C07377Du || rd<std::uint32_t>(ram, 0x1D959C) == 0x0C073666u) && (rd<std::uint32_t>(ram, 0x1D95C4) == 0x0C07377Du || rd<std::uint32_t>(ram, 0x1D95C4) == 0x0C073666u) &&
                           (rd<std::uint32_t>(ram, 0x182D08) == 0x0C073786u || rd<std::uint32_t>(ram, 0x182D08) == 0x0C073678u) && (rd<std::uint32_t>(ram, 0x182D38) == 0x0C073786u || rd<std::uint32_t>(ram, 0x182D38) == 0x0C073678u) &&
                           rd<std::uint32_t>(ram, 0x1CDDE4) == 0x3C01001Du && rd<std::uint32_t>(ram, 0x1CDDEC) == 0x080670D4u && rd<std::uint32_t>(ram, 0x1CDDF4) == 0x04420001u && rd<std::uint32_t>(ram, 0x1CDE18) == 0x00A3102Au && rd<std::uint32_t>(ram, 0x1CDE3C) == 0x0065102Au;
        const float spawn_use = pool_m > 2300.0f && pb_on ? pool_m : 2300.0f;
        const float despawn_use = pool_m > 2300.0f && pd_on ? std::max(2500.0f, pool_m + 200.0f) : 2500.0f;
        if (pcave) {
            wr<float>(ram, 0x1CDDD4, fx67_m > 0.0f && c67_on ? fx67_m : 1800.0f);
            wr<float>(ram, 0x1CDDD8, fx67_m > 0.0f && s67_on ? 1992.0f : 1.0e30f);
            wr<std::uint32_t>(ram, 0x1CDDDC, static_cast<std::uint32_t>(spawn_use));
            wr<std::uint32_t>(ram, 0x1CDDE0, static_cast<std::uint32_t>(despawn_use) << 15);
        }
        static std::string last_pool;
        char buf[900];
        float a = 0, c = 0; std::memcpy(&a, ram + 0x1CDDD4, 4); std::memcpy(&c, ram + 0x1CDDD8, 4);
        std::snprintf(buf, sizeof buf, "SKYO_FX67_DIST=%.1f m (unset = SKYO_FX68_DIST / SKYO_MARKER_DIST, 0 = stock) CUT=%d SORT=%d, SKYO_POOL_SPAWN=%.0f m (0 = stock) BOX=%d DESPAWN=%d, class 0x67 / pool-spawn patch installed: %s; RAM quad cut 0x1CDDD4 = %.1f (stock 1800), sort clamp 0x1CDDD8 = %g (stock 1e30; 1992 = on), "
                      "type-134 spawn box 0x1CDDDC = %u m (stock 2300), despawn box 0x1CDDE0 = %u m (stock 2500)%s",
                      static_cast<double>(fx67_m), c67_on ? 1 : 0, s67_on ? 1 : 0, static_cast<double>(pool_m), pb_on ? 1 : 0, pd_on ? 1 : 0, pcave ? "YES" : "NO", static_cast<double>(a), static_cast<double>(c),
                      rd<std::uint32_t>(ram, 0x1CDDDC), rd<std::uint32_t>(ram, 0x1CDDE0) >> 15, ((fx67_m > 0.0f || pool_m > 0.0f) && !pcave) ? "; SKYO_FX67_DIST / SKYO_POOL_SPAWN have NO effect on this build" : "");
        if (last_pool != buf) { last_pool = buf; std::fprintf(stderr, "[skyo-pool] field %llu: %s\n", static_cast<unsigned long long>(frame), buf); }
        // pool census (log only, every 30 fields): actors alive with type 134 (actor +0x17C != 0, type halfword +0x188), nearest one (max of |dx|, |dz| to the aircraft 0x457210, 17.15 fixed), actor pool (400; free count 0x284074) and node pool (512; free
        // count 0x283F30) use now and the worst so far; a line when the number of type-134 actors changes and every 600 fields.
        if (frame % 30 == 0) {
            static int last_n = -1, worst_a = 0, worst_n = 0;
            static std::uint64_t last_log = 0;
            const int used_a = 400 - static_cast<int>(rd<std::uint32_t>(ram, 0x284074)), used_n = 512 - static_cast<int>(rd<std::uint32_t>(ram, 0x283F30));
            worst_a = std::max(worst_a, used_a); worst_n = std::max(worst_n, used_n);
            const std::int64_t ax = static_cast<std::int64_t>(rd<std::uint64_t>(ram, 0x457210 + 0x30)) >> 15, az = static_cast<std::int64_t>(rd<std::uint64_t>(ram, 0x457210 + 0x40)) >> 15;
            int n134 = 0; std::int64_t nearest = -1;
            for (int i = 0; i < 400; ++i) {
                const std::uint32_t base = 0x458040u + 0x700u * static_cast<std::uint32_t>(i);
                if (rd<std::uint32_t>(ram, base + 0x17C) == 0 || (rd<std::uint16_t>(ram, base + 0x188) & 0xFFFFu) != 134) continue;
                ++n134;
                const std::int64_t dx = std::llabs((static_cast<std::int64_t>(rd<std::uint64_t>(ram, base + 0x30)) >> 15) - ax), dz = std::llabs((static_cast<std::int64_t>(rd<std::uint64_t>(ram, base + 0x40)) >> 15) - az);
                const std::int64_t d = std::max(dx, dz);
                if (nearest < 0 || d < nearest) nearest = d;
            }
            if (n134 != last_n || frame - last_log >= 600) {
                last_n = n134; last_log = frame;
                std::fprintf(stderr, "[skyo-pool] field %llu: type-134 actors alive %d, nearest %lld m (max of |dx|,|dz|); actor pool used %d/400 (worst %d), node pool used %d/512 (worst %d)\n", static_cast<unsigned long long>(frame), n134, static_cast<long long>(nearest), used_a, worst_a, used_n, worst_n);
            }
        }
    }
    // B203 SKYO_FX_SPAWN=<metres> (default 4000 again since B215: with B212's compiled VU0 routines the falls run at full speed; 0 = stock; max 20000), SKYO_FX_SPAWN_MIST and SKYO_FX_SPAWN_SURF (both default 1 since B226): chimney smoke (record type 172), waterfall foam (139) and, with MIST=1, mist (110) and, with SURF=1, surf at the rocks (126) get their actor at this distance instead of
    // the spawn box of 2300 m, with a despawn box 200 m beyond it. NO other type changes (set pieces and triggers fire by distance). At the STOCK draw distance nothing changes. Needs the far_cave pnach (B203 words). Docs OBJECT_POPIN.md.
    {
        static const float fx_m = [] { const float f = env_f("SKYO_FX_SPAWN", 4000.0f); return f > 0.0f ? std::min(f, 20000.0f) : 0.0f; }();
        static const bool mist = env_on("SKYO_FX_SPAWN_MIST", true), surf = env_on("SKYO_FX_SPAWN_SURF", true);
        const bool cave = rd<std::uint32_t>(ram, 0x1D959C) == 0x0C073666u && rd<std::uint32_t>(ram, 0x1D95C4) == 0x0C073666u && rd<std::uint32_t>(ram, 0x182D08) == 0x0C073678u && rd<std::uint32_t>(ram, 0x182D38) == 0x0C073678u &&
                          rd<std::uint32_t>(ram, 0x1CD998) == 0x2481FF92u && rd<std::uint32_t>(ram, 0x1CD9B0) == 0x00231816u && rd<std::uint32_t>(ram, 0x1CD9E0) == 0x94820188u && rd<std::uint32_t>(ram, 0x1CD9FC) == 0x00410816u;
        const bool stock = skyovr::fog_stock_step(), on = cave && fx_m > 2300.0f && !stock;
        const std::uint64_t mask = on ? (1ull << (172 - 110)) | (1ull << (139 - 110)) | (mist ? 1ull : 0ull) | (surf ? 1ull << (126 - 110) : 0ull) : 0ull;
        const float spawn_m = on ? fx_m : 2300.0f, despawn_m = on ? std::max(2500.0f, fx_m + 200.0f) : 2500.0f;
        if (cave) {
            wr<std::uint32_t>(ram, 0x1CD988, static_cast<std::uint32_t>(mask));
            wr<std::uint32_t>(ram, 0x1CD98C, static_cast<std::uint32_t>(mask >> 32));
            wr<std::uint32_t>(ram, 0x1CD990, static_cast<std::uint32_t>(spawn_m));
            wr<std::uint32_t>(ram, 0x1CD994, static_cast<std::uint32_t>(despawn_m) << 15);
        }
        static std::string last_fxs;
        char buf[500];
        std::snprintf(buf, sizeof buf, "SKYO_FX_SPAWN=%.0f m (0 = stock) SKYO_FX_SPAWN_MIST=%d SKYO_FX_SPAWN_SURF=%d, fx-spawn patch installed: %s, draw distance STOCK: %s -> %s: types 172 (smoke), 139 (foam)%s%s spawn at %.0f m, despawn at %.0f m; type mask %08X%08X; every other type as before%s",
                      static_cast<double>(fx_m), mist ? 1 : 0, surf ? 1 : 0, cave ? "YES" : "NO", stock ? "yes" : "no", on ? "ON" : "OFF", mist ? ", 110 (mist)" : "", surf ? ", 126 (surf)" : "", static_cast<double>(spawn_m), static_cast<double>(despawn_m),
                      static_cast<unsigned>(mask >> 32), static_cast<unsigned>(mask), (fx_m > 0.0f && !cave) ? "; SKYO_FX_SPAWN has NO effect on this build" : "");
        if (last_fxs != buf) { last_fxs = buf; std::fprintf(stderr, "[skyo-fx] field %llu: %s\n", static_cast<unsigned long long>(frame), buf); }
        // B231 SKYO_FX_SPAWN_TUBES (default 1; 0 = as before): stage 10's air-current tubes (record type 80, class 0x27) get their actor at SKYO_FX_SPAWN metres (despawn 200 m beyond) and are drawn to that depth
        // instead of 2000 m. Their moving rings and their strip on the round map stay limited to tubes within the old 2300 m box, so the near tubes keep all of the 20 shared rings. Push and sound are
        // the game's own inside test (a tube is at most 1900 m long, so the plane can only be inside one whose actor existed before too). Only in stage 10 (stage word 0x282EA4): the tube draw
        // routine 0x1A36B0 is shared with other effect classes. Needs the far_cave pnach (B231 words). Follows SKYO_FX_SPAWN and draw distance STOCK. Docs LATE_OBJECTS.md "Fix (B231)".
        {
            static const bool tubes = env_on("SKYO_FX_SPAWN_TUBES", true);
            const bool tcave = cave && rd<std::uint32_t>(ram, 0x1CD9D8) == 0x08073466u && rd<std::uint32_t>(ram, 0x1CDA24) == 0x08073471u && rd<std::uint32_t>(ram, 0x1CD198) == 0x24030050u &&
                               rd<std::uint32_t>(ram, 0x1CD204) == 0x0043102Au && rd<std::uint32_t>(ram, 0x1A3704) == 0x3C01001Du && rd<std::uint32_t>(ram, 0x1A3708) == 0xC420D188u &&
                               rd<std::uint32_t>(ram, 0x1A37C8) == 0x0C07347Du && rd<std::uint32_t>(ram, 0x174700) == 0x0C07349Au && rd<std::uint32_t>(ram, 0x17478C) == 0x0C073481u;
            const std::uint32_t stage = rd<std::uint32_t>(ram, 0x282EA4);
            const bool ton = tcave && tubes && !stock && fx_m > 2300.0f && stage == 10;
            if (tcave) {
                wr<std::uint32_t>(ram, 0x1CD180, ton ? static_cast<std::uint32_t>(fx_m) : 2300u);
                wr<std::uint32_t>(ram, 0x1CD184, (ton ? static_cast<std::uint32_t>(std::max(2500.0f, fx_m + 200.0f)) : 2500u) << 15);
                wr<float>(ram, 0x1CD188, ton ? fx_m : 2000.0f);
                wr<float>(ram, 0x1CD18C, ton ? 1992.0f : 1.0e30f);
                wr<std::uint32_t>(ram, 0x1CD190, ton ? 2300u << 15 : 0x7FFFFFFFu);
            }
            static std::string last_tube;
            char tb[400];
            std::snprintf(tb, sizeof tb, "SKYO_FX_SPAWN_TUBES=%d, tube patch installed: %s, stage %u -> %s: air-current tubes (type 80) spawn at %u m, drawn to %.0f m; rings and map strips %s%s",
                          tubes ? 1 : 0, tcave ? "YES" : "NO", stage, ton ? "ON" : "OFF", ton ? static_cast<std::uint32_t>(fx_m) : 2300u, static_cast<double>(ton ? fx_m : 2000.0f),
                          ton ? "only within 2300 m" : "as the game", (tubes && fx_m > 0.0f && !tcave) ? "; SKYO_FX_SPAWN_TUBES has NO effect on this build" : "");
            if (last_tube != tb) { last_tube = tb; std::fprintf(stderr, "[skyo-tube] field %llu: %s\n", static_cast<unsigned long long>(frame), tb); }
        }
        // counts (log only): actors used of 400 (free count 0x284074) and effects used of 512 (free count 0x283ED0), worst of every field. SKYO_FX_LOG=1 (default 0, test): a line for every actor that appears (type, distance)
        // and the aircraft position every 100 fields.
        static int worst_a = 0, worst_e = 0;
        const int ua = 400 - static_cast<int>(rd<std::uint32_t>(ram, 0x284074)), ue = 512 - static_cast<int>(rd<std::uint32_t>(ram, 0x283ED0));
        static bool seen_a = false, seen_e = false;   // B206: before the game sets its pools up the free count is 0 (read as "all used")
        seen_a = seen_a || ua != 400, seen_e = seen_e || ue != 512;
        if (seen_a && ua >= 0 && ua <= 400) worst_a = std::max(worst_a, ua);
        if (seen_e && ue >= 0 && ue <= 512) worst_e = std::max(worst_e, ue);
        if (frame % 600 == 0) std::fprintf(stderr, "[skyo-fx] field %llu: actors used %d/400 (worst %d), effects used %d/512 (worst %d)\n", static_cast<unsigned long long>(frame), ua, worst_a, ue, worst_e);
        static const bool fxlog = env_on("SKYO_FX_LOG", false);
        if (fxlog) {
            static std::uint32_t was[400];   // type + 1 of the actor in the slot, 0 = free
            const std::int64_t ax = static_cast<std::int64_t>(rd<std::uint64_t>(ram, 0x457210 + 0x30)) >> 15, ay = static_cast<std::int64_t>(rd<std::uint64_t>(ram, 0x457210 + 0x38)) >> 15, az = static_cast<std::int64_t>(rd<std::uint64_t>(ram, 0x457210 + 0x40)) >> 15;
            for (int i = 0; i < 400; ++i) {
                const std::uint32_t base = 0x458040u + 0x700u * static_cast<std::uint32_t>(i);
                const std::uint32_t now = rd<std::uint32_t>(ram, base + 0x17C) == 0 ? 0u : (rd<std::uint16_t>(ram, base + 0x188) & 0xFFFFu) + 1u;
                if (now == was[i]) continue;
                was[i] = now;
                if (!now) continue;
                const std::int64_t x = static_cast<std::int64_t>(rd<std::uint64_t>(ram, base + 0x30)) >> 15, z = static_cast<std::int64_t>(rd<std::uint64_t>(ram, base + 0x40)) >> 15;
                std::fprintf(stderr, "[skyo-fx] field %llu: spawn type %u dist %lld m at %lld %lld slot %d\n", static_cast<unsigned long long>(frame), now - 1u, static_cast<long long>(std::max(std::llabs(x - ax), std::llabs(z - az))),
                             static_cast<long long>(x), static_cast<long long>(z), i);
            }

            if (frame % 100 == 0) std::fprintf(stderr, "[skyo-fx] field %llu: aircraft %lld %lld %lld, actors %d, effects %d (worst %d / %d)\n", static_cast<unsigned long long>(frame), static_cast<long long>(ax), static_cast<long long>(ay), static_cast<long long>(az), ua, ue, worst_a, worst_e);
        }
    }
    if (frame % 600 == 0) {
        float f2834 = 0;
        std::memcpy(&f2834, ram + 0x2834A0, 4);
        const std::uint8_t *vc = skyo_vu0_code_ptr();
        const std::uint32_t ra = rd<std::uint32_t>(ram, 0x22DA78), rb = rd<std::uint32_t>(ram, 0x22DC40), rc = rd<std::uint32_t>(ram, 0x22DCF0);
        const std::uint32_t wf = rd<std::uint32_t>(ram, 0x225744), wc = rd<std::uint32_t>(ram, 0x225748);
        char vu[160] = "VU0 micro n/a";
        if (vc) {
            const float want = far_m > 0.0f && far_vu0() ? far_m : g_lw_vu0 > 0.0f ? g_lw_vu0 : 2000.0f, rej = want != 2000.0f ? want + 1000.0f : 3000.0f;
            std::snprintf(vu, sizeof vu, "VU0 micro memory words: %.0f x%d, %.0f x%d (expected far; 2 in the program), %.0f x%d (reject; 1)", want, vu0_count(vc, fbits(want)), 2000.0f, vu0_count(vc, fbits(2000.0f)), rej, vu0_count(vc, fbits(rej)));
        }
        std::fprintf(stderr, "[skyo-far] field %llu: 0x2834A0 = %.2f m; RAM words far base %.1f (%08X), chunk range %08X, ELF 22DA78 = %.1f, 22DC40 = %.1f, 22DCF0 = %.1f; %s\n", static_cast<unsigned long long>(frame), f2834,
                     *reinterpret_cast<const float *>(&wf), wf, wc, *reinterpret_cast<const float *>(&ra), *reinterpret_cast<const float *>(&rb), *reinterpret_cast<const float *>(&rc), vu);
    }
}
// SKYO_UNLOCK_PLANES=all | <comma list of aircraft indices 3-10> (default OFF; docs\PLANE_UNLOCK.md, 2nd section): sets bit 0x80 (writes BYTE 0x81) in the per-aircraft availability
// bytes: 3 SHINDEN 0x384163, 4 SHINDEN-KAI 0x384164, 5 Stealth 0x3840F8, 6 Me-262 0x3840F9, 7 F4U 0x3840FA, 8 AUTOGYRO 0x3840FB, 9 UFO SILVER 0x3840FC, 10 UFO GOLD 0x3840FD.
// 0-2 are always available (ignored). 0x383C78 is no longer written. Works flat too. Starts once 0x3825F0 holds "Bf-109" (save loaded); re-checked every 60 fields.
void unlock_planes_vblank(std::uint64_t frame, std::uint8_t *ram) {
    // B125: the default is OFF (the built-in table no longer sets it); PC OPTIONS > GAME > UNLOCK ALL PLANES sets the variable live (read again every 30 fields). Turning it OFF puts back the bytes that were not set before we wrote them (a game saved while ON keeps them).
    static const std::uint32_t addr[11] = {0, 0, 0, 0x384163u, 0x384164u, 0x3840F8u, 0x3840F9u, 0x3840FAu, 0x3840FBu, 0x3840FCu, 0x3840FDu};
    static unsigned mask = 0;
    static int state = -1;
    static std::uint8_t orig[11] = {};
    static bool have_orig[11] = {};
    static bool logged[11] = {};
    if (state < 0 || frame % 30 == 0) {
        const char *v = std::getenv("SKYO_UNLOCK_PLANES");
        unsigned m = 0;
        if (v && *v) {
            std::string t(v);
            if (t == "all" || t == "1") m = 0x7F8u;
            else for (std::size_t p = 0; p < t.size();) {
                std::size_t q = t.find(',', p); if (q == std::string::npos) q = t.size();
                const int i = std::atoi(t.substr(p, q - p).c_str());
                if (i >= 3 && i <= 10) m |= 1u << i;
                p = q + 1;
            }
        }
        const int ns = m ? 1 : 0;
        if (state < 0 || ns != state || m != mask) {
            if (state == 1 && ns == 0) {   // switched OFF: the bytes we set go back to what they were
                for (int i = 3; i < 11; ++i) if (have_orig[i] && !(orig[i] & 0x80) && (rd<std::uint8_t>(ram, addr[i]) & 0x80)) wr<std::uint8_t>(ram, addr[i], orig[i]);
                for (int i = 3; i < 11; ++i) have_orig[i] = false, logged[i] = false;
            }
            state = ns, mask = m;
            std::fprintf(stderr, "[skyo-unlock] SKYO_UNLOCK_PLANES=%s -> aircraft mask 0x%03X (%s); writes BYTE 0x81 (bit 0x80) to per-aircraft bytes 0x384163,0x384164,0x3840F8..0x3840FD for aircraft 3..10 (field %llu)\n", v && *v ? v : "(unset)", mask, state ? "ON" : "OFF", static_cast<unsigned long long>(frame));
        }
    }
    if (!state) return;
    const bool loaded = std::memcmp(ram + 0x3825F0, "Bf-109", 6) == 0;
    static bool said = false;
    if (loaded && !said) { said = true; std::fprintf(stderr, "[skyo-unlock] save loaded at field %llu (0x3825F0 = \"Bf-109\")\n", static_cast<unsigned long long>(frame)); }
    if (loaded && frame % 60 == 0) {
        for (int i = 3; i < 11; ++i) {
            if (!(mask & (1u << i))) continue;
            const std::uint32_t a = addr[i];
            const std::uint8_t b = rd<std::uint8_t>(ram, a);
            if (b & 0x80) continue;
            if (!have_orig[i]) have_orig[i] = true, orig[i] = b;
            wr<std::uint8_t>(ram, a, 0x81);
            if (!logged[i]) {
                logged[i] = true;
                char nm[33] = {};
                std::memcpy(nm, ram + 0x3825F0 + i * 0xE4, 32);
                for (char &c : nm) if (c && (c < 32 || c > 126)) c = '?';
                std::fprintf(stderr, "[skyo-unlock] wrote 0x81 (was 0x%02X) to 0x%06X (aircraft %d %s) at field %llu\n", b, a, i, nm, static_cast<unsigned long long>(frame));
            }
        }
    }
    if (loaded && frame % 600 == 0) {
        std::fprintf(stderr, "[skyo-unlock] field %llu: bytes 3..10: ", static_cast<unsigned long long>(frame));
        for (int i = 3; i < 11; ++i) std::fprintf(stderr, "%02X ", static_cast<unsigned>(rd<std::uint8_t>(ram, addr[i])));
        std::fprintf(stderr, "\n");
    }
}
// SKYO_VR_FAROBJ_ANIM / SKYO_ANIM_TRIGGER (docs\OBJECT_POPIN.md I1 Q2, B6). The renderer registers the records of the animated and one-shot types; each vblank the actors holding them are found through
// (ring slot -> chunk, record index), the live angles are published for the renderer, and the one-shot trigger distance actor+0x1AC (= rec+8: checked against the record, never written when it differs) is raised.
std::mutex g_anim_m;
std::unordered_map<std::uint32_t, SkyoFoInfo> g_fo_info;   // key (cz * 40 + cx) * 0x400 + idx
bool g_fo_anim = false;
float g_fo_trig = 0.0f;
std::atomic<bool> g_fo_ready{false};
std::vector<SkyoFoLive> g_live;
std::uint64_t g_live_frame = ~0ull, g_live_step = 0;
std::uint32_t g_trig_writes = 0, g_trig_mismatch = 0;
bool trigger_type(unsigned t) { return (t >= 36 && t <= 44) || t == 48 || t == 51 || t == 66 || t == 169; }
void far_anim_vblank(std::uint64_t frame, std::uint8_t *ram, const std::int32_t *wanted, const std::uint8_t *obj) {
    if (!g_fo_ready.load()) return;
    std::vector<SkyoFoLive> live;
    static const bool phase = [] { const char *v = std::getenv("SKYO_VR_FAROBJ_PHASE"); return !(v && v[0] == '0'); }();
    for (std::uint32_t a = 0; a < 400; ++a) {
        const std::uint32_t b = 0x458040u + a * 0x700u;
        const std::uint32_t slot = rd<std::uint16_t>(ram, b + 0x1BA), idx = rd<std::uint16_t>(ram, b + 0x1BC);
        if (slot >= 9 || idx >= 0x400 || wanted[slot] < 0 || !(obj[slot * 0x400 + idx] & 2)) continue;
        const std::uint32_t cx = static_cast<std::uint32_t>(wanted[slot]) & 255u, cz = (static_cast<std::uint32_t>(wanted[slot]) >> 8) & 255u;
        const auto it = g_fo_info.find((cz * 40u + cx) * 0x400u + idx);   // read-only after registration
        if (it == g_fo_info.end()) continue;
        const SkyoFoInfo &fi = it->second;
        // B222: a destroyed actor keeps its slot, record index and node count (but its angle is stale); the destroy routine 0x182E88 clears +0x17C
        const bool alive = !phase || (rd<std::uint32_t>(ram, b + 0x17C) != 0 && rd<std::uint16_t>(ram, b + 0x1B8) > 0);
        if (g_fo_anim && alive && (fi.typ == 168 || fi.typ == 56)) {
            SkyoFoLive l{};
            l.cx = static_cast<std::uint16_t>(cx), l.cz = static_cast<std::uint16_t>(cz), l.idx = static_cast<std::uint16_t>(idx), l.typ = fi.typ;
            l.a0 = rd<float>(ram, b + 0xA0), l.a4 = rd<float>(ram, b + 0xA4), l.inst = 1e30f;
            if (fi.typ == 168) {   // actor+0x1C4 = s16 list of the model's node instances, +0x1DA = node 11 (I1); instances 0x38FF50 + i * 0x150, angle at +0x80
                const std::uint32_t ni = rd<std::uint16_t>(ram, b + 0x1DA);
                if (ni < 0x400u) { const float v = rd<float>(ram, 0x38FF50u + ni * 0x150u + 0x80u); if (v > -181.0f && v < 181.0f && std::fabs(rd<float>(ram, b + 0x1AC) - fi.r8) < 1e-3f) l.inst = v; }
            }
            live.push_back(l);
        }
        if (g_fo_trig > 0.0f && trigger_type(fi.typ) && fi.r8 > 0.0f) {
            const float cur = rd<float>(ram, b + 0x1AC), want = std::min(g_fo_trig, 2200.0f);
            if (std::fabs(cur - fi.r8) < 1e-3f) {
                if (want > cur) {
                    wr<float>(ram, b + 0x1AC, want);
                    if (++g_trig_writes <= 40) std::fprintf(stderr, "[skyo-trigger] vblank %llu actor %u type %u chunk (%u,%u) rec %u: trigger distance actor+0x1AC %.0f -> %.0f m\n", static_cast<unsigned long long>(frame), a, fi.typ, cx, cz, idx, static_cast<double>(cur), static_cast<double>(want));
                }
            } else if (cur != want && ++g_trig_mismatch <= 6) std::fprintf(stderr, "[skyo-trigger] vblank %llu actor %u type %u chunk (%u,%u) rec %u: actor+0x1AC = %.3f differs from the record's %.3f and is not our value: NOT written\n", static_cast<unsigned long long>(frame), a, fi.typ, cx, cz, idx, static_cast<double>(cur), static_cast<double>(fi.r8));
        }
    }
    ps2::blk::Lock<std::mutex> l(g_anim_m, "g_anim_m");
    g_live.swap(live), g_live_frame = frame, g_live_step = rd<std::uint64_t>(ram, 0x283FA0u);
}
// ------------------------------------------------------------------------------------------------ lightning (docs\LIGHTNING.md, B58)
// SKYO_LIGHTNING = 0 (default) | reduced | full (1 = full), SKYO_LIGHTNING_STRENGTH 0..1 (default 0.35 reduced, 1.0 full), SKYO_LIGHTNING_LOG=1 (the strike log alone, read only), SKYO_LIGHTNING_KEY (virtual-key code, default 0x77 = F8, with Shift; 0 = none).
// Read only: each vblank the 512 slots of the effect pool 0x3C7440 (0x440 bytes each) are scanned for class 0x1D with bit 31 of the flags; a new slot, or a smaller age than last time, is a new strike.
// The renderer gets one extra light (FarRec::lt, Mesh::far_lt): intensity 0..1 (envelope and strength applied here), the strike's x, z, the bolt's top y (-800) and bottom y (game y, down positive: the sea 0 or the land under it), vertical flag, age in fields.
// Never more than one of our flashes per second, whatever the mode. Nothing is written to the game.
struct LtState {
    bool init = false;
    int mode = 0, cfg_mode = 0;       // 0 off, 1 reduced, 2 full
    float strength = 0.35f;
    bool log = false;
    int key = 0x77;
    std::uint64_t delay = 1;   // SKYO_LIGHTNING_DELAY: fields from the pool scan to the first lit picture (the picture of a field shows what the pool had one field earlier: 1 puts the light with the bolt)
    bool was[512] = {};
    std::uint32_t last_age[512] = {};
    bool cur_valid = false;
    std::uint64_t start = 0, last_accept = 0;
    bool have_accept = false;
    double x = 0, z = 0, ytop = -800.0, ybot = 0.0;
    bool vertical = true;
    std::uint32_t strikes = 0, accepted = 0, limited = 0;
    bool key_last = false;
    float out[12] = {};
    bool cut_valid = false;   // B59: a vertical bolt of the game is alive over land: the picture cuts it at the ground
    std::uint64_t cut_until = 0;
    double cut_y = 0.0;
};
LtState g_lt;
void lt_init() {
    g_lt.init = true;
    const char *m = std::getenv("SKYO_LIGHTNING");
    int mode = 0;
    if (m && *m) { if (!std::strcmp(m, "reduced")) mode = 1; else if (!std::strcmp(m, "full") || !std::strcmp(m, "1")) mode = 2; }
    g_lt.cfg_mode = g_lt.mode = mode;
    const char *s = std::getenv("SKYO_LIGHTNING_STRENGTH");
    g_lt.strength = s && *s ? std::min(1.0f, std::max(0.0f, static_cast<float>(std::atof(s)))) : (mode == 2 ? 1.0f : 0.35f);
    const char *l = std::getenv("SKYO_LIGHTNING_LOG");
    g_lt.log = (l && l[0] == '1') || mode != 0;
    if (const char *k = std::getenv("SKYO_LIGHTNING_KEY")) g_lt.key = std::atoi(k);
    if (const char *k = std::getenv("SKYO_LIGHTNING_DELAY")) g_lt.delay = static_cast<std::uint64_t>(std::max(0, std::atoi(k)));
    std::fprintf(stderr, "[skyo-lightning] SKYO_LIGHTNING %s (0 | reduced | full; default 0), strength %.2f (SKYO_LIGHTNING_STRENGTH), strike log %s (SKYO_LIGHTNING_LOG), key Shift+%s (SKYO_LIGHTNING_KEY): lightning light on / off\n", mode == 0 ? "0 (off)" : mode == 1 ? "reduced" : "full", static_cast<double>(g_lt.strength), g_lt.log ? "ON" : "off", g_lt.key ? "key code set" : "none");
}
void lightning_vblank(std::uint64_t frame, std::uint8_t *ram) {
    if (!g_lt.init) lt_init();
    LtState &L = g_lt;
    if (g_lt_button.exchange(false) && L.cfg_mode != 0) { L.mode = L.mode ? 0 : L.cfg_mode; L.cur_valid = false; std::fprintf(stderr, "[skyo-lightning] gamepad button: lightning light %s at vblank %llu\n", L.mode ? "ON" : "OFF", static_cast<unsigned long long>(frame)); }
    std::memset(L.out, 0, sizeof L.out);
    if (rd<std::uint32_t>(ram, 0x28432Cu) != 0u) L.out[11] = 1.0f;   // B259: the game's full-screen flash is on (also with our lightning off): add_fade_draws leaves it unscaled
    if (!L.log && L.cfg_mode == 0) return;
    if (L.key && L.cfg_mode != 0) {
        const bool d = (GetAsyncKeyState(0x10) & 0x8000) && (GetAsyncKeyState(L.key) & 0x8000);
        if (d && !L.key_last) { L.mode = L.mode ? 0 : L.cfg_mode; L.cur_valid = false; std::fprintf(stderr, "[skyo-lightning] key Shift+F8: lightning light %s at vblank %llu\n", L.mode ? "ON" : "OFF", static_cast<unsigned long long>(frame)); }
        L.key_last = d;
    }
    if (L.mode == 1 && rd<std::uint32_t>(ram, 0x28432Cu) != 0u) L.out[7] = std::max(0.05f, L.strength);   // reduced: the game's own full-screen flash (0x28432C, sources C and D) is scaled by the strength (vr_mesh.cpp add_fade_draws); full / off leave it as it is
    const std::uint32_t kPool = 0x3C7440u, kSlot = 0x440u;
    double eye[3];
    for (int i = 0; i < 3; ++i) eye[i] = static_cast<double>(rd<std::int64_t>(ram, 0x57A830u + 8u * i)) / 32768.0;
    for (std::uint32_t i = 0; i < 512; ++i) {
        const std::uint32_t b = kPool + i * kSlot;
        const std::uint32_t fl = rd<std::uint32_t>(ram, b), cls = rd<std::uint32_t>(ram, b + 8);
        if (!(fl & 0x80000000u) || cls != 0x1Du) { L.was[i] = false; continue; }
        const std::uint32_t age = rd<std::uint32_t>(ram, b + 0x24);
        const bool fresh = !L.was[i] || age < L.last_age[i];
        L.was[i] = true, L.last_age[i] = age;
        if (!fresh) continue;
        const int var = rd<std::uint8_t>(ram, b + 0x2C), lng = rd<std::uint8_t>(ram, b + 0x2D);
        const double x = static_cast<double>(rd<std::int64_t>(ram, b + 0x100)) / 32768.0, y = static_cast<double>(rd<std::int64_t>(ram, b + 0x108)) / 32768.0, z = static_cast<double>(rd<std::int64_t>(ram, b + 0x110)) / 32768.0;
        const bool vert = var == 1 || var == 2;
        double up = 0.0; bool tok = false;
        if (vert && skyo::landing::detail::loader::ready()) { up = skyo::landing::detail::terrain().up_wide(x, z, 25.0), tok = true; }
        ++L.strikes;
        if (L.mode != 0 && vert) { L.cut_valid = tok && up > 2.0; L.cut_y = -up; L.cut_until = frame + (lng ? 68u : 12u); }   // B59: SKYO_LIGHTNING_CUT (vr_mesh.cpp) cuts the game's vertical bolt at the ground under it (only over land: more than 2 m above the sea)
        const bool ok = L.mode != 0 && (!L.have_accept || frame - L.last_accept >= 60);
        if (L.mode != 0 && !ok) ++L.limited;
        if (L.log)
            std::fprintf(stderr, "[skyo-lightning] vblank %llu: new bolt slot %u variant %d long %d (%s) at (%.0f, %.0f, %.0f) m age %u, %.0f m from the eye (dx %.0f dz %.0f), ground under it %.0f m (%s), game flash word 0x28432C %u n 0x283DB0 %u, storm setting 0x28434C %.1f -> %s\n",
                         static_cast<unsigned long long>(frame), i, var, lng, vert ? "vertical" : "horizontal", x, y, z, age, std::sqrt((x - eye[0]) * (x - eye[0]) + (z - eye[2]) * (z - eye[2])), x - eye[0], z - eye[2], up, tok ? "heightmap" : "sea / no heightmap yet",
                         rd<std::uint32_t>(ram, 0x28432Cu), rd<std::uint32_t>(ram, 0x283DB0u), static_cast<double>(rd<float>(ram, 0x28434Cu)), L.mode == 0 ? "light off" : ok ? "LIGHT STARTS" : "light skipped (less than 1 s after our last flash)");
        if (ok) {
            L.cur_valid = true, L.start = frame + L.delay, L.last_accept = frame, L.have_accept = true, ++L.accepted;
            L.x = x, L.z = z, L.ytop = -800.0, L.ybot = -up, L.vertical = vert;
        }
    }
    if (L.mode != 0 && L.cut_valid && frame < L.cut_until) L.out[8] = 1.0f, L.out[9] = static_cast<float>(L.cut_y);
    if (L.mode == 0 || !L.cur_valid) return;
    if (frame < L.start) return;
    const double a = static_cast<double>(frame - L.start);
    const double R = L.mode == 1 ? 3.0 : 1.0, F = 9.0;   // rise (fields; slower in reduced) and the fall: about 0.15 s
    double env = std::min(1.0, (a + 1.0) / R);
    if (a > R) env *= (1.0 - (a - R) / F) * (1.0 - (a - R) / F);
    if (a >= R + F) env = 0.0;
    if (L.mode == 2) env += 0.45 * std::max(0.0, 1.0 - std::fabs(a - (R + 5.0)) / 3.0);   // one weaker second pulse (full only)
    if (a >= R + F + 4.0) { L.cur_valid = false; return; }
    L.out[0] = static_cast<float>(std::min(1.0, env) * L.strength), L.out[1] = static_cast<float>(L.x), L.out[2] = static_cast<float>(L.z), L.out[3] = static_cast<float>(L.ytop), L.out[4] = static_cast<float>(L.ybot), L.out[5] = L.vertical ? 1.0f : 2.0f, L.out[6] = static_cast<float>(a);
}
struct FarRec { std::uint64_t step = 0; double ppos[2] = {}; std::uint32_t gmode = 0; std::int32_t aircraft = -1; float rpm = 0.0f; std::uint32_t sports = 0; std::uint64_t frame = ~0ull; double eye[3] = {}; bool own_ok = false; double apos[3] = {}; float att[9] = {}; std::int32_t wanted[9] = {}, resident[9] = {}; float light[28] = {}; float lt[12] = {}; std::uint8_t obj[9 * 0x400] = {}; bool night = false; };
std::mutex g_far_m;
FarRec g_far_ring[8];
std::uint64_t g_far_reuse = 0;
void far_land_vblank(std::uint64_t frame, std::uint8_t *ram) {
    lightning_vblank(frame, ram);
    if (!farland_requested()) return;
    skyo::trails::capture(frame, ram);   // B247: the wing-tip points of this vblank (read only)
    FarRec r;
    r.frame = frame;
    std::memcpy(r.lt, g_lt.out, sizeof r.lt);
    for (int i = 0; i < 3; ++i) r.eye[i] = static_cast<double>(rd<std::int64_t>(ram, 0x57A830u + 8u * i)) / 32768.0;
    if (smooth::available()) {   // SKYO_VR_SMOOTH_OUTSIDE: the own aircraft's pose, read at this vblank like the eye (docs\SMOOTH_OUTSIDE.md)
        bool ok = true;
        for (int i = 0; i < 3; ++i) r.apos[i] = static_cast<double>(rd<std::int64_t>(ram, 0x457240u + 8u * i)) / 32768.0, ok = ok && std::isfinite(r.apos[i]);
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.att[i * 3 + j] = rd<float>(ram, 0x4572C0u + 16u * i + 4u * j), ok = ok && std::isfinite(r.att[i * 3 + j]);
        if (ok) {   // a rotation matrix: rows of length 1 and the third row the cross product of the first two
            double n[3];
            for (int i = 0; i < 3; ++i) n[i] = std::sqrt(double(r.att[i * 3]) * r.att[i * 3] + double(r.att[i * 3 + 1]) * r.att[i * 3 + 1] + double(r.att[i * 3 + 2]) * r.att[i * 3 + 2]), ok = ok && std::fabs(n[i] - 1.0) < 0.02;
        }
        r.own_ok = ok;
    }
    for (int i = 0; i < 9; ++i) r.wanted[i] = rd<std::int32_t>(ram, 0x57AC80u + 4u * i), r.resident[i] = rd<std::int32_t>(ram, 0x585CC0u + 4u * i);
    for (int i = 0; i < 12; ++i) r.light[i] = rd<float>(ram, 0x57A640u + 4u * i);   // SKYO_VR_FARLAND_LIGHT (docs\FAR_TEX.md): L matrix rows q0..q2 (+ the discarded 4th row words of q3 are not read)
    for (int i = 0; i < 12; ++i) r.light[12 + i] = rd<float>(ram, 0x57A050u + 4u * i);
    for (int i = 0; i < 4; ++i) r.light[24 + i] = rd<float>(ram, 0x57A080u + 4u * i);
    skyo::cave::hold_light(r.light + 12);   // B273: nothing unless the game is dimming a cave
    if (skyo::nightblend::Light1 b; skyo::nightblend::blend(r.light, r.light + 12, b))   // B256 SKYO_VR_NIGHT_BLEND: light 1 in our copy; the same function changes the game's own light packets (dmac.cpp)
        for (int i = 0; i < 3; ++i) r.light[4 * i + 1] = b.d[i], r.light[16 + i] = b.c[i];
    r.aircraft = rd<std::int32_t>(ram, 0x283F24u), r.gmode = rd<std::uint32_t>(ram, 0x283F7Cu), r.rpm = rd<float>(ram, 0x3765C4u), r.sports = skyo::sports::g_look.load() ? 1u : 0u;   // B63 (docs\UFO_LOOK.md): read only; B65: the Sports Model look
    r.step = rd<std::uint64_t>(ram, 0x283FA0u);   // B222: stands still in the pause
    r.ppos[0] = static_cast<double>(rd<std::int64_t>(ram, 0x457240u)) / 32768.0, r.ppos[1] = static_cast<double>(rd<std::int64_t>(ram, 0x457250u)) / 32768.0;
    if (farobj_requested()) {   // SKYO_VR_FAROBJ: the spawn flags and the actors holding them, in the SAME vblank as the ring words (docs\OBJECT_POPIN.md O6)
        {   // B194 (SKYO_VR_FAROBJ_NIGHT): the game clock, the same window as its own choice of the wall texture at spawn (0x16A178.., 0x17DE34..: day = 21600..64800, both ends); not a time of day = day
            // B259: with the clock control on (Page Up / Page Down / Insert, PC OPTIONS) the word holds the mission's own time here and the shown time is the control's: take that one, or
            // walls and window lights never change (SKYO_VR_NIGHT_CLOCK=0 = the word, as before)
            static const bool shown = [] { const char *v = std::getenv("SKYO_VR_NIGHT_CLOCK"); return !(v && v[0] == '0'); }();
            const float t = shown && g_ck.active ? static_cast<float>(g_ck.T) : rd<float>(ram, kClock);
            r.night = std::isfinite(t) && t >= 0.0f && t < 86400.0f && !(t >= 21600.0f && t <= 64800.0f);
            // B254: 0 by day; up over 1200 s from 18:00; 1 through the night; down over 1200 s from 06:00
            float k = 0.0f;
            if (std::isfinite(t) && t >= 0.0f && t < 86400.0f) k = t > 64800.0f ? (t - 64800.0f) / 1200.0f : t <= 21600.0f ? 1.0f : 1.0f - (t - 21600.0f) / 1200.0f;
            g_night_glow.store(k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k);
        }
        for (int s = 0; s < 9; ++s) {
            if (r.wanted[s] < 0 || r.wanted[s] != r.resident[s]) continue;
            for (int i = 0; i < 0x400; ++i) r.obj[s * 0x400 + i] = rd<std::uint8_t>(ram, 0x3B9F50u + static_cast<std::uint32_t>(s) * 0x400u + static_cast<std::uint32_t>(i)) ? 1 : 0;
        }
        for (std::uint32_t a = 0; a < 400; ++a) {   // actor pool 0x458040, 0x700 B each: +0x1B8 model node count, +0x1BA ring slot, +0x1BC record index (0x1D9490 -> 0x1832A0 -> 0x1829C0), +0x17C != 0 once initialised
            const std::uint32_t b = 0x458040u + a * 0x700u;
            const std::uint32_t slot = rd<std::uint16_t>(ram, b + 0x1BA), idx = rd<std::uint16_t>(ram, b + 0x1BC);
            if (slot >= 9 || idx >= 0x400 || !rd<std::uint32_t>(ram, b + 0x17C)) continue;
            if ((r.obj[slot * 0x400 + idx] & 1) && rd<std::uint16_t>(ram, b + 0x1B8) > 0) r.obj[slot * 0x400 + idx] |= 2;
        }
        {   // SKYO_VR_FAROBJ_SORTCUT_CHECK=1 (test only, read-only): the draw layer of every node of each live actor, logged once per actor type + layer set. Draw nodes: 0x3BC380, 0x40 B each, +4 = texture index (AIM entry) = layer + 0x100; the game draws layers 0x45..0x4F (textures 325..335) through its sorted path (2000 m cut)
            static const bool chk = std::getenv("SKYO_VR_FAROBJ_SORTCUT_CHECK") && std::getenv("SKYO_VR_FAROBJ_SORTCUT_CHECK")[0] != '0';
            static std::set<std::uint64_t> seen;
            if (chk) for (std::uint32_t a = 0; a < 400; ++a) {
                const std::uint32_t b = 0x458040u + a * 0x700u;
                const std::uint32_t slot = rd<std::uint16_t>(ram, b + 0x1BA), idx = rd<std::uint16_t>(ram, b + 0x1BC), nn = rd<std::uint16_t>(ram, b + 0x1B8);
                if (slot >= 9 || idx >= 0x400 || !rd<std::uint32_t>(ram, b + 0x17C) || nn == 0 || nn > 64) continue;
                std::uint64_t key = rd<std::uint16_t>(ram, b + 0x188);
                std::string ls;
                for (std::uint32_t k = 0; k < nn; ++k) {
                    const std::int16_t ni = static_cast<std::int16_t>(rd<std::uint16_t>(ram, b + 0x1C4u + 2u * k));
                    if (ni < 0 || ni >= 0x200) continue;
                    const std::uint32_t nb = 0x3BC380u + static_cast<std::uint32_t>(ni) * 0x40u, tx = rd<std::uint32_t>(ram, nb + 4);
                    key = key * 1000003ull + tx;
                    ls += (ls.empty() ? "" : " ") + std::to_string(tx);
                }
                if (!seen.insert(key).second) continue;
                std::fprintf(stderr, "[skyo-obj] SORTCUT_CHECK actor type %u (chunk slot %u rec %u): %u nodes, draw-node +4 values (texture index = layer + 0x100): %s | sorted path = 325..335\n", rd<std::uint16_t>(ram, b + 0x188), slot, idx, nn, ls.c_str());
            }
        }
    }
    far_anim_vblank(frame, ram, r.wanted, r.obj);
    ps2::blk::Lock<std::mutex> l(g_far_m, "g_far_m");
    g_far_ring[frame & 7u] = r;
}
// SKYO_VR_FAROBJ_DIAG=1 (step 1 of O6): the hand-over lag. For the ring slot holding chunk SKYO_VR_FAROBJ_DIAG_CHUNK (default 36,32) log, whenever it changes: the spawn flag bytes of
// records 0..15, every actor that carries that slot (index, node count, +0x17C, type) and the aircraft position. With the mesh lines (TBP 0x1A40 triangles per field) this gives the lag
// flag -> first draw and flag cleared -> last draw. Read-only.
void farobj_diag_vblank(std::uint64_t frame, const std::uint8_t *ram) {
    if (!farobj_diag()) return;
    static int cx = -1, cz = -1;
    if (cx < 0) {
        cx = 36, cz = 32;
        if (const char *v = std::getenv("SKYO_VR_FAROBJ_DIAG_CHUNK")) std::sscanf(v, "%d,%d", &cx, &cz);
        std::fprintf(stderr, "[skyo-obj] DIAG ON: tracking chunk (%d,%d); lines: 'vbl' = vblank state changes, 'mesh' = TBP 0x1A40 triangle count changes (mesh field F pairs with vblank F+1)\n", cx, cz);
    }
    const std::int32_t word = cx | (cz << 8);
    int slot = -1;
    for (int s = 0; s < 9; ++s) if (rd<std::int32_t>(ram, 0x57AC80u + 4u * s) == word) slot = s;
    char fl[40] = {};
    std::string act;
    int ressl = -1;
    if (slot >= 0) {
        ressl = rd<std::int32_t>(ram, 0x585CC0u + 4u * slot) == word ? 1 : 0;
        for (int i = 0; i < 16; ++i) fl[i] = rd<std::uint8_t>(ram, 0x3B9F50u + static_cast<std::uint32_t>(slot) * 0x400u + i) ? '1' : '0';
        for (std::uint32_t a = 0; a < 400; ++a) {
            const std::uint32_t b = 0x458040u + a * 0x700u;
            if (rd<std::uint16_t>(ram, b + 0x1BA) != static_cast<std::uint32_t>(slot) || !rd<std::uint32_t>(ram, b + 0x17C)) continue;
            const std::uint32_t idx = rd<std::uint16_t>(ram, b + 0x1BC);
            if (idx >= 16) continue;
            char t[96];
            std::snprintf(t, sizeof t, " [a%u rec%u nodes%u live%08X type%u]", a, idx, static_cast<unsigned>(rd<std::uint16_t>(ram, b + 0x1B8)), static_cast<unsigned>(rd<std::uint32_t>(ram, b + 0x17C)), static_cast<unsigned>(rd<std::uint32_t>(ram, b + 0x188)));
            act += t;
        }
    }
    std::string key = std::to_string(slot) + std::to_string(ressl) + fl + act;
    static std::string last;
    if (key == last) return;
    last = key;
    const double ax = static_cast<double>(rd<std::int64_t>(ram, 0x457210u + 0x30u)) / 32768.0, az = static_cast<double>(rd<std::int64_t>(ram, 0x457210u + 0x40u)) / 32768.0;
    std::fprintf(stderr, "[skyo-obj] vbl %llu slot %d resident %d flags(rec0..15) %s actors%s | aircraft x %.0f z %.0f\n", static_cast<unsigned long long>(frame), slot, ressl, fl, act.empty() ? " none" : act.c_str(), ax, az);
}
}  // namespace
}  // namespace skyovr

// ---- B69: the items of the PC OPTIONS menu that live in the bridge, applied at once when the menu changes them (called from the pad filter's thread; renderer items are applied by the renderer)
namespace skyovr {
namespace {
void opt_bridge_apply(const char *k, const char *v) {
    auto is = [&](const char *n) { return !std::strcmp(k, n); };
    const int iv = std::atoi(v);
    if (is("SKYO_OPEN_WORLD")) skyo::opt::set_live(skyo::opt::L_OPENWORLD, iv != 0 ? 1 : 0);
    else if (is("SKYO_FLIGHT_CEILING")) { skyo::opt::set_live(skyo::opt::L_CEILING, iv); skyo::opt::set_live(skyo::opt::L_DENSITY, iv >= 30000 ? 1 : 0); }
    else if (is("SKYO_UFO_LOOK")) skyo::opt::set_live(skyo::opt::L_UFOLOOK, iv);
    else if (is("SKYO_UFO_GLOW")) skyo::opt::set_live(skyo::opt::L_UFOGLOW, iv != 0 ? 1 : 0);
    else if (is("SKYO_LANDING_GUIDE")) skyo::landing::cfg::menu_set(v);
    else if (is("SKYO_WIND")) skyo::wind::set_on(iv != 0);   // B218
    else if (is("SKYO_SPEEDRUN")) skyo::spd::set_on(iv != 0);   // B114: PC OPTIONS page SPEEDRUN, row TIMER (the engine acts at the next vblank)
    else if (is("SKYO_SPEEDRUN_CATEGORY")) skyo::spd::set_category(v);   // B114 item 6
    else if (is("SKYO_GHOST")) skyo::ghost::set_on(iv != 0);    // B114: row GHOST
    else if (is("SKYO_LIGHTNING")) {
        const int m = !std::strcmp(v, "reduced") ? 1 : (!std::strcmp(v, "full") || !std::strcmp(v, "1")) ? 2 : 0;
        if (g_lt.init) {
            g_lt.cfg_mode = g_lt.mode = m;
            const char *s = std::getenv("SKYO_LIGHTNING_STRENGTH");
            if (!(s && *s)) g_lt.strength = m == 2 ? 1.0f : 0.35f;
            g_lt.log = g_lt.log || m != 0;
        }
    }
    else if (is("SKYO_VR_BRIEFING")) skyo::brief::set_option(iv);   // B210
    else if (is("SKYO_VR_CAVE_LAMP_AUTO")) skyo::cave::g_lamp_auto.store(iv != 0 ? 1 : 0);   // B276
    else if (is("SKYO_VR_CLIFF_STRENGTH")) skyo::cliff::g_level.store(iv < 0 ? 0 : iv > 2 ? 2 : iv);   // B277
    else if (is("SKYO_VR_SMOOTH")) { if (smooth::available()) smooth::mode_atomic().store(iv != 0 ? 1 : 0); }
    else if (is("SKYO_VR_HIDE_PARTS")) { if (hp_on()) g_hp_mod = iv == 1; }
    else if (is("SKYO_VR_HORIZON_LOCK")) { if (vl_enabled()) { g_vl_h = iv != 0; vl_save(); } }
    else if (is("SKYO_FAR")) {   // B73
        if (!skyo::opt::view_on()) return;
        const bool smart = !std::strcmp(v, "smart") && skyo::opt::smart_step_on();   // B80: SMART = MAX's distance, plus the map clean-up (skirts / mist, see vr_options.h smart_selected)
        const bool mx = !std::strcmp(v, "max") || smart;   // B75: MAX = the game at the beta's 12 km, no limit for our passes; a number = both
        skyo::opt::set_live(skyo::opt::L_SMART, smart ? 1 : 0);
        { static int last_s = -1; if (last_s != (smart ? 1 : 0)) { last_s = smart ? 1 : 0; std::fprintf(stderr, "[skyo-smart] DRAW DISTANCE %s: map skirts to the sea %s, mist map %s (SKYO_FAR_SKIRT_SEA / SKYO_FOG_SMART override)\n", smart ? "SMART" : "not SMART", skyo::opt::smart_skirts_on() ? "ON" : "off", skyo::opt::smart_fog_on() ? "ON" : "off"); } }
        skyo::opt::set_live(skyo::opt::L_FAR, mx ? static_cast<int>(kMaxGameFar) : std::max(0, std::min(iv, 30000)));
        skyo::opt::set_live(skyo::opt::L_VLIM, mx ? 0 : (iv > 0 ? std::min(iv, 30000) : 2000));
        if (g_fog_end.load() > 0.0f) { float fs, fe; fog_edge_defaults(&fs, &fe); g_fog_start.store(fs), g_fog_end.store(fe); }   // the edge fog follows the far distance (0.6 / 0.97 x far)
    }
    else if (is("SKYO_VR_NO_FOG")) { if (skyo::opt::view_on()) { skyo::opt::set_live(skyo::opt::L_NOFOG, iv != 0 ? 1 : 0); std::fprintf(stderr, "[skyo-options] fog now %s (the next mesh is built so)\n", iv != 0 ? "OFF" : "ON"); } }
    else if (is("SKYO_VR_FOG_SCALE")) { if (skyo::opt::view_on()) { const float x = static_cast<float>(std::atof(v)); skyo::opt::set_live(skyo::opt::L_FOGSCALE, static_cast<int>(std::lround(std::min(8.0f, std::max(0.25f, x)) * 100.0f))); std::fprintf(stderr, "[skyo-options] fog density scale now %.2f (the next mesh is built so)\n", x); } }
    else if (is("SKYO_VR_SCALE")) { const float x = static_cast<float>(std::atof(v)); if (x >= 0.5f && x <= 2.0f) g_world_scale.store(x); }
}
struct OptHook { OptHook() { skyo::opt::g_bridge_apply = &opt_bridge_apply; } } g_opt_hook;
}  // namespace
}  // namespace skyovr

// ---- B10 Dash v1: the live flight values for the dash gauges and the virtual stick (read only). Called at every vblank from skyo_vr_vblank when SKYO_VR_DASH or SKYO_VR_VSTICK is on.
namespace {
std::mutex g_dash_m;
SkyoVrDash g_dash{};
void dash_vblank(std::uint64_t frame, const std::uint8_t *ram) {
    using namespace skyovr;
    static bool logged = false;
    if (!logged) {
        logged = true;
        std::fprintf(stderr, "[skyo-vr] dash bridge: reading (read only) stick 0x2843C0/D0, throttle 0x3765C0, rudder 0x3764D4, speed 0x3765B0, altitude 0x3766D4, attitude 0x4572C0, aircraft 0x283F24 at every vblank (SKYO_VR_DASH=%d SKYO_VR_VSTICK=%d)\n", dash_enabled() ? 1 : 0, vstick_enabled() ? 1 : 0);
    }
    SkyoVrDash d{};
    d.frame = frame, d.valid = 1;
    d.aircraft = rd<std::int32_t>(ram, kAircraftIdx);
    {   // B21: the seat of this aircraft, for the log line of the renderer (same table as seat_row, no log here)
        const bool tab = seat_table_on(), v2 = seat_v2_on();
        const int i = d.aircraft;
        if (tab && i >= 0 && i < (v2 ? 9 : 8)) { const SeatRow &r = (v2 ? kSeats : kSeatsOld)[i]; d.seat_z = r.z, d.seat_y = r.y, d.seat_kind = v2 ? 2 : 1; }
        else if (tab) d.seat_z = 1.4f, d.seat_y = -0.35f, d.seat_kind = 0;
        else d.seat_z = 0.0f, d.seat_y = 0.0f, d.seat_kind = 0;   // table off: no seat move (only the env trims)
    }
    {   // B67: UFOs have no virtual cockpit controls or dash in first person (owner decision 2026-12-18); SKYO_VR_UFO_NOCOCKPIT=0 = as before
        static const bool nc = env_on("SKYO_VR_UFO_NOCOCKPIT", true);
        static bool lg = false;
        if (!lg) { lg = true; std::fprintf(stderr, "[skyo-vr] SKYO_VR_UFO_NOCOCKPIT=%d: %s\n", nc ? 1 : 0, nc ? "UFOs (silver, gold, Sports Model): no virtual stick, throttle, pedals or dash in first person; the gauges stay on the HUD sphere" : "OFF: the UFOs get the virtual cockpit controls and dash as before"); }
        d.nocockpit = (nc && (d.aircraft == 9 || d.aircraft == 10)) ? 1 : 0;
    }
    d.stick_x = std::max(-90, std::min(90, rd<std::int32_t>(ram, 0x2843C0)));
    d.stick_y = std::max(-90, std::min(90, rd<std::int32_t>(ram, 0x2843D0)));
    d.throttle = rd<float>(ram, 0x3765C0);
    d.rudder = std::max(-90, std::min(90, rd<std::int32_t>(ram, 0x3764D4)));
    d.speed_kmh = rd<float>(ram, 0x3765B0), d.alt_m = rd<float>(ram, 0x3766D4), d.fuel = rd<float>(ram, 0x3765B8);
    const float nx = rd<float>(ram, 0x4572C0 + 32), ny = rd<float>(ram, 0x4572C0 + 36), nz = rd<float>(ram, 0x4572C0 + 40);   // third row = nose
    d.heading_deg = std::atan2(nx, nz) * 57.29578f, d.pitch_deg = -std::asin(std::fmax(-1.0f, std::fmin(1.0f, ny))) * 57.29578f;
    const auto fin = [](float &x, float lo, float hi) { if (!(x >= lo && x <= hi)) x = 0.0f; };
    fin(d.throttle, 0.0f, 100.5f), fin(d.speed_kmh, -50.0f, 600000.0f), fin(d.alt_m, -500.0f, 100000.0f), fin(d.fuel, 0.0f, 100.5f);   // B94: the speed filter 60,000 -> 150,000 km/h; B95: -> 600,000 (warp level 2 in 1 s peaks near 148,000; 20 steps would reach 445,000)
    if (!(d.heading_deg > -400.0f && d.heading_deg < 400.0f)) d.heading_deg = 0.0f;
    if (!(d.pitch_deg > -400.0f && d.pitch_deg < 400.0f)) d.pitch_deg = 0.0f;
    ps2::blk::Lock<std::mutex> l(g_dash_m, "g_dash_m");
    g_dash = d;
}
}   // namespace
extern "C" void skyo_vr_get_dash(SkyoVrDash *out) {
    if (!out) return;
    ps2::blk::Lock<std::mutex> l(g_dash_m, "g_dash_m");
    *out = g_dash;
}

#ifdef SKYO_RA_BUILD
namespace skyo {
namespace {
// B166: what the achievements module cannot see for itself (pause reasons), and its messages on the screen, one after the other
void ra_messages() {
    static char l1[64], l2[64];
    static int ms = 0;
    static bool have = false, shown = false;
    static std::int64_t until = 0;
    if (!have) {
        if (!skyo_ra_game_popup(l1, l2, sizeof l1, &ms)) return;
        have = true, shown = false;
    }
    if (!opt::enabled()) { have = false; return; }   // SKYO_PC_OPTIONS=0: no picture to write on (the log has every message)
    const bool menu = opt::g_open.load();
    if (shown) {
        if (opt::steady_ms() >= until) have = false;
        else if (menu || opt::toast_kind() != opt::kToastRa) shown = false;   // another message or the menu took its place: it is shown again
        return;
    }
    if (menu || opt::toast_active()) return;
    opt::toast(std::string(l1) + "\n" + l2, opt::kToastRa, ms);
    until = opt::steady_ms() + ms, shown = true;
}
void ra_vblank(std::uint8_t *ram, std::uint64_t frame) {
    static const bool on = [] { const char *v = std::getenv("SKYO_RA"); return v && v[0] == '1' && !v[1]; }();
    if (!on) return;
    std::uint32_t mode = 0;
    std::memcpy(&mode, ram + 0x283F7C, 4);
    unsigned f = 0;
    if (sports::cheat() || sports::g_fly.load() || (sports::g_flag.load() && sports::mode_ok(mode))) f |= SKYO_RA_F_SPECIAL;
    if (const char *v = std::getenv("SKYO_UNLOCK_PLANES"); v && *v && std::strcmp(v, "0") != 0) f |= SKYO_RA_F_UNLOCK;
    if (skyovr::g_ck.active) f |= SKYO_RA_F_CLOCK;
    if (landing::mode() != landing::Mode::Off) f |= SKYO_RA_F_GUIDE;
    if (wind::on()) f |= SKYO_RA_F_WIND;   // B218
    if (const char *v = std::getenv("SKYO_MARKER_DIST"); v && std::atof(v) > 0.0) f |= SKYO_RA_F_MARKERS;
    if (!ps2::g_options.replay_path.empty() || !ps2::g_options.presses.empty() || !ps2::g_options.axis_presses.empty()) f |= SKYO_RA_F_HARNESS;
    skyo_ra_game_vblank(ram, ps2::g_spr, ps2::g_options.disc_path.c_str(), frame, f);
    ra_messages();
}
}   // namespace
}   // namespace skyo
#endif

extern "C" void skyo_vr_vblank(uint64_t frame, uint8_t *ram) {
    using namespace skyovr;
    skyo::ghost::poll(ram, frame);   // B113 SKYO_GHOST (default off): record / save / play back the player's plane pose per mission frame
    skyo::spd::poll(ram, frame);   // B111 SKYO_SPEEDRUN (default off): the timer engine; under SKYO_SR_LOG the career hash / stage-time entry / timer edge lines
    skyo::opt::sr_poll(ram, frame);   // B110 SKYO_SR_LOG (test aid, default off): log the game's state words when they change; flat and VR
    if (ram) unlock_planes_vblank(frame, ram);   // SKYO_UNLOCK_PLANES: independent of SKYO_VR
#ifdef SKYO_RA_BUILD
    if (ram) skyo::ra_vblank(ram, frame);   // B166 SKYO_RA (default off): once per field, after the patches, before the SKYO_VR return
#endif
    if (!skyo_vr_enabled() || !ram) return;
    g_frame = frame;
    skyo::wind::vblank(ram);   // B218 SKYO_WIND: demo / mission end
    skyo::opt::note_game(ram, frame);   // B69: pause / Options page, for the PC OPTIONS menu and its hint
    if (skyo::opt::take_recentre()) g.recentre_req.store(1);   // B69: the menu's RECENTRE
    skyo::landing::detail::ceiling::tick(ram, frame);   // SKYO_FLIGHT_CEILING (docs\ALTITUDE.md): nothing unless the switch is set
    skyo::landing::detail::density::tick(ram, frame);   // SKYO_FLIGHT_DENSITY_HOLD (B63, docs\ALTITUDE.md): nothing unless the switch is set
    skyo::sports::vblank(ram, frame);   // B65 SKYO_SPORTS_MODEL: select screen, restore on leaving Free Flight (nothing unless the switch is set)
    { static const bool lg = (skyo::landing::mode(), true); (void)lg; }   // SKYO_LANDING_GUIDE: the switch state in the log at start
    if (skyovr::dash_enabled() || skyovr::vstick_enabled()) dash_vblank(frame, ram);
    {   // SKYO_VR_GAME_NEAR=<game m> (test, default unset = the game's 1.0; docs\SHOW_PLANE.md): the game's near-plane float 0x28349C (read by its projection setup
        // 0x1B5BCC / 0x1B5C64; the renderer takes A / B of the game's projection matrix, so the depth mapping follows)
        static const float near_m = [] { const float v = env_f("SKYO_VR_GAME_NEAR", 0.0f); if (v > 0.0f) std::fprintf(stderr, "[skyo-vr] SKYO_VR_GAME_NEAR: the game's near plane (0x28349C) set to %.3f at every vblank (stock 1.0)\n", v); return v; }();
        if (near_m > 0.0f) wr<float>(ram, 0x28349C, near_m);
        // SKYO_VR_FOG_FIX / SKYO_VR_FOG_SCALE (docs\FOG.md): hand K (0x26E21C) and the near ratio to the mesh builder; log once at startup.
        float k = 0.03f;
        std::memcpy(&k, ram + 0x26E21C, 4);
        if (!(k >= 0.0005f && k <= 1.0f)) k = 0.03f;
        g_fog_k.store(k), g_fog_near.store(near_m);
        {   // B76: the weather word 0x284310 (0 clear .. 100) for the fog function; B234 (docs\SKY.md): the words the sky follows: overcast, "dim", haze (0..100)
            const std::uint32_t at[3] = {0x284350u, 0x284338u, 0x284310u};
            float x[3] = {};
            for (int i = 0; i < 3; ++i) {
                std::memcpy(&x[i], ram + at[i], 4);
                if (!(x[i] >= 0.0f && x[i] <= 100.0f)) x[i] = 0.0f;
            }
            skyo::cave::Words cw{x[0], x[1], x[2], x[2]};
            skyo::cave::vblank(frame, ram, cw);   // B273: while the game dims a cave, the numbers from before (vr_cave.h)
            {   // B274: the lamp. Its key (H; SKYO_VR_CAVE_LAMP_KEY, 0 = none) counts only with a window of ours in front or the headset focused
                static const int key = static_cast<int>(skyo::cave::env_f("SKYO_VR_CAVE_LAMP_KEY", 72.0f));
                bool ours = false;
#ifdef _WIN32
                unsigned long front = 0;
                if (void *wnd = GetForegroundWindow()) GetWindowThreadProcessId(wnd, &front);
                ours = front == GetCurrentProcessId();
#else
                ours = skyo_window_focused() != 0;
#endif
                skyo::cave::g_key_lamp.store(key && (ours || skyo::brief::g_xr_focused.load()) && (GetAsyncKeyState(key) & 0x8000));
                if (const char *say = skyo::cave::craft_vblank(frame, ram)) skyo::opt::toast(say, skyo::opt::kToastCave, 1500);
            }
            g_fog_vis.store(cw.vis);
            skyo::sky::g_overcast.store(cw.overcast), skyo::sky::g_dim.store(cw.dim), skyo::sky::g_haze.store(cw.haze);
        }
        static bool fl = false;
        if (!fl) {
            fl = true;
            const char *ff = std::getenv("SKYO_VR_FOG_FIX"), *fs = std::getenv("SKYO_VR_FOG_SCALE"), *nf = std::getenv("SKYO_VR_NO_FOG");
            std::fprintf(stderr, "[skyo-vr] NO_FOG %s, FOG_FIX %s, SCALE %s (clamped 0.25..8, default 1), near ratio used = %.3f (1/near; near %.3f, stock 1.0), K read %.5f (0x26E21C)\n", (nf && nf[0] == '0' && !nf[1]) ? "OFF" : "ON", (ff && ff[0] == '0' && !ff[1]) ? "OFF" : "ON", fs ? fs : "1", near_m > 0.0f ? 1.0f / near_m : 1.0f, near_m, k);
        }
    }
    farobj_diag_vblank(frame, ram);
    far_land_vblank(frame, ram);   // SKYO_VR_FARLAND: the eye and the chunk ring words of this vblank (docs\FAR_LAND.md)
    far_vblank(frame, ram);   // SKYO_FAR (docs\FAR_BUILD.md): nothing written unless SKYO_FAR > 0; logs at start and every 600 fields
    hide_pilot_vblank(ram);   // SKYO_VR_HIDE_PILOT: put the pilot back outside flight
    hp_vblank(ram);           // B24 SKYO_VR_HIDE_PARTS: put the parts back outside flight
    if (hud_enabled() || cockpit_enabled()) flight_note(frame);
    if (hud_enabled() && !flat::Settings::get().on) {   // B193 SKYO_VR_BRIEFING (VR only)
        const int bk = skyo::brief::cfg().key;
#ifdef _WIN32
        unsigned long front = 0;   // the key counts only with a window of ours in front or the headset session focused
        if (void *w = GetForegroundWindow()) GetWindowThreadProcessId(w, &front);
        const bool ours = front == GetCurrentProcessId();
#else
        const bool ours = skyo_window_focused() != 0;
#endif
        skyo::brief::vblank(ram, frame, bk && (ours || skyo::brief::g_xr_focused.load()) && (GetAsyncKeyState(bk) & 0x8000));
    }
    clock_vblank(frame, ram);   // SKYO_CLOCK_CTL
    rig_second_log(frame, ram);
    rig_flat_second_log(frame);
    if (cam_save_on()) cam_vblank(frame);   // B125
    if (!steer_enabled()) {   // SKYO_VR_STEER=0: nothing is written; the log (if asked for) still records the aircraft, for the A/B comparison
        open_steer_log();
        std::int32_t m0 = 0;
        std::memcpy(&m0, ram + kMode, 4);
        {
            ps2::blk::Lock<std::mutex> l(g_ring_m, "g_ring_m");
            SteerRec &r = g_ring[frame & 7u];
            r.frame = frame, r.a = r.b = r.w = r.h = 0, r.fwd = 0, r.mode = static_cast<std::uint32_t>(m0), r.valid = 2, r.t_ns = static_cast<std::uint64_t>(host_ns());   // 2 = mode only
        }
        steer_log_v(frame, m0, 0, 0, 0, 0, 0, 0, 0, ram);
        return;
    }
    if (!g_steer_init) {
        g_steer_init = true;
        std::memcpy(&g_stock_w, ram + kClipW, 4);
        std::memcpy(&g_stock_h, ram + kClipH, 4);
        if (!(g_stock_w > 1.0f && g_stock_w < 5000.0f)) g_stock_w = 320.0f;   // not the game's value: use the retail constants
        if (!(g_stock_h > 1.0f && g_stock_h < 5000.0f)) g_stock_h = 240.0f;
        std::fprintf(stderr, "[skyo-vr] steering on (SKYO_VR_STEER=0 turns it off): cave words 0x%X (yaw) 0x%X (pitch), clip words 0x%X / 0x%X stock %.1f / %.1f, first person = camera mode 2%s, lead %.1f ms%s\n",
                     kYawWord, kPitchWord, kClipW, kClipH, g_stock_w, g_stock_h, allmodes() ? " (SKYO_VR_STEER_ALLMODES=1: every mode)" : "", lead_total_ms(),
                     steer_test().kind == kTestCalib ? " TEST calib" : steer_test().kind == kTestFixed ? " TEST fixed" : "");
    }
    open_steer_log();
    std::int32_t mode = 0;
    float d = 0, hs = 1, vs = 1, zoom = 1;
    std::memcpy(&mode, ram + kMode, 4);
    vl_init();
    g_vl_mode = mode;
    std::memcpy(&d, ram + kFocal, 4);
    std::memcpy(&hs, ram + kHs, 4);
    std::memcpy(&vs, ram + kVs, 4);
    std::memcpy(&zoom, ram + kZoom, 4);
    const SteerTest test = steer_test();
    const bool gated = allmodes();   // all-views build: the cave around the flight loop's camera build hands the angles over (below), the vblank does not write them
    const bool fp = mode == 2 || gated || test.kind != kTestNone;
    const std::int64_t now = host_ns();

    float a = 0, b = 0, W = g_stock_w, H = g_stock_h, age_ms = 0;
    bool on = false, stale = false;
    float half_h = 0, half_v = 0, cap_h = 0, cap_v = 0;
    bool capped_h = false, capped_v = false;
    if (fp) {
        if (test.kind == kTestFixed) a = test.a, b = test.b, on = true;
        else if (test.kind == kTestCalib) { if (frame & 1u) a = test.a, b = test.b; on = true; }
        else if (flat::Settings::get().on) {   // SKYO_FLAT: one camera, no head: the steering angles stay 0 and only the widened clip words are written
            a = b = 0, on = true;
            if (fmap_on()) {   // skyo_flat4: first person: the stick looks around (the game's own steering words a: + = left, b: + = down); back to straight ahead when released, R3 at once
                const flat::StickCfg &fc = flat::StickCfg::get();
                const double dt = g_look_frame == ~0ull ? 1.0 / 60.0 : std::fmin(0.1, static_cast<double>(frame - g_look_frame) / 60.0);
                g_look_frame = frame;
                float ta = 0.0f, tb = 0.0f;
                if (mode == 2 && g_fl_state != 0) {
                    const float sx = fc.inv_x ? -g_fs_x : g_fs_x, sy = fc.inv_y ? -g_fs_y : g_fs_y;
                    ta = -sx * static_cast<float>(fc.look_yaw_deg * kDeg), tb = sy * static_cast<float>(fc.look_pitch_deg * kDeg);   // stick right = look right (a < 0), up (y < 0) = look up (b < 0)
                } else {
                    g_look_a = g_look_b = 0.0f;   // outside views and menus: no look angle, and none left when we come back
                }
                const float kf = 1.0f - std::exp(-static_cast<float>(dt) / static_cast<float>(fc.look_tau));
                const float maxstep = static_cast<float>(fc.look_rate_deg_s * kDeg * dt);   // never faster than this: a jump of the camera by more than 10 degrees per field would be taken for a cut by the smooth motion
                g_look_a += std::fmax(-maxstep, std::fmin(maxstep, (ta - g_look_a) * kf)), g_look_b += std::fmax(-maxstep, std::fmin(maxstep, (tb - g_look_b) * kf));
                if (std::fabs(g_look_a) < 1e-4f && ta == 0.0f) g_look_a = 0.0f;
                if (std::fabs(g_look_b) < 1e-4f && tb == 0.0f) g_look_b = 0.0f;
                a = g_look_a, b = g_look_b;
            }
        }
        else if (skyo::opt::g_scene_nosteer.load(std::memory_order_relaxed)) {   // B133: the map-piece scene (vr_scene.inc): the head steering is not added to the game's scripted camera
            a = b = 0, on = true;
            static std::atomic<bool> logged{false};
            if (!logged.exchange(true)) std::fprintf(stderr, "[skyo-scene] MAPPIECE: steering words 0 (the head is not added to the scene camera; SKYO_VR_MAPPIECE_NOSTEER=0 = as before) at field %llu\n", static_cast<unsigned long long>(frame));
        }
        else if (g.steer_ready.load()) {
            HeadSample s;
            {
                ps2::blk::Lock<std::mutex> l(g.steer_m, "g.steer_m");
                s = g.head;
            }
            age_ms = s.valid ? static_cast<float>(static_cast<double>(now - s.host_ns) / 1e6) : 1e9f;
            if (s.valid && age_ms < 200.0f) {
                // the sample is a prediction for host_ns + lead_ms made at host_ns; the words are for `lead_total` after NOW: extrapolate by the age
                Q4 q = s.q;
                const float dt = age_ms * 1e-3f;
                const Q4 dq = q_from_axis_angle(s.omega, dt);
                q = q_norm(q_mul(dq, q));
                const float fwd[3] = {0, 0, -1};
                float fl[3];
                q_rotate(q, fwd, fl);
                const float c = std::cos(s.ref_yaw), sn = std::sin(s.ref_yaw);   // anchor <- local: rot_y(-ref_yaw)
                float fa[3] = {c * fl[0] - sn * fl[2], fl[1], sn * fl[0] + c * fl[2]};
                if (s.still) {   // B131: SKYO_VR_CRASH_VIEW=2: the direction in the frozen frame -> the shown field's own camera frame
                    const float f0[3] = {fa[0], fa[1], fa[2]};
                    for (int i = 0; i < 3; ++i) fa[i] = s.still_dt[i * 3] * f0[0] + s.still_dt[i * 3 + 1] * f0[1] + s.still_dt[i * 3 + 2] * f0[2];
                }
                steer_from_forward(fa, a, b);
                g_req_fa[0] = fa[0], g_req_fa[1] = fa[1], g_req_fa[2] = fa[2], g_req_fa_valid = true;   // B25: the hook turns this into the plane camera's frame when a lock is on
                const float lim = 80.0f * kDeg;
                b = std::fmax(-lim, std::fmin(lim, b));
                on = true;
            } else {
                stale = true;   // no fresh head sample: hold the last values (below)
            }
        }
        if (stale && g_held.have) a = g_held.a, b = g_held.b, on = true;   // hold the last steering; the clip is held too (below)
        // widened clip: both eyes + margin, the screen mapping untouched (the clip words only move the culling bound, docs\\SLICE_STEP2.md)
        const float fh = g.game_fov_h.load(), fv = g.game_fov_v.load();
        if (on && d > 1.0f && fh > 1.0f && fv > 1.0f) {
            const float fx = d * hs * zoom, fy = d * vs * zoom;   // GS pixels per unit of x/z, y/z
            const float cap_x = fx > 1 ? 0.95f * 2048.0f / fx : 1e9f, cap_y = fy > 1 ? 0.95f * 2048.0f / fy : 1e9f;   // the GS keeps 12 bits around the centre
            float tw = std::tan(0.5f * fh * kDeg), th = std::tan(0.5f * fv * kDeg);
            if (vl_enabled() && mode == 2 && (g_vl_h.load() || g_vl_p.load() || g_vl_amt > 0.0)) tw = th = std::sqrt(tw * tw + th * th);   // B25: a lock turns the plane camera's frustum against the eyes' by up to the plane's roll: a square that holds the whole eye field in any roll
            if (tw > cap_x) tw = cap_x, capped_h = true;
            if (th > cap_y) th = cap_y, capped_v = true;
            W = std::fmax(g_stock_w, d * tw), H = std::fmax(g_stock_h, d * th);
            half_h = std::atan(W / d) / kDeg, half_v = std::atan(H / d) / kDeg;
            cap_h = std::atan(cap_x) / kDeg, cap_v = std::atan(cap_y) / kDeg;
        }
        if (on && !stale) g_held = {true, a, b, W, H};
        else if (stale && g_held.have) W = g_held.w, H = g_held.h;
    }
    if (!gated) {   // SKYO_VR_STEER_ALLMODES=0: as before, the cave reads the words at every camera build
        std::memcpy(ram + kYawWord, &a, 4);
        std::memcpy(ram + kPitchWord, &b, 4);
    } else {
        g_req_a = a, g_req_b = b;
    }
    std::memcpy(ram + kClipW, &W, 4);
    std::memcpy(ram + kClipH, &H, 4);
    {
        ps2::blk::Lock<std::mutex> l(g_ring_m, "g_ring_m");
        SteerRec &r = g_ring[frame & 7u];
        r.frame = frame, r.a = a, r.b = b, r.w = W, r.h = H, r.fwd = 0, r.built = 1, r.mode = static_cast<std::uint32_t>(mode), r.valid = 1, r.t_ns = static_cast<std::uint64_t>(now);
    }
    if (gated) rig_finalize_prev(frame, ram);
    {
        ps2::blk::Lock<std::mutex> l(g.steer_m, "g.steer_m");
        auto &st = g.steer_st;
        ++st.fields;
        if (on) ++st.on;
        if (stale) ++st.stale;
        if (!fp) ++st.not_fp;
        st.last_a = a, st.last_b = b, st.last_w = W, st.last_h = H, st.last_age_ms = age_ms, st.mode = static_cast<std::uint32_t>(mode);
        if (half_h > 0) st.half_h_deg = half_h, st.half_v_deg = half_v, st.cap_h_deg = cap_h, st.cap_v_deg = cap_v, st.capped_h = capped_h, st.capped_v = capped_v;
        st.sum_abs_a += std::fabs(a), st.sum_abs_b += std::fabs(b);
        st.max_abs_a = std::fmax(st.max_abs_a, std::fabs(a)), st.max_abs_b = std::fmax(st.max_abs_b, std::fabs(b));
    }
    steer_log_v(frame, mode, a, b, W, H, d, hs, vs, ram);
}

extern "C" void skyo_vr_fill_steer(SkyoVrCamera *cam) {
    using namespace skyovr;
    if (!cam || !skyo_vr_enabled()) return;
    cam->lock_on = 0;
    cam->built_valid = 0, cam->built = 1;
    cam->far_reused = 0;
    cam->far_night = 0;
    cam->far_step_ok = 0, cam->far_step = 0;
    cam->own_valid = 0;
    { static const float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; std::memcpy(cam->lock_R, id, sizeof id); }
    if (hud_enabled() || cockpit_enabled()) {   // slice step 3 (and the cockpit, step 4): flight or not (a field whose class is not in the ring yet keeps the previous field's class)
        ps2::blk::Lock<std::mutex> l(g_fl_m, "g_fl_m");
        const FlightRec &f = g_fl_ring[cam->field & 7u];
        if (f.frame == cam->field) cam->flight_valid = 1, cam->flight = f.flight, g_fl_hold = f.flight;
        else if (g_fl_state >= 0) cam->flight_valid = 1, cam->flight = static_cast<std::uint32_t>(g_fl_hold), ++g_fl_missed;
    }
    if (farland_requested()) {   // the eye / ring words read at the vblank whose camera words the field's prims were drawn with
        const std::uint64_t cf = cam->cam_frame ? cam->cam_frame : cam->field + 1;
        ps2::blk::Lock<std::mutex> l(g_far_m, "g_far_m");
        const FarRec *fp = &g_far_ring[cf & 7u];
        if (fp->frame != cf && farobj_requested())   // SKYO_VR_FAROBJ: no record for this field: reuse the newest earlier one instead of dropping the far land and every far object for a field
            for (std::uint64_t k = 1; k < 7; ++k) if (g_far_ring[(cf - k) & 7u].frame == cf - k) { fp = &g_far_ring[(cf - k) & 7u]; ++g_far_reuse, cam->far_reused = 1; break; }
        const FarRec &f = *fp;
        if (f.frame != ~0ull && (f.frame == cf || fp != &g_far_ring[cf & 7u])) {
            cam->far_valid = 1;
            if (f.own_ok && !cam->far_reused) cam->own_valid = 1, std::memcpy(cam->own_pos, f.apos, sizeof f.apos), std::memcpy(cam->own_att, f.att, sizeof f.att);
            cam->ufo_valid = 1, cam->aircraft = f.aircraft, cam->game_mode = f.gmode, cam->rpm = f.rpm, cam->sports = f.sports;   // B63; B65
            std::memcpy(cam->far_eye, f.eye, sizeof f.eye), std::memcpy(cam->far_wanted, f.wanted, sizeof f.wanted), std::memcpy(cam->far_resident, f.resident, sizeof f.resident), std::memcpy(cam->far_light, f.light, sizeof f.light), std::memcpy(cam->far_lt, f.lt, sizeof f.lt), std::memcpy(cam->far_obj, f.obj, sizeof f.obj);
            cam->far_night = f.night ? 1u : 0u;
            cam->far_step_ok = 1, cam->far_step = f.step, cam->far_ppos[0] = f.ppos[0], cam->far_ppos[1] = f.ppos[1];
        }
    }
    SteerRec r;
    {
        ps2::blk::Lock<std::mutex> l(g_ring_m, "g_ring_m");
        r = g_ring[cam->field & 7u];
    }
    if (!r.valid || r.frame != cam->field) return;   // the field's words are not in the ring (the EE ran more than 8 fields ahead)
    if (flat::Settings::get().on) r.a = r.b = 0.0f;   // flat: the steered view IS the camera (the stick looks around in first person): the renderer treats it as the game's un-steered view, so the mesh, the smoothing's poses and the far land all follow it
    cam->mode = r.mode, cam->mode_valid = 1;
    cam->eye_fwd_m = r.fwd;
    cam->seat_fwd_m = ctl_seat_anchor() ? r.seatfwd : 0.0f;
    cam->eye_up_m = ctl_fixed_on() ? r.up : 0.0f, cam->seat_up_m = ctl_fixed_on() ? r.seatup : 0.0f;
    if (r.valid != 1) return;                        // steering off: only the camera mode is known
    cam->steer_valid = 1;
    cam->built_valid = 1, cam->built = r.built;
    cam->steer_a = r.a, cam->steer_b = r.b, cam->clip_w = r.w, cam->clip_h = r.h;
    if (r.lock_on) cam->lock_on = 1, std::memcpy(cam->lock_R, r.lockR, sizeof r.lockR);
    cam->t_write_ns = r.t_ns;
    // view_pre = view_post * blockdiag(S^T, 1): every row's x,y,z part is multiplied by S^T on the right (the translation row too)
    const R3 st = r3_transpose(steer_matrix(r.a, r.b));
    for (int i = 0; i < 4; ++i) {
        const float *row = cam->view + i * 4;
        float *o = cam->view_pre + i * 4;
        for (int j = 0; j < 3; ++j) o[j] = row[0] * st.m[0 * 3 + j] + row[1] * st.m[1 * 3 + j] + row[2] * st.m[2 * 3 + j];
        o[3] = row[3];
    }
    if (g_steer_log && cam->valid) {
        std::string line = "c " + std::to_string(cam->field) + " mode " + std::to_string(r.mode);
        char tmp[192];
        std::snprintf(tmp, sizeof tmp, " a %.6f b %.6f view", r.a, r.b);
        line += tmp;
        for (float x : cam->view) std::snprintf(tmp, sizeof tmp, " %.7g", x), line += tmp;
        std::snprintf(tmp, sizeof tmp, " proj %.4f %.4f %.4f %.4f k %.4f %.4f %.4f\n", cam->proj[0], cam->proj[5], cam->proj[8], cam->proj[9], cam->k[0], cam->k[1], cam->k[2]);
        line += tmp;
        ps2::blk::Lock<std::mutex> l(g_steer_log_m, "g_steer_log_m");
        g_steer_out.write(line.data(), line.size());
    }
}

extern "C" {

// B252 SKYO_VR_NIGHT_BLEND: called by the runtime for every light packet (emulation thread); read only
static skyo::nightblend::Light1 g_light1;   // of the last call
const float *skyo_vr_light1_blend(const uint8_t *ram) {
    static float l[12] = {}, c[12] = {};
    static bool on = false;
    if (std::memcmp(l, ram + 0x57A640u, sizeof l) != 0 || std::memcmp(c, ram + 0x57A050u, sizeof c) != 0)
        std::memcpy(l, ram + 0x57A640u, sizeof l), std::memcpy(c, ram + 0x57A050u, sizeof c), on = skyo::nightblend::blend(l, c, g_light1);
    return on ? g_light1.c : nullptr;
}
int skyo_vr_light1_turn(float *rows, const uint8_t *ram) {
    float l[12];
    std::memcpy(l, ram + 0x57A640u, sizeof l);
    return skyo::nightblend::turn_rows(rows, l, g_light1.k) ? 1 : 0;
}

int skyo_vr_smooth_available(void) { return skyovr::smooth::available() || skyo::plane::wanted() ? 1 : 0; }   // B241: also the own-aircraft tag

int skyo_vr_land_available(void) { const char *v = std::getenv("SKYO_VR_LAND_OWN"); return (v && v[0] == '1' && !v[1]) ? 1 : 0; }

int skyo_vr_enabled(void) {
    static const int on = [] {
        const char *v = std::getenv("SKYO_VR");
        return (v && *v && !(v[0] == '0' && v[1] == 0)) ? 1 : 0;
    }();
    return on;
}

int skyo_vr_wants_data(void) {
    if (!skyo_vr_enabled()) return 0;
    const int s = skyovr::g.state.load();
    return s == skyovr::kStarting || s == skyovr::kRunning || !skyovr::g_started.load();
}

void skyo_vr_start(void) {
    using namespace skyovr;
    if (!skyo_vr_enabled()) return;
    if (const char *t = std::getenv("SKYO_VR_SMOOTH_TEST")) for (const char *q = t; *q;) { char *e = nullptr; const unsigned long long v = std::strtoull(q, &e, 10); if (e == q) break; g_test_fields.push_back(v); q = *e == ',' ? e + 1 : e; }
    bool expected = false;
    if (!g_started.compare_exchange_strong(expected, true)) return;
    g.state = kStarting;
    std::fprintf(stderr, "[skyo-vr] SKYO_VR on: renderer thread starting (world scale %.3f m per game unit)\n", world_scale());
    {
        const RigCfg &rc = rig_cfg();
        std::fprintf(stderr, "[skyo-vr] all views: head steering in the flight loop's camera in modes 0-3 %s (SKYO_VR_STEER_ALLMODES=0: mode 2 only) | right-stick camera %s (SKYO_VR_STICK_CAM=0 off; orbit %.0f deg/s, distance x%.2f..x%.2f, first person +-%.2f m, eye margin %.1f m above the ground) | L3 + right stick = world size %s (SKYO_VR_SCALE_LIVE=0 off; %.0f%%/s) | analog pad %s (SKYO_PAD_ANALOG=0 off)\n",
                     allmodes() ? "ON" : "off", rc.stick_cam ? "ON" : "off", rc.orbit_deg_s, rc.dist_min, rc.dist_max, rc.fwd_max, rc.margin_m, rc.scale_live ? "ON" : "off",
                     (std::exp(rc.scale_rate) - 1.0f) * 100.0f, env_on("SKYO_PAD_ANALOG", true) ? "ON" : "off");
    }
    if (flat::Settings::get().on) {
        const flat::StickCfg &fc = flat::StickCfg::get();
        if (fc.mode == 1 && skyovr::fmap_on())
            std::fprintf(stderr, "[skyo-flat] right-stick camera ON (SKYO_FLAT_STICK=0 off, =vr the VR mapping): outside views: left / right = orbit round the aircraft (%.0f deg/s), up / down = camera up / down round it (%.0f deg/s, within +-%.0f deg of the horizontal), L3 + up / down = distance x%.2f..x%.2f (%.2f e-folds/s); first person: the stick looks around (+-%.0f deg left / right, +-%.0f deg up / down, %.2f s to follow, at most %.0f deg/s), back straight ahead when released; R3 = the game's own view at once | speed x%.2f, invert x %d y %d (SKYO_FLAT_STICK_INVERT_X / _Y), dead zone %.2f, curve %.1f, smoothing %.2f s | keys I J K L and the HOTAS hat in flight are the same stick\n",
                         fc.orbit_deg_s * fc.speed, fc.elev_deg_s * fc.speed, fc.elev_max_deg, fc.dist_min, fc.dist_max, fc.dist_rate * fc.speed, fc.look_yaw_deg, fc.look_pitch_deg, fc.look_tau, fc.look_rate_deg_s, fc.speed, fc.inv_x ? 1 : 0, fc.inv_y ? 1 : 0, fc.dz, fc.curve, fc.tau);
        else
            std::fprintf(stderr, "[skyo-flat] right-stick camera %s (SKYO_FLAT_STICK=%s; SKYO_VR_STICK_CAM %s)\n", fc.mode == 2 ? "uses the VR MAPPING (left / right = camera height, up / down = distance)" : "OFF", std::getenv("SKYO_FLAT_STICK") ? std::getenv("SKYO_FLAT_STICK") : "(unset)", skyovr::rig_cfg().stick_cam ? "on" : "off");
    }
    skyovr::cam_invert_log();   // B131
    skyovr::mesh_switches_log();
    g_builder = std::thread(builder_main);
    g_renderer = std::thread(renderer_thread);
    std::atexit([] { skyo_vr_shutdown(); });
}

void skyo_vr_halt(const char *reason) {
    if (!skyo_vr_enabled() || !skyovr::g_started.load()) return;
    const char *e = std::getenv("SKYO_VR_EXIT_JOIN");
    const bool off = e && e[0] == '0' && e[1] == 0;
    std::fprintf(stderr, "[skyo-vr] emulation halted (%s): %s\n", reason ? reason : "?", off ? "VR threads left running (SKYO_VR_EXIT_JOIN=0)" : "stopping the VR threads");
    if (!off) skyo_vr_shutdown();
}

void skyo_vr_shutdown(void) {
    using namespace skyovr;
    if (!g_started.load()) return;
    std::fprintf(stderr, "[skyo-vr] shutdown requested (process exit): stopping the builder and renderer threads\n");
    g.stop = true;
    g_raw_cv.notify_all();
    if (g_builder.joinable()) g_builder.join();
    if (g_renderer.joinable()) g_renderer.join();
    g_started = false;
    std::fprintf(stderr, "[skyo-vr] shutdown: threads joined\n");
    if (g_steer_log) g_steer_out.close(), g_steer_log = nullptr;
}

void skyo_vr_texture(uint64_t hash, uint32_t w, uint32_t h, const uint32_t *rgba) {
    using namespace skyovr;
    if (!rgba || !w || !h) return;
    const int s = g.state.load();
    if (s == kFailed || s == kOff) return;
    PendingTexture t;
    skyovr::lt_texture_note(hash, w, h, rgba);   // B62 (FAULT 37): the bolt texture's bright line (a run-time copy of small textures, only with the lightning on)
    t.hash = hash, t.w = w, t.h = h;
    t.px.assign(rgba, rgba + static_cast<std::size_t>(w) * h);
    ps2::blk::Lock<std::mutex> l(g.m, "g.m");
    g.textures.push_back(std::move(t));
    ++g.textures_received;
    g.texture_bytes_received += static_cast<std::uint64_t>(w) * h * 4;
}

void skyo_vr_submit_field(const uint8_t *records, uint32_t count, const SkyoVrCamera *cam) {
    using namespace skyovr;
    const auto t0 = Clock::now();
    const int s = g.state.load();
    if (s == kFailed || s == kOff || !records || !count) return;
    ++g.fields_submitted;
    if (cam) g.newest_field = cam->field;
    if (cam && cam->built_valid && cam->built) ++g.game_steps;   // B175: one game step = one flight-loop camera build (a split picture has it in the head only); 0 in menus / pause / with head steering off
    if (!g_test_fields.empty()) {   // SKYO_VR_SMOOTH_TEST: do not let the builder skip a field
        for (int i = 0; i < 3000; ++i) {
            { ps2::blk::Lock<std::mutex> l(g_raw_m, "g_raw_m"); if (!g_raw.full) break; }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    if (cam && smooth::available()) smooth_push(cam);   // SKYO_VR_SMOOTH: the camera pose of this field (every field, also those the builder skips)
    g.records_received += count;
    {
        ps2::blk::Lock<std::mutex> l(g_raw_m, "g_raw_m");
        if (g_raw.full) ++g.fields_dropped_unbuilt;   // the builder has not taken the previous field yet: it is replaced
        g_raw.bytes.assign(records, records + static_cast<std::size_t>(count) * SKYO_VR_REC_BYTES);
        g_raw.count = count;
        g_raw.has_cam = cam != nullptr;
        if (cam) g_raw.cam = *cam;
        g_raw.full = true;
    }
    g_raw_cv.notify_one();
    const std::uint64_t ns = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count());
    g.submit_ns_sum += ns;
    std::uint64_t prev = g.submit_ns_max.load();
    while (ns > prev && !g.submit_ns_max.compare_exchange_weak(prev, ns)) {}
}

void skyo_vr_submit_2d(const uint32_t *, uint32_t, uint32_t) {}

void skyo_vr_far_anim_register(const SkyoFoInfo *recs, uint32_t n, int want_anim, float trigger_m) {
    using namespace skyovr;
    if (g_fo_ready.load()) return;
    for (uint32_t i = 0; i < n; ++i) g_fo_info[(static_cast<uint32_t>(recs[i].cz) * 40u + recs[i].cx) * 0x400u + recs[i].idx] = recs[i];
    g_fo_anim = want_anim != 0, g_fo_trig = trigger_m;
    g_fo_ready.store(true);
}
uint32_t skyo_vr_far_anim_get(uint64_t *frame, uint64_t *step, SkyoFoLive *out, uint32_t max) {
    using namespace skyovr;
    if (!g_fo_ready.load()) return 0;
    ps2::blk::Lock<std::mutex> l(g_anim_m, "g_anim_m");
    *frame = g_live_frame, *step = g_live_step;
    const uint32_t k = std::min<uint32_t>(max, static_cast<uint32_t>(g_live.size()));
    for (uint32_t i = 0; i < k; ++i) out[i] = g_live[i];
    return k;
}
}  // extern "C"

// ---- B101 (SKYO_QUICKSAVE_FIX): what our native side does when the runtime saves or loads a whole-machine state (the hooks are only called with the switch on) ----
namespace {
struct QsZero { std::uint32_t list; std::uint16_t count; };
std::vector<QsZero> g_qs_zeroed;   // part lists whose count word was put back for the serializing: set to 0 again afterwards
}
extern "C" void skyo_vr_qs_before_save(uint8_t *ram) {
    using namespace skyovr;
    if (!ram) return;
    skyo::sports::qs_before_save(ram);
    g_qs_zeroed.clear();
    // the hidden pilot and the hidden cockpit parts: their lists have count 0 in the game's memory while hidden (first person); the state must hold the real counts
    for (int i = 0; i < g_pilot_n; ++i) {
        const PilotPatch &q = g_pilot[i];
        if (q.count && rd<std::uint16_t>(ram, q.list) == q.type && rd<std::uint16_t>(ram, q.list + 2) == 0) { wr<std::uint16_t>(ram, q.list + 2, q.count); g_qs_zeroed.push_back({q.list, q.count}); }
    }
    for (int i = 0; i < g_hp_n; ++i) {
        const HpPatch &q = g_hp[i];
        if (q.count && rd<std::uint16_t>(ram, q.list) == q.type && rd<std::uint16_t>(ram, q.list + 2) == 0) { wr<std::uint16_t>(ram, q.list + 2, q.count); g_qs_zeroed.push_back({q.list, q.count}); }
    }
    if (!g_qs_zeroed.empty()) std::fprintf(stderr, "[skyo-quick] quick save: %zu hidden pilot / cockpit part list(s) are in the state with their real counts (hidden again after the serializing)\n", g_qs_zeroed.size());
}
extern "C" void skyo_vr_qs_after_save(uint8_t *ram) {
    using namespace skyovr;
    skyo::sports::qs_after_save(ram);
    skyo::opt::sr_event("QUICK SAVE");   // B110 SKYO_SR_LOG
    if (!ram) { g_qs_zeroed.clear(); return; }
    for (const QsZero &z : g_qs_zeroed) if (rd<std::uint16_t>(ram, z.list + 2) == z.count) wr<std::uint16_t>(ram, z.list + 2, 0);
    g_qs_zeroed.clear();
}
extern "C" void skyo_vr_file_open(const char *path) {   // B112 SKYO_SPEEDRUN_AUTOSTART (the runtime's disc file search, any thread)
    skyo::spd::on_file_open(path);
}
extern "C" void skyo_vr_qs_loaded(uint8_t *ram, uint64_t frame) {
    using namespace skyovr;
    skyo::sports::qs_loaded(ram, frame);
    skyo::brief::g_loads.fetch_add(1);   // B201: a briefing on screen starts anew
    skyo::opt::sr_event("QUICK LOAD");   // B110 SKYO_SR_LOG
    skyo::ghost::on_quick_load();   // B113 SKYO_GHOST: a flight with a quick load is not saved as a ghost
    skyo::spd::on_quick_load();   // B111 SKYO_SPEEDRUN: the run becomes practice
    // hidden lists: the loaded memory holds the real counts (a state of this build); nothing is written, the lists are found and hidden again at the next first-person camera build
    const int had = g_pilot_n + g_hp_n;
    g_pilot_n = 0, g_hp_n = 0, g_hp_want = 0, g_hp_air = -1, g_hp_next_search = 0;
    g_qs_zeroed.clear();
    // the day / night clock control: its held time T would overwrite the loaded clock at the next vblank, and its "mission's own time" would be the one of the save moment: it is switched off, the loaded clock runs
    if (g_ck.active) {
        char b[16];
        ck_fmt(rd<float>(ram, kClock), b, sizeof b);
        std::fprintf(stderr, "[skyo-clock] field %llu: a state was loaded: the clock control is off (held time %.0f s dropped), the loaded clock %s runs; press Page Up / Page Down / Insert to start it again\n", static_cast<unsigned long long>(frame), g_ck.T, b);
    }
    g_ck.active = false, g_ck.pend = 0, g_ck.have_w = false, g_ck.tod_dirty = false;
    g_ck.ev.clear();
    std::fprintf(stderr, "[skyo-quick] state loaded at field %llu: %d hidden list(s) forgotten (found again in first person), Sports Model and clock control dropped\n", static_cast<unsigned long long>(frame), had);
}
extern "C" void skyo_vr_quick_hint(int button, int state, unsigned ms) {   // B102
    if (!skyovr::qs_hint_on() || !skyo::opt::enabled()) return;
    if (state == 1) { std::fprintf(stderr, "[skyo-quick] HOTAS button %d held past a tap: HOLD TO LOAD... shown\n", button); skyo::opt::toast("HOLD TO LOAD...", 5, 700); return; }
    std::fprintf(stderr, "[skyo-quick] HOTAS button %d let go after %u ms (hold 500 ms)\n", button, ms);
    skyo::opt::toast_clear(5);
}
// B146 (vr_report.h): the picture of an in-game report, asked by the runtime (quick_keys.inc)
extern "C" int skyo_vr_report_request(void) {
    skyo::opt::toast_clear(skyo::opt::kToastReport);   // an earlier REPORT SAVED must not be in this picture
    skyo::rpt::Box &b = skyo::rpt::box();
    if (!skyo::rpt::pic_on() || !b.alive.load()) return 0;
    std::lock_guard<std::mutex> l(b.m);
    b.text = "", b.state.store(skyo::rpt::kWanted);
    return 1;
}
extern "C" int skyo_vr_report_take(std::uint32_t *w, std::uint32_t *h, std::uint64_t *field, const char **text, void *ctx, std::uint32_t *(*alloc)(void *, std::uint32_t, std::uint32_t)) {
    skyo::rpt::Box &b = skyo::rpt::box();
    std::lock_guard<std::mutex> l(b.m);
    const int s = b.state.load();
    if (s == skyo::rpt::kDeclined) { *text = b.text, b.state.store(skyo::rpt::kIdle); return 2; }
    if (s != skyo::rpt::kReady || !b.ptr) return 0;
    *w = b.w, *h = b.h, *field = b.field, *text = b.text;
    std::uint32_t *out = alloc(ctx, b.w, b.h);
    const std::size_t n = static_cast<std::size_t>(b.w) * b.h;
    std::memcpy(out, b.ptr, n * 4);   // as the image holds it (sRGB bytes, row 0 at the top)
    if (b.bgr) for (std::size_t i = 0; i < n; ++i) out[i] = (out[i] & 0xFF00FF00u) | ((out[i] & 0xFFu) << 16) | ((out[i] >> 16) & 0xFFu);
    b.state.store(skyo::rpt::kIdle);
    return 1;
}
extern "C" void skyo_vr_report_cancel(void) {
    skyo::rpt::Box &b = skyo::rpt::box();
    std::lock_guard<std::mutex> l(b.m);
    b.state.store(skyo::rpt::kIdle);
}
extern "C" void skyo_vr_report_message(void) {
    if (skyo::opt::enabled()) skyo::opt::toast("REPORT SAVED", skyo::opt::kToastReport, 2000);
}
extern "C" void skyo_vr_qs_notice(int kind, const char *text) {
    if (!text || !skyo::opt::enabled()) return;
    if (kind == 1) { skyo::opt::toast("QUICK SAVE", 1); return; }
    if (kind == 2) { skyo::opt::toast("QUICK LOAD", 2); return; }
    if (kind != 4) return;
    std::string t = text;
    if (t.find("No quick save") == 0) t = "NO QUICK SAVE YET - PRESS F5";
    else {
        for (char &c : t) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        if (t.size() > 46) t.resize(46);
    }
    skyo::opt::toast(t, 4);
}

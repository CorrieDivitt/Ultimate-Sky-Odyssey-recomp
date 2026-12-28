// Sky Odyssey VR: records -> mesh. See vr_mesh.h and docs\TAP_PROTOTYPE.md / docs\UNPROJECT_TEST.md for the projection:
//   x_gs = cx + fx*X/w, y_gs = cy + fy*Y/w (GS pixels, vertex words are 12.4), Q = 1/w for textured prims, Zgs = A/w + B (untextured prims:
//   Q is stale, w comes from Z). View space is x right, y down, z forward; the mesh is turned into x right, y up, -z forward (OpenXR).
#include "vr_mesh.h"
#include "vr_nightblend.h"   // B257 / B259: the sun wash at 06:00 / 18:00
#include "vr_plane.h"   // B241
#include "vr_cave.h"   // B285
#include "vr_river.h"   // B243 (docs\CLUTTER.md)
#include "vr_briefing.h"   // B193 (docs\BRIEFING_VR.md)
#include "vr_movie.h"   // B117 (docs\MOVIES.md): the movies woven from their fields
#include "vr_next.h"
#include "vr_smooth.h"
#include "vr_steer.h"
#include "vr_ufo.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace skyovr {
static bool g_fitlen_armed = true;   // B84: the FIT_LEN line has not been written in this pause entry yet
static bool g_nofit_armed = true;   // B83: the NO-FIT log line has not been written in this pause entry yet
float skyo_far_m();   // vr_bridge.cpp
std::atomic<float> g_fog_k{0.03f}, g_fog_near{0.0f};
std::atomic<float> g_fog_start{0.0f}, g_fog_end{0.0f};
std::atomic<bool> g_farland_active{false};
bool farland_requested() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FARLAND"); return v && *v && !(v[0] == '0' && v[1] == 0); }();
    return on;
}
bool land_own_requested() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_LAND_OWN"); return v && v[0] == '1' && !v[1]; }();
    return on;
}
bool farobj_requested() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FAROBJ"); return v && *v && !(v[0] == '0' && v[1] == 0); }();
    return on;
}
bool farobj_diag() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FAROBJ_DIAG"); return v && *v && !(v[0] == '0' && v[1] == 0); }();
    return on;
}
std::atomic<std::uint64_t> g_sea_hash{0};
std::atomic<std::uint32_t> g_sea_vc{0x808080u};
std::atomic<bool> g_sea2_active{false};
// ---- The new picture work (docs\NEXT_BUILD.md): birds (SKYO_VR_FLAT_KEEP_3D), rain (SKYO_VR_RAIN), the new sea (SKYO_VR_SEA) and the blending space (SKYO_VR_GAMMA_BLEND, fixed at start).
// The first three are atomics that a key / gamepad chord can flip in flight (vr_bridge.cpp); the builder reads them for every field. Everything is read once, here, at the first use.
PicState &pic() {
    static PicState st = [] {
        PicState p;
        auto one = [](const char *n) { const char *v = std::getenv(n); return v && v[0] == '1' && v[1] == 0; };
        auto first1 = [](const char *n) { const char *v = std::getenv(n); return v && v[0] == '1'; };
        p.keep0 = first1("SKYO_VR_FLAT_KEEP_3D");
        p.rain0 = first1("SKYO_VR_RAIN");
        p.sea0 = one("SKYO_VR_SEA");
        { const char *g = std::getenv("SKYO_VR_GAMMA_BLEND"); p.gamma = g && (g[0] == '1' || g[0] == '2') ? g[0] - '0' : 0; }
        const char *k = std::getenv("SKYO_VR_PIC_KEYS");
        const bool keys_off = k && k[0] == '0' && !k[1];
        p.avail = !keys_off && (SKYO_NEXT_BUILD_ON || p.keep0 || p.rain0 || p.sea0 || p.gamma || (k && k[0] == '1'));
        p.keep.store(p.keep0), p.rain.store(p.rain0), p.sea.store(p.sea0);
        std::fprintf(stderr, "[skyo-vr] FLAT_KEEP_3D %s\n", p.keep0 ? "ON" : "off");
        std::fprintf(stderr, "[skyo-vr] RAIN %s\n", p.rain0 ? "ON (PATH1 line prims drawn as world ribbons; SKYO_VR_RAIN_WIDTH = width in PS2 pixels, default 1)" : "off");
        std::fprintf(stderr, "[skyo-pic] new picture work at start: birds %s, rain %s, new sea %s, blending in gamma space %s (fixed at start: SKYO_VR_GAMMA_BLEND) | live toggles %s (SKYO_VR_PIC_KEYS=0 removes them)\n",
                     p.keep0 ? "ON" : "off", p.rain0 ? "ON" : "off", p.sea0 ? "ON" : "off", p.gamma ? "ON" : "off", p.avail ? "AVAILABLE" : "not available (all switches off)");
        return p;
    }();
    return st;
}
bool sea2_requested() { return pic().sea.load(std::memory_order_relaxed); }   // SKYO_VR_SEA = 0: the game's own sea, output unchanged; 1: the new sea (live: the sea key)
bool sea2_capable() { return pic().sea0 || pic().avail; }                       // the new sea's resources are made at start (waves, bed map) when it is on or can be switched on
std::atomic<std::uint64_t> g_sea_tex0{0};
bool farsea_fix() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FARSEA_FIX"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool flatdiag() {   // B19 diagnostic: SKYO_VR_FLATDIAG=1 logs the distinct flat (Z and Q all equal) prims the "flat" rule sees
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FLATDIAG"); return v && *v && !(v[0] == '0' && v[1] == 0); }();
    return on;
}
std::uint64_t rain_diag_field() { static const std::uint64_t f = [] { const char *e = std::getenv("SKYO_VR_RAIN_DIAG"); return e ? std::strtoull(e, nullptr, 10) : 0ull; }(); return f; }
bool rain_on() { return pic().rain.load(std::memory_order_relaxed); }   // PF3 (SKYO_VR_RAIN, default 0): the game's rain is GS line prims (PATH1, untextured, alpha-blended, with real Z); drawn as thin camera-facing ribbons in the world
float rain_width() { static const float w = [] { const char *e = std::getenv("SKYO_VR_RAIN_WIDTH"); return e ? std::strtof(e, nullptr) : 1.0f; }(); return w; }
bool flat_keep_3d() { return pic().keep.load(std::memory_order_relaxed); }   // PF1 (SKYO_VR_FLAT_KEEP_3D, default 0): also keep equal-Z/Q textured triangles whose Z fits their Q (birds, glows), and do not send near-equal-Q ones to the sky
bool flat_keep_untex() {   // B126 (SKYO_FLAT_KEEP_UNTEX, default 0 since B128 (the moon was seen through the mine walls in VR); 1 = B126 behaviour): an UNTEXTURED world triangle (the moon fan, Z 0x4de..0x4e5, Q = 1) whose three integer Z happen to be equal is not "flat"; the equal-Z/Q rule dropped it
    static const bool on = [] { const char *v = std::getenv("SKYO_FLAT_KEEP_UNTEX"); return v && v[0] == '1' && v[1] == 0; }();
    return on;
}
bool moon_sky() {   // B130 (SKYO_MOON_SKY, default 1; 0 = the 0.3.1 behaviour): the night moon (an untextured 32-triangle fan far away) is sky: all its triangles kept, placed by screen direction at infinity, drawn first (land, sea and objects cover it)
    static const bool on = [] { const char *v = std::getenv("SKYO_MOON_SKY"); return !(v && v[0] == '0' && !v[1]); }();
    return on;
}
std::uint32_t moon_ztol() {   // B239 (SKYO_MOON_ZTOL, default 128; 16 = as before): how far apart the Z of a moon triangle's corners may be. Away from the middle of the view the disc is tilted in view depth; with 16 some sectors failed and were drawn over our new moon
    static const std::uint32_t tol = [] { const char *v = std::getenv("SKYO_MOON_ZTOL"); return v && v[0] ? static_cast<std::uint32_t>(std::strtoul(v, nullptr, 0)) : 128u; }();
    return tol;
}
bool sky_equalq() {   // B125 (SKYO_SKY_EQUALQ, default 1; 0 = as before): a textured triangle with all three Z = 0x140 (the sky-layer constant) is sky even when its three Q are equal (moon fan wedges on the horizontal diameter were dropped as "flat")
    static const bool on = [] { const char *v = std::getenv("SKYO_SKY_EQUALQ"); return v && v[0] == '1' && !v[1]; }();   // B126: default 0 (it drew glow quads and the horizon band that were dropped before and did not touch the moon)
    return on;
}
bool flat_keep() {   // B19 (SKYO_VR_FLAT_KEEP, default 1; 0 = the old rule): a textured triangle with equal Z and Q (a marker facing the eye) is kept when it is a real 3D depth
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FLAT_KEEP"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// B100 / FAULT 41 (SKYO_VR_SEA_WASHCELL, default 1; 0 = exactly as before): with the new sea replacing the game's, a stray corner cell of the game's glitter wash (TBP 0x1A40, one cell about 400 x 300 m, garbage UVs or one vertex above the 3 m test) is dropped too:
// textured 0x1A40 triangle, all three world heights within 6 m of the sea plane and |cross product| > 100000 m2, whatever its UVs (docs\NEW_SEA.md). SKYO_VR_SEA_WASHCELL_LOG=1 logs each such drop.
bool sea_washcell() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_SEA_WASHCELL"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool sea_wash_off() {
    static const bool off = [] { const char *v = std::getenv("SKYO_VR_SEA_WASH"); return v && v[0] == '0' && v[1] == 0; }();
    return off;
}
// B16 (SKYO_VR_BANNER_TILE, default 1; 0 = the old routing). The level-start banner ("Take Off") is drawn by the game as 8 wide textured strips of the HUD atlas (TBP 0x1A40) that
// wipe in over the whole screen; on the sphere layout their pieces showed in every gauge tile they overlapped (compass, clock, altitude): they are kept apart (Mesh::banner).
// B17 (SKYO_VR_FULLSCREEN_PANEL, default 1; 0 = the old routing): a full-screen 2D layer drawn while the game is still in flight mode (mission results "Mission Clear / Checkpoint Rings / Total Points",
// seen in run 34) is shown as the whole flat panel instead of the sphere gauge tiles (which cut it at their rectangles). Detected by a full-field alpha-blended prim (see add_panel_prim).
bool fullscreen_panel() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FULLSCREEN_PANEL"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool popup_skip_fullscreen() {   // B131: SKYO_POPUP_SKIP_FULLSCREEN (default 1; 0 = B130: the pop-up rule also runs in fields with a full-screen layer)
    static const bool on = [] { const char *v = std::getenv("SKYO_POPUP_SKIP_FULLSCREEN"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool pause_dim_not_fullscreen() {   // B131: SKYO_PAUSE_DIM_NOT_FULLSCREEN (default 1; 0 = B130: the pause dim sprite counts as a full-screen layer)
    static const bool on = [] { const char *v = std::getenv("SKYO_PAUSE_DIM_NOT_FULLSCREEN"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// B133 (SKYO_TEXT_LINE_ONE_TILE, default 1; 0 = B132): a line of font glyphs (sprites of TBP SKYO_TEXT_LINE_TBP, default 0x1A41, same row, each next to the one before) whose letters the tile-owner rule would give to
// different tiles (the map-piece subtitle "You've recovered a tattered piece of paper!" fell into thrbar / messages / other / speed) goes whole into the pop-up tile.
// B135 (SKYO_VR_MAPPIECE_PANEL, default 1; 0 = B134): while the map-piece scene is up (the game's piece state 4 with a scene object, the signal SKYO_VR_MAPPIECE_VIEW uses), a flight field counts as holding a full-screen 2D layer,
// so the spinning map image (two textured fans, each smaller than 560 x 180 while it spins) goes whole to the one seat-locked panel instead of to whichever gauge tile holds each fan's centre. VR only (the flat build has no tiles).
bool mappiece_panel_on() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_MAPPIECE_PANEL"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool mappiece_scene_now() {
    static const bool view = [] { const char *v = std::getenv("SKYO_VR_MAPPIECE_VIEW"); return !(v && v[0] == '0' && v[1] == 0); }();
    return view && skyo::opt::g_state_mp.load(std::memory_order_relaxed) == 4 && skyo::opt::g_state_mpobj.load(std::memory_order_relaxed) != 0;
}
bool text_line_one_tile() {
    static const bool on = [] { const char *v = std::getenv("SKYO_TEXT_LINE_ONE_TILE"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// B138 SKYO_DIAG_TEXW=all | <TBP hex list, comma separated> (default off, log only), SKYO_DIAG_TEXW_FROM / _TO = field window
struct TexwAcc { unsigned n = 0; double wmin = 1e30, wmax = -1e30, dmin = 1e30, dmax = -1e30, first[3] = {0, 0, 0}, pmin = 1e30; unsigned pn = 0; std::uint32_t zmin = 0xFFFFFFFFu, zmax = 0; };
static bool texw_pool(double *c) { static double v[4] = {107529.0, -994.0, 138586.0, 400.0}; static bool init = false; if (!init) { init = true; if (const char *e = std::getenv("SKYO_DIAG_TEXW_POOL")) std::sscanf(e, "%lf,%lf,%lf,%lf", v, v + 1, v + 2, v + 3); } for (int i = 0; i < 4; ++i) c[i] = v[i]; return true; }
static std::map<std::uint32_t, TexwAcc> g_texw;
static std::uint64_t g_texw_field = ~0ull;
static const char *texw_env() { static const char *v = std::getenv("SKYO_DIAG_TEXW"); return v && *v && std::strcmp(v, "0") ? v : nullptr; }
static bool texw_on() { return texw_env() != nullptr; }
static std::uint64_t texw_from() { static const char *v = std::getenv("SKYO_DIAG_TEXW_FROM"); static const std::uint64_t f = v && *v ? std::strtoull(v, nullptr, 10) : 0ull; return f; }
static std::uint64_t texw_to() { static const char *v = std::getenv("SKYO_DIAG_TEXW_TO"); static const std::uint64_t f = v && *v ? std::strtoull(v, nullptr, 10) : ~0ull; return f; }
static bool texw_want(std::uint32_t tbp) {
    static std::vector<std::uint32_t> l; static bool all = false, init = false;
    if (!init) { init = true; const char *v = texw_env(); if (v && !std::strcmp(v, "all")) all = true; else if (v) for (const char *p = v; *p;) { char *e = nullptr; const unsigned long x = std::strtoul(p, &e, 16); if (e == p) break; l.push_back(static_cast<std::uint32_t>(x)); p = *e ? e + 1 : e; }
        if (v) std::fprintf(stderr, "[skyo-texw] SKYO_DIAG_TEXW=%s window fields %llu..%llu (log only: per field, per TBP: prims, view w range, eye distance range, world position of the first vertex)\n", v, static_cast<unsigned long long>(texw_from()), static_cast<unsigned long long>(texw_to())); }
    return all || std::find(l.begin(), l.end(), tbp) != l.end();
}
unsigned text_line_tbp() {
    static const unsigned t = [] { const char *v = std::getenv("SKYO_TEXT_LINE_TBP"); return v && *v ? static_cast<unsigned>(std::strtoul(v, nullptr, 0)) : 0x1A41u; }();
    return t;
}
void mesh_switches_log() {   // B131: the switches of this file, once at start-up
    std::fprintf(stderr, "[skyo-moon] SKYO_MOON_SKY=%d (1 = the night moon is sky: its fan is drawn at infinity before land and world; 0 = the 0.3.1 behaviour) | SKYO_FLAT_KEEP_UNTEX=%d | a per-minute summary line follows: [skyo-moon] last 60 s: N fields detected, M triangles\n", moon_sky() ? 1 : 0, flat_keep_untex() ? 1 : 0);
    std::fprintf(stderr, "[skyo-vr] SKYO_POPUP_SKIP_FULLSCREEN=%d (1 = the pop-up rule moves nothing while a full-screen layer is up; 0 = B130) | SKYO_PAUSE_DIM_NOT_FULLSCREEN=%d (1 = the pause dim sprite is no full-screen layer; 0 = B130)\n", popup_skip_fullscreen() ? 1 : 0, pause_dim_not_fullscreen() ? 1 : 0);
    std::fprintf(stderr, "[skyo-vr] SKYO_VR_MAPPIECE_PANEL=%d (1 = while the map-piece scene is up every 2D panel prim goes to the one full-screen panel, nothing is split across tiles; 0 = B134)\n", mappiece_panel_on() ? 1 : 0);
    std::fprintf(stderr, "[skyo-hud] SKYO_TEXT_LINE_ONE_TILE=%d (1 = a text line whose letters would fall into several gauge tiles goes whole into the pop-up tile; 0 = B132) font TBP 0x%x (SKYO_TEXT_LINE_TBP)\n", text_line_one_tile() ? 1 : 0, text_line_tbp());
}
bool popup_tile() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_POPUP_TILE"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool acro_tile() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_ACRO_TILE"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool tile_owner() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_TILE_OWNER"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool banner_whole() {   // B154: SKYO_BANNER_WHOLE (default 1; 0 = B153). The banner gets its own picture, field x -320..960, so it is not cut at the warning tile while it zooms.
    static const bool on = [] { const char *v = std::getenv("SKYO_BANNER_WHOLE"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool banner_tile() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_BANNER_TILE"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// HUD2 (docs\HUD_MISSION.md). All three are OFF unless the environment (or the skyo_next2 built-in defaults, vr_bridge.cpp) turns them on.
bool hud_clip() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_HUD_CLIP"); return v && v[0] == '1' && v[1] == 0; }();
    return on;
}
// B59 (SKYO_VR_MENU_CLIP, default 1, 0 = as before): the GS scissor of the prims of menu fields (mission briefing text, the round map, ...) is applied too, not only in flight (I60)
bool menu_clip() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_MENU_CLIP"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool hud_mission() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_HUD_MISSION"); return v && v[0] == '1' && v[1] == 0; }();
    return on;
}
// SKYO_VR_MINIMAP_OWNER (docs\MINIMAP_MARKER.md; default 0 = as before, 1 in the skyo_next7 / skyo_flat8 builds): a prim drawn with the minimap's GS scissor (x 24..151, y 12..71) always goes to the compass tile,
// where the round mask applies too (the route band's last pixel column could land in the "other" tile by its centre: the orange tick of FAULT 25).
bool minimap_owner() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_MINIMAP_OWNER"); return v && v[0] == '1' && v[1] == 0; }();
    return on;
}
int hud_panel_scale() {
    static const int s = [] { const char *v = std::getenv("SKYO_VR_HUD_PANEL_SCALE"); const int n = v && *v ? std::atoi(v) : 1; return n < 1 ? 1 : n > 3 ? 3 : n; }();
    return s;
}

// B16 (SKYO_VR_WASH_FULL, default 1; needs FARSEA_WASH): the game's wash lattice is held back (Mesh::wash_game) and our own copy of it (the fitted UV map) is drawn over the WHOLE plane
// after the world, so that the parts of its lattice the game did not draw (outside its own view, behind and below us) are filled and the old edges are gone. 0 = B14.
bool wash_full() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_WASH_FULL"); return !(v && v[0] == '0' && v[1] == 0) && farsea_wash(); }();
    return on;
}
bool wash_debug() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_WASH_DEBUG"); return v && v[0] == '1' && v[1] == 0; }();
    return on;
}
bool farsea_wash() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FARSEA_WASH"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool farsea_tex() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FARSEA_TEX"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool farsea_requested() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FARSEA"); return v && *v && !(v[0] == '0' && v[1] == 0); }();
    return on;
}
bool fog_edge() {
    if (skyo::opt::fog_model_on()) return false;   // B76: SKYO_FOG_MODEL=1: the one fog function replaces the edge fog
    if (skyo::opt::live(skyo::opt::L_NOFOG) == 1) return false;   // B73: FOG = OFF in the PC OPTIONS menu turns the edge fog off too (it would otherwise ignore NO_FOG)
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FOG_EDGE"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on && !g_farland_active.load(std::memory_order_relaxed);
}
bool fog_radial() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FOG_RADIAL"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
float fog_far_m() { const float f = skyo_far_m(); return f > 0.0f ? f : 2000.0f; }
void fog_edge_defaults(float *start, float *end) {
    const float far_m = fog_far_m();
    const char *a = std::getenv("SKYO_VR_FOG_START"), *b = std::getenv("SKYO_VR_FOG_END");
    float s = a && *a ? static_cast<float>(std::atof(a)) : 0.6f * far_m, e = b && *b ? static_cast<float>(std::atof(b)) : 0.97f * far_m;
    if (!(s >= 0.0f)) s = 0.6f * far_m;
    if (!(e > s + 1.0f)) e = s + 1.0f;
    *start = s, *end = e;
}
void fog_edge_init() {
    if (g_fog_end.load() > 0.0f) return;
    float s, e;
    fog_edge_defaults(&s, &e);
    g_fog_start.store(s), g_fog_end.store(e);
}
namespace {

// SKYO_VR_NEAR_KEEP (default 1, 0 = old behaviour): a vertex the game clipped at its near plane (w = 1) has Z = 0xFFFF28; do not drop the prim for that
// (docs\GROUND_HOLE_FIX.md). Textured prims take w from Q; untextured ones are dropped only when all three depths are saturated.
bool near_keep() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_NEAR_KEEP"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}

// SKYO_VR_FOG_FIX (default 1, 0 = the game's fog byte as sent) and SKYO_VR_FOG_SCALE (default 1 = the flat game's fog; clamp 0.25..8): docs\FOG.md.
// The game's fog byte is F = min(255, floor(K * Z)), Z = the 24-bit GS depth. SKYO_VR_GAME_NEAR (stock 1.0) makes Z smaller by near/1.0 (measured 10x at 0.1), so F is
// recomputed as F' = clamp(K * Z * (1/near) * S) from the Z the game sent (before our pull-back, which only moves the view-space position). Prims whose F is not K*Z are left alone.
bool fog_fix() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FOG_FIX"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// SKYO_VR_NO_FOG (default 1; 0 = FOG_FIX behaviour as before): every FGE prim that passes the same K*Z consistency check (not sky / cloud layer) gets F = 255 (no fog).
bool no_fog() {
    if (skyovr::fog_row_hidden()) return !skyovr::fog_stock_step();   // B78: the FOG row is removed: no fog except at the STOCK step (a saved FOG value is ignored)
    { const int lv = skyo::opt::live(skyo::opt::L_NOFOG); if (lv >= 0) return lv != 0; }   // B73: the PC OPTIONS menu (DISTANCE page)
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_NO_FOG"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// SKYO_VR_FOG_WATER (default 1, 0 = as before): the land-water textures are drawn by the game through its sorted see-through list and their F is not K*Z, so the test above left
// them with the game's fog byte, ~10x too heavy at near 0.1 (a river buried in sky colour). They get the same fog rules as the land around them.
bool fog_water() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FOG_WATER"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// The game's texture table (ELF 0x265FC0, handle h at +8h; docs\FAR_TEX.md): TEX0 of 336 brown river, 337 blue-green river, 339 / 340 pale water. Compared: TBP, TBW, PSM, TW, TH.
// Not here: 341 lava, 342-345 mist / falling water, 329 fence.
bool land_water_tex(std::uint64_t tex0) {
    constexpr std::uint64_t mask = 0x3FFFFFFFFull;
    for (const std::uint64_t t : {0x8007af059930ac54ull, 0x8007ae859930ac64ull, 0x800797059930adb3ull, 0x80078a059d30af47ull})
        if ((tex0 & mask) == (t & mask)) return true;
    return false;
}
// SKYO_VR_WATER_LIGHT (default 1, 0 = as before; docs\FAR_TEX.md "B192"): the game sends the river textures 336 / 337 with constant white, unlit, and hides them at night in dark fog, which we do not
// draw. Their colour is therefore multiplied by the light of a flat, upward-facing surface (the game's sun + fill + ambient words, the ones the far land uses) relative to the same at full daylight
// (the 12:00 words: 0.694, grey), per channel, at most 1. The same factor paints the far rivers (vr_render.cpp far_water_tint).
bool water_light_on() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_WATER_LIGHT"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
bool land_water_unlit(std::uint64_t tex0) {   // 336 brown river (TBP 2c54), 337 blue-green river (TBP 2c64) only
    constexpr std::uint64_t mask = 0x3FFFFFFFFull;
    return (tex0 & mask) == (0x8007af059930ac54ull & mask) || (tex0 & mask) == (0x8007ae859930ac64ull & mask);
}
// u = Mesh::far_light: rows q0..q2 of the light matrix, C0..C2, ambient (float4 each). Up is -y, so n.L_k = -u[4 + k] (far.vert). All zero (not read) = factor 1.
void water_light_factor(const float *u, std::uint64_t field, float *f) {
    constexpr float kDay = 0.6943f;
    bool zero = true;
    for (int i = 12; i < 28; ++i) if (u[i] != 0.0f) zero = false;
    for (int c = 0; c < 3; ++c) {
        float lit = u[24 + c];
        for (int k = 0; k < 3; ++k) lit += u[12 + 4 * k + c] * std::max(0.0f, -u[4 + k]);
        f[c] = zero || !std::isfinite(lit) ? 1.0f : std::min(1.0f, std::max(0.0f, lit / kDay));
    }
    static float last[3] = {-1.0f, -1.0f, -1.0f};
    static int logs = 0;
    bool changed = false;
    for (int c = 0; c < 3; ++c) changed = changed || std::fabs(f[c] - last[c]) > 0.1f * std::max(last[c], 0.05f) || last[c] < 0.0f;
    if (changed && logs < 200) {
        ++logs;
        std::memcpy(last, f, sizeof last);
        std::fprintf(stderr, "[skyo-vr] WATER_LIGHT field %llu: rivers 336 / 337 x (%.2f %.2f %.2f); source: %s (SKYO_VR_WATER_LIGHT=0 = as before)\n", static_cast<unsigned long long>(field), f[0], f[1], f[2],
                     zero ? "the game's light words read as zero: factor 1" : "the game's sun + ambient words 0x57A640 / 0x57A050 / 0x57A080 on a flat surface, relative to 12:00");
    }
}
// SKYO_VR_SKY_DEBUG=1 / SKYO_VR_SKY_BAND=1 (default off; docs\SKY_CLASSIFY.md): the sky heuristic (textured, one Z, Q varies) may also catch far terrain whose three integer Z agree.
// DEBUG: prims it calls sky whose w (from Q) is < 0.99 * game far are drawn as world geometry in solid magenta. BAND: sky only if all three w are in the cloud band
// (1200..2200 m, measured 1379..1792) or all >= 0.99 * far; everything else goes to normal world drawing.
bool sky_debug() { static const bool on = [] { const char *v = std::getenv("SKYO_VR_SKY_DEBUG"); return v && v[0] == '1'; }(); return on; }
bool sky_band() { static const bool on = [] { const char *v = std::getenv("SKYO_VR_SKY_BAND"); return v && v[0] == '1'; }(); return on; }
std::uint64_t g_sky_all = 0, g_sky_lowfar = 0, g_sky_inband = 0, g_sky_magenta = 0, g_sky_moved = 0, g_sky_kept = 0, g_sky_z320 = 0;
float fog_scale() {
    { const int lv = skyo::opt::live(skyo::opt::L_FOGSCALE); if (lv > 0) return static_cast<float>(lv) / 100.0f; }   // B73
    static const float s = [] { const char *v = std::getenv("SKYO_VR_FOG_SCALE"); float f = v ? static_cast<float>(std::atof(v)) : 1.0f; if (!(f > 0.0f)) f = 1.0f; return std::min(std::max(f, 0.25f), 8.0f); }();
    return s;
}

// SKYO_VR_PRIM_DUMP=<field>,<file> (diagnostic, default off; docs\NEAR_PARTS.md): writes every PATH1 triangle record of the first mesh at or after <field>
// (raw GS vertex words and the view-space position this file computes) to <file>, once.
struct PrimDump { bool on = false; std::uint64_t field = 0; std::string path; bool done = false; };
PrimDump &prim_dump() {
    static PrimDump d = [] {
        PrimDump r;
        if (const char *v = std::getenv("SKYO_VR_PRIM_DUMP")) {
            const char *c = std::strchr(v, ',');
            if (c) r.on = true, r.field = std::strtoull(v, nullptr, 10), r.path = c + 1;
        }
        return r;
    }();
    return d;
}

// SKYO_VR_PULLBACK (default off; docs\NEAR_PARTS.md): vr_bridge.cpp moved the first-person game camera back along its view axis by writing the view matrix's translation row.
// The field's own view matrix (cam->view, row 3) gives the move; it is taken off every 3D vertex (not the sky, drawn at infinity) so the picture is seen from the real eye.
bool pullback_on() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_PULLBACK"); return v && *v && std::atof(v) > 0.0; }();
    return on;
}

constexpr float kDefFx = 450.0f, kDefFy = 211.5f, kDefCx = 2048.0f, kDefCy = 2048.0f, kDefB = -8391.7f, kDefA = 16785392.0f;

std::set<std::uint64_t> g_logged;
void once(std::uint64_t key, const char *fmt, ...) {
    if (!g_logged.insert(key).second) return;
    std::fprintf(stderr, "[skyo-vr] unsupported (logged once): ");
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(stderr, fmt, ap);
    va_end(ap);
    std::fprintf(stderr, "\n");
}

struct RecVert {
    std::uint32_t x, y, z, u, v, rgba, f;
    float s, t, q;
};

RecVert read_vert(const std::uint8_t *rec, int i) {
    const std::uint8_t *o = rec + 128 + 40 * i;
    RecVert r;
    std::uint32_t w[10];
    std::memcpy(w, o, sizeof w);
    r.x = w[0], r.y = w[1], r.z = w[2], r.u = w[6], r.v = w[7], r.rgba = w[8], r.f = w[9];
    std::memcpy(&r.s, o + 12, 4);
    std::memcpy(&r.t, o + 16, 4);
    std::memcpy(&r.q, o + 20, 4);
    return r;
}

bool blend_mode(std::uint64_t alpha, DrawKey &k) {
    const unsigned a = alpha & 3, b = (alpha >> 2) & 3, c = (alpha >> 4) & 3, d = (alpha >> 6) & 3;
    const unsigned fix = static_cast<unsigned>((alpha >> 32) & 0xFF);
    // A, B, D: 0 = Cs, 1 = Cd, 2 = 0.   (A - B) * C + D
    bool ok = true;
    if (a == 0 && b == 1 && d == 1) k.blend = 1;
    else if (a == 0 && b == 2 && d == 1) k.blend = 2;
    else if (a == 2 && b == 0 && d == 1) k.blend = 3;
    else if (a == 0 && b == 2 && d == 2) k.blend = 4;
    else {
        k.blend = 1;
        ok = false;
    }
    if (c == 2) k.alpha_mode = 1, k.alpha_fix = static_cast<std::uint8_t>(fix);
    else if (c == 1) {   // destination alpha: not kept by this renderer, treated as opaque
        k.alpha_mode = 1, k.alpha_fix = 128;
        once(0x100, "blend with destination alpha (ALPHA C=Ad) treated as alpha 1.0");
    }
    if (!ok) once(0x200 | (alpha & 0xFF), "blend equation A=%u B=%u D=%u (ALPHA %016llX) drawn as Cs*As+Cd*(1-As)", a, b, d, static_cast<unsigned long long>(alpha));
    return ok;
}


// B15: SKYO_VR_FLARE_DUMP=<file> (+ SKYO_VR_FLARE_DUMP_FIELD, default 4320): every post-PATH1 prim of the main FRAME of the first field >= that, with its registers and the classifier verdict
struct FlareDump { bool on = false, first = true; std::uint64_t field = 4320, every = 0, next = 0; std::string path; };
FlareDump &flare_dump() {
    static FlareDump d = [] {
        FlareDump x;
        if (const char *p = std::getenv("SKYO_VR_FLARE_DUMP")) { x.on = true, x.path = p; }
        if (const char *f = std::getenv("SKYO_VR_FLARE_DUMP_FIELD")) x.field = std::strtoull(f, nullptr, 10);
        if (const char *f = std::getenv("SKYO_VR_FLARE_DUMP_EVERY")) x.every = std::strtoull(f, nullptr, 10);   // 0 = one field only
        x.next = x.field;
        return x;
    }();
    return d;
}
// B15 (SKYO_VR_FLARE_WORLD, default 1; 0 = the old routing: the flare prims go to the HUD panel with the gauges)
bool flare_world() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_FLARE_WORLD"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}

// SKYO_VR_HUD_ZMASK (default 1): the HUD prims keep the GS depth test / write among themselves on a depth buffer cleared at the start of the panel (the Z-only sprites are kept): the compass
// is clipped to its disc by Z (a rotating square texture, masked by depth). 0 = the decided first rule: depth ignored, Z-only sprites dropped (shows the compass as a diamond).
bool hud_zmask() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_HUD_ZMASK"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}

// ---- slice step 3: HUD panel / flat picture (docs\HUD_PANEL_BUILD.md). Prims are drawn in game field pixels (640 x 224) with the GS's own raw vertices: the XYOFFSET is
// rounded down to whole lines, so the alternating half-line offset of the two fields is ignored (HUD_CLASSIFY.md). Depth is ignored for the HUD (order kept), used for the flat picture.
bool panel_key(std::uint64_t attr, std::uint64_t tex0, std::uint64_t clamp, std::uint64_t tex1, std::uint64_t alpha, std::uint64_t test, std::uint64_t frame, std::uint64_t zbuf, std::uint64_t tex, bool flat, DrawKey &k,
               bool &never) {
    const bool tme = (attr & 0x10) != 0;
    never = false;
    k = DrawKey{};
    k.tme = tme;
    k.tfx = static_cast<std::uint8_t>((tex0 >> 35) & 3);
    k.tcc = static_cast<std::uint8_t>((tex0 >> 34) & 1);
    k.fge = 0;
    // docs\MENUS.md (B60): the GS fog of non-flight fields (pause, Game Over, briefings: 3D prims with FGE on). SKYO_VR_MENU_FOG (default 1; 0 = as before: no fog on them). F travels in the low 8 mantissa bits of the clip w (world.vert)
    static const bool mfog = !std::getenv("SKYO_VR_MENU_FOG") || std::getenv("SKYO_VR_MENU_FOG")[0] != '0';
    if (flat && mfog && (attr & 0x20)) k.fge = 1;
    k.tex = tme ? tex : 0;
    k.ate = static_cast<std::uint8_t>(test & 1);
    k.atst = static_cast<std::uint8_t>((test >> 1) & 7);
    k.aref = static_cast<std::uint8_t>((test >> 4) & 0xFF);
    k.afail = static_cast<std::uint8_t>((test >> 12) & 3);
    if (flat) {
        const bool zte = (test >> 16) & 1;
        const unsigned ztst = static_cast<unsigned>((test >> 17) & 3);
        const bool zmsk = (zbuf >> 32) & 1;
        k.depth_test = zte && ztst >= 2;
        k.depth_write = zte && !zmsk;
        if (zte && ztst == 0) { never = true; return false; }
    }
    if (((frame >> 32) & 0xFFFFFFu) == 0xFFFFFFu) k.color_write = 0;
    if (k.ate) {
        if (k.atst == 1) k.ate = 0;
        else if (k.atst == 0) {
            if (k.afail == 0) { never = true; return false; }
            if (k.afail == 2) k.color_write = 0;
            else k.depth_write = 0;
            k.ate = 0;
        }
    }
    if (attr & 0x40) blend_mode(alpha, k);
    if (tme) {
        const unsigned wms = clamp & 3, wmt = (clamp >> 2) & 3;
        k.wrap_u = wms == 1 || wms == 2, k.wrap_v = wmt == 1 || wmt == 2;
        k.filter = static_cast<std::uint8_t>((tex1 >> 5) & 1);
        k.pad = static_cast<std::uint8_t>(std::min<std::uint64_t>((tex0 >> 26) & 0xF, 10) | std::min<std::uint64_t>((tex0 >> 30) & 0xF, 10) << 4);
    }
    return true;
}

// one record -> the panel's vertex list. flat = the whole picture of a non-flight field (depth used); else the flight HUD (no depth, Z-only sprites and the full-screen add / subtract pair dropped; the pair becomes the fade)
struct FlareXf { float fx, fy, cx, cy, scale, dist_m; };   // B15: the steered game camera of the field (screen pixels -> view directions) and the distance (metres) the flare quads are placed at

// B15: the lens flare of the game: additive source-alpha blend (ALPHA = 0x48: Cs * As + Cd), drawn after the last PATH1 prim. A textured prim of the HUD atlas (TBP 0x1A40) is never flare.
// Rule (docs\SUN_FLARE.md "B15"): ABE, ALPHA A=Cs B=0 C=As D=Cd (low byte 0x48); a line without texture (the star's rays) or a textured triangle / fan / sprite (the ghosts and rings);
// not an untextured sprite (the full-screen fade pair) and not TBP 0x1A40.
bool is_flare_prim(const std::uint8_t *rec) {
    std::uint64_t regs[13];
    std::memcpy(regs, rec + 8, sizeof regs);
    const std::uint64_t attr = regs[0], tex0 = regs[2], alpha = regs[5];
    const unsigned type = attr & 7;
    const bool tme = (attr & 0x10) != 0;
    if (!(attr & 0x40) || (alpha & 0xFF) != 0x48) return false;
    if (tme && (tex0 & 0x3FFF) == 0x1A40) return false;
    if (type == 1) return !tme;
    if (type >= 3 && type <= 6) return tme;
    return false;
}

// B97 (SKYO_VR_STARS, default 1; 0 = no stars at all; 2 = the old B96 routing exactly: every PATH3 prim after the last PATH1 prim goes to the HUD panel). The game's night stars are PATH3 points (prim type 0,
// untextured, GS depth z 321 = 0x141, TEST 0x50000), drawn by the game's own 2D code after the sky. Mode 1: each one becomes a small square in the steered view space at 100 m (like the sun flare: the sky list's rotation
// only = at infinity, fixed in the sky for any head pose / camera), drawn right after the sky list and before the world, the far land and the sea, so land, sea, clouds and the aircraft cover them in painter's order.
int star_mode() {
    static const int m = [] { const char *v = std::getenv("SKYO_VR_STARS"); return v && v[0] >= '0' && v[0] <= '2' && !v[1] ? v[0] - '0' : 1; }();
    return m;
}
float star_size() {   // SKYO_VR_STAR_SIZE: side of a star in game field pixels (default 0.8, 1 = the size of the game's own point; the angle is the same in every view: about 1.8 px at 1280 x 720, 2.7 px at 1080p, 5.5 px at 4K)
    static const float s = [] { const char *v = std::getenv("SKYO_VR_STAR_SIZE"); const float f = v ? static_cast<float>(std::atof(v)) : 0.8f; return f > 0.05f && f < 20.0f ? f : 0.8f; }();
    return s;
}
// the signature: PATH3 (record byte 4 == 3), prim type 0 (point), untextured, first vertex GS depth 321. Counted per field and per aircraft in the log; nothing else was found with it (docs\STARS.md).
bool is_star_prim(const std::uint8_t *rec) {
    if (rec[4] != 3 || rec[5] < 1) return false;
    std::uint64_t attr;
    std::memcpy(&attr, rec + 8, 8);
    if ((attr & 7) != 0 || (attr & 0x10)) return false;
    return read_vert(rec, 0).z == 321u;
}
// one star -> two triangles in the flare's space; colour and blend as the game's point (ALPHA, vertex rgba incl. its alpha); no depth
void add_star_prim(Mesh &out, const std::uint8_t *rec, const FlareXf &f) {
    std::uint64_t regs[13];
    std::memcpy(regs, rec + 8, sizeof regs);
    const std::uint64_t attr = regs[0], tex0 = regs[2], clamp = regs[3], tex1 = regs[4], alpha = regs[5], test = regs[6], frame = regs[7], zbuf = regs[8];
    DrawKey k;
    bool never = false;
    if (!panel_key(attr, tex0, clamp, tex1, alpha, test, frame, zbuf, 0, false, k, never)) return;
    k.depth_test = k.depth_write = 0;
    const RecVert v = read_vert(rec, 0);
    const float sx = static_cast<float>(v.x) / 16.0f - f.cx, sy = static_cast<float>(v.y) / 16.0f - f.cy;
    const float X = sx / f.fx * f.dist_m, Y = -sy / f.fy * f.dist_m, h = 0.5f * star_size() / f.fx * f.dist_m;
    static const bool pos_log = [] { const char *e = std::getenv("SKYO_VR_STAR_LOG"); return e && e[0] == '2'; }();   // test: every star's field position and colour
    if (pos_log) std::fprintf(stderr, "[skyo-star] field %llu x %.2f y %.2f rgba %08x z %u\n", static_cast<unsigned long long>(out.field), static_cast<double>(sx), static_cast<double>(sy), v.rgba, v.z);
    Vertex c[4];
    for (int i = 0; i < 4; ++i) {
        c[i] = Vertex{};
        c[i].x = X + ((i & 1) ? h : -h), c[i].y = Y + ((i & 2) ? h : -h), c[i].z = -f.dist_m, c[i].rgba = v.rgba, c[i].fog = 1.0f;
    }
    if (out.stars.empty() || !(out.stars.back().key == k) || out.stars.back().first + out.stars.back().count != out.verts.size()) {
        Draw d;
        d.key = k;
        d.first = static_cast<std::uint32_t>(out.verts.size());
        out.stars.push_back(d);
    }
    out.stars.back().count += 6;
    const Vertex q[6] = {c[0], c[1], c[2], c[1], c[3], c[2]};
    out.verts.insert(out.verts.end(), q, q + 6);
    ++out.st.star_prims;
}

// B18 (SKYO_VR_POPUP_TILE, default 1; 0 = the old routing). Rectangles (960 x 672 picture, = field x 1.5 / x 3) of the sphere gauge tiles; keep in step with default_gauges() in vr_render.cpp.
// 2 = the bbox (field px) lies wholly inside one gauge tile, 1 = it overlaps a tile, 0 = it lies in no tile at all (a prim of that kind is lost on the sphere layout)
int hud_tile_class(float fx0, float fy0, float fx1, float fy1) {
    static const float T[][4] = {{14, 16, 246, 236}, {570, 30, 814, 112}, {814, 36, 916, 136}, {745, 134, 932, 414}, {752, 416, 936, 652}, {14, 402, 104, 656}, {158, 425, 720, 620}, {235, 170, 730, 310}, {14, 236, 246, 302}, {104, 510, 146, 650}};
    const float x0 = fx0 * 1.5f, x1 = fx1 * 1.5f, y0 = fy0 * 3.0f, y1 = fy1 * 3.0f;
    int best = 0;
    const int nt = acro_tile() ? 10 : 8;
    for (int ti = 0; ti < nt; ++ti) {
        const float *t = T[ti];
        if (x1 <= t[0] || x0 >= t[2] || y1 <= t[1] || y0 >= t[3]) continue;
        if (x0 >= t[0] - 1 && x1 <= t[2] + 1 && y0 >= t[1] - 1 && y1 <= t[3] + 1) return 2;
        best = 1;
    }
    return best;
}
// the message zone (picture px): popup prims are centred in it
constexpr float kPopZone[4] = {0.0f, 300.0f, 960.0f, 425.0f};
// the largest share of the bbox's area that lies inside any one gauge tile (0 = in no tile, 1 = wholly inside one)
float hud_tile_share(float fx0, float fy0, float fx1, float fy1) {
    static const float T[][4] = {{14, 16, 246, 236}, {570, 30, 814, 112}, {814, 36, 916, 136}, {745, 134, 932, 414}, {752, 416, 936, 652}, {14, 402, 104, 656}, {158, 425, 720, 620}, {235, 170, 730, 310}, {14, 236, 246, 302}, {104, 510, 146, 650}};
    const float x0 = fx0 * 1.5f, x1 = fx1 * 1.5f, y0 = fy0 * 3.0f, y1 = fy1 * 3.0f, area = std::fmax(1.0f, (x1 - x0) * (y1 - y0));
    float best = 0.0f;
    const int nt = acro_tile() ? 10 : 8;
    for (int ti = 0; ti < nt; ++ti) {
        const float *t = T[ti];
        const float w = std::fmin(x1, t[2]) - std::fmax(x0, t[0]), h = std::fmin(y1, t[3]) - std::fmax(y0, t[1]);
        if (w > 0.0f && h > 0.0f) best = std::fmax(best, w * h / area);
    }
    return best;
}
// B22 (SKYO_VR_TILE_OWNER, default 1; 0 = the old shared picture): each flight-field panel prim belongs to ONE gauge tile (= one HUD element); the renderer draws a tile from a picture holding only its own prims.
// Returns the index in the sphere gauge list (compass 0 clock 1 icon 2 altitude 3 speed 4 throttle 5 messages 6 warning 7 [popup 8] points 9 thrbar 10), or 255 = no tile, 254 = a full-field prim (depth / fade set-up) that goes into every tile's picture.
// Rule: (1) the compass owns the area its disc AND its direction pointer cover (picture x 0-256, y 0-236: the pointer is a wide band whose ends swing out past the disc);
// (2) an untextured triangle drawn right after a compass prim and still near the compass (the pointer's lower pieces, below the disc, in the 'points' rectangle) is the compass's too;
// (3) otherwise the tile whose rectangle holds the prim's centre. A prim that also overlaps another tile's rectangle is counted in `split` (its piece in that tile is the stray this removes).
int hud_owner(float fx0, float fy0, float fx1, float fy1, bool tme, unsigned type, int prev, bool *split, bool colour = true) {
    static const float T[][4] = {{14, 16, 246, 236}, {570, 30, 814, 112}, {814, 36, 916, 136}, {745, 134, 932, 414}, {752, 416, 936, 652}, {14, 402, 104, 656}, {158, 425, 720, 620}, {235, 170, 730, 310}, {14, 236, 246, 302}, {104, 510, 146, 650}};
    static const int G[] = {0, 1, 2, 3, 4, 5, 6, 7, 9, 10};
    const float x0 = fx0 * 1.5f, x1 = fx1 * 1.5f, y0 = fy0 * 3.0f, y1 = fy1 * 3.0f, cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    if (fx1 - fx0 >= 560.0f && fy1 - fy0 >= 180.0f) return 254;   // a full-field prim (the GS depth / fade set-up sprites): part of every tile's picture
    int own = -1;
    if (cx >= 0.0f && cx <= 256.0f && cy >= 0.0f && cy <= 236.0f) own = 0;
    else if (!tme && type >= 3 && type <= 5 && prev == 0 && cx >= 0.0f && cx <= 256.0f && cy > 236.0f && cy <= 306.0f) own = 0;
    const int nt = acro_tile() ? 10 : 8;
    for (int ti = 0; ti < nt && own < 0; ++ti)
        if (cx >= T[ti][0] && cx <= T[ti][2] && cy >= T[ti][1] && cy <= T[ti][3]) own = G[ti];
    if (split) {
        *split = false;
        for (int ti = 0; ti < nt && own >= 0; ++ti)
            if (G[ti] != own && !(x1 <= T[ti][0] || x0 >= T[ti][2] || y1 <= T[ti][1] || y0 >= T[ti][3])) *split = true;
    }
    if (own < 0 && hud_mission() && colour) {   // HUD2: the mission readouts (TIME LIMIT, AUTO PILOT! / REFUELING!, the weight icons: picture 300,36-564,108); then everything else that no tile owns goes to the catch-all tile
        own = (cx >= 300.0f && cx <= 564.0f && cy >= 36.0f && cy <= 108.0f) ? kGaugeMission : kGaugeOther;
        if (split) *split = false;
    }
    return own < 0 ? 255 : own;
}
std::FILE *popup_diag_file() {
    static std::FILE *f = [] { const char *p = std::getenv("SKYO_VR_POPUP_DIAG"); return p && *p ? std::fopen(p, "w") : nullptr; }();
    return f;
}

// HUD2: one panel prim after the GS state was turned into a DrawKey and the vertices into the panel's field-pixel space; route_prim() decides where it goes (banner / pop-up / one gauge tile / the catch-all).
struct PrimInfo {
    DrawKey k;
    Vertex q[6];
    int n = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // bounding box, field px
    bool tme = false, lineish = false, sprite = false, flat = false, fst = false;
    unsigned type = 0;
    std::uint16_t sc[4] = {0, 0, 640, 224};
    std::uint64_t tbp = 0, tex = 0;
    std::uint32_t rgba = 0;
    std::uint8_t kind = 0;   // held back: 1 = a trick-letter candidate, 2 = a glyph that may belong to the "Checkpoint! n/ m" line
};
// HUD2: prims held back until the end of the field, because whether they belong to the "Checkpoint! n/ m" line (or to a trick-letter group) is known only after the strips / letters were seen
std::vector<PrimInfo> g_pend;
std::vector<std::pair<PrimInfo, const char *>> g_logq;   // 'unknown item' log entries of this field; written at the end of the field, and only when no full-screen 2D layer (pause, results) is up: those are shown flat, not by tiles
std::uint64_t g_points_font = 0;
bool g_letters_seen = false;   // texture hash of the ACROBATIC POINTS counter's glyphs (the first textured sprite wholly inside the counter's rectangle in a field); the trick letters are drawn with the same font

// HUD2: "Checkpoint! n/ m": the words are 8-px-wide textured triangle strips (hundreds per field, two layers); the strips sweep in and out over the whole width. Centre in picture y 540-650.
bool hud_checkpoint_strip(const PrimInfo &p) {
    const float w = (p.x1 - p.x0) * 1.5f, h = (p.y1 - p.y0) * 3.0f, cy = (p.y0 + p.y1) * 1.5f;
    return p.tme && !p.lineish && !p.sprite && p.type == 4 && w <= 30.0f && h >= 30.0f && h <= 90.0f && cy >= 540.0f && cy <= 650.0f;
}
// HUD2: a prim that is held back until the field is complete. Trick letters: a sprite of the points counter's font that is not in the counter and is big (the counter's own glyphs are first in the field;
// a letter wholly inside the counter's rectangle counts as the counter's, unless letters outside it were already seen). The group is used when one letter has its centre left of picture x 250 (the letters fly in from the left too).. The "n/ m" glyphs of the checkpoint line: a textured sprite 25-100 px tall at picture x 560-800, y 550-622.
bool hud_group_candidate(PrimInfo &p) {
    if (!p.tme || !p.sprite || p.type != 6) return false;
    const float x0 = p.x0 * 1.5f, x1 = p.x1 * 1.5f, y0 = p.y0 * 3.0f, y1 = p.y1 * 3.0f, cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
    const bool in_counter = x0 >= 14.0f && x1 <= 246.0f && y0 >= 230.0f && y1 <= 304.0f;
    if (in_counter && g_points_font == 0) g_points_font = p.tex;
    if (in_counter && p.tex == g_points_font && !g_letters_seen) return false;
    if (p.tex != 0 && p.tex == g_points_font) { g_letters_seen = true; p.kind = 1; return true; }   // the trick letters fly in from every side, large, fading, partly outside the picture: all of them are one group
    if ((y1 - y0) >= 25.0f && (y1 - y0) <= 100.0f && (x1 - x0) <= 60.0f && x0 >= 560.0f && x1 <= 800.0f && y0 >= 550.0f && y1 <= 622.0f) { p.kind = 2; return true; }
    return false;
}

void push_panel(std::vector<Draw> &list, Mesh &out, const PrimInfo &p, std::uint8_t owner) {
    if (list.empty() || !(list.back().key == p.k) || list.back().owner != owner || std::memcmp(list.back().sc, p.sc, sizeof p.sc) != 0 || list.back().first + list.back().count != out.verts.size()) {
        Draw d;
        d.key = p.k;
        d.owner = owner;
        std::memcpy(d.sc, p.sc, sizeof d.sc);
        d.first = static_cast<std::uint32_t>(out.verts.size());
        list.push_back(d);
    }
    list.back().count += static_cast<std::uint32_t>(p.n);
    out.verts.insert(out.verts.end(), p.q, p.q + p.n);
}

// HUD2: the first time each kind of item ends up in the catch-all tile (or the mission / checkpoint tile) it is logged: field, rectangle in the 960 x 672 picture, texture. At most 120 lines.
void log_new_item(std::uint64_t field, const PrimInfo &p, const char *what) {
    static std::set<std::uint64_t> seen;
    static int lines = 0;
    const std::uint64_t key = (p.tex * 1099511628211ull) ^ (p.tbp << 8) ^ (static_cast<std::uint64_t>(p.type) << 4) ^ (static_cast<std::uint64_t>(p.tme) << 3) ^ (static_cast<std::uint64_t>(static_cast<int>((p.x0 + p.x1) * 0.75f) / 48) << 40) ^
                              (static_cast<std::uint64_t>(static_cast<int>((p.y0 + p.y1) * 1.5f) / 48) << 52) ^ (what[0] == 'o' ? 1ull << 63 : 0ull) ^ (what[0] == 'm' ? 1ull << 62 : 0ull);
    if (lines >= 120 || !seen.insert(key).second) return;
    ++lines;
    std::fprintf(stderr, "[skyo-hud] %s: first seen at field %llu: picture rect %.0f,%.0f-%.0f,%.0f (960 x 672), %s type %u, TBP 0x%llx, texture %08llx, colour %08x, %s%s\n", what, static_cast<unsigned long long>(field), p.x0 * 1.5f, p.y0 * 3.0f, p.x1 * 1.5f,
                 p.y1 * 3.0f, p.tme ? "textured" : "plain", p.type, static_cast<unsigned long long>(p.tbp), static_cast<unsigned long long>(p.tex & 0xFFFFFFFFull), p.rgba, p.k.blend ? "blended" : "opaque", lines == 120 ? " (log full: no more lines)" : "");
}

// the final routing of a panel prim (B16 banner, B18 pop-up, B22 owner tile, HUD2 mission / checkpoint / catch-all)
void route_prim(Mesh &out, const PrimInfo &p, int forced_owner = -1) {
    const bool flat = p.flat;
    if (forced_owner == -2) {   // HUD2: a trick letter of the group: into the pop-up list whatever its size and place (the group is shown whole by the pop-up tile)
        push_panel(out.popup, out, p, 255);
        float *r = out.popup_rect;
        if (!out.st.popup_prims) r[0] = p.x0 * 1.5f, r[1] = p.y0 * 3.0f, r[2] = p.x1 * 1.5f, r[3] = p.y1 * 3.0f;
        else r[0] = std::fmin(r[0], p.x0 * 1.5f), r[1] = std::fmin(r[1], p.y0 * 3.0f), r[2] = std::fmax(r[2], p.x1 * 1.5f), r[3] = std::fmax(r[3], p.y1 * 3.0f);
        ++out.st.hud_prims, ++out.st.popup_prims, ++out.st.trick_prims;
        out.trick_group = true;
        return;
    }
    if (forced_owner < 0 && !flat && p.tme && !p.lineish && !p.sprite && banner_tile() && p.x1 - p.x0 >= 200.0f) {   // B16: a textured triangle at least 200 field px wide (the banner strips: 360 px at rest, up to 866 while wiping in; no gauge element is that wide and textured)
        push_panel(out.banner, out, p, 255);
        ++out.st.hud_prims, ++out.st.banner_prims;
        return;
    }
    if (forced_owner < 0 && !flat && !p.lineish && popup_tile() && !(popup_skip_fullscreen() && out.st.fullscreen_prims > 0)) {   // B18: a prim that lies in no gauge tile at all, centred in the message zone between the top gauges and the message box (the "MISS!" / points / trick pop-ups): it would be lost on the sphere layout
        const float cx = (p.x0 + p.x1) * 0.75f, cy = (p.y0 + p.y1) * 1.5f;   // picture px
        if (p.x1 - p.x0 >= 3.0f && p.y1 - p.y0 >= 3.0f && p.x1 - p.x0 <= 300.0f && p.y1 - p.y0 <= 45.0f && hud_tile_share(p.x0, p.y0, p.x1, p.y1) < 0.35f && cx >= kPopZone[0] && cx <= kPopZone[2] && cy >= kPopZone[1] && cy <= kPopZone[3]) {
            push_panel(out.popup, out, p, 255);
            float *r = out.popup_rect;
            if (!out.st.popup_prims) r[0] = p.x0 * 1.5f, r[1] = p.y0 * 3.0f, r[2] = p.x1 * 1.5f, r[3] = p.y1 * 3.0f;
            else r[0] = std::fmin(r[0], p.x0 * 1.5f), r[1] = std::fmin(r[1], p.y0 * 3.0f), r[2] = std::fmax(r[2], p.x1 * 1.5f), r[3] = std::fmax(r[3], p.y1 * 3.0f);
            ++out.st.hud_prims, ++out.st.popup_prims;
            return;
        }
    }
    std::uint8_t owner = 255;
    if (!flat && tile_owner()) {   // B22: this prim belongs to one tile
        bool split = false;
        owner = forced_owner >= 0 ? static_cast<std::uint8_t>(forced_owner) : static_cast<std::uint8_t>(hud_owner(p.x0, p.y0, p.x1, p.y1, p.tme, p.type, out.prev_owner, &split, p.k.color_write != 0));
        out.prev_owner = owner;
        if (owner < 254) {
            ++out.st.owned_prims;
            if (split) ++out.st.owner_split;
            out.owner_mask |= 1u << owner;
            if (owner == kGaugeMission) ++out.st.mission_prims, g_logq.emplace_back(p, "mission");
            else if (owner == kGaugeCheckpoint) ++out.st.checkpoint_prims;
            else if (owner == kGaugeOther) ++out.st.other_prims, g_logq.emplace_back(p, "other");
        }
    }
    push_panel(out.panel, out, p, owner);
    ++out.st.hud_prims;
}

// end of a flight field: the held-back prims go where the whole field says (trick letters that fly in from the left: one pop-up group; the checkpoint line's counter glyphs: the checkpoint tile when its strips were seen)
void hud_flush_pending(Mesh &out) {
    bool trick = false;
    for (const PrimInfo &p : g_pend)
        if (p.kind == 1 && (p.x0 + p.x1) * 0.75f < 250.0f) trick = true;
    // B133: clusters of font glyphs on one row, each within 14 field px of the next; a cluster of 3 or more whose letters belong to different tiles is routed whole to the pop-up tile
    const std::size_t n = g_pend.size();
    std::vector<int> cl(n, -1);
    int ncl = 0;
    for (std::size_t i = 0; i < n; ++i) {
        if (g_pend[i].kind != 3 || cl[i] >= 0) continue;
        cl[i] = ncl;
        for (bool grown = true; grown;) {
            grown = false;
            for (std::size_t a = 0; a < n; ++a) {
                if (cl[a] != ncl) continue;
                for (std::size_t b = 0; b < n; ++b) {
                    if (g_pend[b].kind != 3 || cl[b] >= 0) continue;
                    const PrimInfo &A = g_pend[a], &B = g_pend[b];
                    if (std::fabs(A.y0 - B.y0) <= 2.0f && std::fabs(A.y1 - B.y1) <= 2.0f && B.x0 - A.x1 <= 14.0f && A.x0 - B.x1 <= 14.0f) cl[b] = ncl, grown = true;
                }
            }
        }
        ++ncl;
    }
    std::vector<char> whole(static_cast<std::size_t>(ncl), 0);
    for (int c = 0; c < ncl; ++c) {
        int cnt = 0, first_owner = -2;
        bool differ = false;
        float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
        for (std::size_t i = 0; i < n; ++i) {
            if (cl[i] != c) continue;
            const PrimInfo &p = g_pend[i];
            const int o = hud_owner(p.x0, p.y0, p.x1, p.y1, p.tme, p.type, -1, nullptr, p.k.color_write != 0);
            if (first_owner == -2) first_owner = o;
            else if (o != first_owner) differ = true;
            ++cnt, bx0 = std::fmin(bx0, p.x0), by0 = std::fmin(by0, p.y0), bx1 = std::fmax(bx1, p.x1), by1 = std::fmax(by1, p.y1);
        }
        if (cnt >= 3 && differ) {
            whole[static_cast<std::size_t>(c)] = 1;
            static int logged = 0;
            if (logged < 8) { ++logged; std::fprintf(stderr, "[skyo-hud] TEXT_LINE: field %llu: a line of %d glyphs (picture rect %.0f,%.0f-%.0f,%.0f) would fall into several tiles: all of it goes into the pop-up tile (SKYO_TEXT_LINE_ONE_TILE=0 = B132)\n", static_cast<unsigned long long>(out.field), cnt, static_cast<double>(bx0 * 1.5f), static_cast<double>(by0 * 3.0f), static_cast<double>(bx1 * 1.5f), static_cast<double>(by1 * 3.0f)); }
        }
    }
    for (std::size_t i = 0; i < n; ++i) {
        const PrimInfo &p = g_pend[i];
        if (p.kind == 2) route_prim(out, p, out.cp_seen ? kGaugeCheckpoint : -1);
        else if (p.kind == 3) route_prim(out, p, whole[static_cast<std::size_t>(cl[i])] ? -2 : -1);
        else route_prim(out, p, trick ? -2 : -1);
    }
    g_pend.clear();
    g_points_font = 0, g_letters_seen = false;
}

void add_panel_prim(Mesh &out, const std::uint8_t *rec, bool flat, const FlareXf *fxf = nullptr) {
    const int need = rec[5];
    std::uint64_t regs[13];
    std::memcpy(regs, rec + 8, sizeof regs);
    const std::uint64_t attr = regs[0], tex0 = regs[2], clamp = regs[3], tex1 = regs[4], alpha = regs[5], test = regs[6], frame = regs[7], zbuf = regs[8], xyoff = regs[9];
    std::uint64_t tex = 0;
    std::memcpy(&tex, rec + 112, 8);
    const unsigned type = attr & 7;
    const bool sprite = type == 6, lineish = type <= 2;   // 0 point, 1 line, 2 line strip (the tap hands over one segment per record)
    if (!(sprite ? need >= 2 : lineish ? need >= (type == 0 ? 1 : 2) : (type >= 3 && type <= 5 && need >= 3))) { ++out.st.hud_unsupported; return; }
    if (lineish && (attr & 0x10)) { ++out.st.hud_unsupported; return; }   // textured lines: not seen in the HUD
    if (type == 0 && ++out.st.hud_points > 4000) { ++out.st.hud_unsupported; return; }   // the intro movie is 172,800 PATH1 points per field: not drawn (a black panel), nothing else uses that many
    DrawKey k;
    bool never = false;
    const bool zmask = flat || hud_zmask();   // depth used (the whole picture of menus, or the HUD's own Z masks)
    if (!panel_key(attr, tex0, clamp, tex1, alpha, test, frame, zbuf, tex, zmask, k, never)) { ++out.st.hud_never; return; }
    if (!zmask && !k.color_write) { ++out.st.hud_zonly; return; }
    const float xo = static_cast<float>(xyoff & 0xFFF0u), yo = static_cast<float>((xyoff >> 32) & 0xFFF0u);
    const bool tme = k.tme, fst = (attr & 0x100) != 0;
    const float tw = tme ? static_cast<float>(1u << std::min<std::uint64_t>((tex0 >> 26) & 0xF, 10)) : 1.0f, th = tme ? static_cast<float>(1u << std::min<std::uint64_t>((tex0 >> 30) & 0xF, 10)) : 1.0f;
    const int nv = lineish ? (type == 0 ? 1 : 2) : sprite ? 2 : 3;
    RecVert v[3];
    Vertex pv[3];
    for (int i = 0; i < nv; ++i) {
        v[i] = read_vert(rec, i);
        Vertex &o = pv[i];
        o.x = (static_cast<float>(v[i].x) - xo) / 16.0f, o.y = (static_cast<float>(v[i].y) - yo) / 16.0f;
        o.z = static_cast<float>(v[i].z) / 16777216.0f;
        o.rgba = v[i].rgba;
        o.fog = 1.0f;   // clip w
        o.u = o.v = 0.0f;
        if (tme) {
            if (fst) o.u = static_cast<float>(v[i].u) / 16.0f / tw, o.v = static_cast<float>(v[i].v) / 16.0f / th;
            else if (v[i].q > 0.0f && std::isfinite(v[i].q)) {
                o.u = v[i].s / v[i].q, o.v = v[i].t / v[i].q;
                if (!sprite) o.fog = 1.0f / v[i].q;   // perspective-correct interpolation as the GS does (clip w = 1/Q)
            }
        }
    }
    if (k.fge) {   // docs\MENUS.md (B60): fog colour and the vertices' F
        k.fogcol = static_cast<std::uint32_t>(regs[12] & 0xFFFFFF);
        for (int i = 0; i < nv; ++i) {
            std::uint32_t b;
            std::memcpy(&b, &pv[i].fog, 4);
            b = (b & ~0xFFu) | (v[sprite ? nv - 1 : i].f & 0xFF);
            std::memcpy(&pv[i].fog, &b, 4);
        }
    }
    if (!sprite && !lineish && !(attr & 8)) pv[0].rgba = pv[1].rgba = pv[2].rgba;
    if (!flat && sprite && !tme && (k.blend == 2 || k.blend == 3)) {   // the full-screen add / subtract sprite: a fade of the whole picture, not HUD
        const float w = std::fabs(pv[1].x - pv[0].x), h = std::fabs(pv[1].y - pv[0].y);
        if (w >= 600.0f && h >= 200.0f) {
            ++out.st.hud_fade_sprites;
            const bool keep_depth = zmask && k.depth_write;   // its depth write still happens in the GS: keep it, colour off
            const unsigned as = k.alpha_mode == 1 ? k.alpha_fix : (v[1].rgba >> 24) & 0xFF;
            float *dst = k.blend == 2 ? out.fade_add : out.fade_sub;
            for (int c = 0; c < 3; ++c) dst[c] += static_cast<float>((v[1].rgba >> (8 * c)) & 0xFF) / 255.0f * static_cast<float>(as) / 128.0f;
            if (!keep_depth) return;
            k.color_write = 0;
        }
    }
    if (!zmask) k.depth_test = k.depth_write = 0;
    Vertex q[6];
    int n = 3;
    if (lineish) {   // a point is a 1 x 1 field pixel; a line is one field pixel thick across its minor axis (as the GS steps it)
        const Vertex a = pv[0], b = nv == 2 ? pv[1] : pv[0];
        const bool xmajor = std::fabs(b.x - a.x) >= std::fabs(b.y - a.y);
        const float tx = nv == 1 ? 0.5f : (xmajor ? 0.0f : 0.5f), ty = nv == 1 ? 0.5f : (xmajor ? 0.5f : 0.0f);
        Vertex p0 = a, p1 = b, p2 = b, p3 = a;
        p0.x -= tx, p0.y -= ty, p1.x -= tx, p1.y -= ty, p2.x += tx, p2.y += ty, p3.x += tx, p3.y += ty;
        if (nv == 1) { p1 = a; p2 = a; p1.x += 0.5f, p1.y -= 0.5f; p2.x += 0.5f, p2.y += 0.5f; p0.x = a.x - 0.5f, p0.y = a.y - 0.5f; p3 = a; p3.x -= 0.5f, p3.y += 0.5f; }
        q[0] = p0, q[1] = p1, q[2] = p3, q[3] = p1, q[4] = p2, q[5] = p3;
        n = 6;
    } else if (sprite) {   // two corners -> two triangles; the colour and the depth are the second vertex's
        Vertex c00 = pv[1], c10 = pv[1], c01 = pv[1], c11 = pv[1];
        c00.x = pv[0].x, c00.y = pv[0].y, c00.u = pv[0].u, c00.v = pv[0].v;
        c10.x = pv[1].x, c10.y = pv[0].y, c10.u = pv[1].u, c10.v = pv[0].v;
        c01.x = pv[0].x, c01.y = pv[1].y, c01.u = pv[0].u, c01.v = pv[1].v;
        c11.x = pv[1].x, c11.y = pv[1].y, c11.u = pv[1].u, c11.v = pv[1].v;
        q[0] = c00, q[1] = c10, q[2] = c01, q[3] = c10, q[4] = c11, q[5] = c01;
        n = 6;
    } else {
        q[0] = pv[0], q[1] = pv[1], q[2] = pv[2];
    }
    if (!flat && !fxf) if (std::FILE *pd = popup_diag_file()) {   // B18 diagnostic: every prim that is not wholly inside one tile
        float bx0 = pv[0].x, bx1 = pv[0].x, by0 = pv[0].y, by1 = pv[0].y;
        for (int i = 1; i < nv; ++i) bx0 = std::fmin(bx0, pv[i].x), bx1 = std::fmax(bx1, pv[i].x), by0 = std::fmin(by0, pv[i].y), by1 = std::fmax(by1, pv[i].y);
        const int c = hud_tile_class(bx0, by0, bx1, by1);
        if (c != 2) std::fprintf(pd, "f %llu cls %d type %u tme %d tbp %llx abe %d bbox %.0f %.0f %.0f %.0f rgba %08x scissor %u,%u,%u,%u\n", static_cast<unsigned long long>(out.field), c, type, tme ? 1 : 0, static_cast<unsigned long long>(tex0 & 0x3FFF), (attr & 0x40) ? 1 : 0, bx0, by0, bx1, by1, v[nv - 1].rgba,
                                    static_cast<unsigned>(regs[10] & 0x7FF), static_cast<unsigned>((regs[10] >> 32) & 0x7FF), static_cast<unsigned>((regs[10] >> 16) & 0x7FF), static_cast<unsigned>((regs[10] >> 48) & 0x7FF));
    }
    if (!flat && !fxf && fullscreen_panel() && k.color_write && (attr & 0x40)) {   // B17: a full-screen alpha-blended 2D layer in a flight field (the mission-results dimmer: two black triangles of 640 x 224 field px, alpha 0x64). No flight gauge is that big and blended.
        float bx0 = pv[0].x, bx1 = pv[0].x, by0 = pv[0].y, by1 = pv[0].y;
        for (int i = 1; i < nv; ++i) bx0 = std::fmin(bx0, pv[i].x), bx1 = std::fmax(bx1, pv[i].x), by0 = std::fmin(by0, pv[i].y), by1 = std::fmax(by1, pv[i].y);
        // B131: the game's pause dim is two full-field SPRITES with alpha < 128 that ramp up (an untextured black one, the signature of pause_dim_prim, and a textured grey 0x808080 one); the results dimmer is two TRIANGLES (alpha 0x64). The dim is not a layer of its own: pause-ours takes over 2 to 3 fields later.
        const bool pause_dim = pause_dim_not_fullscreen() && sprite && (v[nv - 1].rgba >> 24) < 128u;
        if (bx1 - bx0 >= 560.0f && by1 - by0 >= 180.0f) {
            if (pause_dim) {
                static int logged = 0;
                if (logged < 4) { ++logged; std::fprintf(stderr, "[skyo-vr] PAUSE_DIM: field %llu: the pause dim sprite (alpha %u) is not counted as a full-screen layer (SKYO_PAUSE_DIM_NOT_FULLSCREEN=0 = counted, as B130)\n", static_cast<unsigned long long>(out.field), static_cast<unsigned>(v[nv - 1].rgba >> 24)); }
            } else {
                ++out.st.fullscreen_prims;
                static int logged = 0;
                if (logged < 12) { ++logged; std::fprintf(stderr, "[skyo-vr] FULLSCREEN_PRIM: field %llu: type %u tme %d rgba %08x bbox %.0f %.0f %.0f %.0f counted as a full-screen layer\n", static_cast<unsigned long long>(out.field), type, tme ? 1 : 0, v[nv - 1].rgba, static_cast<double>(bx0), static_cast<double>(by0), static_cast<double>(bx1), static_cast<double>(by1)); }
            }
        }
    }
    if (fxf) {   // B15: the flare: each vertex's screen position back to a direction through the steered game camera, placed dist_m ahead on the view axis (the sky pass draws it rotation-only = at infinity, no depth)
        k.depth_test = k.depth_write = 0;
        for (int i = 0; i < n; ++i) {
            const float sx = q[i].x + xo / 16.0f - fxf->cx, sy = q[i].y + yo / 16.0f - fxf->cy;
            q[i].x = sx / fxf->fx * fxf->dist_m, q[i].y = -sy / fxf->fy * fxf->dist_m, q[i].z = -fxf->dist_m;
            q[i].fog = 1.0f;
        }
        if (type == 1 && !out.sun_valid) out.sun_valid = true, out.sun_x = q[0].x, out.sun_y = q[0].y;   // the first ray's first vertex = the star's centre (docs\SUN_FLARE.md FAULT 19)
        if (out.flare.empty() || !(out.flare.back().key == k) || out.flare.back().first + out.flare.back().count != out.verts.size()) {
            Draw d;
            d.key = k;
            d.first = static_cast<std::uint32_t>(out.verts.size());
            out.flare.push_back(d);
        }
        out.flare.back().count += static_cast<std::uint32_t>(n);
        out.verts.insert(out.verts.end(), q, q + n);
        ++out.st.flare_prims;
        return;
    }
    PrimInfo pi;
    pi.k = k, pi.n = n, pi.flat = flat, pi.tme = tme, pi.lineish = lineish, pi.sprite = sprite, pi.fst = fst, pi.type = type, pi.tbp = tex0 & 0x3FFF, pi.tex = tex, pi.rgba = v[nv - 1].rgba;
    std::memcpy(pi.q, q, sizeof(Vertex) * n);
    pi.x0 = pi.x1 = pv[0].x, pi.y0 = pi.y1 = pv[0].y;
    for (int i = 1; i < nv; ++i) pi.x0 = std::fmin(pi.x0, pv[i].x), pi.x1 = std::fmax(pi.x1, pv[i].x), pi.y0 = std::fmin(pi.y0, pv[i].y), pi.y1 = std::fmax(pi.y1, pv[i].y);
    if (flat ? menu_clip() : hud_clip()) {   // HUD2 (SKYO_VR_HUD_CLIP): the GS SCISSOR of the prim (window coordinates after the offset = the panel's field px). SCAX0 bits 0-10, SCAX1 16-26, SCAY0 32-42, SCAY1 48-58, all inclusive.
        const std::uint64_t scr = regs[10];
        const unsigned sx0 = scr & 0x7FF, sx1 = (scr >> 16) & 0x7FF, sy0 = (scr >> 32) & 0x7FF, sy1 = (scr >> 48) & 0x7FF;
        if (sx1 >= sx0 && sy1 >= sy0) {
            pi.sc[0] = static_cast<std::uint16_t>(std::min(sx0, 640u)), pi.sc[1] = static_cast<std::uint16_t>(std::min(sy0, 224u));
            pi.sc[2] = static_cast<std::uint16_t>(std::min(sx1 + 1, 640u)), pi.sc[3] = static_cast<std::uint16_t>(std::min(sy1 + 1, 224u));
        } else {   // an empty scissor: nothing of this prim is drawn
            pi.sc[0] = pi.sc[1] = pi.sc[2] = pi.sc[3] = 0;
        }
        if (pi.sc[0] != 0 || pi.sc[1] != 0 || pi.sc[2] != 640 || pi.sc[3] != 224) {
            ++out.st.clip_prims;
            if (pi.x1 <= pi.sc[0] || pi.x0 >= pi.sc[2] || pi.y1 <= pi.sc[1] || pi.y0 >= pi.sc[3]) { ++out.st.clip_dropped; return; }   // no pixel of it is inside the scissor: the GS draws nothing, and it must not own or log anything
        }
    }
    if (!flat && hud_clip() && minimap_owner() && pi.sc[0] == 24 && pi.sc[1] == 12 && pi.sc[2] == 152 && pi.sc[3] == 72) {   // the minimap's scissor: the compass tile owns the prim
        ++out.st.minimap_owned;
        route_prim(out, pi, 0);
        return;
    }
    if (!flat && hud_mission()) {   // HUD2: the "Checkpoint! n/ m" line and the trick-letter group (decided at the end of the field)
        if (hud_group_candidate(pi)) { g_pend.push_back(pi); return; }
        if (text_line_one_tile() && pi.tme && pi.sprite && pi.fst && pi.tbp == text_line_tbp() && pi.x1 - pi.x0 <= 30.0f && pi.y1 - pi.y0 <= 30.0f) { pi.kind = 3; g_pend.push_back(pi); return; }   // B133: a font glyph: its line is judged at the end of the field
        if (hud_checkpoint_strip(pi)) { out.cp_seen = true; route_prim(out, pi, kGaugeCheckpoint); return; }
    }
    route_prim(out, pi);
}

// B78 (SKYO_PAUSE_OURS): the structure of a 2D record (not its place, colour or texture content, which change from field to field): type, TME / ABE / FST, the texture's page and format (TEX0 bits 0-33), ALPHA, TEST, vertex count
std::uint64_t pause_sig(const std::uint8_t *rec) {
    std::uint64_t regs[13];
    std::memcpy(regs, rec + 8, sizeof regs);
    std::uint64_t h = 1469598103934665603ull;
    auto mix = [&](std::uint64_t v) { h ^= v; h *= 1099511628211ull; };
    static const bool clean = [] { const char *v = std::getenv("SKYO_PAUSE_SIG_CLEAN"); return !(v && v[0] == '0' && !v[1]); }();   // B85 (default 1; 0 = B84): a register that the draw does not use (TEX0 with TME=0, ALPHA with ABE=0) is stale and must not decide the fit
    const bool tme = (regs[0] >> 4) & 1, abe = (regs[0] >> 6) & 1;
    mix(regs[0] & 0x1FFull), mix(clean && !tme ? 0ull : regs[2] & 0x3FFFFFFFFull), mix(clean && !abe ? 0ull : regs[5]), mix(regs[6]), mix(rec[5]), mix(rec[4]);
    return h;
}
// B84: a decoded 2D record (for SKYO_PAUSE_NOFIT_DIFF: what pause_sig hashes, plus its place and colour)
struct PDesc { std::uint8_t path, type, tme, abe, fst, nv; std::uint32_t tbp, psm, rgba; std::uint64_t alpha, test, sig; int x0, y0, x1, y1; };
PDesc pause_desc(const std::uint8_t *rec) {
    std::uint64_t regs[13];
    std::memcpy(regs, rec + 8, sizeof regs);
    PDesc d{};
    d.path = rec[4], d.nv = rec[5], d.type = static_cast<std::uint8_t>(regs[0] & 7), d.tme = (regs[0] >> 4) & 1, d.abe = (regs[0] >> 6) & 1, d.fst = (regs[0] >> 8) & 1;
    d.tbp = static_cast<std::uint32_t>(regs[2] & 0x3FFF), d.psm = static_cast<std::uint32_t>((regs[2] >> 20) & 0x3F), d.alpha = regs[5], d.test = regs[6], d.sig = pause_sig(rec);
    const int nv = std::min<int>(rec[5], 3);
    d.x0 = d.y0 = 1 << 30, d.x1 = d.y1 = -(1 << 30);
    for (int i = 0; i < nv; ++i) {
        const RecVert v = read_vert(rec, i);
        const int x = static_cast<int>(v.x) / 16, y = static_cast<int>(v.y) / 16;
        d.x0 = std::min(d.x0, x), d.x1 = std::max(d.x1, x), d.y0 = std::min(d.y0, y), d.y1 = std::max(d.y1, y);
        if (i == 0) d.rgba = v.rgba;
    }
    if (nv == 0) d.x0 = d.y0 = d.x1 = d.y1 = 0;
    return d;
}
std::string pdesc_str(const PDesc &d) {
    char b[240];
    std::snprintf(b, sizeof b, "p%u t%u tme%u abe%u fst%u nv%u tbp=%x psm=%x al=%llx te=%llx x[%d..%d] y[%d..%d] rgba=%08x sig=%016llx", d.path, d.type, d.tme, d.abe, d.fst, d.nv, d.tbp, d.psm,
                  static_cast<unsigned long long>(d.alpha), static_cast<unsigned long long>(d.test), d.x0, d.x1, d.y0, d.y1, d.rgba, static_cast<unsigned long long>(d.sig));
    return b;
}
struct FlightMeta { std::uint64_t field = 0; std::uint32_t last_p1 = 0, p1n = 0, main_fbp = 0; bool valid = false; };
struct PauseSigs {
    std::mutex m;
    std::deque<std::vector<std::uint64_t>> flight;   // the 2D signature sequences (after the last PATH1 prim, main buffer) of the last flight meshes
    std::deque<std::vector<PDesc>> flightd;          // B84: the same, decoded (parallel to `flight`; filled while SKYO_PAUSE_NOFIT_DIFF is on)
    FlightMeta fmeta;                                // B84: last_p1 / p1n / main_fbp of the newest flight field
    std::vector<std::uint64_t> ui_sigs;              // B84: the pause-UI signatures of the last successful ENTER (rule fit without FIT_LEN)
    std::vector<PDesc> ui_desc;
};
PauseSigs &pause_sigs() { static PauseSigs s; return s; }
struct PauseRange { std::uint32_t r, v0, v1; std::uint64_t sig; bool dim; };
// B84 (SKYO_PAUSE_NOFIT_DIFF): the first no-fit field of a pause entry: why does no stored flight HUD sequence fit the pause tail? Decoded, not hashed. Called with ps.m held.
static void nofit_diff(std::uint64_t field, PauseSigs &ps, const std::vector<std::uint64_t> &tail, const std::vector<PDesc> &td, std::uint32_t last_p1, std::uint32_t p1n, std::uint32_t main_fbp) {
    static bool dumped = false;
    const std::size_t n2d = tail.size(), ne = ps.flight.size();
    std::FILE *df = nullptr;
    if (!dumped) {
        dumped = true;
        std::string dir;
        if (const char *e = std::getenv("SKYO_RUN_DIR")) dir = e;
        else if (const char *e2 = std::getenv("SKYO_VR_STEER_LOG")) { dir = e2; const std::size_t k = dir.find_last_of("\\/"); dir = k == std::string::npos ? std::string() : dir.substr(0, k); }
        const std::string path = (dir.empty() ? std::string() : dir + "\\") + "pause_nofit_dump.txt";
        df = std::fopen(path.c_str(), "w");
        std::fprintf(stderr, "[skyo-pause] NOFIT_DIFF dump -> %s (%s)\n", path.c_str(), df ? "writing" : "CANNOT OPEN");
    }
    const long cap_bytes = skyo::opt::pause_nofit_dump_kb() * 1024L;   // B126: SKYO_PAUSE_NOFIT_DUMP_KB (default 200, 0 = no cap)
    bool cut_noted = false;
    auto seq = [&](const char *name, const std::vector<PDesc> &v) {
        if (!df) return;
        if (cap_bytes > 0 && std::ftell(df) > cap_bytes) {
            if (!cut_noted) { cut_noted = true; std::fprintf(df, "== (dump cut: over %ld KB, SKYO_PAUSE_NOFIT_DUMP_KB; sections from \"%s\" on are not written)\n", cap_bytes / 1024L, name); }
            return;
        }
        std::fprintf(df, "== %s: %zu prims\n", name, v.size());
        for (std::size_t i = 0; i < v.size(); ++i) std::fprintf(df, "%3zu %s\n", i, pdesc_str(v[i]).c_str());
    };
    const FlightMeta &fm = ps.fmeta;
    std::fprintf(stderr, "[skyo-pause] NOFIT_DIFF field %llu: pause last_p1=%u p1n=%u main_fbp=%x | newest flight field %llu last_p1=%u p1n=%u main_fbp=%x (valid=%d) | tail_len=%zu stored=%zu ui_sigs=%zu\n",
                 static_cast<unsigned long long>(field), last_p1, p1n, main_fbp, static_cast<unsigned long long>(fm.field), fm.last_p1, fm.p1n, fm.main_fbp, fm.valid ? 1 : 0, n2d, ne, ps.ui_sigs.size());
    if (df) std::fprintf(df, "pause field %llu last_p1=%u p1n=%u main_fbp=%x | newest flight field %llu last_p1=%u p1n=%u main_fbp=%x\n", static_cast<unsigned long long>(field), last_p1, p1n, main_fbp, static_cast<unsigned long long>(fm.field), fm.last_p1, fm.p1n, fm.main_fbp);
    // the tail against stored entry N-1 and against the remembered pause UI
    if (ne) {
        const std::vector<std::uint64_t> &nm1 = ps.flight.back();
        std::fprintf(stderr, "[skyo-pause] NOFIT_DIFF tail == entry N-1 exactly: %s (N-1 len %zu)\n", nm1 == tail ? "YES" : "no", nm1.size());
    }
    std::size_t k = 0;
    while (k < ps.ui_sigs.size() && k < n2d && ps.ui_sigs[ps.ui_sigs.size() - 1 - k] == tail[n2d - 1 - k]) ++k;
    std::fprintf(stderr, "[skyo-pause] NOFIT_DIFF last-k tail sigs matching the remembered pause-UI sigs (last ENTER, %zu prims): k=%zu\n", ps.ui_sigs.size(), k);
    for (std::size_t e = 0; e < ne; ++e) {
        const std::vector<std::uint64_t> &f = ps.flight[e];
        const std::vector<PDesc> &fd = ps.flightd[e];
        std::size_t mi = 0;
        while (mi < f.size() && mi < n2d && f[mi] == tail[mi]) ++mi;
        const bool is_ui = f.size() >= n2d;
        std::string a = mi < fd.size() ? pdesc_str(fd[mi]) : "(end)", b = mi < n2d ? pdesc_str(td[mi]) : "(end)";
        std::fprintf(stderr, "[skyo-pause] NOFIT_DIFF entry %zu/%zu len=%zu%s first mismatch idx=%zu\n    stored: %s\n    pause : %s\n", e, ne, f.size(), is_ui ? " (>= tail: already carries pause UI)" : "", mi, a.c_str(), b.c_str());
    }
    // +-5 prims around the first mismatch: the newest stored entry that is shorter than the tail (the HUD), on stderr; every entry in the dump
    for (std::size_t e = ne; e-- > 0;) {
        const std::vector<std::uint64_t> &f = ps.flight[e];
        if (f.empty() || f.size() >= n2d) continue;
        std::size_t mi = 0;
        while (mi < f.size() && mi < n2d && f[mi] == tail[mi]) ++mi;
        const std::size_t lo = mi > 5 ? mi - 5 : 0;
        for (std::size_t i = lo; i <= mi + 5; ++i) {
            const std::string a = i < f.size() ? pdesc_str(ps.flightd[e][i]) : "(end)", b = i < n2d ? pdesc_str(td[i]) : "(end)";
            std::fprintf(stderr, "    [%zu] %c stored: %s\n          %c pause : %s\n", i, i == mi ? '*' : ' ', a.c_str(), i == mi ? '*' : ' ', b.c_str());
        }
        break;
    }
    if (df) {
        seq("PAUSE TAIL", td);
        for (std::size_t e = 0; e < ne; ++e) { char nm[64]; std::snprintf(nm, sizeof nm, "STORED FLIGHT ENTRY %zu of %zu (oldest first)", e, ne); seq(nm, ps.flightd[e]); }
        seq("REMEMBERED PAUSE UI (last successful ENTER)", ps.ui_desc);
        std::fclose(df);
    }
}
// is this record the pause's dim sprite: an untextured sprite, black, blended with alpha < 128, covering the whole field (>= 600 x 200 px)?
bool pause_dim_prim(const std::uint8_t *rec, std::uint8_t *alpha) {
    std::uint64_t regs[13];
    std::memcpy(regs, rec + 8, sizeof regs);
    const std::uint64_t attr = regs[0];
    if ((attr & 7) != 6 || (attr & 0x10) || !(attr & 0x40) || rec[5] < 2) return false;   // sprite, untextured, ABE
    const RecVert a = read_vert(rec, 0), b = read_vert(rec, 1);
    const std::uint32_t w = b.x > a.x ? b.x - a.x : a.x - b.x, h = b.y > a.y ? b.y - a.y : a.y - b.y;
    if (w < 600u * 16u || h < 200u * 16u) return false;
    if ((b.rgba & 0xFFFFFFu) != 0 || (b.rgba >> 24) >= 128u) return false;
    *alpha = static_cast<std::uint8_t>(b.rgba >> 24);
    return true;
}

// B15: one post-PATH1 record as text (registers: TEX0 incl. CBP / CPSM / CSA, ALPHA, CLAMP, TEST, FRAME, ZBUF; per vertex x y z rgba s t q u v)
void dump_post_prim(std::FILE *fd, const std::uint8_t *rec, std::uint32_t r, bool flare) {
    std::uint64_t regs[13];
    std::memcpy(regs, rec + 8, sizeof regs);
    std::uint64_t tex = 0;
    std::memcpy(&tex, rec + 112, 8);
    const int need = rec[5];
    const std::uint64_t attr = regs[0], tex0 = regs[2];
    const int nv = std::min(need, 3);
    std::fprintf(fd, "r %u path %d need %d type %u attr %llx tme %d abe %d fst %d | tex0 %016llx tbp %llx cbp %llx psm %llu cpsm %llu csa %llu tfx %llu | alpha %016llx clamp %llx test %llx frame %llx zbuf %llx xyoff %llx tex %016llx",
                 r, rec[4], need, static_cast<unsigned>(attr & 7), static_cast<unsigned long long>(attr), (attr & 0x10) ? 1 : 0, (attr & 0x40) ? 1 : 0, (attr & 0x100) ? 1 : 0, static_cast<unsigned long long>(tex0),
                 static_cast<unsigned long long>(tex0 & 0x3FFF), static_cast<unsigned long long>((tex0 >> 37) & 0x3FFF), static_cast<unsigned long long>((tex0 >> 20) & 0x3F), static_cast<unsigned long long>((tex0 >> 51) & 0xF),
                 static_cast<unsigned long long>((tex0 >> 56) & 0x1F), static_cast<unsigned long long>((tex0 >> 35) & 3), static_cast<unsigned long long>(regs[5]), static_cast<unsigned long long>(regs[3]), static_cast<unsigned long long>(regs[6]),
                 static_cast<unsigned long long>(regs[7]), static_cast<unsigned long long>(regs[8]), static_cast<unsigned long long>(regs[9]), static_cast<unsigned long long>(tex));
    for (int i = 0; i < nv; ++i) {
        const RecVert v = read_vert(rec, i);
        std::fprintf(fd, " | %.2f %.2f z %x rgba %08x st %.4g %.4g q %.4g uv %u %u", v.x / 16.0, v.y / 16.0, v.z, v.rgba, v.s, v.t, v.q, v.u, v.v);
    }
    std::fprintf(fd, " | verdict %s\n", flare ? "FLARE" : "hud");
}

// B18b: a pop-up whose bounding box touches a gauge tile is moved (whole) up or down in the panel image until it touches none, so no sliver of it stays in a tile and no tile content is drawn twice
void settle_popup(Mesh &out) {
    if (out.popup.empty() || !out.st.popup_prims) return;
    if (popup_skip_fullscreen() && out.st.fullscreen_prims > 0) return;   // B131: a full-screen layer (mission results) is up: the counting digits stay on their line, nothing is moved
    static const float T[][4] = {{14, 16, 246, 236}, {570, 30, 814, 112}, {814, 36, 916, 136}, {745, 134, 932, 414}, {752, 416, 936, 652}, {14, 402, 104, 656}, {158, 425, 720, 620}, {235, 170, 730, 310}, {14, 236, 246, 302}, {104, 510, 146, 650}};
    const int nt = acro_tile() ? 10 : 8;
    float *r = out.popup_rect, dy = 0.0f;
    for (int it = 0; it < 6; ++it) {
        bool moved = false;
        for (int i = 0; i < nt; ++i) {
            const float *t = T[i];
            const float y0 = r[1] + dy, y1 = r[3] + dy;
            if (r[2] <= t[0] || r[0] >= t[2] || y1 <= t[1] || y0 >= t[3]) continue;
            dy += (y0 + y1) * 0.5f >= (t[1] + t[3]) * 0.5f ? t[3] - y0 + 1.0f : t[1] - y1 - 1.0f;
            moved = true;
        }
        if (!moved) break;
    }
    if (dy == 0.0f) return;
    const float fdy = dy / 3.0f;   // field px
    for (const Draw &d : out.popup)
        for (std::uint32_t i = 0; i < d.count; ++i) out.verts[d.first + i].y += fdy;
    r[1] += dy, r[3] += dy;
    static int logged = 0;
    if (logged < 6) { ++logged; std::fprintf(stderr, "[skyo-vr] POPUP_TILE: field %llu: the pop-up touched a gauge tile, moved %.0f picture px (SKYO_VR_POPUP_TILE=0 = not moved)\n", static_cast<unsigned long long>(out.field), dy); }
}

// the game's fade (full-screen additive / subtractive sprite with a non-zero alpha) as NDC triangles: drawn over the world in each eye and over the panel
void add_fade_draws(Mesh &out) {
    // B257 / B259 / B261 SKYO_VR_NIGHT_BLEND: the sun's glow wash (the grey additive sprite drawn with the lens flare). The game steps it on with the day light at 06:00 and
    // keeps drawing it after sunset whenever the view is towards the sun below the horizon, which leaves a pale veil on the evening. Here it goes one way only: out over the
    // blend minutes before 18:00, off all night, in over the minutes after 06:00. Done once, for every user of out.fade (eyes, HUD panel, tiles, banner). The additive sprites
    // arrive already summed, so only a faint grey sum is taken for the wash (0.055 to 0.14 seen) and nothing is scaled while the game's flash word 0x28432C is set (far_lt[11]).
    float wash = 1.0f;
    const bool grey = out.fade_add[0] == out.fade_add[1] && out.fade_add[1] == out.fade_add[2] && out.fade_add[0] <= 0.16f;
    if (grey && !out.flare.empty() && out.far_valid && out.far_lt[11] == 0.0f && skyo::nightblend::minutes() > 0.0f) {
        const double h = skyo::nightblend::hour(out.far_light);   // -1 = not the game's sun: left alone
        if (h > -0.5) {
            const float t = std::min(1.0f, std::max(0.0f, static_cast<float>(std::fmin(18.0 - h, h - 6.0) * 60.0) / skyo::nightblend::minutes()));
            wash = t * t * (3.0f - 2.0f * t);
        }
    }
    static const bool wash_log = std::getenv("SKYO_VR_SUN_LOG") != nullptr;
    if (wash_log && (out.fade_add[0] > 0.0f || out.fade_add[1] > 0.0f || out.fade_add[2] > 0.0f))
        std::fprintf(stderr, "[skyo-sun] wash field %llu: add %.3f %.3f %.3f x %.3f (flash word %s)\n", static_cast<unsigned long long>(out.field), out.fade_add[0], out.fade_add[1], out.fade_add[2], wash, out.far_lt[11] != 0.0f ? "set" : "0");
    for (int sub = 0; sub < 2; ++sub) {
        const float cap = (!sub && out.far_lt[7] > 0.0f ? out.far_lt[7] : 1.0f) * (sub ? 1.0f : wash);   // B58: SKYO_LIGHTNING=reduced scales the game's own full-screen flash
        const float a[3] = {(sub ? out.fade_sub : out.fade_add)[0] * cap, (sub ? out.fade_sub : out.fade_add)[1] * cap, (sub ? out.fade_sub : out.fade_add)[2] * cap};
        if (a[0] <= 0.0f && a[1] <= 0.0f && a[2] <= 0.0f) continue;
        DrawKey k;
        k.blend = sub ? 3 : 2, k.alpha_mode = 1, k.alpha_fix = 128, k.depth_test = k.depth_write = 0;
        Vertex t[3] = {};
        const std::uint32_t col = std::uint32_t(std::min(255.0f, a[0] * 255.0f + 0.5f)) | std::uint32_t(std::min(255.0f, a[1] * 255.0f + 0.5f)) << 8 | std::uint32_t(std::min(255.0f, a[2] * 255.0f + 0.5f)) << 16 | 0x80u << 24;
        const float xy[3][2] = {{-1, -1}, {3, -1}, {-1, 3}};
        for (int i = 0; i < 3; ++i) t[i].x = xy[i][0], t[i].y = xy[i][1], t[i].rgba = col, t[i].fog = 1.0f;
        Draw d;
        d.key = k;
        d.first = static_cast<std::uint32_t>(out.verts.size());
        d.count = 3;
        out.verts.insert(out.verts.end(), t, t + 3);
        out.fade.push_back(d);
    }
}

// SKYO_VR_OWN_FX (default 1, 0 = as before; docs\SMOOTH_MOTION.md, fault 23): in FIRST PERSON the own aircraft's attached effects (the wing-tip lights, TBP 0x2D23), which come from the sorted effect list that never
// carries the runtime's own tag, get class 2 = kept out of the camera correction D, the rule of the outside views (class 2 of docs\SMOOTH_OUTSIDE.md) limited to these texture slots and to 12 m from the aircraft's origin.
// 2 = the broad rule of the outside views (every see-through prim within 12 m; test only: it also takes world objects that happen to be that close). SKYO_VR_OWN_FX_TBP=<hex,hex,..> replaces the list. The shadow (class 3) and the wing-tip trails (class 4) stay with the world.
int own_fx_fp() { static const int on = [] { const char *v = std::getenv("SKYO_VR_OWN_FX"); return !v || !*v ? 1 : v[0] == '0' ? 0 : v[0] == '2' ? 2 : 1; }(); return on; }
bool own_fx_tbp(std::uint32_t tbp) {
    static const std::vector<std::uint32_t> l = [] {
        std::vector<std::uint32_t> r;
        const char *e = std::getenv("SKYO_VR_OWN_FX_TBP");
        if (!e || !*e) return std::vector<std::uint32_t>{0x2D23u};
        for (const char *q = e; *q;) { char *end = nullptr; const unsigned long v = std::strtoul(q, &end, 16); if (end == q) break; r.push_back(static_cast<std::uint32_t>(v)); q = *end == ',' ? end + 1 : end; }
        return r;
    }();
    return std::find(l.begin(), l.end(), tbp) != l.end();
}

// SKYO_VR_OWN_AUDIT=1 (test only, no effect on the picture): in first person, every drawn world prim is counted by (tagged own, TBP, ALPHA, blend, distance from the aircraft's origin); printed every 1500 meshes and at exit. A tagged prim far away
// = a foreign draw that inherited the tag; an untagged prim close by = an own-aircraft draw that was not tagged (or an effect / the ground).
struct OwnAudit {
    struct Key { int tagged; std::uint32_t tbp, alpha; int blend, tme, bin; unsigned long long tex; bool operator<(const Key &o) const { return std::tie(tagged, tbp, alpha, blend, tme, bin, tex) < std::tie(o.tagged, o.tbp, o.alpha, o.blend, o.tme, o.bin, o.tex); } };
    struct Val { std::uint64_t n = 0, first = 0; double dmin = 1e30, dmax = 0; };
    std::map<Key, Val> m;
    std::uint64_t meshes = 0, fields = 0, skipped = 0;
    std::uint64_t every = [] { const char *v = std::getenv("SKYO_VR_OWN_AUDIT"); const long n = v ? std::atol(v) : 0; return n <= 0 ? 0ull : n == 1 ? 1500ull : static_cast<std::uint64_t>(n); }();   // 1 = every 1500 meshes, n = every n meshes
    bool on = every != 0;
    static int bin(double d) { return d < 3 ? 0 : d < 6 ? 1 : d < 9 ? 2 : d < 12 ? 3 : d < 16 ? 4 : d < 25 ? 5 : d < 60 ? 6 : 7; }
    struct Pend { Key k; double d; std::uint64_t field; };
    std::vector<Pend> pend;   // this mesh's counts: kept only when the player's aircraft was drawn in it (after a crash the actor is gone and the debris must not count)
    void add(int tagged, std::uint32_t tbp, std::uint32_t alpha, int blend, int tme, unsigned long long tex, double d, std::uint64_t field) {
        if (!tagged && d >= 25.0) return;   // the whole world beyond 25 m is not interesting
        pend.push_back(Pend{Key{tagged, tbp, alpha, blend, tme, bin(d), tex}, d, field});
    }
    void commit(bool own_drawn) {
        if (own_drawn) {
            ++fields;
            for (const Pend &p : pend) { Val &v = m[p.k]; if (!v.n) v.first = p.field; ++v.n, v.dmin = std::min(v.dmin, p.d), v.dmax = std::max(v.dmax, p.d); }
        } else ++skipped;
        pend.clear();
    }
    void print(const char *why) const {
        std::fprintf(stderr, "[skyo-own-audit] %s: first-person meshes with the own aircraft drawn %llu (%llu first-person meshes without it not counted) (distance bins 0 <3 <6 <9 <12 <16 <25 <60 >=60 m from the aircraft origin; untagged beyond 25 m not counted)\n", why, static_cast<unsigned long long>(fields), static_cast<unsigned long long>(skipped));
        for (const auto &kv : m) {
            const Key &k = kv.first; const Val &v = kv.second;
            std::fprintf(stderr, "[skyo-own-audit]   %s tbp %04x alpha %02x blend %d tme %d tex %016llx bin %d : %llu prims, dist %.2f..%.2f m, first field %llu\n", k.tagged == 2 ? "TAGGED-FX" : k.tagged ? "TAGGED   " : "untagged ", k.tbp, k.alpha, k.blend, k.tme, k.tex, k.bin, static_cast<unsigned long long>(v.n), v.dmin, v.dmax, static_cast<unsigned long long>(v.first));
        }
    }
    ~OwnAudit() { if (on && fields) print("at exit"); }
};
OwnAudit &own_audit() { static OwnAudit a; return a; }

}  // namespace

bool fog_off_now() { return no_fog(); }   // B76: FOG = OFF (menu row or SKYO_VR_NO_FOG), for the fog function in vr_bridge.cpp

// B59 (docs\LIGHTNING.md, FAULT 31 / 33): our own smooth glow of a lightning bolt and the soft brightening of the sky round it. Both are built from the points of the game's bolt sheet (mesh space: x right, y up, z back = the
// game's camera frame with y and z flipped) and drawn additive with a vertex alpha that falls off smoothly: no texture, so no tile borders. world list: depth tested, not written; sky list: rotation only, no depth (the land and the sea cover it).
// SKYO_LIGHTNING_GLOW (default 1, 0 = no glow), SKYO_LIGHTNING_GLOW_AMP (default 0.30), SKYO_LIGHTNING_GLOW_W (m, default 60), SKYO_LIGHTNING_SKY (default 0.16, 0 = the sky is not lit), SKYO_LIGHTNING_CUT (default 1, 0 = the sheet is not cut at the ground).
struct LtBoltAcc {
    bool glow = false, cut = false, have = false, vert = false;
    float cut_y = 0.0f;
    DrawKey key;
    std::vector<float> pts;   // x, y, z of the (cut) bolt triangles' vertices
    std::vector<float> uvs;   // B62: u, v of the same vertices (the bolt texture's coordinates)
    std::uint64_t tex = 0;    // B62: the bolt sheet's texture hash
};

// B61: the glow follows the middle of the bolt ribbon's own vertices (SKYO_LIGHTNING_GLOW_FOLLOW, default 1; 0 = the straight strip as before B60). The older route through the bolt texture's bright line never worked and is gone.
namespace {
// B62 (FAULT 37): SKYO_LIGHTNING_GLOW_FOLLOW = 1 (default): the glow follows the bolt's VISIBLE line: the bolt sheet is a textured ribbon and the bright line wanders inside it, so the glow centre per height is the
// brightness-weighted place of the sheet's own texture, sampled over every bolt triangle through its UVs (seen from the eye: perspective projection onto the glow's plane); 2 = the middle of the ribbon's vertices (B61);
// 0 = the straight strip. The texture is read at run time (a copy of the few small textures that arrive while the lightning is on; nothing of it is stored on disk).
int lt_follow_mode() { static const int m = [] { const char *e = std::getenv("SKYO_LIGHTNING_GLOW_FOLLOW"); return e && *e ? std::atoi(e) : 1; }(); return m; }
struct LtTex { std::uint32_t w = 0, h = 0; std::vector<std::uint32_t> px; };
std::mutex g_lt_tex_m;
std::map<std::uint64_t, LtTex> g_lt_tex;
}  // namespace
void lt_texture_note(std::uint64_t hash, std::uint32_t w, std::uint32_t h, const std::uint32_t *rgba) {
    static const bool want = [] { const char *e = std::getenv("SKYO_LIGHTNING"); return e && *e && std::strcmp(e, "0") != 0 && lt_follow_mode() == 1; }();
    if (!want || !rgba || w < 4 || h < 4 || static_cast<std::uint64_t>(w) * h > 16384u) return;
    std::lock_guard<std::mutex> l(g_lt_tex_m);
    if (g_lt_tex.size() > 600 && !g_lt_tex.count(hash)) return;
    LtTex &t = g_lt_tex[hash];
    t.w = w, t.h = h, t.px.assign(rgba, rgba + static_cast<std::size_t>(w) * h);
}
namespace {
}  // namespace
static float lt_env_f(const char *n, float d) { const char *e = std::getenv(n); return e && *e ? static_cast<float>(std::atof(e)) : d; }
static float lt_ss(float a, float b, float x) { float t = std::min(1.0f, std::max(0.0f, (x - a) / (b - a))); return t * t * (3.0f - 2.0f * t); }
static void lt_build_glow(Mesh &out, const LtBoltAcc &B) {
    if (!B.have || B.pts.size() < 9) return;
    static const float amp0 = lt_env_f("SKYO_LIGHTNING_GLOW_AMP", 0.30f), gw0 = lt_env_f("SKYO_LIGHTNING_GLOW_W", 60.0f), skyamp = lt_env_f("SKYO_LIGHTNING_SKY", 0.16f);
    const float I = out.far_lt[0];
    const std::size_t n = B.pts.size() / 3;
    double c0[3] = {0, 0, 0};
    for (std::size_t i = 0; i < n; ++i) for (int j = 0; j < 3; ++j) c0[j] += B.pts[3 * i + j];
    for (int j = 0; j < 3; ++j) c0[j] /= static_cast<double>(n);
    // up in mesh space: the world's up (game y down) through far_m (off = far_m * cam), then mesh = (X, -Y, -Z)
    double up[3] = {-out.far_m[3], out.far_m[4], out.far_m[5]};
    auto nrm = [](double *v) { const double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-12) for (int j = 0; j < 3; ++j) v[j] /= l; return l; };
    auto crs = [](const double *a, const double *b, double *r) { r[0] = a[1] * b[2] - a[2] * b[1], r[1] = a[2] * b[0] - a[0] * b[2], r[2] = a[0] * b[1] - a[1] * b[0]; };
    nrm(up);
    double dir[3] = {c0[0], c0[1], c0[2]};
    const double R0 = nrm(dir);
    if (!(R0 > 5.0)) return;
    double rt[3];
    crs(up, dir, rt);
    if (nrm(rt) < 1e-6) return;   // looking straight up at it
    double a0 = 1e30, a1 = -1e30, b0 = 1e30, b1 = -1e30;
    for (std::size_t i = 0; i < n; ++i) {
        double p[3] = {B.pts[3 * i] - c0[0], B.pts[3 * i + 1] - c0[1], B.pts[3 * i + 2] - c0[2]};
        const double a = p[0] * rt[0] + p[1] * rt[1] + p[2] * rt[2], b = p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
        a0 = std::min(a0, a), a1 = std::max(a1, a), b0 = std::min(b0, b), b1 = std::max(b1, b);
    }
    float ac = static_cast<float>(0.5 * (a0 + a1));
    const float bc = static_cast<float>(0.5 * (b0 + b1));
    // B61: the glow follows the middle of the bolt ribbon per height (the older route through the texture is gone)
    constexpr int kPathN = 48;
    float path_a[kPathN + 1];
    bool follow = false;
    if (!follow && B.vert && lt_follow_mode() != 0 && n > 12 && b1 - b0 > 1.0) {   // the bolt sheet of the game is a ribbon of many triangles that runs along the bolt's path (the texture's u runs across the ribbon, so no UV map is needed): the middle of its vertices per height is the path
        double sa[kPathN + 1] = {}, sw[kPathN + 1] = {};
        for (std::size_t i = 0; i < n; ++i) {
            double p[3] = {B.pts[3 * i] - c0[0], B.pts[3 * i + 1] - c0[1], B.pts[3 * i + 2] - c0[2]};
            const double a = p[0] * rt[0] + p[1] * rt[1] + p[2] * rt[2], b = p[0] * up[0] + p[1] * up[1] + p[2] * up[2];
            const double t = (b - b0) / (b1 - b0) * kPathN;
            for (int k = std::max(0, static_cast<int>(std::floor(t))); k <= std::min(kPathN, static_cast<int>(std::floor(t)) + 1); ++k) { const double w = std::max(0.0, 1.0 - std::fabs(t - k)); sa[k] += w * a, sw[k] += w; }
        }
        int have = 0;
        for (int i = 0; i <= kPathN; ++i) { path_a[i] = sw[i] > 0.5 ? static_cast<float>(sa[i] / sw[i]) : std::nanf(""); have += sw[i] > 0.5; }
        if (have >= 6) {
            for (int i = 0; i <= kPathN; ++i) if (std::isnan(path_a[i])) { int d = 1; while (d <= kPathN) { if (i - d >= 0 && !std::isnan(path_a[i - d])) { path_a[i] = path_a[i - d]; break; } if (i + d <= kPathN && !std::isnan(path_a[i + d])) { path_a[i] = path_a[i + d]; break; } ++d; } }
            float sm[kPathN + 1];
            for (int i = 0; i <= kPathN; ++i) sm[i] = 0.25f * path_a[std::max(0, i - 1)] + 0.5f * path_a[i] + 0.25f * path_a[std::min(kPathN, i + 1)];
            for (int i = 0; i <= kPathN; ++i) path_a[i] = sm[i];
            follow = true;
        }
        static int glog = 0;
        if (glog < 6) { ++glog; std::fprintf(stderr, "[skyo-lightning] glow path (field %llu): %s from the ribbon's own vertices (%zu, %d of %d height bins filled; centre offset from %.0f to %.0f m; SKYO_LIGHTNING_GLOW_FOLLOW=0 = the straight strip)\n", static_cast<unsigned long long>(out.field), follow ? "follows the bolt" : "not available, straight strip", n, have, kPathN + 1, follow ? static_cast<double>(*std::min_element(path_a, path_a + kPathN + 1)) : 0.0, follow ? static_cast<double>(*std::max_element(path_a, path_a + kPathN + 1)) : 0.0); }
    }
    // B62 (FAULT 37): the bolt's VISIBLE line. The bolt sheet is a ribbon of triangles whose texture holds a wandering bright line, so the middle of the ribbon is not the bolt. Every triangle is sampled through its own UVs;
    // each sample weighs the texture's brightness (cubed: the line, not the haze) and is seen from the eye (perspective projection onto the glow's plane through c0), so a bolt that leans towards or away from us lands where it is drawn.
    bool tfollow = false;
    double tb0 = b0, tb1 = b1;
    float path_t[kPathN + 1];
    if (B.vert && lt_follow_mode() == 1 && B.uvs.size() == n * 2 && B.tex && n >= 3 && b1 - b0 > 1.0) {
        LtTex tx;
        { std::lock_guard<std::mutex> l(g_lt_tex_m); const auto it = g_lt_tex.find(B.tex); if (it != g_lt_tex.end()) tx = it->second; }
        struct Smp { float a, b, w; };
        std::vector<Smp> sm;
        double nn[3];
        crs(rt, up, nn);
        nrm(nn);
        const double cn = c0[0] * nn[0] + c0[1] * nn[1] + c0[2] * nn[2];
        double wmax = 0, wsum = 0, asum = 0;
        if (tx.w) {
            constexpr int S = 24;
            for (std::size_t t = 0; t + 2 < n; t += 3) {
                for (int i = 0; i <= S; ++i) for (int j = 0; i + j <= S; ++j) {
                    const double l1 = static_cast<double>(i) / S, l2 = static_cast<double>(j) / S, l0 = 1.0 - l1 - l2;
                    const double u = l0 * B.uvs[2 * t] + l1 * B.uvs[2 * (t + 1)] + l2 * B.uvs[2 * (t + 2)], v = l0 * B.uvs[2 * t + 1] + l1 * B.uvs[2 * (t + 1) + 1] + l2 * B.uvs[2 * (t + 2) + 1];
                    const int x = std::min(static_cast<int>(tx.w) - 1, std::max(0, static_cast<int>(u * tx.w))), y = std::min(static_cast<int>(tx.h) - 1, std::max(0, static_cast<int>(v * tx.h)));
                    const std::uint32_t px = tx.px[static_cast<std::size_t>(y) * tx.w + x];
                    const double lum = ((px & 255u) + ((px >> 8) & 255u) + ((px >> 16) & 255u)) / (3.0 * 255.0), al = std::min(1.0, ((px >> 24) & 255u) / 128.0), vis = lum * al, w = vis * vis * vis;   // the bolt's shape is in the texture's ALPHA (its colour is white all over); the game's blend is Cs * As + Cd
                    if (w < 1e-4) continue;
                    double Q[3];
                    for (int c = 0; c < 3; ++c) Q[c] = l0 * B.pts[3 * t + c] + l1 * B.pts[3 * (t + 1) + c] + l2 * B.pts[3 * (t + 2) + c];
                    const double qn = Q[0] * nn[0] + Q[1] * nn[1] + Q[2] * nn[2];
                    if (std::fabs(qn) < 1e-3 || cn / qn < 0.05 || cn / qn > 20.0) continue;
                    const double k = cn / qn, P[3] = {Q[0] * k - c0[0], Q[1] * k - c0[1], Q[2] * k - c0[2]};
                    sm.push_back({static_cast<float>(P[0] * rt[0] + P[1] * rt[1] + P[2] * rt[2]), static_cast<float>(P[0] * up[0] + P[1] * up[1] + P[2] * up[2]), static_cast<float>(w)});
                    wmax = std::max(wmax, w), wsum += w, asum += w * sm.back().a;
                }
            }
        }
        static int tlog = 0, tlog_n = 0;
        static std::uint64_t tlog_tex = 0, tlog_field = 0;
        tlog = (B.tex != tlog_tex || out.field > tlog_field + 60) && tlog_n < 40 ? 0 : 9;
        if (!tlog) { tlog_tex = B.tex, tlog_field = out.field, ++tlog_n; }
        if (sm.size() >= 40 && wsum > 0) {
            double lo = 1e30, hi = -1e30;
            for (const Smp &q : sm) if (q.w > 0.1 * wmax) lo = std::min<double>(lo, q.b), hi = std::max<double>(hi, q.b);
            if (hi - lo > 1.0) {
                tb0 = lo, tb1 = hi;
                double sa[kPathN + 1] = {}, sw[kPathN + 1] = {}, wtot = 0;
                for (const Smp &q : sm) {
                    const double t = (q.b - tb0) / (tb1 - tb0) * kPathN;
                    if (t < -0.5 || t > kPathN + 0.5) continue;
                    for (int k = std::max(0, static_cast<int>(std::floor(t))); k <= std::min(kPathN, static_cast<int>(std::floor(t)) + 1); ++k) { const double w = q.w * std::max(0.0, 1.0 - std::fabs(t - k)); sa[k] += w * q.a, sw[k] += w; wtot += w; }
                }
                int have = 0;
                const double thr = 0.004 * wtot / (kPathN + 1);
                for (int i = 0; i <= kPathN; ++i) { path_t[i] = sw[i] > thr ? static_cast<float>(sa[i] / sw[i]) : std::nanf(""); have += sw[i] > thr; }
                if (have >= 8) {
                    for (int i = 0; i <= kPathN; ++i) if (std::isnan(path_t[i])) { int d = 1; while (d <= kPathN) { if (i - d >= 0 && !std::isnan(path_t[i - d])) { path_t[i] = path_t[i - d]; break; } if (i + d <= kPathN && !std::isnan(path_t[i + d])) { path_t[i] = path_t[i + d]; break; } ++d; } }
                    float sm2[kPathN + 1];
                    for (int i = 0; i <= kPathN; ++i) sm2[i] = 0.25f * path_t[std::max(0, i - 1)] + 0.5f * path_t[i] + 0.25f * path_t[std::min(kPathN, i + 1)];
                    for (int i = 0; i <= kPathN; ++i) path_t[i] = sm2[i];
                    tfollow = true;
                }
                if (tlog < 8) {
                    ++tlog;
                    // where the ribbon's middle and the visible line differ (m, at 5 heights of the visible line's extent), against the glow plane
                    char cmp[200] = "";
                    if (tfollow && follow) {
                        int o = 0;
                        for (int q = 0; q < 5; ++q) {
                            const double bb = tb0 + (tb1 - tb0) * q / 4.0, tt = std::min<double>(kPathN, std::max(0.0, (bb - b0) / (b1 - b0) * kPathN));
                            const int ii = std::min(kPathN - 1, static_cast<int>(tt));
                            const double ribbon = path_a[ii] + (path_a[ii + 1] - path_a[ii]) * (tt - ii);
                            o += std::snprintf(cmp + o, sizeof cmp - o, " %+.0f", path_t[q * kPathN / 4] - ribbon);
                        }
                    }
                    std::fprintf(stderr, "[skyo-lightning] glow path (field %llu): VISIBLE LINE %s from the bolt texture %016llx (%ux%u), %zu samples, height %.0f to %.0f m of the ribbon's %.0f to %.0f, %d of %d bins, centre offset %.0f to %.0f m; visible line minus ribbon middle at 5 heights (m):%s (SKYO_LIGHTNING_GLOW_FOLLOW=2 = the ribbon middle, 0 = straight)\n",
                                 static_cast<unsigned long long>(out.field), tfollow ? "used" : "NOT USED (too few bins)", static_cast<unsigned long long>(B.tex), tx.w, tx.h, sm.size(), tb0, tb1, b0, b1, have, kPathN + 1,
                                 tfollow ? *std::min_element(path_t, path_t + kPathN + 1) : 0.0f, tfollow ? *std::max_element(path_t, path_t + kPathN + 1) : 0.0f, cmp);
                }
            }
        } else if (tlog < 8) {
            ++tlog;
            std::fprintf(stderr, "[skyo-lightning] glow path (field %llu): visible line NOT FOUND (texture %016llx %s, %zu samples); the ribbon's middle is used (SKYO_LIGHTNING_GLOW_FOLLOW=2)\n", static_cast<unsigned long long>(out.field), static_cast<unsigned long long>(B.tex), tx.w ? "copy found" : "no copy", sm.size());
        }
        if (tfollow) ac = static_cast<float>(asum / wsum);
    }
    auto acf = [&](float b) -> float {   // the glow's horizontal centre at height b
        if (tfollow) {
            const float t = std::min(static_cast<float>(kPathN), std::max(0.0f, static_cast<float>((b - tb0) / (tb1 - tb0)) * kPathN));
            const int i = std::min(kPathN - 1, static_cast<int>(t));
            return path_t[i] + (path_t[i + 1] - path_t[i]) * (t - static_cast<float>(i));
        }
        if (!follow) return ac;
        const float t = std::min(static_cast<float>(kPathN), std::max(0.0f, static_cast<float>((b - b0) / (b1 - b0)) * kPathN));
        const int i = std::min(kPathN - 1, static_cast<int>(t));
        return path_a[i] + (path_a[i + 1] - path_a[i]) * (t - static_cast<float>(i));
    };
    auto at = [&](float a, float b, double *P) { for (int j = 0; j < 3; ++j) P[j] = c0[j] + rt[j] * a + up[j] * b; };
    const std::uint32_t rgb = 100u | 120u << 8 | 230u << 16;
    auto vx = [&](float a, float b, float al) {
        Vertex v{};
        double P[3];
        at(a, b, P);
        v.x = static_cast<float>(P[0]), v.y = static_cast<float>(P[1]), v.z = static_cast<float>(P[2]), v.fog = 1.0f;
        v.rgba = rgb | static_cast<std::uint32_t>(std::min(255.0f, std::max(0.0f, al * 128.0f) + 0.5f)) << 24;
        return v;
    };
    std::vector<Vertex> wv, sv;
    auto prof = [](float s) { const float q = std::max(0.0f, 1.0f - s * s); return q * q * q; };   // (1 - s^2)^3: smooth, zero at the rim
    auto ellipse = [&](std::vector<Vertex> &o, float ca, float cb, float ra, float rb, float amp) {
        static const float rr[5] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
        const int S = 32;
        for (int s = 0; s < S; ++s) {
            const float p0 = 6.2831853f * s / S, p1 = 6.2831853f * (s + 1) / S;
            for (int r = 0; r < 4; ++r) {
                const Vertex a0v = vx(ca + ra * rr[r] * std::cos(p0), cb + rb * rr[r] * std::sin(p0), amp * prof(rr[r])), a1v = vx(ca + ra * rr[r + 1] * std::cos(p0), cb + rb * rr[r + 1] * std::sin(p0), amp * prof(rr[r + 1]));
                const Vertex b0v = vx(ca + ra * rr[r] * std::cos(p1), cb + rb * rr[r] * std::sin(p1), amp * prof(rr[r])), b1v = vx(ca + ra * rr[r + 1] * std::cos(p1), cb + rb * rr[r + 1] * std::sin(p1), amp * prof(rr[r + 1]));
                if (r == 0) { o.push_back(a0v), o.push_back(a1v), o.push_back(b1v); }
                else { o.push_back(a0v), o.push_back(a1v), o.push_back(b1v), o.push_back(a0v), o.push_back(b1v), o.push_back(b0v); }
            }
        }
    };
    auto strip = [&](std::vector<Vertex> &o, float W, float amp, float bot, float top) {   // a vertical strip: soft across, soft at both ends
        static const float us[] = {0.0f, 0.03f, 0.06f, 0.15f, 0.3f, 0.5f, 0.7f, 0.82f, 0.9f, 0.96f, 1.0f};
        static const float ss[] = {-1.0f, -0.75f, -0.5f, -0.25f, 0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
        const int NU = 11, NS = 9;
        auto al = [&](int i, int j) { const float u = us[i]; return amp * prof(ss[j]) * lt_ss(0.0f, 0.06f, u) * (1.0f - lt_ss(0.82f, 1.0f, u)); };
        for (int i = 0; i + 1 < NU; ++i) for (int j = 0; j + 1 < NS; ++j) {
            const float bl = bot + (top - bot) * us[i], bh = bot + (top - bot) * us[i + 1];
            const float cl = acf(bl), ch = acf(bh);
            const Vertex p00 = vx(cl + W * ss[j], bl, al(i, j)), p01 = vx(cl + W * ss[j + 1], bl, al(i, j + 1)), p10 = vx(ch + W * ss[j], bh, al(i + 1, j)), p11 = vx(ch + W * ss[j + 1], bh, al(i + 1, j + 1));
            o.push_back(p00), o.push_back(p01), o.push_back(p11), o.push_back(p00), o.push_back(p11), o.push_back(p10);
        }
    };
    const float amp = amp0 * std::min(1.0f, I * 1.5f);
    if (B.vert) {
        const float bot = static_cast<float>(tfollow ? tb0 : b0), top = static_cast<float>(tfollow ? tb1 : b1);
        strip(wv, gw0, amp, bot, top);
        strip(wv, gw0 * 3.2f, amp * 0.28f, bot, top);
        ellipse(wv, acf(bot), bot, gw0 * 3.0f, gw0 * 1.2f, amp * 0.55f);   // a soft pool where it ends
    } else {
        const float ra = 0.5f * static_cast<float>(a1 - a0), rb = 0.5f * static_cast<float>(b1 - b0);
        ellipse(wv, ac, bc, ra * 0.85f, rb * 0.85f, amp * 0.75f);
        ellipse(wv, ac, bc, ra * 1.4f, rb * 1.6f, amp * 0.22f);
    }
    if (skyamp > 0.0f) {   // the sky and the clouds round the bolt: a disc facing the bolt's direction, alpha falling off with the angle (Gaussian, window to zero at 63 degrees)
        double sp[3];
        at(ac, B.vert ? static_cast<float>(b1 - 0.35 * (b1 - b0)) : bc, sp);
        double d[3] = {sp[0], sp[1], sp[2]};
        const double R = nrm(d);
        double t1[3], t2[3];
        crs(up, d, t1);
        if (R > 5.0 && nrm(t1) > 1e-6) {
            crs(d, t1, t2);
            static const float th[8] = {0.0f, 0.1f, 0.2f, 0.32f, 0.46f, 0.62f, 0.82f, 1.1f};
            auto sa = [&](int r) { const float g = std::exp(-(th[r] / 0.42f) * (th[r] / 0.42f)), e = std::exp(-(1.1f / 0.42f) * (1.1f / 0.42f)); return std::max(0.0f, (g - e) / (1.0f - e)); };
            const float asky = skyamp * std::min(1.0f, I * 1.5f);
            const int S = 36;
            auto sv1 = [&](int r, int s) {
                const float ph = 6.2831853f * s / S, tn = std::tan(th[r]);
                Vertex v{};
                for (int j = 0; j < 3; ++j) { const double P = R * (d[j] + tn * (std::cos(ph) * t1[j] + std::sin(ph) * t2[j])); (j == 0 ? v.x : j == 1 ? v.y : v.z) = static_cast<float>(P); }
                v.fog = 1.0f;
                v.rgba = rgb | static_cast<std::uint32_t>(std::min(255.0f, asky * sa(r) * 128.0f + 0.5f)) << 24;
                return v;
            };
            for (int s = 0; s < S; ++s) for (int r = 0; r < 7; ++r) {
                const Vertex a = sv1(r, s), b = sv1(r + 1, s), c = sv1(r + 1, s + 1), e = sv1(r, s + 1);
                if (r == 0) { sv.push_back(a), sv.push_back(b), sv.push_back(c); }
                else { sv.push_back(a), sv.push_back(b), sv.push_back(c), sv.push_back(a), sv.push_back(c), sv.push_back(e); }
            }
        }
    }
    auto emit = [&](std::vector<Vertex> &o, std::vector<Draw> &list, bool sky) {
        if (o.empty()) return;
        Draw d;
        d.key = B.key;
        d.key.tme = d.key.tfx = d.key.tcc = d.key.fge = d.key.ate = d.key.atst = d.key.aref = d.key.afail = 0;
        d.key.blend = 2, d.key.alpha_mode = 0, d.key.alpha_fix = 0, d.key.depth_write = 0, d.key.color_write = 1, d.key.wrap_u = d.key.wrap_v = 0, d.key.filter = 1, d.key.pad = 0, d.key.fogcol = 0, d.key.tex = 0;
        d.key.sky = sky ? 1 : 0;
        if (sky) d.key.depth_test = 0;
        d.first = static_cast<std::uint32_t>(out.verts.size()), d.count = static_cast<std::uint32_t>(o.size());
        out.verts.insert(out.verts.end(), o.begin(), o.end());
        list.push_back(d);
    };
    emit(wv, out.world, false);
    emit(sv, out.sky, true);
    static int logged = 0;
    if (logged < 8) { ++logged; std::fprintf(stderr, "[skyo-lightning] glow built (field %llu): %s, %zu bolt vertices, extent %.0f x %.0f m at %.0f m, glow %zu verts, sky %zu verts, intensity %.2f\n", static_cast<unsigned long long>(out.field), B.vert ? "vertical" : "horizontal", n, a1 - a0, b1 - b0, R0, wv.size(), sv.size(), static_cast<double>(I)); }
}

LiveBuild &live_build() { static thread_local LiveBuild lb; return lb; }
// B117 (docs\MOVIES.md, SKYO_MOVIE_WEAVE): a movie field is 100,000+ PATH1 points of one W x H2 half-picture (OP.PSS 720 x 240); the points carry the colours. They are put into the half-picture buffer of skyo::movie (an even
// field then the next odd one = one frame, uploaded by the renderer) and the mesh gets one quad with that texture in place of the points. Returns true when the field's points were taken (the caller then skips them); false = the
// layout is not the known one (point count, ranges): nothing is changed, the old path (the points are dropped) stays.
bool movie_weave(Mesh &out, const std::uint8_t *records, std::uint32_t count, std::uint32_t main_fbp) {
    static std::vector<std::uint32_t> sc(720u * 512u);
    static std::uint32_t last_sig = 0;
    static std::uint64_t rejects = 0;
    int minx = 1 << 30, maxx = -1, miny = 1 << 30, maxy = -1;
    std::uint32_t n = 0, bad = 0;
    for (std::uint32_t r = 0; r < count; ++r) {
        const std::uint8_t *rec = records + static_cast<std::size_t>(r) * SKYO_VR_REC_BYTES;
        std::uint32_t magic;
        std::memcpy(&magic, rec, 4);
        if (magic != 0x31504B53u || rec[6] || rec[4] != 1) continue;
        std::uint64_t attr, frame, xyoff;
        std::memcpy(&attr, rec + 8, 8), std::memcpy(&frame, rec + 8 + 8 * 7, 8), std::memcpy(&xyoff, rec + 8 + 8 * 9, 8);
        if ((attr & 7) != 0 || (attr & 0x10) || (frame & 0x1ff) != main_fbp) continue;
        std::uint32_t vx, vy, c;
        std::memcpy(&vx, rec + 128, 4), std::memcpy(&vy, rec + 132, 4), std::memcpy(&c, rec + 160, 4);
        const int xi = static_cast<int>((static_cast<std::int64_t>(vx) - static_cast<std::int64_t>(xyoff & 0xFFF0u)) >> 4);
        const int yi = static_cast<int>((static_cast<std::int64_t>(vy) - static_cast<std::int64_t>((xyoff >> 32) & 0xFFF0u)) >> 4);
        if (static_cast<unsigned>(xi) >= 720u || static_cast<unsigned>(yi) >= 512u) { ++bad; continue; }
        sc[static_cast<std::size_t>(yi) * 720 + xi] = c | 0xFF000000u;
        minx = std::min(minx, xi), maxx = std::max(maxx, xi), miny = std::min(miny, yi), maxy = std::max(maxy, yi);
        ++n;
    }
    const int w = maxx + 1, h2 = maxy - miny + 1;
    const int parity = miny == 0 ? 0 : (miny >= 128 ? 1 : -1);
    const bool ok = n >= 100000 && bad <= 16 && minx == 0 && w >= 320 && w <= 720 && h2 >= 112 && h2 <= 256 && parity >= 0 && n == static_cast<std::uint32_t>(w) * static_cast<std::uint32_t>(h2);
    const std::uint32_t sig = ok ? static_cast<std::uint32_t>(w | (h2 << 10)) : 0xFFFFFFFFu;
    if (sig != last_sig) {
        last_sig = sig;
        if (ok) std::fprintf(stderr, "[skyo-movie] field %llu: movie layout %d x %d (a field of %d rows, y from %d: %s rows at this field, %u points), woven into a %d x %d frame (SKYO_MOVIE_WEAVE %s, SKYO_MOVIE_CROP %d)\n", static_cast<unsigned long long>(out.field), w, 2 * h2, h2, miny,
                             parity ? "odd" : "even", n, w, 2 * h2, "ON", skyo::movie::crop());
        else if (rejects++ < 8) std::fprintf(stderr, "[skyo-movie] field %llu: a movie field in a layout that is not known (points %u, bad %u, x %d..%d, y %d..%d, %d x %d): the old path (black panel / GS picture)\n", static_cast<unsigned long long>(out.field), n, bad, minx, maxx, miny, maxy, w, h2);
    }
    if (!ok) { ++skyo::movie::st().rejected; return false; }
    skyo::movie::submit(sc.data() + static_cast<std::size_t>(miny) * 720, 720, w, h2, parity, out.field);
    out.movie = true;
    {
        skyo::movie::State &ms = skyo::movie::st();
        if (ms.frames >= ms.last_log_frames + 300) {
            ms.last_log_frames = ms.frames;
            std::fprintf(stderr, "[skyo-movie] field %llu: %llu fields seen, %llu frames woven, %llu fields without their even partner, %llu with a missed even field\n", static_cast<unsigned long long>(out.field), static_cast<unsigned long long>(ms.fields), static_cast<unsigned long long>(ms.frames),
                         static_cast<unsigned long long>(ms.odd_alone), static_cast<unsigned long long>(ms.unpaired));
        }
    }
    if (skyo::movie::have_frame()) {   // one quad over the whole panel (640 x 224 field px), the movie texture on it; decal, clamped, no depth
        PrimInfo p;
        p.k.tme = 1, p.k.tfx = 1, p.k.tcc = 1, p.k.wrap_u = p.k.wrap_v = 1, p.k.filter = 1, p.k.color_write = 1, p.k.tex = skyo::movie::kTexHash;
        p.tme = true, p.flat = true, p.type = 4, p.n = 6, p.tex = skyo::movie::kTexHash, p.rgba = 0x80808080u;
        const float u0 = (skyo::movie::crop() && w > 640) ? static_cast<float>(w - 640) * 0.5f / static_cast<float>(w) : 0.0f, u1 = 1.0f - u0;
        auto V = [&](float x, float y, float u, float v) { Vertex o; o.x = x, o.y = y, o.z = 0.0f, o.rgba = p.rgba, o.fog = 1.0f, o.u = u, o.v = v; return o; };
        const Vertex a = V(0, 0, u0, 0), b = V(640, 0, u1, 0), c = V(0, 224, u0, 1), d = V(640, 224, u1, 1);
        p.q[0] = a, p.q[1] = b, p.q[2] = c, p.q[3] = b, p.q[4] = d, p.q[5] = c;
        p.x0 = 0, p.y0 = 0, p.x1 = 640, p.y1 = 224;
        push_panel(out.panel, out, p, 255);
        ++out.st.hud_prims;
    }
    return true;
}

void build_mesh(const std::uint8_t *records, std::uint32_t count, const SkyoVrCamera *cam, float scale, Mesh &out) {
    const auto t0 = std::chrono::steady_clock::now();
    out.verts.clear();
    out.sky.clear();
    out.flare.clear(); out.stars.clear(); out.sun_valid = false;
    out.banner.clear();
    out.banner_wide.clear();
    out.popup.clear();
    out.wash_game.clear();
    out.land_game.clear(); out.land_at = 0;
    out.world.clear();
    out.st = MeshStats{};
    out.movie = false;
    out.st.recs = count;
    out.field = cam ? cam->field : 0;
    out.verts.reserve(static_cast<std::size_t>(count) * 3);

    float fx = kDefFx, fy = kDefFy, cx = kDefCx, cy = kDefCy, B = kDefB, A = kDefA;
    if (cam && cam->valid) {
        const float *p = cam->proj;
        if (p[0] > 1 && p[5] > 1 && p[14] > 0 && std::isfinite(p[0]) && std::isfinite(p[5]) && std::isfinite(p[8]) && std::isfinite(p[9]) && std::isfinite(p[10]) && std::isfinite(p[14]))
            fx = p[0], fy = p[5], cx = p[8], cy = p[9], B = p[10], A = p[14];
    } else {
        out.st.no_cam = 1;
    }
    out.own_fog_a = 1.0f, out.own_fog_b = 0.0f, out.own_fog_col = 0, out.own_fog_col_ok = false;
    if (skyo::opt::view_on() && skyo::opt::view_own_on() && !no_fog()) {   // B75: FOG = ON in the DISTANCE page: the game's own fog curve F = K * Z * (1 / near) * S / 255 with Z = B + A / w (the same numbers the game meshes' vertex fog is made from), for our own passes
        const float nr = g_fog_near.load(), ratio = nr > 0.0f ? 1.0f / nr : 1.0f, kk = g_fog_k.load() * ratio * fog_scale() / 255.0f;
        if (kk > 0.0f && A > 0.0f && std::isfinite(kk * A) && std::isfinite(kk * B)) out.own_fog_a = kk * B, out.own_fog_b = kk * A;
    }
    float tvx = 0, tvy = 0, tvz = 0;   // SKYO_VR_PULLBACK: the view translation of this field (game view axes), 0 when off
    if (pullback_on() && cam && cam->valid && std::isfinite(cam->view[12]) && std::isfinite(cam->view[13]) && std::isfinite(cam->view[14]) && std::fabs(cam->view[14]) < 20.0f) {
        tvx = cam->view[12], tvy = cam->view[13], tvz = cam->view[14];
        static bool logged = false;
        if (!logged && tvz != 0.0f) {
            logged = true;
            std::fprintf(stderr, "[skyo-vr] pull-back seen in the mesh of field %llu: view translation %.3f %.3f %.3f taken off the depth\n", static_cast<unsigned long long>(out.field), tvx, tvy, tvz);
        }
    }
    out.pullback = tvz;
    struct SeaPt { double x, y, z, u, v; std::uint32_t r; std::uint32_t vc; std::uint32_t f, zz; float w; bool fge; std::uint32_t tbp; std::uint64_t tex; std::uint8_t blend, tfx, tcc, wu, wv, flt; };
    std::vector<SeaPt> sea_pts;   // B13
    if (cam && cam->far_valid && cam->valid) {   // far land: the game camera of this field
        out.far_valid = true, out.far_scale = scale;
        for (int i = 0; i < 3; ++i) out.far_eye[i] = cam->far_eye[i];
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) out.far_m[r * 3 + k] = cam->view[r * 4 + k];
        std::memcpy(out.far_obj, cam->far_obj, sizeof out.far_obj), std::memcpy(out.far_wanted, cam->far_wanted, sizeof out.far_wanted), std::memcpy(out.far_resident, cam->far_resident, sizeof out.far_resident), std::memcpy(out.far_light, cam->far_light, sizeof out.far_light), std::memcpy(out.far_lt, cam->far_lt, sizeof out.far_lt);
        out.far_night = cam->far_night != 0;
        out.trail = skyo::trails::take(cam->cam_frame ? cam->cam_frame : cam->field + 1);   // B247
        out.far_step_ok = cam->far_step_ok != 0, out.far_step = cam->far_step, out.far_ppos[0] = cam->far_ppos[0], out.far_ppos[1] = cam->far_ppos[1];
    }
    out.water_light[0] = out.water_light[1] = out.water_light[2] = 1.0f;
    if (water_light_on() && out.far_valid) water_light_factor(out.far_light, out.field, out.water_light);

    {   // slice step 2: the steering of this field and the area the game drew around its (steered) forward axis
        out.fx = fx, out.fy = fy;
        float d = 450.0f, cw = 320.0f, ch = 240.0f;
        if (cam && cam->valid && cam->k[0] > 1.0f && std::isfinite(cam->k[0])) d = cam->k[0];
        out.focal = d;
        if (cam && cam->mode_valid) out.mode = cam->mode, out.mode_valid = true;
        if (cam && cam->flight_valid) out.fl_known = true, out.fl = cam->flight != 0;
        if (cam && cam->built_valid && !cam->built) out.nobuild = true;   // B85
        if (cam && std::isfinite(cam->eye_fwd_m)) out.eye_fwd_m = cam->eye_fwd_m * scale;
        if (cam && std::isfinite(cam->eye_up_m)) out.eye_up_m = cam->eye_up_m * scale;
        if (cam && std::isfinite(cam->seat_up_m)) out.seat_up_m = cam->seat_up_m * scale;
        if (cam && std::isfinite(cam->seat_fwd_m)) out.seat_fwd_m = cam->seat_fwd_m * scale;
        if (cam && cam->steer_valid) {
            out.steer_valid = true, out.steer_a = cam->steer_a, out.steer_b = cam->steer_b, out.clip_w = cam->clip_w, out.clip_h = cam->clip_h;
            out.t_write_ns = cam->t_write_ns;
            std::memcpy(out.view_pre, cam->view_pre, sizeof out.view_pre);
            cw = cam->clip_w, ch = cam->clip_h;
            R3 an = anchor_from_steered(cam->steer_a, cam->steer_b);
            if (cam->lock_on) {   // B25: the first-person view lock: the steered camera's frame -> the plane camera's frame -> the locked base frame
                R3 lk;
                std::memcpy(lk.m, cam->lock_R, sizeof lk.m);
                bool fin = true;
                for (int i = 0; i < 9; ++i) fin = fin && std::isfinite(lk.m[i]);
                if (fin) an = r3_mul(lk, an), out.lock_on = true, std::memcpy(out.lock_r, lk.m, sizeof out.lock_r);
            }
            std::memcpy(out.anchor, an.m, sizeof out.anchor);
        }
        out.tan_w = std::fmin(cw / d, 2048.0f / fx), out.tan_h = std::fmin(ch / d, 2048.0f / fy);
    }
    // slice step 3: the HUD panel. Flight (or unknown) field: the PATH3 prims after the last PATH1 prim of the main FRAME; other fields: every record, flat.
    const bool hud = hud_enabled();
    const bool flight = !(hud && cam && cam->flight_valid && !cam->flight);
    const LiveBuild lbq = live_build();   // B79: the live pause variant (a pause field built as a flight picture); the request is for this call only
    out.brief.reset();
    out.brief_fade = 0.0f;
    if (hud && !flight && !lbq.on) {   // B193: a mission briefing shown as a 3D scene (nothing with SKYO_VR_BRIEFING=0: no snapshot exists)
        auto bs = skyo::brief::find(out.field);
        if (bs && bs->look > 0) out.brief = std::move(bs);
    }
    live_build() = LiveBuild{};
    std::uint32_t live_hud_n = 0;
    std::uint32_t main_fbp = 0, first_idx = ~0u, last_p1 = 0, p1n = 0;
    bool have_p1 = false;
    std::size_t pz_flare_lead = 0;           // B152 (SKYO_PAUSE_SKIP_FLARE): flare prims at the front of that sequence (the pause rule compares from there)
    std::vector<std::uint64_t> pz_sig;       // B78: this field's 2D signature sequence (flight: the HUD; non-flight: the whole tail after the last PATH1 prim)
    std::vector<PauseRange> pz_rng;          // B78: the vertex range each tail prim took in `panel` (non-flight fields only)
    std::vector<PDesc> pz_desc;              // B84: the same sequence, decoded (SKYO_PAUSE_NOFIT_DIFF)
    const bool pz_dec = skyo::opt::pause_nofit_diff();
    if (hud) {
        out.hud = true, out.flight = flight, out.flight_known = cam && cam->flight_valid;
        std::uint32_t cnt[0x200] = {};
        for (std::uint32_t r = 0; r < count; ++r) {
            const std::uint8_t *rec = records + static_cast<std::size_t>(r) * SKYO_VR_REC_BYTES;
            std::uint32_t magic;
            std::memcpy(&magic, rec, 4);
            if (magic != 0x31504B53u || rec[6]) continue;
            if (first_idx == ~0u) first_idx = r;
            if (rec[4] == 1) last_p1 = r, have_p1 = true, ++p1n;
            std::uint64_t fr;
            std::memcpy(&fr, rec + 8 + 8 * 7, 8);
            ++cnt[fr & 0x1ff];
        }
        for (std::uint32_t i = 1; i < 0x200; ++i)
            if (cnt[i] > cnt[main_fbp]) main_fbp = i;
        if (cnt[0] > cnt[main_fbp]) main_fbp = 0;
    }
    const bool mv_on = hud && !flight && skyo::movie::on() && count >= 100000 && movie_weave(out, records, count, main_fbp);   // B117: the movie's points are taken here (woven); the loop below skips them
    const bool pause_try = hud && skyo::opt::pause_ours_on() && !lbq.on && !out.brief && (flight ? out.flight_known : (p1n >= 200 && have_p1));   // B78 (SKYO_PAUSE_OURS): flight fields keep their HUD's structure; a non-flight field with a frozen 3D scene is tested for the pause rule
    g_pend.clear(), g_logq.clear(), g_points_font = 0, g_letters_seen = false;   // HUD2: build state of the held-back prims
    if (hud && flight && mappiece_panel_on() && mappiece_scene_now()) {   // B135
        out.st.fullscreen_prims += 1;
        static std::uint64_t n = 0;
        if (n == 0 || (++n % 600) == 0) std::fprintf(stderr, "[skyo-vr] MAPPIECE_PANEL: field %llu: the map-piece scene is up: the 2D panel is one full-screen layer\n", static_cast<unsigned long long>(out.field));
        ++n;
    }
    std::FILE *pd = nullptr;
    {
        PrimDump &d = prim_dump();
        if (d.on && !d.done && out.field >= d.field) {
            d.done = true;
            pd = std::fopen(d.path.c_str(), "w");
            std::fprintf(stderr, "[skyo-vr] SKYO_VR_PRIM_DUMP: field %llu -> %s (%s)\n", static_cast<unsigned long long>(out.field), d.path.c_str(), pd ? "writing" : "CANNOT OPEN");
            if (pd) {
                std::fprintf(pd, "field %llu steer %d a %.6f b %.6f fx %.4f fy %.4f cx %.4f cy %.4f A %.4f B %.4f anchor", static_cast<unsigned long long>(out.field), out.steer_valid ? 1 : 0, out.steer_a, out.steer_b, fx, fy, cx, cy, A, B);
                for (int i = 0; i < 9; ++i) std::fprintf(pd, " %.7f", out.anchor[i]);
                std::fprintf(pd, "\n");
            }
        }
    }
    const FlareXf fxf{fx, fy, cx, cy, scale, 100.0f};   // B15
    std::FILE *fd = nullptr;   // B15 flare dump
    {
        FlareDump &d = flare_dump();
        if (d.on && hud && flight && out.field >= d.next) {
            d.next = d.every ? out.field - out.field % d.every + d.every : ~0ull;
            fd = std::fopen(d.path.c_str(), d.first ? "w" : "a");
            if (d.first) std::fprintf(stderr, "[skyo-vr] SKYO_VR_FLARE_DUMP: field %llu -> %s (%s), every %llu\n", static_cast<unsigned long long>(out.field), d.path.c_str(), fd ? "writing" : "CANNOT OPEN", static_cast<unsigned long long>(d.every));
            d.first = false;
            if (fd) std::fprintf(fd, "field %llu main_fbp %x first_idx %u last_p1 %u fx %.4f fy %.4f cx %.4f cy %.4f\n", static_cast<unsigned long long>(out.field), main_fbp, first_idx, last_p1, fx, fy, cx, cy);
        }
    }
    const bool own_on = smooth_own_wanted() && smooth::own_enabled();
    // SKYO_VR_SMOOTH_OUTSIDE: in an outside view with the aircraft's pose known, see-through prims close to the aircraft get class 2 (follow its pose) or 3 (shadow: its horizontal move)
    const bool outside_cls = own_on && smooth::available() && smooth::outside_active() && cam && cam->own_valid && cam->far_valid && cam->valid && cam->mode_valid && cam->mode != 2 && cam->mode <= 3;
    // SKYO_VR_OWN_FX: first person, the aircraft's pose and the far data of this field are known (the same data the outside views use)
    const bool fp_cls = own_on && smooth::available() && own_fx_fp() && cam && cam->own_valid && cam->far_valid && cam->valid && cam->mode_valid && cam->mode == 2 && flight;
    OwnAudit &audit = own_audit();
    const bool aud = audit.on && own_on && cam && cam->own_valid && cam->far_valid && cam->valid && cam->mode_valid && cam->mode == 2 && flight;
    double ow_rel[3] = {0, 0, 0};
    if (outside_cls || fp_cls || aud) for (int i = 0; i < 3; ++i) ow_rel[i] = cam->own_pos[i] - cam->far_eye[i];
    std::uint64_t own_h = 1469598103934665603ull;   // SKYO_VR_OWN_LOG: a hash of which prims (by their number among the drawn ones) were tagged own
    const bool sea2_drop = sea2_requested() && g_sea2_active.load() && out.far_valid;   // docs\NEW_SEA.md: the game's sea prims are dropped (our own sea is drawn instead)
    out.sea2_dropped_on = sea2_drop;
    std::uint32_t sea2_dropped = 0, sea2_washcell = 0;
    LtBoltAcc ltb;   // B59: the lightning bolt sheet of this field (glow, cut at the ground)
    {
        static const bool lt_glow = [] { const char *e = std::getenv("SKYO_LIGHTNING_GLOW"); return !(e && e[0] == '0'); }(), lt_cut = [] { const char *e = std::getenv("SKYO_LIGHTNING_CUT"); return !(e && e[0] == '0'); }();
        ltb.glow = lt_glow && out.far_valid && out.far_lt[0] > 0.0f;
        ltb.cut = lt_cut && out.far_valid && out.far_lt[8] > 0.5f, ltb.cut_y = out.far_lt[9];
    }
    std::uint32_t rain_n_field = 0;   // SKYO_VR_RAIN_LOG: rain ribbons of this field
    // B63 (docs\UFO_LOOK.md): the own UFO's hull passes (TBP 0x2710 and the TBP 0x1A40 pass, own tag) are held back here and rebuilt after the loop; any doubt = they go back into the world list as the game sent them
    out.ufo.valid = false, out.ufo.hull_left_out = false;
    const bool ufo_try = ufo::look() > 0 && own_on && cam && cam->ufo_valid && (cam->aircraft == 9 || cam->aircraft == 10) && flight && cam->mode_valid;
    const bool ufo_fp = ufo_try && cam->mode == 2;   // first person: the hull (and the underneath) of the game are left out, nothing replaces them
    struct UfoHold { Vertex v[3]; DrawKey key; std::uint8_t own; };
    std::vector<UfoHold> ufo_hold, ufo_x;   // ufo_x (B66): the silver's untextured own prims (120 window triangles + 11 aliens), left out while the Sports Model's own saucer is drawn
    std::vector<ufo::Tri3> ufo_p2, ufo_p1;
    std::vector<std::uint8_t> ufo_is2;
    std::uint64_t ufo_cloud = 0;
    std::uint32_t ufo_fp_dropped = 0;
    const int ufo_diag_mode = (ufo_try && std::getenv("SKYO_UFO_DIAG")) ? std::atoi(std::getenv("SKYO_UFO_DIAG")) : 0;
    const bool ufo_diag = ufo_diag_mode > 0;
    std::map<std::uint64_t, int> ufo_diag_n;
    const bool land_on = land_own_requested();   // SKYO_VR_LAND_OWN: the runtime's land tag (record byte 124 bit 1) routes the game's land prims into out.land_game
    bool land_open = false, world_after_land = false;
    std::uint32_t obj1a40 = 0;   // SKYO_VR_FAROBJ_DIAG: textured triangles of the shared object texture slot (TBP 0x1A40)
    for (std::uint32_t r = 0; r < count; ++r) {
        const std::uint8_t *rec = records + static_cast<std::size_t>(r) * SKYO_VR_REC_BYTES;
        std::uint32_t magic;
        std::memcpy(&magic, rec, 4);
        if (magic != 0x31504B53u) continue;
        const int path = rec[4], need = rec[5];
        if (rec[6]) { ++out.st.feedback; continue; }
        const bool land_tag = land_on && (rec[124] & 2u) != 0;
        out.st.land_recs += land_tag ? 1u : 0u;
        std::uint64_t regs[13];
        std::memcpy(regs, rec + 8, sizeof regs);
        const std::uint64_t attr = regs[0], tex0 = regs[2], clamp = regs[3], tex1 = regs[4], alpha = regs[5], test = regs[6], frame = regs[7], zbuf = regs[8], fogcol = regs[12];
        std::uint64_t tex = 0;
        std::memcpy(&tex, rec + 112, 8);
        const unsigned type = attr & 7;
        if (mv_on && path == 1 && type == 0 && !(attr & 0x10)) { ++out.st.hud_points; continue; }   // B117: a movie point, already in the woven frame
        if (!out.has_bg && path != 1 && type == 6 && !(attr & 0x50) && need >= 2) {   // the field's first full-screen opaque sprite = the game's clear colour (the sky)
            const RecVert c = read_vert(rec, 1);
            const std::uint32_t x0 = read_vert(rec, 0).x, x1 = c.x;
            if (c.z <= 0x100 && (x1 > x0 ? x1 - x0 : x0 - x1) >= 600u * 16u) out.has_bg = true, out.bg_rgba = c.rgba;
        }
        if (hud && flight && path == 3 && type == 0 && !(attr & 0x10) && star_mode() != 2) {   // B97 (SKYO_VR_STARS): the game's night stars, wherever they sit in the record list (plane 1 draws prims after them)
            std::uint64_t fr;
            std::memcpy(&fr, rec + 8 + 8 * 7, 8);
            if ((fr & 0x1ff) == main_fbp) {
                if (is_star_prim(rec)) {
                    if (star_mode() == 1 && true) add_star_prim(out, rec, fxf);
                    else ++out.st.star_prims;   // mode 0: counted, not drawn
                    continue;
                }
                ++out.st.star_other_points;
            }
        }
        if (hud && (!flight || path != 1)) {
            std::uint64_t fr;
            std::memcpy(&fr, rec + 8 + 8 * 7, 8);
            if ((fr & 0x1ff) != main_fbp) {
                ++out.st.hud_other_fb;
                if (!flight) continue;
            } else if (!flight) {   // menu / hangar / briefing / pause: the whole picture flat, no 3D
                if (out.brief) {   // B193: the panel keeps the 2D only: not the scene (PATH1), not the full-screen sprites (the 4 leading prims and the fade)
                    if (path == 1) continue;
                    std::uint64_t pa;
                    std::memcpy(&pa, rec + 8, sizeof pa);
                    if ((pa & 7) == 6 && need >= 2) {
                        const RecVert a = read_vert(rec, 0), b = read_vert(rec, 1);
                        if (std::abs(static_cast<long>(b.x) - static_cast<long>(a.x)) >= 600 * 16 && std::abs(static_cast<long>(b.y) - static_cast<long>(a.y)) >= 200 * 16) {
                            {   // B201: the game's fade: any blend that takes the picture below toward black (ALPHA (A-B)*C+D with D = the frame)
                                std::uint64_t al;
                                std::memcpy(&al, rec + 8 + 8 * 5, 8);
                                const unsigned ab = static_cast<unsigned>(al & 0xCF);   // A, B, D (C left out)
                                const float cs = static_cast<float>(((b.rgba & 0xFFu) + ((b.rgba >> 8) & 0xFFu) + ((b.rgba >> 16) & 0xFFu)) / 3u) / 255.0f;
                                const float c = ((al >> 4) & 3) == 2 ? static_cast<float>((al >> 32) & 0xFFu) / 128.0f : static_cast<float>(b.rgba >> 24) / 128.0f;
                                float f = 0.0f;
                                if ((pa & 0x40) && !(pa & 0x10)) {
                                    if (ab == 0x44 && cs < 0.02f) f = c;          // (Cs - Cd) * C + Cd, black
                                    else if (ab == 0x42) f = c * cs;              // Cd - Cs * C
                                    else if (ab == 0x46) f = c;                   // Cd - Cd * C
                                }
                                out.brief_fade = std::max(out.brief_fade, std::min(1.0f, f));
                                static std::set<std::uint64_t> seen;
                                if (seen.size() < 12 && seen.insert((static_cast<std::uint64_t>(pa & 0x7FF) << 40) | (static_cast<std::uint64_t>(al & 0xFF) << 32) | (b.rgba & 0xFFFFFFu)).second)
                                    std::fprintf(stderr, "[skyo-brief] full-screen sprite: field %llu prim %llx alpha %llx rgba %08x -> fade %.2f\n", static_cast<unsigned long long>(out.field), static_cast<unsigned long long>(pa), static_cast<unsigned long long>(al), b.rgba, static_cast<double>(f));
                            }
                            continue;
                        }
                    }
                }
                const std::uint32_t pv0 = static_cast<std::uint32_t>(out.verts.size());
                add_panel_prim(out, rec, true);
                if (pause_try && have_p1 && r > last_p1) {   // B78: a 2D record of the tail: its signature and the vertices it took
                    PauseRange pr{r, pv0, static_cast<std::uint32_t>(out.verts.size()), pause_sig(rec), false};
                    std::uint8_t da = 0;
                    if (pause_dim_prim(rec, &da)) pr.dim = true, out.pause_dim_a = da;
                    if (pz_flare_lead == pz_sig.size() && skyo::opt::pause_skip_flare() && is_flare_prim(rec)) ++pz_flare_lead;
                    pz_rng.push_back(pr), pz_sig.push_back(pr.sig);
                    if (pz_dec) pz_desc.push_back(pause_desc(rec));
                }
                continue;
            } else if (r != first_idx && (!have_p1 || r > last_p1) && !(lbq.on && lbq.hud_cut >= 0 && live_hud_n++ >= static_cast<std::uint32_t>(lbq.hud_cut))) {   // (B79: a live pause build keeps only the flight HUD's part of the 2D tail)
                if (pause_try && have_p1 && pz_flare_lead == pz_sig.size() && skyo::opt::pause_skip_flare() && is_flare_prim(rec)) ++pz_flare_lead;
                if (pause_try && have_p1) pz_sig.push_back(pause_sig(rec));   // B78: the flight HUD's structure, for the pause rule
                if (pause_try && have_p1 && pz_dec) pz_desc.push_back(pause_desc(rec));
                const bool fl = flare_world() && is_flare_prim(rec);
                if (fd) dump_post_prim(fd, rec, r, fl);
                if (fl) add_panel_prim(out, rec, false, &fxf);
                else add_panel_prim(out, rec, false);
            }
        }
        if (rain_diag_field() && out.field >= rain_diag_field()) {   // PF3 diagnostic (SKYO_VR_RAIN_DIAG=<field>): every prim of the first mesh at or after the field that is not a PATH1 triangle
            static bool done_hdr = false; static std::uint64_t fld = 0; static int lines = 0;
            if (!done_hdr) { done_hdr = true; fld = out.field; }
            if (out.field == fld && (path != 1 || (type != 3 && type != 4 && type != 5)) && lines < 3000) {
                ++lines;
                std::fprintf(stderr, "[skyo-raindiag] field %llu r %u path %d type %u need %d attr %llx tme %d fst %d tbp %x abe %d alpha %llx test %llx fb %llx", static_cast<unsigned long long>(out.field), r, path, type, need, static_cast<unsigned long long>(attr), int((attr >> 4) & 1), int((attr >> 8) & 1), static_cast<unsigned>(tex0 & 0x3FFF), int((attr >> 6) & 1), static_cast<unsigned long long>(alpha), static_cast<unsigned long long>(test), static_cast<unsigned long long>(frame));
                for (int i = 0; i < std::min(need, 3); ++i) { const RecVert c = read_vert(rec, i); std::fprintf(stderr, " | %.2f %.2f z %06x q %.6g rgba %08x", c.x / 16.0, c.y / 16.0, c.z, static_cast<double>(c.q), c.rgba); }
                std::fprintf(stderr, "\n");
            }
        }
        if (path != 1) { ++out.st.not_path1; continue; }
        const bool rain_line = rain_on() && type == 1 && need >= 2 && !(attr & 0x10);   // PF3: an untextured line
        if (!rain_line && type != 3 && type != 4 && type != 5) { ++out.st.not_triangle; continue; }   // sprites, lines, points: not in step 1
        if (need < 3 && !rain_line) continue;
        if (attr & 0x100) { ++out.st.fst; continue; }   // FST (UV, no perspective): 2D / HUD style prims
        RecVert v[3] = {read_vert(rec, 0), read_vert(rec, 1), read_vert(rec, rain_line ? 1 : 2)};
        const bool tme = (attr & 0x10) != 0;
        if (tme && (tex0 & 0x3FFF) == 0x1A40) ++obj1a40;
        if (pd) {
            std::fprintf(pd, "p %u tme %d tbp %llx", r, tme ? 1 : 0, static_cast<unsigned long long>(tex0 & 0x3FFF));
            for (int i = 0; i < 3; ++i) {
                const float w = (tme && v[i].q > 0.0f) ? 1.0f / v[i].q : A / std::max(static_cast<float>(v[i].z) - B, 1.0f);
                const float sx = static_cast<float>(v[i].x) / 16.0f - cx, sy = static_cast<float>(v[i].y) / 16.0f - cy;
                std::fprintf(pd, " | %u %u %06x %.6g rgba %08x X %.5f Y %.5f w %.5f", v[i].x, v[i].y, v[i].z, v[i].q, v[i].rgba, sx * w / fx, sy * w / fy, w);
            }
            std::fprintf(pd, "\n");
        }
        const int nsat = (v[0].z >= 0xFFFF00u) + (v[1].z >= 0xFFFF00u) + (v[2].z >= 0xFFFF00u);
        if (near_keep() ? (!tme && nsat == 3) : nsat > 0) { ++out.st.flat; ++out.st.flat_sat; continue; }
        if (tme && (tex0 & 0x3FFF) == (farsea_fix() ? 0x3480 : 3480) && tex) g_sea_hash.store(tex), g_sea_vc.store(v[2].rgba & 0xFFFFFFu), g_sea_tex0.store(tex0);   // B13: TBP is hex (0x3480; the old test compared with decimal 3480 and never matched)   // the game's sea surface (docs\FAR_LAND.md)
        const bool zsame = v[0].z == v[1].z && v[1].z == v[2].z, qsame = v[0].q == v[1].q && v[1].q == v[2].q;
        bool moon_hit = false;   // B130: the moon fan: type 5 (fan), untextured, with three equal non-black vertex colours of alpha < 0x80 (the moon is 5fdeffff, alpha 0x5f; the land fans seen have alpha 0x80; its TEST is ZTE 1 ZTST GEQUAL, no ABE), all three at world depth 300..4000 m with nearly the same Z (a disc facing the camera), a real area, main framebuffer
        if (type == 5 && !tme && !rain_line && nsat == 0 && v[0].rgba == v[1].rgba && v[1].rgba == v[2].rgba && (v[0].rgba >> 24) < 0x80u && (v[0].rgba & 0xFFFFFFu) != 0) {
            const float w0 = A / std::max(static_cast<float>(v[0].z) - B, 1.0f), w1 = A / std::max(static_cast<float>(v[1].z) - B, 1.0f), w2 = A / std::max(static_cast<float>(v[2].z) - B, 1.0f);
            const std::uint32_t zmn = std::min({v[0].z, v[1].z, v[2].z}), zmx = std::max({v[0].z, v[1].z, v[2].z});
            const long long ar2 = (static_cast<long long>(v[1].x) - v[0].x) * (static_cast<long long>(v[2].y) - v[0].y) - (static_cast<long long>(v[2].x) - v[0].x) * (static_cast<long long>(v[1].y) - v[0].y);
            if (std::min({w0, w1, w2}) > 300.0f && std::max({w0, w1, w2}) < 4000.0f && (zmx - zmn <= 0x10 || (zmx - zmn <= moon_ztol() && v[0].rgba == 0x5fdeffffu)) && ar2 != 0) {
                std::uint64_t fr8; std::memcpy(&fr8, rec + 8 + 8 * 7, 8);
                if ((fr8 & 0x1ff) == main_fbp) {
                    moon_hit = true;
                    static std::atomic<std::uint64_t> nm{0}; static std::set<std::uint64_t> seen_t; static std::uint64_t last_field = 0, last_logged = 0;
                    ++out.st.moon_tris;
                    if (out.field != last_field) {   // one line per stage-sized gap (600 fields without a moon) and per distinct TEST / ZBUF: the moon's depth state and its place in the record list
                        const bool gap = out.field > last_logged + 600 || last_logged == 0;   /* last_logged = the last field that had a moon */
                        const std::uint64_t key = test * 1000003ull ^ zbuf * 7919ull;
                        const bool dist = seen_t.size() < 8 && seen_t.insert(key).second;
                        const std::uint64_t prev = last_logged; last_logged = out.field; (void)prev;
                        if ((gap || dist) && nm.load() < 40) {
                            ++nm;
                            std::fprintf(stderr, "[skyo-moon] field %llu: moon fan triangle at record %u of %u: TEST %llx (ZTE %d ZTST %d ATE %d) ZBUF %llx (ZMSK %d) FRAME %llx ALPHA %llx, Z %06x w %.0f m, rgba %08x, world draws before it %zu, verts so far %zu, land_at %u | %s\n", static_cast<unsigned long long>(out.field), r, count, static_cast<unsigned long long>(test), int((test >> 16) & 1), int((test >> 17) & 3), int(test & 1), static_cast<unsigned long long>(zbuf), int((zbuf >> 32) & 1), static_cast<unsigned long long>(frame), static_cast<unsigned long long>(alpha), v[0].z, w0, v[0].rgba, out.world.size(), out.verts.size(), out.land_at, moon_sky() ? "drawn as SKY (SKYO_MOON_SKY=1)" : "SKYO_MOON_SKY=0: 0.3.1 routing");
                        }
                        last_field = out.field;
                    }
                }
            }
        }
        const bool sky_eq = sky_equalq() && tme && !rain_line && zsame && qsame && v[0].z == 0x140u && v[0].q > 0.0f && std::isfinite(v[0].q)
                            && ((static_cast<long long>(v[1].x) - v[0].x) * (static_cast<long long>(v[2].y) - v[0].y) - (static_cast<long long>(v[2].x) - v[0].x) * (static_cast<long long>(v[1].y) - v[0].y)) != 0;   // B125: sky-layer constant Z, a real triangle
        if (sky_eq) {
            if (flatdiag()) { static int n = 0; if (n < 40) { ++n; std::fprintf(stderr, "[skyo-flatdiag] sky equal-Q tri: tbp %llx z %06x q %.6g rgba %08x xy %u,%u %u,%u %u,%u\n", static_cast<unsigned long long>(tex0 & 0x3FFF), v[0].z, v[0].q, v[0].rgba, v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y); } }
            static std::atomic<std::uint64_t> ne{0}; if (++ne == 1) std::fprintf(stderr, "[skyo-sky] sky equal-Q triangle kept (moon fix) (SKYO_SKY_EQUALQ=1; first: tbp %llx q %.6g)\n", static_cast<unsigned long long>(tex0 & 0x3FFF), v[0].q);
        }
        if (zsame && qsame && !rain_line && !sky_eq && !(moon_hit && moon_sky())) {
            if (flatdiag()) {   // (B126: untextured too) one line per distinct (tbp, z, q-bucket), first 200
                static std::set<std::uint64_t> seen;
                const std::uint64_t key = (tex0 & 0x3FFF) | (static_cast<std::uint64_t>(v[0].z) << 16) | (static_cast<std::uint64_t>(tme) << 40) | (static_cast<std::uint64_t>(static_cast<std::uint32_t>(std::min(1.0e6f, std::fabs(v[0].q) * 1.0e6f))) << 41);
                if (seen.size() < 200 && seen.insert(key).second) std::fprintf(stderr, "[skyo-flatdiag] tme %d tbp %llx z %06x q %.6g rgba %08x xy %u,%u %u,%u %u,%u\n", tme ? 1 : 0, static_cast<unsigned long long>(tex0 & 0x3FFF), v[0].z, v[0].q, v[0].rgba, v[0].x, v[0].y, v[1].x, v[1].y, v[2].x, v[2].y);
            }
            const long long area2 = (static_cast<long long>(v[1].x) - v[0].x) * (static_cast<long long>(v[2].y) - v[0].y) - (static_cast<long long>(v[2].x) - v[0].x) * (static_cast<long long>(v[1].y) - v[0].y);   // doubled area in 1/16 px^2: 0 = a point / line (what the rule is for)
            const bool q_ok = v[0].q > 0.0f && std::isfinite(v[0].q);
            const float zq = q_ok ? A * v[0].q + B : 0.0f;   // PF1 (SKYO_VR_FLAT_KEEP_3D, default 0): the depth that belongs to this Q. A billboard facing the camera (birds, marker glow) has it; HUD prims with Q = 1 do not
            const bool world3d = flat_keep_3d() && q_ok && tme && area2 != 0 && 1.0f / v[0].q > 2.0f && std::fabs(static_cast<float>(v[0].z) - zq) <= std::max(4.0f, 0.02f * zq);
            if (world3d) { static std::set<unsigned> seen; const unsigned tb = static_cast<unsigned>(tex0 & 0x3FFF); if (seen.size() < 100 && seen.insert(tb).second) std::fprintf(stderr, "[skyo-flat3d] field %llu tbp %x z %06x expected %.0f w %.1f m ALPHA %llx abe %d rgba %08x\n", static_cast<unsigned long long>(out.field), tb, v[0].z, zq, 1.0f / v[0].q, static_cast<unsigned long long>(alpha), int((attr >> 6) & 1), v[0].rgba); }
            bool untex_keep = false;   // B126 (SKYO_FLAT_KEEP_UNTEX): untextured, not a rain line, a real area, no saturated Z, in the main framebuffer, and a real world depth (w > 20 m; the HUD's untextured prims sit at Z of a few metres)
            if (flat_keep_untex() && !tme && !rain_line && area2 != 0 && nsat == 0 && A / std::max(static_cast<float>(v[0].z) - B, 1.0f) > 20.0f) {
                std::uint64_t fr7; std::memcpy(&fr7, rec + 8 + 8 * 7, 8);
                if ((fr7 & 0x1ff) == main_fbp) untex_keep = true;
            }
            if (untex_keep) { static std::atomic<std::uint64_t> nu{0}; const std::uint64_t c = ++nu; if (c == 1 || c % 20000 == 0) std::fprintf(stderr, "[skyo-flatkeep] SKYO_FLAT_KEEP_UNTEX on: %llu equal-Z untextured world triangles kept so far (moon fan), last: z %06x w %.0f m field %llu\n", static_cast<unsigned long long>(c), v[0].z, A / std::max(static_cast<float>(v[0].z) - B, 1.0f), static_cast<unsigned long long>(out.field)); }
            if (!world3d && !untex_keep && !(flat_keep() && tme && v[0].q > 0.0f && std::isfinite(v[0].q) && area2 != 0 && (tex0 & 0x3FFF) == 0x1A40 && 1.0f / v[0].q > 20.0f))   /* only the marker texture (TBP 0x1A40) with w > 20 m: HUD atlas prims have Q = 1 (w = 1); the other flat textured prims with an area (TBP 0x2D23, small puffs at w ~ 28 m) stay dropped as before */ { ++out.st.flat; ++out.st.flat_other; continue; }
            ++out.st.flat_kept;
            { static std::atomic<std::uint64_t> n{0}; const std::uint64_t c = ++n; if (c == 1 || c % 2000 == 0) std::fprintf(stderr, "[skyo-flatkeep] SKYO_VR_FLAT_KEEP on: %llu equal-Z/Q marker-texture triangles kept so far (stock rule dropped them), last: z %06x w %.0f m\n", static_cast<unsigned long long>(c), v[0].z, 1.0f / v[0].q); }
        }
        // sky / cloud layer (docs\UNPROJECT_TEST.md k5): textured, one constant Z, Q varies. Position by Q, drawn at infinity.
        bool sky = (tme && zsame && (!qsame || sky_eq)) || (moon_hit && moon_sky());   // B130: the moon is sky
        if (sky && !sky_eq && !moon_hit && flat_keep_3d() && v[0].q > 0.0f && std::isfinite(v[0].q)) {   // PF1: a billboard whose three Q differ only by rounding is not the sky layer (its Z belongs to its Q)
            const float qmx = std::max({v[0].q, v[1].q, v[2].q}), qmn = std::min({v[0].q, v[1].q, v[2].q}), zq = A * qmx + B;
            if (qmx - qmn <= 1.0e-4f * qmx && 1.0f / qmx > 2.0f && std::fabs(static_cast<float>(v[0].z) - zq) <= std::max(4.0f, 0.02f * zq)) sky = false;
        }
        bool magenta = false;
        if (sky && !moon_hit && (sky_debug() || sky_band())) {
            const float farm = skyo_far_m() > 0.0f ? skyo_far_m() : 2000.0f;
            float wmn = 1e30f, wmx = 0.0f;
            for (int i = 0; i < 3; ++i) { const float w = v[i].q > 0.0f && std::isfinite(v[i].q) ? 1.0f / v[i].q : 1e30f; wmn = std::min(wmn, w); wmx = std::max(wmx, w); }
            const bool lowfar = wmx < 0.99f * farm, inband = v[0].z == 320 || wmn >= 0.99f * farm;   // Z == 320: the measured constant Z of the sky / cloud layer (docs\UNPROJECT_TEST.md k5); the first try with a w band 1200..2200 moved 80% of the clouds to the world
            ++g_sky_all; if (lowfar) ++g_sky_lowfar; if (inband) ++g_sky_inband; if (v[0].z == 320) ++g_sky_z320;
            if (sky_band() && !inband) sky = false, ++g_sky_moved;
            else ++g_sky_kept;
            if (sky_debug() && !sky && lowfar) magenta = true, ++g_sky_magenta;
            else if (sky_debug() && sky && lowfar) sky = false, magenta = true, ++g_sky_magenta;
        }

        DrawKey k;
        k.tme = tme;
        k.tfx = static_cast<std::uint8_t>((tex0 >> 35) & 3);
        k.tcc = static_cast<std::uint8_t>((tex0 >> 34) & 1);
        k.fge = (attr & 0x20) != 0;
        k.fogcol = static_cast<std::uint32_t>(fogcol & 0xFFFFFF);
        if (k.fge && !sky && !out.own_fog_col_ok) out.own_fog_col = k.fogcol, out.own_fog_col_ok = true;   // B75
        k.tex = tme ? tex : 0;
        k.sky = sky;
        if (magenta) { k.tme = 0; k.tex = 0; k.fge = 0; k.tfx = 0; k.tcc = 0; k.wrap_u = k.wrap_v = 0; }
        // alpha test
        k.ate = static_cast<std::uint8_t>(test & 1);
        k.atst = static_cast<std::uint8_t>((test >> 1) & 7);
        k.aref = static_cast<std::uint8_t>((test >> 4) & 0xFF);
        k.afail = static_cast<std::uint8_t>((test >> 12) & 3);
        // depth
        const bool zte = (test >> 16) & 1;
        const unsigned ztst = static_cast<unsigned>((test >> 17) & 3);
        const bool zmsk = (zbuf >> 32) & 1;
        k.depth_test = zte && ztst >= 2;
        k.depth_write = zte && !zmsk;
        if (zte && ztst == 0) { ++out.st.never; continue; }
        if (!zte) once(0x300, "ZTE=0 (no depth test) on a 3D prim: drawn with ALWAYS and no depth write");
        if (((frame >> 32) & 0xFFFFFFu) == 0xFFFFFFu) k.color_write = 0;
        if (k.ate) {
            if (k.atst == 1) k.ate = 0;   // ALWAYS
            else if (k.atst == 0) {       // NEVER: every pixel fails, AFAIL says what is still written
                if (k.afail == 0) { ++out.st.never; continue; }
                if (k.afail == 2) k.color_write = 0;     // ZB_ONLY
                else k.depth_write = 0;                  // FB_ONLY / RGB_ONLY
                k.ate = 0;
            } else if (k.afail != 0) {
                once(0x400 | k.afail, "alpha test AFAIL=%u with ATST=%u treated as KEEP (failing pixels discarded)", k.afail, k.atst);
            }
        }
        if ((test >> 14) & 1) once(0x500, "destination alpha test (DATE) ignored");
        if (attr & 0x40) blend_mode(alpha, k);   // ABE
        if (tme) {
            const unsigned wms = clamp & 3, wmt = (clamp >> 2) & 3;
            k.wrap_u = wms == 1 || wms == 2, k.wrap_v = wmt == 1 || wmt == 2;
            if (wms >= 2 || wmt >= 2) once(0x600 | wms << 2 | wmt, "CLAMP region mode WMS=%u WMT=%u (region clamp = edge clamp, region repeat = repeat)", wms, wmt);
            k.filter = static_cast<std::uint8_t>((tex1 >> 5) & 1);
        }

        if (magenta) { k.ate = 0; k.blend = 0; k.alpha_mode = 0; k.depth_test = 1; k.depth_write = 1; k.color_write = 1; }
        // fog (SKYO_VR_FOG_FIX): is F = min(255, floor(K * Z)) for all three vertices (K * Z within 2, as measured: F - K*Z in -1..0)? Then recompute it for the stock near.
        bool fog_re = false;
        float fog_ratio = 1.0f;
        float fogK = 0.03f;
        const bool fmodel = skyo::opt::fog_model_on();   // B76: SKYO_FOG_MODEL=1: a prim whose F is the game's K * Z takes the fog function (marker o.fog = -1); the shader works it out from the distance
        if ((fog_fix() || no_fog() || fog_edge() || fmodel) && !sky && k.fge) {
            fogK = g_fog_k.load();
            const float nr = g_fog_near.load();
            fog_ratio = nr > 0.0f ? 1.0f / nr : 1.0f;
            fog_re = true;
            for (int i = 0; i < 3; ++i) {
                const float e = std::min(255.0f, fogK * static_cast<float>(v[i].z));
                if (std::fabs(static_cast<float>(v[i].f & 0xFF) - e) > 2.0f) { fog_re = false; break; }
            }
            if (!fog_re && tme && fog_water() && land_water_tex(tex0)) {
                fog_re = true;
                ++out.st.fog_water;
                static std::atomic<int> nw{0};
                const int c = nw.fetch_add(1);
                if (c == 0) std::fprintf(stderr, "[skyo-vr] FOG_WATER ON: land-water triangles whose fog byte is not K*Z get the land's fog rules (SKYO_VR_FOG_WATER=0 = as before)\n");
                if (c < 6) std::fprintf(stderr, "[skyo-vr] FOG_WATER field %llu tbp %x: F %u %u %u, K*Z %.0f %.0f %.0f (K=%.5f, Z %u %u %u)\n", static_cast<unsigned long long>(out.field), static_cast<unsigned>(tex0 & 0x3FFF),
                                        v[0].f & 0xFFu, v[1].f & 0xFFu, v[2].f & 0xFFu, fogK * v[0].z, fogK * v[1].z, fogK * v[2].z, fogK, static_cast<unsigned>(v[0].z), static_cast<unsigned>(v[1].z), static_cast<unsigned>(v[2].z));
            }
            if (fog_re) ++out.st.fog_recomp; else ++out.st.fog_skip;
        }

        // vertices
        Vertex out_v[6];
        bool bad = false;
        const bool edge = fog_re && fog_edge();
        float fe_s = 0.0f, fe_e = 1.0f;
        if (edge) { fog_edge_init(); fe_s = g_fog_start.load(), fe_e = g_fog_end.load(); ++out.st.fog_edge; }
        float pw[3] = {0, 0, 0}, px[3] = {0, 0, 0}, py[3] = {0, 0, 0};   // docs\FAR_BUILD.md: view-space w and x / y of the vertices (game metres) for the depth statistics
        for (int i = 0; i < 3; ++i) {
            float w;
            if (tme && v[i].q > 0.0f && std::isfinite(v[i].q)) w = 1.0f / v[i].q;
            else if (tme) { bad = true; break; }
            else w = A / std::max(static_cast<float>(v[i].z) - B, 1.0f);
            if (!(w > 0.0f) || !std::isfinite(w)) { bad = true; break; }
            const float sx = static_cast<float>(v[i].x) / 16.0f - cx, sy = static_cast<float>(v[i].y) / 16.0f - cy;
            float X = sx * w / fx, Y = sy * w / fy, Z = w;
            pw[i] = w, px[i] = X, py[i] = Y;
            if (!sky) X -= tvx, Y -= tvy, Z -= tvz;   // SKYO_VR_PULLBACK (0 when off)
            Vertex &o = out_v[i];
            o.x = X * scale, o.y = -Y * scale, o.z = -Z * scale;
            if (magenta) {
                o.u = o.v = 0.0f;
            } else if (tme) {
                o.u = v[i].s / v[i].q, o.v = v[i].t / v[i].q;
            } else {
                o.u = o.v = 0.0f;
            }
            o.rgba = magenta ? 0x80FF00FFu : v[i].rgba;
            if (edge) {   // SKYO_VR_FOG_RADIAL: distance from the head centre (game camera origin, before the pullback) = sqrt(X^2+Y^2+w^2), per vertex; 0 = view depth w
                const float d = fog_radial() ? std::sqrt(px[i] * px[i] + py[i] * py[i] + w * w) : w;
                o.fog = 1.0f - std::min(1.0f, std::max(0.0f, (d - fe_s) / (fe_e - fe_s)));
            }   // o.fog = F/255: 1 = no fog
            else if (fog_re && fmodel) o.fog = -1.0f;   // B76: marker: world.frag / world_sh.frag take the fog function of the distance (FOG OFF: no fog there)
            else if (fog_re && no_fog()) o.fog = 1.0f;   // F = 255: no fog
            else if (fog_re) o.fog = std::min(1.0f, std::max(0.0f, fogK * static_cast<float>(v[i].z) * fog_ratio * fog_scale() / 255.0f));
            else o.fog = static_cast<float>(v[i].f & 0xFF) / 255.0f;
        }
        if (bad) { ++out.st.bad_q; continue; }
        if (tme && !magenta && water_light_on() && land_water_unlit(tex0))   // B192: with or without the FOG_WATER rule above, so a river has no seams
            for (int i = 0; i < 3; ++i) {
                std::uint32_t c = out_v[i].rgba & 0xFF000000u;
                for (int k = 0; k < 3; ++k) c |= static_cast<std::uint32_t>(std::lround(static_cast<float>((out_v[i].rgba >> (8 * k)) & 0xFFu) * out.water_light[k])) << (8 * k);
                out_v[i].rgba = c;
            }
        bool is_wash = false;   // B16: a planar TBP 0x1A40 triangle (the sea glitter wash)
        if (farsea_tex() && tme && ((tex0 & 0x3FFF) == 0x3480 || (tex0 & 0x3FFF) == 0x1A40) && tex && out.far_valid) {   // B13: the sea prim's vertices in world coordinates, with their UVs (cam = off * M, so off = M * cam)
            const std::size_t sea_first = sea_pts.size();
            for (int i = 0; i < 3; ++i) {
                const double cam3[3] = {px[i], py[i], pw[i]};
                double off[3];
                for (int j = 0; j < 3; ++j) off[j] = out.far_m[j * 3 + 0] * cam3[0] + out.far_m[j * 3 + 1] * cam3[1] + out.far_m[j * 3 + 2] * cam3[2];
                sea_pts.push_back({out.far_eye[0] + off[0], out.far_eye[1] + off[1], out.far_eye[2] + off[2], static_cast<double>(out_v[i].u), static_cast<double>(out_v[i].v), r, v[i].rgba, v[i].f & 0xFF, v[i].z, pw[i], k.fge != 0, static_cast<std::uint32_t>(tex0 & 0x3FFF), tex, k.blend, k.tfx, k.tcc, k.wrap_u, k.wrap_v, k.filter});
            }
            if ((tex0 & 0x3FFF) == 0x1A40) {   // TBP 0x1A40 is also terrain / objects: only triangles lying in the sea plane count (the streak layer)
                bool planar = true;
                for (std::size_t i = sea_first; i < sea_pts.size(); ++i) planar &= std::fabs(sea_pts[i].y) < 3.0;
                if (planar && (wash_full() || sea2_drop)) {   // B16: only the big glitter lattice is the wash (UV density 1 / (4469 x 2419 m)); a planar 0x1A40 triangle of the small repeat (80 x 80 m, other ground details) is not: it stays in the world draws and out of the wash fit
                    const SeaPt &a = sea_pts[sea_first], &b = sea_pts[sea_first + 1], &c = sea_pts[sea_first + 2];
                    const double dxz = (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x), duv = (b.u - a.u) * (c.v - a.v) - (b.v - a.v) * (c.u - a.u);
                    if (!(std::fabs(dxz) > 1.0 && std::fabs(duv) / std::fabs(dxz) < 4.0e-6)) { planar = false; ++out.st.wash_decoy; }
                }
                if (!planar) sea_pts.resize(sea_first);
                else if (sea_wash_off()) { ++out.st.flat; continue; }   // B13 test switch SKYO_VR_SEA_WASH=0: the game's additive wash layer over the sea is not drawn
                else {
                    is_wash = true;
                    if (wash_debug()) for (int i = 0; i < 3; ++i) out_v[i].rgba &= 0xFF0000FFu;   // debug (SKYO_VR_WASH_DEBUG=1): the game's own wash lattice drawn red only
                }
            }
        }
        if (sea2_drop) {   // docs\NEW_SEA.md: recognise the game's sea prims by what they are, in WORLD coordinates (cam = off * M, off = M * cam)
            double wy[3], wx[3], wz[3];
            for (int i = 0; i < 3; ++i) {
                const double cam3[3] = {px[i], py[i], pw[i]};
                double off[3];
                for (int j = 0; j < 3; ++j) off[j] = out.far_m[j * 3 + 0] * cam3[0] + out.far_m[j * 3 + 1] * cam3[1] + out.far_m[j * 3 + 2] * cam3[2];
                wx[i] = off[0], wy[i] = out.far_eye[1] + off[1], wz[i] = off[2];
            }
            bool drop = false;
            if (tme && (tex0 & 0x3FFF) == 0x3480) drop = std::fabs(wy[0]) < 3.0 && std::fabs(wy[1]) < 3.0 && std::fabs(wy[2]) < 3.0;   // the two translucent sea layers: textured TBP 0x3480 triangles lying in the sea plane (a lake or river above the sea keeps its own height)
            else if (is_wash) drop = true;                                                                                            // the glitter wash (planar TBP 0x1A40, the big lattice, UV density test above)
            else if (sea_washcell() && tme && (tex0 & 0x3FFF) == 0x1A40 && !is_wash && std::fabs(wy[0]) < 6.0 && std::fabs(wy[1]) < 6.0 && std::fabs(wy[2]) < 6.0 &&
                     std::fabs((wx[1] - wx[0]) * (wz[2] - wz[0]) - (wz[1] - wz[0]) * (wx[2] - wx[0])) > 100000.0) {   // B100 (SKYO_VR_SEA_WASHCELL): a stray cell of the wash lattice that failed the UV or 3 m test above
                drop = true;
                ++sea2_washcell;
                static const bool lg = std::getenv("SKYO_VR_SEA_WASHCELL_LOG") != nullptr;
                if (lg) std::fprintf(stderr, "[skyo-sea] WASHCELL field %llu: dropped 0x1A40 tri world y %.2f %.2f %.2f, |cross| %.0f m2, x %.0f %.0f %.0f z %.0f %.0f %.0f\n", static_cast<unsigned long long>(out.field), wy[0], wy[1], wy[2], std::fabs((wx[1] - wx[0]) * (wz[2] - wz[0]) - (wz[1] - wz[0]) * (wx[2] - wx[0])), wx[0], wx[1], wx[2], wz[0], wz[1], wz[2]);
            }
            else if (!tme && v[0].rgba == 0x80000000u && v[1].rgba == 0x80000000u && v[2].rgba == 0x80000000u) {                      // the untextured black sheet 70..120 m under the sea (colour 0x80000000, edges 40..900 m)
                const double e = std::max({std::hypot(wx[0] - wx[1], wz[0] - wz[1]), std::hypot(wx[1] - wx[2], wz[1] - wz[2]), std::hypot(wx[0] - wx[2], wz[0] - wz[2])});
                drop = e >= 30.0;
                for (int i = 0; i < 3; ++i) drop = drop && wy[i] > 40.0 && wy[i] < 260.0;
            }
            if (!drop && tme && (tex0 & 0x3FFF) == 0x1A40 && std::fabs(wy[0]) < 6.0 && std::fabs(wy[1]) < 6.0 && std::fabs(wy[2]) < 6.0) {   // B100 test aid: SKYO_VR_SEA_WASHCELL_LOG=2 also lists the low 0x1A40 triangles that are KEPT (ground / runway check)
                static const bool lg2 = [] { const char *v = std::getenv("SKYO_VR_SEA_WASHCELL_LOG"); return v && v[0] == '2'; }();
                if (lg2) std::fprintf(stderr, "[skyo-sea] WASHKEPT field %llu: kept 0x1A40 tri world y %.2f %.2f %.2f, |cross| %.0f m2, x %.0f %.0f %.0f z %.0f %.0f %.0f\n", static_cast<unsigned long long>(out.field), wy[0], wy[1], wy[2], std::fabs((wx[1] - wx[0]) * (wz[2] - wz[0]) - (wz[1] - wz[0]) * (wx[2] - wx[0])), wx[0], wx[1], wx[2], wz[0], wz[1], wz[2]);
            }
            if (drop) { ++sea2_dropped; continue; }
        }
        if (skyo::river::g_on.load(std::memory_order_relaxed) && out.far_valid && tme && skyo::river::is_tbp(static_cast<std::uint32_t>(tex0 & 0x3FFF))) {   // B243: our own river is drawn instead
            double cx = 0, cz = 0;
            for (int i = 0; i < 3; ++i) {
                cx += (out.far_m[0] * px[i] + out.far_m[1] * py[i] + out.far_m[2] * pw[i]) / 3.0;
                cz += (out.far_m[6] * px[i] + out.far_m[7] * py[i] + out.far_m[8] * pw[i]) / 3.0;
            }
            if (skyo::river::is_square(out.far_eye[0] + cx, out.far_eye[2] + cz)) {
                static std::uint64_t n = 0;
                if ((n++ % 5000000) == 0) std::fprintf(stderr, "[skyo-river] the game's river triangles are left out (%llu so far)\n", static_cast<unsigned long long>(n));
                continue;
            }
        }
        if (tme && !sky && out.flight && out.far_valid && skyo::cave::water_on() && land_water_tex(tex0)) {   // B285: a level triangle of the game's lake water
            double y[3];
            for (int i = 0; i < 3; ++i) y[i] = out.far_m[3] * px[i] + out.far_m[4] * py[i] + out.far_m[5] * pw[i];
            if (std::fmax(y[0], std::fmax(y[1], y[2])) - std::fmin(y[0], std::fmin(y[1], y[2])) < 1.0) k.pad = 1;
        }
        if (out.trail && out.far_valid && tme && (tex0 & 0x3FFF) == 0x2EEF && (alpha & 0xFF) == 0x48) continue;   // B247: our own trail ribbons are drawn instead (vr_trails.inc)
        if (!sky) {   // far statistics: max w per drawn prim; "big" (longest edge >= 40 m in view space) is a guess for terrain, the rest for objects
            const float wm = std::max(pw[0], std::max(pw[1], pw[2]));
            auto e2 = [&](int a, int b) { const float dx = px[a] - px[b], dy = py[a] - py[b], dz = pw[a] - pw[b]; return dx * dx + dy * dy + dz * dz; };
            const bool big = std::max(e2(0, 1), std::max(e2(1, 2), e2(0, 2))) >= 1600.0f;
            const int bin = std::min(1199, std::max(0, static_cast<int>(wm / 50.0f)));
            ++out.st.wbin[big ? 1 : 0][bin];
        }
        if (!(attr & 8) && !magenta) out_v[0].rgba = out_v[1].rgba = out_v[2].rgba;   // IIP off: flat, the last vertex's colour
        int nv = 3;
        if (rain_line) {   // PF3: the segment P0-P1 as a ribbon facing the game camera, 1 PS2 pixel wide at its depth (x SKYO_VR_RAIN_WIDTH): two triangles
            const Vertex a = out_v[0], b = out_v[1];
            const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z, mx = 0.5f * (a.x + b.x), my = 0.5f * (a.y + b.y), mz = 0.5f * (a.z + b.z);
            float sx = dy * mz - dz * my, sy = dz * mx - dx * mz, sz = dx * my - dy * mx;   // cross(d, view direction)
            const float sl = std::sqrt(sx * sx + sy * sy + sz * sz);
            const float hw = 0.5f * rain_width() * 0.5f * (pw[0] + pw[1]) / fx * scale;
            if (!(sl > 1.0e-9f) || !(hw > 0.0f)) { ++out.st.flat; continue; }   // a point
            sx *= hw / sl, sy *= hw / sl, sz *= hw / sl;
            Vertex q[4] = {a, a, b, b};
            q[0].x -= sx, q[0].y -= sy, q[0].z -= sz, q[1].x += sx, q[1].y += sy, q[1].z += sz;
            q[2].x += sx, q[2].y += sy, q[2].z += sz, q[3].x -= sx, q[3].y -= sy, q[3].z -= sz;
            out_v[0] = q[0], out_v[1] = q[1], out_v[2] = q[2], out_v[3] = q[0], out_v[4] = q[2], out_v[5] = q[3];
            nv = 6;
            ++rain_n_field;
            static std::atomic<std::uint64_t> n{0};
            const std::uint64_t c = ++n;
            if (c == 1 || c % 20000 == 0) std::fprintf(stderr, "[skyo-rain] SKYO_VR_RAIN: %llu line prims drawn as ribbons so far; field %llu, last: w %.1f / %.1f m, length %.2f m, width %.4f m\n", static_cast<unsigned long long>(c), static_cast<unsigned long long>(out.field), pw[0], pw[1], std::sqrt(dx * dx + dy * dy + dz * dz) / scale, 2.0f * hw / scale);
        }
        if ((ltb.glow || ltb.cut) && !sky && nv == 3 && tme && (alpha & 0xFF) == 0x48) {   // B59: the game's lightning bolt sheet (TBP of the five variants, additive): cut at the ground, and collected for our glow
            const unsigned tb = static_cast<unsigned>(tex0 & 0x3FFF);
            const bool vv = tb == 0x2B58u || tb == 0x2B8Cu, hh = tb == 0x2BCCu || tb == 0x2BFCu || tb == 0x2C2Cu;
            if (vv || hh) {
                if (vv && ltb.cut) {   // game y down: the part above the ground has a world y <= cut_y (Sutherland-Hodgman against that plane; the sheet is vertical, a straight cut of it is exact)
                    double wy[3];
                    for (int i = 0; i < 3; ++i) wy[i] = out.far_eye[1] + out.far_m[3] * px[i] + out.far_m[4] * py[i] + out.far_m[5] * pw[i];
                    const bool ins[3] = {wy[0] <= ltb.cut_y, wy[1] <= ltb.cut_y, wy[2] <= ltb.cut_y};
                    if (!(ins[0] && ins[1] && ins[2])) {
                        Vertex poly[4];
                        int np = 0;
                        auto lerp = [](const Vertex &a, const Vertex &b, float t) {
                            Vertex r;
                            r.x = a.x + (b.x - a.x) * t, r.y = a.y + (b.y - a.y) * t, r.z = a.z + (b.z - a.z) * t, r.u = a.u + (b.u - a.u) * t, r.v = a.v + (b.v - a.v) * t, r.fog = a.fog + (b.fog - a.fog) * t, r.rgba = 0;
                            for (int c = 0; c < 4; ++c) { const float ca = static_cast<float>((a.rgba >> (8 * c)) & 255u), cb = static_cast<float>((b.rgba >> (8 * c)) & 255u); r.rgba |= static_cast<std::uint32_t>(ca + (cb - ca) * t + 0.5f) << (8 * c); }
                            return r;
                        };
                        for (int i = 0; i < 3; ++i) {
                            const int j = (i + 1) % 3;
                            if (ins[i]) poly[np++] = out_v[i];
                            if (ins[i] != ins[j]) poly[np++] = lerp(out_v[i], out_v[j], static_cast<float>((ltb.cut_y - wy[i]) / (wy[j] - wy[i])));
                        }
                        if (np < 3) { ++out.st.flat; continue; }   // wholly under the ground
                        Vertex t[6] = {poly[0], poly[1], poly[2]};
                        nv = 3;
                        if (np == 4) t[3] = poly[0], t[4] = poly[2], t[5] = poly[3], nv = 6;
                        for (int i = 0; i < nv; ++i) out_v[i] = t[i];
                    }
                }
                if (ltb.glow) {
                    if (!ltb.have) ltb.have = true, ltb.key = k, ltb.vert = vv, ltb.tex = tex;
                    if (vv == ltb.vert) for (int i = 0; i < nv; ++i) ltb.pts.push_back(out_v[i].x), ltb.pts.push_back(out_v[i].y), ltb.pts.push_back(out_v[i].z), ltb.uvs.push_back(out_v[i].u), ltb.uvs.push_back(out_v[i].v);
                }
            }
        }

        std::uint8_t own = (!sky && own_on && smooth::own_prim(rec)) ? 1 : 0;   // SKYO_VR_SMOOTH: the own aircraft's prims (tagged by the runtime) are kept out of the correction D
        out.st.own_prims += own;
        if (!own && !sky && outside_cls && k.blend != 0) {   // SKYO_VR_SMOOTH_OUTSIDE (docs\SMOOTH_OUTSIDE.md): the sorted effect list carries no own tag, so a see-through prim is told apart by where it is and what it is
            double off[3][3], yl = 1e30, yh = -1e30, dmax = 0;
            for (int i = 0; i < 3; ++i) {
                const double c3[3] = {px[i], py[i], pw[i]};
                for (int j = 0; j < 3; ++j) off[i][j] = out.far_m[j * 3 + 0] * c3[0] + out.far_m[j * 3 + 1] * c3[1] + out.far_m[j * 3 + 2] * c3[2];
                const double dx = off[i][0] - ow_rel[0], dy = off[i][1] - ow_rel[1], dz = off[i][2] - ow_rel[2];
                dmax = std::max(dmax, std::sqrt(dx * dx + dy * dy + dz * dz));
                yl = std::min(yl, off[i][1] - ow_rel[1]), yh = std::max(yh, off[i][1] - ow_rel[1]);
            }
            const bool trail = (tex0 & 0x3FFF) == 0x2EEF && (alpha & 0xFF) == 0x48;   // the wing-tip trail ribbons: TBP 0x2EEF with ALPHA 0x48 (fingerprint of docs\CHASE_SMOOTH.md, run-36 windows)
            if (trail ? dmax < 40.0 : dmax < 12.0) {
                bool flat_below = false;
                if (!trail) {   // lying on the ground under the aircraft (its shadow): the triangle's normal is vertical and the whole triangle is below the aircraft; small camera-facing sprites and the propeller disc are not
                    const double e1[3] = {off[1][0] - off[0][0], off[1][1] - off[0][1], off[1][2] - off[0][2]}, e2[3] = {off[2][0] - off[0][0], off[2][1] - off[0][1], off[2][2] - off[0][2]};
                    const double nx = e1[1] * e2[2] - e1[2] * e2[1], ny = e1[2] * e2[0] - e1[0] * e2[2], nz = e1[0] * e2[1] - e1[1] * e2[0], nl = std::sqrt(nx * nx + ny * ny + nz * nz);
                    flat_below = nl > 1e-9 && std::fabs(ny) / nl > 0.9 && yl > 0.3 && (alpha & 0xFF) == 0x44;   // ALPHA 0x44 = the shadow's plain alpha blend (additive effects, 0x48, are not shadows)
                }
                own = trail ? 4 : flat_below ? 3 : 2;
                ++(trail ? out.st.trail_prims : flat_below ? out.st.shadow_prims : out.st.attached_prims);
                static const std::uint64_t cd = [] { const char *e = std::getenv("SKYO_VR_SMOOTH_CLASSDUMP"); return e && *e ? std::strtoull(e, nullptr, 10) : 0ull; }();   // test: one line per class 2 / 3 prim of the first mesh at or after this field
                static std::uint64_t cd_field = 0;
                if (cd && out.field >= cd && (cd_field == 0 || cd_field == out.field)) {
                    cd_field = out.field;
                    std::fprintf(stderr, "[skyo-classdump] field %llu rec %u class %d tbp %x tex %016llx prim %llx alpha %llx abe %d tme %d dist %.1f %.1f %.1f m, dy %.2f..%.2f\n", static_cast<unsigned long long>(out.field), r, own, static_cast<unsigned>(tex0 & 0x3FFF), static_cast<unsigned long long>(tex),
                                 static_cast<unsigned long long>(attr), static_cast<unsigned long long>(alpha), int((attr >> 6) & 1), int(tme), std::sqrt((off[0][0] - ow_rel[0]) * (off[0][0] - ow_rel[0]) + (off[0][1] - ow_rel[1]) * (off[0][1] - ow_rel[1]) + (off[0][2] - ow_rel[2]) * (off[0][2] - ow_rel[2])),
                                 std::sqrt((off[1][0] - ow_rel[0]) * (off[1][0] - ow_rel[0]) + (off[1][1] - ow_rel[1]) * (off[1][1] - ow_rel[1]) + (off[1][2] - ow_rel[2]) * (off[1][2] - ow_rel[2])), std::sqrt((off[2][0] - ow_rel[0]) * (off[2][0] - ow_rel[0]) + (off[2][1] - ow_rel[1]) * (off[2][1] - ow_rel[1]) + (off[2][2] - ow_rel[2]) * (off[2][2] - ow_rel[2])), yl, yh);
                }
            }
        }
        if (!own && !sky && fp_cls && k.blend != 0) {   // SKYO_VR_OWN_FX (first person): the same proximity rule as the outside views' class 2; the shadow and the wing-tip trails are NOT taken (they lie in the world)
            double yl = 1e30, dmax = 0, off[3][3];
            for (int i = 0; i < 3; ++i) {
                const double c3[3] = {px[i], py[i], pw[i]};
                for (int j = 0; j < 3; ++j) off[i][j] = out.far_m[j * 3 + 0] * c3[0] + out.far_m[j * 3 + 1] * c3[1] + out.far_m[j * 3 + 2] * c3[2];
                const double dx = off[i][0] - ow_rel[0], dy = off[i][1] - ow_rel[1], dz = off[i][2] - ow_rel[2];
                dmax = std::max(dmax, std::sqrt(dx * dx + dy * dy + dz * dz));
                yl = std::min(yl, dy);
            }
            const bool trail = (tex0 & 0x3FFF) == 0x2EEF && (alpha & 0xFF) == 0x48;
            const double e1[3] = {off[1][0] - off[0][0], off[1][1] - off[0][1], off[1][2] - off[0][2]}, e2[3] = {off[2][0] - off[0][0], off[2][1] - off[0][1], off[2][2] - off[0][2]};
            const double nx = e1[1] * e2[2] - e1[2] * e2[1], ny = e1[2] * e2[0] - e1[0] * e2[2], nz = e1[0] * e2[1] - e1[1] * e2[0], nl = std::sqrt(nx * nx + ny * ny + nz * nz);
            const bool shadow = !trail && nl > 1e-9 && std::fabs(ny) / nl > 0.9 && yl > 0.3 && (alpha & 0xFF) == 0x44;
            if (!trail && !shadow && dmax < 12.0 && (own_fx_fp() == 2 || own_fx_tbp(static_cast<std::uint32_t>(tex0 & 0x3FFF)))) own = 2, ++out.st.attached_prims;
        }
        if (aud && !sky) {
            double dmax = 0;
            for (int i = 0; i < 3; ++i) {
                const double c3[3] = {px[i], py[i], pw[i]};
                double o[3];
                for (int j = 0; j < 3; ++j) o[j] = out.far_m[j * 3 + 0] * c3[0] + out.far_m[j * 3 + 1] * c3[1] + out.far_m[j * 3 + 2] * c3[2] - ow_rel[j];
                dmax = std::max(dmax, std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]));
            }
            audit.add(own == 2 ? 2 : own ? 1 : 0, static_cast<std::uint32_t>(tex0 & 0x3FFF), static_cast<std::uint32_t>(alpha & 0xFF), static_cast<int>(k.blend), tme ? 1 : 0, static_cast<unsigned long long>(k.tex), dmax, out.field);
        }
        own_h = (own_h ^ (own ? static_cast<std::uint64_t>(out.st.prims + 1) : 0ull)) * 1099511628211ull;
        if (ufo_diag && own && !sky) {   // B64 SKYO_UFO_DIAG=1 (test only): the own-tagged prims of a UFO field by (tag, TBP, ALPHA, blend, tme, depth, vertices): FAULT 38
            auto &e = ufo_diag_n[(static_cast<std::uint64_t>(own) << 56) | (static_cast<std::uint64_t>(tex0 & 0x3FFF) << 32) | (static_cast<std::uint64_t>(alpha & 0xFF) << 24) | (static_cast<std::uint64_t>(k.blend) << 20) | (static_cast<std::uint64_t>(k.tme) << 19) | (static_cast<std::uint64_t>(k.depth_test) << 18) | (static_cast<std::uint64_t>(k.depth_write) << 17) | static_cast<std::uint64_t>(nv)];
            ++e;
        }
        if (ufo_diag_mode == 2 && own == 1 && !sky && !k.tme && (tex0 & 0x3FFF) == 0x1A40) continue;   // B64 test: leave out the own untextured TBP 1A40 prims (FAULT 38)
        if (ufo_try && cam->sports != 0 && cam->aircraft == 9 && own == 1 && !sky && !k.tme && (tex0 & 0x3FFF) == 0x1A40 && nv == 3 && ufo::sports_shape()) {   // B66: the silver's windows and aliens (untextured, 1,330 triangles) are not part of the Sports Model
            if (ufo_fp) { ++ufo_fp_dropped; continue; }
            UfoHold h;
            for (int i = 0; i < 3; ++i) h.v[i] = out_v[i];
            h.key = k, h.own = own;
            ufo_x.push_back(h);
            continue;
        }
        if (ufo_try && own == 1 && !sky && k.tme && ((tex0 & 0x3FFF) == 0x2710 || (tex0 & 0x3FFF) == 0x1A40) && (ufo_fp || nv == 3)) {   // B63: held back (see above)
            const bool pass2 = (tex0 & 0x3FFF) == 0x2710;
            if (ufo_fp) { ++ufo_fp_dropped; continue; }
            if (ufo_hold.empty()) out.ufo_at = static_cast<std::uint32_t>(out.world.size());
            UfoHold h;
            for (int i = 0; i < 3; ++i) h.v[i] = out_v[i];
            h.key = k, h.own = own;
            ufo_hold.push_back(h);
            ufo::Tri3 t3;
            for (int i = 0; i < 3; ++i) t3.p[i][0] = out_v[i].x, t3.p[i][1] = out_v[i].y, t3.p[i][2] = out_v[i].z, t3.uv[i][0] = out_v[i].u, t3.uv[i][1] = out_v[i].v;
            (pass2 ? ufo_p2 : ufo_p1).push_back(t3);
            ufo_is2.push_back(pass2 ? 1 : 0);
            if (pass2) ufo_cloud = k.tex;
            continue;
        }
        const bool land = land_tag && !sky && !is_wash;   // SKYO_VR_LAND_OWN
        if (land) {
            if (!land_open) { land_open = true; out.land_at = static_cast<std::uint32_t>(out.world.size()); }
            else if (world_after_land) ++out.st.land_interleaved, world_after_land = false;
            ++out.st.land_prims;
        } else if (land_open && !sky && !(is_wash && wash_full())) world_after_land = true;
        std::vector<Draw> &list = sky ? out.sky : (is_wash && wash_full()) ? out.wash_game : land ? out.land_game : out.world;   // B16: the game's wash lattice apart (the renderer draws it itself over the whole plane, or as the fallback); SKYO_VR_LAND_OWN: the game's land apart
        if (list.empty() || !(list.back().key == k) || list.back().own != own || list.back().first + list.back().count != out.verts.size()) {
            Draw d;
            d.key = k;
            d.own = own;
            d.first = static_cast<std::uint32_t>(out.verts.size());
            list.push_back(d);
        }
        list.back().count += nv;
        out.verts.insert(out.verts.end(), out_v, out_v + nv);
        if (texw_on() && out.far_valid && out.field >= texw_from() && out.field <= texw_to()) {   // B138 SKYO_DIAG_TEXW (log only)
            if (g_texw_field != out.field) g_texw_field = out.field, g_texw.clear();
            const std::uint32_t tb = static_cast<std::uint32_t>(tex0 & 0x3FFF);
            if (texw_want(tb)) {
                TexwAcc &e = g_texw[(tb << 8) | (sky ? 0x80u : 0u) | (tme ? 0x40u : 0u) | (k.blend & 15u)];
                for (int i = 0; i < 3; ++i) {
                    e.zmin = std::min<std::uint32_t>(e.zmin, v[i].z), e.zmax = std::max<std::uint32_t>(e.zmax, v[i].z);   // B141 diag: raw Z
                    const double d = std::sqrt(double(px[i]) * px[i] + double(py[i]) * py[i] + double(pw[i]) * pw[i]);
                    e.wmin = std::min(e.wmin, double(pw[i])), e.wmax = std::max(e.wmax, double(pw[i])), e.dmin = std::min(e.dmin, d), e.dmax = std::max(e.dmax, d);
                }
                {   // vertices within the pool radius (SKYO_DIAG_TEXW_POOL=x,y,z,r; default the first Labyrinth fall's farobj record position, 400 m)
                    double pc[4]; texw_pool(pc); bool hit = false;
                    for (int i = 0; i < 3; ++i) { double q[3]; for (int j = 0; j < 3; ++j) q[j] = out.far_eye[j] + out.far_m[j * 3 + 0] * px[i] + out.far_m[j * 3 + 1] * py[i] + out.far_m[j * 3 + 2] * pw[i]; const double d = std::sqrt((q[0] - pc[0]) * (q[0] - pc[0]) + (q[1] - pc[1]) * (q[1] - pc[1]) + (q[2] - pc[2]) * (q[2] - pc[2])); if (d < pc[3]) hit = true; e.pmin = std::min(e.pmin, d); }
                    if (hit) ++e.pn;
                }
                if (!e.n) for (int j = 0; j < 3; ++j) e.first[j] = out.far_eye[j] + out.far_m[j * 3 + 0] * px[0] + out.far_m[j * 3 + 1] * py[0] + out.far_m[j * 3 + 2] * pw[0];
                ++e.n;
            }
        }
        ++out.st.prims;
        if (nsat) ++out.st.near_kept;
        if (sky) ++out.st.sky_prims;
    }
    if (ufo_diag) {
        static std::string last_diag;
        std::string cur;
        char b[160];
        for (const auto &kv : ufo_diag_n) { std::snprintf(b, sizeof b, " [tag %llu tbp %04llx alpha %02llx blend %llu tme %llu dtest %llu dwrite %llu nv %llu] x%d", static_cast<unsigned long long>(kv.first >> 56), static_cast<unsigned long long>((kv.first >> 32) & 0x3FFF), static_cast<unsigned long long>((kv.first >> 24) & 0xFF), static_cast<unsigned long long>((kv.first >> 20) & 15), static_cast<unsigned long long>((kv.first >> 19) & 1), static_cast<unsigned long long>((kv.first >> 18) & 1), static_cast<unsigned long long>((kv.first >> 17) & 1), static_cast<unsigned long long>(kv.first & 0x1FFFF), kv.second); cur += b; }
        if (cur != last_diag) { last_diag = cur; std::fprintf(stderr, "[skyo-ufo-diag] field %llu aircraft %d own-tagged prims:%s\n", static_cast<unsigned long long>(out.field), cam->aircraft, cur.c_str()); }
    }
    if (ufo_try) {   // B63: the UFO's rebuilt hull and balls, or (any doubt) the held prims back as the game sent them
        auto readd = [&](const UfoHold &h) {
            std::vector<Draw> &list = out.world;
            if (list.empty() || !(list.back().key == h.key) || list.back().own != h.own || list.back().first + list.back().count != out.verts.size()) {
                Draw d;
                d.key = h.key, d.own = h.own, d.first = static_cast<std::uint32_t>(out.verts.size());
                list.push_back(d);
            }
            list.back().count += 3;
            out.verts.insert(out.verts.end(), h.v, h.v + 3);
            ++out.st.prims;
        };
        static std::uint64_t ufo_n_ok = 0, ufo_n_fail = 0, ufo_n_fp = 0;
        static std::string ufo_last_why;
        if (ufo_fp) {
            if (ufo_fp_dropped) { out.ufo.hull_left_out = true; if (++ufo_n_fp == 1 || ufo_n_fp % 3000 == 0) std::fprintf(stderr, "[skyo-ufo] field %llu: first person (camera mode 2): the game's hull and underneath (%u triangles) left out, %llu fields so far\n", static_cast<unsigned long long>(out.field), ufo_fp_dropped, static_cast<unsigned long long>(ufo_n_fp)); }
        } else if (!ufo_hold.empty()) {
            float up[3] = {0, 1, 0};
            if (out.far_valid) up[0] = -out.far_m[3], up[1] = out.far_m[4], up[2] = out.far_m[5];
            std::vector<std::uint8_t> giveback;
            std::string why;
            if (ufo::build(ufo_p2, ufo_p1, cam->aircraft, up, static_cast<double>(scale), true, out.ufo, giveback, why, cam->sports != 0)) {   // B65: sports = the Sports Model look (kind 3)
                out.ufo.cloud_tex = ufo_cloud, out.ufo.rpm = cam->rpm;
                if (!out.ufo.shape_own) for (const UfoHold &h : ufo_x) readd(h);   // B66: not our own saucer (SKYO_SPORTS_SHAPE=0 or no ring found): the game's windows stay
                if (out.ufo.kind == 3) std::fill(giveback.begin(), giveback.end(), std::uint8_t(0));   // B65: the Sports Model has no black floor disc: the hull's own underside shows
                std::size_t i1 = 0;
                for (std::size_t i = 0; i < ufo_hold.size(); ++i) if (!ufo_is2[i]) { if (giveback[i1]) readd(ufo_hold[i]); ++i1; }
                if (++ufo_n_ok == 1 || ufo_n_ok % 3000 == 0) std::fprintf(stderr, "[skyo-ufo] field %llu: UFO look takes over: aircraft %d (%s), hull %zu triangles (from %zu), %d balls (%zu triangles), %zu floor triangles left to the game, rebuilt in %.2f ms, %llu fields so far\n", static_cast<unsigned long long>(out.field), cam->aircraft, out.ufo.kind == 3 ? "SPORTS MODEL" : cam->aircraft == 9 ? "silver" : "gold", out.ufo.hull.size() / 3, ufo_p2.size(), out.ufo.nballs, out.ufo.balls.size() / 3, static_cast<std::size_t>(std::count(giveback.begin(), giveback.end(), std::uint8_t(1))), static_cast<double>(out.ufo.build_ms), static_cast<unsigned long long>(ufo_n_ok));
            } else {
                out.ufo.valid = false;
                const bool drop_game = cam->sports != 0 && cam->aircraft == 9 && ufo::sports_shape();   // B66: the Sports Model never shows the game's silver, not even when the hull cannot be fitted (a field with most of the craft clipped)
                if (!drop_game) {
                    for (const UfoHold &h : ufo_hold) readd(h);
                    for (const UfoHold &h : ufo_x) readd(h);
                }
                if (why != ufo_last_why || ++ufo_n_fail % 3000 == 0) { ufo_last_why = why; std::fprintf(stderr, "[skyo-ufo] field %llu: UFO look NOT used, %s: %s (%llu such fields)\n", static_cast<unsigned long long>(out.field), drop_game ? "the Sports Model's craft is left out in this field (the game's silver is not drawn either)" : "the game's own draw stays", why.c_str(), static_cast<unsigned long long>(ufo_n_fail)); }
            }
        }
    }
    if (ltb.glow) lt_build_glow(out, ltb);   // B59: our own glow and sky light of the bolt (additive, own vertices at the end of the lists)
    if (texw_on() && out.far_valid && out.field >= texw_from() && out.field <= texw_to() && g_texw_field == out.field) {   // B138: one line per field: per (TBP, sky, tme, blend): prims, w range, eye distance range, world position of the first prim's first vertex
        std::fprintf(stderr, "[skyo-texw] field %llu eye %.1f %.1f %.1f |", static_cast<unsigned long long>(out.field), out.far_eye[0], out.far_eye[1], out.far_eye[2]);
        for (const auto &kv : g_texw) std::fprintf(stderr, " %x%s%s b%u n%u w%.0f-%.0f d%.0f-%.0f @%.0f,%.0f,%.0f P%u/%.0f Z%x-%x;", kv.first >> 8, (kv.first & 0x80) ? "S" : "", (kv.first & 0x40) ? "" : "U", kv.first & 15u, kv.second.n, kv.second.wmin, kv.second.wmax, kv.second.dmin, kv.second.dmax, kv.second.first[0], kv.second.first[1], kv.second.first[2], kv.second.pn, kv.second.pmin, kv.second.zmin, kv.second.zmax);
        std::fprintf(stderr, "\n");
        g_texw_field = ~0ull;
    }
    {   // SKYO_VR_LAND_LOG=1 (debug, works with the switch off too): one line per field with the number of prims and a hash of all vertices in order: the same with SKYO_VR_LAND_OWN on and off = no prim dropped or changed by the land list
        static const bool lg = [] { const char *v = std::getenv("SKYO_VR_LAND_LOG"); return v && v[0] == '1'; }();
        if (lg && out.far_valid) {
            std::uint64_t h = 1469598103934665603ull;
            const std::uint8_t *vb = reinterpret_cast<const std::uint8_t *>(out.verts.data());
            for (std::size_t i = 0, n = out.verts.size() * sizeof(Vertex); i < n; ++i) h = (h ^ vb[i]) * 1099511628211ull;
            std::fprintf(stderr, "[skyo-landf] field %llu prims %u verts %zu hash %016llx | land prims %u (tagged records %u) world draws %zu land draws %zu land_at %u interleaved %u\n", static_cast<unsigned long long>(out.field), out.st.prims, out.verts.size(), static_cast<unsigned long long>(h), out.st.land_prims, out.st.land_recs, out.world.size(), out.land_game.size(), out.land_at, out.st.land_interleaved);
        }
    }
    if (skyo::plane::light() > 0 && flight && out.mode_valid && out.mode != 2) {   // B241: smooth normals for the player's plane
        std::vector<std::pair<std::uint32_t, std::uint32_t>> pl;
        for (const Draw &d : out.world) if (d.own == 1 && d.key.blend <= 1) pl.push_back({d.first, d.count});
        if (!pl.empty()) skyo::plane::normals(out.verts.data(), pl);
    }
    if (aud) { audit.commit(out.st.own_prims > 0); if (++audit.meshes % audit.every == 0) audit.print("running"); }
    if (rain_n_field) { static const bool lg = std::getenv("SKYO_VR_RAIN_LOG") != nullptr; static std::uint64_t last = 0; if (lg && out.field >= last + 100) { last = out.field; std::fprintf(stderr, "[skyo-rain] field %llu: %u ribbons, camera mode %d%s\n", static_cast<unsigned long long>(out.field), rain_n_field, out.mode_valid ? out.mode : -1, out.mode_valid && out.mode == 2 ? " (first person)" : ""); } }
    if (pd) std::fclose(pd);
    if (fd) std::fclose(fd);
    if (own_on) { static const bool lg = std::getenv("SKYO_VR_OWN_LOG") != nullptr; if (lg && out.mode_valid && out.mode == 2) std::fprintf(stderr, "[skyo-own] field %llu drawn %u own %u hash %016llx\n", static_cast<unsigned long long>(out.field), out.st.prims, out.st.own_prims, static_cast<unsigned long long>(own_h)); }
    if (sea2_drop) {   // docs\NEW_SEA.md: how many of the game's sea prims were left out (first mesh with some, then every 1200 meshes)
        static std::uint64_t meshes = 0, total = 0, with = 0, cells = 0;
        static bool washfirst = true;
        if (washfirst) { washfirst = false; std::fprintf(stderr, "[skyo-sea] SKYO_VR_SEA_WASHCELL %d (B100: a stray cell of the game's glitter wash, TBP 0x1A40 within 6 m of the sea and over 100000 m2, is dropped whatever its UVs; 0 = as before)\n", sea_washcell() ? 1 : 0); }
        ++meshes, total += sea2_dropped, with += sea2_dropped ? 1 : 0, cells += sea2_washcell;
        if ((sea2_dropped && with == 1) || meshes % 1200 == 0) std::fprintf(stderr, "[skyo-sea] field %llu: %u of the game's sea prims dropped (TBP 0x3480 layers in the sea plane, the black sheet, the planar glitter wash); %llu meshes so far, %llu with a sea, %llu prims dropped in all; %u of them in this mesh and %llu in all by SKYO_VR_SEA_WASHCELL (stray wash cells)\n", static_cast<unsigned long long>(out.field), sea2_dropped, static_cast<unsigned long long>(meshes), static_cast<unsigned long long>(with), static_cast<unsigned long long>(total), sea2_washcell, static_cast<unsigned long long>(cells));
    }
    if (hud && flight && !flare_world()) {
        static bool first = true;
        if (first) { first = false; std::fprintf(stderr, "[skyo-vr] FLARE_WORLD OFF (SKYO_VR_FLARE_WORLD=0): the lens-flare prims go to the HUD panel with the gauges, as before B15\n"); }
    }
    if (hud && flight && flare_world()) {   // B15: one line per 120 flight fields: flare prims redrawn in the eyes / kept for the panel
        static std::uint64_t n = 0, with = 0, tot = 0;
        ++n, tot += out.st.flare_prims, with += out.st.flare_prims ? 1 : 0;
        static bool first = true;
        if (first) { first = false; std::fprintf(stderr, "[skyo-vr] FLARE_WORLD ON (SKYO_VR_FLARE_WORLD=0 = the flare prims go to the HUD panel as before): additive flare prims are drawn in each eye at infinity\n"); }
        if (out.st.flare_prims && (with <= 3 || with % 120 == 0)) std::fprintf(stderr, "[skyo-vr] FLARE_WORLD field %llu: %u flare prims redrawn in the eyes, %u prims left on the HUD panel (flight fields so far %llu, with flare %llu)\n", static_cast<unsigned long long>(out.field), out.st.flare_prims, out.st.hud_prims, static_cast<unsigned long long>(n), static_cast<unsigned long long>(with));
        (void)tot;
    }
    {   // B131: once per minute: how many fields had the moon fan and how many fan triangles that was (the launcher's log thinning keeps this line: tools\\beta\\beta_common.ps1)
        static std::uint64_t t0 = 0, fields = 0, tris = 0;
        const std::uint64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (!t0) t0 = now;
        if (moon_sky() || out.st.moon_tris) { if (out.st.moon_tris) ++fields, tris += out.st.moon_tris; }
        if (now - t0 >= 60000) { std::fprintf(stderr, "[skyo-moon] last 60 s: %llu fields detected, %llu triangles (SKYO_MOON_SKY=%d)\n", static_cast<unsigned long long>(fields), static_cast<unsigned long long>(tris), moon_sky() ? 1 : 0); t0 = now, fields = tris = 0; }
    }
    if (out.st.moon_tris) { static std::uint32_t last_n = 0; static int lines = 0; if (out.st.moon_tris != last_n && lines < 40) { ++lines; last_n = out.st.moon_tris; std::fprintf(stderr, "[skyo-moon] field %llu: %u moon fan triangles this field (a full fan is 32)\n", static_cast<unsigned long long>(out.field), out.st.moon_tris); } }
    if (hud && flight) {   // B97: star lines: the first ones, then one per 240 flight fields; SKYO_VR_STAR_LOG=1: every flight field (aircraft, stars, other untextured PATH3 points)
        static std::uint64_t n = 0, with = 0;
        static const bool all = std::getenv("SKYO_VR_STAR_LOG") != nullptr;
        ++n, with += out.st.star_prims ? 1 : 0;
        static bool first = true;
        if (first) { first = false; std::fprintf(stderr, "[skyo-vr] STARS mode %d (SKYO_VR_STARS: 1 = the night stars drawn as sky at infinity under land / sea / clouds / aircraft, 0 = none, 2 = the old routing to the HUD panel), size %.2f field px (SKYO_VR_STAR_SIZE)\n", star_mode(), static_cast<double>(star_size())); }
        if (star_mode() != 2 && (all || (out.st.star_prims && with <= 3) || n % 240 == 0))
            std::fprintf(stderr, "[skyo-vr] STARS field %llu aircraft %d: %u star points %s, %u other untextured PATH3 points (flight fields so far %llu, with stars %llu)\n", static_cast<unsigned long long>(out.field), cam && cam->ufo_valid ? static_cast<int>(cam->aircraft) : -1, out.st.star_prims,
                         star_mode() == 1 ? "drawn in the sky" : "dropped", out.st.star_other_points, static_cast<unsigned long long>(n), static_cast<unsigned long long>(with));
    }
    if (sea_pts.size() >= 9 && std::getenv("SKYO_VR_SEA_DIAG")) {   // B13 diagnostic: the sea vertices (world x y z, u v), first mesh fields with a sea only
        static int shown = 0;
        if (shown < 8 && out.field % 40 == 0 && out.field >= 5600) {
            ++shown;
            std::fprintf(stderr, "[skyo-far] SEA_DIAG field %llu eye %.2f %.2f %.2f, %zu verts | camera forward world x %.4f y %.4f z %.4f, right x %.4f z %.4f, up x %.4f y %.4f z %.4f\n", static_cast<unsigned long long>(out.field), out.far_eye[0], out.far_eye[1], out.far_eye[2], sea_pts.size(), out.far_m[2], out.far_m[5], out.far_m[8], out.far_m[0], out.far_m[6], out.far_m[1], out.far_m[4], out.far_m[7]);
            for (std::size_t i = 0; i < sea_pts.size() && i < 4000; ++i) std::fprintf(stderr, "[skyo-far] SEA_DIAG v %zu %.2f %.2f %.2f u %.4f v %.4f r %u vc %08x F %u Z %u w %.1f fge %d tbp %x blend %u tfx %u tcc %u\n", i, sea_pts[i].x, sea_pts[i].y, sea_pts[i].z, sea_pts[i].u, sea_pts[i].v, sea_pts[i].r, sea_pts[i].vc, sea_pts[i].f, sea_pts[i].zz, sea_pts[i].w, sea_pts[i].fge, sea_pts[i].tbp, sea_pts[i].blend, sea_pts[i].tfx, sea_pts[i].tcc);
        }
    }
    if (sea_pts.size() >= 9) {   // B13: per layer (vertex colour), an affine fit of the sea's UVs over the world plane: median gradients of the triangles, then the circular mean of the phase
        std::uint64_t cols[3] = {0, 0, 0};   // layer key = tbp << 32 | vertex colour, in order of first appearance
        int ncol = 0;
        std::vector<double> allys;
        auto key_of = [](const SeaPt &p) { return static_cast<std::uint64_t>(p.tbp) << 32 | p.vc; };
        for (const SeaPt &p : sea_pts) {
            bool known = false;
            for (int i = 0; i < ncol; ++i) known |= cols[i] == key_of(p);
            if (!known && ncol < 3) cols[ncol++] = key_of(p);
        }
        int n3480 = 0;
        for (int L = 0; L < ncol; ++L) {
            std::vector<SeaPt> pts;
            for (std::size_t t = 0; t + 2 < sea_pts.size(); t += 3) if (key_of(sea_pts[t + 2]) == cols[L]) pts.insert(pts.end(), sea_pts.begin() + t, sea_pts.begin() + t + 3);
            std::vector<double> g[4];
            for (std::size_t t = 0; t + 2 < pts.size(); t += 3) {
                const SeaPt &a = pts[t], &b = pts[t + 1], &c = pts[t + 2];
                const double e1x = b.x - a.x, e1z = b.z - a.z, e2x = c.x - a.x, e2z = c.z - a.z, det = e1x * e2z - e1z * e2x;
                if (std::fabs(det) < 400.0) continue;   // thin / tilted: skip (m^2)
                const double du1 = b.u - a.u, du2 = c.u - a.u, dv1 = b.v - a.v, dv2 = c.v - a.v;
                g[0].push_back((du1 * e2z - du2 * e1z) / det), g[1].push_back((e1x * du2 - e2x * du1) / det);
                g[2].push_back((dv1 * e2z - dv2 * e1z) / det), g[3].push_back((e1x * dv2 - e2x * dv1) / det);
                if (a.tbp == 0x3480) allys.push_back(a.y), allys.push_back(b.y), allys.push_back(c.y);
            }
            if (g[0].size() < 3) continue;
            double m[4], sd[4];
            for (int k = 0; k < 4; ++k) {
                std::sort(g[k].begin(), g[k].end());
                const std::size_t n = g[k].size();
                m[k] = g[k][n / 2];
                sd[k] = std::fabs(m[k]) > 1e-12 ? (g[k][n * 9 / 10] - g[k][n / 10]) * 0.5 / std::fabs(m[k]) : 0.0;
            }
            double cu[2] = {0, 0}, su[2] = {0, 0};
            for (const SeaPt &p : pts) {
                const double ru = p.u - (m[0] * p.x + m[1] * p.z), rv = p.v - (m[2] * p.x + m[3] * p.z);
                cu[0] += std::cos(6.283185307179586 * ru), su[0] += std::sin(6.283185307179586 * ru);
                cu[1] += std::cos(6.283185307179586 * rv), su[1] += std::sin(6.283185307179586 * rv);
            }
            const bool streak = (cols[L] >> 32) == 0x1A40;
            if (!streak && n3480 >= 2) continue;
            Mesh::SeaLayer &o = out.sea[streak ? 2 : n3480++];
            o.fit = true, o.vc = static_cast<std::uint32_t>(cols[L] & 0xFFFFFFFFu), o.tbp = static_cast<std::uint32_t>(cols[L] >> 32), o.tex = pts[0].tex, o.blend = pts[0].blend, o.tfx = pts[0].tfx, o.tcc = pts[0].tcc, o.tris = static_cast<std::uint32_t>(g[0].size());
            for (int k = 0; k < 4; ++k) o.g[k] = m[k], o.gsd[k] = static_cast<float>(sd[k]);
            if (streak) {   // B14: the absolute UV map of the glitter wash in eye-relative metres (u = g0*rx + g1*rz + u0), the lattice's extent in UV, and the plane's world y. The wash is anchored to the game camera's yaw, not to the world.
                std::vector<double> ru, rv, ys;
                for (const SeaPt &p : pts) {
                    ys.push_back(p.y);
                    if (p.u > -0.05 && p.u < 1.3 && p.v > -0.05 && p.v < 1.3) { const double rx = p.x - out.far_eye[0], rz = p.z - out.far_eye[2]; ru.push_back(p.u - (m[0] * rx + m[1] * rz)), rv.push_back(p.v - (m[2] * rx + m[3] * rz)); }
                }
                if (ru.size() >= 6) {
                    std::sort(ru.begin(), ru.end()), std::sort(rv.begin(), rv.end()), std::sort(ys.begin(), ys.end());
                    o.u0 = ru[ru.size() / 2], o.v0 = rv[rv.size() / 2], o.y = ys[ys.size() / 2];
                    double ul = 1e9, uh = -1e9, vl = 1e9, vh = -1e9, se = 0;
                    std::uint32_t inl = 0;
                    for (const SeaPt &p : pts) {
                        if (!(p.u > -0.05 && p.u < 1.3 && p.v > -0.05 && p.v < 1.3)) continue;
                        const double rx = p.x - out.far_eye[0], rz = p.z - out.far_eye[2];
                        const double du = p.u - (m[0] * rx + m[1] * rz + o.u0), dv = p.v - (m[2] * rx + m[3] * rz + o.v0);
                        if (std::fabs(du) > 0.01 || std::fabs(dv) > 0.01) {
                            static const std::uint64_t dbg_field = std::getenv("SKYO_VR_WASH_OUT") ? std::strtoull(std::getenv("SKYO_VR_WASH_OUT"), nullptr, 10) : 0;
                            static int shown = 0;
                            if (dbg_field && out.field >= dbg_field && shown < 40) { ++shown; std::fprintf(stderr, "[skyo-far] WASH_OUT field %llu outlier: rx %.0f rz %.0f u %.4f v %.4f (map says u %.4f v %.4f) vc %08x\n", static_cast<unsigned long long>(out.field), rx, rz, p.u, p.v, m[0] * rx + m[1] * rz + o.u0, m[2] * rx + m[3] * rz + o.v0, p.vc); }
                            continue;
                        }
                        ++inl, ul = std::min(ul, p.u), uh = std::max(uh, p.u), vl = std::min(vl, p.v), vh = std::max(vh, p.v);
                        se += (du * du + dv * dv);
                    }
                    o.nv = static_cast<std::uint32_t>(pts.size()), o.inl = inl, o.urng[0] = ul, o.urng[1] = uh, o.vrng[0] = vl, o.vrng[1] = vh;
                    o.uv_rms = inl ? std::sqrt(se / inl) : 1.0;
                    o.wrap_u = pts[0].wu, o.wrap_v = pts[0].wv, o.filter = pts[0].flt;
                    if (inl < 6) o.fit = false;
                }
            }
            for (int k = 0; k < 2; ++k) {
                double ph = std::atan2(su[k], cu[k]) / 6.283185307179586;
                ph -= std::floor(ph);
                o.ph[k] = ph;
                o.R[k] = static_cast<float>(std::sqrt(cu[k] * cu[k] + su[k] * su[k]) / static_cast<double>(pts.size()));
            }
        }
        if (!allys.empty()) { std::sort(allys.begin(), allys.end()); out.sea_y = allys[allys.size() / 2]; }
    }
    {   // far statistics every 600 meshes (docs\FAR_BUILD.md)
        static std::uint64_t n = 0, prims = 0, ns = 0;
        static std::uint32_t acc[2][1200];
        for (int c = 0; c < 2; ++c) for (int b = 0; b < 1200; ++b) acc[c][b] += out.st.wbin[c][b];
        prims += out.st.prims, ns += static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
        if (n % 600 == 599 && (sky_debug() || sky_band())) {
            std::fprintf(stderr, "[skyo-sky] SKY_DEBUG=%d SKY_BAND=%d mesh %llu (last 600 meshes, sum; counts only prims the old test called sky, i.e. tme && same Z && Q differs): sky-classified %llu, sky-classified with w<far(0.99*far): %llu, in cloud band or >=far: %llu, Z==320: %llu; band moved to world: %llu, kept sky: %llu; drawn magenta: %llu\n",
                         sky_debug() ? 1 : 0, sky_band() ? 1 : 0, static_cast<unsigned long long>(n + 1), (unsigned long long)g_sky_all, (unsigned long long)g_sky_lowfar, (unsigned long long)g_sky_inband, (unsigned long long)g_sky_z320, (unsigned long long)g_sky_moved, (unsigned long long)g_sky_kept, (unsigned long long)g_sky_magenta);
            g_sky_all = g_sky_lowfar = g_sky_inband = g_sky_magenta = g_sky_moved = g_sky_kept = g_sky_z320 = 0;
        }
        if (++n % 600 == 0) {
            char line[400]; int len = std::snprintf(line, sizeof line, "[skyo-far] w stats mesh %llu (last 600 meshes, drawn world prims, game m): prims/field %.0f, build ms/field %.2f;", static_cast<unsigned long long>(n), prims / 600.0, ns / 600.0 / 1e6);
            const char *nm[2] = {"small(objects?)", "big(terrain?)"};
            for (int c = 0; c < 2; ++c) {
                std::uint64_t tot = 0; for (int b = 0; b < 1200; ++b) tot += acc[c][b];
                std::uint64_t run = 0; int p99 = 0, mx = 0;
                for (int b = 0; b < 1200; ++b) { if (acc[c][b]) mx = b; }
                for (int b = 0; b < 1200; ++b) { run += acc[c][b]; if (run >= tot * 0.99 && tot) { p99 = b; break; } }
                std::uint64_t over2k = 0; for (int b = 40; b < 1200; ++b) over2k += acc[c][b];
                len += std::snprintf(line + len, sizeof line - len, " %s n=%llu p99<%d max<%d >2000m:%llu;", nm[c], static_cast<unsigned long long>(tot), (p99 + 1) * 50, (mx + 1) * 50, static_cast<unsigned long long>(over2k));
                std::memset(acc[c], 0, sizeof acc[c]);
            }
            std::fprintf(stderr, "%s\n", line);
            prims = 0, ns = 0;
        }
    }
    if ((fog_fix() || no_fog()) && out.st.fog_recomp > 0) {
        static bool logged = false;
        if (!logged) { logged = true; std::fprintf(stderr, "[skyo-vr] %s applied (first mesh with fog prims): K=%.5f near_ratio=%.3f scale=%.3f, prims %s %u, left as sent %u (sky/F not K*Z)\n", no_fog() ? "NO_FOG" : "FOG_FIX", g_fog_k.load(), g_fog_near.load() > 0.0f ? 1.0f / g_fog_near.load() : 1.0f, fog_scale(), no_fog() ? "forced to F=255" : "recomputed", out.st.fog_recomp, out.st.fog_skip); }
    }
    if (fog_edge()) {
        static std::uint64_t n = 0, sum = 0;
        static bool logged = false;
        fog_edge_init();
        if (!logged) { logged = true; std::fprintf(stderr, "[skyo-vr] FOG_EDGE ON: start %.0f m, end %.0f m (far %.0f; SKYO_VR_FOG_EDGE=0 off)\n", g_fog_start.load(), g_fog_end.load(), fog_far_m());
            if (fog_radial()) std::fprintf(stderr, "[skyo-vr] FOG_RADIAL ON (radial distance from head; SKYO_VR_FOG_RADIAL=0 = view depth)\n");
            else std::fprintf(stderr, "[skyo-vr] FOG_RADIAL OFF (view depth w)\n"); }
        sum += out.st.fog_edge;
        if (++n % 600 == 0) { std::fprintf(stderr, "[skyo-vr] FOG_EDGE mesh %llu: last 600 meshes: %llu prims fogged by edge fog (start %.0f end %.0f)\n", static_cast<unsigned long long>(n), static_cast<unsigned long long>(sum), g_fog_start.load(), g_fog_end.load()); sum = 0; }
    }
    if (fog_fix() || no_fog()) {   // every 600 meshes: forced vs left counts (sum over the 600) and K used (prims may silently fail the K*Z check after visibility changes)
        static std::uint64_t n = 0, sum_re = 0, sum_skip = 0, sum_water = 0;
        sum_re += out.st.fog_recomp, sum_skip += out.st.fog_skip, sum_water += out.st.fog_water;
        if (++n % 600 == 0) {
            std::fprintf(stderr, "[skyo-vr] %s mesh %llu: last 600 meshes: %s %llu prims, left as sent %llu; this mesh %u / %u; K=%.5f; land water by SKYO_VR_FOG_WATER=%d %llu (this mesh %u)\n", no_fog() ? "NO_FOG" : "FOG_FIX", static_cast<unsigned long long>(n), no_fog() ? "forced F=255" : "recomputed",
                         static_cast<unsigned long long>(sum_re), static_cast<unsigned long long>(sum_skip), out.st.fog_recomp, out.st.fog_skip, g_fog_k.load(), fog_water() ? 1 : 0, static_cast<unsigned long long>(sum_water), out.st.fog_water);
            sum_re = sum_skip = sum_water = 0;
        }
    }
    if (hud && flight && hud_mission()) hud_flush_pending(out);
    if (out.st.fullscreen_prims == 0) for (const auto &e : g_logq) log_new_item(out.field, e.first, e.second);
    g_logq.clear();
    if (hud && flight && hud_clip() && out.st.clip_prims) {
        static int logged = 0;
        static std::uint64_t last = 0;
        if (logged < 6 && (logged == 0 || out.field > last + 3000)) { ++logged, last = out.field; std::fprintf(stderr, "[skyo-hud] HUD_CLIP: field %llu: %u panel prims carry a GS scissor smaller than the field; %u of them have no pixel inside it and are dropped (SKYO_VR_HUD_CLIP=0 = drawn uncut as before)%s\n", static_cast<unsigned long long>(out.field), out.st.clip_prims, out.st.clip_dropped, minimap_owner() ? (std::string("; SKYO_VR_MINIMAP_OWNER on: ") + std::to_string(out.st.minimap_owned) + " of them carry the minimap scissor and go to the compass tile").c_str() : ""); }
    }
    if (hud && flight && hud_mission() && out.st.trick_prims) {
        static int logged = 0;
        static std::uint64_t last = 0;
        if (logged < 6 && (logged == 0 || out.field > last + 600)) { ++logged, last = out.field; std::fprintf(stderr, "[skyo-hud] TRICK_GROUP: field %llu: %u trick-letter prims kept together as one pop-up group (picture rect %.0f,%.0f-%.0f,%.0f)\n", static_cast<unsigned long long>(out.field), out.st.trick_prims, out.popup_rect[0], out.popup_rect[1], out.popup_rect[2], out.popup_rect[3]); }
    }
    if (hud && flight && hud_mission() && out.cp_seen) {
        static bool logged = false;
        if (!logged) { logged = true; std::fprintf(stderr, "[skyo-hud] CHECKPOINT: field %llu: the \"Checkpoint! n/ m\" line (%u strip / glyph prims) goes to the 'checkpoint' tile\n", static_cast<unsigned long long>(out.field), out.st.checkpoint_prims); }
    }
    if (hud && flight && !out.trick_group) settle_popup(out);
    if (hud && flight) add_fade_draws(out);
    if (hud && flight && banner_whole() && banner_tile() && tile_owner() && out.st.fullscreen_prims == 0) {   // B154: the copies for the banner's own picture (x' = (x + 320) / 2); no depth test: the picture has no HUD depth masks
        for (const Draw &d : out.banner) {
            Draw w = d;
            w.first = static_cast<std::uint32_t>(out.verts.size());
            w.key.depth_test = w.key.depth_write = 0;
            for (std::uint32_t i = 0; i < d.count; ++i) {
                Vertex v = out.verts[d.first + i];
                v.x = (v.x + 320.0f) * 0.5f;
                out.verts.push_back(v);
            }
            out.banner_wide.push_back(w);
        }
    }
    if (pause_try) {   // B78: the pause rule
        PauseSigs &ps = pause_sigs();
        std::lock_guard<std::mutex> lk(ps.m);
        if (flight) {
            g_nofit_armed = true;   // B83: a flight field ends the pause entry
            g_fitlen_armed = true;
            if (have_p1) {
                ps.flight.emplace_back(pz_sig.begin() + static_cast<std::ptrdiff_t>(pz_flare_lead), pz_sig.end()); if (ps.flight.size() > 8) ps.flight.pop_front();   // B152: without a leading flare run
                if (pz_dec) {
                    pz_desc.resize(pz_sig.size());   // (always equal; a safety)
                    ps.flightd.emplace_back(pz_desc.begin() + static_cast<std::ptrdiff_t>(pz_flare_lead), pz_desc.end()); if (ps.flightd.size() > 8) ps.flightd.pop_front();
                    ps.fmeta.field = out.field, ps.fmeta.last_p1 = last_p1, ps.fmeta.p1n = p1n, ps.fmeta.main_fbp = main_fbp, ps.fmeta.valid = true;
                }
            }
        } else {
            const std::size_t n2d = pz_rng.size();
            out.pause_n2d = static_cast<std::uint32_t>(n2d);
            const std::size_t lead = pz_flare_lead, rest = n2d - std::min(n2d, pz_flare_lead);   // B152: compared from here; `best` is a raw count again afterwards (pause_hud_n is the hud_cut of vr_bridge.cpp)
            std::size_t ui0 = n2d, dimi = n2d, best = n2d + 1;
            const char *how = "none";
            // the flight HUD's structure: the shortest of the last flight fields' sequences that is a prefix of this tail (a flight field that already carries the first prims of the overlay is longer)
            for (auto it = ps.flight.rbegin(); it != ps.flight.rend(); ++it) {
                const std::vector<std::uint64_t> &f = *it;
                if (f.empty() || f.size() >= rest) continue;
                bool pre = true;
                for (std::size_t i = 0; i < f.size() && pre; ++i) pre = f[i] == pz_sig[lead + i];
                if (pre && f.size() < best) best = f.size();
            }
            const char *fitlen_via = nullptr;
            std::size_t fitlen_hud = 0;
            if (best > n2d && skyo::opt::pause_fit_len() && !ps.flight.empty()) {   // B84 (SKYO_PAUSE_FIT_LEN): no prefix: the newest stored HUD length, if the rest of the tail is what the pause UI looked like before
                std::size_t L = 0;
                for (auto it = ps.flight.rbegin(); it != ps.flight.rend(); ++it) if (!it->empty() && it->size() < rest) { L = it->size(); break; }
                if (L > 0) {
                    const std::vector<std::uint64_t> &last = ps.flight.back();
                    bool m1 = last.size() > L && last.size() - L == rest - L;
                    for (std::size_t i = L; m1 && i < rest; ++i) m1 = last[i] == pz_sig[lead + i];
                    bool m2 = !ps.ui_sigs.empty() && ps.ui_sigs.size() == rest - L;
                    for (std::size_t i = 0; m2 && i < ps.ui_sigs.size(); ++i) m2 = ps.ui_sigs[i] == pz_sig[lead + L + i];
                    if (m1 || m2) best = L, fitlen_via = m1 ? "n-1" : "ui_sigs", fitlen_hud = L;
                }
            }
            if (best <= n2d) {
                best += lead, fitlen_hud += fitlen_via ? lead : 0;
                static std::uint64_t lead_log = 0;
                if (lead && (!lead_log || out.field >= lead_log + 120)) { lead_log = out.field; std::fprintf(stderr, "[skyo-pause] field %llu: %zu flare prim(s) at the front of the pause tail left out of the comparison (SKYO_PAUSE_SKIP_FLARE); HUD %zu\n", static_cast<unsigned long long>(out.field), lead, best); }
            }
            const std::size_t from = best <= n2d ? best : 0;   // a dim sprite inside the HUD itself (a full-field black one is there in a mission HUD too) does not count
            for (std::size_t i = from; i < n2d; ++i) if (pz_rng[i].dim) { dimi = i; break; }
            if (dimi < n2d && best <= n2d) {   // rule A: a dim sprite after the HUD: the pause UI is everything after it
                ui0 = dimi + 1, how = "A (after the dim sprite that follows the HUD)", out.pause_dim_found = true, out.pause_hud_n = static_cast<std::uint32_t>(best);
            } else if (best <= n2d) {          // rule B: the 2D tail beyond the structure of the flight HUD
                ui0 = best, how = "B (beyond the flight HUD's structure)", out.pause_hud_n = static_cast<std::uint32_t>(best);
            }
            if (ui0 < n2d && n2d - ui0 <= skyo::opt::pause_ui_max() && ui0 > 0) {
                out.pause_valid = true, out.pause_nui = static_cast<std::uint32_t>(n2d - ui0);
                if (fitlen_via) {
                    if (g_fitlen_armed) { g_fitlen_armed = false; std::fprintf(stderr, "[skyo-pause] FIT_LEN applied hud=%zu ui=%zu via=%s field %llu\n", fitlen_hud, n2d - ui0, fitlen_via, static_cast<unsigned long long>(out.field)); }
                } else if (pz_dec) {   // B84: remember the pause UI of a normal fit
                    ps.ui_sigs.assign(pz_sig.begin() + ui0, pz_sig.begin() + n2d);
                    pz_desc.resize(n2d);
                    ps.ui_desc.assign(pz_desc.begin() + ui0, pz_desc.begin() + n2d);
                }
                std::vector<std::pair<std::uint32_t, std::uint32_t>> ui, dm;
                for (std::size_t i = ui0; i < n2d; ++i) if (pz_rng[i].v1 > pz_rng[i].v0) ui.push_back({pz_rng[i].v0, pz_rng[i].v1});
                if (dimi < n2d) dm.push_back({pz_rng[dimi].v0, pz_rng[dimi].v1});
                auto slice = [&](const std::vector<std::pair<std::uint32_t, std::uint32_t>> &rg, std::vector<Draw> &dst) {
                    for (const Draw &d : out.panel)
                        for (const auto &r : rg) {
                            const std::uint32_t lo = std::max(d.first, r.first), hi = std::min(d.first + d.count, r.second);
                            if (lo < hi) { Draw s = d; s.first = lo, s.count = hi - lo; dst.push_back(s); }
                        }
                };
                slice(ui, out.pause_ui), slice(dm, out.pause_dim);
            }
            {   // B83 (SKYO_PAUSE_NOFIT_LOG=0 = silent): a pause field with no fit leaves a trace, once per pause entry (the game's old screen shows in VR then, FAULT 40). The rule itself is unchanged.
                bool &armed = g_nofit_armed;
                static std::uint64_t nofit_n = 0;
                const bool in_pause = skyo::opt::g_ctx.load() == skyo::opt::kCtxPause;
                if (!in_pause) armed = true;
                if (!out.pause_valid) { ++nofit_n; if (in_pause && armed && skyo::opt::pause_nofit_log()) {
                    armed = false;
                    const char *why = best > n2d ? (ps.flight.empty() ? "no prefix (no flight field seen before this pause)" : "no prefix (no flight HUD sequence is a proper prefix of the tail)")
                                    : ui0 >= n2d ? "ui0>=tail (nothing after the HUD / dim sprite)" : ui0 == 0 ? "ui0=0" : n2d - ui0 > skyo::opt::pause_ui_max() ? (skyo::opt::flat_mode() ? "ui>limit (SKYO_PAUSE_UI_MAX)" : "ui>limit (SKYO_PAUSE_UI_MAX_VR)") : "other";
                    std::fprintf(stderr, "[skyo-pause] NO-FIT field %llu reason=%s (limit %zu) hud_len=%s%zu tail_len=%zu rule=%s dim_at=%s%zu ui0=%zu ui=%zu PATH1=%u nofit_fields_total=%llu lengths=[", static_cast<unsigned long long>(out.field), why, skyo::opt::pause_ui_max(),
                                 best <= n2d ? "" : "none/", best <= n2d ? best : static_cast<std::size_t>(0), n2d, how, dimi < n2d ? "" : "none/", dimi < n2d ? dimi : static_cast<std::size_t>(0), ui0, ui0 <= n2d ? n2d - ui0 : static_cast<std::size_t>(0), p1n, static_cast<unsigned long long>(nofit_n));
                    for (std::size_t i = 0; i < ps.flight.size(); ++i) std::fprintf(stderr, "%s%zu", i ? "," : "", ps.flight[i].size());
                    std::fprintf(stderr, "]\n");
                    if (pz_dec && pz_desc.size() == n2d && ps.flightd.size() == ps.flight.size()) nofit_diff(out.field, ps, std::vector<std::uint64_t>(pz_sig.begin() + static_cast<std::ptrdiff_t>(lead), pz_sig.end()), std::vector<PDesc>(pz_desc.begin() + static_cast<std::ptrdiff_t>(lead), pz_desc.end()), last_p1, p1n, main_fbp); } }
            }
            static std::uint64_t last_log = 0;
            static bool last_ok = false;
            if (skyo::opt::pause_log() && (skyo::opt::g_ctx.load() == skyo::opt::kCtxPause || out.pause_valid) && (out.field >= last_log + 20 || last_ok != out.pause_valid)) {
                last_log = out.field, last_ok = out.pause_valid;
                std::fprintf(stderr, "[skyo-pause] mesh field %llu: PATH1 prims %u, 2D prims after the last one %zu, rule %s -> %s: HUD %u + pause UI %u prims (dim sprite %s, alpha 0x%02x); flight HUD structures kept %zu, lengths", static_cast<unsigned long long>(out.field), p1n, n2d, how, out.pause_valid ? "VALID" : "no rule applies (fallback to the game's picture)",
                             out.pause_hud_n, out.pause_nui, out.pause_dim_found ? "FOUND" : "none", static_cast<unsigned>(out.pause_dim_a), ps.flight.size());
                for (const auto &f : ps.flight) std::fprintf(stderr, " %zu", f.size());
                std::fprintf(stderr, "\n");
            }
        }
    }
    else if (hud && !flight && skyo::opt::pause_ours_on() && skyo::opt::pause_nofit_log() && skyo::opt::g_ctx.load() == skyo::opt::kCtxPause) {   // B83: the rule was not even tried in a pause (once per pause entry)
        if (g_nofit_armed) { g_nofit_armed = false;
            std::fprintf(stderr, "[skyo-pause] NO-FIT field %llu reason=not tried (PATH1 prims %u < 200 or none seen: p1n>=200=%d have_p1=%d lbq.on=%d)\n", static_cast<unsigned long long>(out.field), p1n, p1n >= 200 ? 1 : 0, have_p1 ? 1 : 0, lbq.on ? 1 : 0); }
    }
    out.built_ns = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - t0).count());
}

}  // namespace skyovr

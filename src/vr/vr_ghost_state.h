// B113 ghost prototype (docs\SPEEDRUN.md "Ghost replays"): the part the renderer needs. No operating-system declarations (vr_render.cpp includes this after <windows.h>).
// The game thread (vr_ghost.h, one call per game field) publishes the ghost's pose for each field; the renderer reads the pose of the field a mesh belongs to.
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>

#include "vr_speedrun_state.h"   // env_on / env_int

namespace skyo {
namespace ghost {

// SKYO_GHOST=1 (default 0): record the player's plane per mission frame, save the best run per (stage, mode, aircraft), draw it as a ghost (flat chase views).
// B114: live: the PC OPTIONS page SPEEDRUN (key SKYO_GHOST) changes it (vr_bridge.cpp opt_bridge_apply -> set_on); the real environment (launcher -Ghost) gives the start value.
inline std::atomic<int> &on_atom() { static std::atomic<int> a{-1}; return a; }
inline bool on() { int v = on_atom().load(); if (v < 0) { v = spd::env_on("SKYO_GHOST") ? 1 : 0; on_atom().store(v); } return v != 0; }
inline void set_on(bool b) { on(); on_atom().store(b ? 1 : 0); }
// B114: the ghost of the current / last flight (published at the flight start by vr_ghost.h; read by the timer panel and the NEW RECORD test)
inline std::atomic<bool> g_info_loaded{false};
inline std::atomic<std::uint32_t> g_info_clear{0};   // its clear time (frames, 1/60 s)
// B115 SKYO_GHOST_LIBRARY (default 1; 0 = B114: one fastest file per key, saved only when faster): one file per cleared flight in saves\ghosts\levels (vr_ghost_lib.h), the raced ghost chosen in the menu (selected.ini)
inline bool library_on() { static const bool v = !spd::env_is0("SKYO_GHOST_LIBRARY"); return v; }
inline std::atomic<std::uint32_t> g_info_fastest{0};   // B115: the fastest ghost's clear time of the mission + aircraft (0 = none); g_info_clear is the RACED ghost's (the same unless one was chosen)
inline std::atomic<bool> g_info_other{false};          // B115: the raced ghost is not the fastest (chosen in the menu)
// SKYO_GHOST_ALPHA (percent, default 100): prototype = opaque only; the value is read and logged (a translucent pass needs its own blend pipeline).
inline int alpha_pct() { static const int v = [] { int p = spd::env_int("SKYO_GHOST_ALPHA", 100); return p < 5 ? 5 : p > 100 ? 100 : p; }(); return v; }
// B122 switches (docs\SPEEDRUN.md):
// SKYO_GHOST_VR (default 1; 0 = as B121: the ghost is not drawn in the VR build); SKYO_GHOST_ALL_VIEWS (default 1; 0 = the first-person / cockpit view draws no ghost, as before);
// SKYO_GHOST_FADE (default 1; 0 = as B121: opaque, hard cut at SKYO_GHOST_NEAR_M, default 15); SKYO_GHOST_FADE_NEAR_M (default 8) / SKYO_GHOST_FADE_FAR_M (default 30), game metres from the viewer:
// the ghost is invisible at or below _NEAR_M, fully visible at or beyond _FAR_M, smoothstep alpha in between.
inline bool vr_on() { static const bool v = !spd::env_is0("SKYO_GHOST_VR"); return v; }
inline bool all_views() { static const bool v = !spd::env_is0("SKYO_GHOST_ALL_VIEWS"); return v; }
inline bool fade_on() { static const bool v = !spd::env_is0("SKYO_GHOST_FADE"); return v; }
inline double env_d(const char *n, double def) { const char *e = std::getenv(n); return e && *e ? std::atof(e) : def; }
inline double fade_near_m() { static const double v = env_d("SKYO_GHOST_FADE_NEAR_M", 8.0); return v; }
inline double fade_far_m() { static const double v = [] { const double f = env_d("SKYO_GHOST_FADE_FAR_M", 30.0); return f > fade_near_m() ? f : fade_near_m() + 0.01; }(); return v; }
// SKYO_GHOST_NEAR_M: a HARD cut-off, the ghost is not drawn while it is closer than this (game metres). Unset: 15 with the fade off (B121), none with the fade on (the fade does the job); set: always applies.
inline bool near_set() { static const bool v = [] { const char *e = std::getenv("SKYO_GHOST_NEAR_M"); return e && *e; }(); return v; }
inline double near_m() { static const double v = [] { const char *e = std::getenv("SKYO_GHOST_NEAR_M"); return e && *e ? std::atof(e) : (fade_on() ? 0.0 : 15.0); }(); return v; }
// the ghost's alpha at `dist` game metres from the viewer (1 = opaque; with the fade off: 1 beyond near_m(), else 0)
inline float fade_alpha(double dist) {
    if (dist < near_m()) return 0.0f;
    if (!fade_on()) return 1.0f;
    const double t = (dist - fade_near_m()) / (fade_far_m() - fade_near_m());
    if (t <= 0.0) return 0.0f;
    if (t >= 1.0) return 1.0f;
    return static_cast<float>(t * t * (3.0 - 2.0 * t));
}
// B122: first person with SKYO_VR_SHOW_PLANE=0 (flat default): the game draws no own aircraft there, so there would be nothing to draw a ghost from. While a ghost is loaded the bridge lets the game draw the aircraft
// (the show-plane word is cleared, like SKYO_VR_SHOW_PLANE=1) and the renderer leaves the player's own aircraft prims out of the normal pass (only the ghost pass draws them).
inline bool plane_wanted() { return on() && all_views() && g_info_loaded.load(); }
// SKYO_GHOST_TEST_OFFSET="x,y,z" (test aid, game metres in the GHOST PLANE's own axes: x = right (side), y = down, z = nose; default none): added to the ghost's position so that it can be seen beside the plane
inline bool test_offset(double o[3]) {
    static int st = -1;
    static double v[3] = {};
    if (st < 0) {
        st = 0;
        if (const char *e = std::getenv("SKYO_GHOST_TEST_OFFSET")) if (*e && std::sscanf(e, "%lf,%lf,%lf", &v[0], &v[1], &v[2]) == 3) st = 1;
    }
    for (int i = 0; i < 3; ++i) o[i] = v[i];
    return st == 1;
}

struct Pose {
    std::uint64_t frame = ~0ull;   // the game vblank the pose was published at (= mesh field + 1)
    bool valid = false;            // false: no ghost to draw at this field (none loaded, before its start, after its end, demo, no flight)
    double pos[3] = {};            // game metres, world axes (Y down), like SkyoVrCamera.own_pos
    float att[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // rows side, down, nose in world axes, like SkyoVrCamera.own_att
};
namespace detail {
inline std::mutex &m() { static std::mutex *x = new std::mutex; return *x; }
inline Pose *ring() { static Pose *r = new Pose[16]; return r; }
}   // namespace detail
inline void publish(const Pose &p) { std::lock_guard<std::mutex> l(detail::m()); detail::ring()[p.frame & 15u] = p; }
// the pose published at vblank `frame` exactly (false: none, or not valid)
inline bool get(std::uint64_t frame, Pose &out) {
    std::lock_guard<std::mutex> l(detail::m());
    const Pose &p = detail::ring()[frame & 15u];
    if (p.frame != frame || !p.valid) return false;
    out = p;
    return true;
}
// the ghost at the history's field coordinate phi (field F = vblank F + 1): what the smoothing samples the player at, so that the ghost and the player are drawn at the same time (interpolated between two fields,
// extrapolated from the two before when the newer one is not there yet)
inline bool get_at(double phi, Pose &out) {
    if (phi < 1.0) return false;
    const std::uint64_t A = static_cast<std::uint64_t>(phi);
    const double r = phi - static_cast<double>(A);
    Pose pa, pb, pz;
    if (!get(A + 1, pa)) return false;
    double k;
    const Pose *q;
    if (r <= 1e-9) { out = pa; return true; }
    if (get(A + 2, pb)) q = &pb, k = r;
    else if (A >= 1 && get(A, pz)) q = &pz, k = -r;   // extrapolate: pa + r * (pa - pz)
    else return false;
    out = pa;
    for (int i = 0; i < 3; ++i) out.pos[i] = pa.pos[i] + (k > 0 ? k * (q->pos[i] - pa.pos[i]) : -k * (pa.pos[i] - q->pos[i]));
    double a[9];
    for (int i = 0; i < 9; ++i) a[i] = pa.att[i] + (k > 0 ? k * (q->att[i] - pa.att[i]) : -k * (pa.att[i] - q->att[i]));
    for (int i = 0; i < 3; ++i) {   // rows back to orthonormal (Gram-Schmidt)
        for (int j = 0; j < i; ++j) {
            const double d = a[i * 3] * a[j * 3] + a[i * 3 + 1] * a[j * 3 + 1] + a[i * 3 + 2] * a[j * 3 + 2];
            for (int c = 0; c < 3; ++c) a[i * 3 + c] -= d * a[j * 3 + c];
        }
        double n = std::sqrt(a[i * 3] * a[i * 3] + a[i * 3 + 1] * a[i * 3 + 1] + a[i * 3 + 2] * a[i * 3 + 2]);
        if (n < 1e-9) n = 1.0;
        for (int c = 0; c < 3; ++c) a[i * 3 + c] /= n;
    }
    for (int i = 0; i < 9; ++i) out.att[i] = static_cast<float>(a[i]);
    return true;
}

}   // namespace ghost
}   // namespace skyo

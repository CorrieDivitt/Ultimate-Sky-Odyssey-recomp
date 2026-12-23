// B113 ghost prototype (docs\SPEEDRUN.md "Ghost replays"). Own code. The game's state words are read from PS2 RAM once per field (skyo_vr_vblank), nothing is written to the game.
//
// SKYO_GHOST=1 (default 0, independent of SKYO_SPEEDRUN):
//  record   every non-demo flight (demo flag 0x283F80 == 0): each time the mission timer 0x283F00 (1/60 s) advances, the player's plane pose (position 0x457240/248/250 as s64 / 32768 game metres,
//           attitude matrix 0x4572C0, rows side / down / nose in world axes: the same words as SkyoVrCamera.own_pos / own_att) is stored for that timer value.
//  key      stage 0x282EA4, game mode 0x283F7C, aircraft 0x283F24, read when the flight starts (timer 0 -> nonzero, or the timer goes down = RETRY).
//  save     on a clear (0x283FBC 0 -> bit 0 set) when the flight had no quick load and its timer is lower than the stored ghost's clear time (or none exists): <dir>\stage<S>_mode<M>_plane<A>.ghost
//           (written once at the clear, through a temp file and a rename). <dir> = SKYO_GHOST_DIR, default <memory card folder>\ghosts (saves\ghosts).
//  play     at flight start the ghost of the key is loaded; every field the pose for the current timer value is looked up (interpolated between stored samples) and published (vr_ghost_state.h);
//           nothing before the first or after the last stored timer value (the ghost is hidden then).
// File format (little endian, version 1): header 32 bytes { char magic[4] = "SKYG"; u32 version = 1; u32 stage; u32 mode; i32 aircraft; u32 count; u32 clear_timer (frames, 1/60 s); u32 reserved = 0 },
//           then count x 52-byte samples { u32 timer; f32 pos[3] (game metres, world axes, Y down); f32 att[9] (row-major, rows side / down / nose in world axes) }, strictly increasing timer.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "vr_ghost_lib.h"     // B115 the ghost library (one file per cleared flight, menu list, selection)
#include "vr_ghost_state.h"
#include "vr_speedrun.h"   // detail::ini_path() (the memory card folder)
#include "vr_cheat.h"     // B149: no ghost while the Adventure Sports Model cheat is on

namespace skyo {
namespace ghost {

struct Samp {
    std::uint32_t t = 0;
    float pos[3] = {};
    float att[9] = {};
};
struct File {
    std::uint32_t stage = 0, mode = 0, count = 0, clear = 0;
    std::int32_t plane = 0;
    std::vector<Samp> v;
};
namespace detail {
inline std::string dir() {
    static const std::string d = [] {
        if (const char *e = std::getenv("SKYO_GHOST_DIR")) if (*e) return std::string(e);
        std::string p = spd::detail::ini_path();   // <memory card folder>\skyo_speedrun.ini
        const std::size_t k = p.find_last_of("\\/");
        return (k == std::string::npos ? std::string("saves\\") : p.substr(0, k + 1)) + "ghosts";
    }();
    return d;
}
inline std::string path_for(std::uint32_t stage, std::uint32_t mode, std::int32_t plane) {
    char b[96];
    std::snprintf(b, sizeof b, "stage%u_mode%u_plane%d.ghost", stage, mode, plane);
    return dir() + "\\" + b;
}
inline bool load(const std::string &path, std::uint32_t stage, std::uint32_t mode, std::int32_t plane, File &f) {
    std::FILE *fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    unsigned char h[32];
    bool ok = std::fread(h, 1, 32, fp) == 32 && std::memcmp(h, "SKYG", 4) == 0;
    std::uint32_t w[7] = {};
    if (ok) std::memcpy(w, h + 4, 28);
    ok = ok && w[0] == 1 && w[1] == stage && w[2] == mode && static_cast<std::int32_t>(w[3]) == plane && w[4] > 0 && w[4] < 2000000u;
    if (ok) {
        f.stage = w[1], f.mode = w[2], f.plane = static_cast<std::int32_t>(w[3]), f.count = w[4], f.clear = w[5];
        f.v.assign(f.count, Samp());
        ok = std::fread(f.v.data(), sizeof(Samp), f.count, fp) == f.count;
    }
    std::fclose(fp);
    if (!ok) f = File();
    return ok;
}
inline long long save(const std::string &path, const File &f) {   // returns the file size, -1 on failure
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    const std::string tmp = path + ".tmp";
    std::FILE *fp = std::fopen(tmp.c_str(), "wb");
    if (!fp) return -1;
    unsigned char h[32] = {};
    std::memcpy(h, "SKYG", 4);
    const std::uint32_t w[7] = {1u, f.stage, f.mode, static_cast<std::uint32_t>(f.plane), static_cast<std::uint32_t>(f.v.size()), f.clear, 0u};
    std::memcpy(h + 4, w, 28);
    bool ok = std::fwrite(h, 1, 32, fp) == 32 && std::fwrite(f.v.data(), sizeof(Samp), f.v.size(), fp) == f.v.size();
    ok = (std::fclose(fp) == 0) && ok;
    if (!ok) { std::remove(tmp.c_str()); return -1; }
    std::filesystem::rename(tmp, path, ec);
    if (ec) { std::filesystem::remove(path, ec); ec.clear(); std::filesystem::rename(tmp, path, ec); }
    if (ec) return -1;
    return static_cast<long long>(32 + sizeof(Samp) * f.v.size());
}
inline void orthonormalise(float *a) {   // rows
    double r[9];
    for (int i = 0; i < 9; ++i) r[i] = a[i];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < i; ++j) {
            const double d = r[i * 3] * r[j * 3] + r[i * 3 + 1] * r[j * 3 + 1] + r[i * 3 + 2] * r[j * 3 + 2];
            for (int k = 0; k < 3; ++k) r[i * 3 + k] -= d * r[j * 3 + k];
        }
        const double n = std::sqrt(r[i * 3] * r[i * 3] + r[i * 3 + 1] * r[i * 3 + 1] + r[i * 3 + 2] * r[i * 3 + 2]);
        if (n > 1e-9) for (int k = 0; k < 3; ++k) r[i * 3 + k] /= n;
    }
    for (int i = 0; i < 9; ++i) a[i] = static_cast<float>(r[i]);
}
// the pose for timer value t (false = outside the stored range)
inline bool lookup(const std::vector<Samp> &v, std::uint32_t t, Pose &o) {
    if (v.empty() || t < v.front().t || t > v.back().t) return false;
    const auto it = std::lower_bound(v.begin(), v.end(), t, [](const Samp &s, std::uint32_t x) { return s.t < x; });
    const Samp &b = *it;
    Samp a = b;
    double r = 1.0;
    if (b.t != t && it != v.begin()) { a = *(it - 1); r = static_cast<double>(t - a.t) / static_cast<double>(b.t - a.t); }
    for (int i = 0; i < 3; ++i) o.pos[i] = a.pos[i] + r * (static_cast<double>(b.pos[i]) - a.pos[i]);
    for (int i = 0; i < 9; ++i) o.att[i] = static_cast<float>(a.att[i] + r * (static_cast<double>(b.att[i]) - a.att[i]));
    if (r != 1.0 && r != 0.0) orthonormalise(o.att);
    return true;
}
struct Eng {
    bool have = false, active = false, tainted = false, resync = false, ql_pending = false;
    std::uint32_t last_tmr = 0, last_clr = 0, ql_seen = 0, stage = 0, mode = 0;
    std::int32_t plane = 0;
    std::vector<Samp> rec;
    File ghost;                // the loaded ghost of the key (empty count = none)
    std::string ghost_path;
    std::uint64_t flight_field = 0;
    unsigned drawn_logged = 0;
};
inline Eng &eng() { static Eng e; return e; }
inline std::atomic<std::uint32_t> g_ql{0};
inline bool read_pose(const std::uint8_t *ram, Samp &s) {
    bool ok = true;
    for (int i = 0; i < 3; ++i) {
        std::int64_t v;
        std::memcpy(&v, ram + 0x457240u + 8u * i, 8);
        const double d = static_cast<double>(v) / 32768.0;
        s.pos[i] = static_cast<float>(d), ok = ok && std::isfinite(d) && std::fabs(d) < 1.0e7;
    }
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) std::memcpy(&s.att[i * 3 + j], ram + 0x4572C0u + 16u * i + 4u * j, 4), ok = ok && std::isfinite(s.att[i * 3 + j]);
    if (ok)
        for (int i = 0; i < 3; ++i) {
            const double n = std::sqrt(double(s.att[i * 3]) * s.att[i * 3] + double(s.att[i * 3 + 1]) * s.att[i * 3 + 1] + double(s.att[i * 3 + 2]) * s.att[i * 3 + 2]);
            ok = ok && std::fabs(n - 1.0) < 0.02;
        }
    return ok;
}
}   // namespace detail

inline void on_quick_load() { detail::g_ql.fetch_add(1); }
inline bool logged_once() { static bool first = true; const bool r = !first; first = false; return r; }   // B114: no "switched ON" line for the start-up

// called at every game vblank (flat and VR), after the speedrun poll
inline void poll(const std::uint8_t *ram, std::uint64_t frame) {
    static bool was_on = false;
    static bool lib_init = false;
    if (!lib_init) {   // B115 SKYO_GHOST_LIBRARY: where the library is, the one-time move of the B113 / B114 files, the first scan for the menu (a worker thread)
        lib_init = true;
        std::string ini;
        { const std::string ip = spd::detail::ini_path(); ini = ip; }
        glib::set_paths(detail::dir(), ini);
        std::fprintf(stderr, "[skyo-ghost] SKYO_GHOST_LIBRARY %s (%s); SKYO_GHOST_KEEP %d per mission + aircraft; SKYO_GHOST_NAMES %s (mission titles and aircraft names in folders, menus and logs); folder %s, speedrun file %s\n",
                     library_on() ? "ON" : "off", library_on() ? "one file per cleared flight in <folder>\\levels\\stage<SS>[_<name>]\\plane<A>[_<aircraft>]\\<date>_<time>.ghost; the raced ghost = selected.ini or the fastest" : "B114: one fastest file per key in <folder>",
                     glib::keep_n(), glib::names_on() ? "ON" : "off", detail::dir().c_str(), ini.empty() ? "(none)" : ini.c_str());
        if (library_on()) {
            const int n = glib::migrate_legacy();
            const int np = glib::migrate_plane_names();
            std::fprintf(stderr, "[skyo-ghost] aircraft folder names (B119): %s; %d plane<A> folder(s) renamed or merged to plane<A>_<name>, e.g. %s\n", glib::names_on() ? "ON" : "off (SKYO_GHOST_NAMES=0: plane<A> as before)", np, glib::plane_folder(2).c_str());
            std::fprintf(stderr, "[skyo-ghost] migration of old-layout files (stage<S>_mode<M>_plane<A>.ghost in %s): %d file(s) moved into levels\\\n", detail::dir().c_str(), n);
            glib::rescan_async("start-up");
        }
    }
    if (!on()) {   // B114: switched off in the menu: recording stops, nothing is drawn (the renderer asks on()), the loaded ghost is dropped
        if (was_on) {
            was_on = false;
            detail::Eng &e0 = detail::eng();
            std::fprintf(stderr, "[skyo-ghost] field %llu: GHOST switched OFF (menu): recording stopped (%zu samples dropped), ghost hidden\n", static_cast<unsigned long long>(frame), e0.rec.size());
            e0.active = false, e0.rec.clear(), e0.ghost = File();
            g_info_loaded.store(false), g_info_fastest.store(0), g_info_other.store(false);
        }
        return;
    }
    static bool logged = false;
    if (!logged) {
        logged = true;
        double o[3];
        const bool to = test_offset(o);
        std::fprintf(stderr, "[skyo-ghost] SKYO_GHOST ON (prototype: records the player's plane per mission frame, saves the fastest clear per stage / mode / aircraft to %s, draws it as a ghost in every view, flat and VR (B122; switches below); SKYO_GHOST_ALPHA %d %% read only)\n",
                     detail::dir().c_str(), alpha_pct());
        std::fprintf(stderr, "[skyo-ghost] B122: SKYO_GHOST_VR %s (VR build draws the ghost) | SKYO_GHOST_ALL_VIEWS %s (first person / cockpit too) | SKYO_GHOST_FADE %s: invisible within %.1f m, fully visible beyond %.1f m of the viewer (SKYO_GHOST_FADE_NEAR_M / _FAR_M, game metres, smoothstep alpha); hard cut SKYO_GHOST_NEAR_M %.1f m%s\n",
                     vr_on() ? "ON" : "off", all_views() ? "ON" : "off", fade_on() ? "ON" : "off (opaque)", fade_near_m(), fade_far_m(), near_m(), near_set() ? " (set)" : " (default)");
        if (to) std::fprintf(stderr, "[skyo-ghost] test aid SKYO_GHOST_TEST_OFFSET = %.1f,%.1f,%.1f (game metres, the ghost plane's own axes: right / down / nose) added to the ghost's position\n", o[0], o[1], o[2]);
    }
    if (!ram) return;
    auto rd = [&](std::uint32_t a) { std::uint32_t v; std::memcpy(&v, ram + a, 4); return v; };
    detail::Eng &e = detail::eng();
    const std::uint32_t stage = rd(0x282EA4), clr = rd(0x283FBC), tmr = rd(0x283F00), demo = rd(0x283F80), gmode = rd(0x283F7C);
    const std::int32_t plane = static_cast<std::int32_t>(rd(0x283F24));
    Pose pub;
    pub.frame = frame;
    if (cheat::g_sports.load()) {   // B149: a flight with the Adventure cheat is neither recorded nor raced
        if (e.active) std::fprintf(stderr, "[skyo-ghost] field %llu: Sports Model cheat: recording stopped (%zu samples dropped), no ghost\n", static_cast<unsigned long long>(frame), e.rec.size());
        e.active = false, e.rec.clear(), e.ghost = File(), e.last_tmr = tmr, e.last_clr = clr, e.have = true, e.resync = false;
        g_info_loaded.store(false), g_info_fastest.store(0), g_info_other.store(false);
        publish(pub);
        return;
    }
    const std::uint32_t ql = detail::g_ql.load();
    if (!was_on) {   // B114: switched on (start, or the menu): a flight that is already running is not recorded (it would be saved incomplete); the next flight start begins
        was_on = true;
        if (logged_once()) std::fprintf(stderr, "[skyo-ghost] field %llu: GHOST switched ON (menu): takes effect at the next flight start\n", static_cast<unsigned long long>(frame));
        e.have = false, e.active = false, e.last_tmr = tmr, e.last_clr = clr, e.ql_seen = ql, e.resync = false, e.ql_pending = false;
        e.ghost = File();
        g_info_loaded.store(false), g_info_fastest.store(0), g_info_other.store(false);
    }
    if (ql != e.ql_seen) {   // a quick load restored the timer and the clear word
        e.ql_seen = ql, e.resync = true, e.ql_pending = true;
        if (e.active && !e.tainted) { e.tainted = true; std::fprintf(stderr, "[skyo-ghost] field %llu: quick load in this flight: it will not be saved as a ghost\n", static_cast<unsigned long long>(frame)); }
    }
    if (demo != 0) {   // attract demo / replay: nothing is recorded or shown
        if (e.active) std::fprintf(stderr, "[skyo-ghost] field %llu: demo flag %u: recording stopped (%zu samples dropped)\n", static_cast<unsigned long long>(frame), demo, e.rec.size());
        e.active = false, e.last_tmr = 0, e.last_clr = clr, e.have = true, e.resync = false;
        publish(pub);
        return;
    }
    // flight start: the timer leaves 0, or goes down (RETRY)
    if (tmr != 0 && (e.last_tmr == 0 || tmr < e.last_tmr) && !(e.have && e.active && e.resync)) {
        e.rec.clear();
        e.active = true, e.tainted = e.ql_pending, e.stage = stage, e.mode = gmode, e.plane = plane, e.flight_field = frame, e.drawn_logged = 0;
        e.ghost = File();
        glib::Pick pk;
        if (library_on()) {   // B115: the selected ghost (selected.ini), else the fastest; header reads of this stage's folders only, here at the flight start
            pk = glib::pick(stage, gmode, plane);
            e.ghost_path = pk.any ? pk.path : std::string();
            if (pk.fell_back) std::fprintf(stderr, "[skyo-ghost] field %llu: the selected ghost %s of %s is gone: falling back to the fastest\n", static_cast<unsigned long long>(frame), pk.sel_file.c_str(), glib::key_of(stage, gmode, plane).c_str());
        } else e.ghost_path = detail::path_for(stage, gmode, plane);
        const bool got = !e.ghost_path.empty() && detail::load(e.ghost_path, stage, gmode, plane, e.ghost);
        std::fprintf(stderr, "[skyo-ghost] field %llu: record start: stage %u, %s, game mode %u (key stage%u_mode%u_plane%d), timer %u%s; ghost: %s\n", static_cast<unsigned long long>(frame), stage, glib::plane_log(plane).c_str(), gmode, stage, gmode, plane, tmr,
                     e.tainted ? ", quick-loaded (will not be saved)" : "", got ? "loaded" : "none");
        g_info_loaded.store(got), g_info_clear.store(got ? e.ghost.clear : 0u);   // B114: the timer panel's ghost time
        g_info_fastest.store(library_on() && pk.any ? pk.fastest : (got ? e.ghost.clear : 0u)), g_info_other.store(got && pk.not_fastest);   // B115
        if (got) std::fprintf(stderr, "[skyo-ghost] ghost loaded: %s, %u samples (timer %u .. %u), clear time %s (timer %u)%s\n", e.ghost_path.c_str(), e.ghost.count, e.ghost.v.front().t, e.ghost.v.back().t, spd::fmt_il(e.ghost.clear).c_str(), e.ghost.clear,
                              pk.not_fastest ? (std::string(", CHOSEN in the menu (the fastest is ") + spd::fmt_il(pk.fastest) + ")").c_str() : library_on() ? ", the fastest (no other chosen)" : "");
    }
    if (tmr == 0 && e.last_tmr != 0) e.active = false;   // the timer was zeroed: back in a menu / briefing
    if (e.active && tmr != 0 && (e.rec.empty() || tmr > e.rec.back().t)) {
        Samp s;
        s.t = tmr;
        if (detail::read_pose(ram, s)) e.rec.push_back(s);
    }
    // a clear: 0 -> bit 0 set
    if (e.have && !e.resync && e.last_clr == 0 && (clr & 1u) && e.active) {
        e.active = false;
        if (e.rec.empty()) std::fprintf(stderr, "[skyo-ghost] field %llu: clear with no samples recorded: nothing saved\n", static_cast<unsigned long long>(frame));
        else if (e.tainted) std::fprintf(stderr, "[skyo-ghost] field %llu: clear at timer %u (%s): not saved (a quick load was used in this flight)\n", static_cast<unsigned long long>(frame), tmr, spd::fmt_il(tmr).c_str());
        else if (!library_on() && e.ghost.count && e.ghost.clear <= tmr) std::fprintf(stderr, "[skyo-ghost] field %llu: clear at timer %u (%s): kept the stored ghost (%s, timer %u is faster or equal): %s\n", static_cast<unsigned long long>(frame), tmr, spd::fmt_il(tmr).c_str(), spd::fmt_il(e.ghost.clear).c_str(), e.ghost.clear, e.ghost_path.c_str());
        else {
            File f;
            f.stage = e.stage, f.mode = e.mode, f.plane = e.plane, f.clear = tmr, f.v = e.rec, f.count = static_cast<std::uint32_t>(f.v.size());
            const std::string sp = library_on() ? glib::new_path(e.stage, e.mode, e.plane, tmr) : e.ghost_path;
            const long long sz = detail::save(sp, f);
            if (sz < 0) std::fprintf(stderr, "[skyo-ghost] field %llu: clear at timer %u: SAVE FAILED: %s\n", static_cast<unsigned long long>(frame), tmr, sp.c_str());
            else if (!library_on()) std::fprintf(stderr, "[skyo-ghost] field %llu: clear at timer %u (%s): saved %s, %zu samples, %lld bytes%s\n", static_cast<unsigned long long>(frame), tmr, spd::fmt_il(tmr).c_str(), sp.c_str(), f.v.size(), sz,
                              e.ghost.count ? " (faster than the old ghost)" : " (first ghost for this key)");
            else {
                const std::uint32_t fastest = g_info_fastest.load();
                std::fprintf(stderr, "[skyo-ghost] field %llu: clear at timer %u (%s): saved %s, %zu samples, %lld bytes (%s)\n", static_cast<unsigned long long>(frame), tmr, spd::fmt_il(tmr).c_str(), sp.c_str(), f.v.size(), sz,
                             fastest == 0 ? "first ghost of this mission + aircraft" : tmr < fastest ? "the new fastest" : "not the fastest: kept in the library");
                glib::prune(e.stage, e.mode, e.plane, glib::keep_n());
                glib::rescan_async("after a save");
            }
        }
    }
    e.resync = false;
    e.ql_pending = e.ql_pending && !e.active;   // consumed by the flight start
    e.last_clr = clr, e.last_tmr = tmr, e.have = true;
    // playback: the pose for the current timer value
    if (tmr != 0 && e.ghost.count && detail::lookup(e.ghost.v, tmr, pub)) {
        double o[3];
        if (test_offset(o)) for (int i = 0; i < 3; ++i) pub.pos[i] += o[0] * pub.att[0 + i] + o[1] * pub.att[3 + i] + o[2] * pub.att[6 + i];   // offset in the ghost plane's own axes (rows side / down / nose)
        pub.valid = true;
    }
    publish(pub);
}

}   // namespace ghost
}   // namespace skyo

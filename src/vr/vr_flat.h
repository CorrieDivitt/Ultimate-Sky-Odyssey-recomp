// Sky Odyssey flat-screen mode (SKYO_FLAT=1, docs\FLAT_MODE.md): everything here is plain C++ with no Vulkan and no OpenXR, so tools\flat_test.cpp can check it on its own.
//   - Settings: the ONE settings object. Every flat-mode setting is read here, once, from SKYO_FLAT_* variables (a menu can fill the same struct later).
//   - view_half_tan / fit_rect / place_tile: the camera and HUD geometry.
//   - Gate: which picture is shown (ours in flight, PNR's everywhere else), with the debounce of the flight flag.
//   - Mailbox: PNR's finished picture from the window thread to the render thread without ever blocking either.
//   - SkipHist: per game field, whether the GS emulation may skip the world prims (SKYO_VR_SKIP_GS3D), and the check that a PNR picture was drawn with 3D.
#ifndef SKYO_VR_FLAT_H
#define SKYO_VR_FLAT_H

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "vr_next.h"

namespace skyovr {
namespace flat {

inline const char *envs(const char *n) { const char *v = std::getenv(n); return v && *v ? v : nullptr; }
inline double envd(const char *n, double d) { const char *v = envs(n); return v ? std::atof(v) : d; }
inline bool envb(const char *n, bool d) { const char *v = envs(n); return v ? !(v[0] == '0' && !v[1]) : d; }
// "16:9" or "1.7778" -> 1.7778; 0 / unset -> d
inline double env_aspect(const char *n, double d) {
    const char *v = envs(n);
    if (!v) return d;
    const char *c = std::strchr(v, ':');
    if (c) { const double a = std::atof(v), b = std::atof(c + 1); return a > 0 && b > 0 ? a / b : d; }
    const double x = std::atof(v);
    return x > 0 ? x : 0.0;
}

// ---- the settings object (docs\FLAT_MODE.md has the table). A menu would write the same struct; environment variables win for tests.
struct Settings {
    bool on = false;              // SKYO_FLAT=1
    int win_w = 1600, win_h = 900;   // SKYO_FLAT_W / SKYO_FLAT_H: the window at start (windowed; F11 = borderless, any size afterwards)
    double fov = 1.0;             // SKYO_FLAT_FOV: multiplier of the view's half angles (tangents); 1 = the original vertical angle, wider to the sides
    double scale = 1.0;           // SKYO_FLAT_SCALE: render size / window size (1.5 = supersampled, 0.7 = cheaper)
    int msaa = 8;                 // SKYO_FLAT_MSAA: 1 / 2 / 4 / 8 (the device's best not above it)
    double aniso = 16.0;          // SKYO_FLAT_ANISO: 0 or 1 = off
    bool vsync = true;            // SKYO_FLAT_VSYNC: 1 = FIFO (tied to the screen's refresh), 0 = mailbox / immediate (unlocked, optionally limited)
    double limit_hz = 0.0;        // SKYO_FLAT_LIMIT: frame limiter in Hz when vsync is 0 (0 = none)
    double hud_scale = 1.0;       // SKYO_FLAT_HUD_SCALE: HUD size relative to the window height (1 = as the original fills a 4:3 screen's height)
    bool hud_edge = SKYO_FLAT4_BUILD_ON;   // SKYO_FLAT_HUD_EDGE (skyo_flat4: 1): the side gauges go to the window's edges at any shape (SKYO_FLAT_HUD_SAFE default 0), groups by tile name, the pop-up's group latched; 0 = the skyo_flat3 placement
    double hud_safe = 16.0 / 9.0; // SKYO_FLAT_HUD_SAFE: the widest picture the gauges may spread over ("16:9", "21:9", 0 = the window's edges); default 16:9, or 0 with hud_edge
    double cull_margin_deg = SKYO_FLAT4_BUILD_ON ? 25.0 : 10.0; // SKYO_FLAT_CULL_MARGIN: extra angle (each side) the game's own culling is widened by beyond the view (kept under the GS range cap: half angle + margin <= 76 deg); skyo_flat4b: 25 (was 10)
    double cull_margin_v_deg = SKYO_FLAT4_BUILD_ON ? 35.0 : -1.0; // SKYO_FLAT_CULL_MARGIN_V: the same for the top and bottom (< 0 = as the sides); skyo_flat4b: 35. The smoothed camera sits behind the newest field's camera (87 m/s x ~50 ms) and the ground a low aircraft sees at the bottom edge was outside the game's clip: a wedge of sea in the runway (fault 22)
    bool validate = false;        // SKYO_FLAT_VALIDATE=1: Vulkan validation layer on (errors counted and printed)
    int enter_n = 6, leave_n = 4; // SKYO_FLAT_ENTER / SKYO_FLAT_LEAVE: consecutive flight / non-flight fields before the hand-over (a 3-field flicker of the flight flag is ignored)
    int warm = 3;                 // SKYO_FLAT_WARM: our pictures shown before the GS emulation is allowed to skip its 3D (SKYO_VR_SKIP_GS3D)
    int margin = 3;               // SKYO_FLAT_MARGIN: fields after the gate is released before a PNR picture counts as complete
    const char *dump_dir = nullptr;      // SKYO_FLAT_DUMP=<dir>: presented pictures around each hand-over, and at SKYO_FLAT_DUMP_FIELDS / SKYO_FLAT_DUMP_EVERY (test only)
    const char *dump_fields = nullptr;
    int dump_every = 0;
    bool gate_log = true;         // SKYO_FLAT_GATE_LOG=0: no per-hand-over lines
    static const Settings &get() {
        static const Settings s = [] {
            Settings x;
            const char *f = envs("SKYO_FLAT");
            x.on = f && !(f[0] == '0' && !f[1]);
            x.win_w = (int)envd("SKYO_FLAT_W", 1600), x.win_h = (int)envd("SKYO_FLAT_H", 900);
            if (x.win_w < 320) x.win_w = 320;
            if (x.win_h < 240) x.win_h = 240;
            x.fov = std::clamp(envd("SKYO_FLAT_FOV", 1.0), 0.25, 3.0);
            x.scale = std::clamp(envd("SKYO_FLAT_SCALE", 1.0), 0.25, 4.0);
            x.msaa = std::clamp((int)envd("SKYO_FLAT_MSAA", 8), 1, 8);
            x.aniso = std::clamp(envd("SKYO_FLAT_ANISO", 16.0), 0.0, 16.0);
            x.vsync = envb("SKYO_FLAT_VSYNC", true);
            x.limit_hz = std::max(0.0, envd("SKYO_FLAT_LIMIT", 0.0));
            x.hud_scale = std::clamp(envd("SKYO_FLAT_HUD_SCALE", 1.0), 0.2, 2.0);
            x.hud_edge = envb("SKYO_FLAT_HUD_EDGE", SKYO_FLAT4_BUILD_ON);
            x.hud_safe = env_aspect("SKYO_FLAT_HUD_SAFE", x.hud_edge ? 0.0 : 16.0 / 9.0);
            x.cull_margin_deg = std::clamp(envd("SKYO_FLAT_CULL_MARGIN", x.cull_margin_deg), 0.0, 40.0);
            x.cull_margin_v_deg = std::clamp(envd("SKYO_FLAT_CULL_MARGIN_V", x.cull_margin_v_deg), -1.0, 60.0);
            x.validate = envb("SKYO_FLAT_VALIDATE", false);
            x.enter_n = std::clamp((int)envd("SKYO_FLAT_ENTER", 6), 1, 60), x.leave_n = std::clamp((int)envd("SKYO_FLAT_LEAVE", 4), 1, 60);
            x.warm = std::clamp((int)envd("SKYO_FLAT_WARM", 3), 0, 60), x.margin = std::clamp((int)envd("SKYO_FLAT_MARGIN", 3), 0, 30);
            x.dump_dir = envs("SKYO_FLAT_DUMP"), x.dump_fields = envs("SKYO_FLAT_DUMP_FIELDS"), x.dump_every = (int)envd("SKYO_FLAT_DUMP_EVERY", 0);
            x.gate_log = envb("SKYO_FLAT_GATE_LOG", true);
            return x;
        }();
        return s;
    }
};

// ---- camera: the game draws 224 field lines (112 above and below the centre) with focal length fy (GS pixels per unit y / z) = 211.5 stock, so the original
// vertical half angle is atan(112 / fy) = 27.9 deg (55.8 total). The flat view keeps it and adds to the sides: half width = half height x window aspect.
inline double view_half_tan_v(double fy, double fov_mult) { return (fy > 1.0 ? 112.0 / fy : 112.0 / 211.5) * fov_mult; }
inline double view_half_tan_h(double fy, double fov_mult, double aspect) { return view_half_tan_v(fy, fov_mult) * aspect; }

// ---- the right-stick camera in flat mode (skyo_flat4; docs\FLAT_MODE.md). Settings only: the maths and the state are in vr_bridge.cpp.
//   SKYO_FLAT_STICK: unset / 1 = the flat mapping, 0 = off, vr = exactly the VR mapping (left / right = camera height, up / down = distance, first person: forward and up trims).
//   Flat mapping: outside views: stick left / right = orbit round the aircraft, up / down = camera up / down round it, L3 held + up / down = distance. First person: the stick looks around (limited), back to straight ahead when released.
//   R3 = back to the game's own view at once. Only in the skyo_flat4 build with SKYO_FLAT=1; every other build has mode 0 (the VR rig as it is, off by SKYO_VR_STICK_CAM=0 in flat).
struct StickCfg {
    int mode = 0;                       // 0 = not this feature, 1 = flat mapping, 2 = the VR mapping (SKYO_FLAT_STICK=vr); the feature is OFF when SKYO_FLAT_STICK=0 (mode 0 and SKYO_VR_STICK_CAM=0)
    bool off = false;                   // SKYO_FLAT_STICK=0
    bool inv_x = false, inv_y = false;  // SKYO_FLAT_STICK_INVERT_X / _Y
    double speed = 1.0;                 // SKYO_FLAT_STICK_SPEED: multiplies the three rates below and the first-person return
    double orbit_deg_s = 100.0;         // SKYO_FLAT_STICK_ORBIT_DEG_S: orbit at full deflection
    double elev_deg_s = 55.0;           // SKYO_FLAT_STICK_ELEV_DEG_S: camera up / down round the aircraft at full deflection
    double elev_max_deg = 75.0;         // SKYO_FLAT_STICK_ELEV_MAX: the camera's angle above / below the aircraft stays within this (never straight up or down)
    double dist_rate = 0.8;             // SKYO_FLAT_STICK_DIST_RATE: e-folds per second of the distance at full deflection (L3 + stick up / down)
    double dist_min = 0.4, dist_max = 4.0;   // SKYO_FLAT_STICK_DIST_MIN / _MAX: the distance factor against the game's own
    double look_yaw_deg = 110.0, look_pitch_deg = 65.0;   // SKYO_FLAT_STICK_LOOK_YAW / _LOOK_PITCH: first person, the angle at full deflection (the limit)
    double look_tau = 0.10;             // SKYO_FLAT_STICK_LOOK_TAU: seconds the look angle takes to follow the stick (and to come back when released)
    double look_rate_deg_s = 360.0;     // SKYO_FLAT_STICK_LOOK_RATE: the look angle never turns faster than this (6 degrees per field; the smooth motion takes 10 degrees per field for a cut)
    double dz = 0.15, curve = 1.6, tau = 0.05;   // SKYO_FLAT_STICK_DEADZONE; SKYO_FLAT_STICK_CURVE (the stick's travel is raised to this power: gentle near the middle); SKYO_FLAT_STICK_SMOOTH (seconds of low-pass: keys and the HOTAS hat are full deflection, this makes them ramp)
    static const StickCfg &get() {
        static const StickCfg c = [] {
            StickCfg x;
            const char *f = envs("SKYO_FLAT"), *s = envs("SKYO_FLAT_STICK");
            const bool flat = f && !(f[0] == '0' && !f[1]);
            if (!flat || !SKYO_FLAT4_BUILD_ON) return x;
            if (s && (!std::strcmp(s, "0") || !std::strcmp(s, "off"))) { x.off = true; return x; }
            x.mode = s && !std::strcmp(s, "vr") ? 2 : 1;
            x.inv_x = envb("SKYO_FLAT_STICK_INVERT_X", false), x.inv_y = envb("SKYO_FLAT_STICK_INVERT_Y", false);
            x.speed = std::clamp(envd("SKYO_FLAT_STICK_SPEED", 1.0), 0.1, 5.0);
            x.orbit_deg_s = std::clamp(envd("SKYO_FLAT_STICK_ORBIT_DEG_S", x.orbit_deg_s), 5.0, 720.0);
            x.elev_deg_s = std::clamp(envd("SKYO_FLAT_STICK_ELEV_DEG_S", x.elev_deg_s), 5.0, 360.0);
            x.elev_max_deg = std::clamp(envd("SKYO_FLAT_STICK_ELEV_MAX", x.elev_max_deg), 10.0, 88.0);
            x.dist_rate = std::clamp(envd("SKYO_FLAT_STICK_DIST_RATE", x.dist_rate), 0.05, 5.0);
            x.dist_min = std::clamp(envd("SKYO_FLAT_STICK_DIST_MIN", x.dist_min), 0.1, 1.0), x.dist_max = std::clamp(envd("SKYO_FLAT_STICK_DIST_MAX", x.dist_max), 1.0, 20.0);
            x.look_yaw_deg = std::clamp(envd("SKYO_FLAT_STICK_LOOK_YAW", x.look_yaw_deg), 10.0, 170.0), x.look_pitch_deg = std::clamp(envd("SKYO_FLAT_STICK_LOOK_PITCH", x.look_pitch_deg), 10.0, 85.0);
            x.look_tau = std::clamp(envd("SKYO_FLAT_STICK_LOOK_TAU", x.look_tau), 0.01, 2.0), x.look_rate_deg_s = std::clamp(envd("SKYO_FLAT_STICK_LOOK_RATE", x.look_rate_deg_s), 30.0, 540.0);
            x.dz = std::clamp(envd("SKYO_FLAT_STICK_DEADZONE", x.dz), 0.0, 0.6), x.curve = std::clamp(envd("SKYO_FLAT_STICK_CURVE", x.curve), 1.0, 4.0), x.tau = std::clamp(envd("SKYO_FLAT_STICK_SMOOTH", x.tau), 0.0, 1.0);
            return x;
        }();
        return c;
    }
};

struct Rect { int x = 0, y = 0, w = 0, h = 0; };
// the largest rectangle of the given aspect (w / h) centred in a W x H window
inline Rect fit_rect(int W, int H, double aspect) {
    Rect r;
    if (W <= 0 || H <= 0 || aspect <= 0) return r;
    if ((double)W / H > aspect) r.h = H, r.w = (int)std::lround(H * aspect);
    else r.w = W, r.h = (int)std::lround(W / aspect);
    r.w = std::min(r.w, W), r.h = std::min(r.h, H);
    r.x = (W - r.w) / 2, r.y = (H - r.h) / 2;
    return r;
}

// ---- HUD: a gauge tile is a rectangle of the 960 x 672 picture the original draws on a 4:3 screen. group -1 left, 0 centre, +1 right.
inline int tile_group(double x0, double x1) {
    const double c = 0.5 * (x0 + x1);
    return c < 960.0 / 3.0 ? -1 : c > 960.0 * 2.0 / 3.0 ? 1 : 0;
}
// skyo_flat4: the group of a tile by its NAME, so that everything that belongs together moves as one (the rectangle's centre said "third" and a tile that crossed a third's border would have been torn from its mates):
// left = compass + points counter + throttle icon/bar + its side bar; right = clock + aircraft ball + ALT tape + speed dial; the centre items (messages, warnings, mission readouts, checkpoint line, the catch-all) stay on the 4:3 box.
// -2 = not a fixed tile (the pop-up: decided by its bounding box when it appears, see record_flat_hud). Names not in the list: by the rectangle.
inline int tile_group_named(const char *name, double x0, double x1) {
    static const char *const L[] = {"compass", "points", "throttle", "thrbar"}, *const R[] = {"clock", "icon", "altitude", "speed"}, *const C[] = {"messages", "warning", "mission", "checkpoint", "other"};
    for (const char *n : L) if (!std::strcmp(name, n)) return -1;
    for (const char *n : R) if (!std::strcmp(name, n)) return 1;
    for (const char *n : C) if (!std::strcmp(name, n)) return 0;
    if (!std::strcmp(name, "popup")) return -2;
    return tile_group(x0, x1);
}
struct TilePlace { double cx = 0, cy = 0, w = 0, h = 0; };   // centre and size in window pixels, y down
// Hw x Hh = the 4:3 box the HUD picture fills (height = window height x hud_scale, shrunk to fit a narrow window). The left group slides to the left edge of the
// safe width, the right group to the right edge; the centre group stays. extra = margins (picture px) around the rectangle: the tile grows, its original rectangle stays put.
inline TilePlace place_tile(double x0, double y0, double x1, double y1, double ml, double mt, double mr, double mb, int W, int H, double hud_scale, double safe_aspect, bool pin = true, int group = -9, double fx = 0.0, double fy = 0.0, double fs = 1.0) {   // B116: fx / fy = offset in picture px, fs = size factor about the tile's own centre (0 / 0 / 1 = as before)
    double Hh = H * hud_scale, Hw = Hh * 4.0 / 3.0;
    if (Hw > W) Hw = W, Hh = Hw * 3.0 / 4.0;
    const double left = 0.5 * (W - Hw), top = 0.5 * (H - Hh);
    const double safe_half = safe_aspect > 0.0 ? std::min(0.5 * W, 0.5 * safe_aspect * H) : 0.5 * W;
    const int grp = !pin ? 0 : group != -9 ? group : tile_group(x0, x1);   // group -9: by the rectangle (as before), else the caller's (-1 left, 0 centre, 1 right)
    double dx = 0.0;
    if (grp < 0) dx = std::min(0.0, -(safe_half - 0.5 * Hw));
    else if (grp > 0) dx = std::max(0.0, safe_half - 0.5 * Hw);
    const double sx = Hw / 960.0, sy = Hh / 672.0;
    TilePlace t;
    t.w = (x1 - x0 + ml + mr) * sx, t.h = (y1 - y0 + mt + mb) * sy;
    t.cx = left + ((x0 + x1) * 0.5 + (mr - ml) * 0.5) * sx + dx;
    t.cy = top + ((y0 + y1) * 0.5 + (mb - mt) * 0.5) * sy;
    t.cx += fx * sx, t.cy += fy * sy, t.w *= fs, t.h *= fs;
    return t;
}

// ---- which fields did the GS emulation draw with the world skipped? Written by the GS thread (once per field), read by the render thread.
struct SkipHist {
    static constexpr int kN = 1024;
    std::atomic<std::uint64_t> e[kN];   // (field << 1) | skipped, + 1 so that 0 = never written
    std::atomic<std::uint64_t> last_field{0};
    SkipHist() { for (auto &x : e) x.store(0); }
    void note(std::uint64_t field, bool skipped) { e[field % kN].store(((field << 1) | (skipped ? 1u : 0u)) + 1, std::memory_order_relaxed), last_field.store(field, std::memory_order_relaxed); }
    // 0 = no prims drawn in that field (or too old), 1 = drawn with 3D, 2 = world skipped
    int state(std::uint64_t field) const {
        const std::uint64_t v = e[field % kN].load(std::memory_order_relaxed);
        if (!v || ((v - 1) >> 1) != field) return 0;
        return ((v - 1) & 1u) ? 2 : 1;
    }
    // a PNR picture named `tag` (the present of that field: it shows what was drawn in the fields before) is complete when none of the fields tag-2 .. tag was drawn with the world skipped
    // and the gate has been open long enough: it was released at `released_at` (the GS field being drawn then); the picture must be `margin` fields after that.
    bool picture_complete(std::uint64_t tag, std::uint64_t released_at, int margin) const {
        if (tag < released_at + (std::uint64_t)margin) return false;
        for (std::uint64_t f = tag >= 2 ? tag - 2 : 0; f <= tag; ++f)
            if (state(f) == 2) return false;
        return true;
    }
};

// ---- the hand-over between our picture (flight) and PNR's (everything else). Pure logic: fed once per display frame with what is known, answers what to show.
// The flight flag flickers for 3 fields in places and sees a pause about 2 fields late, so entering needs enter_n flight fields in a row and leaving leave_n non-flight
// fields in a row (the flickering fields are held on the last flight picture). Leaving takes two steps: the gate (GS world skip) is released at once, our last picture
// stays on the screen until a PNR picture arrives that was drawn completely after the release. The skip is switched on only after `warm` of our pictures have been shown.
class Gate {
public:
    enum Source { kPnr = 0, kOurs = 1 };
    struct Out { Source show = kPnr; bool skip_want = false; bool entered = false, left_start = false, left_done = false; bool hold_flight_mesh = false; };
    Gate(int enter_n, int leave_n, int warm, int margin) : enter_n_(enter_n), leave_n_(leave_n), warm_(warm), margin_(margin) {}
    // a new mesh arrived (builder order): its field and whether the game's flight loop drew it
    void mesh(std::uint64_t field, bool flight_known, bool flight) {
        const bool fl = flight_known && flight;
        if (field == last_field_) return;
        last_field_ = field;
        if (fl) ++run_fl_, run_non_ = 0; else ++run_non_, run_fl_ = 0;
        cur_flight_ = fl;
    }
    // each display frame: `ours_ready` = our picture for the newest flight mesh can be drawn right now (textures uploaded, panel drawn); gs_field = the GS thread's field now;
    // pnr_tag / pnr_have = the newest PNR picture delivered; hist = which fields it was drawn with 3D
    Out step(bool ours_ready, std::uint64_t gs_field, bool pnr_have, std::uint64_t pnr_tag, const SkipHist &hist) {
        Out o;
        if (src_ == kPnr) {
            if (run_fl_ >= enter_n_ && ours_ready) { src_ = kOurs, shown_ = 0, leaving_ = false, o.entered = true, gate_open_since_ = gs_field; }
        } else if (!leaving_) {
            if (run_non_ >= leave_n_) { leaving_ = true, released_at_ = gs_field, o.left_start = true; }
        } else {
            if (run_fl_ >= enter_n_) leaving_ = false;   // back in flight before the PNR picture came: stay on ours
            else if (pnr_have && hist.picture_complete(pnr_tag, released_at_, margin_)) { src_ = kPnr, leaving_ = false, o.left_done = true; }
        }
        o.show = src_;
        o.hold_flight_mesh = src_ == kOurs && !cur_flight_;   // a non-flight mesh in ours: draw the last flight one
        if (src_ == kOurs && !leaving_) {
            if (shown_ >= warm_) skip_ = true;
        } else {
            skip_ = false;
        }
        o.skip_want = skip_;
        if (src_ == kOurs && ours_ready) ++shown_;
        return o;
    }
    Source source() const { return src_; }
    bool leaving() const { return leaving_; }
    int flight_run() const { return run_fl_; }   // B62: flight meshes in a row at the end of the builder's order
    std::uint64_t released_at() const { return released_at_; }
private:
    int enter_n_, leave_n_, warm_, margin_;
    Source src_ = kPnr;
    bool leaving_ = false, skip_ = false, cur_flight_ = false;
    int run_fl_ = 0, run_non_ = 0, shown_ = 0;
    std::uint64_t last_field_ = ~0ull, released_at_ = 0, gate_open_since_ = 0;
};

// ---- PNR's picture from the window thread to the render thread. Three slots: the writer never takes the newest one or the one being read, so neither side waits for the other.
class Mailbox {
public:
    struct View { const std::uint32_t *px = nullptr; std::uint32_t w = 0, h = 0, tag = 0; std::uint64_t seq = 0; };
    void put(const std::uint32_t *rgba, std::uint32_t w, std::uint32_t h, std::uint32_t tag) {
        int i;
        {
            std::lock_guard<std::mutex> l(m_);
            i = 0;
            while (i == latest_ || i == reading_) ++i;
        }
        Slot &s = slot_[i];
        const std::size_t n = (std::size_t)w * h;
        if (s.px.size() < n) s.px.resize(n);
        std::memcpy(s.px.data(), rgba, n * 4);
        s.w = w, s.h = h, s.tag = tag;
        std::lock_guard<std::mutex> l(m_);
        s.seq = ++seq_, latest_ = i;
        ++puts_;
    }
    // the newest picture newer than `after` (a seq number), pinned until release()
    bool take(std::uint64_t after, View &v) {
        std::lock_guard<std::mutex> l(m_);
        if (latest_ < 0 || slot_[latest_].seq <= after) return false;
        reading_ = latest_;
        const Slot &s = slot_[latest_];
        v.px = s.px.data(), v.w = s.w, v.h = s.h, v.tag = s.tag, v.seq = s.seq;
        return true;
    }
    void release() { std::lock_guard<std::mutex> l(m_); reading_ = -1; }
    std::uint64_t puts() const { return puts_.load(); }
private:
    struct Slot { std::vector<std::uint32_t> px; std::uint32_t w = 0, h = 0, tag = 0; std::uint64_t seq = 0; };
    Slot slot_[3];
    std::mutex m_;
    int latest_ = -1, reading_ = -1;
    std::uint64_t seq_ = 0;
    std::atomic<std::uint64_t> puts_{0};
};

}  // namespace flat
}  // namespace skyovr
#endif

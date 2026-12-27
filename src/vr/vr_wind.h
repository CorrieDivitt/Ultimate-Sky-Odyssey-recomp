// B218 SKYO_WIND (default 0): the WIND display, one arrow and one number (docs\PC_OPTIONS.md). Header only, own code.
// The wind the flight model reads: three floats at 0x579E40 (x, y down, z), m/s, pointing where the wind blows TO. Read once per game step at the camera hook (0x1E2A30),
// smoothed over about 0.4 s of game time, and published for the renderer (vr_wind_gpu.inc). The arrow is where the wind pushes the aircraft relative to its nose
// (atan2(x, z) - heading A+0xA4; up = tailwind, right = pushes right); the number is the horizontal strength in the unit of the game's airspeed readout (0x3825A4).
// Up / down (-y) shows as small chevrons beside the number: one from 1 m/s (off below 0.7), two from 5 m/s (back to one below 4.5); no second number.
// With SKYO_WIND on, achievements are paused (src\ra\skyo_ra_game.c, PAUSE_ON_WIND). Nothing here writes game memory.
#ifndef SKYO_VR_WIND_H
#define SKYO_VR_WIND_H

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace skyo {
namespace wind {

inline std::atomic<int> &on_atom() { static std::atomic<int> a{-1}; return a; }
inline bool on() {
    int v = on_atom().load();
    if (v < 0) {
        const char *e = std::getenv("SKYO_WIND");
        v = e && e[0] == '1' && !e[1] ? 1 : 0;
        int none = -1;
        if (on_atom().compare_exchange_strong(none, v)) std::fprintf(stderr, "[skyo-wind] WIND display %s at start (SKYO_WIND; PC OPTIONS page FLIGHT AIDS)%s\n", v ? "ON" : "off", v ? ": achievements are paused while it is on" : "");
    }
    return v != 0;
}
inline void set_on(bool b) {
    if (on() == b) return;
    on_atom().store(b ? 1 : 0);
    std::fprintf(stderr, "[skyo-wind] WIND display switched %s\n", b ? "ON (achievements are paused until the mission ends)" : "off");
}

struct State {
    bool have = false;       // a value was read since the start of this flight
    bool live = false;       // no demo / replay and the mission has not ended
    float angle = 0.0f;      // degrees, 0 = up (tailwind), + = right, -180..180
    int number = 0;          // horizontal strength, whole units; 0 = no arrow
    bool imperial = true;    // knots, otherwise km/h
    int vert = 0;            // chevrons: +1 / +2 rising air, -1 / -2 sinking air, 0 = under about 1 m/s
};
struct Box {
    std::mutex m;
    State s;
    float sx = 0.0f, sy = 0.0f, sz = 0.0f;             // smoothed wind, m/s (y points DOWN)
    std::uint64_t step = 0, frame = 0, log_frame = 0;
};
inline Box &box() { static Box b; return b; }
inline State state() { Box &b = box(); std::lock_guard<std::mutex> l(b.m); return b.s; }

// every vblank: is this a flight whose wind may be shown (W keeps its last value after a flight)
inline void vblank(const std::uint8_t *ram) {
    if (!on() || !ram) return;
    std::uint32_t demo = 0, end = 0;
    std::memcpy(&demo, ram + 0x283F80, 4), std::memcpy(&end, ram + 0x283FBC, 4);
    Box &b = box();
    std::lock_guard<std::mutex> l(b.m);
    b.s.live = demo == 0 && end == 0;
}

// B232 (vr_forest.inc): the horizontal wind for the trees' sway, stored whether or not the WIND display is on (read only)
inline std::atomic<float> &sway_wx() { static std::atomic<float> v{0.0f}; return v; }
inline std::atomic<float> &sway_wz() { static std::atomic<float> v{0.0f}; return v; }

// at the camera hook: once per game step (the step counter 0x283FA0 stands still in the pause)
inline void tick(const std::uint8_t *ram, std::uint64_t frame) {
    if (!ram) return;
    {
        float sw[3];
        std::memcpy(sw, ram + 0x579E40, 12);
        if (std::fabs(sw[0]) < 2000.0f && std::fabs(sw[2]) < 2000.0f) sway_wx().store(sw[0]), sway_wz().store(sw[2]);
    }
    if (!on()) return;
    std::uint64_t step = 0;
    float w[3], hdg = 0.0f;
    std::uint32_t units = 0;
    std::memcpy(&step, ram + 0x283FA0, 8);
    std::memcpy(w, ram + 0x579E40, 12);
    std::memcpy(&hdg, ram + 0x457210 + 0xA4, 4);
    std::memcpy(&units, ram + 0x3825A4, 4);
    if (!(std::fabs(w[0]) < 2000.0f && std::fabs(w[2]) < 2000.0f) || !(std::fabs(hdg) < 100000.0f)) return;
    if (!(std::fabs(w[1]) < 2000.0f)) w[1] = 0.0f;
    Box &b = box();
    std::lock_guard<std::mutex> l(b.m);
    if (b.s.have && step == b.step) return;
    const bool fresh = !b.s.have || step < b.step || frame < b.frame || frame - b.frame > 60;   // a new flight, or back from a pause or a quick load: no glide from the old value
    const float dt = fresh ? 0.0f : static_cast<float>(frame - b.frame > 6 ? 6 : frame - b.frame) / 60.0f;
    const float k = fresh ? 1.0f : 1.0f - std::exp(-dt / 0.4f);
    b.sx += (w[0] - b.sx) * k, b.sy += (w[1] - b.sy) * k, b.sz += (w[2] - b.sz) * k;
    {   // up / down, with hysteresis so the chevrons do not flicker at the limits
        const float up = -b.sy, mag = std::fabs(up);
        const int sign = up > 0.0f ? 1 : -1;
        int had = !fresh && b.s.vert * sign > 0 ? std::abs(b.s.vert) : 0;
        had = mag >= (had >= 2 ? 4.5f : 5.0f) ? 2 : mag >= (had >= 1 ? 0.7f : 1.0f) ? 1 : 0;
        b.s.vert = sign * had;
    }
    b.step = step, b.frame = frame;
    const float r2d = 57.2957795f;
    const float speed = std::sqrt(b.sx * b.sx + b.sz * b.sz);
    const bool imp = units != 0;
    const float shown = speed * (imp ? 1.0f / 0.514444f : 3.6f);
    float a = std::fmod(std::atan2(b.sx, b.sz) * r2d - hdg, 360.0f);
    if (a > 180.0f) a -= 360.0f;
    if (a < -180.0f) a += 360.0f;
    b.s.have = true, b.s.imperial = imp;
    b.s.number = shown < 1.0f ? 0 : static_cast<int>(shown + 0.5f);
    b.s.angle = b.s.number ? a : 0.0f;
    if (b.log_frame == 0 || frame < b.log_frame || frame - b.log_frame >= 600) {
        b.log_frame = frame;
        std::fprintf(stderr, "[skyo-wind] field %llu: W (%.2f, %.2f down, %.2f) m/s, shown from (%.2f, %.2f) | heading %.1f | arrow %+.0f deg (0 = tailwind, +90 = pushes right) | number %d %s | up %+.2f m/s (W.y %+.2f) chevrons %+d\n",
                     static_cast<unsigned long long>(frame), w[0], w[1], w[2], b.sx, b.sz, hdg, b.s.angle, b.s.number, imp ? "KNT" : "KM/H", -b.sy, w[1], b.s.vert);
    }
}

}  // namespace wind
}  // namespace skyo
#endif

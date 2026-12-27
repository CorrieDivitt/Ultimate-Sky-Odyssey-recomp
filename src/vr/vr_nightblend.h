// B256 SKYO_VR_NIGHT_BLEND (docs\LIGHT_STEP.md): the game switches its light 1 (day fill light / moonlight, direction AND colour) in one step at 18:00 and 06:00.
// Here one goes over into the other. Minutes of the game's clock on each side: default 10, 0 = the game's own step.
// Both lights exist by the game's own rules on both sides of the step (0x1B1108): the day light turns on with the sun, the moonlight is constant and its height
// follows the clock. In the window the direction vector and the colour are both mixed, w = smoothstep. Lighting is colour * max(0, n.d) with d as it is (no
// normalising anywhere: VU1 land and model programs, far.vert), so no face is ever darker than under the darker of the two lights. The moonlight never comes from
// below the ground: past its horizon it stays on it.
// The clock used is the one the light words themselves were made for: the game turns light 0 by 15 degrees per hour round a fixed axis, by day and by night, so its
// direction IS the time. The packet on its way to VU1 and the record our own renderer draws from each carry their own light words, so both get the light of the same
// game step, whatever has been written to the clock word since. No memory between fields, nothing written to the game. Header only, own code.
#ifndef SKYO_VR_NIGHTBLEND_H
#define SKYO_VR_NIGHTBLEND_H

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace skyo {
namespace nightblend {

inline float minutes() {
    static const float m = [] {
        float v = 10.0f;
        if (const char *e = std::getenv("SKYO_VR_NIGHT_BLEND")) if (*e) v = static_cast<float>(std::atof(e));
        if (!(v > 0.0f)) v = 0.0f;
        if (v > 60.0f) v = 60.0f;
        std::fprintf(stderr, "[skyo-blend] SKYO_VR_NIGHT_BLEND=%g: %s\n", v, v > 0.0f ? "light 1 goes over from the day light to the moonlight and back, this many minutes of the game's clock on each side of 18:00 and 06:00 (0 = the game's own step)" : "off, the game's own light step at 18:00 and 06:00");
        return v;
    }();
    return m;
}

constexpr double kS = 0.5446390, kC = 0.8386706, kPi = 3.14159265358979;   // sine and cosine of the tilt 0.57595867 rad (0x2828C4)

// The hour the light words were made for, 0..24, from light 0 = (l[0], l[4], l[8]) of the 12 floats at 0x57A640 (toward the light, y down). -1 = not such a light.
// Noon: raw direction (0, 1, 0.3) (0x26B2F0) tilted round x; it turns round the tilted z axis.
inline double hour(const float *l) {
    constexpr double along = 0.2873479;   // 0.3 / sqrt(1.09)
    const double x = l[0], y = l[4], z = l[8];
    if (!(std::fabs(x * x + y * y + z * z - 1.0) < 0.01) || !(std::fabs(y * kS - z * kC - along) < 0.003)) return -1.0;
    return 12.0 + std::atan2(-x, -(y * kC + z * kS)) * (12.0 / kPi);
}
inline bool night(double h) { return h >= 18.0 || h <= 6.0; }
// the game's moonlight: (0.30, 0.40, 0.60) (0x26AFE0), east horizon at 18:00, overhead at midnight, west horizon at 06:00
inline void moon_dir(double h, double *d) {
    const double e = (h - 18.0) * (kPi / 12.0);
    d[0] = std::cos(e), d[1] = -std::sin(e), d[2] = 0.0;
}
// the game's day light 1: raw (0.5, -0.2, -1.0) (0x26B300), turned and tilted like light 0
inline void day_dir(double h, double *d) {
    constexpr double n = 0.8804509063256238, rx = 0.5 * n, ry = -0.2 * n, rz = -1.0 * n;   // 1 / sqrt(1.29)
    const double a = (h - 12.0) * (kPi / 12.0), c = std::cos(a), s = std::sin(a), x = rx * c + ry * s, y = -rx * s + ry * c;
    d[0] = -x, d[1] = -(y * kC - rz * kS), d[2] = -(y * kS + rz * kC);
}

struct Light1 {
    float d[3], c[3];     // the new direction (not of length 1) and colour
    float k[3];           // d = k[0] * light 0 + k[1] * light 1 + k[2] * light 2 of the game: turns the same mix in any local frame
};
// l = the 12 floats at 0x57A640, c = the 12 at 0x57A050. False = outside the window, or not the game's own day / night light: change nothing.
inline bool blend(const float *l, const float *c, float width, Light1 &o) {
    if (!(width > 0.0f)) return false;
    const double h = hour(l);
    if (h < -0.5) return false;   // -1 (midnight may come out a hair below 0)
    const bool dusk = h > 12.0;
    double x = (h - (dusk ? 18.0 : 6.0)) * 60.0 / width;
    if (!(std::fabs(x) < 1.0)) return false;
    // which of the two the game uses now: read from its own word, not from the hour (exact at the step)
    const bool moon_now = std::fabs(l[9]) < 0.003f;
    double m[3], y[3];
    moon_dir(h, m), day_dir(h, y);
    const double *own = moon_now ? m : y;
    if (!(own[0] * l[1] + own[1] * l[5] + own[2] * l[9] > 0.9999)) return false;
    if (m[1] > 0.0) m[0] = m[0] > 0.0 ? 1.0 : -1.0, m[1] = 0.0;
    double mc[3] = {0.30, 0.40, 0.60}, yc[3];
    const double q = std::fmax(0.0, 0.27 - std::fabs(h / 24.0 - 0.5)) / 0.27;
    for (int i = 0; i < 3; ++i) yc[i] = c[i] * (1.0 - 0.3 * q);   // the day rule: light 0's colour, a little less towards noon
    for (int i = 0; i < 3; ++i) (moon_now ? mc : yc)[i] = c[4 + i];   // the game's own words where it has them
    x = (x + 1.0) * 0.5;
    double w = x * x * (3.0 - 2.0 * x);   // of the moonlight at dusk, of the day light at dawn
    if (!dusk) w = 1.0 - w;
    double d[3];
    for (int i = 0; i < 3; ++i) d[i] = y[i] + (m[i] - y[i]) * w, o.d[i] = static_cast<float>(d[i]), o.c[i] = static_cast<float>(yc[i] + (mc[i] - yc[i]) * w);
    // solve [L0 L1 L2] k = d
    const double a[3] = {l[0], l[4], l[8]}, b[3] = {l[1], l[5], l[9]}, e[3] = {l[2], l[6], l[10]};
    const auto det = [](const double *p, const double *r, const double *s) { return p[0] * (r[1] * s[2] - r[2] * s[1]) - p[1] * (r[0] * s[2] - r[2] * s[0]) + p[2] * (r[0] * s[1] - r[1] * s[0]); };
    const double D = det(a, b, e);
    if (!(std::fabs(D) > 0.05)) return false;   // 0.2 or more in both windows
    o.k[0] = static_cast<float>(det(d, b, e) / D), o.k[1] = static_cast<float>(det(a, d, e) / D), o.k[2] = static_cast<float>(det(a, b, d) / D);
    return true;
}
inline bool blend(const float *l, const float *c, Light1 &o) { return blend(l, c, minutes(), o); }

// For the drawn moon: the game's own direction of light 1, given words whose light 1 may already be the mixed one.
inline void game_dir(const float *l, float *d) {
    d[0] = l[1], d[1] = l[5], d[2] = l[9];
    const double h = minutes() > 0.0f ? hour(l) : -1.0;
    if (h < -0.5 || std::fmin(std::fabs(h - 18.0), std::fabs(h - 6.0)) * 60.0 >= minutes()) return;
    double t[3];
    if (night(h)) moon_dir(h, t); else day_dir(h, t);
    for (int i = 0; i < 3; ++i) d[i] = static_cast<float>(t[i]);
}

// A light packet's rows 5..7 (12 floats): column k = the direction of light k in the object's own frame, made from the words at 0x57A640. Lengths and angles between
// the three must be those of the words (up to one scale of the object); then column 1 becomes the mix. False = something else: nothing changed.
inline bool turn_rows(float *r, const float *l, const float *k) {
    double g[6], p[6];
    int n = 0;
    for (int i = 0; i < 3; ++i) for (int j = i; j < 3; ++j, ++n) {
        g[n] = p[n] = 0.0;
        for (int q = 0; q < 3; ++q) g[n] += double(l[4 * q + i]) * l[4 * q + j], p[n] += double(r[4 * q + i]) * r[4 * q + j];
    }
    const double s = p[0] / g[0];
    if (!(s > 1e-6) || !(s < 1e6)) return false;
    for (int i = 1; i < 6; ++i) if (!(std::fabs(p[i] - s * g[i]) < 0.005 * s)) return false;
    for (int q = 0; q < 3; ++q) r[4 * q + 1] = k[0] * r[4 * q] + k[1] * r[4 * q + 1] + k[2] * r[4 * q + 2];
    return true;
}

}  // namespace nightblend
}  // namespace skyo
#endif

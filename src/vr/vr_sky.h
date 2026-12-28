// B234 (docs\SKY.md, SKYO_VR_SKY, default 1; 0 = the single clear colour as before): the sky by direction. Own code.
// A small table (azimuth from the sun x elevation) is made on the CPU from the sun's height out of colour ramps (B236: drawn to the preview pictures), then blended with the game's own clear colour for night and overcast. The shaders read it through sky_common.glsl:
// that one function gives the colour of the sky in a direction (step 2, clouds, goes in there too).
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace skyo::sky {

// the game's weather words, written by the bridge at every vblank (docs\GAME_CLOCK.md): overcast 0x284350, "dim" 0x284338, haze 0x284310, all 0..100
inline std::atomic<float> g_overcast{0.0f}, g_dim{0.0f}, g_haze{0.0f};

constexpr int kAz = 24, kEl = 48;
constexpr float kPi = 3.14159265f;

struct Block {            // std140, as SkyU in sky_common.glsl
    float s0[4];          // x: sky on, y: haze share, z: overcast 0..1, w: land lift
    float sun[4];         // xyz: direction to the sun (y up), w: glow strength
    float sunc[4];        // rgb: the sun's colour, w: disc visibility
    float old[4];         // rgb: the game's clear colour of this field, w: night 0..1
    float w0[4], w1[4], w2[4];   // mesh frame -> game world axes (y down), in game metres
    float cl[4], cam[4], ra[4], rb[4], wnd[4], moon[4], lite[4], litec[4];   // B236 clouds, stars, moon: see sky_common.glsl
    float lut[kAz * kEl][4];
};

inline float env_f(const char *name, float dflt) {
    const char *v = std::getenv(name);
    return v && *v ? static_cast<float>(std::atof(v)) : dflt;
}
inline bool env_on(const char *name) {   // default on; "0" = off
    const char *v = std::getenv(name);
    return !(v && v[0] == '0' && !v[1]);
}
inline float smooth(float a, float b, float x) {
    const float t = std::min(1.0f, std::max(0.0f, (x - a) / (b - a)));
    return t * t * (3.0f - 2.0f * t);
}

// ---- the colours by height above the horizon (0, 5, 12, 25, 45, 90 degrees), in gamma space, at a few heights of the sun. Own tables, drawn to the approved preview pictures.
struct Ramp { float c[6][3]; };
constexpr Ramp kDay     = {{{176, 204, 230}, {150, 190, 228}, {112, 160, 214}, {70, 120, 188}, {48, 96, 164}, {34, 72, 138}}};
constexpr Ramp kGoldTo  = {{{240, 176, 104}, {222, 164, 112}, {162, 146, 148}, {90, 114, 152}, {56, 86, 136}, {38, 64, 116}}};
constexpr Ramp kGoldOff = {{{170, 150, 156}, {142, 142, 170}, {96, 122, 168}, {64, 98, 152}, {48, 80, 136}, {38, 66, 118}}};
constexpr Ramp kDuskTo  = {{{246, 128, 66}, {222, 118, 88}, {146, 100, 128}, {74, 84, 136}, {44, 62, 112}, {26, 40, 84}}};
constexpr Ramp kDuskOff = {{{104, 86, 124}, {92, 90, 134}, {70, 84, 134}, {50, 68, 118}, {34, 52, 98}, {24, 38, 80}}};
constexpr Ramp kNight   = {{{30, 52, 92}, {20, 38, 76}, {12, 25, 58}, {7, 15, 42}, {4, 10, 32}, {3, 7, 24}}};
inline void ramp(const Ramp &r, float el_deg, float *out) {
    constexpr float at[6] = {0.0f, 5.0f, 12.0f, 25.0f, 45.0f, 90.0f};
    int k = 0;
    while (k < 4 && el_deg > at[k + 1]) ++k;
    float t = std::min(1.0f, std::max(0.0f, (el_deg - at[k]) / (at[k + 1] - at[k])));
    for (int c = 0; c < 3; ++c) out[c] = (r.c[k][c] + (r.c[k + 1][c] - r.c[k][c]) * t) / 255.0f;
}

struct In {
    float sun_el;          // radians, the game's own (from its light 0)
    float bg[3];           // the game's clear colour, 0..1
    float overcast, dim, haze;   // 0..1
};
struct Out {
    float night, glow, disc;
    float sunc[3];
    float horizon[3];      // mean horizon colour (clear colour of the frame, the UFO's reflection)
};

// The game keeps lighting the land well after its sun has set, so below the horizon the sky's sun sinks more slowly and the evening keeps its glow: the elevation
// it uses is the real one times SKYO_VR_SKY_DUSK (B259; default 0.5 = the look so far, 0.33 = a longer dusk; dawn is the same by construction). Sky colours, clouds,
// stars and the night value the sea and the plane follow all take it from here. Continuous at the horizon (0 both ways).
inline float dusk_el(float sun_el) {
    static const float k = std::min(1.0f, std::max(0.1f, env_f("SKYO_VR_SKY_DUSK", 0.33f)));
    return sun_el >= 0.0f ? sun_el : k * sun_el;
}

// fills lut (kAz x kEl, gamma colour 0..1). Elevation row j: el = (j / (kEl-1))^2 * 90 deg. Azimuth column i: angle from the sun = i / (kAz-1) * 180 deg.
inline Out build(const In &in, float (*lut)[4]) {
    Out o{};
    const float deg = kPi / 180.0f;
    const float el = dusk_el(in.sun_el);
    const float eld = el / deg;
    o.night = smooth(-3.0f, -8.0f, eld);
    const float day = smooth(6.0f, 24.0f, eld);        // golden -> day
    const float dusk = smooth(1.0f, -2.5f, eld);       // golden -> dusk
    const float cov = smooth(0.12f, 0.92f, in.overcast);
    const float lum = 0.3f * in.bg[0] + 0.59f * in.bg[1] + 0.11f * in.bg[2];
    const float dimk = 1.0f - 0.5f * in.dim;
    const float scale = env_f("SKYO_VR_SKY_EXPOSURE", 1.0f);
    float hsum[3] = {};
    for (int j = 0; j < kEl; ++j) {
        const float vv = static_cast<float>(j) / (kEl - 1), ve = vv * vv * 0.5f * kPi, ed = ve / deg;
        float cd[3], gt[3], gf[3], dt[3], df[3], cn[3];
        ramp(kDay, ed, cd), ramp(kGoldTo, ed, gt), ramp(kGoldOff, ed, gf), ramp(kDuskTo, ed, dt), ramp(kDuskOff, ed, df), ramp(kNight, ed, cn);
        const float up = std::sqrt(std::sin(ve));
        for (int i = 0; i < kAz; ++i) {
            const float az = static_cast<float>(i) / (kAz - 1) * kPi;
            const float toward = std::pow(0.5f + 0.5f * std::cos(az), 1.8f);
            float c[3];
            for (int k = 0; k < 3; ++k) {
                float eve = gf[k] + (gt[k] - gf[k]) * toward;
                eve += ((df[k] + (dt[k] - df[k]) * toward) - eve) * dusk;
                const float dayc = cd[k] + (1.0f - cd[k]) * 0.16f * std::pow(std::max(0.0f, std::cos(az)), 3.0f) * (1.0f - up);   // a little brighter towards the sun
                c[k] = eve + (dayc - eve) * day;
                c[k] += (cn[k] * dimk - c[k]) * smooth(-2.0f, -7.0f, eld);
                c[k] = std::min(1.0f, c[k] * scale);
            }
            // overcast: the game's own grey (it already greys and darkens its sky with the weather), darker overhead, brighter along the horizon
            const float tint[3] = {0.95f, 0.99f, 1.07f};
            for (int k = 0; k < 3; ++k) {
                const float base = lum + (in.bg[k] - lum) * 0.5f;
                const float ov = std::min(1.0f, base * (1.38f - 0.72f * up) * (1.0f + (tint[k] - 1.0f) * up));
                c[k] += (ov - c[k]) * cov;
            }
            // hazy missions: the sky goes pale towards the game's own colour, mostly near the horizon
            const float hz = in.haze * 0.7f * (1.0f - 0.6f * up);
            for (int k = 0; k < 3; ++k) c[k] += (in.bg[k] - c[k]) * hz * (1.0f - cov);
            float *d = lut[j * kAz + i];
            d[0] = c[0], d[1] = c[1], d[2] = c[2], d[3] = 1.0f;
            if (j == 0) for (int k = 0; k < 3; ++k) hsum[k] += c[k] / kAz;
        }
    }
    for (int k = 0; k < 3; ++k) o.horizon[k] = hsum[k];
    // the sun: white by day, gold in the evening, orange at the horizon
    const float keys[4] = {-1.0f, 2.0f, 8.0f, 22.0f};
    const float cols[4][3] = {{1.0f, 0.52f, 0.24f}, {1.0f, 0.74f, 0.40f}, {1.0f, 0.86f, 0.62f}, {1.0f, 0.96f, 0.90f}};
    int n = 0;
    while (n < 2 && eld > keys[n + 1]) ++n;
    const float t = std::min(1.0f, std::max(0.0f, (eld - keys[n]) / (keys[n + 1] - keys[n])));
    for (int k = 0; k < 3; ++k) o.sunc[k] = cols[n][k] + (cols[n + 1][k] - cols[n][k]) * t;
    o.glow = smooth(-7.0f, 0.0f, eld) * (1.0f - cov) * (1.0f - 0.6f * in.haze) * (1.0f - 0.45f * day);
    o.disc = smooth(-0.6f, 0.4f, in.sun_el / deg) * (1.0f - smooth(0.1f, 0.6f, in.overcast)) * (1.0f - 0.7f * in.haze);
    return o;
}

}   // namespace skyo::sky

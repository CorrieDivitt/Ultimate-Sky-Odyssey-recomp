// B247 (docs\TRAILS.md, SKYO_VR_TRAILS): our own wing-tip trails at the game's own moments. The game records each tip's world position once per step and one strength
// (player block 0x375FA0, routine 0x158AD0); we only READ that, and draw a soft ribbon in place of the game's hard one (vr_trails.inc). Own code.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>

namespace skyo::trails {
constexpr int kN = 64, kRib = 10;
constexpr std::uint32_t kP = 0x375FA0u;
inline float envf(const char *name, float def) { const char *v = std::getenv(name); return v && *v ? static_cast<float>(std::atof(v)) : def; }
inline std::atomic<bool> &on() { static std::atomic<bool> b{envf("SKYO_VR_TRAILS", 1.0f) != 0.0f}; return b; }
inline void fail(const char *why) { if (on().exchange(false)) std::fprintf(stderr, "[skyo-trails] SKYO_VR_TRAILS OFF for this run, the game's own trails are kept: %s\n", why); }

struct Frame {
    std::uint32_t mask = 0;          // ribbons in use
    double base[3] = {};             // world, game metres, y down
    float p[kRib][kN][3] = {};       // by age in steps (0 = newest), relative to base
    float s[kN] = {};                // the strength the point was recorded with, 0..128
    float stall = 0;                 // steps the game has gone on fading without recording (crash, game over); 0 while it records and while paused
};
struct Ring { std::mutex m; std::shared_ptr<const Frame> f[8]; std::uint64_t n[8] = {}; };
inline Ring &ring() { static Ring r; return r; }

template <class T> inline T rd(const std::uint8_t *ram, std::uint32_t a) { T v; std::memcpy(&v, ram + a, sizeof v); return v; }

// once per vblank (vr_bridge.cpp, beside the far land's words). The game lowers every stored strength while it draws, so the value a point was born with is kept here.
inline void capture(std::uint64_t frame, const std::uint8_t *ram) {
    if (!on().load(std::memory_order_relaxed)) return;
    static float born[kN] = {};
    static std::uint32_t last_idx = 0;
    static std::int64_t last_q[3] = {};
    static bool have = false;
    static float last_s = 0, stall = 0;
    const std::uint32_t mask = rd<std::uint32_t>(ram, kP + 0x5FE8) & 0x3FFu, idx = rd<std::uint32_t>(ram, kP + 0x61EC) & 63u;
    const std::int32_t aircraft = rd<std::int32_t>(ram, 0x283F24u);
    std::shared_ptr<const Frame> out;
    if (mask && aircraft >= 0 && aircraft <= 7) {   // the planes whose update records trails
        const std::uint32_t step_new = (last_idx - idx) & 63u;   // the index counts DOWN
        bool reset = !have || step_new > 8u;
        if (!reset) for (int k = 0; k < 3; ++k) reset = reset || rd<std::int64_t>(ram, kP + 0xFE8 + last_idx * 32u + 8u * static_cast<std::uint32_t>(k)) != last_q[k];   // a loaded state, a new flight
        auto strength = [&](std::uint32_t i) { const float v = rd<float>(ram, kP + 0x5FEC + i * 4u); return std::isfinite(v) && v > 0.0f ? std::fmin(v, 128.0f) : 0.0f; };
        if (reset) for (std::uint32_t i = 0; i < 64u; ++i) born[i] = strength(i);
        else for (std::uint32_t j = 0; j < step_new; ++j) born[(idx + j) & 63u] = strength((idx + j) & 63u);
        {   // not recording any more (the index stands still) but still drawing (it takes 4 off the strength each step): the ribbon ages with it. Paused: neither moves, the ribbon stands still.
            const float raw = rd<float>(ram, kP + 0x5FEC + idx * 4u);
            if (reset || step_new) stall = 0;
            else if (std::isfinite(raw) && raw < last_s) stall = std::fmin(1000.0f, stall + (last_s - raw) / 4.0f);
            last_s = std::isfinite(raw) ? raw : 0.0f;
        }
        last_idx = idx, have = true;
        for (int k = 0; k < 3; ++k) last_q[k] = rd<std::int64_t>(ram, kP + 0xFE8 + idx * 32u + 8u * static_cast<std::uint32_t>(k));
        try {
            auto f = std::make_shared<Frame>();
            f->mask = mask, f->stall = stall;
            for (int k = 0; k < 3; ++k) f->base[k] = static_cast<double>(last_q[k]) / 32768.0;
            for (int r = 0; r < kRib; ++r) {
                if (!(mask >> r & 1u)) continue;
                for (std::uint32_t a = 0; a < 64u; ++a) {
                    const std::uint32_t at = kP + 0xFE8 + static_cast<std::uint32_t>(r) * 0x800u + ((idx + a) & 63u) * 32u;
                    for (int k = 0; k < 3; ++k) f->p[r][a][k] = static_cast<float>(static_cast<double>(rd<std::int64_t>(ram, at + 8u * static_cast<std::uint32_t>(k))) / 32768.0 - f->base[k]);
                }
            }
            for (std::uint32_t a = 0; a < 64u; ++a) f->s[a] = born[(idx + a) & 63u];
            out = std::move(f);
        } catch (const std::exception &) { fail("no memory for a field's points"); }
        static const bool log = envf("SKYO_VR_TRAILS_LOG", 0.0f) != 0.0f;
        static std::uint64_t n = 0;
        if (log && n++ % 30u == 0) {   // the game's own formula (0x158CC8): speed + mean stick * 2 - (top speed + 50)
            std::int64_t sum = 0;
            for (std::uint32_t i = 0; i < 64u; ++i) sum += rd<std::int32_t>(ram, 0x2DC118u + i * 4u);
            const float speed = rd<float>(ram, kP + 0x610), top = rd<float>(ram, kP + 0x738);
            float d = 0;
            for (int k = 0; k < 3; ++k) { const double t = static_cast<double>(last_q[k] - rd<std::int64_t>(ram, 0x457240u + 8u * static_cast<std::uint32_t>(k))) / 32768.0; d += static_cast<float>(t * t); }
            std::fprintf(stderr, "[skyo-trails] field %llu aircraft %d mask %03x index %u | speed %.0f top %.0f km/h, stick mean %.1f, threshold %.0f, formula %.0f, newest stored %.0f born %.0f | newest tip %.2f m from the plane\n",
                         static_cast<unsigned long long>(frame), aircraft, mask, idx, static_cast<double>(speed), static_cast<double>(top), static_cast<double>(sum) / 64.0, static_cast<double>(top + 50.0f - static_cast<float>(sum) / 32.0f),
                         static_cast<double>(speed + static_cast<float>(sum) / 32.0f - (top + 50.0f)), static_cast<double>(rd<float>(ram, kP + 0x5FEC + idx * 4u)), static_cast<double>(born[idx]), static_cast<double>(std::sqrt(d)));
        }
    } else have = false;
    std::lock_guard<std::mutex> l(ring().m);
    ring().f[frame & 7u] = std::move(out), ring().n[frame & 7u] = frame;
}
// the mesh builder: the points of the field whose camera the mesh's prims were drawn with (empty: the game's trails stay)
inline std::shared_ptr<const Frame> take(std::uint64_t frame) {
    if (!on().load(std::memory_order_relaxed)) return {};
    std::lock_guard<std::mutex> l(ring().m);
    return ring().n[frame & 7u] == frame ? ring().f[frame & 7u] : std::shared_ptr<const Frame>{};
}
}   // namespace skyo::trails

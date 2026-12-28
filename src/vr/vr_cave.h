// B273 (docs\CAVES.md, stage a): keep the outside as it was while the game dims a cave. Own code. Reads game memory only, never writes it.
// When the game's cave factor (float 0x284320) falls, the game greys sky, haze, fog and lights for the whole picture, so that the world seen out of the mouth turns dark or black.
// While it is down, our own drawing keeps the numbers from just before the fall: light colours and ambient, overcast, dim, haze, fog range (here), sky and fog colour (vr_cave.inc,
// vr_render). Light directions stay live. The map of the caves (cavelight.bin) is not used yet: the factor alone starts and ends a hold.
// B274: with build_cavelight's file (cavelight.bin, next to the far land file, or SKYO_VR_CAVE_FILE): daylight on land and water (_LAND), on the aircraft, objects, haze and trails (_NEAR) and the
// lamp (_LAMP; keyboard H, or LS held + Y: short = low / high / off, long = automatic). No file = the sky hold alone, as B273.
// SKYO_VR_CAVE=0 = today's picture exactly; SKYO_VR_CAVE_SKY / _LAND / _NEAR / _LAMP=0 = that part off. SKYO_VR_CAVE_DEBUG=1 paints the daylight as grey. SKYO_VR_CAVE_LOG=1 = a line every half second.
#pragma once
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace skyo {
namespace cave {

// what the renderer needs: how much of the held picture (0 = live), which hold it is, and the mesh field from just before the fall
struct Shared { std::atomic<float> weight{0.0f}; std::atomic<std::uint32_t> id{0}; std::atomic<std::uint64_t> field{0}; std::atomic<float> sun{1.0f}; };
inline Shared g_shared;

inline bool env_on(const char *n) { const char *v = std::getenv(n); return !(v && v[0] == '0' && !v[1]); }
inline bool master() { static const bool k = env_on("SKYO_VR_CAVE"); return k; }
inline bool on() { static const bool k = master() && env_on("SKYO_VR_CAVE_SKY"); return k; }
inline bool land_on() { static const bool k = master() && env_on("SKYO_VR_CAVE_LAND"); return k; }
inline bool near_on() { static const bool k = master() && env_on("SKYO_VR_CAVE_NEAR"); return k; }
inline bool lamp_on() { static const bool k = master() && env_on("SKYO_VR_CAVE_LAMP"); return k; }
inline bool water_on() { static const bool k = master() && env_on("SKYO_VR_CAVE_WATER"); return k; }   // B285: ripples, glints and mirrored rock where the lamp lights cave water (0 = the even patch of B284)
inline float env_f(const char *n, float def) { const char *v = std::getenv(n); return v && *v ? static_cast<float>(std::atof(v)) : def; }
inline std::atomic<int> g_lamp_auto{-1};   // B276: PC OPTIONS "LAMP AUTOMATIC" (SKYO_VR_CAVE_LAMP_AUTO, default 0: the lamp comes on by hand only; 1: by itself in the dark); -1 = not read yet
inline bool lamp_auto() {
    int v = g_lamp_auto.load();
    if (v < 0) v = env_f("SKYO_VR_CAVE_LAMP_AUTO", 0.0f) != 0.0f ? 1 : 0, g_lamp_auto.store(v);
    return v != 0;
}

// ---- the map of cave air (20 m columns, up to 3 floors), as the shaders read it: 500 x 875 page numbers, then per page 16 x 16 columns x 3 floors x 2 words (floor | ceiling << 16, in 1/8 m;
// brightness at the floor | at the ceiling << 8, 0..255). Heights are metres UP; x, z are game world metres.
struct Map {
    static constexpr int kPX = 500, kPZ = 875, kPS = 16, kLY = 3;
    std::vector<std::uint32_t> w;
    std::atomic<bool> ready{false};
    // brightness of the column at height h, or -1: nothing of the column is at that height
    float column(int X, int Z, float h) const {
        if (X < 0 || Z < 0 || X >= kPX * kPS || Z >= kPZ * kPS) return 1.0f;
        const std::uint32_t p = w[static_cast<std::size_t>(Z / kPS) * kPX + X / kPS];
        if (p == 0xFFFFFFFFu) return 1.0f;
        const std::size_t at = static_cast<std::size_t>(kPX) * kPZ + ((static_cast<std::size_t>(p) * kPS + Z % kPS) * kPS + X % kPS) * kLY * 2;
        for (int k = 0; k < kLY; ++k) {
            const std::uint32_t a = w[at + 2 * k], b = w[at + 2 * k + 1], f = a & 0xFFFFu, c = a >> 16;
            if (f == 0xFFFFu) break;
            const float fl = f * 0.125f, ce = c == 0xFFFFu ? 1e9f : c * 0.125f;
            if (h < fl - 4.0f || h > ce + 4.0f) continue;
            if (c == 0xFFFFu) return 1.0f;
            const float t = std::fmin(std::fmax((h - fl) / std::fmax(ce - fl, 1.0f), 0.0f), 1.0f);
            return ((b & 255u) * (1.0f - t) + ((b >> 8) & 255u) * t) / 255.0f;
        }
        // a column the baker did not list at all reads as open
        return w[at] == 0xFFFF0000u || (w[at] & 0xFFFFu) == 0xFFFFu ? 1.0f : -1.0f;
    }
    // daylight 0..1 at a point, 4 columns blended
    float at(double x, float h, double z) const {
        if (!ready.load(std::memory_order_acquire)) return 1.0f;
        const float fx = static_cast<float>((x - 5.0) / 20.0), fz = static_cast<float>((z - 5.0) / 20.0);
        const int X = static_cast<int>(std::floor(fx)), Z = static_cast<int>(std::floor(fz));
        float s = 0.0f, ws = 0.0f;
        for (int j = 0; j < 4; ++j) {
            const float v = column(X + (j & 1), Z + (j >> 1), h);
            if (v < 0.0f) continue;
            const float q = ((j & 1) ? fx - X : 1.0f - (fx - X)) * ((j >> 1) ? fz - Z : 1.0f - (fz - Z)) + 1e-4f;
            s += q * v, ws += q;
        }
        return ws > 0.0f ? s / ws : 1.0f;
    }
    // is there cave air within `reach` metres (looked up every 40 m, at any height)
    bool near_cave(double x, double z, float reach) const {
        if (!ready.load(std::memory_order_acquire)) return true;
        const int X = static_cast<int>(x / 20.0), Z = static_cast<int>(z / 20.0), n = static_cast<int>(reach / 20.0f);
        for (int dz = -n; dz <= n; dz += 2)
            for (int dx = -n; dx <= n; dx += 2) {
                const int cx = X + dx, cz = Z + dz;
                if (dx * dx + dz * dz > n * n || cx < 0 || cz < 0 || cx >= kPX * kPS || cz >= kPZ * kPS) continue;
                const std::uint32_t p = w[static_cast<std::size_t>(cz / kPS) * kPX + cx / kPS];
                if (p == 0xFFFFFFFFu) continue;
                const std::size_t at = static_cast<std::size_t>(kPX) * kPZ + ((static_cast<std::size_t>(p) * kPS + cz % kPS) * kPS + cx % kPS) * kLY * 2;
                for (int k = 0; k < kLY && (w[at + 2 * k] & 0xFFFFu) != 0xFFFFu; ++k)
                    if ((w[at + 2 * k] >> 16) != 0xFFFFu && ((w[at + 2 * k + 1] & 255u) < 250u || ((w[at + 2 * k + 1] >> 8) & 255u) < 250u)) return true;
            }
        return false;
    }
};
inline Map &map() { static Map m; return m; }

// ---- the lamp and the aircraft, worked out once per field, read by the renderer
struct Craft {
    bool ok = false;
    double pos[3] = {};                     // game world, y DOWN
    float nose[3] = {0, 0, 1}, down[3] = {0, 1, 0};
    float S = 1.0f;                         // daylight at the aircraft, smoothed over 0.3 s
    float low = 0.0f, high = 0.0f;          // how much of each beam is on (moves in 0.25 s)
};
inline std::mutex &craft_lock() { static std::mutex m; return m; }
struct CraftRing { Craft c[16]; std::uint64_t frame[16] = {}; int last = 0; };
inline CraftRing &craft_ring() { static CraftRing r; return r; }
// the aircraft at a mesh's field (the newest if that field is gone)
inline Craft craft(std::uint64_t field) {
    const std::lock_guard<std::mutex> g(craft_lock());
    const CraftRing &r = craft_ring();
    return r.frame[field % 16] == field ? r.c[field % 16] : r.c[r.last];
}

inline std::atomic<bool> g_pad_lamp{false}, g_pad_lamp_own{false};   // the gamepad chord (bridge) / a button of its own (padmap)
inline std::atomic<bool> g_key_lamp{false};

struct Lamp {
    int hand = 0;            // 0 automatic, 1 low by hand, 2 high by hand, 3 off by hand
    bool dark = false;       // automatic: on
    int under = 0, over = 0, held = 0;
    bool long_done = false;
    float low = 0.0f, high = 0.0f, S = 1.0f;
    std::uint64_t frame = ~0ull, step = 0;
};
inline Lamp &lamp() { static Lamp l; return l; }

// once per field; returns a message to show, or nullptr
inline const char *craft_vblank(std::uint64_t frame, const std::uint8_t *ram);

template <class T> inline T rd(const std::uint8_t *ram, std::uint32_t a) { T v; std::memcpy(&v, ram + a, sizeof v); return v; }

struct Words { float overcast = 0, dim = 0, haze = 0, vis = 0; };
struct Entry { std::uint64_t frame = 0; float factor = 0; float col[16] = {}; Words w; };

struct State {
    static constexpr int kKeep = 300;        // 5 s of fields
    static constexpr int kFade = 60;         // back to the live numbers in 1 s
    Entry ring[kKeep];
    int n = 0, head = 0;                     // entries held, next slot
    bool holding = false;
    float weight = 0.0f;
    Entry held;
    std::uint64_t last_frame = 0, last_step = 0, since = 0;
    double pos[3] = {};
    float clock = 0.0f;
    bool have_last = false;
    int away = 0;
};
inline State &state() { static State s; return s; }


inline void drop(State &s, const char *why, std::uint64_t frame) {
    if (s.holding) std::fprintf(stderr, "[skyo-cave] hold dropped at field %llu (%s)\n", static_cast<unsigned long long>(frame), why);
    s.holding = false, s.weight = 0.0f, s.n = 0, s.head = 0;
    g_shared.weight.store(0.0f);
}

// once per field, with the game's live numbers; `w` comes back as the numbers to draw with
inline void vblank(std::uint64_t frame, const std::uint8_t *ram, Words &w) {
    static const bool log = [] { const char *v = std::getenv("SKYO_VR_CAVE_LOG"); return v && v[0] == '1'; }();
    if (!on() && !log) return;
    State &s = state();
    const float factor = rd<float>(ram, 0x284320u), clock = rd<float>(ram, 0x284324u);
    const std::uint64_t step = rd<std::uint64_t>(ram, 0x283FA0u);
    double pos[3];
    for (int i = 0; i < 3; ++i) pos[i] = static_cast<double>(rd<std::int64_t>(ram, 0x457240u + 8u * i)) / 32768.0;
    Entry e;
    e.frame = frame, e.factor = factor, e.w = w;
    for (int i = 0; i < 12; ++i) e.col[i] = rd<float>(ram, 0x57A050u + 4u * i);
    for (int i = 0; i < 4; ++i) e.col[12 + i] = rd<float>(ram, 0x57A080u + 4u * i);
    if (log && frame % 30 == 0)
        std::fprintf(stderr, "[skyo-cave] f%llu step %llu factor %.3f overcast %.1f dim %.1f haze %.1f vis %.1f sun %.2f %.2f %.2f amb %.2f %.2f %.2f roof %u pos %.0f %.1f %.0f hold %.2f\n", static_cast<unsigned long long>(frame),
                     static_cast<unsigned long long>(step), factor, w.overcast, w.dim, w.haze, w.vis, e.col[0], e.col[1], e.col[2], e.col[12], e.col[13], e.col[14], rd<std::uint32_t>(ram, 0x284038u), pos[0], pos[1], pos[2], s.weight);
    if (!on()) return;
    if (!std::isfinite(factor) || factor < 0.0f || factor > 1.0f) { drop(s, "the factor is no number from 0 to 1", frame); s.have_last = false; return; }
    if (s.have_last && frame != s.last_frame) {
        const double dx = pos[0] - s.pos[0], dy = pos[1] - s.pos[1], dz = pos[2] - s.pos[2];
        if (step < s.last_step) drop(s, "a new flight or a loaded state", frame);
        else if (dx * dx + dy * dy + dz * dz > 300.0 * 300.0) drop(s, "the aircraft jumped more than 300 m", frame);
        else if (std::fabs(clock - s.clock) > 600.0f && std::fabs(clock - s.clock) < 85800.0f) drop(s, "the clock jumped", frame);
    }
    const bool fresh = !s.have_last || frame != s.last_frame;
    s.have_last = true, s.last_frame = frame, s.last_step = step, s.clock = clock;
    for (int i = 0; i < 3; ++i) s.pos[i] = pos[i];
    if (!s.holding) {
        if (fresh) {
            s.ring[s.head] = e, s.head = (s.head + 1) % State::kKeep;
            if (s.n < State::kKeep) ++s.n;
        }
        auto at = [&](int back) -> const Entry & { return s.ring[(s.head + 2 * State::kKeep - 1 - back) % State::kKeep]; };
        float top = factor;
        for (int i = 0; i < s.n; ++i) top = std::fmax(top, at(i).factor);
        const bool have_map = map().ready.load(std::memory_order_acquire);
        const std::uint32_t key = rd<std::uint32_t>(ram, 0x282ea4u) << 8 | rd<std::uint32_t>(ram, 0x283F7Cu);
        const float here = map().at(pos[0], static_cast<float>(-pos[1]), pos[2]);
        static std::unordered_map<std::uint32_t, Entry> outside;   // the last numbers seen under the open sky, per stage and mode
        if (have_map && fresh && factor >= 0.98f && here >= 0.99f) outside[key] = e;
        // loaded (or started) inside a cave: nothing from before in the ring. The stage's last outside numbers, or in Free Flight a sky without the cave's overcast
        if (have_map && s.n < 30 && factor < 0.98f && here < 0.9f && top - factor <= 0.004f) {
            const auto it = outside.find(key);
            if (it != outside.end() || rd<std::uint32_t>(ram, 0x283F7Cu) == 4u) {
                s.held = it != outside.end() ? it->second : e;
                if (it == outside.end()) s.held.factor = 1.0f, s.held.w.overcast = 0.0f;
                s.holding = true, s.weight = 1.0f, s.since = frame;
                g_shared.field.store(it != outside.end() ? s.held.frame : 0u), g_shared.id.fetch_add(1u);
                std::fprintf(stderr, "[skyo-cave] hold starts at field %llu inside a cave (factor %.2f): %s\n", static_cast<unsigned long long>(frame), factor, it != outside.end() ? "the stage's last outside numbers" : "Free Flight, no cave overcast");
            }
        }
        // a fall starts a hold only in or within 400 m of cave air; detected early (0.004), so that the cloud cover does not flick back
        if (!s.holding && top - factor > 0.004f && (!have_map || map().near_cave(pos[0], pos[2], 400.0f))) {
            int back = 0;
            while (back < s.n - 1 && at(back).factor < top - 0.002f) ++back;
            back = back + 3 < s.n ? back + 3 : s.n - 1;   // a few fields earlier: the lights follow the weather words a field late
            s.held = at(back), s.holding = true, s.weight = 1.0f, s.since = frame;
            g_shared.field.store(s.held.frame), g_shared.id.fetch_add(1u);
            std::fprintf(stderr, "[skyo-cave] hold starts at field %llu: factor %.2f -> %.2f; kept from field %llu: overcast %.1f dim %.1f haze %.1f sun %.2f %.2f %.2f ambient %.2f %.2f %.2f (live now: overcast %.1f haze %.1f)\n",
                         static_cast<unsigned long long>(frame), top, factor, static_cast<unsigned long long>(s.held.frame), s.held.w.overcast, s.held.w.dim, s.held.w.haze, s.held.col[0], s.held.col[1], s.held.col[2], s.held.col[12],
                         s.held.col[13], s.held.col[14], w.overcast, w.haze);
        }
    } else if (fresh) {
        s.away = map().ready.load(std::memory_order_acquire) && !map().near_cave(pos[0], pos[2], 400.0f) ? s.away + 1 : 0;
        const bool back_up = factor >= s.held.factor - 0.02f || s.away > 300;
        s.weight = back_up ? s.weight - 1.0f / State::kFade : std::fmin(1.0f, s.weight + 1.0f / State::kFade);
        if (s.weight <= 0.0f) {
            std::fprintf(stderr, "[skyo-cave] hold ends at field %llu after %llu fields: factor %.2f back at the kept %.2f; live overcast %.1f haze %.1f\n", static_cast<unsigned long long>(frame), static_cast<unsigned long long>(frame - s.since), factor,
                         s.held.factor, w.overcast, w.haze);
            s.holding = false, s.weight = 0.0f, s.n = 0, s.head = 0;
        }
    }
    if (s.holding) {
        const float k = s.weight;
        w.overcast += (s.held.w.overcast - w.overcast) * k, w.dim += (s.held.w.dim - w.dim) * k;
        w.haze += (s.held.w.haze - w.haze) * k, w.vis += (s.held.w.vis - w.vis) * k;
    }
    g_shared.weight.store(s.weight);
    float share = 1.0f;   // B275: the live sun against the kept one (the land in a cave is capped by the live picture)
    if (s.holding) {
        const float held = s.held.col[0] + s.held.col[1] + s.held.col[2];
        if (held > 0.01f) share = std::fmin(1.0f, std::fmax(0.0f, (e.col[0] + e.col[1] + e.col[2]) / held));
    }
    g_shared.sun.store(share);
}

// the light colours C0..C2 (12 floats) and the ambient (4) of our copy, after the read and before the night blend
inline void hold_light(float *col16) {
    const State &s = state();
    if (!s.holding) return;
    for (int i = 0; i < 16; ++i) col16[i] += (s.held.col[i] - col16[i]) * s.weight;
}

inline std::uint32_t mix_rgb(std::uint32_t a, std::uint32_t b, float k) {   // r | g << 8 | b << 16; the top byte of a stays
    std::uint32_t o = a & 0xFF000000u;
    for (int i = 0; i < 24; i += 8) {
        const float x = static_cast<float>((a >> i) & 255u), y = static_cast<float>((b >> i) & 255u);
        o |= static_cast<std::uint32_t>(x + (y - x) * k + 0.5f) << i;
    }
    return o;
}

inline const char *craft_vblank(std::uint64_t frame, const std::uint8_t *ram) {
    if (!master()) return nullptr;
    Lamp &l = lamp();
    if (frame == l.frame) return nullptr;
    l.frame = frame;
    Craft c;
    c.ok = true;
    for (int i = 0; i < 3; ++i) c.pos[i] = static_cast<double>(rd<std::int64_t>(ram, 0x457240u + 8u * i)) / 32768.0;
    for (int i = 0; i < 3; ++i) c.down[i] = rd<float>(ram, 0x4572C0u + 16u + 4u * i), c.nose[i] = rd<float>(ram, 0x4572C0u + 32u + 4u * i);
    for (int i = 0; i < 3; ++i) c.ok = c.ok && std::isfinite(c.pos[i]) && std::fabs(c.down[i]) <= 1.01f && std::fabs(c.nose[i]) <= 1.01f;
    const std::uint64_t step = rd<std::uint64_t>(ram, 0x283FA0u);
    if (step < l.step) l.hand = 0, l.dark = false, l.under = l.over = 0;   // the next flight
    l.step = step;
    const float S = c.ok ? map().at(c.pos[0], static_cast<float>(-c.pos[1]), c.pos[2]) : 1.0f;
    l.S += (S - l.S) * (1.0f - std::exp(-1.0f / (0.3f * 60.0f)));
    // automatic: low beam on under 0.30 for 0.5 s, off over 0.45 for 1.5 s
    l.under = S < 0.30f ? l.under + 1 : 0, l.over = S > 0.45f ? l.over + 1 : 0;
    if (l.under >= 30) l.dark = true;
    if (l.over >= 90) l.dark = false;
    const char *say = nullptr;
    if (lamp_on()) {
        const bool down = g_pad_lamp.load() || g_pad_lamp_own.load() || g_key_lamp.load();
        // B275: short press (on letting go): low -> high -> off -> low. Long press: back to automatic. Off by hand stays off until a press or the next flight
        const bool autom = lamp_auto();
        const int now = l.hand == 0 ? (autom && l.dark ? 1 : 3) : l.hand;   // 1 low, 2 high, 3 off
        if (down) {
            if (++l.held == 30 && !l.long_done) l.long_done = true, l.hand = 0, say = autom ? "LAMP AUTO" : "LAMP OFF";
        } else {
            if (l.held > 0 && !l.long_done) {
                if (now == 1) l.hand = 2, say = "HIGH BEAM";
                else if (now == 2) l.hand = 3, say = "LAMP OFF";
                else l.hand = 1, say = "LOW BEAM";
            }
            l.held = 0, l.long_done = false;
        }
        const int want = l.hand == 0 ? (autom && l.dark ? 1 : 3) : l.hand;
        const float stp = 1.0f / 15.0f;
        auto ease = [&](float &v, float to) { v = v < to ? std::fmin(to, v + stp) : std::fmax(to, v - stp); };
        ease(l.low, want == 1 ? 1.0f : 0.0f), ease(l.high, want == 2 ? 1.0f : 0.0f);
    }
    c.S = l.S, c.low = l.low, c.high = l.high;
    if (say) std::fprintf(stderr, "[skyo-cave] field %llu: %s (daylight at the aircraft %.2f)\n", static_cast<unsigned long long>(frame), say, l.S);
    static bool was = false;
    const bool lit = l.low + l.high > 0.0f;
    if (lit != was) was = lit, std::fprintf(stderr, "[skyo-cave] field %llu: lamp %s (daylight at the aircraft %.2f, %s)\n", static_cast<unsigned long long>(frame), lit ? "lights" : "out", l.S, l.hand ? "by hand" : "automatic");
    const std::lock_guard<std::mutex> g(craft_lock());
    { CraftRing &r = craft_ring(); r.c[frame % 16] = c, r.frame[frame % 16] = frame, r.last = static_cast<int>(frame % 16); }
    return say;
}

}  // namespace cave
namespace cliff {
inline std::atomic<int> g_level{-1};   // B277: PC OPTIONS "CLIFFS" (0 off, 1 subtle, 2 strong); -1 = as SKYO_VR_CLIFF_STRENGTH said at start
}  // namespace cliff
}  // namespace skyo

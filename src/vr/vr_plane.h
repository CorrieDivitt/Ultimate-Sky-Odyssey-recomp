// B241 (docs\PLANE.md): the player's plane in the outside views. SKYO_VR_PLANE_PAINT (default 1, strength 0..1, 0 = the game's texture) and SKYO_VR_PLANE_LIGHT (default 1, strength 0..1, 0 = the game's light only).
// CPU half, plain C++ (no Vulkan): the switches, smooth normals rebuilt from the triangles, the worker thread that enlarges the paint, the light's numbers. Own code.
#pragma once
#include "paint_up.h"
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <chrono>
#include <deque>
#include <exception>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace skyo::plane {

inline float strength(const char *name) {
    const char *v = std::getenv(name);
    const float s = v && *v ? static_cast<float>(std::atof(v)) : 1.0f;
    return s < 0 ? 0 : s > 1 ? 1 : s;
}
inline float paint() { static const float s = strength("SKYO_VR_PLANE_PAINT"); return s; }
inline float light() { static const float s = strength("SKYO_VR_PLANE_LIGHT"); return s; }
// B244 (the plane was flat): which look (1 = as B243, 2 = natural, 3 = stronger; key N changes it), and for looks 2 and 3 the strength of the light-and-shade and of the highlights (0 = the game's own shading / none).
inline int &look() { static int n = [] { const char *v = std::getenv("SKYO_VR_PLANE_LOOK"); const int k = v && *v ? std::atoi(v) : 2; return k < 1 || k > 3 ? 2 : k; }(); return n; }
inline float shade() { static const float s = strength("SKYO_VR_PLANE_SHADE"); return s; }
inline float shine() { static const float s = strength("SKYO_VR_PLANE_SHINE"); return s; }
inline bool wanted() { return paint() > 0 || light() > 0; }   // the runtime must tag the plane's prims for either

// ---- smooth normals: V has x, y, z, nrm. list = (first, count) triangle lists of the plane. Same rule as tested offline (normals.py): weld corners within 2 mm, average the face normals
// round a corner that are within 60 degrees of the face (sign-free: winding does not matter); each face is turned to the camera (the origin) first.
inline std::uint32_t pack(float x, float y, float z) {
    auto b = [](float f) { return static_cast<std::uint32_t>(static_cast<int>(std::lround(f * 127.0f)) & 255); };
    return b(x) | b(y) << 8 | b(z) << 16;
}
template <class V> void normals(V *verts, const std::vector<std::pair<std::uint32_t, std::uint32_t>> &list) {
    struct F { float n[3], u[3]; std::uint32_t first; };
    std::vector<F> f;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> at;
    auto key = [](const V &v) {
        const auto q = [](float a) { return static_cast<std::uint64_t>(static_cast<std::int64_t>(std::floor(a * 500.0f + 0.5f)) & 0x1FFFFF); };
        return q(v.x) | q(v.y) << 21 | q(v.z) << 42;
    };
    for (const auto &l : list)
        for (std::uint32_t i = l.first; i + 2 < l.first + l.second; i += 3) {
            const V &a = verts[i], &b = verts[i + 1], &c = verts[i + 2];
            const float e1[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, e2[3] = {c.x - a.x, c.y - a.y, c.z - a.z};
            F t{{e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]}, {}, i};
            if (t.n[0] * a.x + t.n[1] * a.y + t.n[2] * a.z > 0) for (float &k : t.n) k = -k;
            const float len = std::sqrt(t.n[0] * t.n[0] + t.n[1] * t.n[1] + t.n[2] * t.n[2]);
            for (int k = 0; k < 3; ++k) t.u[k] = len > 1e-12f ? t.n[k] / len : 0.0f;
            for (int k = 0; k < 3; ++k) at[key(verts[i + k])].push_back(static_cast<std::uint32_t>(f.size()));
            f.push_back(t);
        }
    for (const F &t : f)
        for (int c = 0; c < 3; ++c) {
            float s[3] = {0, 0, 0};
            for (std::uint32_t j : at[key(verts[t.first + c])]) {
                const float d = f[j].u[0] * t.u[0] + f[j].u[1] * t.u[1] + f[j].u[2] * t.u[2];
                if (std::fabs(d) < 0.5f) continue;
                for (int k = 0; k < 3; ++k) s[k] += d < 0 ? -f[j].n[k] : f[j].n[k];
            }
            const float len = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
            verts[t.first + c].nrm = len > 1e-12f ? pack(s[0] / len, s[1] / len, s[2] / len) : pack(t.u[0], t.u[1], t.u[2]);
        }
}

// ---- the paint: the renderer keeps the pixels of every 512 x 256 texture it receives; the first opaque plane draw of one asks for it; a worker enlarges it; the old picture stays until it is ready.
class Painter {
public:
    struct Done { std::uint64_t hash; std::uint32_t w, h; std::vector<std::uint32_t> px; float ms; };
    ~Painter() {
        { std::lock_guard<std::mutex> l(m_); quit_ = true; }
        cv_.notify_all();
        if (t_.joinable()) t_.join();
    }
    void note(std::uint64_t hash, std::uint32_t w, std::uint32_t h, const std::vector<std::uint32_t> &px) {
        if (paint() <= 0 || w != 512 || h != 256 || px.size() != 512u * 256u || src_.count(hash)) return;
        if (src_.size() >= 64) { src_.erase(order_.front()); order_.pop_front(); }
        src_[hash] = px, order_.push_back(hash);
    }
    void want(std::uint64_t hash) {
        if (asked_.count(hash) || asked_.size() >= 12) return;   // at most 12 paints (about 130 MB of video memory); more stay as the game's
        const auto it = src_.find(hash);
        if (it == src_.end()) return;
        asked_.insert(hash);
        { std::lock_guard<std::mutex> l(m_); jobs_.push_back({hash, it->second}); }
        if (!t_.joinable()) t_ = std::thread([this] { run(); });
        cv_.notify_one();
    }
    bool take(Done &out) {
        std::lock_guard<std::mutex> l(m_);
        if (done_.empty()) return false;
        out = std::move(done_.front()), done_.pop_front();
        return true;
    }
    void give_back(Done &&d) { std::lock_guard<std::mutex> l(m_); done_.push_front(std::move(d)); }   // no room to upload this frame
private:
    void run() {
        for (;;) {
            std::pair<std::uint64_t, std::vector<std::uint32_t>> j;
            {
                std::unique_lock<std::mutex> l(m_);
                cv_.wait(l, [this] { return quit_ || !jobs_.empty(); });
                if (quit_) return;
                j = std::move(jobs_.front()), jobs_.pop_front();
            }
            const auto t0 = std::chrono::steady_clock::now();
            Done d{j.first, 2048, 1024, {}, 0.0f};
            try { d.px = skyo::paint::paint_up(j.second.data(), 512, 256, paint(), 2); }
            catch (const std::exception &e) { std::fprintf(stderr, "[skyo-plane] paint not enlarged, the game's own is kept: %s\n", e.what()); continue; }
            d.ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
            std::lock_guard<std::mutex> l(m_);
            done_.push_back(std::move(d));
        }
    }
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> src_;
    std::deque<std::uint64_t> order_;
    std::unordered_set<std::uint64_t> asked_;
    std::thread t_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::pair<std::uint64_t, std::vector<std::uint32_t>>> jobs_;
    std::deque<Done> done_;
    bool quit_ = false;
};

// ---- the light's numbers, written once per frame (std140, PlaneU in shaders\plane_light.glsl). Directions in the mesh's own frame.
struct Block {
    float l0[4], l1[4], l2[4];   // the game's three light directions, mesh frame
    float c0[4], c1[4], c2[4], amb[4];
    float skyAmb[4];             // rgb: light from above; w: strength
    float gndAmb[4];             // rgb: light from below; w: 1 = the new sky is on
    float sunCol[4];             // rgb: the highlight's colour; w: evening 0..1
    float up[4];                 // world up, mesh frame
    float sunDir[4];             // xyz: the sun the sky shows, mesh frame; w: how much of it gets through (0 at night, under a full overcast, in a storm)
    float par[4];                // x: look, y: shade strength, z: highlight strength, w: night 0..1
    float sm[16];                // the plane's own shadow map (vr_plane.inc plane_shadow)
    float shp[4];                // x: self-shadow strength (0 = none), y: one texel, z: depth bias, w: relief strength
    float ctr[4];                // the plane's middle, mesh frame
};
inline float sstep(float a, float b, float x) { const float t = std::fmin(1.0f, std::fmax(0.0f, (x - a) / (b - a))); return t * t * (3 - 2 * t); }
struct In {
    float light[28];             // Mesh::far_light
    float far_m[9];              // Mesh::far_m (mesh frame -> game world, y down)
    bool sky_on; float sky_up[3], sky_low[3], sun_y, night, overcast, sun[3], storm;   // from the new sky's block
};
inline void fill(const In &in, Block &b) {
    b = Block{};
    auto to_mesh = [&](float rx, float ry, float rz, float *out) {   // game axes (y down) -> mesh frame, unit
        const float sg[3] = {1, -1, -1}; float v[3], len = 0;
        for (int k = 0; k < 3; ++k) { v[k] = sg[k] * (in.far_m[k] * rx + in.far_m[3 + k] * ry + in.far_m[6 + k] * rz); len += v[k] * v[k]; }
        len = std::sqrt(len);
        for (int k = 0; k < 3; ++k) out[k] = len > 1e-9f ? v[k] / len : 0.0f;
    };
    const float *L = in.light;
    float *ld[3] = {b.l0, b.l1, b.l2}, *lc[3] = {b.c0, b.c1, b.c2};
    for (int k = 0; k < 3; ++k) { to_mesh(L[k], L[4 + k], L[8 + k], ld[k]); for (int j = 0; j < 3; ++j) lc[k][j] = L[12 + 4 * k + j]; }
    for (int j = 0; j < 3; ++j) b.amb[j] = L[24 + j];
    to_mesh(0, -1, 0, b.up);
    const float ll = std::sqrt(L[0] * L[0] + L[4] * L[4] + L[8] * L[8]);
    const float sy = in.sky_on ? in.sun_y : ll > 1e-6f ? -L[4] / ll : 0.7f;
    const float el = std::asin(std::fmax(-1.0f, std::fmin(1.0f, sy))), night = in.sky_on ? in.night : 0.0f;
    const float day = sstep(-0.12f, 0.12f, el) * (1 - night);
    float s[3] = {0.62f, 0.75f, 1.0f};
    if (in.sky_on) for (int j = 0; j < 3; ++j) s[j] = (in.sky_up[j] + in.sky_low[j]) * 0.5f;
    auto lum = [](const float *c) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; };
    const float sl = lum(s);
    for (int j = 0; j < 3; ++j) s[j] = (s[j] + (sl - s[j]) * 0.45f) / std::fmax(0.02f, sl);
    const float ground[3] = {1.10f, 0.98f, 0.76f}, c0l = std::fmax(0.05f, lum(b.c0));
    for (int j = 0; j < 3; ++j) {
        b.skyAmb[j] = s[j] * (0.10f + 0.38f * day);
        b.gndAmb[j] = ground[j] * (1 + (b.c0[j] / c0l - 1) * 0.5f) * (0.055f + 0.21f * day);
        b.sunCol[j] = b.c0[j] * (0.45f + 0.55f * day) / 0.64f;
    }
    if (in.sky_on) to_mesh(in.sun[0], -in.sun[1], in.sun[2], b.sunDir);   // sky frame is y up, the game's y down
    else for (int j = 0; j < 3; ++j) b.sunDir[j] = b.l0[j];
    b.sunDir[3] = sstep(-0.03f, 0.06f, sy) * (1 - night) * (in.sky_on ? (1 - sstep(0.2f, 0.8f, in.overcast)) * (1 - std::fmin(1.0f, std::fmax(0.0f, in.storm))) : 1.0f);
    b.par[0] = static_cast<float>(look()), b.par[1] = shade(), b.par[2] = shine(), b.par[3] = night;
    b.skyAmb[3] = light(), b.gndAmb[3] = in.sky_on ? 1.0f : 0.0f;
    b.sunCol[3] = in.sky_on ? (1 - sstep(0.17f, 0.45f, el)) * sstep(-0.09f, 0.0f, el) * (1 - night) * (1 - in.overcast) : 0.0f;
}

}   // namespace skyo::plane

// Sky Odyssey, natural light in caves (docs\CAVES.md): the parts shared by build_cavelight.cpp and check_cavelight.cpp. Own code.
// Reads farland_ring.bin (build_farland.py --split-skirts, made from the player's own disc), traces daylight through the land's triangles.
// Coordinates here: x, z = metres from the middle of the map (80 km, 140 km), y = metres UP (the file has y down).
#pragma once
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define fseek64 _fseeki64
#define ftell64 _ftelli64
#else
#include <unistd.h>
#define fseek64 fseeko
#define ftell64 ftello
#endif
using std::vector;
struct V3 { float x = 0, y = 0, z = 0; };
static inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static inline float len(V3 a) { return std::sqrt(dot(a, a)); }
static inline V3 nrm(V3 a) { const float l = len(a); return l > 1e-9f ? a * (1 / l) : V3{0, 1, 0}; }
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float smooth(float a, float b, float x) { x = clampf((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static inline double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static int g_jobs = 4;
static std::string g_pause_file;   // helpers only (--pause-file): wait while this file exists
static void pause_check() {
    if (g_pause_file.empty()) return;
    for (;;) { std::FILE *f = std::fopen(g_pause_file.c_str(), "rb"); if (!f) return; std::fclose(f); std::this_thread::sleep_for(std::chrono::seconds(2)); }
}
static void low_priority() {
#ifdef _WIN32
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
#else
    if (nice(10) == -1) {}
#endif
}
template <class F> static void par(std::size_t n, F f, std::size_t block = 64) {
    std::atomic<std::size_t> k{0};
    vector<std::thread> t;
    for (int i = 0; i < g_jobs; ++i) t.emplace_back([&] { for (std::size_t b; (b = k.fetch_add(block)) < n;) { if (!(b / block & 63)) pause_check(); for (std::size_t j = b; j < std::min(n, b + block); ++j) f(j); } });
    for (auto &x : t) x.join();
}

// ---------------------------------------------------------------- the ring file
struct FVert { float p[3], uv[2]; std::uint8_t c[4]; std::int8_t n[4]; };
static_assert(sizeof(FVert) == 28, "vertex");
struct FGroup { std::uint32_t tex, wrap, first, count; std::uint8_t tint[4]; std::uint32_t real, side[4]; };
static_assert(sizeof(FGroup) == 40, "group");
struct Chunk { int x, z; vector<FVert> v; vector<std::uint32_t> i; vector<FGroup> g; };
struct Ring {
    std::uint64_t bytes = 0; std::uint32_t nchunk = 0; vector<Chunk> c;
    bool load(const char *path) {
        std::FILE *f = std::fopen(path, "rb");
        if (!f) { std::printf("cannot open %s\n", path); return false; }
        fseek64(f, 0, SEEK_END); bytes = (std::uint64_t)ftell64(f); fseek64(f, 0, SEEK_SET);
        std::uint8_t h[32];
        auto u32 = [](const std::uint8_t *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; };
        auto u64 = [](const std::uint8_t *p) { std::uint64_t v; std::memcpy(&v, p, 8); return v; };
        if (std::fread(h, 1, 32, f) != 32 || std::memcmp(h, "SKFL", 4) || u32(h + 4) != 3) { std::printf("%s is not a version 3 far land file\n", path); std::fclose(f); return false; }
        nchunk = u32(h + 8);
        vector<std::uint8_t> d(104ull * nchunk);
        fseek64(f, 32 + 16ll * u32(h + 12), SEEK_SET);
        bool ok = std::fread(d.data(), 1, d.size(), f) == d.size();
        c.resize(nchunk);
        for (std::uint32_t k = 0; ok && k < nchunk; ++k) {
            const std::uint8_t *e = &d[104ull * k]; std::uint16_t x, z; std::memcpy(&x, e, 2); std::memcpy(&z, e + 2, 2);
            Chunk &C = c[k]; C.x = x, C.z = z; C.v.resize(u32(e + 20)); C.i.resize(u32(e + 24)); C.g.resize(u32(e + 92));
            auto rd = [&](std::uint64_t o, void *p, std::size_t n) { if (n) { fseek64(f, (long long)o, SEEK_SET); ok = ok && std::fread(p, 1, n, f) == n; } };
            rd(u64(e + 28), C.v.data(), C.v.size() * 28); rd(u64(e + 36), C.i.data(), C.i.size() * 4); rd(u64(e + 96), C.g.data(), C.g.size() * 40);
            for (auto i : C.i) if (i >= C.v.size()) ok = false;
        }
        std::fclose(f);
        if (!ok) std::printf("%s is damaged\n", path);
        return ok;
    }
};
static inline V3 wpos(const Chunk &C, const FVert &v) { return {v.p[0] + (C.x * 4000.f - 80000.f), -v.p[1], v.p[2] + (C.z * 4000.f - 140000.f)}; }

// ---------------------------------------------------------------- triangles and the ray tree
struct Tri { V3 p[3], g; };
static Tri make_tri(const Chunk &C, const FVert &a, const FVert &b, const FVert &c) {
    Tri t; t.p[0] = wpos(C, a), t.p[1] = wpos(C, b), t.p[2] = wpos(C, c);
    t.g = nrm(cross(t.p[1] - t.p[0], t.p[2] - t.p[0]));
    const V3 n{float(a.n[0] + b.n[0] + c.n[0]), -float(a.n[1] + b.n[1] + c.n[1]), float(a.n[2] + b.n[2] + c.n[2])};
    const float d = dot(t.g, nrm(n)); if (std::fabs(d) < .3f ? true : d < 0) t.g = t.g * -1;   // the file's corner order gives the front (all but 1,296 of 5.6 million); the normals decide only where they are clear
    return t;
}
static vector<Tri> T;
struct Node { V3 a, b; int l, n; };
static vector<Node> B; static vector<int> I;
static void grow(V3 &a, V3 &b, V3 p) { a = {std::min(a.x, p.x), std::min(a.y, p.y), std::min(a.z, p.z)}; b = {std::max(b.x, p.x), std::max(b.y, p.y), std::max(b.z, p.z)}; }
static float ax(const V3 &v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; }
static void build_node(int nd, int s, int e, const vector<V3> &C) {
    const V3 hi{1e9f, 1e9f, 1e9f}, lo{-1e9f, -1e9f, -1e9f};
    V3 a = hi, b = lo, ca = hi, cb = lo;
    for (int i = s; i < e; ++i) { for (auto &p : T[I[i]].p) grow(a, b, p); grow(ca, cb, C[I[i]]); }
    B[nd].a = a, B[nd].b = b;
    if (e - s <= 4) { B[nd].l = s, B[nd].n = e - s; return; }
    constexpr int K = 12; float best = 1e30f; int bx = -1, bk = 0;
    for (int x = 0; x < 3; ++x) {
        const float l0 = ax(ca, x), h0 = ax(cb, x); if (h0 - l0 < 1e-3f) continue;
        V3 ba[K], bb[K]; int bn[K] = {}; for (int k = 0; k < K; ++k) ba[k] = hi, bb[k] = lo;
        for (int i = s; i < e; ++i) { const int k = std::min(K - 1, int((ax(C[I[i]], x) - l0) / (h0 - l0) * K)); ++bn[k]; for (auto &p : T[I[i]].p) grow(ba[k], bb[k], p); }
        auto area = [](V3 p, V3 q) { const V3 d = q - p; return d.x < 0 ? 0.f : d.x * d.y + d.y * d.z + d.z * d.x; };
        for (int k = 1; k < K; ++k) {
            V3 a1 = hi, b1 = lo, a2 = hi, b2 = lo; int n1 = 0, n2 = 0;
            for (int j = 0; j < K; ++j) if (bn[j]) { if (j < k) grow(a1, b1, ba[j]), grow(a1, b1, bb[j]), n1 += bn[j]; else grow(a2, b2, ba[j]), grow(a2, b2, bb[j]), n2 += bn[j]; }
            if (!n1 || !n2) continue;
            const float c = area(a1, b1) * n1 + area(a2, b2) * n2; if (c < best) best = c, bx = x, bk = k;
        }
    }
    int m = (s + e) / 2;
    if (bx >= 0) { const float l0 = ax(ca, bx), h0 = ax(cb, bx); m = int(std::partition(I.begin() + s, I.begin() + e, [&](int i) { return std::min(K - 1, int((ax(C[i], bx) - l0) / (h0 - l0) * K)) < bk; }) - I.begin()); }
    const int l = (int)B.size(); B.push_back({}); B.push_back({}); B[nd].l = l, B[nd].n = 0;
    build_node(l, s, m, C); build_node(l + 1, m, e, C);
}
static void build_tree() {
    I.resize(T.size()); vector<V3> C(T.size());
    for (std::size_t i = 0; i < T.size(); ++i) I[i] = (int)i, C[i] = (T[i].p[0] + T[i].p[1] + T[i].p[2]) * (1 / 3.f);
    B.clear(); B.reserve(T.size()); B.push_back({}); build_node(0, 0, (int)T.size(), C);
}
struct Hit { float t = 1e30f; int i = -1; };
static inline void isect(const Tri &t, V3 o, V3 d, Hit &h, int i) {
    const V3 e1 = t.p[1] - t.p[0], e2 = t.p[2] - t.p[0], p = cross(d, e2); const float det = dot(e1, p); if (std::fabs(det) < 1e-9f) return;
    const float iv = 1 / det; const V3 s = o - t.p[0]; const float u = dot(s, p) * iv; if (u < -1e-5f || u > 1.00001f) return;
    const V3 q = cross(s, e1); const float v = dot(d, q) * iv; if (v < -1e-5f || u + v > 1.00001f) return;
    const float r = dot(e2, q) * iv; if (r < 0.01f || r >= h.t) return;
    h.t = r, h.i = i;
}
static Hit trace(V3 o, V3 d, float mx = 1e30f) {
    Hit h; h.t = mx;
    auto inv = [](float x) { return 1 / (std::fabs(x) < 1e-9f ? 1e-9f : x); };
    const V3 iv{inv(d.x), inv(d.y), inv(d.z)}; int st[128], n = 0; st[n++] = 0;
    auto box = [&](const Node &b) {
        const float x0 = (b.a.x - o.x) * iv.x, x1 = (b.b.x - o.x) * iv.x, y0 = (b.a.y - o.y) * iv.y, y1 = (b.b.y - o.y) * iv.y, z0 = (b.a.z - o.z) * iv.z, z1 = (b.b.z - o.z) * iv.z;
        const float a = std::max(std::max(std::min(x0, x1), std::min(y0, y1)), std::min(z0, z1)), c = std::min(std::min(std::max(x0, x1), std::max(y0, y1)), std::max(z0, z1));
        return c >= std::max(a, 0.f) && a < h.t ? a : 1e30f;
    };
    while (n) {
        const Node &b = B[st[--n]];
        if (b.n) { for (int k = 0; k < b.n; ++k) isect(T[I[b.l + k]], o, d, h, I[b.l + k]); continue; }
        const float l = box(B[b.l]), r = box(B[b.l + 1]);
        if (l < r) { if (r < 1e29f) st[n++] = b.l + 1; if (l < 1e29f) st[n++] = b.l; } else { if (l < 1e29f) st[n++] = b.l; if (r < 1e29f) st[n++] = b.l + 1; }
    }
    return h;
}

// ---------------------------------------------------------------- columns of air, 10 m: how far a roofed place is from open air
static const float CS = 10; static const int CW = 16000, CH = 28000; static const V3 UP{0.001f, 1, 0.0007f};
struct Air { int x, z; float f, c; float d = 1e9f; int comp = -1; };   // floor, ceiling (1e9 = open to the sky), distance to open air
static vector<Air> A; static std::unordered_map<std::uint32_t, std::pair<int, int>> AM; static vector<float> comp_depth;
static std::uint32_t ck(int x, int z) { return (std::uint32_t)z * CW + (std::uint32_t)x; }
static bool sky(const Air &a) { return a.c > 9e8f; }
static bool cave(int i) { return A[i].comp >= 0 && comp_depth[A[i].comp] > 60; }   // roofed places that never get further than 60 m from open air stay as they are
template <class F> static void neighbours(int i, F fn) {
    const Air a = A[i];
    for (int dz = -1; dz < 2; ++dz) for (int dx = -1; dx < 2; ++dx) {
        if (!dx && !dz) continue;
        const auto it = AM.find(ck(a.x + dx, a.z + dz)); if (it == AM.end()) continue;
        for (int k = 0; k < it->second.second; ++k) { const int j = it->second.first + k; if (std::min(a.c, A[j].c) - std::max(a.f, A[j].f) > 2) fn(j, dx && dz ? 14.14f : 10.f); }
    }
}
// a ray straight up that finds sky may have slipped through a seam between two roof triangles: 1 = rays 1 m beside it nearly all meet a roof. p moves beside the seam
static bool seam(V3 &p) {
    static const float D[4][2] = {{1.f, .3f}, {-.3f, 1.f}, {-1.f, -.3f}, {.3f, -1.f}}; int n = 0, at = -1;
    for (int k = 0; k < 4; ++k) { const Hit h = trace(p + V3{D[k][0], 0, D[k][1]}, UP); if (h.i >= 0 && T[h.i].g.y <= 0) ++n, at = k; }
    if (n < 3) return false;
    p.x += D[at][0], p.z += D[at][1]; return true;
}
static void build_columns() {
    vector<std::uint8_t> m((std::size_t)CW * CH, 0);
    for (auto &t : T) if (t.g.y < -.02f) {
        float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f; for (auto &p : t.p) x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), z0 = std::min(z0, p.z), z1 = std::max(z1, p.z);
        for (int z = std::max(1, int((z0 + 140000) / CS) - 1); z <= std::min(CH - 2, int((z1 + 140000) / CS) + 1); ++z) for (int x = std::max(1, int((x0 + 80000) / CS) - 1); x <= std::min(CW - 2, int((x1 + 80000) / CS) + 1); ++x) m[(std::size_t)z * CW + x] = 1;
    }
    vector<vector<Air>> R(CH);
    par(CH, [&](std::size_t z) { for (int x = 0; x < CW; ++x) if (m[z * CW + x]) {
        V3 p{(x + .5f) * CS - 80000, -1500, (z + .5f) * CS - 140000}; float fl = 0; int moved = 0;
        for (int k = 0; k < 60; ++k) { const Hit h = trace(p, UP); if (h.i < 0) { if (fl < 1e8f && moved < 3 && seam(p)) { ++moved; continue; } break; } p.y += h.t + .05f; if (T[h.i].g.y > 0) fl = std::max(0.f, p.y); else { if (fl < 1e8f && p.y - fl > 4) R[z].push_back({x, (int)z, fl, p.y}); fl = 1e9f; } }
        if (fl > 1e8f) fl = std::max(0.f, p.y);
        R[z].push_back({x, (int)z, fl, 1e9f});
    } }, 16);
    for (auto &r : R) for (auto &v : r) { auto &e = AM[ck(v.x, v.z)]; if (!e.second) e.first = (int)A.size(); ++e.second; A.push_back(v); }
    vector<vector<int>> bk(20000);
    for (std::size_t i = 0; i < A.size(); ++i) if (sky(A[i])) A[i].d = 0; else neighbours((int)i, [&](int j, float s) { if (sky(A[j])) A[i].d = std::min(A[i].d, s * .5f); });
    for (std::size_t i = 0; i < A.size(); ++i) if (!sky(A[i]) && A[i].d < 1e8f) bk[(int)A[i].d].push_back((int)i);
    for (std::size_t b = 0; b < bk.size(); ++b) for (std::size_t q = 0; q < bk[b].size(); ++q) { const int i = bk[b][q]; if ((int)A[i].d < (int)b) continue; neighbours(i, [&](int j, float s) { if (sky(A[j])) return; const float n = A[i].d + s; if (n < A[j].d - .01f && n < 19999) { A[j].d = n; bk[(int)n].push_back(j); } }); }
    for (std::size_t s = 0; s < A.size(); ++s) if (!sky(A[s]) && A[s].comp < 0) {
        const int c = (int)comp_depth.size(); float dm = 0; vector<int> st{(int)s}; A[s].comp = c;
        while (!st.empty()) { const int i = st.back(); st.pop_back(); if (A[i].d < 1e8f) dm = std::max(dm, A[i].d); neighbours(i, [&](int j, float) { if (!sky(A[j]) && A[j].comp < 0) A[j].comp = c, st.push_back(j); }); }
        comp_depth.push_back(dm);   // sealed pockets (no way to open air) have 0
    }
    // a sealed pocket that touches a cave (a crevice narrower than the columns) is part of that cave; other sealed pockets are left alone
    vector<int> pk; for (std::size_t i = 0; i < A.size(); ++i) if (A[i].comp >= 0 && comp_depth[A[i].comp] <= 60) pk.push_back((int)i);   // and roofed scraps beside a cave whose way to open air is far shorter than the cave's own: a wrong link through rock
    vector<std::uint8_t> real(A.size()); for (std::size_t i = 0; i < A.size(); ++i) real[i] = A[i].comp >= 0 && cave((int)i);   // caves with a way to open air: a scrap may only join these
    for (bool more = true; more;) {
        more = false; vector<std::pair<int, float>> hit;
        for (int i : pk) if (comp_depth[A[i].comp] <= 60) for (int dz = -2; dz < 3; ++dz) for (int dx = -2; dx < 3; ++dx) {
            const auto it = AM.find(ck(A[i].x + dx, A[i].z + dz)); if (it == AM.end()) continue;
            for (int k = 0; k < it->second.second; ++k) { const int j = it->second.first + k; if (!sky(A[j]) && cave(j) && std::min(A[i].c, A[j].c) - std::max(A[i].f, A[j].f) > -4 && (A[i].d > 1e8f || (real[j] && A[j].d > A[i].d + 30))) hit.push_back({A[i].comp, A[i].d > 1e8f ? 1000.f : A[j].d + 10}); }
        }
        std::sort(hit.begin(), hit.end()); std::unordered_map<int, float> dd; for (auto &h : hit) dd.insert(h);
        for (int i : pk) { const auto it = dd.find(A[i].comp); if (it != dd.end()) A[i].d = it->second; }
        for (auto &h : dd) comp_depth[h.first] = 1000, more = true;
    }
}

// ---------------------------------------------------------------- daylight at a point
static const float POWER = .42f, BLEND = 60;   // shown brightness = daylight ^ POWER; 1 at the edge of open air, the real value BLEND metres inside
struct Rng { std::uint32_t s; float f() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) / 16777216.f; } };
static V3 sphere(int i, int n, float r) { const float y = 1 - 2 * (i + .5f) / n, a = 2.3999632f * i + r, s = std::sqrt(std::max(0.f, 1 - y * y)); return {std::cos(a) * s, y, std::sin(a) * s}; }
static float path(V3 p, V3 r, Rng &g) {   // rock reflects 35 %, water 12 %
    float w = 1;
    for (int b = 0; b < 7; ++b) {
        const Hit h = trace(p, r, 6000); const float tw = r.y < 0 && p.y > 0 ? -p.y / r.y : 1e30f; V3 n;
        if (h.i < 0 && tw > 1e29f) return r.y > 0 ? w : w * .12f;
        if (h.i < 0 || tw < h.t) p = p + r * tw, p.y = .05f, n = {0, 1, 0}, w *= .12f;
        else { const Tri &t = T[h.i]; if (dot(t.g, r) > 0) return 0; p = p + r * h.t + t.g * .05f, n = t.g, w *= .35f; }
        const float q = std::min(1.f, w * 4); if (g.f() > q) return 0;
        w /= q; const float a = 6.28318f * g.f(), z = 1 - 2 * g.f(), s = std::sqrt(std::max(0.f, 1 - z * z)); r = nrm(n + V3{std::cos(a) * s, std::sin(a) * s, z} * .999f);
    }
    return 0;
}
static float trace_day(V3 p, int N, std::uint32_t seed) { Rng g{seed * 2654435761u | 1}; float s = 0; const float ro = g.f() * 6.28f; for (int i = 0; i < N; ++i) s += path(p, sphere(i, N, ro), g); return s / N / .58f; }
static float shown(float v) { return std::pow(clampf(v, 0, 1), POWER); }
static int air_at(V3 p) {   // the roofed air a point is in
    const int x = (int)std::floor((p.x + 80000) / CS), z = (int)std::floor((p.z + 140000) / CS); int best = -1; float bd = 1e9f;
    static const int dx[] = {0, 1, -1, 0, 0, 1, 1, -1, -1}, dz[] = {0, 0, 0, 1, -1, 1, -1, 1, -1};
    for (int r = 0; r < 9 && best < 0; ++r) { const auto it = AM.find(ck(x + dx[r], z + dz[r])); if (it == AM.end()) continue; for (int k = 0; k < it->second.second; ++k) { const int j = it->second.first + k; if (sky(A[j])) continue; const float o = std::max(std::max(A[j].f - p.y, p.y - A[j].c), 0.f); if (o < 8 && o < bd) bd = o, best = j; } }
    return best;
}
static float depth_at(V3 p, int c0) {
    float fx = (p.x + 80000) / CS - .5f, fz = (p.z + 140000) / CS - .5f; const int x = (int)std::floor(fx), z = (int)std::floor(fz); fx -= x, fz -= z; float s = 0, w = 0;
    for (int j = 0; j < 4; ++j) { const auto it = AM.find(ck(x + (j & 1), z + (j >> 1))); if (it == AM.end()) continue; for (int k = 0; k < it->second.second; ++k) { const Air &v = A[it->second.first + k]; if (p.y > v.f - 4 && p.y < v.c + 4) { const float q = ((j & 1) ? fx : 1 - fx) * ((j >> 1) ? fz : 1 - fz) + 1e-4f; s += q * (sky(v) ? 0 : std::min(v.d, 9999.f)); w += q; break; } } }
    return std::max(0.f, (w > 0 ? s / w : A[c0].d) - 5);
}
enum { OPEN = 0, CAVE = 1, ROCK = 2 };
static int where(V3 p, float &d) {   // OPEN: sky above, or a shallow roof that is left alone
    d = 0; const Hit h = trace(p, UP); if (h.i < 0) { V3 q = p; if (!seam(q)) return OPEN; } else if (T[h.i].g.y > 0) return ROCK;
    const int c = air_at(p); if (c < 0) return ROCK; if (!cave(c)) return OPEN;
    d = depth_at(p, c); return CAVE;
}
static bool buried(V3 p) {   // in solid rock, where nobody can look: many rays meet a face from behind
    if (p.y < .5f) p.y = .5f;
    int n = 0; for (int i = 0; i < 32; ++i) { const V3 r = sphere(i, 32, 1); const Hit h = trace(p, r); if (h.i >= 0 && dot(T[h.i].g, r) > 0) ++n; }
    return n >= 8;
}
// "open" by position but black by measurement (a crevice, a scrap of air behind a ceiling, the tip of a buried face): not open land, its real light counts
static const float DARK_DAY = .08f;
static bool open_dark(V3 p) { if (p.y < .5f) p.y = .5f; const std::uint32_t s = (std::uint32_t)std::lround(p.x * 8) * 73856093u ^ (std::uint32_t)std::lround(p.y * 8) * 19349663u ^ (std::uint32_t)std::lround(p.z * 8) * 83492791u; return trace_day(p, 32, s) < DARK_DAY && trace_day(p, 128, s + 1) < DARK_DAY; }
// how much of the measured light counts (0 = shown as open air): grows over BLEND metres from open air, but at once where hardly any daylight arrives, whatever the distance says (a wrong link through rock)
static float inside(float d, float day) { return std::max(smooth(0, BLEND, d), 1 - smooth(.01f, .03f, day)); }
static float light_at(V3 p, int N, std::uint32_t seed, int *k = nullptr) {   // what a surface there should be multiplied by, before the minimum light: 1 = as today
    if (p.y < .5f) p.y = .5f;
    float d; const int c = where(p, d); if (k) *k = c; if (c != CAVE) { if (c == OPEN && open_dark(p)) return shown(trace_day(p, N, seed)); return 1; }
    const float v = trace_day(p, N, seed); return 1 + (shown(v) - 1) * inside(d, v);
}

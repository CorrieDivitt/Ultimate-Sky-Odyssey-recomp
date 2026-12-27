// B241 SKYO_VR_PLANE_PAINT: 4x enlargement of the game's plane paint, by our own calculation (no outside pictures, no models). Own code. Plain C++17, no dependencies: phase 2 calls paint_up() on a worker thread.
// Steps: Catmull-Rom; back-projection (the 4x4 means come back to the original's texels); smoothing ALONG edges (takes the stair steps out); steepening ACROSS edges (no overshoot possible); very fine grain.
// strength 0 = plain Catmull-Rom, 1 = full. Both axes wrap (the plane's UVs run past 1).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

namespace skyo::paint {

struct C3 { float r, g, b; };
inline C3 operator+(C3 a, C3 b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
inline C3 operator-(C3 a, C3 b) { return {a.r - b.r, a.g - b.g, a.b - b.b}; }
inline C3 operator*(C3 a, float s) { return {a.r * s, a.g * s, a.b * s}; }
inline float dot(C3 a, C3 b) { return a.r * b.r + a.g * b.g + a.b * b.b; }
inline float lum(C3 a) { return 0.3f * a.r + 0.59f * a.g + 0.11f * a.b; }
inline float sstep(float a, float b, float x) { const float t = std::min(1.0f, std::max(0.0f, (x - a) / (b - a))); return t * t * (3 - 2 * t); }

template <class F> void rows(int h, int threads, F f) {
    std::vector<std::thread> t;
    for (int k = 0; k < threads; ++k) t.emplace_back([=] { for (int y = h * k / threads; y < h * (k + 1) / threads; ++y) f(y); });
    for (auto &x : t) x.join();
}
template <class T> struct Img {
    int w = 0, h = 0; std::vector<T> p;
    Img() = default; Img(int w_, int h_) : w(w_), h(h_), p(static_cast<std::size_t>(w_) * h_) {}
    T &at(int x, int y) { return p[static_cast<std::size_t>((y % h + h) % h) * w + (x % w + w) % w]; }
    const T &at(int x, int y) const { return const_cast<Img *>(this)->at(x, y); }
    T bil(float x, float y) const {   // pixel centres at whole numbers
        const int ix = static_cast<int>(std::floor(x)), iy = static_cast<int>(std::floor(y)); const float fx = x - ix, fy = y - iy;
        return (at(ix, iy) * (1 - fx) + at(ix + 1, iy) * fx) * (1 - fy) + (at(ix, iy + 1) * (1 - fx) + at(ix + 1, iy + 1) * fx) * fy;
    }
};
inline Img<C3> cubic4(const Img<C3> &s, int threads) {
    float w[4][4];
    for (int k = 0; k < 4; ++k) {
        const float t = (k + 0.5f) / 4 - 0.5f, f = t < 0 ? t + 1 : t;
        w[k][0] = ((-0.5f * f + 1) * f - 0.5f) * f, w[k][1] = (1.5f * f - 2.5f) * f * f + 1, w[k][2] = ((-1.5f * f + 2) * f + 0.5f) * f, w[k][3] = (0.5f * f - 0.5f) * f * f;
    }
    Img<C3> tmp(s.w * 4, s.h), out(s.w * 4, s.h * 4);
    rows(s.h, threads, [&](int y) { for (int x = 0; x < tmp.w; ++x) { const int k = x % 4, b = x / 4 - (k < 2 ? 1 : 0); C3 a{}; for (int i = 0; i < 4; ++i) a = a + s.at(b - 1 + i, y) * w[k][i]; tmp.at(x, y) = a; } });
    rows(out.h, threads, [&](int y) { const int k = y % 4, b = y / 4 - (k < 2 ? 1 : 0); for (int x = 0; x < out.w; ++x) { C3 a{}; for (int i = 0; i < 4; ++i) a = a + tmp.at(x, b - 1 + i) * w[k][i]; out.at(x, y) = a; } });
    return out;
}
inline void blur(Img<C3> &a, float sigma, int threads) {
    const int r = static_cast<int>(2.5f * sigma) + 1; std::vector<float> g(2 * r + 1); float sum = 0;
    for (int i = -r; i <= r; ++i) sum += g[i + r] = std::exp(-0.5f * i * i / (sigma * sigma));
    for (float &v : g) v /= sum;
    Img<C3> t(a.w, a.h);
    rows(a.h, threads, [&](int y) { for (int x = 0; x < a.w; ++x) { C3 s{}; for (int i = -r; i <= r; ++i) s = s + a.at(x + i, y) * g[i + r]; t.at(x, y) = s; } });
    rows(a.h, threads, [&](int y) { for (int x = 0; x < a.w; ++x) { C3 s{}; for (int i = -r; i <= r; ++i) s = s + t.at(x, y + i) * g[i + r]; a.at(x, y) = s; } });
}
inline float noise(int x, int y, int cell, int w, int h) {   // value noise that tiles over w x h; -1..1
    auto hash = [](std::uint32_t a, std::uint32_t b) { std::uint32_t v = a * 374761393u + b * 668265263u; v = (v ^ (v >> 13)) * 1274126177u; return ((v ^ (v >> 16)) & 0xFFFF) / 32767.5f - 1.0f; };
    const int nx = w / cell, ny = h / cell, ix = x / cell, iy = y / cell;
    float fx = static_cast<float>(x % cell) / cell, fy = static_cast<float>(y % cell) / cell;
    fx = fx * fx * (3 - 2 * fx), fy = fy * fy * (3 - 2 * fy);
    auto v = [&](int i, int j) { return hash((i % nx) + cell * 977u, j % ny); };
    return (v(ix, iy) * (1 - fx) + v(ix + 1, iy) * fx) * (1 - fy) + (v(ix, iy + 1) * (1 - fx) + v(ix + 1, iy + 1) * fx) * fy;
}
// rgba in: w x h, as the renderer holds it; out: 4w x 4h, same layout; alpha is enlarged plainly
inline std::vector<std::uint32_t> paint_up(const std::uint32_t *rgba, int w, int h, float strength, int threads = 4) {
    Img<C3> src(w, h), al(w, h);
    for (int i = 0; i < w * h; ++i) src.p[i] = {float(rgba[i] & 255), float((rgba[i] >> 8) & 255), float((rgba[i] >> 16) & 255)}, al.p[i] = {float(rgba[i] >> 24), 0, 0};
    Img<C3> base = cubic4(src, threads), a = base;
    const int W = a.w, H = a.h;
    for (int it = 0; it < 2; ++it) {   // back-projection
        Img<C3> d(w, h);
        rows(h, threads, [&](int y) { for (int x = 0; x < w; ++x) { C3 s{}; for (int j = 0; j < 4; ++j) for (int i = 0; i < 4; ++i) s = s + a.at(4 * x + i, 4 * y + j); d.at(x, y) = src.at(x, y) - s * (1.0f / 16); } });
        const Img<C3> u = cubic4(d, threads);
        rows(H, threads, [&](int y) { for (int x = 0; x < W; ++x) a.at(x, y) = a.at(x, y) + u.at(x, y) * 0.75f; });
    }
    rows(H, threads, [&](int y) {   // no ringing: every new texel stays within the colours of the original texels around it
        for (int x = 0; x < W; ++x) {
            const float sx = (x + 0.5f) / 4 - 0.5f, sy = (y + 0.5f) / 4 - 0.5f; const int ix = static_cast<int>(std::floor(sx)), iy = static_cast<int>(std::floor(sy));
            C3 lo = src.at(ix, iy), hi = lo;
            for (int j = 0; j < 2; ++j) for (int i = 0; i < 2; ++i) { const C3 q = src.at(ix + i, iy + j); lo = {std::min(lo.r, q.r), std::min(lo.g, q.g), std::min(lo.b, q.b)}, hi = {std::max(hi.r, q.r), std::max(hi.g, q.g), std::max(hi.b, q.b)}; }
            for (Img<C3> *m : {&a, &base}) { C3 &v = m->at(x, y); v = {std::min(hi.r, std::max(lo.r, v.r)), std::min(hi.g, std::max(lo.g, v.g)), std::min(hi.b, std::max(lo.b, v.b))}; }
        }
    });
    // edge direction: smoothed structure tensor of the colour gradients
    Img<C3> ten(W, H);
    rows(H, threads, [&](int y) { for (int x = 0; x < W; ++x) { const C3 gx = (a.at(x + 2, y) - a.at(x - 2, y)) * 0.25f, gy = (a.at(x, y + 2) - a.at(x, y - 2)) * 0.25f; ten.at(x, y) = {dot(gx, gx), dot(gx, gy), dot(gy, gy)}; } });
    blur(ten, 4.5f, threads);
    Img<C3> nrm(W, H);   // r, g = unit vector across the edge, b = how sure (0..1)
    rows(H, threads, [&](int y) {
        for (int x = 0; x < W; ++x) {
            const C3 t = ten.at(x, y); const float d = std::sqrt((t.r - t.b) * (t.r - t.b) + 4 * t.g * t.g), l1 = 0.5f * (t.r + t.b + d), th = 0.5f * std::atan2(2 * t.g, t.r - t.b);
            const float coh = d / (t.r + t.b + 1e-4f);
            nrm.at(x, y) = {std::cos(th), std::sin(th), sstep(0.3f, 0.7f, coh) * sstep(20.0f, 120.0f, l1)};
        }
    });
    Img<C3> thin(w, h);   // tiny lettering, dots, hair lines (a texel brighter or darker than BOTH its neighbours): not smoothed along, or letters run into bars
    rows(h, threads, [&](int y) {
        for (int x = 0; x < w; ++x) {
            const float c = lum(src.at(x, y));
            auto peak = [&](float p, float q) { return std::max(std::min(c - p, c - q), std::min(p - c, q - c)); };
            const float k = std::max(peak(lum(src.at(x - 1, y)), lum(src.at(x + 1, y))), peak(lum(src.at(x, y - 1)), lum(src.at(x, y + 1))));
            thin.at(x, y) = {sstep(14.0f, 40.0f, k), 0, 0};
        }
    });
    rows(H, threads, [&](int y) { for (int x = 0; x < W; ++x) { const int sx = x / 4, sy = y / 4; float m = 0; for (int j = -1; j <= 1; ++j) for (int i = -1; i <= 1; ++i) m = std::max(m, thin.at(sx + i, sy + j).r); nrm.at(x, y).b *= 1 - m; } });
    Img<C3> b = a;
    for (int it = 0; it < 2; ++it) {   // along the edge
        const Img<C3> in = b;
        rows(H, threads, [&](int y) {
            for (int x = 0; x < W; ++x) {
                const C3 n = nrm.at(x, y); if (n.b <= 0.01f) continue;
                const C3 c = in.at(x, y); C3 s = c; float ws = 1;
                for (int k = -5; k <= 5; ++k) {
                    if (!k) continue;
                    const C3 q = in.bil(x - n.g * k * 1.5f, y + n.r * k * 1.5f), e = q - c;
                    const float wq = std::exp(-k * k / 18.0f) * std::exp(-dot(e, e) / (2 * 80.0f * 80.0f));
                    s = s + q * wq, ws += wq;
                }
                b.at(x, y) = c + (s * (1 / ws) - c) * n.b;
            }
        });
    }
    Img<C3> c = b;
    rows(H, threads, [&](int y) {   // across the edge: steepen between the two sides, never beyond them
        for (int x = 0; x < W; ++x) {
            const C3 n = nrm.at(x, y); const C3 p = b.at(x, y);
            const C3 lo = b.bil(x - n.r * 3.5f, y - n.g * 3.5f), hi = b.bil(x + n.r * 3.5f, y + n.g * 3.5f), ax = hi - lo;
            const float len2 = dot(ax, ax); if (len2 < 1) continue;
            const float t = dot(p - lo, ax) / len2; if (t <= 0 || t >= 1) continue;
            const float g = sstep(22.0f, 90.0f, std::sqrt(len2));
            const float t2 = t + g * (sstep(0.2f, 0.8f, t) - t);
            c.at(x, y) = p + ax * (t2 - t);
        }
    });
    std::vector<std::uint32_t> out(static_cast<std::size_t>(W) * H);
    rows(H, threads, [&](int y) {
        for (int x = 0; x < W; ++x) {
            C3 v = base.at(x, y) + (c.at(x, y) - base.at(x, y)) * strength;
            const float L = lum(v), g = noise(x, y, 2, W, H) * 0.45f + noise(x, y, 8, W, H) * 0.35f + noise(x, y, 32, W, H) * 0.4f;
            v = v * (1.0f + g * 0.036f * strength * sstep(6.0f, 40.0f, L));
            auto u8 = [](float f) { return static_cast<std::uint32_t>(std::min(255.0f, std::max(0.0f, f + 0.5f))); };
            const float aa = al.bil((x + 0.5f) / 4 - 0.5f, (y + 0.5f) / 4 - 0.5f).r;
            out[static_cast<std::size_t>(y) * W + x] = u8(v.r) | u8(v.g) << 8 | u8(v.b) << 16 | u8(aa) << 24;
        }
    });
    return out;
}
}   // namespace skyo::paint

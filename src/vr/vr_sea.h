// New sea, CPU side (docs\NEW_SEA.md; SKYO_VR_SEA=1): the wave slope-moment textures (a small spectrum, one inverse FFT per layer and axis), their mip chains,
// and the rasteriser for the sea bed depth map. Own code, no game data in it: the waves are random, the bed map is made at start-up from the far land file the owner built from the disc.
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <random>
#include <thread>
#include <vector>

namespace skyovr {
namespace sea {

constexpr int kLayers = 4;
constexpr int kN = 512;   // texels per side of a wave layer (tileable)

struct LayerDef {
    float tile;       // metres per texture repeat
    int nlo, nhi;     // modes per tile that the layer holds (wavelengths tile/nhi .. tile/nlo)
    float rot_deg;    // rotation of the layer in the world (the layers run in different directions)
    float speed;      // scroll speed, m/s, along the layer's x axis (a calm deep-water ripple speed per scale)
    float amp;        // rms slope per axis at wave strength 1 (calm)
};
// The tile lengths are not multiples of each other and the layers are turned against each other, so the repeats do not line up; a slow gust noise in the shader varies the strength as well.
static const LayerDef kDef[kLayers] = {
    {640.0f, 2, 40, 0.0f, 6.0f, 0.025f},    // swell, 16 .. 320 m
    {140.0f, 3, 80, 23.0f, 3.2f, 0.040f},   // 1.8 .. 47 m
    {30.0f, 3, 110, -37.0f, 1.6f, 0.045f},  // 0.27 .. 10 m
    {6.5f, 3, 110, 61.0f, 0.7f, 0.035f},    // 6 cm .. 2 m, near the eye only (the mips take it out far away)
};

inline std::uint16_t f2h(float f) {
    std::uint32_t x;
    std::memcpy(&x, &f, 4);
    const std::uint32_t sign = (x >> 16) & 0x8000u;
    int e = static_cast<int>((x >> 23) & 0xFF) - 127 + 15;
    std::uint32_t m = x & 0x7FFFFFu;
    if (e <= 0) {
        if (e < -10) return static_cast<std::uint16_t>(sign);
        m |= 0x800000u;
        const int sh = 14 - e;
        return static_cast<std::uint16_t>(sign | ((m + (1u << (sh - 1))) >> sh));
    }
    if (e >= 31) return static_cast<std::uint16_t>(sign | 0x7BFFu);
    std::uint32_t h = sign | (static_cast<std::uint32_t>(e) << 10) | (m >> 13);
    if (m & 0x1000u) ++h;   // round to nearest
    return static_cast<std::uint16_t>(h);
}

inline void fft1(std::complex<float> *a, int n) {   // in place, radix 2, inverse sign (+), no scaling
    for (int i = 1, j = 0; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (int len = 2; len <= n; len <<= 1) {
        const float ang = 6.28318530718f / static_cast<float>(len);
        const std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (int i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (int k = 0; k < len / 2; ++k) {
                const std::complex<float> u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v, a[i + k + len / 2] = u - v;
                w *= wl;
            }
        }
    }
}
inline void fft2(std::vector<std::complex<float>> &g, int n) {
    for (int y = 0; y < n; ++y) fft1(&g[static_cast<std::size_t>(y) * n], n);
    std::vector<std::complex<float>> col(n);
    for (int x = 0; x < n; ++x) {
        for (int y = 0; y < n; ++y) col[y] = g[static_cast<std::size_t>(y) * n + x];
        fft1(col.data(), n);
        for (int y = 0; y < n; ++y) g[static_cast<std::size_t>(y) * n + x] = col[y];
    }
}

// All layers: RGBA16F (mean sx, mean sz, mean sx^2, mean sz^2) with a full mip chain. out[layer][level] = 4 * w * w half floats.
struct WaveTex {
    int n = kN, levels = 0;
    std::vector<std::vector<std::uint16_t>> data[kLayers];
    std::size_t bytes() const { std::size_t b = 0; for (int l = 0; l < kLayers; ++l) for (const auto &v : data[l]) b += v.size() * 2; return b; }
};

inline void generate_waves(WaveTex &out, int n = kN, unsigned seed = 20261215u) {
    out.n = n;
    int lv = 1;
    for (int s = n; s > 1; s >>= 1) ++lv;
    out.levels = lv;
    for (int L = 0; L < kLayers; ++L) {
        const LayerDef &d = kDef[L];
        std::mt19937 rng(seed + 7919u * static_cast<unsigned>(L));
        std::normal_distribution<float> gauss(0.0f, 1.0f);
        std::vector<std::complex<float>> cx(static_cast<std::size_t>(n) * n), cz(static_cast<std::size_t>(n) * n);
        for (int iz = 0; iz < n; ++iz)
            for (int ix = 0; ix < n; ++ix) {
                const int nx = ix < n / 2 ? ix : ix - n, nz = iz < n / 2 ? iz : iz - n;
                const float mag = std::sqrt(static_cast<float>(nx * nx + nz * nz));
                const std::size_t i = static_cast<std::size_t>(iz) * n + ix;
                const std::complex<float> xi(gauss(rng), gauss(rng));   // drawn for every mode, so that a change of the band does not shuffle the rest
                if (mag < static_cast<float>(d.nlo) || mag > static_cast<float>(d.nhi)) continue;
                const float th = std::atan2(static_cast<float>(nz), static_cast<float>(nx)), c = std::cos(th);
                const float dirw = 0.12f + c * c;   // wind along the layer's x axis, with a broad spread
                const float hi = mag > 0.8f * static_cast<float>(d.nhi) ? (static_cast<float>(d.nhi) - mag) / (0.2f * static_cast<float>(d.nhi)) : 1.0f;
                const std::complex<float> s = xi * (std::sqrt(dirw) * hi / mag);   // slope coefficient ~ 1 / k: equal slope energy in every octave
                const std::complex<float> I(0.0f, 1.0f);
                cx[i] = I * (static_cast<float>(nx) / mag) * s, cz[i] = I * (static_cast<float>(nz) / mag) * s;
            }
        fft2(cx, n), fft2(cz, n);
        std::vector<float> sx(cx.size()), sz(cx.size());
        double v = 0.0;
        for (std::size_t i = 0; i < cx.size(); ++i) sx[i] = cx[i].real(), sz[i] = cz[i].real(), v += double(sx[i]) * sx[i] + double(sz[i]) * sz[i];
        const float k = static_cast<float>(std::sqrt(2.0 / std::max(1e-20, v / static_cast<double>(cx.size()))));   // rms slope 1 per axis
        std::vector<float> cur(cx.size() * 4);
        for (std::size_t i = 0; i < cx.size(); ++i) cur[i * 4] = sx[i] * k, cur[i * 4 + 1] = sz[i] * k, cur[i * 4 + 2] = cur[i * 4] * cur[i * 4], cur[i * 4 + 3] = cur[i * 4 + 1] * cur[i * 4 + 1];
        out.data[L].clear();
        int w = n;
        for (int m = 0; m < lv; ++m) {
            std::vector<std::uint16_t> h(cur.size());
            for (std::size_t i = 0; i < cur.size(); ++i) h[i] = f2h(cur[i]);
            out.data[L].push_back(std::move(h));
            if (w == 1) break;
            const int w2 = w / 2;
            std::vector<float> nx2(static_cast<std::size_t>(w2) * w2 * 4);
            for (int y = 0; y < w2; ++y)
                for (int x = 0; x < w2; ++x)
                    for (int c = 0; c < 4; ++c) {
                        const std::size_t a = (static_cast<std::size_t>(2 * y) * w + 2 * x) * 4 + c, b = a + 4, c2 = a + static_cast<std::size_t>(w) * 4, d2 = c2 + 4;
                        nx2[(static_cast<std::size_t>(y) * w2 + x) * 4 + c] = 0.25f * (cur[a] + cur[b] + cur[c2] + cur[d2]);
                    }
            cur.swap(nx2);
            w = w2;
        }
    }
}

// Sea bed map: R8, 255 = deep / nothing there, 0 = land (at or above the sea), otherwise 1 + 254 * sqrt(depth / 500 m). Triangles in world metres (y down, the sea at y = sea_y).
struct BedMap {
    int w = 0, h = 0;
    float x0 = 0, z0 = 0, cell = 40.0f;
    std::vector<std::uint8_t> px;
    void init(float x0_, float z0_, float xw, float zw, float cell_) {
        x0 = x0_, z0 = z0_, cell = cell_;
        w = static_cast<int>(std::ceil(xw / cell)), h = static_cast<int>(std::ceil(zw / cell));
        px.assign(static_cast<std::size_t>(w) * h, 255);
    }
    // B190 (SKYO_VR_SEA_ROOF): per cell the lowest surface above the sea (y down: the largest y <= sea_y), whether it faces up (ground; a surface that faces down is a roof), and the highest ground below the sea. Empty = not tracked.
    std::vector<float> low_y;
    std::vector<std::uint8_t> low_up, bed_under;
    void track_roofs() {
        low_y.assign(px.size(), -1e30f), low_up.assign(px.size(), 0), bed_under.assign(px.size(), 255);
    }
    // A roof (cave, arch, overhang) is not land: the cell gets the ground below the sea (255 if none). Then, so that no foam follows the 40 m steps of a cave wall, the value spreads two cells into land that stands
    // higher than wall_h over the sea (not beaches), only from roof cells with at least two roof neighbours. Returns the number of roof cells, `spread` the number of wall cells.
    std::size_t apply_roofs(float sea_y, float wall_h, std::size_t &spread) {
        spread = 0;
        std::vector<std::uint8_t> roof(px.size(), 0);
        std::size_t n = 0;
        for (std::size_t k = 0; k < px.size(); ++k)
            if (px[k] == 0 && low_y[k] > -1e29f && !low_up[k]) roof[k] = 1, px[k] = bed_under[k], ++n;
        auto around = [&](std::size_t k, auto &&f) {
            const int i = static_cast<int>(k % w), j = static_cast<int>(k / w);
            for (int dj = -1; dj <= 1; ++dj)
                for (int di = -1; di <= 1; ++di)
                    if ((di || dj) && i + di >= 0 && i + di < w && j + dj >= 0 && j + dj < h) f(static_cast<std::size_t>(j + dj) * w + (i + di));
        };
        std::vector<std::size_t> src, next;
        for (std::size_t k = 0; k < px.size(); ++k) {
            if (!roof[k]) continue;
            int c = 0;
            around(k, [&](std::size_t q) { c += roof[q]; });
            if (c >= 2) src.push_back(k);
        }
        std::vector<std::uint8_t> val(px.size(), 0);   // a roof value is never 0
        for (int pass = 0; pass < 2; ++pass) {
            next.clear();
            for (std::size_t k : src)
                around(k, [&](std::size_t q) {
                    if (px[q] != 0 || roof[q] || !(sea_y - low_y[q] > wall_h) || low_y[q] <= -1e29f) return;
                    if (!val[q]) next.push_back(q);
                    val[q] = std::max(val[q], px[k]);
                });
            for (std::size_t q : next) px[q] = val[q];
            spread += next.size();
            src.swap(next);
        }
        std::vector<float>().swap(low_y), std::vector<std::uint8_t>().swap(low_up), std::vector<std::uint8_t>().swap(bed_under);
        return n;
    }
    static std::uint8_t encode(float depth) {
        if (depth <= 0.0f) return 0;
        return static_cast<std::uint8_t>(1 + std::min(254.0f, std::floor(254.0f * std::sqrt(std::min(depth, 500.0f) / 500.0f) + 0.5f)));
    }
    void tri(const float a[3], const float b[3], const float c[3], float sea_y) {
        const float s = 1.0f / cell;
        const float X[3] = {(a[0] - x0) * s, (b[0] - x0) * s, (c[0] - x0) * s}, Z[3] = {(a[2] - z0) * s, (b[2] - z0) * s, (c[2] - z0) * s};
        const int ix0 = std::max(0, static_cast<int>(std::floor(std::min({X[0], X[1], X[2]}) - 0.5f))), ix1 = std::min(w - 1, static_cast<int>(std::ceil(std::max({X[0], X[1], X[2]}) - 0.5f)));
        const int iz0 = std::max(0, static_cast<int>(std::floor(std::min({Z[0], Z[1], Z[2]}) - 0.5f))), iz1 = std::min(h - 1, static_cast<int>(std::ceil(std::max({Z[0], Z[1], Z[2]}) - 0.5f)));
        const float ar = (X[1] - X[0]) * (Z[2] - Z[0]) - (X[2] - X[0]) * (Z[1] - Z[0]);
        if (std::fabs(ar) < 1e-4f) return;   // vertical skirt triangles and slivers (a real triangle is 0.05 cells^2 or more)
        const float inv = 1.0f / ar;
        for (int j = iz0; j <= iz1; ++j)
            for (int i = ix0; i <= ix1; ++i) {
                const float px_ = static_cast<float>(i) + 0.5f, pz = static_cast<float>(j) + 0.5f;
                const float w1 = ((px_ - X[0]) * (Z[2] - Z[0]) - (X[2] - X[0]) * (pz - Z[0])) * inv, w2 = ((X[1] - X[0]) * (pz - Z[0]) - (px_ - X[0]) * (Z[1] - Z[0])) * inv, w0 = 1.0f - w1 - w2;
                const float e = -1e-4f;
                if (w0 < e || w1 < e || w2 < e) continue;
                const float y = w0 * a[1] + w1 * b[1] + w2 * c[1];
                const std::uint8_t v = encode(y - sea_y);
                std::uint8_t &dst = px[static_cast<std::size_t>(j) * w + i];
                if (v < dst) dst = v;   // the highest ground wins (a heightfield: overlaps are only edges)
                if (low_y.empty()) continue;
                const std::size_t k = static_cast<std::size_t>(j) * w + i;
                if (v) { bed_under[k] = std::min(bed_under[k], v); continue; }
                if (y > low_y[k] + 0.01f) low_y[k] = y, low_up[k] = ar > 0.0f;   // ar > 0: the triangle faces up (the disc's winding, checked on the whole map: the highest surface of every cell has ar > 0)
                else if (y >= low_y[k] - 0.01f) low_y[k] = std::max(low_y[k], y), low_up[k] |= ar > 0.0f;
            }
    }
};

// B225 (SKYO_VR_SEA_LAKE, docs\LAKE_EDGES.md "Wider lake edge"): the distance from every point of an enclosed water to the nearest real bank, for the lake tint. Colour only.
// The bank is the land's own waterline, sampled from the far land triangles every 5 m (not from the 40 m cells), with an exact distance transform; stored every 10 m in one atlas tile per 4 km square that has such water.
// Atlas (R8): the first nz rows are the square index (two texels per square, low and high byte of tile + 1; 0 = none), the tiles follow, `cols` per row. A texel = distance / kLakeRange * 255; a tile has one texel of gutter.
constexpr int kLakeTile = 402;          // texels per tile side: 400 of 10 m and the gutter
constexpr float kLakeRange = 102.0f;    // metres; far away / no tint = 255
struct LakeField {
    int nx = 0, nz = 0, cols = 8, aw = 0, ah = 0, tiles = 0;
    std::vector<std::uint8_t> atlas;
    std::size_t comps = 0, enclosed = 0, enclosed_cells = 0, biggest = 0;   // water areas of the map: all, the enclosed ones, their cells, the biggest enclosed one

    static void dist_line(const float *f, float *d, int n, int *v, float *z) {   // squared distance transform in one line (Felzenszwalb and Huttenlocher)
        int k = 0;
        v[0] = 0, z[0] = -1e30f, z[1] = 1e30f;
        for (int q = 1; q < n; ++q) {
            float s;
            for (;;) {
                const int p = v[k];
                s = ((f[q] + static_cast<float>(q) * q) - (f[p] + static_cast<float>(p) * p)) / (2.0f * (q - p));
                if (s > z[k]) break;
                --k;
            }
            ++k, v[k] = q, z[k] = s, z[k + 1] = 1e30f;
        }
        k = 0;
        for (int q = 0; q < n; ++q) {
            while (z[k + 1] < static_cast<float>(q)) ++k;
            const float dq = static_cast<float>(q - v[k]);
            d[q] = dq * dq + f[v[k]];
        }
    }

    // pre / post: the bed map's codes before and after the roof rule (w x h cells of `cell` m, 0 = land). load(cx, cz, out) appends the triangles ABOVE the sea of 4 km square (cx, cz), 9 floats each
    // (x, y, z relative to the map's corner, y down, sea plane 0); it is called only for the squares needed, one after the other. limit: a water area of more cells than this is open water.
    template <class Load> void build(const std::vector<std::uint8_t> &pre, const std::vector<std::uint8_t> &post, int w, int h, float cell, Load &&load, int squares_x, int squares_z, std::size_t limit) {
        nx = squares_x, nz = squares_z;
        // 1. the water areas, 8-connected, on the map before the roof rule (a cave is land there, so it does not join anything)
        std::vector<std::uint8_t> kind(pre.size(), 0);   // 0 land, 1 enclosed water, 2 open water
        {
            std::vector<std::uint32_t> stack, area;
            for (std::size_t s = 0; s < pre.size(); ++s) {
                if (!pre[s] || kind[s]) continue;
                stack.assign(1, static_cast<std::uint32_t>(s)), area.clear(), kind[s] = 2;
                while (!stack.empty()) {
                    const std::uint32_t k = stack.back();
                    stack.pop_back(), area.push_back(k);
                    const int i = static_cast<int>(k % w), j = static_cast<int>(k / w);
                    for (int dj = -1; dj <= 1; ++dj)
                        for (int di = -1; di <= 1; ++di) {
                            if (i + di < 0 || i + di >= w || j + dj < 0 || j + dj >= h) continue;
                            const std::size_t q = static_cast<std::size_t>(j + dj) * w + (i + di);
                            if (pre[q] && !kind[q]) kind[q] = 2, stack.push_back(static_cast<std::uint32_t>(q));
                        }
                }
                ++comps;
                if (area.size() <= limit) {
                    for (std::uint32_t k : area) kind[k] = 1;
                    ++enclosed, enclosed_cells += area.size(), biggest = std::max(biggest, area.size());
                }
            }
        }
        const bool roofs = post.size() == pre.size();
        auto changed = [&](int i, int j) { if (!roofs || i < 0 || i >= w || j < 0 || j >= h) return false; const std::size_t k = static_cast<std::size_t>(j) * w + i; return pre[k] == 0 && post[k] != 0; };
        constexpr int kM = 24;                  // margin of the fine grid (5 m samples): 120 m, more than kLakeRange
        constexpr int kF = 800 + 2 * kM;
        // 2. the squares with enclosed water in or near them
        std::vector<int> want;
        for (int cz = 0; cz < nz; ++cz)
            for (int cx = 0; cx < nx; ++cx) {
                const int i0 = std::max(0, static_cast<int>(std::floor((cx * 4000.0f - 100.0f) / cell))), i1 = std::min(w - 1, static_cast<int>((cx * 4000.0f + 4100.0f) / cell));
                const int j0 = std::max(0, static_cast<int>(std::floor((cz * 4000.0f - 100.0f) / cell))), j1 = std::min(h - 1, static_cast<int>((cz * 4000.0f + 4100.0f) / cell));
                bool any = false;
                for (int j = j0; j <= j1 && !any; ++j)
                    for (int i = i0; i <= i1 && !any; ++i) any = kind[static_cast<std::size_t>(j) * w + i] == 1;
                if (any) want.push_back(cz * nx + cx);
            }
        std::vector<std::vector<float>> land(static_cast<std::size_t>(nx) * nz);
        {
            std::vector<std::uint8_t> got(land.size(), 0);
            for (int s : want)
                for (int bz = std::max(0, s / nx - 1); bz <= std::min(nz - 1, s / nx + 1); ++bz)
                    for (int bx = std::max(0, s % nx - 1); bx <= std::min(nx - 1, s % nx + 1); ++bx)
                        if (const std::size_t q = static_cast<std::size_t>(bz) * nx + bx; !got[q]) got[q] = 1, load(bx, bz, land[q]);
        }
        std::vector<std::vector<std::uint8_t>> tile(want.size());
        std::atomic<std::size_t> next{0};
        auto work = [&]() {
            std::vector<float> d2(static_cast<std::size_t>(kF) * kF), line(kF), out(kF), z(kF + 1);
            std::vector<int> v(kF);
            for (;;) {
                const std::size_t t = next.fetch_add(1);
                if (t >= want.size()) break;
                const int cx = want[t] % nx, cz = want[t] / nx;
                const float ox = cx * 4000.0f - kM * 5.0f, oz = cz * 4000.0f - kM * 5.0f;   // corner of the fine grid
                std::fill(d2.begin(), d2.end(), 1e12f);
                // the land samples
                for (int bz = std::max(0, cz - 1); bz <= std::min(nz - 1, cz + 1); ++bz)
                    for (int bx = std::max(0, cx - 1); bx <= std::min(nx - 1, cx + 1); ++bx) {
                        const std::vector<float> &tr = land[static_cast<std::size_t>(bz) * nx + bx];
                        for (std::size_t n = 0; n + 9 <= tr.size(); n += 9) {
                            const float *a = &tr[n];
                            const float X[3] = {(a[0] - ox) / 5.0f, (a[3] - ox) / 5.0f, (a[6] - ox) / 5.0f}, Z[3] = {(a[2] - oz) / 5.0f, (a[5] - oz) / 5.0f, (a[8] - oz) / 5.0f};
                            const int i0 = std::max(0, static_cast<int>(std::floor(std::min({X[0], X[1], X[2]}) - 0.5f))), i1 = std::min(kF - 1, static_cast<int>(std::ceil(std::max({X[0], X[1], X[2]}) - 0.5f)));
                            const int j0 = std::max(0, static_cast<int>(std::floor(std::min({Z[0], Z[1], Z[2]}) - 0.5f))), j1 = std::min(kF - 1, static_cast<int>(std::ceil(std::max({Z[0], Z[1], Z[2]}) - 0.5f)));
                            if (i0 > i1 || j0 > j1) continue;
                            const float ar = (X[1] - X[0]) * (Z[2] - Z[0]) - (X[2] - X[0]) * (Z[1] - Z[0]);
                            if (std::fabs(ar) < 1e-4f) continue;
                            const float inv = 1.0f / ar;
                            for (int j = j0; j <= j1; ++j)
                                for (int i = i0; i <= i1; ++i) {
                                    const float px_ = i + 0.5f, pz = j + 0.5f;
                                    const float w1 = ((px_ - X[0]) * (Z[2] - Z[0]) - (X[2] - X[0]) * (pz - Z[0])) * inv, w2 = ((X[1] - X[0]) * (pz - Z[0]) - (px_ - X[0]) * (Z[1] - Z[0])) * inv, w0 = 1.0f - w1 - w2;
                                    if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
                                    if (w0 * a[1] + w1 * a[4] + w2 * a[7] > 0.0f) continue;   // below the sea (y down)
                                    if (!changed(static_cast<int>(std::floor((ox + px_ * 5.0f) / cell)), static_cast<int>(std::floor((oz + pz * 5.0f) / cell)))) d2[static_cast<std::size_t>(j) * kF + i] = 0.0f;   // roofs and cave walls are no bank
                                }
                        }
                    }
                // exact distances, columns then rows
                for (int i = 0; i < kF; ++i) {
                    for (int j = 0; j < kF; ++j) line[j] = d2[static_cast<std::size_t>(j) * kF + i];
                    dist_line(line.data(), out.data(), kF, v.data(), z.data());
                    for (int j = 0; j < kF; ++j) d2[static_cast<std::size_t>(j) * kF + i] = out[j];
                }
                for (int j = 0; j < kF; ++j) {
                    dist_line(&d2[static_cast<std::size_t>(j) * kF], out.data(), kF, v.data(), z.data());
                    std::copy(out.begin(), out.end(), d2.begin() + static_cast<std::ptrdiff_t>(j) * kF);
                }
                // 3. the 10 m texels: centre of texel i (0 .. 401) = square corner + (i - 0.5) * 10 m = the corner between fine samples 2i + kM - 2 and 2i + kM - 1
                std::vector<std::uint8_t> &o = tile[t];
                o.assign(static_cast<std::size_t>(kLakeTile) * kLakeTile, 255);
                bool used = false;
                for (int tj = 0; tj < kLakeTile; ++tj)
                    for (int ti = 0; ti < kLakeTile; ++ti) {
                        const int fi = 2 * ti + kM - 2, fj = 2 * tj + kM - 2;
                        float d = 0.0f;
                        for (int b = 0; b < 2; ++b)
                            for (int a = 0; a < 2; ++a) d += std::sqrt(d2[static_cast<std::size_t>(fj + b) * kF + fi + a]);
                        d = std::max(0.0f, d * 0.25f * 5.0f - 2.5f);   // the first land sample is half a sample inside the bank
                        if (d >= kLakeRange) continue;
                        const float x = cx * 4000.0f + (ti - 0.5f) * 10.0f, zz = cz * 4000.0f + (tj - 0.5f) * 10.0f;
                        const int ci = static_cast<int>(std::floor(x / cell)), cj = static_cast<int>(std::floor(zz / cell));
                        bool in = false, open = false;
                        float roof = 40.0f;   // metres to the nearest cell the roof rule changed (40 = none near)
                        for (int dj = -1; dj <= 1; ++dj)
                            for (int di = -1; di <= 1; ++di) {
                                const int i = ci + di, j = cj + dj;
                                if (i < 0 || i >= w || j < 0 || j >= h) { open = true; continue; }
                                const std::uint8_t kd = kind[static_cast<std::size_t>(j) * w + i];
                                in = in || kd == 1, open = open || kd == 2;
                                if (changed(i, j)) {
                                    const float ex = std::max({i * cell - x, x - (i + 1) * cell, 0.0f}), ez = std::max({j * cell - zz, zz - (j + 1) * cell, 0.0f});
                                    roof = std::min(roof, std::sqrt(ex * ex + ez * ez));
                                }
                            }
                        if (!in || open) continue;   // only enclosed water: the open sea and its coasts stay as they are
                        d += 3.0f * (40.0f - roof);  // the band dies out towards roofs and into caves
                        if (d >= kLakeRange) continue;
                        o[static_cast<std::size_t>(tj) * kLakeTile + ti] = static_cast<std::uint8_t>(d / kLakeRange * 255.0f + 0.5f);
                        used = used || d < 80.0f;
                    }
                if (!used) std::vector<std::uint8_t>().swap(o);
            }
        };
        {
            const unsigned n = std::max(1u, std::min(16u, std::thread::hardware_concurrency()));
            std::vector<std::thread> th;
            for (unsigned k = 1; k < n; ++k) th.emplace_back(work);
            work();
            for (std::thread &t : th) t.join();
        }
        for (const auto &t : tile) tiles += t.empty() ? 0 : 1;
        aw = std::max(cols * kLakeTile, 2 * nx);
        ah = nz + ((tiles + cols - 1) / cols) * kLakeTile;
        atlas.assign(static_cast<std::size_t>(aw) * ah, 255);
        for (int j = 0; j < nz; ++j) std::memset(&atlas[static_cast<std::size_t>(j) * aw], 0, static_cast<std::size_t>(2 * nx));
        int k = 0;
        for (std::size_t t = 0; t < want.size(); ++t) {
            if (tile[t].empty()) continue;
            const int cx = want[t] % nx, cz = want[t] / nx;
            atlas[static_cast<std::size_t>(cz) * aw + 2 * cx] = static_cast<std::uint8_t>((k + 1) & 255), atlas[static_cast<std::size_t>(cz) * aw + 2 * cx + 1] = static_cast<std::uint8_t>((k + 1) >> 8);
            const int x0_ = (k % cols) * kLakeTile, y0 = nz + (k / cols) * kLakeTile;
            for (int j = 0; j < kLakeTile; ++j) std::memcpy(&atlas[static_cast<std::size_t>(y0 + j) * aw + x0_], &tile[t][static_cast<std::size_t>(j) * kLakeTile], kLakeTile);
            ++k;
        }
    }
};

}  // namespace sea
}  // namespace skyovr

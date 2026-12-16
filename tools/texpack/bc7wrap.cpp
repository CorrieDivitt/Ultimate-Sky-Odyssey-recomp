// Thin C wrapper around bc7enc_rdo (Richard Geldreich Jr., MIT / public domain: https://github.com/richgel999/bc7enc_rdo)
// used by tools/texpack through ctypes. Build: tools/texpack/build_bc7.ps1 (sources are fetched into build/texpack_dl/).
// Own code, MIT-style: do what you like with it.
#include "bc7enc.h"
#include "bc7decomp.h"
#include <thread>
#include <vector>
#include <atomic>
#include <stdint.h>
#include <string.h>

// Content key as the renderer gets it (external/ps2-native-recomp/runtime/src/gs/gs.cpp snapshot(), SKYO_TAP shadow branch):
// mix(fnv(fnv(seed, w), h), hash64(rgba)); hash version 1. Ported from there (MIT, same project).
static const uint64_t P1 = 0x9E3779B185EBCA87ull, P2 = 0xC2B2AE3D27D4EB4Full, P3 = 0x165667B19E3779F9ull;
static inline uint64_t rotl64(uint64_t v, int r) { return (v << r) | (v >> (64 - r)); }
static inline uint64_t fmix64(uint64_t h) { h ^= h >> 33; h *= 0xFF51AFD7ED558CCDull; h ^= h >> 33; h *= 0xC4CEB9FE1A85EC53ull; h ^= h >> 33; return h; }
static inline uint64_t mix64(uint64_t h, uint64_t v) { return rotl64(h ^ (v * P2), 29) * P1 + P3; }
static uint64_t hash64(const uint8_t* p, size_t n) {
    uint64_t a = P1 + P2, b = P2, c = 0, d = 0 - P1; size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        uint64_t w[4]; memcpy(w, p + i, 32);
        a = rotl64(a + w[0] * P2, 31) * P1; b = rotl64(b + w[1] * P2, 31) * P1; c = rotl64(c + w[2] * P2, 31) * P1; d = rotl64(d + w[3] * P2, 31) * P1;
    }
    uint64_t h = rotl64(a, 1) + rotl64(b, 7) + rotl64(c, 12) + rotl64(d, 18) + n;
    for (; i + 8 <= n; i += 8) { uint64_t w; memcpy(&w, p + i, 8); h = mix64(h, w); }
    for (; i < n; ++i) h = mix64(h, p[i]);
    return fmix64(h);
}
static uint64_t fnv64(uint64_t h, const void* p, size_t n) { const uint8_t* b = (const uint8_t*)p; for (size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull; return h; }

extern "C" {
__declspec(dllexport) uint64_t skyo_key(const uint8_t* rgba, uint32_t w, uint32_t h)
{
    uint64_t k = fnv64(fnv64(1469598103934665603ull, &w, 4), &h, 4);
    return mix64(k, hash64(rgba, (size_t)w * h * 4));
}
// rgba: w*h*4 bytes (w, h multiples of 4 are not required: edge blocks replicate the last row / column). out: ((w+3)/4)*((h+3)/4)*16 bytes.
// uber 0..4, max_part 0..64 (partitions for mode 1 / 7), perceptual 0/1, threads >= 1. Returns 0 on success.
__declspec(dllexport) int bc7_encode(const uint8_t* rgba, int w, int h, uint8_t* out, int uber, int max_part, int perceptual, int threads, int force_alpha)
{
    static std::atomic<bool> inited(false);
    if (!inited.exchange(true)) bc7enc_compress_block_init();
    bc7enc_compress_block_params p; bc7enc_compress_block_params_init(&p);
    p.m_uber_level = uber; p.m_max_partitions = max_part;
    if (!perceptual) bc7enc_compress_block_params_init_linear_weights(&p);
    p.m_force_alpha = force_alpha != 0;
    int bw = (w + 3) / 4, bh = (h + 3) / 4, nb = bw * bh;
    std::atomic<int> next(0);
    auto work = [&]() {
        for (;;) {
            int i = next.fetch_add(64);
            if (i >= nb) break;
            for (int b = i; b < i + 64 && b < nb; b++) {
                int bx = b % bw, by = b / bw; uint8_t px[64];
                for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
                    int sx = bx * 4 + x; if (sx >= w) sx = w - 1; int sy = by * 4 + y; if (sy >= h) sy = h - 1;
                    memcpy(px + (y * 4 + x) * 4, rgba + ((size_t)sy * w + sx) * 4, 4);
                }
                bc7enc_compress_block(out + (size_t)b * 16, px, &p);
            }
        }
    };
    std::vector<std::thread> th; for (int t = 1; t < threads; t++) th.emplace_back(work); work(); for (auto& t : th) t.join();
    return 0;
}
// blocks -> w*h*4 RGBA
__declspec(dllexport) int bc7_decode(const uint8_t* blocks, int w, int h, uint8_t* rgba)
{
    int bw = (w + 3) / 4, bh = (h + 3) / 4;
    for (int by = 0; by < bh; by++) for (int bx = 0; bx < bw; bx++) {
        bc7decomp::color_rgba px[16];
        if (!bc7decomp::unpack_bc7(blocks + ((size_t)by * bw + bx) * 16, px)) return 1;
        for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
            int sx = bx * 4 + x, sy = by * 4 + y; if (sx >= w || sy >= h) continue;
            uint8_t* d = rgba + ((size_t)sy * w + sx) * 4; d[0] = px[y * 4 + x].r; d[1] = px[y * 4 + x].g; d[2] = px[y * 4 + x].b; d[3] = px[y * 4 + x].a;
        }
    }
    return 0;
}
}

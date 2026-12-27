// SKYO_VR_CLUTTER (B243): bushes, stones and grass tufts on open ground. Own code, standard C++17 only, no files of its own: placement, shapes and leaf
// pictures are calculated here from the player's far land file, so the offline pictures and the game use the same code. No collision.
// World metres, y DOWN (as the game). Everything is fixed to the world (hashes of positions): the same on every PC, every run, both eyes.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace skyclutter {

enum Kind { BUSH = 0, STONE = 1, TUFT = 2, NKIND = 3 };
// full size to END * FADE0, gone at END (each item has its own distance between 0.7 and 1.0 of it, so there is no line and no pop)
static const float END[NKIND] = {1500.f, 700.f, 300.f};

struct Tri { float p[3][3], uv[3][2], c[3][3]; int tex, code; };   // code: disc ground (0 mixed, 1 grass, 2 rock, 3 forest, 4 snow, 5 earth, 6 sand, 8 lava, 9 cloud; -1 unknown)
struct Tex {                                                       // per land texture
    int eligible;                                                  // natural ground that may carry clutter (no road, runway, border, water, man-made picture)
    int ground;                                                    // 1 grass, 2 rock, 3 sand / earth, 6 scrub, 7 field
    float thumb[16][16][3];                                        // mean colours, 0..255 (128 = 1.0)
};
struct Item {
    float x, y, z;     // foot, world
    float r, g, b;     // painted albedo of the ground there, 0..255 units as the vertex colour x texture / 128 (before light)
    float h, w;        // height and half width in metres
    float turn, seed;  // radians, 0..1
    int kind, variant;
    float ux, uz;      // ground slope dy/dx, dy/dz (y down) for the contact patch
};

// ---------------------------------------------------------------- hashing (integers only)
static inline uint32_t hsh(int32_t a, int32_t b, int32_t c) {
    uint32_t h = 0x9E3779B9u;
    for (uint32_t v : {(uint32_t)a, (uint32_t)b, (uint32_t)c}) { h ^= v * 0x85EBCA6Bu; h = (h << 13) | (h >> 19); h = h * 5u + 0xE6546B64u; }
    h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16;
    return h;
}
struct Rng {
    uint32_t s;
    float f() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) * (1.f / 16777216.f); }
    float gauss() { float u = std::max(f(), 1e-6f); return std::sqrt(-2.f * std::log(u)) * std::cos(6.2831853f * f()); }
};
static inline float vnoise(float x, float z, int salt) {
    int ix = (int)std::floor(x), iz = (int)std::floor(z);
    float u = x - ix, v = z - iz; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
    auto at = [&](int a, int b) { return (hsh(a, b, salt) >> 8) * (1.f / 16777216.f); };
    return (at(ix, iz) * (1 - u) + at(ix + 1, iz) * u) * (1 - v) + (at(ix, iz + 1) * (1 - u) + at(ix + 1, iz + 1) * u) * v;
}
// where things grow together: two sizes of soft blobs, turned against each other so no grid shows
static inline float groups(float x, float z, float size, int salt) {
    float a = vnoise((x * .83f + z * .56f) / size, (z * .83f - x * .56f) / size, salt);
    float b = vnoise((x * .36f - z * .93f) / (size * .37f), (z * .36f + x * .93f) / (size * .37f), salt + 1);
    return a * .65f + b * .35f;
}

// ---------------------------------------------------------------- the ground under a point
static const float CELL = 64.f;
struct Ground {
    const std::vector<Tri> *tris = nullptr;
    int x0 = 0, z0 = 0, nx = 0, nz = 0;
    std::vector<std::vector<int>> bin;
    void build(const std::vector<Tri> &t, float cx, float cz, float radius) {
        tris = &t;
        x0 = (int)std::floor((cx - radius) / CELL); z0 = (int)std::floor((cz - radius) / CELL);
        nx = nz = (int)std::ceil(2 * radius / CELL) + 1;
        bin.assign((size_t)nx * nz, {});
        for (size_t i = 0; i < t.size(); i++) {
            const Tri &q = t[i];
            int a = (int)std::floor(std::min({q.p[0][0], q.p[1][0], q.p[2][0]}) / CELL) - x0, b = (int)std::floor(std::max({q.p[0][0], q.p[1][0], q.p[2][0]}) / CELL) - x0;
            int c = (int)std::floor(std::min({q.p[0][2], q.p[1][2], q.p[2][2]}) / CELL) - z0, d = (int)std::floor(std::max({q.p[0][2], q.p[1][2], q.p[2][2]}) / CELL) - z0;
            for (int z = std::max(c, 0); z <= std::min(d, nz - 1); z++)
                for (int x = std::max(a, 0); x <= std::min(b, nx - 1); x++) bin[(size_t)z * nx + x].push_back((int)i);
        }
    }
    // the TOP surface at (x, z): -> triangle and barycentrics. Lower surfaces (cave floors, under bridges) never get anything.
    bool top(float x, float z, int &tri, float &b0, float &b1, float &b2, float &y) const {
        int ix = (int)std::floor(x / CELL) - x0, iz = (int)std::floor(z / CELL) - z0;
        if (ix < 0 || iz < 0 || ix >= nx || iz >= nz) return false;
        bool found = false;
        for (int i : bin[(size_t)iz * nx + ix]) {
            const Tri &q = (*tris)[i];
            float det = (q.p[1][2] - q.p[2][2]) * (q.p[0][0] - q.p[2][0]) + (q.p[2][0] - q.p[1][0]) * (q.p[0][2] - q.p[2][2]);
            if (std::fabs(det) < 1e-3f) continue;
            float l0 = ((q.p[1][2] - q.p[2][2]) * (x - q.p[2][0]) + (q.p[2][0] - q.p[1][0]) * (z - q.p[2][2])) / det;
            float l1 = ((q.p[2][2] - q.p[0][2]) * (x - q.p[2][0]) + (q.p[0][0] - q.p[2][0]) * (z - q.p[2][2])) / det;
            float l2 = 1 - l0 - l1;
            if (l0 < -1e-4f || l1 < -1e-4f || l2 < -1e-4f) continue;
            float yy = l0 * q.p[0][1] + l1 * q.p[1][1] + l2 * q.p[2][1];
            if (!found || yy < y) { found = true; tri = i; b0 = l0; b1 = l1; b2 = l2; y = yy; }
        }
        return found;
    }
};

struct Spot { int ground; float y, up, r, g, b, ux, uz; };
static inline bool probe(const Ground &G, const std::vector<Tex> &tex, float x, float z, Spot &s) {
    int t; float a, b, c, y;
    if (!G.top(x, z, t, a, b, c, y)) return false;
    const Tri &q = (*G.tris)[t];
    if (q.tex < 0 || !tex[q.tex].eligible || q.code == 3 || q.code == 4 || q.code == 8 || q.code == 9) return false;
    if (y > -2.5f) return false;   // sea level and the wet shore
    float e1[3], e2[3];
    for (int i = 0; i < 3; i++) { e1[i] = q.p[1][i] - q.p[0][i]; e2[i] = q.p[2][i] - q.p[0][i]; }
    float nx = e1[1] * e2[2] - e1[2] * e2[1], ny = e1[2] * e2[0] - e1[0] * e2[2], nz = e1[0] * e2[1] - e1[1] * e2[0];
    float l = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (l < 1e-6f) return false;
    s.up = std::fabs(ny) / l; s.y = y; s.ux = -nx / ny; s.uz = -nz / ny;
    if (s.up < 0.55f) return false;   // cliffs
    const Tex &T = tex[q.tex];
    float u = a * q.uv[0][0] + b * q.uv[1][0] + c * q.uv[2][0], v = a * q.uv[0][1] + b * q.uv[1][1] + c * q.uv[2][1];
    // the painted colour of about 10 m round the spot: a 3 x 3 average of the 16 x 16 thumbnail, so single texels never give colour patches
    float col[3] = {0, 0, 0};
    for (int i = -1; i <= 1; i++)
        for (int j = -1; j <= 1; j++) {
            int tx = ((int)std::floor((u - std::floor(u)) * 16) + i + 16) & 15, ty = ((int)std::floor((v - std::floor(v)) * 16) + j + 16) & 15;
            for (int k = 0; k < 3; k++) col[k] += T.thumb[ty][tx][k] / 9.f;
        }
    for (int k = 0; k < 3; k++) col[k] *= (a * q.c[0][k] + b * q.c[1][k] + c * q.c[2][k]) / 128.f;
    s.r = col[0]; s.g = col[1]; s.b = col[2];
    if (col[2] > col[1] * 1.08f && col[2] > col[0] * 1.08f) return false;   // blue: water
    s.ground = T.ground;
    if (s.ground == 1 || s.ground == 2) {   // mixed pictures: decide by the greenness of the spot
        float green = (col[1] - std::max(col[0], col[2])) / (col[1] + 1.f);
        if (green > 0.05f) s.ground = 1; else if (green < -0.02f) s.ground = 2;
    }
    return true;
}

// ---------------------------------------------------------------- what stays free
struct Quad { float x[4], z[4]; };          // a runway or other landing place: its four corners
struct Circle { float x, z, r; };           // a placed object (house, tower, windmill ...) and its margin
struct Keep {
    std::vector<Quad> runways;
    std::vector<Circle> objects;
    float runway_margin = 250.f;            // metres beside and beyond every runway
    std::vector<float> points;              // x, z pairs where only one corner is known: points_r round each
    float points_r = 700.f;
};
static inline float quad_dist(const Quad &q, float x, float z) {   // 0 inside
    float best = 1e30f; bool pos = false, neg = false;
    // corners in ring order: the records list them as two ends, so sort them round the middle
    float mx = (q.x[0] + q.x[1] + q.x[2] + q.x[3]) / 4, mz = (q.z[0] + q.z[1] + q.z[2] + q.z[3]) / 4;
    int o[4] = {0, 1, 2, 3};
    std::sort(o, o + 4, [&](int a, int b) { return std::atan2(q.z[a] - mz, q.x[a] - mx) < std::atan2(q.z[b] - mz, q.x[b] - mx); });
    for (int i = 0; i < 4; i++) {
        float ax = q.x[o[i]], az = q.z[o[i]], dx = q.x[o[(i + 1) & 3]] - ax, dz = q.z[o[(i + 1) & 3]] - az;
        float cr = dx * (z - az) - dz * (x - ax);
        if (cr > 0) pos = true; if (cr < 0) neg = true;
        float l = dx * dx + dz * dz, t = l > 0 ? std::min(1.f, std::max(0.f, ((x - ax) * dx + (z - az) * dz) / l)) : 0;
        float ex = x - ax - dx * t, ez = z - az - dz * t;
        best = std::min(best, std::sqrt(ex * ex + ez * ez));
    }
    return pos && neg ? best : 0.f;
}
static inline bool kept_free(const Keep &k, float x, float z) {
    for (const Quad &q : k.runways) if (std::fabs(x - q.x[0]) < 3000 && std::fabs(z - q.z[0]) < 3000 && quad_dist(q, x, z) < k.runway_margin) return true;
    for (const Circle &c : k.objects) { float dx = x - c.x, dz = z - c.z; if (dx * dx + dz * dz < c.r * c.r) return true; }
    for (size_t i = 0; i + 1 < k.points.size(); i += 2) { float dx = x - k.points[i], dz = z - k.points[i + 1]; if (dx * dx + dz * dz < k.points_r * k.points_r) return true; }
    return false;
}

// ---------------------------------------------------------------- placement of one 64 m cell
static inline void place_cell(const Ground &G, const std::vector<Tex> &tex, int cx, int cz, const Keep &keepout, std::vector<Item> &out,
                              float amount = 1.f, unsigned kinds = 7u) {   // amount: SKYO_VR_CLUTTER (0..2); kinds: bit per kind, so a far cell is asked for bushes only
    const float x0 = cx * CELL, z0 = cz * CELL;
    Keep close_by;   // only what can reach this cell
    close_by.runway_margin = keepout.runway_margin; close_by.points_r = keepout.points_r;
    const float mx = x0 + CELL / 2, mz = z0 + CELL / 2;
    for (const Quad &q : keepout.runways) if (quad_dist(q, mx, mz) < keepout.runway_margin + CELL) close_by.runways.push_back(q);
    for (const Circle &c : keepout.objects) if (std::fabs(c.x - mx) < c.r + CELL && std::fabs(c.z - mz) < c.r + CELL) close_by.objects.push_back(c);
    for (size_t i = 0; i + 1 < keepout.points.size(); i += 2)
        if (std::fabs(keepout.points[i] - mx) < keepout.points_r + CELL && std::fabs(keepout.points[i + 1] - mz) < keepout.points_r + CELL) close_by.points.insert(close_by.points.end(), {keepout.points[i], keepout.points[i + 1]});
    for (int kind = 0; kind < NKIND; kind++) {
        if (!(kinds & (1u << kind))) continue;
        Rng R{hsh(cx, cz, 101 + kind) | 1u};
        auto add = [&](float x, float z, float size, float groupSeed) {
            Spot s, n;
            if (!probe(G, tex, x, z, s)) return;
            if (kept_free(close_by, x, z)) return;
            // nothing within 14 m (tufts 7 m) of ground that is not natural (road, runway, town ground, border, water) or of a step or wall
            const float keep = kind == TUFT ? 7.f : 14.f;
            static const float DIR[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {.5f, 0}, {-.5f, 0}, {0, .5f}, {0, -.5f}};
            for (int k = 0; k < 8; k++) {
                if (!probe(G, tex, x + DIR[k][0] * keep, z + DIR[k][1] * keep, n)) return;
                if (std::fabs(n.y - s.y) > keep * 1.3f) return;
            }
            // how much of each kind belongs on each ground
            static const float AMOUNT[8][NKIND] = {{0, 0, 0}, {.85f, .2f, 1.f}, {.22f, 1.f, .16f}, {.28f, .55f, .28f}, {0, 0, 0}, {0, 0, 0}, {1.f, .3f, .55f}, {.04f, 0, .45f}};
            if (R.f() > AMOUNT[s.ground & 7][kind] * amount) return;
            Item it;
            it.x = x; it.y = s.y; it.z = z; it.kind = kind;
            const bool green = s.ground == 1 || s.ground == 6 || s.ground == 7, desert = s.ground == 3;
            it.variant = (int)(hsh((int)(groupSeed * 4096), kind, 7) % 3); if (R.f() < .25f) it.variant = (int)(R.f() * 2.99f);
            if (kind == BUSH) {   // 0 low and wide, 1 tall, 2 lopsided, 3 half dry, 4 thorny, 5 thorny low
                if (desert) it.variant = R.f() < .55f ? 4 : 5;
                else if (!green) it.variant = R.f() < .45f ? 3 : (R.f() < .5f ? 4 : 0);
                else if (R.f() < .10f) it.variant = 3;
            }
            it.turn = R.f() * 6.2831853f; it.seed = R.f(); it.ux = s.ux; it.uz = s.uz;
            // colour: the ground's own, nudged per kind; never a hue of its own
            float r = s.r, g = s.g, b = s.b, lum = .3f * r + .59f * g + .11f * b;
            float tone = 1.f + (R.f() - .5f) * .22f + (groupSeed - .5f) * .26f;
            if (kind == BUSH) {
                size = std::min(3.f, std::max(.5f, size));
                if (green) { r *= .90f; g *= .91f; b *= .76f; }
                else if (desert) { r *= .72f; g *= .68f; b *= .58f; }                                             // dry wood and thorns: the ground's own tone, darker
                else { r = r * .6f + lum * .34f; g = g * .6f + lum * .36f; b = b * .6f + lum * .26f; }         // on rock: dry olive grey
                static const float H[6] = {.70f, 1.1f, .85f, .90f, .72f, .50f}, WOH[6] = {1.5f, .55f, .95f, .85f, 1.15f, 1.7f};
                it.h = size * H[it.variant] * (desert ? 1.55f : 1.f); it.w = it.h * WOH[it.variant] * (.8f + R.f() * .4f) * (desert ? .7f : 1.f);
            } else if (kind == STONE) {
                float m = s.ground == 2 || s.ground == 3 ? .15f : .45f;   // on grass: greyer than the grass, or it would read as a green lump
                r += (lum * 1.06f - r) * m; g += (lum - g) * m; b += (lum * .93f - b) * m;
                if (s.ground == 1 || s.ground == 6) { r *= 1.14f; g *= 1.08f; b *= 1.14f; }
                else { r *= 1.14f; g *= 1.14f; b *= 1.14f; }
                it.h = size * (desert ? .34f : .44f); it.w = size * (.6f + R.f() * .35f);
                it.y += it.h * (desert ? .30f : .16f);   // partly sunk (y down)
                if (desert) { r *= .88f; g *= .86f; b *= .84f; }
            } else {
                if (desert) { r *= .96f; g *= .95f; b *= .86f; } else { r *= 1.03f; g *= 1.03f; b *= .93f; }
                it.h = size * (s.ground == 2 || s.ground == 3 ? .65f : 1.f); it.w = it.h * (.8f + R.f() * .4f);
            }
            it.r = r * tone; it.g = g * tone; it.b = b * tone;
            out.push_back(it);
        };
        // groups: cluster centres, each with its own count and spread; a soft field over tens of metres decides where clusters are
        const float gsize = kind == BUSH ? 130.f : kind == STONE ? 90.f : 45.f;
        const int tries = kind == BUSH ? 13 : kind == STONE ? 11 : 60;
        for (int c = 0; c < tries; c++) {
            float x = x0 + R.f() * CELL, z = z0 + R.f() * CELL, pick = R.f(), seed = R.f();
            float d = groups(x, z, gsize, 11 + kind * 3);
            float rich = std::min(1.f, std::max(0.f, (d - (kind == TUFT ? .34f : kind == BUSH ? .43f : .40f)) * 3.6f));
            if (pick > rich) continue;
            int n; float spread;
            if (kind == BUSH) { n = 1 + (int)(std::pow(R.f(), 1.6f) * 15); spread = 1.5f + std::sqrt((float)n) * 2.3f; }
            else if (kind == STONE) { n = 2 + (int)(std::pow(R.f(), 2.f) * 14); spread = .8f + std::sqrt((float)n) * 1.6f; }
            else { n = 4 + (int)(R.f() * 16); spread = .7f + R.f() * 2.8f; }
            const float stretch = 1.f + R.f() * 1.3f, ang = R.f() * 6.2831853f, ca = std::cos(ang), sa = std::sin(ang);
            for (int i = 0; i < n; i++) {
                float a = R.gauss() * spread * stretch * .7f, b = R.gauss() * spread / stretch * .7f;
                float nearC = std::exp(-(a * a + b * b) / (spread * spread * 1.5f));
                float size = kind == BUSH ? 1.3f + (i == 0 ? 2.4f : 1.6f) * nearC * (.35f + R.f())
                             : kind == STONE ? (i == 0 ? 1.6f + R.f() * R.f() * 3.4f : .5f + R.f() * R.f() * 2.0f)
                                             : .38f + .58f * nearC * (.6f + R.f() * .8f);
                add(x + ca * a - sa * b, z + sa * a + ca * b, size, seed);
            }
        }
        // loners, so the space between the groups is not swept clean
        const int lone = kind == BUSH ? 3 : kind == STONE ? 2 : 40;
        for (int i = 0; i < lone; i++) {
            float x = x0 + R.f() * CELL, z = z0 + R.f() * CELL;
            add(x, z, kind == BUSH ? .7f + R.f() * R.f() * 1.8f : kind == STONE ? .3f + R.f() * R.f() * 1.6f : .25f + R.f() * .35f, R.f());
        }
    }
}

// size factor at a distance (1 close_by, 0 gone): every item has its own distance, the last quarter of it shrinks it into the ground
static inline float fade(int kind, float seed, float dist) {
    float end = END[kind] * (0.70f + 0.30f * seed), t = (end - dist) / (end * 0.25f);
    t = std::min(1.f, std::max(0.f, t));
    return t * t * (3 - 2 * t);
}

// ---------------------------------------------------------------- shapes (unit size: foot at 0, height 1 along -y, half width 1)
struct Vtx { float p[3], n[3], uv[2], shade; };   // uv < 0: no picture (solid); else atlas coordinates (0 broadleaf tuft, 1 grass, 2 thorns, 3 second tuft)
static const int NVAR = 6, NLOD = 2;
struct Shapes { std::vector<Vtx> m[NKIND][NVAR][NLOD]; };
static inline void norm3(float *v) { float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-6f) for (int i = 0; i < 3; i++) v[i] /= l; }

static inline void blob(std::vector<Vtx> &o, Rng &R, int slices, int rings, float rough, float cy, float ry, float rw, float shade0, float shade1, bool flat) {
    std::vector<float> P((size_t)(rings + 1) * slices * 3);
    float phase = R.f() * 6.28f;
    for (int j = 0; j <= rings; j++)
        for (int i = 0; i < slices; i++) {
            float th = 3.14159265f * j / rings, ph = 6.2831853f * (i + .5f * (j & 1)) / slices + phase;
            float k = j == 0 || j == rings ? 1.f : 1.f + (R.f() - .5f) * 2.f * rough;
            float *p = &P[((size_t)j * slices + i) * 3];
            p[0] = std::sin(th) * std::cos(ph) * rw * k; p[1] = -(cy + std::cos(th) * ry * k); p[2] = std::sin(th) * std::sin(ph) * rw * k;
        }
    auto V = [&](const float *p, const float *fn) {
        Vtx v; for (int i = 0; i < 3; i++) v.p[i] = p[i];
        float sn[3] = {p[0] / (rw * rw), (p[1] + cy) / (ry * ry), p[2] / (rw * rw)}; norm3(sn);
        for (int i = 0; i < 3; i++) v.n[i] = flat ? fn[i] * .75f + sn[i] * .25f : sn[i];
        norm3(v.n); v.uv[0] = v.uv[1] = -1;
        float t = std::min(1.f, std::max(0.f, -p[1])); v.shade = shade0 + (shade1 - shade0) * t;
        return v;
    };
    auto tri = [&](const float *a, const float *b, const float *c) {
        float e[3], f[3], n[3];
        for (int i = 0; i < 3; i++) e[i] = b[i] - a[i], f[i] = c[i] - a[i];
        n[0] = e[1] * f[2] - e[2] * f[1]; n[1] = e[2] * f[0] - e[0] * f[2]; n[2] = e[0] * f[1] - e[1] * f[0];
        if (n[0] * n[0] + n[1] * n[1] + n[2] * n[2] < 1e-10f) return;
        norm3(n);
        float m[3] = {(a[0] + b[0] + c[0]) / 3, (a[1] + b[1] + c[1]) / 3 + cy, (a[2] + b[2] + c[2]) / 3};
        if (n[0] * m[0] + n[1] * m[1] + n[2] * m[2] < 0) for (int i = 0; i < 3; i++) n[i] = -n[i];
        o.push_back(V(a, n)); o.push_back(V(b, n)); o.push_back(V(c, n));
    };
    for (int j = 0; j < rings; j++)
        for (int i = 0; i < slices; i++) {
            const float *a = &P[((size_t)j * slices + i) * 3], *b = &P[((size_t)j * slices + (i + 1) % slices) * 3];
            const float *c = &P[((size_t)(j + 1) * slices + i) * 3], *d = &P[((size_t)(j + 1) * slices + (i + 1) % slices) * 3];
            tri(a, b, c); tri(b, d, c);
        }
}

// a picture card: centre, two half axes, the light's normal, atlas tile; creased so it never reads as a flat board
static inline void card(std::vector<Vtx> &o, const float *c, const float *a, const float *b, const float *n, int tile, float shade0, float shade1) {
    static const int Q[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    float f[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; norm3(f);
    const float crease = .22f * std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
    for (auto &q : Q) {
        Vtx v; for (int i = 0; i < 3; i++) v.p[i] = c[i] + a[i] * q[0] + b[i] * q[1] - (q[0] * q[1] < 0 ? f[i] * crease : 0.f), v.n[i] = n[i];
        v.uv[0] = (tile & 1) * .5f + .006f + (q[0] * .5f + .5f) * .488f; v.uv[1] = (tile >> 1) * .5f + .006f + (q[1] * .5f + .5f) * .488f;   // v high = the foot
        float t = std::min(1.f, std::max(0.f, -v.p[1])); v.shade = shade0 + (shade1 - shade0) * t;
        o.push_back(v);
    }
}
static inline void stem(std::vector<Vtx> &o, const float *a, const float *b, float r) {   // a thin solid blade from a to b
    float d[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, s[3] = {d[2], 0, -d[0]}; norm3(s);
    if (s[0] == 0 && s[2] == 0) s[0] = 1;
    Vtx v[3];
    for (int i = 0; i < 3; i++) { v[i].n[0] = s[2]; v[i].n[1] = -.5f; v[i].n[2] = -s[0]; norm3(v[i].n); v[i].uv[0] = v[i].uv[1] = -1; v[i].shade = .85f; }
    for (int k = 0; k < 3; k++) { v[0].p[k] = a[k] - s[k] * r; v[1].p[k] = a[k] + s[k] * r; v[2].p[k] = b[k]; }
    o.insert(o.end(), v, v + 3);
}
// a card turned anyhow round a point, mostly facing out of the bush
static inline void leafcard(std::vector<Vtx> &o, Rng &R, const float *c, float size, int tile, float shade0, float shade1) {
    float d[3] = {c[0] + (R.f() - .5f), c[1] + .2f + (R.f() - .5f), c[2] + (R.f() - .5f)}; norm3(d);
    float face[3] = {d[0] + R.gauss() * .6f, d[1] + R.gauss() * .6f, d[2] + R.gauss() * .6f}; norm3(face);
    float t[3] = {face[2], R.f() - .5f, -face[0]}; norm3(t);
    float bt[3] = {face[1] * t[2] - face[2] * t[1], face[2] * t[0] - face[0] * t[2], face[0] * t[1] - face[1] * t[0]};
    float a[3], b[3];
    for (int k = 0; k < 3; k++) a[k] = t[k] * size, b[k] = bt[k] * size * (.7f + .4f * std::fabs(d[1]));
    float nn[3] = {d[0] * .7f + (R.f() - .5f) * .6f, d[1] - .5f, d[2] * .7f + (R.f() - .5f) * .6f}; norm3(nn);
    card(o, c, a, b, nn, tile, shade0, shade1);
}

static inline Shapes make_shapes() {
    Shapes S;
    for (int var = 0; var < NVAR; var++) {
        Rng R{hsh(var, 5, 9) | 1u};
        {   // bushes: a few loose clumps of cut-out leaf cards on thin stems; no solid body, so the sky and ground show through the outline
            static const int CLUMPS[6] = {5, 4, 3, 4, 5, 4};
            const bool thorn = var >= 4, halfdry = var == 3;
            float cl[6][3];
            const int n = CLUMPS[var];
            for (int i = 0; i < n; i++) {
                float ang = 6.2831853f * i / n + R.f() * 1.2f, rr = var == 1 ? .1f + R.f() * .35f : (i == 0 ? R.f() * .2f : .35f + R.f() * .45f);
                float y = var == 1 ? .25f + .6f * (i + .5f) / n + (R.f() - .5f) * .15f : .22f + R.f() * (var == 2 && i == 0 ? .6f : .38f);
                cl[i][0] = std::cos(ang) * rr + (var == 2 ? .18f : 0.f); cl[i][1] = -y; cl[i][2] = std::sin(ang) * rr;
            }
            auto &m = S.m[BUSH][var][0]; auto &fm = S.m[BUSH][var][1];
            const float foot[3] = {0, 0, 0};
            for (int i = 0; i < n; i++) {
                const bool bare = thorn || (halfdry && i >= n / 2);
                float base[3] = {(R.f() - .5f) * .15f, .03f, (R.f() - .5f) * .15f};
                stem(m, base, cl[i], .022f);
                if (!bare) {   // a small ragged heart per clump: gives the clump weight; the cards round it make the outline
                    const float rw = .22f + R.f() * .10f, ry = rw * (.7f + R.f() * .3f);
                    for (int lod = 0; lod < NLOD; lod++) {
                        std::vector<Vtx> t;
                        blob(t, R, lod ? 4 : 6, lod ? 2 : 3, .55f, 0.f, ry, rw, 1.f, 1.f, true);
                        for (Vtx &v : t) { v.p[0] += cl[i][0]; v.p[1] += cl[i][1]; v.p[2] += cl[i][2]; v.shade = .50f + .55f * std::min(1.f, std::max(0.f, -v.p[1])); (lod ? fm : m).push_back(v); }
                    }
                }
                (void)foot;
                const int cards = bare ? 6 : 11;
                for (int k = 0; k < cards; k++) {
                    float sp = bare ? .22f : .28f;
                    float c[3] = {cl[i][0] + (R.f() - .5f) * 2 * sp, cl[i][1] + (R.f() - .5f) * sp * 1.3f, cl[i][2] + (R.f() - .5f) * 2 * sp};
                    if (c[1] > -.12f) c[1] = -.12f;
                    leafcard(m, R, c, (bare ? .42f : .30f) + R.f() * .18f, bare ? 2 : (R.f() < .55f ? 0 : 3), bare ? .62f : .55f, bare ? 1.15f : 1.30f);
                }
                for (int k = 0; k < 2; k++) {   // far: two bigger cards per clump, the same outline
                    float c[3] = {cl[i][0] + (R.f() - .5f) * .2f, std::min(-.2f, cl[i][1] + (R.f() - .5f) * .15f), cl[i][2] + (R.f() - .5f) * .2f};
                    leafcard(fm, R, c, (bare ? .48f : .50f) + R.f() * .14f, bare ? 2 : (k ? 3 : 0), .55f, 1.25f);
                }
            }
        }
        {   // stone: a rough angular block, longer one way, partly in the ground
            blob(S.m[STONE][var][0], R, 7, 4, .38f, .22f, .72f, 1.0f, .62f, 1.26f, true);
            blob(S.m[STONE][var][1], R, 5, 2, .34f, .22f, .72f, 1.0f, .66f, 1.23f, true);
            const float e = var == 1 ? .62f : var == 2 ? .8f : 1.f;
            for (int l = 0; l < NLOD; l++) for (Vtx &v : S.m[STONE][var][l]) v.p[2] *= e;
        }
        {   // tuft: crossed cards of blades
            for (int lod = 0; lod < NLOD; lod++) {
                const int n = lod ? 2 : 5;
                for (int i = 0; i < n; i++) {
                    float ang = 3.14159265f * i / n + R.f() * .6f, off = lod ? 0.f : .35f;
                    float c[3] = {(R.f() - .5f) * off * 2, -.48f, (R.f() - .5f) * off * 2};
                    float a[3] = {std::cos(ang), 0, std::sin(ang)}, b[3] = {(R.f() - .5f) * .35f, .52f, (R.f() - .5f) * .35f};
                    float nn[3] = {-a[2] * .35f, -1.f, a[0] * .35f}; norm3(nn);
                    card(S.m[TUFT][var][lod], c, a, b, nn, 1, .70f, 1.22f);
                }
            }
        }
    }
    return S;
}

// ---------------------------------------------------------------- the pictures: 512 x 512, four tiles of 256. RGB tone (128 = 1.0), A coverage.
// 0 and 3: broadleaf tufts = the forest's own tiles (tools\farland\forest_shapes.py, inside forest.bin: pass its largest level), 1: grass blades, 2: thorny twigs
static const int AW = 512, AH = 512;
static inline std::vector<uint8_t> make_atlas(const uint8_t *forest512 = nullptr) {
    std::vector<uint8_t> A((size_t)AW * AH * 4);
    for (int i = 0; i < AW * AH; i++) A[i * 4] = A[i * 4 + 1] = A[i * 4 + 2] = 128;
    Rng R{12345u};
    auto put = [&](int x, int y, float tone) { if (x < 0 || y < 0 || x >= AW || y >= AH) return; uint8_t *p = &A[((size_t)y * AW + x) * 4]; p[0] = p[1] = p[2] = (uint8_t)std::min(255.f, 128 * tone); p[3] = 255; };
    for (int tile : {0, 3}) {
        const int ox = (tile & 1) * 256, oy = (tile >> 1) * 256;
        if (forest512) {
            for (int y = 0; y < 256; y++) std::memcpy(&A[((size_t)(oy + y) * AW + ox) * 4], &forest512[((size_t)(oy + y) * AW + ox) * 4], 256 * 4);
            continue;
        }
        for (int i = 0; i < 260; i++) {   // without forest.bin: plain leaves of our own
            float r = std::sqrt(R.f()) * 100, th = R.f() * 6.28f, cx = 128 + r * std::cos(th), cy = 128 + r * std::sin(th), a = R.f() * 3.14f, la = 12 + R.f() * 6, lb = 6 + R.f() * 3, tone = .72f + R.f() * .5f, ca = std::cos(a), sa = std::sin(a);
            for (int y = -18; y <= 18; y++)
                for (int x = -18; x <= 18; x++) { float u = (x * ca + y * sa) / la, v = (-x * sa + y * ca) / lb; if (u * u + v * v < 1) put(ox + (int)cx + x, oy + (int)cy + y, tone); }
        }
    }
    for (int i = 0; i < 70; i++) {   // grass blades, tile 1
        float x = 384 + (R.f() - .5f) * 170, lean = (x - 384) * .7f + (R.f() - .5f) * 70, h = 110 + R.f() * 140 * (1 - std::fabs(x - 384) / 160), tone = .78f + R.f() * .45f, w = 2.6f + R.f() * 2.6f;
        for (int k = 0; k < 400; k++) {
            float t = k / 399.f, bx = x + lean * t * t, by = 255 - h * t, ww = w * (1 - t * .9f);
            for (int d = -(int)ww; d <= (int)ww; d++) if (bx + d > 260 && bx + d < 508) put((int)(bx + d), (int)by, tone * (.85f + .25f * t));
        }
    }
    // thorny twigs, tile 2: forking crooked sticks with short spines
    auto line = [&](float x, float y, float x2, float y2, float w, float tone) {
        for (int k = 0; k <= 60; k++) {
            float t = k / 60.f, px = x + (x2 - x) * t, py = y + (y2 - y) * t;
            for (int dy = -(int)w; dy <= (int)w; dy++) for (int dx = -(int)w; dx <= (int)w; dx++)
                if (dx * dx + dy * dy <= w * w && px + dx > 4 && px + dx < 252 && py + dy > 260 && py + dy < 508) put((int)(px + dx), (int)(py + dy), tone);
        }
    };
    struct B { float x, y, ang, len, w; int depth; };
    std::vector<B> st;
    for (int i = 0; i < 9; i++) st.push_back({128 + (R.f() - .5f) * 36, 505, -1.5708f + (R.f() - .5f) * 2.1f, 55 + R.f() * 40, 3.2f, 0});
    while (!st.empty()) {
        B b = st.back(); st.pop_back();
        float x2 = b.x + std::cos(b.ang) * b.len, y2 = b.y + std::sin(b.ang) * b.len, tone = .72f + R.f() * .5f;
        line(b.x, b.y, x2, y2, b.w * 1.7f, tone);
        for (int k = 0; k < 6; k++) { float t = R.f(), px = b.x + (x2 - b.x) * t, py = b.y + (y2 - b.y) * t, an = b.ang + (R.f() < .5f ? -1.f : 1.f) * (.8f + R.f() * .6f); line(px, py, px + std::cos(an) * 14, py + std::sin(an) * 14, 2.4f, tone); }
        if (b.depth < 2) for (int k = 0; k < 3; k++) { float t = .35f + R.f() * .65f; st.push_back({b.x + (x2 - b.x) * t, b.y + (y2 - b.y) * t, b.ang + (R.f() - .5f) * 2.0f, b.len * (.55f + R.f() * .25f), std::max(1.5f, b.w * .7f), b.depth + 1}); }
    }
    return A;
}
// the next level; the covered share of every tile is kept (as forest_shapes.leaf_atlas), so bushes do not thin out far away
static inline std::vector<uint8_t> half_atlas(const std::vector<uint8_t> &base, const std::vector<uint8_t> &prev, int w) {
    const int h = w / 2;
    std::vector<uint8_t> d((size_t)h * h * 4);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < h; x++)
            for (int c = 0; c < 4; c++) d[(size_t)(y * h + x) * 4 + c] = (uint8_t)((prev[(size_t)(2 * y * w + 2 * x) * 4 + c] + prev[(size_t)(2 * y * w + 2 * x + 1) * 4 + c] + prev[(size_t)((2 * y + 1) * w + 2 * x) * 4 + c] + prev[(size_t)((2 * y + 1) * w + 2 * x + 1) * 4 + c] + 2) / 4);
    for (int t = 0; t < 4 && h >= 8; t++) {
        const int th = h / 2, ox = (t & 1) * th, oy = (t >> 1) * th;
        size_t cov = 0;
        for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) cov += base[((size_t)((t >> 1) * 256 + y) * AW + (t & 1) * 256 + x) * 4 + 3] > 127;
        std::vector<int> hist(256, 0);
        for (int y = 0; y < th; y++) for (int x = 0; x < th; x++) hist[d[(size_t)((oy + y) * h + ox + x) * 4 + 3]]++;
        const double want = cov / 65536.0 * th * th; double got = 0; int thr = 255;
        while (thr > 1 && got + hist[thr] < want) got += hist[thr--];
        for (int y = 0; y < th; y++) for (int x = 0; x < th; x++) { uint8_t &a = d[(size_t)((oy + y) * h + ox + x) * 4 + 3]; a = (uint8_t)std::min(255, a * 128 / std::max(thr, 1)); }
    }
    return d;
}

}   // namespace skyclutter

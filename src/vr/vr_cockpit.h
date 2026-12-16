// Sky Odyssey VR, slice step 4: a PLACEHOLDER open cockpit (docs\COCKPIT_PLACEHOLDER.md). Flat-shaded, untextured, ~150 triangles: a coaming (rim) around
// the seat, a dashboard block with a blank instrument face in front and below eye level, and a short nose / cowl hint. It is for scale and comfort, not art.
// Pure CPU code, header only (no Vulkan, no OpenXR). Coordinates: metres in the ANCHOR frame = the game camera before our steering hook (the aircraft's
// first-person eye point): +x right, +y up, -z forward (OpenXR axes), the origin is the pilot's eye.
#ifndef SKYO_VR_COCKPIT_H
#define SKYO_VR_COCKPIT_H

#include "vr_mesh.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace skyovr {

// SKYO_VR_COCKPIT (default 0 for now; unset / "" / "0" = off: the previous behaviour, nothing created, nothing drawn)
inline bool cockpit_enabled() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_COCKPIT"); return v && *v && !(v[0] == '0' && v[1] == 0); }();
    return on;
}

namespace cockpit_detail {
struct V3 { float x, y, z; };
inline V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 mulf(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline V3 lerp(V3 a, V3 b, float t) { return add(mulf(a, 1 - t), mulf(b, t)); }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 norm(V3 a) { const float l = std::sqrt(dot(a, a)); return l > 0 ? mulf(a, 1 / l) : a; }

struct Rgb { float r, g, b; };   // 0..255 (gamma values, as the game's untextured colours)

class Builder {
public:
    std::vector<Vertex> v;
    // one triangle; the shade comes from the face normal turned to face the eye (the origin), a fixed light from above-right-behind
    void tri(V3 a, V3 b, V3 c, Rgb col) {
        V3 n = norm(cross(sub(b, a), sub(c, a)));
        const V3 ctr = {(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3};
        if (dot(n, ctr) > 0) n = mulf(n, -1.0f);
        const V3 l = norm({0.25f, 0.85f, 0.45f});
        const float s = 0.50f + 0.50f * std::fmax(0.0f, dot(n, l));
        const auto byte = [&](float x) { return static_cast<std::uint32_t>(std::fmax(0.0f, std::fmin(255.0f, x * s))); };
        const std::uint32_t rgba = byte(col.r) | byte(col.g) << 8 | byte(col.b) << 16 | 128u << 24;   // alpha 0x80 = opaque (PS2 scale)
        for (V3 p : {a, b, c}) {
            Vertex o{};
            o.x = p.x, o.y = p.y, o.z = p.z, o.rgba = rgba, o.fog = 1.0f;
            v.push_back(o);
        }
    }
    void quad(V3 a, V3 b, V3 c, V3 d, Rgb col) { tri(a, b, c, col), tri(a, c, d, col); }   // a b c d around the quad
};
}  // namespace cockpit_detail

// the placeholder, as a triangle list (untextured vertices; alpha 0x80)
inline std::vector<Vertex> build_cockpit() {
    using namespace cockpit_detail;
    Builder b;
    const Rgb kRimTop{150, 150, 156}, kWall{74, 76, 84}, kFloor{40, 40, 46}, kSkin{150, 52, 44}, kSeat{52, 54, 62}, kShroud{58, 58, 64}, kPanel{32, 32, 38},
        kBezel{96, 96, 104}, kBlank{12, 12, 14}, kDialRing{120, 120, 128}, kDialFace{20, 20, 24}, kNose{176, 56, 46};

    // ---- the tub: half-width at the rim along z, the walls lean in towards the floor
    const float zs[5] = {0.55f, 0.0f, -0.60f, -0.78f, -1.10f};
    const float ws[5] = {0.52f, 0.52f, 0.46f, 0.40f, 0.34f};
    const float yr = -0.24f, yf = -0.85f, kLean = 0.30f;   // rim and floor height; floor half-width = (1 - kLean) x rim half-width
    const auto wall_x = [&](float z, float y) {   // half-width of the inner wall at height y (between the floor and the rim) for the z of the polyline
        float w = ws[4];
        for (int i = 0; i < 4; ++i)
            if (z <= zs[i] && z >= zs[i + 1]) w = ws[i] + (ws[i + 1] - ws[i]) * (zs[i] - z) / (zs[i] - zs[i + 1]);
        const float t = std::fmax(0.0f, std::fmin(1.0f, (yr - y) / (yr - yf)));
        return w * (1.0f - kLean * t);
    };
    for (int side = -1; side <= 1; side += 2) {
        const float sg = static_cast<float>(side);
        for (int i = 0; i < 4; ++i) {
            const float z0 = zs[i], z1 = zs[i + 1], w0 = ws[i], w1 = ws[i + 1];
            const V3 r0{sg * w0, yr, z0}, r1{sg * w1, yr, z1}, f0{sg * w0 * (1 - kLean), yf, z0}, f1{sg * w1 * (1 - kLean), yf, z1};
            b.quad(r0, r1, f1, f0, kWall);                                           // inner wall
            const V3 o0{sg * (w0 + 0.07f), yr + 0.012f, z0}, o1{sg * (w1 + 0.07f), yr + 0.012f, z1};
            b.quad(r0, r1, o1, o0, kRimTop);                                         // rim cap (the coaming)
            const V3 s0{sg * (w0 + 0.22f), -0.56f, z0}, s1{sg * (w1 + 0.22f), -0.56f, z1};
            b.quad(o0, o1, s1, s0, kSkin);                                           // the fuselage side falling away outside the rim
        }
    }
    for (int i = 0; i < 4; ++i)   // floor, along the same polyline as the walls (no slivers between floor and wall)
        b.quad({-ws[i] * (1 - kLean), yf, zs[i]}, {ws[i] * (1 - kLean), yf, zs[i]}, {ws[i + 1] * (1 - kLean), yf, zs[i + 1]}, {-ws[i + 1] * (1 - kLean), yf, zs[i + 1]}, kFloor);
    // rear bulkhead (faces forward), its cap and the seat back + headrest
    b.quad({-0.52f * (1 - kLean), yf, 0.55f}, {0.52f * (1 - kLean), yf, 0.55f}, {0.52f, yr, 0.55f}, {-0.52f, yr, 0.55f}, kWall);
    b.quad({-0.52f, yr + 0.012f, 0.55f}, {0.52f, yr + 0.012f, 0.55f}, {0.52f, yr + 0.012f, 0.70f}, {-0.52f, yr + 0.012f, 0.70f}, kRimTop);
    b.quad({-0.52f, yr + 0.012f, 0.70f}, {0.52f, yr + 0.012f, 0.70f}, {0.52f + 0.22f, -0.56f, 0.70f}, {-0.52f - 0.22f, -0.56f, 0.70f}, kSkin);
    b.quad({-0.25f, yf, 0.32f}, {0.25f, yf, 0.32f}, {0.25f, -0.16f, 0.32f}, {-0.25f, -0.16f, 0.32f}, kSeat);
    b.quad({-0.15f, -0.18f, 0.30f}, {0.15f, -0.18f, 0.30f}, {0.15f, 0.12f, 0.30f}, {-0.15f, 0.12f, 0.30f}, kSeat);

    // ---- the dashboard: shroud over a tilted instrument face
    const float zt = -0.78f, yt = -0.22f, zb = -0.66f, yb = -0.58f;   // face: top edge (under the shroud lip) and bottom edge
    const V3 pt0{-wall_x(zt, yt), yt, zt}, pt1{wall_x(zt, yt), yt, zt}, pb1{wall_x(zb, yb), yb, zb}, pb0{-wall_x(zb, yb), yb, zb};
    b.quad(pt0, pt1, pb1, pb0, kPanel);
    const V3 nrm = norm(cross(sub(pt1, pt0), sub(pb0, pt0)));                                       // the face normal (either sign)
    const V3 toward = dot(nrm, {0, 0, 1}) > 0 ? nrm : mulf(nrm, -1.0f);                             // towards the pilot (+z: back)
    const auto fp = [&](float u, float vv, float off) {                                             // point on the face: u 0..1 across, vv 0..1 down
        const V3 top = lerp(pt0, pt1, u), bot = lerp(pb0, pb1, u);
        return add(lerp(top, bot, vv), mulf(toward, off));
    };
    // a bezel frame (4 strips) and the blank inset
    const float e = 0.07f;
    b.quad(fp(0.00f, 0.00f, 0.004f), fp(1.00f, 0.00f, 0.004f), fp(1.00f, e * 2, 0.004f), fp(0.00f, e * 2, 0.004f), kBezel);
    b.quad(fp(0.00f, 1.0f - e * 2, 0.004f), fp(1.00f, 1.0f - e * 2, 0.004f), fp(1.00f, 1.00f, 0.004f), fp(0.00f, 1.00f, 0.004f), kBezel);
    b.quad(fp(0.00f, e * 2, 0.004f), fp(e, e * 2, 0.004f), fp(e, 1.0f - e * 2, 0.004f), fp(0.00f, 1.0f - e * 2, 0.004f), kBezel);
    b.quad(fp(1.0f - e, e * 2, 0.004f), fp(1.00f, e * 2, 0.004f), fp(1.00f, 1.0f - e * 2, 0.004f), fp(1.0f - e, 1.0f - e * 2, 0.004f), kBezel);
    b.quad(fp(0.36f, 0.22f, 0.008f), fp(0.64f, 0.22f, 0.008f), fp(0.64f, 0.78f, 0.008f), fp(0.36f, 0.78f, 0.008f), kBlank);   // the blank centre display
    for (float u : {0.17f, 0.83f}) {   // two blank dials (ring + dark face), 14-gons on the face plane
        const V3 c0 = fp(u, 0.50f, 0.0f);
        const V3 ex = norm(sub(pt1, pt0)), ey = norm(sub(lerp(pb0, pb1, 0.5f), lerp(pt0, pt1, 0.5f)));
        for (int ring = 0; ring < 2; ++ring) {
            const float r = ring ? 0.052f : 0.068f;
            const float off = ring ? 0.012f : 0.007f;
            const Rgb col = ring ? kDialFace : kDialRing;
            for (int k = 0; k < 14; ++k) {
                const float a0 = 6.2831853f * static_cast<float>(k) / 14.0f, a1 = 6.2831853f * static_cast<float>(k + 1) / 14.0f;
                const V3 c = add(c0, mulf(toward, off));
                b.tri(c, add(c, add(mulf(ex, r * std::cos(a0)), mulf(ey, r * std::sin(a0)))), add(c, add(mulf(ex, r * std::cos(a1)), mulf(ey, r * std::sin(a1)))), col);
            }
        }
    }
    // the shroud (glare shield): top, and the lip over the face
    const float zl = -0.62f, yl = -0.17f, zf = -1.10f, yfr = -0.20f;
    b.quad({-ws[2], yl, zl}, {ws[2], yl, zl}, {ws[4], yfr, zf}, {-ws[4], yfr, zf}, kShroud);
    b.quad({-ws[2], yl, zl}, {ws[2], yl, zl}, {ws[2], yt, zl + 0.0f}, {-ws[2], yt, zl + 0.0f}, kShroud);   // the lip (faces the pilot)
    b.quad({-ws[2], yt, zl}, {ws[2], yt, zl}, {wall_x(zt, yt), yt, zt}, {-wall_x(zt, yt), yt, zt}, kShroud);   // under the lip
    // ---- the nose / cowl hint: a short painted wedge ahead of the shroud, a little above it so that it shows over the shroud's far edge
    const float yn0 = -0.12f, yn1 = -0.15f, zn = -2.00f;
    b.quad({-0.34f, yfr, zf}, {0.34f, yfr, zf}, {0.34f, yn0, zf}, {-0.34f, yn0, zf}, kShroud);        // the riser from the shroud up to the cowl (faces the pilot)
    b.quad({-0.34f, yn0, zf}, {0.34f, yn0, zf}, {0.18f, yn1, zn}, {-0.18f, yn1, zn}, kNose);          // the cowl's top
    b.quad({-0.34f, yn0, zf}, {-0.18f, yn1, zn}, {-0.24f, -0.40f, zn}, {-0.44f, -0.34f, zf}, kSkin);   // its sides, falling away
    b.quad({0.34f, yn0, zf}, {0.18f, yn1, zn}, {0.24f, -0.40f, zn}, {0.44f, -0.34f, zf}, kSkin);
    return b.v;
}

}  // namespace skyovr
#endif

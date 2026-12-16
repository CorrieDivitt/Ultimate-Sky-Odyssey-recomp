// Sky Odyssey VR, B10 "Dash v1" (docs\COCKPIT_DESIGN.md section 5): switches and the simple geometry of the virtual stick, throttle lever and rudder pedals.
// Pure CPU code, header only (no Vulkan, no OpenXR). Coordinates: metres, +x right, +y up, -z forward (OpenXR axes), local to each part (its pivot at the origin).
// The renderer (vr_render.cpp) places every part with one model matrix per frame from the live game values (stick LX / LY, throttle, rudder).
#ifndef SKYO_VR_DASH_H
#define SKYO_VR_DASH_H

#include "vr_mesh.h"

#include <cstdint>
#include <cstdlib>
#include <vector>

namespace skyovr {

// SKYO_VR_DASH (default 1; "0" = off): the key HUD tiles (speed, altitude, compass, throttle) on a dashboard panel in first person, hidden from the HUD sphere then.
inline bool dash_enabled() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_DASH"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}
// SKYO_VR_VSTICK (default 1; "0" = off): a simple stick, throttle lever and rudder pedals that move with the live game values, in first person.
inline bool vstick_enabled() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_VSTICK"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}

namespace dash_detail {
struct Rgb { float r, g, b; };
inline void box(std::vector<Vertex> &out, float cx, float cy, float cz, float hx, float hy, float hz, Rgb c) {
    // 6 faces, fixed shade per face (light from above and slightly behind), 2 triangles each; alpha 0x80 = opaque
    struct Face { float nx, ny, nz, shade; };
    static const Face faces[6] = {{0, 1, 0, 1.00f}, {0, -1, 0, 0.45f}, {1, 0, 0, 0.78f}, {-1, 0, 0, 0.70f}, {0, 0, 1, 0.90f}, {0, 0, -1, 0.62f}};
    for (const Face &f : faces) {
        // two tangent axes of the face
        float t1[3] = {0, 0, 0}, t2[3] = {0, 0, 0};
        if (f.ny != 0) t1[0] = 1, t2[2] = 1;
        else if (f.nx != 0) t1[2] = 1, t2[1] = 1;
        else t1[0] = 1, t2[1] = 1;
        const float h[3] = {hx, hy, hz};
        const float n[3] = {f.nx, f.ny, f.nz};
        float p[3];
        float corner[4][3];
        const float sg[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int k = 0; k < 4; ++k) {
            for (int i = 0; i < 3; ++i) p[i] = n[i] * h[i] + t1[i] * h[i] * sg[k][0] + t2[i] * h[i] * sg[k][1];
            corner[k][0] = cx + p[0], corner[k][1] = cy + p[1], corner[k][2] = cz + p[2];
        }
        const auto byte = [&](float x) { return static_cast<std::uint32_t>(x * f.shade < 0 ? 0 : (x * f.shade > 255 ? 255 : x * f.shade)); };
        const std::uint32_t rgba = byte(c.r) | byte(c.g) << 8 | byte(c.b) << 16 | 128u << 24;
        const int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int k : idx) {
            Vertex v{};
            v.x = corner[k][0], v.y = corner[k][1], v.z = corner[k][2], v.rgba = rgba, v.fog = 1.0f;
            out.push_back(v);
        }
    }
}
}  // namespace dash_detail

// parts of the controls (each a range of one vertex list; the renderer draws a part with its own matrix)
enum DashPart { kPartStick = 0, kPartBoot, kPartThrBase, kPartThrLever, kPartPedal, kPartCount };
struct DashPartRange { std::uint32_t first = 0, count = 0; };

// the controls' geometry. Stick: origin = its pivot, pointing up (+y), 0.55 m long; the boot is the fixed base. Throttle lever: origin = its pivot, pointing up. Pedal: origin = its centre. Plain boxes (cylinders are not worth it at this size).
inline std::vector<Vertex> build_dash_controls(DashPartRange (&parts)[kPartCount]) {
    using dash_detail::box;
    using dash_detail::Rgb;
    std::vector<Vertex> v;
    const auto begin = [&](int p) { parts[p].first = static_cast<std::uint32_t>(v.size()); };
    const auto end = [&](int p) { parts[p].count = static_cast<std::uint32_t>(v.size()) - parts[p].first; };
    const Rgb kMetal{150, 152, 160}, kGrip{40, 40, 46}, kRed{200, 50, 40}, kPlate{96, 98, 108}, kPedal{70, 72, 80}, kRubber{30, 30, 34}, kYellow{210, 170, 40};
    begin(kPartStick);
    box(v, 0, 0.275f, 0, 0.012f, 0.275f, 0.012f, kMetal);   // shaft
    box(v, 0, 0.605f, 0, 0.024f, 0.060f, 0.030f, kGrip);    // grip
    box(v, 0, 0.675f, -0.008f, 0.012f, 0.010f, 0.012f, kRed);   // top button
    box(v, 0, 0.60f, -0.034f, 0.008f, 0.014f, 0.006f, kYellow);   // trigger (forward face of the grip)
    end(kPartStick);
    begin(kPartBoot);
    box(v, 0, 0.025f, 0, 0.055f, 0.030f, 0.055f, kRubber);
    end(kPartBoot);
    begin(kPartThrBase);
    box(v, 0, -0.012f, 0, 0.035f, 0.010f, 0.150f, kPlate);   // the quadrant plate (lever travels along it)
    box(v, 0, 0.000f, -0.150f, 0.035f, 0.016f, 0.008f, kRubber);   // front stop
    box(v, 0, 0.000f, 0.150f, 0.035f, 0.016f, 0.008f, kRubber);    // rear stop
    end(kPartThrBase);
    begin(kPartThrLever);
    box(v, 0, 0.100f, 0, 0.009f, 0.100f, 0.009f, kMetal);
    box(v, 0, 0.215f, 0, 0.020f, 0.028f, 0.020f, kRed);
    end(kPartThrLever);
    begin(kPartPedal);
    box(v, 0, 0, 0, 0.045f, 0.012f, 0.075f, kPedal);
    box(v, 0, 0.014f, 0.060f, 0.045f, 0.012f, 0.012f, kRubber);   // heel stop
    end(kPartPedal);
    return v;
}

}  // namespace skyovr
#endif

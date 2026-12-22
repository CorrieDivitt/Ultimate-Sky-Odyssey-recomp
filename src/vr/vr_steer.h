// Sky Odyssey VR, slice step 2: head-steered game camera. Shared math and state between the runtime-side steering (vr_bridge.cpp, runs on the
// emulated EE thread at each vblank) and the renderer thread (vr_render.cpp). Pure header, no OpenXR / Vulkan. Docs: docs\SLICE_STEP2.md.
//
// The game side (a code cave at 0x225750, tools\pnr_patches\steer_cave) rotates the view matrix 0x57A600 right after the game's LookAt:
//   M_post = M_pre * S(a, b)      (row-vector convention: v_view = v_world * M; view x right, y down, z forward)
//   S(a, b) = Sy(a) * Sx(b)       a = float at 0x1F9CC8 (rotY word), b = float at 0x1F9CCC (rotX word)
// Sy(a) = [[c,0,-s],[0,1,0],[s,0,c]] (checked against the camera-E rows of docs\CAM_E_PNR.md: a = +0.5 turns the camera to the LEFT);
// Sx(b) = [[1,0,0],[0,c,k*s],[0,-k*s,c]] with k = kPitchSign (calibrated in docs\SLICE_STEP2.md).
#ifndef SKYO_VR_STEER_H
#define SKYO_VR_STEER_H

#include <cmath>
#include <cstdint>
#include <cstring>

namespace skyovr {

constexpr float kPitchSign = 1.0f;   // sign of the rotX word's pitch; set from the calibration run (SKYO_VR_STEER_TEST=calib)

// ---- 3x3 row-major
struct R3 { float m[9]; };
inline R3 r3_identity() { R3 r{}; r.m[0] = r.m[4] = r.m[8] = 1; return r; }
inline R3 r3_mul(const R3 &a, const R3 &b) {   // a * b
    R3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            float s = 0;
            for (int k = 0; k < 3; ++k) s += a.m[i * 3 + k] * b.m[k * 3 + j];
            r.m[i * 3 + j] = s;
        }
    return r;
}
inline R3 r3_transpose(const R3 &a) {
    R3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i * 3 + j] = a.m[j * 3 + i];
    return r;
}
// S(a, b) as defined above (game view axes, row-vector convention)
inline R3 steer_matrix(float a, float b) {
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    R3 y = r3_identity(), x = r3_identity();
    y.m[0] = ca, y.m[2] = -sa, y.m[6] = sa, y.m[8] = ca;
    x.m[4] = cb, x.m[5] = kPitchSign * sb, x.m[7] = -kPitchSign * sb, x.m[8] = cb;
    return r3_mul(y, x);
}
// Rotation that takes a vertex of the steered camera's view space (OpenXR axes: x right, y up, -z forward, as a column vector) to the
// un-steered ("anchor") camera's view space, same axes: A = P * S * P with P = diag(1,-1,-1)   (derivation: docs\SLICE_STEP2.md)
inline R3 anchor_from_steered(float a, float b) {
    const R3 s = steer_matrix(a, b);
    R3 r{};
    const float p[3] = {1, -1, -1};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i * 3 + j] = s.m[i * 3 + j] * p[i] * p[j];
    return r;
}
// The words (a, b) that make the steered camera look along `f` (a direction in the anchor frame, OpenXR axes: x right, y up, -z forward).
inline void steer_from_forward(const float f[3], float &a, float &b) {
    const float gx = f[0], gy = -f[1], gz = -f[2];   // game view axes (x right, y down, z forward)
    const float sb = std::fmax(-1.0f, std::fmin(1.0f, kPitchSign * gy / std::fmax(1e-6f, std::sqrt(gx * gx + gy * gy + gz * gz))));
    b = std::asin(sb);
    a = std::atan2(-gx, gz);
}

// ---- quaternions (x, y, z, w)
struct Q4 { float x, y, z, w; };
inline Q4 q_mul(const Q4 &a, const Q4 &b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Q4 q_conj(const Q4 &a) { return {-a.x, -a.y, -a.z, a.w}; }
inline Q4 q_norm(Q4 q) {
    const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n > 1e-9f) q.x /= n, q.y /= n, q.z /= n, q.w /= n;
    else q = {0, 0, 0, 1};
    return q;
}
inline void q_rotate(const Q4 &q, const float v[3], float o[3]) {   // q * v * q^-1
    const float tx = 2 * (q.y * v[2] - q.z * v[1]), ty = 2 * (q.z * v[0] - q.x * v[2]), tz = 2 * (q.x * v[1] - q.y * v[0]);
    o[0] = v[0] + q.w * tx + (q.y * tz - q.z * ty);
    o[1] = v[1] + q.w * ty + (q.z * tx - q.x * tz);
    o[2] = v[2] + q.w * tz + (q.x * ty - q.y * tx);
}
inline Q4 q_from_axis_angle(const float w[3], float angle_scale) {   // rotation vector w * angle_scale (radians)
    const float rx = w[0] * angle_scale, ry = w[1] * angle_scale, rz = w[2] * angle_scale;
    const float ang = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (ang < 1e-9f) return {0, 0, 0, 1};
    const float h = 0.5f * ang, k = std::sin(h) / ang;
    return {rx * k, ry * k, rz * k, std::cos(h)};
}
// angular velocity (world frame, rad/s) that takes q0 to q1 in dt seconds
inline void q_omega(const Q4 &q0, const Q4 &q1, float dt, float w[3]) {
    Q4 d = q_mul(q1, q_conj(q0));
    if (d.w < 0) d = {-d.x, -d.y, -d.z, -d.w};
    const float s = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (s < 1e-9f || dt <= 0) { w[0] = w[1] = w[2] = 0; return; }
    const float ang = 2 * std::atan2(s, d.w), k = ang / s / dt;
    w[0] = d.x * k, w[1] = d.y * k, w[2] = d.z * k;
}

// The newest head orientation the XR thread (or the offscreen fake head) offers to the steering. q = orientation of the head (view space,
// forward = -z) in the headset's LOCAL space at host time host_ns + 0 (it is already a prediction: `lead_ms` ahead of the moment it was made);
// omega = angular velocity (rad/s, LOCAL frame); ref_yaw = the recentre yaw (anchor-from-local, radians, as in vr_render.cpp recentre()).
struct HeadSample {
    bool valid = false;
    Q4 q{0, 0, 0, 1};
    float omega[3] = {0, 0, 0};
    std::int64_t host_ns = 0;   // steady_clock ns when the sample was made
    float ref_yaw = 0;
    bool still = false;         // B131 (crash view 2): the steering direction is turned by still_dt (D^T, anchor axes, row-major) before the words are made: the game draws what the frozen view looks at
    float still_dt[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    float lead_ms = 0;          // how far ahead of host_ns the pose is meant to be (target time of the prediction)
};

}  // namespace skyovr
#endif

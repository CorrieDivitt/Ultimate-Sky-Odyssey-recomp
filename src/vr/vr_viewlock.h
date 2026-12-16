// Sky Odyssey VR, B25: first-person horizon lock / pitch lock (docs\VIEW_LOCK.md). Pure math, no game or OpenXR / Vulkan: the bridge (runs on the EE thread at every flight-loop camera
// build) feeds it the game camera's un-steered view matrix and gets back the rotation R that takes the plane camera's frame to the player's "locked" base frame.
//
// Frames. Game world: x, z horizontal, y DOWN. The view matrix M (rows 0..2 = its 3x3 part; v_view = v_world * M) has the camera axes as COLUMNS: right = M[:,0], down = M[:,1], forward = M[:,2]
// (world vectors). The plane camera is the aircraft's attitude (first person). A locked base frame B has the same axes (right, down, forward) but with the plane's roll and / or pitch taken out.
// The renderer draws the world in B: a world vector's coordinates in the plane camera frame are V_a, in B they are V_L = B^T P V_a, so R_game = B^T P (identity with no lock).
//
// The four base frames (all share the plane's position = the seat; only the orientation changes):
//   P (no lock)        the plane's own attitude
//   H (horizon lock)   forward = the plane's forward; up = `ub`, a state vector that follows the plane's forward by parallel transport and is eased (<= rate deg/s) to the world's up
//   K (pitch lock)     forward = the horizontal heading `psi` (state); up = world up rolled about it by the plane's roll rho (the angle about the forward axis from `ub` to the plane's up)
//   Y (both)           forward = the heading, up = world up
// The two lock amounts (a_h, a_p in 0..1, eased over `ease_s`) blend the four frames as slerp(slerp(P, H, s_h), slerp(K, Y, s_h), s_p) with s = smoothstep(a): both amounts 0 give exactly P.
//
// Near vertical flight (|forward.y| > hold, 64 deg) the heading and `ub` are not defined from the forward vector: they are HELD (ub keeps being transported with the forward direction), then eased back
// at <= rate deg/s once the forward vector is below hold again. The heading of the forward vector flips by half a turn over the top of a loop; the held heading does not, so the view does not spin: after
// the top it eases the half turn at the limited rate (pitch lock: the heading; horizon lock: the roll about the forward axis). A fully unlocked view (amounts 0) follows exactly, with no limit.
#ifndef SKYO_VR_VIEWLOCK_H
#define SKYO_VR_VIEWLOCK_H

#include <cmath>
#include <cstdint>

namespace skyovr {
namespace vl {

struct V { double x = 0, y = 0, z = 0; };
inline V add(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V sub(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V mul(V a, double s) { return {a.x * s, a.y * s, a.z * s}; }
inline double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(V a) { return std::sqrt(dot(a, a)); }
inline V nrm(V a, V fallback = {0, 0, 1}) { const double l = len(a); return l > 1e-12 ? mul(a, 1.0 / l) : fallback; }
inline V rot(V v, V ax, double a) {   // Rodrigues, right-handed about the unit vector ax
    const double c = std::cos(a), s = std::sin(a);
    return add(add(mul(v, c), mul(cross(ax, v), s)), mul(ax, dot(ax, v) * (1.0 - c)));
}
inline double ang(V ax, V a, V b) { return std::atan2(dot(ax, cross(a, b)), dot(a, b)); }   // signed angle about ax from a to b (both perpendicular to ax)
inline double wrap(double a) { const double pi = 3.14159265358979323846; while (a > pi) a -= 2 * pi; while (a < -pi) a += 2 * pi; return a; }
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

struct Fr { V r, d, f; };   // right, down, forward (world, game axes)
inline Fr make_frame(V f, V up) {
    f = nrm(f);
    V u = sub(up, mul(f, dot(up, f)));
    u = nrm(u, {0, -1, 0});
    const V d = mul(u, -1.0);
    const V r = nrm(cross(d, f), {1, 0, 0});
    return {r, cross(f, r), f};
}
struct Q { double w = 1, x = 0, y = 0, z = 0; };
inline Q q_from_frame(const Fr &F) {   // rotation matrix with columns r, d, f
    const double m00 = F.r.x, m01 = F.d.x, m02 = F.f.x, m10 = F.r.y, m11 = F.d.y, m12 = F.f.y, m20 = F.r.z, m21 = F.d.z, m22 = F.f.z;
    Q q;
    const double tr = m00 + m11 + m22;
    if (tr > 0) {
        const double s = std::sqrt(tr + 1.0) * 2;
        q = {0.25 * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s};
    } else if (m00 > m11 && m00 > m22) {
        const double s = std::sqrt(1.0 + m00 - m11 - m22) * 2;
        q = {(m21 - m12) / s, 0.25 * s, (m01 + m10) / s, (m02 + m20) / s};
    } else if (m11 > m22) {
        const double s = std::sqrt(1.0 + m11 - m00 - m22) * 2;
        q = {(m02 - m20) / s, (m01 + m10) / s, 0.25 * s, (m12 + m21) / s};
    } else {
        const double s = std::sqrt(1.0 + m22 - m00 - m11) * 2;
        q = {(m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25 * s};
    }
    const double n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    return {q.w / n, q.x / n, q.y / n, q.z / n};
}
inline Fr frame_from_q(const Q &q) {
    const double w = q.w, x = q.x, y = q.y, z = q.z;
    const double m00 = 1 - 2 * (y * y + z * z), m01 = 2 * (x * y - z * w), m02 = 2 * (x * z + y * w);
    const double m10 = 2 * (x * y + z * w), m11 = 1 - 2 * (x * x + z * z), m12 = 2 * (y * z - x * w);
    const double m20 = 2 * (x * z - y * w), m21 = 2 * (y * z + x * w), m22 = 1 - 2 * (x * x + y * y);
    return {{m00, m10, m20}, {m01, m11, m21}, {m02, m12, m22}};
}
inline Q slerp(Q a, const Q &b, double t) {
    double c = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    Q bb = b;
    if (c < 0) c = -c, bb = {-b.w, -b.x, -b.y, -b.z};
    double k0 = 1 - t, k1 = t;
    if (c < 0.9995) {
        const double th = std::acos(c), s = std::sin(th);
        k0 = std::sin((1 - t) * th) / s, k1 = std::sin(t * th) / s;
    }
    Q r = {k0 * a.w + k1 * bb.w, k0 * a.x + k1 * bb.x, k0 * a.y + k1 * bb.y, k0 * a.z + k1 * bb.z};
    const double n = std::sqrt(r.w * r.w + r.x * r.x + r.y * r.y + r.z * r.z);
    return {r.w / n, r.x / n, r.y / n, r.z / n};
}
inline double smooth(double a) { a = clampd(a, 0.0, 1.0); return a * a * (3 - 2 * a); }

struct State {
    bool init = false;
    V ub{0, -1, 0};      // the horizon-lock up vector (unit, perpendicular to the plane's forward)
    double psi = 0;      // the pitch-lock heading: forward = (sin psi, 0, cos psi) in the world's x / z
    int sgn = 1;         // direction of the roll ease when the error is half a turn
    double a_h = 0, a_p = 0;   // eased lock amounts
};
struct Params {
    bool want_h = false, want_p = false;
    double dt = 1.0 / 60.0;
    double ease_s = 0.3;       // switching a lock on / off
    double rate_deg_s = 90.0;  // limit for the heading / roll ease (loops)
    double hold_fy = 0.9;      // |forward.y| above this (64 deg) = near vertical: hold
};
struct Result {
    double R[9];               // R_game = B^T P (row-major), identity when active == false
    bool active = false;       // some amount > 0
    double a_h = 0, a_p = 0, psi = 0;
    // for the logs, degrees: elevation of the forward axis, roll (elevation of the right axis), heading of the forward axis; plane = P, base = B
    double pl_pitch = 0, pl_roll = 0, pl_yaw = 0, b_pitch = 0, b_roll = 0, b_yaw = 0;
    bool hold = false;
};

// M = the 3x3 of the un-steered view matrix, row-major (M[i * 3 + j] = view[i * 4 + j]).
inline Result step(State &s, const double *M, const Params &p) {
    const double deg = 180.0 / 3.14159265358979323846;
    Result o;
    V f = {M[2], M[5], M[8]}, d0 = {M[1], M[4], M[7]};
    f = nrm(f);
    V d = nrm(sub(d0, mul(f, dot(d0, f))), {0, 1, 0});
    const V r = nrm(cross(d, f), {1, 0, 0});
    d = cross(f, r);
    const V upp = mul(d, -1.0), u0 = {0, -1, 0};
    const double step_a = p.rate_deg_s / deg * p.dt;
    // eased amounts
    const double ds = p.ease_s > 1e-6 ? p.dt / p.ease_s : 1.0;
    s.a_h = clampd(s.a_h + (p.want_h ? ds : -ds), 0.0, 1.0);
    s.a_p = clampd(s.a_p + (p.want_p ? ds : -ds), 0.0, 1.0);
    const bool free_mode = !p.want_h && !p.want_p && s.a_h <= 0.0 && s.a_p <= 0.0;   // nothing locked or easing: follow exactly, no limit
    o.hold = std::fabs(f.y) > p.hold_fy;
    // the horizon-lock up vector: transport with the forward direction, then the level target (outside the hold zone)
    if (!s.init) { s.init = true, s.ub = upp, s.psi = std::atan2(f.x, f.z); }
    V ub1 = sub(s.ub, mul(f, dot(s.ub, f)));
    ub1 = nrm(ub1, upp);
    if (len(sub(s.ub, mul(f, dot(s.ub, f)))) < 1e-3) ub1 = upp;
    if (!o.hold) {
        const V ut = nrm(sub(u0, mul(f, dot(u0, f))), upp);
        double e = ang(f, ub1, ut);
        if (std::fabs(e) < 2.9 && std::fabs(e) > 0.3) s.sgn = e > 0 ? 1 : -1;
        if (std::fabs(e) > 3.0) e = s.sgn * std::fabs(e);
        const double st = free_mode ? e : clampd(e, -step_a, step_a);
        s.ub = rot(ub1, f, st);
        const double pt = std::atan2(f.x, f.z);
        s.psi = free_mode ? pt : s.psi + clampd(wrap(pt - s.psi), -step_a, step_a);
    } else {
        s.ub = ub1;   // held
    }
    s.ub = nrm(sub(s.ub, mul(f, dot(s.ub, f))), upp);
    const double sh = smooth(s.a_h), sp = smooth(s.a_p);
    Fr B = {r, d, f};
    if (!free_mode) {
        const V h = {std::sin(s.psi), 0, std::cos(s.psi)};
        const double rho = ang(f, s.ub, upp);
        const Fr P = {r, d, f}, Hm = make_frame(f, s.ub), Km = make_frame(h, rot(u0, h, rho)), Ym = make_frame(h, u0);
        const Q qP = q_from_frame(P), qH = q_from_frame(Hm), qK = q_from_frame(Km), qY = q_from_frame(Ym);
        const Q qa = slerp(qP, qH, sh), qb = slerp(qK, qY, sh);
        B = frame_from_q(slerp(qa, qb, sp));
    }
    o.active = !free_mode;
    o.a_h = s.a_h, o.a_p = s.a_p, o.psi = s.psi;
    const V bc[3] = {B.r, B.d, B.f}, pc[3] = {r, d, f};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) o.R[i * 3 + j] = o.active ? dot(bc[i], pc[j]) : (i == j ? 1.0 : 0.0);
    auto el = [&](double y) { return std::asin(clampd(-y, -1.0, 1.0)) * deg; };
    o.pl_pitch = el(f.y), o.pl_roll = el(r.y), o.pl_yaw = std::atan2(f.x, f.z) * deg;
    o.b_pitch = el(B.f.y), o.b_roll = el(B.r.y), o.b_yaw = std::atan2(B.f.x, B.f.z) * deg;
    return o;
}

}  // namespace vl
}  // namespace skyovr
#endif

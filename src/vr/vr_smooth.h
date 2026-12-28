// Sky Odyssey VR: smooth world motion at the display rate (SKYO_VR_SMOOTH, docs\SMOOTH_MOTION.md). Pure header (no Vulkan, no OpenXR, no runtime): the pose history, the field clock, the
// correction D and the own-aircraft classifier, so the same code runs in the renderer and in the offline simulator (tools\smooth_sim.cpp).
//
// Idea: the game steps once per field (59.94 Hz). A mesh B (field B) is drawn in the frame of its own un-steered camera. For a display time we pick a camera sample s (a field number with a
// fraction, from a smoothed field clock) and draw the SAME newest mesh moved by D, which takes B's camera frame to the camera frame of s (the world is static, only the camera moves):
//     p_s = O_s^T * ( O_B * p_B + scale * (eye_B - eye_s) ),     D = (R = O_s^T O_B, t = scale * O_s^T (eye_B - eye_s))
// O = rotation from the anchor frame (OpenXR axes, view lock applied) to the game world axes = G * P * lock^T, G = 3x3 of the un-steered view (view_pre; v_world = G v_view), P = diag(1,-1,-1).
#ifndef SKYO_VR_SMOOTH_H
#define SKYO_VR_SMOOTH_H

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace skyovr {
namespace smooth {

constexpr double kFieldNs = 1.0e9 * 1001.0 / 60000.0;   // one NTSC field, 16.6833 ms

enum Snap : std::uint32_t {
    kSnapMode = 1, kSnapFlight = 2, kSnapLock = 4, kSnapSeat = 8, kSnapScale = 16, kSnapGap = 32, kSnapJump = 64, kSnapReuse = 128, kSnapInvalid = 256, kSnapClock = 512, kSnapNoOwn = 1024, kSnapOwnJump = 2048,
};
inline const char *snap_name(std::uint32_t bit) {
    switch (bit) {
        case kSnapMode: return "mode/view";
        case kSnapFlight: return "flight start/end/pause";
        case kSnapLock: return "view lock";
        case kSnapSeat: return "seat";
        case kSnapScale: return "scale";
        case kSnapGap: return "field gap";
        case kSnapJump: return "camera jump";
        case kSnapReuse: return "eye reused";
        case kSnapInvalid: return "no camera data";
        case kSnapClock: return "clock resync";
        case kSnapNoOwn: return "own aircraft not drawn / no pose (crash)";
        case kSnapOwnJump: return "aircraft jump (respawn)";
        default: return "?";
    }
}

// ---- 3x3 (row-major, double) and quaternions (x, y, z, w)
struct M3 { double m[9]; };
struct Qd { double x, y, z, w; };
inline M3 m3_identity() { return {{1, 0, 0, 0, 1, 0, 0, 0, 1}}; }
inline M3 m3_mul(const M3 &a, const M3 &b) {
    M3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i * 3 + j] = a.m[i * 3 + 0] * b.m[0 * 3 + j] + a.m[i * 3 + 1] * b.m[1 * 3 + j] + a.m[i * 3 + 2] * b.m[2 * 3 + j];
    return r;
}
inline M3 m3_t(const M3 &a) {
    M3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i * 3 + j] = a.m[j * 3 + i];
    return r;
}
inline void m3_vec(const M3 &a, const double v[3], double o[3]) {
    for (int i = 0; i < 3; ++i) o[i] = a.m[i * 3] * v[0] + a.m[i * 3 + 1] * v[1] + a.m[i * 3 + 2] * v[2];
}
inline Qd q_conj(const Qd &a) { return {-a.x, -a.y, -a.z, a.w}; }
inline Qd q_mul(const Qd &a, const Qd &b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Qd q_unit(Qd q) {
    const double n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (n < 1e-12) return {0, 0, 0, 1};
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}
inline Qd q_from_m3(const M3 &r) {
    const double *m = r.m;
    const double tr = m[0] + m[4] + m[8];
    Qd q;
    if (tr > 0) { const double s = std::sqrt(tr + 1.0) * 2; q = {(m[7] - m[5]) / s, (m[2] - m[6]) / s, (m[3] - m[1]) / s, 0.25 * s}; }
    else if (m[0] > m[4] && m[0] > m[8]) { const double s = std::sqrt(1.0 + m[0] - m[4] - m[8]) * 2; q = {0.25 * s, (m[1] + m[3]) / s, (m[2] + m[6]) / s, (m[7] - m[5]) / s}; }
    else if (m[4] > m[8]) { const double s = std::sqrt(1.0 + m[4] - m[0] - m[8]) * 2; q = {(m[1] + m[3]) / s, 0.25 * s, (m[5] + m[7]) / s, (m[2] - m[6]) / s}; }
    else { const double s = std::sqrt(1.0 + m[8] - m[0] - m[4]) * 2; q = {(m[2] + m[6]) / s, (m[5] + m[7]) / s, 0.25 * s, (m[3] - m[1]) / s}; }
    return q_unit(q);
}
inline M3 m3_from_q(const Qd &q) {
    const double x = q.x, y = q.y, z = q.z, w = q.w;
    return {{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}};
}
// qa * (qa^-1 qb)^r : r = 0 -> qa, r = 1 -> qb, r > 1 extrapolates (body-frame constant angular velocity)
inline Qd q_step(const Qd &qa, const Qd &qb, double r) {
    Qd d = q_mul(q_conj(qa), qb);
    if (d.w < 0) d = {-d.x, -d.y, -d.z, -d.w};
    const double s = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    if (s < 1e-12) return qa;
    const double ang = 2 * std::atan2(s, d.w) * r, k = std::sin(ang * 0.5) / s;
    return q_unit(q_mul(qa, Qd{d.x * k, d.y * k, d.z * k, std::cos(ang * 0.5)}));
}
inline double m3_angle_deg(const M3 &a, const M3 &b) {   // rotation angle between two orientations
    const M3 d = m3_mul(m3_t(a), b);
    const double c = std::fmax(-1.0, std::fmin(1.0, (d.m[0] + d.m[4] + d.m[8] - 1.0) * 0.5));
    return std::acos(c) * 57.29577951308232;
}

// SKYO_VR_SMOOTH_OUTSIDE (docs\SMOOTH_OUTSIDE.md): smooth motion in the outside camera views (modes 0, 1, 3: chase and the others). Default 0; skyo_flat3 sets 1. Live: Shift + F6.
inline std::atomic<int> &outside_atomic() {
    static std::atomic<int> m{[] { const char *v = std::getenv("SKYO_VR_SMOOTH_OUTSIDE"); return (v && *v && !(v[0] == '0' && !v[1])) ? 1 : 0; }()};
    return m;
}
inline bool outside_on() { return outside_atomic().load(std::memory_order_relaxed) != 0; }
// B74 (vr_sports.h SKYO_SPORTS_NOSMOOTH, flat only): set while the Sports Model flies: the outside views are then not smoothed (flat smoothing drew the craft out of shot in a Sports pitch)
inline std::atomic<bool> &sports_no_outside() { static std::atomic<bool> b{false}; return b; }
inline bool outside_active() { return outside_on() && !sports_no_outside().load(std::memory_order_relaxed); }

// ---- one camera sample (one per field, pushed by the runtime thread)
struct PoseIn {                 // what the bridge reads from the camera record of a field
    bool ok = false;            // view_pre, lock and the eye are valid
    std::uint32_t mode = 0;
    bool flight = true;
    bool lock_on = false;
    bool eye_reused = false;
    double eye[3] = {};         // game metres (world axes)
    double scale = 1.0;         // metres per game unit
    float seat_fwd = 0, seat_up = 0;
    float view_pre[16] = {};    // un-steered game view, row-vector convention
    float lock_r[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    // outside views (SKYO_VR_SMOOTH_OUTSIDE, docs\SMOOTH_OUTSIDE.md): the own aircraft's pose read at the SAME vblank as the camera (position 0x457240 / 248 / 250, game metres, Y down; attitude 0x4572C0, rows side, down, nose in world axes)
    bool own_ok = false;
    double own_pos[3] = {};
    float own_att[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
};
struct Pose {
    std::uint64_t field = ~0ull;
    bool ok = false;
    std::uint32_t snap = 0;      // discontinuity between the previous pushed pose and this one (Snap bits)
    std::uint32_t mode = 0;
    bool flight = false, lock_on = false, reused = false;
    double arrival_ns = 0;
    double eye[3] = {};
    double scale = 1.0;
    float seat_fwd = 0, seat_up = 0;
    M3 O = m3_identity();        // anchor frame (OpenXR axes, lock applied) -> game world axes
    M3 GP = m3_identity();       // B303: the same without the view lock (the plane camera's frame -> game world axes)
    bool own_ok = false;         // the own aircraft's pose of this field
    double apos[3] = {};         // game metres, world axes (Y down)
    M3 Ra = m3_identity();       // aircraft body -> world axes (columns: side, down, nose)
    bool eligible() const { return ok && flight && (mode == 2 || (outside_on() && !sports_no_outside().load(std::memory_order_relaxed) && mode <= 3 && own_ok)); }
};
// B66: a bigger "cut" distance while the Sports Model flies (set by vr_sports.h; 0 = none): at 800 m/s one field moves 13.3 m, over the 8 m cut. Other aircraft never set it.
inline std::atomic<double> &jump_extra() { static std::atomic<double> a{0.0}; return a; }
inline M3 gp_from(const PoseIn &in) {   // the un-steered camera without the view lock: G * P
    M3 G;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) G.m[i * 3 + j] = in.view_pre[i * 4 + j];
    const double p[3] = {1, -1, -1};
    M3 GP = G;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) GP.m[i * 3 + j] = G.m[i * 3 + j] * p[j];
    return GP;
}
inline M3 o_from(const PoseIn &in) {
    const M3 GP = gp_from(in);
    if (!in.lock_on) return GP;
    M3 lk;
    for (int i = 0; i < 9; ++i) lk.m[i] = in.lock_r[i];
    return m3_mul(GP, m3_t(lk));
}

struct Config {
    // The sample time is taken from the field clock at (predicted display time - lead_ms) = the moment the frame is rendered, so the runtime's own display latency never eats the margin:
    //   mode 1: sample = render time - one field - margin_ms   (a newer field has always arrived, unless a field is later than the margin)
    //   mode 2: sample = render time                           (the newest field plus the part of a field since it arrived, extrapolated)
    double margin_ms = 4.0;        // mode 1 allowance for late fields (SKYO_VR_SMOOTH_MARGIN_MS)
    double lead_ms = 8.0;          // predicted display time - now, measured by the renderer every frame (SKYO_VR_SMOOTH_DPRED_MS in the offscreen loop)
    double max_extrap_fields = 1.6;
    double jump_deg = 10.0, jump_m = 8.0;    // between two fields: a bigger camera move is a cut
    double seat_eps_m = 0.01;
};

struct Stats {                  // per second, read and cleared by the renderer's log
    std::uint32_t frames = 0, active = 0, snaps = 0, hits = 0, inactive = 0, no_data = 0;
    std::uint32_t reasons[12] = {};
    double phi_lag_sum = 0, phi_lag_max = 0;   // newest field - sample, in fields
    std::uint64_t pushed = 0, resyncs = 0;
};

inline const char *env_str0(const char *n) { const char *v = std::getenv(n); return v && *v ? v : nullptr; }
inline bool adapt_on_fn() { static const bool on = [] { const char *v = env_str0("SKYO_VR_SMOOTH_ADAPT"); return v && !(v[0] == '0' && !v[1]); }(); return on; }

// B303 SKYO_VR_SMOOTH_LOCK (default on; 0 = the cockpit is turned by the newest game field's lock, as before)
inline bool lock_turn_on() { static const bool on = [] { const char *v = env_str0("SKYO_VR_SMOOTH_LOCK"); return !(v && v[0] == '0' && !v[1]); }(); return on; }

// ---- SKYO_VR_SMOOTH_TRACE=<file> (test only): one line per pushed field pose (P ...) and one per presented picture (F ...); the evenness proof is computed from it (docs\SMOOTH_OUTSIDE.md)
inline std::FILE *trace_file() {
    static std::FILE *f = [] { const char *p = std::getenv("SKYO_VR_SMOOTH_TRACE"); return p && *p ? std::fopen(p, "w") : nullptr; }();
    return f;
}
inline std::mutex &trace_mutex() { static std::mutex m; return m; }
inline void trace_pose(const Pose &p) {
    std::FILE *f = trace_file();
    if (!f) return;
    std::lock_guard<std::mutex> l(trace_mutex());
    std::fprintf(f, "P %llu %.0f %u %d %d %u %.9g %.9g %.9g %.9g", static_cast<unsigned long long>(p.field), p.arrival_ns, p.mode, p.flight ? 1 : 0, p.own_ok ? 1 : 0, p.snap, p.scale, p.eye[0], p.eye[1], p.eye[2]);
    for (int i = 0; i < 9; ++i) std::fprintf(f, " %.9g", p.O.m[i]);
    for (int i = 0; i < 3; ++i) std::fprintf(f, " %.9g", p.apos[i]);
    for (int i = 0; i < 9; ++i) std::fprintf(f, " %.9g", p.Ra.m[i]);
    std::fprintf(f, "\n");
}

class History {
public:
    static constexpr int kN = 64;
    void push(std::uint64_t field, double arrival_ns, const PoseIn &in, const Config &cfg) {
        std::lock_guard<std::mutex> l(m_);
        Pose p;
        p.field = field, p.ok = in.ok, p.mode = in.mode, p.flight = in.flight, p.lock_on = in.lock_on, p.reused = in.eye_reused, p.arrival_ns = arrival_ns;
        p.eye[0] = in.eye[0], p.eye[1] = in.eye[1], p.eye[2] = in.eye[2], p.scale = in.scale, p.seat_fwd = in.seat_fwd, p.seat_up = in.seat_up;
        if (in.ok) p.O = o_from(in), p.GP = gp_from(in);
        if (in.own_ok) {
            p.own_ok = true;
            for (int i = 0; i < 3; ++i) p.apos[i] = in.own_pos[i];
            M3 A;
            for (int i = 0; i < 9; ++i) A.m[i] = in.own_att[i];
            p.Ra = m3_t(A);
        }
        std::uint32_t s = 0;
        const double jump_m = std::max(cfg.jump_m, jump_extra().load(std::memory_order_relaxed));   // B66
        if (!in.ok) s |= kSnapInvalid;
        if (in.ok && !in.own_ok && p.mode <= 3 && p.mode != 2 && p.flight) s |= kSnapNoOwn;   // an outside view needs the aircraft's pose
        if (in.eye_reused) s |= kSnapReuse;
        if (have_last_) {
            if (field != last_.field + 1) s |= kSnapGap;
            if (last_.reused) s |= kSnapReuse;
            if (!last_.ok) s |= kSnapInvalid;
            if (p.mode != last_.mode) s |= kSnapMode;
            if (p.flight != last_.flight) s |= kSnapFlight;
            if (p.lock_on != last_.lock_on) s |= kSnapLock;
            if (std::fabs(p.scale - last_.scale) > 1e-4 * last_.scale) s |= kSnapScale;
            if (std::fabs(p.seat_fwd - last_.seat_fwd) > cfg.seat_eps_m || std::fabs(p.seat_up - last_.seat_up) > cfg.seat_eps_m) s |= kSnapSeat;
            if (p.ok && last_.ok) {
                const double dx = p.eye[0] - last_.eye[0], dy = p.eye[1] - last_.eye[1], dz = p.eye[2] - last_.eye[2];
                if (std::sqrt(dx * dx + dy * dy + dz * dz) > jump_m || m3_angle_deg(last_.O, p.O) > cfg.jump_deg) s |= kSnapJump;
            }
            if (p.mode != 2 && last_.mode != 2 && p.own_ok && last_.own_ok) {   // outside views only: the first-person method does not use the aircraft's pose
                const double dx = p.apos[0] - last_.apos[0], dy = p.apos[1] - last_.apos[1], dz = p.apos[2] - last_.apos[2];
                if (std::sqrt(dx * dx + dy * dy + dz * dz) > jump_m || m3_angle_deg(last_.Ra, p.Ra) > cfg.jump_deg) s |= kSnapOwnJump;
            }
        }
        p.snap = s;
        // field clock: offset = arrival - field * period, low-passed; a stall or a long gap re-seeds it
        const double o = arrival_ns - static_cast<double>(field) * kFieldNs;
        const bool fit_on = adapt_on_fn();
        if (!clock_init_ || (s & kSnapGap) || std::fabs(o - off_ns_) > 3.0 * kFieldNs) {
            if (clock_init_) { ++resyncs_; p.snap |= kSnapClock; }
            off_ns_ = o, clock_init_ = true;
            fit_n_ = 0, fit_head_ = 0, fit_ok_ = false, fit_ref_ = field;
        } else {
            double dev = o - off_ns_;
            if (fit_on && fit_ok_) dev = arrival_ns - (fit_a_ + fit_b_ * static_cast<double>(field - fit_ref_));   // against the fitted clock when there is one
            var_ns2_ += 0.02 * (dev * dev - var_ns2_);   // arrival jitter around the smoothed clock (the adaptive margin)
            off_ns_ += 0.03 * (o - off_ns_);
        }
        if (fit_on) {   // SKYO_VR_SMOOTH_ADAPT: a straight line through the last kFit arrivals (arrival = a + b * (field - ref)): follows a game that runs a little fast or slow (the sound queue steers it by up to 1 %), which the fixed-period offset above lags behind
            const int i = fit_n_ < kFit ? fit_n_++ : fit_head_;
            fit_f_[i] = static_cast<double>(field - fit_ref_), fit_t_[i] = arrival_ns;
            if (fit_n_ == kFit) fit_head_ = (i + 1) % kFit;
            if (fit_n_ >= 16) {
                double sf = 0, st = 0, sff = 0, sft = 0;
                for (int k = 0; k < fit_n_; ++k) sf += fit_f_[k], st += fit_t_[k], sff += fit_f_[k] * fit_f_[k], sft += fit_f_[k] * fit_t_[k];
                const double n = fit_n_, den = n * sff - sf * sf;
                if (den > 1e-9) {
                    fit_b_ = (n * sft - sf * st) / den, fit_a_ = (st - fit_b_ * sf) / n;
                    fit_ok_ = fit_b_ > 0.9 * kFieldNs && fit_b_ < 1.1 * kFieldNs;
                }
            }
        }
        ring_[field % kN] = p;
        last_ = p, have_last_ = true, newest_ = field, ++pushed_;
        trace_pose(p);
    }
    bool get(std::uint64_t field, Pose &out) const {
        std::lock_guard<std::mutex> l(m_);
        const Pose &p = ring_[field % kN];
        if (p.field != field) return false;
        out = p;
        return true;
    }
    bool newest(Pose &out) const {
        std::lock_guard<std::mutex> l(m_);
        if (!have_last_) return false;
        out = ring_[newest_ % kN];
        return true;
    }
    // continuous field coordinate at a steady-clock time (ns): the field that has just arrived at that time, plus the fraction since
    bool field_at(double t_ns, double &phi) const {
        std::lock_guard<std::mutex> l(m_);
        if (!clock_init_) return false;
        if (adapt_on_fn() && fit_ok_) phi = static_cast<double>(fit_ref_) + (t_ns - fit_a_) / fit_b_;
        else phi = (t_ns - off_ns_) / kFieldNs;
        return true;
    }
    double jitter_ms() const { std::lock_guard<std::mutex> l(m_); return std::sqrt(var_ns2_) / 1e6; }   // rms of (arrival - smoothed field clock), ms
    std::uint64_t pushed() const { std::lock_guard<std::mutex> l(m_); return pushed_; }
    std::uint64_t resyncs() const { std::lock_guard<std::mutex> l(m_); return resyncs_; }
    void clear() { std::lock_guard<std::mutex> l(m_); have_last_ = false, clock_init_ = false; for (Pose &p : ring_) p = Pose{}; }

private:
    mutable std::mutex m_;
    std::array<Pose, kN> ring_{};
    Pose last_;
    bool have_last_ = false, clock_init_ = false;
    static constexpr int kFit = 48;
    double fit_f_[kFit] = {}, fit_t_[kFit] = {};
    int fit_n_ = 0, fit_head_ = 0;
    bool fit_ok_ = false;
    double fit_a_ = 0, fit_b_ = kFieldNs;
    std::uint64_t fit_ref_ = 0;
    double off_ns_ = 0, var_ns2_ = 4.0e12;   // (2 ms)^2 to start with
    std::uint64_t newest_ = 0, pushed_ = 0, resyncs_ = 0;
};

struct Result {
    bool active = false;        // D is valid (else: draw the mesh as it is)
    bool hit = false;           // the sample time had no data (clamped)
    std::uint32_t reason = 0;   // Snap bit when inactive because of a snap; 0 otherwise
    int why = 0;                // 0 ok, 1 off, 2 not first person / no data for the mesh, 3 no clock
    double phi = 0;             // sample field coordinate
    double newest = 0;          // newest field in the history
    M3 R = m3_identity();       // p_s = R p_B + t (metres, anchor frame)
    double t[3] = {};
    // outside views (docs\SMOOTH_OUTSIDE.md): the same for the own aircraft (and what is attached to it), and for the shadow (the aircraft's horizontal move only)
    bool own_pose = false;      // Rown / town / tsh are valid (outside views); in first person the own aircraft stays in the camera frame (no correction)
    M3 Rown = m3_identity();
    double town[3] = {};
    double tsh[3] = {};
    double ttr[3] = {};          // the wing-tip trails: the camera's correction plus the aircraft's whole move, no rotation
    double ang_own_deg = 0;     // rotation angle of Rown against the world's R (diagnostic)
    // B303 (SKYO_VR_SMOOTH_LOCK): first person with the view lock: the cockpit and the dash are turned by the lock of the sample time, not of the mesh's field
    bool lock_pose = false;     // Rlock is valid
    M3 Rlock = m3_identity();   // anchor frame: the mesh field's lock -> the lock at the sample time (rotation about the eye)
};

// One sample of the camera and of the own aircraft at a field coordinate
struct Samp {
    M3 O = m3_identity();
    M3 GP = m3_identity();
    double eye[3] = {};
    bool aok = false;
    double apos[3] = {};
    M3 Ra = m3_identity();
};
inline void mix_pose(const Pose &pa, const Pose &pb, double r, Samp &o) {   // r = 0 -> pa, 1 -> pb, > 1 extrapolates
    o.O = m3_from_q(q_step(q_from_m3(pa.O), q_from_m3(pb.O), r));
    o.GP = m3_from_q(q_step(q_from_m3(pa.GP), q_from_m3(pb.GP), r));
    for (int i = 0; i < 3; ++i) o.eye[i] = pa.eye[i] + r * (pb.eye[i] - pa.eye[i]);
    o.aok = pa.own_ok && pb.own_ok;
    if (o.aok) {
        o.Ra = m3_from_q(q_step(q_from_m3(pa.Ra), q_from_m3(pb.Ra), r));
        for (int i = 0; i < 3; ++i) o.apos[i] = pa.apos[i] + r * (pb.apos[i] - pa.apos[i]);
    }
}
inline void pose_samp(const Pose &p, Samp &o) {
    o.O = p.O;
    o.GP = p.GP;
    std::memcpy(o.eye, p.eye, sizeof o.eye);
    o.aok = p.own_ok;
    if (p.own_ok) o.Ra = p.Ra, std::memcpy(o.apos, p.apos, sizeof o.apos);
}

// The sample pose at field coordinate phi (interpolated between fields, or extrapolated from the last two when phi is past the newest). false: no usable data; *snap = the reason.
inline bool sample_pose(const History &h, double phi, const Pose &newest, const Config &cfg, bool allow_extrap, Samp &S, bool &hit, std::uint32_t &snap) {
    const double nf = static_cast<double>(newest.field);
    hit = false, snap = 0;
    if (phi > nf) {
        const double r = phi - nf;
        if (!allow_extrap) { hit = true; phi = nf; }
        else if (r > cfg.max_extrap_fields) { hit = true; phi = nf + cfg.max_extrap_fields; }
    }
    if (phi >= nf) {   // at or beyond the newest field: extrapolate from the last two
        Pose pa;
        if (!h.get(newest.field - 1, pa)) { if (phi > nf) { snap = kSnapGap; return false; } pose_samp(newest, S); return true; }
        if (phi > nf) {
            if (newest.snap || !pa.ok || !newest.ok) { snap = newest.snap ? newest.snap : kSnapInvalid; return false; }
            mix_pose(pa, newest, phi - nf + 1.0, S);   // pa -> newest is r = 1
            return true;
        }
        pose_samp(newest, S);
        return true;
    }
    const std::uint64_t A = static_cast<std::uint64_t>(std::floor(phi));
    const double r = phi - static_cast<double>(A);
    Pose pa, pb;
    if (!h.get(A, pa) || !h.get(A + 1, pb)) { snap = kSnapGap; hit = true; return false; }
    if (!pa.ok || !pb.ok) { snap = kSnapInvalid; return false; }
    if (pb.snap) { snap = pb.snap; return false; }
    if (!pa.eligible() || !pb.eligible()) { snap = kSnapMode; return false; }
    mix_pose(pa, pb, r, S);
    return true;
}

// The correction for mesh `mesh_field` drawn at the sample field coordinate phi (mode 2 may extrapolate past the newest field). phi < 0 is not used here; see solve().
inline Result solve_at(const History &h, int mode, std::uint64_t mesh_field, double phi, const Config &cfg) {
    Result res;
    Pose B, nf;
    if (!h.get(mesh_field, B) || !h.newest(nf) || !B.eligible() || !nf.eligible()) { res.why = 2; return res; }
    res.newest = static_cast<double>(nf.field);
    // the history is only trusted from the newest field backwards; a sample older than the ring is a hit
    if (phi < res.newest - (History::kN - 4)) { res.hit = true, res.reason = kSnapGap; res.phi = res.newest; return res; }
    Samp S;
    std::uint32_t snap = 0;
    bool hit = false;
    const bool ok = sample_pose(h, phi, nf, cfg, mode == 2, S, hit, snap);
    res.hit = hit;
    res.phi = std::min(phi, res.newest + (mode == 2 ? cfg.max_extrap_fields : 0.0));
    if (!ok) { res.reason = snap; return res; }
    const M3 Ost = m3_t(S.O);
    res.R = m3_mul(Ost, B.O);
    const double d[3] = {(B.eye[0] - S.eye[0]) * B.scale, (B.eye[1] - S.eye[1]) * B.scale, (B.eye[2] - S.eye[2]) * B.scale};
    m3_vec(Ost, d, res.t);
    if (B.mode == 2 && B.lock_on && lock_turn_on()) {   // B303: O_s^T GP_s GP_B^T O_B (the outside views' formula with the camera's attitude in place of the aircraft's)
        res.Rlock = m3_mul(m3_mul(Ost, S.GP), m3_mul(m3_t(B.GP), B.O));
        res.lock_pose = true;
    }
    if (B.mode != 2) {   // outside views: the aircraft moves by its own pose, the shadow by its horizontal move
        if (!S.aok || !B.own_ok) { res.reason = kSnapNoOwn; return res; }
        const M3 Rrel = m3_mul(S.Ra, m3_t(B.Ra));   // R_s R_B^T
        res.Rown = m3_mul(Ost, m3_mul(Rrel, B.O));
        double w1[3] = {(S.apos[0] - S.eye[0]) * B.scale, (S.apos[1] - S.eye[1]) * B.scale, (S.apos[2] - S.eye[2]) * B.scale};
        const double xb[3] = {(B.eye[0] - B.apos[0]) * B.scale, (B.eye[1] - B.apos[1]) * B.scale, (B.eye[2] - B.apos[2]) * B.scale};
        double w2[3];
        m3_vec(Rrel, xb, w2);
        const double sum[3] = {w1[0] + w2[0], w1[1] + w2[1], w1[2] + w2[2]};
        m3_vec(Ost, sum, res.town);
        const double dsh[3] = {d[0] + (S.apos[0] - B.apos[0]) * B.scale, d[1], d[2] + (S.apos[2] - B.apos[2]) * B.scale};   // world axes: y is down; only x and z of the aircraft's move
        m3_vec(Ost, dsh, res.tsh);
        const double dtr[3] = {d[0] + (S.apos[0] - B.apos[0]) * B.scale, d[1] + (S.apos[1] - B.apos[1]) * B.scale, d[2] + (S.apos[2] - B.apos[2]) * B.scale};
        m3_vec(Ost, dtr, res.ttr);
        res.own_pose = true;
        res.ang_own_deg = m3_angle_deg(res.R, res.Rown);
    }
    res.active = true;
    return res;
}

// mode 1 = interpolate (one field + margin behind the render time), 2 = extrapolate (at the render time). t_display_ns: predicted display time in the steady clock; cfg.lead_ms: display time - render time.
inline Result solve(const History &h, int mode, std::uint64_t mesh_field, double t_display_ns, const Config &cfg) {
    if (mode != 1 && mode != 2) { Result r; r.why = 1; return r; }
    double phi;
    const double lag_ns = cfg.lead_ms * 1e6 + (mode == 1 ? kFieldNs + cfg.margin_ms * 1e6 : 0.0);
    if (!h.field_at(t_display_ns - lag_ns, phi)) { Result r; r.why = 3; return r; }
    return solve_at(h, mode, mesh_field, phi, cfg);
}

// ---- own aircraft (docs\SMOOTH_MOTION.md, docs\OWN_PLANE.md): the rule is the DRAW SOURCE, not the geometry. The runtime tags each prim whose pool entry belongs to the player's actor 0x457230 (byte +124 of the
// 248-byte record, set by the clone's own-aircraft hook); the mesh builder puts those prims into their own draws, which never get the correction D. This one function is the classifier.
inline bool own_prim(const std::uint8_t *record) { return (record[124] & 1u) != 0; }

// ---- settings
inline const char *env_str(const char *n) { const char *v = std::getenv(n); return v && *v ? v : nullptr; }
inline double env_d(const char *n, double dflt) { const char *v = env_str(n); return v ? std::atof(v) : dflt; }
inline Config config_from_env() {
    Config c;
    c.margin_ms = env_d("SKYO_VR_SMOOTH_MARGIN_MS", c.margin_ms);
    return c;
}
inline std::atomic<int> &mode_atomic() {   // 0 off, 1 interpolate, 2 extrapolate; compiled default 0
    static std::atomic<int> m{[] { const char *v = env_str("SKYO_VR_SMOOTH"); const int x = v ? std::atoi(v) : 0; return x < 0 ? 0 : x > 2 ? 2 : x; }()};
    return m;
}
inline History &history() { static History h; return h; }
// SKYO_VR_SMOOTH_ADAPT (default 0; skyo_flat3 sets 1): mode 1's margin follows the measured arrival jitter: margin = clamp(2.5 x rms jitter, SKYO_VR_SMOOTH_MARGIN_MS, SKYO_VR_SMOOTH_MARGIN_MAX_MS = 12) (docs\SMOOTH_OUTSIDE.md)
inline bool adapt_on() { return adapt_on_fn(); }
bool exe_is_hfr();   // defined by the bridge (vr_bridge.cpp): the exe's path contains "skyo_hfr"
// The feature exists only in the skyo_hfr build or when SKYO_VR_SMOOTH is set in the environment (even to 0, e.g. for tests); other builds never run it.
inline bool available() {
    static const bool on = [] { const char *v = env_str("SKYO_VR_SMOOTH"); return v ? !(v[0] == '0' && !v[1]) : exe_is_hfr(); }();   // SKYO_VR_SMOOTH=0 set explicitly: the feature, its hook and its keys do not exist
    return on;
}
inline bool keys_enabled() { static const bool on = available() && [] { const char *v = env_str("SKYO_VR_SMOOTH_KEYS"); return !(v && v[0] == '0' && !v[1]); }(); return on; }
// SKYO_VR_SMOOTH_OWN=none: no own-aircraft separation (for SKYO_VR_SHOW_PLANE=0, where the game draws no own aircraft). Default: separate.
inline bool own_enabled() { static const bool on = [] { const char *v = env_str("SKYO_VR_SMOOTH_OWN"); return !(v && !std::strcmp(v, "none")); }(); return on; }
inline bool show_plane_on() { static const bool on = [] { const char *v = env_str("SKYO_VR_SHOW_PLANE"); return v && !(v[0] == '0' && !v[1]); }(); return on; }

}  // namespace smooth
}  // namespace skyovr
#endif

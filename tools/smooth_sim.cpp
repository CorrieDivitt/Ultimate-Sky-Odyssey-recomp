// smooth_sim: offline proof 3 / 4 of SKYO_VR_SMOOTH (docs\SMOOTH_MOTION.md). Feeds the REAL header code (src/vr/vr_smooth.h: history, field clock, solve) with the camera path of an owner run
// (steer.log: view matrices + steering words per field, aircraft position and speed) and the field-arrival times of that run (frames.txt: cumulative wall time per vblank), then simulates display
// frames at 90 / 120 Hz and prints the angles of fixed world points as the final matrices would show them (head still).
// Build: x86_64-w64-mingw32-clang++ -O2 -std=c++17 -I src/vr tools/smooth_sim.cpp -o build/hfr/smooth_sim.exe
// Run:   build/hfr/smooth_sim.exe <steer.log> <frames.txt> [jitter_ms] [margin_ms] [dpred_ms]
// Limits (stated in the doc): the eye is the aircraft position (the seat and stick offsets are not in the log), no view lock, head still, arrival time = the end of the EE's frame + optional gaussian jitter.
#include "vr_smooth.h"
#include "vr_steer.h"

#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>

namespace skyovr { namespace smooth { bool exe_is_hfr() { return false; } } }
using namespace skyovr;
using namespace skyovr::smooth;

struct FieldData { int mode = -1; float a = 0, b = 0, view[16] = {}; double eye[3] = {}; double kmh = 0; bool have_c = false, have_v = false; };

static double dot3(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

int main(int argc, char **argv) {
    if (argc < 3) { std::fprintf(stderr, "usage: smooth_sim steer.log frames.txt [jitter_ms] [margin_ms] [dpred_ms]\n"); return 2; }
    const double jitter_ms = argc > 3 ? std::atof(argv[3]) : 0.0, margin_ms = argc > 4 ? std::atof(argv[4]) : 6.0, dpred_ms = argc > 5 ? std::atof(argv[5]) : 8.0;
    std::map<int, FieldData> F;
    {
        std::FILE *f = std::fopen(argv[1], "r");
        if (!f) { std::fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
        char line[4096];
        while (std::fgets(line, sizeof line, f)) {
            if (line[0] == 'c' && line[1] == ' ') {
                int fld, mode;
                float a, b, v[16];
                if (std::sscanf(line, "c %d mode %d a %f b %f view %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f", &fld, &mode, &a, &b, v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8, v + 9, v + 10, v + 11, v + 12, v + 13, v + 14, v + 15) == 20) {
                    FieldData &d = F[fld];
                    d.mode = mode, d.a = a, d.b = b, std::memcpy(d.view, v, sizeof v), d.have_c = true;
                }
            } else if (line[0] == 'v' && line[1] == ' ') {
                int fld;
                double q0, q1, x, z, alt, kmh;
                if (std::sscanf(line, "v %d %*d %*f %*f %*f %*f %*f %*f %*f | %lf %lf %lf %lf | alt %lf kmh %lf", &fld, &q0, &q1, &x, &z, &alt, &kmh) == 7) {
                    FieldData &d = F[fld - 1];   // the position read at vblank f + 1 belongs to field f (as in build/inv_fps/steps.py)
                    d.eye[0] = x / 32768.0, d.eye[1] = -alt, d.eye[2] = z / 32768.0, d.kmh = kmh, d.have_v = true;
                }
            }
        }
        std::fclose(f);
    }
    std::map<int, double> arrive_ms;   // field -> cumulative wall ms through that vblank
    {
        std::FILE *f = std::fopen(argv[2], "r");
        if (!f) { std::fprintf(stderr, "cannot open %s\n", argv[2]); return 2; }
        char line[256];
        std::fgets(line, sizeof line, f);
        double t = 0;
        int fr;
        double w;
        while (std::fgets(line, sizeof line, f)) if (std::sscanf(line, "%d %lf", &fr, &w) == 2) t += w, arrive_ms[fr] = t;
        std::fclose(f);
    }
    // first-person segments: consecutive fields, mode 2, speed >= 60 km/h, plausible motion
    std::vector<std::vector<int>> segs;
    {
        std::vector<int> cur;
        for (auto &kv : F) {
            const FieldData &d = kv.second;
            const bool good = d.have_c && d.have_v && d.mode == 2 && d.kmh >= 60 && arrive_ms.count(kv.first);
            if (!good || (!cur.empty() && kv.first != cur.back() + 1)) { if (cur.size() >= 480) segs.push_back(cur); cur.clear(); }
            if (good) cur.push_back(kv.first);
        }
        if (cur.size() >= 480) segs.push_back(cur);
    }
    std::printf("steer.log fields %zu; first-person segments of >= 480 fields at >= 60 km/h: %zu (", F.size(), segs.size());
    for (auto &s : segs) std::printf("%d+%zu ", s[0], s.size());
    std::printf(")\narrival jitter sigma %.1f ms, margin %.1f ms, display lead (predicted display time - render time) %.1f ms, head still, eye = aircraft position, no view lock\n", jitter_ms, margin_ms, dpred_ms);

    auto pose_in = [&](int fld) {
        const FieldData &d = F[fld];
        PoseIn in;
        in.ok = true, in.mode = 2, in.flight = true, in.lock_on = false, in.eye_reused = false, in.scale = 1.25;   // the owner's world scale
        std::memcpy(in.eye, d.eye, sizeof in.eye);
        const R3 st = r3_transpose(steer_matrix(d.a, d.b));
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 3; ++j) in.view_pre[i * 4 + j] = d.view[i * 4 + 0] * st.m[0 * 3 + j] + d.view[i * 4 + 1] * st.m[1 * 3 + j] + d.view[i * 4 + 2] * st.m[2 * 3 + j];
        return in;
    };
    // p_B: world point -> the mesh vertex of field B (steered view space, OpenXR axes, metres) -> anchor frame (as the renderer's a4)
    auto mesh_vertex = [&](int fld, const double *W, double *anchor_out) {
        const FieldData &d = F[fld];
        const double rel[3] = {W[0] - d.eye[0], W[1] - d.eye[1], W[2] - d.eye[2]};
        double gv[3];
        for (int j = 0; j < 3; ++j) gv[j] = rel[0] * d.view[0 * 4 + j] + rel[1] * d.view[1 * 4 + j] + rel[2] * d.view[2 * 4 + j];   // row vector times the view
        const double p[3] = {gv[0] * 1.25, -gv[1] * 1.25, -gv[2] * 1.25};
        const R3 an = anchor_from_steered(d.a, d.b);
        for (int i = 0; i < 3; ++i) anchor_out[i] = an.m[i * 3] * p[0] + an.m[i * 3 + 1] * p[1] + an.m[i * 3 + 2] * p[2];
    };

    const double focal_px = 2480.0 / 2.0 / std::tan(50.0 * 3.14159265358979 / 180.0);   // the owner's eye image: 2480 px over a 100 deg field
    std::mt19937 rng(7);
    std::normal_distribution<double> nd(0.0, 1.0);
    for (double hz : {90.0, 120.0}) {
        std::printf("\n== display rate %.0f Hz ==\n", hz);
        std::printf("%-12s %-5s %12s %12s %12s %12s | %8s %8s %8s %8s %10s | %14s %14s\n", "mode", "", "near rms", "near p95", "far rms", "far p95", "windows", "frames", "snapped", "hits", "lag(fld)", "own pt rms px", "own pt max px");
        for (int mode = 0; mode <= 3; ++mode) {   // 3 = ideal reference: interpolation with a perfectly even clock inside each window (the geometry floor of the measure)
            std::vector<double> jn, jf, own;
            std::uint64_t frames = 0, snapped = 0, hits = 0, windows = 0;
            double lag_sum = 0;
            std::uint64_t lag_n = 0;
            for (size_t si = 0; si < segs.size() && si < 8; ++si) {
                const auto &seg = segs[si];
                History h;
                Config cfg;
                cfg.margin_ms = margin_ms, cfg.lead_ms = dpred_ms;
                std::mt19937 jr(1000 + static_cast<int>(si));
                const double t_start = arrive_ms[seg[0]];
                size_t next = 0;   // next field to push
                std::vector<double> arr(seg.size());
                for (size_t i = 0; i < seg.size(); ++i) arr[i] = (arrive_ms[seg[i]] + (jitter_ms > 0 ? jitter_ms * nd(jr) : 0.0)) * 1e6;
                std::vector<std::vector<double>> ang;   // per display frame: near / far / own angles, flagged valid
                struct Frame { bool ok; double na[2], fa[2], oa[2]; };
                std::vector<Frame> fr;
                double t_disp = (t_start + 4 * 16.7) * 1e6;   // after a few fields
                const double step_ns = 1e9 / hz;
                const double t_end = arr.back() - 4 * kFieldNs;
                // reference points (re-chosen every 12 display frames): world points 60 m / 5000 m ahead, 20 deg off the nose, in the frame of the newest field at that moment
                double ref_a = 0, ref_b = kFieldNs;   // least squares fit arrival = a + b * (field - first)
                {
                    double sx = 0, sy = 0, sxx = 0, sxy = 0;
                    const double n = static_cast<double>(seg.size());
                    for (size_t i = 0; i < seg.size(); ++i) { const double x = static_cast<double>(seg[i] - seg[0]), y = arr[i] - arr[0]; sx += x, sy += y, sxx += x * x, sxy += x * y; }
                    ref_b = (n * sxy - sx * sy) / (n * sxx - sx * sx), ref_a = (sy - ref_b * sx) / n;   // t = a + b * field  ->  field = (t - a) / b
                    ref_a = arr[0] + ref_a - ref_b * static_cast<double>(seg[0]);   // back to absolute: t = ref_a + ref_b * field
                }
                if (mode == 3 && hz == 90) std::printf("  [clock fit seg %zu: b = %.4f ms/field (nominal %.4f), residual check field0 %.3f]\n", si, ref_b / 1e6, kFieldNs / 1e6, (arr[0] - ref_a) / ref_b - seg[0]);
                double ref_phi0 = 0, ref_t0 = 0;
                double Wn[3] = {}, Wf[3] = {};
                size_t reuse_left = 0;
                for (; t_disp < t_end; t_disp += step_ns) {
                    const double t_render = t_disp - dpred_ms * 1e6;
                    while (next < seg.size() && arr[next] <= t_render) { h.push(seg[next], arr[next], pose_in(seg[next]), cfg); ++next; }
                    if (next == 0) continue;
                    const int B = seg[next - 1];
                    Result r;
                    if (mode == 3) {
                        if (reuse_left == 0) { double pc = 0; h.field_at(t_render, pc); ref_phi0 = pc, ref_t0 = t_render; }
                        r = solve_at(h, 1, B, ref_phi0 + (t_render - ref_t0) / kFieldNs - 1.0 - cfg.margin_ms * 1e6 / kFieldNs, cfg);
                    }
                    else if (mode) r = solve(h, mode, B, t_disp, cfg);
                    if (mode && r.hit) ++hits;
                    if (mode && r.active) lag_sum += r.newest - r.phi, ++lag_n;
                    const bool act = mode && r.active;
                    if (mode && !r.active) ++snapped;
                    ++frames;
                    if (reuse_left == 0) {   // new reference points from the camera of the newest field
                        Pose pb;
                        h.get(B, pb);
                        const double dirv[3] = {std::sin(0.35), 0.0, -std::cos(0.35)};
                        double wv[3];
                        m3_vec(pb.O, dirv, wv);
                        for (int k = 0; k < 3; ++k) Wn[k] = pb.eye[k] + wv[k] * 60.0 / 1.25, Wf[k] = pb.eye[k] + wv[k] * 5000.0 / 1.25;
                        reuse_left = 12;
                    }
                    --reuse_left;
                    Frame f{};
                    f.ok = true;
                    auto angles = [&](const double *W, double *a) {
                        double p[3];
                        mesh_vertex(B, W, p);
                        double q[3];
                        if (act) {
                            m3_vec(r.R, p, q);
                            for (int k = 0; k < 3; ++k) q[k] += r.t[k];
                        } else {
                            q[0] = p[0], q[1] = p[1], q[2] = p[2];
                        }
                        a[0] = std::atan2(q[0], -q[2]), a[1] = std::atan2(q[1], -q[2]);
                    };
                    angles(Wn, f.na), angles(Wf, f.fa);
                    {   // an own-aircraft point, fixed in the anchor frame of mesh B: (3.0, -1.0, -8.0) m (a wing-tip distance). Classifier ON = no D; OFF = D applied
                        double q[3] = {3.0, -1.0, -8.0};
                        if (act) { double o[3]; m3_vec(r.R, q, o); for (int k = 0; k < 3; ++k) q[k] = o[k] + r.t[k]; }
                        f.oa[0] = std::atan2(q[0], -q[2]), f.oa[1] = std::atan2(q[1], -q[2]);
                    }
                    f.ok = (mode == 0 || act) && !(mode && r.hit);   // windows with a snap or a margin hit are left out of the statistics (counted in the columns)
                    fr.push_back(f);
                    if (reuse_left == 0 || fr.size() % 12 == 0) {}
                }
                // windows of 12 display frames that share reference points: jerk of the angle path
                const double am = 180.0 * 60.0 / 3.14159265358979;   // rad -> arcmin
                for (size_t i = 0; i + 12 <= fr.size(); i += 12) {
                    bool ok = true;
                    for (size_t k = i; k < i + 12; ++k) ok = ok && fr[k].ok;
                    if (!ok) continue;
                    ++windows;
                    if (getenv("SIM_DUMP") && mode == atoi(getenv("SIM_DUMP")) && hz == 120 && windows == 300) { for (size_t k = i; k < i + 12; ++k) std::printf("   win %zu: near %.4f %.4f deg, far %.4f %.4f deg\n", k - i, fr[k].na[0] * 57.2958, fr[k].na[1] * 57.2958, fr[k].fa[0] * 57.2958, fr[k].fa[1] * 57.2958); }
                    for (int which = 0; which < 3; ++which) {
                        std::vector<double> &dst = which == 0 ? jn : which == 1 ? jf : own;
                        auto get = [&](size_t k, int c) { return (which == 0 ? fr[k].na[c] : which == 1 ? fr[k].fa[c] : fr[k].oa[c]); };
                        for (size_t k = i; k + 2 < i + 12; ++k) {
                            double j2 = 0;
                            for (int c = 0; c < 2; ++c) { const double d1 = get(k + 1, c) - get(k, c), d2 = get(k + 2, c) - get(k + 1, c); j2 += (d2 - d1) * (d2 - d1) * am * am; }
                            if (which < 2) dst.push_back(std::sqrt(j2));
                        }
                        if (which == 2) for (size_t k = i; k + 1 < i + 12; ++k) {   // own point: pixels moved between two display frames
                            double m2 = 0;
                            for (int c = 0; c < 2; ++c) { const double d1 = get(k + 1, c) - get(k, c); m2 += d1 * d1 * focal_px * focal_px; }
                            dst.push_back(std::sqrt(m2));
                        }
                    }
                }
            }
            auto rms = [](const std::vector<double> &v) { double s = 0; for (double x : v) s += x * x; return v.empty() ? 0.0 : std::sqrt(s / v.size()); };
            auto pct = [](std::vector<double> v, double p) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); return v[static_cast<size_t>(p * (v.size() - 1))]; };
            double omax = 0;
            for (double x : own) omax = std::max(omax, x);
            std::printf("%-12s %-5s %12.2f %12.2f %12.2f %12.2f | %8llu %8llu %8llu %8llu %10.2f | %14.3f %14.3f\n", mode == 0 ? "0 off" : mode == 1 ? "1 interpolate" : mode == 2 ? "2 extrapolate" : "ref (even clk)", "", rms(jn), pct(jn, 0.95), rms(jf), pct(jf, 0.95),
                        static_cast<unsigned long long>(windows), static_cast<unsigned long long>(frames), static_cast<unsigned long long>(snapped), static_cast<unsigned long long>(hits), lag_n ? lag_sum / lag_n : 0.0, rms(own), omax);
        }
    }
    std::printf("\nColumns: near / far = rms and p95 of the step-to-step change of the angle path of a fixed world point 60 m / 5 km ahead (arcmin, 0 = perfectly even motion; windows of 12 display frames);\n"
                "own pt = a point fixed to the aircraft (anchor frame) if it WERE given D (classifier off): pixels moved per display frame of a 2480 px / 100 deg eye image; with the classifier on it gets no D and moves 0 px (head still).\n");
    return 0;
}

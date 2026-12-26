// B208: the briefing's moving things (plane, objects, the INSIDE follow target) on one timeline. No XR or game headers: tools can test it on recorded poses.
// Each game field's poses are samples at the field's number; every display frame asks for one point in "field time" that advances with the predicted display
// time, 1.5 fields behind the newest, so that the two samples round it are there. SKYO_VR_BRIEFING_SMOOTH=0: the B206 motion instead.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace skyo {
namespace brief {

struct Poses { float plane[16], obj[2][16], want[3]; };

struct Timeline {
    static constexpr double kField = 1.001 / 60.0;   // s
    static constexpr double kDelay = 1.5;            // fields behind the newest
    static constexpr int kN = 8;
    struct Sample { std::uint64_t field; Poses p; bool step; };   // step: not continuous with the one before (cut, jump): no blend into it
    Sample s[kN];
    int n = 0;
    double r = 0, t_new = 0;   // the point shown (field numbers); the display time at which the newest field first showed
    bool have_r = false;

    void reset() { n = 0, have_r = false; }
    void push(std::uint64_t field, const Poses &p, double t, bool step) {   // a field not seen yet; t = the display time of the frame that sees it
        if (n && field <= s[n - 1].field) reset();   // the field count went back (a loaded state)
        if (n == kN) {
            for (int i = 1; i < kN; ++i) s[i - 1] = s[i];
            --n;
        }
        s[n].field = field, s[n].p = p, s[n].step = step;
        ++n, t_new = t;
    }
    // Moves the shown point to display time t (dt since the last frame); returns how far it moved, in seconds of game time
    double advance(double t, double dt) {
        if (!n) return 0;
        const double newest = static_cast<double>(s[n - 1].field);
        const double target = newest + std::min(kDelay, std::max(0.0, (t - t_new) / kField)) - kDelay;
        if (!have_r || std::fabs(target - r) > 6.0) {
            r = target, have_r = true;
            return 0;
        }
        const double d = dt / kField, was = r;
        // the clock's own even step, plus a small pull to where the arrivals say it should be (at most half a step, so it never stops or goes back)
        const double pull = std::max(-0.5 * d, std::min(0.5 * d, (target - (r + d)) * std::min(1.0, dt * 6.0)));
        r = std::min(r + d + pull, newest + 1.0);   // a late or missing field: go on for at most one, then hold
        return (r - was) * kField;
    }
    static void blend(const float *a, const float *b, float u, float *o) {   // a 4x4 row-vector pose: linear, the three rotation rows made unit and square again
        for (int i = 0; i < 16; ++i) o[i] = a[i] + (b[i] - a[i]) * u;
        float len[3];
        for (int k = 0; k < 3; ++k) len[k] = std::sqrt(b[k * 4] * b[k * 4] + b[k * 4 + 1] * b[k * 4 + 1] + b[k * 4 + 2] * b[k * 4 + 2]);
        for (int k = 0; k < 3; ++k) {
            float *v = o + k * 4;
            for (int q = 0; q < k; ++q) {
                const float *w = o + q * 4;
                const float ww = w[0] * w[0] + w[1] * w[1] + w[2] * w[2];
                const float d = ww > 1e-12f ? (v[0] * w[0] + v[1] * w[1] + v[2] * w[2]) / ww : 0.0f;
                for (int j = 0; j < 3; ++j) v[j] -= d * w[j];
            }
            const float l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
            if (l > 1e-6f)
                for (int j = 0; j < 3; ++j) v[j] *= len[k] / l;
        }
    }
    bool sample(Poses &o) const {
        if (!n) return false;
        int b = 0;
        while (b < n - 1 && static_cast<double>(s[b].field) < r) ++b;
        if (b == 0) {
            o = s[0].p;
            return true;
        }
        const Sample &A = s[b - 1], &B = s[b];
        float u = static_cast<float>((r - static_cast<double>(A.field)) / static_cast<double>(B.field - A.field));
        if (B.step) u = r >= static_cast<double>(B.field) ? 1.0f : 0.0f;
        u = std::max(0.0f, u);   // above 1: the newest pair carried on (r is held to newest + 1)
        blend(A.p.plane, B.p.plane, u, o.plane);
        for (int i = 0; i < 2; ++i) blend(A.p.obj[i], B.p.obj[i], u, o.obj[i]);
        for (int i = 0; i < 3; ++i) o.want[i] = A.p.want[i] + (B.p.want[i] - A.p.want[i]) * u;
        return true;
    }
    void set_want(const float *w) {   // a new shot: every sample looks from there
        for (int i = 0; i < n; ++i)
            for (int k = 0; k < 3; ++k) s[i].p.want[k] = w[k];
    }
};

}  // namespace brief
}  // namespace skyo

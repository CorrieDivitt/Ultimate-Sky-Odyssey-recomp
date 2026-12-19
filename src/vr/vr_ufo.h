// B63 (docs\UFO_LOOK.md "Built"): the rounded hull of the two UFOs (aircraft 9 silver, 10 gold) and their propulsion balls, built from the game's own triangles of one field.
// Pure CPU code, no Vulkan, no game data: the input is what the mesh builder collected (view-space triangles of the own aircraft), the output is a vertex list for the UFO pipeline.
//
// What the game sends (O, docs\UFO_LOOK.md): both hulls are shapes turned round one axis, 24 straight pieces per turn. Pass 2 (TBP 0x2710, the "cloud" pass) has exactly the hull's triangles
// (silver 1,560, gold 408); pass 1 (TBP 0x1A40, lit) has the hull again plus the underneath (silver: floor disc 144 + 3 balls of 224; gold: 8 half balls of 56).
// Rounding: every hull triangle is cut into 4 x 4 pieces; the pieces' radius, angle and height are interpolated (not x and z), so the outline becomes a true circle. Normals: the smoothed
// normal of every welded corner (faces within 35 degrees), kept as (radial, tangential, axial) parts and turned to the angle of each new point. This is done every field from the field's own
// triangles (about 1 ms): no pose, no model file and nothing from the game is stored. (The design note said "once per flight"; per field needs no pose fit and costs about the same.)
#ifndef SKYO_VR_UFO_H
#define SKYO_VR_UFO_H

#include "vr_mesh.h"
#include "vr_options.h"   // B69: live overrides from the PC OPTIONS menu

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace skyovr {
namespace ufo {

// SKYO_UFO_LOOK = 0 | 1 | 2 (default 0 here; the launchers of the *ufo builds set 2): 0 = the game's own draw, exactly as before; >= 1 = the new hull and balls (1 and 2 are the same: the rounded hull)
inline int look_start() {   // the value at start (the renderer's resources exist only when it was above 0)
    static const int v = [] {
        const char *e = std::getenv("SKYO_UFO_LOOK");
        int r = (e && *e) ? std::atoi(e) : 0;
        if (r < 0) r = 0;
        if (r > 2) r = 2;
        std::fprintf(stderr, "[skyo-ufo] SKYO_UFO_LOOK %d (0 = the game's own UFO draw, 1 and 2 = rounded hull with a per-pixel reflection)\n", r);
        return r;
    }();
    return v;
}
inline int look() {   // B69: the PC OPTIONS menu may switch it between OFF and ON when the build started with it on (the hull of a mesh is rebuilt at the next picture of the flight)
    const int lv = skyo::opt::live(skyo::opt::L_UFOLOOK);
    if (lv >= 0 && skyo::opt::live_on()) return std::min(2, lv);   // B79 (SKYO_OPT_LIVE): switchable either way (the renderer makes the resources for it at the start when the menu exists)
    return (lv >= 0 && look_start() > 0) ? std::min(2, lv) : look_start();
}
// SKYO_UFO_GLOW = 0 | 1 (default 0 here; the launchers of the *ufo builds set 1)
inline bool glow_on() {
    { const int lv = skyo::opt::live(skyo::opt::L_UFOGLOW); if (lv >= 0) return lv != 0; }   // B69
    static const bool v = [] {
        const char *e = std::getenv("SKYO_UFO_GLOW");
        const bool r = e && *e && std::strcmp(e, "0") != 0;
        std::fprintf(stderr, "[skyo-ufo] SKYO_UFO_GLOW %d (0 = no propulsion glow)\n", r ? 1 : 0);
        return r;
    }();
    return v;
}

// B66 SKYO_SPORTS_SHAPE = 0 | 1 (default 1): the Sports Model's own smooth saucer (a body of revolution from a profile curve of our own, no windows, no band, no dome); 0 = the B65 look (the silver hull, satin)
inline bool sports_shape() {
    static const bool v = [] {
        const char *e = std::getenv("SKYO_SPORTS_SHAPE");
        const bool r = !(e && *e && std::strcmp(e, "0") == 0);
        std::fprintf(stderr, "[skyo-ufo] SKYO_SPORTS_SHAPE %d (1 = the Sports Model's own saucer shape, 0 = the silver hull in satin)\n", r ? 1 : 0);
        return r;
    }();
    return v;
}

struct Tri3 { float p[3][3]; float uv[3][2]; };

struct V3 {
    double x = 0, y = 0, z = 0;
    V3() = default;
    V3(double a, double b, double c) : x(a), y(b), z(c) {}
    V3 operator+(const V3 &o) const { return {x + o.x, y + o.y, z + o.z}; }
    V3 operator-(const V3 &o) const { return {x - o.x, y - o.y, z - o.z}; }
    V3 operator*(double s) const { return {x * s, y * s, z * s}; }
};
inline double dot(const V3 &a, const V3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(const V3 &a, const V3 &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline double len(const V3 &a) { return std::sqrt(dot(a, a)); }
inline V3 norm(const V3 &a) { const double l = len(a); return l > 1e-30 ? a * (1.0 / l) : V3(0, 0, 0); }

// vertices welded within `tol` metres; ids[3 t + k] = the unique vertex of corner k of triangle t
struct Weld {
    std::vector<V3> pos;
    std::vector<int> ids;
};
inline void weld_tris(const std::vector<const Tri3 *> &tris, double tol, Weld &w) {
    w.pos.clear();
    w.ids.assign(tris.size() * 3, -1);
    std::unordered_map<std::uint64_t, int> cell;
    cell.reserve(tris.size() * 2);
    const double inv = 1.0 / tol;
    auto ck = [](long long a, long long b, long long c) { return (static_cast<std::uint64_t>(a) & 0x1FFFFFull) | (static_cast<std::uint64_t>(b) & 0x1FFFFFull) << 21 | (static_cast<std::uint64_t>(c) & 0x1FFFFFull) << 42; };
    for (std::size_t t = 0; t < tris.size(); ++t)
        for (int k = 0; k < 3; ++k) {
            const V3 p(tris[t]->p[k][0], tris[t]->p[k][1], tris[t]->p[k][2]);
            const long long a = static_cast<long long>(std::floor(p.x * inv)), b = static_cast<long long>(std::floor(p.y * inv)), c = static_cast<long long>(std::floor(p.z * inv));
            int id = -1;
            auto it = cell.find(ck(a, b, c));
            if (it != cell.end()) id = it->second;
            else {
                for (int da = -1; da <= 1 && id < 0; ++da)
                    for (int db = -1; db <= 1 && id < 0; ++db)
                        for (int dc = -1; dc <= 1 && id < 0; ++dc) {
                            auto n = cell.find(ck(a + da, b + db, c + dc));
                            if (n != cell.end() && len(w.pos[static_cast<std::size_t>(n->second)] - p) < tol) id = n->second;
                        }
            }
            if (id < 0) {
                id = static_cast<int>(w.pos.size());
                w.pos.push_back(p);
                cell[ck(a, b, c)] = id;
            }
            w.ids[t * 3 + static_cast<std::size_t>(k)] = id;
        }
}

// symmetric 3x3: eigenvalues w (unsorted) and eigenvectors as the columns of V (Jacobi)
inline void eig3(double A[3][3], double w[3], double V[3][3]) {
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) V[i][j] = i == j ? 1.0 : 0.0;
    for (int it = 0; it < 60; ++it) {
        if (std::fabs(A[0][1]) + std::fabs(A[0][2]) + std::fabs(A[1][2]) < 1e-18) break;
        for (int p = 0; p < 2; ++p)
            for (int q = p + 1; q < 3; ++q) {
                if (std::fabs(A[p][q]) < 1e-30) continue;
                const double theta = (A[q][q] - A[p][p]) / (2.0 * A[p][q]);
                const double t = (theta >= 0 ? 1.0 : -1.0) / (std::fabs(theta) + std::sqrt(theta * theta + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
                const double app = A[p][p], aqq = A[q][q], apq = A[p][q];
                A[p][p] = app - t * apq, A[q][q] = aqq + t * apq, A[p][q] = A[q][p] = 0.0;
                for (int r = 0; r < 3; ++r) {
                    if (r == p || r == q) continue;
                    const double arp = A[r][p], arq = A[r][q];
                    A[r][p] = A[p][r] = c * arp - s * arq;
                    A[r][q] = A[q][r] = s * arp + c * arq;
                }
                for (int r = 0; r < 3; ++r) {
                    const double vp = V[r][p], vq = V[r][q];
                    V[r][p] = c * vp - s * vq, V[r][q] = s * vp + c * vq;
                }
            }
    }
    for (int i = 0; i < 3; ++i) w[i] = A[i][i];
}

// least-squares sphere through points: centre c, radius r, rms of | |p - c| - r |. false if degenerate (a flat set).
inline bool fit_sphere(const std::vector<V3> &pts, V3 &c, double &r, double &rms) {
    if (pts.size() < 6) return false;
    V3 m;
    for (const V3 &p : pts) m = m + p;
    m = m * (1.0 / static_cast<double>(pts.size()));
    double N[4][5] = {};   // normal equations for |q|^2 = 2 q.c' + d  (q = p - m)
    for (const V3 &p : pts) {
        const V3 q = p - m;
        const double a[4] = {2 * q.x, 2 * q.y, 2 * q.z, 1.0}, b = dot(q, q);
        for (int i = 0; i < 4; ++i) { for (int j = 0; j < 4; ++j) N[i][j] += a[i] * a[j]; N[i][4] += a[i] * b; }
    }
    for (int i = 0; i < 4; ++i) {   // Gauss with partial pivoting
        int piv = i;
        for (int k = i + 1; k < 4; ++k) if (std::fabs(N[k][i]) > std::fabs(N[piv][i])) piv = k;
        if (std::fabs(N[piv][i]) < 1e-12) return false;
        if (piv != i) for (int j = 0; j < 5; ++j) std::swap(N[i][j], N[piv][j]);
        for (int k = i + 1; k < 4; ++k) {
            const double f = N[k][i] / N[i][i];
            for (int j = i; j < 5; ++j) N[k][j] -= f * N[i][j];
        }
    }
    double s[4];
    for (int i = 3; i >= 0; --i) {
        double a = N[i][4];
        for (int j = i + 1; j < 4; ++j) a -= N[i][j] * s[j];
        s[i] = a / N[i][i];
    }
    const V3 cq(s[0], s[1], s[2]);
    const double r2 = s[3] + dot(cq, cq);
    if (!(r2 > 1e-8) || !std::isfinite(r2)) return false;
    r = std::sqrt(r2);
    c = m + cq;
    double e = 0;
    for (const V3 &p : pts) { const double d = len(p - c) - r; e += d * d; }
    rms = std::sqrt(e / static_cast<double>(pts.size()));
    return true;
}

struct Counts { int p2, p1, balls; };
inline bool expected(int aircraft, Counts &c) {
    if (aircraft == 9) { c = {1560, 2376, 3}; return true; }
    if (aircraft == 10) { c = {408, 856, 8}; return true; }
    return false;
}

// The whole job. p2 = the own prims with the cloud texture (TBP 0x2710), p1 = the own prims of TBP 0x1A40, both as collected from one field (view space, scaled metres; scale = metres per game metre).
// On success: out.valid, hull (empty when !want_hull), balls, and giveback[i] = 1 for the p1 triangles that are neither hull nor ball (the floor disc): the caller draws them as the game did.
// On failure: false and `why`; the caller draws everything as today.
inline bool build(const std::vector<Tri3> &p2, const std::vector<Tri3> &p1, int aircraft, const float up_hint[3], double scale, bool want_hull, UfoData &out, std::vector<std::uint8_t> &giveback, std::string &why, bool sports = false) {
    const auto t0 = std::chrono::steady_clock::now();
    out.valid = false;
    out.hull.clear();
    out.balls.clear();
    out.nballs = 0;
    Counts ex;
    if (!expected(aircraft, ex)) { why = "aircraft word is not 9 or 10"; return false; }
    // B66: the Sports Model's own saucer needs only the silver hull's axis, centre and the ring's height from the game's prims, so a head turn that makes the game clip a part of the silver (VR steering: the plane
    // partly outside the game's picture) must not bring the silver back: such a field is accepted from 70 % of the hull's triangles.
    const bool tolr = sports && aircraft == 9 && sports_shape();
    if (tolr ? (static_cast<int>(p2.size()) < ex.p2 * 7 / 10 || static_cast<int>(p2.size()) > ex.p2) : static_cast<int>(p2.size()) != ex.p2) { why = "pass-2 triangle count " + std::to_string(p2.size()) + " (expected " + std::to_string(ex.p2) + ")"; return false; }
    if (!tolr && static_cast<int>(p1.size()) != ex.p1 && !(aircraft == 10 && static_cast<int>(p1.size()) == ex.p1 + 56)) { why = "pass-1 triangle count " + std::to_string(p1.size()) + " (expected " + std::to_string(ex.p1) + ")"; return false; }
    const double tol = 0.006 * scale;
    std::vector<const Tri3 *> all;
    all.reserve(p2.size() + p1.size());
    for (const Tri3 &t : p2) all.push_back(&t);
    for (const Tri3 &t : p1) all.push_back(&t);
    Weld w;
    weld_tris(all, tol, w);
    const std::size_t n2 = p2.size(), n1 = p1.size();
    auto triple = [&](std::size_t t) {
        int a = w.ids[t * 3], b = w.ids[t * 3 + 1], c = w.ids[t * 3 + 2];
        if (a > b) std::swap(a, b);
        if (b > c) std::swap(b, c);
        if (a > b) std::swap(a, b);
        return static_cast<std::uint64_t>(a) | static_cast<std::uint64_t>(b) << 21 | static_cast<std::uint64_t>(c) << 42;
    };
    std::unordered_set<std::uint64_t> hull_set;
    hull_set.reserve(n2 * 2);
    for (std::size_t t = 0; t < n2; ++t) hull_set.insert(triple(t));
    std::vector<std::size_t> rest;   // pass-1 triangles that are not the hull
    std::size_t matched = 0;
    for (std::size_t t = 0; t < n1; ++t) {
        if (hull_set.count(triple(n2 + t))) ++matched;
        else rest.push_back(t);
    }
    if (matched != n2) { why = "only " + std::to_string(matched) + " of the " + std::to_string(n2) + " pass-2 triangles have a pass-1 twin"; return false; }
    // components of the rest (balls, floor disc)
    std::vector<int> uf(w.pos.size());
    for (std::size_t i = 0; i < uf.size(); ++i) uf[i] = static_cast<int>(i);
    auto find = [&](int a) { while (uf[static_cast<std::size_t>(a)] != a) { uf[static_cast<std::size_t>(a)] = uf[static_cast<std::size_t>(uf[static_cast<std::size_t>(a)])]; a = uf[static_cast<std::size_t>(a)]; } return a; };
    for (std::size_t t : rest) {
        const int a = find(w.ids[(n2 + t) * 3]), b = find(w.ids[(n2 + t) * 3 + 1]), c = find(w.ids[(n2 + t) * 3 + 2]);
        uf[static_cast<std::size_t>(b)] = a;
        uf[static_cast<std::size_t>(find(c))] = a;
    }
    struct Comp { std::vector<std::size_t> tris; std::vector<V3> pts; V3 c; double r = 0, rms = 0; bool ball = false; };
    std::unordered_map<int, std::size_t> comp_of;
    std::vector<Comp> comps;
    for (std::size_t t : rest) {
        const int root = find(w.ids[(n2 + t) * 3]);
        auto it = comp_of.find(root);
        if (it == comp_of.end()) { it = comp_of.emplace(root, comps.size()).first; comps.emplace_back(); }
        comps[it->second].tris.push_back(t);
    }
    int nb = 0;
    giveback.assign(n1, 0);
    for (Comp &c : comps) {
        std::unordered_set<int> seen;
        for (std::size_t t : c.tris) for (int k = 0; k < 3; ++k) { const int id = w.ids[(n2 + t) * 3 + static_cast<std::size_t>(k)]; if (seen.insert(id).second) c.pts.push_back(w.pos[static_cast<std::size_t>(id)]); }
        if (fit_sphere(c.pts, c.c, c.r, c.rms) && c.r > 0.3 * scale && c.r < 2.0 * scale && c.rms < 0.03 * scale) c.ball = true, ++nb;
        if (!c.ball) for (std::size_t t : c.tris) giveback[t] = 1;
    }
    if (!tolr && nb != ex.balls) { why = "found " + std::to_string(nb) + " round balls (expected " + std::to_string(ex.balls) + ") among " + std::to_string(comps.size()) + " parts under the hull ("; for (const Comp &c : comps) why += std::to_string(c.tris.size()) + (c.ball ? "b " : "f "); why += "triangles each)"; giveback.clear(); return false; }

    // ---- the axis: the smallest-variance direction of the hull's (welded) vertices
    std::vector<int> hull_ids;
    {
        std::vector<std::uint8_t> used(w.pos.size(), 0);
        for (std::size_t t = 0; t < n2; ++t) for (int k = 0; k < 3; ++k) { const int id = w.ids[t * 3 + static_cast<std::size_t>(k)]; if (!used[static_cast<std::size_t>(id)]) used[static_cast<std::size_t>(id)] = 1, hull_ids.push_back(id); }
    }
    V3 cen;
    for (int id : hull_ids) cen = cen + w.pos[static_cast<std::size_t>(id)];
    cen = cen * (1.0 / static_cast<double>(hull_ids.size()));
    double C[3][3] = {}, ev[3], EV[3][3];
    for (int id : hull_ids) {
        const V3 q = w.pos[static_cast<std::size_t>(id)] - cen;
        const double a[3] = {q.x, q.y, q.z};
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) C[i][j] += a[i] * a[j];
    }
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) C[i][j] /= static_cast<double>(hull_ids.size());
    eig3(C, ev, EV);
    int imin = 0;
    for (int i = 1; i < 3; ++i) if (ev[i] < ev[imin]) imin = i;
    const int ia = (imin + 1) % 3, ib = (imin + 2) % 3;
    if (!(ev[imin] < 0.75 * std::min(ev[ia], ev[ib])) || std::fabs(ev[ia] - ev[ib]) > (tolr ? 0.45 : 0.1) * std::max(ev[ia], ev[ib])) {
        char b[160];
        std::snprintf(b, sizeof b, "the hull is not a shape turned round an axis (variances %.3f %.3f %.3f)", ev[0], ev[1], ev[2]);
        why = b;
        giveback.clear();
        return false;
    }
    V3 ax(EV[0][imin], EV[1][imin], EV[2][imin]);
    ax = norm(ax);
    if (up_hint && ax.x * up_hint[0] + ax.y * up_hint[1] + ax.z * up_hint[2] < 0) ax = ax * -1.0;
    const V3 e1 = norm(cross(ax, std::fabs(ax.x) < 0.9 ? V3(1, 0, 0) : V3(0, 1, 0)));
    const V3 e2 = cross(ax, e1);
    if (tolr) {   // B66: the lateral centre of a possibly clipped hull: a circle (Kasa fit) through the outermost vertices, seen along the axis
        std::vector<double> A, Bq, Rq;
        for (int id : hull_ids) { const V3 q = w.pos[static_cast<std::size_t>(id)] - cen; const double a = dot(q, e1), b = dot(q, e2); A.push_back(a), Bq.push_back(b), Rq.push_back(std::sqrt(a * a + b * b)); }
        std::vector<double> rs = Rq;
        std::sort(rs.begin(), rs.end());
        const double rcut = rs[rs.size() * 8 / 10];
        double M[3][4] = {};
        int nrim = 0;
        for (std::size_t i = 0; i < A.size(); ++i) {
            if (Rq[i] < rcut) continue;
            ++nrim;
            const double v[3] = {A[i], Bq[i], 1.0}, y = -(A[i] * A[i] + Bq[i] * Bq[i]);
            for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) M[r][c] += v[r] * v[c]; M[r][3] += v[r] * y; }
        }
        bool okc = nrim >= 12;
        for (int i = 0; i < 3 && okc; ++i) {
            int piv = i;
            for (int k = i + 1; k < 3; ++k) if (std::fabs(M[k][i]) > std::fabs(M[piv][i])) piv = k;
            if (std::fabs(M[piv][i]) < 1e-9) { okc = false; break; }
            if (piv != i) for (int j = 0; j < 4; ++j) std::swap(M[i][j], M[piv][j]);
            for (int k = i + 1; k < 3; ++k) { const double f = M[k][i] / M[i][i]; for (int j = i; j < 4; ++j) M[k][j] -= f * M[i][j]; }
        }
        if (okc) {
            double sol[3];
            for (int i = 2; i >= 0; --i) { double a = M[i][3]; for (int j = i + 1; j < 3; ++j) a -= M[i][j] * sol[j]; sol[i] = a / M[i][i]; }
            const double x0 = -0.5 * sol[0], y0 = -0.5 * sol[1];
            if (std::isfinite(x0) && std::isfinite(y0) && std::fabs(x0) < 3.0 * scale && std::fabs(y0) < 3.0 * scale) cen = cen + e1 * x0 + e2 * y0;
        }
    }
    auto cyl = [&](const V3 &p, double &r, double &th, double &h) {
        const V3 q = p - cen;
        const double a = dot(q, e1), b = dot(q, e2);
        h = dot(q, ax), r = std::sqrt(a * a + b * b), th = std::atan2(b, a);
    };
    const double pole = 0.03 * scale;

    bool ring_ok = false;   // B66: the ring of light was made (from the balls, or in a clipped field from the last good field's ring)
    V3 ring_c;   // B66: the Sports Model's ring of light: its centre, radius and tube radius (from the silver balls' places)
    double ring_r = 0, ring_rt = 0;
    // ---- the balls: every triangle cut 3 x 3, the points pushed onto the fitted sphere
    {
        int bi = 0;
        V3 csum;
        for (const Comp &c : comps) {
            if (!c.ball || bi >= 8) continue;
            out.ball[bi][0] = static_cast<float>(c.c.x), out.ball[bi][1] = static_cast<float>(c.c.y), out.ball[bi][2] = static_cast<float>(c.c.z), out.ball[bi][3] = static_cast<float>(c.r);
            csum = csum + c.c;
            const int N = 3;
            for (std::size_t t : c.tris) {
                V3 P[3];
                for (int k = 0; k < 3; ++k) P[k] = w.pos[static_cast<std::size_t>(w.ids[(n2 + t) * 3 + static_cast<std::size_t>(k)])];
                auto pt = [&](int i, int j) {
                    const double b1 = static_cast<double>(i) / N, b2 = static_cast<double>(j) / N, b0 = 1.0 - b1 - b2;
                    const V3 p = P[0] * b0 + P[1] * b1 + P[2] * b2;
                    const V3 d = norm(p - c.c);
                    UfoVertex v;
                    const V3 q = c.c + d * c.r;
                    v.x = static_cast<float>(q.x), v.y = static_cast<float>(q.y), v.z = static_cast<float>(q.z), v.nx = static_cast<float>(d.x), v.ny = static_cast<float>(d.y), v.nz = static_cast<float>(d.z);
                    v.u = static_cast<float>(bi), v.v = 0.0f;
                    return v;
                };
                for (int i = 0; i < N; ++i)
                    for (int j = 0; j < N - i; ++j) {
                        out.balls.push_back(pt(i, j)), out.balls.push_back(pt(i + 1, j)), out.balls.push_back(pt(i, j + 1));
                        if (i + j < N - 1) out.balls.push_back(pt(i + 1, j)), out.balls.push_back(pt(i + 1, j + 1)), out.balls.push_back(pt(i, j + 1));
                    }
            }
            ++bi;
        }
        out.nballs = bi;
        if (bi) csum = csum * (1.0 / bi);
        static std::mutex ring_m;   // B66: the ring's size and height from the last field with balls (units of `scale`), for a field in which the game clipped them
        static bool ring_have = false;
        static double ring_h_s = 0, ring_r_s = 0, ring_rb_s = 0;
        if (sports && aircraft == 9 && (bi > 0 || (tolr && [&] { std::lock_guard<std::mutex> l(ring_m); return ring_have; }()))) {   // B65: the Sports Model's ring of light replaces the balls' spheres: a torus round the axis through the balls' centres (the balls' data stay for the halo and the hull light)
            double rr = 0, rb = 0;
            if (bi > 0) {
                if (tolr) csum = cen + ax * dot(csum - cen, ax);   // B66: on the hull's axis (the lateral centre is the circle fit's: the balls may be clipped)
                for (int i = 0; i < bi; ++i) {
                    const V3 d = V3(out.ball[i][0], out.ball[i][1], out.ball[i][2]) - csum;
                    const V3 pr = d - ax * dot(d, ax);
                    rr += len(pr), rb += out.ball[i][3];
                }
                rr /= bi, rb /= bi;
                if (tolr && bi >= 2) { std::lock_guard<std::mutex> l(ring_m); ring_have = true, ring_h_s = dot(csum - cen, ax) / scale, ring_r_s = rr / scale, ring_rb_s = rb / scale; }
            } else {
                std::lock_guard<std::mutex> l(ring_m);
                csum = cen + ax * (ring_h_s * scale), rr = ring_r_s * scale, rb = ring_rb_s * scale;
            }
            ring_ok = true;
            ring_c = csum, ring_r = rr, ring_rt = std::max(0.04 * scale, 0.22 * rb);
            const V3 t1 = norm(cross(ax, std::fabs(ax.x) < 0.9 ? V3(1, 0, 0) : V3(0, 1, 0)));
            const V3 t2 = cross(ax, t1);
            const double rt = std::max(0.04 * scale, 0.22 * rb);
            const int NM = 72, Nm = 10;
            out.balls.clear();
            auto tp = [&](int i, int j) {
                const double a = 6.28318530717959 * (i % NM) / NM, b = 6.28318530717959 * (j % Nm) / Nm;
                const V3 er = t1 * std::cos(a) + t2 * std::sin(a);
                const V3 nrm = er * std::cos(b) + ax * std::sin(b);
                const V3 p = csum + er * rr + nrm * rt;
                UfoVertex v;
                v.x = static_cast<float>(p.x), v.y = static_cast<float>(p.y), v.z = static_cast<float>(p.z), v.nx = static_cast<float>(nrm.x), v.ny = static_cast<float>(nrm.y), v.nz = static_cast<float>(nrm.z), v.u = 0.0f, v.v = 0.0f;
                return v;
            };
            for (int i = 0; i < NM; ++i)
                for (int j = 0; j < Nm; ++j) {
                    out.balls.push_back(tp(i, j)), out.balls.push_back(tp(i + 1, j)), out.balls.push_back(tp(i, j + 1));
                    out.balls.push_back(tp(i + 1, j)), out.balls.push_back(tp(i + 1, j + 1)), out.balls.push_back(tp(i, j + 1));
                }
            static bool lg = false;
            if (!lg) { lg = true; std::fprintf(stderr, "[skyo-ufo] Sports Model ring: radius %.3f, tube %.3f (balls: radius %.3f), %zu triangles replace the %d balls\n", rr, rt, rb, out.balls.size() / 3, bi); }
        }
        out.centre[0] = static_cast<float>(csum.x), out.centre[1] = static_cast<float>(csum.y), out.centre[2] = static_cast<float>(csum.z);
        out.axis[0] = static_cast<float>(ax.x), out.axis[1] = static_cast<float>(ax.y), out.axis[2] = static_cast<float>(ax.z);
    }

    const bool own_shape = sports && aircraft == 9 && sports_shape() && ring_ok;
    if (want_hull && own_shape) {
        // B66: the Sports Model's own saucer: a surface of revolution about the silver's axis and centre, from a profile curve of our own (r, h in metres for a saucer 10 m across; scaled to the silver's footprint).
        // Nothing of the game's hull is used except its axis, its footprint radius, the height of the ring of light and the game's cloud-picture offset.
        double rmax = 0, hlo = 1e9, hhi = -1e9, ub = 0, vb = 0;
        for (int id : hull_ids) { double r, th, h; cyl(w.pos[static_cast<std::size_t>(id)], r, th, h); rmax = std::max(rmax, r), hlo = std::min(hlo, h), hhi = std::max(hhi, h); }
        for (const Tri3 &t : p2) for (int k = 0; k < 3; ++k) ub += t.uv[k][0], vb += t.uv[k][1];
        ub /= 3.0 * static_cast<double>(p2.size()), vb /= 3.0 * static_cast<double>(p2.size());
        const double k = rmax / 5.0;   // the profile below is for a radius of 5
        struct P2 { double r, h; };
        std::vector<P2> pf = {   // from the middle of the underside out to the rim and back over the top to the middle of the crown (control points; smoothed below)
            {0.0, 0.17}, {1.2, 0.16}, {2.6, 0.12}, {3.8, 0.08}, {4.5, 0.05}, {4.8, 0.06},
            {4.97, 0.12}, {5.0, 0.20}, {4.96, 0.27}, {4.80, 0.31},
            {4.4, 0.37}, {4.0, 0.52}, {3.5, 0.78}, {3.0, 1.08}, {2.5, 1.40}, {2.0, 1.68}, {1.5, 1.90}, {1.0, 2.05}, {0.5, 2.13}, {0.0, 2.15}};
        for (int it = 0; it < 3; ++it) {   // Chaikin corner cutting, the two ends on the axis stay
            std::vector<P2> q;
            q.push_back(pf.front());
            for (std::size_t i = 0; i + 1 < pf.size(); ++i) {
                q.push_back({0.75 * pf[i].r + 0.25 * pf[i + 1].r, 0.75 * pf[i].h + 0.25 * pf[i + 1].h});
                q.push_back({0.25 * pf[i].r + 0.75 * pf[i + 1].r, 0.25 * pf[i].h + 0.75 * pf[i + 1].h});
            }
            q.push_back(pf.back());
            pf.swap(q);
        }
        // height: the ring's plane (the balls' centres) sits half a tube radius under the underside at the ring's radius
        const double hc = dot(ring_c - cen, ax);
        double h_at_ring = pf.front().h;
        for (std::size_t i = 0; i + 1 < pf.size() && pf[i].r <= pf[i + 1].r; ++i) if (pf[i].r <= ring_r / k && ring_r / k <= pf[i + 1].r) { const double f = (ring_r / k - pf[i].r) / std::max(1e-9, pf[i + 1].r - pf[i].r); h_at_ring = pf[i].h + f * (pf[i + 1].h - pf[i].h); break; }
        const double y0 = hc + 0.5 * ring_rt - h_at_ring * k;
        const int NA = 96;
        const std::size_t np = pf.size();
        std::vector<double> nr(np), nh(np);
        for (std::size_t i = 0; i < np; ++i) {   // outward normal of the profile (radial, axial): the curve runs out along the underside and back along the top
            const P2 &a = pf[i > 0 ? i - 1 : 0], &b = pf[i + 1 < np ? i + 1 : np - 1];
            const double dr = b.r - a.r, dh = b.h - a.h, l = std::sqrt(dr * dr + dh * dh);
            nr[i] = l > 1e-12 ? dh / l : 0.0, nh[i] = l > 1e-12 ? -dr / l : 1.0;
        }
        nr[0] = 0.0, nh[0] = -1.0, nr[np - 1] = 0.0, nh[np - 1] = 1.0;
        out.hull.reserve(static_cast<std::size_t>(NA) * (np - 1) * 6);
        auto sv = [&](int ia, std::size_t i) {
            const double th = 6.28318530717959 * (ia % NA) / NA, ca = std::cos(th), sa = std::sin(th);
            const V3 er = e1 * ca + e2 * sa;
            const V3 p = cen + ax * (y0 + pf[i].h * k) + er * (pf[i].r * k);
            const V3 n = norm(er * nr[i] + ax * nh[i]);
            UfoVertex v;
            v.x = static_cast<float>(p.x), v.y = static_cast<float>(p.y), v.z = static_cast<float>(p.z), v.nx = static_cast<float>(n.x), v.ny = static_cast<float>(n.y), v.nz = static_cast<float>(n.z);
            v.u = static_cast<float>(ub + 0.5 * dot(n, e2)), v.v = static_cast<float>(vb + 0.5 * dot(n, e1));
            return v;
        };
        for (int ia = 0; ia < NA; ++ia)
            for (std::size_t i = 0; i + 1 < np; ++i) {
                out.hull.push_back(sv(ia, i)), out.hull.push_back(sv(ia + 1, i)), out.hull.push_back(sv(ia, i + 1));
                out.hull.push_back(sv(ia + 1, i)), out.hull.push_back(sv(ia + 1, i + 1)), out.hull.push_back(sv(ia, i + 1));
            }
        static bool lg = false;
        if (!lg) { lg = true; std::fprintf(stderr, "[skyo-ufo] Sports Model own saucer: %zu triangles (profile %zu points x %d), radius %.3f, height %.3f above the rim, the silver hull spans h %.2f..%.2f (radius %.3f), ring at h %.3f, bottom at h %.3f; nothing of the game's hull, windows, band or dome is drawn\n", out.hull.size() / 3, np, NA, rmax, 2.15 * k, hlo, hhi, rmax, hc, y0 + 0.05 * k); }
    }
    if (want_hull && !own_shape) {
        // per unique vertex: cylindrical coordinates
        const std::size_t nu = w.pos.size();
        std::vector<double> R(nu), TH(nu), H(nu);
        for (std::size_t i = 0; i < nu; ++i) cyl(w.pos[i], R[i], TH[i], H[i]);
        // oriented face normals (outward from the hull's centre), area weighted
        struct Face { V3 n; double area; };
        std::vector<Face> face(n2);
        std::vector<std::vector<int>> around(nu);
        int flipped = 0;
        for (std::size_t t = 0; t < n2; ++t) {
            const V3 a = w.pos[static_cast<std::size_t>(w.ids[t * 3])], b = w.pos[static_cast<std::size_t>(w.ids[t * 3 + 1])], c = w.pos[static_cast<std::size_t>(w.ids[t * 3 + 2])];
            V3 n = cross(b - a, c - a);
            const double ar = len(n);
            face[t].area = ar;
            n = ar > 1e-30 ? n * (1.0 / ar) : V3(0, 0, 0);
            const V3 mid = (a + b + c) * (1.0 / 3.0);
            if (dot(n, mid - cen) < 0) n = n * -1.0, ++flipped;
            face[t].n = n;
            for (int k = 0; k < 3; ++k) around[static_cast<std::size_t>(w.ids[t * 3 + static_cast<std::size_t>(k)])].push_back(static_cast<int>(t));
        }
        const double cos_lim = std::cos(35.0 * 3.14159265358979 / 180.0);
        const int N = 4;
        out.hull.reserve(n2 * N * N * 3);
        for (std::size_t t = 0; t < n2; ++t) {
            struct Corner { double r, th, h, nr, nt, nh, u, v; bool pole; };
            Corner cn[3];
            double th_ref = 0;
            bool have_ref = false;
            for (int k = 0; k < 3; ++k) {
                const std::size_t id = static_cast<std::size_t>(w.ids[t * 3 + static_cast<std::size_t>(k)]);
                cn[k].r = R[id], cn[k].h = H[id], cn[k].th = TH[id], cn[k].pole = R[id] < pole;
                cn[k].u = p2[t].uv[k][0], cn[k].v = p2[t].uv[k][1];
                if (!cn[k].pole && !have_ref) th_ref = TH[id], have_ref = true;
            }
            if (!have_ref) continue;   // all three on the axis: nothing to draw
            double ths = 0;
            int nth = 0;
            for (int k = 0; k < 3; ++k) {
                if (cn[k].pole) continue;
                double d = cn[k].th - th_ref;
                while (d > 3.14159265358979) d -= 6.28318530717959;
                while (d < -3.14159265358979) d += 6.28318530717959;
                cn[k].th = th_ref + d;
                ths += cn[k].th, ++nth;
            }
            for (int k = 0; k < 3; ++k) if (cn[k].pole) cn[k].th = ths / nth;
            for (int k = 0; k < 3; ++k) {   // the smoothed normal of the corner, in (radial, tangential, axial)
                const std::size_t id = static_cast<std::size_t>(w.ids[t * 3 + static_cast<std::size_t>(k)]);
                V3 s;
                for (int f : around[id]) if (dot(face[static_cast<std::size_t>(f)].n, face[t].n) > cos_lim) s = s + face[static_cast<std::size_t>(f)].n * face[static_cast<std::size_t>(f)].area;
                V3 nn = norm(s);
                if (len(nn) < 0.5) nn = face[t].n;
                const double ca = std::cos(cn[k].th), sa = std::sin(cn[k].th);
                const V3 er = e1 * ca + e2 * sa, et = e1 * -sa + e2 * ca;
                cn[k].nr = dot(nn, er), cn[k].nt = dot(nn, et), cn[k].nh = dot(nn, ax);
            }
            UfoVertex grid[(N + 1) * (N + 2) / 2];
            auto gi = [&](int i, int j) { return i * (N + 1) - i * (i - 1) / 2 + j; };
            for (int i = 0; i <= N; ++i)
                for (int j = 0; j <= N - i; ++j) {
                    const double b[3] = {1.0 - static_cast<double>(i + j) / N, static_cast<double>(i) / N, static_cast<double>(j) / N};
                    double r = 0, h = 0, nr = 0, nt = 0, nh = 0, u = 0, v = 0, thn = 0, thw = 0;
                    for (int k = 0; k < 3; ++k) {
                        r += b[k] * cn[k].r, h += b[k] * cn[k].h, nr += b[k] * cn[k].nr, nt += b[k] * cn[k].nt, nh += b[k] * cn[k].nh, u += b[k] * cn[k].u, v += b[k] * cn[k].v;
                        if (!cn[k].pole) thn += b[k] * cn[k].th, thw += b[k];
                    }
                    const double th = thw > 1e-9 ? thn / thw : ths / nth;
                    const double ca = std::cos(th), sa = std::sin(th);
                    const V3 er = e1 * ca + e2 * sa, et = e1 * -sa + e2 * ca;
                    const V3 p = cen + ax * h + er * r;
                    V3 n = norm(er * nr + et * nt + ax * nh);
                    UfoVertex &g = grid[gi(i, j)];
                    g.x = static_cast<float>(p.x), g.y = static_cast<float>(p.y), g.z = static_cast<float>(p.z), g.nx = static_cast<float>(n.x), g.ny = static_cast<float>(n.y), g.nz = static_cast<float>(n.z);
                    g.u = static_cast<float>(u), g.v = static_cast<float>(v);
                }
            for (int i = 0; i < N; ++i)
                for (int j = 0; j < N - i; ++j) {
                    out.hull.push_back(grid[gi(i, j)]), out.hull.push_back(grid[gi(i + 1, j)]), out.hull.push_back(grid[gi(i, j + 1)]);
                    if (i + j < N - 1) out.hull.push_back(grid[gi(i + 1, j)]), out.hull.push_back(grid[gi(i + 1, j + 1)]), out.hull.push_back(grid[gi(i, j + 1)]);
                }
        }
        static bool logged = false;
        if (!logged) {
            logged = true;
            {   // B64 (FAULT 38): is the hull a closed surface? boundary edges (used by one triangle) by height and radius
                std::unordered_map<std::uint64_t, int> ec;
                for (std::size_t t = 0; t < n2; ++t) for (int k = 0; k < 3; ++k) { int x = w.ids[t * 3 + static_cast<std::size_t>(k)], y = w.ids[t * 3 + static_cast<std::size_t>((k + 1) % 3)]; if (x > y) std::swap(x, y); ++ec[static_cast<std::uint64_t>(x) << 32 | static_cast<std::uint64_t>(y)]; }
                int nb1 = 0, nbad = 0;
                double hmin = 1e9, hmax = -1e9, rmax = 0;
                for (const auto &kv : ec) {
                    if (kv.second == 1) { ++nb1; const int x = static_cast<int>(kv.first >> 32), y = static_cast<int>(kv.first & 0xFFFFFFFFu); hmin = std::min(hmin, std::min(H[static_cast<std::size_t>(x)], H[static_cast<std::size_t>(y)])), hmax = std::max(hmax, std::max(H[static_cast<std::size_t>(x)], H[static_cast<std::size_t>(y)])), rmax = std::max(rmax, std::max(R[static_cast<std::size_t>(x)], R[static_cast<std::size_t>(y)])); }
                    else if (kv.second > 2) ++nbad;
                }
                double hlo = 1e9, hhi = -1e9;
                for (int id : hull_ids) hlo = std::min(hlo, H[static_cast<std::size_t>(id)]), hhi = std::max(hhi, H[static_cast<std::size_t>(id)]);
                std::fprintf(stderr, "[skyo-ufo] hull topology (aircraft %d): %zu edges, %d boundary edges (open rim; heights %.2f..%.2f, max radius %.2f), %d edges with more than 2 triangles; hull height range %.2f..%.2f\n", aircraft, ec.size(), nb1, hmin, hmax, rmax, nbad, hlo, hhi);
            }
            std::fprintf(stderr, "[skyo-ufo] hull built: %zu triangles from %zu (aircraft %d), axis %.3f %.3f %.3f, variances %.3f %.3f %.3f, %d of %zu face normals turned outward\n", out.hull.size() / 3, n2, aircraft, ax.x, ax.y, ax.z, ev[imin], ev[ia], ev[ib], flipped, n2);
        }
    }
    out.shape_own = want_hull && own_shape;
    out.kind = aircraft == 9 ? (sports ? 3 : 1) : 2;
    out.valid = true;
    out.build_ms = static_cast<float>(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    return true;
}

}  // namespace ufo
}  // namespace skyovr
#endif

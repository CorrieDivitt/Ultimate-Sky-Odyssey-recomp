// Sky Odyssey: the landing guide on the approach to ANY runway: the geometry (runways from the game's list, which runway and which end the aircraft is approaching,
// the guide's path, the terrain check). Pure functions: no game memory is written, nothing is drawn here; vr_landing.h runs them once per game frame, and the offline
// check tools/landing_paths.cpp runs the same code on a RAM dump. Own code (docs\LANDING_GUIDE.md "Any runway"; O = observed, I = inferred there).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace skyo {
namespace landing {

// ---- the trial's path stepping (the exact arithmetic of the trial's helper object; docs\LANDING_GUIDE.md "Recreated")
// the 3 x 3 part of the euler matrix (row vectors, v' = v * M): roll about z, then pitch about x, then yaw about y (angles in degrees)
struct M3 { float r[3][3]; };
inline M3 euler(float pitch_deg, float yaw_deg, float roll_deg) {
    const float k = 0.017453292f;   // pi / 180 as a float
    const float sp = std::sin(pitch_deg * k), cp = std::cos(pitch_deg * k), sy = std::sin(yaw_deg * k), cy = std::cos(yaw_deg * k), sr = std::sin(roll_deg * k), cr = std::cos(roll_deg * k);
    const float Rz[3][3] = {{cr, sr, 0}, {-sr, cr, 0}, {0, 0, 1}}, Rx[3][3] = {{1, 0, 0}, {0, cp, sp}, {0, -sp, cp}}, Ry[3][3] = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}};
    float A[3][3], B[3][3];
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { float s = 0; for (int t = 0; t < 3; ++t) s += Rz[i][t] * Rx[t][j]; A[i][j] = s; }
    M3 m;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { float s = 0; for (int t = 0; t < 3; ++t) s += A[i][t] * Ry[t][j]; B[i][j] = s; }
    std::memcpy(m.r, B, sizeof B);
    return m;
}
// move a position (int, 1/32768 m) by the vector (0, vy, vz) given in the frame of (pitch, yaw): the trial converts to 1/32768 m with a cut toward zero
inline void step_pos(std::int64_t *pos, float pitch, float yaw, float vy, float vz) {
    const M3 m = euler(pitch, yaw, 0.0f);
    for (int k = 0; k < 3; ++k) {
        const float d = vy * m.r[1][k] + vz * m.r[2][k];
        pos[k] += static_cast<std::int64_t>(static_cast<std::int32_t>(d * 32768.0f));
    }
}

// ---- a path: where it starts and how it turns. The trial's: start = the goal runway's centre, first move 200 m along the heading and 1 m up; stage 4: heading 135, pitch +0.8 and yaw +0.6 per plate;
// stage 7: heading 90, +0.6 and +0.9. Ours: start on the runway's own axis (the trial's start is 196 m inside its 792 m long runway's end), no first move but 1 m up, pitch +dp, yaw +-0.6 or 0.
struct PathSpec {
    std::int64_t start[3] = {};
    float yaw0 = 0, dp = 0.8f, dy = 0.0f, first_vz = 0.0f;
    bool trial = false;   // the trial's own numbers
};
constexpr int kPlates = 25;
struct Path { std::int64_t pos[kPlates][3]; float pitch[kPlates], yaw[kPlates]; };
// the whole path at once: plate n (1 to 25) is made at the object's position with the pitch and yaw it has before that call's turn and step (the trial: state 2, then 25 calls of state 3)
inline void make_path(const PathSpec &s, Path &o) {
    std::int64_t pos[3] = {s.start[0], s.start[1], s.start[2]};
    float pitch = 0.0f, yaw = s.yaw0;
    step_pos(pos, pitch, yaw, -1.0f, s.first_vz);
    for (int n = 0; n < kPlates; ++n) {
        for (int k = 0; k < 3; ++k) o.pos[n][k] = pos[k];
        o.pitch[n] = pitch, o.yaw[n] = yaw;
        pitch += s.dp, yaw += s.dy;
        step_pos(pos, pitch, yaw, 0.0f, 60.0f);
    }
}

// ---- terrain: a 100 m raster of the highest surface point (build\farland\heightmap.bin from tools\farland\build_heightmap.py; derived from the owner's disc: never in git)
struct Terrain {
    std::vector<std::int16_t> h;
    int cell = 100, w = 0, hh = 0;
    bool ok() const { return !h.empty(); }
    bool load(const char *path) {
        std::FILE *f = std::fopen(path, "rb");
        if (!f) return false;
        std::uint32_t hd[5] = {};
        bool good = std::fread(hd, 4, 5, f) == 5 && hd[0] == 0x4D484B53u && hd[1] == 1 && hd[2] >= 10 && hd[3] > 0 && hd[4] > 0 && hd[3] * static_cast<std::uint64_t>(hd[4]) < (1u << 28);
        if (good) {
            cell = static_cast<int>(hd[2]), w = static_cast<int>(hd[3]), hh = static_cast<int>(hd[4]);
            h.resize(static_cast<std::size_t>(w) * hh);
            good = std::fread(h.data(), 2, h.size(), f) == h.size();
        }
        std::fclose(f);
        if (!good) h.clear();
        return good;
    }
    // metres above the game's zero level (y up); off the map or the sea = 0 (the sea bed is not a hazard)
    double up(double x, double z) const {
        if (h.empty()) return 0.0;
        const int ix = static_cast<int>(std::floor(x / cell)), iz = static_cast<int>(std::floor(z / cell));
        if (ix < 0 || iz < 0 || ix >= w || iz >= hh) return 0.0;
        const int v = h[static_cast<std::size_t>(iz) * w + ix];
        return v > 0 ? v : 0.0;
    }
    // the highest of the point and four more at +-r metres (a plate is 40 m across)
    double up_wide(double x, double z, double r) const {
        double m = up(x, z);
        m = std::max(m, up(x + r, z)), m = std::max(m, up(x - r, z)), m = std::max(m, up(x, z + r)), m = std::max(m, up(x, z - r));
        return m;
    }
};

// ---- runways: the game's list (a ring of nodes from 0x28BDC0: +0 next, +8 record; record: id at +0, four corners x / z as int64 at +8 / +0x10, +0x18 / +0x20, +0x28 / +0x30, +0x38 / +0x40, height at +0x48; 1/32768 m, y down)
inline std::uint32_t rd32(const std::uint8_t *r, std::uint32_t a) { std::uint32_t v; std::memcpy(&v, r + a, 4); return v; }
inline std::int64_t rd64(const std::uint8_t *r, std::uint32_t a) { std::int64_t v; std::memcpy(&v, r + a, 8); return v; }
constexpr std::uint32_t kRunwayHeadAddr = 0x28BDC0;
struct Runway {
    std::uint32_t id = 0, rec = 0;
    double c[3] = {};            // centre x, y (DOWN, the record's height), z in metres
    double corner[4][2] = {};
    double ax[2][2] = {};        // up to two axes (unit x, z): [0] the long one; [1] the other one when the area is near-square (an airfield, not a strip)
    double half[2] = {};         // half extent along each axis
    int naxes = 1;
    bool buried = false;         // the terrain over the record is far above it: not a landable surface
    double up() const { return -c[1]; }
};
inline bool read_runways(const std::uint8_t *ram, std::vector<Runway> &out) {
    out.clear();
    std::uint32_t node = rd32(ram, kRunwayHeadAddr);
    for (int guard = 0; node != kRunwayHeadAddr && node != 0 && node < 0x01FF0000u && guard < 256; ++guard) {
        const std::uint32_t rec = rd32(ram, node + 8);
        if (rec != 0 && rec < 0x01FF0000u) {
            Runway r;
            r.id = static_cast<std::uint32_t>(rd64(ram, rec)), r.rec = rec;
            double cx = 0, cz = 0;
            for (int i = 0; i < 4; ++i) {
                r.corner[i][0] = rd64(ram, rec + 8 + 16 * i) / 32768.0, r.corner[i][1] = rd64(ram, rec + 16 + 16 * i) / 32768.0;
                cx += r.corner[i][0] * 0.25, cz += r.corner[i][1] * 0.25;
            }
            r.c[0] = cx, r.c[1] = rd64(ram, rec + 0x48) / 32768.0, r.c[2] = cz;
            const double e01[2] = {r.corner[1][0] - r.corner[0][0], r.corner[1][1] - r.corner[0][1]}, e12[2] = {r.corner[2][0] - r.corner[1][0], r.corner[2][1] - r.corner[1][1]};
            const double l01 = std::hypot(e01[0], e01[1]), l12 = std::hypot(e12[0], e12[1]);
            if (l01 > 1.0 && l12 > 1.0) {
                const bool first = l01 >= l12;
                const double *eL = first ? e01 : e12, *eS = first ? e12 : e01;
                const double lL = first ? l01 : l12, lS = first ? l12 : l01;
                r.ax[0][0] = eL[0] / lL, r.ax[0][1] = eL[1] / lL, r.half[0] = lL * 0.5;
                r.ax[1][0] = eS[0] / lS, r.ax[1][1] = eS[1] / lS, r.half[1] = lS * 0.5;
                r.naxes = lL < 1.6 * lS ? 2 : 1;   // near-square: both axes can be approached along
                out.push_back(r);
            }
        }
        node = rd32(ram, node);
    }
    return !out.empty();
}
// a record whose area lies far under the terrain (4 of the 5 points, centre and corners, have terrain 60 m or more above its height) is no landable surface
inline bool is_buried(const Runway &r, const Terrain &t) {
    if (!t.ok()) return false;
    int n = 0;
    if (t.up(r.c[0], r.c[2]) > r.up() + 60.0) ++n;
    for (int i = 0; i < 4; ++i) if (t.up(r.corner[i][0], r.corner[i][1]) > r.up() + 60.0) ++n;
    return n >= 4;
}

// ---- which runway and which end the aircraft is approaching
struct Plane {
    double p[3] = {};            // position x, y (down), z in metres
    double v[2] = {};            // horizontal velocity per tick (x, z), smoothed over about 16 ticks
    double hag = 100.0;          // height above ground in metres (the game's own word)
    bool moving = false;         // |v| is large enough to have a direction
};
constexpr double kTrigger = 2200.0, kRemove = 2500.0, kMaxAbove = 1000.0, kMinAbove = 8.0;
struct Cand { int ri = -1, axis = 0, eps = 1; double score = 1e9, d3 = 0; };
// is the aircraft approaching runway r over its end eps (+1 / -1) of axis a? relax = 1 for choosing, more for keeping a choice (hysteresis). score: smaller = better aligned
inline bool approach_ok(const Runway &r, int axis, int eps, const Plane &pl, double relax, double *score, double *d3out = nullptr) {
    const double dx = pl.p[0] - r.c[0], dy = pl.p[1] - r.c[1], dz = pl.p[2] - r.c[2];
    const double d3 = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (d3out) *d3out = d3;
    if (!pl.moving) return false;
    const double above = -(pl.p[1] - r.c[1]);   // metres above the runway
    if (above > kMaxAbove * relax || above < -50.0) return false;
    const double *a = r.ax[axis];
    const double ox = eps * a[0], oz = eps * a[1];                // the way out of the runway over this end
    const double s = dx * ox + dz * oz;                           // distance of the aircraft along it: > 0 = on this end's side
    const double lat = dx * -oz + dz * ox;                        // across
    if (s <= 0.0) return false;
    const double vl = std::hypot(pl.v[0], pl.v[1]);
    const double cosv = -(pl.v[0] * ox + pl.v[1] * oz) / vl;      // the heading against the landing direction (into the runway over this end)
    const double hd = std::hypot(dx, dz);
    const double cosb = hd > 1.0 ? -(pl.v[0] * dx + pl.v[1] * dz) / (vl * hd) : 1.0;   // the heading against the bearing to the centre
    const double c50 = std::cos(50.0 * relax * 3.14159265358979 / 180.0), c45 = std::cos(45.0 * relax * 3.14159265358979 / 180.0);
    if (relax >= 2.0) { if (cosv < 0.0 || cosb < 0.0) return false; }
    else if (cosv < c50 || cosb < c45) return false;
    if (std::fabs(lat) > (0.45 * s + 350.0) * relax) return false;
    if (score) *score = std::acos(std::min(1.0, std::max(-1.0, cosv))) * 57.29578 + std::fabs(lat) / std::max(s, 200.0) * 20.0;
    return true;
}

// ---- the path for a runway end and its terrain check
struct PathChoice {
    PathSpec spec;
    Path path;
    int bend = 0;               // +1 = the path bends to the right of the way out (its outward yaw grows), -1 left, 0 straight
    float dp = 0.8f;
    double margin = 0.0;        // lowest (clearance - required) over the whole path, metres; < 0 = the terrain is in the way
    double minclr = 0.0;        // lowest clearance beyond 150 m from the start, metres
    bool terrain_checked = false, safe = true, blocked = false, trial = false;   // safe: clears everywhere; blocked: the best of the 12 tries has terrain more than kBlocked metres in the way (no guide is made)
    int tried = 0;
};
constexpr double kBlocked = 100.0;
constexpr double kBendStep = 0.6;   // yaw per plate (the trial's stage 4 value): 25 plates turn 15 degrees
// the clearance the path must have over the terrain at distance d along it: nothing over the runway's first 150 m (the path starts on the runway), then 1 m growing to 12 m
inline double required_clearance(double d) { return d < 150.0 ? -4.0 : std::min(12.0, 1.0 + 0.03 * (d - 150.0)); }
inline void check_path(const Path &p, const std::int64_t start[3], const Terrain &t, double &margin, double &minclr) {
    margin = 1e9, minclr = 1e9;
    double d = 0;
    double q[3] = {start[0] / 32768.0, start[1] / 32768.0, start[2] / 32768.0};
    for (int n = 0; n < kPlates; ++n) {
        const double e[3] = {p.pos[n][0] / 32768.0, p.pos[n][1] / 32768.0, p.pos[n][2] / 32768.0};
        const double len = std::sqrt((e[0] - q[0]) * (e[0] - q[0]) + (e[1] - q[1]) * (e[1] - q[1]) + (e[2] - q[2]) * (e[2] - q[2]));
        const int steps = std::max(1, static_cast<int>(len / 15.0));
        for (int i = 1; i <= steps; ++i) {
            const double f = static_cast<double>(i) / steps, x = q[0] + (e[0] - q[0]) * f, y = q[1] + (e[1] - q[1]) * f, z = q[2] + (e[2] - q[2]) * f, dd = d + len * f;
            const double clr = -y - t.up_wide(x, z, 20.0);
            margin = std::min(margin, clr - required_clearance(dd));
            if (dd >= 150.0) minclr = std::min(minclr, clr);
        }
        d += len;
        q[0] = e[0], q[1] = e[1], q[2] = e[2];
    }
}
// choose the path for end eps of axis `axis` of runway r when the aircraft is at pl: the bend that clears the terrain and fits the side the aircraft comes from best; if none clears, a steeper climb
inline void choose_path(const Runway &r, int axis, int eps, const Plane &pl, const Terrain &t, PathChoice &out) {
    const double *a = r.ax[axis];
    const double ox = eps * a[0], oz = eps * a[1];
    const double lat = (pl.p[0] - r.c[0]) * -oz + (pl.p[2] - r.c[2]) * ox;   // + = the aircraft is to the right of the way out (facing out)
    const int want = lat > 150.0 ? 1 : lat < -150.0 ? -1 : 0;
    int order[3] = {want, 0, -want};
    if (want == 0) order[1] = 1, order[2] = -1;
    const float dps[4] = {0.8f, 1.1f, 1.5f, 2.0f};   // the trial's climb; steeper if the terrain is in the way
    const double d0 = std::max(r.half[axis] - 196.0, 0.0);   // the trial's start is 200 m from its centre = 196 m inside the runway's end
    PathChoice best;
    best.margin = -1e9;
    int tried = 0;
    for (int di = 0; di < 4; ++di) {
        for (int oi = 0; oi < 3; ++oi) {
            const int bend = order[oi];
            PathChoice c;
            c.bend = bend, c.dp = dps[di];
            c.spec.yaw0 = static_cast<float>(std::atan2(ox, oz) * 57.29577951308232);
            c.spec.dp = dps[di], c.spec.dy = static_cast<float>(bend * kBendStep), c.spec.first_vz = 0.0f;
            c.spec.start[0] = static_cast<std::int64_t>((r.c[0] + ox * d0) * 32768.0), c.spec.start[1] = static_cast<std::int64_t>(r.c[1] * 32768.0), c.spec.start[2] = static_cast<std::int64_t>((r.c[2] + oz * d0) * 32768.0);
            make_path(c.spec, c.path);
            c.terrain_checked = t.ok();
            if (t.ok()) check_path(c.path, c.spec.start, t, c.margin, c.minclr); else c.margin = 0, c.minclr = 0;
            ++tried;
            if (c.margin > best.margin + 1e-9 || best.margin < -1e8) best = c;   // the first best margin wins ties: the preference order is the loop's
            if (c.margin >= 0.0) { best = c; best.tried = tried; best.safe = true; out = best; return; }
        }
    }
    best.tried = tried, best.safe = false, best.blocked = best.margin < -kBlocked;
    out = best;
}
// the trial's own path (stage 4: heading 135, +0.8 / +0.6; stage 7: heading 90, +0.6 / +0.9) from the goal runway's centre
inline void trial_path(const Runway &r, int stage, PathChoice &out) {
    out = PathChoice();
    out.trial = true, out.spec.trial = true;
    out.spec.start[0] = static_cast<std::int64_t>(r.c[0] * 32768.0), out.spec.start[1] = static_cast<std::int64_t>(r.c[1] * 32768.0), out.spec.start[2] = static_cast<std::int64_t>(r.c[2] * 32768.0);
    out.spec.yaw0 = stage == 4 ? 135.0f : 90.0f, out.spec.dp = stage == 4 ? 0.8f : 0.6f, out.spec.dy = stage == 4 ? 0.6f : 0.9f, out.spec.first_vz = 200.0f;
    out.dp = out.spec.dp, out.bend = 1;
    make_path(out.spec, out.path);
}

}  // namespace landing
}  // namespace skyo

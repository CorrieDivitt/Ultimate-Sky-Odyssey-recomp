// B193 (docs\BRIEFING_VR.md): mission briefings as real 3D scenes, VR only. SKYO_VR_BRIEFING 0 = the flat panel (default), 1 = INSIDE, 2 = TABLE.
// Here: the switch, the read of the game's briefing scene from EE memory at the vblank (read only, every address and count checked) and the textured plane taken from the game's own prims.
// The drawing is vr_briefing.inc. Facts: build\i193 (ram.py is the same parser).
#pragma once
#include "vr_mesh.h"

#include <string>
#include <map>
#include <unordered_set>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <mutex>

namespace skyo {
namespace brief {

using skyovr::Draw;
using skyovr::DrawKey;
using skyovr::Vertex;

struct Cfg {
    int look = 0, key = 0x42, pad = 1;
    bool still = false;
    float plane = 0.0f, plane_cm = 2.5f;   // TABLE plane: a factor (plane_set) or a size across in cm
    struct Step { std::uint64_t field; int look; float yaw, pitch; };
    bool plane_set = false;   // SKYO_VR_BRIEFING_PLANE given as a factor: used as it is
    std::vector<Step> test;   // SKYO_VR_BRIEFING_TEST="field:look[:yaw:pitch],..." (look 3 = from the game's own camera); test only
};
inline const Cfg &cfg() {
    static const Cfg c = [] {
        Cfg r;
        auto num = [](const char *n, double d) { const char *v = std::getenv(n); return v && *v ? std::strtod(v, nullptr) : d; };
        const int l = static_cast<int>(num("SKYO_VR_BRIEFING", 0));
        r.look = l == 1 || l == 2 ? l : 0;
        const char *k = std::getenv("SKYO_VR_BRIEFING_KEY");
        r.key = k && *k ? static_cast<int>(std::strtol(k, nullptr, 0)) : 0x42;
        r.pad = static_cast<int>(num("SKYO_VR_BRIEFING_PAD", 1));
        r.still = num("SKYO_VR_BRIEFING_STILL", 0) != 0;
        if (const char *p = std::getenv("SKYO_VR_BRIEFING_PLANE"); p && *p) {   // "6cm" = across; a plain number = enlargement factor
            char *e = nullptr;
            const double n = std::strtod(p, &e);
            if (e != p && (e[0] == 'c' || e[0] == 'C') && (e[1] == 'm' || e[1] == 'M')) r.plane_cm = static_cast<float>(std::min(20.0, std::max(1.0, n)));
            else if (e != p) r.plane_set = true, r.plane = static_cast<float>(std::min(20.0, std::max(1.0, n)));
        }
        for (const char *q = std::getenv("SKYO_VR_BRIEFING_TEST"); q && *q;) {
            char *e = nullptr;
            Cfg::Step s{0, 0, 0, 0};
            s.field = std::strtoull(q, &e, 10);
            if (e == q || *e != ':') break;
            s.look = static_cast<int>(std::strtol(e + 1, &e, 10));
            if (*e == ':') s.yaw = std::strtof(e + 1, &e);
            if (*e == ':') s.pitch = std::strtof(e + 1, &e);
            r.test.push_back(s);
            q = *e == ',' ? e + 1 : e;
        }
        return r;
    }();
    return c;
}
inline const char *look_name(int l) { return l == 1 ? "INSIDE" : l == 2 ? "TABLE" : l == 3 ? "GAME CAMERA (test)" : "OFF (flat panel)"; }
inline std::atomic<int> g_look{-1};          // live look; -1 = cfg().look
inline std::atomic<bool> g_xr_focused{false};  // the headset session is FOCUSED (vr_render.cpp): the toggle key then counts as with our window in front
inline std::atomic<bool> g_possible{false};  // switch on and a briefing on screen: the toggle is live and swallowed
// B210: PC OPTIONS > VR > MISSION BRIEFING (key SKYO_VR_BRIEFING, 0 flat, 2 table, 1 inside). g_look (R3 / B) holds for this session only and never changes the option.
inline std::atomic<int> g_option{-1};        // set by the menu; -1 = cfg().look (environment or settings file)
inline int option() { const int o = g_option.load(); return o < 0 ? cfg().look : o; }
inline int look() { const int l = g_look.load(); return l < 0 ? option() : l; }
inline void set_option(int v) {
    g_option.store(v == 1 || v == 2 ? v : 0), g_look.store(-1);
    std::fprintf(stderr, "[skyo-brief] option MISSION BRIEFING -> %s (PC OPTIONS)\n", look_name(option()));
}
inline void toggle(const char *why, std::uint64_t field) {
    const int n = (look() + 1) % 3;
    g_look.store(n);
    std::fprintf(stderr, "[skyo-brief] look -> %s (%s, field %llu)\n", look_name(n), why, static_cast<unsigned long long>(field));
}

// ---- B214: the player turns, tilts and zooms the TABLE. SKYO_VR_BRIEFING_TURN=0: off (as before). Right stick: left / right turns, up / down tilts; R1 / R2 zoom in, L1 / L2 zoom out.
// The pad filter (below, once per game field) takes these from the game while the TABLE is on and leaves what is asked for here; the renderer moves the table on every display frame.
inline bool turn_enabled() { static const bool on = [] { const char *e = std::getenv("SKYO_VR_BRIEFING_TURN"); return !(e && e[0] == '0' && !e[1]); }(); return on; }
inline std::atomic<bool> g_table{false};                                   // a TABLE briefing is on show and the switch is on
inline std::atomic<float> g_turn_x{0.0f}, g_turn_y{0.0f}, g_turn_z{0.0f};  // -1..1: turn (+ = near edge to the right), tilt (+ = stick back), zoom (+ = in)
inline std::atomic<std::uint32_t> g_turn_reset{0};   // B216: short L3 presses (the renderer brings the table back to normal)
inline std::atomic<bool> g_l3_taken{false};          // B216: L3 is down in a TABLE briefing: its flight job (hide the parts) does not fire for this press
inline void turn_clear() { g_turn_x.store(0.0f), g_turn_y.store(0.0f), g_turn_z.store(0.0f); }
struct TurnStep { std::uint64_t field; float turn, tilt, zoom; };
inline const std::vector<TurnStep> &turn_test() {   // SKYO_VR_BRIEFING_TURN_TEST="field:turn:tilt:zoom,..." (degrees, factor): the position from that field on; test only
    static const std::vector<TurnStep> v = [] {
        std::vector<TurnStep> r;
        for (const char *q = std::getenv("SKYO_VR_BRIEFING_TURN_TEST"); q && *q;) {
            char *e = nullptr;
            TurnStep s{0, 0.0f, 0.0f, 1.0f};
            s.field = std::strtoull(q, &e, 10);
            if (e == q || *e != ':') break;
            s.turn = std::strtof(e + 1, &e);
            if (*e == ':') s.tilt = std::strtof(e + 1, &e);
            if (*e == ':') s.zoom = std::strtof(e + 1, &e);
            r.push_back(s);
            q = *e == ',' ? e + 1 : e;
        }
        return r;
    }();
    return v;
}
// buttons: the game's pad word (L3 2, L2 0x100, R2 0x200, L1 0x400, R1 0x800); axes: right stick x, y (128 = centre, y 0 = up). With L3 held nothing is taken (quick save / load, world size).
inline bool turn_pad(std::uint16_t &buttons, std::uint8_t *axes) {
    static std::uint16_t held = 0;   // shoulder buttons taken: they stay ours until let go, also when the TABLE goes away meanwhile
    if (!turn_enabled()) return false;
    const bool table = g_table.load(), l3 = (buttons & 2u) != 0;
    {   // B216: L3 down and up within 24 fields (0.4 s), the TABLE on all the time, no other button, right stick at rest (the left stick is not looked at: pressing L3 moves it)
        static int down = 0;
        static bool clean = false;
        if (l3) {
            if (!down) clean = true;
            down = std::min(down + 1, 1000);
            clean = clean && table && (buttons & ~2u) == 0 && std::abs(static_cast<int>(axes[0]) - 128) <= 24 && std::abs(static_cast<int>(axes[1]) - 128) <= 24;
        } else {
            if (down && down <= 24 && clean && table) g_turn_reset.fetch_add(1);
            down = 0;
        }
        g_l3_taken.store(l3 && table);
    }
    if (table && !l3) held = static_cast<std::uint16_t>(held | (buttons & 0x0F00u));
    held = static_cast<std::uint16_t>(held & buttons);
    buttons = static_cast<std::uint16_t>(buttons & ~held);
    bool changed = held != 0;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    if (table && !l3) {
        auto shape = [](std::uint8_t b) {   // dead zone 0.2, soft curve
            const float v = std::max(-1.0f, std::min(1.0f, (static_cast<int>(b) - 128) / 127.0f)), m = (std::fabs(v) - 0.2f) / 0.8f;
            return m > 0.0f ? std::copysign(std::pow(m, 1.6f), v) : 0.0f;
        };
        x = shape(axes[0]), y = shape(axes[1]);
        z = ((held & 0x0A00u) ? 1.0f : 0.0f) - ((held & 0x0500u) ? 1.0f : 0.0f);
        changed = changed || axes[0] != 128 || axes[1] != 128;
        axes[0] = axes[1] = 128;   // the camera rig does not move meanwhile
    }
    g_turn_x.store(x), g_turn_y.store(y), g_turn_z.store(z);
    return changed;
}

// ---- the scene -------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Model {   // one slot's triangles in its own space (game metres, y down), colours 0..255 with 128 = 1.0
    std::vector<float> p, c;   // 9 floats per triangle each
    float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
    // B203: triangles the game may draw differently from their vertex colours: textured ones and pure white untextured ones (the air current). One part per primitive list and kind.
    struct Part { std::uint64_t key; bool textured; float lo[3], hi[3]; };
    std::vector<Part> parts;
    std::vector<std::int16_t> part;   // per triangle: index into parts, -1 = ordinary
    std::vector<float> uv;            // 6 floats per triangle (0 when untextured)
    std::vector<std::vector<std::uint32_t>> grid;   // land only: triangles per cell, for the ground height under the eye
    static constexpr int kGrid = 48;
    std::uint64_t id = 0;   // a serial number: names the model (an address can be used again)
    std::size_t tris() const { return p.size() / 9; }
    void build_grid() {
        grid.assign(kGrid * kGrid, {});
        for (std::size_t t = 0; t < tris(); ++t) {
            const float *v = &p[t * 9];
            const int x0 = cell(std::min({v[0], v[3], v[6]}), 0), x1 = cell(std::max({v[0], v[3], v[6]}), 0);
            const int z0 = cell(std::min({v[2], v[5], v[8]}), 2), z1 = cell(std::max({v[2], v[5], v[8]}), 2);
            for (int z = z0; z <= z1; ++z)
                for (int x = x0; x <= x1; ++x) grid[z * kGrid + x].push_back(static_cast<std::uint32_t>(t));
        }
    }
    int cell(float v, int axis) const { return std::min(kGrid - 1, std::max(0, static_cast<int>((v - lo[axis]) / std::max(1.0f, hi[axis] - lo[axis]) * kGrid))); }
    // game y (down) of the highest surface at (x, z) that is at or below an eye at height `eye` (1 m of slack), the sea (y = 0) at least: a roof or tunnel over the eye does not count
    float ground(float x, float z, float eye) const {
        float best = 0.0f;
        if (grid.empty() || x < lo[0] || x > hi[0] || z < lo[2] || z > hi[2]) return best;
        for (std::uint32_t t : grid[cell(z, 2) * kGrid + cell(x, 0)]) {
            const float *v = &p[t * 9];
            const float d = (v[5] - v[8]) * (v[0] - v[6]) + (v[6] - v[3]) * (v[2] - v[8]);
            if (std::fabs(d) < 1e-3f) continue;
            const float a = ((v[5] - v[8]) * (x - v[6]) + (v[6] - v[3]) * (z - v[8])) / d, b = ((v[8] - v[2]) * (x - v[6]) + (v[0] - v[6]) * (z - v[8])) / d;
            if (a < -0.001f || b < -0.001f || a + b > 1.001f) continue;
            const float h = a * v[1] + b * v[4] + (1 - a - b) * v[7];
            if (h >= eye - 1.0f) best = std::min(best, h);
        }
        return best;
    }
};
struct Pose { float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; bool on = false; };   // the game's row-vector matrix (rotation) with the position in row 3
struct Snap {
    std::uint64_t field = 0, serial = 0, cut = 0;
    int look = 0, mission = -1, mode = 0, aircraft = -1;
    float yaw = 0, pitch = 0;   // test only
    std::shared_ptr<const Model> land, plane, obj[2];   // obj: slots 2 and 3 (carrier, ship, targets)
    Pose plane_pose, obj_pose[2];
    float draw_eye[3] = {};   // the eye the field was drawn from (0x57A830)
    int eye_turns[3] = {};    // B216: turns of 2^32 taken off it
    float eye[3] = {}, target[3] = {}, view[16] = {};
    std::vector<float> trail;   // xyz, newest first
    bool plane_still = false;
};

// ---- EE memory -------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Ram {
    const std::uint8_t *d;
    static constexpr std::uint32_t kSize = 0x2000000;
    bool ok(std::uint32_t a, std::uint32_t n) const { return a >= 0x80000 && n <= kSize && a <= kSize - n; }
    template <class T> T at(std::uint32_t a) const { T v{}; if (ok(a, sizeof v)) std::memcpy(&v, d + a, sizeof v); return v; }
    std::uint32_t u(std::uint32_t a) const { return at<std::uint32_t>(a); }
    bool floats(std::uint32_t a, float *o, int n, float limit = 1e5f) const {
        if (!ok(a, 4u * n)) return false;
        std::memcpy(o, d + a, 4u * n);
        for (int i = 0; i < n; ++i)
            if (!(std::fabs(o[i]) <= limit)) return false;
        return true;
    }
    bool fixed3(std::uint32_t a, float *o) const {   // 3 x s64 / 32768
        for (int i = 0; i < 3; ++i) {
            o[i] = static_cast<float>(static_cast<double>(at<std::int64_t>(a + 8 * i)) / 32768.0);
            if (!(std::fabs(o[i]) <= 1e5f)) return false;
        }
        return true;
    }
};
constexpr std::uint32_t kSlot = 0x458040, kSlotStride = 0x700, kEntry = 0x3BC380, kRecLo = 0x380000;

inline bool slot_cxm(const Ram &r, int s, std::uint32_t *first_cx, int *nodes) {
    const std::uint32_t b = kSlot + kSlotStride * s;
    const int n = r.at<std::uint16_t>(b + 0x1B8);
    if (!r.u(b + 0x17C) || n <= 0 || n >= 600) return false;
    const int id = r.at<std::uint16_t>(b + 0x1C4);
    if (id >= 0x4000) return false;
    *first_cx = r.u(kEntry + 64u * id + 16), *nodes = n;
    return true;
}
inline bool slot_pose(const Ram &r, int s, Pose &o) {
    const std::uint32_t b = kSlot + kSlotStride * s;
    float m[16], pos[3];
    if (!r.floats(b + 0xB0, m, 16) || !r.fixed3(b + 0x30, pos)) return false;
    std::memcpy(o.m, m, sizeof m);
    o.m[3] = o.m[7] = o.m[11] = 0.0f, o.m[12] = pos[0], o.m[13] = pos[1], o.m[14] = pos[2], o.m[15] = 1.0f;
    o.on = true;
    return true;
}
// one slot's model: node matrices up the parent chain, then the CXM primitive lists
inline std::shared_ptr<const Model> read_model(const Ram &r, int s, const char **why) {
    auto out = std::make_shared<Model>();
    const std::uint32_t b = kSlot + kSlotStride * s;
    const int n = r.at<std::uint16_t>(b + 0x1B8);
    *why = "node count";
    if (n <= 0 || n >= 600) return nullptr;
    for (int k = 0; k < n; ++k) {
        const int id = r.at<std::uint16_t>(b + 0x1C4 + 2 * k);
        if (id >= 0x4000) break;
        const std::uint32_t e = kEntry + 64u * id;
        if (!r.u(e)) continue;
        std::uint32_t rec = r.u(e + 8), pl = r.u(e + 12);
        const std::uint32_t cx = r.u(e + 16);
        *why = "model header";
        if (!r.ok(cx, 64) || std::memcmp(r.d + cx, "CXM", 3) != 0) return nullptr;
        std::uint32_t h[16];
        std::memcpy(h, r.d + cx, sizeof h);
        const std::uint32_t vo = h[5] >= cx ? h[5] : cx + h[5], co = h[8] >= cx ? h[8] : cx + h[8];
        if (pl < 0x100000 && pl + cx < Ram::kSize && h[11] && pl < cx) pl += cx;
        double M[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        for (int depth = 0; rec >= kRecLo && rec < kEntry && depth < 64; ++depth, rec = r.u(rec + 4)) {
            float L[16];
            *why = "node matrix";
            if (!r.floats(rec + 0x110, L, 16)) return nullptr;
            double T[16];
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 4; ++j) T[i * 4 + j] = M[i * 4] * L[j] + M[i * 4 + 1] * L[4 + j] + M[i * 4 + 2] * L[8 + j] + M[i * 4 + 3] * L[12 + j];
            std::memcpy(M, T, sizeof M);
        }
        std::uint32_t p = pl;
        for (int group = 0; group < 4000; ++group) {
            *why = "primitive list";
            if (!r.ok(p, 4)) return nullptr;
            int part_of[2] = {-1, -1};   // B203: this list's textured / white part
            const unsigned t = r.at<std::uint16_t>(p), c = r.at<std::uint16_t>(p + 2);
            p += 4;
            if (!c) break;
            const int q = t & 8 ? 4 : 3, nn = t & 2 ? q : 1, nc = t & 4 ? q : 1, stride = q + nn + nc + (t & 1 ? q : 0);
            if (!r.ok(p, 2u * stride * c) || out->tris() + 2 * c > 30000) return nullptr;
            for (unsigned f = 0; f < c; ++f, p += 2 * stride) {
                float v[4][3], col[4][3], uv[4][2] = {};
                const std::uint32_t uvo = h[9] >= cx ? h[9] : cx + h[9];
                bool white = (t & 1) == 0;
                for (int j = 0; j < q; ++j) {
                    float a[3], cc[3];
                    *why = "vertex";
                    if (!r.floats(vo + 16u * r.at<std::uint16_t>(p + 2 * j), a, 3) || !r.floats(co + 16u * r.at<std::uint16_t>(p + 2 * (q + nn + (t & 4 ? j : 0))), cc, 3, 1024.0f)) return nullptr;
                    for (int i = 0; i < 3; ++i) {
                        v[j][i] = static_cast<float>(a[0] * M[i] + a[1] * M[4 + i] + a[2] * M[8 + i] + M[12 + i]);
                        col[j][i] = cc[i];
                    }
                    white = white && cc[0] >= 254.5f && cc[1] >= 254.5f && cc[2] >= 254.5f;
                    if (t & 1) r.floats(uvo + 8u * r.at<std::uint16_t>(p + 2 * (q + nn + nc + j)), uv[j], 2);   // B204: the CXM UV table is 8 bytes an entry (two floats); vertex and colour entries are 16
                }
                const int kind = t & 1 ? 0 : white ? 1 : -1;
                if (kind >= 0 && part_of[kind] < 0 && out->parts.size() < 200) {
                    const std::uint64_t key = static_cast<std::uint64_t>(cx) << 24 | static_cast<std::uint64_t>(k) << 12 | static_cast<std::uint64_t>(group & 0x7FF) << 1 | static_cast<std::uint64_t>(kind);
                    part_of[kind] = static_cast<int>(out->parts.size());
                    out->parts.push_back({key, kind == 0, {1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}});
                }
                const int pi = kind >= 0 ? part_of[kind] : -1;
                static const int tri[2][3] = {{0, 1, 2}, {0, 2, 3}};
                for (int h3 = 0; h3 < (q == 4 ? 2 : 1); ++h3)
                {
                    out->part.push_back(static_cast<std::int16_t>(pi));
                    for (int j = 0; j < 3; ++j) {
                        out->uv.push_back(uv[tri[h3][j]][0]), out->uv.push_back(uv[tri[h3][j]][1]);
                        for (int i = 0; i < 3; ++i) {
                            const float x = v[tri[h3][j]][i];
                            out->p.push_back(x), out->c.push_back(col[tri[h3][j]][i]);
                            out->lo[i] = std::min(out->lo[i], x), out->hi[i] = std::max(out->hi[i], x);
                            if (pi >= 0) out->parts[pi].lo[i] = std::min(out->parts[pi].lo[i], x), out->parts[pi].hi[i] = std::max(out->parts[pi].hi[i], x);
                        }
                    }
                }
            }
        }
    }
    static std::atomic<std::uint64_t> ids{0};
    out->id = ++ids;
    *why = "no triangles";
    return out->tris() ? out : nullptr;
}

// ---- the vblank side (EE thread) and the hand-over to the mesh builder ----------------------------------------------------------------------------------------------------
struct PlaneTex {
    std::vector<Vertex> verts;   // plane space, game metres
    std::vector<Draw> draws;
    std::uint64_t serial = 0;   // the briefing it was taken in
};
struct Learned { DrawKey key; float rgb[3]; float alpha; bool translucent; };   // B203: how the game draws a part (alpha 0..128)
struct PlaneStore {
    std::mutex m;
    std::shared_ptr<const PlaneTex> tex;
    std::map<std::uint64_t, std::shared_ptr<const PlaneTex>> kept;   // B206: the last capture per aircraft (0x283F24, and the triangle count of its model in memory), for a briefing that has none yet
    std::map<std::uint64_t, Learned> parts;   // B203, by Model::Part::key
    std::uint32_t parts_rev = 0;
};
inline PlaneStore &plane_store() { static PlaneStore s; return s; }

inline std::mutex &plane_tex_mutex() { return plane_store().m; }
inline std::shared_ptr<const PlaneTex> &plane_tex_slot() { return plane_store().tex; }

inline std::atomic<std::uint32_t> g_loads{0};   // quick loads (skyo_vr_qs_loaded)
struct Shared {
    std::mutex m;
    std::shared_ptr<const Snap> ring[16];
};
inline Shared &shared() { static Shared s; return s; }
inline std::shared_ptr<const Snap> find(std::uint64_t field) {
    Shared &s = shared();
    std::lock_guard<std::mutex> l(s.m);
    std::shared_ptr<const Snap> best;
    for (const auto &p : s.ring)
        if (p && p->field == field) return p;   // the asked field itself before a neighbour
    for (const auto &p : s.ring)
        if (p && p->field <= field + 1 && p->field + 4 >= field && (!best || p->field > best->field)) best = p;
    return best;
}

inline void vblank(const std::uint8_t *ram, std::uint64_t frame, int key_down) {   // key_down: the toggle key's state now (GetAsyncKeyState)
    const Cfg &c = cfg();
    static bool logged = false;
    if (!logged) {
        logged = true;
        std::fprintf(stderr, "[skyo-brief] settings: SKYO_VR_BRIEFING=%d (%s; 0 = flat panel, 1 = inside, 2 = table) SKYO_VR_BRIEFING_PLANE=%.1f%s SKYO_VR_BRIEFING_STILL=%d toggle key 0x%X (SKYO_VR_BRIEFING_KEY), pad R3 %s (SKYO_VR_BRIEFING_PAD)%s\n", c.look, look_name(c.look),
                     static_cast<double>(c.plane_set ? c.plane : c.plane_cm), c.plane_set ? " x" : " cm", c.still ? 1 : 0, c.key, c.pad ? "on" : "off", c.test.empty() ? "" : " | SKYO_VR_BRIEFING_TEST set");
    }
    const bool wanted = option() != 0 || !c.test.empty();   // FLAT: as released, no scene and no switching
    if (frame < 1) return;
    static struct {
        bool on = false, key_last = false, warned = false;
        std::uint64_t from = 0, serial = 0, cut = 0;
        std::uint32_t script = 0, cx[4] = {}, block = 0, loads = 0;
        int nodes[4] = {}, mission = -1;
        std::uint64_t again[4] = {};   // the field of the second read of a new model (0 = done)
        std::shared_ptr<const Model> model[4];
        Pose last_plane;
    } st;
    const Ram r{ram};
    const std::uint32_t block = r.u(0x282F10);
    bool on = wanted && block != 0 && r.ok(block, 0x4040);
    if (const std::uint32_t n = g_loads.load(); n != st.loads) {   // a quick load: one field as "ended", so that nothing of an earlier briefing stays
        st.loads = n;
        if (st.on) on = false;
    }
    if (on != st.on) {
        if (!on && st.on) {
            std::fprintf(stderr, "[skyo-brief] briefing end: field %llu after %lld fields, mission %d\n", static_cast<unsigned long long>(frame), static_cast<long long>(frame - st.from), st.mission);   // negative: ended by a quick load
            for (auto &m : st.model) m.reset();
            std::memset(st.cx, 0, sizeof st.cx), std::memset(st.again, 0, sizeof st.again);
            Shared &s = shared();
            std::lock_guard<std::mutex> l(s.m);
            for (auto &p : s.ring) p.reset();
            std::lock_guard<std::mutex> lt(plane_tex_mutex());
            plane_tex_slot().reset();
        }
        st.on = on;
        if (on) st.from = frame, st.warned = false, ++st.serial, st.mission = -1, st.script = 0, st.last_plane.on = false;
    }
    g_possible.store(on && (option() != 0 || !c.test.empty()));
    if (!on) g_table.store(false);
    const bool key = key_down != 0;
    if (on && key && !st.key_last) toggle("key", frame);
    st.key_last = key;
    if (!on) return;
    int test_look = -1;
    float yaw = 0, pitch = 0;
    for (const auto &s : c.test)
        if (frame >= s.field) test_look = s.look, yaw = s.yaw, pitch = s.pitch;
    auto snap = std::make_shared<Snap>();
    snap->field = frame - 1, snap->serial = st.serial;
    snap->look = test_look >= 0 ? test_look : look();
    snap->yaw = yaw, snap->pitch = pitch;
    snap->aircraft = static_cast<int>(r.u(0x283F24));
    // the models: read once per briefing (and again if the game swaps one)
    const char *why = "slot 0 not active";
    for (int s = 0; s < 4; ++s) {
        std::uint32_t cx = 0;
        int n = 0;
        if (!slot_cxm(r, s, &cx, &n)) { st.model[s].reset(), st.cx[s] = 0, st.again[s] = 0; continue; }
        const bool same = st.cx[s] == cx && st.nodes[s] == n;
        const bool again = same && st.model[s] && st.again[s] && frame >= st.again[s];   // once more about 10 fields later: the first read can be of a model still being set up
        if (st.model[s] && same && !again) continue;
        if (!st.model[s] && same && (frame & 15) != 0) continue;   // a failed read: again in a moment
        const char *w = "";
        auto m = read_model(r, s, &w);
        if (s == 0) why = w;
        if (again) {
            st.again[s] = 0;
            if (!m || (m->p == st.model[s]->p && m->c == st.model[s]->c)) continue;   // unchanged: keep it (its address and number)
            std::fprintf(stderr, "[skyo-brief] slot %d read again at field %llu: %zu -> %zu triangles\n", s, static_cast<unsigned long long>(frame), st.model[s]->tris(), m->tris());
        }
        if (m && s == 0) { auto g = std::make_shared<Model>(*m); g->build_grid(); m = g; }
        if (m && !again) st.again[s] = frame + 10;
        st.model[s] = m, st.cx[s] = cx, st.nodes[s] = n;
    }
    snap->land = st.model[0], snap->plane = st.model[1];
    if (snap->plane && !slot_pose(r, 1, snap->plane_pose)) snap->plane.reset();
    for (int i = 0; i < 2; ++i) {
        snap->obj[i] = st.model[2 + i];
        if (snap->obj[i] && !slot_pose(r, 2 + i, snap->obj_pose[i])) snap->obj[i].reset();
    }
    const bool cam_ok = r.fixed3(0x5504C0 + 8, snap->eye) && r.fixed3(0x5504C0 + 0x20, snap->target);
    for (int i = 0; i < 3; ++i) {
        // B216: after a flight the drawn eye's x and z stay one turn of 2^32 (131072 m) away from the briefing's coordinates (raw high words 1 and 0 instead of 0 and -1); the difference to the camera record is taken modulo 2^32
        const std::int64_t raw = r.at<std::int64_t>(0x57A830 + 8 * i), rec = r.at<std::int64_t>(0x5504C0 + 8 + 8 * i);
        const std::int64_t at = rec + static_cast<std::int32_t>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(raw) - static_cast<std::uint64_t>(rec)));
        snap->draw_eye[i] = static_cast<float>(static_cast<double>(at) / 32768.0), snap->eye_turns[i] = static_cast<int>((raw - at) >> 32);
    }
    snap->mode = static_cast<int>(r.u(0x5504C0));
    r.floats(0x57A600, snap->view, 16, 1e7f);   // the game's view matrix (test look 3)
    if (!snap->land || !cam_ok) {
        g_table.store(false);
        if (!st.warned && frame - st.from >= 30) st.warned = true, std::fprintf(stderr, "[skyo-brief] field %llu: scene not usable (%s): the flat panel stays\n", static_cast<unsigned long long>(frame), cam_ok ? why : "camera record");
        return;
    }
    // a cut: the script passed a "new camera" instruction (op 15)
    const std::uint32_t script = r.u(0x2D0EE8);
    if (st.script && script > st.script && script - st.script <= 16 * 24)
        for (std::uint32_t q = st.script; q < script; q += 16)
            if (r.at<std::uint8_t>(q) == 15) { ++st.cut; break; }
    st.script = script;
    snap->cut = st.cut;
    if (snap->plane) {
        snap->plane_still = st.last_plane.on && std::memcmp(st.last_plane.m, snap->plane_pose.m, sizeof st.last_plane.m) == 0;
        st.last_plane = snap->plane_pose;
    }
    // the trail: a ring list with its head at the block, count at +0xC, node = next, prev, .., xyz at +0x10
    const std::uint32_t count = std::min(r.u(block + 0xC), 512u);
    for (std::uint32_t n = r.u(block), i = 0; i < count && n != block && r.ok(n, 0x20); ++i, n = r.u(n)) {
        float p[3];
        float base[3];
        if (!r.floats(n + 0x10, p, 3) || !r.fixed3(block + 0x4020, base)) break;
        for (int k = 0; k < 3; ++k) snap->trail.push_back(p[k] + base[k]);
    }
    if ((frame - st.from) % 300 == 299) {   // one line now and then: the trail and the plane, as read
        const float *t = snap->trail.data();
        std::fprintf(stderr, "[skyo-brief] field %llu: trail %zu points (count word %u) first %.0f %.0f %.0f last %.0f %.0f %.0f | plane %.0f %.0f %.0f | eye %.0f %.0f %.0f mode %d\n", static_cast<unsigned long long>(frame), snap->trail.size() / 3, r.u(block + 0xC),
                     snap->trail.empty() ? 0.f : t[0], snap->trail.empty() ? 0.f : t[1], snap->trail.empty() ? 0.f : t[2], snap->trail.empty() ? 0.f : t[snap->trail.size() - 3], snap->trail.empty() ? 0.f : t[snap->trail.size() - 2], snap->trail.empty() ? 0.f : t[snap->trail.size() - 1],
                     snap->plane_pose.m[12], snap->plane_pose.m[13], snap->plane_pose.m[14], snap->eye[0], snap->eye[1], snap->eye[2], snap->mode);
    }
    if (st.mission < 0 && script)
        for (int m = 0, best = 0; m < 32; ++m) {
            const int start = static_cast<int>(r.u(0x23D868 + 12 * m + 8));
            if (start <= static_cast<int>(script) && start > best && static_cast<int>(script) - start < 0x400) best = start, st.mission = m;
        }
    snap->mission = st.mission;
    g_table.store(snap->look == 2 && turn_enabled());
    static std::uint64_t told = 0;
    if (told != st.serial) {
        told = st.serial;
        std::fprintf(stderr, "[skyo-brief] briefing start: field %llu, mission %d, triangles land %zu plane %zu slot 2 %zu slot 3 %zu, trail %zu points, look %s\n", static_cast<unsigned long long>(frame), snap->mission, snap->land->tris(),
                     snap->plane ? snap->plane->tris() : 0, snap->obj[0] ? snap->obj[0]->tris() : 0, snap->obj[1] ? snap->obj[1]->tris() : 0, snap->trail.size() / 3, look_name(snap->look));
        std::fprintf(stderr, "[skyo-brief] table turn/zoom: SKYO_VR_BRIEFING_TURN=%d (%s)\n", turn_enabled() ? 1 : 0, turn_enabled() ? "TABLE only: right stick turns / tilts, R1 / R2 zoom in, L1 / L2 zoom out, a short L3 = back to normal" : "off");
    }
    Shared &s = shared();
    std::lock_guard<std::mutex> l(s.m);
    static const bool poselog = std::getenv("SKYO_VR_BRIEFING_POSELOG") != nullptr;
    if (poselog) {   // B208, test only: one line per field
        std::string line = "[skyo-pose] " + std::to_string(snap->field) + " " + std::to_string(snap->serial) + " " + std::to_string(snap->cut) + " " + std::to_string(snap->mode);
        auto add = [&](const float *v, int n) { char b[32]; for (int i = 0; i < n; ++i) std::snprintf(b, sizeof b, " %.5f", static_cast<double>(v[i])), line += b; };
        add(snap->eye, 3), add(snap->target, 3), add(snap->plane_pose.m, 16);
        std::fprintf(stderr, "%s\n", line.c_str());
    }
    s.ring[snap->field & 15] = std::move(snap);
}

// ---- B203: the parts' draw state (builder thread). Land and objects: a game triangle whose three corners lie on a part's vertices (textured with textured) tells how the game draws that part:
// texture, blend, colour and alpha. Looked for every 8 fields while a part is unknown. SKYO_VR_BRIEFING_PARTS=0: off (the B201 picture).
inline void capture_parts(const std::uint8_t *records, std::uint32_t count, const SkyoVrCamera *cam, float scale, const Snap &snap) {
    static const bool on = [] { const char *e = std::getenv("SKYO_VR_BRIEFING_PARTS"); return !(e && e[0] == '0' && !e[1]); }();
    static std::uint64_t serial = 0, last_field = 0;
    static std::uint32_t tries = 0;
    static std::uint64_t models[3] = {};
    const std::uint64_t now_models[3] = {snap.land ? snap.land->id : 0, snap.obj[0] ? snap.obj[0]->id : 0, snap.obj[1] ? snap.obj[1]->id : 0};
    if (std::memcmp(models, now_models, sizeof models) != 0) std::memcpy(models, now_models, sizeof models), tries = 0, last_field = 0;
    if (serial != snap.serial) {
        serial = snap.serial, last_field = 0, tries = 0;
        std::lock_guard<std::mutex> l(plane_store().m);
        plane_store().parts.clear(), ++plane_store().parts_rev;
    }
    if (!on || !cam || !cam->valid || !(scale > 0) || tries >= 150 || (last_field && snap.field < last_field + 8 && snap.field >= last_field)) return;
    struct Want { const Model *m; int part; const Pose *pose; std::unordered_set<std::uint64_t> cells; std::vector<const float *> verts; int n = 0; float rgb[3] = {}, a = 0; DrawKey key; float du_sum = 0, du_max = 0; int du_n = 0; std::string ex; };
    auto cell = [](int x, int y, int z) { return static_cast<std::uint64_t>(x & 0xFFFFF) << 40 | static_cast<std::uint64_t>(y & 0xFFFFF) << 20 | static_cast<std::uint64_t>(z & 0xFFFFF); };
    std::vector<Want> want;
    {
        std::lock_guard<std::mutex> l(plane_store().m);
        const Model *models[3] = {snap.land.get(), snap.obj[0].get(), snap.obj[1].get()};
        const Pose *poses[3] = {nullptr, &snap.obj_pose[0], &snap.obj_pose[1]};
        for (int s = 0; s < 3; ++s)
            for (int i = 0; models[s] && i < static_cast<int>(models[s]->parts.size()); ++i)
                if (!plane_store().parts.count(models[s]->parts[i].key)) {
                    Want w;
                    w.m = models[s], w.part = i, w.pose = poses[s];
                    want.push_back(std::move(w));
                }
    }
    if (want.empty()) return;
    last_field = snap.field;
    ++tries;
    for (Want &w : want)
        for (std::size_t t = 0; t < w.m->tris(); ++t)
            if (w.m->part[t] == w.part)
                for (int k = 0; k < 3; ++k) {
                    const float *v = &w.m->p[t * 9 + 3 * k];
                    w.cells.insert(cell(static_cast<int>(std::floor(v[0])), static_cast<int>(std::floor(v[1])), static_cast<int>(std::floor(v[2]))));
                    w.verts.push_back(v);
                }
    SkyoVrCamera c2 = *cam;
    c2.flight_valid = 1, c2.flight = 1, c2.built_valid = 0, c2.built = 1, c2.steer_valid = 0, c2.far_valid = 0, c2.own_valid = 0, c2.ufo_valid = 0, c2.lock_on = 0;
    auto tmp = std::make_unique<skyovr::Mesh>();
    skyovr::live_build().on = true;
    skyovr::build_mesh(records, count, &c2, scale, *tmp);
    const float *V = cam->view;
    for (const std::vector<Draw> *list : {&tmp->world, &tmp->wash_game})
        for (const Draw &d : *list)
            for (std::uint32_t i = d.first; i + 2 < d.first + d.count && i + 2 < tmp->verts.size(); i += 3) {
                float world[3][3];
                for (int k = 0; k < 3; ++k) {
                    const Vertex &v = tmp->verts[i + k];
                    const float e[3] = {v.x / scale, -v.y / scale, -v.z / scale};
                    for (int j = 0; j < 3; ++j) world[k][j] = e[0] * V[j * 4] + e[1] * V[j * 4 + 1] + e[2] * V[j * 4 + 2] + snap.draw_eye[j];
                }
                for (Want &w : want) {
                    const Model::Part &pt = w.m->parts[w.part];
                    if ((d.key.tme != 0) != pt.textured) continue;
                    bool all = true;
                    for (int k = 0; all && k < 3; ++k) {
                        float o[3] = {world[k][0], world[k][1], world[k][2]};
                        if (w.pose) {
                            const float *R = w.pose->m, x[3] = {o[0] - R[12], o[1] - R[13], o[2] - R[14]};
                            for (int j = 0; j < 3; ++j) o[j] = x[0] * R[j * 4] + x[1] * R[j * 4 + 1] + x[2] * R[j * 4 + 2];
                        }
                        for (int j = 0; all && j < 3; ++j) all = o[j] >= pt.lo[j] - 0.6f && o[j] <= pt.hi[j] + 0.6f;
                        if (!all) break;
                        bool hit = false;
                        const int cx = static_cast<int>(std::floor(o[0])), cy = static_cast<int>(std::floor(o[1])), cz = static_cast<int>(std::floor(o[2]));
                        for (int n = 0; !hit && n < 27; ++n) hit = w.cells.count(cell(cx + n % 3 - 1, cy + n / 3 % 3 - 1, cz + n / 9 - 1)) != 0;
                        if (hit) {
                            hit = false;
                            for (const float *q : w.verts)
                                if (std::fabs(q[0] - o[0]) < 0.6f && std::fabs(q[1] - o[1]) < 0.6f && std::fabs(q[2] - o[2]) < 0.6f) { hit = true; break; }
                        }
                        all = hit;
                    }
                    if (!all) continue;
                    if (!w.n) w.key = d.key;
                    static const bool uvlog = [] { const char *e = std::getenv("SKYO_VR_BRIEFING_UVLOG"); return e && *e && *e != '0'; }();
                    if (uvlog && pt.textured)   // B204, log only: the game's UV (after / Q) against the model's UV at the same corner
                        for (int k = 0; k < 3; ++k) {
                            const Vertex &v = tmp->verts[i + k];
                            float o[3] = {world[k][0], world[k][1], world[k][2]};
                            if (w.pose) { const float *R = w.pose->m, x[3] = {o[0] - R[12], o[1] - R[13], o[2] - R[14]}; for (int j = 0; j < 3; ++j) o[j] = x[0] * R[j * 4] + x[1] * R[j * 4 + 1] + x[2] * R[j * 4 + 2]; }
                            float best = 1e9f, bu = 0, bv = 0;
                            for (const float *q : w.verts)
                                if (std::fabs(q[0] - o[0]) < 0.6f && std::fabs(q[1] - o[1]) < 0.6f && std::fabs(q[2] - o[2]) < 0.6f) {
                                    const std::size_t at = static_cast<std::size_t>(q - w.m->p.data()) / 3;
                                    const float mu = w.m->uv[2 * at], mv = w.m->uv[2 * at + 1];
                                    const float du = std::fabs(mu - v.u - std::round(mu - v.u)), dv = std::fabs(mv - v.v - std::round(mv - v.v)), e = std::max(du, dv);
                                    if (e < best) best = e, bu = mu, bv = mv;
                                }
                            if (best > 1e8f) continue;
                            w.du_sum += best, w.du_max = std::max(w.du_max, best), ++w.du_n;
                            if (w.n < 1) { char b[160]; std::snprintf(b, sizeof b, " | (%.1f %.1f %.1f) game uv %.3f %.3f ours %.3f %.3f rgba %08x", static_cast<double>(o[0]), static_cast<double>(o[1]), static_cast<double>(o[2]), static_cast<double>(v.u), static_cast<double>(v.v), static_cast<double>(bu), static_cast<double>(bv), v.rgba); w.ex += b; }
                        }
                    ++w.n;
                    for (int k = 0; k < 3; ++k) {
                        const std::uint32_t c = tmp->verts[i + k].rgba;
                        w.rgb[0] += static_cast<float>(c & 255), w.rgb[1] += static_cast<float>(c >> 8 & 255), w.rgb[2] += static_cast<float>(c >> 16 & 255), w.a += static_cast<float>(c >> 24);
                    }
                    break;
                }
            }
    for (const Want &w : want) {
        if (w.n < 2) continue;
        Learned le;
        const float n = 3.0f * static_cast<float>(w.n);
        for (int j = 0; j < 3; ++j) le.rgb[j] = w.rgb[j] / n;
        le.alpha = w.a / n;
        le.key = w.key;
        const float a = le.key.alpha_mode == 1 ? static_cast<float>(le.key.alpha_fix) : le.alpha;
        le.translucent = le.key.blend >= 2 || (le.key.blend == 1 && a < 120.0f);
        le.alpha = std::min(128.0f, a);
        const Model::Part &pt = w.m->parts[w.part];
        std::fprintf(stderr, "[skyo-brief] part learned: field %llu, %s, %d game triangles, blend %u alpha mode %u fix %u vertex alpha %.0f rgb %.0f %.0f %.0f tex %016llx tfx %u ate %u -> %s | x %.0f..%.0f y %.0f..%.0f z %.0f..%.0f\n", static_cast<unsigned long long>(snap.field),
                     pt.textured ? "textured" : "white untextured", w.n, le.key.blend, le.key.alpha_mode, le.key.alpha_fix, static_cast<double>(w.a / n), static_cast<double>(le.rgb[0]), static_cast<double>(le.rgb[1]), static_cast<double>(le.rgb[2]), static_cast<unsigned long long>(le.key.tex), le.key.tfx, le.key.ate,
                     le.translucent ? "TRANSLUCENT" : "opaque", static_cast<double>(pt.lo[0]), static_cast<double>(pt.hi[0]), static_cast<double>(pt.lo[1]), static_cast<double>(pt.hi[1]), static_cast<double>(pt.lo[2]), static_cast<double>(pt.hi[2]));
        std::lock_guard<std::mutex> l(plane_store().m);
        if (w.du_n) std::fprintf(stderr, "[skyo-brief-uv] tex %016llx blend %u wrap %u %u: %d corners, game UV against ours: mean %.4f max %.4f%s\n", static_cast<unsigned long long>(le.key.tex), le.key.blend, le.key.wrap_u, le.key.wrap_v, w.du_n, static_cast<double>(w.du_sum / w.du_n), static_cast<double>(w.du_max), w.ex.c_str());
        plane_store().parts[pt.key] = le, ++plane_store().parts_rev;
    }
}

// ---- the textured plane (builder thread): the memory model holds every optional part; the game's own prims are what it draws. Taken while the plane stands still, in plane space, from one view.
inline void capture_plane(const std::uint8_t *records, std::uint32_t count, const SkyoVrCamera *cam, float scale, const Snap &snap) {
    static std::uint64_t serial = 0, last_field = 0;
    static std::uint32_t samples = 0, best = 0, calls = 0, no_cam = 0, moving = 0, short_ = 0, most = 0, game_tris = 0;
    static float nearest = 0;
    static std::uint64_t shown = 0;
    // B216: a kept capture belongs to an aircraft word AND a model: one that changes during a briefing starts over, and a plane of another aircraft is never shown
    const std::uint64_t who = snap.plane ? static_cast<std::uint64_t>(static_cast<std::uint32_t>(snap.aircraft)) << 32 | static_cast<std::uint32_t>(snap.plane->tris()) : 0;
    if (serial != snap.serial || (who && who != shown)) {
        shown = who, game_tris = 0, nearest = 0;
        serial = snap.serial, samples = 0, last_field = 0, best = 0, calls = no_cam = moving = short_ = most = 0;
        std::lock_guard<std::mutex> l(plane_store().m);
        const auto it = plane_store().kept.find(who);
        plane_store().tex = it == plane_store().kept.end() ? nullptr : it->second;
    }
    // B206: a briefing that has no capture says why, after 60 fields and then every 600
    if (!samples && snap.plane && (++calls == 60 || calls % 600 == 0))
        std::fprintf(stderr, "[skyo-brief] plane not captured yet: field %llu, %u fields seen: no camera %u, plane moving %u, too few triangles %u (most %u) | last try: %u game triangles, nearest %.1f m from the model's box, drawn eye %.1f %.1f %.1f (turns taken off %d %d %d), camera record %.1f %.1f %.1f, plane %.1f %.1f %.1f\n", static_cast<unsigned long long>(snap.field), calls, no_cam, moving, short_, most,
                     game_tris, static_cast<double>(nearest), snap.draw_eye[0], snap.draw_eye[1], snap.draw_eye[2], snap.eye_turns[0], snap.eye_turns[1], snap.eye_turns[2], snap.eye[0], snap.eye[1], snap.eye[2], snap.plane_pose.m[12], snap.plane_pose.m[13], snap.plane_pose.m[14]);
    if (!samples) no_cam += !cam || !cam->valid ? 1u : 0u, moving += !snap.plane_still ? 1u : 0u;
    // test only: SKYO_VR_BRIEFING_CAPTURE_BLOCK="from-to[,from-to]": no capture in these fields (to see the kept plane and the hidden one)
    static const char *const block = std::getenv("SKYO_VR_BRIEFING_CAPTURE_BLOCK");
    for (const char *q = block; q && *q; q = std::strchr(q, ',') ? std::strchr(q, ',') + 1 : nullptr) {
        unsigned long long a = 0, b = 0;
        if (std::sscanf(q, "%llu-%llu", &a, &b) == 2 && snap.field >= a && snap.field <= b) return;
    }
    if (!cam || !cam->valid || !snap.plane || !snap.plane_still || !(scale > 0) || samples >= 60 || (last_field && snap.field < last_field + 10)) return;
    last_field = snap.field;   // failed captures are spaced too
    SkyoVrCamera c2 = *cam;
    c2.flight_valid = 1, c2.flight = 1, c2.built_valid = 0, c2.built = 1, c2.steer_valid = 0, c2.far_valid = 0, c2.own_valid = 0, c2.ufo_valid = 0, c2.lock_on = 0;
    auto tmp = std::make_unique<skyovr::Mesh>();
    skyovr::live_build().on = true;
    skyovr::build_mesh(records, count, &c2, scale, *tmp);
    const float *V = cam->view, *R = snap.plane_pose.m;
    const Model &pm = *snap.plane;
    struct Tri { Vertex v[3]; DrawKey key; };
    // Which triangles are the plane (B199). The drawn model can reach beyond the box of the model read from memory (nose and probe, 1.3 m on the first plane), so the box alone cuts it off.
    // The game sends one model as one unbroken run of textured triangles (the low-poly land is untextured): a run with >= 100 triangles inside the box is the plane's, and is taken to 2 m beyond the box.
    // B216: a part of the run up to 5 m beyond the box is taken too when its texture is used nowhere farther away (the Shinden's nose wing, 2 to 3 m out; a carrier's or a train's texture reaches farther).
    constexpr float kTight = 0.4f, kRun = 2.0f, kPart = 5.0f, kNear = 5.0f;
    constexpr std::uint32_t kGap = 3 * 8;   // vertices: up to 8 other triangles inside a run
    struct Cand { Tri t; std::uint32_t at; float out; };   // out = how far beyond the box the farthest corner is
    std::vector<Cand> cand;
    for (const std::vector<Draw> *list : {&tmp->world, &tmp->wash_game})
        for (const Draw &d : *list)
            for (std::uint32_t i = d.first; i + 2 < d.first + d.count && i + 2 < tmp->verts.size(); i += 3) {
                Cand c{};
                c.at = i;
                Tri &t = c.t;
                for (int k = 0; k < 3; ++k) {
                    Vertex v = tmp->verts[i + k];
                    const float e[3] = {v.x / scale, -v.y / scale, -v.z / scale};   // view space (x right, y down, z forward); world = R e + the camera record's eye
                    float w[3], o[3];
                    for (int j = 0; j < 3; ++j) w[j] = e[0] * V[j * 4] + e[1] * V[j * 4 + 1] + e[2] * V[j * 4 + 2] + snap.draw_eye[j] - R[12 + j];
                    for (int j = 0; j < 3; ++j) {
                        o[j] = w[0] * R[j * 4] + w[1] * R[j * 4 + 1] + w[2] * R[j * 4 + 2];
                        c.out = std::max({c.out, pm.lo[j] - o[j], o[j] - pm.hi[j]});
                    }
                    v.x = o[0], v.y = o[1], v.z = o[2], v.fog = 1.0f;
                    t.v[k] = v;
                }
                t.key = d.key;
                cand.push_back(c);
            }
    std::sort(cand.begin(), cand.end(), [](const Cand &a, const Cand &b) { return a.at < b.at; });
    std::vector<std::uint8_t> take(cand.size(), 0);
    std::map<std::uint64_t, float> reach;   // per texture: its farthest triangle
    for (const Cand &q : cand)
        if (q.t.key.tme) { float &m = reach[q.t.key.tex]; m = std::max(m, q.out); }
    for (std::size_t a = 0; a < cand.size();) {
        if (!cand[a].t.key.tme) { ++a; continue; }
        std::size_t e = a, last = a;
        std::uint32_t inside = 0;
        for (; e < cand.size() && cand[e].at - cand[last].at <= kGap; ++e)
            if (cand[e].t.key.tme) last = e, inside += cand[e].out <= kTight ? 1u : 0u;
        for (std::size_t i = a; i <= last; ++i)
            take[i] = cand[i].t.key.tme ? cand[i].out <= (inside < 100 ? kTight : reach[cand[i].t.key.tex] <= kPart ? kPart : kRun) : inside >= 100 && cand[i].out <= kTight;
        a = last + 1;
    }
    std::vector<Tri> tris;   // this view's triangles of the plane
    std::map<std::uint64_t, std::uint32_t> left;   // near the plane, not taken: per texture (0 = untextured)
    for (std::size_t i = 0; i < cand.size(); ++i) {
        if (!take[i] || tris.size() >= 20000) {
            if (cand[i].out <= kNear) ++left[cand[i].t.key.tme ? static_cast<std::uint64_t>(cand[i].t.key.tex) : 0];
            continue;
        }
        Tri t = cand[i].t;
        const bool blend = t.key.blend != 0;
        t.key.fge = 0, t.key.sky = 0, t.key.depth_test = 1, t.key.depth_write = 1;
        for (int k = 0; k < 3; ++k)
            if ((t.v[k].rgba >> 24) < 127) t.key.depth_write = 0;   // glass and the like
        if (t.key.depth_write && blend && !t.key.ate) t.key.ate = 1, t.key.atst = 6, t.key.aref = 0;   // the game blends every plane prim: the solid ones must hide what is behind, the clear texels must not
        tris.push_back(t);
    }
    const std::uint32_t found = static_cast<std::uint32_t>(tris.size());
    if (!samples && found < 300) {   // not (whole) on screen
        ++short_, most = std::max(most, found), game_tris = static_cast<std::uint32_t>(cand.size()), nearest = 1e6f;
        for (const Cand &q : cand) nearest = std::min(nearest, q.out);
        return;
    }
    ++samples;
    // ONE view is used, the one with the most triangles: the game sends the whole plane in each, and merging views doubled edges (the views do not line up to the centimetre)
    if (found <= best) return;
    best = found;
    std::uint32_t beyond = 0, n_left = 0;
    for (std::size_t i = 0; i < cand.size(); ++i) beyond += take[i] && cand[i].out > kTight ? 1u : 0u;
    const float ed[3] = {snap.draw_eye[0] - snap.eye[0], snap.draw_eye[1] - snap.eye[1], snap.draw_eye[2] - snap.eye[2]};
    std::fprintf(stderr, "[skyo-brief] capture eye: drawn (0x57A830) %.2f %.2f %.2f, minus the camera record's %.3f %.3f %.3f m; turns of 131072 m taken off %d %d %d\n", snap.draw_eye[0], snap.draw_eye[1], snap.draw_eye[2], ed[0], ed[1], ed[2], snap.eye_turns[0], snap.eye_turns[1], snap.eye_turns[2]);
    std::string by;
    for (const auto &kv : left) {
        char b[48];
        n_left += kv.second;
        if (by.size() < 200) std::snprintf(b, sizeof b, " %016llx:%u", static_cast<unsigned long long>(kv.first), kv.second), by += b;
    }
    std::fprintf(stderr, "[skyo-brief] plane from the game's own prims: %u triangles (%u beyond the model's box), view %u of field %llu; within %.0f m not taken %u%s%s\n", found, beyond, samples, static_cast<unsigned long long>(snap.field), kNear, n_left, n_left ? ", by texture:" : "", by.c_str());
    auto out = std::make_shared<PlaneTex>();
    for (int pass = 0; pass < 2; ++pass)   // opaque first, then the glass
        for (const Tri &t : tris) {
            if ((t.key.depth_write == 0) != (pass != 0)) continue;
            if (out->draws.empty() || !(out->draws.back().key == t.key)) {
                Draw d;
                d.key = t.key, d.first = static_cast<std::uint32_t>(out->verts.size()), d.count = 0;
                out->draws.push_back(d);
            }
            out->verts.insert(out->verts.end(), t.v, t.v + 3);
            out->draws.back().count += 3;
        }
    out->serial = snap.serial;
    std::lock_guard<std::mutex> l(plane_store().m);
    plane_store().kept[who] = out;
    plane_store().tex = std::move(out);
}

}  // namespace brief
}  // namespace skyo

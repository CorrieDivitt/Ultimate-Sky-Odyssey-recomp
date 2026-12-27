// Sky Odyssey, natural light in caves: corrects two places in a finished cavelight.bin (version 4 of build_cavelight). Own code. docs\CAVES.md
// usage: fix_cavelight --ring farland_ring.bin --in cavelight.bin --out cavelight_v4b.bin [--jobs N] [--pause-file F] [--list]
// Run it after build_cavelight. Only light bytes change (4th normal byte of land corners, two brightness bytes of map cells); no corner moves, no triangle is added, --in is never written.
// It uses the version 6 rules for "how much light belongs here" (round6/cave_rays.h): hardly any measured daylight counts as dark whatever the distance says, and a false shut-in column no longer spreads.
// Copies of one corner (same place, same old byte) always get the same new byte, so neighbouring triangles agree.
#include "round6/cave_rays.h"
#include <array>
#include <map>
struct Box { const char *name; float x0, x1, y0, y1, z0, z1; bool darken; };   // map metres; darken: the light may only go down, else only up
static const Box BOX[] = {{"big room", 32290, 32440, 790, 970, 146540, 146660, true}, {"shallow roof", 41876, 41892, 1130, 1232, 144488, 144560, false}};
static int box_at(V3 p) { p.x += 80000, p.z += 140000; for (int b = 0; b < 2; ++b) { const Box &q = BOX[b]; if (p.x >= q.x0 && p.x <= q.x1 && p.y >= q.y0 && p.y <= q.y1 && p.z >= q.z0 && p.z <= q.z1) return b; } return -1; }
struct Use { V3 p[3], n; bool open; };   // a triangle at a corner; open: some of it lies in real open air with daylight
static Use look(const Tri &t) {
    Use u{{t.p[0], t.p[1], t.p[2]}, t.g, false}; const float e = std::max(len(t.p[1] - t.p[0]), std::max(len(t.p[2] - t.p[0]), len(t.p[2] - t.p[1]))); const int k = (int)clampf(std::ceil(e), 6, 90);
    for (int a = 0; a <= k; ++a) for (int b = 0; a + b <= k; ++b) { const float x = clampf(a / (float)k, .004f, .992f), y = std::min(clampf(b / (float)k, .004f, .992f), .996f - x); if (y < 0) continue; V3 q = t.p[0] * (1 - x - y) + t.p[1] * x + t.p[2] * y + t.g; if (q.y < .5f) q.y = .5f; float d; if (where(q, d) == OPEN && !open_dark(q)) { u.open = true; return u; } }
    return u;
}
static float eval(V3 at, const vector<Use> &in, std::uint32_t seed) {   // as in build_cavelight: a little off each triangle that meets there, averaged. -2: inside rock
    float s = 0; int c = 0; const int n = (int)std::min<std::size_t>(in.size(), 12);
    for (int i = 0; i < n; ++i) { const V3 m = (in[i].p[0] + in[i].p[1] + in[i].p[2]) * (1 / 3.f) - at; const float l = len(m);
        for (float go : {2.f, 12.f, 1e9f}) { int k; const float v = light_at(at + m * (std::min(go, l * (go > 1e8f ? .95f : .4f)) / std::max(l, .01f)) + in[i].n * 1.5f, 256, seed + i, &k); if (k == ROCK) continue; s += v, ++c; break; } }
    if (!c) { struct Q { float d; V3 p; }; vector<Q> l;
        for (int i = 0; i < n; ++i) for (int a = 0; a <= 9; ++a) for (int b = 0; a + b <= 9; ++b) { const float u = clampf(a / 9.f, .01f, .98f), v = clampf(b / 9.f, .01f, .98f); if (u + v > .99f) continue; const V3 q = in[i].p[0] * (1 - u - v) + in[i].p[1] * u + in[i].p[2] * v; l.push_back({len(q - at), q + in[i].n * 1.5f}); }
        std::stable_sort(l.begin(), l.end(), [](const Q &a, const Q &b) { return a.d < b.d; });
        for (std::size_t i = 0; i < l.size() && c < 3; ++i) { int k; const float v = light_at(l[i].p, 128, seed + 77 + (std::uint32_t)i, &k); if (k != ROCK) s += v, ++c; } }
    return c ? s / c : -2;
}
int main(int ac, char **av) {
    std::string ring, in, out; bool list = false;
    for (int i = 1; i < ac; ++i) { const std::string a = av[i]; auto next = [&] { return i + 1 < ac ? av[++i] : ""; };
        if (a == "--ring") ring = next(); else if (a == "--in") in = next(); else if (a == "--out") out = next(); else if (a == "--jobs") g_jobs = std::max(1, atoi(next())); else if (a == "--pause-file") g_pause_file = next(); else if (a == "--list") list = true; else { std::printf("unknown option %s\n", a.c_str()); return 2; } }
    if (ring.empty() || in.empty() || out.empty() || in == out) { std::printf("usage: fix_cavelight --ring farland_ring.bin --in cavelight.bin --out other_name.bin [--jobs N]\n"); return 2; }
    low_priority(); Ring R; if (!R.load(ring.c_str())) return 1;
    std::FILE *f = std::fopen(in.c_str(), "rb"); if (!f) { std::printf("cannot open %s\n", in.c_str()); return 1; } fseek64(f, 0, SEEK_END); vector<std::uint8_t> d((std::size_t)ftell64(f)); fseek64(f, 0, SEEK_SET); const bool got = std::fread(d.data(), 1, d.size(), f) == d.size(); std::fclose(f);
    auto u32 = [&](std::size_t o) { std::uint32_t v; std::memcpy(&v, &d[o], 4); return v; }; auto u64 = [&](std::size_t o) { std::uint64_t v; std::memcpy(&v, &d[o], 8); return v; };
    if (!got || d.size() < 64 || std::memcmp(d.data(), "SKCL", 4) || u32(4) != 1 || u64(16) != R.bytes) { std::printf("%s does not belong to this land file\n", in.c_str()); return 1; }
    for (auto &C : R.c) for (auto &G : C.g) if (!G.tint[3]) for (std::uint32_t i = G.first; i + 2 < G.first + G.real; i += 3) T.push_back(make_tri(C, C.v[C.i[i]], C.v[C.i[i + 1]], C.v[C.i[i + 2]]));
    build_tree(); build_columns();
    // 1. the corners in the boxes, and the triangles that meet at them
    typedef std::pair<std::uint64_t, int> Key; struct Cn { V3 p; int box, old, now; vector<Use> t; vector<std::size_t> at; }; std::map<Key, Cn> cn;
    auto q16 = [](float a) { return (std::uint64_t)std::llround((double)a * 16); }; auto key = [&](V3 p, int b) { return Key{q16(p.x + 80000) | q16(p.z + 140000) << 22 | (q16(p.y + 8000) & 0x3FFFF) << 45, b}; };
    struct TriC { Tri t; float v[3]; }; vector<TriC> tc; vector<std::array<Key, 3>> tk;
    for (std::uint32_t e = 0; e < u32(12); ++e) {
        const std::size_t o = 64 + 48ull * e; const Chunk &C0 = R.c[u32(o + 4)]; const std::uint32_t nv = u32(o + 8), ng = u32(o + 16); const std::size_t vo = u64(o + 24), io = u64(o + 32), go = u64(o + 40); Chunk C; C.x = C0.x, C.z = C0.z;
        bool any = false; for (const Box &b : BOX) if (b.x1 >= C.x * 4000.f && b.x0 <= C.x * 4000.f + 4000 && b.z1 >= C.z * 4000.f && b.z0 <= C.z * 4000.f + 4000) any = true; if (!any) continue;
        C.v.resize(nv), C.g.resize(ng), C.i.resize(u32(o + 12)); std::memcpy(C.v.data(), &d[vo], nv * 28ull), std::memcpy(C.i.data(), &d[io], C.i.size() * 4), std::memcpy(C.g.data(), &d[go], ng * 40ull);
        vector<std::uint8_t> used(nv, 0);
        for (auto &G : C.g) if (!G.tint[3]) for (std::uint32_t i = G.first; i + 2 < G.first + G.real; i += 3) { bool m = false; for (int k = 0; k < 3; ++k) used[C.i[i + k]] = 1, m = box_at(wpos(C, C.v[C.i[i + k]])) >= 0 || m; if (!m) continue;
            TriC q; q.t = make_tri(C, C.v[C.i[i]], C.v[C.i[i + 1]], C.v[C.i[i + 2]]); std::array<Key, 3> K; for (int k = 0; k < 3; ++k) { const int b = C.v[C.i[i + k]].n[3]; q.v[k] = (float)b; K[k] = key(q.t.p[k], b); } tc.push_back(q), tk.push_back(K); }
        for (std::uint32_t v = 0; v < nv; ++v) { V3 p = wpos(C, C.v[v]); const int b = C.v[v].n[3]; if (!used[v]) { p.y += 12; if (box_at(p) < 0) continue; const auto it = cn.find(key(p, b)); if (it != cn.end()) it->second.at.push_back(vo + 28ull * v + 27); continue; }   // the lower edge of a skirt follows its upper edge (when that came first, as in the ring file)
            const int x = box_at(p); if (x < 0) continue; Cn &c = cn[key(p, b)]; c.p = p, c.box = x, c.old = c.now = b; c.at.push_back(vo + 28ull * v + 27); }
    }
    vector<Use> us(tc.size()); par(tc.size(), [&](std::size_t i) { us[i] = look(tc[i].t); }, 4);
    for (std::size_t i = 0; i < tc.size(); ++i) for (int k = 0; k < 3; ++k) { const auto it = cn.find(tk[i][k]); if (it != cn.end()) it->second.t.push_back(us[i]); }
    // 2. their light
    vector<Cn *> l; for (auto &c : cn) l.push_back(&c.second); vector<float> ev(l.size(), -2);
    par(l.size(), [&](std::size_t i) { Cn &c = *l[i]; if (c.t.empty()) return; int no = 0; for (auto &t : c.t) no += t.open;
        if (BOX[c.box].darken ? c.old == 127 || no : c.old == 0) return;   // real open land keeps its light
        const std::uint64_t h = (q16(c.p.x + 80000) * 73856093u) ^ (q16(c.p.y) * 19349663u) ^ (q16(c.p.z + 140000) * 83492791u); const float v = !BOX[c.box].darken && no == (int)c.t.size() ? 1.f : eval(c.p, c.t, (std::uint32_t)h); ev[i] = v; if (v < -1) return;
        const int b = (int)std::lround((1 - clampf(v, 0, 1)) * 127); c.now = BOX[c.box].darken ? std::max(c.old, b) : std::min(c.old, b); }, 2);
    for (const Cn *c : l) for (std::size_t a : c->at) d[a] = (std::uint8_t)c->now;
    // 3. the map cells
    const std::size_t mo = u64(24); const int PX = u32(mo + 8), PZ = u32(mo + 12), PS = u32(mo + 16), LY = u32(mo + 24); const std::size_t po = mo + 32, to = po + (std::size_t)PX * PZ * 2; int cells[2] = {}, looked[2] = {};
    for (int b = 0; b < 2; ++b) for (int Z = int(BOX[b].z0 / 20); Z <= int(BOX[b].z1 / 20); ++Z) for (int X = int(BOX[b].x0 / 20); X <= int(BOX[b].x1 / 20); ++X) {
        std::uint16_t pg; std::memcpy(&pg, &d[po + ((std::size_t)(Z / PS) * PX + X / PS) * 2], 2); if (pg == 0xFFFF) continue; const float px = X * 20 + 5 - 80000.f, pz = Z * 20 + 5 - 140000.f;
        for (int k = 0; k < LY; ++k) { const std::size_t o = to + ((((std::size_t)pg * PS + Z % PS) * PS + X % PS) * LY + k) * 6; std::uint16_t fc[2]; std::memcpy(fc, &d[o], 4); if (fc[0] == 0xFFFF || fc[1] == 0xFFFF) continue;
            const float fl = fc[0] / 8.f, ce = fc[1] / 8.f, h = std::min(3.f, (ce - fl) * .25f); int id = -1; const auto it = AM.find(ck(2 * X, 2 * Z)); if (it != AM.end()) for (int j = 0; j < it->second.second; ++j) if (std::fabs(A[it->second.first + j].f - fl) < .1f) id = it->second.first + j; if (id < 0) continue;
            for (int e = 0; e < 2; ++e) { const V3 p{px, e ? ce - h : fl + h, pz}; if (box_at(p) != b) continue; ++looked[b]; float v = 1; if (cave(id)) { const float m = trace_day(p, 1024, (std::uint32_t)(Z * 8000 + X) * 2 + e); v = 1 + (shown(m) - 1) * inside(A[id].d - 5, m); }
                const int n = (int)std::lround(255 * clampf(v, 0, 1)), was = d[o + 4 + e], now = BOX[b].darken ? std::min(was, n) : std::max(was, n); if (now == was) continue; ++cells[b]; d[o + 4 + e] = (std::uint8_t)now; if (list) std::printf("cell  %d x %d y %.0f z %d: %.2f -> %.2f\n", b, X * 20 + 5, p.y, Z * 20 + 5, was / 255., now / 255.); } } }
    // 4. what changed, and how hard the steps at the box edges and between copies are
    for (int b = 0; b < 2; ++b) { int n = 0, ch = 0, rock = 0, kept = 0, tr = 0, op = 0; std::size_t vx = 0; double ar = 0, edge = 0; float sum0 = 0, sum1 = 0;
        for (std::size_t i = 0; i < l.size(); ++i) { const Cn &c = *l[i]; if (c.box != b) continue; ++n; bool o = false; for (auto &t : c.t) o = o || t.open; if (o) ++op; if (ev[i] < -1 && !o && c.old != (BOX[b].darken ? 127 : 0)) ++rock; if (c.now != c.old) { ++ch, vx += c.at.size(); sum0 += 1 - c.old / 127.f, sum1 += 1 - c.now / 127.f; if (list) std::printf("corner %d x %.1f y %.1f z %.1f: %.2f -> %.2f\n", b, c.p.x + 80000, c.p.y, c.p.z + 140000, 1 - c.old / 127., 1 - c.now / 127.); } else ++kept; }
        for (std::size_t i = 0; i < tc.size(); ++i) { bool m = false; int o = 0; float bo = 0, bi = 0; int ni = 0; for (int k = 0; k < 3; ++k) { const auto it = cn.find(tk[i][k]); if (it == cn.end()) { ++o; bo += tc[i].v[k]; continue; } if (it->second.box != b) continue; ++ni, bi += it->second.now; if (it->second.now != it->second.old) m = true; } if (!m) continue; const double a = len(cross(tc[i].t.p[1] - tc[i].t.p[0], tc[i].t.p[2] - tc[i].t.p[0])) * .5; ++tr, ar += a; if (o && ni && std::fabs(bo / o - bi / ni) > 32) edge += a; }
        std::printf("%s: %d corners looked at, %d changed (%zu vertices, mean light %.2f -> %.2f), %d unchanged (%d touch real open land, %d inside rock); %d triangles, %.0f m2 changed; triangles across the box edge with a step over .25: %.0f m2; map: %d of %d cell values changed\n", BOX[b].name, n, ch, vx, ch ? sum0 / ch : 0, ch ? sum1 / ch : 0, kept, op, rock, tr, ar, edge, cells[b], looked[b]); }
    const std::string tmp = out + ".tmp"; f = std::fopen(tmp.c_str(), "wb"); if (!f) { std::printf("cannot write %s\n", tmp.c_str()); return 1; }
    bool ok = std::fwrite(d.data(), 1, d.size(), f) == d.size(); ok = std::fclose(f) == 0 && ok; std::remove(out.c_str()); if (!ok || std::rename(tmp.c_str(), out.c_str())) { std::printf("writing %s failed\n", out.c_str()); std::remove(tmp.c_str()); return 1; }
    std::printf("wrote %s\n", out.c_str()); return 0;
}

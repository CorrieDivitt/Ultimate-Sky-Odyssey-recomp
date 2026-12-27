// Sky Odyssey, natural light in caves: makes cavelight.bin from farland_ring.bin (the player's own disc data). Own code. docs\CAVES.md
// usage: build_cavelight --ring farland_ring.bin --out cavelight.bin [--jobs N] [--tol 0.10] [--min-edge 16] [--rays 256] [--pause-file F]
// The ring file is not changed. cavelight.bin holds, for every land square with a cave in it, a full copy of its nearest detail level (L0) in which
//   * the 4th normal byte of each vertex is the darkness, 0 (open air, as before) .. 127 (no daylight at all); shown brightness = 1 - byte / 127
//   * triangles are split where the light bends more than --tol between their corners (both sides of an edge together, so no cracks)
// and a small map of cave air (20 m columns) for everything that is not land.
// File (little endian): header 64 B: 'SKCL', u32 version 1, u32 ring chunks, u32 entries, u64 ring file bytes, u64 map offset, f32 blend, f32 power, rest 0
//   entry 48 B: u16 x, u16 z, u32 ring chunk index, u32 vertices, u32 indices, u32 groups, u32 vertices of the ring file (they come first, same order), u64 vertex / index / group offset (28 / 4 / 40 B each, as in the ring file)
//   map: 'SKCM', u32 cell metres 20, u32 pages across 500, u32 pages down 875, u32 page side 16, u32 pages, u32 layers 3, f32 first column centre 5; u16 page index [875][500] (0xFFFF none);
//        texels: page, row, column, layer: u16 floor, u16 ceiling (1/8 m; 0xFFFF ceiling = open sky; floor 0xFFFF = empty), u8 brightness at the floor, u8 at the ceiling (0..255)
#include "cave_rays.h"
#include <map>
struct W { int c, g, order; std::uint32_t v[3]; V3 n; bool open, cave; };   // a triangle: ring chunk, group, place in the old order, corners, face direction
struct Weld { std::uint64_t key; V3 p; float nat = -1; bool forced = false, act = false, mixed = false; int in[6]; int nin = 0; float val() const { return forced ? 1.f : nat; }   // for triangles that lie outside
    float in_val() const { return mixed || (forced && nat > .65f) ? 1.f : nat; }   // for triangles inside: where a purely outside triangle meets a dark one (the rim of a roof) each keeps its own light; same place, so no crack
};
static Ring R; static vector<W> tri; static vector<Weld> welds; static std::unordered_map<std::uint64_t, int> wmap; static vector<vector<int>> vw;   // vw: per chunk, vertex -> weld
static std::uint64_t key_of(const Chunk &C, const FVert &v) { auto q = [](double a) { return (std::uint64_t)std::llround(a * 16); }; return q(v.p[0] + C.x * 4000.0) | q(v.p[2] + C.z * 4000.0) << 22 | (q(8000.0 - v.p[1]) & 0x3FFFF) << 45; }
// the corner at this place. Copies of one corner can differ by a rounding step (chunk borders): the bins beside it are tried too, else only one side of an edge would be split
static int find_weld(const Chunk &C, const FVert &v) {
    const double a[3] = {(v.p[0] + C.x * 4000.0) * 16, (v.p[2] + C.z * 4000.0) * 16, (8000.0 - v.p[1]) * 16}; const std::uint64_t k = key_of(C, v), one[3] = {1, 1ull << 22, 1ull << 45};
    int s[3]; for (int i = 0; i < 3; ++i) { const double f = a[i] - (double)std::llround(a[i]); s[i] = f > .2 ? 1 : f < -.2 ? -1 : 0; }
    for (int m = 0; m < 8; ++m) { std::uint64_t q = k; bool ok = true; for (int i = 0; i < 3; ++i) if (m >> i & 1) { if (!s[i]) ok = false; else if (s[i] > 0) q += one[i]; else q -= one[i]; }
        if (!ok) continue; const auto it = wmap.find(q); if (it != wmap.end() && len(welds[it->second].p - wpos(C, v)) < .06f) return it->second; }
    return -1;
}
static std::uint32_t seed_of(std::uint64_t k) { k ^= k >> 31; k *= 0x9E3779B97F4A7C15ull; return (std::uint32_t)(k >> 32); }
static void corners(const W &w, V3 *p) { const Chunk &C = R.c[w.c]; for (int k = 0; k < 3; ++k) p[k] = wpos(C, C.v[w.v[k]]); }
static void classify(W &w, float step, int cap, bool need_open) {   // looks at a lattice of points on the triangle
    V3 p[3]; corners(w, p); const float e = std::max(len(p[1] - p[0]), std::max(len(p[2] - p[0]), len(p[2] - p[1]))); const int k = (int)clampf(std::ceil(e / step), 2, (float)cap);
    w.open = false; if (!need_open) w.cave = false;
    for (int i = 0; i < k; ++i) for (int j = 0; i + j < k; ++j) {
        const float u = (i + .08f + .15f * ((i * 7 + j * 3) % 5)) / k, v = (j + .08f + .15f * ((i * 3 + j * 5) % 5)) / k; if (u + v > 1) continue;
        V3 q = p[0] * (1 - u - v) + p[1] * u + p[2] * v + w.n; if (q.y < .5f) q.y = .5f;
        float d; const int c = where(q, d); if (c == OPEN) { if (!need_open || w.open || !open_dark(q)) w.open = true; } else if (c == CAVE) w.cave = true;
        if (need_open ? w.open && w.cave : w.cave) return;
    }
    if (!need_open || !w.cave) return;
    const int m = (int)clampf(std::ceil(e), 6, 90);   // the points of the last check (step 5) too, or it finds open air when it is too late to split
    for (int a = 0; a <= m; ++a) for (int b = 0; a + b <= m; ++b) { const float u = clampf(a / (float)m, .004f, .992f), v = std::min(clampf(b / (float)m, .004f, .992f), .996f - u); if (v < 0) continue; V3 q = p[0] * (1 - u - v) + p[1] * u + p[2] * v + w.n; if (q.y < .5f) q.y = .5f; float d; if (where(q, d) == OPEN && !open_dark(q)) { w.open = true; return; } }
}
static int g_rays = 256;
static float eval(V3 at, const int *in, int n, std::uint32_t seed) {   // the light at a corner: a little off each triangle that meets there, averaged
    float s = 0; int c = 0;
    for (int i = 0; i < n; ++i) {
        const W &w = tri[in[i]]; V3 p[3]; corners(w, p); const V3 m = (p[0] + p[1] + p[2]) * (1 / 3.f) - at; const float l = len(m);
        for (float go : {2.f, 12.f, 1e9f}) { int k; const float v = light_at(at + m * (std::min(go, l * (go > 1e8f ? .95f : .4f)) / std::max(l, .01f)) + w.n * 1.5f, std::max(64, g_rays / n), seed + i, &k); if (k == ROCK) continue; s += v, ++c; break; }
    }
    if (!c) {   // the corner itself is inside rock: the seen places of its triangles that lie nearest to it
        struct Q { float d; V3 p; }; vector<Q> l;
        for (int i = 0; i < n; ++i) { const W &w = tri[in[i]]; V3 p[3]; corners(w, p); constexpr int K = 9; for (int a = 0; a <= K; ++a) for (int b = 0; a + b <= K; ++b) { const float u = clampf(a / (float)K, .01f, .98f), v = clampf(b / (float)K, .01f, .98f); if (u + v > .99f) continue; const V3 q = p[0] * (1 - u - v) + p[1] * u + p[2] * v; l.push_back({len(q - at), q + w.n * 1.5f}); } }
        std::sort(l.begin(), l.end(), [](const Q &a, const Q &b) { return a.d != b.d ? a.d < b.d : a.p.y != b.p.y ? a.p.y < b.p.y : a.p.x != b.p.x ? a.p.x < b.p.x : a.p.z < b.p.z; });
        for (std::size_t i = 0; i < l.size() && c < 3; ++i) { int k; const float v = light_at(l[i].p, 96, seed + 77 + (std::uint32_t)i, &k); if (k != ROCK) s += v, ++c; }
    }
    return c ? s / c : -2;   // -2: inside rock, nobody sees it
}
static std::uint64_t ekey(int a, int b) { return a < b ? (std::uint64_t)a << 32 | (std::uint32_t)b : (std::uint64_t)b << 32 | (std::uint32_t)a; }
int main(int ac, char **av) {
    std::string ring, out, dump; float tol = .10f, min_edge = 16; bool low = true;
    g_jobs = std::max(1, (int)std::thread::hardware_concurrency() / 2);
    for (int i = 1; i < ac; ++i) { const std::string a = av[i]; auto next = [&] { return i + 1 < ac ? av[++i] : ""; };
        if (a == "--ring") ring = next(); else if (a == "--out") out = next(); else if (a == "--jobs") g_jobs = std::max(1, atoi(next())); else if (a == "--tol") tol = (float)atof(next()); else if (a == "--min-edge") min_edge = (float)atof(next());
        else if (a == "--rays") g_rays = std::max(16, atoi(next())); else if (a == "--pause-file") g_pause_file = next(); else if (a == "--normal-priority") low = false; else if (a == "--dump") dump = next(); else { std::printf("unknown option %s\n", a.c_str()); return 2; } }
    if (ring.empty() || out.empty()) { std::printf("usage: build_cavelight --ring farland_ring.bin --out cavelight.bin [--jobs N]\n"); return 2; }
    if (low) low_priority();
    const double t0 = now(); auto say = [&](int step, const char *what) { std::printf("[%d/6] %4.0f s  %s\n", step, now() - t0, what); std::fflush(stdout); };
    say(1, "reading the land"); if (!R.load(ring.c_str())) return 1;
    // 1. all decoded triangles, without the skirts and without the sheets / fences the game draws itself (group flag)
    long long odd = 0; vector<Tri> oddt;
    for (int c = 0; c < (int)R.c.size(); ++c) { const Chunk &C = R.c[c]; for (int g = 0; g < (int)C.g.size(); ++g) { const FGroup &G = C.g[g]; for (std::uint32_t k = G.first; k + 2 < G.first + G.real; k += 3) {
        const Tri t = make_tri(C, C.v[C.i[k]], C.v[C.i[k + 1]], C.v[C.i[k + 2]]);
        if (G.tint[3]) { ++odd; oddt.push_back(t); continue; }
        T.push_back(t); tri.push_back({c, g, (int)k, {C.i[k], C.i[k + 1], C.i[k + 2]}, t.g, false, false}); } } }
    say(2, "finding the caves"); build_tree(); build_columns();
    std::size_t ncave = 0; for (std::size_t i = 0; i < A.size(); ++i) ncave += cave((int)i);
    vector<std::uint8_t> near_cave((std::size_t)(CW / 8) * (CH / 8), 0);   // 80 m squares with cave air in or beside them
    for (std::size_t i = 0; i < A.size(); ++i) if (cave((int)i)) for (int z = -1; z < 2; ++z) for (int x = -1; x < 2; ++x) near_cave[std::size_t(std::min(CH / 8 - 1, std::max(0, A[i].z / 8 + z))) * (CW / 8) + std::min(CW / 8 - 1, std::max(0, A[i].x / 8 + x))] = 1;
    say(3, "sorting the land into inside and outside");
    par(tri.size(), [&](std::size_t i) { const Tri &t = T[i]; if (std::max(t.p[0].y, std::max(t.p[1].y, t.p[2].y)) < -80) return;
        const int x0 = int((std::min(t.p[0].x, std::min(t.p[1].x, t.p[2].x)) + 80000) / 80), x1 = int((std::max(t.p[0].x, std::max(t.p[1].x, t.p[2].x)) + 80000) / 80), z0 = int((std::min(t.p[0].z, std::min(t.p[1].z, t.p[2].z)) + 140000) / 80), z1 = int((std::max(t.p[0].z, std::max(t.p[1].z, t.p[2].z)) + 140000) / 80);
        bool m = false; for (int z = z0; z <= z1 && !m; ++z) for (int x = x0; x <= x1; ++x) if (x >= 0 && z >= 0 && x < CW / 8 && z < CH / 8 && near_cave[(std::size_t)z * (CW / 8) + x]) { m = true; break; }
        if (!m) return; classify(tri[i], 8, 14, false); if (tri[i].cave) classify(tri[i], 1.2f, 70, true); }, 256);
    // 2. corners shared by position; every triangle that touches a cave triangle takes part (so that both sides of an edge are split together)
    vw.resize(R.c.size()); for (std::size_t c = 0; c < R.c.size(); ++c) vw[c].assign(R.c[c].v.size(), -1);
    auto weld = [&](int c, std::uint32_t v, bool make) { int &w = vw[c][v]; if (w >= 0) return w; const std::uint64_t k = key_of(R.c[c], R.c[c].v[v]); const int have = find_weld(R.c[c], R.c[c].v[v]); if (have >= 0) return w = have; if (!make) return -1; w = (int)welds.size(); wmap[k] = w; Weld q; q.key = k, q.p = wpos(R.c[c], R.c[c].v[v]); welds.push_back(q); return w; };
    std::size_t nact = 0; for (const W &w : tri) if (w.cave) { ++nact; for (auto v : w.v) welds[weld(w.c, v, true)].act = true; }
    vector<int> part; for (std::size_t i = 0; i < tri.size(); ++i) { bool m = tri[i].cave; for (auto v : tri[i].v) m = weld(tri[i].c, v, false) >= 0 || m; if (m) part.push_back((int)i); }
    vector<W> keep; keep.reserve(part.size() * 2); for (int i : part) keep.push_back(tri[i]); vector<std::uint8_t> gone(tri.size(), 0); for (int i : part) gone[i] = 1;   // from here "tri" = the triangles that take part
    tri.swap(keep); const std::size_t npart = tri.size();
    par(tri.size(), [&](std::size_t i) { if (!tri[i].cave) classify(tri[i], 8, 14, true); });
    for (W &w : tri) for (auto v : w.v) weld(w.c, v, true);
    std::printf("      %zu land squares, %zu triangles; %zu of them in caves\n", R.c.size(), T.size(), nact);
    // 3. light at the corners, then split where a straight line between two corners is wrong
    say(4, "tracing daylight");
    std::unordered_map<std::uint64_t, float> mids; std::unordered_map<std::uint64_t, std::uint8_t> flat;   // light at edge middles (by edge); triangles whose middle was checked
    struct Mid { std::uint32_t v; }; vector<std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t>> made(R.c.size());
    vector<std::size_t> nv0(R.c.size()); for (std::size_t c = 0; c < R.c.size(); ++c) nv0[c] = R.c[c].v.size();
    vector<std::uint8_t> checked(tri.size(), 0);
    for (int level = 0; level < 24; ++level) {
        for (Weld &w : welds) w.nin = 0, w.forced = w.mixed = false;
        for (std::size_t i = 0; i < tri.size(); ++i) for (auto v : tri[i].v) { Weld &w = welds[vw[tri[i].c][v]]; if (tri[i].open) { w.forced = true; if (tri[i].cave) w.mixed = true; } if (w.nin < 6 && (tri[i].cave || !tri[i].open)) w.in[w.nin++] = (int)i; }
        vector<int> need; for (std::size_t i = 0; i < welds.size(); ++i) if (welds[i].act && welds[i].nat == -1) need.push_back((int)i);
        par(need.size(), [&](std::size_t i) { Weld &w = welds[need[i]]; w.nat = eval(w.p, w.in, w.nin, seed_of(w.key)); });
        // edges of cave triangles, their middles
        struct E { std::uint64_t k; int t; int s; }; vector<E> ed;
        for (std::size_t i = 0; i < tri.size(); ++i) if (tri[i].cave) for (int s = 0; s < 3; ++s) { const int a = vw[tri[i].c][tri[i].v[s]], b = vw[tri[i].c][tri[i].v[(s + 1) % 3]]; if (a != b && len(welds[a].p - welds[b].p) > min_edge) ed.push_back({ekey(a, b), (int)i, s}); }
        std::sort(ed.begin(), ed.end(), [](const E &a, const E &b) { return a.k != b.k ? a.k < b.k : a.t < b.t; });
        vector<std::pair<std::size_t, std::size_t>> run; for (std::size_t i = 0; i < ed.size();) { std::size_t j = i; while (j < ed.size() && ed[j].k == ed[i].k) ++j; run.push_back({i, j}); i = j; }
        vector<float> mv(run.size()); vector<std::uint8_t> todo(run.size(), 0); for (std::size_t r = 0; r < run.size(); ++r) { const auto it = mids.find(ed[run[r].first].k); if (it != mids.end()) mv[r] = it->second; else todo[r] = 1; }
        par(run.size(), [&](std::size_t r) { if (!todo[r]) return; const std::uint64_t k = ed[run[r].first].k; const V3 m = (welds[k >> 32].p + welds[k & 0xFFFFFFFF].p) * .5f; int in[6], n = 0; for (std::size_t j = run[r].first; j < run[r].second && n < 6; ++j) in[n++] = ed[j].t; mv[r] = eval(m, in, n, seed_of(k)); });
        std::unordered_map<std::uint64_t, std::uint8_t> split;
        auto V = [&](int w) { const float v = welds[w].in_val(); return v < -1.5f ? -1.f : v; };
        for (std::size_t r = 0; r < run.size(); ++r) { const std::uint64_t k = ed[run[r].first].k; if (todo[r]) mids[k] = mv[r]; const float a = V(int(k >> 32)), b = V(int(k & 0xFFFFFFFF)); if (mv[r] < 0 || a < 0 || b < 0) continue; if (std::fabs(mv[r] - (a + b) * .5f) > tol) split[k] = 1; }
        // corners held at 1 because the triangle reaches open air, and the middle of big triangles
        auto longest = [&](const W &w) { std::uint64_t best = 0; float bl = 0; for (int s = 0; s < 3; ++s) { const int a = vw[w.c][w.v[s]], b = vw[w.c][w.v[(s + 1) % 3]]; const float l = len(welds[a].p - welds[b].p); if (a != b && (l > bl || (l == bl && ekey(a, b) < best))) bl = l, best = ekey(a, b); } return std::make_pair(best, bl); };
        vector<int> cen; for (std::size_t i = 0; i < tri.size(); ++i) if (tri[i].cave) { if (tri[i].open) { float worst = 0; for (auto v : tri[i].v) { const Weld &w = welds[vw[tri[i].c][v]]; if (w.nat >= 0) worst = std::max(worst, 1 - w.nat); } if (worst > tol) { const auto l = longest(tri[i]); if (l.second > (worst > .5f ? std::min(min_edge, 5.f) : min_edge)) split[l.first] = 1; } } if (!checked[i]) cen.push_back((int)i); }
        vector<std::uint8_t> bad(cen.size(), 0);
        par(cen.size(), [&](std::size_t q) { const W &w = tri[cen[q]]; if (longest(w).second < 2 * min_edge) return; for (auto v : w.v) if (V(vw[w.c][v]) < 0) return; V3 p[3]; corners(w, p); int k; const std::uint32_t sd = seed_of(welds[vw[w.c][w.v[0]]].key * 3 + welds[vw[w.c][w.v[1]]].key);
            static const float U[7][3] = {{1 / 3.f, 1 / 3.f, 1 / 3.f}, {.6f, .2f, .2f}, {.2f, .6f, .2f}, {.2f, .2f, .6f}, {.42f, .42f, .16f}, {.42f, .16f, .42f}, {.16f, .42f, .42f}};
            const int np = longest(w).second > 3 * min_edge ? 7 : 1; for (int j = 0; j < np && !bad[q]; ++j) { float l = 0; for (int e = 0; e < 3; ++e) l += U[j][e] * V(vw[w.c][w.v[e]]); const float v = light_at(p[0] * U[j][0] + p[1] * U[j][1] + p[2] * U[j][2] + w.n * 1.5f, g_rays / 2, sd + j, &k); if (k != ROCK && std::fabs(v - l) > (j ? 1.5f : 1.f) * tol) bad[q] = 1; } });
        for (std::size_t q = 0; q < cen.size(); ++q) { checked[cen[q]] = 1; if (bad[q]) split[longest(tri[cen[q]]).first] = 1; }
        std::printf("      round %d: %zu triangles, %zu corners, %zu edges to split\n", level + 1, tri.size(), welds.size(), split.size()); std::fflush(stdout);
        if (split.empty() || level == 23) break;
        // split
        vector<W> nt; vector<std::uint8_t> nc; nt.reserve(tri.size() + split.size() * 2); vector<std::size_t> again;
        for (std::size_t i = 0; i < tri.size(); ++i) {
            const W w = tri[i]; Chunk &C = R.c[w.c]; std::uint32_t m[3]; int nm = 0;
            for (int s = 0; s < 3; ++s) {
                m[s] = ~0u; const std::uint32_t a = w.v[s], b = w.v[(s + 1) % 3]; const int wa = vw[w.c][a], wb = vw[w.c][b]; if (wa == wb || !split.count(ekey(wa, wb))) continue;
                ++nm; auto r = made[w.c].insert({{std::min(a, b), std::max(a, b)}, 0}); if (!r.second) { m[s] = r.first->second; continue; }
                const FVert x = C.v[std::min(a, b)], y = C.v[std::max(a, b)]; FVert q = x;
                for (int k = 0; k < 3; ++k) q.p[k] = (x.p[k] + y.p[k]) * .5f, q.c[k] = std::uint8_t((x.c[k] + y.c[k] + 1) / 2);
                for (int k = 0; k < 2; ++k) q.uv[k] = (x.uv[k] + y.uv[k]) * .5f;
                const V3 n = nrm({float(x.n[0] + y.n[0]), float(x.n[1] + y.n[1]), float(x.n[2] + y.n[2])}); q.n[0] = std::int8_t(std::lround(n.x * 127)), q.n[1] = std::int8_t(std::lround(n.y * 127)), q.n[2] = std::int8_t(std::lround(n.z * 127));
                m[s] = (std::uint32_t)C.v.size(); C.v.push_back(q); vw[w.c].push_back(-1); const int nw = weld(w.c, m[s], true); r.first->second = m[s];
                welds[nw].act = true; if (welds[nw].nat == -1) { const auto it = mids.find(ekey(wa, wb)); if (it != mids.end()) welds[nw].nat = it->second; }
            }
            if (!nm) { nt.push_back(w); nc.push_back(checked[i]); continue; }
            auto put = [&](std::uint32_t a, std::uint32_t b, std::uint32_t c) { W q = w; q.v[0] = a, q.v[1] = b, q.v[2] = c; if (w.open && w.cave) again.push_back(nt.size()); nt.push_back(q); nc.push_back(0); };
            const std::uint32_t a = w.v[0], b = w.v[1], c = w.v[2];
            if (nm == 3) put(a, m[0], m[2]), put(m[0], b, m[1]), put(m[2], m[1], c), put(m[0], m[1], m[2]);
            else if (nm == 1) { const int s = m[0] != ~0u ? 0 : m[1] != ~0u ? 1 : 2; const std::uint32_t p = w.v[s], q = w.v[(s + 1) % 3], r = w.v[(s + 2) % 3]; put(p, m[s], r), put(m[s], q, r); }
            else { const int s = m[0] == ~0u ? 0 : m[1] == ~0u ? 1 : 2; const std::uint32_t p = w.v[s], q = w.v[(s + 1) % 3], r = w.v[(s + 2) % 3], mq = m[(s + 1) % 3], mr = m[(s + 2) % 3]; put(mq, r, mr), put(p, q, mq), put(p, mq, mr); }
        }
        tri.swap(nt); checked.swap(nc);
        par(again.size(), [&](std::size_t i) { W &w = tri[again[i]]; w.cave = false; classify(w, 1.2f, 70, true); });
    }
    // 4. last check: no open land may darken. A denser, different set of points; corners of a triangle that fails go to 1, until none is left
    say(5, "checking that open land stays as it is");
    vector<std::uint8_t> why(welds.size(), 0); for (std::size_t i = 0; i < welds.size(); ++i) why[i] = std::uint8_t((welds[i].forced ? 1 : 0) | (welds[i].nat < -1.5f ? 2 : 0) | (welds[i].act ? 0 : 4));   // --dump only
    // corners no seen place belongs to: as their neighbours along the edges
    { vector<vector<int>> nb(welds.size()); for (const W &w : tri) for (int s = 0; s < 3; ++s) { const int a = vw[w.c][w.v[s]], b = vw[w.c][w.v[(s + 1) % 3]]; if (welds[a].act && welds[a].nat < -1.5f) nb[a].push_back(b); if (welds[b].act && welds[b].nat < -1.5f) nb[b].push_back(a); }
      for (int pass = 0; pass < 40; ++pass) { vector<std::pair<int, float>> set; for (std::size_t i = 0; i < nb.size(); ++i) if (!nb[i].empty() && welds[i].nat < -1.5f) { float s = 0; int n = 0; for (int b : nb[i]) if (welds[b].nat >= 0) s += welds[b].nat, ++n; if (n) set.push_back({(int)i, s / n}); } if (set.empty()) break; for (auto &x : set) welds[x.first].nat = x.second; } }
    for (Weld &w : welds) if (w.nat < 0) w.nat = 1;
    for (int pass = 0; pass < 20; ++pass) {
        vector<std::uint8_t> bad(tri.size(), 0);
        par(tri.size(), [&](std::size_t i) { const W &w = tri[i]; float lo = 1; for (auto v : w.v) lo = std::min(lo, w.open && !w.cave ? welds[vw[w.c][v]].val() : welds[vw[w.c][v]].in_val()); if (lo > .996f) return; V3 p[3]; corners(w, p); const float e = std::max(len(p[1] - p[0]), std::max(len(p[2] - p[0]), len(p[2] - p[1]))); const int k = (int)clampf(std::ceil(e / 1.f), 6, 90);
            for (int a = 0; a <= k; ++a) for (int b = 0; a + b <= k; ++b) { const float u = clampf(a / (float)k, .004f, .992f), v = std::min(clampf(b / (float)k, .004f, .992f), .996f - u); if (v < 0) continue; V3 q = p[0] * (1 - u - v) + p[1] * u + p[2] * v + w.n; if (q.y < .5f) q.y = .5f; float d; if (where(q, d) == OPEN && !open_dark(q)) { bad[i] = 1; return; } } });
        std::size_t n = 0; for (std::size_t i = 0; i < tri.size(); ++i) if (bad[i]) { ++n; for (auto v : tri[i].v) { Weld &w = welds[vw[tri[i].c][v]]; w.forced = true; if (tri[i].cave) w.mixed = true; } tri[i].open = true; }
        std::printf("      pass %d: %zu triangles corrected\n", pass + 1, n); std::fflush(stdout); if (!n) break;
    }
    if (!dump.empty()) if (std::FILE *f = std::fopen(dump.c_str(), "wb")) {   // for check_cavelight: position, light, why a corner is held at 1 (1 its triangle reaches open air, 2 inside rock, 4 no cave triangle, 8 last check)
        for (std::size_t i = 0; i < welds.size(); ++i) { const std::uint32_t y = why[i] | (welds[i].forced && !(why[i] & 1) ? 8u : 0u); std::fwrite(&welds[i].p, 4, 3, f), std::fwrite(&welds[i].nat, 4, 1, f), std::fwrite(&y, 4, 1, f); }
        std::fclose(f);
    }
    // 5. the map of cave air for everything else
    say(6, "map for water, plane and objects, and writing the file");
    constexpr int PX = 500, PZ = 875, PS = 16, LY = 3;
    struct Tx { std::uint16_t f = 0xFFFF, c = 0xFFFF; std::uint8_t a = 255, b = 255; }; static_assert(sizeof(Tx) == 6, "texel");
    vector<std::uint8_t> mark((std::size_t)(CW / 2) * (CH / 2), 0);
    for (std::size_t i = 0; i < A.size(); ++i) if (cave((int)i) && !(A[i].x & 1) && !(A[i].z & 1)) for (int z = -1; z < 2; ++z) for (int x = -1; x < 2; ++x) { const int X = A[i].x / 2 + x, Z = A[i].z / 2 + z; if (X >= 0 && Z >= 0 && X < CW / 2 && Z < CH / 2) mark[(std::size_t)Z * (CW / 2) + X] = 1; }
    vector<std::uint16_t> page((std::size_t)PX * PZ, 0xFFFF); vector<std::pair<int, int>> cols; int np = 0;
    for (int Z = 0; Z < CH / 2; ++Z) for (int X = 0; X < CW / 2; ++X) if (mark[(std::size_t)Z * (CW / 2) + X]) { std::uint16_t &p = page[(std::size_t)(Z / PS) * PX + X / PS]; if (p == 0xFFFF) p = (std::uint16_t)np++; cols.push_back({X, Z}); }
    vector<Tx> tx((std::size_t)np * PS * PS * LY); std::atomic<int> dropped{0};
    par(cols.size(), [&](std::size_t i) {
        const int X = cols[i].first, Z = cols[i].second; vector<Air> l; vector<int> id; const float px = (2 * X + .5f) * CS - 80000, pz = (2 * Z + .5f) * CS - 140000;
        const auto it = AM.find(ck(2 * X, 2 * Z));
        if (it != AM.end()) for (int k = 0; k < it->second.second; ++k) l.push_back(A[it->second.first + k]), id.push_back(it->second.first + k);
        else { const Hit h = trace({px, 6000, pz}, {0.0007f, -1, 0.001f}); l.push_back({2 * X, 2 * Z, h.i < 0 ? 0.f : std::max(0.f, 6000 - h.t), 1e9f}), id.push_back(-1); }
        vector<int> o; for (int k = 0; k < (int)l.size(); ++k) if (id[k] >= 0 && cave(id[k])) o.push_back(k); for (int k = 0; k < (int)l.size(); ++k) if (!(id[k] >= 0 && cave(id[k]))) o.push_back(k);
        if ((int)o.size() > LY) ++dropped;
        for (int k = 0; k < (int)o.size() && k < LY; ++k) { const Air &a = l[o[k]]; Tx &t = tx[(((std::size_t)page[(std::size_t)(Z / PS) * PX + X / PS] * PS + Z % PS) * PS + X % PS) * LY + k];
            t.f = (std::uint16_t)clampf(std::round(a.f * 8), 0, 65534); if (!sky(a)) t.c = (std::uint16_t)clampf(std::round(a.c * 8), 0, 65534);
            if (id[o[k]] >= 0 && cave(id[o[k]])) { const float h = std::min(3.f, (a.c - a.f) * .25f), w = smooth(0, BLEND, a.d - 5), s = (float)(Z * 8000 + X); if (w > 0) for (int e = 0; e < 2; ++e) { const V3 p{px, e ? a.c - h : a.f + h, pz}; (e ? t.b : t.a) = (std::uint8_t)std::lround(255 * (1 + (shown(trace_day(p, g_rays / 2, (std::uint32_t)s * 2 + e)) - 1) * w)); } } }
    }, 16);
    // 6. write: whole nearest-level copies of the squares that changed
    struct Out { int c; std::vector<std::uint32_t> idx; }; vector<Out> outs; vector<vector<int>> by(R.c.size()); for (std::size_t i = 0; i < tri.size(); ++i) by[tri[i].c].push_back((int)i);
    long long tb = 0, ta = 0, vb = 0, va = 0, darkv = 0; std::uint64_t cur = 64; vector<std::uint8_t> dir, body;
    for (std::size_t c = 0; c < R.c.size(); ++c) {
        Chunk &C = R.c[c]; std::unordered_map<int, std::int8_t> dk; bool any = C.v.size() > nv0[c];
        {   // a second copy of a corner where inside and outside keep different light
            std::unordered_map<std::uint32_t, std::uint32_t> twin;
            for (int i : by[c]) { W &w = tri[i]; if (w.open && !w.cave) continue; for (auto &v : w.v) { const Weld &q = welds[vw[c][v]]; if (q.val() - q.in_val() < .02f) continue; const auto r = twin.insert({v, (std::uint32_t)C.v.size()}); if (r.second) { const FVert x = C.v[v]; C.v.push_back(x), vw[c].push_back(-2 - vw[c][v]); any = true; } v = r.first->second; } }
        }
        for (std::size_t v = 0; v < C.v.size(); ++v) { const int w = vw[c][v]; if (w == -1) continue; const bool in = w < -1; const int wi = in ? -2 - w : w; const int b = (int)std::lround((1 - clampf(in ? welds[wi].in_val() : welds[wi].val(), 0, 1)) * 127); C.v[v].n[3] = (std::int8_t)b; if (b) { any = true, ++darkv; if (!in) dk[wi] = (std::int8_t)b; } }
        if (!any) continue;
        for (std::size_t v = 0; v < nv0[c]; ++v) if (vw[c][v] < 0) { FVert q = C.v[v]; q.p[1] -= 12; const auto it = dk.find(find_weld(C, q)); if (it != dk.end()) C.v[v].n[3] = it->second; }   // the lower edge of a skirt: as its upper edge
        std::unordered_map<int, vector<std::uint32_t>> ch; for (int i : by[c]) for (auto v : tri[i].v) ch[tri[i].order].push_back(v);
        vector<std::uint32_t> ix; vector<FGroup> gs = C.g;
        for (FGroup &G : gs) { const std::uint32_t f = (std::uint32_t)ix.size(); for (std::uint32_t k = G.first; k < G.first + G.real; k += 3) { const auto it = G.tint[3] ? ch.end() : ch.find((int)k); if (it == ch.end()) ix.insert(ix.end(), {C.i[k], C.i[k + 1], C.i[k + 2]}); else ix.insert(ix.end(), it->second.begin(), it->second.end()); }
            const std::uint32_t real = (std::uint32_t)ix.size() - f; ix.insert(ix.end(), C.i.begin() + G.first + G.real, C.i.begin() + G.first + G.count); G.count = (std::uint32_t)ix.size() - f, G.first = f, G.real = real; }
        tb += (long long)C.i.size() / 3, ta += (long long)ix.size() / 3, vb += (long long)nv0[c], va += (long long)C.v.size();
        outs.push_back({(int)c, ix}); auto add = [&](const void *p, std::size_t n) { const std::size_t o = body.size(); body.resize(o + n); std::memcpy(&body[o], p, n); return o; };
        std::uint8_t e[48] = {}; const std::uint16_t x = (std::uint16_t)C.x, z = (std::uint16_t)C.z; const std::uint32_t u[5] = {(std::uint32_t)c, (std::uint32_t)C.v.size(), (std::uint32_t)ix.size(), (std::uint32_t)gs.size(), (std::uint32_t)nv0[c]};
        const std::uint64_t o[3] = {add(C.v.data(), C.v.size() * 28), add(ix.data(), ix.size() * 4), add(gs.data(), gs.size() * 40)};
        std::memcpy(e, &x, 2), std::memcpy(e + 2, &z, 2), std::memcpy(e + 4, u, 20), std::memcpy(e + 24, o, 24); dir.insert(dir.end(), e, e + 48);
    }
    cur += dir.size(); for (std::size_t i = 0; i < outs.size(); ++i) for (int k = 0; k < 3; ++k) { std::uint64_t o; std::memcpy(&o, &dir[48 * i + 24 + 8 * k], 8); o += cur; std::memcpy(&dir[48 * i + 24 + 8 * k], &o, 8); }
    std::uint8_t h[64] = {}; std::memcpy(h, "SKCL", 4); const std::uint32_t hu[3] = {1, (std::uint32_t)R.c.size(), (std::uint32_t)outs.size()}; const std::uint64_t hq[2] = {R.bytes, cur + body.size()}; std::memcpy(h + 4, hu, 12), std::memcpy(h + 16, hq, 16), std::memcpy(h + 32, &BLEND, 4), std::memcpy(h + 36, &POWER, 4);
    const std::string tmp = out + ".tmp"; std::FILE *f = std::fopen(tmp.c_str(), "wb"); if (!f) { std::printf("cannot write %s\n", tmp.c_str()); return 1; }
    const std::uint32_t mu[6] = {20, PX, PZ, PS, (std::uint32_t)np, LY}; const float first = 5;
    bool ok = std::fwrite(h, 1, 64, f) == 64 && std::fwrite(dir.data(), 1, dir.size(), f) == dir.size() && std::fwrite(body.data(), 1, body.size(), f) == body.size() && std::fwrite("SKCM", 1, 4, f) == 4 && std::fwrite(mu, 4, 6, f) == 6 && std::fwrite(&first, 4, 1, f) == 1 && std::fwrite(page.data(), 2, page.size(), f) == page.size() && std::fwrite(tx.data(), 6, tx.size(), f) == tx.size();
    ok = std::fclose(f) == 0 && ok; std::remove(out.c_str()); if (!ok || std::rename(tmp.c_str(), out.c_str())) { std::printf("writing %s failed (disk full?)\n", out.c_str()); std::remove(tmp.c_str()); return 1; }
    int oin = 0; for (auto &t : oddt) { float d; if (where((t.p[0] + t.p[1] + t.p[2]) * (1 / 3.f) + V3{0, 1, 0}, d) == CAVE) ++oin; }
    std::printf("wrote %s: %.1f MB (land %.1f, map %.2f: %d pages, %d columns with more than %d layers)\n", out.c_str(), (64 + dir.size() + body.size() + 32 + page.size() * 2 + tx.size() * 6) / 1048576., body.size() / 1048576., (page.size() * 2 + tx.size() * 6) / 1048576., np, dropped.load(), LY);
    std::printf("%zu land squares: triangles %lld -> %lld (+%lld), vertices %lld -> %lld (+%lld), %lld dark; sheets and fences the game draws itself: %lld, %d of them in caves\n", outs.size(), tb, ta, ta - tb, vb, va, va - vb, darkv, odd, oin);
    std::printf("done in %.0f s on %d threads\n", now() - t0, g_jobs); (void)npart; (void)ncave;
    return 0;
}

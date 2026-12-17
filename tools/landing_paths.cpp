// Sky Odyssey: offline check of the landing guide's path generator (src/vr/vr_landing_path.h) on a RAM dump: for every record of the game's runway list and both ends
// (four ends for a near-square area), the path the guide would make, its terrain clearance, the bend chosen and whether it can be made safe. Own code.
// Build and run (Git Bash, from the project folder):
//   x86_64-w64-mingw32-clang++.exe -std=c++17 -O1 -Isrc/vr tools/landing_paths.cpp -o build/landing_paths.exe
//   build/landing_paths.exe <ram.bin> <heightmap.bin> [side_offset_m]
// ram.bin: a dump of the game's 32 MB RAM (e.g. build\flightstate\r6900\ram.bin, local only); heightmap.bin: tools\farland\build_heightmap.py. Neither is in git.
#include "vr_landing_path.h"
#include <cstdlib>
#include <string>

using namespace skyo::landing;

// the first version's stepping (the trial's helper object, states 2 and 3) written out again, to prove that make_path() gives the same plates
static int selftest() {
    int bad = 0;
    for (int stage : {4, 7}) {
        const std::int64_t goal[3] = {static_cast<std::int64_t>(133275.37 * 32768), static_cast<std::int64_t>(-220.0 * 32768), static_cast<std::int64_t>(149524.61 * 32768)};
        std::int64_t pos[3] = {goal[0], goal[1], goal[2]};
        float pitch = 0.0f, yaw = stage == 4 ? 135.0f : 90.0f;
        const float dp = stage == 4 ? 0.8f : 0.6f, dy = stage == 4 ? 0.6f : 0.9f;
        step_pos(pos, pitch, yaw, -1.0f, 200.0f);
        std::int64_t old_pos[25][3];
        float old_pitch[25], old_yaw[25];
        for (int cnt = 1; cnt <= 25; ++cnt) {   // state 3: the plate is made first, then the turn and the step
            for (int k = 0; k < 3; ++k) old_pos[cnt - 1][k] = pos[k];
            old_pitch[cnt - 1] = pitch, old_yaw[cnt - 1] = yaw;
            pitch += dp, yaw += dy;
            step_pos(pos, pitch, yaw, 0.0f, 60.0f);
        }
        Runway r;
        for (int k = 0; k < 3; ++k) r.c[k] = goal[k] / 32768.0;
        PathChoice pc;
        trial_path(r, stage, pc);
        // trial_path starts from the double centre: use the integer start instead, as vr_landing.h does from the record's integer mean
        PathSpec sp = pc.spec;
        for (int k = 0; k < 3; ++k) sp.start[k] = goal[k];
        Path np;
        make_path(sp, np);
        for (int n = 0; n < 25; ++n) { for (int k = 0; k < 3; ++k) if (np.pos[n][k] != old_pos[n][k]) ++bad; if (np.pitch[n] != old_pitch[n] || np.yaw[n] != old_yaw[n]) ++bad; }
        std::printf("selftest stage %d: plate 1 at (%.1f, %.1f, %.1f), plate 25 at (%.1f, %.1f, %.1f), climb %.1f m\n", stage, old_pos[0][0] / 32768.0, old_pos[0][1] / 32768.0, old_pos[0][2] / 32768.0, old_pos[24][0] / 32768.0, old_pos[24][1] / 32768.0, old_pos[24][2] / 32768.0, (old_pos[0][1] - old_pos[24][1]) / 32768.0);
    }
    std::printf("selftest: %s (%d differences)\n", bad ? "FAILED" : "make_path equals the first version's stepping", bad);
    return bad ? 1 : 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--selftest")) return selftest();
    if (argc < 3) { std::fprintf(stderr, "usage: landing_paths ram.bin heightmap.bin [side_offset_m]\n"); return 2; }
    const double side = argc > 3 ? std::atof(argv[3]) : 0.0;
    std::vector<std::uint8_t> ram;
    {
        std::FILE *f = std::fopen(argv[1], "rb");
        if (!f) { std::fprintf(stderr, "cannot open %s\n", argv[1]); return 2; }
        std::fseek(f, 0, SEEK_END);
        const long n = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        ram.resize(static_cast<std::size_t>(n));
        if (std::fread(ram.data(), 1, ram.size(), f) != ram.size()) return 2;
        std::fclose(f);
    }
    Terrain t;
    if (!t.load(argv[2])) { std::fprintf(stderr, "cannot read the heightmap %s\n", argv[2]); return 2; }
    CaveMap cm;
    {
        std::string cp = argv[2];
        cp = cp.substr(0, cp.find_last_of("/\\") + 1) + "cavemap.bin";
        if (argc > 5) cp = argv[5];
        if (cm.load(cp.c_str())) std::printf("cave layers: %zu tiles from %s\n", cm.tiles.size(), cp.c_str()); else std::printf("no cave layers (%s)\n", cp.c_str());
    }
    std::vector<Runway> rw;
    read_runways(ram.data(), rw);
    std::printf("%zu records; plane 1600 m out on each end's axis, side offset %.0f m\n", rw.size(), side);
    std::printf("%-6s %-9s %-9s %-6s %-8s %-4s %-4s %-5s %-8s %-7s %-6s\n", "id", "size", "up_m", "buried", "end", "bend", "dp", "tried", "result", "plates", "last_up");
    int shortened = 0, total = 0, blocked = 0;
    for (Runway &r : rw) {
        r.buried = is_buried(r, t);
        double share = 0.0;
        if (r.buried && cm.ok()) { share = cm.floor_share(r.corner, r.up()); r.cave = share >= 0.5; std::printf("record 0x%X is buried: floor at its height with a roof over %.0f%% of its area -> %s\n", r.id, share * 100.0, r.cave ? "a cave runway" : "not landable (left out)"); }
        for (int axis = 0; axis < r.naxes; ++axis) {
            for (int eps = 1; eps >= -1; eps -= 2) {
                const double *a = r.ax[axis];
                Plane pl;
                pl.p[0] = r.c[0] + eps * a[0] * 1600.0 + side * -eps * a[1], pl.p[2] = r.c[2] + eps * a[1] * 1600.0 + side * eps * a[0];
                pl.p[1] = r.c[1] - 250.0;
                pl.v[0] = -eps * a[0] * 5.0, pl.v[1] = -eps * a[1] * 5.0, pl.moving = true;
                double score = 0;
                const bool appr = approach_ok(r, axis, eps, pl, 1.0, &score);
                PathChoice pc;
                if (r.cave) choose_cave_path(r, axis, eps, cm, pc); else choose_path(r, axis, eps, pl, t, pc);
                char size[32], end[16];
                std::snprintf(size, sizeof size, "%.0fx%.0f", 2 * r.half[0], 2 * r.half[1]);
                std::snprintf(end, sizeof end, "%c%d(%.0f)", axis ? 'n' : 'a', eps, std::atan2(eps * a[0], eps * a[1]) * 57.29578 + (std::atan2(eps * a[0], eps * a[1]) < 0 ? 360 : 0));
                std::printf("0x%-4X %-9s %-9.0f %-6s %-8s %-4d %-4.1f %-5d %-8s %-7d %-6.0f%s\n", r.id, size, r.up(), r.buried ? "YES" : "", end, pc.bend, pc.dp, pc.tried, (r.buried && !r.cave) ? "skip" : r.cave && !pc.blocked ? (pc.shortened ? "cave-sh" : "cave") : pc.blocked ? "NONE" : pc.shortened ? "short" : "clear", pc.n, pc.n > 0 ? -pc.path.pos[pc.n - 1][1] / 32768.0 : 0.0, appr ? "" : "  (approach test fails at this probe)");
                if (pc.blocked && (!r.buried || r.cave)) {   // why: the first terrain along the way out that is 8 m or more above the runway (within 900 m beyond the end), and the highest within 900 m
                    double first = -1, firsth = 0, hi = 0, hid = 0;
                    for (double dd = 0; dd <= 900.0; dd += 25.0) {
                        const double x = r.c[0] + eps * a[0] * (r.half[axis] + dd), z = r.c[2] + eps * a[1] * (r.half[axis] + dd), u = t.up_wide(x, z, 20.0) - r.up();
                        if (first < 0 && u >= 8.0) first = dd, firsth = u;
                        if (u > hi) hi = u, hid = dd;
                    }
                    if (r.cave) std::printf("   why none: the cave layers leave less than %d plates of open space (floor %.0f m, roof) before the rock\n", kMinPlates, r.up()); else if (first >= 0) std::printf("   why none: terrain %.0f m above the runway only %.0f m beyond its end; highest %.0f m at %.0f m\n", firsth, first, hi, hid); else std::printf("   why none: no terrain above the runway within 900 m; the raster/cap clearance (%.0f m at the worst point) fails over the first plates\n", -pc.margin);
                }
                if (argc > 4 && static_cast<std::uint32_t>(std::strtoul(argv[4], nullptr, 16)) == r.id && (pc.blocked || pc.shortened)) {   // the profile of one record's unsafe paths: plate, distance, path height up, terrain up
                    std::printf("   profile %s: plate n, path up m, terrain (wide) m\n", end);
                    for (int n = 0; n < kPlates; ++n) { const double x = pc.path.pos[n][0] / 32768.0, z = pc.path.pos[n][2] / 32768.0; std::printf("   %2d  up %6.0f  terrain %6.0f  (%.0f, %.0f)\n", n + 1, -pc.path.pos[n][1] / 32768.0, t.up_wide(x, z, 20.0), x, z); }
                }
                if (!r.buried || r.cave) { ++total; if (pc.blocked) ++blocked; else if (pc.shortened) ++shortened; }
            }
        }
    }
    std::printf("%d ends checked (buried records skipped): %d clear over all 25 plates, %d shortened (fewer plates, at least %d), %d none (no guide)\n", total, total - blocked - shortened, shortened, kMinPlates, blocked);
    return 0;
}

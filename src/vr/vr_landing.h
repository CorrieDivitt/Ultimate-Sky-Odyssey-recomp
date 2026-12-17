// Sky Odyssey: the landing guide of the Japanese trial disc (PCPX-96314), recreated for the USA game (docs\LANDING_GUIDE.md). Own code.
// Nothing here is taken from the game: it states the same behaviour, in our words, from the numbers read in the trial (docs\LANDING_GUIDE.md "Recreated").
//   SKYO_LANDING_GUIDE   unset / 0 / off = nothing at all (no code of this feature runs but one log line at start)
//                        1 / trial       = the trial's rules: Adventure-mode flight (mode word 0), stage 4 or 7, aircraft index 0, 1 or 2
//                        anyplane        = the same on stage 4 and 7 with any aircraft (our small extra; not other stages)
//   SKYO_LANDING_TEST_TELEPORT=<m>[,<up m>[,<from tick>[,<to tick>]]]   TEST ONLY: holds the aircraft's position <m> along the guide's heading from the goal runway
//                        (default from tick 400 to 1400 of flight ticks), to get a picture without flying 23 km. Not part of the guide; never set by the launcher.
// How it is drawn: the retail effect class this would need (0xA1) has an empty update and draw routine in the USA game, so the guide does not use the game's effect
// slots at all (no crowding of the game's own effects, 512 slots): tick() below runs the trial's rules once per game frame (the flight loop's camera build), and our
// renderer draws the 25 plates (vr_landing_render.inc) with the trial's geometry, colours and blending.
#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace skyo {
namespace landing {

enum class Mode { Off, Trial, AnyPlane };

inline Mode mode() {
    static const Mode m = [] {
        const char *v = std::getenv("SKYO_LANDING_GUIDE");
        Mode r = Mode::Off;
        if (v && *v) {
            if (!std::strcmp(v, "1") || !std::strcmp(v, "trial")) r = Mode::Trial;
            else if (!std::strcmp(v, "anyplane")) r = Mode::AnyPlane;
            else if (std::strcmp(v, "0") && std::strcmp(v, "off")) std::fprintf(stderr, "[skyo-landing] SKYO_LANDING_GUIDE=\"%s\" not understood (use trial, anyplane or 0): OFF\n", v);
        }
        std::fprintf(stderr, "[skyo-landing] SKYO_LANDING_GUIDE %s%s\n", r == Mode::Off ? "OFF" : r == Mode::Trial ? "ON, mode trial (stage 4 and 7, aircraft index 0 to 2)" : "ON, mode anyplane (stage 4 and 7, any aircraft)",
                     r == Mode::Off ? " (the guide does nothing)" : "");
        return r;
    }();
    return m;
}

// ---- the USA game's variables (SLUS_201.34 1.10; found by matching the trial's routines to the retail ones, docs\LANDING_GUIDE.md "Recreated")
constexpr std::uint32_t kStage = 0x282EA4, kPlane = 0x283F24, kGameMode = 0x283F7C, kGearPtr = 0x283F50, kFrozen = 0x283F48, kFxFree = 0x283ED0;
constexpr std::uint32_t kPlaneBlock = 0x375FA0;   // the aircraft's block: +0x550 / +0x558 / +0x560 position x / y / z (int64, 1/32768 m, y down), +0x630 gear (nonzero = down), +0x730 crashed
constexpr std::uint32_t kGoalId = 0x3823E0, kRunwayHead = 0x28BDC0;

// ---- what the renderer takes: up to 25 plates, each four corners in game world metres (x, y down, z) and its colour
struct PlateOut { double c[4][3]; std::uint8_t rgba[4]; };
struct Snapshot { std::uint32_t n = 0; std::uint64_t seq = 0; PlateOut p[25]; };
inline std::mutex g_m;
inline Snapshot g_snap;

namespace detail {
struct Plate {
    bool used = false, init = false;
    std::int64_t pos[3] = {};
    float pitch = 0, yaw = 0;
    int id = 0;
    std::uint32_t counter = 0;
    std::int64_t goal[3] = {};
    std::uint8_t g = 255;
};
struct State {
    bool alive = false;            // the trial's helper object exists
    int state = 0;
    std::uint16_t cnt = 0;         // the helper object's frame counter (+1 after each of its updates)
    std::int64_t goal[3] = {};     // goal runway centre as the object has it (zero until its first update)
    std::int64_t pos[3] = {};
    float pitch = 0, yaw = 0, step_y = 0, step_z = 0;
    float dp = 0, dy = 0;
    Plate pl[25];
    int made = 0, live = 0;
    bool announced = false;
    // flight tracking
    std::uint64_t last_tick_frame = 0, ticks = 0, flight_ticks = 0;
    bool seen = false, crash_prev = false;
    std::int64_t last_pos[3] = {};
    std::uint64_t seq = 0;
    int cur_stage = -1, cur_plane = -1;
    std::uint32_t cur_goal = 0;
    std::uint64_t log_fx = 0;
    std::uint32_t min_free = 0xFFFFFFFFu;
    bool tp_done_log = false;
};
inline State S;

inline std::uint32_t ld32(const std::uint8_t *r, std::uint32_t a) { std::uint32_t v; std::memcpy(&v, r + a, 4); return v; }
inline std::int64_t ld64(const std::uint8_t *r, std::uint32_t a) { std::int64_t v; std::memcpy(&v, r + a, 8); return v; }
inline void st64(std::uint8_t *r, std::uint32_t a, std::int64_t v) { std::memcpy(r + a, &v, 8); }
// TEST ONLY (SKYO_LANDING_TEST_AS_STAGE=4|7): read the game's stage as that number, so that a recorded flight of another mission can show the guide's picture (never set by a launcher)
inline std::uint32_t stage_of(const std::uint8_t *ram) {
    static const char *v = std::getenv("SKYO_LANDING_TEST_AS_STAGE");
    return v && *v ? static_cast<std::uint32_t>(std::strtoul(v, nullptr, 10)) : ld32(ram, kStage);
}
// TEST ONLY (SKYO_LANDING_TEST_GOAL=<hex runway id>, e.g. 1001): the goal runway id read as that (a free-flight stage has none)
inline std::uint32_t goal_of(const std::uint8_t *ram) {
    static const char *v = std::getenv("SKYO_LANDING_TEST_GOAL");
    return v && *v ? static_cast<std::uint32_t>(std::strtoul(v, nullptr, 16)) : ld32(ram, kGoalId);
}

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

// the centre of runway record <id>: the four corners' mean (x, z), the record's height; the runway list is a ring of nodes (+0 next, +8 record), a record starts with its id
// TEST ONLY (SKYO_LANDING_TEST_GOAL_NEAR=<game frame>): at that frame a goal is made up 700 m behind the aircraft on the guide's line (and 90 m below it), so a recorded flight of any mission can show the plates round the aircraft without a teleport (the game ends a flight that leaves its area)
inline bool g_test_goal_set = false;
inline std::int64_t g_test_goal[3] = {0, 0, 0};
inline bool runway_centre(const std::uint8_t *ram, std::uint32_t id, std::int64_t *out) {
    if (g_test_goal_set) { std::memcpy(out, g_test_goal, sizeof g_test_goal); return true; }
    std::uint32_t node = ld32(ram, kRunwayHead);
    for (int guard = 0; node != kRunwayHead && node != 0 && node < 0x01FF0000u && guard < 512; ++guard) {
        const std::uint32_t rec = ld32(ram, node + 8);
        if (rec != 0 && rec < 0x01FF0000u && static_cast<std::uint32_t>(ld64(ram, rec)) == id) {
            out[0] = (ld64(ram, rec + 0x08) + ld64(ram, rec + 0x18) + ld64(ram, rec + 0x28) + ld64(ram, rec + 0x38)) >> 2;
            out[1] = ld64(ram, rec + 0x48);
            out[2] = (ld64(ram, rec + 0x10) + ld64(ram, rec + 0x20) + ld64(ram, rec + 0x30) + ld64(ram, rec + 0x40)) >> 2;
            return true;
        }
        node = ld32(ram, node);
    }
    return false;
}
// 3-D distance in metres between the aircraft and a position: the 32-bit differences of the integer positions, as the game does
inline float dist_to(const std::uint8_t *ram, const std::int64_t *g) {
    double s = 0;
    for (int k = 0; k < 3; ++k) {
        const std::int32_t d = static_cast<std::int32_t>(g[k] - ld64(ram, kPlaneBlock + 0x550 + 8 * k));
        const double m = d / 32768.0;
        s += m * m;
    }
    return static_cast<float>(std::sqrt(s));
}

inline void publish() {
    std::lock_guard<std::mutex> l(g_m);
    Snapshot &o = g_snap;
    o.n = 0;
    for (int i = 0; i < 25; ++i) {
        const Plate &p = S.pl[i];
        if (!p.used) continue;
        PlateOut &q = o.p[o.n++];
        const M3 m = euler(p.pitch, p.yaw, 0.0f);
        static const float L[4][3] = {{-20, -1, -15}, {-20, -1, 15}, {20, -1, 15}, {20, -1, -15}};   // the plate: 40 by 30, 1 above its point
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 3; ++k) q.c[c][k] = p.pos[k] / 32768.0 + (L[c][0] * m.r[0][k] + L[c][1] * m.r[1][k] + L[c][2] * m.r[2][k]);
        q.rgba[0] = 255, q.rgba[1] = p.g, q.rgba[2] = 96, q.rgba[3] = static_cast<std::uint8_t>(p.id);
    }
    o.seq = ++S.seq;
}

inline void clear_plates(const char *why) {
    if (S.live > 0) std::fprintf(stderr, "[skyo-landing] guide removed: %d plates (%s)\n", S.live, why);
    for (Plate &p : S.pl) p = Plate();
    S.live = 0, S.made = 0, S.announced = false;
}

// one update of the helper object (the trial's landing help, run once per game frame)
inline void object_update(std::uint8_t *ram, const std::uint32_t goal_id, const std::uint32_t plane, const std::uint32_t stage) {
    State &s = S;
    const float f20 = dist_to(ram, s.goal);
    if (ld32(ram, kPlaneBlock + 0x730) != 0) {   // the aircraft is down: the object ends
        s.alive = false;
        std::fprintf(stderr, "[skyo-landing] helper object ends: the aircraft is down (crashed word 0x%X, state %d, %.0f m from the goal runway)\n", ld32(ram, kPlaneBlock + 0x730), s.state, f20);
        return;
    }
    if (s.state >= 2 && f20 > 2500.0f) s.state = 1;   // beyond 2500 from the goal: back to waiting
    switch (s.state < 6 ? s.state : 6) {
    case 0:   // find the goal runway's centre
        if (!runway_centre(ram, goal_id, s.goal)) {
            static bool once = false;
            if (!once) once = true, std::fprintf(stderr, "[skyo-landing] goal runway id 0x%X not in the runway list: the guide has no goal\n", goal_id);
        }
        s.state = 1;
        break;
    case 1:
        if (f20 < 2200.0f) s.state = 2;
        break;
    case 2:   // start of the path: the goal's centre, heading 135 (stage 4) or 90 (stage 7), first move 200 along it (and 1 up)
        for (int k = 0; k < 3; ++k) s.pos[k] = s.goal[k];
        s.pitch = 0.0f;
        s.yaw = stage == 4 ? 135.0f : 90.0f;
        s.dp = stage == 4 ? 0.8f : 0.6f;
        s.dy = stage == 4 ? 0.6f : 0.9f;
        step_pos(s.pos, s.pitch, s.yaw, -1.0f, 200.0f);
        s.state = 3;
        s.step_y = 0.0f, s.step_z = 60.0f;
        s.cnt = 0;
        break;
    case 3: {   // one plate per frame, 25 in all, 60 apart; each step turns the path
        const int n = s.cnt;
        if (n >= 1 && n <= 25) {
            Plate &p = s.pl[n - 1];
            p = Plate();
            p.used = true;
            for (int k = 0; k < 3; ++k) p.pos[k] = s.pos[k];
            p.pitch = s.pitch, p.yaw = s.yaw;
            p.id = (n * 255) / 30;
            ++s.made, ++s.live;
            if (n == 1) std::fprintf(stderr, "[skyo-landing] guide starts: stage %u, aircraft %u, goal runway 0x%X, %.0f m from its centre, first plate at (%.1f, %.1f, %.1f)\n", stage, plane, goal_id, f20, p.pos[0] / 32768.0, p.pos[1] / 32768.0, p.pos[2] / 32768.0);
            if (n == 25) std::fprintf(stderr, "[skyo-landing] guide created: stage %u, aircraft %u, goal runway 0x%X, %d plates (last at (%.1f, %.1f, %.1f), %.0f m from the goal's centre)\n", stage, plane, goal_id, s.made, p.pos[0] / 32768.0, p.pos[1] / 32768.0, p.pos[2] / 32768.0, f20);
        }
        s.pitch += s.dp, s.yaw += s.dy;
        step_pos(s.pos, s.pitch, s.yaw, s.step_y, s.step_z);
        if (s.cnt >= 25) s.state = 4;
        break;
    }
    case 4: {   // under 1800: wait for the gear (aircraft 1: its own flag; 8, 9, 10: no wait); the trial prints its second message here, we only keep the order of the states
        if (!(f20 < 1800.0f)) break;
        bool go = false;
        const std::uint32_t gp = ld32(ram, kGearPtr);
        if (plane == 1 && gp != 0 && gp < 0x01FF0000u && ld32(ram, gp + 0xa8) == 0) go = true;
        else if (plane == 8 || plane == 9 || plane == 10) go = true;
        else if (ld32(ram, kPlaneBlock + 0x630) != 0) go = true;
        if (go) s.state = 5;
        break;
    }
    case 5:   // the trial waits here while its message is on screen; we have no messages
        s.cnt = 0;
        s.state = 6;
        break;
    default:  // 6: 221 frames, then the object ends
        if (s.cnt >= 221) {
            s.alive = false;
            std::fprintf(stderr, "[skyo-landing] helper object ends: its time is up (plates stay until the aircraft is more than 2500 m from the goal)\n");
            return;
        }
        break;
    }
    ++s.cnt;
}

// one update of every plate: colour wave, removal beyond 2500 m of the goal
inline void plates_update(std::uint8_t *ram, bool frozen) {
    State &s = S;
    for (Plate &p : s.pl) {
        if (!p.used) continue;
        if (!p.init) {
            p.init = true;
            p.counter = static_cast<std::uint32_t>(p.id);
            if (!runway_centre(ram, goal_of(ram), p.goal)) std::memcpy(p.goal, s.goal, sizeof p.goal);
        }
        const std::int16_t ph = static_cast<std::int16_t>((p.counter << 10) & 0xFFFFu);
        const float angle = static_cast<float>(ph) * 9.58738e-05f;
        const float g = 191.0f - 64.0f * std::sin(angle);
        p.g = static_cast<std::uint8_t>(g < 0 ? 0 : g > 255 ? 255 : static_cast<int>(g));
        if (dist_to(ram, p.goal) > 2500.0f) { p.used = false, --s.live; continue; }
        if (!frozen) ++p.counter;
    }
    if (s.live == 0 && s.made > 0) { std::fprintf(stderr, "[skyo-landing] guide removed: all %d plates (the aircraft is more than 2500 m from the goal runway)\n", s.made); s.made = 0, s.announced = false; }
}

// TEST ONLY (SKYO_LANDING_TEST_TELEPORT): pin the aircraft on the guide's approach line
inline void test_teleport(std::uint8_t *ram, std::uint32_t stage) {
    static const char *v = std::getenv("SKYO_LANDING_TEST_TELEPORT");
    if (!v || !*v) return;
    static double dist = 0, up = 40, from = 400, to = 1400;
    static bool parsed = false;
    if (!parsed) {
        parsed = true;
        std::sscanf(v, "%lf,%lf,%lf,%lf", &dist, &up, &from, &to);
        std::fprintf(stderr, "[skyo-landing] TEST: the aircraft is held %.0f m from the goal runway along the guide's heading, %.0f m above the path end, flight ticks %.0f to %.0f (not part of the guide)\n", dist, up, from, to);
    }
    State &s = S;
    static std::uint64_t tp_ticks = 0;   // calls so far (one per game frame in flight; the same with the guide on or off)
    ++tp_ticks;
    if (tp_ticks < from || tp_ticks > to || (stage != 4 && stage != 7)) return;
    std::int64_t g[3];
    if (!runway_centre(ram, goal_of(ram), g)) return;
    const double h = (stage == 4 ? 135.0 : 90.0) * 3.14159265358979 / 180.0;
    const std::int64_t x = g[0] + static_cast<std::int64_t>(std::sin(h) * dist * 32768.0), z = g[2] + static_cast<std::int64_t>(std::cos(h) * dist * 32768.0), y = g[1] - static_cast<std::int64_t>((250.0 + up) * 32768.0);
    st64(ram, kPlaneBlock + 0x550, x), st64(ram, kPlaneBlock + 0x558, y), st64(ram, kPlaneBlock + 0x560, z);
    s.last_pos[0] = x, s.last_pos[1] = y, s.last_pos[2] = z;   // so that the jump is not taken for a new flight
    static const bool nocrash = std::getenv("SKYO_LANDING_TEST_NOCRASH") != nullptr;   // TEST ONLY: the demo flight's far-away jump is taken by the game for a crash; this clears that word so the picture can be taken
    if (nocrash) std::memset(ram + kPlaneBlock + 0x730, 0, 4);
    if (!s.tp_done_log) s.tp_done_log = true, std::fprintf(stderr, "[skyo-landing] TEST: aircraft position written at tick %llu\n", static_cast<unsigned long long>(tp_ticks));
}
}  // namespace detail

// once per game frame, from the flight loop's camera build (skyo_vr_eye_hook phase 0)
inline void tick(std::uint8_t *ram, std::uint64_t frame) {
    if (!ram) return;
    using namespace detail;
    if (mode() == Mode::Off) {   // TEST ONLY: the same teleport with the guide off, for the picture without the guide; nothing at all unless SKYO_LANDING_TEST_TELEPORT is set
        if (std::getenv("SKYO_LANDING_TEST_TELEPORT")) test_teleport(ram, stage_of(ram));
        return;
    }
    State &s = S;
    const std::uint32_t stage = stage_of(ram), plane = ld32(ram, kPlane), gmode = ld32(ram, kGameMode), goal_id = goal_of(ram);
    if (!g_test_goal_set) {   // TEST ONLY, see runway_centre
        static const char *gn = std::getenv("SKYO_LANDING_TEST_GOAL_NEAR");
        if (gn && *gn && frame >= std::strtoull(gn, nullptr, 10)) {
            const double h = (stage == 4 ? 135.0 : 90.0) * 3.14159265358979 / 180.0;
            g_test_goal[0] = ld64(ram, kPlaneBlock + 0x550) - static_cast<std::int64_t>(std::sin(h) * 700.0 * 32768.0);
            g_test_goal[1] = ld64(ram, kPlaneBlock + 0x558) + static_cast<std::int64_t>(90.0 * 32768.0);
            g_test_goal[2] = ld64(ram, kPlaneBlock + 0x560) - static_cast<std::int64_t>(std::cos(h) * 700.0 * 32768.0);
            g_test_goal_set = true;
            std::memcpy(S.goal, g_test_goal, sizeof g_test_goal); if (S.alive && S.state < 2) S.state = 1;
            std::fprintf(stderr, "[skyo-landing] TEST: a goal made up 700 m behind the aircraft at frame %llu (not part of the guide)\n", static_cast<unsigned long long>(frame));
        }
    }
    test_teleport(ram, stage);   // TEST ONLY, nothing unless SKYO_LANDING_TEST_TELEPORT is set
    const bool crash = ld32(ram, kPlaneBlock + 0x730) != 0;
    const bool eligible = gmode == 0 && (stage == 4 || stage == 7) && (mode() == Mode::AnyPlane || plane <= 2);
    // a new flight: the first tick, a gap of 3 s without flight (menus, briefing), the aircraft jumping, or the crashed flag going down
    bool fresh = !s.seen;
    if (s.seen && frame > s.last_tick_frame + 180) fresh = true;
    if (s.seen && s.crash_prev && !crash) fresh = true;
    static std::uint32_t last_stage = 0xFFFFFFFFu;   // in Free Flight the stage word changes in flight (another open area): that is a new start, the guide is made or removed for the new stage
    if (s.seen && stage != last_stage) fresh = true;
    last_stage = stage;
    if (s.seen) {
        double j = 0;
        for (int k = 0; k < 3; ++k) { const double d = (ld64(ram, kPlaneBlock + 0x550 + 8 * k) - s.last_pos[k]) / 32768.0; j += d * d; }
        if (j > 300.0 * 300.0) fresh = true;
    }
    s.seen = true, s.last_tick_frame = frame, s.crash_prev = crash;
    for (int k = 0; k < 3; ++k) s.last_pos[k] = ld64(ram, kPlaneBlock + 0x550 + 8 * k);
    ++s.ticks;
    if (fresh) {
        clear_plates("new flight");
        s.alive = false, s.flight_ticks = 0;
        if (eligible && !crash) {
            s = State(), s.seen = true, s.last_tick_frame = frame, s.crash_prev = crash;
            for (int k = 0; k < 3; ++k) s.last_pos[k] = ld64(ram, kPlaneBlock + 0x550 + 8 * k);
            s.alive = true, s.state = 0, s.cnt = 0, s.cur_stage = static_cast<int>(stage), s.cur_plane = static_cast<int>(plane), s.cur_goal = goal_id;
            std::fprintf(stderr, "[skyo-landing] flight starts: stage %u, aircraft %u, game mode %u, goal runway 0x%X: the guide's helper object is created (%s)\n", stage, plane, gmode, goal_id,
                         mode() == Mode::Trial ? "trial rules" : "anyplane");
        } else {
            std::fprintf(stderr, "[skyo-landing] flight starts: stage %u, aircraft %u, game mode %u: no guide (%s)\n", stage, plane, gmode, gmode != 0 ? "not mission mode" : stage != 4 && stage != 7 ? "stage is not 4 or 7" : "aircraft not 0 to 2 in mode trial");
        }
    }
    ++s.flight_ticks;
    const bool frozen = ld32(ram, kFrozen) != 0;
    if (s.alive) object_update(ram, goal_id, plane, stage);
    if (s.live > 0) plates_update(ram, frozen);
    if (s.live > 0) {   // the retail effect pool is untouched; its free count is logged while the guide is up, as the answer to "does it crowd the game's effects"
        const std::uint32_t freec = ld32(ram, kFxFree);
        if (freec < s.min_free) s.min_free = freec;
        if (++s.log_fx % 600 == 1) std::fprintf(stderr, "[skyo-landing] guide up: %d plates, retail effect pool free slots %u of 512 (lowest seen %u): the guide uses none\n", s.live, freec, s.min_free);
    }
    publish();
}

inline bool snapshot(Snapshot &out) {
    std::lock_guard<std::mutex> l(g_m);
    out = g_snap;
    return out.n > 0;
}

}  // namespace landing
}  // namespace skyo

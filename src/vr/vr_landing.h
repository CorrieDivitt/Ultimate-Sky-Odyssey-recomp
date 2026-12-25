// Sky Odyssey: the landing guide of the Japanese trial disc (PCPX-96314), recreated for the USA game (docs\LANDING_GUIDE.md), and its extension to ANY runway. Own code.
// Nothing here is taken from the game: it states the same behaviour, in our words, from the numbers read in the trial (docs\LANDING_GUIDE.md "Recreated", "Any runway").
//   SKYO_LANDING_GUIDE   unset            = off at start, the key (F12) can turn it on in flight; the last state is kept in skyo_landing_guide.ini next to the memory card (never in git)
//                        0 / off          = nothing at all (no key either; one log line at start)
//                        1 / any / on     = the guide on the approach to ANY runway, every stage and game mode with flight, every aircraft (vr_landing_path.h picks the runway and the path)
//                        trial            = the trial's rules only: Adventure-mode flight (mode word 0), stage 4 or 7, aircraft index 0, 1 or 2 (what the first version did)
//   SKYO_LANDING_KEY=<virtual-key code>   the toggle key (default 123 = F12; 0 = no key)
//   SKYO_OPEN_WORLD=1   Free Flight only: the game's "forbidden" grid cells are opened (docs\OPEN_WORLD.md); unset / 0 = the game as it is
//   SKYO_LANDING_TEST_TELEPORT=<m>[,<up m>[,<from tick>[,<to tick>]]]   TEST ONLY: holds the aircraft's position <m> along the guide's heading from the goal runway
//                        (default from tick 400 to 1400 of flight ticks), to get a picture without flying 23 km. Not part of the guide; never set by a launcher.
//   SKYO_LANDING_TEST_SCRIPT=<file>   TEST ONLY (vr_landing_test.h): a script that puts the aircraft into Free Flight and flies it; never set by a launcher.
// How it is drawn: the retail effect class this would need (0xA1) has an empty update and draw routine in the USA game, so the guide does not use the game's effect
// slots at all (no crowding of the game's own effects, 512 slots): tick() below runs the rules once per game frame (the flight loop's camera build), and our
// renderer draws the 25 plates (vr_landing_render.inc) with the trial's geometry, colours and blending.
#pragma once
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "vr_landing_path.h"
#include "vr_os.h"
#include "vr_options.h"   // B69: live overrides from the PC OPTIONS menu

#if defined(_WIN32) && !defined(SKYO_LANDING_OFFLINE)
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState(int vKey);
extern "C" __declspec(dllimport) char *__stdcall GetCommandLineA(void);
extern "C" __declspec(dllimport) void *__stdcall GetCurrentThread(void);
extern "C" __declspec(dllimport) int __stdcall SetThreadPriority(void *thread, int priority);
#endif

namespace skyo {
namespace landing {

enum class Mode { Off, Trial, AnyPlane };   // AnyPlane = the guide on the approach to any runway (the name is the first version's)

namespace cfg {
inline std::atomic<int> on{0};            // the guide is on now (the key flips it)
inline Mode kind = Mode::AnyPlane;         // what "on" means
inline bool locked_off = false;            // SKYO_LANDING_GUIDE=0: nothing at all, no key
inline int key_vk = 0x7B;                  // F12
inline std::string ini;                    // skyo_landing_guide.ini next to the memory card
inline std::string memcard_dir() {
#if defined(_WIN32) && !defined(SKYO_LANDING_OFFLINE)
    const char *cl = GetCommandLineA();
    if (!cl) return std::string();
    const char *p = std::strstr(cl, "--memcard");
    if (!p) return std::string();
    p += 9;
    while (*p == ' ' || *p == '=') ++p;
    std::string path;
    if (*p == '"') { ++p; while (*p && *p != '"') path += *p++; }
    else while (*p && *p != ' ') path += *p++;
    const std::size_t k = path.find_last_of("\\/");
    return k == std::string::npos ? std::string() : path.substr(0, k + 1);
#elif !defined(SKYO_LANDING_OFFLINE)
    return skyo_os::memcard_dir();
#else
    return std::string();
#endif
}
inline bool read_saved() {   // true = the file says on
    if (ini.empty()) return false;
    std::FILE *f = std::fopen(ini.c_str(), "rb");
    if (!f) return false;
    char b[128] = {};
    const std::size_t n = std::fread(b, 1, sizeof b - 1, f);
    std::fclose(f);
    b[n] = 0;
    const char *q = std::strstr(b, "landing_guide=");
    return q && (!std::strncmp(q + 14, "on", 2) || q[14] == '1');
}
inline void write_saved(bool v) {
    if (ini.empty()) return;
    if (std::FILE *f = std::fopen(ini.c_str(), "wb")) { std::fprintf(f, "landing_guide=%s\n", v ? "on" : "off"); std::fclose(f); }
}
struct Init {
    Init() {
        if (const char *k = std::getenv("SKYO_LANDING_KEY")) key_vk = std::atoi(k);
        ini = memcard_dir();
        if (!ini.empty()) ini += "skyo_landing_guide.ini";
        const char *v = std::getenv("SKYO_LANDING_GUIDE");
        const char *why = "";
        if (v && *v) {
            if (!std::strcmp(v, "1") || !std::strcmp(v, "any") || !std::strcmp(v, "anyplane") || !std::strcmp(v, "on")) kind = Mode::AnyPlane, on = 1, why = " (environment)";
            else if (!std::strcmp(v, "trial")) kind = Mode::Trial, on = 1, why = " (environment)";
            else if (!std::strcmp(v, "0") || !std::strcmp(v, "off")) locked_off = true, on = 0, why = " (environment: nothing at all, no key)";
            else { std::fprintf(stderr, "[skyo-landing] SKYO_LANDING_GUIDE=\"%s\" not understood (use any, trial or 0): OFF\n", v); locked_off = true; }
        } else if (read_saved()) on = 1, why = " (remembered from the last run)";
        skyo::opt::start_line("[skyo-landing] SKYO_LANDING_GUIDE %s%s%s; key %s; settings file %s\n", on ? (kind == Mode::Trial ? "ON, mode trial (stage 4 and 7, aircraft index 0 to 2)" : "ON, any runway (all stages, game modes and aircraft)") : "OFF", why,
                     on ? "" : (locked_off ? "" : " (the key turns it on in flight)"), locked_off || !key_vk ? "none" : (key_vk == 0x7B ? "F12" : "custom"), ini.empty() ? "none (no --memcard on the command line)" : ini.c_str());
    }
};
inline Init &init() { static Init i; return i; }
// B69 (PC OPTIONS menu): set the guide from the menu: off | trial | any (the menu's choice replaces the environment's lock too)
inline void menu_set(const char *v) {
    init();
    if (!std::strcmp(v, "off") || !std::strcmp(v, "0")) { on = 0; return; }
    kind = !std::strcmp(v, "trial") ? Mode::Trial : Mode::AnyPlane;
    locked_off = false;
    on = 1;
}
}  // namespace cfg

inline Mode mode() {
    cfg::init();
    return cfg::on.load(std::memory_order_relaxed) ? cfg::kind : Mode::Off;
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
namespace test { inline void tick(std::uint8_t *ram, std::uint64_t frame); }   // vr_landing_test.h: TEST ONLY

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
// the any-runway guide (mode any): which runway and end the guide is for, the pending choice, the arming of every runway, a short history of the aircraft's position
struct Arm { std::uint32_t id; bool armed; };
struct Any {
    bool active = false;
    std::uint32_t id = 0;
    int axis = 0, eps = 1, kind = 0;      // kind 0 = our path, 1 = the trial's own path
    std::int64_t centre[3] = {};          // the runway's centre as last read (the plates follow it if it moves)
    Path path;
    int nplates = kPlates;                // plates of this guide: 25, or fewer when only the first part of the path clears the terrain (B54 fix round)
    int revealed = 0;                     // plates made so far (one per game frame, like the trial)
    int invalid_ticks = 0, grounded_ticks = 0;
    std::uint32_t pend_id = 0; int pend_axis = 0, pend_eps = 0, pend_ticks = 0;
    std::vector<Arm> arm;
    double hist[32][3] = {};              // the aircraft's last 32 positions (m)
    std::uint32_t nhist = 0;
    std::uint64_t created = 0;
    double moved = 0;                     // metres the runway moved since the last log line
    int move_logs = 0;
};
inline Any A;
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

// the centre of runway record <id>: the four corners' mean (x, z), the record's height; the runway list is a ring of nodes (+0 next, +8 record), a record starts with its id
// TEST ONLY (SKYO_LANDING_TEST_GOAL_NEAR=<game frame>): at that frame a goal is made up 700 m behind the aircraft on the guide's line (and 90 m below it), so a recorded flight of any mission can show the plates round the aircraft without a teleport (the game ends a flight that leaves its area)
inline bool g_test_goal_set = false;
inline std::int64_t g_test_goal[3] = {0, 0, 0};
inline bool runway_centre(const std::uint8_t *ram, std::uint32_t id, std::int64_t *out) {
    if (g_test_goal_set) { std::memcpy(out, g_test_goal, sizeof g_test_goal); return true; }
    const std::uint32_t rec = main_record(ram, id);   // the same piece as read_runways (a ship is several records with one id)
    if (!rec) return false;
    out[0] = (ld64(ram, rec + 0x08) + ld64(ram, rec + 0x18) + ld64(ram, rec + 0x28) + ld64(ram, rec + 0x38)) >> 2;
    out[1] = ld64(ram, rec + 0x48);
    out[2] = (ld64(ram, rec + 0x10) + ld64(ram, rec + 0x20) + ld64(ram, rec + 0x30) + ld64(ram, rec + 0x40)) >> 2;
    return true;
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
    A.active = false, A.revealed = 0, A.invalid_ticks = 0, A.grounded_ticks = 0;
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
        if (A.active) std::memcpy(p.goal, A.centre, sizeof p.goal);   // any-runway guide: the removal distance is from the runway the guide is for (and follows it)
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
// ---- the toggle key and its saved state
inline void toggle(const char *how, std::uint64_t frame) {
    const int v = cfg::on.load() ? 0 : 1;
    cfg::on.store(v);
    cfg::write_saved(v != 0);
    std::fprintf(stderr, "[skyo-landing] %s: landing guide %s at game frame %llu (%s; remembered in %s)\n", how, v ? (cfg::kind == Mode::Trial ? "ON (trial rules)" : "ON (any runway)") : "OFF", static_cast<unsigned long long>(frame),
                 v ? "plates appear on the next approach" : "plates removed", cfg::ini.empty() ? "no file: no --memcard on the command line" : cfg::ini.c_str());
}
inline void poll_key(std::uint64_t frame) {
    if (cfg::locked_off || !cfg::key_vk) return;
#if !defined(SKYO_LANDING_OFFLINE)
    static bool last = false;
    const bool k = (GetAsyncKeyState(cfg::key_vk) & 0x8000) != 0;
    if (k && !last) toggle("the key", frame);
    last = k;
#else
    (void)frame;
#endif
}

// ---- SKYO_OPEN_WORLD (docs\OPEN_WORLD.md): Free Flight never turns the aircraft round inside the 160 x 280 km map.
// O: the game keeps one byte per 1 km cell at 0x28BDD0 (160 columns, 280 rows, row z * 160 + x); a negative byte = forbidden (the player update 0x15E940 tests 8 points round the aircraft with the lookup 0x1F0E78 and calls the autopilot 0x15ED58
// at the first negative one; the lookup answers -1 for a cell outside 160 x 280, so the map's outer edge keeps turning the aircraft back). The game fills the grid when a Free Flight area is set up (0x146930: all -1, then every opened area's rectangle).
// This only sets every negative byte to 0 (the value 0 or more is stored in 0x284014 and has no other reader, docs\OPEN_WORLD.md section 2), every game frame, in Free Flight (game mode word 4) only. It writes nothing else: not the card, not the area flags.
namespace openworld {
constexpr std::uint32_t kGrid = 0x28BDD0, kW = 160, kH = 280, kArea18 = 0x383FBC + 18;
inline bool enabled() {
    { const int lv = skyo::opt::live(skyo::opt::L_OPENWORLD); if (lv >= 0) return lv != 0; }   // B69: the PC OPTIONS menu
    static const bool v = [] {
        const char *e = std::getenv("SKYO_OPEN_WORLD");
        const bool r = e && *e && std::strcmp(e, "0") && std::strcmp(e, "off");
        std::fprintf(stderr, "[skyo-openworld] SKYO_OPEN_WORLD %s%s\n", r ? "ON: in Free Flight (game mode 4 only) every forbidden 1 km grid cell is opened (set to 0) each game frame; the map's outer edge (outside x 0-160 km, z 0-280 km) is the game's own and still turns the aircraft back" : "OFF", r ? "" : " (the game as it is)");
        return r;
    }();
    return v;
}
inline void tick(std::uint8_t *ram, std::uint64_t frame) {
    if (!enabled()) return;
    const std::uint32_t gmode = ld32(ram, kGameMode);
    static bool inff = false;
    static std::uint32_t events = 0;
    static std::uint64_t total = 0;
    if (gmode != 4) { if (inff) inff = false, std::fprintf(stderr, "[skyo-openworld] left Free Flight (game mode %u) at game frame %llu: nothing is changed any more\n", gmode, static_cast<unsigned long long>(frame)); return; }
    if (!inff) {
        inff = true;
        std::fprintf(stderr, "[skyo-openworld] Free Flight at game frame %llu, stage word %u%s\n", static_cast<unsigned long long>(frame), ld32(ram, kStage), ram[kArea18] ? " (WARNING: the area 18 flag at 0x383FBC+18 is set: the game's area search can stick on it, docs\\OPEN_WORLD.md; not touched)" : "");
    }
    std::int8_t *g = reinterpret_cast<std::int8_t *>(ram + kGrid);
    std::uint32_t n = 0;
    for (std::uint32_t i = 0; i < kW * kH; ++i) if (g[i] < 0) g[i] = 0, ++n;
    if (n) {
        total += n;
        if (events < 12) { ++events; std::fprintf(stderr, "[skyo-openworld] game frame %llu: %u forbidden cells of %u opened (the game filled the grid; %llu opened so far)%s\n", static_cast<unsigned long long>(frame), n, kW * kH, static_cast<unsigned long long>(total), events == 12 ? " (more of these lines are not printed)" : ""); }
    }
}
}  // namespace openworld

// ---- SKYO_FLIGHT_CEILING=<metres> (docs\ALTITUDE.md): the engine is faded out with height by one float, C = 3000.0 at 0x281E08 (read only at 0x1550C0, the flight model's room test 0x1550A8).
// In Free Flight (game mode word 4) C is set to the value, in every other mode it is the game's own 3000.0 again. Called at every vblank (skyo_vr_vblank), so a mission never gets the raised value:
// the mode changes away from 4 (menus, loading) many vblanks before a mission's first flight step, and the write is undone at the first vblank that sees another mode.
// The minimap palette builder 0x1D4230 is made safe above 2750 m by the pnach tools\pnr_patches\minimap_cave plus the runtime patch skyo_minimap_clamp.patch (SKYO_MINIMAP_CLAMP=0 switches the clamp off).
namespace ceiling {
constexpr std::uint32_t kC = 0x281E08;
inline float value() {
    { const int lv = skyo::opt::live(skyo::opt::L_CEILING); if (lv >= 0) return lv > 3000 ? static_cast<float>(std::min(lv, 60000)) : 0.0f; }   // B69: the PC OPTIONS menu
    static const float v = [] {
        const char *e = std::getenv("SKYO_FLIGHT_CEILING");
        float r = 0.0f;
        if (e && *e && std::strcmp(e, "0") && std::strcmp(e, "off")) { r = static_cast<float>(std::atof(e)); if (!(r > 3000.0f)) r = 0.0f; if (r > 60000.0f) r = 60000.0f; }
        if (r > 0.0f) std::fprintf(stderr, "[skyo-ceiling] SKYO_FLIGHT_CEILING %.0f m: in Free Flight (game mode 4) the engine fade-out height 0x281E08 is %.0f instead of the game's 3000; every other mode keeps 3000\n", r, r);
        else std::fprintf(stderr, "[skyo-ceiling] SKYO_FLIGHT_CEILING off (the game's own 3000 m)\n");
        return r;
    }();
    return v;
}
inline float rdc(const std::uint8_t *ram) { float x; std::memcpy(&x, ram + kC, 4); return x; }
inline void tick(std::uint8_t *ram, std::uint64_t frame) {
    const float v = value();
    static bool raised = false;
    if (v <= 0.0f) {   // B69: switched off from the menu while raised: the game's own 3000 again
        if (raised) { const float own = 3000.0f; std::memcpy(ram + kC, &own, 4); raised = false; std::fprintf(stderr, "[skyo-ceiling] vblank %llu: ceiling switched off: 0x281E08 -> 3000 (the game's own)\n", static_cast<unsigned long long>(frame)); }
        return;
    }
    static std::uint32_t last_mode = 0xFFFFFFFFu, flips = 0;
    const std::uint32_t gmode = ld32(ram, kGameMode);
    if (gmode != last_mode) {
        if (flips < 40) { ++flips; std::fprintf(stderr, "[skyo-ceiling] vblank %llu: game mode %u -> %u (0x281E08 now %.0f)\n", static_cast<unsigned long long>(frame), last_mode, gmode, rdc(ram)); }
        last_mode = gmode;
    }
    const float cur = rdc(ram);
    if (gmode == 4) {
        if (cur != v) {
            if (!raised) std::fprintf(stderr, "[skyo-ceiling] vblank %llu: Free Flight: 0x281E08 %.0f -> %.0f\n", static_cast<unsigned long long>(frame), cur, v);
            std::memcpy(ram + kC, &v, 4);
        }
        raised = true;
    } else {
        if (cur != 3000.0f && (raised || cur == v)) {   // only what we raised is put back
            const float own = 3000.0f;
            std::memcpy(ram + kC, &own, 4);
            std::fprintf(stderr, "[skyo-ceiling] vblank %llu: game mode %u: 0x281E08 %.0f -> 3000 (the game's own)\n", static_cast<unsigned long long>(frame), gmode, cur);
        }
        raised = false;
    }
}
}  // namespace ceiling

// ---- SKYO_FLIGHT_DENSITY_HOLD=1 (B63, docs\ALTITUDE.md "Built B63"): above the game's air-density turning point (about 15.4 km) the game's quadratic for the density (0x154FF0:
// rho = ((P*h - Q)*h + R)*S with P 0x281DEC, Q 0x281DF0, R 0x281DF4, S 0x281DF8, h = float 0x3766D4 = P+0x734) rises again. In Free Flight (mode 4) only: above the turning point h* = Q / (2 P)
// the three words are set to P = 0, Q = 0, R = R - Q^2 / (4 P) (= the minimum, the same value at h*), so the density stays at its minimum; the game's own words are put back below h* - 100 m
// and in every other mode. The write is one vblank late at most; the function is flat at h* so the error is second order.
namespace density {
constexpr std::uint32_t kP = 0x281DEC, kQ = 0x281DF0, kR = 0x281DF4, kH = 0x3766D4;
inline bool on() {
    { const int lv = skyo::opt::live(skyo::opt::L_DENSITY); if (lv >= 0) return lv != 0; }   // B69: the PC OPTIONS menu (the ceiling item carries it)
    static const bool v = [] {
        const char *e = std::getenv("SKYO_FLIGHT_DENSITY_HOLD");
        const bool r = e && *e && std::strcmp(e, "0") && std::strcmp(e, "off");
        std::fprintf(stderr, "[skyo-density] SKYO_FLIGHT_DENSITY_HOLD %s%s\n", r ? "ON: in Free Flight the air density is held at its minimum above its turning point (about 15.4 km)" : "off (the game's own formula, which rises again above 15.4 km)", "");
        return r;
    }();
    return v;
}
inline void tick(std::uint8_t *ram, std::uint64_t frame) {
    static bool held = false;
    static float orig[3] = {};
    if (!on() && !held) return;   // B69: switched off from the menu while held: the words are put back below
    const std::uint32_t gmode = ld32(ram, 0x283F7C);
    float P, Q, R, h;
    std::memcpy(&P, ram + kP, 4), std::memcpy(&Q, ram + kQ, 4), std::memcpy(&R, ram + kR, 4), std::memcpy(&h, ram + kH, 4);
    if (!held) {
        if (gmode != 4 || !(P > 0.0f) || !std::isfinite(h)) return;
        const float hs = Q / (2.0f * P);
        if (!(hs > 1000.0f) || !(hs < 60000.0f) || !(h > hs)) return;
        orig[0] = P, orig[1] = Q, orig[2] = R;
        const float zero = 0.0f, rm = R - Q * Q / (4.0f * P);
        std::memcpy(ram + kP, &zero, 4), std::memcpy(ram + kQ, &zero, 4), std::memcpy(ram + kR, &rm, 4);
        held = true;
        std::fprintf(stderr, "[skyo-density] vblank %llu: height %.0f m is above the turning point %.0f m: density held at its minimum (R %.1f -> %.1f, P and Q 0)\n", static_cast<unsigned long long>(frame), static_cast<double>(h), static_cast<double>(hs), static_cast<double>(R), static_cast<double>(rm));
    } else {
        const float hs = orig[1] / (2.0f * orig[0]);
        if (on() && gmode == 4 && std::isfinite(h) && h > hs - 100.0f) return;
        std::memcpy(ram + kP, &orig[0], 4), std::memcpy(ram + kQ, &orig[1], 4), std::memcpy(ram + kR, &orig[2], 4);
        held = false;
        std::fprintf(stderr, "[skyo-density] vblank %llu: %s: the game's own density words put back\n", static_cast<unsigned long long>(frame), gmode != 4 ? "game mode is not Free Flight" : "below the turning point");
    }
}
}  // namespace density

inline float ldf(const std::uint8_t *r, std::uint32_t a) { float v; std::memcpy(&v, r + a, 4); return v; }
// ---- the data files and the path search live on ONE low-priority background thread (started with the program when the guide or its key is on):
// it reads heightmap.bin (143 MB) and cavemap.bin, then waits for jobs (the path of a new guide, the cave test of a record). The game thread never waits for it and takes no lock:
// it posts a job through an atomic state (0 free, 1 posted, 2 running, 3 done) and looks at the answer a later frame. No guide is offered until the files are loaded.
namespace loader {
struct PathJob { std::atomic<int> state{0}; Runway r; int axis = 0, eps = 1, stage = 0; Plane pl; bool trial = false; std::int64_t centre[3] = {}; PathChoice pc; double ms = 0; };
struct CaveJob { std::atomic<int> state{0}; Runway r; bool cave = false; double share = 0; };
struct L {
    Terrain t;
    CaveMap c;
    std::atomic<int> ready{0};
    std::atomic<bool> stop{false};
    std::thread th;
    PathJob job;
    CaveJob cjob;
    ~L() { stop = true; if (th.joinable()) th.join(); }   // closing while the files load: the reader checks `stop` every 4 MB
};
inline L &get() { static L l; return l; }
inline bool ready() { return get().ready.load(std::memory_order_acquire) != 0; }
inline void run(L *l) {
#if defined(_WIN32) && !defined(SKYO_LANDING_OFFLINE)
    SetThreadPriority(GetCurrentThread(), -2);   // THREAD_PRIORITY_LOWEST while reading
#endif
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::string> c;
    if (const char *e = std::getenv("SKYO_LANDING_HEIGHTMAP")) c.push_back(e);
    std::string dir;
    if (const char *e = std::getenv("SKYO_VR_FARLAND_FILE")) { std::string p = e; const std::size_t k = p.find_last_of("\\/"); if (k != std::string::npos) dir = p.substr(0, k + 1), c.push_back(dir + "heightmap.bin"); }
    c.push_back("build/farland/heightmap.bin"), c.push_back("../../build/farland/heightmap.bin"), c.push_back("heightmap.bin");
    std::string tp;
    for (const std::string &p : c) { if (l->stop) return; if (l->t.load(p.c_str(), &l->stop)) { tp = p; break; } }
    const auto t1 = std::chrono::steady_clock::now();
    std::vector<std::string> v;
    if (const char *e = std::getenv("SKYO_LANDING_CAVEMAP")) v.push_back(e);
    if (!dir.empty()) v.push_back(dir + "cavemap.bin");
    v.push_back("build/farland/cavemap.bin"), v.push_back("../../build/farland/cavemap.bin"), v.push_back("cavemap.bin");
    std::string cp;
    for (const std::string &p : v) { if (l->stop) return; if (l->c.load(p.c_str())) { cp = p; break; } }
    const auto t2 = std::chrono::steady_clock::now();
    if (l->stop) return;
    const double ms1 = std::chrono::duration<double, std::milli>(t1 - t0).count(), ms2 = std::chrono::duration<double, std::milli>(t2 - t1).count();
    if (l->t.ok()) std::fprintf(stderr, "[skyo-landing] terrain heights loaded on the background thread in %.0f ms: %s (%d x %d cells of %d m): the guide's path is checked against the terrain\n", ms1, tp.c_str(), l->t.w, l->t.hh, l->t.cell);
    else std::fprintf(stderr, "[skyo-landing] no terrain heights (build\\farland\\heightmap.bin; make it with tools\\farland\\build_heightmap.py): the guide's path is NOT checked against the terrain\n");
    if (l->c.ok()) std::fprintf(stderr, "[skyo-landing] cave layers loaded in %.0f ms: %s (%zu tiles of %d m cells): records under the land with a floor and a roof can get a cave path\n", ms2, cp.c_str(), l->c.tiles.size(), l->c.cell);
    else std::fprintf(stderr, "[skyo-landing] no cave layers (build\\farland\\cavemap.bin; tools\\farland\\build_cavemap.py): records under the land get no guide\n");
    l->ready.store(1, std::memory_order_release);
    std::fprintf(stderr, "[skyo-landing] the guide's data is ready (%.0f ms in all, background thread; guides are offered from now on)\n", ms1 + ms2);
#if defined(_WIN32) && !defined(SKYO_LANDING_OFFLINE)
    SetThreadPriority(GetCurrentThread(), -1);   // below normal while it only waits for and runs path jobs
#endif
    while (!l->stop) {
        if (l->job.state.load() == 1) {
            PathJob &j = l->job;
            j.state = 2;
            const auto a = std::chrono::steady_clock::now();
            if (j.trial) trial_path(j.r, j.stage, j.pc);
            else if (j.r.cave) choose_cave_path(j.r, j.axis, j.eps, l->c, j.pc);
            else choose_path(j.r, j.axis, j.eps, j.pl, l->t, j.pc);
            j.ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
            j.state = 3;
        } else if (l->cjob.state.load() == 1) {
            CaveJob &j = l->cjob;
            j.state = 2;
            j.share = l->c.ok() ? l->c.floor_share(j.r.corner, j.r.up()) : 0.0;
            j.cave = j.share >= 0.5;
            j.state = 3;
        } else std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
inline void start() {
    static bool started = false;
    if (started) return;
    started = true;
    L &l = get();
    l.th = std::thread(run, &l);
}
}  // namespace loader
inline const bool g_started = (cfg::init(), (!cfg::locked_off && cfg::kind == Mode::AnyPlane ? loader::start() : void()), true);   // at program start: the data files are read on a background thread when the guide (or its key) is on

inline Terrain &terrain() { return loader::get().t; }
inline CaveMap &cavemap() { return loader::get().c; }
// is a buried record a cave runway? (a floor at its height with a roof over it, over at least half of its area); decided once per record and place, on the loader thread (false until the answer is there)
inline bool is_cave(const Runway &r) {
    struct E { std::uint32_t id; long cx, cz; bool done, cave; };
    static std::vector<E> cache;
    const long cx = std::lround(r.c[0] / 20.0), cz = std::lround(r.c[2] / 20.0);
    loader::CaveJob &j = loader::get().cjob;
    if (j.state.load() == 3) {   // an answer: store it with its record
        for (E &e : cache) if (!e.done && e.id == j.r.id) {
            e.done = true, e.cave = j.cave;
            std::fprintf(stderr, "[skyo-landing] runway 0x%X lies under the land: floor at its height with a roof over it on %.0f%% of its area -> %s\n", j.r.id, j.share * 100.0, j.cave ? "a cave runway (path checked against the cave layers)" : "not a landable surface, no guide");
        }
        j.state = 0;
    }
    for (E &e : cache) if (e.id == r.id && std::labs(e.cx - cx) <= 2 && std::labs(e.cz - cz) <= 2) {
        if (!e.done && j.state.load() == 0) { j.r = r, j.state = 1; }   // the pending one is asked again when the slot is free
        return e.done && e.cave;
    }
    cache.push_back({r.id, cx, cz, false, false});
    if (j.state.load() == 0) { j.r = r, j.state = 1; }
    return false;
}

// the guide for any runway (mode any): once per game frame
inline void any_tick(std::uint8_t *ram, std::uint64_t frame) {
    if (!loader::ready()) return;   // the terrain and cave files are still loading on the background thread: no guide is offered yet, the game thread never waits
    State &s = S;
    Any &a = A;
    const std::uint32_t stage = ld32(ram, kStage), plane = ld32(ram, kPlane), gmode = ld32(ram, kGameMode), goal_id = ld32(ram, kGoalId);
    const bool crash = ld32(ram, kPlaneBlock + 0x730) != 0;
    // a new flight: the first tick, a gap of 3 s without flight (menus, briefing), the aircraft jumping 300 m, or the crashed flag going down (a stage change in Free Flight is NOT one: the plates stay)
    bool fresh = !s.seen;
    if (s.seen && frame > s.last_tick_frame + 180) fresh = true;
    if (s.seen && s.crash_prev && !crash) fresh = true;
    Plane pl;
    for (int k = 0; k < 3; ++k) pl.p[k] = ld64(ram, kPlaneBlock + 0x550 + 8 * k) / 32768.0;
    if (s.seen) {
        double j = 0;
        for (int k = 0; k < 3; ++k) { const double d = pl.p[k] - s.last_pos[k] / 32768.0; j += d * d; }
        if (j > 300.0 * 300.0) fresh = true;
    }
    s.seen = true, s.last_tick_frame = frame, s.crash_prev = crash;
    for (int k = 0; k < 3; ++k) s.last_pos[k] = ld64(ram, kPlaneBlock + 0x550 + 8 * k);
    ++s.ticks;
    pl.hag = ldf(ram, kPlaneBlock + 0x5c4);
    if (!(pl.hag > -1000.0 && pl.hag < 1.0e6)) pl.hag = 100.0;
    if (fresh) { clear_plates("new flight"); a = Any(); }
    a.hist[a.nhist % 32][0] = pl.p[0], a.hist[a.nhist % 32][1] = pl.p[1], a.hist[a.nhist % 32][2] = pl.p[2];
    ++a.nhist;
    if (a.nhist > 16) {
        const double *o = a.hist[(a.nhist - 17) % 32];
        pl.v[0] = (pl.p[0] - o[0]) / 16.0, pl.v[1] = (pl.p[2] - o[2]) / 16.0;
        pl.moving = std::hypot(pl.v[0], pl.v[1]) > 0.25;
    }
    static std::vector<Runway> rw;
    Terrain &t = terrain();
    if (!read_runways(ram, rw)) return;
    for (Runway &r : rw) { r.buried = is_buried(r, t); if (r.buried) r.cave = is_cave(r); }
    const bool airborne = pl.hag > 8.0 && !crash, high = pl.hag > 20.0;
    auto armed_of = [&](const Runway &r, double d3) -> bool & {
        for (Arm &x : a.arm) if (x.id == r.id) return x.armed;
        a.arm.push_back({r.id, high || d3 > kRemove});   // a runway met for the first time: armed when the aircraft is up in the air or far away
        return a.arm.back().armed;
    };
    auto dist3 = [&](const Runway &r) { const double dx = pl.p[0] - r.c[0], dy = pl.p[1] - r.c[1], dz = pl.p[2] - r.c[2]; return std::sqrt(dx * dx + dy * dy + dz * dz); };
    if (fresh) {
        std::fprintf(stderr, "[skyo-landing] flight starts: stage %u, aircraft %u, game mode %u, %zu runway records, %.0f m above ground: guide on the approach to any runway%s\n", stage, plane, gmode, rw.size(), pl.hag, t.ok() ? "" : " (no terrain check)");
        for (const Runway &r : rw) armed_of(r, dist3(r));
        std::string ids;   // the list as the game has it now (it differs by stage: a mission can add records, the carrier is id 0)
        for (const Runway &r : rw) { char b[64]; std::snprintf(b, sizeof b, " %X@%X%s", r.id, r.rec, r.cave ? "(cave)" : r.buried ? "(buried)" : ""); ids += b; }
        std::fprintf(stderr, "[skyo-landing] runway list (id@record address):%s\n", ids.c_str());
    }
    a.grounded_ticks = (pl.hag < 4.5 && !crash) ? a.grounded_ticks + 1 : 0;
    for (const Runway &r : rw) {   // arming: a runway offers its guide after the aircraft has been away from it (2500 m, or 1500 m and up in the air); touching down near it, or a take-off from it, disarms it until then
        const double d3 = dist3(r);
        bool &ar = armed_of(r, d3);
        if (d3 > kRemove || (high && d3 > 1500.0)) ar = true;
        else if (a.grounded_ticks > 0 && d3 < 1500.0) ar = false;
    }
    const bool frozen = ld32(ram, kFrozen) != 0;
    // the active guide: follow its runway, make the plates, end it
    if (a.active) {
        const Runway *ar = nullptr;
        for (const Runway &r : rw) if (r.id == a.id) ar = &r;
        std::int64_t now[3];
        if (!ar || !runway_centre(ram, a.id, now)) {
            clear_plates("its runway is not in the game's list any more");
        } else {
            if (now[0] != a.centre[0] || now[1] != a.centre[1] || now[2] != a.centre[2]) {   // the record moved: the whole path moves with it
                for (Plate &p : s.pl) if (p.used) for (int k = 0; k < 3; ++k) p.pos[k] += now[k] - a.centre[k];
                for (int n = 0; n < kPlates; ++n) for (int k = 0; k < 3; ++k) a.path.pos[n][k] += now[k] - a.centre[k];
                double mv = 0;
                for (int k = 0; k < 3; ++k) { const double d = (now[k] - a.centre[k]) / 32768.0; mv += d * d; }
                a.moved += std::sqrt(mv);
                if (a.moved >= 5.0 && a.move_logs < 12) { ++a.move_logs, std::fprintf(stderr, "[skyo-landing] runway 0x%X moves (%.1f m since the last line): the plates follow it%s\n", a.id, a.moved, a.move_logs == 12 ? " (no more of these lines)" : ""); a.moved = 0; }
                std::memcpy(a.centre, now, sizeof now);
            }
            if (a.revealed < a.nplates) {   // one plate per game frame, like the trial's helper object
                const int n = a.revealed;
                Plate &p = s.pl[n];
                p = Plate();
                p.used = true;
                for (int k = 0; k < 3; ++k) p.pos[k] = a.path.pos[n][k];
                p.pitch = a.path.pitch[n], p.yaw = a.path.yaw[n];
                p.id = ((n + 1) * 255) / 30;
                ++s.made, ++s.live, ++a.revealed;
            }
            if (crash) clear_plates("the aircraft is down");
            else if (a.grounded_ticks >= 15 && a.revealed >= 1) {
                std::fprintf(stderr, "[skyo-landing] guide removed: the aircraft has landed (on the ground for 15 frames, %.0f m from runway 0x%X's centre)\n", dist3(*ar), a.id);
                for (Arm &x : a.arm) if (x.id == a.id) x.armed = false;
                clear_plates("landed");
            } else {
                double sc = 0;
                if (approach_ok(*ar, a.axis, a.eps, pl, 2.0, &sc)) a.invalid_ticks = 0; else ++a.invalid_ticks;
            }
        }
    }
    if (s.live > 0) plates_update(ram, frozen);
    if (!s.live && a.active && a.revealed >= a.nplates) a.active = false;
    // choosing: the best-aligned runway end the aircraft is approaching (only when there is no guide, or the guide has not fitted the aircraft's heading for 5 s and another end has been the best for 1 s; a new guide needs the same end to be the best for 20 frames)
    if (!a.active || a.invalid_ticks > 300) {
        Cand best;
        if (airborne) {
            for (int ri = 0; ri < static_cast<int>(rw.size()); ++ri) {
                const Runway &r = rw[ri];
                if (r.buried && !r.cave) continue;
                const double d3 = dist3(r);
                if (d3 > kTrigger || !armed_of(r, d3)) continue;
                for (int axis = 0; axis < r.naxes; ++axis) for (int eps = 1; eps >= -1; eps -= 2) {
                    if (r.oneway && eps < 0) continue;   // a ship is landed on over its stern only
                    if (a.active && r.id == a.id && axis == a.axis && eps == a.eps) continue;
                    double sc = 0;
                    if (approach_ok(r, axis, eps, pl, 1.0, &sc) && sc < best.score) best.ri = ri, best.axis = axis, best.eps = eps, best.score = sc, best.d3 = d3;
                }
            }
        }
        if (best.ri >= 0 && rw[best.ri].id == a.pend_id && best.axis == a.pend_axis && best.eps == a.pend_eps) ++a.pend_ticks;
        else if (best.ri >= 0) a.pend_id = rw[best.ri].id, a.pend_axis = best.axis, a.pend_eps = best.eps, a.pend_ticks = 1;
        else a.pend_ticks = 0;
        if (best.ri >= 0 && a.pend_ticks >= (a.active ? 60 : 20)) {
            const Runway &r = rw[best.ri];
            PathChoice pc;
            const double ox = best.eps * r.ax[best.axis][0], oz = best.eps * r.ax[best.axis][1];
            const double outyaw = std::atan2(ox, oz) * 57.29577951308232;
            const double want = stage == 4 ? 135.0 : 90.0;
            double dd = std::fmod(outyaw - want + 540.0, 360.0) - 180.0;
            const bool trial_curve = gmode == 0 && (stage == 4 || stage == 7) && r.id == goal_id && std::fabs(dd) < 15.0;   // the mission's own goal runway, approached over the trial's end: the trial's curve exactly
            // the path is searched on the loader thread (12 tries, then 52 more over the 25 m raster: a few ms): post the job, look at the answer in a later frame; an answer for another end than the best one now is dropped
            loader::PathJob &job = loader::get().job;
            bool have = false;
            if (job.state.load() == 3) {
                if (job.r.id == r.id && job.axis == best.axis && job.eps == best.eps) {
                    pc = job.pc, have = true;
                    std::int64_t nowc[3];
                    if (runway_centre(ram, r.id, nowc)) for (int n = 0; n < kPlates; ++n) for (int k = 0; k < 3; ++k) pc.path.pos[n][k] += nowc[k] - job.centre[k];   // the record moved while it was computed
                    static double worst_job = 0;
                    if (job.ms > worst_job) { worst_job = job.ms; std::fprintf(stderr, "[skyo-landing] path search for runway 0x%X took %.2f ms on the loader thread (worst so far %.2f ms; the game thread only posts and takes the result)\n", r.id, job.ms, worst_job); }
                }
                job.state = 0;
            } else if (job.state.load() == 0) {
                job.r = r, job.axis = best.axis, job.eps = best.eps, job.pl = pl, job.stage = static_cast<int>(stage), job.trial = trial_curve;
                if (!runway_centre(ram, r.id, job.centre)) std::memset(job.centre, 0, sizeof job.centre);
                job.state = 1;
            }
            if (have) {
            bool &ar = armed_of(r, best.d3);
            if (pc.blocked) {
                std::fprintf(stderr, "[skyo-landing] NO guide for runway 0x%X end %c%d (way out heading %.0f): no stretch of at least %d plates from the runway outward clears the %s (%d paths tried); not armed again until the aircraft has been away\n", r.id, best.axis ? 'n' : 'a', best.eps, outyaw < 0 ? outyaw + 360 : outyaw, kMinPlates, r.cave ? "cave's floor and roof" : "terrain", pc.tried);
                ar = false, a.pend_ticks = 0;
            } else {
                if (a.active) clear_plates("another runway end is better aligned with the aircraft's heading");
                a.active = true, a.id = r.id, a.axis = best.axis, a.eps = best.eps, a.kind = pc.trial ? 1 : 0, a.path = pc.path, a.revealed = 0, a.nplates = pc.n, a.invalid_ticks = 0, a.created = frame, a.pend_ticks = 0;
                runway_centre(ram, r.id, a.centre);
                s.made = 0, s.live = 0;
                std::fprintf(stderr, "[skyo-landing] guide starts: runway 0x%X end %c%d (way out heading %.0f), aircraft %.0f m (3-D) from its centre and %.0f m above it, %s: bend %s, climb %.1f degrees per plate, %s%s; first plate at (%.1f, %.1f, %.1f), last at (%.1f, %.1f, %.1f)\n", r.id, best.axis ? 'n' : 'a', best.eps, outyaw < 0 ? outyaw + 360 : outyaw,
                             best.d3, -(pl.p[1] - r.c[1]), pc.trial ? "the trial's own curve" : "our path", pc.trial ? "as the trial" : pc.bend > 0 ? "to the right of the way out" : pc.bend < 0 ? "to the left of the way out" : "none",
                             static_cast<double>(pc.dp), pc.trial ? "no terrain check for the trial's curve" : pc.terrain_checked ? (pc.shortened ? "SHORTENED, see the next line" : "terrain clear") : "terrain not checked",
                             pc.terrain_checked && !pc.trial ? "" : "", pc.path.pos[0][0] / 32768.0, pc.path.pos[0][1] / 32768.0, pc.path.pos[0][2] / 32768.0, pc.path.pos[pc.n - 1][0] / 32768.0, pc.path.pos[pc.n - 1][1] / 32768.0, pc.path.pos[pc.n - 1][2] / 32768.0);
                if (pc.terrain_checked && !pc.trial) std::fprintf(stderr, "[skyo-landing]   path check: %d of 25 plates (%s), %d paths tried; no plate is inside the %s%s\n", pc.n, pc.shortened ? "SHORTENED: the terrain or the cave roof is in the way beyond that" : "the whole path clears", pc.tried, r.cave ? "cave's floor or roof" : "terrain", pc.shortened ? " (the last plate is at the log's last position)" : "");
            }
            }
        }
    }
    if (s.live > 0) {
        const std::uint32_t freec = ld32(ram, kFxFree);
        if (freec < s.min_free) s.min_free = freec;
        if (++s.log_fx % 600 == 1) std::fprintf(stderr, "[skyo-landing] guide up: runway 0x%X, %d plates, retail effect pool free slots %u of 512 (lowest seen %u): the guide uses none\n", a.id, s.live, freec, s.min_free);
    }
    publish();
}

// the trial's rules (SKYO_LANDING_GUIDE=trial): as the first version
inline void trial_tick(std::uint8_t *ram, std::uint64_t frame) {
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
    const bool eligible = gmode == 0 && (stage == 4 || stage == 7) && plane <= 2;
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
                         "trial rules");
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
}  // namespace detail

// once per game frame, from the flight loop's camera build (skyo_vr_eye_hook phase 0)
inline void tick(std::uint8_t *ram, std::uint64_t frame) {
    if (!ram) return;
    using namespace detail;
    cfg::init();
    poll_key(frame);
    openworld::tick(ram, frame);
    test::tick(ram, frame);   // TEST ONLY: nothing unless SKYO_LANDING_TEST_SCRIPT is set
    static Mode was = Mode::Off;
    const Mode m = mode();
    if (m != was) {   // switched with the key: the plates go at once, a new start when it comes on
        if (m == Mode::Off) clear_plates("the guide was switched off");
        S = State(), A = Any();
        publish();
        was = m;
    }
    if (m == Mode::Off) {   // TEST ONLY: the same teleport with the guide off, for the picture without the guide; nothing at all unless SKYO_LANDING_TEST_TELEPORT is set
        if (std::getenv("SKYO_LANDING_TEST_TELEPORT")) test_teleport(ram, stage_of(ram));
        return;
    }
    if (m == Mode::Trial) { trial_tick(ram, frame); return; }
    const auto t0 = std::chrono::steady_clock::now();
    any_tick(ram, frame);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();   // the game thread's whole time in the guide this frame
    static double worst = 0;
    static int logs = 0;
    if (ms > worst && ms > 0.05) { worst = ms; if (logs < 12) { ++logs; std::fprintf(stderr, "[skyo-landing] game-thread time of the guide this frame: %.3f ms (worst so far %.3f ms)\n", ms, worst); } }
}

inline bool snapshot(Snapshot &out) {
    std::lock_guard<std::mutex> l(g_m);
    out = g_snap;
    return out.n > 0;
}

}  // namespace landing
}  // namespace skyo

#include "vr_landing_test.h"   // TEST ONLY: a script for the hidden test runs (nothing unless SKYO_LANDING_TEST_SCRIPT is set)

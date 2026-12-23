// B65 (docs\SPORTS_MODEL.md "Built (B65)"): the Sports Model, a third UFO for Free Flight. Own code; nothing here is taken from the game's code or data
// beyond the addresses of the words it reads and writes (SLUS_201.34 1.10, found in I64).
//
// What it is: a host flag "Sports Model on" while the game's own choice stays the silver UFO (index 9). While the flag is on, in Free Flight (game mode word 4) only, our code
// once per game step (a) holds the aircraft's mass at 1e30 and weight at 0 (every force vanishes: no gravity, lift, drag, wind, thrust), (b) zeroes the game's stick gains so the
// game adds nothing to the angles, (c) writes the aircraft's attitude and its world velocity from a small model of our own. The game then moves the plane itself, so its collision,
// crash, landing contact, HUD speed, engine sound input (rpm), camera and land streaming all keep working.
// Controls: throttle (the game's own throttle word, Square / Cross or a HOTAS lever) = wanted speed along the nose, 0 = hover; left stick = turn and pitch; R2 = straight up, L2 = straight down.
//
// Switches (environment; the launchers of the *sports builds set SKYO_SPORTS_MODEL=1):
//   SKYO_SPORTS_MODEL=0|1    0 / unset = nothing at all (exactly the build without this feature)
//   SKYO_SPORTS_LIST=0|1     (default 1) the virtual list entry after the last UFO on the Select Aircraft screen; 0 = the flag cannot be set (except by SKYO_SPORTS_FORCE=1)
//   SKYO_SPORTS_FORCE=1      TEST / fallback: the flag is on whenever the choice is the silver UFO (no list entry needed)
//   SKYO_SPORTS_UPDOWN=0|1   (default 1) R2 = up, L2 = down, taken from the game (R2 / L2 are the HUD buttons) while the Sports Model flies; 0 = no vertical control, the pad is left alone
//   SKYO_SPORTS_WATER=0|1    (default 1) over the sea keep at least 1 m above it (the game crashes a plane that touches the water)
//   SKYO_SPORTS_LIFTOFF=0|1  (default 1) on the ground with the throttle up it lifts off by itself (3 m/s up): the game does not let a plane that rests on the ground move sideways
//   SKYO_SPORTS_NAME=0|1     (default 1) the name "SPORTS MODEL" in the Select Aircraft screen's name box
//   SKYO_SPORTS_COMFORT=0|1  (default 0) gentler: acceleration 20 m/s2, turn 30 deg/s, bank 10 deg, vertical 25 m/s
//   SKYO_SPORTS_VMAX=<m/s>   (B66 default 800 = 2,880 km/h; 10..1000)
//   SKYO_SPORTS_ACCEL=<m/s2> (B66 default 120)    SKYO_SPORTS_VERT=<m/s> (B66 default 100)
//   SKYO_SPORTS_JUMP=<m>     (B66 default auto = 1.7 x one field at the top speed + 2; 0 = leave the VR smoothing's 8 m cut alone) the cut distance of the VR smoothing while this model flies
//   SKYO_SPORTS_SPEEDCAP=0|1 (B66 default 1) the game's flight model clamps the body-axis velocity at +-600 m/s (0x155910); the speed_cave pnach of the *sports builds asks us for that limit (system call 0xE3):
//                            1 = 1.3 x the top speed while the Sports Model flies (600.0 always otherwise), 0 = 600.0 always (the top speed is then 600 m/s)
//   SKYO_SPORTS_SHAPE=0|1    (B66 default 1; read in vr_ufo.h) 1 = our own smooth saucer, 0 = the B65 look (the silver hull, satin)
//   B67: SKYO_SPORTS_VMAX default 1600 (5,760 km/h; up to 5000), SKYO_SPORTS_ACCEL default 5400 m/s2 (0 to top speed in about 0.3 s)
//   SKYO_SPORTS_CAMFOLLOW=0|1|2 (B67 default 1 = vertical only; 2 = all axes, test) the game's lagging chase camera (mode 0) keeps its smoothed point (0x44FBB0) moving WITH the craft's own motion, so the craft stays near the centre when it
//                            climbs or dives; 0 = the game's lag as before
//   SKYO_SPORTS_CAMSPEED=0|1 (B72 default 1) the part of the game's chase-point speed term that is not along the nose is taken out again, so R2 / L2 (straight up / down) no longer swing the camera in front of the craft; 0 = the game's own term (CAMFOLLOW=0 also turns it off)
//   B74 (docs\SPORTS_MODEL.md "Chase camera at speed"): SKYO_SPORTS_CAMSPEED=2 (new default; 1 = B72, 0 = off) uses the game's own speed word P+0x614 (it lags our speed) against our speed along the nose;
//                            SKYO_SPORTS_CAMFOLLOW_VZ=0|1 (default 1) the vertical follow takes only the R2 / L2 part of the vertical speed; SKYO_SPORTS_CAMPULL=<k> (default 0.11, 0 = off) pulls the chase point toward the craft
//                            by k * speed / 60 per step; SKYO_SPORTS_R3SNAP=0|1 (default 1) R3 also puts the chase point back behind the craft; SKYO_SPORTS_NOSMOOTH=0|1 (default 1, flat only) no outside smoothing while it flies
//   SKYO_SPORTS_SWEEP=0|1    (B67 default 1) swept ground check: the game tests collision at the end point of a step only (27 m at 1600 m/s); our code asks the game's own terrain test at up to 8 points
//                            along the step and, when one is under the ground, shortens the step so that it ends there (the game then crashes it as it would have)
//   SKYO_SPORTS_WARP=0|1     (B67 default 1) warp drive: on the ground / at the sea floor (height above ground <= 3 m) hold L2 for 2 s = charge (the ring of light brightens), it stays charged while L2 is held and 3 s
//                            after; then a tap on R2 = straight up 15,240 m (50,000 ft) in 2 s (smoothstep); lifting more than 10 m before firing cancels the charge
//   B94 (docs\SPORTS_MODEL.md "B94"): SKYO_SPORTS_WARP_GLOW=<k> (default 2.0, 1.0 = B67) scales the extra glow level of the ring of light; SKYO_SPORTS_WARP2=0|1 (default 1) warp level 2: once CHARGED, L2 held 2 more s = MAX charge,
//                            R2 then rises to 90,000 ft (27,432 m above the sea) in 2 s; SKYO_SPORTS_UPDOWN3X=0|1 (default 1) R2 and L2 both held = 3 x the climb / descent rate, in the direction of the button held first
//   B95 (docs\SPORTS_MODEL.md "B95"): SKYO_SPORTS_WARP_SIZE=<k> (default 2.0, 1 = B94 size, max 6) the ring of light (radius and tube), its halos and the pool grow with the charge: 1 + (k-1) * h, h 0.4 at level 1 charged, 1.0 at MAX, 1.25 at the top of the MAX flare;
//                            the glow at MAX is also raised (x1.5, x1.83 at the flare) while SKYO_SPORTS_WARP_GLOW > 1 and WARP_SIZE > 1; SKYO_SPORTS_WARP2_STEPS=<n> (default 60 = 1 s; 120 = B94; 20..240) steps of the level-2 rise;
//                            SKYO_SPORTS_UPDOWN3X=<factor> (default 10; 3 = B94; 0 / off = off; 1 / on = the default) R2 + L2 factor, SKYO_SPORTS_UPDOWN_MULT=<factor> the same under a clearer name (wins when both are set)
//   SKYO_SPORTS_CHEAT=0|1    (B149 default 1; 0 = the code is ignored) Adventure mode, Select Aircraft, gold UFO highlighted: D-pad up up down down up up down down = the Sports Model for that one mission
//   SKYO_SPORTS_LOG=<n>      TEST: one log line every n game steps while it flies
#ifndef SKYO_VR_SPORTS_H
#define SKYO_VR_SPORTS_H

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "vr_cheat.h"    // B149: the Adventure cheat's flag
#include "vr_options.h"  // B149: the on-screen message (toast)
#include "vr_smooth.h"   // B66: the cut distance while the Sports Model flies

namespace skyo {
namespace sports {

constexpr std::uint32_t kPlane = 0x283F24, kMode = 0x283F7C, kStep = 0x283FA0, kAuto = 0x283F10, kSel = 0x282F60;
constexpr std::uint32_t kP = 0x375FA0;   // the aircraft's block
constexpr std::uint32_t kA = 0x457210;   // the aircraft's actor (+0x10 world velocity, +0x30 position)
constexpr std::uint32_t kMass = kP + 0x5EC, kWeight = kP + 0x73C, kGain = kP + 0x500, kCrash = kP + 0x730, kThrottle = kP + 0x620, kHag = kP + 0x5C4, kCamS = 0x44FBB0, kAng = kP + 0x4B0, kPosY = kP + 0x558;
constexpr std::uint32_t kVel = kA + 0x10, kNose = kA + 0xD0;
constexpr std::uint32_t kOwnSilver = 0x3840FC, kOwnGold = 0x3840FD;   // owned bytes (& 0x80): save base 0x382580 + 0x1B7C / 0x1B7D

inline bool env_flag(const char *n, bool def) {
    const char *e = std::getenv(n);
    if (!e || !*e) return def;
    return std::strcmp(e, "0") != 0 && std::strcmp(e, "off") != 0;
}
inline double env_num(const char *n, double def) {
    const char *e = std::getenv(n);
    return (e && *e) ? std::atof(e) : def;
}
inline bool enabled() {
    static const bool v = [] {
        const bool r = env_flag("SKYO_SPORTS_MODEL", false);
        if (r)
            std::fprintf(stderr, "[skyo-sports] SKYO_SPORTS_MODEL ON: list entry %s (SKYO_SPORTS_LIST), name %s (SKYO_SPORTS_NAME), R2 / L2 up / down %s (SKYO_SPORTS_UPDOWN), water floor %s (SKYO_SPORTS_WATER), comfort %s (SKYO_SPORTS_COMFORT), force %s (SKYO_SPORTS_FORCE)\n",
                         env_flag("SKYO_SPORTS_LIST", true) ? "on" : "off", env_flag("SKYO_SPORTS_NAME", true) ? "on" : "off", env_flag("SKYO_SPORTS_UPDOWN", true) ? "on" : "off", env_flag("SKYO_SPORTS_WATER", true) ? "on" : "off",
                         env_flag("SKYO_SPORTS_COMFORT", false) ? "on" : "off", env_flag("SKYO_SPORTS_FORCE", false) ? "on" : "off");
        if (r) std::fprintf(stderr, "[skyo-sports] SKYO_SPORTS_CHEAT=%d: the Adventure cheat (gold UFO highlighted: up up down down up up down down) is %s\n", env_flag("SKYO_SPORTS_CHEAT", true) ? 1 : 0, env_flag("SKYO_SPORTS_CHEAT", true) ? "read" : "ignored");
        else std::fprintf(stderr, "[skyo-sports] SKYO_SPORTS_MODEL off: nothing is read, written or drawn\n");
        return r;
    }();
    return v;
}

struct Cfg {
    bool list, name, updown, water, comfort, force_flag, liftoff, warp, sweep;
    bool warp2, updown3x;   // B94 (B95: updown3x = the factor is above 1)
    double warp_glow;       // B94: scale of the extra glow level (1 = B67)
    double warp_size, updown_mult;   // B95: size factor of the ring of light at MAX (1 = B94 size); the R2 + L2 factor (default 10; 3 = B94)
    bool softland;          // B96 SKYO_SPORTS_SOFTLAND: L2 driving the descent (any factor) near the ground or the sea: the descent speed is capped by the height so that the craft touches down at about 1 m/s; 0 = B95
    double softland_h, softland_k;   // B96 SKYO_SPORTS_SOFTLAND_H (height where the cap starts, m, default 40), _K (1/s: allowed speed = 1 + K * (height - 1 m), default 1.5)
    bool landslow;          // B95 SKYO_SPORTS_LANDSLOW: a descent ordered faster than 120 m/s over land (L2 with R2 at 3 x or 10 x) slows down on the way to the 1 m floor, to about 1 m/s at the end (the game crashes the craft on a 560 m/s or a 5 m/s last step); 0 = the B67 floor only
    int camlead;            // B95 SKYO_SPORTS_CAMLEAD: 0 = off, 1 = the camera hold uses the speed word one step ahead (the game's director reads it after its update; default), 2 = also the steady offset of the R2 / L2 speed term (test)
    int warp2_steps;        // B95: steps of the level-2 rise (default 60 = 1 s; 120 = B94)
    int camspeed;    // B72/B74: 0 = off, 1 = B72 (the speed term's non-nose part taken out, from our |v|), 2 = B74 (the game's own speed word P+0x614 against our speed along the nose; default)
    bool camfollow_vz, r3snap, nosmooth;   // B74: vertical follow only of the R2 / L2 part; R3 snaps the chase point; no outside smoothing in flat while it flies
    double campull;  // B74: the chase point is pulled toward the craft by k * speed along the nose / 60 per step
    int camfollow;   // B67: 0 = off, 1 = the vertical lag only (default), 2 = all three axes (test: puts the camera AHEAD of a fast craft, the game's speed term pushes it forward)
    double vmax, accel, vert, turn_dps, bank_deg, pitch_dps, jump_m;
    int log_every;
};
inline const Cfg &cfg() {
    static const Cfg c = [] {
        Cfg r{};
        r.list = env_flag("SKYO_SPORTS_LIST", true), r.name = env_flag("SKYO_SPORTS_NAME", true), r.updown = env_flag("SKYO_SPORTS_UPDOWN", true), r.water = env_flag("SKYO_SPORTS_WATER", true), r.liftoff = env_flag("SKYO_SPORTS_LIFTOFF", true);
        r.comfort = env_flag("SKYO_SPORTS_COMFORT", false), r.force_flag = env_flag("SKYO_SPORTS_FORCE", false);
        r.vmax = env_num("SKYO_SPORTS_VMAX", 1600.0);
        if (r.vmax > 5000.0) r.vmax = 5000.0;   // B66: was 470 (the VR smoothing's cut of 8 m per field); the cut distance is raised while this model flies (SKYO_SPORTS_JUMP)
        if (r.vmax < 10.0) r.vmax = 10.0;
        r.accel = env_num("SKYO_SPORTS_ACCEL", r.comfort ? 20.0 : 5400.0);
        r.vert = env_num("SKYO_SPORTS_VERT", r.comfort ? 25.0 : 100.0);
        r.jump_m = env_num("SKYO_SPORTS_JUMP", -1.0);
        if (r.jump_m < 0.0) r.jump_m = r.vmax / 60.0 * 1.7 + 2.0;
        r.turn_dps = r.comfort ? 30.0 : 60.0, r.bank_deg = r.comfort ? 10.0 : 30.0, r.pitch_dps = r.comfort ? 25.0 : 45.0;
        r.sweep = env_flag("SKYO_SPORTS_SWEEP", true);
        r.camfollow = static_cast<int>(env_num("SKYO_SPORTS_CAMFOLLOW", 1.0)), r.warp = env_flag("SKYO_SPORTS_WARP", true), r.camspeed = static_cast<int>(env_num("SKYO_SPORTS_CAMSPEED", 2.0)), r.camfollow_vz = env_flag("SKYO_SPORTS_CAMFOLLOW_VZ", true), r.campull = env_num("SKYO_SPORTS_CAMPULL", 0.11), r.r3snap = env_flag("SKYO_SPORTS_R3SNAP", true), r.nosmooth = env_flag("SKYO_SPORTS_NOSMOOTH", true);
        if (r.campull < 0.0) r.campull = 0.0;
        if (r.campull > 0.5) r.campull = 0.5;
        r.warp2 = env_flag("SKYO_SPORTS_WARP2", true), r.warp_glow = env_num("SKYO_SPORTS_WARP_GLOW", 2.0);
        {   // B95: SKYO_SPORTS_UPDOWN3X now takes the factor (default 10; 3 = B94; 0 / off = off; 1 = the old "on" = the default); SKYO_SPORTS_UPDOWN_MULT is the same under a clearer name (it wins when both are set)
            const char *e = std::getenv("SKYO_SPORTS_UPDOWN_MULT");
            if (!e || !*e) e = std::getenv("SKYO_SPORTS_UPDOWN3X");
            r.updown_mult = 10.0;
            if (e && *e) { r.updown_mult = std::strcmp(e, "off") == 0 ? 0.0 : std::atof(e); if (std::strcmp(e, "1") == 0 || std::strcmp(e, "on") == 0) r.updown_mult = 10.0; }
            if (!(r.updown_mult > 1.0)) r.updown_mult = 0.0;
            if (r.updown_mult > 30.0) r.updown_mult = 30.0;
            r.updown3x = r.updown_mult > 1.0;
        }
        r.warp_size = env_num("SKYO_SPORTS_WARP_SIZE", 2.0);
        if (!(r.warp_size >= 1.0)) r.warp_size = 1.0;
        if (r.warp_size > 6.0) r.warp_size = 6.0;
        r.camlead = static_cast<int>(env_num("SKYO_SPORTS_CAMLEAD", 2.0));
        r.landslow = env_flag("SKYO_SPORTS_LANDSLOW", true);
        r.softland = env_flag("SKYO_SPORTS_SOFTLAND", true);
        r.softland_h = std::max(5.0, std::min(500.0, env_num("SKYO_SPORTS_SOFTLAND_H", 40.0)));
        r.softland_k = std::max(0.3, std::min(10.0, env_num("SKYO_SPORTS_SOFTLAND_K", 1.5)));
        r.warp2_steps = static_cast<int>(env_num("SKYO_SPORTS_WARP2_STEPS", 60.0));
        if (r.warp2_steps < 20) r.warp2_steps = 20;
        if (r.warp2_steps > 240) r.warp2_steps = 240;
        if (!(r.warp_glow >= 0.0)) r.warp_glow = 0.0;
        if (r.warp_glow > 8.0) r.warp_glow = 8.0;
        r.log_every = static_cast<int>(env_num("SKYO_SPORTS_LOG", 0.0));
        return r;
    }();
    return c;
}

// ---- state shared between the pad filter, the vblank and the camera build (all on the emulated EE thread; atomics for the renderer side)
inline std::atomic<float> g_speed_cap{600.0f};   // B66: the answer to the flight model's clamp question (kernel.cpp system call 0xE3 -> skyo_vr_speed_cap)
inline std::atomic<float> g_warp_size{1.0f};   // B95: size factor of the ring of light (1 = as built)
inline std::atomic<float> g_warp_glow{0.0f};   // B67: extra level of the ring of light (0 = none, 2.5 = fully charged, up to 4 in the rise); read by the renderer
inline std::atomic<bool> g_flag{false};        // "Sports Model on" (the choice word stays 9)
inline std::atomic<bool> g_look{false};        // flag && Free Flight && aircraft 9: the renderer draws the Sports look
inline std::atomic<bool> g_r3_req{false};      // B74: R3 pressed (vr_bridge.cpp): the next step snaps the game's chase point behind the craft
inline std::atomic<bool> g_fly{false};         // the same, and the model is flying it (R2 / L2 are ours)
inline std::atomic<bool> g_sel_up{false};      // the Select Aircraft screen is up (its counter 0x282F60 moved lately)
inline std::atomic<std::uint64_t> g_pend_until{0};   // frame up to which a choice move we asked the game for may still be on its way
inline std::atomic<bool> g_name_off{false};    // Cross / Triangle pressed on the select screen: the name box goes back to the game's text at once
inline std::uint8_t *g_ram = nullptr;
// TEST: inputs set by the test script (vr_landing_test.h `sin`): used instead of the pad's while set
struct TestIn { std::atomic<bool> on{false}; std::atomic<float> lx{0}, ly{0}, up{0}, dn{0}; };
inline TestIn g_test;
struct PadIn { std::atomic<float> lx{0}, ly{0}, up{0}, dn{0}; };
inline PadIn g_pad;

inline std::uint32_t ld32(const std::uint8_t *r, std::uint32_t a) { std::uint32_t v; std::memcpy(&v, r + a, 4); return v; }
inline void st32(std::uint8_t *r, std::uint32_t a, std::uint32_t v) { std::memcpy(r + a, &v, 4); }
inline float ldf(const std::uint8_t *r, std::uint32_t a) { float v; std::memcpy(&v, r + a, 4); return v; }
inline void stf(std::uint8_t *r, std::uint32_t a, float v) { std::memcpy(r + a, &v, 4); }
inline std::int64_t ld64(const std::uint8_t *r, std::uint32_t a) { std::int64_t v; std::memcpy(&v, r + a, 8); return v; }

// ---- B149 SKYO_SPORTS_CHEAT: the Sports Model in Adventure (game mode word 0), one mission. The mode word is never written. All of it runs on the emulated EE thread (pad filter, vblank, camera build).
inline bool cheat_on_switch() { static const bool v = env_flag("SKYO_SPORTS_CHEAT", true); return v; }
inline bool cheat() { return cheat::g_sports.load(std::memory_order_relaxed); }
inline bool mode_ok(std::uint32_t mode) { return mode == 4 || (mode == 0 && cheat()); }   // where the Sports Model may be on
constexpr std::uint32_t kStage = 0x282EA4, kEndWord = 0x283FBC, kDemo = 0x283F80, kSavedChoice = 0x3825D8;
struct Cheat {
    bool flown = false, was_up = false;
    std::uint32_t stage = 0, last_end = 0;
    std::uint64_t restore_at = 0;   // give the gold UFO back as the choice at this field (0 = nothing to do)
    int seq = 0;                    // presses of the code so far
    std::uint64_t seq_frame = 0;
    int left_frames = 0;            // the Left the game gets after the last press (10 -> 9)
    bool eat_down = false;          // the last Down stays hidden until it is let go
    std::atomic<int> force{0};      // pad latches that must reach the game even when the host's pad did not change
};
inline Cheat CH;
inline unsigned take_force_apply() { int v = CH.force.load(); if (v <= 0) return 0u; CH.force.store(v - 1); return 1u; }   // bit 0 = port 1 (skyo_vr_pad_menu)
inline void cheat_end(const char *why, std::uint64_t frame, bool give_back) {
    if (!cheat::g_sports.exchange(false)) return;
    g_flag = false, g_pend_until = 0;
    CH.left_frames = 0;
    skyo::opt::toast_clear(skyo::opt::kToastCheat);
    CH.restore_at = give_back ? frame + 90 : 0;
    std::fprintf(stderr, "[skyo-sports] field %llu: CHEAT ended (%s)%s\n", static_cast<unsigned long long>(frame), why, give_back ? "; the gold UFO is made the choice again in 1.5 s" : "");
}

// ---- the model's state
struct Model {
    bool act = false;               // holding the aircraft
    bool inited = false;
    std::uint32_t last_step = 0;
    double yaw = 0, pitch = 0, roll = 0;   // degrees (heading: atan2(nose.x, nose.z); pitch up positive)
    double yaw_rate = 0, pitch_rate = 0;   // eased, deg/s
    double spd = 0, vz = 0;                // m/s along the nose, m/s straight up
    float orig_mass = 0, orig_weight = 0, orig_gain[3] = {};
    bool have_orig = false;
    std::uint64_t steps = 0, held_since = 0;
    double real_max = 0;   // B66 log: the fastest real speed seen
    int miss_max = 0;      // B66 log: most ring chunks missing at one step
    std::uint64_t miss_sum = 0;
    double dmax_nose = 0;   // largest angle between the nose the game reports and the one our angles predict (log)
    bool crash_logged = false;
    // B67 warp drive: 0 = idle, 1 = charging, 2 = charged, 3 = rising; B94: 4 = charging level 2, 5 = MAX charged
    int w_state = 0;
    int w_lvl = 1, w_first = 0;   // B94: the level of the rise now going (1 or 2); which of R2 (+1) / L2 (-1) was held first (0 = none)
    int w_N = 120;   // B95: steps of the rise now going (level 1: 120; level 2: SKYO_SPORTS_WARP2_STEPS)
    double w_charge2 = 0, w_H = 15240.0;   // B94: seconds of the level-2 charge; the height of the rise in metres
    double w_charge = 0, w_grace = 0, w_alt0 = 0, w_level = 0, w_start_alt = 0;
    std::uint32_t w_fire_step = 0;
    bool w_prev_up = false;
    std::int64_t w_rel0[3] = {0, 0, 0};   // the camera point minus the craft at the moment of firing (held during the rise)
    double w_peak = 0, w_alt_end = 0;
    double p6_prev = 0;   // B95: the game's speed word P+0x614 at the previous hook (its change per step is added: the game's camera director reads the word one step later than we do)
};
inline Model M;

inline double wrap_deg(double d) { while (d > 180.0) d -= 360.0; while (d < -180.0) d += 360.0; return d; }
inline double deg_of(std::int32_t w) { return static_cast<double>(static_cast<std::int16_t>(static_cast<std::uint16_t>(w & 0xFFFF))) * 360.0 / 65536.0; }
inline std::int32_t word_of(double deg) { return static_cast<std::int32_t>(std::lround(wrap_deg(deg) * 65536.0 / 360.0)); }
inline double dz(double v, double d) { const double a = std::fabs(v); return a <= d ? 0.0 : std::copysign((a - d) / (1.0 - d), v); }

inline void nose_of(double yaw_deg, double pitch_deg, double out[3]) {   // world axes of the game: x, y DOWN, z; heading 0 = +z
    const double r = 3.14159265358979 / 180.0, cy = std::cos(yaw_deg * r), sy = std::sin(yaw_deg * r), cp = std::cos(pitch_deg * r), sp = std::sin(pitch_deg * r);
    out[0] = sy * cp, out[1] = -sp, out[2] = cy * cp;
}

inline void release(std::uint8_t *ram, const char *why, std::uint64_t frame) {
    if (!M.act) return;
    if (M.have_orig) {
        stf(ram, kMass, M.orig_mass), stf(ram, kWeight, M.orig_weight);
        for (int i = 0; i < 3; ++i) stf(ram, kGain + 4u * static_cast<std::uint32_t>(i), M.orig_gain[i]);
    }
    std::fprintf(stderr, "[skyo-sports] vblank/step %llu: released (%s): mass %.4g, weight %.4g and the three stick gains put back after %llu steps held\n", static_cast<unsigned long long>(frame), why, static_cast<double>(M.orig_mass), static_cast<double>(M.orig_weight), static_cast<unsigned long long>(M.steps));
    M.act = false, M.inited = false, M.steps = 0;
    g_fly = false;
    skyovr::smooth::jump_extra() = 0.0;   // B66: the VR smoothing's cut distance back to its own
    skyovr::smooth::sports_no_outside() = false;   // B74
    g_speed_cap = 600.0f;                 // B66: the game's own clamp again
    M.w_state = 0, M.w_charge = 0, M.w_charge2 = 0, M.w_first = 0, M.w_level = 0, M.w_prev_up = false, g_warp_glow = 0.0f, g_warp_size = 1.0f;   // B67 (B94: level 2 and the 3x order too)
}

// B101 (SKYO_QUICKSAVE_FIX): a state that is written out holds the game's own mass, weight and gains, never our 1e30 / 0 / 0 (a new process loading it would never find the originals again: have_orig stays false).
// before_save puts them back for the serializing, after_save sets ours again so the game's next step runs as before.
inline bool g_qs_held = false;
inline void qs_before_save(std::uint8_t *ram) {
    g_qs_held = false;
    if (!ram || !M.act || !M.have_orig || !(ldf(ram, kMass) >= 1e20f)) return;
    stf(ram, kMass, M.orig_mass), stf(ram, kWeight, M.orig_weight);
    for (int i = 0; i < 3; ++i) stf(ram, kGain + 4u * static_cast<std::uint32_t>(i), M.orig_gain[i]);
    g_qs_held = true;
    std::fprintf(stderr, "[skyo-sports] quick save: the game's own mass %.4g, weight %.4g and stick gains are in the state (ours come back after the serializing)\n", static_cast<double>(M.orig_mass), static_cast<double>(M.orig_weight));
}
inline void qs_after_save(std::uint8_t *ram) {
    if (!g_qs_held || !ram) return;
    g_qs_held = false;
    stf(ram, kMass, 1e30f), stf(ram, kWeight, 0.0f);
    for (int i = 0; i < 3; ++i) stf(ram, kGain + 4u * static_cast<std::uint32_t>(i), 0.0f);
}
// A state was loaded: the model lets go WITHOUT writing (release() would write the old craft's mass into whatever the state holds: another plane, another mode). The next step takes hold again from the loaded memory
// if the flag, Free Flight and the Sports Model's aircraft are still there; that memory holds the game's own values (a state of this build), so the originals are read afresh.
// A state of an older exe (it was saved while the model held the craft: mass >= 1e20) is put right from the originals this process knows, if it knows them.
inline void qs_loaded(std::uint8_t *ram, std::uint64_t frame) {
    const bool was = M.act;
    if (ram && ldf(ram, kMass) >= 1e20f && M.have_orig) {
        stf(ram, kMass, M.orig_mass), stf(ram, kWeight, M.orig_weight);
        for (int i = 0; i < 3; ++i) stf(ram, kGain + 4u * static_cast<std::uint32_t>(i), M.orig_gain[i]);
        std::fprintf(stderr, "[skyo-sports] quick load: the state held the model's mass 1e30 (saved by an older exe): the originals of this process were put back\n");
    }
    M.act = false, M.inited = false, M.steps = 0, M.last_step = 0;
    g_qs_held = false;
    g_fly = false;
    skyovr::smooth::jump_extra() = 0.0;
    skyovr::smooth::sports_no_outside() = false;
    g_speed_cap = 600.0f;
    M.w_state = 0, M.w_charge = 0, M.w_charge2 = 0, M.w_first = 0, M.w_level = 0, M.w_prev_up = false, g_warp_glow = 0.0f, g_warp_size = 1.0f;
    std::fprintf(stderr, "[skyo-sports] vblank/step %llu: state loaded: the Sports Model's state dropped (it was %s); it takes hold again from the loaded memory when the flag, Free Flight and the silver UFO are there\n", static_cast<unsigned long long>(frame), was ? "holding the craft" : "not holding the craft");
}

// once per game step, from the flight loop's camera build (skyo_vr_eye_hook phase 0): the aircraft's step has just run; the next one has not.
typedef int (*TerrainFn)(void *ctx, int op, std::int64_t x, std::int64_t y, std::int64_t z, std::int64_t *out);   // the runtime's terrain query (op 0: is the point under the ground; y down, 1/32768 m)
inline void flight_step(std::uint8_t *ram, std::uint64_t frame, TerrainFn terrain = nullptr, void *tctx = nullptr) {
    if (!enabled() || !ram) return;
    const Cfg &c = cfg();
    const std::uint32_t mode = ld32(ram, kMode), plane = ld32(ram, kPlane), step = ld32(ram, kStep);
    const bool want = g_flag.load() && mode_ok(mode) && plane == 9;
    if (!want) { release(ram, !mode_ok(mode) ? "not Free Flight" : plane != 9 ? "another aircraft" : "Sports Model off", frame); return; }
    if (ld32(ram, kCrash) != 0) { if (M.act) release(ram, "crashed: the game's own crash takes over", frame); return; }
    if (ld32(ram, kAuto) != 0) { if (M.act) release(ram, "edge autopilot: the game flies", frame); return; }
    if (M.act && step < M.last_step) { std::fprintf(stderr, "[skyo-sports] step counter went back (%u -> %u): a new flight; starting again\n", M.last_step, step); M.act = false, M.inited = false; }
    if (step == M.last_step && M.act) return;   // paused or no new step
    const std::uint32_t n_steps = (M.act && M.last_step && step > M.last_step) ? std::min<std::uint32_t>(step - M.last_step, 4u) : 1u;
    const double dt = static_cast<double>(n_steps) / 60.0;
    M.last_step = step;
    // ---- take hold
    if (!M.act) {
        const float m = ldf(ram, kMass), w = ldf(ram, kWeight);
        if (m < 1e20f) { M.orig_mass = m, M.orig_weight = w; for (int i = 0; i < 3; ++i) M.orig_gain[i] = ldf(ram, kGain + 4u * static_cast<std::uint32_t>(i)); M.have_orig = true; }
        if (!M.have_orig) return;
        M.yaw = deg_of(static_cast<std::int32_t>(ld32(ram, kAng + 4))), M.pitch = deg_of(static_cast<std::int32_t>(ld32(ram, kAng))), M.roll = deg_of(static_cast<std::int32_t>(ld32(ram, kAng + 8)));
        float v[3];
        for (int i = 0; i < 3; ++i) v[i] = ldf(ram, kVel + 4u * static_cast<std::uint32_t>(i));
        double f[3];
        nose_of(M.yaw, M.pitch, f);
        M.spd = std::max(0.0, std::min(c.vmax, static_cast<double>(v[0]) * f[0] + v[1] * f[1] + v[2] * f[2])), M.vz = 0.0, M.yaw_rate = M.pitch_rate = 0.0;
        M.act = true, M.steps = 0, M.real_max = 0.0, M.miss_max = 0, M.miss_sum = 0;
        g_fly = true;
        if (cheat() && mode == 0) {
            CH.flown = true, CH.stage = ld32(ram, kStage);
            std::fprintf(stderr, "[skyo-sports] step %u (frame %llu): CHEAT takes hold in the mission (game mode 0, stage word 0x%X): look, speed, warp and controls as in Free Flight; High Flight, density hold and open world stay as the mission has them\n", step, static_cast<unsigned long long>(frame), CH.stage);
        }
        if (env_flag("SKYO_SPORTS_SPEEDCAP", true)) { g_speed_cap = static_cast<float>(std::max(600.0, c.vmax * 1.3)); std::fprintf(stderr, "[skyo-sports] body-velocity clamp answer (system call 0xE3 of the speed_cave) raised from 600.0 to %.0f m/s while the Sports Model flies\n", static_cast<double>(g_speed_cap.load())); }
        if (c.jump_m > 0.0) { skyovr::smooth::jump_extra() = c.jump_m; std::fprintf(stderr, "[skyo-sports] VR smoothing cut distance raised to %.1f m per field while the Sports Model flies (default 8; top speed %.0f m/s = %.1f m per field)\n", c.jump_m, c.vmax, c.vmax / 60.0); }
        std::fprintf(stderr, "[skyo-sports] step %u (frame %llu): silver UFO, Sports flag on: taking hold (orig mass %.4g weight %.4g gains %.4g %.4g %.4g; heading %.1f pitch %.1f roll %.1f, speed %.1f m/s)\n", step, static_cast<unsigned long long>(frame),
                     static_cast<double>(M.orig_mass), static_cast<double>(M.orig_weight), static_cast<double>(M.orig_gain[0]), static_cast<double>(M.orig_gain[1]), static_cast<double>(M.orig_gain[2]), M.yaw, M.pitch, M.roll, M.spd);
    }
    ++M.steps;
    // ---- hold: mass, weight, the game's stick gains
    stf(ram, kMass, 1e30f), stf(ram, kWeight, 0.0f);
    for (int i = 0; i < 3; ++i) stf(ram, kGain + 4u * static_cast<std::uint32_t>(i), 0.0f);
    // ---- check once in a while: the nose the game reports vs the one our angles gave last step (finds a wrong sign convention)
    {
        float nz[3];
        for (int i = 0; i < 3; ++i) nz[i] = ldf(ram, kNose + 4u * static_cast<std::uint32_t>(i));
        double f[3];
        nose_of(M.yaw, M.pitch, f);
        const double d = f[0] * nz[0] + f[1] * nz[1] + f[2] * nz[2];
        const double a = std::acos(std::max(-1.0, std::min(1.0, d))) * 180.0 / 3.14159265358979;
        if (M.steps > 2 && a > M.dmax_nose) M.dmax_nose = a;
        if (M.steps == 30) std::fprintf(stderr, "[skyo-sports] nose check: after 30 steps the game's nose differs from ours by at most %.2f degrees%s\n", M.dmax_nose, M.dmax_nose > 3.0 ? " (WARNING: angle convention)" : "");
    }
    // ---- inputs
    double lx, ly, up, dn;
    if (g_test.on.load()) lx = g_test.lx.load(), ly = g_test.ly.load(), up = g_test.up.load(), dn = g_test.dn.load();
    else lx = g_pad.lx.load(), ly = g_pad.ly.load(), up = g_pad.up.load(), dn = g_pad.dn.load();
    if (!c.updown) up = dn = 0.0;
    {   // B94 SKYO_SPORTS_UPDOWN3X: which of R2 / L2 was pressed first (kept while both are held)
        const bool u_on = up > 0.5, d_on = dn > 0.5;
        if (u_on && !d_on) M.w_first = 1; else if (d_on && !u_on) M.w_first = -1; else if (!u_on && !d_on) M.w_first = 0;
    }
    lx = dz(lx, 0.10), ly = dz(ly, 0.10);   // ly > 0: stick pulled back = nose up (the game's convention: forward = nose down)
    const double thr = std::max(0.0, std::min(100.0, static_cast<double>(ldf(ram, kThrottle))));
    const double alt = -static_cast<double>(ld64(ram, kPosY)) / 32768.0, hag = static_cast<double>(ldf(ram, kHag));
    // ---- B67 warp drive (SKYO_SPORTS_WARP): charge on the ground / sea floor, tap R2 to rise 15,240 m in 2 s
    bool warp_on = false;
    double warp_up = 0.0;   // m/s straight up while rising
    if (!c.warp) { M.w_state = 0, M.w_level = 0.0; }
    else {
        const bool near_g = hag <= 3.0 || ld32(ram, kP + 0x634) != 0;
        const bool up_edge = up > 0.5 && !M.w_prev_up;
        M.w_prev_up = up > 0.5;
        auto cancel = [&](const char *why) { std::fprintf(stderr, "[skyo-sports] WARP charge cancelled (%s) at step %u: alt %.1f m, charge %.2f s\n", why, step, alt, M.w_charge); M.w_state = 0, M.w_charge = 0.0, M.w_charge2 = 0.0; };
        if (M.w_state == 0 || M.w_state == 1) {
            if (dn > 0.5 && near_g && up < 0.5) {
                if (M.w_state == 0) { M.w_state = 1, M.w_alt0 = alt, M.w_charge = std::max(M.w_charge, 0.0); std::fprintf(stderr, "[skyo-sports] WARP charge START at step %u: alt %.1f m, height above ground %.2f m, L2 held\n", step, alt, hag); }
                M.w_charge += dt;
                if (M.w_charge >= 2.0) { M.w_charge = 2.0, M.w_state = 2, M.w_grace = 3.0; std::fprintf(stderr, "[skyo-sports] WARP CHARGED at step %u: alt %.1f m (stays charged while L2 is held and 3 s after; tap R2 to fire)\n", step, alt); }
            } else if (M.w_state == 1) {
                M.w_charge -= 2.0 * dt;   // not held (or left the ground): the ring eases back in a second
                if (M.w_charge <= 0.0) cancel(dn > 0.5 ? "left the ground" : "L2 let go before 2 s");
            }
            if (M.w_state == 1 && alt - M.w_alt0 > 10.0) cancel("lifted more than 10 m");
        }
        if (M.w_state == 2 || M.w_state == 4 || M.w_state == 5) {
            if (dn > 0.5) M.w_grace = 3.0; else M.w_grace -= dt;
            if (c.warp2) {   // B94 warp level 2: L2 held on after CHARGED = the charge starts again; 2 s later MAX. L2 let go in between: level 1 stays charged (and its 3 s window).
                if (M.w_state == 2 && dn > 0.5 && up < 0.5) { M.w_state = 4, M.w_charge2 = 0.0; std::fprintf(stderr, "[skyo-sports] WARP2 charge START at step %u: alt %.1f m (L2 still held after CHARGED; the ring builds up again, MAX in 2 s)\n", step, alt); }
                else if (M.w_state == 4) {
                    if (dn > 0.5) { M.w_charge2 += dt; if (M.w_charge2 >= 2.0) { M.w_charge2 = 2.0, M.w_state = 5; std::fprintf(stderr, "[skyo-sports] WARP2 CHARGED (MAX) at step %u: alt %.1f m (tap R2 to rise to 90,000 ft)\n", step, alt); } }
                    else { M.w_state = 2, M.w_charge2 = 0.0; std::fprintf(stderr, "[skyo-sports] WARP2 charge stopped at step %u: L2 let go, level 1 stays charged (3 s window)\n", step); }
                }
            }
            if (alt - M.w_alt0 > 10.0) cancel("lifted more than 10 m before firing");
            else if (M.w_grace <= 0.0) cancel("3 s after L2 let go");
            else if (up_edge) {
                const int lvl = M.w_state == 5 ? 2 : 1;
                for (std::uint32_t i = 0; i < 3; ++i) M.w_rel0[i] = ld64(ram, kCamS + 8u * i) - ld64(ram, kA + 0x30 + 8u * i);
                M.w_lvl = lvl, M.w_H = lvl == 2 ? std::max(1000.0, 27432.0 - alt) : 15240.0;   // level 2: to 90,000 ft ABSOLUTE (27,432 m above the sea); level 1: +15,240 m from where it stands
                M.w_N = lvl == 2 ? c.warp2_steps : 120;
                M.w_state = 3, M.w_charge2 = 0.0, M.w_fire_step = step, M.w_start_alt = alt, M.w_peak = M.w_H * 1.5 / (M.w_N / 60.0);
                if (env_flag("SKYO_SPORTS_SPEEDCAP", true)) g_speed_cap = static_cast<float>(std::max(static_cast<double>(g_speed_cap.load()), M.w_peak * 1.3));
                skyovr::smooth::jump_extra() = static_cast<float>(std::max(static_cast<double>(skyovr::smooth::jump_extra()), M.w_peak / 60.0 * 1.7 + 2.0));
                std::fprintf(stderr, "[skyo-sports] %s at step %u: alt %.1f m, rising %.0f m in %d steps = %.2f s (peak %.0f m/s, %.0f m per step); body-velocity clamp answer %.0f; VR smoothing cut %.0f m per field\n", lvl == 2 ? "WARP2 FIRE (MAX)" : "WARP FIRE", step, alt, M.w_H, M.w_N, M.w_N / 60.0, M.w_peak, M.w_peak / 60.0, static_cast<double>(g_speed_cap.load()), static_cast<double>(skyovr::smooth::jump_extra()));
            }
        }
        if (M.w_state == 3) {
            const auto S = [](double u) { u = std::max(0.0, std::min(1.0, u)); return u * u * (3.0 - 2.0 * u); };
            const std::int64_t j = static_cast<std::int64_t>(step) - static_cast<std::int64_t>(M.w_fire_step) + 1;   // the step about to run is number j of w_N (120; B95: level 2 = SKYO_SPORTS_WARP2_STEPS)
            const double NN = static_cast<double>(M.w_N);
            if (j > M.w_N) {
                M.w_state = 0, M.w_charge = 0.0, M.vz = 0.0, M.w_alt_end = alt;
                g_speed_cap = static_cast<float>(c.vmax * 1.3 > 600.0 ? c.vmax * 1.3 : 600.0);
                skyovr::smooth::jump_extra() = c.jump_m;
                std::fprintf(stderr, "[skyo-sports] WARP END%s at step %u: height reached %.1f m (%.1f m above the start %.1f m; HUD altitude word %.1f m = %.0f ft), hovering; ring eases back\n", M.w_lvl == 2 ? " (level 2)" : "", step, alt, alt - M.w_start_alt, M.w_start_alt, static_cast<double>(ldf(ram, 0x3766D4)), static_cast<double>(ldf(ram, 0x3766D4)) * 3.28084);
            } else {
                warp_on = true;
                warp_up = M.w_H * (S(static_cast<double>(j) / NN) - S(static_cast<double>(j - 1) / NN)) * 60.0;
            }
        }
        // the ring of light's level (B94: level 2 builds on from 2.5 to 4.0 and flares to 6; the whole level is scaled by SKYO_SPORTS_WARP_GLOW)
        if (M.w_state == 1) M.w_level = 2.5 * M.w_charge / 2.0;
        else if (M.w_state == 2) { if (M.w_level < 2.5) M.w_level += std::min(3.0 * dt, 2.5 - M.w_level); else M.w_level = std::max(2.5, M.w_level - 1.25 * dt); }
        else if (M.w_state == 4) M.w_level = 2.5 + 1.5 * M.w_charge2 / 2.0;
        else if (M.w_state == 5) M.w_level = 4.0;
        else if (M.w_state == 3) { const double u = std::max(0.0, std::min(1.0, static_cast<double>(static_cast<std::int64_t>(step) - static_cast<std::int64_t>(M.w_fire_step)) / static_cast<double>(M.w_N))); M.w_level = M.w_lvl == 2 ? 4.0 + 2.0 * std::sin(3.14159265358979 * u) : 2.5 + 1.5 * std::sin(3.14159265358979 * u); }
        else M.w_level = std::max(0.0, M.w_level - 1.25 * dt);
        {   // B95: SKYO_SPORTS_WARP_SIZE: the ring grows with the charge (h 0.4 at level 1 charged, 1.0 at MAX, +0.25 on the MAX flare; the level-1 flare adds 0.2): size = 1 + (k - 1) * h; SKYO_SPORTS_WARP_GLOW > 1 also gets 1.5 x at MAX, 1.83 x at the flare's top
            const double L = M.w_level;
            double h = L <= 2.5 ? 0.4 * L / 2.5 : L <= 4.0 ? 0.4 + 0.6 * (L - 2.5) / 1.5 : 1.0 + 0.25 * (L - 4.0) / 2.0;
            if (M.w_state == 3 && M.w_lvl == 1) h = 0.4 + 0.2 * std::max(0.0, (L - 2.5) / 1.5);
            g_warp_size = static_cast<float>(1.0 + (c.warp_size - 1.0) * h);
        }
        g_warp_glow = static_cast<float>(M.w_level * c.warp_glow * ((c.warp_glow > 1.0 && c.warp_size > 1.0 && !(M.w_state == 3 && M.w_lvl == 1)) ? 1.0 + 0.5 * std::max(0.0, (M.w_level - 2.5) / 1.5) : 1.0));
    }
    // ---- the model
    const double tau = 0.18, k = 1.0 - std::exp(-dt / tau);
    M.yaw_rate += (lx * c.turn_dps - M.yaw_rate) * k;
    M.pitch_rate += (ly * c.pitch_dps - M.pitch_rate) * k;
    M.yaw = wrap_deg(M.yaw + M.yaw_rate * dt);
    M.pitch = std::max(-85.0, std::min(85.0, M.pitch + M.pitch_rate * dt));
    const double roll_want = (M.yaw_rate / c.turn_dps) * c.bank_deg;
    M.roll += (roll_want - M.roll) * (1.0 - std::exp(-dt / 0.25));
    const double tspd = thr / 100.0 * c.vmax;
    M.spd += std::max(-c.accel * dt, std::min(c.accel * dt, tspd - M.spd));
    double tvz = warp_on ? 0.0 : (up - dn) * c.vert;
    if (!warp_on && c.updown3x && up > 0.5 && dn > 0.5 && M.w_first != 0 && !(c.warp && (M.w_state == 2 || M.w_state == 4 || M.w_state == 5))) {   // B94 SKYO_SPORTS_UPDOWN3X: both held = 3 x the rate of the button held first (not while the warp is charged: R2 fires it)
        tvz = c.updown_mult * c.vert * M.w_first;
        static bool said3 = false;
        if (!said3) { said3 = true; std::fprintf(stderr, "[skyo-sports] UPDOWN3X active at step %u: R2 and L2 both held, first %s: %.0f m/s %s (factor %.1f)\n", step, M.w_first > 0 ? "R2" : "L2", c.updown_mult * c.vert, M.w_first > 0 ? "up" : "down", c.updown_mult); }
    }
    M.vz += std::max(-c.accel * dt, std::min(c.accel * dt, tvz - M.vz));
    double f[3];
    nose_of(M.yaw, M.pitch, f);
    double vel[3] = {f[0] * M.spd, f[1] * M.spd - M.vz, f[2] * M.spd};   // y is down
    if (warp_on) vel[1] = -warp_up;   // B67: straight up; heading and horizontal speed as they were
    // ---- on the ground (land) with speed wanted: lift off at 3 m/s (the game keeps a plane that rests on the ground from moving sideways)
    bool lift = false;
    {
        const std::uint32_t gnd = ld32(ram, kP + 0x634);
        if (!warp_on && c.liftoff && M.spd > 0.5 && (gnd != 0 || ldf(ram, kHag) < 1.3f) && ((-static_cast<double>(ld64(ram, kPosY)) / 32768.0) - static_cast<double>(ldf(ram, kHag))) >= 0.5 && -vel[1] < 3.0) vel[1] = -3.0, lift = true;
    }
    // ---- over the sea: at least 1 m above it
    const bool sea = (alt - hag) < 0.5;   // the ground under it is at or below the sea
    bool floor_on = false;
    if (!warp_on && dn > 0.5 && !sea && c.updown && c.landslow && hag < 300.0 && tvz < -120.0) {   // B95 SKYO_SPORTS_LANDSLOW: a fast descent over land (R2 + L2, 300 or 1000 m/s) slows down so that the last step is slow: the speed allowed at x metres above the 1 m floor is the least of sqrt(2 * 2500 * x), 1 + 3 * x and what reaches the floor in one step (the game crashed the craft on a 560 m/s last step to 1 m, and again on a 5 m/s one: a touch-down at about 1 m/s is what it takes; B67 measured 3 m/s fine on the runway)
        const double x = std::max(0.0, hag - 1.0), allowed = std::min(std::min(std::sqrt(2.0 * 2500.0 * x), 1.0 + 3.0 * x), x * 60.0 / static_cast<double>(n_steps));
        if (allowed < vel[1]) {
            static bool said_slow = false;
            if (!said_slow) { said_slow = true; std::fprintf(stderr, "[skyo-sports] LANDSLOW active at step %u: descending %.0f m/s over land at %.1f m above the ground: slowed to %.0f m/s (SKYO_SPORTS_LANDSLOW=0 turns it off)\n", step, vel[1], hag, allowed); }
            vel[1] = allowed, floor_on = true;
            M.vz = f[1] * M.spd - allowed;   // the model's own climb state follows the slowed descent (letting go of L2 / R2 must not bring the old 1000 m/s back: that fell into the ground in the test)
        }
    }
    if (!warp_on && dn > 0.5 && c.updown && c.softland && vel[1] > 0.0) {   // B96 SKYO_SPORTS_SOFTLAND: L2 driving the descent (1 x or 10 x, hovering or moving) near the surface: the speed allowed at x metres above the 1 m floor is 1 + K * x (K 1.5: a 1 m/s touch-down; from 40 m it takes about 3 s); over land and over the sea
        const double h = sea ? alt : hag;
        if (h < c.softland_h) {
            const double x = std::max(0.0, h - 1.0), allowed = std::min(1.0 + c.softland_k * x, x * 60.0 / static_cast<double>(n_steps));
            if (allowed < vel[1]) {
                static bool said_soft = false;
                if (!said_soft) { said_soft = true; std::fprintf(stderr, "[skyo-sports] SOFTLAND active at step %u: descending %.1f m/s at %.1f m above the %s: slowed to %.1f m/s (SKYO_SPORTS_SOFTLAND=0 turns it off)\n", step, vel[1], h, sea ? "sea" : "ground", allowed); }
                vel[1] = allowed, floor_on = true;
                M.vz = f[1] * M.spd - allowed;   // the model's own climb state follows (letting go of L2 near the ground must not bring the old speed back)
            }
        }
    }
    if (!warp_on && dn > 0.5 && !sea && c.updown && hag < 60.0) {   // B67: L2 over land stops at 1 m above the ground (a 100 m/s touch-down would crash it)
        const double up_v = -vel[1];
        const double need = (1.0 - hag) * 60.0 / static_cast<double>(n_steps);
        if (up_v * dt + hag < 1.0) vel[1] = -std::max(up_v, std::min(need, 60.0)), floor_on = true;
    }
    if (!warp_on && c.water && sea) {
        const double up_v = -vel[1];   // m/s upward
        const double need = (1.0 - alt) * 60.0 / static_cast<double>(n_steps);   // the climb that brings it to 1 m in one step
        if (up_v * dt + alt < 1.0) { vel[1] = -std::max(up_v, std::min(need, 60.0)), floor_on = true; }
    }
    // ---- B67 SKYO_SPORTS_SWEEP: the game tests the ground at the end of a step only; a ridge thinner than the step could be skipped. Ask at points along the step; the first under the ground ends the step there.
    static std::uint64_t sweeps = 0, sweep_hits = 0, sweep_tunnel = 0;
    if (c.sweep && terrain && !warp_on) {
        const double sl = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]) / 60.0;   // metres per step
        if (sl > 8.0) {
            const int n = std::min(8, static_cast<int>(std::ceil(sl / 6.0)));
            std::int64_t pos[3];
            for (int i = 0; i < 3; ++i) pos[i] = ld64(ram, kA + 0x30 + 8u * static_cast<std::uint32_t>(i));
            if (++sweeps == 1) std::fprintf(stderr, "[skyo-sports] SWEEP active: first swept step at step %u, %.1f m long, %d samples (SKYO_SPORTS_SWEEP=0 turns it off)\n", step, sl, n);
            for (int k = 1; k <= n; ++k) {
                std::int64_t q[3], dummy = 0;
                for (int i = 0; i < 3; ++i) q[i] = pos[i] + static_cast<std::int64_t>(std::llround(vel[i] / 60.0 * 32768.0 * k / n));
                if (terrain(tctx, 0, q[0], q[1], q[2], &dummy)) {
                    if (k == n && sweep_hits == 0 && sweeps > 1) std::fprintf(stderr, "[skyo-sports] SWEEP: the end point of step %u is under the ground (the game's own end-point test sees it too)\n", step);
                    if (k < n) {
                        std::int64_t qe[3];
                        for (int i = 0; i < 3; ++i) qe[i] = pos[i] + static_cast<std::int64_t>(std::llround(vel[i] / 60.0 * 32768.0));
                        const bool end_under = terrain(tctx, 0, qe[0], qe[1], qe[2], &dummy) != 0;
                        ++sweep_hits;
                        if (!end_under) ++sweep_tunnel;
                        if (sweep_hits <= 20) std::fprintf(stderr, "[skyo-sports] SWEEP step %u: the ground is under sample %d of %d (%.0f m of %.0f m into the step) %s; the step is shortened to end there (hits %llu, of which the end point was above ground: %llu)\n", step, k, n, sl * k / n, sl, end_under ? "and the end point too" : "but the END POINT IS ABOVE GROUND (a tunnel)", static_cast<unsigned long long>(sweep_hits), static_cast<unsigned long long>(sweep_tunnel));
                    }
                    const double f = static_cast<double>(k) / n;
                    for (int i = 0; i < 3; ++i) vel[i] *= f;
                    break;
                }
            }
        }
    }
    // ---- write: angles (pitch, yaw, roll words), velocity (A+0x10..), the throttle is the player's
    st32(ram, kAng, static_cast<std::uint32_t>(word_of(M.pitch))), st32(ram, kAng + 4, static_cast<std::uint32_t>(word_of(M.yaw))), st32(ram, kAng + 8, static_cast<std::uint32_t>(word_of(M.roll)));
    double real = 0.0;   // B66: the speed the game really made last step (its world velocity word is recomputed from the position change at the end of every step)
    for (int i = 0; i < 3; ++i) { const double rv = static_cast<double>(ldf(ram, kVel + 4u * static_cast<std::uint32_t>(i))); real += rv * rv; }
    real = std::sqrt(real);
    if (M.steps > 2 && real > M.real_max) M.real_max = real;
    int miss = 0;   // B66 log: ring chunks the game wants but has not loaded (far land streaming at speed): wanted 0x57AC80, resident 0x585CC0, 9 words each (z << 8 | x, -1 = none)
    for (std::uint32_t i = 0; i < 9; ++i) { const std::int32_t wv = static_cast<std::int32_t>(ld32(ram, 0x57AC80u + 4u * i)), rv = static_cast<std::int32_t>(ld32(ram, 0x585CC0u + 4u * i)); if (wv >= 0 && wv != rv) ++miss; }
    if (miss > M.miss_max) M.miss_max = miss;
    M.miss_sum += static_cast<std::uint64_t>(miss);
    for (int i = 0; i < 3; ++i) stf(ram, kVel + 4u * static_cast<std::uint32_t>(i), static_cast<float>(vel[i]));
    // ---- B67 SKYO_SPORTS_CAMFOLLOW: the game's chase camera (mode 0, director 0x1E1DF8) moves a smoothed world point (0x44FBB0, three int64, 1/32768 m, y down) a small fraction of the way to its
    // wanted place each step, so it lags a craft that climbs or flies fast. The next step moves the craft by vel / 60: move the point by the same, so the lag it had stays what it was (the game's own
    // easing of turns and of the speed term still works). Modes 1 / 2 / 3 do not use the point.
    // B74 (docs\SPORTS_MODEL.md "Chase camera at speed"): the game's own speed word P+0x614 (|velocity| of the LAST step, written by the game after our hook; ~17 steps behind our speed on a throttle cut, ~11,430 during the warp rise) is what its
    // wanted camera place uses (local z = -12 + g * P+0x614, easing 1/f12 per step). CAMSPEED=2 takes out g * (P+0x614 - our real speed along the nose) / f12 along the nose each step, so the point never ends up AHEAD of the craft.
    const double cam_g = static_cast<double>(ldf(ram, 0x282CFC)), cam_f12 = static_cast<double>(ldf(ram, 0x2836D4));
    const bool cam_ok = cam_g > 0.0 && cam_g < 5.0 && cam_f12 >= 1.0 && cam_f12 < 1000.0;
    const double along_nose = std::max(0.0, vel[0] * f[0] + vel[1] * f[1] + vel[2] * f[2]);
    auto move_point = [&](double metres) {   // metres along the nose (positive = ahead)
        for (std::uint32_t i = 0; i < 3; ++i) {
            std::int64_t v = ld64(ram, kCamS + 8u * i);
            v += static_cast<std::int64_t>(std::llround(metres * f[i] * 32768.0));
            std::memcpy(ram + kCamS + 8u * i, &v, 8);
        }
    };
    const double p6_now = static_cast<double>(ldf(ram, kP + 0x614));
    double p6_lead = 0.0;   // B95 SKYO_SPORTS_CAMLEAD: the change of the word per step (B95 measurement: the eye's error in the rise is exactly g * that change / f12)
    if (c.camlead > 0 && M.steps > 2 && std::isfinite(p6_now) && p6_now >= 0.0 && p6_now < 1e6 && M.p6_prev >= 0.0) p6_lead = std::max(-0.5 * std::max(p6_now, 2000.0), std::min(0.5 * std::max(p6_now, 2000.0), (p6_now - M.p6_prev) / static_cast<double>(n_steps)));
    M.p6_prev = std::isfinite(p6_now) ? p6_now : 0.0;
    auto p614_correct = [&]() {
        const double p6 = p6_now + p6_lead;
        if (cam_ok && std::isfinite(p6) && p6 >= 0.0 && p6 < 1e6) move_point(-cam_g * (p6 - along_nose) / cam_f12 * (c.camlead >= 2 ? 1.0 + 1.0 / cam_f12 : 1.0));
    };
    static bool said_cam = false;
    if (!said_cam && c.camfollow > 0) {
        said_cam = true;
        std::fprintf(stderr, "[skyo-sports] chase camera at step %u: speed term g %.3f m per m/s, point easing 1/%.1f per step; CAMFOLLOW %d, CAMFOLLOW_VZ %d, CAMSPEED %d, CAMPULL %.3f, R3SNAP %d, NOSMOOTH %d (0 = off; CAMSPEED 1 = B72)\n", step, cam_g, cam_f12, c.camfollow, c.camfollow_vz ? 1 : 0, c.camspeed, c.campull, c.r3snap ? 1 : 0, c.nosmooth ? 1 : 0);
    }
    if (c.camfollow > 0 && warp_on) {   // the rise: 190 m per step, and the game's speed term would put the point kilometres off: hold the point where it was at the moment of firing, relative to the craft
        // B74 (CAMSPEED 2): the director (after this hook) moves the point 1/f12 of the way to its wanted place c + f * (g * P+0x614 - 12): +157 m at 11,430. So that it ends the step exactly where the hold wants it (the craft + the offset at
        // the moment of firing), the point is put where the easing brings it there: p = (want - w / f12) / (1 - 1/f12). (A smaller correction left the eye 4 m from the craft in the rise, 1 m at speed: out of the picture.)
        const double p6 = p6_now + p6_lead;
        const bool exact = c.camspeed >= 2 && cam_ok && std::isfinite(p6) && p6 >= 0.0 && p6 < 1e6;
        for (std::uint32_t i = 0; i < 3; ++i) {
            const std::int64_t cn = ld64(ram, kA + 0x30 + 8u * i) + static_cast<std::int64_t>(std::llround(vel[i] / 60.0 * 32768.0));
            std::int64_t v = cn + M.w_rel0[i];
            if (exact) {
                const double rel = std::remainder(static_cast<double>(M.w_rel0[i]) / 32768.0, 131072.0), lead = f[i] * (cam_g * p6 - 12.0) / cam_f12;   // metres (the word's own multiple of 131,072 m, left from a far teleport, stays as it is)
                v = cn + M.w_rel0[i] + static_cast<std::int64_t>(std::llround(((rel - lead) * cam_f12 / (cam_f12 - 1.0) - rel) * 32768.0));
            }
            std::memcpy(ram + kCamS + 8u * i, &v, 8);
        }
    } else if (c.camfollow > 0) {
        if (c.camspeed == 1) {   // B72 (kept, SKYO_SPORTS_CAMSPEED=1): the term of OUR |v|; only when it is bigger than the speed along the nose
            const double sp = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
            if (cam_ok && sp > along_nose) move_point(-cam_g * (sp - along_nose) / cam_f12);
        } else if (c.camspeed >= 2) p614_correct();
        if (c.campull > 0.0) move_point(c.campull * along_nose / 60.0);   // B74: at speed the point sits nearer the craft (steady lag 22 steps x speed / 60 shrinks by this share)
        for (std::uint32_t i = 0; i < 3; ++i) {
            if (c.camfollow == 1 && i != 1) continue;   // vertical only: at speed the game's own camera sits ahead of the craft by its speed term and behind by its lag; the two nearly cancel, so only the vertical lag is taken out
            std::int64_t v = ld64(ram, kCamS + 8u * i);
            // B74 CAMFOLLOW_VZ: only the R2 / L2 part of the vertical speed (-vz); the part from pitching the nose is followed by the point's own lag, as in level flight (following it put the eye 188 m ahead in a pull-up)
            const double dv = (i == 1 && c.camfollow_vz && c.camfollow == 1) ? vel[1] - f[1] * M.spd : vel[i];
            v += static_cast<std::int64_t>(std::llround(dv / 60.0 * 32768.0));
            std::memcpy(ram + kCamS + 8u * i, &v, 8);
        }
        if (c.r3snap && g_r3_req.exchange(false)) {   // B74 R3: the point back to where it settles behind the craft at this speed (no lag left to ease out)
            const double fs = cam_f12 >= 1.0 ? cam_f12 : 22.0, back = 12.0 - (cam_ok ? cam_g * along_nose : 0.0) + fs * (1.0 - c.campull) * along_nose / 60.0;
            for (std::uint32_t i = 0; i < 3; ++i) {
                const std::int64_t v = ld64(ram, kA + 0x30 + 8u * i) + static_cast<std::int64_t>(std::llround(vel[i] / 60.0 * 32768.0)) - static_cast<std::int64_t>(std::llround(back * f[i] * 32768.0));
                std::memcpy(ram + kCamS + 8u * i, &v, 8);
            }
            if (c.camspeed >= 2) p614_correct();
            std::fprintf(stderr, "[skyo-sports] R3: chase point snapped %.1f m behind the craft along the nose (step %u)\n", back, step);
        }
    }
    if (c.nosmooth && std::getenv("SKYO_FLAT") && std::strcmp(std::getenv("SKYO_FLAT"), "0") != 0) skyovr::smooth::sports_no_outside() = true;   // B74 flat only fallback (see vr_smooth.h)
    if (c.log_every > 0 && (M.steps % static_cast<std::uint64_t>(c.log_every)) == 0) {
        std::fprintf(stderr, "[skyo-sports] step %u: thr %.0f spd %.1f vz %.1f | heading %.1f pitch %.1f roll %.1f | alt %.2f hag %.2f %s%s | real last step %.1f (max %.1f) | ring chunks missing %d (max %d, mean %.2f) | rpm %.0f kmh %.0f crash %u | camera point minus craft (m, x y z, y down) %.1f %.1f %.1f | camera eye minus craft %.1f %.1f %.1f (mode %u), camera target minus eye %.1f %.1f %.1f | warp state %d level %.2f | p614 %.1f along %.1f cmd %.1f\n", step, thr, M.spd, M.vz, M.yaw, M.pitch, M.roll, alt, hag, sea ? "SEA" : "land", floor_on ? " floor" : (lift ? " liftoff" : ""), real, M.real_max, miss, M.miss_max, static_cast<double>(M.miss_sum) / static_cast<double>(std::max<std::uint64_t>(1, M.steps)),
                     static_cast<double>(ldf(ram, kP + 0x624)), static_cast<double>(ldf(ram, kP + 0x610)), ld32(ram, kCrash),
                     std::remainder(static_cast<double>(ld64(ram, kCamS) - ld64(ram, kA + 0x30)) / 32768.0, 131072.0), static_cast<double>(ld64(ram, kCamS + 8) - ld64(ram, kA + 0x38)) / 32768.0, std::remainder(static_cast<double>(ld64(ram, kCamS + 16) - ld64(ram, kA + 0x40)) / 32768.0, 131072.0), std::remainder(static_cast<double>(ld64(ram, 0x57A680 + 0x10) - ld64(ram, kA + 0x30)) / 32768.0, 131072.0), static_cast<double>(ld64(ram, 0x57A680 + 0x18) - ld64(ram, kA + 0x38)) / 32768.0, std::remainder(static_cast<double>(ld64(ram, 0x57A680 + 0x20) - ld64(ram, kA + 0x40)) / 32768.0, 131072.0), ld32(ram, 0x283FC0), std::remainder(static_cast<double>(ld64(ram, 0x57A680 + 0x30) - ld64(ram, 0x57A680 + 0x10)) / 32768.0, 131072.0), static_cast<double>(ld64(ram, 0x57A680 + 0x38) - ld64(ram, 0x57A680 + 0x18)) / 32768.0, std::remainder(static_cast<double>(ld64(ram, 0x57A680 + 0x40) - ld64(ram, 0x57A680 + 0x20)) / 32768.0, 131072.0), M.w_state, M.w_level, static_cast<double>(ldf(ram, kP + 0x614)), along_nose, std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]));
    }
}

// ---- the select screen's name box (docs\SPORTS_MODEL.md "Name"): filled in by name_vblank once the place is known
inline void name_vblank(std::uint8_t *ram, std::uint64_t frame);

// B125 SKYO_SPORTS_FREEFLIGHT_ONLY (default 1; 0 = as before): the extra entry on Select Aircraft is offered only in Free Flight (game mode word 4, already set when the select screen is up: seen in the logs); in every other mode the list ends at the last UFO as in the original game, and a flag found on outside Free Flight is cleared
inline bool freeflight_only() {
    static const bool on = [] { const char *v = std::getenv("SKYO_SPORTS_FREEFLIGHT_ONLY"); const bool o = !(v && v[0] == '0' && !v[1]); std::fprintf(stderr, "[skyo-sports] SKYO_SPORTS_FREEFLIGHT_ONLY=%d: the Sports Model entry is %s\n", o ? 1 : 0, o ? "offered in Free Flight only (game mode 4)" : "offered in every mode (as before B125)"); return o; }();
    return on;
}
// every vblank
inline void vblank(std::uint8_t *ram, std::uint64_t frame) {
    if (!enabled() || !ram) return;
    g_ram = ram;
    const Cfg &c = cfg();
    const std::uint32_t mode = ld32(ram, kMode), plane = ld32(ram, kPlane), sel = ld32(ram, kSel);
    static std::uint32_t last_sel = 0xFFFFFFFFu;
    static std::uint64_t sel_frame = 0, last_frame_log = 0;
    static bool ever = false;
    if (sel != last_sel) { last_sel = sel, sel_frame = frame, ever = true; }
    const bool up = ever && frame - sel_frame < 8;
    if (up != g_sel_up.load()) {
        if (!up) g_name_off = false;
        std::fprintf(stderr, "[skyo-sports] vblank %llu: Select Aircraft screen %s (choice %u, game mode %u, silver owned %d, gold owned %d, flag %d)\n", static_cast<unsigned long long>(frame), up ? "UP" : "gone", plane, mode, (ram[kOwnSilver] & 0x80) ? 1 : 0, (ram[kOwnGold] & 0x80) ? 1 : 0, g_flag.load() ? 1 : 0);
        g_sel_up = up;
    }
    if (c.force_flag) g_flag = (plane == 9);
    else if (plane != 9 && g_flag.load() && frame >= g_pend_until.load()) { g_flag = false; std::fprintf(stderr, "[skyo-sports] vblank %llu: the choice is %u: Sports flag off\n", static_cast<unsigned long long>(frame), plane); }
    // B149: the cheat lasts for one mission, retries included
    if (cheat()) {
        const std::uint32_t end = ld32(ram, kEndWord), stage = ld32(ram, kStage), fresh = end & ~CH.last_end;
        if (mode != 0) cheat_end("another game mode", frame, !CH.flown);
        else if (up && !CH.was_up) cheat_end("Select Aircraft opened again", frame, false);
        else if (CH.flown && stage != CH.stage) cheat_end("another stage", frame, false);
        else if (CH.flown) {
            if (fresh & 0x40000000u) cheat_end("EXIT chosen", frame, true);
            else if (end == 0 && CH.last_end != 0 && !(CH.last_end & 0x04000000u)) cheat_end("the mission is over: a new load without RETRY", frame, true);
            else if (ld32(ram, kDemo) != 0) cheat_end("replay / demo", frame, true);
        }
        CH.last_end = end;
    }
    CH.was_up = up;
    if (CH.restore_at && frame >= CH.restore_at) {
        CH.restore_at = 0;
        if (!up && ld32(ram, kPlane) == 9u && (ram[kOwnGold] & 0x80) != 0) {
            st32(ram, kPlane, 10u);
            if (ld32(ram, kSavedChoice) == 9u) st32(ram, kSavedChoice, 10u);
            std::fprintf(stderr, "[skyo-sports] field %llu: CHEAT: the choice is the gold UFO again (aircraft word 9 -> 10)\n", static_cast<unsigned long long>(frame));
        }
    }
    if (freeflight_only() && !mode_ok(mode) && g_flag.load()) { g_flag = false; std::fprintf(stderr, "[skyo-sports] vblank %llu: the Sports flag was on in game mode %u (not Free Flight): cleared\n", static_cast<unsigned long long>(frame), mode); }   // B125
    const bool look = g_flag.load() && mode_ok(mode) && plane == 9;
    g_look = look;
    // restore as early as possible when the flight is left (the earliest vblank that sees it): mass and weight must never stay at 1e30 outside Free Flight (I64 r1)
    if (M.act && !(look && ld32(ram, kCrash) == 0 && ld32(ram, kAuto) == 0)) release(ram, !mode_ok(mode) ? "left Free Flight (vblank)" : plane != 9 ? "another aircraft (vblank)" : !g_flag.load() ? "flag off (vblank)" : "crash or autopilot (vblank)", frame);
    if (up && env_flag("SKYO_SPORTS_SELDIAG", false)) {   // TEST: what the select screen holds (the place of the name strings)
        static std::uint32_t last_choice = 0xFFFFFFFFu;
        static int scans = 0;
        if (plane != last_choice) {
            last_choice = plane;
            std::fprintf(stderr, "[skyo-sports] seldiag vblank %llu: choice word %u flag %d; 0x28463C = %08x, text box 0x54D0E0: ", static_cast<unsigned long long>(frame), plane, g_flag.load() ? 1 : 0, ld32(ram, 0x28463C));
            for (int i = 0; i < 48; ++i) std::fputc((ram[0x54D0E0 + i] >= 32 && ram[0x54D0E0 + i] < 127) ? ram[0x54D0E0 + i] : '.', stderr);
            std::fputc('\n', stderr);
            auto hx = [&](const char *what, std::uint32_t a, int n) { std::fprintf(stderr, "[skyo-sports] seldiag %s %08x:", what, a); for (int i = 0; i < n; ++i) std::fprintf(stderr, " %02x", ram[a + static_cast<std::uint32_t>(i)]); std::fputc('\n', stderr); };
            hx("record name", 0x3825F0u + plane * 0xE4u, 48);
            hx("text box", 0x54D0E0u, 64);
            hx("table at 0x28463C", ld32(ram, 0x28463C) & 0x1FFFFFFu, 128);
            hx("0x54D0E0 - 0x40", 0x54D0A0u, 64);
        }
        if (scans < 1 && frame - sel_frame > 3) {
            ++scans;
            for (std::uint32_t a = 0; a + 16 < 0x2000000u; a += 1)
                if (!std::memcmp(ram + a, "TYPE SILVER", 11) || !std::memcmp(ram + a, "TYPE GOLD", 9)) {
                    std::fprintf(stderr, "[skyo-sports] seldiag: string at %06x: ", a);
                    for (int i = -24; i < 40; ++i) std::fputc((ram[a + i] >= 32 && ram[a + i] < 127) ? ram[a + i] : '.', stderr);
                    std::fputc('\n', stderr);
                }
        }
    }
    if (c.name) name_vblank(ram, frame);   // puts "SPORTS MODEL" into the name box while the entry is shown, and the game's text back at once when it is not
    (void)last_frame_log;
}

// ---- the pad filter (skyo_vr_pad_filter): the inputs, R2 / L2 taken from the game while it flies, and the list entry
// returns 1 when the bytes changed
inline int pad(std::uint16_t *buttons, std::uint8_t *axes, std::uint64_t frame) {
    if (!enabled()) return 0;
    const Cfg &c = cfg();
    static std::uint16_t prev = 0;
    const std::uint16_t b = *buttons;
    g_pad.lx = (static_cast<int>(axes[2]) - 128) / 127.0f, g_pad.ly = (static_cast<int>(axes[3]) - 128) / 127.0f;
    g_pad.up = (b & 0x200) ? 1.0f : 0.0f, g_pad.dn = (b & 0x100) ? 1.0f : 0.0f;
    int changed = 0;
    // a swallowed (1) or turned (2: Right becomes Left, Left becomes Right) button stays so until it is let go: the game polls the pad a few frames after the edge
    static int sw_r = 0, sw_l = 0;
    {
        std::uint16_t nb = *buttons;
        const int mr = (b & 0x20) ? sw_r : 0, ml = (b & 0x80) ? sw_l : 0;
        if (!(b & 0x20)) sw_r = 0;
        if (!(b & 0x80)) sw_l = 0;
        if (mr) { nb = static_cast<std::uint16_t>(nb & ~0x20u); if (mr == 2) nb = static_cast<std::uint16_t>(nb | 0x80u); }
        if (ml) { nb = static_cast<std::uint16_t>(nb & ~0x80u); if (ml == 2) nb = static_cast<std::uint16_t>(nb | 0x20u); }
        if (nb != *buttons) *buttons = nb, changed = 1;
    }
    // B149: what the code's last press turns into (kept up even if the screen changes)
    if (CH.left_frames > 0) { --CH.left_frames; *buttons = static_cast<std::uint16_t>((*buttons & ~0x40u) | 0x80u), changed = 1; }
    else if (CH.eat_down) { if (!(b & 0x40)) CH.eat_down = false; else *buttons = static_cast<std::uint16_t>(*buttons & ~0x40u), changed = 1; }
    if (cheat_on_switch() && c.list && g_sel_up.load() && g_ram && !c.force_flag && ld32(g_ram, kMode) == 0) {   // B149: Adventure, Select Aircraft
        static const std::uint16_t kCode[8] = {0x10, 0x10, 0x40, 0x40, 0x10, 0x10, 0x40, 0x40};   // up up down down up up down down
        static std::uint32_t seq_ch = 0xFFFFFFFFu;
        std::uint8_t *ram = g_ram;
        const std::uint32_t ch = ld32(ram, kPlane);
        const std::uint16_t dirs = static_cast<std::uint16_t>(b & 0xF0u), edge = static_cast<std::uint16_t>(dirs & ~prev);
        if (ch != seq_ch) seq_ch = ch, CH.seq = 0;
        if (cheat()) {
            if (edge & 0xA0u) cheat_end("the player moved to another aircraft", frame, false);
            else if ((b & 0x1000u) && !(prev & 0x1000u)) cheat_end("backed out of Select Aircraft", frame, true);
        } else if (edge && ch == 10u) {
            if (CH.seq && frame - CH.seq_frame > 90) CH.seq = 0;   // each press within 1.5 s of the last
            if (edge == kCode[CH.seq] && dirs == edge) ++CH.seq;
            else CH.seq = (edge == 0x10 && dirs == edge) ? 1 : 0;
            CH.seq_frame = frame;
            if (CH.seq == 8) {
                CH.seq = 0;
                if (!(ram[kOwnSilver] & 0x80)) {
                    std::fprintf(stderr, "[skyo-sports] frame %llu: CHEAT code entered, but the card does not own the silver UFO (the aircraft the Sports Model is built on): nothing is changed\n", static_cast<unsigned long long>(frame));
                    skyo::opt::toast("SPORTS MODEL NEEDS THE SILVER UFO", skyo::opt::kToastCheat, 3000);
                } else {
                    cheat::g_sports = true, g_flag = true, g_name_off = false;
                    g_pend_until = frame + 60;
                    CH.flown = false, CH.was_up = true, CH.stage = 0, CH.last_end = ld32(ram, kEndWord), CH.restore_at = 0;
                    CH.left_frames = 3, CH.eat_down = true, CH.force = 10;   // the game moves 10 -> 9 itself (silver's preview model): this Down reaches it as a Left
                    *buttons = static_cast<std::uint16_t>((*buttons & ~0x40u) | 0x80u), changed = 1;
                    std::fprintf(stderr, "[skyo-sports] frame %llu: CHEAT code entered on the gold UFO: Sports Model for this mission (the game gets a Left: 10 -> 9)\n", static_cast<unsigned long long>(frame));
                    skyo::opt::toast("SPORTS MODEL", skyo::opt::kToastCheat, 3000);
                }
            }
        }
        if ((b & 0x5000u) & ~prev) g_name_off = true, skyo::opt::toast_clear(skyo::opt::kToastCheat);   // Cross (confirm) / Triangle (cancel): the screen is being left (the message goes with it)
    } else CH.seq = 0;
    if (c.updown && g_fly.load() && (b & 0x300)) { *buttons = static_cast<std::uint16_t>(*buttons & ~0x300u), changed = 1; }   // the game never sees L2 / R2 while the Sports Model flies (they are its HUD buttons)
    if (c.list && g_sel_up.load() && g_ram && !c.force_flag && freeflight_only() && ld32(g_ram, kMode) != 4) {   // B125: not Free Flight: no extra entry, the game gets the pad as it is
        static std::uint64_t last_note = 0;
        if (frame - last_note > 600) { last_note = frame; std::fprintf(stderr, "[skyo-sports] frame %llu: Select Aircraft in game mode %u (not Free Flight): no Sports Model entry, the list ends at the last UFO\n", static_cast<unsigned long long>(frame), ld32(g_ram, kMode)); }
        if (g_flag.load() && !cheat()) g_flag = false;
    } else if (c.list && g_sel_up.load() && g_ram && !c.force_flag) {
        std::uint8_t *ram = g_ram;
        const bool silver = (ram[kOwnSilver] & 0x80) != 0, gold = (ram[kOwnGold] & 0x80) != 0;
        const std::uint32_t ch = ld32(ram, kPlane);
        const bool r_edge = (b & 0x20) && !(prev & 0x20), l_edge = (b & 0x80) && !(prev & 0x80);
        if ((r_edge || l_edge) && env_flag("SKYO_SPORTS_SELDIAG", false)) std::fprintf(stderr, "[skyo-sports] seldiag frame %llu: pad %s pressed, choice %u flag %d\n", static_cast<unsigned long long>(frame), r_edge ? "RIGHT" : "LEFT", ch, g_flag.load() ? 1 : 0);
        if (((b & 0x4000) && !(prev & 0x4000)) || ((b & 0x1000) && !(prev & 0x1000))) g_name_off = true;   // Cross (confirm) / Triangle (cancel): the screen is being left
        if (!silver) { g_flag = false; }
        else {
            const std::uint32_t top = gold ? 10u : 9u;
            const bool pending = frame < g_pend_until.load();   // the game is still moving the choice the way we asked
            if (g_flag.load()) {
                if (ch != 9 && !pending) { g_flag = false; }
                else if (r_edge) { *buttons = static_cast<std::uint16_t>(*buttons & ~0x20u), changed = 1, sw_r = 1; std::fprintf(stderr, "[skyo-sports] frame %llu: Right at the Sports Model: the end of the list, press swallowed\n", static_cast<unsigned long long>(frame)); }
                else if (l_edge) {
                    g_flag = false;
                    if (top == 10) {   // the game moves 9 -> 10 itself (its preview model changes with it): our Left becomes its Right
                        *buttons = static_cast<std::uint16_t>((*buttons & ~0x80u) | 0x20u), changed = 1, sw_l = 2;
                        g_pend_until = frame + 40;
                    } else *buttons = static_cast<std::uint16_t>(*buttons & ~0x80u), changed = 1, sw_l = 1;
                    std::fprintf(stderr, "[skyo-sports] frame %llu: Left at the Sports Model: back to %s (flag off%s)\n", static_cast<unsigned long long>(frame), top == 10 ? "the gold UFO" : "the silver UFO", top == 10 ? ", the game gets a Right" : "");
                }
            } else if (r_edge && ch == top) {
                g_flag = true;
                if (top == 10) {   // the game moves 10 -> 9 itself (silver's preview model): our Right becomes its Left
                    *buttons = static_cast<std::uint16_t>((*buttons & ~0x20u) | 0x80u), changed = 1, sw_r = 2;
                    g_pend_until = frame + 40;
                } else *buttons = static_cast<std::uint16_t>(*buttons & ~0x20u), changed = 1, sw_r = 1;
                std::fprintf(stderr, "[skyo-sports] frame %llu: Right after the last UFO (choice %u): the Sports Model entry (flag on%s)\n", static_cast<unsigned long long>(frame), ch, top == 10 ? ", the game gets a Left: 10 -> 9, silver's preview" : "");
            }
        }
    }
    prev = b;
    return changed;
}

}  // namespace sports
}  // namespace skyo

#include "vr_sports_name.h"
#endif

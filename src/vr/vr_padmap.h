// Sky Odyssey PC port: the gamepad bindings of PC OPTIONS > CONTROLS > GAMEPAD (B151, docs\CONTROLS.md). Header only, no SDL, own code.
// The host window (host\window.cpp) reads the physical controls and asks here what the game's pad gets; the PC OPTIONS menu (vr_options.h) changes the bindings; the bridge (vr_bridge.cpp) runs the
// extra actions that have their own button. SKYO_PAD_MAP=0: nothing here is used (the fixed table of the host, no CONTROLS page). File: skyo_gamepad.ini beside the settings file (SKYO_PAD_FILE overrides).
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>

namespace skyo {
namespace padmap {

inline bool enabled() { static const bool v = [] { const char *e = std::getenv("SKYO_PAD_MAP"); return !(e && e[0] == '0' && !e[1]); }(); return v; }

// ---- the physical controls: bit i = SDL_GameControllerButton i (0..20), then the two triggers ---------------------------------------------------------------------------
constexpr int kControls = 23;
constexpr std::uint32_t B(int i) { return 1u << i; }
constexpr std::uint32_t cA = B(0), cB = B(1), cX = B(2), cY = B(3), cBack = B(4), cGuide = B(5), cStart = B(6), cLS = B(7), cRS = B(8), cLB = B(9), cRB = B(10),
                        cUp = B(11), cDown = B(12), cLeft = B(13), cRight = B(14), cMisc = B(15), cP1 = B(16), cTouch = B(20), cLT = B(21), cRT = B(22);
constexpr std::uint32_t kStandard = cA | cB | cX | cY | cBack | cStart | cLS | cRS | cLB | cRB | cUp | cDown | cLeft | cRight | cLT | cRT;   // what every pad has
inline const char *control_file_name(int i) {
    static const char *const n[kControls] = {"a", "b", "x", "y", "back", "guide", "start", "ls", "rs", "lb", "rb", "dup", "ddown", "dleft", "dright", "misc", "p1", "p2", "p3", "p4", "touchpad", "lt", "rt"};
    return n[i];
}
inline const char *control_label(int i) {
    static const char *const n[kControls] = {"A", "B", "X", "Y", "BACK", "GUIDE", "START", "LS", "RS", "LB", "RB", "D-UP", "D-DOWN", "D-LEFT", "D-RIGHT", "SHARE", "PADDLE 1", "PADDLE 2", "PADDLE 3", "PADDLE 4", "TOUCHPAD", "LT", "RT"};
    return n[i];
}
inline std::string mask_text(std::uint32_t m, bool file) {
    std::string s;
    for (int i = 0; i < kControls; ++i)
        if (m & B(i)) s += (s.empty() ? "" : "+") + std::string(file ? control_file_name(i) : control_label(i));
    return s.empty() ? std::string(file ? "none" : "NONE") : s;
}

// ---- the PS2 pad word -------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint16_t pSelect = 0x1, pL3 = 0x2, pR3 = 0x4, pStart = 0x8, pUp = 0x10, pRight = 0x20, pDown = 0x40, pLeft = 0x80,
                        pL2 = 0x100, pR2 = 0x200, pL1 = 0x400, pR1 = 0x800, pTri = 0x1000, pCircle = 0x2000, pCross = 0x4000, pSquare = 0x8000;

// ---- the actions, in the order the page shows them -------------------------------------------------------------------------------------------------------------------------
enum Act {
    kThrUp = 0, kThrDown, kRudL, kRudR, kBrake, kGear, kAction, kCamera, kPause, kRadar, kInstr, kDUp, kDDown, kDLeft, kDRight,   // the game's own
    kModifier, kViewReset, kHideParts, kHorizon, kPitch, kSmooth, kPicture, kQSave, kQLoad, kRecentre, kQuickMenu, kReport, kSeaNew, kSmoothOut,   // ours
    kClockFast, kClockSlow, kClockHour, kClockMission, kLightning, kSrStart, kSrReset, kFullScreen, kLook, kCaveLamp, kActCount
};
constexpr int kNativeCount = kModifier;
enum Kind {
    kPs2,       // sends a PS2 button: the default binding is `def`
    kChord,     // default: the chord of two PS2 buttons `a` + `b`, decoded by the bridge from the pad word; a button of its own replaces that chord
    kTap,       // default: a short press of the PS2 button `a`
    kBoth,      // default: the two PS2 buttons `a` + `b` together (the game's own rule); its own button sends both
    kOwn        // default: none (or a chord the host handles: the quick menu)
};
struct ActDef {
    const char *key, *label;
    Kind kind;
    std::uint16_t ps2;       // what it sends (kPs2, kBoth)
    std::uint32_t def;       // default physical binding (kPs2, kOwn)
    int a, b;                // the actions whose buttons make the default chord (kChord, kTap, kBoth)
    int only;                // 0 = both builds, 1 = VR only, 2 = flat only
};
inline const ActDef &def(int i) {
    static const ActDef d[kActCount] = {
        {"throttle_up", "INCREASE THROTTLE (SQUARE)", kPs2, pSquare, cX, 0, 0, 0},
        {"throttle_down", "LOWER THROTTLE (CROSS)", kPs2, pCross, cA, 0, 0, 0},
        {"rudder_left", "RUDDER LEFT (L1)", kPs2, pL1, cLB, 0, 0, 0},
        {"rudder_right", "RUDDER RIGHT (R1)", kPs2, pR1, cRB, 0, 0, 0},
        {"air_brake", "AIR BRAKE (L1+R1)", kBoth, pL1 | pR1, 0, kRudL, kRudR, 0},
        {"landing_gear", "LANDING GEAR (TRIANGLE)", kPs2, pTri, cY, 0, 0, 0},
        {"action", "ACTION BUTTON (CIRCLE)", kPs2, pCircle, cB, 0, 0, 0},
        {"camera", "CHANGE CAMERA (SELECT)", kPs2, pSelect, cBack, 0, 0, 0},
        {"pause", "PAUSE MENU (START)", kPs2, pStart, cStart, 0, 0, 0},
        {"radar", "SHOW / HIDE RADAR (L2)", kPs2, pL2, cLT, 0, 0, 0},
        {"instruments", "SHOW / HIDE INSTRUMENTS (R2)", kPs2, pR2, cRT, 0, 0, 0},
        {"dpad_up", "D-PAD UP", kPs2, pUp, cUp, 0, 0, 0},              // (the page names these four after the control type in use)
        {"dpad_down", "D-PAD DOWN", kPs2, pDown, cDown, 0, 0, 0},
        {"dpad_left", "D-PAD LEFT", kPs2, pLeft, cLeft, 0, 0, 0},
        {"dpad_right", "D-PAD RIGHT", kPs2, pRight, cRight, 0, 0, 0},
        {"modifier", "ZOOM / MODIFIER (HOLD)", kPs2, pL3, cLS, 0, 0, 0},
        {"view_reset", "RESET THE VIEW", kPs2, pR3, cRS, 0, 0, 0},
        {"hide_parts", "HIDE COCKPIT PARTS", kTap, 0, 0, kModifier, 0, 1},
        {"horizon_lock", "HORIZON LOCK", kChord, 0, 0, kModifier, kDLeft, 1},
        {"pitch_lock", "PITCH LOCK", kChord, 0, 0, kModifier, kDRight, 1},
        {"smooth_motion", "SMOOTH MOTION (NEXT MODE)", kChord, 0, 0, kModifier, kDUp, 0},
        {"new_picture", "BIRDS, RAIN AND NEW SEA", kChord, 0, 0, kModifier, kDDown, 0},
        {"quick_save", "QUICK SAVE", kChord, 0, 0, kModifier, kRudL, 0},
        {"quick_load", "QUICK LOAD (HOLD)", kChord, 0, 0, kModifier, kRudR, 0},
        {"recentre", "RECENTRE THE HEADSET", kOwn, 0, 0, 0, 0, 1},
        {"quick_menu", "QUICK MENU", kOwn, 0, cBack | cStart, 0, 0, 0},
        {"report", "REPORT A PROBLEM", kOwn, 0, 0, 0, 0, 0},
        {"new_sea", "NEW SEA ONLY", kOwn, 0, 0, 0, 0, 0},
        {"smooth_outside", "SMOOTH MOTION OUTSIDE VIEWS", kOwn, 0, 0, 0, 0, 0},
        {"clock_faster", "CLOCK FASTER", kOwn, 0, 0, 0, 0, 0},
        {"clock_slower", "CLOCK SLOWER", kOwn, 0, 0, 0, 0, 0},
        {"clock_hour", "ONE HOUR LATER", kOwn, 0, 0, 0, 0, 0},
        {"clock_mission", "MISSION TIME", kOwn, 0, 0, 0, 0, 0},
        {"lightning", "LIGHTNING LIGHT ON / OFF", kOwn, 0, 0, 0, 0, 0},
        {"speedrun_start", "SPEEDRUN: RESET AND START", kOwn, 0, 0, 0, 0, 0},
        {"speedrun_reset", "SPEEDRUN: RESET", kOwn, 0, 0, 0, 0, 0},
        {"full_screen", "FULL SCREEN", kOwn, 0, 0, 0, 0, 2},
        {"picture_look", "PICTURE LOOK", kOwn, 0, 0, 0, 0, 2},
        {"cave_lamp", "CAVE LAMP (LOW / HIGH / OFF; HOLD: AUTO)", kChord, 0, 0, kModifier, kGear, 0},
    };
    return d[i];
}
inline bool shown(int i, bool flat) { return def(i).only == 0 || def(i).only == (flat ? 2 : 1); }
inline bool host_action(int i) { return i == kQuickMenu || i == kReport || i == kFullScreen || i == kLook; }

// ---- the bindings --------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Map {
    std::int64_t b[kActCount];   // -1 = the default, 0 = none, else a mask of one or two controls
    int swap_sticks = 0, inv_x = 0, inv_y = 0, dead = 0;   // dead zone of both sticks in percent
    Map() { for (auto &v : b) v = -1; }
};
// the buttons that work an action today (for the page, the conflict check and the host). A tap returns the button itself (tap = true).
inline std::uint32_t effective(const Map &m, int i, bool *tap = nullptr) {
    if (tap) *tap = false;
    if (m.b[i] >= 0) return static_cast<std::uint32_t>(m.b[i]);
    const ActDef &d = def(i);
    if (d.kind == kPs2 || d.kind == kOwn) return d.def;
    const std::uint32_t a = effective(m, d.a);
    if (d.kind == kTap) { if (tap) *tap = true; return a; }
    const std::uint32_t c = effective(m, d.b);
    return a && c ? a | c : 0u;
}
inline bool is_default(const Map &m) {
    for (auto v : m.b) if (v >= 0) return false;
    return !m.swap_sticks && !m.inv_x && !m.inv_y && !m.dead;
}
// SELECT and START must keep a button every pad has: without them PC OPTIONS and the pause menu could not be reached
inline bool reachable(const Map &m) {
    for (int i : {kCamera, kPause}) {
        const std::uint32_t e = effective(m, i);
        if (!e || (e & ~kStandard)) return false;
    }
    return true;
}
enum Result { kRefused = 0, kDone = 1, kSwapped = 2 };
// give action `id` the binding `mask` (0 = clear). A binding already in use: the two actions swap.
inline Result assign(Map &m, int id, std::uint32_t mask, bool flat, std::string &msg) {
    Map n = m;
    const std::uint32_t old = effective(m, id);
    const ActDef &d = def(id);
    const auto set = [&](Map &t, int i, std::uint32_t v) {
        t.b[i] = static_cast<std::int64_t>(v);
        const ActDef &x = def(i);
        if ((x.kind == kPs2 || x.kind == kOwn) && v == x.def) t.b[i] = -1;
    };
    set(n, id, mask);
    if ((d.kind == kChord || d.kind == kBoth) && mask) { Map t = m; t.b[id] = -1; if (effective(t, id) == mask) n.b[id] = -1; }
    Result res = kDone;
    std::string other;
    const bool own_tap = d.kind == kTap && mask && mask == effective(m, d.a);   // a short press of the modifier's button: the default again, shared as before
    if (own_tap) n.b[id] = -1;
    if (mask && !own_tap)
        for (int j = 0; j < kActCount; ++j) {
            if (j == id || !shown(j, flat)) continue;
            bool tap = false;
            if (effective(m, j, &tap) != mask || tap) continue;
            set(n, j, old);
            if (!other.empty()) other += ", ";
            other += std::string(def(j).label) + " NOW ON " + mask_text(effective(n, j), false);
            res = kSwapped;
        }
    if (!reachable(n)) { msg = "NOT CHANGED: SELECT AND START MUST KEEP A STANDARD BUTTON."; return kRefused; }
    m = n;
    msg = res == kSwapped ? "SWAPPED: " + other : mask ? std::string("SET TO ") + mask_text(mask, false) + "." : std::string("CLEARED.");
    return res;
}

// ---- the live state --------------------------------------------------------------------------------------------------------------------------------------------------------------
enum CapState { kCapOff = 0, kCapRelease, kCapArmed, kCapDrain };
enum CapEnd { kEndNone = 0, kEndTaken, kEndCancel, kEndTimeout };
struct Live {
    std::mutex m;
    Map map;
    std::string path;
    bool loaded = false;
    std::atomic<bool> nonstock{false};      // anything differs from the defaults
    // capture
    int cap = kCapOff, cap_act = -1, cap_end = kEndNone;
    std::uint32_t acc = 0, prev = 0, result = 0;
    std::uint32_t since = 0, b_since = 0;   // ms of the last change / of B alone going down
    // extra actions held now on their own buttons (bit = Act), per port
    std::uint64_t held[3] = {};   // [2]: the HOTAS page's extras (vr_hotasmap.h, B152)
    std::atomic<std::uint64_t> held_all{0};
    std::atomic<std::uint32_t> other_word{0};   // the pad bits the keyboard and the HOTAS send (their chords stay)
    std::atomic<std::uint64_t> version{1};
};
inline Live &live() { static Live l; return l; }
constexpr std::uint32_t kCaptureMs = 5000, kCancelHoldMs = 1000;

inline bool parse_mask(const std::string &v, std::uint32_t &out) {
    out = 0;
    if (v == "none") return true;
    size_t at = 0;
    int n = 0;
    while (at <= v.size()) {
        const size_t e = v.find('+', at);
        const std::string t = v.substr(at, e == std::string::npos ? std::string::npos : e - at);
        int k = -1;
        for (int i = 0; i < kControls; ++i) if (t == control_file_name(i)) k = i;
        if (k < 0 || (out & B(k)) || ++n > 2) return false;
        out |= B(k);
        if (e == std::string::npos) break;
        at = e + 1;
    }
    return true;
}
// false = a line that cannot be used: the whole file counts as damaged
inline bool parse_text(const std::string &text, Map &m, std::string &why) {
    size_t at = 0;
    int line_no = 0;
    bool version = false;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string s = text.substr(at, e - at);
        at = e + 1, ++line_no;
        const size_t h = s.find('#');
        if (h != std::string::npos) s.erase(h);
        std::string t;
        for (char c : s) if (c != ' ' && c != '\t' && c != '\r') t += c;
        if (t.empty()) continue;
        const size_t eq = t.find('=');
        why = "line " + std::to_string(line_no);
        if (eq == std::string::npos) return false;
        const std::string k = t.substr(0, eq), v = t.substr(eq + 1);
        if (k == "version") { if (v != "1") return false; version = true; continue; }
        int *num = k == "swap_sticks" ? &m.swap_sticks : k == "invert_fly_x" ? &m.inv_x : k == "invert_fly_y" ? &m.inv_y : k == "dead_zone" ? &m.dead : nullptr;
        if (num) {
            char *end = nullptr;
            const long x = std::strtol(v.c_str(), &end, 10);
            if (v.empty() || *end || x < 0 || x > (num == &m.dead ? 30 : 1)) return false;
            *num = static_cast<int>(x);
            continue;
        }
        int id = -1;
        for (int i = 0; i < kActCount; ++i) if (k == def(i).key) id = i;
        std::uint32_t mask = 0;
        if (id < 0 || !parse_mask(v, mask)) return false;
        m.b[id] = mask;
    }
    if (!version) { why = "no 'version = 1' line"; return false; }
    if (!reachable(m)) { why = "SELECT (camera) or START (pause) would have no button"; return false; }
    return true;
}
inline void load(const std::string &path) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    if (l.loaded) return;
    l.loaded = true, l.path = path;
    if (!enabled()) { std::fprintf(stderr, "[skyo-padmap] SKYO_PAD_MAP=0: the fixed gamepad table, no CONTROLS page\n"); return; }
    if (path.empty()) { std::fprintf(stderr, "[skyo-padmap] SKYO_PAD_MAP on: no saves folder known: default gamepad buttons, changes are not kept\n"); return; }
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) { std::fprintf(stderr, "[skyo-padmap] SKYO_PAD_MAP on: %s not there: default gamepad buttons\n", path.c_str()); return; }
    std::string text;
    char buf[1024];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && text.size() < 65536) text.append(buf, n);
    std::fclose(f);
    Map m;
    std::string why;
    if (!parse_text(text, m, why)) { std::fprintf(stderr, "[skyo-padmap] SKYO_PAD_MAP on: %s is damaged (%s): default gamepad buttons (the file is replaced at the next change)\n", path.c_str(), why.c_str()); return; }
    l.map = m, l.nonstock.store(!is_default(m));
    int changed = 0;
    for (auto v : m.b) changed += v >= 0;
    std::fprintf(stderr, "[skyo-padmap] SKYO_PAD_MAP on: %s read: %d action(s) with their own buttons, sticks swap %d invert %d %d dead zone %d%%\n", path.c_str(), changed, m.swap_sticks, m.inv_x, m.inv_y, m.dead);
}
inline bool save_locked(Live &l) {
    if (l.path.empty()) return false;
    const std::string tmp = l.path + ".tmp";
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "[skyo-padmap] cannot write %s\n", tmp.c_str()); return false; }
    std::fprintf(f, "# Sky Odyssey VR: gamepad buttons (PC OPTIONS > CONTROLS > GAMEPAD). Only what differs from the defaults is listed; delete the file for the defaults.\r\nversion = 1\r\n");
    for (int i = 0; i < kActCount; ++i)
        if (l.map.b[i] >= 0) std::fprintf(f, "%s = %s\r\n", def(i).key, mask_text(static_cast<std::uint32_t>(l.map.b[i]), true).c_str());
    const struct { const char *k; int v; } st[] = {{"swap_sticks", l.map.swap_sticks}, {"invert_fly_x", l.map.inv_x}, {"invert_fly_y", l.map.inv_y}, {"dead_zone", l.map.dead}};
    for (const auto &x : st) if (x.v) std::fprintf(f, "%s = %d\r\n", x.k, x.v);
    bool ok = std::fflush(f) == 0;
    std::fclose(f);
    if (ok) { std::remove(l.path.c_str()); ok = std::rename(tmp.c_str(), l.path.c_str()) == 0; }
    std::fprintf(stderr, "[skyo-padmap] %s %s\n", ok ? "saved to" : "could NOT save to", l.path.c_str());
    return ok;
}
inline Map snapshot() { Live &l = live(); std::lock_guard<std::mutex> g(l.m); return l.map; }
inline void changed_locked(Live &l) { l.nonstock.store(!is_default(l.map)); l.version.fetch_add(1); save_locked(l); }
inline Result set_binding(int id, std::uint32_t mask, bool flat, std::string &msg) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    const Result r = assign(l.map, id, mask, flat, msg);
    std::fprintf(stderr, "[skyo-padmap] %s <- %s: %s\n", def(id).key, mask_text(mask, true).c_str(), msg.c_str());
    if (r != kRefused) changed_locked(l);
    return r;
}
inline void set_stick(int which, int dir) {   // 0 swap, 1 invert fly x, 2 invert fly y, 3 dead zone (dir -1 / +1)
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    Map &m = l.map;
    if (which == 0) m.swap_sticks ^= 1;
    else if (which == 1) m.inv_x ^= 1;
    else if (which == 2) m.inv_y ^= 1;
    else m.dead = std::max(0, std::min(30, m.dead + (dir < 0 ? -5 : 5)));
    std::fprintf(stderr, "[skyo-padmap] sticks: swap %d invert fly %d %d dead zone %d%%\n", m.swap_sticks, m.inv_x, m.inv_y, m.dead);
    changed_locked(l);
}
inline void reset_all(const char *how) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    l.map = Map();
    std::fprintf(stderr, "[skyo-padmap] gamepad buttons back to the defaults (%s)\n", how);
    changed_locked(l);
}

// ---- capture ---------------------------------------------------------------------------------------------------------------------------------------------------------------------
inline void capture_begin(int id) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    l.cap = kCapRelease, l.cap_act = id, l.cap_end = kEndNone, l.acc = l.prev = l.result = 0, l.since = 0, l.b_since = 0;
    std::fprintf(stderr, "[skyo-padmap] capture: waiting for a button for %s\n", def(id).key);
}
inline bool capturing() { Live &l = live(); std::lock_guard<std::mutex> g(l.m); return l.cap == kCapRelease || l.cap == kCapArmed; }
// the menu takes the outcome once (kEndNone while the capture goes on)
inline int capture_take(std::uint32_t &mask, int &id) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    const int e = l.cap_end;
    if (e != kEndNone) mask = l.result, id = l.cap_act, l.cap_end = kEndNone;
    return e;
}
inline void capture_abort() { Live &l = live(); std::lock_guard<std::mutex> g(l.m); if (l.cap == kCapRelease || l.cap == kCapArmed) l.cap = kCapDrain, l.cap_end = kEndCancel; }
// once per pass of the window thread: the controls down on any pad, Esc, the time in ms. True = the game and the menu get nothing from any device.
inline bool capture_step(std::uint32_t down, bool esc, std::uint32_t ms) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    if (l.cap == kCapOff) return false;
    down &= ~cGuide;   // Guide belongs to Steam (VR) and the quick menu (flat)
    if (l.cap == kCapDrain) { if (!down && !esc) l.cap = kCapOff; return true; }
    if (!l.since) l.since = ms ? ms : 1;
    const auto end = [&](int how, std::uint32_t result) {
        l.cap_end = how, l.result = result, l.cap = down || esc ? kCapDrain : kCapOff;
        std::fprintf(stderr, "[skyo-padmap] capture: %s %s\n", how == kEndTaken ? "took" : how == kEndCancel ? "cancelled" : "timed out", how == kEndTaken ? mask_text(result, true).c_str() : "");
    };
    if (down != l.prev) {
        l.since = ms ? ms : 1;
        if (l.cap == kCapArmed) {
            const std::uint32_t fresh = down & ~l.prev;
            for (int i = 0; i < kControls; ++i) {   // the first two buttons count
                int n = 0;
                for (int k = 0; k < kControls; ++k) n += (l.acc >> k) & 1u;
                if ((fresh & B(i)) && n < 2) l.acc |= B(i);
            }
            l.b_since = l.acc == cB && down == cB ? (ms ? ms : 1) : 0;
        }
        l.prev = down;
    }
    if (esc) { end(kEndCancel, 0); return true; }
    if (l.b_since && down == cB && ms - l.b_since >= kCancelHoldMs) { end(kEndCancel, 0); return true; }
    if (ms - l.since >= kCaptureMs) { end(kEndTimeout, 0); return true; }
    if (l.cap == kCapRelease) { if (!down) l.cap = kCapArmed, l.since = ms ? ms : 1, l.prev = 0; return true; }
    if (!down && l.acc) end(kEndTaken, l.acc);
    return true;
}

// ---- what the pad sends (once per pass and port) ---------------------------------------------------------------------------------------------------------------------------
struct Out {
    std::uint16_t word = 0;
    int l2 = -1, r2 = -1;          // pressure 1..255; -1 = not pressed by this pad
    int axis[4] = {};              // LX LY RX RY as SDL counts them, after swap / invert / dead zone
    std::uint32_t host = 0;        // bit 0 quick menu, 1 report, 2 full screen, 3 picture look (held on their own buttons)
};
// phys: the controls down; back_late: the BACK as the host hands Select to the game (late, so that Back + Start can open the quick menu); axis: LX LY RX RY; trig: LT RT 0..32767
inline void map_pad(const Map &m, std::uint32_t phys, bool back_late, const int *axis, const int *trig, Out &o, std::uint64_t &held) {
    const bool menu_chord_default = m.b[kQuickMenu] < 0;
    if (menu_chord_default && (phys & cBack) && (phys & cStart)) phys &= ~(cBack | cStart);
    const bool back_is_select = effective(m, kCamera) == cBack;
    if (back_is_select) { phys &= ~cBack; if (back_late && !(menu_chord_default && (phys & cStart))) phys |= cBack; }
    std::uint32_t used = 0;
    held = 0;
    bool on[kActCount] = {};
    for (int pass = 2; pass >= 1; --pass)   // two-button bindings first: they take their buttons
        for (int i = 0; i < kActCount; ++i) {
            if (m.b[i] < 0 && def(i).kind != kPs2) continue;   // default chords are decoded from the word; the quick menu's by the host
            const std::uint32_t e = effective(m, i);
            int n = 0;
            for (int k = 0; k < kControls; ++k) n += (e >> k) & 1u;
            if (n != pass || (phys & e) != e || (pass == 1 && (used & e))) continue;
            on[i] = true;
            if (pass == 2) used |= e;
        }
    for (int i = 0; i < kActCount; ++i) {
        if (!on[i]) continue;
        const ActDef &d = def(i);
        if (d.kind == kPs2 || d.kind == kBoth) {
            o.word |= d.ps2;
            if (i == kRadar || i == kInstr) {
                const std::uint32_t e = effective(m, i);
                const int v = e == cLT ? trig[0] : e == cRT ? trig[1] : 32767;
                (i == kRadar ? o.l2 : o.r2) = std::max(1, v * 255 / 32767);
            }
        } else if (host_action(i)) {
            o.host |= i == kQuickMenu ? 1u : i == kReport ? 2u : i == kFullScreen ? 4u : 8u;
        } else held |= 1ull << i;
    }
    const int sw = m.swap_sticks ? 2 : 0;
    for (int i = 0; i < 4; ++i) o.axis[i] = axis[i ^ sw];
    if (m.inv_x) o.axis[0] = std::max(-32768, std::min(32767, -o.axis[0]));
    if (m.inv_y) o.axis[1] = std::max(-32768, std::min(32767, -o.axis[1]));
    if (m.dead > 0)
        for (int s = 0; s < 4; s += 2) {
            const double x = o.axis[s], y = o.axis[s + 1], mag = std::sqrt(x * x + y * y), dz = 32768.0 * m.dead / 100.0;
            const double k = mag <= dz ? 0.0 : (std::min(mag, 32768.0) - dz) / (32768.0 - dz) * 32768.0 / mag;
            o.axis[s] = static_cast<int>(std::max(-32768.0, std::min(32767.0, x * k)));
            o.axis[s + 1] = static_cast<int>(std::max(-32768.0, std::min(32767.0, y * k)));
        }
}
inline void apply(int port, std::uint32_t phys, bool back_late, const int *axis, const int *trig, Out &o) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    std::uint64_t held = 0;
    map_pad(l.map, phys, back_late, axis, trig, o, held);
    l.held[port & 1] = held;
    l.held_all.store(l.held[0] | l.held[1] | l.held[2]);
}
inline void set_hotas_held(std::uint64_t mask) { Live &l = live(); std::lock_guard<std::mutex> g(l.m); l.held[2] = mask; l.held_all.store(l.held[0] | l.held[1] | l.held[2]); }
inline void release_held() { Live &l = live(); std::lock_guard<std::mutex> g(l.m); l.held[0] = l.held[1] = 0; l.held_all.store(l.held[2]); }
inline bool held(int id) { return (live().held_all.load() >> id) & 1u; }
// an action with its own button: its old chord on the pad no longer works (the keyboard's and the HOTAS's still do). Not for a replay: its recorded words mean what they meant.
inline bool chord_moved(int id, std::uint16_t chord_bits, bool replay) {
    Live &l = live();
    if (!enabled() || !l.nonstock.load() || replay || (l.other_word.load() & chord_bits) == chord_bits) return false;
    std::lock_guard<std::mutex> g(l.m);
    return l.map.b[id] >= 0;
}

}   // namespace padmap
}   // namespace skyo

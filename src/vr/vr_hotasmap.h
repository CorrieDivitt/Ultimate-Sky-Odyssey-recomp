// Sky Odyssey PC port: the USB joystick / HOTAS bindings of PC OPTIONS > CONTROLS > HOTAS (B152, docs\CONTROLS.md). Header only, no SDL, own code.
// The host window (host\window.cpp) reads every joystick and asks eval() what the game gets; the PC OPTIONS menu (vr_options.h) changes the bindings.
// SKYO_HOTAS_MAP=0: nothing here is used (the host reads hotas.ini as before B152, no HOTAS page). File: skyo_hotas.ini beside the settings file (SKYO_HOTASMAP_FILE overrides).
// Defaults = config\hotas.ini (Thrustmaster T.Flight Hotas X); an unknown joystick gets the same layout as far as it has those controls. An old hotas.ini the player edited is taken over once.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "ps2/skyo_hotas.hpp"
#include "vr_padmap.h"

namespace skyo {
namespace hotasmap {

inline bool enabled() { static const bool v = [] { const char *e = std::getenv("SKYO_HOTAS_MAP"); return !(e && e[0] == '0' && !e[1]); }(); return v; }
inline bool input_on() { const char *e = std::getenv("SKYO_HOTAS"); return e && *e && std::strcmp(e, "0") != 0; }   // the HOTAS input itself
constexpr const char *kTFlightGuid = "03006fe34f04000008b1000000000000";

// ---- the actions ------------------------------------------------------------------------------------------------------------------------------------------------------------
enum Act {   // the game's own in flight, then its menus; from kOurs on the port's extras (the same list as the gamepad page's, padmap::Act from kModifier)
    hRudL = 0, hRudR, hBrake, hGear, hAction, hThrUp, hThrDown, hCamera, hPause, hRadar, hInstr, hDUp, hDDown, hDLeft, hDRight, hCamUp, hCamDown, hCamLeft, hCamRight,
    hOk, hBack, hMCircle, hMSquare, hMUp, hMDown, hMLeft, hMRight,
    kOurs
};
constexpr int kActCount = kOurs + (padmap::kActCount - padmap::kModifier);
constexpr int kFlight = 1, kMenu = 2, kBoth = 3;
struct Def { const char *key, *label; int when; std::uint16_t word; };
inline Def def(int a) {
    static const Def d[kOurs] = {
        {"rudder_left", "RUDDER LEFT (L1)", 3, padmap::pL1}, {"rudder_right", "RUDDER RIGHT (R1)", 3, padmap::pR1}, {"air_brake", "AIR BRAKE (L1+R1)", 3, padmap::pL1 | padmap::pR1},
        {"landing_gear", "LANDING GEAR (TRIANGLE)", 3, padmap::pTri}, {"action", "ACTION BUTTON (CIRCLE)", 1, padmap::pCircle},
        {"throttle_up", "INCREASE THROTTLE (SQUARE)", 1, padmap::pSquare}, {"throttle_down", "LOWER THROTTLE (CROSS)", 1, padmap::pCross},
        {"camera", "CHANGE CAMERA (SELECT)", 3, padmap::pSelect}, {"pause", "PAUSE MENU (START)", 3, padmap::pStart},
        {"radar", "SHOW / HIDE RADAR (L2)", 3, padmap::pL2}, {"instruments", "SHOW / HIDE INSTRUMENTS (R2)", 3, padmap::pR2},
        {"dpad_up", "D-PAD UP", 1, padmap::pUp}, {"dpad_down", "D-PAD DOWN", 1, padmap::pDown}, {"dpad_left", "D-PAD LEFT", 1, padmap::pLeft}, {"dpad_right", "D-PAD RIGHT", 1, padmap::pRight},
        {"camera_up", "CAMERA UP (BUTTON)", 1, 0}, {"camera_down", "CAMERA DOWN (BUTTON)", 1, 0}, {"camera_left", "CAMERA LEFT (BUTTON)", 1, 0}, {"camera_right", "CAMERA RIGHT (BUTTON)", 1, 0},
        {"menu_confirm", "MENUS: CONFIRM (CROSS)", 2, padmap::pCross}, {"menu_back", "MENUS: BACK (TRIANGLE)", 2, padmap::pTri}, {"menu_circle", "MENUS: CIRCLE", 2, padmap::pCircle}, {"menu_square", "MENUS: SQUARE", 2, padmap::pSquare},
        {"menu_up", "MENUS: UP", 2, padmap::pUp}, {"menu_down", "MENUS: DOWN", 2, padmap::pDown}, {"menu_left", "MENUS: LEFT", 2, padmap::pLeft}, {"menu_right", "MENUS: RIGHT", 2, padmap::pRight},
    };
    if (a < kOurs) return d[a];
    const int p = padmap::kModifier + (a - kOurs);
    const std::uint16_t word = p == padmap::kModifier ? padmap::pL3 : p == padmap::kViewReset ? padmap::pR3 : p == padmap::kHorizon ? (padmap::pL3 | padmap::pLeft) : p == padmap::kPitch ? (padmap::pL3 | padmap::pRight)
                               : p == padmap::kSmooth ? (padmap::pL3 | padmap::pUp) : p == padmap::kPicture ? (padmap::pL3 | padmap::pDown) : 0;
    const int when = p == padmap::kHideParts || p == padmap::kHorizon || p == padmap::kPitch ? 1 : 3;
    return Def{padmap::def(p).key, padmap::def(p).label, when, word};
}
inline int ours(int pad_act) { return kOurs + pad_act - padmap::kModifier; }
inline int pad_act(int a) { return a < kOurs ? -1 : padmap::kModifier + (a - kOurs); }
inline bool shown(int a, bool flat) { return a < kOurs || padmap::shown(pad_act(a), flat); }

// ---- the controls of a joystick ---------------------------------------------------------------------------------------------------------------------------------------------
using Ctl = std::uint16_t;   // 0x1000 | button, 0x2000 | hat<<4 | dir (up right down left), 0x3000 | axis<<1 | (1 = positive)
inline Ctl btn(int windows_number) { return static_cast<Ctl>(0x1000 | (windows_number - 1)); }
inline Ctl hat(int h, int dir) { return static_cast<Ctl>(0x2000 | (h << 4) | dir); }
inline Ctl axb(int a, bool pos) { return static_cast<Ctl>(0x3000 | (a << 1) | (pos ? 1 : 0)); }
inline std::string ctl_file(Ctl c) {
    static const char *const d[4] = {"up", "right", "down", "left"};
    if ((c >> 12) == 1) return "b" + std::to_string((c & 0xFFF) + 1);
    if ((c >> 12) == 2) return "h" + std::to_string(((c >> 4) & 0xF) + 1) + d[c & 3];
    return "a" + std::to_string(((c & 0xFFF) >> 1) + 1) + ((c & 1) ? "+" : "-");
}
inline std::string ctl_name(Ctl c) {
    static const char *const d[4] = {"UP", "RIGHT", "DOWN", "LEFT"};
    if ((c >> 12) == 1) return "BTN " + std::to_string((c & 0xFFF) + 1);
    if ((c >> 12) == 2) return (((c >> 4) & 0xF) ? "HAT" + std::to_string(((c >> 4) & 0xF) + 1) + " " : std::string("HAT ")) + d[c & 3];
    return "AXIS " + std::to_string(((c & 0xFFF) >> 1) + 1) + ((c & 1) ? "+" : "-");
}
inline bool ctl_parse(const std::string &s, Ctl &out) {
    if (s.size() < 2) return false;
    char *e = nullptr;
    const long n = std::strtol(s.c_str() + 1, &e, 10);
    if (e == s.c_str() + 1 || n < 1) return false;
    const std::string t = e;
    if (s[0] == 'b' && t.empty() && n <= 128) { out = btn(static_cast<int>(n)); return true; }
    if (s[0] == 'h' && n <= 4) { for (int i = 0; i < 4; ++i) if (ctl_file(hat(static_cast<int>(n) - 1, i)) == s) { out = hat(static_cast<int>(n) - 1, i); return true; } return false; }
    if (s[0] == 'a' && n <= 16 && (t == "+" || t == "-")) { out = axb(static_cast<int>(n) - 1, t == "+"); return true; }
    return false;
}

struct Bind { Ctl c1 = 0, c2 = 0; int act = 0, when = 3; };   // c2 != 0: a combination of two controls of the same device
struct Profile { std::string id, name; bool by_name = false; std::vector<Bind> binds; };
enum Role { rRoll = 0, rPitch, rThrottle, rRudder, rCamX, rCamY, kRoles };
inline const char *role_key(int r) { static const char *const k[kRoles] = {"roll", "pitch", "throttle", "rudder", "camera_x", "camera_y"}; return k[r]; }
inline const char *role_label(int r) { static const char *const k[kRoles] = {"ROLL", "PITCH", "THROTTLE", "RUDDER (TWIST / PEDALS)", "CAMERA LEFT / RIGHT", "CAMERA UP / DOWN"}; return k[r]; }
struct Axis { bool set = false; std::string id; int axis = -1; bool inv = false; float dz = 0.05f; };   // set = false: the default (the first stick); id "" = that stick too
struct Map {
    Axis ax[kRoles];
    int thr_centred = 0, lag = 2;
    float twist_thr = 0.40f;
    std::vector<std::string> as_joystick;   // ids of game controllers used as joysticks
    std::vector<Profile> prof;
};

inline std::vector<Bind> default_binds() {
    std::vector<Bind> b;
    const auto add = [&](Ctl c, int act, int when) { b.push_back(Bind{c, 0, act, when}); };
    add(btn(1), hAction, 1), add(btn(1), hOk, 2), add(btn(2), hBrake, 3), add(btn(3), hGear, 3), add(btn(4), ours(padmap::kModifier), 3);
    add(btn(5), ours(padmap::kHorizon), 1), add(btn(6), ours(padmap::kPitch), 1), add(btn(7), ours(padmap::kRecentre), 3), add(btn(8), hCamera, 3);
    add(btn(9), hRadar, 3), add(btn(10), hInstr, 3), add(btn(11), ours(padmap::kQSave), 3), add(btn(11), ours(padmap::kQLoad), 3), add(btn(12), hPause, 3);
    for (int d = 0; d < 4; ++d) {
        static const int cam[4] = {hCamUp, hCamRight, hCamDown, hCamLeft}, menu[4] = {hMUp, hMRight, hMDown, hMLeft};
        add(hat(0, d), cam[d], 1), add(hat(0, d), menu[d], 2);
    }
    return b;
}
inline Axis default_axis(int role, int naxes) {
    static const int idx[kRoles] = {0, 1, 2, 3, -1, -1};
    Axis a;
    a.axis = idx[role] >= 0 && idx[role] < naxes ? idx[role] : -1;
    a.inv = role == rThrottle;
    a.dz = role == rThrottle ? 0.0f : role == rRudder ? 0.08f : 0.05f;
    return a;
}

// ---- the file -----------------------------------------------------------------------------------------------------------------------------------------------------------------
inline std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}
inline std::string lower(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32); return s; }
inline std::string binds_text(const std::vector<Bind> &binds) {
    static const char *const w[4] = {"", "flight", "menu", "both"};
    std::vector<std::pair<std::string, std::string>> lines;
    for (const Bind &b : binds) {
        const std::string k = ctl_file(b.c1) + (b.c2 ? "+" + ctl_file(b.c2) : std::string()), v = std::string(def(b.act).key) + "@" + w[b.when & 3];
        auto it = std::find_if(lines.begin(), lines.end(), [&](const std::pair<std::string, std::string> &l) { return l.first == k; });
        if (it == lines.end()) lines.push_back({k, v});
        else it->second += ", " + v;
    }
    std::sort(lines.begin(), lines.end());
    std::string s;
    for (const auto &l : lines) s += l.first + " = " + l.second + "\r\n";
    return s;
}
inline std::string to_text(const Map &m) {
    std::string s = "# Sky Odyssey VR: HOTAS / joystick bindings (PC OPTIONS > CONTROLS > HOTAS). Delete the file for the defaults (the old hotas.ini is then looked at again).\r\nversion = 1\r\n";
    char b[160];
    std::snprintf(b, sizeof b, "twist_threshold = %.2f\r\nthrottle_lag = %d\r\nthrottle_mode = %s\r\n", m.twist_thr, m.lag, m.thr_centred ? "centred" : "full");
    s += b;
    for (int r = 0; r < kRoles; ++r)
        if (m.ax[r].set) {
            std::snprintf(b, sizeof b, "%s = %s, %d, %d, %.3f\r\n", role_key(r), m.ax[r].id.empty() ? "first" : m.ax[r].id.c_str(), m.ax[r].axis + 1, m.ax[r].inv ? 1 : 0, m.ax[r].dz);
            s += b;
        }
    for (const std::string &id : m.as_joystick) s += "as_joystick = " + id + "\r\n";
    for (const Profile &p : m.prof) {
        s += "\r\n[device " + p.id + "]\r\nname = " + p.name + "\r\n";
        if (p.by_name) s += "match_name = 1\r\n";
        s += binds_text(p.binds);
    }
    return s;
}
// false = a line that cannot be used: the whole file counts as damaged
inline bool parse_text(const std::string &text, Map &m, std::string &why) {
    size_t at = 0;
    int line_no = 0;
    bool version = false;
    Profile *cur = nullptr;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string s = text.substr(at, e - at);
        at = e + 1, ++line_no;
        s = trim(s);
        if (s.empty() || s[0] == '#') continue;
        why = "line " + std::to_string(line_no);
        if (s[0] == '[') {
            if (s.compare(0, 8, "[device ") || s.back() != ']') return false;
            m.prof.push_back(Profile{});
            cur = &m.prof.back(), cur->id = trim(s.substr(8, s.size() - 9));
            continue;
        }
        const size_t eq = s.find('=');
        if (eq == std::string::npos) return false;
        const std::string k = trim(s.substr(0, eq)), v = trim(s.substr(eq + 1));
        if (cur) {
            if (k == "name") { cur->name = v; continue; }
            if (k == "match_name") { cur->by_name = v == "1"; continue; }
            Bind b;
            const size_t plus = k.find('+', 2);   // ("a5+" ends in a plus of its own)
            const bool axis_key = k[0] == 'a';
            const size_t split = axis_key ? (k.size() > 3 ? k.find('+', k.find_first_of("+-") + 1) : std::string::npos) : plus;
            if (!ctl_parse(k.substr(0, split), b.c1) || (split != std::string::npos && !ctl_parse(k.substr(split + 1), b.c2))) return false;
            size_t p = 0;
            while (p < v.size()) {
                size_t c = v.find(',', p);
                if (c == std::string::npos) c = v.size();
                const std::string t = trim(v.substr(p, c - p));
                p = c + 1;
                const size_t amp = t.find('@');
                if (amp == std::string::npos) return false;
                const std::string a = t.substr(0, amp), w = t.substr(amp + 1);
                b.act = -1;
                for (int i = 0; i < kActCount; ++i) if (a == def(i).key) b.act = i;
                b.when = w == "flight" ? 1 : w == "menu" ? 2 : w == "both" ? 3 : 0;
                if (b.act < 0 || !b.when) return false;
                cur->binds.push_back(b);
            }
            continue;
        }
        if (k == "version") { if (v != "1") return false; version = true; }
        else if (k == "twist_threshold") m.twist_thr = std::strtof(v.c_str(), nullptr);
        else if (k == "throttle_lag") m.lag = std::max(0, std::min(6, std::atoi(v.c_str())));
        else if (k == "throttle_mode") { if (v != "full" && v != "centred") return false; m.thr_centred = v == "centred"; }
        else if (k == "as_joystick") m.as_joystick.push_back(v);
        else {
            int r = -1;
            for (int i = 0; i < kRoles; ++i) if (k == role_key(i)) r = i;
            if (r < 0) return false;
            const size_t c3 = v.rfind(','), c2 = c3 == std::string::npos || !c3 ? std::string::npos : v.rfind(',', c3 - 1), c1 = c2 == std::string::npos || !c2 ? std::string::npos : v.rfind(',', c2 - 1);
            if (c1 == std::string::npos) return false;
            Axis a;
            a.set = true, a.id = trim(v.substr(0, c1));
            if (a.id == "first") a.id.clear();
            a.axis = std::atoi(v.c_str() + c1 + 1) - 1, a.inv = std::atoi(v.c_str() + c2 + 1) != 0, a.dz = std::strtof(v.c_str() + c3 + 1, nullptr);
            if (a.axis < -1 || a.axis > 15 || !(a.dz >= 0.0f && a.dz <= 0.9f)) return false;
            m.ax[r] = a;
        }
    }
    if (!version) { why = "no 'version = 1' line"; return false; }
    return true;
}

// ---- the old hotas.ini (the same words as host\window.cpp hotas_load) -----------------------------------------------------------------------------------------------------
inline bool old_name(const std::string &n, int &flight, int &menu) {
    struct N { const char *n; int f, m; };
    static const N t[] = {{"select", hCamera, hCamera}, {"start", hPause, hPause}, {"up", hDUp, hMUp}, {"right", hDRight, hMRight}, {"down", hDDown, hMDown}, {"left", hDLeft, hMLeft},
                          {"l2", hRadar, hRadar}, {"r2", hInstr, hInstr}, {"l1", hRudL, hRudL}, {"r1", hRudR, hRudR}, {"triangle", hGear, hGear}, {"gear", hGear, hGear},
                          {"circle", hAction, hMCircle}, {"cross", hThrDown, hOk}, {"square", hThrUp, hMSquare}, {"airbrake", hBrake, hBrake}};
    flight = menu = -1;
    if (n == "none") return true;
    for (const N &x : t) if (n == x.n) { flight = x.f, menu = x.m; return true; }
    const int p = n == "l3" ? padmap::kModifier : n == "r3" ? padmap::kViewReset : n == "horizon_lock" ? padmap::kHorizon : n == "pitch_lock" ? padmap::kPitch : -1;
    if (p < 0) return false;
    flight = menu = ours(p);
    return true;
}
inline void add_pair(std::vector<Bind> &b, Ctl c, int f, int m) {
    if (f >= 0 && f == m) { b.push_back(Bind{c, 0, f, 3}); return; }
    if (f >= 0) b.push_back(Bind{c, 0, f, 1});
    if (m >= 0) b.push_back(Bind{c, 0, m, 2});
}
// the old file as a Map (its device in one profile, found by GUID or by name as before)
inline Map import_old(const std::string &text, int quick_ok) {
    Map m;
    Profile p;
    p.id = kTFlightGuid, p.name = "T.Flight Hotas X", p.by_name = true;
    Axis ax[kRoles];
    for (int r = 0; r < kRoles; ++r) ax[r] = default_axis(r, 16);
    int rocker = -1, rneg[2] = {-1, -1}, rpos[2] = {-1, -1};
    int hname[4][2] = {{hDUp, hMUp}, {hDRight, hMRight}, {hDDown, hMDown}, {hDLeft, hMLeft}};
    bool rs_f = true, rs_m = false;
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string s = text.substr(at, e - at);
        at = e + 1;
        const size_t h = s.find('#');
        if (h != std::string::npos) s.erase(h);
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = lower(trim(s.substr(0, eq))), v = lower(trim(s.substr(eq + 1))), raw = trim(s.substr(eq + 1));
        const auto axis = [&](int role) {
            if (v == "off" || v == "none") { ax[role].axis = -1; return; }
            char *end = nullptr;
            const long i = std::strtol(v.c_str(), &end, 10);
            if (end == v.c_str() || i < 0 || i > 15) return;
            ax[role].axis = static_cast<int>(i), ax[role].inv = v.find("invert") != std::string::npos;
            const size_t d = v.find("dz=");
            if (d != std::string::npos) ax[role].dz = std::strtof(v.c_str() + d + 3, nullptr);
        };
        int f = -1, mn = -1;
        if (k == "device_name") p.name = raw;
        else if (k == "device_guid") p.id = v;
        else if (k == "stick_x") axis(rRoll);
        else if (k == "stick_y") axis(rPitch);
        else if (k == "throttle") axis(rThrottle);
        else if (k == "twist") axis(rRudder);
        else if (k == "rocker") { if (v != "off" && v != "none") rocker = std::atoi(v.c_str()); }
        else if (k == "twist_threshold") m.twist_thr = std::strtof(v.c_str(), nullptr);
        else if (k == "throttle_lag") m.lag = std::max(0, std::min(6, std::atoi(v.c_str())));
        else if (k == "rocker_neg") { if (old_name(v, f, mn)) rneg[0] = f, rneg[1] = mn; }
        else if (k == "rocker_pos") { if (old_name(v, f, mn)) rpos[0] = f, rpos[1] = mn; }
        else if (k.rfind("button", 0) == 0) {
            const int n = std::atoi(k.c_str() + 6);
            if (n < 1 || n > 32) continue;
            std::vector<Bind> nb;
            bool ok = true;
            if (v == "quick") {
                if (quick_ok) nb.push_back(Bind{btn(n), 0, ours(padmap::kQSave), 3}), nb.push_back(Bind{btn(n), 0, ours(padmap::kQLoad), 3});
                else nb.push_back(Bind{btn(n), 0, hCamera, 3});
            } else if (v == "recentre") nb.push_back(Bind{btn(n), 0, ours(padmap::kRecentre), 3});
            else if (v == "circle_flight_cross_menu") add_pair(nb, btn(n), hAction, hOk);
            else if (v.rfind("flight:", 0) == 0) {
                const size_t mp = v.find("menu:");
                int f2 = -1, m2 = -1;
                ok = mp != std::string::npos && old_name(trim(v.substr(7, mp - 7)), f, mn) && old_name(trim(v.substr(mp + 5)), f2, m2);
                if (ok) add_pair(nb, btn(n), f, m2);
            } else { ok = old_name(v, f, mn); if (ok) add_pair(nb, btn(n), f, mn); }
            if (!ok) continue;
            p.binds.erase(std::remove_if(p.binds.begin(), p.binds.end(), [&](const Bind &b) { return b.c1 == btn(n); }), p.binds.end());
            p.binds.insert(p.binds.end(), nb.begin(), nb.end());
        } else if (k == "hat") {
            const auto rs = [](const std::string &t) { return t == "rightstick" || t == "right_stick" || t == "rs"; };
            const size_t mp = v.find("menu:");
            if (v.rfind("flight:", 0) == 0 && mp != std::string::npos) rs_f = rs(trim(v.substr(7, mp - 7))), rs_m = rs(trim(v.substr(mp + 5)));
            else rs_f = rs_m = rs(v);
        } else if (k == "hat_up" || k == "hat_right" || k == "hat_down" || k == "hat_left") {
            const int d = k == "hat_up" ? 0 : k == "hat_right" ? 1 : k == "hat_down" ? 2 : 3;
            if (old_name(v, f, mn)) hname[d][0] = f, hname[d][1] = mn;
        }
    }
    static const int cam[4] = {hCamUp, hCamRight, hCamDown, hCamLeft};
    for (int d = 0; d < 4; ++d) add_pair(p.binds, hat(0, d), rs_f ? cam[d] : hname[d][0], rs_m ? cam[d] : hname[d][1]);
    if (rocker >= 0) add_pair(p.binds, axb(rocker, false), rneg[0], rneg[1]), add_pair(p.binds, axb(rocker, true), rpos[0], rpos[1]);
    for (int r = 0; r < kRoles; ++r) {
        const Axis d = default_axis(r, 16);
        if (ax[r].axis != d.axis || ax[r].inv != d.inv || (r != rThrottle && ax[r].dz != d.dz)) m.ax[r] = ax[r], m.ax[r].set = true, m.ax[r].id = p.id;
        if (m.ax[r].set && r == rThrottle) m.ax[r].dz = 0.0f;
    }
    const bool same_dev = lower(p.id) == kTFlightGuid && p.name == "T.Flight Hotas X";
    if (binds_text(p.binds) != binds_text(default_binds()) || !same_dev) m.prof.push_back(p);
    return m;
}
inline bool is_stock(const Map &m) {
    Map d;
    return to_text(m) == to_text(d);
}

// ---- the live state -----------------------------------------------------------------------------------------------------------------------------------------------------------
struct Dev {
    SkyoJoy j{};
    std::string id;          // j.id, "#2", "#3" ... for further devices of the same id (by the order SDL lists them: identical models cannot be told apart for certain)
    bool used = true;        // false: a game controller left to the gamepad page
};
struct Held { std::string id; Ctl c; bool operator==(const Held &o) const { return c == o.c && id == o.id; } };
enum CapState { kCapOff = 0, kCapButton, kCapAxis, kCapDrain };
enum CapEnd { kEndNone = 0, kEndTaken, kEndCancel, kEndTimeout, kEndGone };
struct Live {
    std::mutex m;
    Map map;
    std::string path;
    bool loaded = false;
    std::vector<Dev> dev;
    float role_value[kRoles] = {};   // for the page
    std::uint64_t version = 1;       // devices or bindings changed
    // capture
    int cap = kCapOff, cap_what = -1, cap_end = kEndNone;
    std::vector<Held> base, acc, drain;
    std::string res_id;
    Ctl res_c1 = 0, res_c2 = 0;
    int res_axis = -1;
    std::vector<std::pair<std::string, std::vector<int>>> rest;
    std::uint32_t since = 0, moved_at = 0, b_since = 0;
    // tap / hold of a control with quick save and quick load
    bool q_prev = false, q_fired = false, q_hinted = false;
    std::uint32_t q_at = 0;
    bool s_prev = false, l_prev = false, l_fired = false, r_prev = false;
    std::uint32_t l_at = 0;
};
inline Live &live() { static Live l; return l; }
constexpr std::uint32_t kCaptureMs = 5000;

inline std::string read_file(const std::string &path, bool &there) {
    std::string text;
    std::FILE *f = std::fopen(path.c_str(), "rb");
    there = f != nullptr;
    if (!f) return text;
    char buf[1024];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && text.size() < 65536) text.append(buf, n);
    std::fclose(f);
    return text;
}
inline bool save_locked(Live &l) {
    if (l.path.empty()) return false;
    const std::string tmp = l.path + ".tmp", text = to_text(l.map);
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "[skyo-hotasmap] cannot write %s\n", tmp.c_str()); return false; }
    bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size() && std::fflush(f) == 0;
    std::fclose(f);
    if (ok) { std::remove(l.path.c_str()); ok = std::rename(tmp.c_str(), l.path.c_str()) == 0; }
    std::fprintf(stderr, "[skyo-hotasmap] %s %s\n", ok ? "saved to" : "could NOT save to", l.path.c_str());
    return ok;
}
// once, on the first pass of the window thread. path = the player's file; game_dir = this build's game folder (old hotas.ini there and in its sister folder)
inline void load(const std::string &path, const std::string &game_dir, const std::string &ini_override, int quick_ok) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    if (l.loaded) return;
    l.loaded = true, l.path = path;
    bool there = false;
    const std::string text = path.empty() ? std::string() : read_file(path, there);
    if (there) {
        Map m;
        std::string why;
        if (!parse_text(text, m, why)) { std::fprintf(stderr, "[skyo-hotasmap] SKYO_HOTAS_MAP on: %s is damaged (%s): default bindings (the file is replaced at the next change)\n", path.c_str(), why.c_str()); return; }
        l.map = m;
        std::fprintf(stderr, "[skyo-hotasmap] SKYO_HOTAS_MAP on: %s read: %zu device(s) with their own buttons\n", path.c_str(), m.prof.size());
        return;
    }
    // no file yet: an old hotas.ini the player changed is taken over once. The VR copy wins over the flat one. The originals are only read.
    std::vector<std::string> from;
    const size_t sl = path.find_last_of("\\/");
    const std::string saves = sl == std::string::npos ? std::string() : path.substr(0, sl + 1);
    if (!ini_override.empty()) from = {ini_override};
    else {
        from = {saves + "hotas_import_vr.ini", saves + "hotas_import_flat.ini"};
        if (!game_dir.empty()) from.insert(from.end(), {game_dir + "/../skyo_beta/hotas.ini", game_dir + "/../skyo_flat_beta/hotas.ini", game_dir + "/hotas.ini"});
    }
    std::string first_name, first_text;
    for (const std::string &p : from) {
        bool have = false;
        const std::string t = read_file(p, have);
        if (!have) continue;
        const Map m = import_old(t, quick_ok);
        if (is_stock(m)) continue;
        if (first_name.empty()) { l.map = m, first_name = p, first_text = to_text(m); std::fprintf(stderr, "[skyo-hotasmap] taken over once from the edited %s (the file itself is not changed)\n", p.c_str()); }
        else if (to_text(m) != first_text) std::fprintf(stderr, "[skyo-hotasmap] %s is edited too and differs: %s was used (the VR copy comes first), both files are kept\n", p.c_str(), first_name.c_str());
    }
    std::fprintf(stderr, "[skyo-hotasmap] SKYO_HOTAS_MAP on: %s not there: %s\n", path.c_str(), first_name.empty() ? "default bindings" : "made from the old hotas.ini");
    if (!path.empty()) save_locked(l);
}
inline void changed_locked(Live &l) { ++l.version; save_locked(l); }

inline const Profile *profile_of(const Map &m, const Dev &d) {
    for (const Profile &p : m.prof) if (p.id == d.id) return &p;
    for (const Profile &p : m.prof) if (p.by_name && !p.name.empty() && lower(d.j.name).find(lower(p.name)) != std::string::npos) return &p;
    return nullptr;
}
inline std::vector<Bind> binds_of(const Map &m, const Dev &d) { const Profile *p = profile_of(m, d); return p ? p->binds : default_binds(); }
inline Profile &own_profile(Map &m, const Dev &d) {
    for (Profile &p : m.prof) if (p.id == d.id) return p;
    Profile n;
    if (const Profile *p = profile_of(m, d)) n.binds = p->binds;
    else n.binds = default_binds();
    n.id = d.id, n.name = d.j.name;
    m.prof.push_back(n);
    return m.prof.back();
}
inline int primary(const std::vector<Dev> &dev) {
    for (size_t i = 0; i < dev.size(); ++i) if (dev[i].used && (dev[i].id == kTFlightGuid || std::strstr(dev[i].j.name, "T.Flight Hotas X"))) return static_cast<int>(i);
    for (size_t i = 0; i < dev.size(); ++i) if (dev[i].used && dev[i].j.naxes >= 2) return static_cast<int>(i);
    for (size_t i = 0; i < dev.size(); ++i) if (dev[i].used) return static_cast<int>(i);
    return -1;
}
// the axis of a role as it works now: dev = -1 when the device is not there
inline Axis resolve(const Map &m, const std::vector<Dev> &dev, int role, int &di) {
    di = -1;
    Axis a = m.ax[role];
    const int p = primary(dev);
    if (!a.set) {
        a = default_axis(role, p >= 0 ? dev[static_cast<size_t>(p)].j.naxes : 0);
        di = a.axis >= 0 ? p : -1;
        return a;
    }
    if (a.axis < 0) return a;
    if (a.id.empty()) di = p;
    else
        for (size_t i = 0; i < dev.size(); ++i) if (dev[i].used && (dev[i].id == a.id || (a.id == kTFlightGuid && std::strstr(dev[i].j.name, "T.Flight Hotas X")))) { di = static_cast<int>(i); break; }
    if (di >= 0 && a.axis >= dev[static_cast<size_t>(di)].j.naxes) di = -1;
    return a;
}
inline float value(const Dev &d, int axis, bool inv, float dz) {   // -1..1 after invert and dead zone (the host's old formula)
    float v = std::max(-1.0f, std::min(1.0f, d.j.axis[axis] / 32767.0f));
    if (inv) v = -v;
    const float mg = std::fabs(v);
    if (mg <= dz) return 0.0f;
    return (v < 0 ? -1.0f : 1.0f) * std::min(1.0f, (mg - dz) / (1.0f - dz));
}
inline bool down(const Dev &d, Ctl c) {
    const int type = c >> 12, n = c & 0xFFF;
    if (type == 1) return n < d.j.nbuttons && n < 128 && d.j.button[n];
    if (type == 2) { const int h = n >> 4; return h < d.j.nhats && h < 4 && (d.j.hat[h] & (1 << (n & 3))); }   // SDL_HAT_UP 1, RIGHT 2, DOWN 4, LEFT 8
    const int a = n >> 1;
    if (a >= d.j.naxes || a >= 16) return false;
    const float v = value(d, a, false, 0.05f);
    return (n & 1) ? v > 0.5f : v < -0.5f;
}
inline std::vector<Held> held_controls(const std::vector<Dev> &dev) {   // buttons and hat directions (what a capture takes)
    std::vector<Held> r;
    for (const Dev &d : dev) {
        if (!d.used) continue;
        for (int i = 0; i < d.j.nbuttons && i < 128; ++i) if (d.j.button[i]) r.push_back({d.id, static_cast<Ctl>(0x1000 | i)});
        for (int h = 0; h < d.j.nhats && h < 4; ++h) for (int k = 0; k < 4; ++k) if (d.j.hat[h] & (1 << k)) r.push_back({d.id, hat(h, k)});
    }
    return r;
}
inline bool has(const std::vector<Held> &v, const Held &x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// ---- capture ------------------------------------------------------------------------------------------------------------------------------------------------------------------
inline void capture_begin(bool axis, int what) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    l.cap = axis ? kCapAxis : kCapButton, l.cap_what = what, l.cap_end = kEndNone, l.base = held_controls(l.dev), l.acc.clear(), l.rest.clear(), l.since = 0, l.moved_at = 0, l.b_since = 0, l.res_axis = -1, l.res_c1 = l.res_c2 = 0, l.res_id.clear();
    std::fprintf(stderr, "[skyo-hotasmap] capture: waiting for %s for %s\n", axis ? "an axis to move" : "a button or hat", axis ? role_key(what) : def(what).key);
}
inline bool capturing() { Live &l = live(); std::lock_guard<std::mutex> g(l.m); return l.cap == kCapButton || l.cap == kCapAxis; }
inline int capture_take() { Live &l = live(); std::lock_guard<std::mutex> g(l.m); const int e = l.cap_end; l.cap_end = kEndNone; return e; }
inline void capture_abort() { Live &l = live(); std::lock_guard<std::mutex> g(l.m); if (l.cap == kCapButton || l.cap == kCapAxis) l.cap = kCapDrain, l.cap_end = kEndCancel; }
inline void capture_end_locked(Live &l, int how) {
    l.cap_end = how, l.cap = kCapDrain;
    std::fprintf(stderr, "[skyo-hotasmap] capture: %s\n", how == kEndTaken ? (l.res_axis >= 0 ? ("took axis " + std::to_string(l.res_axis + 1) + " of " + l.res_id).c_str() : ("took " + ctl_file(l.res_c1) + (l.res_c2 ? "+" + ctl_file(l.res_c2) : "") + " of " + l.res_id).c_str()) : how == kEndCancel ? "cancelled" : "timed out");
}
// once per pass, after the devices are known. cancel = Esc, or the gamepad's B held for a second. True = the game and the menu get nothing from any device.
inline bool capture_step(bool esc, bool pad_b, std::uint32_t ms) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    if (l.cap == kCapOff) return false;
    const std::vector<Held> now = held_controls(l.dev);
    if (l.cap == kCapDrain) {
        bool still = esc || pad_b;
        for (const Held &h : now) if (has(l.acc, h)) still = true;
        if (!still) l.cap = kCapOff;
        return true;
    }
    if (!l.since) l.since = ms ? ms : 1;
    if (!pad_b) l.b_since = 0;
    else if (!l.b_since) l.b_since = ms ? ms : 1;
    if (esc || (l.b_since && ms - l.b_since >= 1000)) { capture_end_locked(l, kEndCancel); return true; }
    if (l.cap == kCapAxis) {
        float best = 0.0f;
        const Dev *bd = nullptr;
        int ba = -1;
        for (const Dev &d : l.dev) {
            if (!d.used) continue;
            auto it = std::find_if(l.rest.begin(), l.rest.end(), [&](const std::pair<std::string, std::vector<int>> &r) { return r.first == d.id; });
            if (it == l.rest.end()) {   // its resting values, and (second half) the largest movement so far
                std::vector<int> v(32, 0);
                for (int a = 0; a < d.j.naxes && a < 16; ++a) v[static_cast<size_t>(a)] = d.j.axis[a];
                l.rest.push_back({d.id, v});
                continue;
            }
            for (int a = 0; a < d.j.naxes && a < 16; ++a) {
                int &mx = it->second[static_cast<size_t>(16 + a)];
                mx = std::max(mx, std::abs(d.j.axis[a] - it->second[static_cast<size_t>(a)]));
                if (mx > best) best = static_cast<float>(mx), bd = &d, ba = a;
            }
        }
        if (best > 20000.0f && !l.moved_at) l.moved_at = ms ? ms : 1;
        if (l.moved_at && ms - l.moved_at >= 800 && bd) { l.res_id = bd->id, l.res_axis = ba; capture_end_locked(l, kEndTaken); return true; }
        if (!l.moved_at && ms - l.since >= kCaptureMs) capture_end_locked(l, kEndTimeout);
        return true;
    }
    l.base.erase(std::remove_if(l.base.begin(), l.base.end(), [&](const Held &h) { return !has(now, h); }), l.base.end());   // held since the start: ignored until let go (a switch that stays on never counts)
    bool any = false;
    for (const Held &h : now) {
        if (has(l.base, h)) continue;
        any = true;
        if (!has(l.acc, h) && l.acc.size() < 2 && (l.acc.empty() || l.acc[0].id == h.id)) l.acc.push_back(h), l.since = ms ? ms : 1;
    }
    if (!any && !l.acc.empty()) {
        l.res_id = l.acc[0].id, l.res_c1 = l.acc[0].c, l.res_c2 = l.acc.size() > 1 ? l.acc[1].c : 0;
        if (l.res_c2 && l.res_c2 < l.res_c1) std::swap(l.res_c1, l.res_c2);
        capture_end_locked(l, kEndTaken);
    } else if (ms - l.since >= kCaptureMs) capture_end_locked(l, kEndTimeout);
    return true;
}

// ---- changing bindings --------------------------------------------------------------------------------------------------------------------------------------------------------
inline std::string dev_tag(const std::vector<Dev> &dev, const std::string &id) {
    if (dev.size() < 2) return std::string();
    for (size_t i = 0; i < dev.size(); ++i) if (dev[i].id == id) return "D" + std::to_string(i + 1) + " ";
    return std::string();
}
inline std::string action_text_locked(const Live &l, const Map &m, int act) {
    std::string s;
    for (const Dev &d : l.dev) {
        if (!d.used) continue;
        std::vector<std::string> seen;
        for (const Bind &b : binds_of(m, d)) {
            if (b.act != act) continue;
            const bool there = (b.c1 >> 12) == 1 ? (b.c1 & 0xFFF) < d.j.nbuttons : (b.c1 >> 12) == 2 ? ((b.c1 >> 4) & 0xF) < d.j.nhats : ((b.c1 & 0xFFF) >> 1) < d.j.naxes;
            if (!there) continue;
            const std::string t = dev_tag(l.dev, d.id) + ctl_name(b.c1) + (b.c2 ? " + " + ctl_name(b.c2) : std::string());
            if (std::find(seen.begin(), seen.end(), t) != seen.end()) continue;
            seen.push_back(t);
            s += (s.empty() ? "" : ", ") + t;
        }
    }
    return s.empty() ? "NONE" : s;
}
// B195: a MENUS row also names the controls of other actions that send the same PS2 button on menu screens (button 3, LANDING GEAR, is Triangle there too and goes back)
inline std::string shown_text_locked(const Live &l, const Map &m, int act) {
    std::string s = action_text_locked(l, m, act);
    if (act < hOk || act > hMRight) return s;
    for (const Dev &d : l.dev) {
        if (!d.used) continue;
        for (const Bind &b : binds_of(m, d)) {
            if (b.act == act || !(b.when & kMenu) || def(b.act).word != def(act).word) continue;
            const bool there = (b.c1 >> 12) == 1 ? (b.c1 & 0xFFF) < d.j.nbuttons : (b.c1 >> 12) == 2 ? ((b.c1 >> 4) & 0xF) < d.j.nhats : ((b.c1 & 0xFFF) >> 1) < d.j.naxes;
            if (!there) continue;
            const std::string t = dev_tag(l.dev, d.id) + ctl_name(b.c1) + (b.c2 ? " + " + ctl_name(b.c2) : std::string());
            if (s == "NONE") s = t;
            else if ((", " + s + ",").find(", " + t + ",") == std::string::npos) s += ", " + t;
        }
    }
    return s;
}
// a pair that may share a control: quick save (tap) and quick load (hold)
inline bool share(int a, int b) { const int s = ours(padmap::kQSave), q = ours(padmap::kQLoad); return (a == s && b == q) || (a == q && b == s); }
// give action `act` the control c1 (+ c2) of device `id` (c1 = 0: clear). Whatever used it in the same situation (flight / menus) gets the action's old control.
inline std::string assign_locked(Live &l, int act, const std::string &id, Ctl c1, Ctl c2) {
    const Dev *target = nullptr;
    for (const Dev &d : l.dev) if (d.id == id) target = &d;
    if (c1 && !target) return "THAT DEVICE IS GONE: NOT CHANGED.";
    if (c2 && act < kOurs) return "NOT CHANGED: THE GAME'S OWN ACTIONS TAKE ONE BUTTON.";
    std::string old_id;
    Bind old;
    for (const Dev &d : l.dev) {
        if (!d.used) continue;
        Profile &p = own_profile(l.map, d);
        for (const Bind &b : p.binds) if (b.act == act && (old_id.empty() || d.id == id)) old = b, old_id = d.id;
        p.binds.erase(std::remove_if(p.binds.begin(), p.binds.end(), [&](const Bind &b) { return b.act == act; }), p.binds.end());
    }
    if (!c1) return "CLEARED.";
    const int when = def(act).when;
    std::vector<Bind> moved;
    std::string swapped;
    {
        Profile &p = own_profile(l.map, *target);
        for (auto it = p.binds.begin(); it != p.binds.end();) {
            if (it->c1 == c1 && it->c2 == c2 && (it->when & when) && !share(act, it->act)) {
                if (swapped.find(def(it->act).label) == std::string::npos) swapped += std::string(swapped.empty() ? "" : ", ") + def(it->act).label;
                moved.push_back(*it), it = p.binds.erase(it);
            } else ++it;
        }
        p.binds.push_back(Bind{c1, c2, act, when});
    }
    if (!old_id.empty() && !moved.empty())
        for (const Dev &d : l.dev)
            if (d.id == old_id && d.used) {
                Profile &p = own_profile(l.map, d);
                for (Bind b : moved) b.c1 = old.c1, b.c2 = old.c2, p.binds.push_back(b);
            }
    if (swapped.empty()) return "SET TO " + ctl_name(c1) + (c2 ? " + " + ctl_name(c2) : std::string()) + ".";
    return old_id.empty() ? "TAKEN FROM: " + swapped : "SWAPPED WITH: " + swapped;
}
inline std::string set_binding(int act, const std::string &id, Ctl c1, Ctl c2) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    const std::string msg = assign_locked(l, act, id, c1, c2);
    std::fprintf(stderr, "[skyo-hotasmap] %s <- %s%s%s: %s\n", def(act).key, c1 ? ctl_file(c1).c_str() : "none", c2 ? "+" : "", c2 ? ctl_file(c2).c_str() : "", msg.c_str());
    if (msg.compare(0, 4, "NOT ") && msg.compare(0, 5, "THAT ")) changed_locked(l);
    return msg;
}
inline Axis &edit_axis_locked(Live &l, int role) {
    Axis &a = l.map.ax[role];
    if (!a.set) {
        int di;
        const Axis r = resolve(l.map, l.dev, role, di);
        a = r, a.set = true;
        a.id = di >= 0 ? l.dev[static_cast<size_t>(di)].id : std::string();
    }
    return a;
}
// what: 0 assign (id, axis), 1 invert, 2 dead zone (dir), 3 clear, 4 throttle mode
inline void set_axis(int role, int what, const std::string &id, int axis, int dir) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    if (what == 4) l.map.thr_centred ^= 1;
    else {
        Axis &a = edit_axis_locked(l, role);
        if (what == 0) a.id = id, a.axis = axis;
        else if (what == 1) a.inv = !a.inv;
        else if (what == 2) a.dz = std::max(0, std::min(25, static_cast<int>(a.dz * 50.0f + 0.5f) + (dir < 0 ? -1 : 1))) / 50.0f;
        else a.axis = -1;
    }
    const Axis &a = l.map.ax[role];
    std::fprintf(stderr, "[skyo-hotasmap] axis %s: axis %d of %s, invert %d, dead zone %.2f, throttle %s\n", role_key(role), a.axis + 1, a.id.c_str(), a.inv ? 1 : 0, a.dz, l.map.thr_centred ? "centred" : "full range");
    changed_locked(l);
}
inline void toggle_as_joystick(const std::string &id) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    auto it = std::find(l.map.as_joystick.begin(), l.map.as_joystick.end(), id);
    if (it == l.map.as_joystick.end()) l.map.as_joystick.push_back(id);
    else l.map.as_joystick.erase(it);
    std::fprintf(stderr, "[skyo-hotasmap] %s: treat as joystick %s\n", id.c_str(), std::count(l.map.as_joystick.begin(), l.map.as_joystick.end(), id) ? "ON" : "OFF");
    for (Dev &d : l.dev) d.used = !d.j.controller || std::count(l.map.as_joystick.begin(), l.map.as_joystick.end(), d.id) > 0;
    changed_locked(l);
}
inline void reset_all() {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    l.map = Map();
    for (Dev &d : l.dev) d.used = !d.j.controller;
    std::fprintf(stderr, "[skyo-hotasmap] HOTAS bindings back to the defaults\n");
    changed_locked(l);
}

// ---- what the joysticks send (once per pass of the window thread) ---------------------------------------------------------------------------------------------------------------
inline void set_devices_locked(Live &l, const SkyoHotasIn &in) {
    std::vector<Dev> dev;
    for (int i = 0; i < in.n && i < 8; ++i) {
        Dev d;
        d.j = in.dev[i];
        d.id = d.j.id;
        int same = 0;
        for (const Dev &o : dev) same += std::strcmp(o.j.id, d.j.id) == 0;
        if (same) d.id += "#" + std::to_string(same + 1);
        d.used = !d.j.controller || std::count(l.map.as_joystick.begin(), l.map.as_joystick.end(), d.id) > 0;
        dev.push_back(d);
    }
    bool same = dev.size() == l.dev.size();
    for (size_t i = 0; same && i < dev.size(); ++i) same = dev[i].id == l.dev[i].id && dev[i].used == l.dev[i].used;
    l.dev.swap(dev);
    if (same) return;
    ++l.version;
    std::fprintf(stderr, "[skyo-hotasmap] devices: %zu\n", l.dev.size());
    for (size_t i = 0; i < l.dev.size(); ++i) std::fprintf(stderr, "[skyo-hotasmap]   D%zu \"%s\" %s: %d axes, %d buttons, %d hats%s\n", i + 1, l.dev[i].j.name, l.dev[i].id.c_str(), l.dev[i].j.naxes, l.dev[i].j.nbuttons, l.dev[i].j.nhats, l.dev[i].used ? "" : " (game controller: the gamepad page's)");
}
// menu_open: PC OPTIONS is up (no extras; the menu reads the pad word). Returns the extras held on their own controls as a padmap::Act bit mask.
inline std::uint64_t eval(const SkyoHotasIn &in, SkyoHotasOut &o, bool menu_open) {
    Live &l = live();
    std::lock_guard<std::mutex> g(l.m);
    o = SkyoHotasOut{};
    o.rx = o.ry = 0x80, o.lever = -1.0f, o.twist_thr = l.map.twist_thr, o.lag = l.map.lag;
    set_devices_locked(l, in);
    for (size_t i = 0; i < l.dev.size(); ++i) if (l.dev[i].used && l.dev[i].j.controller) o.treated |= 1u << i;
    const std::vector<Held> now = held_controls(l.dev);
    l.drain.erase(std::remove_if(l.drain.begin(), l.drain.end(), [&](const Held &h) { return !has(now, h); }), l.drain.end());
    const bool cap = l.cap != kCapOff;
    if (cap) l.drain = now;   // what is down while (and as) a capture ends does nothing until it is let go
    const int when = in.in_flight ? kFlight : kMenu;
    bool on[kActCount] = {};
    int cam_x = 0, cam_y = 0;
    for (const Dev &d : l.dev) {
        if (!d.used || cap) continue;
        const std::vector<Bind> binds = binds_of(l.map, d);
        const auto live_down = [&](Ctl c) { return down(d, c) && !has(l.drain, Held{d.id, c}); };
        std::vector<Ctl> eaten;
        for (const Bind &b : binds) if (b.c2 && (b.when & when) && live_down(b.c1) && live_down(b.c2)) on[b.act] = true, eaten.push_back(b.c1), eaten.push_back(b.c2);
        for (const Bind &b : binds) if (!b.c2 && (b.when & when) && live_down(b.c1) && std::find(eaten.begin(), eaten.end(), b.c1) == eaten.end()) on[b.act] = true;
    }
    std::uint64_t extras = 0;
    const int sq = ours(padmap::kQSave), lq = ours(padmap::kQLoad);
    for (int a = 0; a < kActCount; ++a) {
        if (!on[a]) continue;
        o.add |= def(a).word;
        const int p = pad_act(a);
        if (a == hCamUp) cam_y -= 1;
        if (a == hCamDown) cam_y += 1;
        if (a == hCamLeft) cam_x -= 1;
        if (a == hCamRight) cam_x += 1;
        if (p >= 0 && padmap::host_action(p)) o.host |= p == padmap::kQuickMenu ? 1u : p == padmap::kReport ? 2u : p == padmap::kFullScreen ? 4u : 8u;
        else if (p >= 0 && !def(a).word && a != sq && a != lq && p != padmap::kRecentre && !menu_open) extras |= 1ull << p;
    }
    // quick save / load: both on = a tap saves, held 0.5 s loads (B101); save alone = on the press; load alone = held 0.5 s
    bool both_on = on[sq] && on[lq], save_only = on[sq] && !on[lq], load_only = on[lq] && !on[sq];
    if (!in.quick_ok) both_on = save_only = load_only = false;
    int qb = 0;
    for (const Dev &d : l.dev) { if (!d.used) continue; for (const Bind &b : binds_of(l.map, d)) if (b.act == sq && !b.c2 && (b.c1 >> 12) == 1 && !qb) qb = (b.c1 & 0xFFF) + 1; }
    o.hint_button = qb;
    if (both_on && !l.q_prev) l.q_at = in.ms, l.q_fired = false, l.q_hinted = false;
    if (both_on && !l.q_fired && !l.q_hinted && in.ms - l.q_at >= 250) l.q_hinted = true, o.events |= 8u;
    if (both_on && !l.q_fired && in.ms - l.q_at >= 500) { l.q_fired = true, o.events |= 2u; std::fprintf(stderr, "[hotas] quick button %d held 0.5 s: quick load\n", qb); }
    if (!on[sq] && !on[lq] && l.q_prev && !l.q_fired && !cap) { l.q_fired = true, o.events |= 16u | 1u, o.hint_ms = in.ms - l.q_at; std::fprintf(stderr, "[hotas] quick button %d tapped (%u ms): quick save\n", qb, o.hint_ms); }
    l.q_prev = both_on;
    if (save_only && !l.s_prev) { o.events |= 1u; std::fprintf(stderr, "[hotas] quick save (its own control)\n"); }
    l.s_prev = save_only;
    if (load_only && !l.l_prev) l.l_at = in.ms, l.l_fired = false;
    if (load_only && !l.l_fired && in.ms - l.l_at >= 500) { l.l_fired = true, o.events |= 2u; std::fprintf(stderr, "[hotas] quick load (its own control, held 0.5 s)\n"); }
    l.l_prev = load_only;
    const bool rc = on[ours(padmap::kRecentre)];
    if (rc && !l.r_prev) o.events |= 4u;
    l.r_prev = rc;
    // axes
    float v[kRoles] = {};
    int rd[kRoles];
    for (int r = 0; r < kRoles; ++r) {
        const Axis a = resolve(l.map, l.dev, r, rd[r]);
        if (rd[r] >= 0 && a.axis >= 0) v[r] = value(l.dev[static_cast<size_t>(rd[r])], a.axis, a.inv, r == rThrottle && !l.map.thr_centred ? 0.0f : a.dz);
        else rd[r] = -1;
    }
    for (int r = 0; r < kRoles; ++r) l.role_value[r] = v[r];
    if (cap) return 0;
    o.sx = v[rRoll], o.sy = v[rPitch], o.twist = v[rRudder];
    if (rd[rThrottle] >= 0) {
        if (!l.map.thr_centred) o.lever = (v[rThrottle] + 1.0f) * 0.5f;
        else if (in.in_flight && v[rThrottle] > 0.3f) o.add |= padmap::pSquare;
        else if (in.in_flight && v[rThrottle] < -0.3f) o.add |= padmap::pCross;
    }
    const auto byte = [](float x) {   // the host's h_stick_byte: past the game's own dead zone
        if (x == 0.0f) return static_cast<std::uint8_t>(0x80);
        const int off = 39 + static_cast<int>(std::fabs(x) * 88.0f + 0.5f);
        return static_cast<std::uint8_t>(x < 0 ? 128 - off : std::min(255, 128 + off));
    };
    o.rx = byte(v[rCamX]), o.ry = byte(v[rCamY]);
    if (cam_x) o.rx = cam_x < 0 ? 0 : 255;
    if (cam_y) o.ry = cam_y < 0 ? 0 : 255;
    return extras;
}

}   // namespace hotasmap
}   // namespace skyo

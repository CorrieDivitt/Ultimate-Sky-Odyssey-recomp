// B116 SKYO_HUD_MENU: the HUD parts the PC OPTIONS page HUD edits (docs\HUD_LAYOUT.md "B116"). Header only, own code.
// One shared table, filled by the renderer from skyo_vr_hud.ini (vr_render.cpp load_layout), changed live by the menu (vr_options.h, on the EE thread) and read back by the renderer
// (hud_shared_apply) once per drawn frame. The table is the menu's working copy; the file is written (ini_patch) when a change is confirmed.
// Values per part: on (both builds); flat: fx / fy (offset in pixels of the 960 x 672 HUD picture, + right / down), fs (size factor about the part's own centre);
// VR: yaw / pitch (degrees, + right / up) and scale (the file's existing keys). The speedrun panel is the part "speedrun": flat as the others; VR: yaw / pitch = offset from its place on the board, scale = size factor.
// SKYO_HUD_MENU=0: no page, and the flat transforms (fx fy fscale) are not applied: the B115 look.
#ifndef SKYO_VR_HUDCFG_H
#define SKYO_VR_HUDCFG_H

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace skyo {
namespace hudcfg {

inline bool menu_on() { static const bool v = [] { const char *e = std::getenv("SKYO_HUD_MENU"); return !(e && e[0] == '0' && !e[1]); }(); return v; }
inline bool menu_fix() { static const bool v = [] { const char *e = std::getenv("SKYO_HUD_MENU_FIX"); return !(e && e[0] == '0' && !e[1]); }(); return v; }   // B120: the part page lights the real ON / OFF of SHOWN (0 = as B119)
inline bool cross_back() { static const bool v = [] { const char *e = std::getenv("SKYO_HUD_CROSS_BACK"); return !(e && e[0] == '0' && !e[1]); }(); return v; }   // B121: CROSS on the SHOWN row goes back to the HUD list (0 = as B120, CROSS toggles)

// HIDE ALL (PC OPTIONS page HUD, saved as SKYO_HUD_HIDE_ALL, default off): a switch on top of the parts' own on / off, which it never writes. While on, the game's flight HUD
// (every part, and the 2D things no part owns), the wind display and the speedrun timer are not drawn. Menus, the pause screen, results, briefings and our short messages stay.
inline std::atomic<int> g_hide_all{-1};   // -1 = not read yet
inline bool hide_all() {
    int v = g_hide_all.load();
    if (v < 0) { const char *e = std::getenv("SKYO_HUD_HIDE_ALL"); v = e && e[0] == '1' ? 1 : 0; g_hide_all.store(v); }
    return v != 0;
}
constexpr int kMax = 20;
struct V { bool on = true; float fx = 0, fy = 0, fs = 1, yaw = 0, pitch = 0, scale = 1; };
inline bool same(float a, float b) { return std::fabs(a - b) < 1e-3f; }
inline bool flat_same(const V &a, const V &b) { return same(a.fx, b.fx) && same(a.fy, b.fy) && same(a.fs, b.fs); }
inline bool vr_same(const V &a, const V &b) { return same(a.yaw, b.yaw) && same(a.pitch, b.pitch) && same(a.scale, b.scale); }

struct Table {
    std::mutex m;
    int n = 0;
    char name[kMax][16] = {};
    V cur[kMax], def[kMax];
    bool touched[kMax] = {};
    std::string path;                       // the layout file (set by the renderer)
    std::atomic<std::uint64_t> ver{0};      // bumped by the menu at every change: the renderer copies `cur` into its own layout
    std::atomic<bool> edit{false};          // EDIT mode: the renderer draws the HUD although the menu is open
    std::atomic<long long> skip_mtime{-1};  // the mtime of our own last write: the renderer does not re-read it
    bool ready = false;
};
inline Table &tb() { static Table t; return t; }

struct Info { const char *name, *label, *help; };
inline const Info *info(const char *name) {
    static const Info I[] = {
        {"compass", "COMPASS / MAP", "The map and compass disc."},
        {"clock", "CLOCK", "The time and the two timers."},
        {"icon", "AIRCRAFT ICON", "The aircraft symbol next to the clock."},
        {"altitude", "ALTITUDE", "The altitude readout and the height tape."},
        {"speed", "SPEED", "The speed readout and dial."},
        {"throttle", "THROTTLE", "The throttle icon and bar."},
        {"messages", "MESSAGES", "The purple message box. It carries mission instructions."},
        {"warning", "WARNING", "Warnings and the start banner. It carries mission instructions."},
        {"popup", "POP-UPS", "The trick and points pop-ups."},
        {"points", "POINTS COUNTER", "The acrobatic points counter under the compass."},
        {"thrbar", "THROTTLE SIDE BAR", "The vertical bar beside the throttle bar."},
        {"mission", "MISSION INFO", "Time limit, countdown and mission notices. It carries mission instructions."},
        {"checkpoint", "CHECKPOINT LINE", "The Checkpoint n / m line."},
        {"other", "OTHER HUD", "Whatever the other parts do not own (markers, arrows)."},
        {"speedrun", "SPEEDRUN PANEL", "The speedrun timer panel. It shows when TIMER is ON (SPEEDRUN page)."},
        {"wind", "WIND", "The wind arrow and number. It shows when WIND is ON (FLIGHT AIDS page)."},
    };
    for (const Info &i : I) if (!std::strcmp(i.name, name)) return &i;
    static Info unk{"", "HUD PART", ""};
    return &unk;
}

// the renderer: (re)publish a part (cur from the file, def = the built-in look)
inline void publish(const char *name, const V &cur, const V &def, bool first) {
    Table &t = tb();
    std::lock_guard<std::mutex> l(t.m);
    int i = -1;
    for (int k = 0; k < t.n; ++k) if (!std::strcmp(t.name[k], name)) i = k;
    if (i < 0) { if (t.n >= kMax) return; i = t.n++; std::snprintf(t.name[i], sizeof t.name[i], "%s", name); t.def[i] = def; t.touched[i] = false; }
    t.cur[i] = cur;
    if (first) t.def[i] = def;
}
inline void set_path(const std::string &p) { Table &t = tb(); std::lock_guard<std::mutex> l(t.m); t.path = p; t.ready = true; }

inline long long file_mtime(const std::string &path) { struct stat st; return stat(path.c_str(), &st) == 0 ? static_cast<long long>(st.st_mtime) : -1; }
inline std::string lower(std::string s) { for (char &c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return s; }
inline std::string trim(const std::string &t) { const size_t a = t.find_first_not_of(" \t\r\n"), b = t.find_last_not_of(" \t\r\n"); return a == std::string::npos ? std::string() : t.substr(a, b - a + 1); }
inline std::string fnum(float v) { char b[32]; std::snprintf(b, sizeof b, "%.5g", static_cast<double>(v)); return b; }

// an edit of the file: section, key, value (erase = remove the line)
struct Edit { std::string sect, key, val; bool erase = false; };
// Changes the lines in place (comments and other keys stay); a missing key is added to its section, a missing section at the end. Written through a temp file.
inline bool ini_patch(const std::string &path, const std::vector<Edit> &edits) {
    if (path.empty() || edits.empty()) return false;
    std::vector<std::string> lines;
    { std::ifstream f(path); std::string l; while (std::getline(f, l)) { if (!l.empty() && l.back() == '\r') l.pop_back(); lines.push_back(l); } }
    for (const Edit &e : edits) {
        std::string sect;
        int sec_head = -1, sec_last = -1, found = -1;
        for (size_t i = 0; i < lines.size(); ++i) {
            std::string t = lines[i];
            const size_t h = t.find_first_of("#;");
            if (h != std::string::npos) t.erase(h);
            t = trim(t);
            if (t.empty()) continue;
            if (t.front() == '[' && t.back() == ']') { sect = lower(trim(t.substr(1, t.size() - 2))); if (sect == e.sect) sec_head = static_cast<int>(i), sec_last = static_cast<int>(i); continue; }
            if (sect != e.sect) continue;
            sec_last = static_cast<int>(i);
            const size_t eq = t.find('=');
            if (eq != std::string::npos && lower(trim(t.substr(0, eq))) == e.key) found = static_cast<int>(i);
        }
        if (found >= 0) {
            if (e.erase) lines.erase(lines.begin() + found); else lines[static_cast<size_t>(found)] = e.key + " = " + e.val;
        } else if (!e.erase) {
            if (sec_head >= 0) lines.insert(lines.begin() + sec_last + 1, e.key + " = " + e.val);
            else { if (!lines.empty() && !lines.back().empty()) lines.push_back(""); lines.push_back("[" + e.sect + "]"); lines.push_back(e.key + " = " + e.val); }
        }
    }
    const std::string tmp = path + ".tmp";
    { std::ofstream o(tmp, std::ios::binary | std::ios::trunc); if (!o) { std::fprintf(stderr, "[skyo-hud] cannot write %s\n", tmp.c_str()); return false; } for (const std::string &l : lines) o << l << "\n"; }
#ifdef _WIN32
    std::remove(path.c_str());
#endif
    if (std::rename(tmp.c_str(), path.c_str()) != 0) { std::fprintf(stderr, "[skyo-hud] cannot rename %s to %s\n", tmp.c_str(), path.c_str()); return false; }
    return true;
}

// Writes the part's keys of this build (flat: on fx fy fscale; VR: on yaw pitch scale) to the file: a value equal to the built-in look is removed from the file. Caller holds no lock.
inline bool save_part(int i, bool flat) {
    Table &t = tb();
    std::vector<Edit> ed;
    std::string path;
    {
        std::lock_guard<std::mutex> l(t.m);
        if (i < 0 || i >= t.n || t.path.empty()) return false;
        path = t.path;
        const V &c = t.cur[i], &d = t.def[i];
        const std::string s = t.name[i];
        auto put = [&](const char *k, float v, float dv) { Edit e; e.sect = s, e.key = k, e.val = fnum(v), e.erase = same(v, dv); ed.push_back(e); };
        { Edit e; e.sect = s, e.key = "on", e.val = c.on ? "1" : "0", e.erase = c.on == d.on; ed.push_back(e); }
        if (flat) { put("fx", c.fx, d.fx); put("fy", c.fy, d.fy); put("fscale", c.fs, d.fs); }
        else { put("yaw", c.yaw, d.yaw); put("pitch", c.pitch, d.pitch); put("scale", c.scale, d.scale); }
    }
    const bool ok = ini_patch(path, ed);
    if (ok) t.skip_mtime.store(file_mtime(path));
    std::fprintf(stderr, "[skyo-hud] %s: saved to %s%s\n", t.name[i], path.c_str(), ok ? "" : " FAILED");
    return ok;
}

}  // namespace hudcfg
}  // namespace skyo
#endif

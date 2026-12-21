// B115 ghost library (docs\SPEEDRUN.md "B115"). Own code. One .ghost file per cleared flight, easy to manage in Explorer; the format of each file is the B113 SKYG v1 (vr_ghost.h), nothing is added to it.
//
// Layout (root = SKYO_GHOST_DIR, default <memory card folder>\ghosts):
//   <root>\levels\stage<SS>[_<mission name>]\plane<A>[_<aircraft name>]\<YYYY-MM-DD_HH-MM-SS>_<m-ss-ff>.ghost        (game mode 0 = the missions; another mode: stage<SS>_mode<M>, no name)
//   <root>\levels\selected.ini     [selected]  stage17_mode0_plane2=<file name>   (no entry = the fastest ghost)
// Everything about a file (stage, mode, aircraft, clear time) is read from its 32-byte header, never from the folder name: a renamed folder or file still works. The date comes from the file name (else the file's time stamp).
// Switches: SKYO_GHOST_LIBRARY (default 1; 0 = B114: one fastest file per key in <root>), SKYO_GHOST_KEEP (default 50 per mission + plane), SKYO_GHOST_NAMES (default 1; 0 = stage number only in folder names).
// No operating-system declarations (vr_options.h includes this; vr_render.cpp includes that after <windows.h>).
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <thread>
#include <vector>

#include "vr_ghost_state.h"
#include "vr_speedrun_state.h"   // fmt_il, env_int

namespace skyo {
namespace glib {
namespace fs = std::filesystem;

inline int keep_n() { static const int v = [] { int k = spd::env_int("SKYO_GHOST_KEEP", 50); return k < 3 ? 3 : k > 5000 ? 5000 : k; }(); return v; }
inline bool names_on() { static const bool v = spd::env_int("SKYO_GHOST_NAMES", 1) != 0; return v; }

// ---- where --------------------------------------------------------------------------------------------------------------------------------------------------------------------
struct Paths { std::mutex m; std::string root, ini; };
inline Paths &paths() { static Paths *p = new Paths; return *p; }
inline void set_paths(const std::string &root, const std::string &ini) { std::lock_guard<std::mutex> l(paths().m); paths().root = root, paths().ini = ini; }
inline std::string root() { std::lock_guard<std::mutex> l(paths().m); return paths().root; }
inline std::string ini_file() { std::lock_guard<std::mutex> l(paths().m); return paths().ini; }
inline fs::path levels_dir() { const std::string r = root(); return r.empty() ? fs::path() : fs::path(r) / "levels"; }

// ---- mission names ------------------------------------------------------------------------------------------------------------------------------------------------------------
// Stage word 0x282EA4 -> mission title: the order of the mission arrays = the TEXT.DAT title order (the PDF "Sky Odyssey notes for the Recomp dev" section 2a: "title is our mapping"; stage 4 = The Adventure Begins is
// verified by the game's own code, stages 12-14 = the branch missions and 17 = Stormy Seas agree with the owner's play; the rest follows the same list). Stages 3 and 15 have no English title in the notes: number only.
inline const char *title_of(std::uint32_t stage, std::uint32_t mode) {
    static const char *t[19] = {"Towers of Terror", "Over the Falls", "S.O.S.", nullptr, "The Adventure Begins", "Take the Low Road", "The Labyrinth", "Desert Express", "Relief from Above", "Ancient Forest",
                                "Blown Away", "Great Divide", "Valley of Fire", "A Tight Squeeze", "The Great Falls", nullptr, "Mid-air Rendezvous", "Stormy Seas", "A Storm before the Calm"};
    return (mode == 0 && stage < 19 && names_on()) ? t[stage] : nullptr;
}
inline std::string folder_name(const char *t) {   // "Valley of Fire" -> "Valley_of_Fire", "S.O.S." -> "SOS"
    std::string r;
    for (const char *p = t; *p; ++p) {
        const char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) r += c;
        else if (c == ' ' || c == '-') r += '_';
    }
    return r;
}
inline std::string stage_folder(std::uint32_t stage, std::uint32_t mode) {
    char b[48];
    std::snprintf(b, sizeof b, "stage%02u", stage);
    std::string r = b;
    if (mode != 0) { std::snprintf(b, sizeof b, "_mode%u", mode); r += b; }
    else if (const char *t = title_of(stage, mode)) r += "_" + folder_name(t);
    return r;
}
inline std::string title_text(std::uint32_t stage, std::uint32_t mode) {   // the menu's text (upper case)
    std::string r;
    if (const char *t = title_of(stage, mode)) { for (const char *p = t; *p; ++p) r += static_cast<char>((*p >= 'a' && *p <= 'z') ? *p - 32 : *p); }
    else { char b[48]; std::snprintf(b, sizeof b, mode ? "STAGE %u MODE %u" : "STAGE %u", stage, mode); r = b; }
    return r;
}
// B119 aircraft names: the game's own aircraft table (11 records, name text at save + 0x70 + id * 0xE4 = RAM 0x382580 + ...; read from a RAM dump of the game: Bf-109 CUSTOM, SWORDFISH Mk.I CUSTOM, PULSE JET "TEST TYPE", SHINDEN,
// SHINDEN-KAI, Stealth Jet, Me-262, F4U CORSAIR, AUTOGYRO XG-1, UFO "TYPE SILVER", UFO "TYPE GOLD"), shortened here. Id 2 = Pulse Jet is confirmed by the owner. SKYO_GHOST_NAMES also switches these (0 = "plane <A>", no folder rename).
inline const char *plane_title(std::int32_t plane) {
    static const char *t[11] = {"Bf-109", "Swordfish", "Pulse Jet", "Shinden", "Shinden Kai", "Stealth Jet", "Me-262", "F4U Corsair", "Autogyro", "UFO Silver", "UFO Gold"};
    return (names_on() && plane >= 0 && plane < 11) ? t[plane] : nullptr;
}
inline std::string plane_folder(std::int32_t plane) {   // "plane2_Pulse_Jet" (numeric prefix kept)
    std::string r = "plane" + std::to_string(plane);
    if (const char *t = plane_title(plane)) r += "_" + folder_name(t);
    return r;
}
inline std::string plane_text(std::int32_t plane) {   // menu text, upper case: "PULSE JET" / "PLANE 7"
    std::string r;
    if (const char *t = plane_title(plane)) { for (const char *p = t; *p; ++p) r += static_cast<char>((*p >= 'a' && *p <= 'z') ? *p - 32 : *p); }
    else r = "PLANE " + std::to_string(plane);
    return r;
}
inline std::string plane_log(std::int32_t plane) {   // log text: "aircraft 2 (Pulse Jet)" / "aircraft 9"
    std::string r = "aircraft " + std::to_string(plane);
    if (const char *t = plane_title(plane)) r += std::string(" (") + t + ")";
    return r;
}
inline std::string key_of(std::uint32_t stage, std::uint32_t mode, std::int32_t plane) { char b[64]; std::snprintf(b, sizeof b, "stage%u_mode%u_plane%d", stage, mode, plane); return b; }

// ---- file name <-> time stamp ----------------------------------------------------------------------------------------------------------------------------------------------
inline std::string stamp_of(std::time_t t) { char b[32]; std::tm tmv = {}; const std::tm *p = std::localtime(&t); if (p) tmv = *p; std::strftime(b, sizeof b, "%Y-%m-%d_%H-%M-%S", &tmv); return b; }
inline std::string time_part(std::uint32_t clear) { const unsigned long long cs = static_cast<unsigned long long>(clear) * 100ull / 60ull; char b[40]; std::snprintf(b, sizeof b, "%llu-%02llu-%02llu", cs / 6000, cs / 100 % 60, cs % 100); return b; }
inline bool stamp_ok(const std::string &n) {   // "YYYY-MM-DD_HH-MM-SS" at the start
    if (n.size() < 19) return false;
    for (int i = 0; i < 19; ++i) {
        const char c = n[static_cast<size_t>(i)];
        const bool sep = i == 4 || i == 7 || i == 13 || i == 16 || i == 10;
        if (sep ? !(c == (i == 10 ? '_' : '-')) : !(c >= '0' && c <= '9')) return false;
    }
    return true;
}
inline std::string disp_date(const std::string &stamp) {   // "2026-12-21 14:05"
    if (!stamp_ok(stamp)) return "-";
    return stamp.substr(0, 10) + " " + stamp.substr(11, 2) + ":" + stamp.substr(14, 2);
}

// ---- reading headers ----------------------------------------------------------------------------------------------------------------------------------------------------------
struct Hdr { std::uint32_t stage = 0, mode = 0, count = 0, clear = 0; std::int32_t plane = 0; };
inline bool read_header(const std::string &path, Hdr &h) {   // SKYG, version 1 (a later version is ignored: the loader would not play it)
    std::FILE *fp = std::fopen(path.c_str(), "rb");
    if (!fp) return false;
    unsigned char b[32];
    const bool ok = std::fread(b, 1, 32, fp) == 32 && std::memcmp(b, "SKYG", 4) == 0;
    std::fclose(fp);
    if (!ok) return false;
    std::uint32_t w[7];
    std::memcpy(w, b + 4, 28);
    if (w[0] != 1 || w[4] == 0 || w[4] >= 2000000u) return false;
    h.stage = w[1], h.mode = w[2], h.plane = static_cast<std::int32_t>(w[3]), h.count = w[4], h.clear = w[5];
    return true;
}
inline std::string mtime_stamp(const std::string &path) {
    struct stat sb;
    if (::stat(path.c_str(), &sb) != 0) return "0000-00-00_00-00-00";
    return stamp_of(static_cast<std::time_t>(sb.st_mtime));
}

// ---- the library as the menu and the player see it -------------------------------------------------------------------------------------------------------------------------
struct Entry { std::string path, file, stamp; std::uint32_t clear = 0, count = 0; };
struct Mission {
    std::uint32_t stage = 0, mode = 0;
    std::int32_t plane = 0;
    std::vector<Entry> ents;   // fastest first (equal times: the older first)
    std::string sel_file;      // selected.ini entry ("" = none)
    int sel_idx = -1;          // its index in ents (-1: no entry, or the file is gone)
    int best_idx() const { return ents.empty() ? -1 : 0; }
    int chosen_idx() const { return sel_idx >= 0 ? sel_idx : best_idx(); }   // the ghost that is raced
};
inline bool mission_less(const Mission &a, const Mission &b) { return a.stage != b.stage ? a.stage < b.stage : a.mode != b.mode ? a.mode < b.mode : a.plane < b.plane; }

// selected.ini
inline std::map<std::string, std::string> read_selected() {
    std::map<std::string, std::string> r;
    const fs::path p = levels_dir() / "selected.ini";
    if (p.empty()) return r;
    std::ifstream f(p.string());
    std::string ln;
    while (std::getline(f, ln)) {
        while (!ln.empty() && (ln.back() == '\r' || ln.back() == ' ')) ln.pop_back();
        if (ln.empty() || ln[0] == '[' || ln[0] == ';' || ln[0] == '#') continue;
        const size_t eq = ln.find('=');
        if (eq == std::string::npos || eq == 0) continue;
        r[ln.substr(0, eq)] = ln.substr(eq + 1);
    }
    return r;
}
inline bool write_selected(const std::map<std::string, std::string> &m) {
    const fs::path p = levels_dir() / "selected.ini";
    if (p.empty()) return false;
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    const std::string tmp = p.string() + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return false;
        f << "; B115 ghost library: the ghost raced at the next flight start, per mission + aircraft. No entry = the fastest. Delete a line to go back to the fastest.\n[selected]\n";
        for (const auto &kv : m) f << kv.first << "=" << kv.second << "\n";
        if (!f) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) { fs::remove(p, ec); ec.clear(); fs::rename(tmp, p, ec); }
    return !ec;
}
inline bool set_selected(std::uint32_t stage, std::uint32_t mode, std::int32_t plane, const std::string &file) {   // file "" = back to the fastest
    std::map<std::string, std::string> m = read_selected();
    if (file.empty()) m.erase(key_of(stage, mode, plane)); else m[key_of(stage, mode, plane)] = file;
    return write_selected(m);
}

// scans levels\ (only_stage >= 0: just the folders of that stage). Header reads only.
inline void scan(std::vector<Mission> &out, int only_stage = -1) {
    out.clear();
    const fs::path lv = levels_dir();
    if (lv.empty()) return;
    std::error_code ec;
    char pre[16] = "";
    if (only_stage >= 0) std::snprintf(pre, sizeof pre, "stage%02d", only_stage);
    for (fs::directory_iterator sd(lv, ec), end; !ec && sd != end; sd.increment(ec)) {
        std::error_code e2;
        if (!sd->is_directory(e2)) continue;
        const std::string sn = sd->path().filename().string();
        if (sn.compare(0, 5, "stage") != 0) continue;
        if (only_stage >= 0) { const size_t L = std::strlen(pre); if (sn.compare(0, L, pre) != 0 || (sn.size() > L && sn[L] != '_')) continue; }
        for (fs::directory_iterator pd(sd->path(), e2), end2; !e2 && pd != end2; pd.increment(e2)) {
            std::error_code e3;
            if (!pd->is_directory(e3)) continue;
            for (fs::directory_iterator fd(pd->path(), e3), end3; !e3 && fd != end3; fd.increment(e3)) {
                std::error_code e4;
                if (!fd->is_regular_file(e4)) continue;
                const fs::path fp = fd->path();
                if (fp.extension() != ".ghost") continue;
                Hdr h;
                const std::string ps = fp.string();
                if (!read_header(ps, h)) continue;
                Mission *m = nullptr;
                for (Mission &x : out) if (x.stage == h.stage && x.mode == h.mode && x.plane == h.plane) { m = &x; break; }
                if (!m) { out.emplace_back(); m = &out.back(); m->stage = h.stage, m->mode = h.mode, m->plane = h.plane; }
                Entry en;
                en.path = ps, en.file = fp.filename().string(), en.clear = h.clear, en.count = h.count;
                en.stamp = stamp_ok(en.file) ? en.file.substr(0, 19) : mtime_stamp(ps);
                m->ents.push_back(std::move(en));
            }
        }
    }
    const std::map<std::string, std::string> sel = read_selected();
    std::sort(out.begin(), out.end(), mission_less);
    for (Mission &m : out) {
        std::sort(m.ents.begin(), m.ents.end(), [](const Entry &a, const Entry &b) { return a.clear != b.clear ? a.clear < b.clear : a.stamp < b.stamp; });
        const auto it = sel.find(key_of(m.stage, m.mode, m.plane));
        if (it != sel.end()) {
            m.sel_file = it->second;
            for (size_t i = 0; i < m.ents.size(); ++i) if (m.ents[i].file == m.sel_file) { m.sel_idx = static_cast<int>(i); break; }
        }
    }
}

// best IL times (frames) per stage from the speedrun file (best_il_frames=stage:frames,...)
inline std::map<int, std::uint32_t> read_best_il() {
    std::map<int, std::uint32_t> r;
    const std::string ip = ini_file();
    if (ip.empty()) return r;
    std::ifstream f(ip);
    std::string ln;
    while (std::getline(f, ln)) {
        if (ln.compare(0, 15, "best_il_frames=") != 0) continue;
        std::string v = ln.substr(15);
        std::stringstream ss(v);
        std::string tok;
        while (std::getline(ss, tok, ',')) {
            const size_t c = tok.find(':');
            if (c == std::string::npos) continue;
            r[std::atoi(tok.substr(0, c).c_str())] = static_cast<std::uint32_t>(std::strtoul(tok.substr(c + 1).c_str(), nullptr, 10));
        }
    }
    return r;
}

// the snapshot the menu draws (filled on a worker thread at menu open; never per frame)
struct Snap { std::vector<Mission> m; std::map<int, std::uint32_t> best_il; bool scanning = false, done = false; std::uint64_t gen = 0; };
struct SnapBox { std::mutex mu; Snap s; };
inline SnapBox &box() { static SnapBox *b = new SnapBox; return *b; }
inline Snap snap_copy() { std::lock_guard<std::mutex> l(box().mu); return box().s; }
inline std::atomic<std::uint64_t> g_gen{1};   // bumped when a scan finished (the menu redraws)
inline void rescan_async(const char *why) {
    {
        std::lock_guard<std::mutex> l(box().mu);
        if (box().s.scanning) return;
        box().s.scanning = true;
    }
    std::string w = why ? why : "";
    std::thread([w] {
        std::vector<Mission> m;
        scan(m);
        std::map<int, std::uint32_t> bi = read_best_il();
        size_t nf = 0;
        for (const Mission &x : m) nf += x.ents.size();
        {
            std::lock_guard<std::mutex> l(box().mu);
            box().s.m = std::move(m), box().s.best_il = std::move(bi), box().s.scanning = false, box().s.done = true, ++box().s.gen;
        }
        g_gen.fetch_add(1);
        std::fprintf(stderr, "[skyo-ghost] library scan (%s): %zu ghost file(s) read from %s\n", w.c_str(), nf, levels_dir().string().c_str());
    }).detach();
}
// the menu changed the selection: keep the snapshot in step without a new scan
inline void snap_set_selected(std::uint32_t stage, std::uint32_t mode, std::int32_t plane, const std::string &file) {
    std::lock_guard<std::mutex> l(box().mu);
    for (Mission &m : box().s.m)
        if (m.stage == stage && m.mode == mode && m.plane == plane) {
            m.sel_file = file, m.sel_idx = -1;
            for (size_t i = 0; i < m.ents.size(); ++i) if (!file.empty() && m.ents[i].file == file) m.sel_idx = static_cast<int>(i);
        }
    ++box().s.gen;
    g_gen.fetch_add(1);
}

// ---- playback and saving (game thread, at a flight start / a clear) -----------------------------------------------------------------------------------------------
struct Pick {
    bool any = false;                 // a ghost file exists for this mission + aircraft
    std::string path, file;           // the ghost to race
    std::uint32_t clear = 0;          // its clear time
    std::uint32_t fastest = 0;        // the fastest ghost's clear time
    bool not_fastest = false;         // the raced ghost is not the fastest (chosen in the menu)
    bool fell_back = false;           // selected.ini names a file that is gone: the fastest is used
    std::string sel_file;
};
inline Pick pick(std::uint32_t stage, std::uint32_t mode, std::int32_t plane) {
    Pick p;
    std::vector<Mission> v;
    scan(v, static_cast<int>(stage));
    for (const Mission &m : v) {
        if (m.mode != mode || m.plane != plane || m.ents.empty()) continue;
        p.any = true, p.fastest = m.ents[0].clear, p.sel_file = m.sel_file;
        p.fell_back = !m.sel_file.empty() && m.sel_idx < 0;
        const Entry &e = m.ents[static_cast<size_t>(m.chosen_idx())];
        p.path = e.path, p.file = e.file, p.clear = e.clear;
        p.not_fastest = m.chosen_idx() != 0 && e.clear != m.ents[0].clear;
        break;
    }
    return p;
}
// the path for a new file; creates nothing
inline std::string new_path(std::uint32_t stage, std::uint32_t mode, std::int32_t plane, std::uint32_t clear) {
    const fs::path d = levels_dir() / stage_folder(stage, mode) / plane_folder(plane);
    const std::string base = stamp_of(std::time(nullptr)) + "_" + time_part(clear);
    std::error_code ec;
    fs::path p = d / (base + ".ghost");
    for (int i = 2; fs::exists(p, ec) && i < 100; ++i) p = d / (base + "_" + std::to_string(i) + ".ghost");
    return p.string();
}
// keeps at most keep ghosts per mission + aircraft: deletes the oldest ones that are neither the fastest nor the selected one; returns the number deleted (each is logged)
inline int prune(std::uint32_t stage, std::uint32_t mode, std::int32_t plane, int keep) {
    std::vector<Mission> v;
    scan(v, static_cast<int>(stage));
    int deleted = 0;
    for (Mission &m : v) {
        if (m.mode != mode || m.plane != plane) continue;
        int total = static_cast<int>(m.ents.size());
        std::vector<size_t> order;   // oldest first
        for (size_t i = 0; i < m.ents.size(); ++i) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return m.ents[a].stamp != m.ents[b].stamp ? m.ents[a].stamp < m.ents[b].stamp : a < b; });
        for (size_t oi : order) {
            if (total <= keep) break;
            if (static_cast<int>(oi) == m.best_idx() || static_cast<int>(oi) == m.sel_idx) continue;
            std::error_code ec;
            if (fs::remove(m.ents[oi].path, ec)) {
                --total, ++deleted;
                std::fprintf(stderr, "[skyo-ghost] library: deleted the oldest ghost %s (%s, %s): more than SKYO_GHOST_KEEP = %d for %s (the fastest and the selected one are never deleted)\n", m.ents[oi].path.c_str(),
                             spd::fmt_il(m.ents[oi].clear).c_str(), disp_date(m.ents[oi].stamp).c_str(), keep, key_of(stage, mode, plane).c_str());
            }
        }
    }
    return deleted;
}
// moves the B113 / B114 files <root>\stage<S>_mode<M>_plane<A>.ghost into the library (once: the old name is gone afterwards); returns the number moved
inline int migrate_legacy() {
    const std::string r = root();
    if (r.empty()) return 0;
    std::error_code ec;
    int moved = 0;
    std::vector<fs::path> files;
    for (fs::directory_iterator it(r, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code e2;
        if (!it->is_regular_file(e2)) continue;
        const std::string n = it->path().filename().string();
        unsigned s = 0, mo = 0;
        int pl = 0, nn = 0;
        if (std::sscanf(n.c_str(), "stage%u_mode%u_plane%d.ghost%n", &s, &mo, &pl, &nn) == 3 && nn > 0 && static_cast<size_t>(nn) == n.size()) files.push_back(it->path());
    }
    for (const fs::path &f : files) {
        Hdr h;
        const std::string ps = f.string();
        if (!read_header(ps, h)) { std::fprintf(stderr, "[skyo-ghost] migration: %s is not a ghost file (header): left where it is\n", ps.c_str()); continue; }
        const fs::path d = levels_dir() / stage_folder(h.stage, h.mode) / plane_folder(h.plane);
        fs::path to = d / (mtime_stamp(ps) + "_" + time_part(h.clear) + ".ghost");
        std::error_code e2;
        for (int i = 2; fs::exists(to, e2) && i < 100; ++i) to = d / (mtime_stamp(ps) + "_" + time_part(h.clear) + "_" + std::to_string(i) + ".ghost");
        fs::create_directories(d, e2);
        fs::rename(f, to, e2);
        if (e2) {   // another volume or a lock: copy, then remove the old file only when the copy is there
            e2.clear();
            fs::copy_file(f, to, fs::copy_options::none, e2);
            if (!e2) fs::remove(f, e2);
        }
        if (e2) std::fprintf(stderr, "[skyo-ghost] migration: %s could not be moved to %s (%s): left where it is\n", ps.c_str(), to.string().c_str(), e2.message().c_str());
        else { ++moved; std::fprintf(stderr, "[skyo-ghost] migration: moved %s -> %s (stage %u %s, %s)\n", ps.c_str(), to.string().c_str(), h.stage, plane_log(h.plane).c_str(), spd::fmt_il(h.clear).c_str()); }
    }
    return moved;
}

// B119: renames the plain plane<A> folders of levels\stage*\ to plane<A>_<Name> (only a folder named exactly plane<digits>; others are left alone). Nothing is deleted: a folder whose new name exists is merged file by file
// (a clashing file name stays where it is). selected.ini keys use the id and file names only, so it needs no change. Returns the number of folders handled.
inline int migrate_plane_names() {
    if (!names_on()) return 0;
    const fs::path lv = levels_dir();
    if (lv.empty()) return 0;
    std::error_code ec;
    int n = 0;
    std::vector<fs::path> dirs;
    for (fs::directory_iterator sd(lv, ec), end; !ec && sd != end; sd.increment(ec)) {
        std::error_code e2;
        if (!sd->is_directory(e2) || sd->path().filename().string().compare(0, 5, "stage") != 0) continue;
        for (fs::directory_iterator pd(sd->path(), e2), end2; !e2 && pd != end2; pd.increment(e2)) {
            std::error_code e3;
            if (!pd->is_directory(e3)) continue;
            const std::string nm = pd->path().filename().string();
            if (nm.size() < 6 || nm.compare(0, 5, "plane") != 0 || nm.find_first_not_of("0123456789", 5) != std::string::npos) continue;
            dirs.push_back(pd->path());
        }
    }
    for (const fs::path &d : dirs) {
        const int id = std::atoi(d.filename().string().c_str() + 5);
        const std::string nn = plane_folder(id);
        if (nn == d.filename().string()) continue;
        const fs::path to = d.parent_path() / nn;
        std::error_code e;
        if (!fs::exists(to, e)) {
            fs::rename(d, to, e);
            if (e) std::fprintf(stderr, "[skyo-ghost] aircraft folders: %s could not be renamed to %s (%s): left as it is\n", d.string().c_str(), nn.c_str(), e.message().c_str());
            else { ++n; std::fprintf(stderr, "[skyo-ghost] aircraft folders: renamed %s -> %s\n", d.string().c_str(), nn.c_str()); }
            continue;
        }
        int mv = 0, left = 0;
        std::vector<fs::path> fl;
        for (fs::directory_iterator fd(d, e), end3; !e && fd != end3; fd.increment(e)) fl.push_back(fd->path());
        for (const fs::path &f : fl) {
            std::error_code e4;
            if (fs::exists(to / f.filename(), e4)) { ++left; continue; }
            fs::rename(f, to / f.filename(), e4);
            if (e4) ++left; else ++mv;
        }
        std::error_code e5;
        if (left == 0) fs::remove(d, e5);   // empty now (remove() refuses a folder with files)
        ++n;
        std::fprintf(stderr, "[skyo-ghost] aircraft folders: merged %s into %s: %d file(s) moved, %d left (name clash)\n", d.string().c_str(), nn.c_str(), mv, left);
    }
    return n;
}

}   // namespace glib
}   // namespace skyo

// B111 speedrun timer (docs\SPEEDRUN.md). Own code; the game's state words are read from PS2 RAM once per field (skyo_vr_vblank), nothing is written to the game.
//
// SKYO_SPEEDRUN=1   (default off) the timer engine: a real-time clock (std::chrono::steady_clock) started by a key, a split on each mission clear (first clear of each stage in the run),
//                    the game's own mission time (0x283F00, 1/60 s) as the IL time, a split file (skyo_speedrun.ini next to the memory card: learned stage order, PB, gold segments, best IL times).
//                    Keys (GetAsyncKeyState, any window focus): Numpad * (0x6A) = reset and start, Numpad / (0x6F) = reset. SKYO_SPEEDRUN_KEY / SKYO_SPEEDRUN_RESET_KEY = virtual-key code, 0 = none.
// SKYO_LIVESPLIT=1   (default off, needs SKYO_SPEEDRUN=1) sends starttimer / split / reset to LiveSplit's named pipe \\.\pipe\LiveSplit from a worker thread.
// SKYO_LIVESPLIT_GAMETIME=1 (default off, needs SKYO_LIVESPLIT=1) also sends pausegametime / unpausegametime around the game's pause.
// SKYO_SPEEDRUN_AUTOSTART_TEST=1 (default off, test aid) starts the timer by itself at the first flight (timer word != 0, no demo).
// SKYO_SPEEDRUN_AUTOSTART=0|1|2 (B112, default 0 = keys only; needs SKYO_SPEEDRUN=1): start by itself at "Begin Mission". The signal (inferred from the owner's sr02 log): the game reads PICITEM.DAT when Begin Mission is pressed
//                    (the runtime's disc search hook skyo_vr_file_open, tools\pnr_patches\skyo_speedrun_search.patch, calls on_file_open; it is the sceCdSearchFile line `[cdvdfsv] search \EDAT\PICITEM.DAT;1`). 1 "run" = start a new run if none is running (later missions keep splitting into it);
//                    2 "mission" = every Begin Mission resets and starts a new run (single-mission practice). Ignored while the demo flag 0x283F80 != 0. Numpad * / keep working.
// SKYO_SPEEDRUN_HUD=1 (B112, default off; needs SKYO_SPEEDRUN=1): the on-screen timer, flat and VR (vr_speedrun_gpu.inc, drawn by the renderer; position SKYO_SPEEDRUN_HUD_POS, size SKYO_SPEEDRUN_HUD_SCALE).
// SKYO_SPEEDRUN_FILE=<path> (default <memory card folder>\skyo_speedrun.ini) the split file; test aid.
// Under SKYO_SR_LOG (B110) it also logs the career block hash, the stage-time table entry and the timer's 0 -> nonzero edge.
// The signals (verified in logs, F:\build\inv106 and the owner's sr01): stage 0x282EA4, clear/end word 0x283FBC (a clear = 0 -> value with bit 0), timer 0x283F00, replay / demo flag 0x283F80,
// pause = 0x282E8C == 1 && 0x283F48 != 0.
#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "vr_options.h"
#include "vr_os.h"
#include "vr_cheat.h"            // B149: no speedrun time while the Adventure Sports Model cheat is on
#include "vr_ghost_state.h"      // B114: the loaded ghost's clear time (NEW RECORD)
#include "vr_speedrun_state.h"   // B112: Clock, env_on / env_int, fmt_ms / fmt_il, State / state() (no OS declarations: vr_render.cpp includes it after windows.h)

#ifdef _WIN32
extern "C" __declspec(dllimport) char *__stdcall GetCommandLineA(void);
extern "C" __declspec(dllimport) void *__stdcall CreateFileA(const char *name, unsigned long access, unsigned long share, void *sec, unsigned long disp, unsigned long flags, void *tmpl);
extern "C" __declspec(dllimport) int __stdcall WriteFile(void *h, const void *buf, unsigned long n, unsigned long *written, void *ov);
extern "C" __declspec(dllimport) int __stdcall CloseHandle(void *h);
#endif

namespace skyo {
namespace spd {

// on() is in vr_speedrun_state.h (B114: live, the PC OPTIONS page SPEEDRUN switches it)
inline bool ls_on() { static const bool v = env_on("SKYO_LIVESPLIT"); return v && on(); }
inline bool ls_gt_on() { static const bool v = env_on("SKYO_LIVESPLIT_GAMETIME"); return v && ls_on(); }
// B114: AUTOSTART unset = 1 (run) when SKYO_SPEEDRUN_MENU is on (timer ON = start at Begin Mission), else 0 as B113
inline int autostart_cfg() { static const int v = [] { int m = env_int("SKYO_SPEEDRUN_AUTOSTART", menu_on() ? 1 : 0); return m < 0 ? 0 : m > 2 ? 2 : m; }(); return v; }
// B114 item 6: ANY% starts only with Numpad * (New Game is not detected yet); NG+ starts at Begin Mission when no run is running (mode 1; mode 2 = restart every time stays for LEVELS)
inline int autostart_mode() { if (!on()) return 0; const int c = category(); if (c == kAny) return 0; if (c == kNgPlus) return autostart_cfg() ? 1 : 0; return autostart_cfg(); }
inline bool autostart_test() { static const bool v = env_on("SKYO_SPEEDRUN_AUTOSTART_TEST"); return v && on(); }

// ---- LiveSplit pipe worker ------------------------------------------------------------------------------------------------------------------------------------------------
// Commands end with CR LF (LiveSplit.Server README: "Commands are case sensitive and end with a carriage return and a line feed (\r\n)").
namespace detail {
struct Ls {
    std::mutex m;
    std::condition_variable cv;
    struct Cmd { std::string text; Clock::time_point at; };
    std::deque<Cmd> q;
    bool started = false;
    void *h = nullptr;
    bool warned = false, was_connected = false;
};
inline Ls &ls() { static Ls *l = new Ls; return *l; }
inline void ls_main() {
    Ls &L = ls();
    for (;;) {
        std::deque<Ls::Cmd> work;
        {
            std::unique_lock<std::mutex> lk(L.m);
            L.cv.wait_for(lk, std::chrono::seconds(3), [&] { return !L.q.empty(); });
            work.swap(L.q);
        }
#ifdef _WIN32
        if (!L.h) {
            void *h = CreateFileA("\\\\.\\pipe\\LiveSplit", 0x40000000u /*GENERIC_WRITE*/, 0, nullptr, 3 /*OPEN_EXISTING*/, 0, nullptr);
            if (h && h != reinterpret_cast<void *>(~static_cast<std::uintptr_t>(0))) {
                L.h = h;
                L.warned = false;
                L.was_connected = true;
                std::fprintf(stderr, "[skyo-speedrun] LiveSplit: connected to \\\\.\\pipe\\LiveSplit\n");
            } else if (!L.warned) {
                L.warned = true;
                std::fprintf(stderr, "[skyo-speedrun] LiveSplit: pipe \\\\.\\pipe\\LiveSplit not available (is LiveSplit running with its server started?); retrying quietly every 3 s%s\n", L.was_connected ? " (connection lost)" : "");
            }
        }
        if (!L.h) {   // keep only fresh commands (a split that is 10 s old is useless)
            const auto now = Clock::now();
            std::deque<Ls::Cmd> keep;
            for (auto &c : work) if (now - c.at < std::chrono::seconds(10)) keep.push_back(c);
            std::lock_guard<std::mutex> lk(L.m);
            for (auto it = keep.rbegin(); it != keep.rend(); ++it) L.q.push_front(*it);
            while (L.q.size() > 16) L.q.pop_front();
            continue;
        }
        for (auto &c : work) {
            unsigned long n = 0;
            const std::string s = c.text + "\r\n";
            if (!WriteFile(L.h, s.data(), static_cast<unsigned long>(s.size()), &n, nullptr) || n != s.size()) {
                std::fprintf(stderr, "[skyo-speedrun] LiveSplit: write failed (\"%s\"), pipe closed\n", c.text.c_str());
                CloseHandle(L.h);
                L.h = nullptr;
                break;
            }
            std::fprintf(stderr, "[skyo-speedrun] LiveSplit: sent \"%s\"\n", c.text.c_str());
        }
#endif
    }
}
}   // namespace detail
inline void ls_send(const char *cmd) {
    if (!ls_on()) return;
    detail::Ls &L = detail::ls();
    std::lock_guard<std::mutex> lk(L.m);
    if (!L.started) { L.started = true; std::thread(detail::ls_main).detach(); }
    L.q.push_back({cmd, Clock::now()});
    while (L.q.size() > 16) L.q.pop_front();
    L.cv.notify_one();
}

// ---- the split file -----------------------------------------------------------------------------------------------------------------------------------------------------
struct Seg { int stage = 0; long long cum_ms = 0, seg_ms = 0; std::uint32_t il = 0; };
struct Db {
    std::vector<Seg> pb;                       // the best run so far (learned stage order = this list's order)
    long long pb_total = 0;
    std::map<int, long long> gold;             // best segment time per stage (ms, real time)
    std::map<int, std::uint32_t> best_il;      // best game time per stage (frames), only flights without a pause
};
namespace detail {
inline std::string ini_path() {
    static const std::string p = [] {
        if (const char *e = std::getenv("SKYO_SPEEDRUN_FILE")) if (*e) return std::string(e);
#ifdef _WIN32
        const char *cl = GetCommandLineA();
        if (!cl) return std::string();
        const char *q = std::strstr(cl, "--memcard");
        if (!q) return std::string();
        q += 9;
        while (*q == ' ' || *q == '=') ++q;
        std::string path;
        if (*q == '"') { ++q; while (*q && *q != '"') path += *q++; }
        else while (*q && *q != ' ') path += *q++;
        const std::size_t k = path.find_last_of("\\/");
        return k == std::string::npos ? std::string() : path.substr(0, k + 1) + "skyo_speedrun.ini";
#else
        const std::string d = skyo_os::memcard_dir();
        return d.empty() ? d : d + "skyo_speedrun.ini";
#endif
    }();
    return p;
}
inline std::vector<long long> parse_list(const std::string &v) {
    std::vector<long long> r;
    for (const char *p = v.c_str(); *p;) {
        char *e = nullptr;
        const long long x = std::strtoll(p, &e, 10);
        if (e == p) break;
        r.push_back(x);
        p = *e == ',' ? e + 1 : e;
        if (*e && *e != ',') break;
    }
    return r;
}
inline std::map<int, long long> parse_pairs(const std::string &v) {   // "stage:value,stage:value"
    std::map<int, long long> r;
    for (const char *p = v.c_str(); *p;) {
        char *e = nullptr;
        const long long a = std::strtoll(p, &e, 10);
        if (e == p || *e != ':') break;
        const long long b = std::strtoll(e + 1, &e, 10);
        r[static_cast<int>(a)] = b;
        p = *e == ',' ? e + 1 : e;
        if (*e && *e != ',') break;
    }
    return r;
}
inline void db_load(Db &d) {
    const std::string path = ini_path();
    if (path.empty()) { std::fprintf(stderr, "[skyo-speedrun] no split file (no --memcard folder and no SKYO_SPEEDRUN_FILE): splits are kept in memory only\n"); return; }
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) { std::fprintf(stderr, "[skyo-speedrun] split file %s: none yet (written at the first split)\n", path.c_str()); return; }
    std::map<std::string, std::string> kv;
    char line[4096];
    while (std::fgets(line, sizeof line, f)) {
        std::string s(line);
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        const std::size_t eq = s.find('=');
        if (eq == std::string::npos || s[0] == '[' || s[0] == ';') continue;
        kv[s.substr(0, eq)] = s.substr(eq + 1);
    }
    std::fclose(f);
    const auto order = parse_list(kv["order"]), cum = parse_list(kv["pb_cum_ms"]), seg = parse_list(kv["pb_seg_ms"]), il = parse_list(kv["pb_il_frames"]);
    if (order.size() == cum.size() && order.size() == seg.size() && order.size() == il.size())
        for (std::size_t i = 0; i < order.size(); ++i) d.pb.push_back({static_cast<int>(order[i]), cum[i], seg[i], static_cast<std::uint32_t>(il[i])});
    d.pb_total = d.pb.empty() ? 0 : d.pb.back().cum_ms;
    d.gold = parse_pairs(kv["gold_ms"]);
    for (const auto &p : parse_pairs(kv["best_il_frames"])) d.best_il[p.first] = static_cast<std::uint32_t>(p.second);
    std::fprintf(stderr, "[skyo-speedrun] split file %s: %zu segment(s) learned, PB total %s, %zu gold(s), %zu best IL time(s)\n", path.c_str(), d.pb.size(), d.pb.empty() ? "none" : fmt_ms(d.pb_total).c_str(), d.gold.size(), d.best_il.size());
}
inline void db_save(const Db &d) {
    const std::string path = ini_path();
    if (path.empty()) return;
    auto list = [&](auto get) { std::string s; for (std::size_t i = 0; i < d.pb.size(); ++i) { if (i) s += ','; s += std::to_string(static_cast<long long>(get(d.pb[i]))); } return s; };
    std::string o = "[skyo_speedrun]\nversion=1\n";
    o += "order=" + list([](const Seg &s) { return s.stage; }) + "\n";
    o += "pb_total_ms=" + std::to_string(d.pb_total) + "\n";
    o += "pb_cum_ms=" + list([](const Seg &s) { return s.cum_ms; }) + "\n";
    o += "pb_seg_ms=" + list([](const Seg &s) { return s.seg_ms; }) + "\n";
    o += "pb_il_frames=" + list([](const Seg &s) { return s.il; }) + "\n";
    o += "gold_ms=";
    { bool first = true; for (const auto &p : d.gold) { if (!first) o += ','; first = false; o += std::to_string(p.first) + ":" + std::to_string(p.second); } }
    o += "\nbest_il_frames=";
    { bool first = true; for (const auto &p : d.best_il) { if (!first) o += ','; first = false; o += std::to_string(p.first) + ":" + std::to_string(p.second); } }
    o += "\n";
    const std::string tmp = path + ".tmp";
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "[skyo-speedrun] cannot write %s\n", tmp.c_str()); return; }
    std::fwrite(o.data(), 1, o.size(), f);
    std::fclose(f);
    std::remove(path.c_str());
    if (std::rename(tmp.c_str(), path.c_str()) != 0) std::fprintf(stderr, "[skyo-speedrun] cannot replace %s\n", path.c_str());
}
}   // namespace detail

// ---- the engine ---------------------------------------------------------------------------------------------------------------------------------------------------------
namespace detail {
inline constexpr int kPendFields = 1800;   // B123: a PICITEM.DAT read waits this long (30 s) for its flight start
struct Split { int stage; long long rta_ms, seg_ms; std::uint32_t il; bool paused, ql; };
struct Eng {
    bool inited = false;
    Db db;
    bool running = false, practice = false;
    // B114
    bool ended = false, full = false, new_record = false, rec_ghost = false, beat_chosen = false;   // ended: stopped at the mission's end, the panel shows the final time; full: the run goes on over missions (not built: only B113 mode, SKYO_SPEEDRUN_END_ON_MISSION=0)
    int end_kind = 0;
    long long final_ms = 0;
    std::uint32_t final_il = 0, rec_prev = 0;
    long long load_adj = 0, load_real_sum = 0;   // closed loads: sum of (real - allowance); sum of the real durations
    int loads = 0;
    bool ld_active = false;                      // a loading screen counts (debounced)
    int ld_on_run = 0, ld_off_run = 0;           // consecutive fields of loading / not loading
    Clock::time_point ld_start, ld_off_at;
    int cat = 0, cat_seen = -1;
    bool il_armed = false;   // B114: the mission timer word was seen at 0 since the start (its value before that is the previous mission's)
    bool was_on = false, retry_ok = false;   // retry_ok: the run ended in a FAIL and no EXIT came since: RETRY from the fail menu starts the next run
    Clock::time_point t0;
    std::vector<Split> splits;
    std::set<int> done;
    std::vector<Seg> cmp;                 // the PB at the start of the run (deltas compare to this)
    long long last_split_rta = 0;
    // game words
    bool have = false, paused_now = false, flight_paused = false, gt_paused = false, resync = false;
    std::uint32_t last_clr = 0, last_tmr = 0;
    bool k_start_last = false, k_reset_last = false;
    std::uint32_t ql_seen = 0;
    int vk_start = 0x6A, vk_reset = 0x6F;
    bool autostarted = false;
    std::uint32_t pic_seen = 0;           // B112: PICITEM.DAT reads handled (g_pic)
    // B123 SKYO_SPEEDRUN_LEVEL_START / _BM_CONFIRM: a PICITEM.DAT read that may be Begin Mission, waiting for the flight start (the mission timer 0x283F00 going 0 -> nonzero)
    bool pic_pend = false;
    Clock::time_point pic_t;
    std::uint64_t pic_frame = 0;
    bool pl_active = false;               // loading screens seen between the read and the flight start (NG+ counts each as SKYO_SPEEDRUN_LOAD_MS, as in a running full run)
    int pl_on_run = 0, pl_off_run = 0, pl_loads = 0;
    Clock::time_point pl_start, pl_off_at;
    long long pl_adj = 0, pl_real = 0;
    // B123 SKYO_SPEEDRUN_HIDE_IDLE: a stopped run is hidden when the game leaves its results (the pause / results menu, p282E8C == 1, ends; a loading screen; a new flight)
    bool hidden = false;                  // B123: the stopped run's panel is hidden (see end_p8c_seen)
    bool end_p8c_seen = false;
    int end_ld_run = 0;
    bool early_pub = false;               // B124 SKYO_SPEEDRUN_EARLY_PANEL: the early (0:00.00) panel state last published
};
inline Eng &eng() { static Eng e; return e; }
inline std::atomic<std::uint32_t> g_ql{0};   // quick loads (skyo_vr_qs_loaded)
// B112: the file open hook (any thread) counts PICITEM.DAT opens; the vblank poll handles them. g_field = the newest game field the poll has seen (for the log).
inline std::atomic<std::uint32_t> g_pic{0};
inline std::atomic<std::uint64_t> g_field{0}, g_pic_field{0};
inline std::mutex &pic_m() { static std::mutex *m = new std::mutex; return *m; }
inline std::string &pic_path() { static std::string *s = new std::string; return *s; }

// the run's shown time: real time minus the closed loads' (real - allowance), minus what a load now on has run beyond the allowance
inline long long norm_ms(const Eng &e, Clock::time_point now) {
    long long r = std::chrono::duration_cast<std::chrono::milliseconds>(now - e.t0).count() - e.load_adj;
    if (e.full && e.ld_active && load_ms() > 0) { const long long el = std::chrono::duration_cast<std::chrono::milliseconds>(now - e.ld_start).count(); if (el > load_ms()) r -= el - load_ms(); }
    return r;
}
inline long long raw_ms(const Eng &e, Clock::time_point now) { return std::chrono::duration_cast<std::chrono::milliseconds>(now - e.t0).count(); }
inline void publish(Eng &e, bool have_delta = false, long long delta = 0, int stage = -1, std::uint32_t il = 0, bool gold = false, bool pb = false) {
    std::lock_guard<std::mutex> l(st_m());
    State &s = st_ref();
    s.running = e.running, s.practice = e.practice;
    s.hidden = e.hidden;
    s.ended = e.ended, s.end_kind = e.end_kind, s.final_ms = e.final_ms, s.final_il = e.final_il, s.new_record = e.new_record, s.beat_chosen = e.beat_chosen, s.rec_vs_ghost = e.rec_ghost, s.rec_prev_frames = e.rec_prev, s.full_kind = e.full;
    s.category = e.cat;
    s.load_adj_ms = e.load_adj, s.load_active = e.full && e.ld_active && load_ms() > 0, s.load_allow_ms = e.full ? load_ms() : 0;   // B114 design: loads are normalised for full runs only
    s.load_start_steady_ms = std::chrono::duration_cast<std::chrono::milliseconds>(e.ld_start.time_since_epoch()).count();
    s.splits = static_cast<int>(e.splits.size()), s.segment = s.splits;
    s.segments_known = static_cast<int>(e.db.pb.size());
    s.pb_total_ms = e.db.pb_total;
    if (e.running) s.rta_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - e.t0).count(), s.t0_steady_ms = std::chrono::duration_cast<std::chrono::milliseconds>(e.t0.time_since_epoch()).count();
    if (stage >= 0) { s.last_stage = stage, s.last_split_rta_ms = e.last_split_rta, s.last_il_frames = il, s.last_has_delta = have_delta, s.last_delta_ms = delta, s.last_gold = gold, s.last_pb = pb; }
}
inline void do_reset(Eng &e, std::uint64_t frame, const char *why) {
    const bool was = e.running;
    const long long rta = was ? norm_ms(e, Clock::now()) : 0;
    if (e.gt_paused) { ls_send("unpausegametime"); e.gt_paused = false; }
    std::fprintf(stderr, "[skyo-speedrun] RESET at field %llu (%s): run was %s%s, %zu split(s), RTA %s\n", static_cast<unsigned long long>(frame), why, was ? "running" : (e.ended ? "stopped at the mission's end" : "stopped"), e.practice ? " (practice)" : "", e.splits.size(), fmt_ms(was ? rta : e.final_ms).c_str());
    ls_send("reset");
    e.running = false, e.practice = false, e.splits.clear(), e.done.clear(), e.last_split_rta = 0;
    e.ended = false, e.new_record = false, e.beat_chosen = false, e.rec_ghost = false, e.end_kind = 0, e.final_ms = 0, e.final_il = 0, e.rec_prev = 0, e.full = false;
    e.end_p8c_seen = false, e.end_ld_run = 0, e.hidden = false;
    e.load_adj = 0, e.load_real_sum = 0, e.loads = 0, e.ld_active = false, e.ld_on_run = e.ld_off_run = 0;
    db_save(e.db);
    publish(e);
    { std::lock_guard<std::mutex> l(st_m()); State &s = st_ref(); s.rta_ms = 0, s.last_stage = -1, s.last_split_rta_ms = 0, s.last_il_frames = 0, s.last_has_delta = false, s.last_delta_ms = 0, s.last_gold = false, s.last_pb = false; }
}
inline bool opt_loading_now() { return g_loading.load(); }
inline void do_start(Eng &e, std::uint64_t frame, const char *why) {
    if (e.running || !e.splits.empty()) do_reset(e, frame, "restart");
    e.running = true, e.practice = false, e.t0 = Clock::now(), e.cmp = e.db.pb, e.flight_paused = false;
    e.ended = false, e.new_record = false, e.beat_chosen = false, e.rec_ghost = false, e.end_kind = 0, e.final_ms = 0, e.final_il = 0, e.rec_prev = 0;
    e.end_p8c_seen = false, e.end_ld_run = 0, e.hidden = false;
    e.cat = category();
    e.full = !end_on_mission() || e.cat != kLevels;   // B114: kind = mission (ends with the mission) | full (the run goes on: B113 behaviour; a future New Game run would be this kind)
    e.load_adj = 0, e.load_real_sum = 0, e.loads = 0, e.ld_active = false, e.ld_on_run = e.ld_off_run = 0;
    e.il_armed = false;
    if (e.full && load_ms() > 0 && opt_loading_now()) e.ld_active = true, e.ld_start = e.t0, e.ld_on_run = 3;   // started inside a loading screen (retry): that load counts from the start
    std::fprintf(stderr, "[skyo-speedrun] START at field %llu (%s): %s run [%s], loads count %s; comparing with %s (%zu segment(s))\n", static_cast<unsigned long long>(frame), why, e.full ? "full (goes on over missions)" : "mission (ends with the mission; timed by the game's mission timer)", category_name(e.cat), e.full ? (load_ms() > 0 ? (std::to_string(load_ms()) + " ms each").c_str() : "their real time") : "not at all (mission runs)", e.cmp.empty() ? "no PB yet" : ("PB " + fmt_ms(e.db.pb_total)).c_str(), e.cmp.size());
    ls_send("starttimer");
    publish(e);
}
inline void do_stop(Eng &e, std::uint64_t frame, int kind, std::uint32_t tmr, const char *why);
inline void do_split(Eng &e, std::uint64_t frame, std::uint32_t stage, std::uint32_t tmr) {
    if (e.done.count(static_cast<int>(stage))) {
        std::fprintf(stderr, "[skyo-speedrun] clear of stage %u (0x%X) at field %llu ignored: this stage is already split in this run\n", stage, stage, static_cast<unsigned long long>(frame));
        return;
    }
    const long long rta = norm_ms(e, Clock::now());   // B114: loads normalised
    const long long seg = rta - e.last_split_rta;
    Split sp{static_cast<int>(stage), rta, seg, tmr, e.flight_paused, e.practice};
    e.splits.push_back(sp);
    e.done.insert(sp.stage);
    e.last_split_rta = rta;
    bool have_delta = false;
    long long delta = 0;
    for (const Seg &c : e.cmp) if (c.stage == sp.stage) { have_delta = true, delta = rta - c.cum_ms; break; }
    std::string dtxt = have_delta ? fmt_ms(delta, true) : std::string("none");
    bool pb = false, gold = false, bil = false;
    if (new_record_on() && !e.practice) {   // B114: NEW RECORD = faster than the stored best: the loaded ghost's clear time (SKYO_GHOST on and a ghost for this stage / mode / aircraft), else the best IL time of the stage (a flight without a pause)
        const bool gh = ghost::on() && ghost::g_info_loaded.load();
        const bool lib = ghost::library_on();
        std::uint32_t prev = 0;
        if (lib) {   // B115: the stage's FASTEST time (the fastest ghost, or the best IL time when that is lower), not the ghost that was chosen to race
            const std::uint32_t fg = gh ? ghost::g_info_fastest.load() : 0u;
            std::uint32_t bi = 0;
            if (!sp.paused) { auto b = e.db.best_il.find(sp.stage); if (b != e.db.best_il.end()) bi = b->second; }
            prev = fg == 0 ? bi : bi == 0 ? fg : std::min(fg, bi);
            if (prev != 0 && tmr < prev) {
                e.new_record = true, e.rec_ghost = fg != 0 && prev == fg, e.rec_prev = prev;
                std::fprintf(stderr, "[skyo-speedrun] NEW RECORD at field %llu: stage %u (0x%X) mission time %s (timer %u) beats the fastest %s %s (timer %u) by %s\n", static_cast<unsigned long long>(frame), stage, stage, fmt_il(tmr).c_str(), tmr,
                             e.rec_ghost ? "ghost" : "best IL time", fmt_il(prev).c_str(), prev, fmt_ms(static_cast<long long>(prev - tmr) * 1000 / 60).c_str());
            } else if (gh && ghost::g_info_other.load()) {
                const std::uint32_t ch = ghost::g_info_clear.load();
                if (ch != 0 && tmr < ch) {
                    e.beat_chosen = true, e.rec_prev = ch;
                    std::fprintf(stderr, "[skyo-speedrun] BEAT CHOSEN GHOST at field %llu: stage %u (0x%X) mission time %s (timer %u) beats the chosen ghost %s (timer %u) by %s, but not the fastest (%s)\n", static_cast<unsigned long long>(frame), stage, stage,
                                 fmt_il(tmr).c_str(), tmr, fmt_il(ch).c_str(), ch, fmt_ms(static_cast<long long>(ch - tmr) * 1000 / 60).c_str(), fmt_il(prev).c_str());
                }
            } else if (prev == 0) std::fprintf(stderr, "[skyo-speedrun] no stored best for stage %u (0x%X): nothing to beat (the first clear sets it)\n", stage, stage);
        } else {
        if (gh) prev = ghost::g_info_clear.load();
        else if (!sp.paused) { auto b = e.db.best_il.find(sp.stage); if (b != e.db.best_il.end()) prev = b->second; }
        if (prev != 0 && tmr < prev) {
            e.new_record = true, e.rec_ghost = gh, e.rec_prev = prev;
            std::fprintf(stderr, "[skyo-speedrun] NEW RECORD at field %llu: stage %u (0x%X) mission time %s (timer %u) beats the %s %s (timer %u) by %s\n", static_cast<unsigned long long>(frame), stage, stage, fmt_il(tmr).c_str(), tmr,
                         gh ? "ghost" : "best IL time", fmt_il(prev).c_str(), prev, fmt_ms(static_cast<long long>(prev - tmr) * 1000 / 60).c_str());
        } else if (prev == 0) std::fprintf(stderr, "[skyo-speedrun] no stored best for stage %u (0x%X): nothing to beat (the first clear sets it)\n", stage, stage);
        }
    }
    if (!e.practice) {
        auto g = e.db.gold.find(sp.stage);
        if (g == e.db.gold.end() || seg < g->second) { e.db.gold[sp.stage] = seg; gold = true; }
        if (!sp.paused) {
            auto b = e.db.best_il.find(sp.stage);
            if (b == e.db.best_il.end() || tmr < b->second) { e.db.best_il[sp.stage] = tmr; bil = true; }
        }
        if (e.splits.size() > e.db.pb.size() || (e.splits.size() == e.db.pb.size() && rta < e.db.pb_total)) {
            e.db.pb.clear();
            for (const Split &s : e.splits) e.db.pb.push_back({s.stage, s.rta_ms, s.seg_ms, s.il});
            e.db.pb_total = rta;
            pb = true;
        }
    }
    std::fprintf(stderr, "[skyo-speedrun] SPLIT %zu at field %llu: stage=%u (0x%X) rta=%s seg=%s il=%s (timer %u) delta_pb=%s paused_in_flight=%d quickload_mark=%d%s%s%s\n",
                 e.splits.size(), static_cast<unsigned long long>(frame), stage, stage, fmt_ms(rta).c_str(), fmt_ms(seg).c_str(), fmt_il(tmr).c_str(), tmr, dtxt.c_str(), sp.paused ? 1 : 0, sp.ql ? 1 : 0,
                 pb ? " NEW-PB" : "", gold ? " GOLD" : "", bil ? " BEST-IL" : "");
    ls_send("split");
    if (!e.practice) db_save(e.db);
    publish(e, have_delta, delta, sp.stage, tmr, gold, pb);
    if (e.full && final_stage() >= 0 && static_cast<int>(stage) == final_stage()) do_stop(e, frame, 1, tmr, "final stage cleared (SKYO_SPEEDRUN_FINAL_STAGE)");   // B114 hook: a full run ends at the configured last mission
    else if (end_on_mission() && !e.full) do_stop(e, frame, 1, tmr, "mission cleared");   // B114: a single-mission run stops at its clear (after the split)
}
// B114: the run stops at its mission's end: the timer is frozen and stays on the panel (ended) until the next start. kind 1 clear, 2 fail, 3 pause EXIT, 4 RETRY (a new run starts at once, see the engine)
inline void do_stop(Eng &e, std::uint64_t frame, int kind, std::uint32_t tmr, const char *why) {
    if (!e.running) return;
    const Clock::time_point now = Clock::now();
    if (e.ld_active && e.full) {   // a load that is still on at the end counts up to now
        const long long real = std::chrono::duration_cast<std::chrono::milliseconds>(now - e.ld_start).count();
        e.load_real_sum += real, ++e.loads, e.load_adj += real - load_ms();
        e.ld_active = false;
    }
    const long long raw = raw_ms(e, now), norm = raw - e.load_adj;
    e.end_p8c_seen = false, e.end_ld_run = 0, e.hidden = false;   // B123: the results context starts here
    e.running = false, e.ended = true, e.end_kind = kind, e.final_ms = (e.full && load_ms() > 0) ? norm : raw, e.final_il = tmr;   // mission run: final_ms = the real time from Begin Mission (secondary line); its main time is the mission timer
    if (kind != 1) e.new_record = false;
    if (e.gt_paused) { ls_send("unpausegametime"); e.gt_paused = false; }
    if (kind != 1) ls_send("reset");
    char lt[160];
    if (!e.full) std::snprintf(lt, sizeof lt, "mission run: timed by the game's mission timer, briefing and loads not counted; %d load(s) %.2f s real", e.loads, e.load_real_sum / 1000.0);
    else if (load_ms() > 0) std::snprintf(lt, sizeof lt, "loads normalised: %d load(s) %.2f s -> %.2f s", e.loads, e.load_real_sum / 1000.0, e.loads * load_ms() / 1000.0);
    else std::snprintf(lt, sizeof lt, "loads not normalised (SKYO_SPEEDRUN_LOAD_MS off): %d load(s) %.2f s counted as they were", e.loads, e.load_real_sum / 1000.0);
    std::fprintf(stderr, "[skyo-speedrun] STOP at field %llu (%s): rta %s, shown time %s (%s); mission timer %u (%s)%s\n", static_cast<unsigned long long>(frame), why, fmt_ms(raw).c_str(), fmt_ms(e.final_ms).c_str(), lt, tmr, fmt_il(tmr).c_str(), e.new_record ? " NEW RECORD" : "");
    publish(e);
}
template <class Rd> inline void engine(const std::uint8_t *ram, std::uint64_t frame, Rd rd) {
    Eng &e = eng();
    if (!e.inited) {
        e.inited = true;
        e.vk_start = env_int("SKYO_SPEEDRUN_KEY", 0x6A), e.vk_reset = env_int("SKYO_SPEEDRUN_RESET_KEY", 0x6F);
        db_load(e.db);
        publish(e);
    }
    if (e.vk_start) { const bool k = (GetAsyncKeyState(e.vk_start) & 0x8000) != 0; if (k && !e.k_start_last) do_start(e, frame, "key: reset and start"); e.k_start_last = k; }
    if (e.vk_reset) { const bool k = (GetAsyncKeyState(e.vk_reset) & 0x8000) != 0; if (k && !e.k_reset_last) do_reset(e, frame, "key: reset"); e.k_reset_last = k; }
    if (e.cat_seen != category()) {   // B114 item 6: the category changed (menu): a run of the old category is cleared
        if (e.cat_seen >= 0) { std::fprintf(stderr, "[skyo-speedrun] CATEGORY changed to %s at field %llu%s\n", category_name(category()), static_cast<unsigned long long>(frame), e.running || e.ended ? ": the run is cleared" : ""); if (e.running || e.ended) do_reset(e, frame, "category changed"); }
        e.cat_seen = category();
    }
    const std::uint32_t stage = rd(0x282EA4), clr = rd(0x283FBC), tmr = rd(0x283F00), demo = rd(0x283F80), p8c = rd(0x282E8C), p48 = rd(0x283F48);
    const std::uint32_t ql = g_ql.load();
    if (ql != e.ql_seen) {   // a quick load restored the timer and the clear word: the same clear can fire again; this run is practice from now
        e.ql_seen = ql;
        e.resync = true;
        if (e.running && !e.practice) { e.practice = true; std::fprintf(stderr, "[skyo-speedrun] PRACTICE mark at field %llu: a quick load in a running run (no PB / gold / best IL from this run)\n", static_cast<unsigned long long>(frame)); }
    }
    const bool pause = p8c == 1 && p48 != 0;
    if (tmr == 0) e.il_armed = true;
    if (hud_on()) { std::lock_guard<std::mutex> l(st_m()); State &s = st_ref(); s.il_frames = tmr, s.in_flight = demo == 0 && tmr != 0 && e.il_armed; }   // B112: for the on-screen timer
    {   // B112 SKYO_SPEEDRUN_AUTOSTART: Begin Mission = the game reads PICITEM.DAT
        const std::uint32_t pc = g_pic.load();
        if (pc != e.pic_seen) {
            e.pic_seen = pc;
            std::string path;
            { std::lock_guard<std::mutex> l(pic_m()); path = pic_path(); }
            const int mode = autostart_mode();
            // B123: the read is not Begin Mission alone (sr07: a briefing option reads it too, with no flight after it). With the switch on, LEVELS (SKYO_SPEEDRUN_LEVEL_START) and NG+ (SKYO_SPEEDRUN_BM_CONFIRM) only note it and start at the flight start
            const bool defer = category() == kLevels ? level_start_on() : (category() == kNgPlus && bm_confirm_on());
            if (mode == 0) { /* keys only */ }
            else if (demo != 0) std::fprintf(stderr, "[skyo-speedrun] AUTOSTART ignored at field %llu: demo flag 0x283F80 = %u (attract demo / replay), file %s\n", static_cast<unsigned long long>(frame), demo, path.c_str());
            else if (mode == 1 && e.running && !(end_on_mission() && !e.full)) std::fprintf(stderr, "[skyo-speedrun] AUTOSTART mode run at field %llu: file %s read (hook at field %llu), the timer is already running: nothing to do (stage word 0x%X)\n", static_cast<unsigned long long>(frame), path.c_str(), static_cast<unsigned long long>(g_pic_field.load()), stage);
            else if (defer) {
                if (e.pic_pend) std::fprintf(stderr, "[skyo-speedrun] AUTOSTART: the read at field %llu is replaced by this one (it had no flight after it: a briefing option, not Begin Mission)\n", static_cast<unsigned long long>(e.pic_frame));
                e.pic_pend = true, e.pic_t = Clock::now() - std::chrono::milliseconds(17), e.pic_frame = frame;
                e.pl_active = false, e.pl_on_run = e.pl_off_run = e.pl_loads = 0, e.pl_adj = e.pl_real = 0;
                std::fprintf(stderr, "[skyo-speedrun] AUTOSTART deferred at field %llu: file %s read (hook at field %llu, stage word 0x%X, timer word %u): %s starts when the level loads (the mission timer 0x283F00 counts from 0 in a flight), not at this read (SKYO_SPEEDRUN_%s=0 = start here as B122); a read with no flight within %d fields was a briefing option\n",
                             static_cast<unsigned long long>(frame), path.c_str(), static_cast<unsigned long long>(g_pic_field.load()), stage, tmr, category_name(category()), category() == kLevels ? "LEVEL_START" : "BM_CONFIRM", kPendFields);
            } else {
                if (category() != kLevels && stage != 0) std::fprintf(stderr, "[skyo-speedrun] %s start: Begin Mission at stage word 0x%X (not checked against The Adventure Begins: stage numbers are not verified)\n", category_name(category()), stage);
                std::fprintf(stderr, "[skyo-speedrun] AUTOSTART mode %s at field %llu: file %s read (hook at field %llu, stage word 0x%X, timer word %u, demo %u)%s\n", mode == 1 ? "run" : "mission", static_cast<unsigned long long>(frame), path.c_str(), static_cast<unsigned long long>(g_pic_field.load()), stage, tmr, demo,
                             e.running ? ": resetting the running run first" : "");
                do_start(e, frame, mode == 1 ? "AUTOSTART run: Begin Mission" : "AUTOSTART mission: Begin Mission");
            }
        }
        if (e.pic_pend && frame > e.pic_frame + kPendFields) {
            e.pic_pend = false;
            std::fprintf(stderr, "[skyo-speedrun] AUTOSTART: the PICITEM.DAT read at field %llu had no flight start within %d fields: a briefing option, not Begin Mission (no run started)\n", static_cast<unsigned long long>(e.pic_frame), kPendFields);
        }
        if (e.pic_pend && !e.running && load_ms() > 0 && category() == kNgPlus) {   // loading screens between the read and the flight: they count SKYO_SPEEDRUN_LOAD_MS each (same debounce as a running full run)
            const bool ld = g_loading.load();
            const Clock::time_point now = Clock::now();
            if (ld) { e.pl_off_run = 0; if (++e.pl_on_run == 3 && !e.pl_active) { e.pl_active = true; e.pl_start = now - std::chrono::milliseconds(33); } }
            else {
                if (e.pl_off_run == 0) e.pl_off_at = now;
                e.pl_on_run = 0;
                if (++e.pl_off_run >= 20 && e.pl_active) { e.pl_active = false; const long long real = std::chrono::duration_cast<std::chrono::milliseconds>(e.pl_off_at - e.pl_start).count(); e.pl_real += real, ++e.pl_loads, e.pl_adj += real - load_ms(); }
            }
        }
    }
    // B123 SKYO_SPEEDRUN_HIDE_IDLE: a stopped run (CLEARED / FAILED / QUIT) stays on screen through the game's results: the in-flight clear picture and the pause / results menu (0x282E8C == 1). It goes when that menu is left (0x282E8C back to 0 after it was 1: NEXT / RETRY / EXIT chosen),
    // at a loading screen (3 fields), at a new flight (timer back to 0) or in a replay. A new start shows it again at once.
    if (hide_idle_on() && e.ended && !e.running && !e.hidden) {
        if (p8c == 1) e.end_p8c_seen = true;
        e.end_ld_run = g_loading.load() ? e.end_ld_run + 1 : 0;
        const char *why = (e.end_p8c_seen && p8c == 0) ? "the results menu was left" : e.end_ld_run >= 3 ? "a loading screen" : (e.have && tmr == 0 && e.last_tmr != 0) ? "a new flight (timer back to 0)" : demo != 0 ? "a replay / demo" : nullptr;
        if (why) {
            e.hidden = true;
            std::fprintf(stderr, "[skyo-speedrun] PANEL hidden at field %llu: the stopped run's results are over (%s); no run is running (SKYO_SPEEDRUN_HIDE_IDLE=0 = keep it as B122)\n", static_cast<unsigned long long>(frame), why);
            publish(e);
        }
    }
    {   // B124 SKYO_SPEEDRUN_EARLY_PANEL: LEVELS, a Begin Mission read is pending, the flight picture is up (flight_note) and the mission timer has not started: the panel shows 0:00.00 now, the run still starts at the timer's first count
        const bool want = early_panel_on() && level_start_on() && category() == kLevels && autostart_mode() != 0 && e.pic_pend && !e.running && demo == 0 && tmr == 0 && rd(0x283F7C) == 0 && g_flight_now.load() == 1;
        if (want != e.early_pub) {
            e.early_pub = want;
            { std::lock_guard<std::mutex> l(st_m()); State &s = st_ref(); s.early = want; }
            std::fprintf(stderr, "[skyo-speedrun] EARLY PANEL %s at field %llu: %s (SKYO_SPEEDRUN_EARLY_PANEL=0 = the panel appears at the timer's first count as B123)\n", want ? "SHOWN" : "hidden", static_cast<unsigned long long>(frame),
                         want ? "LEVELS run pending, flight picture is up, mission timer 0: 0:00.00 until the timer starts" : "the run started, or the flight ended / the read expired without a timer start");
        }
    }
    if (e.running && e.full && load_ms() > 0) {   // B114 SKYO_SPEEDRUN_LOAD_MS (full runs only): loading screens inside the run (the renderer's picture class, debounced: 3 fields on, 20 fields off so a fade between two loading pictures stays one load)
        const bool ld = g_loading.load();
        const Clock::time_point now = Clock::now();
        if (ld) { e.ld_off_run = 0; if (++e.ld_on_run == 3 && !e.ld_active) { e.ld_active = true; e.ld_start = now - std::chrono::milliseconds(33); } }
        else {
            if (e.ld_off_run == 0) e.ld_off_at = now;
            e.ld_on_run = 0;
            if (++e.ld_off_run >= 20 && e.ld_active) {
                e.ld_active = false;
                const long long real = std::chrono::duration_cast<std::chrono::milliseconds>(e.ld_off_at - e.ld_start).count();
                e.load_real_sum += real, ++e.loads, e.load_adj += real - load_ms();
                std::fprintf(stderr, "[skyo-speedrun] LOAD %d at field %llu: loading screen %.2f s real, counted %.2f s\n", e.loads, static_cast<unsigned long long>(frame), real / 1000.0, load_ms() / 1000.0);
            }
        }
    }
    if (demo != 0) {   // replay / attract demo: nothing counts
        e.last_clr = clr, e.last_tmr = tmr, e.have = true, e.resync = false;
        if (e.running) publish(e);
        return;
    }
    if (pause != e.paused_now) {
        e.paused_now = pause;
        if (pause) {
            e.flight_paused = true;
            if (e.running && ls_gt_on() && !e.gt_paused) { ls_send("pausegametime"); e.gt_paused = true; }
        } else if (e.gt_paused) { ls_send("unpausegametime"); e.gt_paused = false; }
    }
    if (e.have && tmr == 0 && e.last_tmr != 0) e.flight_paused = false;   // a new flight (retry / next mission): the timer was zeroed
    // B123: the flight start = the mission timer 0x283F00 counting from 0. LEVELS (SKYO_SPEEDRUN_LEVEL_START) starts here whether or not a PICITEM.DAT read came first; NG+ (SKYO_SPEEDRUN_BM_CONFIRM) only after one
    if (e.have && !e.resync && e.last_tmr == 0 && tmr != 0 && autostart_mode() != 0 && (category() == kLevels ? level_start_on() : (category() == kNgPlus && bm_confirm_on()))) {
        const bool lv = category() == kLevels;
        const std::uint32_t gmode = rd(0x283F7C);
        const bool pend = e.pic_pend;
        e.pic_pend = false;
        const int mode = autostart_mode();
        if (!pend && !lv) std::fprintf(stderr, "[skyo-speedrun] flight start at field %llu (timer 0 -> %u, stage 0x%X): no Begin Mission read before it, NG+ does not start (SKYO_SPEEDRUN_BM_CONFIRM)\n", static_cast<unsigned long long>(frame), tmr, stage);
        else if (lv && gmode != 0) std::fprintf(stderr, "[skyo-speedrun] flight start at field %llu (timer 0 -> %u, stage 0x%X): game mode word 0x283F7C = %u is not a mission (0): LEVELS does not start\n", static_cast<unsigned long long>(frame), tmr, stage, gmode);
        else if (e.running && !pend) { /* a run that is already running (retry start): nothing */ }
        else if (mode == 1 && e.running && !(end_on_mission() && !e.full)) std::fprintf(stderr, "[skyo-speedrun] flight start at field %llu: the timer is already running (full run): nothing to do (stage word 0x%X)\n", static_cast<unsigned long long>(frame), stage);
        else {
            std::fprintf(stderr, "[skyo-speedrun] flight start at field %llu (mission timer 0 -> %u, stage word 0x%X, mode word %u, %s): starting the %s run%s\n", static_cast<unsigned long long>(frame), tmr, stage, gmode,
                         pend ? "Begin Mission read at the briefing before it" : "no Begin Mission read seen", category_name(category()), e.running ? " (resetting the running run first)" : "");
            do_start(e, frame, lv ? "AUTOSTART: the level loaded (mission timer started)" : "AUTOSTART run: Begin Mission (flight start confirmed)");
            e.il_armed = true;   // the timer was seen at 0 just before this field
            if (pend) {   // the real time counts from the Begin Mission read (the briefing before it does not, loading screens in between count as in a full run)
                e.t0 = e.pic_t;
                if (e.full && load_ms() > 0) e.load_adj = e.pl_adj, e.load_real_sum = e.pl_real, e.loads = e.pl_loads;
                std::fprintf(stderr, "[skyo-speedrun] START: real time counts from the Begin Mission read at field %llu (%llu fields = %.1f s before the flight start; %d loading screen(s) in between)\n", static_cast<unsigned long long>(e.pic_frame), static_cast<unsigned long long>(frame - e.pic_frame), (frame - e.pic_frame) / 60.0, e.pl_loads);
            }
            publish(e);
        }
    }
    if (autostart_test() && !e.autostarted && !e.running && tmr != 0) { e.autostarted = true; do_start(e, frame, "test aid SKYO_SPEEDRUN_AUTOSTART_TEST at the first flight"); }
    if (e.have && !e.resync && e.last_clr == 0 && (clr & 1u)) {
        e.retry_ok = false;
        if (e.running) do_split(e, frame, stage, tmr);
        else std::fprintf(stderr, "[skyo-speedrun] clear of stage %u (0x%X) at field %llu while the timer is stopped (not counted; Numpad * starts it)\n", stage, stage, static_cast<unsigned long long>(frame));
    }
    if (e.have && !e.resync && end_on_mission() && clr != e.last_clr) {   // B114 SKYO_SPEEDRUN_END_ON_MISSION: the end word's other values (verified: fail 0xA0000000, then 0xA4000000 on retry from the fail menu; pause RETRY 0x84000000; pause EXIT 0xC0000000)
        const std::uint32_t nb = clr & ~e.last_clr;
        const int kind = (nb & 0x04000000u) ? 4 : (nb & 0x40000000u) ? 3 : (nb & 0x20000000u) ? 2 : 0;
        if (kind) {
            const char *nm = kind == 4 ? "RETRY" : kind == 3 ? "pause EXIT" : "FAIL";
            const bool had = e.running && !e.full;
            if (had) {
                std::fprintf(stderr, "[skyo-speedrun] mission end at field %llu: %s (end word 0x%08X, timer %u)\n", static_cast<unsigned long long>(frame), nm, clr, tmr);
                do_stop(e, frame, kind, tmr, nm);
                e.retry_ok = kind == 2;
            }
            if (kind == 3) e.retry_ok = false;
            if (kind == 4 && !e.full && (had || e.retry_ok)) {   // RETRY has no Begin Mission: a new run starts at the retry (pause RETRY of a running run, or RETRY from the fail menu of the run that failed)
                e.retry_ok = false;
                do_start(e, frame, "start: retry");
            }
        }
    }
    e.resync = false;
    e.last_clr = clr, e.last_tmr = tmr, e.have = true;
    if (e.running) publish(e);
}
}   // namespace detail

inline void on_quick_load() { detail::g_ql.fetch_add(1); }
// B112: called by the runtime for every file the game searches on the disc (skyo_vr_file_open, any thread). Cheap: a tail compare; does nothing unless SKYO_SPEEDRUN_AUTOSTART or SKYO_SR_LOG is on.
inline void on_file_open(const char *path) {
    if (!path || !(autostart_mode() || opt::sr_on())) return;
    const char *base = path;
    for (const char *c = path; *c; ++c) if (*c == '\\' || *c == '/' || *c == ':') base = c + 1;
    static const char want[] = "PICITEM.DAT";
    for (int i = 0; i < 11; ++i) { char c = base[i]; if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 32); if (c != want[i]) return; }
    if (base[11] && base[11] != ';') return;
    { std::lock_guard<std::mutex> l(detail::pic_m()); detail::pic_path() = path; }
    detail::g_pic_field.store(detail::g_field.load());
    detail::g_pic.fetch_add(1);
}

// ---- SKYO_SR_LOG extras (B111) -------------------------------------------------------------------------------------------------------------------------------------------
inline void sr_extras(const std::uint8_t *ram, std::uint64_t frame) {
    auto rd32 = [&](std::uint32_t a) { std::uint32_t v; std::memcpy(&v, ram + a, 4); return v; };
    static bool have = false;
    static std::uint32_t last_hash = 0, last_tmr = 0, last_stage = ~0u;
    static std::uint64_t last_st = 0;
    static int lines = 0;
    // (a) FNV-1a of the career block 0x382580 .. +0xD9D0, once per field; after 400 lines only every 120th change is written (a block that changes every field would flood the log)
    std::uint32_t h = 2166136261u;
    for (std::uint32_t i = 0; i < 0xD9D0u; ++i) h = (h ^ ram[0x382580u + i]) * 16777619u;
    static unsigned long long changes = 0;
    if (!have || h != last_hash) {
        ++changes;
        if (lines < 400 || changes % 120 == 0) { ++lines; std::fprintf(stderr, "[skyo-sr] field %llu t=%lldms career block 0x382580+0xD9D0 FNV-1a=%08x (was %08x)%s\n", static_cast<unsigned long long>(frame), opt::sr_ms(), h, have ? last_hash : 0u, lines == 400 ? " (further changes: every 120th only)" : ""); }
        last_hash = h;
    }
    // (b) the stage-time table entry of the current stage
    const std::uint32_t stage = rd32(0x282EA4);
    if (stage < 0x400u) {
        std::uint64_t v;
        std::memcpy(&v, ram + 0x382580u + stage * 8u + 0xA48u, 8);
        if (!have || stage != last_stage || v != last_st) {
            std::fprintf(stderr, "[skyo-sr] field %llu t=%lldms stage-time entry 0x%X (stage %u) = %016llx%s\n", static_cast<unsigned long long>(frame), opt::sr_ms(), 0x382580u + stage * 8u + 0xA48u, stage,
                         static_cast<unsigned long long>(v), have && stage == last_stage ? " (changed)" : "");
            last_st = v, last_stage = stage;
        }
    }
    // (c) the timer's 0 -> nonzero edge
    const std::uint32_t tmr = rd32(0x283F00);
    if (have && last_tmr == 0 && tmr != 0) std::fprintf(stderr, "[skyo-sr] field %llu t=%lldms EVENT timer 0 -> nonzero: value=%u stage=%u\n", static_cast<unsigned long long>(frame), opt::sr_ms(), tmr, stage);
    last_tmr = tmr;
    have = true;
}

// called first thing at every game vblank (flat and VR)
inline void poll(const std::uint8_t *ram, std::uint64_t frame) {
    static bool logged = false;
    if (!logged) {
        logged = true;
        std::fprintf(stderr, "[skyo-speedrun] B114 switches: SKYO_SPEEDRUN_MENU %s (PC OPTIONS page SPEEDRUN; ON also means panel + autostart run unless SKYO_SPEEDRUN_HUD / _AUTOSTART say otherwise), SKYO_SPEEDRUN_END_ON_MISSION %s (a run started by Begin Mission or Numpad * ends at clear / fail / EXIT / RETRY; RETRY starts a new run; 0 = B113: one run over all missions), SKYO_SPEEDRUN_NEW_RECORD %s, SKYO_SPEEDRUN_GHOST_TIME %s (ghost clear time on the panel), SKYO_SPEEDRUN_LOAD_MS %s (FULL runs only (the future New Game run, or END_ON_MISSION=0): each loading screen counts this long; 0 or off = real time. Mission runs are timed by the game's mission timer: briefing and loads do not count, so this has no effect on them)\n",
                     menu_on() ? "ON" : "off", end_on_mission() ? "ON" : "off", new_record_on() ? "ON" : "off", ghost_time_on() ? "ON" : "off", load_ms() > 0 ? (std::to_string(load_ms()) + " ms").c_str() : "off (real time)");
        std::fprintf(stderr, "[skyo-speedrun] CATEGORY %s (SKYO_SPEEDRUN_CATEGORY levels | ngplus | any; LEVELS = single missions timed by the mission timer; NG+ = full run from Begin Mission; ANY%% = full run, Numpad * only until New Game detection is added); SKYO_SPEEDRUN_FINAL_STAGE %d (-1 = none: a full run ends only by Numpad /)\n", category_name(category()), final_stage());
        std::fprintf(stderr, "[skyo-speedrun] SKYO_SPEEDRUN %s (timer engine: Numpad * = reset and start, Numpad / = reset; keys SKYO_SPEEDRUN_KEY / SKYO_SPEEDRUN_RESET_KEY = virtual-key code, 0 = none; split on each mission clear, once per stage per run)\n", on() ? "ON" : "off");
        std::fprintf(stderr, "[skyo-speedrun] SKYO_LIVESPLIT %s (starttimer / split / reset to \\\\.\\pipe\\LiveSplit; needs SKYO_SPEEDRUN=1)\n", ls_on() ? "ON" : (env_on("SKYO_LIVESPLIT") ? "off (SKYO_SPEEDRUN is off)" : "off"));
        std::fprintf(stderr, "[skyo-speedrun] SKYO_LIVESPLIT_GAMETIME %s (pausegametime / unpausegametime around the game's pause; needs SKYO_LIVESPLIT=1)\n", ls_gt_on() ? "ON" : "off");
        std::fprintf(stderr, "[skyo-speedrun] SKYO_SPEEDRUN_AUTOSTART %d (0 = keys only, 1 = run: start at Begin Mission if no run is running, 2 = mission: every Begin Mission restarts; signal: the game reads PICITEM.DAT; needs SKYO_SPEEDRUN=1%s)\n", autostart_mode(),
                     env_int("SKYO_SPEEDRUN_AUTOSTART", 0) != 0 && !on() ? "; SKYO_SPEEDRUN is off, so ignored" : "");
        std::fprintf(stderr, "[skyo-speedrun] SKYO_VR_SR_PANEL_YAW=%.1f deg (VR only, left places; 0 = B132) | SKYO_SR_PANEL_IN_EDIT=%d (1 = the panel shows, with a preview time, while its HUD page EDIT is on; 0 = B132) | SKYO_SR_PANEL_HIDE_IN_PAUSE=%d (1 = not drawn over the pause screen where they overlap; 0 = B132)\n", static_cast<double>(vr_panel_yaw()), in_edit() ? 1 : 0, hide_in_pause() ? 1 : 0);
        std::fprintf(stderr, "[skyo-speedrun] SKYO_SR_PANEL_X=%.0f (B131: the panel is shifted by this many HUD picture px, default -14 = flush with the screen edge; positive = right)\n", static_cast<double>(panel_x()));
        std::fprintf(stderr, "[skyo-speedrun] SKYO_SPEEDRUN_HUD %s (on-screen timer, flat and VR; position SKYO_SPEEDRUN_HUD_POS = %s, size SKYO_SPEEDRUN_HUD_SCALE = %d %%; needs SKYO_SPEEDRUN=1%s)\n", hud_on() ? "ON" : "off", hud_pos_text(), hud_scale_pct(),
                     env_on("SKYO_SPEEDRUN_HUD") && !on() ? "; SKYO_SPEEDRUN is off, so ignored" : "");
        std::fprintf(stderr, "[skyo-speedrun] B123 switches: SKYO_SPEEDRUN_LEVEL_START %s (LEVELS: the run starts when the level loads (the mission timer's first count), not at the PICITEM.DAT read of the briefing; 0 = B122), SKYO_SPEEDRUN_BM_CONFIRM %s (NG+: starts only when a PICITEM.DAT read is followed by a flight start; 0 = B122), SKYO_SPEEDRUN_HIDE_IDLE %s (the panel is hidden when no run is running; a stopped run's panel stays through its results menu; 0 = B122)\n",
                     level_start_on() ? "ON" : "off", bm_confirm_on() ? "ON" : "off", hide_idle_on() ? "ON" : "off");
        std::fprintf(stderr, "[skyo-speedrun] B124 switch: SKYO_SPEEDRUN_EARLY_PANEL %s (LEVELS: the panel shows 0:00.00 from the first flight field after a Begin Mission read, before the mission timer starts; 0 = as B123: from the timer's first count)\n", early_panel_on() ? "ON" : "off");
        std::fprintf(stderr, "[skyo-speedrun] SKYO_SPEEDRUN_AUTOSTART_TEST %s (test aid: starts the timer at the first flight)\n", autostart_test() ? "ON" : "off");
        if (on() && ls_on()) { detail::Ls &L = detail::ls(); std::lock_guard<std::mutex> lk(L.m); if (!L.started) { L.started = true; std::thread(detail::ls_main).detach(); } }   // connect early so the first command goes at once
    }
    detail::g_field.store(frame);
    if (!ram) return;
    {   // B123 test aid SKYO_SPEEDRUN_TEST_PIC_AT=<field>: acts as if the game had read PICITEM.DAT at that field (a briefing option that is not Begin Mission); nothing without the variable
        static const long tp = env_int("SKYO_SPEEDRUN_TEST_PIC_AT", -1);
        static bool done = false;
        if (tp >= 0 && !done && frame >= static_cast<std::uint64_t>(tp)) { done = true; std::fprintf(stderr, "[skyo-speedrun] TEST AID: PICITEM.DAT read injected at field %llu (SKYO_SPEEDRUN_TEST_PIC_AT)\n", static_cast<unsigned long long>(frame)); on_file_open("\\EDAT\\PICITEM.DAT;1"); }
    }
    if (opt::sr_on()) {
        sr_extras(ram, frame);
        static std::uint32_t pic_logged = 0;   // B112: the field of every PICITEM.DAT read, to check that it lines up with the Begin Mission press
        const std::uint32_t pc = detail::g_pic.load();
        if (pc != pic_logged) {
            pic_logged = pc;
            std::uint32_t st, dm, tm;
            std::memcpy(&st, ram + 0x282EA4, 4), std::memcpy(&dm, ram + 0x283F80, 4), std::memcpy(&tm, ram + 0x283F00, 4);
            std::string path;
            { std::lock_guard<std::mutex> l(detail::pic_m()); path = detail::pic_path(); }
            std::fprintf(stderr, "[skyo-sr] field %llu t=%lldms EVENT PICITEM.DAT read (%s; hook at field %llu): stage=0x%X timer=%u demo=%u\n", static_cast<unsigned long long>(frame), opt::sr_ms(), path.c_str(), static_cast<unsigned long long>(detail::g_pic_field.load()), st, tm, dm);
        }
    }
    {   // B114: the PC OPTIONS page SPEEDRUN switches the timer live: OFF stops and clears the run and hides the panel; ON starts again from a clean state
        detail::Eng &e = detail::eng();
        if (!on()) {
            if (e.was_on) {
                e.was_on = false;
                std::fprintf(stderr, "[skyo-speedrun] TIMER switched OFF (menu) at field %llu: the run is stopped and cleared, the panel is hidden\n", static_cast<unsigned long long>(frame));
                detail::do_reset(e, frame, "timer switched off");
            }
            return;
        }
        if (!e.was_on) {
            const bool first = !e.inited;
            e.was_on = true;
            e.have = false, e.resync = false, e.pic_seen = detail::g_pic.load(), e.ql_seen = detail::g_ql.load(), e.paused_now = false, e.flight_paused = false;
            if (!first) std::fprintf(stderr, "[skyo-speedrun] TIMER switched ON (menu) at field %llu: a run starts at the next Begin Mission (autostart %d), or Numpad *\n", static_cast<unsigned long long>(frame), autostart_mode());
        }
    }
    if (cheat::g_sports.load()) {   // B149: a flight with the Adventure Sports Model cheat is not timed: a run is cleared, none starts
        detail::Eng &e = detail::eng();
        if (e.running || e.ended) detail::do_reset(e, frame, "Sports Model cheat");
        std::uint32_t tm, cl;
        std::memcpy(&tm, ram + 0x283F00, 4), std::memcpy(&cl, ram + 0x283FBC, 4);
        e.last_tmr = tm, e.last_clr = cl, e.have = true, e.resync = false, e.il_armed = false, e.pic_pend = false, e.pic_seen = detail::g_pic.load(), e.early_pub = false;
        { std::lock_guard<std::mutex> l(detail::st_m()); State &s = detail::st_ref(); s.early = false, s.in_flight = false; }
        return;
    }
    detail::engine(ram, frame, [&](std::uint32_t a) { std::uint32_t v; std::memcpy(&v, ram + a, 4); return v; });
}

}   // namespace spd
}   // namespace skyo

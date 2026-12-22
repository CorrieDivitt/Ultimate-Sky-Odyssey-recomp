// B112 speedrun timer: the part the renderer needs (docs\SPEEDRUN.md). No operating-system declarations here: vr_render.cpp includes this after <windows.h>, vr_speedrun.h (engine, LiveSplit pipe) declares its own.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <cstring>
#include <string>

namespace skyo {
namespace spd {

using Clock = std::chrono::steady_clock;

inline bool env_on(const char *n) { const char *e = std::getenv(n); return e && e[0] == '1' && !e[1]; }
inline int env_int(const char *n, int d) { const char *e = std::getenv(n); return e && *e ? std::atoi(e) : d; }
inline bool env_is0(const char *n) { const char *e = std::getenv(n); return e && e[0] == '0' && !e[1]; }
// ---- B114: the timer's switches. on() is live: the PC OPTIONS page SPEEDRUN (key SKYO_SPEEDRUN, saves\skyo_settings.ini) changes it at once (vr_bridge.cpp opt_bridge_apply -> set_on); the real environment
// (launcher -Speedrun) gives the start value.
// SKYO_SPEEDRUN_MENU (default 1; 0 = B113: no SPEEDRUN page, and the panel / autostart need their own switches again): when 1, SKYO_SPEEDRUN=1 (menu or launcher) also means panel + autostart "run", unless SKYO_SPEEDRUN_HUD / _AUTOSTART say otherwise.
inline bool menu_on() { static const bool v = !env_is0("SKYO_SPEEDRUN_MENU"); return v; }
inline std::atomic<int> &on_atom() { static std::atomic<int> a{-1}; return a; }
inline bool on() { int v = on_atom().load(); if (v < 0) { v = env_on("SKYO_SPEEDRUN") ? 1 : 0; on_atom().store(v); } return v != 0; }
inline void set_on(bool b) { on(); on_atom().store(b ? 1 : 0); }
// SKYO_SPEEDRUN_END_ON_MISSION (default 1; 0 = B113: one run goes on over the missions): a run started by Begin Mission or Numpad * ends when its mission ends (clear, fail, pause EXIT, RETRY)
inline bool end_on_mission() { static const bool v = env_int("SKYO_SPEEDRUN_END_ON_MISSION", 1) != 0; return v; }
// SKYO_SPEEDRUN_NEW_RECORD (default 1; 0 = no NEW RECORD test / banner), SKYO_SPEEDRUN_GHOST_TIME (default 1; 0 = no ghost time line on the panel)
inline bool new_record_on() { static const bool v = env_int("SKYO_SPEEDRUN_NEW_RECORD", 1) != 0; return v; }
inline bool ghost_time_on() { static const bool v = env_int("SKYO_SPEEDRUN_GHOST_TIME", 1) != 0; return v; }
// SKYO_SPEEDRUN_LOAD_MS (default 1000; 0 or "off" = the real loading time counts, as B113): every loading screen inside a run counts this long
inline int load_ms() {
    static const int v = [] { const char *e = std::getenv("SKYO_SPEEDRUN_LOAD_MS"); if (!e || !*e) return 1000; if (!std::strcmp(e, "off") || !std::strcmp(e, "OFF")) return 0; const int x = std::atoi(e); return x < 0 ? 0 : x > 60000 ? 60000 : x; }();
    return v;
}
// B114 item 6: SKYO_SPEEDRUN_CATEGORY = levels (default; single-mission IL runs, timed by the mission timer) | ngplus (full run, starts at Begin Mission when none runs) | any (full run, starts with Numpad * until New Game detection is added). Live (PC OPTIONS row CATEGORY).
enum Category { kLevels = 0, kNgPlus = 1, kAny = 2 };
inline int parse_category(const char *v) { if (!v) return kLevels; if (!std::strcmp(v, "ngplus") || !std::strcmp(v, "ng+") || !std::strcmp(v, "NG+")) return kNgPlus; if (!std::strcmp(v, "any") || !std::strcmp(v, "any%") || !std::strcmp(v, "ANY%")) return kAny; return kLevels; }
inline std::atomic<int> &cat_atom() { static std::atomic<int> a{-1}; return a; }
inline int category() { int v = cat_atom().load(); if (v < 0) { v = parse_category(std::getenv("SKYO_SPEEDRUN_CATEGORY")); cat_atom().store(v); } return v; }
inline void set_category(const char *v) { category(); cat_atom().store(parse_category(v)); }
inline const char *category_name(int c) { return c == kNgPlus ? "NG+" : c == kAny ? "ANY%" : "LEVELS"; }
// SKYO_SPEEDRUN_FINAL_STAGE (default none): the stage number (decimal or 0x..) whose clear stops a full run (the last mission; its number is not verified, so nothing is hard-coded)
inline int final_stage() { static const int v = [] { const char *e = std::getenv("SKYO_SPEEDRUN_FINAL_STAGE"); return e && *e ? static_cast<int>(std::strtol(e, nullptr, 0)) : -1; }(); return v; }
// B123 SKYO_SPEEDRUN_LEVEL_START (default 1; 0 = B122): category LEVELS ignores the PICITEM.DAT read (it is also read when a briefing option such as CHECKPOINT RINGS opens, so it is not Begin Mission alone) and starts the run when the level loads: the mission timer 0x283F00 counts from 0 in a mission flight.
// SKYO_SPEEDRUN_BM_CONFIRM (default 1; 0 = B122): NG+ (the other category with an autostart) starts only when a PICITEM.DAT read is followed by a flight start (timer 0 -> nonzero within 1800 fields), and counts its real time from that read.
// SKYO_SPEEDRUN_HIDE_IDLE (default 1; 0 = B122): the panel is hidden when no run is running; a run that ended stays on screen through its results (the pause / results menu of the game) and goes when the game leaves them.
inline bool level_start_on() { static const bool v = env_int("SKYO_SPEEDRUN_LEVEL_START", 1) != 0; return v; }
inline bool bm_confirm_on() { static const bool v = env_int("SKYO_SPEEDRUN_BM_CONFIRM", 1) != 0; return v; }
inline bool hide_idle_on() { static const bool v = env_int("SKYO_SPEEDRUN_HIDE_IDLE", 1) != 0; return v; }
// B124 SKYO_SPEEDRUN_EARLY_PANEL (default 1; 0 = B123): LEVELS shows the panel at 0:00.00 from the first FLIGHT field after a Begin Mission read (the game's flight-loop camera build, vr_bridge flight_note), not only from the mission timer's first count ~3 s later. Times and start field unchanged.
inline bool early_panel_on() { static const bool v = env_int("SKYO_SPEEDRUN_EARLY_PANEL", 1) != 0; return v; }
inline std::atomic<int> g_flight_now{-1};   // B124: 1 = the newest classified field is a flight field, 0 = not, -1 = not classified yet (vr_bridge flight_note)
inline std::atomic<bool> g_loading{false};   // B114: the renderer's newest picture is a loading screen (vr_options_gpu.inc ovl_note_mesh; the picture fingerprint, may lag a field or two)
// ---- time text ---------------------------------------------------------------------------------------------------------------------------------------------------------
inline std::string fmt_ms(long long ms, bool sign = false) {   // [+-]h:mm:ss.mmm or m:ss.mmm
    char b[48];
    const char *sg = ms < 0 ? "-" : (sign ? "+" : "");
    if (ms < 0) ms = -ms;
    const long long h = ms / 3600000, m = ms / 60000 % 60, s = ms / 1000 % 60, f = ms % 1000;
    if (h) std::snprintf(b, sizeof b, "%s%lld:%02lld:%02lld.%03lld", sg, h, m, s, f);
    else std::snprintf(b, sizeof b, "%s%lld:%02lld.%03lld", sg, m, s, f);
    return std::string(b);
}
inline std::string fmt_il(std::uint32_t frames) {   // the game's mm:ss.ff (hundredths of a second, frames / 60)
    char b[32];
    const unsigned long long cs = static_cast<unsigned long long>(frames) * 100ull / 60ull;
    std::snprintf(b, sizeof b, "%llu:%02llu.%02llu", cs / 6000, cs / 100 % 60, cs % 100);
    return b;
}

// ---- the public read-only state (read by the on-screen timer, B112) --------------------------------------------------------------------------------------------------------------
struct State {
    bool running = false, practice = false;
    long long rta_ms = 0;               // real time since the start key (kept up to date once per field while running; frozen at reset)
    int splits = 0;                     // splits taken in this run
    int segment = 0;                    // index of the segment now running (= splits)
    int segments_known = 0;             // length of the learned list (the PB run's stage count)
    int last_stage = -1;                // stage of the last split
    long long last_split_rta_ms = 0;
    std::uint32_t last_il_frames = 0;
    bool last_has_delta = false;
    long long last_delta_ms = 0;        // RTA at the last split minus the PB's RTA at that stage
    long long pb_total_ms = 0;          // 0 = no PB yet
    // B112 (on-screen timer)
    long long t0_steady_ms = 0;         // the run's start on the steady clock (ms since its epoch): the renderer's RTA = now - this, so it ticks even between game fields
    std::uint32_t il_frames = 0;        // the game's mission timer 0x283F00 now (1/60 s), updated every field
    bool in_flight = false;             // timer word != 0 and no demo / replay
    bool last_gold = false, last_pb = false;   // the last split was a gold segment / a new PB
    // B114
    bool early = false;                 // B124 SKYO_SPEEDRUN_EARLY_PANEL: a LEVELS run is pending (Begin Mission read, flight on, mission timer still 0): the panel shows 0:00.00 before the run starts
    bool hidden = false;                // B123 SKYO_SPEEDRUN_HIDE_IDLE: the stopped run has been left (results / pause menu over, a load or a new flight): the panel is not drawn
    bool ended = false;                 // a run that stopped at its mission's end: the panel shows its final time until the next start (running is false then)
    int end_kind = 0;                   // 1 clear, 2 fail, 3 pause EXIT, 4 reset by key
    long long final_ms = 0;             // the stopped run's time (loads normalised)
    std::uint32_t final_il = 0;         // the mission timer at the end (frames)
    bool new_record = false;            // the clear beat the stored best (ghost or best IL)
    bool beat_chosen = false;           // B115: the clear beat the ghost that was chosen in the menu but not the fastest (rec_prev_frames = the chosen ghost's time)
    bool rec_vs_ghost = false;          // ... the ghost's time (else the best IL time)
    std::uint32_t rec_prev_frames = 0;  // the time that was beaten (frames)
    int category = 0;                   // Category
    bool full_kind = false;             // the run goes on over the missions (not built yet; B113 behaviour with SKYO_SPEEDRUN_END_ON_MISSION=0)
    long long load_adj_ms = 0;          // real loading time minus the allowance, summed over the closed loads (the shown time = real - this)
    bool load_active = false;           // a loading screen is on now
    long long load_start_steady_ms = 0;
    int load_allow_ms = 0;              // SKYO_SPEEDRUN_LOAD_MS (0 = real time)
};
namespace detail {
inline std::mutex &st_m() { static std::mutex *m = new std::mutex; return *m; }
inline State &st_ref() { static State *s = new State; return *s; }
}   // namespace detail
// B112 SKYO_SPEEDRUN_HUD=1 (default off, needs SKYO_SPEEDRUN=1): the on-screen timer (flat and VR). SKYO_SPEEDRUN_HUD_POS = tl tc tr ml mr bl bc br or "x,y" (HUD picture pixels, 960 x 672, the timer's top left); default ml.
// SKYO_SPEEDRUN_HUD_SCALE = percent (30..300, default 100).
// B114: the panel's switch is SKYO_SPEEDRUN_HUD (unset: on when SKYO_SPEEDRUN_MENU is on, i.e. the timer ON of the menu / launcher shows the panel; 0 = off); needs on() (live).
inline bool hud_on() { static const int e = [] { const char *v = std::getenv("SKYO_SPEEDRUN_HUD"); return (v && *v) ? (v[0] == '1' && !v[1] ? 1 : 0) : (menu_on() ? 1 : 0); }(); return e != 0 && on(); }
inline int hud_scale_pct() { static const int v = [] { int p = env_int("SKYO_SPEEDRUN_HUD_SCALE", 100); return p < 30 ? 30 : p > 300 ? 300 : p; }(); return v; }
// B131 (B16): SKYO_SR_PANEL_X = a shift of the timer panel in HUD picture pixels (960 wide), added to its place (the left places ml / tl / bl only); default -14 = the 14 px margin of the left places is gone (flush with the screen edge, so the panel ends left of the
// labels of the Mission Clear screen at 16:9). Positive = right. Not meant for the HUD page's own offset (that stays).
// B133 (VR only): the left places are also turned left on the HUD board by this many degrees (at the board's distance; default -17: the panel's right edge clears the pause screen's board and the whole HUD picture at the default HUD size; 0 = B132)
inline float vr_panel_yaw() { static const float v = [] { const char *e = std::getenv("SKYO_VR_SR_PANEL_YAW"); return e && *e ? static_cast<float>(std::atof(e)) : -17.0f; }(); return v; }
// B133: the panel is drawn (with a preview time when no run is on) while its HUD edit is active (PC OPTIONS page HUD, EDIT), in flat and VR (0 = B132: not shown there)
inline bool in_edit() { static const bool v = [] { const char *e = std::getenv("SKYO_SR_PANEL_IN_EDIT"); return !(e && e[0] == '0' && !e[1]); }(); return v; }
// B133: while the game's pause screen is up the panel is not drawn over it where they overlap (0 = B132: drawn over it)
inline bool hide_in_pause() { static const bool v = [] { const char *e = std::getenv("SKYO_SR_PANEL_HIDE_IN_PAUSE"); return !(e && e[0] == '0' && !e[1]); }(); return v; }
inline float panel_x() { static const float v = [] { const char *e = std::getenv("SKYO_SR_PANEL_X"); return e && *e ? static_cast<float>(std::atof(e)) : -14.0f; }(); return v; }
inline const char *hud_pos_text() { static const std::string v = [] { const char *e = std::getenv("SKYO_SPEEDRUN_HUD_POS"); return std::string(e && *e ? e : "ml"); }(); return v.c_str(); }
inline State state() { std::lock_guard<std::mutex> l(detail::st_m()); return detail::st_ref(); }


}   // namespace spd
}   // namespace skyo

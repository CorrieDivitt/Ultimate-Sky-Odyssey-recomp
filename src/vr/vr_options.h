// Sky Odyssey PC port: the in-game PC OPTIONS menu (B69, docs\PC_OPTIONS.md). Header only; own code (the font bitmaps in vr_optfont.h are from Arimo, SIL OFL 1.1, src\vr\fonts).
// What is here: (1) the settings file saves\skyo_settings.ini (read before every other reader in vr_bridge.cpp apply_default_env, written when the menu closes), (2) the menu state and its pad
// input (called first in skyo_vr_pad_filter: while the menu is open the game gets a neutral pad), (3) the game's context (pause / Options page) read at the vblank, (4) the picture of the menu
// and of the hint "SELECT: PC OPTIONS", composed on the CPU into one RGBA bitmap that the renderer draws as a quad (vr_render.cpp, vr_flat_render.inc).
// Switches: SKYO_PC_OPTIONS=0 = no menu, no hint, no settings file read (the old behaviour exactly); SKYO_SETTINGS_FILE=<path> | none; SKYO_PC_OPTIONS_LOG=1 = a line per state change (test).
#ifndef SKYO_VR_OPTIONS_H
#define SKYO_VR_OPTIONS_H

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "vr_optfont.h"
#include "vr_ghost_lib.h"   // B115 the ghost library (SPEEDRUN > GHOSTS)
#include "vr_hudcfg.h"      // B116 the HUD page (SKYO_HUD_MENU)

#ifdef _WIN32
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState(int vKey);
#endif

namespace skyo {
namespace opt {

inline const char *envs(const char *n) { const char *v = std::getenv(n); return v && *v ? v : nullptr; }
inline bool env_is0(const char *n) { const char *v = envs(n); return v && v[0] == '0' && !v[1]; }
inline bool enabled() { static const bool v = !env_is0("SKYO_PC_OPTIONS"); return v; }   // SKYO_PC_OPTIONS=0: nothing of this file does anything
inline bool log_on() { static const bool v = envs("SKYO_PC_OPTIONS_LOG") != nullptr; return v; }
// B73: SKYO_OPT_VIEW=0 hides the DISTANCE page (draw distance, fog) and leaves the old readers of SKYO_FAR / SKYO_VR_NO_FOG / SKYO_VR_FOG_SCALE exactly as before (the live table is never set for them)
inline bool view_on() { static const bool v = !env_is0("SKYO_OPT_VIEW"); return v; }
// B75: SKYO_OPT_VIEW_OWN=0: our own passes (own land, far land, sea, far objects) ignore the DISTANCE page (the B73 behaviour: only the game-drawn meshes and the game's far words follow it)
inline bool view_own_on() { static const bool v = !env_is0("SKYO_OPT_VIEW_OWN"); return v; }
// B76: SKYO_FOG_MODEL (default 1; 0 = exactly the B75 fog and DISTANCE page): ONE fog function from the distance of every pixel (docs\FOG.md "B76"); needs the DISTANCE page and our own passes (SKYO_OPT_VIEW, SKYO_OPT_VIEW_OWN)
inline bool fog_model_on() { static const bool v = !env_is0("SKYO_FOG_MODEL") && !env_is0("SKYO_OPT_VIEW") && !env_is0("SKYO_OPT_VIEW_OWN"); return v; }
// B77: SKYO_FOG_OWN_LIVE (default 1; 0 = as B76): while the fog model is in charge, the fog curve baked into a mesh at its build (own_fog_a / own_fog_b, B75) is NOT used by our own passes: FOG = OFF takes effect on a held picture at once
inline bool fog_own_live_on() { static const bool v = !env_is0("SKYO_FOG_OWN_LIVE"); return v; }
// B78: SKYO_OPT_FOG_ROW (default 0; 1 = the FOG row is back on the DISTANCE page and FOG ON / OFF acts as in B77). Default: no FOG row; at every draw distance except STOCK there is no fog function (the draw limit ends in the soft fade of the own passes), at STOCK the original's fog (the B76 function with D = 2000); a saved FOG value is ignored.
inline bool fog_row_on() { static const bool v = [] { const char *e = envs("SKYO_OPT_FOG_ROW"); return e && e[0] == '1'; }(); return v; }
inline bool fog_row_shown() { return !fog_model_on() || fog_row_on(); }   // without the fog model (B75 paths) the row stays as it was
// B78: SKYO_PAUSE_OURS (default 1; 0 = the pause screen exactly as before): the game's pause is shown in our look (the held flight frame, full width) with only the pause's own 2D on top
inline bool pause_ours_on() { static const bool v = !env_is0("SKYO_PAUSE_OURS") && enabled(); return v; }
inline bool pause_nofit_log() { static const bool v = !env_is0("SKYO_PAUSE_NOFIT_LOG"); return v; }   // B83: always-on, once per pause entry: the pause field the HUD-signature rule found no fit for (FAULT 40); 0 = silent
inline long pause_nofit_dump_kb() { static const long v = [] { const char *e = envs("SKYO_PAUSE_NOFIT_DUMP_KB"); return e ? std::strtol(e, nullptr, 10) : 200L; }(); return v; }   // B126: cap of pause_nofit_dump.txt in KB (default 200; 0 = no cap)
inline bool pause_nofit_diff() { static const bool v = !env_is0("SKYO_PAUSE_NOFIT_DIFF"); return v; }   // B84: on the first no-fit field of a pause entry, the decoded difference to the stored flight HUD sequences (+ pause_nofit_dump.txt); 0 = off
inline bool pause_fit_len() { static const bool v = !env_is0("SKYO_PAUSE_FIT_LEN"); return v; }   // B84: no prefix fits: take the newest stored HUD length when the rest of the tail matches stored entry N-1 or the remembered pause-UI signatures; 0 = as B83
inline bool pause_log() { static const bool v = envs("SKYO_PAUSE_LOG") != nullptr; return v; }   // test: the pause rule's result per mesh
// B79: SKYO_OPT_LIVE (default 1; 0 = the menu rows act as before B79: on resume): while the menu is open over a paused flight, a change of a row that the game's code or the mesh build decides (TIME OF DAY, UFO LOOK, WORLD SCALE, ...)
// makes the renderer take the next field of the game's pause as the held background (the pause redraws the frozen scene every field, vr_mesh.cpp / vr_bridge.cpp "live pause mesh") and, for TIME OF DAY, lets the game's light function run once in the pause (cave + system call 0xE4)
inline bool live_on() { static const bool v = !env_is0("SKYO_OPT_LIVE") && enabled(); return v; }
inline bool flat_mode() { const char *v = envs("SKYO_FLAT"); return v && !(v[0] == '0' && !v[1]); }
// B142: SKYO_PAUSE_UI_MAX (flat only, default 160; 64 = as before B142): the most 2D prims after the HUD that the pause rule accepts as the pause UI. A pause page of 71 prims was refused at the old 64 and the game's boxed picture showed. This one is for flat only.
// B144: SKYO_PAUSE_UI_MAX_VR (default 160; 64 = as in B143): the same limit for VR (the same 71-prim pause page was refused there).
inline int pause_ui_max_cfg() { static const int v = [] { const char *e = envs("SKYO_PAUSE_UI_MAX"); long n = e ? std::strtol(e, nullptr, 10) : 160L; return static_cast<int>(n < 1 ? 1 : (n > 100000 ? 100000 : n)); }(); return v; }
inline int pause_ui_max_vr_cfg() { static const int v = [] { const char *e = envs("SKYO_PAUSE_UI_MAX_VR"); long n = e ? std::strtol(e, nullptr, 10) : 160L; return static_cast<int>(n < 1 ? 1 : (n > 100000 ? 100000 : n)); }(); return v; }
inline std::size_t pause_ui_max() { return static_cast<std::size_t>(flat_mode() ? pause_ui_max_cfg() : pause_ui_max_vr_cfg()); }
inline void put_env(const char *n, const char *v) {
#ifdef _WIN32
    _putenv_s(n, v);
#else
    setenv(n, v, 1);
#endif
}

// ---- live overrides: the old readers (vr_landing.h, vr_ufo.h, vr_sports.h, vr_bridge.cpp) are static-const reads of the environment; they ask live() first. -1 = the menu never set it.
enum LiveId { L_OPENWORLD, L_CEILING, L_DENSITY, L_UFOLOOK, L_UFOGLOW, L_SPORTS, L_LIGHTNING, L_FAR, L_NOFOG, L_FOGSCALE, L_VLIM, L_SMART, L_COUNT };   // B73: L_FAR game metres (0 = stock 2000), L_NOFOG 1 = fog off, L_FOGSCALE = SKYO_VR_FOG_SCALE x 100; B75: L_VLIM = the draw limit of our own passes in game metres (0 = none = MAX)
struct LiveTable { std::atomic<int> v[L_COUNT]; LiveTable() { for (auto &x : v) x.store(-1); } };
inline LiveTable &live_table() { static LiveTable t; return t; }
inline int live(LiveId id) { return live_table().v[id].load(std::memory_order_relaxed); }
inline void set_live(LiveId id, int x) { live_table().v[id].store(x, std::memory_order_relaxed); }
inline bool fd_from_file_cliff();
// B80: DRAW DISTANCE step SMART (between 30 KM and MAX): MAX's drawing distance plus the map clean-up (docs\FOG.md "B80"). SKYO_OPT_SMART=0 hides the step.
// The two parts have their own switches: SKYO_FAR_SKIRT_SEA (cliff faces down to the sea on the cut walls) and SKYO_FOG_SMART (the generated mist map). Each: 1 = always on, 0 = always off, unset = on exactly while SMART is chosen
// AND the part is one of SMART's defaults (kSmartSkirtDefault / kSmartFogDefault, chosen from the pictures, docs\FOG.md B80).
inline bool smart_step_on() { static const bool v = !env_is0("SKYO_OPT_SMART") && enabled() && view_on(); return v; }
inline std::atomic<std::uint32_t> g_gmode{0xFFFFFFFFu};   // B125: the game mode word 0x283F7C as read at the vblank (0 = missions = Adventure, 4 = Free Flight; docs\\LANDING_GUIDE.md, SPEEDRUN.md)
// B131 (map-piece scene and crash view, vr_render.cpp): the end word 0x283FBC (a clear = bit 0, a fail = 0xA0000000, vr_speedrun.h), the aircraft's crash word 0x3766D0 (P+0x730) and the field they were read at, copied at every vblank by note_game
inline std::atomic<std::uint32_t> g_state_clr{0}, g_state_crash{0};
inline std::atomic<std::uint64_t> g_state_field{0}, g_state_crash_field{0}, g_state_clear_field{0};
// B133 (map-piece scene): the Labyrinth piece state word 0x284104 (4 = the scene runs, 5 = done) and the scene object pointer 0x2833F0 (non-zero while the scene object exists), copied at every vblank; g_scene_nosteer = the head steering is not added now (see vr_bridge.cpp)
inline std::atomic<std::uint32_t> g_state_mp{0}, g_state_mpobj{0};
inline std::atomic<bool> g_scene_nosteer{false};
inline bool smart_adventure_allowed() { static const bool on = [] { const char *v = envs("SKYO_SMART_ADVENTURE"); return v && v[0] == '1' && !v[1]; }(); return on; }   // B125 (SKYO_SMART_ADVENTURE, default 0): 1 = SMART also in Adventure as before
inline bool smart_selected_raw_fwd();
inline bool smart_adventure_block() {   // B125: owner decision 2026-12-21 (crashes in Adventure with SMART fog on): in Adventure (mode word 0) SMART falls back to the non-SMART behaviour (MAX's distance, the game's fog)
    const bool blk = !smart_adventure_allowed() && g_gmode.load(std::memory_order_relaxed) == 0u;
    static std::atomic<int> last{0};
    const int now = (blk && smart_selected_raw_fwd()) ? 1 : 0;
    if (last.exchange(now) != now) std::fprintf(stderr, "[skyo-smart] SKYO_SMART_ADVENTURE=%d: game mode %u: SMART %s\n", smart_adventure_allowed() ? 1 : 0, g_gmode.load(), now ? "is OFF in Adventure (fallback to the non-SMART behaviour)" : "is allowed again (not Adventure)");
    return blk;
}
inline bool smart_selected_raw() { const int l = live(L_SMART); if (l >= 0) return l != 0; static const bool e = [] { const char *v = envs("SKYO_FAR"); return v && !std::strcmp(v, "smart"); }(); return e && smart_step_on(); }
inline bool smart_selected_raw_fwd() { return smart_selected_raw(); }
inline bool smart_selected() { return smart_selected_raw() && !smart_adventure_block(); }
constexpr bool kSmartSkirtDefault = false, kSmartFogDefault = true;   // B82 (owner: "smart was just a fog cover"): fog ON under SMART, skirts off (B80 had skirts on, fog off; SKYO_FAR_SKIRT_SEA=1 / SKYO_FOG_SMART=0 bring it back)
inline int part_switch(const char *n) { const char *e = envs(n); if (!e) return -1; return (e[0] == '0' && !e[1]) ? 0 : 1; }
// B83 (owner decision 2026-12-19b): the cliff faces are their own PC OPTIONS row (CLIFF FACES, default OFF), no longer a part of SMART. The row sets SKYO_FAR_SKIRT_SEA (menu / settings file); SKYO_OPT_CLIFF=0 hides the row.
// A SKYO_FAR_SKIRT_SEA set in the real environment overrides the row (the row is then not shown). kSmartSkirtDefault is unused since B83.
inline bool smart_skirts_on() { return part_switch("SKYO_FAR_SKIRT_SEA") > 0; }
inline std::atomic<bool> g_shadow_freed{false};          // B94 SKYO_VR_SHADOW_FREE: the shadows were off at start-up and their depth maps were not allocated: the SHADOWS row says ON needs a restart
inline std::atomic<bool> g_far_missing{false};            // B88: the renderer found no far land file (build\farland\farland_ring.bin): SHADOWS, CLIFF FACES and the SMART step are hidden, MAX's help line says so. SKYO_OPT_FAR_HIDE=0 keeps them
inline bool far_hidden() { static const bool keep = env_is0("SKYO_OPT_FAR_HIDE"); return !keep && g_far_missing.load(); }   // B88
inline bool cliff_row_on() { return !env_is0("SKYO_OPT_CLIFF") && enabled() && view_on(); }
inline bool cliff_env_forced() { return envs("SKYO_FAR_SKIRT_SEA") && !fd_from_file_cliff(); }
// the data file is loaded at the start unless the real environment says 0 (a 0 from the settings file still loads it: the row can switch it on later)
inline bool cliff_data_wanted() { return part_switch("SKYO_FAR_SKIRT_SEA") != 0 || fd_from_file_cliff(); }
// B82: SKYO_FOG_SMART_RAY (default 1; 0 = the B81 lookup at the surface point), SKYO_FOG_SMART_MAP (default 2 = farland_smartfog2.bin; 1 = the B80 map farland_smartfog.bin),
// SKYO_FOG_SMART_STEPS (most ray steps, default 20), SKYO_FOG_SMART_K (1/m, default 0.004)
inline bool smart_ray_on() { return part_switch("SKYO_FOG_SMART_RAY") != 0; }
inline int smart_map_version() { const char *e = envs("SKYO_FOG_SMART_MAP"); return (e && e[0] == '1' && !e[1]) ? 1 : 2; }
inline int smart_ray_steps() { const char *e = envs("SKYO_FOG_SMART_STEPS"); const int v = e ? std::atoi(e) : 20; return v < 4 ? 4 : (v > 48 ? 48 : v); }
inline float smart_ray_k() { const char *e = envs("SKYO_FOG_SMART_K"); const double v = e ? std::atof(e) : 0.004; return static_cast<float>(v > 0.0 ? v : 0.004); }
inline bool smart_bgcol_on() { return part_switch("SKYO_FOG_SMART_BGCOL") != 0; }
inline bool smart_fog_on() { if (smart_adventure_block()) return false; const int s = part_switch("SKYO_FOG_SMART"); return s >= 0 ? s != 0 : (smart_selected() && kSmartFogDefault); }

// ---- the settings file ---------------------------------------------------------------------------------------------------------------------------------------------------------
struct FileData {
    std::string path;                                           // empty = no file (SKYO_SETTINGS_FILE=none, SKYO_PC_OPTIONS=0, or no memory card path known)
    std::vector<std::pair<std::string, std::pair<std::string, std::string>>> entries;   // (section, (key, value)) in file order
    std::set<std::string> from_file;                            // env names that got their value from the file at start (not from the real environment)
    int applied = 0;
    bool loaded = false;
};
inline FileData &fd() { static FileData d; return d; }
inline std::string trim(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return s.substr(i);
}
// default path: saves\skyo_settings.ini = beside the memory card of the command line (where keys.ini and skyo_landing_guide.ini live); SKYO_SETTINGS_FILE overrides, "none" = no file
inline std::string settings_path(const std::string &memcard_dir) {
    if (const char *e = envs("SKYO_SETTINGS_FILE")) return !std::strcmp(e, "none") ? std::string() : std::string(e);
    return memcard_dir.empty() ? std::string() : memcard_dir + "skyo_settings.ini";
}
inline bool parse_file(const std::string &path, FileData &d) {
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char line[1024];
    std::string sect = "common";
    while (std::fgets(line, sizeof line, f)) {
        std::string s = trim(line);
        if (s.empty() || s[0] == '#' || s[0] == ';') continue;
        if (s[0] == '[') { const size_t e = s.find(']'); if (e != std::string::npos) sect = trim(s.substr(1, e - 1)); continue; }
        const size_t eq = s.find('=');
        if (eq == std::string::npos) continue;
        d.entries.push_back({sect, {trim(s.substr(0, eq)), trim(s.substr(eq + 1))}});
    }
    std::fclose(f);
    return true;
}
// Called at the very start of apply_default_env: the file's [common] and [flat] / [vr] values for every name that the real environment does not set. Returns the number applied.
inline int load_settings(const std::string &memcard_dir, bool flat) {
    FileData &d = fd();
    if (!enabled()) return 0;
    d.path = settings_path(memcard_dir);
    if (d.path.empty()) return 0;
    if (!parse_file(d.path, d)) { std::fprintf(stderr, "[skyo-settings] settings file %s: not there yet (made when the PC OPTIONS menu is closed)\n", d.path.c_str()); return 0; }
    d.loaded = true;
    const char *mode = flat ? "flat" : "vr";
    for (int pass = 0; pass < 2; ++pass)   // [common] first, then the mode's own section (it wins)
        for (const auto &e : d.entries) {
            if (e.first != (pass ? mode : "common")) continue;
            const std::string &k = e.second.first, &v = e.second.second;
            if (k.empty() || v.empty()) continue;
            const bool real_env = envs(k.c_str()) && !d.from_file.count(k);
            if (real_env) continue;
            put_env(k.c_str(), v.c_str());
            if (!d.from_file.count(k)) ++d.applied;
            d.from_file.insert(k);
        }
    std::fprintf(stderr, "[skyo-settings] settings file %s: %d value(s) applied (section [common] and [%s]; a variable set in the environment wins over the file)\n", d.path.c_str(), d.applied, mode);
    return d.applied;
}
inline bool fd_from_file_cliff() { return fd().from_file.count("SKYO_FAR_SKIRT_SEA") > 0; }
inline const char *src_tag(const char *name) { return fd().from_file.count(name) ? "(file)" : "(env)"; }
inline std::string file_summary() {   // every value that came from the settings file, in the effective-settings line (the lines above mark the ones of the built-in tables)
    FileData &d = fd();
    if (!d.loaded) return d.path.empty() ? std::string(" | settings file: none") : " | settings file " + d.path + ": not there yet";
    std::string r = " | settings file " + d.path + ": ";
    for (const std::string &k : d.from_file) r += k + "=" + (std::getenv(k.c_str()) ? std::getenv(k.c_str()) : "?") + "(file) ";
    return r;
}

// ---- the menu's items --------------------------------------------------------------------------------------------------------------------------------------------------------------
enum Kind { kChoice = 0, kNumber = 1, kAction = 2, kClockSpeed = 3 };   // kAction and above are never written to the settings file
// B71 TIME OF DAY (SKYO_CLOCK_CTL, vr_bridge.cpp, docs\GAME_CLOCK.md): the clock is per flight and is NOT saved. The bridge publishes its state here at every vblank; the menu sends the same events as the keys.
inline std::atomic<bool> g_clk_on{false};     // SKYO_CLOCK_CTL is on (the page is shown only then)
inline std::atomic<int> g_clk_active{0};      // 1 = our clock runs (a key or a row was used); 0 = the mission's own clock
inline std::atomic<int> g_clk_idx{1};         // speed step 0..4 = stop, 1x, 60x, 600x, 3600x
inline std::atomic<int> g_clk_sec{0};         // the time of day now (seconds)
inline void (*g_quit_cmd)() = nullptr;      // B106: QUIT GAME, second CROSS: writes the memory card file and ends the program (vr_bridge.cpp: ps2::flush_memory_card + ps2::halt, as the title menu's EXIT)
inline void (*g_clock_cmd)(int ev) = nullptr; // 1 faster (Page Up), 2 slower (Page Down), 3 one hour later (Insert), 4 the mission's own time (Delete)
enum When { kLive = 0, kOnResume = 1, kAfterRestart = 2, kAtSelect = 3 };
struct Choice { const char *val, *label; };
struct Item {
    const char *key, *sect, *label;
    Kind kind;
    std::vector<Choice> ch;
    double lo = 0, hi = 0, step = 0;
    int decimals = 2;
    const char *def = "";   // the value when neither environment nor file nor built-in default set it
    When when = kLive;
    const char *help = "";
    bool needs_pack = false;
    bool needs_far = false;       // B88: the row is hidden while the far land file is missing (g_far_missing; the launcher's far-land tick was off)
    bool needs_step = false;      // B79: the row is decided by the game or the mesh build: shown at once only through the live pause mesh (g_live_ok), else on resume
};
struct Page { const char *name; std::vector<int> items; bool flat = true, vr = true, clk = false, view = false, sr = false, hud = false; };   // B114: sr = the SPEEDRUN page (hidden with SKYO_SPEEDRUN_MENU=0); B116: hud = the HUD page (hidden with SKYO_HUD_MENU=0)

struct Model {
    std::vector<Item> items;
    std::vector<Page> pages;
    std::vector<std::string> val;
    bool flat = false;
    bool quit_row = true;           // B107: QUIT GAME sits in the top list between the last page and EXIT (SKYO_QUIT_ITEM=0 hides it)
    Model() {
        flat = flat_mode();
        auto C = [&](const char *key, const char *sect, const char *label, std::vector<Choice> ch, const char *def, When w, const char *help) {
            Item it; it.key = key, it.sect = sect, it.label = label, it.kind = kChoice, it.ch = std::move(ch), it.def = def, it.when = w, it.help = help;
            items.push_back(std::move(it)); return static_cast<int>(items.size()) - 1;
        };
        auto N = [&](const char *key, const char *sect, const char *label, double lo, double hi, double step, int dec, const char *def, When w, const char *help) {
            Item it; it.key = key, it.sect = sect, it.label = label, it.kind = kNumber, it.lo = lo, it.hi = hi, it.step = step, it.decimals = dec, it.def = def, it.when = w, it.help = help;
            items.push_back(std::move(it)); return static_cast<int>(items.size()) - 1;
        };
        auto A = [&](const char *key, const char *label, const char *help) {
            Item it; it.key = key, it.sect = "none", it.label = label, it.kind = kAction, it.help = help;
            items.push_back(std::move(it)); return static_cast<int>(items.size()) - 1;
        };
        const std::vector<Choice> offon = {{"0", "OFF"}, {"1", "ON"}};
        Page aids{"FLIGHT AIDS", {}}, pic{"PICTURE", {}}, view{"VIEW", {}, true, false}, vrp{"VR", {}, false, true}, tod{"TIME OF DAY", {}, true, true, true}, dist{"DISTANCE", {}, true, true, false, true}, game{"GAME", {}}, speed{"SPEEDRUN", {}, true, true, false, false, true}, hudp{"HUD", {}, true, true, false, false, false, true};
        aids.items = {
            C("SKYO_LANDING_GUIDE", "common", "LANDING GUIDE", {{"off", "OFF"}, {"trial", "TRIAL"}, {"any", "ANY"}}, "off", kOnResume, "Glowing plates in the air that lead down to the runway. ANY: every runway. TRIAL: the trial's rules."),
            C("SKYO_OPEN_WORLD", "common", "OPEN WORLD", offon, "0", kLive, "Free Flight: the aircraft is no longer turned back at the edge of the game's areas."),
            C("SKYO_FLIGHT_CEILING", "common", "HIGH FLIGHT", {{"0", "OFF"}, {"15000", "15 KM"}, {"30000", "30 KM"}}, "0", kLive, "Free Flight: the engine keeps its power above 3000 m (15 or 30 km ceiling)."),
            C("SKYO_SPORTS_MODEL", "common", "SPORTS MODEL", offon, "0", kAfterRestart, "The extra UFO at the end of the Select Aircraft list (Free Flight)."),
        };
        game.items = {
            C("SKYO_UNLOCK_PLANES", "common", "UNLOCK ALL PLANES", {{"0", "OFF"}, {"all", "ON"}}, "0", kLive, "Makes every aircraft selectable. Saved games keep them unlocked."),   // B125: default OFF; the vblank writer in vr_bridge.cpp reads the variable every 30 fields
            C("SKYO_SKIP_REPLAY_SAVE", "common", "SAVE REPLAY QUESTION", {{"1", "SKIP"}, {"0", "ASK"}}, "1", kLive, "After a flight: SKIP goes straight on, ASK shows the game's 'save the replay?' screen. The next flight end follows it."),
        };
        speed.items = {   // B114: both default OFF (not everyone speedruns); the keys are the launcher's switches (-Speedrun, -Ghost): the real environment gives the start value, the menu changes them live (vr_bridge.cpp opt_bridge_apply)
            C("SKYO_SPEEDRUN", "common", "TIMER", offon, "0", kLive, "Speedrun timer on screen. Starts at Begin Mission, stops when the mission ends."),
            C("SKYO_SPEEDRUN_CATEGORY", "common", "CATEGORY", {{"levels", "LEVELS"}, {"ngplus", "NG+"}, {"any", "ANY%"}}, "levels", kLive, "LEVELS: one mission, game clock. NG+: whole run from Begin Mission. ANY%: whole run, starts with Numpad * for now."),
            C("SKYO_GHOST", "common", "GHOST", offon, "0", kOnResume, "Races your best clear of each mission as a ghost plane (chase views). Applies at the next flight start."),
        };
        if (ghost::library_on()) speed.items.push_back(A("SR_GHOSTS", "GHOSTS", "Your saved ghosts: best times, past times, and which ghost to race. LEVELS now; NG+ and ANY% later."));   // B115 SKYO_GHOST_LIBRARY
        if (const char *qe = std::getenv("SKYO_QUIT_ITEM"); qe && qe[0] == '0' && !qe[1]) quit_row = false;   // B106/B107: SKYO_QUIT_ITEM=0 hides the row (the same switch as the title menu's EXIT)
        pic.items = {
            C("SKYO_VR_SHADOW_START", "common", "SHADOWS", offon, "1", kLive, "Sun shadows of the land and the aircraft."),
            C("SKYO_LIGHTNING", "common", "LIGHTNING", {{"0", "OFF"}, {"reduced", "LOW"}, {"full", "FULL"}}, "0", kOnResume, "Storm lightning lights the land and the clouds."),
            C("SKYO_VR_TEXPACK_START", "common", "TEXTURE PACKS", offon, "1", kLive, "Sharper textures from the texture packs (docs\\TEXPACK.md)."),
            C("SKYO_VR_SMOOTH", "common", "SMOOTH MOTION", offon, "0", kLive, "The picture is drawn at your screen's rate, not the game's 60 fields a second."),
            C("SKYO_UFO_LOOK", "common", "UFO LOOK", {{"0", "OFF"}, {"2", "ON"}}, "0", kOnResume, "Round shiny silver and gold UFOs (OFF: the game's own UFO)."),
            C("SKYO_UFO_GLOW", "common", "UFO GLOW", offon, "0", kLive, "The blue glow under the UFOs' engines."),
        };
        view.items = {
            N("SKYO_FLAT_FOV", "flat", "FIELD OF VIEW", 0.60, 1.80, 0.05, 2, "1.00", kLive, "Width of the view. 1.00 is the game's own angle."),
            N("SKYO_FLAT_SCALE", "flat", "RENDER SCALE", 0.50, 2.00, 0.25, 2, "1.00", kLive, "Picture size against the window. Above 1 is sharper but slower."),
            N("SKYO_FLAT_HUD_SCALE", "flat", "HUD SIZE", 0.40, 1.60, 0.05, 2, "1.00", kLive, "Size of the instruments."),
            C("SKYO_FLAT_HUD_SAFE", "flat", "HUD WIDTH", {{"16:9", "16:9"}, {"21:9", "21:9"}, {"0", "EDGE"}}, "0", kLive, "How far apart the instruments sit. EDGE: at the window's edges."),
            C("SKYO_FLAT_SIDES", "flat", "SIDES", {{"black", "BLACK"}, {"edge", "EDGE"}, {"blur", "BLUR"}, {"auto", "AUTO"}}, "edge", kLive, "What fills the sides of the 4:3 menu pictures."),
            C("SKYO_FLAT_VSYNC", "flat", "VSYNC", offon, "1", kLive, "Locks the picture to the screen's refresh."),
        };
        {   // B73: all rows act on the next picture of the flight. B76 (SKYO_FOG_MODEL=1, default): the fog and the draw limit are worked out per pixel at every frame from the distance, so DRAW DISTANCE and FOG show at once (also behind the open menu) and the FOG DENSITY row is gone
            // (the item stays in the table: an old saved value is still read, kept in the file and ignored by the fog)
            const bool fm = fog_model_on();
            std::vector<Choice> dd_choices = {{"0", "STOCK"}, {"4000", "4 KM"}, {"8000", "8 KM"}, {"12000", "12 KM"}, {"20000", "20 KM"}, {"30000", "30 KM"}};
            if (smart_step_on()) dd_choices.push_back({"smart", "SMART"});
            dd_choices.push_back({"max", "MAX"});
            const int dd = C("SKYO_FAR", "common", "DRAW DISTANCE", dd_choices, "max", fm ? kLive : kOnResume,
                             fm ? (fog_row_shown() ? "How far the land, sea and objects are drawn, and where the fog ends (the game's own fog, stretched to this distance). MAX: the whole far land (fog ends at 30 km). Needs the beta's far-distance build."
                                    : "How far the world is drawn. STOCK: the game's own. MAX: the whole far land. SMART: MAX plus fog over map edges (off in Adventure missions).")
                                : "How far the land, sea and objects are drawn. MAX: as far as the game goes (the beta's 12 km for the game, the whole far land for us). Needs the beta's far-distance build.");
            const int ff = C("SKYO_VR_NO_FOG", "common", "FOG", {{"1", "OFF"}, {"0", "ON"}}, "1", fm ? kLive : kOnResume,
                             fm ? "ON: fog as in the original game, in proportion to the draw distance (weather makes it thicker). OFF: none." : "The haze in the distance. ON: the fog as the game draws it. OFF: none.");
            const int fs = C("SKYO_VR_FOG_SCALE", "common", "FOG DENSITY", {{"0.5", "HEAVY"}, {"1", "NORMAL"}, {"2", "LIGHT"}, {"4", "THIN"}}, "1", kOnResume, "How far away the fog starts when FOG is ON. NORMAL: as the game draws it.");
            dist.items = fm ? (fog_row_shown() ? std::vector<int>{dd, ff} : std::vector<int>{dd}) : std::vector<int>{dd, ff, fs};
            if (cliff_row_on() && !cliff_env_forced()) {   // B83: own row, independent of every other row (needs the far land and the skirt file; faces show only above 1.5 km and inside the draw distance)
                const int cf = C("SKYO_FAR_SKIRT_SEA", "common", "CLIFF FACES", offon, "0", kOnResume, "Cliff faces on the far land's cut walls, seen from 1.5 km up. Needs DRAW DISTANCE 20 KM or more.");
                items[static_cast<size_t>(cf)].needs_step = true;
                dist.items.push_back(cf);
            }   // B78: no FOG row by default (SKYO_OPT_FOG_ROW=1 brings it back)
        }
        vrp.items = {
            N("SKYO_VR_HUD_DIST", "vr", "HUD DISTANCE", 0.8, 4.0, 0.1, 1, "1.8", kLive, "How far in front of you the instruments hang (metres)."),
            N("SKYO_VR_HUD_SIZE", "vr", "HUD SIZE", 0.8, 4.0, 0.1, 1, "1.8", kLive, "Width of the instrument panel (metres)."),
            N("SKYO_VR_SCALE", "vr", "WORLD SCALE", 0.50, 2.00, 0.05, 2, "1.25", kOnResume, "Size of the world. Larger makes everything feel bigger."),
            C("SKYO_VR_HIDE_PARTS", "vr", "HIDE COCKPIT PARTS", {{"2", "OFF"}, {"1", "ON"}}, "2", kOnResume, "First person: hides frame, glass, propeller and struts. Applies from the next camera of the flight."),
            C("SKYO_VR_HORIZON_LOCK", "vr", "HORIZON LOCK", offon, "0", kOnResume, "First person: keeps the horizon level while the aircraft rolls."),
        };
        {   // B131 (B14): invert the right-stick orbit in the chase views 0 and 3 (vr_bridge.cpp, docs\\CAMERA_CONTROLS.md); flat and VR, read live every camera build; the environment variable of the same name wins over the saved value
            const int ix = C("SKYO_CAM_INVERT_X", "common", "INVERT ORBIT X", offon, "0", kLive, "Chase views: reverses the right stick's left / right orbit round the aircraft.");
            const int iy = C("SKYO_CAM_INVERT_Y", "common", "INVERT ORBIT Y", offon, "0", kLive, "Chase views: reverses the right stick's up / down orbit round the aircraft.");
            for (int i : {ix, iy}) view.items.push_back(i), vrp.items.push_back(i);
        }
        for (Item &it : items) if (!std::strcmp(it.key, "SKYO_VR_TEXPACK_START")) it.needs_pack = true;
        for (Item &it : items) for (const char *k : {"SKYO_VR_SHADOW_START", "SKYO_FAR_SKIRT_SEA"}) if (!std::strcmp(it.key, k)) it.needs_far = true;   // B88
        // B79: the rows the game's code or the mesh build decides (SKYO_OPT_LIVE): through the live pause mesh they show at once behind the open menu (help line, g_live_ok); `when` stays what happens without it. Which of them really work is in docs\PC_OPTIONS.md "B79".
        for (Item &it : items) for (const char *k : {"SKYO_UFO_LOOK", "SKYO_FAR"}) if (!std::strcmp(it.key, k)) it.needs_step = true;
        const int recentre = A("RECENTRE", "RECENTRE", "Takes your present head position and direction as straight ahead.");
        vrp.items.push_back(recentre);
        {   // B71: the time of day rows send the same events as Page Up / Page Down / Insert / Delete (vr_bridge.cpp clock_vblank)
            Item cs; cs.key = "CLOCK_SPEED", cs.sect = "none", cs.label = "CLOCK SPEED", cs.kind = kClockSpeed;
            cs.help = "Speed of the time of day: STOP, 1X, 60X, 600X, 3600X. Also Page Up / Page Down while flying.";
            items.push_back(std::move(cs));
            tod.items.push_back(static_cast<int>(items.size()) - 1);
            tod.items.push_back(A("CLOCK_HOUR", "ONE HOUR LATER", "Moves the time of day on by one hour. Also Insert while flying."));
            tod.items.push_back(A("CLOCK_MISSION", "MISSION TIME", "Back to the mission's own time of day. Also Delete while flying."));
        }
        pages = {aids, pic, hudp, dist, view, vrp, tod, game, speed};   // B105: GAME; B114: SPEEDRUN after it (before QUIT GAME); B116: HUD after PICTURE
        val.assign(items.size(), std::string());
        for (size_t i = 0; i < items.size(); ++i) {
            const char *e = items[i].kind >= kAction ? nullptr : envs(items[i].key);
            val[i] = e ? e : items[i].def;
        }
        normalise();
    }
    // B88: no far land file: DRAW DISTANCE loses its SMART step (the mist map and the cliff faces are far-land files) and MAX's help line says what MAX is then (guess: the game's own land only)
    void apply_far_missing(bool missing) {
        if (!missing) return;
        for (Item &it : items) {
            if (std::strcmp(it.key, "SKYO_FAR")) continue;
            for (size_t k = 0; k < it.ch.size(); ++k) if (!std::strcmp(it.ch[k].val, "smart")) { it.ch.erase(it.ch.begin() + static_cast<std::ptrdiff_t>(k)); break; }
            it.help = "How far the world is drawn. STOCK: the game's own. MAX: the game's land only (no far land installed: launcher, Build far land).";
        }
    }
    // texture packs and smoothing live under other env names: their start values come from the real settings
    void normalise() {
        for (size_t i = 0; i < items.size(); ++i) {
            Item &it = items[i];
            if (it.kind == kChoice) {
                bool ok = false;
                for (const Choice &c : it.ch) if (val[i] == c.val) ok = true;
                if (!ok) {   // a value the menu does not list (e.g. SKYO_LIGHTNING=1, SKYO_VR_SMOOTH=2): the nearest known meaning
                    if (!std::strcmp(it.key, "SKYO_LIGHTNING") && val[i] != "0") val[i] = "full";
                    else if (!std::strcmp(it.key, "SKYO_LANDING_GUIDE") && (val[i] == "1" || val[i] == "on" || val[i] == "anyplane")) val[i] = "any";
                    else if (!std::strcmp(it.key, "SKYO_UFO_LOOK") && val[i] != "0") val[i] = "2";
                    else if (!std::strcmp(it.key, "SKYO_FLAT_HUD_SAFE")) val[i] = (val[i] == "16:9" || val[i] == "21:9") ? val[i] : "0";
                    else if (!std::strcmp(it.key, "SKYO_FAR")) { if (val[i] == "smart") val[i] = "max"; else if (val[i] != "max") { const double f = std::atof(val[i].c_str()); const char *best = "0"; double bd = 1e9; for (const Choice &c : it.ch) { if (!std::strcmp(c.val, "max")) continue; const double d = std::fabs(std::atof(c.val) - (f < 3000 ? 0 : f)); if (d < bd) bd = d, best = c.val; } val[i] = best; } }
                    else if (!std::strcmp(it.key, "SKYO_VR_FOG_SCALE")) { const double f = std::atof(val[i].c_str()); val[i] = f < 0.75 ? "0.5" : f < 1.5 ? "1" : f < 3 ? "2" : "4"; }
                    else if (!std::strcmp(it.key, "SKYO_FLIGHT_CEILING")) val[i] = std::atof(val[i].c_str()) >= 20000 ? "30000" : std::atof(val[i].c_str()) > 3000 ? "15000" : "0";
                    else if (it.ch.size() == 2 && it.ch[0].val[0] == '0') val[i] = (val[i] == "0" || val[i] == "off") ? "0" : "1";
                    else val[i] = it.def;
                }
            } else if (it.kind == kNumber) {
                double x = std::atof(val[i].c_str());
                if (!(x == x)) x = std::atof(it.def);
                x = std::min(it.hi, std::max(it.lo, x));
                char b[32]; std::snprintf(b, sizeof b, "%.*f", it.decimals, x);
                val[i] = b;
            }
        }
    }
    bool page_visible(const Page &p) const { return (flat ? p.flat : p.vr) && (!p.clk || g_clk_on.load()) && (!p.view || view_on()) && (!p.sr || !env_is0("SKYO_SPEEDRUN_MENU")) && (!p.hud || hudcfg::menu_on()); }
};

// ---- the live state ----------------------------------------------------------------------------------------------------------------------------------------------------------------
enum Ctx { kCtxNone = 0, kCtxPause = 1, kCtxOptions = 2, kCtxMenu = 3 };
struct State {
    std::mutex m;
    Model model;
    bool open = false;
    int page = -1;                  // -1 = the top list (pages), otherwise the page index in model.pages
    int cur = 0;                    // the cursor in the current list
    int top = 0;                    // first row shown (lists longer than the screen)
    int ctx_at_open = kCtxNone;
    bool dirty_file = false;
    std::set<std::string> touched;           // keys changed in the menu (only these are written to the file)
    std::vector<std::string> changed_keys;   // changed since the renderer / bridge last looked (consumed by take_changes)
    std::string toast;              // the last action line (test logs)
    int recentre_req = 0;
    bool unlock_armed = false;      // B125: UNLOCK ALL PLANES was asked once (OFF -> ON needs CROSS again)
    bool quit_armed = false;        // B106: QUIT GAME was asked once; the next CROSS on the row quits
    std::uint64_t opened_frame = 0;
    // B115 SPEEDRUN > GHOSTS: gv 0 = the page's own rows, 1 = LEVELS / NG+ / ANY%, 2 = the missions that have ghosts, 3 = one mission's ghosts, 4 = NG+ / ANY% (coming later)
    int gv = 0, gv_cat = 0;
    std::uint32_t gm_stage = 0, gm_mode = 0;
    std::int32_t gm_plane = 0;
    std::string gv_msg;
    // B116 the HUD page: hv 0 = the list of parts, 1 = one part (SHOWN / EDIT / RESET), 2 = EDIT mode (the board is hidden, the HUD shows, the pad moves the part)
    int hv = 0, hpart = 0, hheld = 0;
    std::uint64_t hframe = 0;
    hudcfg::V hsaved;
    std::string hmsg;
    glib::Snap gsnap;
    std::uint64_t gsnap_gen = 0;
};
inline State &st() { static State s; return s; }
inline bool hud_page(const State &s) { return s.page >= 0 && s.model.pages[static_cast<size_t>(s.page)].hud; }
// the bridge (vr_bridge.cpp) applies the items that live there (open world, ceiling, lightning, landing guide, view lock ...) at once, from the pad filter's thread
inline void (*g_bridge_apply)(const char *key, const char *val) = nullptr;
inline std::atomic<bool> g_have_packs{false};            // the texture packs exist (set by the renderer): the menu shows the item only then
inline std::atomic<std::uint64_t> g_version{1};          // any change of what the menu shows
inline std::atomic<bool> g_open{false};                  // the menu is open (read by the renderers)
inline std::atomic<int> g_ctx{kCtxNone};                 // the game's state, from the vblank (EE thread)
inline std::atomic<int> g_preview{0};                    // 1: open from the pause: the renderers draw the frozen flight picture behind the menu
inline std::atomic<bool> g_options_page{false};          // the newest non-flight mesh draws the game's OPTIONS banner (set by the renderer)
constexpr std::uint64_t kOptionsBannerTex = 0x32a4943ab1d78b7eull;   // texture hash of the OPTIONS banner of the Options page (observed in the panel draws of the page; a fingerprint, no game data)
// B108 (SKYO_OPT_ANYMENU, default 1; 0 = as B107): SELECT opens PC OPTIONS on the game's other menu screens too (mode select, hangar, aircraft, customise, stage menus, map, results, Game Over, briefing, card screens).
// The renderer sets g_menu_screen when the newest mesh is a non-flight menu picture with textured panel prims that is not the title (its logo texture), not a loading screen, not a movie; the flat renderer also sets g_flat_menu_pic
// while its own menu picture (the one that carries the board) is the picture shown; g_menu_pic_required = flat (no board on a GS fallback picture: the pad is not taken there). Fingerprints only (texture hashes observed in the panel draws), no game data.
inline bool anymenu_on() { static const bool v = !env_is0("SKYO_OPT_ANYMENU"); return v; }
inline std::atomic<bool> g_menu_screen{false}, g_flat_menu_pic{false}, g_menu_pic_required{false};
constexpr std::uint64_t kTitleTex[] = {0x58337e7229708f48ull /*the legal screen*/, 0x028342c4b37efee3ull, 0x3d816c5055e61e45ull, 0x788280b703ed179eull, 0xcd08cb472af4b3cfull /*Press START*/,
                                         0x195194b7029c6770ull, 0x62dd3f49f87deaabull, 0xd5e9fd3129555e4dull, 0xe1e353ec522b5327ull /*the sky title with Press START that comes back after a wait or a new game*/};
constexpr std::uint64_t kTitleLogoTex = 0xaee8a0d8e79a7e90ull, kLoadingTexA = 0x4c4e972d1589478eull, kLoadingTexB = 0x8c2bf07c12517081ull;
constexpr int kMenuDebounce = 12;   // game fields the menu screen must hold before SELECT is taken (the first fields after an unpause or a screen change are not a menu yet)
inline std::atomic<bool> g_hint{false};                  // the hint "SELECT: PC OPTIONS" is wanted (closed menu, pause or Options page)
inline std::atomic<std::uint64_t> g_close_count{0};
inline std::atomic<std::uint64_t> g_field{0};                // B77: the newest game vblank seen by note_game (for log lines)
// B79: the live pause mesh (docs\PC_OPTIONS.md "B79"). g_live_since = the game vblank at which the last row that needs a new field changed (0 = none); the renderer holds the first pause mesh built from a field 3 or more after it.
// g_live_ok = the renderer has seen a sane live pause mesh in this pause (the help line then says "Shown at once" for those rows).
inline std::atomic<std::uint64_t> g_live_since{0};
inline std::atomic<bool> g_live_ok{false};
inline std::atomic<bool> g_live_pause{false};   // the pause is on screen and the live mesh path is running (flight paused, not the Options page)
// B77: where a change happens, for the log: "field N, PC OPTIONS open|closed, context pause|options page|none"
inline std::string where_text() {
    char b[120];
    const int c = g_ctx.load();
    std::snprintf(b, sizeof b, "field %llu, PC OPTIONS %s, context %s", static_cast<unsigned long long>(g_field.load()), g_open.load() ? "OPEN" : "closed", c == kCtxPause ? "pause" : c == kCtxOptions ? "options page" : c == kCtxMenu ? "menu screen" : "flight / none");
    return b;
}

inline bool hint_wanted() { return enabled() && !g_open.load() && g_ctx.load() != kCtxNone; }
// B101 (SKYO_QUICKSAVE_FIX): a short message over the picture for about 2 s ("QUICK SAVE", "QUICK LOAD", "NO QUICK SAVE ..."): flat = a chip in the 4:3 board over the flight picture, VR = the same board on the HUD (seat-locked).
// Only in flight (no menu / pause hint context: those pictures have their own place for the hint). Called from the emulation thread or the runtime's file worker; drawn by the renderer (mode 4 of the options bitmap).
inline std::mutex g_toast_m;
inline std::string g_toast_text;
inline int g_toast_kind = 0;
inline std::atomic<std::int64_t> g_toast_until{0};   // steady clock, ms
inline std::int64_t steady_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline void toast(const std::string &text, int kind, int ms = 2000) {
    {
        std::lock_guard<std::mutex> l(g_toast_m);
        g_toast_text = text, g_toast_kind = kind;
    }
    g_toast_until.store(steady_ms() + ms);
    g_version.fetch_add(1);
}
inline void toast_clear(int kind) {   // B102: take the message away at once, only if it is still of that kind
    bool hit;
    { std::lock_guard<std::mutex> l(g_toast_m); hit = g_toast_kind == kind; }
    if (hit && g_toast_until.load() > 0) { g_toast_until.store(0); g_version.fetch_add(1); }
}
inline bool toast_active() { return enabled() && g_toast_until.load() > steady_ms(); }
constexpr int kToastReport = 6;   // B146: REPORT SAVED; unlike the quick save messages it also shows where the pause / menu hint is
inline bool toast_over_hint() { if (!toast_active()) return false; std::lock_guard<std::mutex> l(g_toast_m); return g_toast_kind == kToastReport; }
inline bool wanted() { return enabled() && (g_open.load() || hint_wanted() || toast_active()); }

// ---- writing the file ------------------------------------------------------------------------------------------------------------------------------------------------------------
inline bool save_file() {   // temp file, then rename (a crash never leaves half a file)
    FileData &d = fd();
    State &s = st();
    if (d.path.empty()) { if (log_on()) std::fprintf(stderr, "[skyo-options] no settings file path: nothing saved\n"); return false; }
    std::vector<std::pair<std::string, std::pair<std::string, std::string>>> out = d.entries;
    auto setkv = [&](const std::string &sect, const std::string &k, const std::string &v) {
        for (auto &e : out) if (e.first == sect && e.second.first == k) { e.second.second = v; return; }
        out.push_back({sect, {k, v}});
    };
    for (size_t i = 0; i < s.model.items.size(); ++i) {
        const Item &it = s.model.items[i];
        if (it.kind >= kAction) continue;
        if (!s.touched.count(it.key)) continue;   // only what was changed in the menu is written (the rest stays the built-in default or the environment's)
        if (!s.model.flat && !std::strcmp(it.sect, "flat")) continue;
        if (s.model.flat && !std::strcmp(it.sect, "vr")) continue;
        setkv(it.sect, it.key, s.model.val[i]);
        // B90: the game reads [common] first and then its own mode section, which wins. A line of the same key in the mode section (the launcher used to write SKYO_LIGHTNING there) would hide this change at the next start: the last change wins, so it is updated too (SKYO_OPT_MODE_SYNC=0 = off).
        if (std::strcmp(it.sect, s.model.flat ? "flat" : "vr") && !env_is0("SKYO_OPT_MODE_SYNC"))
            for (auto &e : out) if (e.first == (s.model.flat ? "flat" : "vr") && e.second.first == it.key) e.second.second = s.model.val[i];
    }
    std::string tmp = d.path + ".tmp";
    std::FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "[skyo-options] cannot write %s\n", tmp.c_str()); return false; }
    std::fprintf(f, "# Sky Odyssey PC port: settings written by the in-game PC OPTIONS menu (SELECT in the pause screen or on the game's Options page).\n"
                    "# Keys are the environment variable names; a variable of the same name set in the environment wins over this file. [common] counts for both builds, [flat] / [vr] for that build only.\n");
    for (const char *sect : {"common", "flat", "vr"}) {
        bool head = false;
        for (const auto &e : out) {
            if (e.first != sect) continue;
            if (!head) { std::fprintf(f, "\n[%s]\n", sect); head = true; }
            std::fprintf(f, "%s=%s\n", e.second.first.c_str(), e.second.second.c_str());
        }
    }
    for (const auto &e : out)   // sections of other names are kept as they were
        if (e.first != "common" && e.first != "flat" && e.first != "vr") std::fprintf(f, "\n[%s]\n%s=%s\n", e.first.c_str(), e.second.first.c_str(), e.second.second.c_str());
    std::fclose(f);
#ifdef _WIN32
    std::remove(d.path.c_str());
#endif
    if (std::rename(tmp.c_str(), d.path.c_str()) != 0) { std::fprintf(stderr, "[skyo-options] cannot rename %s to %s\n", tmp.c_str(), d.path.c_str()); return false; }
    d.entries = out;
    std::fprintf(stderr, "[skyo-options] settings saved to %s\n", d.path.c_str());
    return true;
}

// ---- changing a value ------------------------------------------------------------------------------------------------------------------------------------------------------------
inline const Item &cur_item(State &s) {
    static Item none;
    if (s.page < 0) return none;
    const Page &p = s.model.pages[static_cast<size_t>(s.page)];
    return s.cur >= 0 && s.cur < static_cast<int>(p.items.size()) ? s.model.items[static_cast<size_t>(p.items[static_cast<size_t>(s.cur)])] : none;
}
inline void note_change(State &s, int idx) {
    const Item &it = s.model.items[static_cast<size_t>(idx)];
    s.changed_keys.push_back(it.key);
    s.touched.insert(it.key);
    s.dirty_file = true;
    if (it.kind < kAction) put_env(it.key, s.model.val[static_cast<size_t>(idx)].c_str());
    // follow-ups: the ceiling carries the air density hold with it (above 15.4 km), as the launchers did
    if (!std::strcmp(it.key, "SKYO_FLIGHT_CEILING")) put_env("SKYO_FLIGHT_DENSITY_HOLD", std::atof(s.model.val[static_cast<size_t>(idx)].c_str()) >= 30000 ? "1" : "0");
    if (g_bridge_apply && it.kind < kAction) g_bridge_apply(it.key, s.model.val[static_cast<size_t>(idx)].c_str());
    if (it.needs_step && live_on() && s.ctx_at_open == kCtxPause) {   // B79: the next pause field built after this is the new background
        g_live_since.store(std::max<std::uint64_t>(1, g_field.load()));
        std::fprintf(stderr, "[skyo-live] %s changed at game field %llu: the first pause mesh built from field %llu on becomes the held background\n", it.key, static_cast<unsigned long long>(g_live_since.load()), static_cast<unsigned long long>(g_live_since.load() + 3));
    }
    g_version.fetch_add(1);
    std::fprintf(stderr, "[skyo-options] %s = %s (%s) | %s\n", it.key, s.model.val[static_cast<size_t>(idx)].c_str(), it.when == kLive ? "shown at once" : it.when == kOnResume ? "applies on resume" : it.when == kAtSelect ? "applies at aircraft select" : "applies after restart", where_text().c_str());
}
// B126 (SKYO_SMART_ADVENTURE=0, default): while the menu was opened at the pause screen of an Adventure mission (game mode word 0x283F7C == 0 and a flight is running: the pause context proves it, the title
// and menu screens also read 0), the DRAW DISTANCE row does not offer SMART: LEFT / RIGHT skip it, a saved SMART shows as MAX (and the game uses MAX, smart_adventure_block). The saved value is NOT overwritten.
inline std::atomic<bool> g_smart_row_hidden{false};
inline bool smart_hidden_for(const Item &it) { return g_smart_row_hidden.load(std::memory_order_relaxed) && !std::strcmp(it.key, "SKYO_FAR"); }
inline void change_value(State &s, int idx, int dir) {   // dir -1 / +1
    Item &it = s.model.items[static_cast<size_t>(idx)];
    std::string &v = s.model.val[static_cast<size_t>(idx)];
    if (it.kind == kChoice) {
        const bool nosmart = smart_hidden_for(it);
        const int n = static_cast<int>(it.ch.size());
        int k = 0;
        for (size_t i = 0; i < it.ch.size(); ++i) if (v == it.ch[i].val || (nosmart && v == "smart" && !std::strcmp(it.ch[i].val, "max"))) k = static_cast<int>(i);
        k = (k + dir + n) % n;
        if (nosmart && !std::strcmp(it.ch[static_cast<size_t>(k)].val, "smart")) k = (k + dir + n) % n;
        v = it.ch[static_cast<size_t>(k)].val;
    } else if (it.kind == kNumber) {
        double x = std::atof(v.c_str());
        x = std::round((x + dir * it.step) / it.step) * it.step;
        x = std::min(it.hi, std::max(it.lo, x));
        char b[32]; std::snprintf(b, sizeof b, "%.*f", it.decimals, x);
        v = b;
    } else return;
    note_change(s, idx);
}
inline std::vector<std::string> take_changes() {
    State &s = st();
    std::lock_guard<std::mutex> l(s.m);
    std::vector<std::string> r;
    r.swap(s.changed_keys);
    return r;
}
inline std::string value_of(const char *key) {
    State &s = st();
    std::lock_guard<std::mutex> l(s.m);
    for (size_t i = 0; i < s.model.items.size(); ++i) if (!std::strcmp(s.model.items[i].key, key)) return s.model.val[i];
    return std::string();
}
inline int take_recentre() { State &s = st(); std::lock_guard<std::mutex> l(s.m); const int r = s.recentre_req; s.recentre_req = 0; return r; }

// ---- list geometry (shared by the input and the picture) -----------------------------------------------------------------------------------------------------------
constexpr int kRows = 8;   // rows that fit between the banner and the help bar (as B117)
// B118 SKYO_OPT_COMPACT (default 1; 0 = exactly as B117): the lists start right under the banner (first baseline 218, pitch 58) and show 11 rows, so the whole top list fits.
// The GHOSTS pages with lines above the rows (gv 2, 3, 4) keep the B117 layout (332, 68, 8 rows); they scroll when longer.
inline bool compact_on() { static const bool v = !env_is0("SKYO_OPT_COMPACT"); return v; }
inline bool compact_gv(int gv) { return compact_on() && (gv == 0 || gv == 1); }
inline int nrows(int gv) { return compact_gv(gv) ? 11 : kRows; }
inline int row_base(int gv, int i) { return compact_gv(gv) ? 218 + i * 58 : 332 + i * 68; }
inline std::vector<int> visible_pages(const Model &m) {
    std::vector<int> r;
    for (size_t i = 0; i < m.pages.size(); ++i) if (m.page_visible(m.pages[i])) r.push_back(static_cast<int>(i));
    return r;
}
// the rows of the current list: top list = the pages and EXIT (-2 = EXIT); inside a page = its items and BACK (-3)
inline void gv_refresh(State &s) { const std::uint64_t g = glib::g_gen.load(); if (g != s.gsnap_gen) { s.gsnap = glib::snap_copy(); s.gsnap_gen = g; } }
inline const glib::Mission *gv_mission(State &s) {
    for (const glib::Mission &m : s.gsnap.m) if (m.stage == s.gm_stage && m.mode == s.gm_mode && m.plane == s.gm_plane) return &m;
    return nullptr;
}
// B115 rows: 2000 + i = LEVELS / NG+ / ANY%, 3000 + i = mission i of the snapshot, 4000 + i = ghost i of the mission (fastest first), -5 = USE FASTEST, -3 = BACK
inline std::vector<int> rows_of(State &s) {
    std::vector<int> r;
    if (s.gv > 0) {
        gv_refresh(s);
        if (s.gv == 1) { r = {2000, 2001, 2002}; }
        else if (s.gv == 2) { for (size_t i = 0; i < s.gsnap.m.size(); ++i) r.push_back(3000 + static_cast<int>(i)); }
        else if (s.gv == 3) { r.push_back(-5); if (const glib::Mission *m = gv_mission(s)) for (size_t i = 0; i < m->ents.size(); ++i) r.push_back(4000 + static_cast<int>(i)); }
        r.push_back(-3);
        return r;
    }
    if (hud_page(s)) {   // B116: 5000 + i = part i of the table, 5100 SHOWN, 5101 EDIT, 5102 RESET, -6 RESET ALL
        if (s.hv == 1) return {5100, 5101, 5102, -3};
        if (s.hv == 2) return {-3};
        hudcfg::Table &t = hudcfg::tb();
        int n;
        { std::lock_guard<std::mutex> l(t.m); n = t.n; }
        for (int i = 0; i < n; ++i) r.push_back(5000 + i);
        r.push_back(-6), r.push_back(-3);
        return r;
    }
    if (s.page < 0) { for (int p : visible_pages(s.model)) r.push_back(1000 + p); if (s.model.quit_row) r.push_back(-4); r.push_back(-2); }
    else { for (int i : s.model.pages[static_cast<size_t>(s.page)].items) if (!(s.model.items[static_cast<size_t>(i)].needs_pack && !g_have_packs.load()) && !(s.model.items[static_cast<size_t>(i)].needs_far && far_hidden())) r.push_back(i); r.push_back(-3); }
    return r;
}

// ---- opening and closing -----------------------------------------------------------------------------------------------------------------------------------------------------
inline void do_open(int ctx, std::uint64_t frame) {
    State &s = st();
    {
        std::lock_guard<std::mutex> l(s.m);
        s.open = true, s.page = -1, s.cur = 0, s.top = 0, s.ctx_at_open = ctx, s.opened_frame = frame, s.gv = 0, s.gv_msg.clear(), s.hv = 0, s.hmsg.clear();
        s.model.apply_far_missing(far_hidden());
        s.model.normalise();
    }
    {   // B126: SMART is not offered in an Adventure mission (see g_smart_row_hidden)
        const bool hide = smart_step_on() && !smart_adventure_allowed() && ctx == kCtxPause && g_gmode.load(std::memory_order_relaxed) == 0u;
        g_smart_row_hidden.store(hide);
        std::fprintf(stderr, "[skyo-smart] SKYO_SMART_ADVENTURE=%d: PC OPTIONS opened at %s, game mode %u: DRAW DISTANCE row %s%s\n", smart_adventure_allowed() ? 1 : 0, ctx == kCtxPause ? "the pause screen" : ctx == kCtxOptions ? "the Options page" : "the menu screen", g_gmode.load(),
                     hide ? "does not offer SMART (LEFT/RIGHT skip it; a saved SMART shows and uses MAX; the saved value is kept)" : "offers SMART", hide && smart_selected_raw() ? " | saved SMART is selected: showing MAX" : "");
    }
    if (ghost::library_on()) glib::rescan_async("menu open");   // B115: header reads on a worker thread
    g_preview.store(ctx == kCtxPause ? 1 : 0);
    g_open.store(true);
    g_version.fetch_add(1);
    std::fprintf(stderr, "[skyo-options] PC OPTIONS opened at game frame %llu from the %s (flight preview %s)\n", static_cast<unsigned long long>(frame), ctx == kCtxPause ? "pause screen" : ctx == kCtxOptions ? "Options page" : "menu screen", ctx == kCtxPause ? "on" : "off");
}
inline void do_close(std::uint64_t frame) {
    State &s = st();
    bool dirty;
    {
        std::lock_guard<std::mutex> l(s.m);
        s.open = false, dirty = s.dirty_file, s.gv = 0, s.hv = 0;
        s.dirty_file = false;
    }
    g_open.store(false);
    g_smart_row_hidden.store(false);   // B126
    g_preview.store(0);
    hudcfg::tb().edit.store(false);
    if (dirty) save_file();
    g_close_count.fetch_add(1);
    g_version.fetch_add(1);
    std::fprintf(stderr, "[skyo-options] PC OPTIONS closed at game frame %llu%s\n", static_cast<unsigned long long>(frame), dirty ? " (settings saved)" : " (nothing changed)");
}

// ---- the pad (host bit layout: SELECT 1, L3 2, R3 4, START 8, UP 0x10, RIGHT 0x20, DOWN 0x40, LEFT 0x80, L2 0x100, R2 0x200, L1 0x400, R1 0x800, TRIANGLE 0x1000, CIRCLE 0x2000, CROSS 0x4000, SQUARE 0x8000)
constexpr std::uint16_t kSelect = 0x1, kStart = 0x8, kUp = 0x10, kRight = 0x20, kDown = 0x40, kLeft = 0x80, kTri = 0x1000, kCircle = 0x2000, kCross = 0x4000;
struct PadMem { std::uint16_t prev = 0; bool block = false; int rep_t = 0; std::uint16_t rep_b = 0; };
inline PadMem &padmem() { static PadMem p; return p; }
// ---- B115 SPEEDRUN > GHOSTS (SKYO_GHOST_LIBRARY): the menu's moves (the picture is in compose) ---------------------------------------------------------------------------
inline void gv_set(State &s, int gv, int cur) { s.gv = gv, s.cur = cur, s.top = cur >= nrows(gv) ? cur - nrows(gv) + 1 : 0, s.gv_msg.clear(); g_version.fetch_add(1); }
inline void gv_enter(State &s) { gv_set(s, 1, 0); std::fprintf(stderr, "[skyo-options] SPEEDRUN > GHOSTS opened\n"); }
inline void gv_back(State &s) {
    if (s.gv == 4) gv_set(s, 1, s.gv_cat);
    else if (s.gv == 3) {
        int c = 0;
        for (size_t i = 0; i < s.gsnap.m.size(); ++i) if (s.gsnap.m[i].stage == s.gm_stage && s.gsnap.m[i].mode == s.gm_mode && s.gsnap.m[i].plane == s.gm_plane) c = static_cast<int>(i);
        gv_set(s, 2, c);
    } else if (s.gv == 2) gv_set(s, 1, 0);
    else if (s.gv == 1) {   // back to the SPEEDRUN page, the cursor on the GHOSTS row
        gv_set(s, 0, 0);
        const std::vector<int> r = rows_of(s);
        for (size_t i = 0; i < r.size(); ++i) if (r[i] >= 0 && r[i] < 1000 && !std::strcmp(s.model.items[static_cast<size_t>(r[i])].key, "SR_GHOSTS")) { s.cur = static_cast<int>(i); s.top = s.cur >= nrows(s.gv) ? s.cur - nrows(s.gv) + 1 : 0; }
    }
}
inline void gv_choose(State &s, const glib::Mission &m, int idx) {   // idx < 0 = USE FASTEST
    const std::string file = idx < 0 ? std::string() : m.ents[static_cast<size_t>(idx)].file;
    const bool ok = glib::set_selected(m.stage, m.mode, m.plane, file);
    const std::uint32_t st = m.stage, mo = m.mode;
    const std::int32_t pl = m.plane;
    std::string txt;
    if (idx < 0) txt = "The fastest ghost will be raced from the next flight start.";
    else txt = "Chosen: " + spd::fmt_il(m.ents[static_cast<size_t>(idx)].clear) + ". It is raced from the next flight start.";
    if (!ok) txt = "Could not write selected.ini in the ghost folder.";
    if (ok) glib::snap_set_selected(st, mo, pl, file);
    s.gv_msg = txt;
    s.gsnap_gen = 0;   // the snapshot is read again at the next draw
    std::fprintf(stderr, "[skyo-ghost] menu: %s for %s (%s)%s\n", idx < 0 ? "USE FASTEST" : "SELECTED", glib::key_of(st, mo, pl).c_str(), file.empty() ? "default: the fastest" : file.c_str(), ok ? "" : ": WRITE FAILED");
    g_version.fetch_add(1);
}
inline void gv_act(State &s, int row, std::uint16_t act) {
    if (row == -3) { if (act & kCross) gv_back(s); return; }
    if (s.gv == 1 && row >= 2000 && row < 2003) {
        if (act & (kCross | kRight)) { if (row == 2000) gv_set(s, 2, 0); else { s.gv_cat = row - 2000; gv_set(s, 4, 0); } }
    } else if (s.gv == 2 && row >= 3000) {
        if (act & (kCross | kRight)) {
            const size_t i = static_cast<size_t>(row - 3000);
            if (i < s.gsnap.m.size()) { s.gm_stage = s.gsnap.m[i].stage, s.gm_mode = s.gsnap.m[i].mode, s.gm_plane = s.gsnap.m[i].plane; gv_set(s, 3, 0); }
        }
    } else if (s.gv == 3 && (act & kCross)) {
        if (const glib::Mission *m = gv_mission(s)) {
            glib::Mission mc = *m;   // (gv_choose changes the snapshot)
            if (row == -5) gv_choose(s, mc, -1);
            else if (row >= 4000 && static_cast<size_t>(row - 4000) < mc.ents.size()) gv_choose(s, mc, row - 4000);
        }
    }
}

// ---- B116 the HUD page (SKYO_HUD_MENU): the moves. The picture is in compose (hud_draw) ------------------------------------------------------------------------------------------
constexpr std::uint16_t kL1 = 0x400, kR1 = 0x800;
inline void hud_bump(State &s) { hudcfg::tb().ver.fetch_add(1); g_version.fetch_add(1); (void)s; }
inline void hud_set_cur(State &s, int cur) { s.cur = cur, s.top = cur >= nrows(s.gv) ? cur - nrows(s.gv) + 1 : 0; }
inline void hud_back(State &s) {   // part menu -> list, the cursor on the part
    if (s.hv == 1) { s.hv = 0; s.hmsg.clear(); hud_set_cur(s, s.hpart); g_version.fetch_add(1); }
}
inline void hud_log_part(const char *what, int i) {
    hudcfg::Table &t = hudcfg::tb();
    std::lock_guard<std::mutex> l(t.m);
    if (i < 0 || i >= t.n) return;
    const hudcfg::V &c = t.cur[i];
    std::fprintf(stderr, "[skyo-hud] %s: %s | on %d | flat fx %+.1f fy %+.1f fscale %.3f | VR yaw %+.2f pitch %+.2f scale %.3f | %s\n", what, t.name[i], c.on ? 1 : 0, c.fx, c.fy, c.fs, c.yaw, c.pitch, c.scale, where_text().c_str());
}
inline void hud_reset_part(int i, bool flat) {   // back to the built-in look (both builds' values; the file lines of this build are removed)
    hudcfg::Table &t = hudcfg::tb();
    { std::lock_guard<std::mutex> l(t.m); if (i < 0 || i >= t.n) return; t.cur[i] = t.def[i]; }
    hudcfg::save_part(i, flat);
}
inline void hud_edit_pad(State &s, std::uint16_t b, std::uint16_t edge) {
    hudcfg::Table &t = hudcfg::tb();
    const bool flat = s.model.flat;
    if ((edge & kTri)) {   // cancel: the values from before
        { std::lock_guard<std::mutex> l(t.m); if (s.hpart >= 0 && s.hpart < t.n) t.cur[s.hpart] = s.hsaved; }
        t.edit.store(false);
        s.hv = 1, hud_set_cur(s, 1), s.hmsg = "Cancelled: the part is as it was.";
        hud_bump(s);
        hud_log_part("EDIT cancelled", s.hpart);
        return;
    }
    if (edge & (kCross | kSelect)) {   // save
        t.edit.store(false);
        const bool ok = hudcfg::save_part(s.hpart, flat);
        s.hv = 1, hud_set_cur(s, 1), s.hmsg = ok ? "Saved." : "Could not write the layout file.";
        hud_bump(s);
        hud_log_part("EDIT saved", s.hpart);
        return;
    }
    const int dx = ((b & kRight) ? 1 : 0) - ((b & kLeft) ? 1 : 0), dy = ((b & kDown) ? 1 : 0) - ((b & kUp) ? 1 : 0), ds = ((b & kR1) ? 1 : 0) - ((b & kL1) ? 1 : 0);
    if (!dx && !dy && !ds) { if (s.hheld > 0) { s.hheld = 0; g_version.fetch_add(1); } return; }
    ++s.hheld;
    const float ramp = std::min(1.0f, s.hheld / 40.0f);
    {
        std::lock_guard<std::mutex> l(t.m);
        if (s.hpart < 0 || s.hpart >= t.n) return;
        hudcfg::V &c = t.cur[s.hpart];
        if (flat) {
            const float sp = 1.2f + 5.0f * ramp;   // picture px per game frame (960 x 672 picture)
            c.fx = std::min(1200.0f, std::max(-1200.0f, c.fx + dx * sp)), c.fy = std::min(900.0f, std::max(-900.0f, c.fy + dy * sp));
            if (ds) c.fs = std::min(5.0f, std::max(0.2f, c.fs * (ds > 0 ? 1.012f : 1.0f / 1.012f)));
        } else {
            const float sp = 0.08f + 0.5f * ramp;   // degrees per game frame
            c.yaw = std::min(120.0f, std::max(-120.0f, c.yaw + dx * sp)), c.pitch = std::min(80.0f, std::max(-80.0f, c.pitch - dy * sp));
            if (ds) c.scale = std::min(5.0f, std::max(0.2f, c.scale * (ds > 0 ? 1.012f : 1.0f / 1.012f)));
        }
    }
    t.ver.fetch_add(1);
    if (++s.hframe % 6 == 0) g_version.fetch_add(1);
}
inline void hud_act(State &s, int row, std::uint16_t act, int frame_ctx_pause) {
    hudcfg::Table &t = hudcfg::tb();
    const bool flat = s.model.flat;
    if (row == -3) { if (act & kCross) hud_back(s); return; }
    if (row == -6) {
        if (act & kCross) {
            int n; { std::lock_guard<std::mutex> l(t.m); n = t.n; }
            for (int i = 0; i < n; ++i) hud_reset_part(i, flat);
            s.hmsg = "Every HUD part is back as the game has it.";
            hud_bump(s);
            std::fprintf(stderr, "[skyo-hud] RESET ALL (%d parts) | %s\n", n, where_text().c_str());
        }
        return;
    }
    if (row >= 5000 && row < 5100) {
        if (act & (kCross | kRight)) { s.hpart = row - 5000, s.hv = 1, s.hmsg.clear(); hud_set_cur(s, 0); g_version.fetch_add(1); }
        return;
    }
    if (row == 5100) {
        if (hudcfg::cross_back() && (act & kCross)) { hud_back(s); return; }   // B121: CROSS = the same as BACK, only LEFT / RIGHT change ON / OFF
        if (act & (kCross | kLeft | kRight)) {
            { std::lock_guard<std::mutex> l(t.m); if (s.hpart >= 0 && s.hpart < t.n) t.cur[s.hpart].on = !t.cur[s.hpart].on; }
            hudcfg::save_part(s.hpart, flat);
            s.hmsg.clear();
            hud_bump(s);
            hud_log_part("SHOWN changed", s.hpart);
        }
    } else if (row == 5101) {
        if (act & kCross) {
            if (!frame_ctx_pause) { s.hmsg = "Open PC OPTIONS from the pause screen of a flight to edit with a preview."; g_version.fetch_add(1); return; }
            { std::lock_guard<std::mutex> l(t.m); if (s.hpart >= 0 && s.hpart < t.n) s.hsaved = t.cur[s.hpart]; }
            s.hv = 2, s.hheld = 0, s.hmsg.clear();
            t.edit.store(true);
            hud_bump(s);
            hud_log_part("EDIT started", s.hpart);
        }
    } else if (row == 5102) {
        if (act & kCross) {
            hud_reset_part(s.hpart, flat);
            s.hmsg = "Reset: this part is as the game has it.";
            hud_bump(s);
            hud_log_part("RESET", s.hpart);
        }
    }
}

// Returns true when the menu took the pad: the buttons are zero and the sticks centred for the game. Called first in skyo_vr_pad_filter, on the EE thread, once per game frame.
inline bool pad(std::uint16_t *buttons, std::uint8_t *axes, std::uint64_t frame) {
    if (!enabled()) return false;
    State &s = st();
    PadMem &pm = padmem();
    {   // B104 test only: SKYO_OPT_PAD_TEST=<from>-<to>:<hex buttons>[,...] ORs those pad bits into the pad at those fields, before the menu sees it (Select 1, Start 8, Up 10, Right 20, Down 40, Left 80, Cross 4000); nothing unless set
        struct T { unsigned long long a, b; unsigned m; bool set; };
        static std::vector<T> tests;
        static bool init = false;
        if (!init) {
            init = true;
            if (const char *t = std::getenv("SKYO_OPT_PAD_TEST"))
                for (const char *q = t; *q;) {
                    char *e = nullptr;
                    const unsigned long long a = std::strtoull(q, &e, 10);
                    if (e == q || *e != '-') break;
                    const unsigned long long bb = std::strtoull(e + 1, &e, 10);
                    if (*e != ':') break;
                    const bool st_ = e[1] == '=';
                    const unsigned long m = std::strtoul(e + 1 + (st_ ? 1 : 0), &e, 16);
                    tests.push_back({a, bb, static_cast<unsigned>(m), st_});
                    while (*e && *e != ',') ++e;
                    q = *e == ',' ? e + 1 : e;
                }
            if (!tests.empty()) std::fprintf(stderr, "[skyo-options] SKYO_OPT_PAD_TEST: %zu scripted pad span(s) (test only)\n", tests.size());
        }
        for (const T &t : tests) if (t.set && frame >= t.a && frame <= t.b) { *buttons = static_cast<std::uint16_t>(t.m); axes[0] = axes[1] = axes[2] = axes[3] = 0x80; }   // B115: a set span also centres the sticks (the replay's sticks would move the menu cursor)   // from-to:=hex sets the pad (a replay holds buttons)
        for (const T &t : tests) if (!t.set && frame >= t.a && frame <= t.b) *buttons = static_cast<std::uint16_t>(*buttons | t.m);
    }
    std::uint16_t b = *buttons;
    // the left stick works as the D-pad (a HOTAS stick has no hat in some set-ups): beyond 55 % of the travel
    if (g_open.load()) {
        const int lx = static_cast<int>(axes[2]) - 128, ly = static_cast<int>(axes[3]) - 128;
        if (lx < -70) b |= kLeft;
        if (lx > 70) b |= kRight;
        if (ly < -70) b |= kUp;
        if (ly > 70) b |= kDown;
    }
    const std::uint16_t edge = static_cast<std::uint16_t>(b & ~pm.prev);
    const int ctx = g_ctx.load();
    bool consumed = false;
    if (!g_open.load()) {
        if (pm.block) {   // after closing: nothing reaches the game until every button is let go
            if (*buttons == 0) pm.block = false;
            else consumed = true;
        } else if ((edge & kSelect) && ctx != kCtxNone && !(b & kStart)) {
            do_open(ctx, frame);
            consumed = true;
        }
    }
    if (g_open.load() && !consumed) consumed = true;
    if (consumed && g_open.load()) {
        std::lock_guard<std::mutex> l(s.m);
        // auto repeat of Left / Right (value) and Up / Down (list): first after 22 frames, then every 5
        std::uint16_t rb = static_cast<std::uint16_t>(b & (kUp | kDown | kLeft | kRight));
        std::uint16_t act = edge;
        if (rb && rb == pm.rep_b) { if (++pm.rep_t >= 22 && (pm.rep_t - 22) % 5 == 0) act = static_cast<std::uint16_t>(act | rb); }
        else pm.rep_b = rb, pm.rep_t = 0;
        const bool opened_now = frame == s.opened_frame;
        if (opened_now) act = 0;
        const bool was_edit = s.hv == 2 && hud_page(s);   // B116: EDIT mode takes the pad (hud_edit_pad), the list does not move
        if (was_edit) { hud_edit_pad(s, b, edge); act = 0; }
        std::vector<int> rows = rows_of(s);
        const int n = static_cast<int>(rows.size());
        bool closing = false;
        auto leave_page = [&]() { const int from = s.page; s.page = -1; s.cur = 0; s.top = 0; const std::vector<int> vp = visible_pages(s.model); for (size_t i = 0; i < vp.size(); ++i) if (vp[i] == from) s.cur = static_cast<int>(i); g_version.fetch_add(1); };   // back to the list with the cursor on the page just left
        if (act & kUp) { s.cur = (s.cur + n - 1) % n; g_version.fetch_add(1); }
        if (act & kDown) { s.cur = (s.cur + 1) % n; g_version.fetch_add(1); }
        if ((act & (kUp | kDown)) && !s.hmsg.empty()) s.hmsg.clear();   // B116
        if (s.cur < s.top) s.top = s.cur;
        if (s.cur >= s.top + nrows(s.gv)) s.top = s.cur - nrows(s.gv) + 1;
        if (n <= nrows(s.gv)) s.top = 0;
        if (s.gv > 0 && s.cur >= n) { s.cur = n - 1; s.top = std::max(0, std::min(s.top, s.cur)); }   // B115: the list got shorter (a new scan)
        const int row = s.cur >= 0 && s.cur < n ? rows[static_cast<size_t>(s.cur)] : -2;
        const bool on_quit = row == -4 && s.gv == 0;   // B107: the QUIT GAME row of the top list
        if (s.quit_armed && (!on_quit || (act & (kTri | kLeft | kRight | kUp | kDown | kSelect)))) {   // B106/B107: moving away, TRIANGLE (cancel only: only while the question is armed, the menu stays open), SELECT: the question is withdrawn
            s.quit_armed = false; g_version.fetch_add(1);
            std::fprintf(stderr, "[skyo-options] QUIT GAME cancelled\n");
            if (act & kTri) act = static_cast<std::uint16_t>(act & ~kTri);
        }
        {   // B125: UNLOCK ALL PLANES, OFF -> ON asks first (as QUIT GAME): CROSS arms the warning, CROSS again turns it ON; every other input withdraws it and the option stays OFF. ON -> OFF needs no question.
            const bool on_unlock = s.gv == 0 && row >= 0 && row < 1000 && !std::strcmp(s.model.items[static_cast<size_t>(row)].key, "SKYO_UNLOCK_PLANES");
            if (s.unlock_armed && (!on_unlock || (act & (kTri | kLeft | kRight | kUp | kDown | kSelect)))) {
                s.unlock_armed = false; g_version.fetch_add(1);
                std::fprintf(stderr, "[skyo-options] UNLOCK ALL PLANES cancelled: stays OFF\n");
                if (act & kTri) act = static_cast<std::uint16_t>(act & ~kTri);
            }
            if (on_unlock) {
                const std::string &uv = s.model.val[static_cast<size_t>(row)];
                const bool is_on = uv != "0" && !uv.empty();
                if (!is_on) {
                    if (act & kCross) {
                        if (!s.unlock_armed) { s.unlock_armed = true; g_version.fetch_add(1); std::fprintf(stderr, "[skyo-options] UNLOCK ALL PLANES asked: press CROSS again to confirm\n"); }
                        else { s.unlock_armed = false; change_value(s, row, +1); std::fprintf(stderr, "[skyo-options] UNLOCK ALL PLANES confirmed: ON\n"); }
                    }
                    act = static_cast<std::uint16_t>(act & ~(kLeft | kRight | kCross));   // the row is handled here
                }
            }
        }
        const bool hudrow = s.gv == 0 && hud_page(s) && (row >= 5000 || row == -6 || (row == -3 && s.hv == 1));
        if (s.gv > 0) gv_act(s, row, act);
        else if (hudrow) hud_act(s, row, act, s.ctx_at_open == kCtxPause ? 1 : 0);
        else if (on_quit) {
            if (act & kCross) {
                if (!s.quit_armed) { s.quit_armed = true; g_version.fetch_add(1); std::fprintf(stderr, "[skyo-options] QUIT GAME asked: press CROSS again to quit\n"); }
                else {
                    std::fprintf(stderr, "[skyo-options] QUIT GAME chosen: the memory card file is written, the game ends\n");
                    if (s.dirty_file) { s.dirty_file = false; save_file(); }   // changed rows are kept
                    if (g_quit_cmd) g_quit_cmd();
                }
            }
        } else if (row >= 0 && row < 1000) {   // an item
            Item &it = s.model.items[static_cast<size_t>(row)];
            auto clk = [&](int e, const char *what) {
                if (s.ctx_at_open == kCtxPause && g_clock_cmd) { g_clock_cmd(e); std::fprintf(stderr, "[skyo-options] TIME OF DAY: %s (sent to the clock control; shown at once behind the menu, kept when the flight resumes)\n", what); }
                else std::fprintf(stderr, "[skyo-options] TIME OF DAY: %s ignored (the menu was not opened from the pause screen of a flight)\n", what);
            };
            if (it.kind == kClockSpeed) { if (act & kLeft) clk(2, "slower"); if (act & (kRight | kCross)) clk(1, "faster"); }
            else if (!std::strcmp(it.key, "CLOCK_HOUR")) { if (act & kCross) clk(3, "one hour later"); }
            else if (!std::strcmp(it.key, "CLOCK_MISSION")) { if (act & kCross) clk(4, "back to the mission's own time"); }
            else if (it.kind == kAction) { if (act & (kCross | kRight | kLeft)) { if (!std::strcmp(it.key, "RECENTRE")) { s.recentre_req = 1; std::fprintf(stderr, "[skyo-options] RECENTRE chosen\n"); g_version.fetch_add(1); } else if (!std::strcmp(it.key, "SR_GHOSTS") && (act & (kCross | kRight))) gv_enter(s); } }
            else {
                if (act & kLeft) change_value(s, row, -1);
                if (act & (kRight | kCross)) change_value(s, row, +1);
            }
        } else if (row >= 1000) {       // a page of the top list
            if (act & (kCross | kRight)) { s.page = row - 1000; s.cur = 0; s.top = 0; g_version.fetch_add(1); std::fprintf(stderr, "[skyo-options] page %s entered (field %llu)\n", s.model.pages[static_cast<size_t>(s.page)].name, static_cast<unsigned long long>(frame)); }
        } else if (row == -2) {         // EXIT
            if (act & kCross) closing = true;
        } else if (row == -3) {         // BACK
            if (act & kCross) leave_page();
        }
        if (act & kTri) { if (s.gv > 0) gv_back(s); else if (s.hv == 1 && hud_page(s)) hud_back(s); else if (s.page >= 0) leave_page(); else closing = true; }
        if (edge & kSelect && !opened_now && !was_edit) closing = true;
        if (closing) { s.m.unlock(); do_close(frame); s.m.lock(); pm.block = true; }
    }
    pm.prev = b;
    if (consumed) {
        *buttons = 0;
        axes[0] = axes[1] = axes[2] = axes[3] = 0x80;
        return true;
    }
    return false;
}

// port 2 (a second pad can reach the game: host\window.cpp poll_port(1)): neutral while the menu is open or closing; returns the ports the runtime must hand over this frame (bit 0 = port 1 forced, bit 1 = port 2)
inline unsigned pad2(std::uint16_t *buttons2, std::uint8_t *axes2) {
    if (!enabled()) return 0;
    if (!(g_open.load() || padmem().block)) return 0;
    *buttons2 = 0;
    axes2[0] = axes2[1] = axes2[2] = axes2[3] = 0x80;
    return 3u;
}

// ---- the game's context, read at the vblank on the EE thread -----------------------------------------------------------------------------------------------------------
// the modal pause loops (0x12FE20, 0x12FB38, 0x12F8A0) set 0x282E8C and 0x283F48; the stage word 0x282EA4 is 10 on the game's Options page (the help text picker 0x1136C8)
inline void note_game(const std::uint8_t *ram, std::uint64_t frame) {
    g_field.store(frame);
    { std::uint32_t gm; std::memcpy(&gm, ram + 0x283F7C, 4); g_gmode.store(gm, std::memory_order_relaxed); }   // B125 (SKYO_SMART_ADVENTURE)
    {   // B131: the clear / fail word and the crash word, with the field of the last change
        std::uint32_t cl, cr;
        std::memcpy(&cl, ram + 0x283FBC, 4), std::memcpy(&cr, ram + 0x3766D0, 4);
        if (cl != g_state_clr.load(std::memory_order_relaxed) && (cl & 1u)) g_state_clear_field.store(frame, std::memory_order_relaxed);
        if (cr != g_state_crash.load(std::memory_order_relaxed) && cr != 0) g_state_crash_field.store(frame, std::memory_order_relaxed);
        g_state_clr.store(cl, std::memory_order_relaxed), g_state_crash.store(cr, std::memory_order_relaxed), g_state_field.store(frame, std::memory_order_relaxed);
        std::uint32_t mp, mo;
        std::memcpy(&mp, ram + 0x284104, 4), std::memcpy(&mo, ram + 0x2833F0, 4);
        g_state_mp.store(mp, std::memory_order_relaxed), g_state_mpobj.store(mo, std::memory_order_relaxed);
    }
    if (!enabled()) return;
    auto rd = [&](std::uint32_t a) { std::uint32_t v; std::memcpy(&v, ram + a, 4); return v; };
    const std::uint32_t w8c = rd(0x282E8C), w48 = rd(0x283F48), scr = rd(0x282EA4), mode = rd(0x283F7C);
    {   // B108 test only: SKYO_B108_SNAP=<vblank>[,<vblank>...]: a checksum of the game's globals (0x280000..0x2A0000) and the state words at those vblanks (the game's own state, to compare runs)
        static std::vector<std::uint64_t> at;
        static bool init = false;
        if (!init) { init = true; if (const char *e = std::getenv("SKYO_B108_SNAP")) for (const char *q = e; *q;) { char *en = nullptr; const unsigned long long v = std::strtoull(q, &en, 10); if (en == q) break; at.push_back(v); q = en; while (*q == ',') ++q; } }
        for (std::uint64_t v : at) if (v == frame) {
            std::uint64_t h = 1469598103934665603ull;
            for (std::uint32_t a = 0x280000; a < 0x2A0000; a += 4) { std::uint32_t x; std::memcpy(&x, ram + a, 4); h = (h ^ x) * 1099511628211ull; }
            std::fprintf(stderr, "[b108snap] vblank %llu: globals fnv %016llx, 0x282E8C=%u 0x283F48=%u stage %u mode %u\n", static_cast<unsigned long long>(frame), static_cast<unsigned long long>(h), w8c, w48, scr, mode);
        }
    }
    int c = kCtxNone;
    if (w8c == 1 && w48 != 0) c = kCtxPause;
    else if (g_options_page.load() && w48 == 0 && w8c == 0) c = kCtxOptions;
    static int menu_run = 0;
    static bool any_logged = false;
    if (!any_logged) { any_logged = true; std::fprintf(stderr, "[skyo-options] SKYO_OPT_COMPACT %s (PC OPTIONS lists start under the banner and show %d rows; 0 = as B117, %d rows)\n", compact_on() ? "ON" : "off", nrows(0), kRows); std::fprintf(stderr, "[skyo-options] SKYO_OPT_ANYMENU %s (SELECT opens PC OPTIONS on the game's menu screens too; 0 = pause and Options page only, as B107)\n", anymenu_on() ? "ON" : "off"); }
    if (c == kCtxNone && anymenu_on() && g_menu_screen.load() && (!g_menu_pic_required.load() || g_flat_menu_pic.load())) { if (++menu_run >= kMenuDebounce) c = kCtxMenu; }
    else menu_run = 0;
    if (g_open.load()) c = std::max(c, st().ctx_at_open);   // while the menu is open the context stays what it was
    static int last = -1;
    static std::uint32_t l8c = ~0u, l48 = ~0u, lsc = ~0u, lmo = ~0u;
    if (log_on() && (c != last || w8c != l8c || w48 != l48 || scr != lsc || mode != lmo)) {
        std::fprintf(stderr, "[skyo-options] game state at vblank %llu: 0x282E8C=%u 0x283F48=%u stage 0x282EA4=%u mode 0x283F7C=%u -> context %s\n", static_cast<unsigned long long>(frame), w8c, w48, scr, mode, c == kCtxPause ? "PAUSE" : c == kCtxOptions ? "OPTIONS PAGE" : c == kCtxMenu ? "MENU" : "none");
        last = c, l8c = w8c, l48 = w48, lsc = scr, lmo = mode;
    }
    if (c != g_ctx.load()) g_version.fetch_add(1);
    g_ctx.store(c);
}

// ---- B110 SKYO_SR_LOG (test aid, default 0 = nothing): one log line whenever one of the game's state words changes, for speedrun timing research (docs\SPEEDRUN.md).
// Independent of SKYO_PC_OPTIONS. g_sr_screen is set by the renderer thread (vr_options_gpu.inc ovl_note_mesh): 0 unknown, 1 flight, 2 loading, 3 title, 4 movie, 5 menu, 6 other non-flight picture.
inline bool sr_on() { static const bool v = [] { const char *e = std::getenv("SKYO_SR_LOG"); return e && e[0] == '1'; }(); return v; }
inline std::atomic<int> g_sr_screen{0};
inline const std::chrono::steady_clock::time_point g_sr_t0 = std::chrono::steady_clock::now();
inline long long sr_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_sr_t0).count(); }
inline const char *sr_scr_name(int s) { static const char *n[7] = {"unknown", "flight", "loading", "title", "movie", "menu", "other"}; return n[s < 0 || s > 6 ? 0 : s]; }
inline void sr_poll(const std::uint8_t *ram, std::uint64_t frame) {
    static bool logged = false;
    if (!logged) { logged = true; std::fprintf(stderr, "[skyo-sr] SKYO_SR_LOG %s (one line per change of the game's state words: stage, mode, clear/end word, timer, replay flag, results, pause, screen context, quick save/load)\n", sr_on() ? "ON" : "off"); }
    if (!sr_on() || !ram) return;
    auto rd = [&](std::uint32_t a) { std::uint32_t v; std::memcpy(&v, ram + a, 4); return v; };
    struct S { std::uint32_t stage, mode, clr, tmr, w4008, demo, res, p8c, p48; int ctx, scr; };
    static S last{}; static bool have = false;
    const S s{rd(0x282EA4), rd(0x283F7C), rd(0x283FBC), rd(0x283F00), rd(0x284008), rd(0x283F80), rd(0x283A2C), rd(0x282E8C), rd(0x283F48), g_ctx.load(), g_sr_screen.load()};
    const bool other = !have || s.stage != last.stage || s.mode != last.mode || s.clr != last.clr || s.w4008 != last.w4008 || s.demo != last.demo || s.res != last.res
                       || s.p8c != last.p8c || s.p48 != last.p48 || s.ctx != last.ctx || s.scr != last.scr;
    const bool reset = have && s.tmr == 0 && last.tmr != 0;
    if (other || reset) {
        std::fprintf(stderr, "[skyo-sr] field %llu t=%lldms stage=%08x mode=%08x clear=%08x timer=%08x w284008=%08x demo=%08x results=%08x p282E8C=%08x p283F48=%08x ctx=%s screen=%s%s\n",
                     static_cast<unsigned long long>(frame), sr_ms(), s.stage, s.mode, s.clr, s.tmr, s.w4008, s.demo, s.res, s.p8c, s.p48,
                     s.ctx == kCtxPause ? "pause" : s.ctx == kCtxOptions ? "options" : s.ctx == kCtxMenu ? "menu" : "none", sr_scr_name(s.scr), reset && !other ? " (timer reset)" : "");
        last = s; have = true;
    }
}
inline void sr_event(const char *what) {
    if (!sr_on()) return;
    std::fprintf(stderr, "[skyo-sr] field %llu t=%lldms EVENT %s\n", static_cast<unsigned long long>(g_field.load()), sr_ms(), what);
}

// ---- the picture: one RGBA bitmap (straight alpha) of the 4:3 box, composed on the CPU ----------------------------------------------------------------------------------
constexpr int kW = 1280, kH = 960;
struct Canvas {
    int w = kW, h = kH;
    std::vector<std::uint8_t> px;
    Canvas(int w_ = kW, int h_ = kH) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_ * 4, 0) {}   // B112: a smaller canvas for the speedrun timer
    void clear() { std::fill(px.begin(), px.end(), static_cast<std::uint8_t>(0)); }
    inline void blend(int x, int y, int r, int g, int b, float a) {   // source over, straight alpha
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0.0f) return;
        std::uint8_t *p = &px[(static_cast<size_t>(y) * w + x) * 4];
        const float da = p[3] / 255.0f, oa = a + da * (1.0f - a);
        if (oa <= 0.0f) return;
        for (int c = 0; c < 3; ++c) { const float s = c == 0 ? r : c == 1 ? g : b; p[c] = static_cast<std::uint8_t>(std::min(255.0f, (s * a + p[c] * da * (1.0f - a)) / oa + 0.5f)); }
        p[3] = static_cast<std::uint8_t>(std::min(255.0f, oa * 255.0f + 0.5f));
    }
    void rect(int x0, int y0, int x1, int y1, int r, int g, int b, float a) { for (int y = std::max(0, y0); y < std::min(h, y1); ++y) for (int x = std::max(0, x0); x < std::min(w, x1); ++x) blend(x, y, r, g, b, a); }
    void rrect(int x0, int y0, int x1, int y1, int rad, int r, int g, int b, float a) {   // rounded corners, 1 px soft edge
        for (int y = std::max(0, y0); y < std::min(h, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(w, x1); ++x) {
                const float cx = x + 0.5f < x0 + rad ? x0 + rad : x + 0.5f > x1 - rad ? x1 - rad : x + 0.5f, cy = y + 0.5f < y0 + rad ? y0 + rad : y + 0.5f > y1 - rad ? y1 - rad : y + 0.5f;
                const float d = std::sqrt((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
                const float cov = std::min(1.0f, std::max(0.0f, rad - d + 0.5f));
                blend(x, y, r, g, b, a * cov);
            }
    }
    // text: sx / sy scale the atlas bitmaps (bold 46 px, light 34 px); (x, base) = the pen's start on the baseline; returns the pen's end
    int text(const OptFont &f, const char *s, int x, int base, float sx, float sy, int r, int g, int b, float a, float track = 0.0f) {
        float pen = static_cast<float>(x);
        for (const char *c = s; *c; ++c) {
            const int ci = static_cast<unsigned char>(*c) - 32;
            if (ci < 0 || ci >= 95) continue;
            const OptGlyph &gl = f.g[ci];
            if (gl.w > 0) {
                const float gx0 = pen + gl.x0 * sx, gy0 = base + gl.y0 * sy, gx1 = gx0 + gl.w * sx, gy1 = gy0 + gl.h * sy;
                for (int y = static_cast<int>(std::floor(gy0)); y < static_cast<int>(std::ceil(gy1)); ++y)
                    for (int xx = static_cast<int>(std::floor(gx0)); xx < static_cast<int>(std::ceil(gx1)); ++xx) {
                        const float u = (xx + 0.5f - gx0) / sx - 0.5f, v = (y + 0.5f - gy0) / sy - 0.5f;   // source texel centre
                        const int u0 = static_cast<int>(std::floor(u)), v0 = static_cast<int>(std::floor(v));
                        const float fu = u - u0, fv = v - v0;
                        auto at = [&](int uu, int vv) -> float { if (uu < 0 || vv < 0 || uu >= gl.w || vv >= gl.h) return 0.0f; return f.bits[gl.off + vv * gl.w + uu] / 255.0f; };
                        const float cov = at(u0, v0) * (1 - fu) * (1 - fv) + at(u0 + 1, v0) * fu * (1 - fv) + at(u0, v0 + 1) * (1 - fu) * fv + at(u0 + 1, v0 + 1) * fu * fv;
                        if (cov > 0.002f) blend(xx, y, r, g, b, a * cov);
                    }
            }
            pen += gl.adv * sx + track;
        }
        return static_cast<int>(pen);
    }
    int width(const OptFont &f, const char *s, float sx, float track = 0.0f) const {
        float pen = 0;
        for (const char *c = s; *c; ++c) { const int ci = static_cast<unsigned char>(*c) - 32; if (ci >= 0 && ci < 95) pen += f.g[ci].adv * sx + track; }
        return static_cast<int>(pen);
    }
};

inline const char *when_text(int w) {
    return w == kLive ? "Shown at once." : w == kOnResume ? "Applies on resume: the next picture of the flight." : w == kAtSelect ? "Applies at the next aircraft select." : "Applies after a restart.";
}
// B79: the line that says when a row shows: the live pause mesh makes the rows with `step` show at once while the menu is open over a pause (and the renderer has a sane live mesh)
inline const char *when_text_for(const Item &it, int ctx_at_open) {
    if (g_shadow_freed.load() && !std::strcmp(it.key, "SKYO_VR_SHADOW_START")) return "OFF is at once; ON needs a restart (memory was freed).";   // B94
    if (it.needs_step && live_on() && ctx_at_open == kCtxPause && g_live_ok.load()) return "Shown at once.";
    return when_text(it.when);
}
inline const char *clk_speed_name(int i) { static const char *n[5] = {"STOP", "1X", "60X", "600X", "3600X"}; return n[i < 0 ? 0 : i > 4 ? 4 : i]; }
inline std::string clk_hhmm() { const int t = g_clk_sec.load(); char b[16]; std::snprintf(b, sizeof b, "%02d:%02d", (t / 3600) % 24, (t / 60) % 60); return b; }
inline std::string shown_value(const Item &it, const std::string &v) {
    if (it.kind == kChoice) { const bool ns = smart_hidden_for(it) && v == "smart"; for (const Choice &c : it.ch) if (ns ? !std::strcmp(c.val, "max") : v == c.val) return c.label; return v; }   // B126: a saved SMART shows as MAX while SMART is hidden
    return v;
}
// B115 SPEEDRUN > GHOSTS: the lists (gv 1..4) and the lines above them
inline void gv_draw(Canvas &cv, State &s, const std::vector<int> &rows) {
    const int n = static_cast<int>(rows.size());
    auto fit = [&](const std::string &t, float k, int maxw) { while (cv.width(kFontBold, t.c_str(), k) > maxw && k > 0.4f) k -= 0.04f; return k; };
    const glib::Mission *gm = s.gv == 3 ? gv_mission(s) : nullptr;
    if (s.gv == 2 && !s.gsnap.m.empty()) {
        const int c = 140;
        cv.text(kFontLight, "MISSION", 226, 252, 0.7f, 0.7f, c, c + 10, c + 10, 1.0f, 1.0f);
        cv.text(kFontLight, "AIRCRAFT", 700, 252, 0.7f, 0.7f, c, c + 10, c + 10, 1.0f, 1.0f);
        cv.text(kFontLight, "BEST", 935, 252, 0.7f, 0.7f, c, c + 10, c + 10, 1.0f, 1.0f);
        cv.text(kFontLight, "GHOSTS", 1085, 252, 0.7f, 0.7f, c, c + 10, c + 10, 1.0f, 1.0f);
    } else if (s.gv == 2) {
        cv.text(kFontBold, s.gsnap.gen == 0 && !s.gsnap.done ? "READING THE GHOST FOLDER..." : "NO GHOSTS YET", 226, 262, 0.8f, 0.86f, 200, 200, 204, 1.0f);
        cv.text(kFontLight, "Switch GHOST on (SPEEDRUN page) and clear a mission: every clear is saved.", 226, 300, 0.72f, 0.72f, 150, 200, 190, 1.0f, 1.0f);
    } else if (s.gv == 4) {
        cv.text(kFontBold, "COMING LATER: FULL-RUN GHOSTS", 226, 262, 0.8f, 0.86f, 255, 200, 110, 1.0f);
        cv.text(kFontLight, s.gv_cat == 1 ? "NG+ runs will keep a ghost of the whole run, as LEVELS does for one mission." : "ANY% runs will keep a ghost of the whole run, as LEVELS does for one mission.", 226, 300, 0.72f, 0.72f, 150, 200, 190, 1.0f, 1.0f);
    } else if (s.gv == 3 && gm) {
        std::string l1 = glib::plane_text(gm->plane) + "     BEST IL TIME ";
        const auto b = s.gsnap.best_il.find(static_cast<int>(gm->stage));
        l1 += (gm->mode == 0 && b != s.gsnap.best_il.end()) ? spd::fmt_il(b->second) : std::string("--");
        l1 += "     " + std::to_string(gm->ents.size()) + " GHOST" + (gm->ents.size() == 1 ? "" : "S");
        cv.text(kFontLight, l1.c_str(), 226, 214, 0.78f, 0.78f, 196, 214, 214, 1.0f, 1.0f);
        std::string l2 = "LAST CLEARS ";
        std::vector<const glib::Entry *> byd;
        for (const glib::Entry &e : gm->ents) byd.push_back(&e);
        std::sort(byd.begin(), byd.end(), [](const glib::Entry *a, const glib::Entry *c) { return a->stamp > c->stamp; });
        for (size_t i = 0; i < byd.size() && i < 5; ++i) l2 += (i ? "   " : "") + spd::fmt_il(byd[i]->clear);
        float k = 0.78f;
        while (cv.width(kFontLight, l2.c_str(), k, 1.0f) > 960 && k > 0.5f) k -= 0.04f;
        cv.text(kFontLight, l2.c_str(), 226, 252, k, k, 150, 200, 190, 1.0f, 1.0f);
    }
    for (int i = 0; i < std::min(n - s.top, nrows(s.gv)); ++i) {
        const int ri = s.top + i, row = rows[static_cast<size_t>(ri)];
        const bool sel = ri == s.cur;
        const int base = row_base(s.gv, i);
        const int cr = sel ? 244 : 104, cg = sel ? 244 : 104, cb = sel ? 244 : 108;
        auto dim = [&](int v) { return sel ? v + 40 > 255 ? 255 : v + 40 : v; };
        std::string label;
        if (row == -3) label = "BACK";
        else if (row == -5) label = "USE FASTEST";
        else if (row >= 4000) { label = spd::fmt_il(gm && static_cast<size_t>(row - 4000) < gm->ents.size() ? gm->ents[static_cast<size_t>(row - 4000)].clear : 0u); }
        else if (row >= 3000) { const glib::Mission &m = s.gsnap.m[static_cast<size_t>(row - 3000)]; label = glib::title_text(m.stage, m.mode); }
        else if (row == 2000) label = "LEVELS";
        else if (row == 2001) label = "NG+";
        else if (row == 2002) label = "ANY%";
        const float k = row >= 3000 && row < 4000 ? fit(label, 1.02f, 440) : 1.02f;
        cv.text(kFontBold, label.c_str(), 226, base + 2, k, 1.08f, 0, 0, 0, 0.6f);
        cv.text(kFontBold, label.c_str(), 224, base, k, 1.08f, cr, cg, cb, 1.0f);
        if (row == 2000) { size_t nf = 0; for (const glib::Mission &m : s.gsnap.m) nf += m.ents.size(); const std::string t = std::to_string(nf) + " GHOST" + (nf == 1 ? "" : "S"); cv.text(kFontBold, t.c_str(), 860, base, 0.7f, 0.76f, dim(104), dim(104), dim(108), 1.0f); }
        else if (row == 2001 || row == 2002) cv.text(kFontBold, "(COMING LATER)", 860, base, 0.7f, 0.76f, dim(104), dim(104), dim(108), 1.0f);
        else if (row >= 3000 && row < 4000) {
            const glib::Mission &m = s.gsnap.m[static_cast<size_t>(row - 3000)];
            const std::string pl = glib::plane_text(m.plane), bt = m.ents.empty() ? std::string("--") : spd::fmt_il(m.ents[0].clear), cn = "x" + std::to_string(m.ents.size());
            cv.text(kFontBold, pl.c_str(), 700, base, 0.66f, 0.74f, dim(120), dim(120), dim(124), 1.0f);
            cv.text(kFontBold, bt.c_str(), 935, base, 0.84f, 0.9f, sel ? 255 : 190, sel ? 214 : 160, sel ? 90 : 70, 1.0f);
            cv.text(kFontBold, cn.c_str(), 1085, base, 0.76f, 0.82f, dim(120), dim(120), dim(124), 1.0f);
        } else if (row == -5) {
            const bool inuse = gm && gm->sel_idx < 0;
            cv.text(kFontBold, inuse ? "(IN USE)" : "(DEFAULT)", 860, base, 0.7f, 0.76f, inuse ? 120 : dim(104), inuse ? 235 : dim(104), inuse ? 140 : dim(108), 1.0f);
        } else if (row >= 4000 && gm && static_cast<size_t>(row - 4000) < gm->ents.size()) {
            const int gi = row - 4000;
            const glib::Entry &e = gm->ents[static_cast<size_t>(gi)];
            const std::string dt = glib::disp_date(e.stamp);
            cv.text(kFontBold, dt.c_str(), 480, base, 0.76f, 0.82f, dim(120), dim(120), dim(124), 1.0f);
            int x = 860;
            if (gi == 0) { x = cv.text(kFontBold, "BEST", x, base, 0.76f, 0.82f, 255, 214, 90, 1.0f) + 24; }
            if (gi == gm->chosen_idx() && gm->sel_idx >= 0) cv.text(kFontBold, "SELECTED", x, base, 0.76f, 0.82f, 120, 235, 140, 1.0f);
        }
    }
}
// B116 the HUD page: the rows (hv 0 = the parts with ON / OFF, hv 1 = one part)
inline void hud_draw(Canvas &cv, State &s, const std::vector<int> &rows) {
    hudcfg::Table &t = hudcfg::tb();
    const int n = static_cast<int>(rows.size());
    const bool flat = s.model.flat;
    for (int i = 0; i < std::min(n - s.top, nrows(s.gv)); ++i) {
        const int ri = s.top + i, row = rows[static_cast<size_t>(ri)];
        const bool sel = ri == s.cur;
        const int base = row_base(s.gv, i);
        const int cr = sel ? 244 : 104, cg = sel ? 244 : 104, cb = sel ? 244 : 108;
        auto dim = [&](int v) { return sel ? v + 40 > 255 ? 255 : v + 40 : v; };
        std::string label;
        bool on = true, moved = false;
        if (row == -3) label = "BACK";
        else if (row == -6) label = "RESET ALL";
        else if (row == 5100) { label = "SHOWN"; if (hudcfg::menu_fix()) { std::lock_guard<std::mutex> l(t.m); if (s.hpart >= 0 && s.hpart < t.n) on = t.cur[s.hpart].on; } }   // B120: the lit word is the part's real value
        else if (row == 5101) label = "EDIT";
        else if (row == 5102) label = "RESET";
        else {
            const int pi = row >= 5000 && row < 5100 ? row - 5000 : s.hpart;
            std::lock_guard<std::mutex> l(t.m);
            if (pi >= 0 && pi < t.n) { label = hudcfg::info(t.name[pi])->label; on = t.cur[pi].on; moved = flat ? !hudcfg::flat_same(t.cur[pi], t.def[pi]) : !hudcfg::vr_same(t.cur[pi], t.def[pi]); }
        }
        cv.text(kFontBold, label.c_str(), 226, base + 2, 1.02f, 1.08f, 0, 0, 0, 0.6f);
        cv.text(kFontBold, label.c_str(), 224, base, 1.02f, 1.08f, cr, cg, cb, 1.0f);
        if (row >= 5000 && row < 5100) {
            cv.text(kFontBold, on ? "ON" : "OFF", 860, base, 0.9f, 0.97f, on ? (sel ? 190 : 150) : dim(104), on ? (sel ? 255 : 235) : dim(104), on ? (sel ? 190 : 150) : dim(108), 1.0f);
            if (moved) cv.text(kFontBold, "MOVED", 980, base, 0.6f, 0.66f, 255, 200, 110, 1.0f);
        } else if (row == 5100) {
            int x = 860;
            for (int k = 0; k < 2; ++k) { const char *c = k ? "ON" : "OFF"; const bool cur = (k == 1) == on; cv.text(kFontBold, c, x, base, 0.92f, 0.97f, cur ? 244 : 78, cur ? 244 : 78, cur ? 244 : 82, 1.0f); x += cv.width(kFontBold, c, 0.92f) + 30; }
        } else if (row == 5101 || row == 5102 || row == -6) {
            cv.text(kFontBold, "(PRESS CROSS)", 860, base, 0.6f, 0.66f, 104, 104, 108, 1.0f);
        }
    }
}
// B116 EDIT mode: only a small chip at the bottom (the board is hidden, the HUD shows)
inline void hud_edit_chip(Canvas &cv, State &s) {
    hudcfg::Table &t = hudcfg::tb();
    char l1[160] = "";
    {
        std::lock_guard<std::mutex> l(t.m);
        if (s.hpart >= 0 && s.hpart < t.n) {
            const hudcfg::V &c = t.cur[s.hpart];
            if (s.model.flat) std::snprintf(l1, sizeof l1, "%s     X %+.0f   Y %+.0f   SIZE %.0f%%", hudcfg::info(t.name[s.hpart])->label, c.fx, c.fy, c.fs * 100.0f);
            else std::snprintf(l1, sizeof l1, "%s     YAW %+.1f   PITCH %+.1f   SIZE %.0f%%", hudcfg::info(t.name[s.hpart])->label, c.yaw, c.pitch, c.scale * 100.0f);
        }
    }
    const char *l2 = "D-PAD / LEFT STICK: MOVE    L1 / R1: SIZE    CROSS: SAVE    TRIANGLE: CANCEL";
    cv.rrect(110, 872, 1170, 952, 14, 0, 0, 0, 0.72f);
    float k = 0.9f;
    while (cv.width(kFontBold, l1, k) > 1000 && k > 0.5f) k -= 0.05f;
    cv.text(kFontBold, l1, 640 - cv.width(kFontBold, l1, k) / 2, 910, k, k * 1.05f, 244, 224, 150, 1.0f);
    cv.text(kFontLight, l2, 640 - cv.width(kFontLight, l2, 0.7f, 0.6f) / 2, 939, 0.7f, 0.7f, 190, 205, 205, 1.0f, 0.6f);
}
// Draws the menu (open) or the hint (closed). full = no flight picture behind: the whole box is black (the game's own Options page look). Returns the "have something" flag.
inline bool compose(Canvas &cv, bool full) {
    State &s = st();
    cv.clear();
    const int ctx = g_ctx.load();
    const bool open = g_open.load();
    if (!open) {
        if (!hint_wanted() || toast_over_hint()) {
            if (!toast_active()) return false;
            std::string t;
            int kind;
            { std::lock_guard<std::mutex> l(g_toast_m); t = g_toast_text, kind = g_toast_kind; }
            const float sc = 0.62f * 1.25f;
            const int tw = cv.width(kFontBold, t.c_str(), sc * 1.05f);
            const int cx = kW / 2, y0 = 150;
            const int r = kind == 4 ? 255 : 235, g = kind == 4 ? 190 : 235, b = kind == 4 ? 120 : 235;
            cv.rrect(cx - tw / 2 - 30, y0, cx + tw / 2 + 30, y0 + 66, 12, 0, 0, 0, 0.66f);
            cv.text(kFontBold, t.c_str(), cx - tw / 2 + 2, y0 + 49, sc * 1.05f, sc * 1.1f, 0, 0, 0, 0.8f);
            cv.text(kFontBold, t.c_str(), cx - tw / 2, y0 + 47, sc * 1.05f, sc * 1.1f, r, g, b, 1.0f);
            return true;
        }
        // the hint chip: top, centred a little left (the pause picture's time and gauges sit at the corners)
        // B109: the chip is 0.75 of its B108 size (SKYO_OPT_HINT_SCALE, percent, 50..100, default 75), same anchor (cx, top), so it clears the game's own menu text
        static const float hs = [] { int v = 75; if (const char *e = envs("SKYO_OPT_HINT_SCALE")) v = std::atoi(e); v = v < 50 ? 50 : v > 100 ? 100 : v; return v / 100.0f; }();
        const char *t = "SELECT: PC OPTIONS";
        const float fx = 0.62f * 1.05f * hs, fy = 0.62f * 1.1f * hs;
        const int tw = cv.width(kFontBold, t, fx);
        const int cx = 560, y0 = 8, ph = static_cast<int>(50 * hs + 0.5f), pw = static_cast<int>(22 * hs + 0.5f), base = static_cast<int>(35 * hs + 0.5f);
        cv.rrect(cx - tw / 2 - pw, y0, cx + tw / 2 + pw, y0 + ph, static_cast<int>(10 * hs + 0.5f), 0, 0, 0, 0.62f);
        cv.text(kFontBold, t, cx - tw / 2 + 1, y0 + base + 2, fx, fy, 0, 0, 0, 0.8f);
        cv.text(kFontBold, t, cx - tw / 2, y0 + base, fx, fy, 235, 235, 235, 1.0f);
        (void)ctx;
        return true;
    }
    std::lock_guard<std::mutex> l(s.m);
    if (s.hv == 2 && hud_page(s)) { hud_edit_chip(cv, s); return true; }   // B116: EDIT mode: no board, the HUD shows behind this chip
    const bool preview = !full;
    // the veil: black behind the list (a flight picture shows through on the right), whole box black without a preview
    if (full) cv.rect(0, 0, kW, kH, 0, 0, 0, 1.0f);
    else { cv.rect(0, 98, kW, 835, 0, 0, 0, 0.62f); }
    // banner: a steel bar, darker to the right, as the game's OPTIONS banner
    const int by = 98;   // the banner sits at 10 % of the page's height, as the game's
    for (int x = 0; x < kW; ++x) {
        const float t = static_cast<float>(x) / kW;
        const int r = static_cast<int>(143 + (77 - 143) * t), g = static_cast<int>(164 + (90 - 164) * t), b = static_cast<int>(179 + (107 - 179) * t);
        cv.rect(x, by, x + 1, by + 56, r, g, b, 1.0f);
    }
    cv.rect(0, by, kW, by + 4, 40, 48, 60, 1.0f);
    cv.rect(0, by + 52, kW, by + 56, 190, 205, 220, 0.8f);
    if (s.gv > 0) gv_refresh(s);
    std::string gtitle;
    if (s.gv > 0) {
        if (s.gv == 1) gtitle = "GHOSTS";
        else if (s.gv == 2) gtitle = "GHOSTS: LEVELS";
        else if (s.gv == 3) gtitle = glib::title_text(s.gm_stage, s.gm_mode);
        else gtitle = s.gv_cat == 1 ? "GHOSTS: NG+" : "GHOSTS: ANY%";
    }
    std::string htitle;
    if (s.gv == 0 && hud_page(s) && s.hv == 1) { hudcfg::Table &t = hudcfg::tb(); std::lock_guard<std::mutex> lt(t.m); htitle = s.hpart >= 0 && s.hpart < t.n ? hudcfg::info(t.name[s.hpart])->label : "HUD"; }
    const char *title = s.gv > 0 ? gtitle.c_str() : !htitle.empty() ? htitle.c_str() : s.page < 0 ? "PC OPTIONS" : s.model.pages[static_cast<size_t>(s.page)].name;
    {
        const float sx = 0.98f, sy = 1.05f;
        const int tw = cv.width(kFontBold, title, sx);
        const int x = kW - 40 - tw, base = by + 44;
        for (int dy = -2; dy <= 2; ++dy) for (int dx = -2; dx <= 2; ++dx) if (dx || dy) cv.text(kFontBold, title, x + dx, base + dy, sx, sy, 214, 226, 238, 0.9f);
        cv.text(kFontBold, title, x, base, sx, sy, 52, 104, 170, 1.0f);
    }
    // the list
    std::vector<int> rows = rows_of(s);
    const int n = static_cast<int>(rows.size());
    const float lsx = 1.02f, lsy = 1.08f;
    const bool hudp = s.gv == 0 && hud_page(s);
    if (s.gv > 0) gv_draw(cv, s, rows);
    else if (hudp) hud_draw(cv, s, rows);
    for (int i = 0; i < (s.gv > 0 || hudp ? 0 : std::min(n - s.top, nrows(s.gv))); ++i) {
        const int ri = s.top + i;
        const int row = rows[static_cast<size_t>(ri)];
        const bool sel = ri == s.cur;
        const int base = row_base(s.gv, i);
        const int cr = sel ? 244 : 104, cg = sel ? 244 : 104, cb = sel ? 244 : 108;
        const char *label = row >= 1000 ? s.model.pages[static_cast<size_t>(row - 1000)].name : row == -2 ? "EXIT" : row == -3 ? "BACK" : row == -4 ? "QUIT GAME" : s.model.items[static_cast<size_t>(row)].label;
        cv.text(kFontBold, label, 226, base + 2, lsx, lsy, 0, 0, 0, 0.6f);
        cv.text(kFontBold, label, 224, base, lsx, lsy, cr, cg, cb, 1.0f);
        if (row >= 0 && row < 1000 && s.unlock_armed && !std::strcmp(s.model.items[static_cast<size_t>(row)].key, "SKYO_UNLOCK_PLANES")) cv.text(kFontBold, "CROSS TO CONFIRM", 860, base, 0.7f, 0.76f, 255, 120, 110, 1.0f);
        if (row == -4) {
            if (s.quit_armed) cv.text(kFontBold, "(CROSS AGAIN TO QUIT)", 760, base, 0.6f, 0.66f, 255, 120, 110, 1.0f);
            else cv.text(kFontBold, "(PRESS CROSS)", 860, base, 0.6f, 0.66f, 104, 104, 108, 1.0f);
        }
        if (row >= 0 && row < 1000) {
            const Item &it = s.model.items[static_cast<size_t>(row)];
            const std::string &v = s.model.val[static_cast<size_t>(row)];
            const float vs = 0.9f;
            const bool unlock_asking = s.unlock_armed && !std::strcmp(it.key, "SKYO_UNLOCK_PLANES");   // B125: the warning replaces OFF / ON while it is asked
            if (unlock_asking) {}
            else if (it.kind == kChoice) {
                int total = 0;
                const bool nosmart = smart_hidden_for(it);   // B126
                for (const Choice &c : it.ch) { if (nosmart && !std::strcmp(c.val, "smart")) continue; total += cv.width(kFontBold, c.label, vs * 1.02f) + 30; }
                if (total <= 360) {
                    int x = 860;
                    for (const Choice &c : it.ch) {
                        if (nosmart && !std::strcmp(c.val, "smart")) continue;
                        const bool on = (nosmart && v == "smart") ? !std::strcmp(c.val, "max") : v == c.val;
                        cv.text(kFontBold, c.label, x, base, vs * 1.02f, vs * 1.08f, on ? 244 : 78, on ? 244 : 78, on ? 244 : 82, 1.0f);
                        x += cv.width(kFontBold, c.label, vs * 1.02f) + 30;
                    }
                } else {
                    const std::string sv = shown_value(it, v);
                    cv.text(kFontBold, "<", 860, base, vs, vs * 1.08f, 104, 104, 108, 1.0f);
                    cv.text(kFontBold, sv.c_str(), 900, base, vs * 1.02f, vs * 1.08f, 244, 244, 244, 1.0f);
                    cv.text(kFontBold, ">", 900 + cv.width(kFontBold, sv.c_str(), vs * 1.02f) + 14, base, vs, vs * 1.08f, 104, 104, 108, 1.0f);
                }
            } else if (it.kind == kNumber) {
                cv.text(kFontBold, "<", 860, base, vs, vs * 1.08f, 104, 104, 108, 1.0f);
                cv.text(kFontBold, v.c_str(), 912, base, vs * 1.02f, vs * 1.08f, sel ? 244 : 130, sel ? 244 : 130, sel ? 244 : 134, 1.0f);
                cv.text(kFontBold, ">", 1040, base, vs, vs * 1.08f, 104, 104, 108, 1.0f);
            } else if (it.kind == kClockSpeed) {
                const bool ok = s.ctx_at_open == kCtxPause;
                const std::string sv = !ok ? "-" : g_clk_active.load() ? clk_speed_name(g_clk_idx.load()) : "MISSION";
                cv.text(kFontBold, "<", 860, base, vs, vs * 1.08f, 104, 104, 108, 1.0f);
                cv.text(kFontBold, sv.c_str(), 900, base, vs * 1.02f, vs * 1.08f, sel ? 244 : 130, sel ? 244 : 130, sel ? 244 : 134, 1.0f);
                const int ax = 900 + cv.width(kFontBold, sv.c_str(), vs * 1.02f) + 14;
                cv.text(kFontBold, ">", ax, base, vs, vs * 1.08f, 104, 104, 108, 1.0f);
                if (ok) { const std::string tm = clk_hhmm(); cv.text(kFontBold, tm.c_str(), ax + 56, base, 0.7f, 0.76f, 140, 170, 160, 1.0f); }
            } else {
                cv.text(kFontBold, "(PRESS CROSS)", 860, base, 0.6f, 0.66f, 104, 104, 108, 1.0f);
            }
        }
    }
    if (s.top > 0) cv.text(kFontBold, "^", 150, row_base(s.gv, 0), 1.0f, 1.0f, 120, 120, 124, 1.0f);
    if (s.top + nrows(s.gv) < n) cv.text(kFontBold, "v", 150, row_base(s.gv, nrows(s.gv) - 1), 1.0f, 1.0f, 120, 120, 124, 1.0f);
    // the help bar: dark teal, rounded, centred light text; a second line says when the change takes effect
    cv.rrect(69, 845, 1211, 925, 12, 16, 48, 48, 0.94f);
    cv.rrect(71, 847, 1209, 923, 10, 22, 60, 60, 0.35f);
    {
        std::string l1, l2;
        const int row = s.cur >= 0 && s.cur < n ? rows[static_cast<size_t>(s.cur)] : -2;
        if (s.gv > 0) {
            const glib::Mission *gm = s.gv == 3 ? gv_mission(s) : nullptr;
            if (row == -3) l1 = "Back.";
            else if (row == 2000) l1 = "Ghosts of single missions (the LEVELS category).", l2 = "Press CROSS.";
            else if (row == 2001 || row == 2002) l1 = "Coming later: full-run ghosts.", l2 = "Not built yet.";
            else if (row >= 3000 && row < 4000 && static_cast<size_t>(row - 3000) < s.gsnap.m.size()) {
                const glib::Mission &m = s.gsnap.m[static_cast<size_t>(row - 3000)];
                l1 = glib::title_text(m.stage, m.mode) + ", " + glib::plane_text(m.plane) + ": best " + spd::fmt_il(m.ents[0].clear) + ", " + std::to_string(m.ents.size()) + " saved.", l2 = "Press CROSS to see the ghosts and choose one.";
            } else if (row == -5) l1 = "Race the fastest ghost of this mission (the default).", l2 = "Takes effect at the next flight start.";
            else if (row >= 4000 && gm && static_cast<size_t>(row - 4000) < gm->ents.size()) {
                const glib::Entry &e = gm->ents[static_cast<size_t>(row - 4000)];
                l1 = "Race this ghost: " + spd::fmt_il(e.clear) + ", " + glib::disp_date(e.stamp) + ".", l2 = "Press CROSS. Takes effect at the next flight start (a RETRY counts).";
            }
            if (!s.gv_msg.empty()) l2 = s.gv_msg;
        } else if (hudp) {   // B116
            hudcfg::Table &t = hudcfg::tb();
            const char *phelp = "";
            char pnm[16] = "";
            {
                std::lock_guard<std::mutex> lt(t.m);
                const int pi = row >= 5000 && row < 5100 ? row - 5000 : s.hpart;
                if (pi >= 0 && pi < t.n) phelp = hudcfg::info(t.name[pi])->help, std::snprintf(pnm, sizeof pnm, "%s", t.name[pi]);
            }
            if (row >= 5000 && row < 5100) l1 = phelp, l2 = "Press CROSS: show or hide, edit, reset.";
            else if (row == -6) l1 = "Put every HUD part back as the game has it: all shown, none moved or resized.", l2 = "Press CROSS.";
            else if (row == 5100) l1 = phelp, l2 = hudcfg::cross_back() ? "LEFT / RIGHT: ON or OFF. CROSS: done." : "LEFT / RIGHT or CROSS. Saved at once.";
            else if (row == 5101) { l1 = "Move and resize this part with the flight shown behind. D-pad or left stick moves, L1 / R1 sizes."; l2 = s.ctx_at_open != kCtxPause ? "Open PC OPTIONS from the pause screen of a flight to edit with a preview." : (!std::strcmp(pnm, "speedrun") && !spd::on()) ? "Press CROSS. TIMER is OFF: switch it on (SPEEDRUN page) to see the panel while you edit." : "Press CROSS."; }
            else if (row == 5102) l1 = "Put this part back as the game has it.", l2 = "Press CROSS.";
            else l1 = s.hv == 1 ? "Back to the list of parts." : "Back to the list of pages.";
            if (!s.hmsg.empty()) l2 = s.hmsg;
        } else
        if (row >= 0 && row < 1000 && s.unlock_armed && !std::strcmp(s.model.items[static_cast<size_t>(row)].key, "SKYO_UNLOCK_PLANES")) { l1 = "Unlocks every aircraft. Once the game saves, they stay unlocked on this save."; l2 = "Press CROSS to confirm. Anything else cancels."; }
        else if (row >= 0 && row < 1000) { const Item &it = s.model.items[static_cast<size_t>(row)]; l1 = it.help; l2 = it.kind == kAction ? "Press CROSS." : when_text_for(it, s.ctx_at_open);
            if (it.kind == kClockSpeed || !std::strncmp(it.key, "CLOCK_", 6)) l2 = s.ctx_at_open != kCtxPause ? "Open this menu from the pause screen of a flight." : it.kind == kClockSpeed ? "Applies when you resume. LEFT / RIGHT changes it." : (live_on() && g_live_ok.load()) ? "Shown at once. Press CROSS." : "Shown when you resume. Press CROSS."; }
        else if (row >= 1000) { l1 = std::string("Settings: ") + s.model.pages[static_cast<size_t>(row - 1000)].name + "."; l2 = "Press CROSS."; }
        else if (row == -4) { if (s.quit_armed) { l1 = "Press CROSS again to quit. Progress since your last save is lost."; l2 = "TRIANGLE, UP or DOWN: cancel."; } else { l1 = "Ends the game now: the memory card file is written. Progress since your last save is lost."; l2 = "Press CROSS (you are asked once more)."; } }
        else if (row == -2) { l1 = "Save the settings and go back to the game."; l2 = "Press CROSS (or SELECT / TRIANGLE)."; }
        else { l1 = "Back to the list of pages."; l2 = ""; }
        float k = 1.0f;
        while (cv.width(kFontLight, l1.c_str(), k, 1.0f) > 1100 && k > 0.55f) k -= 0.05f;
        cv.text(kFontLight, l1.c_str(), 640 - cv.width(kFontLight, l1.c_str(), k, 1.0f) / 2, 882, k, k, 226, 232, 232, 1.0f, 1.0f);
        if (!l2.empty()) cv.text(kFontLight, l2.c_str(), 640 - cv.width(kFontLight, l2.c_str(), 0.8f, 1.0f) / 2, 912, 0.8f, 0.8f, 150, 200, 190, 1.0f, 1.0f);
    }
    {
        const char *g = s.gv > 0 ? "UP / DOWN: choose    CROSS: select    TRIANGLE: back    SELECT: save and close" : "UP / DOWN: choose    LEFT / RIGHT: change    CROSS: enter    TRIANGLE: back    SELECT: save and close";
        cv.text(kFontLight, g, 640 - cv.width(kFontLight, g, 0.62f, 0.6f) / 2, 952, 0.62f, 0.62f, 128, 132, 136, 1.0f, 0.6f);
    }
    (void)preview;
    return true;
}

}  // namespace opt
}  // namespace skyo
#endif

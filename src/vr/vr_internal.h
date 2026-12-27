// Sky Odyssey VR: state shared between the runtime-facing bridge (vr_bridge.cpp) and the renderer thread (vr_render.cpp).
#ifndef SKYO_VR_INTERNAL_H
#define SKYO_VR_INTERNAL_H

#include "vr_flat.h"
#include "vr_mesh.h"
#include "vr_steer.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace skyovr {

using Clock = std::chrono::steady_clock;
inline double ms_between(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

struct PendingTexture {
    std::uint64_t hash = 0;
    std::uint32_t w = 0, h = 0;
    std::vector<std::uint32_t> px;
};

enum State : int { kOff = 0, kStarting = 1, kRunning = 2, kFailed = 3 };

struct Shared {
    std::atomic<int> state{kOff};
    std::atomic<bool> stop{false};

    std::mutex m;                                  // guards textures, latest
    std::vector<PendingTexture> textures;          // received, not yet uploaded by the renderer
    std::shared_ptr<const Mesh> latest;            // newest built mesh
    Clock::time_point latest_time{};               // when it was published

    // counters written by the runtime thread / builder, read (and printed) by the renderer
    std::atomic<std::uint64_t> fields_submitted{0}, fields_dropped_unbuilt{0}, newest_field{0};
    std::atomic<std::uint64_t> textures_received{0}, texture_bytes_received{0};
    std::atomic<std::uint64_t> feedback_dropped{0}, records_received{0};
    std::atomic<std::uint64_t> meshes_built{0};
    std::atomic<std::uint64_t> build_ns_sum{0}, submit_ns_sum{0}, submit_ns_max{0};
    std::atomic<std::uint64_t> flat_sat_sum{0}, flat_other_sum{0}, near_kept_sum{0};   // per-second log: built meshes' "flat" skips by cause
    std::atomic<std::uint64_t> game_steps{0};     // B175 (SKYO_VR_PERF_SPLIT): submitted fields in whose interval the flight loop built the camera (one per new game picture)

    // ---- slice step 2: head steering (vr_bridge.cpp skyo_vr_vblank on the EE thread; the renderer thread publishes `head`)
    std::mutex steer_m;                            // guards head and the stats below
    HeadSample head;                               // newest head orientation sample (published by the XR loop or the offscreen fake head)
    std::atomic<int> recentre_req{0};              // B66: 1 = recentre the view (HOTAS button mapped to 'recentre', skyo_vr_request_recentre); the renderer takes it like F9
    std::atomic<int> steer_ready{0};               // 1 once the renderer has a reference (recentre) for the steering angles
    std::atomic<float> game_fov_h{0}, game_fov_v{0};   // total angles (degrees) the game clip should cover; 0 = not known yet
    std::atomic<float> lead_ms{0};                 // the lead the steering was asked for (ms between writing the words and showing the field)
    struct SteerStats {
        std::uint32_t fields = 0, on = 0, stale = 0, not_fp = 0;
        float last_a = 0, last_b = 0, last_w = 0, last_h = 0, last_age_ms = 0, half_h_deg = 0, half_v_deg = 0, cap_h_deg = 0, cap_v_deg = 0;
        float max_abs_a = 0, max_abs_b = 0;
        double sum_abs_a = 0, sum_abs_b = 0;
        std::uint32_t mode = 0;
        bool capped_h = false, capped_v = false;
    } steer_st;
};

extern Shared g;

// SKYO_FLAT (docs\FLAT_MODE.md): what the runtime's window thread, the GS thread and our render thread share. Unused in the VR build.
struct FlatShared {
    std::atomic<void *> hwnd{nullptr}, hinst{nullptr};   // the SDL window's Win32 handle
    std::atomic<int> win_w{0}, win_h{0};
    flat::Mailbox pic;                                    // PNR's finished picture (window thread -> render thread)
    flat::SkipHist hist;                                  // per GS field: was the world skipped
    std::atomic<bool> skip_want{false};                   // the render thread's wish: the GS emulation may skip the world now
    std::atomic<std::uint64_t> asked_field{0};            // the newest field the GS thread asked about
    std::atomic<std::uint64_t> skip_fields{0}, draw_fields{0};
};
extern FlatShared g_flat;
// SKYO_VR_SMOOTH_TEST=<field>[,<field>...] (offscreen proof, docs\\SMOOTH_MOTION.md): the builder keeps the meshes of those fields and of field + 1, and the runtime thread waits for it so that no field is skipped
extern std::mutex g_test_m;
extern std::map<std::uint64_t, std::shared_ptr<const Mesh>> g_test_meshes;
extern std::vector<std::uint64_t> g_test_fields;
float skyo_far_m();                  // SKYO_FAR game metres (0 = stock 2000 m); docs\FAR_BUILD.md
float own_limit_m();                 // B75: the draw limit of our own passes (own land, far land, sea, far objects) in game metres; 0 = none (DRAW DISTANCE = MAX, SKYO_OPT_VIEW_OWN=0)
float world_scale();                 // metres per game unit (SKYO_VR_SCALE, default 1)
float night_glow_k();                // B254: strength 0..1 of the window glow by the game clock
// B76 (SKYO_FOG_MODEL, docs\FOG.md "B76"): the one fog function. clear share = clamp(a + b / d) with d = straight-line distance from the world-fixed eye in game metres; limit = where it reaches 0 (nothing is drawn beyond);
// inv_scale = 1 / world scale (the world mesh is in metres = game units x scale). active = false: the model is off or FOG = OFF (the B75 / old paths apply, the shaders see a = 1, b = 0, limit = 0). Cheap: called for every draw's push constants.
struct FogModel { bool active = false; float a = 1.0f, b = 0.0f, limit = 0.0f, inv_scale = 1.0f; };
FogModel fog_model();
bool steer_enabled();                // SKYO_VR_STEER (default on when SKYO_VR is on; 0 = step-1 behaviour)
float lead_total_ms();               // SKYO_VR_LEAD_FIELDS (default 2.5) x 16.667 ms: write -> display lead the steering is predicted for
void renderer_main();                // the renderer thread: returns when stopped or failed (sets g.state)

}  // namespace skyovr
#endif

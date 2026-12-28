// Sky Odyssey VR: the renderer thread. OpenXR (XR_KHR_vulkan_enable2) + Vulkan; draws the latest rebuilt mesh from the head-tracked eye poses at the
// headset's rate. With SKYO_VR_OFFSCREEN=1 (or when no headset answers and SKYO_VR_DUMP is set) the same renderer draws two fixed eyes into
// offscreen images and writes side-by-side PPM files, so the pictures can be checked without a headset.
// The OpenXR/Vulkan initialisation order follows F:\VibRibbonVR\Vib-Ribbon-VR\apps\common\xr_display.cpp (MIT, (c) 2026 Vib-Ribbon VR
// contributors) and our spike spikes\xr_coexist\main.cpp. Docs: docs\SLICE_STEP1.md, docs\SLICE_STEP2.md (head steering).
#ifdef _WIN32
#include <windows.h>
#include <unknwn.h>
#define VK_USE_PLATFORM_WIN32_KHR   // SKYO_FLAT: the window surface
#else
#include "vr_os.h"
#endif
#include <vulkan/vulkan.h>
#ifdef _WIN32
#define XR_USE_PLATFORM_WIN32
#endif
#define XR_USE_GRAPHICS_API_VULKAN
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include "vr_bridge.h"
#include "vr_dynperiod.h"
#include "vr_probe.h"    // B150 SKYO_INPUT_PROBE
#include "vr_report.h"   // B146: the picture of an in-game report
#include "ps2/skyo_diag.hpp"   // B134: SKYO_PIPE_LOG (a line per Vulkan shader module / pipeline we build)
#include "ps2/blocklog.hpp"   // SKYO_BLOCK_LOG / SKYO_ASYNC_LOG: the runtime's block timer and log writer (docs/HITCH.md)
#include "vr_cockpit.h"
#include "vr_dash.h"
#include "vr_dash_default_planes.h"
#include "vr_internal.h"
#include "vr_nightblend.h"   // B256: the drawn moon keeps the game's own direction
#include "vr_briefing.h"
#include "vr_brief_smooth.h"   // B193 (docs\BRIEFING_VR.md)
#include "vr_landing.h"   // SKYO_LANDING_GUIDE: the trial's landing guide (docs\LANDING_GUIDE.md)
#include "vr_sea.h"
#include "vr_snap.h"   // B80 test only
#include "vr_sea_spv.h"
#include "vr_shaders_spv.h"
#include "vr_shadow_spv.h"
#include "vr_forest_spv.h"   // SKYO_VR_SUN_SHADOWS (docs\SHADOWS.md Gate B)
#include "vr_smooth.h"
#include "vr_evenclock.h"   // B279 SKYO_FLAT_EVEN_CLOCK
#include "vr_sun.h"
#include "vr_sky.h"   // B234 (docs\SKY.md): the sky by direction
#include "vr_cave.h"   // B273
#include "vr_plane.h"      // B241 (docs\PLANE.md)
#include "vr_plane_spv.h"
#include "vr_ufo.h"      // B63: the own UFO (docs\UFO_LOOK.md)
#include "vr_ufo_spv.h"
#include "vr_texpack.h"
#include "vr_ghost_state.h"   // B113 SKYO_GHOST: the ghost pose per field (docs\SPEEDRUN.md)
#include "vr_movie.h"   // B117 SKYO_MOVIE_WEAVE: the woven movie frame (docs\MOVIES.md)
#include "vr_hudcfg.h"   // B116 SKYO_HUD_MENU: the HUD parts the PC OPTIONS page HUD edits
#include "vr_wind.h"   // B218 SKYO_WIND: the WIND display
#include "vr_wind_disc.h"   // B221: its alphabet from the disc when the game has not loaded it
#include "vr_clutter_gen.h"   // B243 (docs\CLUTTER.md)
#include "vr_clutter_keep.h"
#include "vr_clutter_spv.h"
#include "vr_river.h"
#include "vr_trails.h"   // B247
#include "vr_river_spv.h"
#include <array>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include "vr_speedrun_state.h"   // B112 SKYO_SPEEDRUN_HUD: the timer state the engine publishes (docs\SPEEDRUN.md)

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <future>
#include <sstream>
#include <sys/stat.h>
#include <map>
#include <tuple>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

namespace skyovr {
namespace {

// ------------------------------------------------------------------------------------------------ math (column-major, like GLSL)
struct Mat4 { float m[16]; };
Mat4 identity() { Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
Mat4 mul(const Mat4 &a, const Mat4 &b) {   // a * b
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int rr = 0; rr < 4; ++rr) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[k * 4 + rr] * b.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
    return r;
}
Mat4 translation(float x, float y, float z) { Mat4 r = identity(); r.m[12] = x, r.m[13] = y, r.m[14] = z; return r; }
Mat4 rot_y(float yaw) {
    Mat4 r = identity();
    const float c = std::cos(yaw), s = std::sin(yaw);
    r.m[0] = c, r.m[2] = -s, r.m[8] = s, r.m[10] = c;
    return r;
}
Mat4 rot_x(float a) {
    Mat4 r = identity();
    const float c = std::cos(a), s = std::sin(a);
    r.m[5] = c, r.m[6] = s, r.m[9] = -s, r.m[10] = c;
    return r;
}
Mat4 rot_z(float a) {   // B10: right-handed about +z (+a turns +y towards -x)
    Mat4 r = identity();
    const float c = std::cos(a), s = std::sin(a);
    r.m[0] = c, r.m[1] = s, r.m[4] = -s, r.m[5] = c;
    return r;
}
Mat4 scale_xyz(float x, float y, float z) { Mat4 r = identity(); r.m[0] = x, r.m[5] = y, r.m[10] = z; return r; }
Mat4 from_pose(const XrQuaternionf &q, const XrVector3f &p) {   // world_from_eye
    Mat4 r = identity();
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    r.m[0] = 1 - 2 * (y * y + z * z), r.m[1] = 2 * (x * y + z * w), r.m[2] = 2 * (x * z - y * w);
    r.m[4] = 2 * (x * y - z * w), r.m[5] = 1 - 2 * (x * x + z * z), r.m[6] = 2 * (y * z + x * w);
    r.m[8] = 2 * (x * z + y * w), r.m[9] = 2 * (y * z - x * w), r.m[10] = 1 - 2 * (x * x + y * y);
    r.m[12] = p.x, r.m[13] = p.y, r.m[14] = p.z;
    return r;
}
Mat4 inverse_rigid(const Mat4 &a) {
    Mat4 r = identity();
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[j * 4 + i] = a.m[i * 4 + j];   // transpose of the rotation
    for (int i = 0; i < 3; ++i) r.m[12 + i] = -(r.m[0 + i] * a.m[12] + r.m[4 + i] * a.m[13] + r.m[8 + i] * a.m[14]);
    return r;
}
Mat4 rotation_only(const Mat4 &a) { Mat4 r = a; r.m[12] = r.m[13] = r.m[14] = 0; return r; }
// reversed-Z (near -> 1, far -> 0), Vulkan clip space (y down), OpenXR fov angles
Mat4 projection(const XrFovf &fov, float n, float f) {
    const float tl = std::tan(fov.angleLeft), tr = std::tan(fov.angleRight), tu = std::tan(fov.angleUp), td = std::tan(fov.angleDown);
    const float w = tr - tl, h = td - tu;
    Mat4 r{};
    r.m[0] = 2 / w, r.m[5] = 2 / h, r.m[8] = (tr + tl) / w, r.m[9] = (tu + td) / h;
    r.m[10] = n / (f - n), r.m[11] = -1, r.m[14] = n * f / (f - n);
    return r;
}

struct PushConstants {
    float vp[16];
    std::uint32_t p[4];
    float q[4];
    float fm[4];   // B76 (SKYO_FOG_MODEL): the one fog function for the game's own meshes (world.frag / world_sh.frag): clear share = clamp(fm.x + fm.y / d), d = |position| * fm.w game metres, discard at d >= fm.z; fm.y = 0: no fog
    PushConstants() : vp{}, p{}, q{}, fm{1.0f, 0.0f, 0.0f, 1.0f} { const skyovr::FogModel m = skyovr::fog_model(); if (m.active) fm[0] = m.a, fm[1] = m.b, fm[2] = m.limit; fm[3] = m.inv_scale; }
};
static_assert(sizeof(PushConstants) == 112, "push constants");

[[noreturn]] void fail(const std::string &what) { throw std::runtime_error(what); }
// TEST (B242): SKYO_VR_TEST_ALLOC_FAIL=clouds,shadow_start,shadow_maps,blades,forest_video,forest_stage,forest_read = that feature's allocation or read fails
bool test_alloc_fail(const char *feature) {
    const char *v = std::getenv("SKYO_VR_TEST_ALLOC_FAIL");
    if (!v || !std::strstr(v, feature)) return false;
    std::fprintf(stderr, "[skyo-test] SKYO_VR_TEST_ALLOC_FAIL: %s fails\n", feature);
    return true;
}

void vk_check(VkResult r, const char *what) {
    if (r != VK_SUCCESS) fail(std::string(what) + " failed: VkResult " + std::to_string(int(r)));
}

const char *env(const char *name) { const char *v = std::getenv(name); return v && *v ? v : nullptr; }
double env_num(const char *name, double def) { const char *v = env(name); return v ? std::atof(v) : def; }

struct Percentiles {
    std::vector<double> v;
    void add(double x) { v.push_back(x); }
    void clear() { v.clear(); }
    double mean() const { double s = 0; for (double x : v) s += x; return v.empty() ? 0 : s / v.size(); }
    double pct(double p) const {
        if (v.empty()) return 0;
        std::vector<double> s = v;
        std::sort(s.begin(), s.end());
        return s[std::min(s.size() - 1, static_cast<std::size_t>(s.size() * p))];
    }
    double max() const { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()); }
};

struct GpuTex {
    VkImage image = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
    std::uint32_t w = 0, h = 0, levels = 1;
    // texture pack (vr_texpack.h): pent = the pack slot that replaces this texture (kNone = none), pset = its descriptor set while it is resident, pus / pvs = UV scale of a cropped replacement
    std::uint32_t pent = 0xFFFFFFFFu, pdraws = 0;
    VkDescriptorSet pset = VK_NULL_HANDLE;
    float pus = 1.0f, pvs = 1.0f;
    std::uint64_t key = 0;
    // B127 (SKYO_VR_TEX_EVICT): where the image lives in the sub-allocated blocks, and the use stamp of the least-recently-used eviction (game textures only)
    std::uint32_t blk = 0xFFFFFFFFu;
    std::uint64_t boff = 0, bsize = 0, last_used = 0;
    bool evictable = false;
};

struct Eye {
    XrSwapchain sc = XR_NULL_HANDLE;
    std::uint32_t w = 0, h = 0;
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkFramebuffer> fbs;
    VkImage cimg = VK_NULL_HANDLE;   // PF2 copy path: our own UNORM image the eye is drawn into, copied into the swapchain image afterwards
    VkDeviceMemory cmem = VK_NULL_HANDLE;
    VkImageView cview = VK_NULL_HANDLE;
};

class Renderer {
#include "vr_flight.inc"   // B280 SKYO_FLAT_FRAMES: two frames in flight (flat); first, so that every Vulkan call below goes through it
public:
    bool run() {
        const bool force_off = env("SKYO_VR_OFFSCREEN") != nullptr;
        dump_dir_ = env("SKYO_VR_DUMP") ? env("SKYO_VR_DUMP") : "";
        fset_ = flat::Settings::get();
        flat_ = fset_.on;   // SKYO_FLAT=1: no OpenXR at all; our swapchain in the host's window (vr_flat_render.inc)
        bool have_xr = false;
        if (flat_) {
            offscreen_ = true, eye_n_ = 1;
            // the one settings object feeds the older variables the shared code reads (create_common): MSAA and anisotropy
            { char b[16]; std::snprintf(b, sizeof b, "%d", fset_.msaa); _putenv_s("SKYO_VR_MSAA", b); std::snprintf(b, sizeof b, "%.0f", fset_.aniso); _putenv_s("SKYO_VR_ANISO", b); }
            std::fprintf(stderr, "[skyo-flat] flat mode on (SKYO_FLAT=1): no OpenXR; window %dx%d at start\n", fset_.win_w, fset_.win_h);
            init_vk_flat();
        } else if (!force_off) have_xr = init_xr();
        if (!flat_ && !have_xr) {
            if (force_off || !dump_dir_.empty()) {
                std::fprintf(stderr, "[skyo-vr] offscreen mode (no headset): two fixed eyes drawn into images%s\n", dump_dir_.empty() ? "" : ", PPM files into SKYO_VR_DUMP");
                offscreen_ = true;
                init_vk_plain();
            } else {
                std::fprintf(stderr, "[skyo-vr] VR is off for this run (no headset session). The game keeps running flat.\n");
                return false;
            }
        }
        create_common();
        dyn_init();   // B178
        if (flat_) {
            format_ = rt_format_ = VK_FORMAT_R8G8B8A8_SRGB, srgb_ = true;
            gamma_path_ = gamma_blend_mode() == 0 ? 0 : 1;   // SKYO_VR_GAMMA_BLEND in flat: our own render target image, sRGB with the mutable-format flag, drawn through a UNORM view (blending in gamma space, as the original); the blit to the sRGB swapchain reads it as sRGB, so the bytes arrive unchanged. Mode 2 (copy) is the same here.
            if (gamma_path_) rt_format_ = VK_FORMAT_R8G8B8A8_UNORM, srgb_ = false;
            std::fprintf(stderr, "[skyo-vr] GAMMA_BLEND path: %s\n", gamma_path_ ? "FLAT (own sRGB image drawn through a UNORM view, blending in gamma space)" : "OLD (SKYO_VR_GAMMA_BLEND off: blending in linear light)");
            create_render_pass();
            if (!create_swapchain()) sc_ext_ = {static_cast<std::uint32_t>(std::max(64, g_flat.win_w.load())), static_cast<std::uint32_t>(std::max(64, g_flat.win_h.load()))};   // minimised at start: the loop makes the real one
            create_flat_targets(sc_ext_.width, sc_ext_.height);
        } else {
            if (offscreen_) create_offscreen_targets();
            else create_xr_targets();
            create_msaa_depth();
            create_framebuffers();
        }
        create_hud();
        create_brief();   // B193
        create_dash();
        create_cockpit();
        create_farland();
        create_farobj();
        create_sea();
        create_sea2();
        create_nightwin();   // B246: SKYO_VR_NIGHT_WINDOWS (vr_nightwin.inc)
        create_ufo();   // B63: SKYO_UFO_LOOK (default 0 here): the own UFO's rounded hull, balls and halo (vr_ufo.inc)
        create_shadow();   // SKYO_VR_SUN_SHADOWS=1 (default 0) with SKYO_VR_LAND_OWN=1: the sun depth maps and the shadow pipelines (vr_shadow.inc); nothing without them
        create_ground();   // B240: SKYO_VR_GROUND_VARY / _DETAIL, SKYO_VR_VALLEY_SHADE (vr_ground.inc); writes set 1 bindings 6..8 in any case
        create_forest();   // B232: SKYO_VR_FOREST (default on; needs forest.bin beside the far land file and SKYO_VR_LAND_OWN): tree crowns (vr_forest.inc)
        create_clutter();   // B243: SKYO_VR_CLUTTER (vr_clutter.inc)
        create_river();     // B243: SKYO_VR_RIVERS (vr_river.inc)
        if (far_ready_) pipeline_for(1u | 8u | 16u | 32u | (1u << 12)), pipeline_for(8u | 16u | 32u | (1u << 12));
        for (std::uint32_t blend = 0; blend <= 4; ++blend)
            for (std::uint32_t dt = 0; dt < 2; ++dt)
                for (std::uint32_t dw = 0; dw < 2; ++dw) pipeline_for(blend | dt << 3 | dw << 4 | 1u << 5);
        if (a2c_on_) {
            for (std::uint32_t dt = 0; dt < 2; ++dt)
                for (std::uint32_t dw = 0; dw < 2; ++dw) pipeline_for(dt << 3 | dw << 4 | 1u << 5 | 1u << 13);
            if (far_ready_) pipeline_for(8u | 16u | 32u | (1u << 12) | (1u << 13));
        }
        std::fprintf(stderr, "[skyo-vis] res %s -> %ux%u, msaa %u, aniso %.0f, lodbias %.2f, a2c %s, pipecache %s\n", (offscreen_ ? std::string("n/a (offscreen: SKYO_VR_OFF_W/H sets the size)") : [&] { char b[16]; std::snprintf(b, sizeof b, "%.2f", res_used_); return std::string(b); }()).c_str(), eyes_[0].w, eyes_[0].h, unsigned(samples_),
                     static_cast<double>(aniso_used_), static_cast<double>(lodbias_used_), a2c_on_ ? "on" : "off", pcache_ ? ("loaded " + std::to_string(pcache_loaded_) + " bytes (" + pcache_path_ + ")").c_str() : "off");
        g.state = kRunning;
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_RECENTRE_FOLLOW %s: the reference-space change event (XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) for LOCAL %s (only a headset session gets such events; offscreen and flat runs never do); a HOTAS recentre request (button mapped to recentre) is taken by the headset loop only\n", recentre_follow() ? "on" : "off", recentre_follow() ? "makes our view recentre as F9 does" : "is ignored");
        std::fprintf(stderr, "[skyo-vr] renderer ready: %s, eye image %ux%u, format %d (%s), MSAA %ux, Vulkan device %s\n", offscreen_ ? "offscreen" : "headset", eyes_[0].w, eyes_[0].h,
                     int(format_), srgb_ ? "sRGB, shader converts to linear" : "not sRGB, colours written as they are", unsigned(samples_), gpu_name_.c_str());
        skyo::rpt::box().alive.store(true);   // B146: reports can ask for the picture now
        if (flat_) loop_flat();
        else if (offscreen_) { loop_offscreen(); if (flat_val_layer_) std::fprintf(stderr, "[skyo-vr] offscreen shutdown: validation layer ON, validation messages %llu\n", static_cast<unsigned long long>(flat_dbg_errors_)); }
        else loop_xr();
        return true;
    }

    ~Renderer() { destroy(); }

private:
    // ------------------------------------------------------------------------------------------------ OpenXR
    XrInstance xi_ = XR_NULL_HANDLE;
    XrSystemId sys_ = XR_NULL_SYSTEM_ID;
    XrSession session_ = XR_NULL_HANDLE;
    XrSpace local_ = XR_NULL_HANDLE, view_space_ = XR_NULL_HANDLE;
    std::uint64_t last_flat_sat_ = 0, last_flat_other_ = 0, last_near_kept_ = 0;
    std::uint32_t noshow_frames_ = 0, unfocused_frames_ = 0, notrunning_ms_ = 0;
    static bool near_keep_on() { const char *v = std::getenv("SKYO_VR_NEAR_KEEP"); return !(v && v[0] == '0' && v[1] == 0); }
    bool offscreen_ = false, running_ = false, focused_ = false, have_refresh_ext_ = false, have_qpc_ext_ = false;
#ifdef _WIN32
    PFN_xrConvertWin32PerformanceCounterToTimeKHR qpc_to_xr_ = nullptr;
#endif
    std::string runtime_name_;
    std::array<Eye, 2> eyes_;

    template <class F> F xr_fn(const char *name) {
        PFN_xrVoidFunction f = nullptr;
        xrGetInstanceProcAddr(xi_, name, &f);
        return reinterpret_cast<F>(f);
    }
    std::string xr_str(XrResult r) {
        char b[XR_MAX_RESULT_STRING_SIZE] = {};
        if (xi_) xrResultToString(xi_, r, b);
        else std::snprintf(b, sizeof b, "%d", int(r));
        return b;
    }

    bool init_xr() {
#ifndef _WIN32
        std::fprintf(stderr, "[skyo-vr] OpenXR: this Linux build has no VR (no OpenXR runtime is used). For our renderer in a window run it with SKYO_FLAT=1.\n");
        return false;
#endif
        const char *rt = std::getenv("XR_RUNTIME_JSON");
        std::fprintf(stderr, "[skyo-vr] OpenXR: XR_RUNTIME_JSON=%s\n", rt ? rt : "(unset: the active runtime of the system is used)");
        std::uint32_t n = 0;
        XrResult r = xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr);
        if (XR_FAILED(r)) {
            std::fprintf(stderr, "[skyo-vr] OpenXR: no runtime / loader failed (xrEnumerateInstanceExtensionProperties %d): VR off\n", int(r));
            return false;
        }
        std::vector<XrExtensionProperties> ext(n, {XR_TYPE_EXTENSION_PROPERTIES});
        xrEnumerateInstanceExtensionProperties(nullptr, n, &n, ext.data());
        bool vk2 = false;
        for (const auto &e : ext) {
            vk2 |= !std::strcmp(e.extensionName, XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME);
            have_refresh_ext_ |= !std::strcmp(e.extensionName, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
#ifdef _WIN32
            have_qpc_ext_ |= !std::strcmp(e.extensionName, XR_KHR_WIN32_CONVERT_PERFORMANCE_COUNTER_TIME_EXTENSION_NAME);
#endif
        }
        std::fprintf(stderr, "[skyo-vr] OpenXR: %u extensions offered; XR_KHR_vulkan_enable2=%d XR_FB_display_refresh_rate=%d\n", n, vk2, have_refresh_ext_);
        if (!vk2) {
            std::fprintf(stderr, "[skyo-vr] OpenXR: the runtime does not offer XR_KHR_vulkan_enable2: VR off\n");
            return false;
        }
        std::vector<const char *> want = {XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};
        if (have_refresh_ext_) want.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
#ifdef _WIN32
        if (have_qpc_ext_) want.push_back(XR_KHR_WIN32_CONVERT_PERFORMANCE_COUNTER_TIME_EXTENSION_NAME);
#endif
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName, "Sky Odyssey VR");
        std::strcpy(ci.applicationInfo.engineName, "skyo_vr");
        ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
        ci.enabledExtensionCount = static_cast<std::uint32_t>(want.size());
        ci.enabledExtensionNames = want.data();
        r = xrCreateInstance(&ci, &xi_);
        if (XR_FAILED(r)) {
            std::fprintf(stderr, "[skyo-vr] OpenXR: xrCreateInstance failed (%d): VR off\n", int(r));
            xi_ = XR_NULL_HANDLE;
            return false;
        }
        XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES};
        xrGetInstanceProperties(xi_, &ip);
        runtime_name_ = ip.runtimeName;
        std::fprintf(stderr, "[skyo-vr] OpenXR runtime: %s %u.%u.%u\n", ip.runtimeName, XR_VERSION_MAJOR(ip.runtimeVersion), XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion));
        XrSystemGetInfo gi{XR_TYPE_SYSTEM_GET_INFO};
        gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        r = xrGetSystem(xi_, &gi, &sys_);
        // The headset may still be starting (SteamVR launching): ask again for SKYO_VR_WAIT_S seconds (default 20) before giving up.
        const double wait_s = env_num("SKYO_VR_WAIT_S", 20.0);
        const auto t_try = Clock::now();
        int tries = 1;
        while (r == XR_ERROR_FORM_FACTOR_UNAVAILABLE && ms_between(t_try, Clock::now()) < wait_s * 1000.0 && !g.stop.load()) {
            if (tries == 1) std::fprintf(stderr, "[skyo-vr] OpenXR: xrGetSystem(HMD) = XR_ERROR_FORM_FACTOR_UNAVAILABLE: no headset yet, asking again for up to %.0f s (SKYO_VR_WAIT_S)\n", wait_s);
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            r = xrGetSystem(xi_, &gi, &sys_);
            ++tries;
        }
        if (XR_FAILED(r)) {
            std::fprintf(stderr, "[skyo-vr] OpenXR: xrGetSystem(HMD) = %s (%d) after %d tries: no headset is available to this runtime (start SteamVR with the headset connected, then the game). VR off.\n",
                         xr_str(r).c_str(), int(r), tries);
            return false;
        }
        XrSystemProperties sp{XR_TYPE_SYSTEM_PROPERTIES};
        xrGetSystemProperties(xi_, sys_, &sp);
        std::fprintf(stderr, "[skyo-vr] OpenXR system: \"%s\" vendor %u, max swapchain %ux%u, layers %u, tracking orientation=%d position=%d\n", sp.systemName, sp.vendorId,
                     sp.graphicsProperties.maxSwapchainImageWidth, sp.graphicsProperties.maxSwapchainImageHeight, sp.graphicsProperties.maxLayerCount, int(sp.trackingProperties.orientationTracking),
                     int(sp.trackingProperties.positionTracking));
        // view configuration
        std::uint32_t nv = 0;
        xrEnumerateViewConfigurationViews(xi_, sys_, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &nv, nullptr);
        views_cfg_.assign(nv, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
        xrEnumerateViewConfigurationViews(xi_, sys_, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, nv, &nv, views_cfg_.data());
        if (nv != 2) {
            std::fprintf(stderr, "[skyo-vr] OpenXR: %u views (need 2): VR off\n", nv);
            return false;
        }
        for (std::uint32_t i = 0; i < nv; ++i)
            std::fprintf(stderr, "[skyo-vr] view config %u: recommended %ux%u (max %ux%u), samples recommended %u max %u\n", i, views_cfg_[i].recommendedImageRectWidth,
                         views_cfg_[i].recommendedImageRectHeight, views_cfg_[i].maxImageRectWidth, views_cfg_[i].maxImageRectHeight, views_cfg_[i].recommendedSwapchainSampleCount,
                         views_cfg_[i].maxSwapchainSampleCount);

        // Vulkan through OpenXR
        auto req_f = xr_fn<PFN_xrGetVulkanGraphicsRequirements2KHR>("xrGetVulkanGraphicsRequirements2KHR");
        auto ci_f = xr_fn<PFN_xrCreateVulkanInstanceKHR>("xrCreateVulkanInstanceKHR");
        auto gd_f = xr_fn<PFN_xrGetVulkanGraphicsDevice2KHR>("xrGetVulkanGraphicsDevice2KHR");
        auto cd_f = xr_fn<PFN_xrCreateVulkanDeviceKHR>("xrCreateVulkanDeviceKHR");
        XrGraphicsRequirementsVulkan2KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR};
        r = req_f(xi_, sys_, &req);
        std::fprintf(stderr, "[skyo-vr] Vulkan requirements: %d, API %u.%u .. %u.%u\n", int(r), XR_VERSION_MAJOR(req.minApiVersionSupported), XR_VERSION_MINOR(req.minApiVersionSupported),
                     XR_VERSION_MAJOR(req.maxApiVersionSupported), XR_VERSION_MINOR(req.maxApiVersionSupported));
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_1;
        app.pApplicationName = "Sky Odyssey VR";
        VkInstanceCreateInfo vi{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        vi.pApplicationInfo = &app;
        XrVulkanInstanceCreateInfoKHR xci{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};
        xci.systemId = sys_, xci.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr, xci.vulkanCreateInfo = &vi;
        VkResult vr = VK_SUCCESS;
        r = ci_f(xi_, &xci, &inst_, &vr);
        if (XR_FAILED(r) || vr != VK_SUCCESS) fail("xrCreateVulkanInstanceKHR " + std::to_string(int(r)) + " / vk " + std::to_string(int(vr)));
        XrVulkanGraphicsDeviceGetInfoKHR gdi{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR};
        gdi.systemId = sys_, gdi.vulkanInstance = inst_;
        r = gd_f(xi_, &gdi, &gpu_);
        if (XR_FAILED(r)) fail("xrGetVulkanGraphicsDevice2KHR " + std::to_string(int(r)));
        family_ = graphics_family(gpu_);
        VkPhysicalDeviceFeatures supported{};
        vkGetPhysicalDeviceFeatures(gpu_, &supported);
        VkPhysicalDeviceFeatures enabled{};
        enabled.samplerAnisotropy = supported.samplerAnisotropy;
        enabled.textureCompressionBC = supported.textureCompressionBC, bc_ok_ = supported.textureCompressionBC != 0;   // texture packs (BC7)
        aniso_ = supported.samplerAnisotropy != 0;
        const float pri = 1.0f;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex = family_, qi.queueCount = 1, qi.pQueuePriorities = &pri;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.queueCreateInfoCount = 1, di.pQueueCreateInfos = &qi, di.pEnabledFeatures = &enabled;
        XrVulkanDeviceCreateInfoKHR xd{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};
        xd.systemId = sys_, xd.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr, xd.vulkanPhysicalDevice = gpu_, xd.vulkanCreateInfo = &di;
        r = cd_f(xi_, &xd, &dev_, &vr);
        if (XR_FAILED(r) || vr != VK_SUCCESS) fail("xrCreateVulkanDeviceKHR " + std::to_string(int(r)) + " / vk " + std::to_string(int(vr)));
        vkGetDeviceQueue(dev_, family_, 0, &queue_);
        XrGraphicsBindingVulkan2KHR b{XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR};
        b.instance = inst_, b.physicalDevice = gpu_, b.device = dev_, b.queueFamilyIndex = family_, b.queueIndex = 0;
        XrSessionCreateInfo si{XR_TYPE_SESSION_CREATE_INFO};
        si.next = &b, si.systemId = sys_;
        r = xrCreateSession(xi_, &si, &session_);
        if (XR_FAILED(r)) fail("xrCreateSession " + std::to_string(int(r)));
        XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        rs.poseInReferenceSpace.orientation.w = 1;
        rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
        if (XR_FAILED(xrCreateReferenceSpace(session_, &rs, &local_))) fail("xrCreateReferenceSpace(LOCAL)");
        rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
        if (XR_FAILED(xrCreateReferenceSpace(session_, &rs, &view_space_))) fail("xrCreateReferenceSpace(VIEW)");
        log_refresh_rates();
#ifdef _WIN32
        if (have_qpc_ext_) qpc_to_xr_ = xr_fn<PFN_xrConvertWin32PerformanceCounterToTimeKHR>("xrConvertWin32PerformanceCounterToTimeKHR");
        std::fprintf(stderr, "[skyo-vr] XR_KHR_win32_convert_performance_counter_time: %s (used to measure how far ahead the runtime's predicted display time is)\n", qpc_to_xr_ ? "available" : "not offered; the prediction horizon is assumed to be one display period");
#endif
        return true;
    }

    void log_refresh_rates() {
        if (!have_refresh_ext_) {
            std::fprintf(stderr, "[skyo-vr] refresh rates: XR_FB_display_refresh_rate not offered; the rate is the runtime's (the frame period is logged below)\n");
            return;
        }
        auto en = xr_fn<PFN_xrEnumerateDisplayRefreshRatesFB>("xrEnumerateDisplayRefreshRatesFB");
        auto cur = xr_fn<PFN_xrGetDisplayRefreshRateFB>("xrGetDisplayRefreshRateFB");
        std::uint32_t n = 0;
        std::string list;
        if (en && XR_SUCCEEDED(en(session_, 0, &n, nullptr)) && n) {
            std::vector<float> rates(n);
            en(session_, n, &n, rates.data());
            for (float x : rates) list += (list.empty() ? "" : ", ") + std::to_string(int(std::lround(x)));
        }
        float now = 0;
        if (cur) cur(session_, &now);
        dyn_refresh_fn_ = cur;   // B195: dyn_note_period asks it again for a suspect period
        std::fprintf(stderr, "[skyo-vr] refresh rates offered (XR_FB_display_refresh_rate): [%s] Hz, current %.1f Hz. Not requested: the game runs at 60.\n", list.c_str(), now);
    }

    std::vector<XrViewConfigurationView> views_cfg_;

    void create_xr_targets() {
        std::uint32_t n = 0;
        xrEnumerateSwapchainFormats(session_, 0, &n, nullptr);
        std::vector<std::int64_t> formats(n);
        xrEnumerateSwapchainFormats(session_, n, &n, formats.data());
        std::string list;
        for (auto f : formats) list += (list.empty() ? "" : " ") + std::to_string(f);
        std::fprintf(stderr, "[skyo-vr] swapchain formats offered (VkFormat): %s\n", list.c_str());
        format_ = VK_FORMAT_UNDEFINED;
        for (VkFormat want : {VK_FORMAT_R8G8B8A8_SRGB, VK_FORMAT_B8G8R8A8_SRGB})
            if (std::find(formats.begin(), formats.end(), std::int64_t(want)) != formats.end()) { format_ = want; break; }
        srgb_ = format_ != VK_FORMAT_UNDEFINED;
        quad_srgb_ = srgb_, rt_format_ = format_;
        if (!srgb_) {
            if (formats.empty()) fail("the runtime offers no swapchain formats");
            format_ = VkFormat(formats[0]), rt_format_ = format_;
        }
        const double res = env_num("SKYO_VR_RES", 1.4);   // B9: 1.4 default (was 1.0); SKYO_VR_RES=1.0 restores the runtime's recommended size
        res_used_ = res;
        for (int e = 0; e < 2; ++e) {
            Eye &eye = eyes_[e];
            eye.w = (static_cast<std::uint32_t>(views_cfg_[e].recommendedImageRectWidth * res) + 1) & ~1u;
            eye.h = (static_cast<std::uint32_t>(views_cfg_[e].recommendedImageRectHeight * res) + 1) & ~1u;
            if (views_cfg_[e].maxImageRectWidth && eye.w > views_cfg_[e].maxImageRectWidth) eye.w = views_cfg_[e].maxImageRectWidth & ~1u;
            if (views_cfg_[e].maxImageRectHeight && eye.h > views_cfg_[e].maxImageRectHeight) eye.h = views_cfg_[e].maxImageRectHeight & ~1u;
        }
        // PF2 (SKYO_VR_GAMMA_BLEND): both eye swapchains with the given usage; false (and nothing left behind) when the runtime refuses
        auto make_scs_plain = [&](XrSwapchainUsageFlags usage, XrResult &why) -> bool {
            for (int e = 0; e < 2; ++e) {
                Eye &eye = eyes_[e];
                XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
                sc.usageFlags = usage;
                sc.format = format_;
                sc.sampleCount = 1;
                sc.width = eye.w, sc.height = eye.h, sc.faceCount = 1, sc.arraySize = 1, sc.mipCount = 1;
                why = xrCreateSwapchain(session_, &sc, &eye.sc);
                if (XR_FAILED(why)) {
                    eye.sc = XR_NULL_HANDLE;
                    if (e == 1 && eyes_[0].sc) xrDestroySwapchain(eyes_[0].sc), eyes_[0].sc = XR_NULL_HANDLE, eyes_[0].images.clear();
                    return false;
                }
                std::uint32_t cnt = 0;
                xrEnumerateSwapchainImages(eye.sc, 0, &cnt, nullptr);
                std::vector<XrSwapchainImageVulkan2KHR> imgs(cnt, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});
                xrEnumerateSwapchainImages(eye.sc, cnt, &cnt, reinterpret_cast<XrSwapchainImageBaseHeader *>(imgs.data()));
                for (const auto &im : imgs) eye.images.push_back(im.image);
            }
            return true;
        };
        // B146: the eye images are asked for with TRANSFER_SRC too, so an in-game report can copy the left eye; a runtime that refuses gets exactly the earlier request (SKYO_REPORT_PIC_XR=0 = never asked)
        const bool want_src = skyo::rpt::pic_on() && skyo::rpt::pic_xr_on();
        bool src_refused_logged = false;
        rpt_eye_src_ = false;
        auto make_scs = [&](XrSwapchainUsageFlags usage, XrResult &why) -> bool {
            if (want_src) {
                if (make_scs_plain(usage | XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT, why)) { rpt_eye_src_ = true; return true; }
                if (!src_refused_logged) std::fprintf(stderr, "[skyo-report] eye swapchains with XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT: REFUSED (XrResult %d, usage 0x%llx): created as before\n", int(why), static_cast<unsigned long long>(usage));
                src_refused_logged = true;
            }
            rpt_eye_src_ = false;
            return make_scs_plain(usage, why);
        };
        gamma_path_ = 0;
        const int gm = gamma_blend_mode();
        bool have_sc = false;
        XrResult why = XR_SUCCESS;
        if (gm && !srgb_) std::fprintf(stderr, "[skyo-vr] GAMMA_BLEND %d requested but the swapchain format is not sRGB: path OFF (colours are written as they are)\n", gm);
        if (gm && srgb_) {
            const VkFormat unorm = format_ == VK_FORMAT_B8G8R8A8_SRGB ? VK_FORMAT_B8G8R8A8_UNORM : VK_FORMAT_R8G8B8A8_UNORM;
            if (gm == 1) {
                have_sc = make_scs(XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_MUTABLE_FORMAT_BIT, why);
                std::fprintf(stderr, "[skyo-vr] GAMMA_BLEND: eye swapchains with XR_SWAPCHAIN_USAGE_MUTABLE_FORMAT_BIT: %s (XrResult %d)\n", have_sc ? "ACCEPTED" : "REFUSED", int(why));
                if (have_sc) {   // prove that a UNORM view of the runtime's sRGB image can be made
                    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                    vi.image = eyes_[0].images[0], vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = unorm, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                    VkImageView tv = VK_NULL_HANDLE;
                    const VkResult vr = vkCreateImageView(dev_, &vi, nullptr, &tv);
                    std::fprintf(stderr, "[skyo-vr] GAMMA_BLEND: test UNORM view of the sRGB swapchain image: VkResult %d (%s)\n", int(vr), vr == VK_SUCCESS ? "ok" : "FAILED");
                    if (vr == VK_SUCCESS) vkDestroyImageView(dev_, tv, nullptr), gamma_path_ = 1;
                    else {
                        for (Eye &eye : eyes_) xrDestroySwapchain(eye.sc), eye.sc = XR_NULL_HANDLE, eye.images.clear();
                        have_sc = false;
                    }
                }
            }
            if (!have_sc) {
                have_sc = make_scs(XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT, why);
                std::fprintf(stderr, "[skyo-vr] GAMMA_BLEND: fallback, eye swapchains with XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT (we draw into our own UNORM image and copy it): %s (XrResult %d)\n", have_sc ? "ACCEPTED" : "REFUSED", int(why));
                if (have_sc) gamma_path_ = 2;
            }
            if (gamma_path_) rt_format_ = unorm, srgb_ = false;
        }
        if (!have_sc && !make_scs(XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT, why)) fail("xrCreateSwapchain");
        std::fprintf(stderr, "[skyo-vr] GAMMA_BLEND path: %s\n", gamma_path_name());
        if (rpt_eye_src_) std::fprintf(stderr, "[skyo-report] eye swapchains with XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT: ACCEPTED (a report holds the left eye)\n");
        else if (!want_src) std::fprintf(stderr, "[skyo-report] eye swapchains: TRANSFER_SRC not asked for (%s=0): a report holds the PS2-side picture\n", skyo::rpt::pic_on() ? "SKYO_REPORT_PIC_XR" : "SKYO_REPORT_PIC");
        create_render_pass();
        std::fprintf(stderr, "[skyo-vr] swapchains: 2 x %ux%u (SKYO_VR_RES %.2f of the recommended size), %zu images each\n", eyes_[0].w, eyes_[0].h, res, eyes_[0].images.size());
    }

    // ------------------------------------------------------------------------------------------------ Vulkan
    VkInstance inst_ = VK_NULL_HANDLE;
    VkPhysicalDevice gpu_ = VK_NULL_HANDLE;
    VkDevice dev_ = VK_NULL_HANDLE;
    std::uint32_t family_ = 0;
    VkQueue queue_ = VK_NULL_HANDLE;
    std::string gpu_name_;
    bool aniso_ = false, srgb_ = true;   // srgb_: the eye pass converts to linear
    bool quad_srgb_ = true;               // PF2: the HUD quad layer keeps its sRGB views
    VkFormat rt_format_ = VK_FORMAT_R8G8B8A8_SRGB;   // PF2: the eye pass's attachment format (the UNORM twin of format_ when gamma_path_ != 0)
    int gamma_path_ = 0;                  // PF2: 0 = old (blend in linear light), 1 = UNORM views on the sRGB swapchain, 2 = own UNORM image copied into it
    static int gamma_blend_mode() { const char *v = std::getenv("SKYO_VR_GAMMA_BLEND"); return v && v[0] == '1' ? 1 : v && v[0] == '2' ? 2 : 0; }   // 1 = views (copy as the fallback), 2 = force the copy path (tests)
    const char *gamma_path_name() const { return gamma_path_ == 1 ? "VIEWS (UNORM views on the sRGB swapchain, blending in gamma space)" : gamma_path_ == 2 ? "COPY (own UNORM image copied into the swapchain, blending in gamma space)" : gamma_blend_mode() ? "OLD (fallback or not sRGB: blending in linear light)" : "OLD (SKYO_VR_GAMMA_BLEND off: blending in linear light)"; }
    double res_used_ = 1.0;                       // B9 (docs\SMOOTHNESS_VISUALS.md): SKYO_VR_RES as used (headset only)
    float aniso_used_ = 0.0f, lodbias_used_ = 0.0f;
    bool a2c_on_ = false;
    VkPipelineCache pcache_ = VK_NULL_HANDLE;
    std::string pcache_path_;
    std::size_t pcache_loaded_ = 0;
    VkFormat format_ = VK_FORMAT_R8G8B8A8_SRGB;
    VkSampleCountFlagBits samples_ = VK_SAMPLE_COUNT_1_BIT;

    VkCommandPool pool_ = VK_NULL_HANDLE;
    VkCommandBuffer cmd_ = VK_NULL_HANDLE;
    VkFence fence_ = VK_NULL_HANDLE;
    VkRenderPass rp_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_tex_ = VK_NULL_HANDLE, set_smp_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkShaderModule vs_ = VK_NULL_HANDLE, fs_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorPool> tex_pools_;
    VkDescriptorPool smp_pool_ = VK_NULL_HANDLE;
    std::array<VkSampler, 8> samplers_{};
    std::array<VkDescriptorSet, 8> smp_sets_{};
    std::unordered_map<std::uint32_t, VkPipeline> pipelines_;

    VkBuffer staging_ = VK_NULL_HANDLE;
    VkDeviceMemory staging_mem_ = VK_NULL_HANDLE;
    std::uint8_t *staging_ptr_ = nullptr;
    static constexpr VkDeviceSize kStagingBytes = 64ull << 20;

    VkBuffer vb_ = VK_NULL_HANDLE;
    VkDeviceMemory vb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *vb_ptr_ = nullptr;
    VkDeviceSize vb_cap_ = 0;

    VkImage msaa_img_ = VK_NULL_HANDLE, depth_img_ = VK_NULL_HANDLE;
    VkDeviceMemory msaa_mem_ = VK_NULL_HANDLE, depth_mem_ = VK_NULL_HANDLE;
    VkImageView msaa_view_ = VK_NULL_HANDLE, depth_view_ = VK_NULL_HANDLE;

    VkBuffer readback_ = VK_NULL_HANDLE;
    VkDeviceMemory readback_mem_ = VK_NULL_HANDLE;
    std::uint8_t *readback_ptr_ = nullptr;

    struct Block { VkDeviceMemory mem; VkDeviceSize size, used; std::uint32_t type; std::map<VkDeviceSize, VkDeviceSize> freel; /* B127: free ranges (offset -> length) */ };
    std::vector<Block> blocks_;
    std::unordered_map<std::uint64_t, GpuTex> tex_;
    GpuTex white_;
    texpack::Manager<GpuTex> tp_;   // texture packs (SKYO_VR_TEXPACK, SKYO_VR_TEXPACK_HUD), vr_texpack.h
    bool tp_inited_ = false, bc_ok_ = false;
    VkDeviceSize tex_bytes_ = 0;
    bool tex_cap_logged_ = false;

    static std::uint32_t graphics_family(VkPhysicalDevice gpu) {
        std::uint32_t n = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> f(n);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, f.data());
        for (std::uint32_t i = 0; i < n; ++i)
            if (f[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) return i;
        fail("no graphics queue family");
    }

    void init_vk_plain() {
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        // B62: SKYO_VR_VALIDATE=1 = the Khronos validation layer for the offscreen VR run too (same messages and counter as the flat build's SKYO_FLAT_VALIDATE; off by default)
        std::vector<const char *> vlayers, vexts;
        { const char *v = env("SKYO_VR_VALIDATE");
          if (v && v[0] == '1') {
              std::uint32_t ln = 0; vkEnumerateInstanceLayerProperties(&ln, nullptr); std::vector<VkLayerProperties> lp(ln); if (ln) vkEnumerateInstanceLayerProperties(&ln, lp.data());
              for (const auto &l : lp) if (!std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation")) vlayers.push_back("VK_LAYER_KHRONOS_validation");
              std::uint32_t en = 0; vkEnumerateInstanceExtensionProperties(nullptr, &en, nullptr); std::vector<VkExtensionProperties> ep(en); if (en) vkEnumerateInstanceExtensionProperties(nullptr, &en, ep.data());
              bool du = false; for (const auto &e : ep) if (!std::strcmp(e.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) du = true;
              if (du && !vlayers.empty()) vexts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
              else vlayers.clear();
              flat_val_layer_ = !vlayers.empty();
              std::fprintf(stderr, "[skyo-vr] validation requested (SKYO_VR_VALIDATE=1, offscreen): layer %s\n", flat_val_layer_ ? "on" : "NOT AVAILABLE");
          } }
        ci.enabledLayerCount = static_cast<std::uint32_t>(vlayers.size()), ci.ppEnabledLayerNames = vlayers.data();
        ci.enabledExtensionCount = static_cast<std::uint32_t>(vexts.size()), ci.ppEnabledExtensionNames = vexts.data();
        vk_check(vkCreateInstance(&ci, nullptr, &inst_), "vkCreateInstance");
        if (flat_val_layer_) {
            auto mk = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(inst_, "vkCreateDebugUtilsMessengerEXT"));
            VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
            mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            mi.pfnUserCallback = flat_debug_cb, mi.pUserData = this;
            if (mk) mk(inst_, &mi, nullptr, &flat_dbg_);
        }
        std::uint32_t n = 0;
        vkEnumeratePhysicalDevices(inst_, &n, nullptr);
        std::vector<VkPhysicalDevice> g(n);
        vkEnumeratePhysicalDevices(inst_, &n, g.data());
        for (auto p : g) {
            VkPhysicalDeviceProperties pr;
            vkGetPhysicalDeviceProperties(p, &pr);
            if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { gpu_ = p; break; }
        }
        if (!gpu_ && n) gpu_ = g[0];
        if (!gpu_) fail("no Vulkan device");
        family_ = graphics_family(gpu_);
        VkPhysicalDeviceFeatures supported{};
        vkGetPhysicalDeviceFeatures(gpu_, &supported);
        VkPhysicalDeviceFeatures enabled{};
        enabled.samplerAnisotropy = supported.samplerAnisotropy;
        enabled.textureCompressionBC = supported.textureCompressionBC, bc_ok_ = supported.textureCompressionBC != 0;   // texture packs (BC7)
        aniso_ = supported.samplerAnisotropy != 0;
        const float pri = 1.0f;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex = family_, qi.queueCount = 1, qi.pQueuePriorities = &pri;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.queueCreateInfoCount = 1, di.pQueueCreateInfos = &qi, di.pEnabledFeatures = &enabled;
        vk_check(vkCreateDevice(gpu_, &di, nullptr, &dev_), "vkCreateDevice");
        vkGetDeviceQueue(dev_, family_, 0, &queue_);
    }

    std::uint32_t mem_type(std::uint32_t bits, VkMemoryPropertyFlags want) {
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(gpu_, &mp);
        for (std::uint32_t i = 0; i < mp.memoryTypeCount; ++i)
            if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
        fail("no suitable memory type");
    }

    // device-local sub-allocation for the textures (optimal tiling images only)
    // B127: first fit in each block's free list (the freed ranges of evicted textures are reused, neighbours merged); block ids stay valid (a released block keeps its slot, mem = null)
    std::pair<VkDeviceMemory, VkDeviceSize> alloc_block(const VkMemoryRequirements &rq, std::uint32_t &blk_out) {
        const std::uint32_t type = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        for (std::uint32_t bi = 0; bi < blocks_.size(); ++bi) {
            Block &b = blocks_[bi];
            if (!b.mem || b.type != type) continue;
            for (auto it = b.freel.begin(); it != b.freel.end(); ++it) {
                const VkDeviceSize start = it->first, len = it->second;
                const VkDeviceSize off = (start + rq.alignment - 1) / rq.alignment * rq.alignment;
                if (off + rq.size > start + len) continue;
                b.freel.erase(it);
                if (off > start) b.freel[start] = off - start;
                if (off + rq.size < start + len) b.freel[off + rq.size] = start + len - (off + rq.size);
                blk_out = bi;
                return {b.mem, off};
            }
        }
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = std::max<VkDeviceSize>(128ull << 20, rq.size);
        ai.memoryTypeIndex = type;
        Block b{};
        vk_check(vkAllocateMemory(dev_, &ai, nullptr, &b.mem), "vkAllocateMemory(texture block)");
        b.size = ai.allocationSize, b.used = rq.size, b.type = type;
        if (b.size > rq.size) b.freel[rq.size] = b.size - rq.size;
        std::uint32_t slot = static_cast<std::uint32_t>(blocks_.size());
        for (std::uint32_t i = 0; i < blocks_.size(); ++i) if (!blocks_[i].mem) { slot = i; break; }
        if (slot == blocks_.size()) blocks_.push_back(b); else blocks_[slot] = b;
        blk_out = slot;
        return {b.mem, 0};
    }
    void free_block_range(std::uint32_t bi, VkDeviceSize off, VkDeviceSize len) {   // B127
        if (bi >= blocks_.size() || !blocks_[bi].mem || !len) return;
        auto &fl = blocks_[bi].freel;
        auto nx = fl.lower_bound(off);
        if (nx != fl.begin()) { auto pv = std::prev(nx); if (pv->first + pv->second == off) { off = pv->first, len += pv->second; fl.erase(pv); } }
        if (nx != fl.end() && off + len == nx->first) { len += nx->second; fl.erase(nx); }
        fl[off] = len;
    }

    void make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer &buf, VkDeviceMemory &mem, void **map) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = size, bi.usage = usage;
        vk_check(vkCreateBuffer(dev_, &bi, nullptr, &buf), "vkCreateBuffer");
        VkMemoryRequirements rq;
        vkGetBufferMemoryRequirements(dev_, buf, &rq);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = rq.size;
        ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        vk_check(vkAllocateMemory(dev_, &ai, nullptr, &mem), "vkAllocateMemory(buffer)");
        vk_check(vkBindBufferMemory(dev_, buf, mem, 0), "vkBindBufferMemory");
        vk_check(vkMapMemory(dev_, mem, 0, size, 0, map), "vkMapMemory");
    }

    VkShaderModule shader(const std::uint32_t *code, std::size_t bytes) {
        VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        si.codeSize = bytes, si.pCode = code;
        VkShaderModule m = VK_NULL_HANDLE;
        skyo_diag::timed("vulkan", "shader", skyo_diag::fnv(code, bytes), [&] { vk_check(vkCreateShaderModule(dev_, &si, nullptr, &m), "vkCreateShaderModule"); return 0; });  // B134
        return m;
    }

    void create_common() {
        VkPhysicalDeviceProperties pr;
        vkGetPhysicalDeviceProperties(gpu_, &pr);
        gpu_name_ = pr.deviceName;
        const int want = static_cast<int>(env_num("SKYO_VR_MSAA", 8)   /* B9: 8 default (falls back to 4 / 2 if unsupported); SKYO_VR_MSAA=4 restores the old */);
        const VkSampleCountFlags ok = pr.limits.framebufferColorSampleCounts & pr.limits.framebufferDepthSampleCounts;
        samples_ = VK_SAMPLE_COUNT_1_BIT;
        for (VkSampleCountFlagBits s : {VK_SAMPLE_COUNT_8_BIT, VK_SAMPLE_COUNT_4_BIT, VK_SAMPLE_COUNT_2_BIT})
            if ((ok & s) && int(s) <= want) { samples_ = s; break; }
        a2c_on_ = env_num("SKYO_VR_A2C", 1) != 0 && samples_ != VK_SAMPLE_COUNT_1_BIT;
        if (env_num("SKYO_VR_PIPECACHE", 1) != 0) {   // B9: pipeline cache file beside the exe (the driver rejects a stale one by its header and we then start empty)
            char exe[MAX_PATH] = {};
            const DWORD n = GetModuleFileNameA(nullptr, exe, MAX_PATH);
            std::string dir(exe, n);
            const std::size_t sl = dir.find_last_of("\\/");
            dir = sl == std::string::npos ? std::string() : dir.substr(0, sl + 1);
            pcache_path_ = dir + "skyo_vr_pipecache.bin";
            std::string blob;
            { std::ifstream f(pcache_path_, std::ios::binary); if (f) blob.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()); }
            VkPipelineCacheCreateInfo pci2{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
            pci2.initialDataSize = blob.size(), pci2.pInitialData = blob.empty() ? nullptr : blob.data();
            if (vkCreatePipelineCache(dev_, &pci2, nullptr, &pcache_) == VK_SUCCESS) pcache_loaded_ = blob.size();
            else pcache_ = VK_NULL_HANDLE;
        }

        VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, pci.queueFamilyIndex = family_;
        vk_check(vkCreateCommandPool(dev_, &pci, nullptr, &pool_), "vkCreateCommandPool");
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = pool_, cai.commandBufferCount = 1;
        vk_check(vkAllocateCommandBuffers(dev_, &cai, &cmd_), "vkAllocateCommandBuffers");
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vk_check(vkCreateFence(dev_, &fci, nullptr, &fence_), "vkCreateFence");

        make_buffer(kStagingBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, staging_, staging_mem_, reinterpret_cast<void **>(&staging_ptr_));
        vb_cap_ = 4ull << 20;
        make_buffer(vb_cap_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vb_, vb_mem_, reinterpret_cast<void **>(&vb_ptr_));

        // descriptor set layouts, pipeline layout
        VkDescriptorSetLayoutBinding b0{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutBinding b1{0, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 1;
        dl.pBindings = &b0;
        vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &set_tex_), "vkCreateDescriptorSetLayout");
        {   // B80: the sampler set also carries the SMART mist map (binding 1) and its parameters (binding 2): every pipeline that uses set 1 can read them (smartfog.glsl)
            const VkDescriptorSetLayoutBinding sb[11] = {b1, {1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {8, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {9, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {10, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};   // B274: 9, 10 = caves (cave.glsl)   // B240: 6, 7, 8 = the ground; B234: 3 = the sky (sky_common.glsl); B236: 4, 5 = clouds
            dl.bindingCount = 11, dl.pBindings = sb;
            vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &set_smp_), "vkCreateDescriptorSetLayout");
            dl.bindingCount = 1;
        }
        const VkDescriptorSetLayout sl[2] = {set_tex_, set_smp_};
        VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 2, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pcr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &layout_), "vkCreatePipelineLayout");
        vs_ = shader(k_world_vert_spv, sizeof k_world_vert_spv);
        fs_ = shader(k_world_frag_spv, sizeof k_world_frag_spv);

        // B9: SKYO_VR_ANISO=<n> (default 16, 0/1 = off), clamped to the device limit; SKYO_VR_LODBIAS=<float> (default -0.5), clamped to the device limit
        aniso_used_ = aniso_ ? std::min(static_cast<float>(env_num("SKYO_VR_ANISO", 16.0)), pr.limits.maxSamplerAnisotropy) : 0.0f;
        lodbias_used_ = std::max(-pr.limits.maxSamplerLodBias, std::min(pr.limits.maxSamplerLodBias, static_cast<float>(env_num("SKYO_VR_LODBIAS", -0.5))));
        // samplers: index = filter*4 + wrap_u*2 + wrap_v   (wrap 0 repeat, 1 clamp)
        for (int f = 0; f < 2; ++f)
            for (int u = 0; u < 2; ++u)
                for (int v = 0; v < 2; ++v) {
                    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
                    si.magFilter = f ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
                    si.minFilter = si.magFilter;
                    si.mipmapMode = f ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
                    si.addressModeU = u ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                    si.addressModeV = v ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
                    si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
                    const bool mips = f && env_num("SKYO_VR_MIPS", 1) != 0;
                    si.maxLod = mips ? 16.0f : 0.0f;
                    si.mipLodBias = mips ? lodbias_used_ : 0.0f;   // B9: SKYO_VR_LODBIAS (default -0.5) on the samplers that use mips
                    si.anisotropyEnable = f && aniso_ && aniso_used_ >= 2.0f ? VK_TRUE : VK_FALSE;
                    si.maxAnisotropy = std::max(1.0f, aniso_used_);
                    vk_check(vkCreateSampler(dev_, &si, nullptr, &samplers_[f * 4 + u * 2 + v]), "vkCreateSampler");
                }
        const VkDescriptorPoolSize ps[5] = {{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8}, {VK_DESCRIPTOR_TYPE_SAMPLER, 8}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 8}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 32}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 32}};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 8, dpi.poolSizeCount = 5, dpi.pPoolSizes = ps;
        vk_check(vkCreateDescriptorPool(dev_, &dpi, nullptr, &smp_pool_), "vkCreateDescriptorPool");
        std::array<VkDescriptorSetLayout, 8> ls;
        ls.fill(set_smp_);
        VkDescriptorSetAllocateInfo dsa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dsa.descriptorPool = smp_pool_, dsa.descriptorSetCount = 8, dsa.pSetLayouts = ls.data();
        vk_check(vkAllocateDescriptorSets(dev_, &dsa, smp_sets_.data()), "vkAllocateDescriptorSets(samplers)");
        for (int i = 0; i < 8; ++i) {
            VkDescriptorImageInfo ii{samplers_[i], VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = smp_sets_[i], w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w.pImageInfo = &ii;
            vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        }
        {   // B80: the SMART mist parameters (SmartU in smartfog.glsl), written once per frame (smart_frame_begin); the map (binding 1) is bound when it has been uploaded
            void *mp = nullptr;
            make_buffer(256, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, smart_ubo_, smart_ubo_mem_, &mp);
            smart_ubo_ptr_ = static_cast<float *>(mp);
            std::memset(smart_ubo_ptr_, 0, 256);
            const VkDescriptorBufferInfo bi{smart_ubo_, 0, 112};   // B82: + s2
            for (int i = 0; i < 8; ++i) {
                VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
                w.dstSet = smp_sets_[i], w.dstBinding = 2, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w.pBufferInfo = &bi;
                vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
            }
        }
        create_sky_buffer();   // B234
        create_cave();   // B274
        // a white 1x1 texture (untextured draws, textures not uploaded yet): uploaded with the first frame's commands
        const std::uint32_t one = 0xFFFFFFFFu;
        white_pending_ = {0, 1, 1, {one}};
        have_white_ = false;
    }
    PendingTexture white_pending_;
    bool have_white_ = false;
    // ---- B80: the SMART mist map (build\farland\farland_smartfog.bin, tools\farland\build_smartfog.py); one entry point in the shaders (smartfog.glsl, smart_sea_amount in the sea shaders)
    VkBuffer smart_ubo_ = VK_NULL_HANDLE;
    VkDeviceMemory smart_ubo_mem_ = VK_NULL_HANDLE;
    float *smart_ubo_ptr_ = nullptr;
    GpuTex smart_tex_;
    bool smart_tex_ready_ = false, smart_file_ok_ = false;
    std::uint32_t smart_w_ = 1, smart_h_ = 1;
    float smart_x0_ = 0.0f, smart_z0_ = 0.0f, smart_inv_texel_ = 1.0f / 200.0f;
    PendingTexture smart_pending_;
    int smart_log_state_ = -1;
    std::string smart_file_path() {
        if (const char *e = env("SKYO_FOG_SMART_FILE")) return e;
        const std::string fp = far_file_path();
        const std::size_t k = fp.find_last_of("/\\");
        return (k == std::string::npos ? std::string() : fp.substr(0, k + 1)) + (skyo::opt::smart_map_version() == 1 ? "farland_smartfog.bin" : "farland_smartfog2.bin");   // B82: map 2 default, SKYO_FOG_SMART_MAP=1 = the B80 map
    }
    void smart_load_file() {   // reads the map (or makes a 1 x 1 empty one); the upload happens in feed()
        smart_pending_ = {0x534D4152ull, 1, 1, {0u}};
        std::vector<std::uint8_t> d;
        const std::string path = smart_file_path();
        if (std::FILE *f = std::fopen(path.c_str(), "rb")) {
            std::fseek(f, 0, SEEK_END); const long sz = std::ftell(f); std::fseek(f, 0, SEEK_SET);
            d.resize(sz > 0 ? static_cast<std::size_t>(sz) : 0);
            if (d.size() < 28 || std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear();
            std::fclose(f);
        }
        if (d.size() >= 28 && !std::memcmp(d.data(), "SKFG", 4) && rd32(d.data() + 4) == 1) {
            const std::uint32_t texel = rd32(d.data() + 8), w = rd32(d.data() + 20), h = rd32(d.data() + 24);
            std::int32_t ox, oz; std::memcpy(&ox, d.data() + 12, 4), std::memcpy(&oz, d.data() + 16, 4);
            if (texel > 0 && w > 0 && h > 0 && d.size() >= 28ull + 4ull * w * h) {
                smart_pending_.w = w, smart_pending_.h = h, smart_pending_.px.resize(static_cast<std::size_t>(w) * h);
                std::memcpy(smart_pending_.px.data(), d.data() + 28, 4ull * w * h);
                smart_w_ = w, smart_h_ = h, smart_x0_ = static_cast<float>(ox), smart_z0_ = static_cast<float>(oz), smart_inv_texel_ = 1.0f / static_cast<float>(texel);
                smart_file_ok_ = true;
                std::fprintf(stderr, "[skyo-smart] mist map %s: %u x %u texels of %u m, corner (%d, %d) m\n", path.c_str(), w, h, texel, ox, oz);
                return;
            }
        }
        std::fprintf(stderr, "[skyo-smart] mist map %s not found or not a SKFG version 1 file (python tools\\farland\\build_smartfog.py): SMART has no mist\n", path.c_str());
    }
    void smart_bind_sea() {   // the mist map as binding 3 of the sea's descriptor set (written when both exist; the set is not in use by a command buffer then)
        if (!smart_tex_ready_ || sea2_set_ == VK_NULL_HANDLE) return;
        const VkDescriptorImageInfo ii{sea2_bsmp_, smart_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = sea2_set_, w.dstBinding = 3, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w.pImageInfo = &ii;
        vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
    }
    void smart_upload(VkDeviceSize &used) {   // once, in the first frames (after the white texture)
        if (smart_tex_ready_) return;
        smart_load_file();
        if (!upload_texture(smart_pending_, used, smart_tex_, nullptr, true)) return;   // staging full: next frame
        smart_pending_.px.clear(); smart_pending_.px.shrink_to_fit();
        for (int i = 0; i < 8; ++i) {
            const VkDescriptorImageInfo ii{VK_NULL_HANDLE, smart_tex_.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = smp_sets_[i], w.dstBinding = 1, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &ii;
            vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        }
        smart_tex_ready_ = true;
        smart_bind_sea();
    }
    // per frame, before any pass: the parameters of the mist for this mesh (the game's eye, the camera frame -> eye-relative game metres); off unless the mist is wanted and the mesh has a valid far-land frame
    bool smart_fog_now_ = false;
    void smart_ray_params(float *p) const {   // B82: x most steps (0 = the B81 lookup), y K, z profile start, w highest top (m)
        if (!skyo::opt::smart_ray_on()) { p[0] = 0.0f, p[1] = 0.0f, p[2] = 0.5f, p[3] = 0.0f; return; }
        p[0] = static_cast<float>(skyo::opt::smart_ray_steps()), p[1] = skyo::opt::smart_ray_k(), p[2] = 0.7f, p[3] = 5100.0f;
    }
    void smart_frame_begin() {
        if (!smart_ubo_ptr_) return;
        const bool want = skyo::opt::smart_fog_on() && smart_tex_ready_ && smart_file_ok_ && mesh_ && mesh_->far_valid && !(mesh_->hud && !mesh_->flight);
        smart_fog_now_ = want;
        const int st = (skyo::opt::smart_selected() ? 1 : 0) | (skyo::opt::smart_skirts_on() ? 2 : 0) | (skyo::opt::smart_fog_on() ? 4 : 0) | (far_x_ready_ ? 8 : 0) | (smart_file_ok_ ? 16 : 0);
        if (st != smart_log_state_ && smart_tex_ready_) {
            smart_log_state_ = st;
            std::fprintf(stderr, "[skyo-smart] DRAW DISTANCE %s | map skirts to the sea: %s%s | mist map: %s%s, %s, map %d (SKYO_FAR_SKIRT_SEA / SKYO_FOG_SMART=0 or 1 override the step; SKYO_OPT_SMART=0 hides it)\n", (st & 1) ? "SMART" : "not SMART",
                         (st & 2) ? "ON" : "off", (st & 2) && !(st & 8) ? " (no file loaded)" : "", (st & 4) ? "ON" : "off", (st & 4) && !(st & 16) ? " (no file loaded)" : "", skyo::opt::smart_ray_on() ? "along the view ray" : "at the surface point", skyo::opt::smart_map_version());
        }
        float *u = smart_ubo_ptr_;
        std::memset(u, 0, 112);
        if (!want) return;
        const Mesh &ms = *mesh_;
        const float sc = ms.far_scale > 0.0f ? ms.far_scale : 1.0f;
        u[0] = 1.0f, u[1] = smart_x0_, u[2] = smart_z0_, u[3] = smart_inv_texel_;
        u[4] = static_cast<float>(smart_w_), u[5] = static_cast<float>(smart_h_);
        smart_ray_params(&u[24]);   // B82: s2
        u[8] = static_cast<float>(ms.far_eye[0]), u[9] = static_cast<float>(ms.far_eye[1]), u[10] = static_cast<float>(ms.far_eye[2]);
        for (int j = 0; j < 3; ++j) u[12 + 4 * j + 0] = ms.far_m[j * 3 + 0] / sc, u[12 + 4 * j + 1] = -ms.far_m[j * 3 + 1] / sc, u[12 + 4 * j + 2] = -ms.far_m[j * 3 + 2] / sc;
    }

#include "vr_sky.inc"
#include "vr_plane.inc"   // B241

    void create_render_pass() {
        const bool ms = samples_ != VK_SAMPLE_COUNT_1_BIT;
        std::vector<VkAttachmentDescription> att;
        VkAttachmentDescription c{};
        c.format = rt_format_;
        c.samples = samples_;
        c.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        c.storeOp = ms ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
        c.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, c.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        c.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        c.finalLayout = ms ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        att.push_back(c);
        VkAttachmentDescription d{};
        d.format = VK_FORMAT_D32_SFLOAT;
        d.samples = samples_;
        d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        d.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        d.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, d.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        d.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        d.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        att.push_back(d);
        if (ms) {
            VkAttachmentDescription r = c;
            r.samples = VK_SAMPLE_COUNT_1_BIT;
            r.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
            r.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            att.push_back(r);
        }
        const VkAttachmentReference cref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, dref{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}, rref{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1, sub.pColorAttachments = &cref, sub.pDepthStencilAttachment = &dref;
        if (ms) sub.pResolveAttachments = &rref;
        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL, dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
        dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT;
        dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ri.attachmentCount = static_cast<std::uint32_t>(att.size()), ri.pAttachments = att.data(), ri.subpassCount = 1, ri.pSubpasses = &sub, ri.dependencyCount = 1, ri.pDependencies = &dep;
        vk_check(vkCreateRenderPass(dev_, &ri, nullptr, &rp_), "vkCreateRenderPass");
        create_sky_pipeline();   // B242: at start, but only once the render pass exists
    }

    void create_offscreen_targets() {
        format_ = rt_format_ = VK_FORMAT_R8G8B8A8_SRGB;
        srgb_ = true;
        gamma_path_ = gamma_blend_mode();   // PF2: the offscreen "swapchain" is an sRGB image like the headset's; 1 = drawn through UNORM views of it, 2 = drawn into a UNORM image and copied
        if (gamma_path_) rt_format_ = VK_FORMAT_R8G8B8A8_UNORM, srgb_ = false;
        std::fprintf(stderr, "[skyo-vr] GAMMA_BLEND path: %s\n", gamma_path_name());
        const std::uint32_t w = static_cast<std::uint32_t>(env_num("SKYO_VR_OFF_W", 1000)), h = static_cast<std::uint32_t>(env_num("SKYO_VR_OFF_H", 900));
        for (int e = 0; e < 2; ++e) eyes_[e].w = w, eyes_[e].h = h;
        create_render_pass();
        for (int e = 0; e < 2; ++e) {
            VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ii.imageType = VK_IMAGE_TYPE_2D, ii.format = format_, ii.extent = {w, h, 1}, ii.mipLevels = 1, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT;
            ii.tiling = VK_IMAGE_TILING_OPTIMAL, ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (gamma_path_ == 2 ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0);
            if (gamma_path_ == 1) ii.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT;
            VkImage img;
            vk_check(vkCreateImage(dev_, &ii, nullptr, &img), "vkCreateImage(offscreen)");
            VkMemoryRequirements rq;
            vkGetImageMemoryRequirements(dev_, img, &rq);
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            VkDeviceMemory mem;
            vk_check(vkAllocateMemory(dev_, &ai, nullptr, &mem), "vkAllocateMemory(offscreen)");
            vkBindImageMemory(dev_, img, mem, 0);
            offscreen_mem_.push_back(mem);
            eyes_[e].images.push_back(img);
        }
        make_buffer(static_cast<VkDeviceSize>(w) * h * 4 * 2, VK_BUFFER_USAGE_TRANSFER_DST_BIT, readback_, readback_mem_, reinterpret_cast<void **>(&readback_ptr_));
        rpt_eye_src_ = skyo::rpt::pic_xr_on();   // B146 (offscreen: SKYO_REPORT_PIC_XR=0 plays the headset runtime that refuses)
    }
    std::vector<VkDeviceMemory> offscreen_mem_;

    // ------------------------------------------------------------------------------------------------ B146: the picture of an in-game report
    bool rpt_eye_src_ = false;   // the eye images may be copied from
    VkBuffer rpt_buf_ = VK_NULL_HANDLE;
    VkDeviceMemory rpt_mem_ = VK_NULL_HANDLE;
    std::uint8_t *rpt_ptr_ = nullptr;
    VkDeviceSize rpt_cap_ = 0;
    // records a copy of `img` (in layout `lay`, left in it) into the report buffer; the buffer is made at the first report, in cached memory where there is some (it is read by the CPU)
    void rpt_copy(VkImage img, VkImageLayout lay, VkAccessFlags access, VkPipelineStageFlags stage, std::uint32_t w, std::uint32_t h, VkFormat fmt, std::uint64_t field, const char *source) {
        const bool bgr = fmt == VK_FORMAT_B8G8R8A8_SRGB || fmt == VK_FORMAT_B8G8R8A8_UNORM;
        if (!bgr && fmt != VK_FORMAT_R8G8B8A8_SRGB && fmt != VK_FORMAT_R8G8B8A8_UNORM) { skyo::rpt::decline("an image format we cannot read"); return; }
        const VkDeviceSize need = static_cast<VkDeviceSize>(w) * h * 4;
        skyo::rpt::Box &b = skyo::rpt::box();
        std::lock_guard<std::mutex> l(b.m);
        if (b.state.load() != skyo::rpt::kWanted) return;
        if (need > rpt_cap_) {
            if (rpt_buf_) vkDestroyBuffer(dev_, rpt_buf_, nullptr), vkFreeMemory(dev_, rpt_mem_, nullptr), rpt_buf_ = VK_NULL_HANDLE, rpt_mem_ = VK_NULL_HANDLE, rpt_ptr_ = nullptr, rpt_cap_ = 0, b.ptr = nullptr;
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            bi.size = need, bi.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            VkMemoryRequirements rq{};
            void *map = nullptr;
            bool ok = vkCreateBuffer(dev_, &bi, nullptr, &rpt_buf_) == VK_SUCCESS;
            if (ok) {
                vkGetBufferMemoryRequirements(dev_, rpt_buf_, &rq);
                VkPhysicalDeviceMemoryProperties mp;
                vkGetPhysicalDeviceMemoryProperties(gpu_, &mp);
                const VkMemoryPropertyFlags base = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
                std::uint32_t type = ~0u;
                for (const VkMemoryPropertyFlags want : {base | VkMemoryPropertyFlags(VK_MEMORY_PROPERTY_HOST_CACHED_BIT), base})
                    for (std::uint32_t i = 0; i < mp.memoryTypeCount && type == ~0u; ++i)
                        if ((rq.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) type = i;
                VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                ai.allocationSize = rq.size, ai.memoryTypeIndex = type;
                ok = type != ~0u && vkAllocateMemory(dev_, &ai, nullptr, &rpt_mem_) == VK_SUCCESS && vkBindBufferMemory(dev_, rpt_buf_, rpt_mem_, 0) == VK_SUCCESS && vkMapMemory(dev_, rpt_mem_, 0, need, 0, &map) == VK_SUCCESS;
            }
            if (!ok) {   // no memory for it: the report falls back, the game goes on
                if (rpt_buf_) vkDestroyBuffer(dev_, rpt_buf_, nullptr), rpt_buf_ = VK_NULL_HANDLE;
                if (rpt_mem_) vkFreeMemory(dev_, rpt_mem_, nullptr), rpt_mem_ = VK_NULL_HANDLE;
                b.text = "no memory for the copy", b.state.store(skyo::rpt::kDeclined);
                return;
            }
            rpt_ptr_ = static_cast<std::uint8_t *>(map), rpt_cap_ = need;
        }
        VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        ib.oldLayout = lay, ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, ib.srcAccessMask = access, ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, ib.image = img, ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd_, stage, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
        VkBufferImageCopy rg{};
        rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {w, h, 1};
        vkCmdCopyImageToBuffer(cmd_, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rpt_buf_, 1, &rg);
        ib.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, ib.newLayout = lay, ib.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, ib.dstAccessMask = access;
        VkMemoryBarrier host{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        host.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, host.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, stage | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &host, 0, nullptr, 1, &ib);
        b.ptr = rpt_ptr_, b.w = w, b.h = h, b.bgr = bgr, b.field = field, b.text = source;
        b.state.store(skyo::rpt::kRecorded);
    }

    void make_image(std::uint32_t w, std::uint32_t h, VkFormat fmt, VkSampleCountFlagBits s, VkImageUsageFlags usage, VkImageAspectFlags aspect, VkImage &img, VkDeviceMemory &mem, VkImageView &view, std::uint32_t mips = 1) {   // mips > 1 (HUD2 tile pictures): the view `view` is level 0 only
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D, ii.format = fmt, ii.extent = {w, h, 1}, ii.mipLevels = mips, ii.arrayLayers = 1, ii.samples = s, ii.tiling = VK_IMAGE_TILING_OPTIMAL, ii.usage = usage;
        vk_check(vkCreateImage(dev_, &ii, nullptr, &img), "vkCreateImage");
        VkMemoryRequirements rq;
        vkGetImageMemoryRequirements(dev_, img, &rq);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vk_check(vkAllocateMemory(dev_, &ai, nullptr, &mem), "vkAllocateMemory(image)");
        vkBindImageMemory(dev_, img, mem, 0);
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = fmt, vi.subresourceRange = {aspect, 0, 1, 0, 1};
        vk_check(vkCreateImageView(dev_, &vi, nullptr, &view), "vkCreateImageView");
    }

    void create_msaa_depth() {
        const std::uint32_t w = eyes_[0].w, h = eyes_[0].h;
        if (eyes_[1].w != w || eyes_[1].h != h) std::fprintf(stderr, "[skyo-vr] the two eyes differ in size; using the first eye's size for both\n");
        if (samples_ != VK_SAMPLE_COUNT_1_BIT) make_image(w, h, rt_format_, samples_, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, msaa_img_, msaa_mem_, msaa_view_);
        make_image(w, h, VK_FORMAT_D32_SFLOAT, samples_, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, depth_img_, depth_mem_, depth_view_);
        if (gamma_path_ == 2)   // PF2 copy path: each eye is drawn into our own UNORM image first
            for (Eye &eye : eyes_) make_image(w, h, rt_format_, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT, eye.cimg, eye.cmem, eye.cview);
    }

    void create_framebuffers() {
        for (Eye &eye : eyes_) {
            for (VkImage img : eye.images) {
                VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                vi.image = img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = rt_format_, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                VkImageView v;
                if (gamma_path_ == 2) v = eye.cview;   // the copy path: every framebuffer of the eye draws into the same own image
                else vk_check(vkCreateImageView(dev_, &vi, nullptr, &v), "vkCreateImageView(eye)");
                eye.views.push_back(v);
                std::vector<VkImageView> at;
                if (samples_ != VK_SAMPLE_COUNT_1_BIT) at = {msaa_view_, depth_view_, v};
                else at = {v, depth_view_};
                VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
                fi.renderPass = rp_, fi.attachmentCount = static_cast<std::uint32_t>(at.size()), fi.pAttachments = at.data(), fi.width = eyes_[0].w, fi.height = eyes_[0].h, fi.layers = 1;
                VkFramebuffer fb;
                vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &fb), "vkCreateFramebuffer");
                eye.fbs.push_back(fb);
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ pipelines
    VkPipeline pipeline_for(std::uint32_t key) {
        auto it = pipelines_.find(key);
        if (it != pipelines_.end()) return it->second;
        const unsigned blend = key & 7, depth_test = (key >> 3) & 1, depth_write = (key >> 4) & 1, color_write = (key >> 5) & 1;
        // slice step 3 pipeline kinds (key bits 8-11): 1 = HUD panel draw, 2 = fade over the panel (source colour x destination alpha), 4 = the panel image drawn into an eye, 8 = the panel image into the quad layer's image
        const unsigned kind = (key >> 8) & 15;
        const bool one_sample = (kind & (1u | 2u | 8u)) != 0;
        const bool is_far = ((key >> 12) & 1) != 0;   // the far land's pipeline (far.vert / far.frag, FarVertex, its own layout)
        const bool is_sh = ((key >> 14) & 1) != 0;    // SKYO_VR_SUN_SHADOWS: the shadow variant (far_sh / world_sh shaders, layouts with the shadow set); never asked for with the switch off
        const bool is_plane = ((key >> 15) & 1) != 0;   // B241: the player's plane, lit
        VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = is_plane ? (is_sh ? plane_sh_vs_ : plane_vs_) : is_sh ? (is_far ? sh_far_vs_ : sh_world_vs_) : is_far ? far_vs_ : vs_, st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = is_plane ? (is_sh ? plane_sh_fs_ : plane_fs_) : is_sh ? (is_far ? sh_far_fs_ : sh_world_fs_) : is_far ? far_fs_ : fs_, st[1].pName = "main";
        const VkVertexInputBindingDescription bind{0, static_cast<std::uint32_t>(is_far ? sizeof(FarVertex) : sizeof(Vertex)), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription attrs[5] = {{4, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(Vertex, nrm)}, {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, x)}, {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, u)},
                                                            {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Vertex, rgba)}, {3, 0, is_far ? VK_FORMAT_R8G8B8A8_SNORM : VK_FORMAT_R32_SFLOAT, static_cast<std::uint32_t>(is_far ? offsetof(FarVertex, nrm) : offsetof(Vertex, fog))}};
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &bind, vin.vertexAttributeDescriptionCount = is_plane ? 5 : 4, vin.pVertexAttributeDescriptions = is_plane ? attrs : attrs + 1;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1, vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = one_sample ? VK_SAMPLE_COUNT_1_BIT : samples_;
        ms.alphaToCoverageEnable = (((key >> 13) & 1) && !one_sample && a2c_on_) ? VK_TRUE : VK_FALSE;   // B9 key bit 13: alpha-to-coverage (alpha-tested cut-outs, opaque blend only)
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = VK_TRUE;   // always on: "no test" = compare ALWAYS, so that a depth write still happens
        ds.depthWriteEnable = depth_write ? VK_TRUE : VK_FALSE;
        ds.depthCompareOp = depth_test ? VK_COMPARE_OP_GREATER_OR_EQUAL : VK_COMPARE_OP_ALWAYS;   // reversed Z: nearer = larger
        VkPipelineColorBlendAttachmentState cb{};
        cb.colorWriteMask = color_write ? (VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT) : 0;
        const VkColorComponentFlags rgba = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        if (kind & 1u) {   // HUD panel: premultiplied target, coverage in alpha: normal blend = over; add / subtract leave the coverage alone; no blend = opaque (the shader writes alpha 1)
            cb.colorWriteMask = color_write ? rgba : 0;
            if (blend) {
                cb.blendEnable = VK_TRUE;
                cb.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
                cb.dstColorBlendFactor = blend == 1 ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : blend == 4 ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
                cb.colorBlendOp = blend == 3 ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
                cb.srcAlphaBlendFactor = blend == 1 || blend == 4 ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ZERO;
                cb.dstAlphaBlendFactor = blend == 1 ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : blend == 4 ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
                cb.alphaBlendOp = VK_BLEND_OP_ADD;
            }
        } else if (kind & 2u) {   // the game's fade over the panel: colour +- fade * panel coverage
            cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
            cb.blendEnable = VK_TRUE;
            cb.srcColorBlendFactor = VK_BLEND_FACTOR_DST_ALPHA, cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
            cb.colorBlendOp = blend == 3 ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
            cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE, cb.alphaBlendOp = VK_BLEND_OP_ADD;
        } else if (kind & 4u) {   // panel image (premultiplied) over the eye image
            cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
            cb.blendEnable = VK_TRUE;
            cb.srcColorBlendFactor = VK_BLEND_FACTOR_ONE, cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, cb.colorBlendOp = VK_BLEND_OP_ADD;
            cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, cb.alphaBlendOp = VK_BLEND_OP_ADD;
        } else if (kind & 8u) {   // panel image -> the quad layer's image (written as it is)
            cb.colorWriteMask = rgba;
        } else if (blend) {
            cb.blendEnable = VK_TRUE;
            cb.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            cb.dstColorBlendFactor = blend == 1 ? VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA : blend == 4 ? VK_BLEND_FACTOR_ZERO : VK_BLEND_FACTOR_ONE;
            cb.colorBlendOp = blend == 3 ? VK_BLEND_OP_REVERSE_SUBTRACT : VK_BLEND_OP_ADD;
            cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, cb.alphaBlendOp = VK_BLEND_OP_ADD;
        }
        VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        bs.attachmentCount = 1, bs.pAttachments = &cb;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount = 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms, pi.pDepthStencilState = (kind & 8u) ? nullptr : &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = is_plane ? (is_sh ? plane_sh_layout_ : plane_layout_) : is_sh ? (is_far ? far_sh_layout_ : world_sh_layout_) : is_far ? far_layout_ : layout_;
        pi.renderPass = (kind & 3u) ? panel_rp_ : (kind & 8u) ? quad_rp_ : rp_;
        VkPipeline p;
        skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv(&key, sizeof key), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &p), "vkCreateGraphicsPipelines"); return 0; });  // B134: key = the pipeline key (blend, depth, kind bits)
        pipelines_[key] = p;
        return p;
    }

    // ------------------------------------------------------------------------------------------------ textures
    std::vector<VkDescriptorSet> free_sets_;   // B127: sets of evicted textures, reused (rewritten with vkUpdateDescriptorSets; the GPU is idle when they are freed)
    VkDescriptorSet alloc_tex_set() {
        if (!free_sets_.empty()) { const VkDescriptorSet s = free_sets_.back(); free_sets_.pop_back(); return s; }
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!tex_pools_.empty()) {
                VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
                a.descriptorPool = tex_pools_.back(), a.descriptorSetCount = 1, a.pSetLayouts = &set_tex_;
                VkDescriptorSet s;
                if (vkAllocateDescriptorSets(dev_, &a, &s) == VK_SUCCESS) return s;
            }
            VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1024};
            VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            pi.maxSets = 1024, pi.poolSizeCount = 1, pi.pPoolSizes = &ps;
            VkDescriptorPool p;
            vk_check(vkCreateDescriptorPool(dev_, &pi, nullptr, &p), "vkCreateDescriptorPool(textures)");
            tex_pools_.push_back(p);
        }
        fail("texture descriptor pool");
    }

    // Records the upload of one texture (staging -> image, mip chain by blits) into cmd_. Returns false when the staging buffer is full.
    // chain != nullptr: the mip levels come from the host (SKYO_VR_FAROBJ_FILTER alpha-correct mips), chain[0] = the base level; one_level: no mips at all (FILTER=game)
    bool upload_texture(const PendingTexture &t, VkDeviceSize &staging_used, GpuTex &out, const std::vector<std::vector<std::uint32_t>> *chain = nullptr, bool one_level = false) {
        VkDeviceSize bytes = static_cast<VkDeviceSize>(t.w) * t.h * 4;
        if (chain) { bytes = 0; for (const auto &lv : *chain) bytes += (static_cast<VkDeviceSize>(lv.size()) * 4 + 255) & ~VkDeviceSize(255); }
        if (staging_used + bytes > kStagingBytes) return false;
        std::uint32_t levels = 1;
        if (chain) levels = static_cast<std::uint32_t>(chain->size());
        else if (!one_level && env_num("SKYO_VR_MIPS", 1) != 0)
            for (std::uint32_t m = std::max(t.w, t.h); m > 1; m >>= 1) ++levels;
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D, ii.format = VK_FORMAT_R8G8B8A8_UNORM, ii.extent = {t.w, t.h, 1}, ii.mipLevels = levels, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL, ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        vk_check(vkCreateImage(dev_, &ii, nullptr, &out.image), "vkCreateImage(texture)");
        VkMemoryRequirements rq;
        vkGetImageMemoryRequirements(dev_, out.image, &rq);
        std::uint32_t blk = 0xFFFFFFFFu;
        const auto [mem, off] = alloc_block(rq, blk);
        vkBindImageMemory(dev_, out.image, mem, off);
        out.blk = blk, out.boff = off, out.bsize = rq.size;
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = out.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = ii.format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1};
        vk_check(vkCreateImageView(dev_, &vi, nullptr, &out.view), "vkCreateImageView(texture)");
        out.set = alloc_tex_set();
        VkDescriptorImageInfo di{VK_NULL_HANDLE, out.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = out.set, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
        ::vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);   // B280: a set no frame in flight uses (new, or of an evicted texture): no wait for the frames
        out.w = t.w, out.h = t.h, out.levels = levels;
        tex_bytes_ += rq.size;

        if (!chain) std::memcpy(staging_ptr_ + staging_used, t.px.data(), bytes);
        auto barrier = [&](std::uint32_t base, std::uint32_t count, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.oldLayout = from, b.newLayout = to, b.srcAccessMask = sa, b.dstAccessMask = da;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = out.image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, base, count, 0, 1};
            vkCmdPipelineBarrier(cmd_, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
        };
        barrier(0, levels, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        if (chain) {
            VkDeviceSize o = staging_used;
            for (std::uint32_t l = 0; l < levels; ++l) {
                const auto &lv = (*chain)[l];
                std::memcpy(staging_ptr_ + o, lv.data(), lv.size() * 4);
                VkBufferImageCopy rc{};
                rc.bufferOffset = o, rc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, rc.imageExtent = {std::max(1u, t.w >> l), std::max(1u, t.h >> l), 1};
                vkCmdCopyBufferToImage(cmd_, staging_, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rc);
                o += (static_cast<VkDeviceSize>(lv.size()) * 4 + 255) & ~VkDeviceSize(255);
            }
            barrier(0, levels, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            staging_used += bytes;
            return true;
        }
        VkBufferImageCopy rg{};
        rg.bufferOffset = staging_used, rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {t.w, t.h, 1};
        vkCmdCopyBufferToImage(cmd_, staging_, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
        std::int32_t mw = static_cast<std::int32_t>(t.w), mh = static_cast<std::int32_t>(t.h);
        for (std::uint32_t l = 1; l < levels; ++l) {
            barrier(l - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                    VK_PIPELINE_STAGE_TRANSFER_BIT);
            const std::int32_t nw = std::max(1, mw / 2), nh = std::max(1, mh / 2);
            VkImageBlit bl{};
            bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l - 1, 0, 1}, bl.srcOffsets[1] = {mw, mh, 1};
            bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, bl.dstOffsets[1] = {nw, nh, 1};
            vkCmdBlitImage(cmd_, out.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
            mw = nw, mh = nh;
        }
        if (levels > 1) barrier(0, levels - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        barrier(levels - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        staging_used += (bytes + 255) & ~VkDeviceSize(255);
        return true;
    }

    std::deque<PendingTexture> todo_;

    // B117 (docs\MOVIES.md): the woven movie frame (skyo::movie, made by the mesh builder) is the one texture tex_[skyo::movie::kTexHash]: made at the first frame, then the same image is overwritten in place
    // (copy from the staging buffer between two barriers) whenever the builder has published a newer frame. The mesh's movie quad draws it like any menu texture.
    std::uint64_t movie_seq_ = 0, movie_updates_ = 0;
    std::vector<std::uint32_t> movie_buf_;
    void movie_step(VkDeviceSize &used) {
        if (!skyo::movie::on()) return;
        skyo::movie::State &S = skyo::movie::st();
        if (S.seq.load() == movie_seq_) return;
        std::uint64_t seq = 0;
        std::uint32_t w = 0, h = 0;
        {
            std::lock_guard<std::mutex> l(S.m);
            if (S.pw <= 0 || S.ph <= 0) return;
            w = static_cast<std::uint32_t>(S.pw), h = static_cast<std::uint32_t>(S.ph), seq = S.seq.load();
            const VkDeviceSize need = static_cast<VkDeviceSize>(w) * h * 4;
            if (used + need > kStagingBytes) return;   // next frame
            movie_buf_ = S.pub;
        }
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(w) * h * 4;
        const auto it = tex_.find(skyo::movie::kTexHash);
        if (it == tex_.end() || it->second.w != w || it->second.h != h) {   // the first frame (or a movie of another size: the old image stays unused)
            PendingTexture pt;
            pt.hash = skyo::movie::kTexHash, pt.w = w, pt.h = h;
            pt.px.swap(movie_buf_);
            GpuTex gt;
            if (!upload_texture(pt, used, gt, nullptr, true)) { movie_buf_.swap(pt.px); return; }
            tex_[skyo::movie::kTexHash] = gt;
            std::fprintf(stderr, "[skyo-movie] movie texture %ux%u created (renderer, frame %llu)\n", w, h, static_cast<unsigned long long>(seq));
        } else {
            const VkImage img = it->second.image;
            std::memcpy(staging_ptr_ + used, movie_buf_.data(), bytes);
            auto barrier = [&](VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
                VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
                b.oldLayout = from, b.newLayout = to, b.srcAccessMask = sa, b.dstAccessMask = da;
                b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdPipelineBarrier(cmd_, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
            };
            barrier(VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy rg{};
            rg.bufferOffset = used, rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {w, h, 1};
            vkCmdCopyBufferToImage(cmd_, staging_, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
            barrier(VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
            used += (bytes + 255) & ~VkDeviceSize(255);
        }
        movie_seq_ = seq;
        ++movie_updates_;
    }
    std::uint64_t uploads_total_ = 0, upload_bytes_total_ = 0;
    std::uint32_t uploads_this_second_ = 0;

    // ------------------------------------------------------------------------------------------------ per-frame
    std::shared_ptr<const Mesh> mesh_;
    Clock::time_point mesh_time_{};
    std::uint64_t mesh_uses_ = 0;

    Mat4 local_from_mesh_ = identity();   // where the game camera sits in the headset's LOCAL space (set by recentring)
    float ref_yaw_ = 0;
    Mat4 sky_from_mesh_ = identity();

    // stats of the current second
    Percentiles frame_ms_, wait_ms_, record_ms_, fence_ms_, age_fields_;
    std::uint32_t frames_ = 0, mesh_swaps_ = 0, missing_tex_draws_ = 0, draws_last_ = 0;
    std::uint64_t last_fields_ = 0, last_meshes_ = 0, last_fb_ = 0, last_dropped_ = 0, last_submit_ns_ = 0, last_build_ns_ = 0, last_records_ = 0, last_tex_recv_ = 0;
    Clock::time_point stat_time_ = Clock::now(), start_time_ = Clock::now();
    float display_hz_ = 0;

    // ---------------------------------------------------------------------------------------- slice step 2: steering helpers and statistics
    static std::int64_t now_ns() { return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count(); }
    static Mat4 mat4_from_r3(const float *a) {   // row-major 3x3 (column-vector convention) -> column-major 4x4
        Mat4 r = identity();
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) r.m[j * 4 + i] = a[i * 3 + j];
        return r;
    }
    Mat4 anchor4() const {
        if (!mesh_) return identity();
        if (sc_on_ && sc_cv_still_ && sc_cv_m0_ok_ && mesh_->steer_valid) {   // B131 crash view 2: the steered frame -> the un-steered frame (no horizon lock) -> the frozen frame
            const R3 an = anchor_from_steered(mesh_->steer_a, mesh_->steer_b);
            return mul(mat4_from_r3(sc_still_d_), mat4_from_r3(an.m));
        }
        return mat4_from_r3(mesh_->anchor);
    }
    Mat4 still_t4() const {   // B133: the still crash view also freezes the eye position: the world is moved by the eye's displacement since the frozen frame (anchor axes, metres)
        if (!(sc_on_ && sc_cv_still_ && sc_cv_m0_ok_)) return identity();
        return translation(sc_still_t_[0], sc_still_t_[1], sc_still_t_[2]);
    }
    Mat4 lock4() const { return mesh_ && mesh_->lock_on ? mat4_from_r3(mesh_->lock_r) : identity(); }   // B25: the plane camera's frame -> the locked base frame (the cockpit and the dash follow the plane, so they are rotated by it)

    // ---------------------------------------------------------------------------------------- SKYO_VR_SMOOTH (docs\SMOOTH_MOTION.md): the world at the display rate
    smooth::Config sm_cfg_ = smooth::config_from_env();
    smooth::Stats sm_st_;
    int sm_last_mode_ = -1;
    bool sm_active_ = false;       // this display frame: the correction D is applied to the world (and its rotation to the sky)
    Mat4 sm_D_ = identity(), sm_Drot_ = identity();
    Mat4 sm_Down_ = identity(), sm_Dsh_ = identity(), sm_Dtr_ = identity();   // SKYO_VR_SMOOTH_OUTSIDE: the own aircraft (and what is attached to it) / its shadow; sm_own_pose_ = they are valid (outside views)
    bool sm_own_pose_ = false;
    // B303 (SKYO_VR_SMOOTH_LOCK): first person with the view lock: the cockpit and the dash at the world's sample time. Applied only while sm_lock_now(); else the newest field's lock as before
    Mat4 sm_Dlock_ = identity();
    bool sm_lock_ = false;
    bool sm_lock_now() const { return sm_active_ && sm_lock_ && mesh_ && mesh_->lock_on; }
    Mat4 lock_shown() const { return sm_lock_now() ? mul(sm_Dlock_, lock4()) : lock4(); }
    int sm_outside_last_ = -1;
    std::uint32_t sm_last_reason_ = 0, sm_prev_active_ = 2;
    std::uint64_t sm_snap_lines_ = 0;
    // per-present log of what was drawn (SKYO_VR_SMOOTH_TRACE=<file>): present number, mesh field, sample phi, active, own pose, the aircraft's and the world's D translation (for the evenness proof)
    std::FILE *sm_trace_ = nullptr;
    double sm_phi_ = 0, sm_newest_ = 0, sm_dpred_ms_ = 8.0, sm_margin_ms_ = 0;
    std::uint64_t sm_snap_log_ = 0;
    static Mat4 sm_mat(const smooth::M3 &R, const double *t) {   // column-major 4x4 of p' = R p + t
        Mat4 r = identity();
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) r.m[j * 4 + i] = static_cast<float>(R.m[i * 3 + j]);
        if (t) r.m[12] = static_cast<float>(t[0]), r.m[13] = static_cast<float>(t[1]), r.m[14] = static_cast<float>(t[2]);
        return r;
    }
    // Once per display frame, before the eye matrices are built. t_display_ns: the predicted display time in the steady clock (ns). Sets sm_active_ / sm_D_ / sm_Drot_.
    void smooth_frame(double t_display_ns) {
        sm_active_ = false, sm_own_pose_ = false, sm_D_ = sm_Drot_ = sm_Down_ = sm_Dsh_ = sm_Dtr_ = identity();
        sm_lock_ = false, sm_Dlock_ = identity();
        { static bool said = false; if (!said && !flat_) { said = true; std::fprintf(stderr, "[skyo-smooth] cockpit with the horizon / pitch lock (first person, VR): %s (SKYO_VR_SMOOTH_LOCK; 0 = as before)\n", smooth::lock_turn_on() ? "ON: turned at the world's smoothed sample time" : "off: turned by the newest game field"); } }
        if (!smooth::available()) return;
        const int mode = smooth::mode_atomic().load();
        {   // SKYO_VR_SMOOTH_OUTSIDE: log the switch at the start and at every change (Shift + F6)
            const int o = smooth::outside_on() ? 1 : 0;
            if (o != sm_outside_last_) {
                std::fprintf(stderr, "[skyo-smooth] outside views (chase and the others, modes 0 / 1 / 3): %s (SKYO_VR_SMOOTH_OUTSIDE; Shift + F6 toggles)%s\n", o ? "ON: world by the interpolated camera, own aircraft by its own pose, shadow by its horizontal move" : "OFF", sm_outside_last_ < 0 ? " at start" : "");
                sm_outside_last_ = o;
            }
        }
        if (mode != sm_last_mode_) {
            std::fprintf(stderr, "[skyo-smooth] mode %s (%d)%s\n", mode == 0 ? "OFF" : mode == 1 ? "INTERPOLATE (the world one field plus the margin behind the render time)" : "EXTRAPOLATE (the world at the display time, predicted from the last two fields)", mode,
                         sm_last_mode_ < 0 ? " at start" : "");
            if (mode != 0) std::fprintf(stderr, "[skyo-smooth]   margin %.1f ms (SKYO_VR_SMOOTH_MARGIN_MS), own-aircraft rule: the runtime's draw-source tag %s (SKYO_VR_SMOOTH_OWN=none turns it off), toggle: key F6, gamepad L3 + D-pad up (first person)\n", sm_cfg_.margin_ms, smooth::own_enabled() ? "ON" : "OFF");
            sm_last_mode_ = mode;
        }
        if (mode == 0 || !mesh_ || stale_) return;
        ++sm_st_.frames;
        smooth::Config cfg = sm_cfg_;
        if (smooth::adapt_on()) {   // the margin follows the arrival jitter measured by the history (never below SKYO_VR_SMOOTH_MARGIN_MS)
            static const double cap = smooth::env_d("SKYO_VR_SMOOTH_MARGIN_MAX_MS", 12.0);
            cfg.margin_ms = std::min(std::max(sm_cfg_.margin_ms, 2.5 * smooth::history().jitter_ms()), std::max(cap, sm_cfg_.margin_ms));
        }
        sm_margin_ms_ = cfg.margin_ms;
        cfg.lead_ms = std::max(0.0, sm_dpred_ms_);   // the runtime's own horizon: the world sample is taken relative to the render time (= display time - lead)
        smooth::Result r = smooth::solve(smooth::history(), mode, mesh_->field, t_display_ns, cfg);
        if (r.why == 1) return;
        if (!r.why && r.active && smooth::own_enabled() && (mesh_->mode != 2 ? true : smooth::show_plane_on()) && mesh_->st.own_prims == 0) r.active = false, r.reason = smooth::kSnapNoOwn;   // the rule finds nothing during a crash although the mode stays 2 (outside views: the aircraft is always drawn): no smoothing then
        if (r.hit) ++sm_st_.hits;
        if (r.why) {   // not an eligible view / no data for the mesh: as before, not a snap
            ++sm_st_.inactive;
            if (sm_prev_active_ != 3 && mesh_->mode != 2 && mesh_->mode <= 3 && smooth::outside_active() && mesh_->flight) { sm_prev_active_ = 3; if (sm_snap_lines_++ < 400) std::fprintf(stderr, "[skyo-smooth] field %llu: newest field shown unchanged (no pose data for the mesh, camera mode %u)\n", static_cast<unsigned long long>(mesh_->field), mesh_->mode); }
            else if (!mesh_->flight && sm_prev_active_ != 4) { sm_prev_active_ = 4; if (sm_snap_lines_++ < 400) std::fprintf(stderr, "[skyo-smooth] field %llu: newest field shown unchanged (not flight: pause / menu / hand-over)\n", static_cast<unsigned long long>(mesh_->field)); }
            return;
        }
        sm_phi_ = r.phi, sm_newest_ = r.newest;
        if (!r.active) {
            ++sm_st_.snaps;
            for (int b = 0; b < 12; ++b) if (r.reason & (1u << b)) ++sm_st_.reasons[b];
            if (sm_prev_active_ != 0 || r.reason != sm_last_reason_) {   // one line per run of snaps (and per change of reason)
                sm_prev_active_ = 0, sm_last_reason_ = r.reason;
                if (sm_snap_lines_++ < 400) {
                    char rs[200] = "";
                    for (int b = 0; b < 12; ++b) if (r.reason & (1u << b)) { char t[64]; std::snprintf(t, sizeof t, " %s", smooth::snap_name(1u << b)); std::strncat(rs, t, sizeof rs - std::strlen(rs) - 1); }
                    std::fprintf(stderr, "[skyo-smooth] field %llu (newest %.0f, sample %.2f, camera mode %u): newest field shown unchanged, reason:%s\n", static_cast<unsigned long long>(mesh_->field), r.newest, r.phi, mesh_->mode, r.reason ? rs : " (no data at the sample time)");
                }
            }
            return;
        }
        sm_prev_active_ = 1;
        ++sm_st_.active;
        const double lag = r.newest - r.phi;
        sm_st_.phi_lag_sum += lag, sm_st_.phi_lag_max = std::max(sm_st_.phi_lag_max, lag);
        sm_D_ = sm_mat(r.R, r.t);
        sm_Drot_ = sm_mat(r.R, nullptr);
        if (r.own_pose) sm_Down_ = sm_mat(r.Rown, r.town), sm_Dsh_ = sm_mat(r.R, r.tsh), sm_Dtr_ = sm_mat(r.R, r.ttr), sm_own_pose_ = true;
        if (r.lock_pose && !flat_) sm_Dlock_ = sm_mat(r.Rlock, nullptr), sm_lock_ = true;   // B303
        sm_active_ = true;
    }
    void print_smooth_stats() {
        if (!smooth::available()) return;
        const int mode = smooth::mode_atomic().load();
        const smooth::Stats &s = sm_st_;
        if (mode != 0 || s.frames) {
            char rs[256] = "";
            for (int b = 0; b < 12; ++b) if (s.reasons[b]) { char t[64]; std::snprintf(t, sizeof t, " %s x%u", smooth::snap_name(1u << b), s.reasons[b]); std::strncat(rs, t, sizeof rs - std::strlen(rs) - 1); }
            std::fprintf(stderr, "[skyo-smooth] mode %d | display frames %u: corrected %u, snaps %u (%s), not first person / no data %u | margin hits (sample time without data) %u | sample %.2f fields behind the newest field (max %.2f), newest field %.0f, sample field %.2f | history pushed %llu, clock resyncs %llu | own prims in the newest mesh %u (+ attached %u, shadow %u, trails %u) | margin %.1f ms%s (arrival jitter rms %.1f ms)\n",
                         mode, s.frames, s.active, s.snaps, s.snaps ? rs + 1 : "none", s.inactive, s.hits, s.active ? s.phi_lag_sum / s.active : 0.0, s.phi_lag_max, sm_newest_, sm_phi_, static_cast<unsigned long long>(smooth::history().pushed()),
                         static_cast<unsigned long long>(smooth::history().resyncs()), mesh_ ? mesh_->st.own_prims : 0u, mesh_ ? mesh_->st.attached_prims : 0u, mesh_ ? mesh_->st.shadow_prims : 0u, mesh_ ? mesh_->st.trail_prims : 0u, sm_margin_ms_, smooth::adapt_on() ? " ADAPTIVE" : "", smooth::history().jitter_ms());
        }
        sm_st_ = smooth::Stats{};
    }

    Percentiles lat_ms_, begin_ms_, end_ms_, locate_ms_, acq_ms_, rel_ms_, hole_pct_, dpred_ms_, steer_pub_ms_;
    std::uint32_t uses_hist_[9] = {};     // display frames one mesh was shown for (index = count, 8 = 8 or more), this second
    std::uint32_t uses_total_hist_[9] = {};
    std::uint32_t hole_over1_ = 0, hole_over5_ = 0;
    double cov_sum_ = 0, cov_max_ = 0;
    std::uint32_t cov_n_ = 0;
    std::uint64_t frames_total_ = 0, meshes_total_ = 0;
    float fov_h_ = 0, fov_v_ = 0;
    double dpred_ema_ms_ = 0;
    bool dpred_measured_ = false, fallback_logged_ = false;
    float head_yaw_deg_ = 0, head_pitch_deg_ = 0;   // the pose used for the last frame (yaw + = right), for the log

    // The game's clip must cover both eyes plus a margin: total angles in degrees (docs\SLICE_STEP2.md). Published to the EE thread.
    void publish_game_fov(float half_h_deg, float half_v_deg) {
        const float margin = static_cast<float>(env_num("SKYO_VR_GAMEFOV_MARGIN_DEG", 20.0));
        const float margin_v = static_cast<float>(env_num("SKYO_VR_GAMEFOV_MARGIN_V_DEG", margin));   // flat (skyo_flat4b): a separate margin for top and bottom; unset = as the sides
        float th = 2 * (half_h_deg + margin), tv = 2 * (half_v_deg + margin_v);
        if (const char *e = env("SKYO_VR_GAMEFOV_DEG")) {   // total horizontal angle [, total vertical angle]
            float h = 0, v = 0;
            const int n = std::sscanf(e, "%f,%f", &h, &v);
            if (n >= 1 && h > 1) {
                const float ratio = tv / std::max(th, 1.0f);
                th = h;
                tv = n >= 2 && v > 1 ? v : h * ratio;
            }
        }
        if (std::fabs(th - fov_h_) > 0.05f || std::fabs(tv - fov_v_) > 0.05f) {
            fov_h_ = th, fov_v_ = tv;
            g.game_fov_h = th, g.game_fov_v = tv;
            std::fprintf(stderr, "[skyo-vr] game FOV wanted: %.1f x %.1f deg total (headset larger eye %.1f x %.1f deg half-angles + %.0f deg margin each side%s); the runtime caps it at the GS coordinate range\n", th, tv, half_h_deg, half_v_deg,
                         margin, env("SKYO_VR_GAMEFOV_DEG") ? "; SKYO_VR_GAMEFOV_DEG overrides" : "");
        }
    }
    void publish_head(const Q4 &q, const float omega[3], float ref_yaw, float lead_ms) {
        ps2::blk::Lock<std::mutex> l(g.steer_m, "g.steer_m");
        HeadSample &h = g.head;
        h.still = sc_on_ && sc_cv_still_ && sc_cv_m0_ok_;   // B131: the still crash view turns the steering by D^T
        std::memcpy(h.still_dt, sc_still_dt_, sizeof h.still_dt);
        h.valid = true, h.q = q, h.omega[0] = omega[0], h.omega[1] = omega[1], h.omega[2] = omega[2], h.host_ns = now_ns(), h.ref_yaw = ref_yaw, h.lead_ms = lead_ms;
    }
    // share of the eye's pixels whose view ray leaves the area the game drew around its steered camera (clip frustum), 16 x 16 samples
    double uncovered_fraction(const Mat4 &eye_from_mesh, const XrFovf &fov) const {
        if (!mesh_ || stale_) return 0.0;
        const int n = 16;
        const float tl = std::tan(fov.angleLeft), tr = std::tan(fov.angleRight), tu = std::tan(fov.angleUp), td = std::tan(fov.angleDown);
        int out = 0;
        for (int j = 0; j < n; ++j) {
            const float ty = td + (tu - td) * (static_cast<float>(j) + 0.5f) / n;
            for (int i = 0; i < n; ++i) {
                const float d[3] = {tl + (tr - tl) * (static_cast<float>(i) + 0.5f) / n, ty, -1.0f};
                float m[3];
                for (int k = 0; k < 3; ++k) m[k] = eye_from_mesh.m[k * 4 + 0] * d[0] + eye_from_mesh.m[k * 4 + 1] * d[1] + eye_from_mesh.m[k * 4 + 2] * d[2];   // R^T d
                const float f = -m[2];
                if (!(f > 1e-4f && std::fabs(m[0]) <= mesh_->tan_w * f && std::fabs(m[1]) <= mesh_->tan_h * f)) ++out;
            }
        }
        return static_cast<double>(out) / (n * n);
    }
    void note_hole(double both_eyes_mean) {
        const double pct = both_eyes_mean * 100.0;
        hole_pct_.add(pct);
        if (pct > 1.0) ++hole_over1_;
        if (pct > 5.0) ++hole_over5_;
    }
    // bookkeeping when a frame is drawn with the current mesh
    void note_mesh_used(double extra_latency_ms) {
        if (!mesh_) return;
        if (mesh_uses_ == 0 && mesh_->t_write_ns) lat_ms_.add(static_cast<double>(now_ns() - static_cast<std::int64_t>(mesh_->t_write_ns)) / 1e6 + extra_latency_ms);
        ++mesh_uses_;
        ++frames_total_;
    }
    void note_mesh_retired() {
        if (!mesh_ || mesh_uses_ == 0) return;
        const std::uint64_t u = std::min<std::uint64_t>(mesh_uses_, 8);
        ++uses_hist_[u], ++uses_total_hist_[u], ++meshes_total_;
    }

    void print_stats(bool force = false) {
        const auto now = Clock::now();
        if (!force && ms_between(stat_time_, now) < 1000.0) return;
        const double dt = ms_between(stat_time_, now) / 1000.0;
        stat_time_ = now;
        const std::uint64_t fields = g.fields_submitted.load(), meshes = g.meshes_built.load(), fb = g.feedback_dropped.load(), dropped = g.fields_dropped_unbuilt.load();
        const std::uint64_t submit_ns = g.submit_ns_sum.load(), build_ns = g.build_ns_sum.load(), records = g.records_received.load(), trecv = g.textures_received.load();
        const double df = static_cast<double>(fields - last_fields_), dm = static_cast<double>(meshes - last_meshes_);
        const std::string pf_suffix = pf_line_suffix(dt) + dyn_line_suffix();   // B175, B178
        std::fprintf(stderr,
                     "[skyo-vr] t=%.0fs xr %.1f fps of %.1f Hz (frame ms mean %.2f p95 %.2f max %.2f; wait %.2f; record %.2f max %.2f; fence %.2f) | fields/s %.1f meshes/s %.1f unbuilt-drops %llu | mesh age in fields mean %.1f max %.0f"
                     " | prims/field %.0f (3D %u, sky %u; feedback dropped %.1f/field) draws %u+%u verts %u | textures: received %llu (+%llu), uploads/s %u, on GPU %zu (%.0f MB), missing-texture draws %u"
                     " | submit mean %.3f ms, build mean %.2f ms%s\n",
                     ms_between(start_time_, now) / 1000.0, frames_ / dt, static_cast<double>(display_hz_), frame_ms_.mean(), frame_ms_.pct(0.95), frame_ms_.max(), wait_ms_.mean(), record_ms_.mean(), record_ms_.max(), fence_ms_.mean(), df / dt, dm / dt,
                     static_cast<unsigned long long>(dropped - last_dropped_), age_fields_.mean(), age_fields_.max(), df > 0 ? static_cast<double>(records - last_records_) / df : 0.0,
                     mesh_ ? mesh_->st.prims : 0, mesh_ ? mesh_->st.sky_prims : 0, df > 0 ? static_cast<double>(fb - last_fb_) / df : 0.0, mesh_ ? static_cast<unsigned>(mesh_->world.size()) : 0u,
                     mesh_ ? static_cast<unsigned>(mesh_->sky.size()) : 0u, mesh_ ? static_cast<unsigned>(mesh_->verts.size()) : 0u, static_cast<unsigned long long>(trecv),
                     static_cast<unsigned long long>(trecv - last_tex_recv_), uploads_this_second_, tex_.size(), static_cast<double>(tex_bytes_) / 1048576.0, missing_tex_draws_,
                     df > 0 ? static_cast<double>(submit_ns - last_submit_ns_) / df / 1e6 : 0.0, dm > 0 ? static_cast<double>(build_ns - last_build_ns_) / dm / 1e6 : 0.0, pf_suffix.c_str());
        pf_print_gpu();   // B175
        if (mesh_)
            std::fprintf(stderr, "[skyo-vr]   last mesh field %llu: records %u, drawn %u, skipped: path!=1 %u, non-triangle %u, FST %u, flat %u, bad Q %u, never %u%s\n", static_cast<unsigned long long>(mesh_->field), mesh_->st.recs, mesh_->st.prims,
                         mesh_->st.not_path1, mesh_->st.not_triangle, mesh_->st.fst, mesh_->st.flat, mesh_->st.bad_q, mesh_->st.never, mesh_->st.no_cam ? " (no camera words: default projection)" : "");
        {
            const std::uint64_t fs_ = g.flat_sat_sum.load(), fo_ = g.flat_other_sum.load(), nk_ = g.near_kept_sum.load();
            const double dmm = dm > 0 ? dm : 1.0;
            std::fprintf(stderr, "[skyo-vr]   flat skips per mesh this second: saturated depth (Z>=0xFFFF00) %.1f, constant Z and Q %.1f; kept with a saturated vertex %.1f (SKYO_VR_NEAR_KEEP=%d) | xr frames: not rendered (shouldRender 0) %u, session not focused %u, session not running %u ms\n",
                         static_cast<double>(fs_ - last_flat_sat_) / dmm, static_cast<double>(fo_ - last_flat_other_) / dmm, static_cast<double>(nk_ - last_near_kept_) / dmm, near_keep_on() ? 1 : 0, noshow_frames_, unfocused_frames_, notrunning_ms_);
            last_flat_sat_ = fs_, last_flat_other_ = fo_, last_near_kept_ = nk_;
            noshow_frames_ = unfocused_frames_ = notrunning_ms_ = 0;
        }
        print_steer_stats();
        print_smooth_stats();
        print_hud_stats();
        print_cockpit_stats();
        print_dash_stats();
        print_far_stats();
        last_fields_ = fields, last_meshes_ = meshes, last_fb_ = fb, last_dropped_ = dropped, last_submit_ns_ = submit_ns, last_build_ns_ = build_ns, last_records_ = records, last_tex_recv_ = trecv;
        frame_ms_.clear(), wait_ms_.clear(), record_ms_.clear(), fence_ms_.clear(), age_fields_.clear();
        lat_ms_.clear(), begin_ms_.clear(), end_ms_.clear(), locate_ms_.clear(), acq_ms_.clear(), rel_ms_.clear(), hole_pct_.clear(), dpred_ms_.clear(), steer_pub_ms_.clear();
        std::memset(uses_hist_, 0, sizeof uses_hist_);
        hole_over1_ = hole_over5_ = 0, cov_sum_ = cov_max_ = 0, cov_n_ = 0;
        frames_ = 0, mesh_swaps_ = 0, missing_tex_draws_ = 0, uploads_this_second_ = 0;
    }

    void print_steer_stats() {
        Shared::SteerStats st;
        {
            ps2::blk::Lock<std::mutex> l(g.steer_m, "g.steer_m");
            st = g.steer_st;
            auto &r = g.steer_st;
            r.fields = r.on = r.stale = r.not_fp = 0, r.sum_abs_a = r.sum_abs_b = 0, r.max_abs_a = r.max_abs_b = 0;
        }
        const float rd = 57.29578f;
        const double n = std::max<std::uint32_t>(st.fields, 1u);
        if (!steer_enabled()) {
            std::fprintf(stderr, "[skyo-vr]   steer: OFF (SKYO_VR_STEER=0, step-1 behaviour) | head now yaw %.1f (+ right) pitch %.1f deg | NOT COVERED by the game's clip (eye pixels, 2 eyes): mean %.2f%% p95 %.2f%% max %.2f%%, frames >1%% %u, >5%% %u of %zu\n",
                         head_yaw_deg_, head_pitch_deg_, hole_pct_.mean(), hole_pct_.pct(0.95), hole_pct_.max(), hole_over1_, hole_over5_, hole_pct_.v.size());
        } else {
            std::fprintf(stderr,
                         "[skyo-vr]   steer: on %u/%u fields (stale head %u, not first person %u; camera mode %u) | words yaw mean|max %.1f|%.1f deg, pitch %.1f|%.1f (last yaw word %.1f pitch word %.1f deg; head sample age %.1f ms)"
                         " | head now yaw %.1f (+ right) pitch %.1f deg | lead asked %.0f ms (runtime's own horizon %.1f ms%s), write->first draw mean %.1f max %.1f ms"
                         " | game clip %.0f x %.0f px = half-angles %.1f x %.1f deg (GS range cap %.1f x %.1f deg%s%s), game FOV asked %.1f x %.1f total | projection fx %.1f fy %.1f"
                         " | NOT COVERED by the game's clip (eye pixels, 2 eyes): mean %.2f%% p95 %.2f%% max %.2f%%, frames >1%% %u, >5%% %u of %zu\n",
                         st.on, st.fields, st.stale, st.not_fp, st.mode, st.sum_abs_a / n * rd, st.max_abs_a * rd, st.sum_abs_b / n * rd, st.max_abs_b * rd, st.last_a * rd, st.last_b * rd, st.last_age_ms,
                         head_yaw_deg_, head_pitch_deg_, static_cast<double>(lead_total_ms()), dpred_ema_ms_, offscreen_ ? " n/a offscreen" : dpred_measured_ ? " measured" : " ASSUMED", lat_ms_.mean(), lat_ms_.max(), st.last_w, st.last_h,
                         st.half_h_deg, st.half_v_deg, st.cap_h_deg, st.cap_v_deg, st.capped_h ? ", H CAPPED" : "", st.capped_v ? ", V CAPPED" : "", fov_h_, fov_v_, mesh_ ? mesh_->fx : 0.0f, mesh_ ? mesh_->fy : 0.0f,
                         hole_pct_.mean(), hole_pct_.pct(0.95), hole_pct_.max(), hole_over1_, hole_over5_, hole_pct_.v.size());
        }
        if (cov_n_) std::fprintf(stderr, "[skyo-vr]   image check (offscreen): eye pixels still at the clear colour (sky or hole) mean %.2f%% max %.2f%% over %u read-backs\n", cov_sum_ / cov_n_ * 100.0, cov_max_ * 100.0, cov_n_);
        std::fprintf(stderr, "[skyo-vr]   cadence: display frames per mesh 1:%u 2:%u 3:%u 4:%u 5:%u 6:%u 7:%u 8+:%u (this second) | XR calls ms mean/max: begin %.2f/%.2f locate %.2f/%.2f acquire+wait-image %.2f/%.2f release %.2f/%.2f end %.2f/%.2f wait %.2f/%.2f\n",
                     uses_hist_[1], uses_hist_[2], uses_hist_[3], uses_hist_[4], uses_hist_[5], uses_hist_[6], uses_hist_[7], uses_hist_[8], begin_ms_.mean(), begin_ms_.max(), locate_ms_.mean(), locate_ms_.max(),
                     acq_ms_.mean(), acq_ms_.max(), rel_ms_.mean(), rel_ms_.max(), end_ms_.mean(), end_ms_.max(), wait_ms_.mean(), wait_ms_.max());
    }

    // ---- B127 (SKYO_VR_TEX_EVICT, SKYO_VR_TEX_CAP_MB, SKYO_VR_TEX_HOST_MB, SKYO_VR_TEX_IDLE_S, SKYO_VR_TEX_LOG_S): reclaimable game-texture memory.
    // Up to B126 a game texture stayed on the GPU for good and past the 3 GB cap new textures were dropped (draws showed white: tester log 2026-12-21, about 33 min in).
    // Now: (1) every game texture that is uploaded also keeps its pixels on the host (host_tex_, least-recently-used trimmed at SKYO_VR_TEX_HOST_MB; the game sends each texture once, by content hash, so
    // a texture thrown away from both places can not be made again); (2) when the game textures on the GPU pass their budget (the cap minus the permanent ones: far land, far objects, white, movie) the least
    // recently drawn ones that were not drawn for SKYO_VR_TEX_IDLE_S s are freed down to 80% (the image, its view, its range of the block, its descriptor set goes to a free list; the GPU is idle: begin_cmd has
    // waited the frame fence, nothing was recorded yet); (3) a draw (or the scan of a new mesh) that finds a freed texture in host_tex_ queues it and feed() uploads it again before the draws are recorded.
    // SKYO_VR_TEX_EVICT=0 = as B126 (no host copies, drop at the cap). With texture packs active a freed entry is first taken out of the pack manager (tp_.forget) and registered again when it is made again.
    struct TexMemCfg { bool init = false, evict = true, logged = false; double cap_mb = 3072, host_mb = 0, host_auto_mb = 1536, idle_s = 3, log_s = 0, min_mb = 128; } tm_;
    struct HostTex { PendingTexture t; std::uint64_t last = 0; };
    std::unordered_map<std::uint64_t, HostTex> host_tex_;
    std::uint64_t host_bytes_ = 0, tex_now_ms_ = 0, tex_log_next_ms_ = 60000, tex_log_prev_ms_ = 0;
    std::vector<std::uint64_t> reup_;
    std::unordered_map<std::uint64_t, bool> reup_set_;
    VkDeviceSize evictable_bytes_ = 0;
    std::uint64_t ev_n_ = 0, ev_bytes_ = 0, reup_n_ = 0, lost_n_ = 0, defer_n_ = 0, drop_n_ = 0, miss_all_ = 0, ev_miss_ = 0, host_trim_n_ = 0;
    std::uint64_t w_up_n_ = 0, w_up_b_ = 0, w_ev_n_ = 0, w_ev_b_ = 0, w_reup_ = 0, w_lost_ = 0, w_defer_ = 0, w_drop_ = 0, w_miss_ = 0;
    unsigned tex_log_lines_ = 0;
    bool ev_first_logged_ = false, lost_logged_ = false;
    void tex_cfg_init() {
        tm_.init = true;
        tm_.cap_mb = std::max(64.0, env_num("SKYO_VR_TEX_CAP_MB", 3072));
        tm_.evict = env_num("SKYO_VR_TEX_EVICT", 1) != 0;
        tm_.host_mb = env_num("SKYO_VR_TEX_HOST_MB", 0);   // B128: 0 = auto (never smaller than the game-texture GPU budget: max(1536, cap - permanent)); > 0 = that many MB; < 0 = no host copies
        tm_.idle_s = std::max(0.0, env_num("SKYO_VR_TEX_IDLE_S", 3));
        tm_.log_s = std::max(0.0, env_num("SKYO_VR_TEX_LOG_S", 0));
        tm_.min_mb = std::max(8.0, env_num("SKYO_VR_TEX_MIN_MB", 128));   // test switch: the smallest budget of the evictable game textures
        if (tm_.log_s > 0) tex_log_next_ms_ = static_cast<std::uint64_t>(tm_.log_s * 1000.0);
    }
    std::uint64_t host_budget_bytes() const {   // B128: the host copies must be able to hold every texture the GPU may free, or a freed texture whose copy was trimmed is lost (draws white)
        if (tm_.host_mb != 0) return tm_.host_mb < 0 ? 0 : static_cast<std::uint64_t>(tm_.host_mb * 1048576.0);
        return std::max(static_cast<std::uint64_t>(tm_.host_auto_mb * 1048576.0), static_cast<std::uint64_t>(tex_budget()));
    }
    bool tex_evict_on() const { return tm_.init && tm_.evict && tp_inited_; }
    VkDeviceSize tex_budget() const {   // what the evictable game textures may take: the cap minus the permanent ones (at least 128 MB)
        const VkDeviceSize cap = static_cast<VkDeviceSize>(tm_.cap_mb * 1048576.0), perm = tex_bytes_ > evictable_bytes_ ? tex_bytes_ - evictable_bytes_ : 0;
        const VkDeviceSize mn = static_cast<VkDeviceSize>(tm_.min_mb * 1048576.0);
        return cap > perm + mn ? cap - perm : mn;
    }
    std::unordered_map<std::uint64_t, GpuTex>::iterator tex_find(std::uint64_t h) {   // a draw's lookup: stamps the use; a freed texture with a host copy is queued for upload
        auto it = tex_.find(h);
        if (it != tex_.end()) it->second.last_used = tex_now_ms_;
        else tex_need(h);
        return it;
    }
    bool tex_have(std::uint64_t h) { return tex_find(h) != tex_.end(); }
    void tex_need(std::uint64_t h) {
        if (host_tex_.empty() || !host_tex_.count(h)) return;
        if (reup_set_.emplace(h, true).second) reup_.push_back(h);
    }
    void tex_miss_draw(std::uint64_t h) { ++missing_tex_draws_, ++miss_all_; if (host_tex_.count(h)) ++ev_miss_; }
    void host_put(PendingTexture &&t) {
        if (host_budget_bytes() == 0 || t.px.empty()) return;
        const std::uint64_t h = t.hash, bytes = static_cast<std::uint64_t>(t.px.size()) * 4;
        auto it = host_tex_.find(h);
        if (it != host_tex_.end()) { host_bytes_ -= static_cast<std::uint64_t>(it->second.t.px.size()) * 4; host_tex_.erase(it); }
        host_bytes_ += bytes;
        HostTex &e = host_tex_[h];
        e.last = tex_now_ms_, e.t = std::move(t);
        if (host_bytes_ > host_budget_bytes()) host_trim();
    }
    void host_trim() {   // the oldest uses first (a texture on the GPU counts by its last draw), down to 85% of the budget
        const std::uint64_t budget = host_budget_bytes(), target = budget / 100 * 85;
        std::vector<std::pair<std::uint64_t, std::uint64_t>> c;
        c.reserve(host_tex_.size());
        for (const auto &kv : host_tex_) {
            const auto g = tex_.find(kv.first);
            c.emplace_back(g != tex_.end() ? g->second.last_used : kv.second.last, kv.first);
        }
        std::sort(c.begin(), c.end());
        for (const auto &x : c) {
            if (host_bytes_ <= target) break;
            if (reup_set_.count(x.second)) continue;
            auto it = host_tex_.find(x.second);
            host_bytes_ -= static_cast<std::uint64_t>(it->second.t.px.size()) * 4;
            host_tex_.erase(it);
            ++host_trim_n_;
        }
    }
    void tex_evict_one(std::unordered_map<std::uint64_t, GpuTex>::iterator it) {
        GpuTex &g = it->second;
        tp_.forget(&g, it->first);
        if (g.view) vkDestroyImageView(dev_, g.view, nullptr);
        if (g.image) vkDestroyImage(dev_, g.image, nullptr);
        free_block_range(g.blk, g.boff, g.bsize);
        if (g.set) free_sets_.push_back(g.set);
        tex_bytes_ -= g.bsize, evictable_bytes_ -= g.bsize, ev_bytes_ += g.bsize, ++ev_n_;
        if (!host_tex_.count(it->first)) { ++lost_n_; if (!lost_logged_) lost_logged_ = true, std::fprintf(stderr, "[skyo-vr] texture memory: a texture was freed that has no host copy any more (the host copies passed their budget of %.0f MB): if the game draws it again it shows white (raise SKYO_VR_TEX_HOST_MB)\n", static_cast<double>(host_budget_bytes()) / 1048576.0); }
        else host_tex_[it->first].last = g.last_used;
        tex_.erase(it);
    }
    void tex_evict_pass() {   // called from feed() with the GPU idle
        const VkDeviceSize budget = tex_budget();
        if (evictable_bytes_ <= budget) return;
        const std::uint64_t idle_ms = static_cast<std::uint64_t>(tm_.idle_s * 1000.0);
        std::vector<std::pair<std::uint64_t, std::uint64_t>> c;
        for (const auto &kv : tex_) if (kv.second.evictable && tex_now_ms_ >= kv.second.last_used + idle_ms) c.emplace_back(kv.second.last_used, kv.first);
        std::sort(c.begin(), c.end());
        const VkDeviceSize target = budget / 10 * 8;
        if (!ev_first_logged_) {
            ev_first_logged_ = true;
            std::fprintf(stderr, "[skyo-vr] texture memory: the game textures on the GPU (%.0f MB) passed their budget (%.0f MB = cap %.0f MB minus %.0f MB permanent): freeing the least recently drawn ones down to %.0f MB; they are made again from their host copies when a draw needs them (SKYO_VR_TEX_EVICT=0 = off)\n",
                         static_cast<double>(evictable_bytes_) / 1048576.0, static_cast<double>(budget) / 1048576.0, tm_.cap_mb, static_cast<double>(tex_bytes_ - evictable_bytes_) / 1048576.0, static_cast<double>(target) / 1048576.0);
        }
        for (const auto &x : c) {
            if (evictable_bytes_ <= target) break;
            const auto it = tex_.find(x.second);
            if (it != tex_.end()) tex_evict_one(it);
        }
        for (std::uint32_t i = 0, kept = 0; i < blocks_.size(); ++i) {   // whole blocks that are free again go back to the driver (one empty block stays for the next textures)
            Block &b = blocks_[i];
            if (!b.mem || b.freel.size() != 1 || b.freel.begin()->first != 0 || b.freel.begin()->second != b.size) continue;
            if (kept++ == 0) continue;
            vkFreeMemory(dev_, b.mem, nullptr);
            b.mem = VK_NULL_HANDLE, b.freel.clear();
        }
    }
    void tex_prescan(const Mesh &m) {   // a new mesh: stamp the textures it draws, queue the freed ones that have a host copy
        const std::vector<Draw> *ls[] = {&m.sky, &m.world, &m.flare, &m.stars, &m.panel, &m.land_game, &m.wash_game, &m.banner, &m.popup, &m.pause_ui, &m.pause_dim};
        for (const std::vector<Draw> *l : ls) {
            std::uint64_t last = 0;
            for (const Draw &d : *l) {
                if (!d.key.tme || !d.key.tex || d.key.tex == last) continue;
                last = d.key.tex;
                tex_find(last);
            }
        }
    }
    void tex_log_tick() {
        if (!tm_.init || tex_now_ms_ < tex_log_next_ms_) return;
        const double secs = tm_.log_s > 0 ? tm_.log_s : (tex_log_lines_ < 10 ? 60.0 : 600.0);   // by default: every 60 s for ten lines, then every 10 minutes (the player log thinner keeps lines that repeat 30 times or less)
        const double since = static_cast<double>(tex_now_ms_ - tex_log_prev_ms_) / 1000.0;   // B128: the window the counters cover (it used to print the NEXT interval)
        tex_log_prev_ms_ = tex_now_ms_;
        tex_log_next_ms_ = tex_now_ms_ + static_cast<std::uint64_t>(secs * 1000.0);
        ++tex_log_lines_;
        const double mb = 1048576.0, perm = static_cast<double>(tex_bytes_ - evictable_bytes_) / mb;
        std::fprintf(stderr, "[skyo-vr] texture memory at %.0f s: GPU %.0f MB in use (game textures %.0f MB in %zu entries incl. permanent, permanent %.0f MB) of cap %.0f MB | host copies %.0f MB (%zu) of %.0f MB | %s | since the last line (%.0f s): received %llu (%.0f MB), freed %llu (%.0f MB), made again %llu, lost %llu, held back %llu, dropped at the cap %llu, missing-texture draws %llu | since start: freed %llu (%.0f MB), made again %llu, lost %llu, trimmed host copies %llu, missing-texture draws of freed textures %llu\n",
                     static_cast<double>(tex_now_ms_) / 1000.0, static_cast<double>(tex_bytes_) / mb, static_cast<double>(evictable_bytes_) / mb, tex_.size(), perm, tm_.cap_mb, static_cast<double>(host_bytes_) / mb, host_tex_.size(), static_cast<double>(host_budget_bytes()) / 1048576.0,
                     tex_evict_on() ? "eviction ON" : "eviction off", since, static_cast<unsigned long long>(uploads_total_ - w_up_n_), static_cast<double>(upload_bytes_total_ - w_up_b_) / mb, static_cast<unsigned long long>(ev_n_ - w_ev_n_), static_cast<double>(ev_bytes_ - w_ev_b_) / mb,
                     static_cast<unsigned long long>(reup_n_ - w_reup_), static_cast<unsigned long long>(lost_n_ - w_lost_), static_cast<unsigned long long>(defer_n_ - w_defer_), static_cast<unsigned long long>(drop_n_ - w_drop_), static_cast<unsigned long long>(miss_all_ - w_miss_),
                     static_cast<unsigned long long>(ev_n_), static_cast<double>(ev_bytes_) / mb, static_cast<unsigned long long>(reup_n_), static_cast<unsigned long long>(lost_n_), static_cast<unsigned long long>(host_trim_n_), static_cast<unsigned long long>(ev_miss_));
        w_up_n_ = uploads_total_, w_up_b_ = upload_bytes_total_, w_ev_n_ = ev_n_, w_ev_b_ = ev_bytes_, w_reup_ = reup_n_, w_lost_ = lost_n_, w_defer_ = defer_n_, w_drop_ = drop_n_, w_miss_ = miss_all_;
    }

    void tp_init() {   // texture packs (vr_texpack.h): once, on the first frame (the device, the descriptor pools and the staging buffer exist)
        tp_inited_ = true;
        texpack::Env e;
        e.dev = dev_;
        e.mem_type = [this](std::uint32_t bits, VkMemoryPropertyFlags f) { return mem_type(bits, f); };
        e.alloc_set = [this]() { return alloc_tex_set(); };
        VkPhysicalDeviceProperties pr{};
        vkGetPhysicalDeviceProperties(gpu_, &pr);
        e.max_allocs = pr.limits.maxMemoryAllocationCount;
        bool ok = bc_ok_;
        if (ok) {
            VkFormatProperties fp{};
            vkGetPhysicalDeviceFormatProperties(gpu_, VK_FORMAT_BC7_UNORM_BLOCK, &fp);
            const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
            ok = (fp.optimalTilingFeatures & need) == need;
        }
        tp_.init(e, ok);
        skyo::opt::g_have_packs = tp_.active();   // B69: the menu shows TEXTURE PACKS only with packs
    }

    // Takes new textures and the newest mesh; uploads what fits (recorded into cmd_, which is already begun).
    void feed(bool &changed) {
        if (!tm_.init) tex_cfg_init();
        tex_now_ms_ = static_cast<std::uint64_t>(ms_between(start_time_, Clock::now()));
        bool mesh_adopted = false;
        ovl_apply_changes();   // B69: the PC OPTIONS menu's live settings
        const bool pzv_hold = !flat_ && pzv_step(changed);   // B79 (SKYO_PAUSE_OURS): the game's pause in our look (VR): the held flight picture stays while the pause is up
        const bool ovl_hold = (!flat_ && ovl_vr_hold(changed)) || pzv_hold;   // B69: the menu is open over a flight picture (VR): the picture is held
        {
            ps2::blk::Lock<std::mutex> l(g.m, "g.m");
            for (PendingTexture &t : g.textures) todo_.push_back(std::move(t));
            g.textures.clear();
            if (!ovl_hold && !pz_hold_feed() && g.latest && g.latest.get() != mesh_.get() && !(flat_ && !(g.latest->flight_known && g.latest->flight)) && !flat_skip_empty_mesh(*g.latest)) {   // flat: only flight meshes are ever drawn (the hand-over to PNR's picture is decided by the gate)
                note_mesh_retired();
                if (!flat_ && early_popup_on()) {
                    const bool prev_shown = popup_base(mesh_.get()) && !popup_hide_;
                    const bool hide = g.latest->nobuild && !prev_shown && popup_base(g.latest.get());
                    if (hide) { static int lg = 0; if (lg < 12) ++lg, std::fprintf(stderr, "[skyo-vr] PAUSE_EARLY_POPUP: field %llu: no camera build in this field and no pop-up before it: its pop-up tile is not shown (SKYO_PAUSE_EARLY_POPUP=0 = shown)\n", static_cast<unsigned long long>(g.latest->field)); }
                    popup_hide_ = hide;
                } else popup_hide_ = false;
                mesh_ = g.latest;
                mesh_time_ = g.latest_time;
                mesh_adopted = true;
                if (!flat_) ovl_vr_note(mesh_);   // B69
                if (flat_) { flat_ring_m_.push_back(mesh_); if (flat_ring_m_.size() > 16) flat_ring_m_.pop_front(); }   // the last flight meshes, for the clean picture held when flight ends
                changed = true;
                mesh_uses_ = 0;
            }
        }
        VkDeviceSize used = 0;
        if (!tp_inited_) skyo::movie::log_settings(), tp_init();   // B117: the movie switches are logged once at the start
        const bool ev = tex_evict_on();
        if (!tm_.logged) {
            tm_.logged = true;
            std::fprintf(stderr, "[skyo-vr] texture memory: cap %.0f MB (SKYO_VR_TEX_CAP_MB), eviction %s (SKYO_VR_TEX_EVICT=%d%s), host copies up to %.0f MB (SKYO_VR_TEX_HOST_MB=%.0f; 0 = auto, at least the game-texture GPU budget; the budget grows with it), a texture must be unused for %.1f s before it is freed (SKYO_VR_TEX_IDLE_S), usage line every %s (SKYO_VR_TEX_LOG_S)\n",
                         tm_.cap_mb, ev ? "ON" : "off", tm_.evict ? 1 : 0, tp_.active() ? ", texture packs active: freed entries are taken out of the pack manager" : "", static_cast<double>(host_budget_bytes()) / 1048576.0, tm_.host_mb, tm_.idle_s, tm_.log_s > 0 ? "the set interval" : "60 s for ten lines, then 10 minutes");
        }
        if (ev) {
            if (mesh_adopted && mesh_) tex_prescan(*mesh_);
            tex_evict_pass();
        }
        tp_.begin_frame(mesh_ ? mesh_->field : 0, tp_.key_vk() != 0 && (GetAsyncKeyState(tp_.key_vk()) & 0x8000) != 0 && !(sh_.key == tp_.key_vk() && sh_ready_ && (GetAsyncKeyState(VK_SHIFT) & 0x8000)));   // Shift + the same key belongs to the shadow toggle (vr_shadow.inc)
        if (!have_white_) {
            upload_texture(white_pending_, used, white_);
            have_white_ = true;
        }
        smart_upload(used);   // B80
        movie_step(used);   // B117
        plane_step(used);   // B241
        if (ev && !reup_.empty()) {   // B127: freed textures that a draw asked for, made again from their host copies
            std::size_t i = 0;
            for (; i < reup_.size(); ++i) {
                const std::uint64_t h = reup_[i];
                const auto hi = host_tex_.find(h);
                if (tex_.count(h) || hi == host_tex_.end()) { reup_set_.erase(h); continue; }
                GpuTex gt;
                if (!upload_texture(hi->second.t, used, gt)) break;   // staging full: the rest next frame
                gt.evictable = true, gt.last_used = tex_now_ms_;
                tex_[h] = gt;
                tp_.register_near(&tex_[h], h, hi->second.t.w, hi->second.t.h, hi->second.t.px);
                evictable_bytes_ += gt.bsize, ++reup_n_;
                reup_set_.erase(h);
            }
            reup_.erase(reup_.begin(), reup_.begin() + static_cast<std::ptrdiff_t>(i));
        }
        while (!todo_.empty()) {
            plane_painter_.note(todo_.front().hash, todo_.front().w, todo_.front().h, todo_.front().px);   // B241
            PendingTexture &t = todo_.front();
            if (tex_.count(t.hash)) { todo_.pop_front(); continue; }
            if (ev) {
                const VkDeviceSize bg = tex_budget();
                if (evictable_bytes_ > bg + bg / 4) {   // nothing old enough could be freed: the texture waits on the host and is uploaded when a draw asks for it
                    ++defer_n_;
                    host_put(std::move(t));
                    todo_.pop_front();
                    continue;
                }
            } else if (tex_bytes_ > static_cast<VkDeviceSize>(tm_.cap_mb * 1048576.0)) {
                ++drop_n_;
                if (!tex_cap_logged_) std::fprintf(stderr, "[skyo-vr] texture memory cap (%.0f MB) reached: new textures are dropped, draws using them show white (SKYO_VR_TEX_EVICT=1 frees old textures instead)\n", tm_.cap_mb), tex_cap_logged_ = true;
                todo_.pop_front();
                continue;
            }
            GpuTex gt;
            if (!upload_texture(t, used, gt)) break;   // staging full: the rest next frame
            gt.evictable = true, gt.last_used = tex_now_ms_, evictable_bytes_ += gt.bsize;   // (without eviction only the bookkeeping for the usage line)
            tex_[t.hash] = gt;
            tp_.register_near(&tex_[t.hash], t.hash, t.w, t.h, t.px);   // texture pack: exact key, then the crop lookup (worker thread)
            nf_note_texture(t);   // B229
            if (const char *td = env("SKYO_VR_TEX_DUMP")) {   // B14 debug: every texture up to 512x512 as hash.ppm (rgb) and hash_a.pgm (alpha)
                if (!t.px.empty() && t.w * t.h <= 512u * 512u) {
                    char nm[512];
                    std::snprintf(nm, sizeof nm, "%s/%016llx.ppm", td, static_cast<unsigned long long>(t.hash));
                    if (FILE *f = std::fopen(nm, "wb")) { std::fprintf(f, "P6\n%u %u\n255\n", t.w, t.h); for (std::uint32_t p2 : t.px) { const unsigned char c[3] = {static_cast<unsigned char>(p2 & 255), static_cast<unsigned char>((p2 >> 8) & 255), static_cast<unsigned char>((p2 >> 16) & 255)}; std::fwrite(c, 1, 3, f); } std::fclose(f); }
                    std::snprintf(nm, sizeof nm, "%s/%016llx_a.pgm", td, static_cast<unsigned long long>(t.hash));
                    if (FILE *f = std::fopen(nm, "wb")) { std::fprintf(f, "P5\n%u %u\n255\n", t.w, t.h); for (std::uint32_t p2 : t.px) { const unsigned char c = static_cast<unsigned char>(p2 >> 24); std::fwrite(&c, 1, 1, f); } std::fclose(f); }
                }
            }
            if ((farsea_requested() || sea2_capable()) && !t.px.empty()) {   // mean colour (for the far sea plane / the new sea's deep colour)
                double a[3] = {0, 0, 0};
                for (std::uint32_t p : t.px) a[0] += p & 255, a[1] += (p >> 8) & 255, a[2] += (p >> 16) & 255;
                const double n = static_cast<double>(t.px.size());
                tex_mean_[t.hash] = {static_cast<float>(a[0] / n), static_cast<float>(a[1] / n), static_cast<float>(a[2] / n)};
            }
            ++uploads_total_, ++uploads_this_second_;
            upload_bytes_total_ += static_cast<std::uint64_t>(t.w) * t.h * 4;
            if (ev) host_put(std::move(t));
            todo_.pop_front();
        }
        far_upload_step(used);   // docs\FAR_TEX.md: far textures / albedo maps, within the frame's staging space
        tp_.upload(cmd_, staging_, staging_ptr_, kStagingBytes, used);   // texture packs: BC7 images of the entries the loader thread has read, within SKYO_VR_TEXPACK_FRAME_MB
        tp_.log_stats();
        if (changed && mesh_) upload_mesh_vb();
        tex_log_tick();
    }
    void upload_mesh_vb() {
        const VkDeviceSize need = mesh_->verts.size() * sizeof(Vertex);
        if (need > vb_cap_) {   // the GPU is idle here (the frame fence has been waited): replace the buffer
            vkDeviceWaitIdle(dev_);
            vkDestroyBuffer(dev_, vb_, nullptr);
            vkFreeMemory(dev_, vb_mem_, nullptr);
            vb_cap_ = std::max<VkDeviceSize>(need * 2, vb_cap_ * 2);
            make_buffer(vb_cap_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, vb_, vb_mem_, reinterpret_cast<void **>(&vb_ptr_));
        }
        if (need) std::memcpy(vb_ptr_, mesh_->verts.data(), need);
        nn_mesh();   // B260
        ufo_upload();   // B63
        ++mesh_swaps_;
    }

    // B9: alpha-to-coverage for the game's own alpha-tested cut-outs (opaque blend, ATST >= / >): the shader turns the test into a sharpened coverage (world.frag flag bit 19)
    bool a2c_draw(const DrawKey &k, bool sky) const { return a2c_on_ && !sky && k.ate && k.tme && !k.blend && k.color_write && !k.alpha_mode && (k.atst == 5 || k.atst == 6); }

    // vp_own (SKYO_VR_SMOOTH): the matrix of the draws classified as the own aircraft (no correction D); null = the same as vp
    void record_list(const std::vector<Draw> &list, bool sky, const Mat4 &vp, const Mat4 *vp_own = nullptr, const Mat4 *vp_sh = nullptr, const Mat4 *vp_tr = nullptr, std::size_t i0 = 0, std::size_t i1 = static_cast<std::size_t>(-1), bool shadow_ok = false) {   // shadow_ok: the world list (SKYO_VR_SUN_SHADOWS: opaque prims get the sun ratio); i0 / i1: draw indices i0 .. i1-1 (SKYO_VR_LAND_OWN: the world list around the game's land)   // vp_sh: class 3 (the shadow), vp_tr: class 4 (the wing-tip trails), SKYO_VR_SMOOTH_OUTSIDE
        std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        bool cur_shd = false, need_sh = false;
        PushConstants pc{};
        std::memcpy(pc.vp, vp.m, sizeof pc.vp);
        pc.q[0] = srgb_ ? 1.0f : 0.0f;
        const std::size_t iend = std::min(i1, list.size());
        const bool shadow_ok_or_land_ = shadow_ok || (mesh_ && &list == &mesh_->land_game);   // B234: the world's own lists
        for (std::size_t di = i0; di < iend; ++di) {
            const Draw &d = list[di];
            const DrawKey &k = d.key;
            if (sm_only_own_ && !d.own) continue;   // SKYO_VR_SMOOTH_TEST: pictures of the own aircraft alone
            if (ghost_pass_ && d.own != 1) continue;   // B113: the ghost pass draws the own aircraft's prims only (not its shadow / trails)
            if (!ghost_pass_ && d.own && ghost_hide_own_) continue;   // B122: first person without SKYO_VR_SHOW_PLANE: the aircraft was only let through for the ghost; the player's own copy is not shown
            if (vp_own) std::memcpy(pc.vp, (d.own == 3 && vp_sh ? *vp_sh : d.own == 4 && vp_tr ? *vp_tr : d.own ? *vp_own : vp).m, sizeof pc.vp);
            // B229 NEARFIX: a near draw of a placed object (by its texture), only in the world list, never the aircraft, the sky, effects or the HUD
            int nf = -1;
            bool nf_tree = false, nf_solid = false;
            if (nf_on_ && shadow_ok && !sky && !k.sky && !d.own && !ghost_pass_ && k.tme && k.color_write && !k.alpha_mode && k.blend == 1) {
                const auto oi = nf_tex_.find(k.tex);
                if (oi != nf_tex_.end()) {
                    bool full = true;   // every corner of this draw fully opaque (a fading object stays as before)
                    for (std::uint32_t v = d.first; v < d.first + d.count && full; ++v) full = (mesh_->verts[v].rgba >> 24) >= 0x80u;
                    if (full) {
                        nf = static_cast<int>(oi->second);
                        nf_tree = fo_tex_[nf].aim == 321 && k.tcc && fo_tex_all_ && !fo_game_filter_ && fo_tex_[nf].gpu.set;
                        nf_solid = !nf_tree && fo_opaque_[nf];
                    }
                }
            }
            const bool a2c = nf_tree ? a2c_on_ : a2c_draw(k, sky);
            const std::uint32_t blend = nf_tree ? 0u : k.blend;
            const bool shd_sun = shadow_ok && sh_use_ && sh_world_on_ && !sky && (k.blend == 0 || nf_tree || nf_solid) && k.color_write && !k.alpha_mode && !k.sky && d.own != 3 && d.own != 4 && (sh_.own || !d.own);   // opaque prims of the game's own: the sun's share is taken out by the ratio
            if (shd_sun && nf_solid) ++nf_draws_shadow_;
            if (nf_tree) ++nf_draws_tree_;
            const bool shd_lt = !shd_sun && shadow_ok && sh_use_ && sh_lt_frame_ && sh_world_on_ && !sky && k.blend == 1 && k.color_write && !k.alpha_mode && !k.sky && d.own != 3 && d.own != 4;   // B58: translucent prims (clouds, rain, haze) get the lightning but no sun ratio
            const bool shd = shd_sun || shd_lt;
            if (pf_world_) pf_mark(k.blend ? kPfSee : kPfOpaque);   // B175
            const bool gfade = ghost_pass_ && ghost_alpha_ < 0.999f;   // B122: the faded ghost: normal alpha blend (blend 1), fixed alpha = the fade, no alpha-to-coverage
            const std::uint32_t pk = gfade ? (1u | ((sky && !flare_depth_ ? 0u : k.depth_test) << 3) | ((sky ? 0u : k.depth_write) << 4) | (std::uint32_t(k.color_write) << 5) | (shd ? 1u << 14 : 0u))
                                           : (blend | ((sky && !flare_depth_ ? 0u : k.depth_test) << 3) | ((sky ? 0u : k.depth_write) << 4) | (std::uint32_t(k.color_write) << 5) | (a2c ? 1u << 13 : 0u) | (shd ? 1u << 14 : 0u));
            if (pk != cur_pipe) {
                vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(pk));
                cur_pipe = pk;
            }
            if (shd != cur_shd) { cur_shd = shd; cur_set = VK_NULL_HANDLE, cur_smp = ~0u; need_sh = shd; }   // the shadow variant has its own layout: every set is bound again with it
            const VkPipelineLayout bl = shd ? world_sh_layout_ : layout_;
            VkDescriptorSet set = white_.set;
            float tus = 1.0f, tvs = 1.0f;
            bool tpk = false;   // the texture pack's BC7 image is used for this draw (alpha scale in the shader, UV scale for a cropped replacement)
            if (nf_tree) {   // the far copy's own texture (alpha-correct, coverage-preserving mips; or the pack's)
                set = fo_tex_[nf].gpu.set;
                tpk = tp_.pick(fo_tex_[nf].gpu, set, tus, tvs, false);
                auto it = tex_find(k.tex);
                (void)it;   // the game's texture stays in use (not evicted)
            } else if (k.tme) {
                auto it = tex_find(k.tex);
                if (it != tex_.end()) { set = it->second.set; tpk = tp_.pick(it->second, set, tus, tvs, k.filter == 0); }
                else tex_miss_draw(k.tex);
            }
            if (set != cur_set) {
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, bl, 0, 1, &set, 0, nullptr);
                cur_set = set;
            }
            const std::uint32_t si = std::uint32_t(nf_tree ? 1 : k.filter) * 4 + std::uint32_t(k.wrap_u) * 2 + k.wrap_v;
            if (si != cur_smp) {
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, bl, 1, 1, &smp_sets_[si], 0, nullptr);
                cur_smp = si;
            }
            if (need_sh) { vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, world_sh_layout_, 2, 1, &sh_set_, 0, nullptr); need_sh = false; }
            pc.p[0] = std::uint32_t(k.tme) | std::uint32_t(k.tfx) << 1 | std::uint32_t(k.tcc) << 3 | std::uint32_t(k.fge) << 4 | std::uint32_t(k.ate) << 5 | std::uint32_t(k.atst) << 6 |
                      std::uint32_t(k.aref) << 9 | std::uint32_t(k.alpha_mode) << 17 | (a2c ? 1u << 19 : 0u) | (tpk ? 1u << 23 : 0u) | (shd_lt ? 1u << 24 : 0u);
            if (nf_tree) pc.p[0] = (pc.p[0] & ~((7u << 6) | (255u << 9))) | 1u << 5 | 5u << 6 | 64u << 9 | 1u << 25;   // B229: alpha test ">= half opacity" (the far copy's cut; OBJECT_POPIN.md O5), and bit 25 = a tree card: lit as if facing up (the far copy's normals)
            if (!sky && !k.sky && shadow_ok_or_land_ && k.color_write && !k.alpha_mode && blend <= 1 && d.own != 3 && d.own != 4) pc.p[0] |= 1u << 26;   // B234 SKYO_VR_LAND_LIFT
            if (sky || k.sky) pc.p[0] |= 1u << 27;
            const bool lake = k.pad == 1 && !sky && !k.sky;   // B285
            if (lake) pc.p[0] |= 1u << 28;
            pc.p[1] = k.fogcol;
            pc.p[2] = tus != 1.0f ? texpack::float_bits(tus) : 0u, pc.p[3] = tvs != 1.0f ? texpack::float_bits(tvs) : 0u;
            pc.q[1] = static_cast<float>(k.alpha_fix) / 128.0f;
            if (gfade) pc.p[0] = (pc.p[0] | (1u << 17)) & ~(1u << 19), pc.q[1] = ghost_alpha_;
            if (plane_draw(d, sky) && !(lake && cave_water_lit_)) {   // B241 (also the ghost pass: the ghost looks like the plane)
                if (skyo::plane::paint() > 0 && k.tme) {
                    plane_painter_.want(k.tex);
                    const auto pt = plane_tex_.find(k.tex);
                    if (pt != plane_tex_.end()) {   // until then the game's own picture
                        set = pt->second, pc.p[0] &= ~(1u << 23), pc.p[2] = pc.p[3] = 0u;
                        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, bl, 0, 1, &set, 0, nullptr);
                        cur_set = set;
                    }
                }
                const VkPipelineLayout pl = skyo::plane::light() > 0 ? plane_bind(pk, shd, set, si) : VK_NULL_HANDLE;
                if (pl) {
                    vkCmdPushConstants(cmd_, pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                    vkCmdDraw(cmd_, d.count, 1, d.first, 0);
                    cur_pipe = ~0u, cur_smp = ~0u, cur_set = VK_NULL_HANDLE, cur_shd = false, need_sh = false;   // the next draw binds its own again
                    continue;
                }
            }
            if (!sky && !ghost_pass_ && nn_draw(d, bl, set, pc, k.filter == 0)) { cur_set = VK_NULL_HANDLE; continue; }   // B260
            vkCmdPushConstants(cmd_, shd ? world_sh_layout_ : layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, d.count, 1, d.first, 0);
        }
    }

    // B113 SKYO_GHOST (docs\SPEEDRUN.md): the own aircraft's prims (tagged own = 1) drawn a second time, moved from the pose the mesh was built at (history pose B) to the ghost's pose with the same re-pose math as
    // smooth::solve_at (Rown / town): p' = Rg p + tg in the anchor frame, then the world's own correction D (sm_D_) like the world.
    // B122: called from the flat frame code AND the VR frame code (both eyes: the same model matrix, so one world place; per eye only the prefix `pre[e]` = eye-from-mesh-space differs); every camera view; the distance
    // from the viewer (the head / eye, in VR the mean of both eyes; in flat the camera) fades the ghost (SKYO_GHOST_FADE*, alpha through the fixed-alpha path of world.frag, blend = normal).
    bool ghost_ok_ = false, ghost_pass_ = false, ghost_hide_own_ = false;
    Mat4 ghost_model_ = identity();           // mesh space -> (the space `pre` takes to the eye): D * G * a4
    std::array<Mat4, 2> ghost_pre_{identity(), identity()};
    float ghost_alpha_ = 1.0f;                // 1 = opaque (the plain path); < 1: translucent ghost pass
    unsigned ghost_log_ = 0;
    struct GhostStat { unsigned n = 0, views[4] = {}; bool seen[4] = {}; double dmin = 1e30, dmax = 0; float amin = 2.0f, amax = -1.0f; std::uint64_t last_field = 0, drawn_total = 0, next_sum = 300; bool any = false; } ghost_st_;
    void ghost_summary(const char *why) {
        const GhostStat &g = ghost_st_;
        if (!g.n) return;
        std::fprintf(stderr, "[skyo-ghost] ghost draw summary (%s): %u frames drawn | distance from the viewer %.1f .. %.1f m | fade alpha %.2f .. %.2f (SKYO_GHOST_FADE_NEAR_M %.1f, _FAR_M %.1f, fade %s) | views: mode 0 %u, mode 1 %u, mode 2 (first person) %u, other %u | %s\n", why, g.n, g.dmin, g.dmax, static_cast<double>(g.amin), static_cast<double>(g.amax),
                     skyo::ghost::fade_near_m(), skyo::ghost::fade_far_m(), skyo::ghost::fade_on() ? "ON" : "off", g.views[0], g.views[1], g.views[2], g.views[3], flat_ ? "flat" : "VR, both eyes");
    }
    void ghost_prepare(const Mat4 &a4, const std::array<Mat4, 2> &pre) {
        ghost_ok_ = false;
        if (!skyo::ghost::on() || !mesh_ || stale_) return;
        auto note = [&](const char *why) { if (ghost_log_++ < 6 || (ghost_log_ % 600) == 0) std::fprintf(stderr, "[skyo-ghost] field %llu: ghost not drawn: %s\n", static_cast<unsigned long long>(mesh_->field), why); };
        if (!flat_ && !skyo::ghost::vr_on()) { static bool fp = false; if (!fp) { fp = true, std::fprintf(stderr, "[skyo-ghost] VR: the ghost is not drawn (SKYO_GHOST_VR=0, as B121)\n"); } return; }
        skyo::ghost::Pose gp;
        if (!(sm_active_ ? skyo::ghost::get_at(sm_phi_, gp) : skyo::ghost::get(mesh_->field + 1, gp))) return;   // no ghost at this timer value: silent; with the correction on: at the same field coordinate the player's plane is sampled at (sm_phi_), else at the mesh's own field
        if (!mesh_->flight) return;
        if (mesh_->mode == 2 && !skyo::ghost::all_views()) { static bool fp = false; if (!fp) { fp = true, note("first-person view (SKYO_GHOST_ALL_VIEWS=0: the ghost is only drawn in the chase / outside views)"); } return; }
        if (!smooth::available()) { note("smoothing history not available (SKYO_VR_SMOOTH off): no own-aircraft re-pose data"); return; }
        if (mesh_->st.own_prims == 0) { note("the mesh has no own-aircraft prims (own-prim tag off or the plane is not drawn)"); return; }
        smooth::Pose B;
        if (!smooth::history().get(mesh_->field, B) || !B.ok || !B.own_ok) { note("no pose of the mesh's field in the history"); return; }
        const double d[3] = {gp.pos[0] - B.eye[0], gp.pos[1] - B.eye[1], gp.pos[2] - B.eye[2]};
        smooth::M3 A;
        for (int i = 0; i < 9; ++i) A.m[i] = gp.att[i];
        const smooth::M3 Rg = smooth::m3_t(A);                              // ghost body -> world (columns side, down, nose), as Pose::Ra
        const smooth::M3 Rrel = smooth::m3_mul(Rg, smooth::m3_t(B.Ra));      // R_g R_B^T
        const smooth::M3 Ost = smooth::m3_t(B.O);
        const smooth::M3 Rown = smooth::m3_mul(Ost, smooth::m3_mul(Rrel, B.O));
        const double xb[3] = {(B.eye[0] - B.apos[0]) * B.scale, (B.eye[1] - B.apos[1]) * B.scale, (B.eye[2] - B.apos[2]) * B.scale};
        double w2[3], sum[3], tg[3], ds[3] = {d[0] * B.scale, d[1] * B.scale, d[2] * B.scale}, qo[3];
        smooth::m3_vec(Rrel, xb, w2);
        for (int i = 0; i < 3; ++i) sum[i] = d[i] * B.scale + w2[i];
        smooth::m3_vec(Ost, sum, tg);
        smooth::m3_vec(Ost, ds, qo);   // the ghost's origin in the anchor frame, relative to the game camera (p0 = Ost (apos - eye) scale goes to Rown p0 + tg = Ost d scale)
        const Mat4 G = sm_mat(Rown, tg);
        const Mat4 D = sm_active_ ? sm_D_ : identity();
        // distance from the viewer: the ghost's origin in each eye's space (flat: the camera), the mean of the eyes, in game metres (mesh units / world scale)
        double dsum = 0;
        for (int e = 0; e < eye_n_; ++e) {
            const Mat4 T = mul(pre[e], D);
            const double x = T.m[0] * qo[0] + T.m[4] * qo[1] + T.m[8] * qo[2] + T.m[12], y = T.m[1] * qo[0] + T.m[5] * qo[1] + T.m[9] * qo[2] + T.m[13], z = T.m[2] * qo[0] + T.m[6] * qo[1] + T.m[10] * qo[2] + T.m[14];
            dsum += std::sqrt(x * x + y * y + z * z);
        }
        const double dist = dsum / std::max(1, eye_n_) / (B.scale > 1e-9 ? B.scale : 1.0);
        const float alpha = skyo::ghost::fade_alpha(dist);
        if (alpha <= 0.004f) { note(skyo::ghost::near_set() && dist < skyo::ghost::near_m() ? "closer than SKYO_GHOST_NEAR_M to the viewer" : "inside the fade distance (SKYO_GHOST_FADE_NEAR_M): invisible"); return; }
        ghost_model_ = mul(D, mul(G, a4));
        ghost_pre_ = pre;
        ghost_alpha_ = alpha;
        ghost_ok_ = true;
        GhostStat &g = ghost_st_;
        if (g.any && mesh_->field > g.last_field + 600) { ghost_summary("flight ended"); const std::uint64_t t = g.drawn_total; g = GhostStat(); g.drawn_total = t, g.any = false; }
        if (!g.any) { g.any = true; g.seen[mesh_->mode == 2 ? 2 : mesh_->mode == 1 ? 1 : mesh_->mode == 0 ? 0 : 3] = true; std::fprintf(stderr, "[skyo-ghost] ghost drawn: view %u, dist %.1f m, alpha %.2f (field %llu, %s, own prims in the mesh %u, correction %s)\n", mesh_->mode, dist, static_cast<double>(alpha), static_cast<unsigned long long>(mesh_->field), flat_ ? "flat" : "VR, both eyes", mesh_->st.own_prims, sm_active_ ? "on" : "off"); }
        g.last_field = mesh_->field;
        const int vi = mesh_->mode == 2 ? 2 : mesh_->mode == 1 ? 1 : mesh_->mode == 0 ? 0 : 3;
        if (!g.seen[vi]) { g.seen[vi] = true; if (g.n) std::fprintf(stderr, "[skyo-ghost] ghost drawn: view %u (first time in this view), dist %.1f m, alpha %.2f (field %llu, %s)\n", mesh_->mode, dist, static_cast<double>(alpha), static_cast<unsigned long long>(mesh_->field), flat_ ? "flat" : "VR, both eyes"); }
        ++g.n, ++g.drawn_total, ++g.views[vi];
        g.dmin = std::min(g.dmin, dist), g.dmax = std::max(g.dmax, dist), g.amin = std::min(g.amin, alpha), g.amax = std::max(g.amax, alpha);
        if (g.drawn_total >= g.next_sum) { g.next_sum = g.drawn_total + 1800; ghost_summary("running"); }
    }
    void record_ghost(int e, const Mat4 &proj) {
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
        ghost_pass_ = true;
        record_list(mesh_->world, false, mul(proj, mul(ghost_pre_[e], ghost_model_)));
        ghost_pass_ = false;
    }

    // ---------------------------------------------------------------------------------------- B175 (SKYO_VR_PERF_SPLIT, default 1; 0 = none of this): VR performance log only, the picture is not touched
    // GPU: a timestamp (bottom of pipe) is written where the kind of work changes, in the order the game draws (nothing is moved, no barrier added); the time between two marks belongs to the first one's kind and the kinds are summed
    // per frame. The GPU overlaps neighbouring work, so a kind's share is "completion to completion", not an isolated cost. At most kPfQueries marks per frame (both eyes); past that the rest of the frame is counted as "unsplit".
    static bool perf_split_env() { static const bool on = [] { const char *v = std::getenv("SKYO_VR_PERF_SPLIT"); return !(v && v[0] == '0' && !v[1]); }(); return on; }
    enum PfCat : std::uint8_t { kPfPre, kPfFar, kPfOpaque, kPfSee, kPfOther, kPfEnd, kPfRest, kPfN };
    static constexpr std::uint32_t kPfQueries = 4096;
    VkQueryPool pf_qp_ = VK_NULL_HANDLE;   // null = switch off (or flat build, or no timestamps): every mark below returns at once
    std::uint8_t pf_cat_[kPfQueries] = {};
    std::uint32_t pf_n_ = 0, pf_full_ = 0;
    bool pf_rec_ = false, pf_world_ = false, pf_pending_ = false;
    Mat4 pf_vp_{};                          // eye 0's clip-from-mesh of the last recorded frame (the see-through screen-area sample)
    Percentiles pf_ms_[kPfN], pf_tot_, pf_marks_, pf_nowait_;
    double pf_worst_[kPfN] = {}, pf_worst_tot_ = 0;
    std::uint64_t pf_last_steps_ = 0;
    double pf_last_fence_ = 0;
    void pf_mark(PfCat c) {
        if (!pf_rec_ || pf_n_ >= kPfQueries - 1) return;
        if (pf_n_ && (pf_cat_[pf_n_ - 1] == c || pf_cat_[pf_n_ - 1] == kPfRest)) return;
        if (pf_n_ == kPfQueries - 2) c = kPfRest, ++pf_full_;
        vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pf_qp_, pf_n_);
        pf_cat_[pf_n_++] = c;
    }
    void pf_begin() {
        if (!pf_qp_) return;
        vkCmdResetQueryPool(cmd_, pf_qp_, 0, kPfQueries);
        pf_n_ = 0, pf_rec_ = true, pf_world_ = false;
        pf_mark(kPfPre);
    }
    void pf_end() {
        if (!pf_rec_) return;
        vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pf_qp_, pf_n_);   // the closing mark (a slot is always left for it)
        pf_cat_[pf_n_++] = kPfRest;
        pf_rec_ = false, pf_pending_ = true;
    }
    void pf_poll() {   // after the fence
        if (!pf_pending_) return;
        pf_pending_ = false;
        static std::uint64_t r[kPfQueries];
        if (pf_n_ < 2 || vkGetQueryPoolResults(dev_, pf_qp_, 0, pf_n_, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
        double sum[kPfN] = {};
        for (std::uint32_t i = 0; i + 1 < pf_n_; ++i) sum[pf_cat_[i]] += static_cast<double>(r[i + 1] - r[i]) * far_ts_period_ * 1e-6;
        const double tot = static_cast<double>(r[pf_n_ - 1] - r[0]) * far_ts_period_ * 1e-6;
        for (int c = 0; c < kPfN; ++c) pf_ms_[c].add(sum[c]);
        pf_tot_.add(tot), pf_marks_.add(static_cast<double>(pf_n_));
        if (tot > pf_worst_tot_) { pf_worst_tot_ = tot; std::memcpy(pf_worst_, sum, sizeof sum); }
    }
    // the see-through draws (blend != 0) of the newest mesh's world list, and how much of eye 0's picture their triangles cover (clipped to the view, no depth test: an upper bound); sampled once per log line
    void pf_see_through(unsigned &draws, unsigned &tris, unsigned &large, double &cover) const {
        draws = tris = large = 0, cover = 0;
        if (!mesh_ || stale_) return;
        const float *m = pf_vp_.m;
        for (const std::vector<Draw> *list : {&mesh_->world, &mesh_->land_game}) {
            if (list == &mesh_->land_game && land_use_own_) continue;
            for (const Draw &d : *list) {
                if (!d.key.blend) continue;
                ++draws;
                for (std::uint32_t t = d.first; t + 2 < d.first + d.count && t + 2 < mesh_->verts.size(); t += 3) {
                    ++tris;
                    float a[12][3], b[12][3];   // clip x, y, w
                    int n = 3;
                    for (int i = 0; i < 3; ++i) {
                        const Vertex &v = mesh_->verts[t + i];
                        a[i][0] = m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12];
                        a[i][1] = m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13];
                        a[i][2] = m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15];
                    }
                    for (int p = 0; p < 5 && n >= 3; ++p) {   // w > 0, then -w <= x, y <= w
                        auto dist = [p](const float *q) { return p == 0 ? q[2] - 1e-4f : p == 1 ? q[2] + q[0] : p == 2 ? q[2] - q[0] : p == 3 ? q[2] + q[1] : q[2] - q[1]; };
                        int k = 0;
                        for (int i = 0; i < n; ++i) {
                            const float *s = a[i], *e = a[(i + 1) % n];
                            const float ds = dist(s), de = dist(e);
                            if (ds >= 0) { for (int j = 0; j < 3; ++j) b[k][j] = s[j]; ++k; }
                            if ((ds >= 0) != (de >= 0)) { const float u = ds / (ds - de); for (int j = 0; j < 3; ++j) b[k][j] = s[j] + (e[j] - s[j]) * u; ++k; }
                        }
                        n = k;
                        std::memcpy(a, b, sizeof(float) * 3 * static_cast<std::size_t>(n));
                    }
                    if (n < 3) continue;
                    float area = 0;
                    for (int i = 0; i < n; ++i) { const float *s = a[i], *e = a[(i + 1) % n]; area += s[0] / s[2] * (e[1] / e[2]) - e[0] / e[2] * (s[1] / s[2]); }
                    const double frac = std::fabs(area) * 0.5 / 4.0;   // the view is 2 x 2 in these units
                    cover += frac;
                    if (frac > 0.25) ++large, pf_large_[d.key.blend & 7][d.key.depth_write & 1][d.key.alpha_mode & 1] += static_cast<float>(frac);
                }
            }
        }
    }
    mutable float pf_large_[8][2][2] = {};
    std::string pf_line_suffix(double dt) {   // appended to the per-second line; "" = switch off
        if (!pf_qp_) return std::string();
        const std::uint64_t steps = g.game_steps.load();
        const auto t0 = Clock::now();
        unsigned draws, tris, large;
        double cover;
        std::memset(pf_large_, 0, sizeof pf_large_);
        pf_see_through(draws, tris, large, cover);
        const double cost = ms_between(t0, Clock::now());
        std::string kinds;   // B177: the big layers' kinds: blend mode, depth write, fixed alpha, eyes covered
        for (int i = 0; i < 8; ++i) for (int j = 0; j < 2; ++j) for (int k = 0; k < 2; ++k) if (pf_large_[i][j][k] > 0) { char q[64]; std::snprintf(q, sizeof q, " b%d%s%s:%.1f", i, j ? "+zw" : "", k ? "+fix" : "", pf_large_[i][j][k]); kinds += q; }
        char b[400];
        std::snprintf(b, sizeof b, " | record-nowait %.2f max %.2f | game steps/s %.1f | see-through (world, one sample) draws %u of %zu, triangles %u, over 1/4 eye %u, cover %.2f eyes (sample cost %.2f ms)",
                      pf_nowait_.mean(), pf_nowait_.max(), static_cast<double>(steps - pf_last_steps_) / dt, draws, mesh_ ? mesh_->world.size() : std::size_t(0), tris, large, cover, cost);
        pf_last_steps_ = steps;
        pf_nowait_.clear();
        return kinds.empty() ? std::string(b) : std::string(b) + " big layers" + kinds;
    }
    void pf_print_gpu() {
        if (!pf_qp_ || pf_tot_.v.empty()) return;
        auto p = [&](int c) { return pf_ms_[c].mean(); };
        auto x = [&](int c) { return pf_ms_[c].max(); };
        std::fprintf(stderr, "[skyo-perf]   eye GPU split, ms mean/max (both eyes): total %.3f/%.3f = before the eyes (shadow maps etc.) %.3f/%.3f + far land (ours) %.3f/%.3f + world opaque %.3f/%.3f + world see-through %.3f/%.3f + objects / other in the pass (sky, UFO, flare, cockpit, HUD, menus) %.3f/%.3f"
                     " + end of pass (MSAA resolve, copy) %.3f/%.3f + unsplit %.3f/%.3f | marks per frame mean %.0f max %.0f of %u, frames over the limit %u | worst frame %.3f = %.3f + %.3f + %.3f + %.3f + %.3f + %.3f + %.3f\n",
                     pf_tot_.mean(), pf_tot_.max(), p(0), x(0), p(1), x(1), p(2), x(2), p(3), x(3), p(4), x(4), p(5), x(5), p(6), x(6), pf_marks_.mean(), pf_marks_.max(), kPfQueries, pf_full_,
                     pf_worst_tot_, pf_worst_[0], pf_worst_[1], pf_worst_[2], pf_worst_[3], pf_worst_[4], pf_worst_[5], pf_worst_[6]);
        for (Percentiles &q : pf_ms_) q.clear();
        pf_tot_.clear(), pf_marks_.clear();
        pf_worst_tot_ = 0, pf_full_ = 0;
        std::memset(pf_worst_, 0, sizeof pf_worst_);
    }

    // ---------------------------------------------------------------------------------------- B178 SKYO_VR_DYNRES (default 1; 0 = as before): dynamic resolution of the VR eye pictures
    // The images stay full size; both eyes draw into their top-left rw_ x rh_ and the submitted imageRect is that rectangle (same field of view). Controller: GPU time of the previous frame's
    // eye pass (record_eyes) + the last HUD panel pass, from our own timestamps (no extra wait: read after the fence in begin_cmd). Over the budget: the scale drops at once to what time/pixels
    // predicts. Under it: the scale rises slowly, and only as far as the heaviest frame of the last 6 s would still fit (peaks come every 3-6 s, so it does not pump). Flat: never scaled.
    //   SKYO_VR_DYNRES_MIN=0.75 (per side, 0.5..1)  SKYO_VR_DYNRES_MS=<budget ms for eyes + panel; default 5.0 at 120 Hz, in proportion to the display period>  SKYO_VR_DYNRES_FORCE=<fixed scale, tests>
    bool dyn_on_ = false, dyn_hold_full_ = false, dyn_eyes_pending_ = false, dyn_panel_pending_ = false;
    // B178b: SteamVR reports a doubled period (60 of 120 Hz) while frames are being missed (owner run b131vr: 81 s); taken at face value the budget would double just when it must not.
    // The shortest period counts; a longer one is accepted only after 30 s without a break (the headset's rate really changed).
    // B195 (vr_dynperiod.h): after those 30 s a doubled period was still taken, and the budget doubled with it. SKYO_VR_DYNRES_GUARD=0 = as before.
    skyo::DynPeriod dyn_period_;
    bool dyn_guard_ = true;
    PFN_xrGetDisplayRefreshRateFB dyn_refresh_fn_ = nullptr;   // set by log_refresh_rates when the runtime offers it
    void dyn_note_period(double ms) {
        float hz = 0;
        const double now = std::chrono::duration<double, std::milli>(Clock::now().time_since_epoch()).count();
        if (dyn_period_.note(ms, now, dyn_guard_, [&] { if (dyn_refresh_fn_ && XR_FAILED(dyn_refresh_fn_(session_, &hz))) hz = 0; return static_cast<double>(hz); }))
            std::fprintf(stderr, "[skyo-dynres] display period %.2f ms refused: %.1f times the shortest seen (%.2f ms) and the runtime reports %.1f Hz (0 = not reported); the budget stays at the one for %.2f ms (SKYO_VR_DYNRES_GUARD=0 = as before)\n", ms, ms / dyn_period_.shortest, dyn_period_.shortest, static_cast<double>(hz), dyn_period_.ms);
        dyn_period_ms_ = dyn_period_.ms;
    }
    double dyn_min_ = 0.75, dyn_ms_ = 0, dyn_force_ = 0, dyn_s_ = 1.0, dyn_period_ms_ = 1000.0 / 120.0;
    double dyn_area_ = 1.0, dyn_side_ = 1.0, dyn_panel_ms_ = 0, dyn_panel_last_[3] = {}, dyn_st_panel_max_ = 0;
    std::uint32_t dyn_panel_n_ = 0;
    int dyn_panel_age_ = 0;
    std::uint32_t rw_ = 0, rh_ = 0;   // the eye render size of the frame being / last recorded (set by record_eyes)
    VkQueryPool dyn_qp_ = VK_NULL_HANDLE;   // 0/1 panel, 2/3 eyes
    std::int64_t dyn_bkt_id_[12] = {}, dyn_last_ns_ = 0;   // 0.5 s buckets: the heaviest frame (ms at full size) of each
    double dyn_bkt_max_[12] = {};
    double dyn_st_sum_ = 0, dyn_st_min_ = 1.0, dyn_st_ms_ = 0, dyn_st_max_ = 0;
    std::uint32_t dyn_st_n_ = 0, dyn_st_over_ = 0;
    void dyn_init() {
        if (flat_) return;
        dyn_on_ = env_switch("SKYO_VR_DYNRES");
        dyn_guard_ = env_switch("SKYO_VR_DYNRES_GUARD");   // B195
        dyn_min_ = std::min(1.0, std::max(0.5, env_num("SKYO_VR_DYNRES_MIN", 0.75)));
        dyn_ms_ = std::max(0.0, env_num("SKYO_VR_DYNRES_MS", 0.0));
        const double f = env_num("SKYO_VR_DYNRES_FORCE", 0.0);
        dyn_force_ = dyn_on_ && f > 0 ? std::min(1.0, std::max(0.5, f)) : 0.0;
        VkPhysicalDeviceProperties pr;
        vkGetPhysicalDeviceProperties(gpu_, &pr);
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 4;
        far_ts_period_ = pr.limits.timestampPeriod;
        if (!pr.limits.timestampComputeAndGraphics || !(far_ts_period_ > 0.0f) || vkCreateQueryPool(dev_, &qi, nullptr, &dyn_qp_) != VK_SUCCESS) dyn_qp_ = VK_NULL_HANDLE;
        char ms[48];
        if (dyn_ms_ > 0) std::snprintf(ms, sizeof ms, "%.2f ms", dyn_ms_);
        else std::snprintf(ms, sizeof ms, "5.00 ms at 120 Hz (by display period)");
        std::fprintf(stderr, "[skyo-dynres] SKYO_VR_DYNRES %s | SKYO_VR_DYNRES_MIN %.2f | SKYO_VR_DYNRES_MS %s | SKYO_VR_DYNRES_FORCE %.2f (0 = off) | GPU timestamps %s\n", dyn_on_ ? "on (default; 0 = off)" : "OFF", dyn_min_, ms, dyn_force_, dyn_qp_ ? "yes" : "NO (scale stays 1)");
    }
    void dyn_mark(std::uint32_t q, bool start) {
        if (!dyn_qp_) return;
        if (start) vkCmdResetQueryPool(cmd_, dyn_qp_, q, 2);
        vkCmdWriteTimestamp(cmd_, start ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, dyn_qp_, start ? q : q + 1);
        if (!start) (q == 0 ? dyn_panel_pending_ : dyn_eyes_pending_) = true;
    }
    void dyn_frame_size() {   // at the start of record_eyes: the size both eyes of this frame are drawn at
        const std::uint32_t w = eyes_[0].w, h = eyes_[0].h;
        const double sc = flat_ || !dyn_on_ || dyn_hold_full_ ? 1.0 : dyn_force_ > 0 ? dyn_force_ : dyn_qp_ ? dyn_s_ : 1.0;
        rw_ = w, rh_ = h;
        if (sc < 0.9999) {
            rw_ = std::max(8u, static_cast<std::uint32_t>(sc * w / 8.0 + 1e-6) * 8u), rh_ = std::max(8u, static_cast<std::uint32_t>(sc * h / 8.0 + 1e-6) * 8u);
            rw_ = std::min(rw_, w), rh_ = std::min(rh_, h);
        }
        dyn_side_ = static_cast<double>(rw_) / w, dyn_area_ = dyn_side_ * (static_cast<double>(rh_) / h);
    }
    VkExtent2D dyn_area_extent() const { return {std::min(eyes_[0].w, rw_ + 8u), std::min(eyes_[0].h, rh_ + 8u)}; }   // + an 8 px border cleared to the background: the compositor filters just past imageRect
    void dyn_poll() {   // after the fence
        if (!dyn_qp_) return;
        std::uint64_t r[2] = {};
        if (dyn_panel_pending_) {
            dyn_panel_pending_ = false;
            if (vkGetQueryPoolResults(dev_, dyn_qp_, 0, 2, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {   // the middle of the last three: one slow panel pass (texture uploads in front of it) must not drop the scale
                const double v = static_cast<double>(r[1] - r[0]) * far_ts_period_ * 1e-6;
                dyn_panel_last_[dyn_panel_n_++ % 3] = v, dyn_panel_age_ = 0, dyn_st_panel_max_ = std::max(dyn_st_panel_max_, v);
                const double a = dyn_panel_last_[0], b = dyn_panel_last_[1], c = dyn_panel_last_[2];
                dyn_panel_ms_ = std::max(std::min(a, b), std::min(std::max(a, b), c));
            }
        }
        if (!dyn_eyes_pending_) return;
        dyn_eyes_pending_ = false;
        if (vkGetQueryPoolResults(dev_, dyn_qp_, 2, 2, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
        const double t = static_cast<double>(r[1] - r[0]) * far_ts_period_ * 1e-6;
        if (++dyn_panel_age_ > 240) dyn_panel_ms_ = 0;   // the panel has not been redrawn for 2 s: no time kept for it
        ++dyn_st_n_, dyn_st_sum_ += dyn_side_, dyn_st_min_ = std::min(dyn_st_min_, dyn_side_), dyn_st_ms_ += t, dyn_st_max_ = std::max(dyn_st_max_, t), dyn_st_over_ += t > 6.0;
        if (!dyn_on_ || dyn_force_ > 0 || dyn_hold_full_) return;
        const double budget = dyn_ms_ > 0 ? dyn_ms_ : 5.0 * dyn_period_ms_ / (1000.0 / 120.0);
        const double avail = std::max(0.5, budget - dyn_panel_ms_);
        const double full = t / std::max(0.1, dyn_area_);   // this frame's load in ms at full size (time taken as proportional to pixels)
        const std::int64_t now = static_cast<std::int64_t>(now_ns()), b = now / 500000000;
        const int k = static_cast<int>(b % 12);
        if (dyn_bkt_id_[k] != b) dyn_bkt_id_[k] = b, dyn_bkt_max_[k] = 0;
        dyn_bkt_max_[k] = std::max(dyn_bkt_max_[k], full);
        double peak = full;
        for (int i = 0; i < 12; ++i) if (dyn_bkt_id_[i] > b - 12) peak = std::max(peak, dyn_bkt_max_[i]);
        const double dt = dyn_last_ns_ ? std::min(0.1, static_cast<double>(now - dyn_last_ns_) * 1e-9) : 0.0;
        dyn_last_ns_ = now;
        if (t + dyn_panel_ms_ > budget) dyn_s_ = std::min(dyn_s_, std::max(dyn_min_, std::sqrt(avail / full)));   // drop at once
        else {
            const double ceil = std::min(1.0, std::max(dyn_min_, std::sqrt(0.95 * avail / std::max(0.01, peak))));
            if (ceil > dyn_s_ + 0.01 || (ceil >= 1.0 && dyn_s_ < 1.0)) dyn_s_ = std::min(ceil, dyn_s_ + 0.1 * dt);   // recover: at most 0.1 per second
        }
    }
    std::string dyn_line_suffix() {   // appended to the per-second line
        if (!dyn_qp_ || !dyn_st_n_) return std::string();
        char b[256];
        std::snprintf(b, sizeof b, " | dynres scale mean %.3f min %.3f, eye GPU mean %.2f max %.2f ms, frames over 6 ms %u of %u, panel %.2f max %.2f ms", dyn_st_sum_ / dyn_st_n_, dyn_st_min_, dyn_st_ms_ / dyn_st_n_, dyn_st_max_, dyn_st_over_, dyn_st_n_, dyn_panel_ms_, dyn_st_panel_max_);
        dyn_st_sum_ = dyn_st_ms_ = dyn_st_max_ = dyn_st_panel_max_ = 0, dyn_st_min_ = 1.0, dyn_st_n_ = dyn_st_over_ = 0;
        return std::string(b);
    }

    // Draws both eyes into image indices img[0], img[1]. eye_view: eye-from-mesh (full), sky_view: rotation only.
    void record_eyes(const std::array<std::uint32_t, 2> &img, const std::array<Mat4, 2> &proj, const std::array<Mat4, 2> &view, const std::array<Mat4, 2> &sky_view, bool dump, const std::array<Mat4, 2> *view_own = nullptr, const std::array<Mat4, 2> *view_sh = nullptr, const std::array<Mat4, 2> *view_tr = nullptr) {
        poll_layout();
        ghost_hide_own_ = mesh_ && mesh_->mode == 2 && !smooth::show_plane_on() && skyo::ghost::plane_wanted() && (flat_ || skyo::ghost::vr_on());   // B122
        hud_shared_apply();   // B116
        sphere_state_log();
        dash_frame();
        sea2_frame_begin();
        smart_frame_begin();   // B80
        ufo_frame_begin();
        ovl_prepare();   // B69: the PC OPTIONS bitmap (outside any pass)
        spd_prepare();   // B112 SKYO_SPEEDRUN_HUD: the timer picture (outside any pass; nothing unless SKYO_SPEEDRUN_HUD=1)
        wnd_prepare();   // B218 SKYO_WIND
        ufo_frame_update();   // B63: the eased glow and the pool, before the shadow frame (it carries the pool's light)
        if (far_qp_) { vkCmdResetQueryPool(cmd_, far_qp_, 0, 6); vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, far_qp_, 4); far_ts_pending_ = true; ts_flash_ = mesh_ && mesh_->far_valid && mesh_->far_lt[0] > 0.0f; }
        dyn_frame_size();   // B178 SKYO_VR_DYNRES
        dyn_mark(2, true);
        pf_begin();   // B175 SKYO_VR_PERF_SPLIT
        if (pf_qp_) pf_vp_ = mul(proj[0], view[0]);
        sun_prepare();   // SKYO_VR_SUN_OCCLUDE / SKYO_VR_FLARE_SIZE / SKYO_VR_FLARE_STRENGTH (nothing when all are at their off values)
        if (sun_use_ && sun_ts_) { vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, sun_ts_, 0); sun_ts_pending_ = true; }
        if (mesh_ && !stale_) { land_ring_watch(*mesh_); land_decide(*mesh_); }   // SKYO_VR_LAND_OWN: ONE land source for both eyes of this frame
        ground_frame();   // B240: the ground up close (vr_ground.inc)
        fr_frame();   // B232: the trees' upload and parameters (outside any render pass, before the objects' sun map)
        clutter_frame();   // B243
        sky_frame();   // B234: the sky's table and parameters
        cave_frame();   // B274: caves and the lamp, once for both eyes
        plane_shadow();   // B244: the player's plane seen from the sun (outside any render pass)
        shadow_frame();   // SKYO_VR_SUN_SHADOWS: the maps (when due) and this frame's shadow data, for both eyes (outside any render pass)
        const float clear_rgb = static_cast<float>(env_num("SKYO_VR_CLEAR", 0.03));
        for (int e = 0; e < eye_n_; ++e) {   // eye_n_ = 1 in the flat build
            VkClearValue cv[2] = {};
            float rgb[3] = {clear_rgb, clear_rgb, clear_rgb * 1.4f};
            if (mesh_ && mesh_->has_bg && !stale_ && !env("SKYO_VR_BG_DARK") && !(mesh_->hud && !mesh_->flight))   // the game's own clear colour (the sky) behind the world
                { const std::uint32_t c = cave_bg(*mesh_); rgb[0] = float(c & 255) / 255.0f, rgb[1] = float((c >> 8) & 255) / 255.0f, rgb[2] = float((c >> 16) & 255) / 255.0f; }   // B273
            if (br_on_) brief_clear_colour(rgb);   // B193
            if (sky_now_) for (int k = 0; k < 3; ++k) rgb[k] = sky_horizon_[k];   // B234: the sky is drawn over it; this is the border round a scaled-down eye image
            for (float &x : rgb) x = srgb_ ? std::pow(x, 2.2f) : x;
            cv[0].color = {{rgb[0], rgb[1], rgb[2], 1.0f}};
            cv[1].depthStencil = {0.0f, 0};   // reversed Z
            VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
            bi.renderPass = rp_, bi.framebuffer = eyes_[e].fbs[img[e]], bi.renderArea.extent = dyn_area_extent(), bi.clearValueCount = 2, bi.pClearValues = cv;
            vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
            const VkViewport vp{0, 0, float(rw_), float(rh_), 0, 1};
            const VkRect2D sc{{0, 0}, {rw_, rh_}};
            vkCmdSetViewport(cmd_, 0, 1, &vp);
            vkCmdSetScissor(cmd_, 0, 1, &sc);
            pf_mark(kPfOther);   // B175
            if (br_on_) brief_record(e);   // B193: the briefing scene in place of the world
            else if (mesh_ && !mesh_->verts.empty() && !stale_) {
                const VkDeviceSize zero = 0;
                if (!sm_only_own_) record_sky(proj[e], sky_view[e]);   // B234: behind everything, the game's clouds included
                vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
                if (!sm_only_own_) record_game_sky(mul(proj[e], sky_view[e]));
                if (!sm_only_own_ && !mesh_->stars.empty() && !(sky_now_ && sky_ptr_->wnd[3] > 0.0f)) record_list(mesh_->stars, true, mul(proj[e], sky_view[e]));   // B97 (SKYO_VR_STARS): the night stars, at infinity, before the far land / sea / world so those hide them
                wash_replaced_ = false, wash_late_n_ = 0;   // B16: set again by the far sea below
                if (far_ready_ && !sm_only_own_) {   // far land under the game's own world (depth tested against it), then back to the mesh buffer
                    if (far_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, far_qp_, 2 * e);
                    sea2_eye_ = e, fr_eye_ = e;
                    pf_mark(kPfFar);
                    record_farland(proj[e], view[e]);
                    pf_mark(kPfOther);
                    if (far_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, far_qp_, 2 * e + 1);
                    vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
                }
                {   // the world list; SKYO_VR_LAND_OWN with the game as the land source: the game's land (its own list) goes in at the place it had
                    const bool game_land_here = !mesh_->land_game.empty() && !land_use_own_;
                    const std::size_t la = game_land_here ? std::min<std::size_t>(mesh_->land_at, mesh_->world.size()) : 0, wn = mesh_->world.size();
                    auto world_raw = [&](std::size_t i0, std::size_t i1) {
                        if (view_own) { const Mat4 vpo = mul(proj[e], (*view_own)[e]); const Mat4 vps = view_sh ? mul(proj[e], (*view_sh)[e]) : vpo, vpt = view_tr ? mul(proj[e], (*view_tr)[e]) : vpo; record_list(mesh_->world, false, mul(proj[e], view[e]), &vpo, &vps, &vpt, i0, i1, true); }   // SKYO_VR_SMOOTH: the own aircraft keeps the uncorrected view (outside views: its own pose; the shadow: its horizontal move)
                        else record_list(mesh_->world, false, mul(proj[e], view[e]), nullptr, nullptr, nullptr, i0, i1, true);
                    };
                    // B63: the own UFO is drawn at the place in the world list where the game drew its hull (so the see-through windows after it still blend over the hull)
                    const std::size_t ufo_at = (ufo_has_ && mesh_->ufo.valid) ? std::min<std::size_t>(mesh_->ufo_at, wn) : static_cast<std::size_t>(-1);
                    bool ufo_done = !(ufo_has_ && mesh_->ufo.valid);
                    auto world_part = [&](std::size_t i0, std::size_t i1) {
                        if (!ufo_done && ufo_at >= i0 && ufo_at <= i1) {
                            world_raw(i0, ufo_at);
                            pf_mark(kPfOther);
                            record_ufo(e, proj[e], view_own ? (*view_own)[e] : view[e]);
                            ufo_done = true;
                            world_raw(ufo_at, i1);
                        } else world_raw(i0, i1);
                    };
                    pf_world_ = pf_rec_;   // B175: the marks inside record_list
                    if (!game_land_here) world_part(0, wn);
                    else { world_part(0, la); record_list(mesh_->land_game, false, mul(proj[e], view[e])); world_part(la, wn); }
                    pf_world_ = false;
                    pf_mark(kPfOther);
                    if (!ufo_done) { record_ufo(e, proj[e], view_own ? (*view_own)[e] : view[e]); ufo_done = true; }   // B63: (no place found in the list: after it)
                }
                if (wash_replaced_) record_wash_late();   // B16: the whole glitter wash in place of the game's own prims
                else if (!mesh_->wash_game.empty() && !sm_only_own_) record_list(mesh_->wash_game, false, mul(proj[e], view[e]));   // the game's own wash prims (held back by the mesh), as the game drew them
                if (!sm_only_own_) record_nightwin(proj[e], view[e]);   // B246: after the world, so hills, trees and houses hide it
                if (ghost_ok_) record_ghost(e, proj[e]);   // B113 SKYO_GHOST: the player's plane again at the ghost's pose (B122: both eyes, every view; ghost_ok_ is cleared after the last eye)
                if (far_ready_ && far_ring_ && !land_use_own_) {   // SKYO_VR_FARLAND_RING=1 (test): our L0 over the game's own chunks, for the comparison pictures
                    record_farland(proj[e], view[e], true);
                    vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
                }
                draws_last_ = static_cast<std::uint32_t>(mesh_->world.size() + mesh_->sky.size());
                record_trails(e, proj[e], view[e]);   // B247 SKYO_VR_TRAILS
                record_landing(e, proj[e], view[e]);   // SKYO_LANDING_GUIDE (vr_landing_render.inc): nothing unless the switch is on and the guide has plates
                if (cockpit_now_) {   // slice step 4: the placeholder cockpit, depth-tested against the world, before the fade so that the fade covers it too
                    const VkDeviceSize zc = 0;
                    vkCmdBindVertexBuffers(cmd_, 0, 1, &cock_vb_, &zc);
                    record_list(cock_draws_, false, cock_vp_[e]);
                    vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zc);
                }
                if (sun_use_) {   // SKYO_VR_SUN_OCCLUDE etc.: the same flare from the scaled copies, depth-tested at infinity; the fade after it
                    const VkDeviceSize zf = 0;
                    if (sun_q_do_) sun_query_eye(e, proj[e], sky_view[e]);
                    vkCmdBindVertexBuffers(cmd_, 0, 1, &sun_vb_, &zf);
                    if (sun_f_ > 0.0f || !skyo::SunCfg::get().occlude) {
                        Mat4 fv = mul(proj[e], sky_view[e]);
                        if (skyo::SunCfg::get().occlude) fv.m[2] = fv.m[6] = fv.m[10] = fv.m[14] = 0.0f;
                        flare_depth_ = skyo::SunCfg::get().occlude;
                        record_list(sun_flare_, true, fv);
                        flare_depth_ = false;
                    }
                    if (mesh_->hud) record_fade_eye(&sun_fade_);
                    vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zf);
                } else if (!mesh_->flare.empty() && !sm_only_own_) {   // B15: the lens flare over the world and the cockpit, before the fade (the game's order)
                    const VkDeviceSize zf = 0;
                    vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zf);
                    record_list(mesh_->flare, true, mul(proj[e], sky_view[e]));
                }
                if (mesh_->hud && !sun_use_) record_fade_eye();
                record_scene_fade();   // B131: the black of the map-piece scene / the crash view
            }
            if (flat_) { record_flat_hud(); record_pause_ui(); }   // SKYO_FLAT: gauge tiles in screen space, anchored to the left / right edges (vr_flat_render.inc); B78: the game's pause UI over the held flight frame
            else if (sphere_now()) record_sphere_eye(e);
            else if (mesh_ && mesh_->hud && panel_active() && (!hud_.quad || br_on_)) {
                if (br_on_) brief_panel(e);   // B193: the game's 2D in three parts
                else record_present_eye(panel_vp_[e], cockpit_now_);
            }
            if (!flat_) record_dash_eye(e);   // B10: the dash tiles and the virtual stick (nothing unless SKYO_VR_DASH / SKYO_VR_VSTICK and first person)
            if (!flat_) pzv_record_eye(e);   // B79: the game's pause UI on its board (VR)
            wnd_record_eye(e);   // B218 SKYO_WIND: the arrow and the number (under the menu and the speedrun timer)
            ovl_record_eye(e);   // B69: the PC OPTIONS menu board
            spd_record_eye(e);   // B112 SKYO_SPEEDRUN_HUD: the timer
            pf_mark(kPfEnd);   // B175
            vkCmdEndRenderPass(cmd_);
        }
        ghost_ok_ = false;
        if (gamma_path_ == 2) {   // PF2 copy path: our UNORM image into the swapchain image, byte for byte (same-size formats; no conversion in a copy)
            for (int e = 0; e < 2; ++e) {
                VkImageMemoryBarrier b[2] = {{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}, {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER}};
                b[0].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, b[0].newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, b[0].dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                b[0].srcQueueFamilyIndex = b[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b[0].image = eyes_[e].cimg, b[0].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                b[1].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b[1].newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, b[1].srcAccessMask = 0, b[1].dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;   // the whole image is overwritten
                b[1].srcQueueFamilyIndex = b[1].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b[1].image = eyes_[e].images[img[e]], b[1].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 2, b);
                VkImageCopy rg{};
                rg.srcSubresource = rg.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.extent = {dyn_area_extent().width, dyn_area_extent().height, 1};
                vkCmdCopyImage(cmd_, eyes_[e].cimg, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, eyes_[e].images[img[e]], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
                VkImageMemoryBarrier d{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};   // back to the layout the runtime expects at release
                d.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, d.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, d.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, d.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
                d.srcQueueFamilyIndex = d.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, d.image = eyes_[e].images[img[e]], d.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &d);
            }
        }
        if (far_qp_ && eye_n_ < 2) { vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, far_qp_, 2); vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, far_qp_, 3); }   // the flat build draws one eye: the second eye's pair is written empty, or the results are never ready
        if (far_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, far_qp_, 5);
        pf_end();   // B175
        dyn_mark(2, false);   // B178
        if (sun_use_ && sun_ts_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sun_ts_, 1);
        if (dump) {
            for (int e = 0; e < 2; ++e) {
                VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
                b.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
                b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                b.image = eyes_[e].images[img[e]], b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
                VkBufferImageCopy rg{};
                rg.bufferOffset = static_cast<VkDeviceSize>(e) * rw_ * rh_ * 4, rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {rw_, rh_, 1};
                vkCmdCopyImageToBuffer(cmd_, eyes_[e].images[img[e]], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback_, 1, &rg);
            }
        }
        if (!flat_ && skyo::rpt::wanted()) {   // B146: an in-game report: the left eye as it goes to the headset
            if (!rpt_eye_src_) skyo::rpt::decline("the headset runtime does not let the eye images be copied, or SKYO_REPORT_PIC_XR=0");
            else rpt_copy(eyes_[0].images[img[0]], dump ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, dump ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                          dump ? VK_PIPELINE_STAGE_TRANSFER_BIT : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, rw_, rh_, format_, skyo::opt::g_field.load(), hud_.on && hud_.quad ? "left eye (the HUD quad layer is not in it)" : "left eye");
        }
    }
    // ---------------------------------------------------------------------------------------------- SKYO_VR_SUN_OCCLUDE (docs\SUN_FLARE.md "FAULT 19")
    // The game's flare prims are z-tested by the GS against a depth picture that this renderer no longer draws, so they showed through land. Here: a small disc round the sun (1.5 deg) is drawn at infinity (clip z = 0 = the far plane)
    // twice per eye, with occlusion queries: once without depth test (reference = the part inside the picture) and once depth-tested against the finished 3D picture (sky and clouds do not write depth). passed / reference = the free fraction,
    // ONE fraction from both eyes' sums, read at the next frame (the fence is waited), smoothed over about 0.1 s in game time (field steps). The star, glow, ghosts and the additive fade get that fraction x the sun's elevation factor
    // (none below the horizon, by L0) x SKYO_VR_FLARE_STRENGTH as vertex alpha; the star and ghosts are scaled about the sun by SKYO_VR_FLARE_SIZE; the flare prims are depth-tested at infinity so the covered part of the star is cut by depth.
    bool flare_depth_ = false;
    VkQueryPool sun_qp_ = VK_NULL_HANDLE, sun_ts_ = VK_NULL_HANDLE;
    VkBuffer sun_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory sun_mem_ = VK_NULL_HANDLE;
    Vertex *sun_ptr_ = nullptr;
    static constexpr std::uint32_t kSunVerts = 16384, kSunDisc = 72;
    bool sun_init_done_ = false, sun_use_ = false, sun_q_do_ = false, sun_q_pending_ = false, sun_ts_pending_ = false, sun_have_ = false, sun_raw_valid_ = false;
    int sun_q_eyes_ = 0;
    float sun_raw_ = 1.0f, sun_sm_ = 0.0f, sun_el_ = 1.0f, sun_f_ = 1.0f, sun_ref_n_ = 0.0f, sun_pass_n_ = 0.0f;
    std::uint64_t sun_last_field_ = 0, sun_log_n_ = 0;
    std::vector<Draw> sun_flare_, sun_fade_;
    Percentiles sun_gpu_ms_;

    // 0 below the horizon (L0 y down, ramp -0.5 .. +0.5 deg), 1 above; 1 when the light words read as zero
    float sun_elevation_factor() const {
        if (!mesh_) return 1.0f;
        const float *L = mesh_->far_light;
        const bool known = L[0] != 0.0f || L[4] != 0.0f || L[8] != 0.0f;
        const float t = known ? std::min(1.0f, std::max(0.0f, (-L[4] + 0.0087f) / 0.0175f)) : 1.0f;
        return t * t * (3.0f - 2.0f * t);
    }
    // the sea glitter wash follows the sun: its vertex alpha is scaled by the elevation factor (SKYO_VR_SUN_OCCLUDE)
    std::uint32_t sun_wash_rgba(std::uint32_t rgba) const {
        if (!skyo::SunCfg::get().occlude) return rgba;
        const float e = sun_elevation_factor();
        if (e >= 1.0f) return rgba;
        static bool once = false;
        if (!once) { once = true; std::fprintf(stderr, "[skyo-sun] glitter wash faded by the sun's elevation (first at factor %.3f, field %llu)\n", e, mesh_ ? static_cast<unsigned long long>(mesh_->field) : 0ull); }
        return sun_alpha(rgba, e);
    }
    void sun_init() {
        if (sun_init_done_) return;
        sun_init_done_ = true;
        make_buffer(sizeof(Vertex) * kSunVerts, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, sun_vb_, sun_mem_, reinterpret_cast<void **>(&sun_ptr_));
        if (skyo::SunCfg::get().occlude) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_OCCLUSION, qi.queryCount = 4;
            if (vkCreateQueryPool(dev_, &qi, nullptr, &sun_qp_) != VK_SUCCESS) sun_qp_ = VK_NULL_HANDLE;
        }
        if (far_qp_) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 2;
            if (vkCreateQueryPool(dev_, &qi, nullptr, &sun_ts_) != VK_SUCCESS) sun_ts_ = VK_NULL_HANDLE;
        }
        std::fprintf(stderr, "[skyo-sun] sun flare path ready: occlusion queries %s, vertex buffer %u vertices\n", sun_qp_ ? "ON" : "off", kSunVerts);
    }
    // the previous frame's counts (called after the fence wait in begin_cmd)
    void sun_poll() {
        if (sun_q_pending_ && sun_qp_) {
            std::uint64_t r[4] = {};
            const std::uint32_t n = static_cast<std::uint32_t>(sun_q_eyes_) * 2;
            if (vkGetQueryPoolResults(dev_, sun_qp_, 0, n, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
                double ref = 0, pas = 0;
                for (int e = 0; e < sun_q_eyes_; ++e) ref += static_cast<double>(r[2 * e]), pas += static_cast<double>(r[2 * e + 1]);
                sun_ref_n_ = static_cast<float>(ref), sun_pass_n_ = static_cast<float>(pas);
                sun_raw_ = ref > 0.0 ? static_cast<float>(std::min(1.0, pas / ref)) : 1.0f;   // the disc is outside the picture: nothing known, as the game
                sun_raw_valid_ = true;
            }
            sun_q_pending_ = false;
        }
        if (sun_ts_pending_ && sun_ts_) {
            std::uint64_t r[2] = {};
            if (vkGetQueryPoolResults(dev_, sun_ts_, 0, 2, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) sun_gpu_ms_.add(static_cast<double>(r[1] - r[0]) * far_ts_period_ * 1e-6);
            sun_ts_pending_ = false;
        }
    }
    static std::uint32_t sun_alpha(std::uint32_t rgba, float f) {
        const float a = static_cast<float>(rgba >> 24) * f;
        return (rgba & 0x00FFFFFFu) | (static_cast<std::uint32_t>(std::min(255.0f, std::max(0.0f, a + 0.5f))) << 24);
    }
    // before the eye passes (outside any render pass): the factors, the scaled copies of the flare and fade vertices, the query resets
    void sun_prepare() {
        const skyo::SunCfg &cfg = skyo::SunCfg::get();
        sun_use_ = sun_q_do_ = false;
        if (!cfg.active() || !mesh_ || stale_ || sm_only_own_ || mesh_->flare.empty()) { sun_have_ = false, sun_raw_valid_ = false; return; }
        sun_init();
        const bool occ = cfg.occlude;
        float f = cfg.strength;
        if (occ) {
            // the sun's elevation from the game's light 0 (y down: a negative y is up). Words read as zero = unknown = no limit. Ramp -0.5 .. +0.5 deg.
            sun_el_ = sun_elevation_factor();
            const bool measure = sun_qp_ && mesh_->sun_valid;
            if (measure && (mesh_->field != sun_last_field_ || !sun_have_)) {   // one smoothing step per game field (the replay and the 144 Hz display agree), tau 0.04 s
                const long long df = static_cast<long long>(mesh_->field) - static_cast<long long>(sun_last_field_);
                const float dt = sun_have_ && df > 0 ? std::min(0.2f, static_cast<float>(df) / 59.94f) : 0.0f;
                if (sun_raw_valid_) {
                    if (!sun_have_) sun_sm_ = sun_raw_, sun_have_ = true;
                    else sun_sm_ += (sun_raw_ - sun_sm_) * (1.0f - std::exp(-dt / 0.04f));
                }
                sun_last_field_ = mesh_->field;
            }
            if (!measure) sun_sm_ = 1.0f;   // no sun place: the depth test alone
            else if (!sun_have_) sun_sm_ = 0.0f;   // first picture of this appearance: nothing until the first count has come back
            f *= sun_sm_ * sun_el_;
            if (measure) {
                vkCmdResetQueryPool(cmd_, sun_qp_, 0, 4);
                sun_q_do_ = true, sun_q_eyes_ = eye_n_;
                if (sun_ts_) vkCmdResetQueryPool(cmd_, sun_ts_, 0, 2);
            }
        }
        sun_f_ = f;
        // the disc (a fan of 24 triangles, 100 m ahead, radius for 1.5 deg), then the flare, then the fade
        std::uint32_t n = 0;
        auto put = [&](const Vertex &v) -> Vertex * { return n < kSunVerts ? &(sun_ptr_[n++] = v) : nullptr; };
        // I245 (SKYO_VR_SUN_ALIGN, default 1 since B284; 0 = off): the game places its sun about 48 km from the sea-level point under the plane, so the higher the plane, the lower its star stands (1 deg at 900 m, 11 deg at 9 km).
        // The whole flare is moved to the light's own direction, where our sky's sun, the glitter and the shadows are.
        float alx = 0.0f, aly = 0.0f;
        static const bool sun_align = env_num("SKYO_VR_SUN_ALIGN", 1.0) != 0.0;
        if (sun_align && mesh_->sun_valid && mesh_->far_valid) {
            const float *fl = mesh_->far_light, *m = mesh_->far_m, l[3] = {fl[0], fl[4], fl[8]};
            const float dx = l[0] * m[0] + l[1] * m[3] + l[2] * m[6], dy = -(l[0] * m[1] + l[1] * m[4] + l[2] * m[7]), dz = -(l[0] * m[2] + l[1] * m[5] + l[2] * m[8]);
            if (dz < -0.2f) {
                const float ox = -100.0f * dx / dz - mesh_->sun_x, oy = -100.0f * dy / dz - mesh_->sun_y;
                if (ox * ox + oy * oy < 60.0f * 60.0f) alx = ox, aly = oy;   // a larger step is not the height error: leave the game's place
            }
        }
        const float sx = mesh_->sun_valid ? mesh_->sun_x + alx : 0.0f, sy = mesh_->sun_valid ? mesh_->sun_y + aly : 0.0f, rad = 100.0f * std::tan(1.5f * 3.14159265f / 180.0f);
        for (int i = 0; i < 24; ++i) {
            const float a0 = 6.2831853f * i / 24.0f, a1 = 6.2831853f * (i + 1) / 24.0f;
            Vertex c{sx, sy, -100.0f, 0, 0, 0xFFFFFFFFu, 1.0f}, p0{sx + rad * std::cos(a0), sy + rad * std::sin(a0), -100.0f, 0, 0, 0xFFFFFFFFu, 1.0f}, p1{sx + rad * std::cos(a1), sy + rad * std::sin(a1), -100.0f, 0, 0, 0xFFFFFFFFu, 1.0f};
            put(c), put(p0), put(p1);
        }
        sun_flare_.clear(), sun_fade_.clear();
        const float S = cfg.size, ctrx = sx, ctry = sy;
        for (const Draw &d : mesh_->flare) {
            Draw nd = d;
            nd.first = n;
            for (std::uint32_t i = 0; i < d.count && n < kSunVerts; ++i) {
                Vertex v = mesh_->verts[d.first + i];
                v.x += alx, v.y += aly;
                if (mesh_->sun_valid && S != 1.0f) v.x = ctrx + S * (v.x - ctrx), v.y = ctry + S * (v.y - ctry);
                v.rgba = sun_alpha(v.rgba, f);
                sun_ptr_[n++] = v;
            }
            nd.count = n - nd.first;
            if (occ) nd.key.depth_test = (d.key.tme && !cfg.ghost_depth) ? 0 : 1;   // the star's rays always; the ghosts per SKYO_VR_FLARE_GHOST_DEPTH
            sun_flare_.push_back(nd);
        }
        for (const Draw &d : mesh_->fade) {   // the additive whole-screen fade = the sun's glow wash; a subtractive one (the game's fade pair) is kept as it is
            Draw nd = d;
            nd.first = n;
            const bool add = d.key.blend == 2;
            for (std::uint32_t i = 0; i < d.count && n < kSunVerts; ++i) {
                Vertex v = mesh_->verts[d.first + i];
                if (add) v.rgba = sun_alpha(v.rgba, f);
                sun_ptr_[n++] = v;
            }
            nd.count = n - nd.first;
            sun_fade_.push_back(nd);
        }
        if (n >= kSunVerts) std::fprintf(stderr, "[skyo-sun] WARNING: vertex buffer full (%u): part of the flare is not drawn\n", kSunVerts);
        sun_use_ = true;
        static const bool log_all = std::getenv("SKYO_VR_SUN_LOG") != nullptr;   // test: one line per picture
        if (log_all || sun_log_n_ < 4 || (sun_log_n_ % 240) == 0)
            std::fprintf(stderr, "[skyo-sun] field %llu: sun at (%.2f %.2f) m, ref %.0f passed %.0f samples, raw %.3f smoothed %.3f elevation factor %.3f (L0 y %.4f), strength %.2f size %.2f -> alpha factor %.3f (%zu flare draws, %zu fade draws)%s\n",
                         static_cast<unsigned long long>(mesh_->field), sx, sy, sun_ref_n_, sun_pass_n_, sun_raw_, sun_sm_, sun_el_, mesh_->far_light[4], cfg.strength, S, f, sun_flare_.size(), sun_fade_.size(), mesh_->sun_valid ? "" : " (no star centre found)");
        ++sun_log_n_;
    }
    // inside the eye's render pass: the two disc draws with occlusion queries
    void sun_query_eye(int e, const Mat4 &proj, const Mat4 &sky_view) {
        Mat4 v = mul(proj, sky_view);
        v.m[2] = v.m[6] = v.m[10] = v.m[14] = 0.0f;   // clip z = 0: the far plane (reversed Z), where nothing but the sky is
        PushConstants pc{};
        std::memcpy(pc.vp, v.m, sizeof pc.vp);
        pc.q[0] = srgb_ ? 1.0f : 0.0f;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &sun_vb_, &zero);
        std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        for (int pass = 0; pass < 2; ++pass) {
            DrawKey k;
            k.color_write = 0, k.depth_write = 0, k.depth_test = static_cast<std::uint8_t>(pass);
            push_draw(k, 0, pc, cur_pipe, cur_smp, cur_set, false);
            vkCmdBeginQuery(cmd_, sun_qp_, static_cast<std::uint32_t>(e * 2 + pass), 0);
            vkCmdDraw(cmd_, kSunDisc, 1, 0, 0);
            vkCmdEndQuery(cmd_, sun_qp_, static_cast<std::uint32_t>(e * 2 + pass));
        }
        sun_q_pending_ = true;
    }

    bool stale_ = false;

    void begin_cmd() {
        const auto t0 = Clock::now();
        vk_check(vkWaitForFences(dev_, 1, &fence_, VK_TRUE, UINT64_MAX), "vkWaitForFences");
        vkResetFences(dev_, 1, &fence_);
        skyo::rpt::frame_done();   // B146
        pf_last_fence_ = ms_between(t0, Clock::now());
        fence_ms_.add(pf_last_fence_);
        pf_poll();   // B175
        dyn_poll();   // B178
        if (far_ts_pending_ && far_qp_) {   // the previous frame's GPU timestamps (the fence has been waited)
            std::uint64_t r[6] = {};
            if (vkGetQueryPoolResults(dev_, far_qp_, 0, 6, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
                far_gpu_ms_.add(static_cast<double>((r[1] - r[0]) + (r[3] - r[2])) * far_ts_period_ * 1e-6);
                eyes_gpu_ms_.add(static_cast<double>(r[5] - r[4]) * far_ts_period_ * 1e-6);
                (ts_flash_ ? lt_flash_ms_ : lt_calm_ms_).add(static_cast<double>(r[5] - r[4]) * far_ts_period_ * 1e-6);   // B59: single pictures inside a lightning flash against the rest (summary at the end of each window)
            }
            far_ts_pending_ = false;
        }
        if (panel_ts_pending_ && panel_qp_) {
            std::uint64_t r[2] = {};
            if (vkGetQueryPoolResults(dev_, panel_qp_, 0, 2, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) panel_gpu_ms_.add(static_cast<double>(r[1] - r[0]) * far_ts_period_ * 1e-6);
            panel_ts_pending_ = false;
        }
        sun_poll();
        sea2_poll();
        ufo_poll();
        sh_poll();
        cloud_poll();   // B242
        vkResetCommandBuffer(cmd_, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vk_check(vkBeginCommandBuffer(cmd_, &bi), "vkBeginCommandBuffer");
        if (cloud_img_[0]) cloud_images_ready();   // B242: a picture before the first sky frame already has the cloud pictures bound
    }
    void end_submit() {
        vk_check(vkEndCommandBuffer(cmd_), "vkEndCommandBuffer");
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1, si.pCommandBuffers = &cmd_;
        vk_check(vkQueueSubmit(queue_, 1, &si, fence_), "vkQueueSubmit");
    }

    void update_stale(bool &changed) {
        if (!mesh_) { stale_ = true; return; }
        const double age = ms_between(mesh_time_, Clock::now()) / 1000.0;
        const bool s = age > env_num("SKYO_VR_STALE_S", 2.0);
        if (s != stale_) {
            std::fprintf(stderr, "[skyo-vr] world %s (no new field for %.1f s)\n", s ? "hidden: the game is not drawing 3D (menu / movie / pause)" : "shown again", age);
            changed = true;
        }
        stale_ = s;
    }

    // ------------------------------------------------------------------------------------------------ far land (docs\FAR_LAND.md)
    // build\farland\farland.bin (tools\farland\build_farland.py): per land chunk 3 LODs, baked vertex colours, chunk-local metres. Drawn before the game's own world list with a per-chunk
    // matrix: eye-from-mesh * mesh-from-chunk, where mesh-from-chunk = the game's view (world - eye) * M, the same axes / scale the unprojected tapped prims use. SKYO_VR_FARLAND=0: none of this exists.
    // docs\FAR_TEX.md (version 2 file): L0 = every decoded triangle with the game's UVs, base colour + normal (lit at run time), drawn in groups per (texture, wrap, tint); L1 / L2 sample a per-chunk albedo map
    // (uv = chunk xz / 4000). SKYO_VR_FARLAND_TEX / _MAP / _LIGHT switch the three parts off one by one (0 = flat mean colours / per-vertex mean albedo / the one-light fit).
    struct FarVertex { float x, y, z, u, v; std::uint32_t rgba, nrm; };
    static_assert(sizeof(FarVertex) == 28, "far vertex");
    struct FarLod { std::uint32_t nidx = 0, first = 0; std::int32_t voff = 0; };
    struct FarGroup { std::uint32_t tex, wrap, first, count; std::uint8_t tint[4]; std::uint32_t real = 0, side[4] = {0, 0, 0, 0}; /* version 3 file (the ring file, SKYO_VR_LAND_OWN): count = real + side[0..3] index counts, in that order in the index list; real = 0 in a version 2 file */ };
    struct FarChunk { int x = 0, z = 0; float ymin = 0, ymax = 0; std::uint64_t alb_off = 0; FarLod lod[3]; std::uint32_t grp0 = 0, ngrp = 0; std::uint64_t vo0 = 0, io0 = 0; std::uint32_t nv0 = 0, ni0 = 0; /* L0 file offsets / counts: the sea bed map (vr_sea.inc) */ std::uint32_t odd = 0; /* version 3: triangles drawn untextured (op 0x6f / undecodable texture index) */ };
    struct FarTex { std::uint16_t w = 0, h = 0; std::uint64_t off = 0; GpuTex gpu; bool queued = false; };
    static constexpr std::uint32_t kFarNoTex = 0xFFFFFFFFu;
    // B191 SKYO_VR_FARWATER_COLOR: the land squares whose untextured "odd" group (texture index >= 328) is water, so that the far land paints it in the water's colour, not the square's rock colour (the file does
    // not store the index; squares and heights from SO.MPD, docs\FAR_TEX.md "B191"). lo = the kind below split (all of it when split = 0), hi = the kind above split (metres above the sea).
    enum : int { kWater336, kWater337, kWater339, kWater340, kWaterNone /* keeps the rock colour (fence 329) */ };
    struct FarWaterSq { std::uint8_t x, z, lo; std::uint16_t split; std::uint8_t hi; };
    static constexpr FarWaterSq kFarWater[] = {
        {19, 11, kWater336}, {19, 12, kWater336}, {20, 12, kWater336}, {21, 12, kWater336}, {22, 12, kWater336}, {20, 13, kWater336}, {21, 13, kWater336}, {22, 13, kWater336}, {21, 14, kWater336}, {22, 14, kWater336},
        {28, 16, kWater336}, {25, 17, kWater336}, {27, 17, kWater336}, {28, 17, kWater336}, {28, 18, kWater336}, {28, 19, kWater336},
        {26, 34, kWater337}, {24, 35, kWater337}, {25, 35, kWater337}, {26, 35, kWater337}, {21, 55, kWater337}, {21, 56, kWater337},
        {16, 15, kWater339}, {17, 15, kWater339}, {18, 15, kWater339}, {20, 15, kWater339}, {16, 16, kWater339}, {17, 16, kWater339}, {18, 16, kWater339}, {19, 16, kWater339}, {20, 16, kWater339},
        {16, 17, kWater339}, {18, 17, kWater339}, {19, 17, kWater339}, {20, 17, kWater339}, {29, 17, kWater339}, {30, 17, kWater339}, {31, 17, kWater339}, {16, 18, kWater339}, {16, 20, kWater339}, {16, 21, kWater339},
        {7, 35, kWater339}, {8, 35, kWater339}, {6, 36, kWater339}, {8, 37, kWater339}, {9, 37, kWater339}, {8, 38, kWater339}, {9, 38, kWater339}, {8, 39, kWater339}, {9, 42, kWater339}, {10, 42, kWater339}, {12, 55, kWater339},
        // mixed squares: the two kinds lie at different heights
        {21, 15, kWater336, 150, kWater339}, {16, 19, kWater339, 80, kWaterNone}, {7, 36, kWater339, 400, kWater340}, {8, 36, kWater339, 400, kWater340}, {7, 37, kWater339, 400, kWater340},
    };
    static const FarWaterSq *far_water_sq(int x, int z) {
        for (const FarWaterSq &w : kFarWater) if (w.x == x && w.z == z) return &w;
        return nullptr;
    }
    // tint for one kind (far.frag, untextured branch). 336 / 337: the game sends constant white, unlit, texel alpha 128 -> the texture's mean x 255 / 128 as it stands (tint.a = -1). 339 / 340: the game modulates
    // the texture with the lit vertex colour and blends it over the bed with the texel alpha -> tint = texture mean / 128 (grey: 220.34, 158.43), tint.a = half the mean alpha (119.75, 108) / 128.
    static void far_water_tint(int kind, float *t, const float *wl) {   // wl (B192, SKYO_VR_WATER_LIGHT): the scene's light relative to day, on the two unlit ones
        if (kind == kWater336) t[0] = wl[0] * 117.0f / 255.0f, t[1] = wl[1] * 101.0f / 255.0f, t[2] = wl[2] * 84.4f / 255.0f, t[3] = -1.0f;
        else if (kind == kWater337) t[0] = wl[0] * 89.2f / 255.0f, t[1] = wl[1] * 134.5f / 255.0f, t[2] = wl[2] * 152.2f / 255.0f, t[3] = -1.0f;
        else if (kind == kWater339) t[0] = t[1] = t[2] = 220.34f / 128.0f, t[3] = 0.5f * 119.75f / 128.0f;
        else if (kind == kWater340) t[0] = t[1] = t[2] = 158.43f / 128.0f, t[3] = 0.5f * 108.0f / 128.0f;
    }
    bool far_water_on_ = true;   // SKYO_VR_FARWATER_COLOR (default 1; 0 = the rock colour, as before)
    std::vector<FarChunk> far_chunks_;
    // B283 SKYO_VR_FAR_TUNNEL (0 = default; 1 = as before): land squares x 32..39, z 9 are the storm tunnel (another place in the story, 865..2118 m up with no land beneath;
    // docs\OPEN_WORLD.md section 5). Seen from the rest of the world it floats in the sky, so it is drawn and shadowed only while the eye is in its own area (squares x >= 31, z <= 10).
    bool far_tunnel_hidden(const Mesh &ms, int x, int z) const {
        static const bool all = [] { const char *v = std::getenv("SKYO_VR_FAR_TUNNEL"); const bool on = v && v[0] == '1';
            std::fprintf(stderr, "[skyo-far] storm tunnel squares (SKYO_VR_FAR_TUNNEL=%d): %s\n", on ? 1 : 0, on ? "drawn from everywhere, as before" : "drawn only from their own area"); return on; }();
        if (all || z != 9 || x < 32 || x > 39) return false;
        return ms.far_eye[0] < 31 * 4000.0 || ms.far_eye[2] >= 11 * 4000.0;
    }
    std::vector<FarGroup> far_groups_;
    // B80: sea-level skirts (build\farland\farland_seaskirt.bin, tools\farland\build_seaskirt.py): an extension of the ring file, extra faces on the chunk sides that face open sea. Drawn after the land when
    // skyo::opt::smart_skirts_on() (SKYO_FAR_SKIRT_SEA, or the DRAW DISTANCE step SMART). The ring file is not touched.
    struct XLod { std::uint32_t nidx = 0, first = 0; std::int32_t voff = 0; };
    struct XGroup { std::uint32_t grp, first, count; };
    struct XChunk { XLod lod[3]; std::uint32_t g0 = 0, ng = 0; bool has = false; };
    std::vector<XChunk> far_x_;      // per far_chunks_ entry
    std::vector<XGroup> far_xg_;
    VkBuffer far_xvb_ = VK_NULL_HANDLE, far_xib_ = VK_NULL_HANDLE;
    VkDeviceMemory far_xvmem_ = VK_NULL_HANDLE, far_ximem_ = VK_NULL_HANDLE;
    bool far_x_ready_ = false;
    std::uint64_t far_x_tris_drawn_ = 0;
    int far_ver_ = 2;                       // the farland file's version (3 = the ring file with skirts split off, tools\farland\build_farland.py --split-skirts)
    std::vector<std::int32_t> far_by_xz_;   // chunk (x, z) -> index in far_chunks_ (z * 40 + x), -1 = none
    std::vector<FarTex> far_tex_;
    std::vector<GpuTex> far_alb_;
    std::vector<std::uint8_t> far_alb_queued_;
    std::vector<std::uint32_t> far_need_tex_, far_need_alb_;
    std::uint32_t far_cur_tex_ = 0, far_cur_alb_ = 0, far_alb_res_ = 256;
    std::uint32_t far_tex_resident_ = 0, far_alb_resident_ = 0;
    VkDeviceSize far_tex_bytes_ = 0, far_alb_bytes_ = 0, far_vb_bytes_ = 0, far_ib_bytes_ = 0;
    std::FILE *far_file_ = nullptr;
    bool far_tex_on_ = true, far_map_on_ = true, far_light_on_ = true;
    int far_ring_ = 0, far_ring_lod_ = 0;   // RING test: which LOD the overlay draws (SKYO_VR_FARLAND_RING_LOD 0..2)
    float far_ring_lift_ = 3e-4f;   // RING test: depth bias (z *= 1 + bias, reversed Z: nearer) so that our copy wins over the game's depth
    VkDeviceSize far_budget_ = 12ull << 20;
    VkShaderModule far_vs_ = VK_NULL_HANDLE, far_fs_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_far_ = VK_NULL_HANDLE;
    VkPipelineLayout far_layout_ = VK_NULL_HANDLE;
    VkBuffer far_ubo_ = VK_NULL_HANDLE;
    VkDeviceMemory far_ubo_mem_ = VK_NULL_HANDLE;
    float *far_ubo_ptr_ = nullptr;
    VkDescriptorPool far_ubo_pool_ = VK_NULL_HANDLE;
    VkDescriptorSet far_ubo_set_ = VK_NULL_HANDLE;
    VkQueryPool far_qp_ = VK_NULL_HANDLE;   // GPU timestamps: 0/1 eye 0 far land, 2/3 eye 1 far land, 4/5 whole record_eyes
    float far_ts_period_ = 1.0f;
    bool far_ts_pending_ = false;
    Percentiles far_gpu_ms_, eyes_gpu_ms_, lt_flash_ms_, lt_calm_ms_;
    bool ts_flash_ = false;
    VkQueryPool panel_qp_ = VK_NULL_HANDLE;   // HUD2: GPU timestamps around the panel passes (0 start, 1 end of record_panel), read at the next begin_cmd
    bool panel_ts_pending_ = false;
    Percentiles panel_gpu_ms_;
    float far_light_last_[28] = {};
    int far_light_logs_ = 0;
    bool far_light_zero_logged_ = false;
    VkBuffer far_vb_ = VK_NULL_HANDLE, far_ib_ = VK_NULL_HANDLE;
    VkDeviceMemory far_vmem_ = VK_NULL_HANDLE, far_imem_ = VK_NULL_HANDLE;
    bool far_ready_ = false;
    float far_l0_ = 14000.0f, far_l1_ = 45000.0f;
    std::uint32_t far_stat_chunks_ = 0, far_stat_tris_ = 0, far_stat_skipped_ring_ = 0, far_stat_culled_ = 0, far_stat_lod_[3] = {};
    std::uint32_t far_stat_draws_ = 0, far_stat_groups_tex_ = 0, far_stat_groups_tint_ = 0, far_stat_map_ = 0, far_stat_flat_ = 0, far_stat_miss_tex_ = 0, far_stat_miss_alb_ = 0, far_stat_ring_drawn_ = 0;
    Percentiles far_ms_;

    std::string far_file_path() {
        std::vector<std::string> c;
        if (const char *p = env("SKYO_VR_FARLAND_FILE")) return p;
        std::vector<const char *> names = {"farland.bin"};
        if (land_own_requested()) names.insert(names.begin(), "farland_ring.bin");   // SKYO_VR_LAND_OWN needs the version 3 file (skirts split off); the switch off never looks for it
        char exe[MAX_PATH] = {};
        std::string dir0;
        if (GetModuleFileNameA(nullptr, exe, MAX_PATH)) {
            std::string e = exe;
            for (char &ch : e) if (ch == '\\') ch = '/';
            dir0 = e.substr(0, e.rfind('/') == std::string::npos ? 0 : e.rfind('/'));
        }
        for (const char *nm : names) {
            const std::string n = nm;
            c.push_back("build/farland/" + n), c.push_back("../../build/farland/" + n), c.push_back(n);
            if (!dir0.empty()) c.push_back(dir0 + "/" + n), c.push_back(dir0 + "/../../../../build/farland/" + n), c.push_back(dir0 + "/../../../../../build/farland/" + n);
        }
        for (const std::string &p : c) if (std::FILE *f = std::fopen(p.c_str(), "rb")) { std::fclose(f); return p; }
        return c.empty() ? std::string() : c[0];
    }

    static bool env_switch(const char *n) { const char *v = env(n); return !(v && v[0] == '0' && !v[1]); }   // default on: only "0" turns it off

    void create_far_gpu() {
        far_vs_ = shader(k_far_vert_spv, sizeof k_far_vert_spv);
        far_fs_ = shader(k_far_frag_spv, sizeof k_far_frag_spv);
        VkDescriptorSetLayoutBinding ub{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 1, dl.pBindings = &ub;
        vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &set_far_), "vkCreateDescriptorSetLayout(far)");
        const VkDescriptorSetLayout sl[3] = {set_tex_, set_smp_, set_far_};
        VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};   // B75: + org (the shadow variant's) and fog (the PC OPTIONS fog / draw limit)
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 3, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pcr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &far_layout_), "vkCreatePipelineLayout(far)");
        void *mp = nullptr;
        make_buffer(256, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, far_ubo_, far_ubo_mem_, &mp);
        far_ubo_ptr_ = static_cast<float *>(mp);
        std::memset(far_ubo_ptr_, 0, 256);
        {
            VkPhysicalDeviceProperties pr;
            vkGetPhysicalDeviceProperties(gpu_, &pr);
            far_ts_period_ = pr.limits.timestampPeriod;
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 6;
            if (pr.limits.timestampComputeAndGraphics && far_ts_period_ > 0.0f) vkCreateQueryPool(dev_, &qi, nullptr, &far_qp_);
            if (far_qp_) { qi.queryCount = 2; vkCreateQueryPool(dev_, &qi, nullptr, &panel_qp_); }
            if (far_qp_ && !flat_ && perf_split_env()) {   // B175
                qi.queryCount = kPfQueries;
                if (vkCreateQueryPool(dev_, &qi, nullptr, &pf_qp_) != VK_SUCCESS) pf_qp_ = VK_NULL_HANDLE;
                if (pf_qp_) std::fprintf(stderr, "[skyo-perf] SKYO_VR_PERF_SPLIT on (default; 0 = off): eye GPU split, record time without the fence wait, game steps/s and see-through counts on the per-second lines (log only)\n");
            }
        }
        VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 1, dpi.poolSizeCount = 1, dpi.pPoolSizes = &ps;
        vk_check(vkCreateDescriptorPool(dev_, &dpi, nullptr, &far_ubo_pool_), "vkCreateDescriptorPool(far)");
        VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        a.descriptorPool = far_ubo_pool_, a.descriptorSetCount = 1, a.pSetLayouts = &set_far_;
        vk_check(vkAllocateDescriptorSets(dev_, &a, &far_ubo_set_), "vkAllocateDescriptorSets(far)");
        VkDescriptorBufferInfo bi{far_ubo_, 0, 112};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = far_ubo_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
    }

    void make_device_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer &buf, VkDeviceMemory &mem) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = size, bi.usage = usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        vk_check(vkCreateBuffer(dev_, &bi, nullptr, &buf), "vkCreateBuffer(device)");
        VkMemoryRequirements rq;
        vkGetBufferMemoryRequirements(dev_, buf, &rq);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = rq.size;
        ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vk_check(vkAllocateMemory(dev_, &ai, nullptr, &mem), "vkAllocateMemory(device buffer)");
        vk_check(vkBindBufferMemory(dev_, buf, mem, 0), "vkBindBufferMemory(device)");
    }

    static std::uint32_t rd32(const std::uint8_t *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
    static std::uint64_t rd64(const std::uint8_t *p) { std::uint64_t v; std::memcpy(&v, p, 8); return v; }

    // B80: the sea skirt extension file (next to the ring file, or SKYO_FAR_SKIRT_FILE). Missing file or a switch that is 0: nothing, with a log line.
    void create_far_ext(const std::string &ring_path) {
        if (!skyo::opt::cliff_data_wanted()) { std::fprintf(stderr, "[skyo-smart] SKYO_FAR_SKIRT_SEA=0 in the environment: sea-level skirts not loaded\n"); return; }
        if (far_ver_ != 3) { std::fprintf(stderr, "[skyo-smart] sea-level skirts need the version 3 ring file: not loaded\n"); return; }
        std::string xp;
        if (const char *e = env("SKYO_FAR_SKIRT_FILE")) xp = e;
        else { const std::size_t k = ring_path.find_last_of("/\\"); xp = (k == std::string::npos ? std::string() : ring_path.substr(0, k + 1)) + "farland_seaskirt.bin"; }
        std::FILE *f = std::fopen(xp.c_str(), "rb");
        if (!f) { std::fprintf(stderr, "[skyo-smart] sea-level skirt file %s not found (python tools\\farland\\build_seaskirt.py): SMART has no skirts\n", xp.c_str()); return; }
        std::vector<std::uint8_t> d;
        std::fseek(f, 0, SEEK_END); const long sz = std::ftell(f); std::fseek(f, 0, SEEK_SET);
        d.resize(sz > 0 ? static_cast<std::size_t>(sz) : 0);
        if (d.size() < 16 || std::fread(d.data(), 1, d.size(), f) != d.size()) d.clear();
        std::fclose(f);
        if (d.size() < 16 || std::memcmp(d.data(), "SKSE", 4) || rd32(d.data() + 4) != 1) { std::fprintf(stderr, "[skyo-smart] %s is not a SKSE version 1 file: no skirts\n", xp.c_str()); return; }
        const std::uint32_t n = rd32(d.data() + 8);
        std::uint64_t tv = 0, ti = 0;
        for (std::uint32_t i = 0; i < n; ++i) { const std::uint8_t *e = d.data() + 16 + 88ull * i; for (int l = 0; l < 3; ++l) tv += rd32(e + 4 + 24 * l), ti += rd32(e + 8 + 24 * l); }
        if (!tv || !ti) return;
        void *mv = nullptr, *mi = nullptr;
        make_buffer(tv * sizeof(FarVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, far_xvb_, far_xvmem_, &mv);
        make_buffer(ti * 4, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, far_xib_, far_ximem_, &mi);
        far_x_.assign(far_chunks_.size(), XChunk{});
        std::int32_t vcur = 0; std::uint32_t icur = 0; std::uint32_t nchunk = 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint8_t *e = d.data() + 16 + 88ull * i;
            std::uint16_t x, z; std::memcpy(&x, e, 2), std::memcpy(&z, e + 2, 2);
            const std::int32_t ci = (x < 40 && z < 70) ? far_by_xz_[z * 40 + x] : -1;
            if (ci < 0) continue;
            XChunk &X = far_x_[ci]; X.has = true; ++nchunk;
            for (int l = 0; l < 3; ++l) {
                const std::uint32_t nv = rd32(e + 4 + 24 * l), ni = rd32(e + 8 + 24 * l);
                const std::uint64_t vo = rd64(e + 12 + 24 * l), io = rd64(e + 20 + 24 * l);
                if (!ni) continue;
                std::memcpy(static_cast<std::uint8_t *>(mv) + static_cast<std::size_t>(vcur) * sizeof(FarVertex), d.data() + vo, static_cast<std::size_t>(nv) * sizeof(FarVertex));
                std::memcpy(static_cast<std::uint8_t *>(mi) + static_cast<std::size_t>(icur) * 4, d.data() + io, static_cast<std::size_t>(ni) * 4);
                X.lod[l].nidx = ni, X.lod[l].first = icur, X.lod[l].voff = vcur;
                vcur += static_cast<std::int32_t>(nv), icur += ni;
            }
            const std::uint32_t ng = rd32(e + 76); const std::uint64_t go = rd64(e + 80);
            X.g0 = static_cast<std::uint32_t>(far_xg_.size()), X.ng = ng;
            for (std::uint32_t k = 0; k < ng; ++k) far_xg_.push_back(XGroup{rd32(d.data() + go + 12ull * k), rd32(d.data() + go + 12ull * k + 4), rd32(d.data() + go + 12ull * k + 8)});
        }
        far_x_ready_ = nchunk > 0;
        std::fprintf(stderr, "[skyo-smart] sea-level skirts loaded from %s: %u chunks, %llu vertices, %llu triangles (drawn only while the CLIFF FACES row / SKYO_FAR_SKIRT_SEA is on; now %s)\n", xp.c_str(), nchunk,
                     static_cast<unsigned long long>(tv), static_cast<unsigned long long>(ti / 3), skyo::opt::smart_skirts_on() ? "ON" : "off");
    }

    // B88: no usable far land file (the launcher's far-land tick was off): the PC OPTIONS menu hides SHADOWS, CLIFF FACES and the SMART step (SKYO_OPT_FAR_HIDE=0 keeps them)
    void far_missing_note() {
        skyo::opt::g_far_missing = true;
        std::fprintf(stderr, "[skyo-far] no far land: PC OPTIONS %s SHADOWS, CLIFF FACES and the DRAW DISTANCE step SMART (they need the far land; SKYO_OPT_FAR_HIDE=0 shows them anyway)\n", skyo::opt::far_hidden() ? "hides" : "keeps");
    }
    void create_farland() {
        if (!farland_requested()) { std::fprintf(stderr, "[skyo-far] SKYO_VR_FARLAND off (not set or 0): far land not loaded, old behaviour\n"); return; }
        far_l0_ = static_cast<float>(env_num("SKYO_VR_FARLAND_L0", 20000.0)), far_l1_ = static_cast<float>(env_num("SKYO_VR_FARLAND_L1", 45000.0));
        far_tex_on_ = env_switch("SKYO_VR_FARLAND_TEX"), far_map_on_ = env_switch("SKYO_VR_FARLAND_MAP"), far_light_on_ = env_switch("SKYO_VR_FARLAND_LIGHT"), far_water_on_ = env_switch("SKYO_VR_FARWATER_COLOR");
        far_ring_ = static_cast<int>(env_num("SKYO_VR_FARLAND_RING", 0)), far_ring_lod_ = std::min(2, std::max(0, static_cast<int>(env_num("SKYO_VR_FARLAND_RING_LOD", 0)))), far_ring_lift_ = static_cast<float>(env_num("SKYO_VR_FARLAND_RING_BIAS", 3e-4));
        far_budget_ = static_cast<VkDeviceSize>(env_num("SKYO_VR_FARLAND_UPLOAD_MB", 12.0) * 1048576.0);
        const std::string path = far_file_path();
        far_file_ = std::fopen(path.c_str(), "rb");
        if (!far_file_) { std::fprintf(stderr, "[skyo-far] FARLAND: file %s not found (SKYO_VR_FARLAND_FILE; build it with tools\\farland\\build_farland.py): far land OFF\n", path.c_str()); far_missing_note(); return; }
        std::uint8_t hdr[32] = {};
        if (std::fread(hdr, 1, 32, far_file_) != 32 || std::memcmp(hdr, "SKFL", 4) || (rd32(hdr + 4) != 2 && rd32(hdr + 4) != 3) || !rd32(hdr + 8)) {
            std::fprintf(stderr, "[skyo-far] FARLAND: %s is not a version 2 / 3 farland file (rebuild it with tools\\farland\\build_farland.py): far land OFF\n", path.c_str());
            std::fclose(far_file_), far_file_ = nullptr;
            far_missing_note();
            return;
        }
        const std::uint32_t n = rd32(hdr + 8), ntex = rd32(hdr + 12);
        far_ver_ = static_cast<int>(rd32(hdr + 4));
        far_alb_res_ = rd32(hdr + 16);
        std::vector<std::uint8_t> tt(16ull * ntex), dir(104ull * n), oddt(far_ver_ == 3 ? 4ull * n : 0ull);
        if (std::fread(tt.data(), 1, tt.size(), far_file_) != tt.size() || std::fread(dir.data(), 1, dir.size(), far_file_) != dir.size() || (far_ver_ == 3 && std::fread(oddt.data(), 1, oddt.size(), far_file_) != oddt.size())) {
            std::fprintf(stderr, "[skyo-far] FARLAND: %s is truncated: far land OFF\n", path.c_str());
            std::fclose(far_file_), far_file_ = nullptr;
            far_missing_note();
            return;
        }
        far_tex_.resize(ntex);
        for (std::uint32_t i = 0; i < ntex; ++i) {
            std::uint16_t w, h;
            std::memcpy(&w, tt.data() + 16 * i, 2), std::memcpy(&h, tt.data() + 16 * i + 2, 2);
            far_tex_[i].w = w, far_tex_[i].h = h, far_tex_[i].off = rd64(tt.data() + 16 * i + 8);
        }
        std::uint64_t tv = 0, ti = 0, tris0 = 0, tris_all = 0, ngr = 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint8_t *e = dir.data() + 104ull * i;
            for (int l = 0; l < 3; ++l) {
                const std::uint32_t nv = rd32(e + 20 + 24 * l), ni = rd32(e + 24 + 24 * l);
                tv += nv, ti += ni, tris_all += ni / 3;
                if (l == 0) tris0 += ni / 3;
                if (l == 0 && skyo::cave::land_on()) if (const auto it = cave_land_.find(i); it != cave_land_.end() && it->second.nv >= nv) tv += it->second.nv - nv, ti += static_cast<std::int64_t>(it->second.ni) - ni;   // B274
            }
            ngr += rd32(e + 92);
        }
        far_vb_bytes_ = tv * sizeof(FarVertex), far_ib_bytes_ = ti * 4;
        create_far_gpu();
        make_device_buffer(far_vb_bytes_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, far_vb_, far_vmem_);
        make_device_buffer(far_ib_bytes_, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, far_ib_, far_imem_);
        // fill the device-local buffers through the 64 MB staging buffer (nothing else uses it yet)
        VkCommandBuffer ucmd = VK_NULL_HANDLE;
        {
            VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            cai.commandPool = pool_, cai.commandBufferCount = 1;
            vk_check(vkAllocateCommandBuffers(dev_, &cai, &ucmd), "vkAllocateCommandBuffers(far upload)");
        }
        std::vector<VkBufferCopy> cv, ci2;
        VkDeviceSize cursor = 0;
        bool began = false;
        auto flush = [&]() {
            if (!began) return;
            if (!cv.empty()) vkCmdCopyBuffer(ucmd, staging_, far_vb_, static_cast<std::uint32_t>(cv.size()), cv.data());
            if (!ci2.empty()) vkCmdCopyBuffer(ucmd, staging_, far_ib_, static_cast<std::uint32_t>(ci2.size()), ci2.data());
            vk_check(vkEndCommandBuffer(ucmd), "vkEndCommandBuffer(far upload)");
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            si.commandBufferCount = 1, si.pCommandBuffers = &ucmd;
            vk_check(vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit(far upload)");
            vk_check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle(far upload)");
            cv.clear(), ci2.clear(), cursor = 0, began = false;
        };
        auto blob = [&](std::uint64_t file_off, std::uint64_t bytes, std::uint64_t dst, bool vtx, std::FILE *from = nullptr) {
            if (!from) from = far_file_;
            if (!bytes) return;
            if (cursor + bytes > kStagingBytes) flush();
            if (!began) {
                vkResetCommandBuffer(ucmd, 0);
                VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
                bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                vk_check(vkBeginCommandBuffer(ucmd, &bi), "vkBeginCommandBuffer(far upload)");
                began = true;
            }
#ifdef _WIN32
            _fseeki64(from, static_cast<__int64>(file_off), SEEK_SET);
#else
            fseeko(from, static_cast<off_t>(file_off), SEEK_SET);
#endif
            if (std::fread(staging_ptr_ + cursor, 1, bytes, from) != bytes) std::fprintf(stderr, "[skyo-far] FARLAND: short read in %s\n", path.c_str());
            (vtx ? cv : ci2).push_back(VkBufferCopy{cursor, dst, bytes});
            cursor += (bytes + 15) & ~std::uint64_t(15);
        };
        far_chunks_.resize(n);
        far_alb_.resize(n);
        far_alb_queued_.assign(n, 0);
        std::int32_t vcur = 0;
        std::uint32_t icur = 0;
        for (std::uint32_t i = 0; i < n; ++i) {
            const std::uint8_t *e = dir.data() + 104ull * i;
            FarChunk &c = far_chunks_[i];
            std::uint16_t x, z;
            std::memcpy(&x, e, 2), std::memcpy(&z, e + 2, 2), std::memcpy(&c.ymin, e + 4, 4), std::memcpy(&c.ymax, e + 8, 4);
            c.x = x, c.z = z, c.alb_off = rd64(e + 12);
            for (int l = 0; l < 3; ++l) {
                const std::uint32_t nv = rd32(e + 20 + 24 * l), ni = rd32(e + 24 + 24 * l);
                const std::uint64_t vo = rd64(e + 28 + 24 * l), io = rd64(e + 36 + 24 * l);
                FarLod &Lo = c.lod[l];
                if (l == 0) c.vo0 = vo, c.io0 = io, c.nv0 = nv, c.ni0 = ni;
                const CaveLand *cl = nullptr;   // B274: the split copy with the darkness byte
                if (l == 0 && skyo::cave::land_on()) if (const auto it = cave_land_.find(i); it != cave_land_.end() && it->second.nv >= nv) cl = &it->second;
                const std::uint32_t nvu = cl ? cl->nv : nv, niu = cl ? cl->ni : ni;
                Lo.nidx = niu, Lo.first = icur, Lo.voff = vcur;
                blob(cl ? cl->vo : vo, static_cast<std::uint64_t>(nvu) * sizeof(FarVertex), static_cast<std::uint64_t>(vcur) * sizeof(FarVertex), true, cl ? cave_file_ : far_file_);
                blob(cl ? cl->io : io, 4ull * niu, 4ull * icur, false, cl ? cave_file_ : far_file_);
                vcur += static_cast<std::int32_t>(nvu), icur += niu;
            }
            c.grp0 = static_cast<std::uint32_t>(far_groups_.size()), c.ngrp = rd32(e + 92);
            if (far_ver_ == 3) c.odd = rd32(oddt.data() + 4ull * i);
            const std::uint32_t gsz = far_ver_ == 3 ? 40u : 20u;
            std::vector<std::uint8_t> gb(static_cast<std::size_t>(gsz) * c.ngrp);
#ifdef _WIN32
            _fseeki64(far_file_, static_cast<__int64>(rd64(e + 96)), SEEK_SET);
#else
            fseeko(far_file_, static_cast<off_t>(rd64(e + 96)), SEEK_SET);
#endif
            if (c.ngrp && std::fread(gb.data(), 1, gb.size(), far_file_) != gb.size()) std::fprintf(stderr, "[skyo-far] FARLAND: short read of the draw groups\n");
            if (skyo::cave::land_on() && far_ver_ == 3) if (const auto it = cave_land_.find(i); it != cave_land_.end() && it->second.ng == c.ngrp && c.lod[0].nidx == it->second.ni) {   // B274: the groups of the split copy
                cave_seek(cave_file_, it->second.go);
                if (std::fread(gb.data(), 1, gb.size(), cave_file_) != gb.size()) std::fprintf(stderr, "[skyo-cave] short read of the draw groups\n");
            }
            for (std::uint32_t k = 0; k < c.ngrp; ++k) {
                FarGroup g2;
                const std::uint8_t *gp = gb.data() + static_cast<std::size_t>(gsz) * k;
                g2.tex = rd32(gp), g2.wrap = rd32(gp + 4), g2.first = rd32(gp + 8), g2.count = rd32(gp + 12);
                std::memcpy(g2.tint, gp + 16, 4);
                if (far_ver_ == 3) { g2.real = rd32(gp + 20); for (int sd = 0; sd < 4; ++sd) g2.side[sd] = rd32(gp + 24 + 4 * sd); }
                far_groups_.push_back(g2);
            }
        }
        flush();
        vkFreeCommandBuffers(dev_, pool_, 1, &ucmd);
        far_by_xz_.assign(40 * 70, -1);
        for (std::uint32_t i = 0; i < n; ++i) if (far_chunks_[i].x < 40 && far_chunks_[i].z < 70) far_by_xz_[far_chunks_[i].z * 40 + far_chunks_[i].x] = static_cast<std::int32_t>(i);
        land_init(path, n);
        far_ready_ = true;
        create_far_ext(path);
        g_farland_active.store(true);
        std::fprintf(stderr, "[skyo-far] FARLAND ON (SKYO_VR_FARLAND=0 off): file %s, %u chunks, %llu triangles at full detail (%llu with the coarser levels), %u textures, %zu L0 draw groups | LOD by chunk-centre distance: L0 < %.0f m, L1 < %.0f m, else L2 (SKYO_VR_FARLAND_L0 / _L1) | skips chunks the game draws itself | edge fog OFF (FOG_EDGE replaced by the far land)\n",
                     path.c_str(), n, static_cast<unsigned long long>(tris0), static_cast<unsigned long long>(tris_all), ntex, far_groups_.size(), far_l0_, far_l1_);
        std::fprintf(stderr, "[skyo-far] FARLAND GPU buffers (device local): vertices %.0f MB + indices %.0f MB; textures (%u, ~%.0f MB RGBA8 + mips) and %ux%u albedo maps (%u, ~%.0f MB + mips) stream in at up to %.0f MB per frame\n", static_cast<double>(far_vb_bytes_) / 1048576.0,
                     static_cast<double>(far_ib_bytes_) / 1048576.0, ntex, [&] { double b = 0; for (const FarTex &t : far_tex_) b += 4.0 * t.w * t.h; return b / 1048576.0; }(), far_alb_res_, far_alb_res_, n, static_cast<double>(n) * far_alb_res_ * far_alb_res_ * 4.0 / 1048576.0,
                     static_cast<double>(far_budget_) / 1048576.0);
        std::fprintf(stderr, "[skyo-far] FARLAND_TEX %s (SKYO_VR_FARLAND_TEX=0 off: L0 groups drawn flat in their mean texture colour) | FARLAND_MAP %s (=0 off: L1 / L2 per-vertex mean albedo) | FARLAND_LIGHT %s (=0 off: the one-light fit) | FARWATER_COLOR %s (SKYO_VR_FARWATER_COLOR=0 off: far lakes and rivers in the square's rock colour, as before)%s\n", far_tex_on_ ? "ON" : "OFF",
                     far_map_on_ ? "ON" : "OFF", far_light_on_ ? "ON" : "OFF", far_water_on_ ? "ON" : "OFF", far_ring_ ? " | SKYO_VR_FARLAND_RING=1: our L0 is painted over the chunks the game draws (test pass after the world list, depth-tested with a small bias)" : "");
        std::uint32_t nwater = 0;
        if (far_water_on_ && far_ver_ == 3)
            for (const FarChunk &c : far_chunks_) {
                if (!far_water_sq(c.x, c.z)) continue;
                for (std::uint32_t k = 0; k < c.ngrp; ++k) { const FarGroup &G = far_groups_[c.grp0 + k]; nwater += G.tex == kFarNoTex && G.tint[3] == 1 ? 1u : 0u; }
            }
        std::fprintf(stderr, "[skyo-far] FARWATER_COLOR: %u water groups recoloured (of %zu land squares in the table)\n", nwater, sizeof kFarWater / sizeof kFarWater[0]);
    }

    // Streams the far textures and albedo maps in (called from feed() with the frame's staging counter). Needed ones first, then the rest in file order.
    void far_upload_step(VkDeviceSize &used) {
        if (!far_ready_ || !far_file_) return;
        fo_upload_step(used);   // SKYO_VR_FAROBJ: the object textures first
        const VkDeviceSize start = used;
        auto fits = [&](VkDeviceSize bytes) { return used + bytes <= kStagingBytes && (used == start || used - start + bytes <= far_budget_); };
        auto seek = [&](std::uint64_t off) {
#ifdef _WIN32
            _fseeki64(far_file_, static_cast<__int64>(off), SEEK_SET);
#else
            fseeko(far_file_, static_cast<off_t>(off), SEEK_SET);
#endif
        };
        auto do_tex = [&](std::uint32_t id) -> bool {   // false = no room this frame
            FarTex &t = far_tex_[id];
            if (t.gpu.set) return true;
            const VkDeviceSize bytes = static_cast<VkDeviceSize>(t.w) * t.h * 4;
            if (!fits(bytes)) return false;
            PendingTexture pt;
            pt.w = t.w, pt.h = t.h, pt.px.resize(static_cast<std::size_t>(t.w) * t.h);
            seek(t.off);
            if (std::fread(pt.px.data(), 4, pt.px.size(), far_file_) != pt.px.size()) { t.gpu.set = white_.set; return true; }
            const VkDeviceSize before = tex_bytes_;
            if (!upload_texture(pt, used, t.gpu)) return false;
            far_tex_bytes_ += tex_bytes_ - before, ++far_tex_resident_;
            tp_.register_index(0, &t.gpu, id, t.w, t.h, pt.px);   // texture pack, by index (the key of the pixels is checked against the pack's table)
            return true;
        };
        auto do_alb = [&](std::uint32_t ci) -> bool {
            GpuTex &g2 = far_alb_[ci];
            if (g2.set) return true;
            const std::uint32_t r = far_alb_res_;
            const VkDeviceSize bytes = static_cast<VkDeviceSize>(r) * r * 4;
            if (!fits(bytes)) return false;
            std::vector<std::uint8_t> rgb(static_cast<std::size_t>(r) * r * 3);
            seek(far_chunks_[ci].alb_off);
            PendingTexture pt;
            pt.w = r, pt.h = r, pt.px.assign(static_cast<std::size_t>(r) * r, 0xFF808080u);
            if (std::fread(rgb.data(), 1, rgb.size(), far_file_) == rgb.size())
                for (std::size_t i = 0; i < pt.px.size(); ++i) pt.px[i] = 0xFF000000u | rgb[3 * i] | (std::uint32_t(rgb[3 * i + 1]) << 8) | (std::uint32_t(rgb[3 * i + 2]) << 16);
            const VkDeviceSize before = tex_bytes_;
            if (!upload_texture(pt, used, g2)) return false;
            far_alb_bytes_ += tex_bytes_ - before, ++far_alb_resident_;
            return true;
        };
        while (!far_need_tex_.empty()) { if (!do_tex(far_need_tex_.back())) return; far_need_tex_.pop_back(); }
        while (far_map_on_ && !far_need_alb_.empty()) { if (!do_alb(far_need_alb_.back())) return; far_need_alb_.pop_back(); }
        while (far_tex_on_ && far_cur_tex_ < far_tex_.size()) { if (!do_tex(far_cur_tex_)) return; ++far_cur_tex_; }
        while (far_map_on_ && far_cur_alb_ < far_alb_.size()) { if (!do_alb(far_cur_alb_)) return; ++far_cur_alb_; }
    }


    // ------------------------------------------------------------------------------------------------ far objects (SKYO_VR_FAROBJ, docs\OBJECT_POPIN.md O6)
    // build\farland\farobj.bin (tools\farland\build_farobj.py): the placed static scenery of SO.MPD (OBJ.AMD models, IMAGE.AIM textures, alpha-0 texels blackened). At start every record's vertices are baked
    // into one buffer (rotation M = Rz * Rx * Ry, row vectors, game frame, world = v * M + chunk * 4000 + pos) and ALL textures are uploaded; nothing is drawn until the last texture is resident.
    // Hand-over to the game's own actors: a record is hidden (ours) only when its chunk is resident in the game's ring AND the spawn flag is set AND the actor has model nodes (all read at the same vblank as the
    // far land's ring words); after the flag rises ours is still drawn for SKYO_VR_FAROBJ_OVERLAP more fields, depth-biased behind the game's. SKYO_VR_FAROBJ=0 / unset: none of this exists.
    struct FoGroup { std::uint32_t tex, first, count; };
    struct FoModel { std::uint32_t g0 = 0, ng = 0; };
    struct FoRec { int cx = 0, cz = 0, idx = 0, typ = 0, ovr = -1; std::uint32_t model = 0, v0 = 0, nv = 0; float sph[4] = {}; float pos[3] = {};
        // SKYO_VR_FAROBJ_ANIM: animated records (windmill 168 / waterwheel 56)
        int dyn = -1; std::uint32_t dv0 = 0; float r8 = 0.0f, rot[3] = {}, Mr[9] = {};
        std::uint32_t pl0 = 0, npl = 0;   // SKYO_VR_FAROBJ_SORTCUT: this record's polygons of the game's sorted (see-through) draw path, in fo_polys_
        double ang_base = 0.0, anchor_ang = 0.0; std::uint64_t ang_t0 = 0, anchor_fr = 0; bool live = false, seen_live = false;
        // B222 (SKYO_VR_FAROBJ_PHASE): the drawn angle (game's sense), the easing before the hand-over
        double ph = 0.0; std::uint64_t ease_st = 0, ease_ok_st = 0; bool ease_on = false, ease_ok = false; std::uint32_t seen = 0; };
    struct FoDyn { std::uint32_t mid = 0, kind = 0, nv = 0, g0 = 0, ng = 0; const std::uint8_t *v = nullptr; float p[3] = {}, B[9] = {}; double sym = 360.0; /* B222 */ };
    struct FoChunk { int x = 0, z = 0; std::uint32_t r0 = 0, nr = 0; };
    struct FoTex { std::uint16_t w = 0, h = 0; std::uint32_t aim = 0; std::uint64_t off = 0; GpuTex gpu; };
    std::vector<std::uint8_t> fo_data_;
    std::vector<FoGroup> fo_groups_;
    std::vector<FoModel> fo_models_;
    std::vector<FoRec> fo_recs_;
    std::vector<FoChunk> fo_chunks_;
    std::vector<FoDyn> fo_dyn_;
    std::vector<FoGroup> fo_dgroups_;
    // SKYO_VR_FAROBJ_SORTCUT (docs\FAR_OBJECTS_SORTCUT.md): the game draws the nodes of object textures 325..335 (draw layers 0x45..0x4F) through its sorted (see-through) path, which drops every polygon whose nearest corner
    // is 2000 m or more deep along the game camera's axis (VU0 0x338 / 0x460 return 3000, sort table 0x19C350 / 0x19C3B0 = 2400 slots). While the game's actor of such a record exists, ours draws exactly the polygons the game drops.
    struct FoPoly { float p[4][3]; std::uint32_t first; std::uint16_t grp; std::uint8_t nc, ntri; };   // corners (chunk-local game metres), first vertex in fo_vb_, group index in the model, 3 / 4 corners, 1 / 2 triangles
    std::vector<FoPoly> fo_polys_;
    bool fo_sortcut_ = true, fo_sortcut_log_ = false;
    float fo_cut_m_ = 2000.0f, fo_cut_margin_ = 0.0f;
    std::vector<std::uint16_t> fo_cut_np_;   // SORTCUT_LOG: polygons drawn at the last logged field, per record (a line only when it changes)
    std::uint32_t fo_stat_part_ = 0, fo_stat_part_tris_ = 0, fo_stat_part_all_ = 0, fo_cut_logs_ = 0;
    std::unordered_map<std::uint32_t, std::uint32_t> fo_key_rec_;   // (cz * 40 + cx) * 0x400 + idx -> index in fo_recs_
    std::vector<std::uint32_t> fo_live_;                            // records whose game actor is live (angle read from RAM)
    VkBuffer fo_dvb_ = VK_NULL_HANDLE;
    VkDeviceMemory fo_dmem_ = VK_NULL_HANDLE;
    FarVertex *fo_dmap_ = nullptr;
    std::uint32_t fo_dtotal_ = 0, fo_dcopies_ = 16, fo_dcall_ = 0;
    bool fo_anim_ = false, fo_game_filter_ = false;
    float fo_anim_dir_ = 1.0f, fo_upf_ = 1.0f;
    bool fo_upf_fixed_ = false;
    double fo_upf_sum_ = 0.0;
    std::uint32_t fo_upf_n_ = 0, fo_anim_logs_ = 0;
    std::uint64_t fo_anim_next_log_ = 0;
    bool fo_phase_ = false, fo_ph_have_ = false, fo_ph_vel_ok_ = false;   // B222
    std::vector<std::uint32_t> fo_dynrecs_;
    std::uint64_t fo_ph_step_ = 0;
    double fo_ph_pos_[2] = {}, fo_ph_vel_[2] = {};
    std::uint32_t fo_ph_pass_ = 0, fo_ph_logs_ = 0;
    std::vector<FoTex> fo_tex_;
    std::vector<std::uint16_t> fo_hid_run_;
    std::vector<std::uint8_t> fo_hid_prev_;
    VkBuffer fo_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory fo_mem_ = VK_NULL_HANDLE;
    bool fo_ready_ = false, fo_tex_all_ = false, fo_yawflip_ = false;
    std::uint32_t fo_cur_tex_ = 0;
    int fo_overlap_ = 3;
    // B75 (docs\PC_OPTIONS.md, DISTANCE): fog and draw limit of our own passes (far.*, far_sh.*, sea.*, sea_sh.* shaders): f = (a, b, limit m, colour bits). a = 1, b = 0, limit 0 = the picture as before.
    std::uint32_t ov_col_ = 0xFFB4A0u;
    bool ov_col_seen_ = false;
    void own_view(const Mesh &ms, float f[4]) {
        f[0] = 1.0f, f[1] = 0.0f, f[2] = 0.0f;
        if (ms.own_fog_col_ok) ov_col_ = ms.own_fog_col & 0xFFFFFFu, ov_col_seen_ = true;
        else if (!ov_col_seen_ && ms.has_bg) ov_col_ = ms.bg_rgba & 0xFFFFFFu;
        if (skyo::opt::smart_fog_on() && ms.has_bg && skyo::opt::smart_bgcol_on()) ov_col_ = ms.bg_rgba & 0xFFFFFFu;
        cave_note(ms);   // B273
        if (float k; cave_kept(k)) ov_col_ = skyo::cave::mix_rgb(ov_col_, cave_kept_.fog, k);   // B82: the SMART mist takes the colour of the sky's clear fill of THIS field (= the fog colour of the hour: noon 160,180,255, dusk 150,90,50, night 5,5,25); the game's fog colour is only seen when a fog prim is in view (stale at altitude). SKYO_FOG_SMART_BGCOL=0: as B81
        const bool on = skyo::opt::view_on() && skyo::opt::view_own_on();
        if (on && ms.own_fog_b > 0.0f && !(skyo::opt::fog_model_on() && skyo::opt::fog_own_live_on())) f[0] = ms.own_fog_a, f[1] = ms.own_fog_b;   // B77: SKYO_FOG_OWN_LIVE: with the fog model the baked curve of a held mesh is ignored (FOG = OFF acts at once)
        if (on) f[2] = own_limit_m();
        std::uint32_t colbits = ov_col_;
        if (on) {   // B76: SKYO_FOG_MODEL=1 and FOG = ON: the one fog function, live (not from the mesh): a, b, and the limit where the clear share is 0 (a hard cut: bit 24 of the colour word = no 20 % fade)
            const skyovr::FogModel fmod = skyovr::fog_model();
            if (fmod.active) f[0] = fmod.a, f[1] = fmod.b, f[2] = fmod.limit, colbits |= 1u << 24;
        }
        std::memcpy(&f[3], &colbits, 4);
        const bool fog = f[1] > 0.0f;
        const float st = fog && f[0] < 1.0f ? f[1] / (1.0f - f[0]) : 0.0f, en = fog && f[0] < 0.0f ? -f[1] / f[0] : 0.0f;
        static int s_fog = -1, s_st = -1, s_en = -1; static float s_lim = -1.0f; static std::uint32_t s_col = ~0u; static int nlog = 0;
        const int qs = static_cast<int>(st / 250.0f), qe = static_cast<int>(en / 250.0f);
        if ((s_fog != (fog ? 1 : 0) || s_lim != f[2] || (fog && (s_st != qs || s_en != qe)) || s_col != ov_col_) && (nlog < 40 || !(std::getenv("SKYO_FOG_LOG_CAP") && std::getenv("SKYO_FOG_LOG_CAP")[0] == '1'))) {   // B77: every change is logged (SKYO_FOG_LOG_CAP=1: the old cap of 40)
            s_fog = fog ? 1 : 0, s_lim = f[2], s_st = qs, s_en = qe, s_col = ov_col_, ++nlog;
            if (fog) std::fprintf(stderr, "[skyo-vr] own-pass fog ON [%s] range %.0f..%.0f m, colour %u,%u,%u; draw limit %.0f m (0 = none)%s\n", skyo::opt::where_text().c_str(), static_cast<double>(st), static_cast<double>(en), ov_col_ & 255u, (ov_col_ >> 8) & 255u, (ov_col_ >> 16) & 255u, static_cast<double>(f[2]), on ? "" : " (SKYO_OPT_VIEW_OWN=0 / page off: ignored)");
            else std::fprintf(stderr, "[skyo-vr] own-pass fog OFF [%s], colour %u,%u,%u; draw limit %.0f m (0 = none)%s\n", skyo::opt::where_text().c_str(), ov_col_ & 255u, (ov_col_ >> 8) & 255u, (ov_col_ >> 16) & 255u, static_cast<double>(f[2]), on ? "" : " (SKYO_OPT_VIEW_OWN=0 / page off: ignored)");
        }
    }
    float fo_bias_ = 3e-4f, fo_dist_ = 40000.0f, fo_t144_ = 2000.0f;   // fo_t144_: SKYO_VR_FAROBJ_T144 (m)
    bool fo_texfix_ = true;            // B136 SKYO_VR_FAROBJ_TEXFIX (default 1; 0 = type 52 keeps its baked texture AIM 333, the red glyph image): the file's record override for type 52 (AIM 332, white water) is used
    // B194 (SKYO_VR_FAROBJ_NIGHT, default 1; 0 = as before): at night houses (type 1) and windmills (168) take their night wall textures AIM 336 / 337 and are drawn unlit (file vertex colour x texture), like the game's own copies
    bool fo_night_on_ = false;
    int fo_night_tex_[2] = {-1, -1}, fo_night_state_ = -1;   // dense texture ids of AIM 336 / 337; last logged state (-1 none yet, 0 day, 1 night)
    std::uint32_t fo_night_n_[2] = {};                       // records of type 1 / 168
    std::uint32_t fo_skip_tex_ = 0;    // B136 SKYO_VR_FAROBJ_SKIP_TEX (default 0 = off): an AIM id; far-object groups whose texture is that entry are not drawn
    std::uint32_t fo_skip_groups_ = 0; // groups skipped by SKIP_TEX in the last frame (statistics only)
    std::uint64_t fo_last_field_ = ~0ull;
    std::uint32_t fo_stat_drawn_ = 0, fo_stat_hidden_ = 0, fo_stat_overlap_ = 0, fo_stat_culled_ = 0, fo_stat_far_ = 0, fo_events_ = 0, fo_stat_draws_ = 0;
    std::uint64_t fo_stat_tris_ = 0;

    // ---- B229 (docs\SCENERY_LOOK.md): the game's NEAR object draws. SKYO_VR_NEARFIX (default 1; 0 = as before): a near draw with a placed-object texture whose texture and corner alpha are fully opaque takes the hill
    // shadows although the game draws it blended; the tree texture (AIM 321) is drawn like our far copy (linear, mips, coverage cut-out at half opacity). A near texture is known by the content key of its pixels
    // with the RGB of the alpha-0 texels set to black (farobj.bin stores them like that). SKYO_VR_OBJSHADOW (vr_shadow.inc) uses fo_opaque_ for the cut-out casters.
    bool nf_on_ = false;
    std::unordered_map<std::uint64_t, std::uint32_t> nf_key_, nf_tex_;   // blackened-pixel key -> object texture; near texture hash (DrawKey::tex) -> object texture
    std::unordered_set<std::uint32_t> nf_size_;                         // w << 16 | h of the object textures
    std::vector<std::uint8_t> fo_opaque_;                               // per object texture: every texel fully opaque
    std::uint32_t nf_logs_ = 0;
    std::uint64_t nf_draws_shadow_ = 0, nf_draws_tree_ = 0;
    void nf_index_textures() {
        fo_opaque_.assign(fo_tex_.size(), 1);
        for (std::uint32_t i = 0; i < fo_tex_.size(); ++i) {
            const FoTex &t = fo_tex_[i];
            const std::size_t n = static_cast<std::size_t>(t.w) * t.h;
            std::vector<std::uint32_t> px(n);
            std::memcpy(px.data(), fo_data_.data() + t.off, n * 4);
            for (std::uint32_t &c : px) { if ((c >> 24) < 128u) fo_opaque_[i] = 0; if ((c >> 24) == 0u) c = 0u; }
            nf_key_[texpack::skyo_key(reinterpret_cast<const std::uint8_t *>(px.data()), t.w, t.h)] = i;
            nf_size_.insert(static_cast<std::uint32_t>(t.w) << 16 | t.h);
        }
    }
    void nf_note_texture(const PendingTexture &t) {   // at a game texture's upload
        if (!(nf_on_ || nn_on_) || !nf_size_.count(t.w << 16 | t.h) || t.px.size() != static_cast<std::size_t>(t.w) * t.h) return;
        std::vector<std::uint32_t> px(t.px.begin(), t.px.end());
        for (std::uint32_t &c : px) if ((c >> 24) == 0u) c = 0u;
        const auto it = nf_key_.find(texpack::skyo_key(reinterpret_cast<const std::uint8_t *>(px.data()), t.w, t.h));
        if (it == nf_key_.end()) return;
        nf_tex_[t.hash] = it->second;
        if (nf_logs_ < 60) {
            ++nf_logs_;
            std::fprintf(stderr, "[skyo-obj] NEARFIX: near texture %016llx %ux%u = object texture AIM %u (%s)\n", static_cast<unsigned long long>(t.hash), t.w, t.h, fo_tex_[it->second].aim,
                         fo_tex_[it->second].aim == 321 ? "trees: linear, mips, coverage edge, hill shadows" : fo_opaque_[it->second] ? "opaque: hill shadows" : "cut-out: left as before");
        }
    }

    void create_farobj() {
        if (!farobj_requested()) { std::fprintf(stderr, "[skyo-obj] SKYO_VR_FAROBJ off (not set or 0): no host-drawn far objects, old behaviour\n"); return; }
        if (!far_ready_) { std::fprintf(stderr, "[skyo-obj] SKYO_VR_FAROBJ needs the far land (SKYO_VR_FARLAND=1 and a farland.bin): far objects OFF\n"); return; }
        std::string path;
        if (const char *p = env("SKYO_VR_FAROBJ_FILE")) path = p;
        else { const std::string fp = far_file_path(); const std::size_t k = fp.find_last_of("/\\"); path = (k == std::string::npos ? std::string() : fp.substr(0, k + 1)) + "farobj.bin"; }
        std::FILE *f = std::fopen(path.c_str(), "rb");
        if (!f) { std::fprintf(stderr, "[skyo-obj] FAROBJ: file %s not found (SKYO_VR_FAROBJ_FILE; build it with tools\\farland\\build_farobj.py): far objects OFF\n", path.c_str()); return; }
        std::fseek(f, 0, SEEK_END);
        const long sz = std::ftell(f);
        std::fseek(f, 0, SEEK_SET);
        fo_data_.resize(sz > 0 ? static_cast<std::size_t>(sz) : 0);
        if (fo_data_.size() < 48 || std::fread(fo_data_.data(), 1, fo_data_.size(), f) != fo_data_.size()) fo_data_.clear();
        std::fclose(f);
        const std::uint8_t *d = fo_data_.data();
        if (fo_data_.size() < 48 || std::memcmp(d, "SKOB", 4) || rd32(d + 4) != 1) { std::fprintf(stderr, "[skyo-obj] FAROBJ: %s is not a version 1 farobj file: far objects OFF\n", path.c_str()); fo_data_.clear(); return; }
        const std::uint32_t ntex = rd32(d + 8), nm = rd32(d + 12), nr = rd32(d + 16);
        const std::size_t tt = 48, mt = tt + 16ull * ntex, rt = mt + 40ull * nm, end = rt + 40ull * nr;
        if (end > fo_data_.size()) { std::fprintf(stderr, "[skyo-obj] FAROBJ: %s is truncated: far objects OFF\n", path.c_str()); fo_data_.clear(); return; }
        fo_yawflip_ = env("SKYO_VR_FAROBJ_YAWFLIP") && env("SKYO_VR_FAROBJ_YAWFLIP")[0] != '0';
        fo_overlap_ = std::max(0, static_cast<int>(env_num("SKYO_VR_FAROBJ_OVERLAP", 3)));
        fo_bias_ = static_cast<float>(env_num("SKYO_VR_FAROBJ_BIAS", 3e-4));
        fo_dist_ = static_cast<float>(env_num("SKYO_VR_FAROBJ_DIST", 40000.0)), fo_t144_ = static_cast<float>(env_num("SKYO_VR_FAROBJ_T144", 2000.0));
        fo_texfix_ = env_num("SKYO_VR_FAROBJ_TEXFIX", 1.0) != 0.0;
        fo_skip_tex_ = static_cast<std::uint32_t>(std::max(0.0, env_num("SKYO_VR_FAROBJ_SKIP_TEX", 0.0)));
                fo_sortcut_ = env_num("SKYO_VR_FAROBJ_SORTCUT", 1.0) != 0.0, fo_sortcut_log_ = env_num("SKYO_VR_FAROBJ_SORTCUT_LOG", 0.0) != 0.0;
        fo_cut_m_ = static_cast<float>(env_num("SKYO_VR_FAROBJ_SORTCUT_M", 2000.0)), fo_cut_margin_ = static_cast<float>(env_num("SKYO_VR_FAROBJ_SORTCUT_MARGIN", 0.0));
        {   // B6: filter mode, animation
            const char *fm = env("SKYO_VR_FAROBJ_FILTER");
            fo_game_filter_ = fm && std::strcmp(fm, "game") == 0;
            const char *an = env("SKYO_VR_FAROBJ_ANIM");
            fo_anim_ = !(an && an[0] == '0');
            fo_anim_dir_ = static_cast<float>(env_num("SKYO_VR_FAROBJ_ANIM_DIR", 1.0)) < 0 ? -1.0f : 1.0f;
            if (env("SKYO_VR_FAROBJ_ANIM_UPF")) fo_upf_ = static_cast<float>(env_num("SKYO_VR_FAROBJ_ANIM_UPF", 1.0)), fo_upf_fixed_ = true;
            std::fprintf(stderr, "[skyo-obj] FAROBJ filter: %s (SKYO_VR_FAROBJ_FILTER=game: nearest, no mips, alpha test > 0 like the game; default: alpha-correct mips, linear, coverage-preserving cutout at half opacity)\n", fo_game_filter_ ? "GAME (nearest, no mips, ATST GREATER AREF 0)" : "alpha-correct mips");
            if (fo_data_.size() >= 48 && rd32(d + 24) != 0) {
                const std::uint64_t dt = rd32(d + 24);
                const std::uint32_t nd = dt + 4 <= fo_data_.size() ? rd32(d + dt) : 0;
                if (dt + 4 + 96ull * nd <= fo_data_.size()) for (std::uint32_t i = 0; i < nd; ++i) {
                    const std::uint8_t *e = d + dt + 4 + 96ull * i;
                    FoDyn D;
                    D.mid = rd32(e), D.kind = rd32(e + 4), D.nv = rd32(e + 8), D.ng = rd32(e + 12), D.v = d + rd64(e + 16);
                    std::memcpy(D.p, e + 32, 12), std::memcpy(D.B, e + 44, 36);
                    D.g0 = static_cast<std::uint32_t>(fo_dgroups_.size());
                    const std::uint8_t *ge = d + rd64(e + 24);
                    for (std::uint32_t g = 0; g < D.ng; ++g) fo_dgroups_.push_back(FoGroup{rd32(ge + 16 * g), rd32(ge + 16 * g + 4), rd32(ge + 16 * g + 8)});
                    fo_dyn_.push_back(D);
                }
            }
        }
        std::vector<int> want_types;
        if (const char *tl = env("SKYO_VR_FAROBJ_TYPES")) {
            for (const char *p = tl; *p;) { want_types.push_back(std::atoi(p)); while (*p && *p != ',') ++p; if (*p == ',') ++p; }
            if (want_types.empty()) want_types.push_back(-1);
        }
        fo_tex_.resize(ntex);
        for (std::uint32_t i = 0; i < ntex; ++i) {
            std::uint16_t w, h;
            std::memcpy(&w, d + tt + 16 * i, 2), std::memcpy(&h, d + tt + 16 * i + 2, 2);
            fo_tex_[i].w = w, fo_tex_[i].h = h, fo_tex_[i].aim = rd32(d + tt + 16 * i + 4), fo_tex_[i].off = rd64(d + tt + 16 * i + 8);
        }
        struct Mdl { std::uint32_t nv; const std::uint8_t *v; };
        std::vector<Mdl> mdl(nm);
        std::vector<std::uint32_t> mid_of(nm);
        fo_models_.resize(nm);
        for (std::uint32_t i = 0; i < nm; ++i) {
            const std::uint8_t *e = d + mt + 40ull * i;
            mid_of[i] = rd32(e), mdl[i].nv = rd32(e + 4), fo_models_[i].ng = rd32(e + 8), mdl[i].v = d + rd64(e + 16);
            fo_models_[i].g0 = static_cast<std::uint32_t>(fo_groups_.size());
            const std::uint8_t *ge = d + rd64(e + 24);
            for (std::uint32_t g = 0; g < fo_models_[i].ng; ++g) fo_groups_.push_back(FoGroup{rd32(ge + 16 * g), rd32(ge + 16 * g + 4), rd32(ge + 16 * g + 8)});
        }
        auto model_index = [&](std::uint32_t mid) -> int { for (std::uint32_t i = 0; i < nm; ++i) if (mid_of[i] == mid) return static_cast<int>(i); return -1; };
        std::vector<FarVertex> baked;
        std::map<int, int> type_count;
        std::uint32_t tris = 0, texfix_recs = 0, texfix_aim = 0;
        for (std::uint32_t r = 0; r < nr; ++r) {
            const std::uint8_t *e = d + rt + 40ull * r;
            std::uint16_t cx, cz, idx, typ, mid;
            std::int16_t ovr;
            float pos[3], rot[3];
            std::memcpy(&cx, e, 2), std::memcpy(&cz, e + 2, 2), std::memcpy(&idx, e + 4, 2), std::memcpy(&typ, e + 6, 2), std::memcpy(&mid, e + 8, 2), std::memcpy(&ovr, e + 10, 2);
            std::memcpy(pos, e + 12, 12), std::memcpy(rot, e + 24, 12);
            if (typ == 52 && ovr >= 0) { ++texfix_recs; if (!fo_texfix_) ovr = -1; else if (ovr < static_cast<int>(ntex)) texfix_aim = fo_tex_[ovr].aim; }   // B136 TEXFIX: type 52 record override (file) = AIM 332
            if (!want_types.empty() && std::find(want_types.begin(), want_types.end(), static_cast<int>(typ)) == want_types.end()) continue;
            const int mi = model_index(mid);
            if (mi < 0 || idx >= 0x400) continue;
            if (typ == 144) rot[0] = rot[2] = 0.0f;   // O6: the game's forest-block actor drops the record's x / z rotation (yaw only)
            // M = Rz(z) * Rx(x) * Ry(y) (row vectors, game frame; docs\OBJECT_POPIN.md O4)
            const double kD = 3.14159265358979323846 / 180.0;
            const double ax = rot[0] * kD, ay = (fo_yawflip_ ? -rot[1] : rot[1]) * kD, az = rot[2] * kD;
            const double cxr = std::cos(ax), sxr = std::sin(ax), cyr = std::cos(ay), syr = std::sin(ay), czr = std::cos(az), szr = std::sin(az);
            const double Rz[3][3] = {{czr, szr, 0}, {-szr, czr, 0}, {0, 0, 1}}, Rx[3][3] = {{1, 0, 0}, {0, cxr, sxr}, {0, -sxr, cxr}}, Ry[3][3] = {{cyr, 0, -syr}, {0, 1, 0}, {syr, 0, cyr}};
            double A[3][3] = {}, M[3][3] = {};
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k) A[i][j] += Rz[i][k] * Rx[k][j];
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k) M[i][j] += A[i][k] * Ry[k][j];
            FoRec rec;
            std::memcpy(rec.pos, pos, sizeof pos);
            std::memcpy(&rec.r8, e + 36, 4), std::memcpy(rec.rot, rot, sizeof rot);
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) rec.Mr[i * 3 + j] = static_cast<float>(M[i][j]);
            for (std::uint32_t di = 0; di < fo_dyn_.size() && fo_anim_; ++di)
                if (fo_dyn_[di].mid == mid && ((typ == 168 && fo_dyn_[di].kind == 1) || (typ == 56 && fo_dyn_[di].kind >= 2))) { rec.dyn = static_cast<int>(di), rec.dv0 = fo_dtotal_, fo_dtotal_ += fo_dyn_[di].nv; }
            if (rec.dyn >= 0) rec.ang_base = fo_dyn_[rec.dyn].kind == 1 ? 0.0 : (fo_dyn_[rec.dyn].kind == 2 ? rot[0] : rot[1]);
            rec.cx = cx, rec.cz = cz, rec.idx = idx, rec.typ = typ, rec.ovr = ovr, rec.model = static_cast<std::uint32_t>(mi), rec.v0 = static_cast<std::uint32_t>(baked.size()), rec.nv = mdl[mi].nv;
            float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
            for (std::uint32_t v = 0; v < mdl[mi].nv; ++v) {
                FarVertex fv;
                std::memcpy(&fv, mdl[mi].v + 28ull * v, 28);
                const double p[3] = {fv.x, fv.y, fv.z};
                double q[3];
                for (int j = 0; j < 3; ++j) q[j] = p[0] * M[0][j] + p[1] * M[1][j] + p[2] * M[2][j] + pos[j];
                fv.x = static_cast<float>(q[0]), fv.y = static_cast<float>(q[1]), fv.z = static_cast<float>(q[2]);
                std::int8_t nb[4];
                std::memcpy(nb, &fv.nrm, 4);
                const double n0[3] = {nb[0] / 127.0, nb[1] / 127.0, nb[2] / 127.0};
                double nq[3];
                for (int j = 0; j < 3; ++j) nq[j] = n0[0] * M[0][j] + n0[1] * M[1][j] + n0[2] * M[2][j];
                const double nl = std::sqrt(nq[0] * nq[0] + nq[1] * nq[1] + nq[2] * nq[2]);
                for (int j = 0; j < 3; ++j) nb[j] = static_cast<std::int8_t>(std::lround(std::max(-127.0, std::min(127.0, nl > 1e-6 ? nq[j] / nl * 127.0 : 0.0))));
                std::memcpy(&fv.nrm, nb, 4);
                lo[0] = std::min(lo[0], fv.x), hi[0] = std::max(hi[0], fv.x), lo[1] = std::min(lo[1], fv.y), hi[1] = std::max(hi[1], fv.y), lo[2] = std::min(lo[2], fv.z), hi[2] = std::max(hi[2], fv.z);
                baked.push_back(fv);
            }
            for (int j = 0; j < 3; ++j) rec.sph[j] = 0.5f * (lo[j] + hi[j]);
            rec.sph[3] = 0.5f * std::sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2])) + 1.0f;
            if (rec.dyn >= 0 && fo_dyn_[rec.dyn].kind == 1) rec.sph[3] += 70.0f;   // the spinning blades are not in the static part (radius ~41 about the hub)
            {   // SKYO_VR_FAROBJ_SORTCUT: the polygons of the groups whose (effective) texture is one of the game's sorted-path textures, AIM 325..335; a quad is two consecutive triangles 0-1-2 / 0-2-3 (build_farobj.py)
                rec.pl0 = static_cast<std::uint32_t>(fo_polys_.size());
                const FoModel &Mdl2 = fo_models_[mi];
                for (std::uint32_t g = 0; g < Mdl2.ng; ++g) {
                    const FoGroup &G = fo_groups_[Mdl2.g0 + g];
                    std::uint32_t tx = G.tex;
                    if (tx == 0xFFFFFFFEu || tx == 0xFFFFFFFFu) continue;
                    if (rec.ovr >= 0) tx = static_cast<std::uint32_t>(rec.ovr);
                    if (tx >= fo_tex_.size() || fo_tex_[tx].aim < 325u || fo_tex_[tx].aim > 335u) continue;
                    const std::uint32_t nt = G.count / 3;
                    for (std::uint32_t t = 0; t < nt;) {
                        const FarVertex *a = &baked[rec.v0 + G.first + 3 * t];
                        FoPoly q{};
                        q.first = rec.v0 + G.first + 3 * t, q.grp = static_cast<std::uint16_t>(g), q.nc = 3, q.ntri = 1;
                        for (int c = 0; c < 3; ++c) q.p[c][0] = a[c].x, q.p[c][1] = a[c].y, q.p[c][2] = a[c].z;
                        if (t + 1 < nt) {
                            const FarVertex *b = a + 3;
                            if (b[0].x == a[0].x && b[0].y == a[0].y && b[0].z == a[0].z && b[1].x == a[2].x && b[1].y == a[2].y && b[1].z == a[2].z) {
                                q.nc = 4, q.ntri = 2, q.p[3][0] = b[2].x, q.p[3][1] = b[2].y, q.p[3][2] = b[2].z;
                            }
                        }
                        fo_polys_.push_back(q);
                        t += q.ntri;
                    }
                }
                rec.npl = static_cast<std::uint32_t>(fo_polys_.size()) - rec.pl0;
            }
            fo_key_rec_[(static_cast<std::uint32_t>(cz) * 40u + cx) * 0x400u + idx] = static_cast<std::uint32_t>(fo_recs_.size());
            fo_recs_.push_back(rec);
            ++type_count[typ];
            for (std::uint32_t g = 0; g < fo_models_[mi].ng; ++g) if (fo_groups_[fo_models_[mi].g0 + g].tex != 0xFFFFFFFEu) tris += fo_groups_[fo_models_[mi].g0 + g].count / 3;
            if (fo_chunks_.empty() || fo_chunks_.back().x != cx || fo_chunks_.back().z != cz) fo_chunks_.push_back(FoChunk{cx, cz, static_cast<std::uint32_t>(fo_recs_.size() - 1), 0});
            ++fo_chunks_.back().nr;
        }
        if (fo_recs_.empty() || baked.empty()) { std::fprintf(stderr, "[skyo-obj] FAROBJ: no records after the type filter: far objects OFF\n"); fo_data_.clear(); return; }
        void *mp = nullptr;
        nn_build(baked);   // B260 (vr_nightnear.inc)
        nw_build(baked);   // B246 (vr_nightwin.inc): the lit windows of the stone houses
        co_build(baked);   // B230 (vr_contact.inc): contact darkening pictures from the same vertices
        if (!try_local_buffer("far object shapes", baked.data(), baked.size() * sizeof(FarVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, fo_vb_, fo_mem_)) {   // B282
            make_buffer(baked.size() * sizeof(FarVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, fo_vb_, fo_mem_, &mp);
            std::memcpy(mp, baked.data(), baked.size() * sizeof(FarVertex));
        }
        fo_hid_run_.assign(fo_recs_.size(), 0), fo_hid_prev_.assign(fo_recs_.size(), 0), fo_cut_np_.assign(fo_recs_.size(), 0xFFFFu);
        if (fo_dtotal_ > 0) {
            void *dp = nullptr;
            make_buffer(static_cast<VkDeviceSize>(fo_dtotal_) * fo_dcopies_ * sizeof(FarVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, fo_dvb_, fo_dmem_, &dp);
            fo_dmap_ = static_cast<FarVertex *>(dp);
        }
        {   // the bridge finds the game actors of the animated / one-shot types through this table (vr_bridge.cpp far_anim_vblank)
            const float trig = static_cast<float>(env_num("SKYO_ANIM_TRIGGER", 0.0));
            std::vector<SkyoFoInfo> info;
            for (const FoRec &R : fo_recs_) {
                const bool one_shot = (R.typ >= 36 && R.typ <= 44) || R.typ == 48 || R.typ == 51 || R.typ == 66 || R.typ == 169;
                if (!((fo_anim_ && (R.typ == 168 || R.typ == 56)) || (trig > 0.0f && one_shot))) continue;
                SkyoFoInfo fi{};
                fi.cx = static_cast<std::uint16_t>(R.cx), fi.cz = static_cast<std::uint16_t>(R.cz), fi.idx = static_cast<std::uint16_t>(R.idx), fi.typ = static_cast<std::uint16_t>(R.typ), fi.r8 = R.r8;
                info.push_back(fi);
            }
            skyo_vr_far_anim_register(info.data(), static_cast<std::uint32_t>(info.size()), fo_anim_ ? 1 : 0, trig);
            std::uint32_t nd = 0;
            for (const FoRec &R : fo_recs_) nd += R.dyn >= 0;
            std::fprintf(stderr, "[skyo-obj] FAROBJ_ANIM %s (SKYO_VR_FAROBJ_ANIM=0 off): %u animated records (windmill 168: node 11 + children spin about its local x at rec+8 deg per game update; waterwheel 56: whole actor +0.5 deg per update), %zu dynamic models, %u dynamic vertices x %u copies | updates per vblank %s %.2f | spin direction %+.0f (SKYO_VR_FAROBJ_ANIM_DIR=-1 flips) | %zu records registered with the bridge\n",
                         fo_anim_ ? "ON" : "off", nd, fo_dyn_.size(), fo_dtotal_, fo_dcopies_, fo_upf_fixed_ ? "FIXED (SKYO_VR_FAROBJ_ANIM_UPF)" : "initial guess, replaced by the measured value once live actors are seen", static_cast<double>(fo_upf_), static_cast<double>(fo_anim_dir_), info.size());
            if (trig > 0.0f) std::fprintf(stderr, "[skyo-trigger] SKYO_ANIM_TRIGGER=%.0f (cap 2200): actor+0x1AC of live one-shot actors (types 36-44 48 51 66 169, rec+8 > 0) raised to min(value, 2200) when it still equals the record's rec+8 (written once per actor; mismatches are logged and left alone)\n", static_cast<double>(trig));
            else std::fprintf(stderr, "[skyo-trigger] SKYO_ANIM_TRIGGER=%.0f (off, the default since 0.2.3): stock trigger distances\n", static_cast<double>(trig));
        }
        {
            std::map<int, std::pair<int, int>> st;   // type -> records, triangles
            std::uint32_t nrec = 0, ntri = 0;
            for (const FoRec &R : fo_recs_) if (R.npl) { std::uint32_t tr = 0; for (std::uint32_t i = 0; i < R.npl; ++i) tr += fo_polys_[R.pl0 + i].ntri; ++st[R.typ].first, st[R.typ].second += static_cast<int>(tr), ++nrec, ntri += tr; }
            std::string sl;
            for (const auto &kv : st) sl += (sl.empty() ? "" : ", ") + std::string("type ") + std::to_string(kv.first) + ": " + std::to_string(kv.second.first) + " records / " + std::to_string(kv.second.second) + " triangles";
            std::fprintf(stderr, "[skyo-obj] SORTCUT %s (SKYO_VR_FAROBJ_SORTCUT=0 off): while the game's actor of a see-through record exists (object textures 325..335 = the game's sorted draw layers 0x45..0x4F) ours draws the polygons whose nearest corner is >= %.0f m (margin %.2f m) deep along the game camera axis (the game drops those) | %u records, %u triangles, %zu polygons%s%s\n",
                         fo_sortcut_ ? "ON" : "off", static_cast<double>(fo_cut_m_), static_cast<double>(fo_cut_margin_), nrec, ntri, fo_polys_.size(), sl.empty() ? "" : " | ", sl.c_str());
        }
        fo_ready_ = true;
        nf_index_textures();
        nf_on_ = env_num("SKYO_VR_NEARFIX", 1.0) != 0.0;
        std::fprintf(stderr, "[skyo-obj] NEARFIX %s (SKYO_VR_NEARFIX=0 off): near object draws with fully opaque texture and corners take the hill shadows; near trees (texture 321) get linear filtering, mips and the coverage edge of the far copy\n", nf_on_ ? "ON" : "off");
        fo_phase_ = fo_anim_ && !fo_dyn_.empty() && env_num("SKYO_VR_FAROBJ_PHASE", 1.0) != 0.0;
        if (fo_phase_) fo_phase_init();
        else std::fprintf(stderr, "[skyo-obj] FAROBJ_PHASE off (SKYO_VR_FAROBJ_PHASE=0 or no animation): old windmill angles\n");
        {
            const std::string tfx = texfix_recs == 0 ? std::string("carry no texture override in this farobj.bin (old file: rebuild it with tools\\farland\\build_farobj.py; they keep AIM 333)")
                                  : (fo_texfix_ ? "draw AIM " + std::to_string(texfix_aim) + " (white water) instead of AIM 333 (red glyph image)" : std::string("keep the baked AIM 333 (the old red image)"));
            std::fprintf(stderr, "[skyo-obj] TEXFIX %s (SKYO_VR_FAROBJ_TEXFIX=0 off): %u type 52 records (the waterfalls) %s | SKIP_TEX %u (SKYO_VR_FAROBJ_SKIP_TEX=<AIM id>, 0 = off): far groups with that texture %s\n",
                         fo_texfix_ ? "ON" : "off", texfix_recs, tfx.c_str(), fo_skip_tex_, fo_skip_tex_ ? "are not drawn" : "are all drawn");
        }
        {   // B194: the night wall textures are already in farobj.bin
            fo_night_on_ = env_num("SKYO_VR_FAROBJ_NIGHT", 1.0) != 0.0;
            for (std::uint32_t i = 0; i < ntex; ++i) { if (fo_tex_[i].aim == 336) fo_night_tex_[0] = static_cast<int>(i); if (fo_tex_[i].aim == 337) fo_night_tex_[1] = static_cast<int>(i); }
            for (const FoRec &R : fo_recs_) { if (R.typ == 1) ++fo_night_n_[0]; else if (R.typ == 168) ++fo_night_n_[1]; }
            const bool have = fo_night_tex_[0] >= 0 && fo_night_tex_[1] >= 0;
            std::fprintf(stderr, "[skyo-obj] FAROBJ_NIGHT %s (SKYO_VR_FAROBJ_NIGHT=0 off): outside 06:00-18:00 of the game clock %u houses and %u windmills draw their night walls (AIM 336 / 337), unlit%s\n", fo_night_on_ && have ? "ON" : "off",
                         fo_night_n_[0], fo_night_n_[1], have ? "" : " | this farobj.bin has no AIM 336 / 337: off");
            fo_night_on_ = fo_night_on_ && have;
        }
        std::string tl;
        for (const auto &kv : type_count) tl += (tl.empty() ? "" : ", ") + std::to_string(kv.first) + " x" + std::to_string(kv.second);
        std::fprintf(stderr, "[skyo-obj] FAROBJ ON (SKYO_VR_FAROBJ=0 off): file %s, %zu records in %zu chunks (%u triangles baked, %.1f MB vertices), %u textures preloaded before the first draw | types drawn: %s%s | hand-over: ours hidden only when chunk resident AND flag set AND actor has nodes, kept for %d more fields (SKYO_VR_FAROBJ_OVERLAP) depth-biased behind by %.1e (_BIAS) | yaw flip %s (SKYO_VR_FAROBJ_YAWFLIP) | drawn to %.0f m (_DIST)%s\n",
                     path.c_str(), fo_recs_.size(), fo_chunks_.size(), tris, static_cast<double>(baked.size() * sizeof(FarVertex)) / 1048576.0, ntex, tl.c_str(), want_types.empty() ? " (all)" : " (SKYO_VR_FAROBJ_TYPES filter)", fo_overlap_, static_cast<double>(fo_bias_), fo_yawflip_ ? "ON" : "off", static_cast<double>(fo_dist_),
                     far_ring_ ? " | RING test: objects of the ring chunks are painted by the overlay pass like the terrain" : "");
    }

    // mean drawn texel colour of one mip level: the texels the object pass keeps (mips: alpha >= 64 of 128; game: alpha > 0), unweighted RGB mean, luma, coverage
    void fo_log_level(const std::vector<std::uint32_t> &px, std::uint32_t lvl, int, const char *what, bool game) {
        double r = 0, g = 0, b = 0;
        std::size_t n = 0;
        for (const std::uint32_t c : px) { const std::uint32_t a = c >> 24; if (game ? a > 0 : a >= 64) r += c & 255, g += (c >> 8) & 255, b += (c >> 16) & 255, ++n; }
        if (n) r /= n, g /= n, b /= n;
        std::fprintf(stderr, "[skyo-obj] FAROBJ filter proof, texture 321, %s level %u (%zu texels): coverage %.3f, mean drawn texel RGB (%.1f, %.1f, %.1f) luma %.1f\n", what, lvl, px.size(), px.empty() ? 0.0 : static_cast<double>(n) / static_cast<double>(px.size()), r, g, b, 0.299 * r + 0.587 * g + 0.114 * b);
    }
    // alpha-correct mip chain (PS2 alpha 0..128): colour = alpha-weighted average (transparent texels do not darken), alpha = block mean scaled (bisection) so that the share of texels at or above the cutout
    // (64) stays that of level 0: forests keep their area at small levels. Opaque textures come out as a plain box filter. log: print the chain's mean drawn colour per level beside the naive box chain.
    void fo_build_chain(const std::vector<std::uint32_t> &base, std::uint32_t w, std::uint32_t h, std::vector<std::vector<std::uint32_t>> &chain, bool log) {
        chain.clear();
        chain.push_back(base);
        std::size_t cov0 = 0;
        for (const std::uint32_t c : base) cov0 += (c >> 24) >= 64;
        const double target = static_cast<double>(cov0) / static_cast<double>(base.size());
        std::vector<std::uint32_t> naive = base;
        if (log) fo_log_level(base, 0, 0, "alpha-correct", false);
        for (std::uint32_t l = 1; w > 1 || h > 1; ++l) {
            const std::uint32_t nw = std::max(1u, w >> 1), nh = std::max(1u, h >> 1);
            const std::vector<std::uint32_t> &src = chain.back();
            std::vector<std::uint32_t> dst(static_cast<std::size_t>(nw) * nh), nv(dst.size());
            std::vector<float> al(dst.size());
            for (std::uint32_t y = 0; y < nh; ++y) for (std::uint32_t x = 0; x < nw; ++x) {
                double sr = 0, sg = 0, sb = 0, sa = 0, ur = 0, ug = 0, ub = 0, ua = 0;
                int cnt = 0;
                for (std::uint32_t dy = 0; dy < 2; ++dy) for (std::uint32_t dx = 0; dx < 2; ++dx) {
                    const std::uint32_t sx = std::min(w - 1, x * 2 + dx), sy = std::min(h - 1, y * 2 + dy);
                    const std::uint32_t c = src[static_cast<std::size_t>(sy) * w + sx];
                    const double a = c >> 24;
                    sr += a * (c & 255), sg += a * ((c >> 8) & 255), sb += a * ((c >> 16) & 255), sa += a;
                    ur += c & 255, ug += (c >> 8) & 255, ub += (c >> 16) & 255, ua += a;
                    ++cnt;
                }
                const double mr = sa > 0 ? sr / sa : ur / cnt, mg = sa > 0 ? sg / sa : ug / cnt, mb = sa > 0 ? sb / sa : ub / cnt;
                al[static_cast<std::size_t>(y) * nw + x] = static_cast<float>(sa / cnt);
                dst[static_cast<std::size_t>(y) * nw + x] = static_cast<std::uint32_t>(std::lround(mr)) | static_cast<std::uint32_t>(std::lround(mg)) << 8 | static_cast<std::uint32_t>(std::lround(mb)) << 16;
                (void)ua;
            }
            double lo = 1.0, hi = 16.0;   // alpha scale: share of texels with scaled alpha >= 64 = target
            auto share = [&](double k) { std::size_t c = 0; for (const float a : al) c += a * k >= 64.0; return static_cast<double>(c) / static_cast<double>(al.size()); };
            double k = 1.0;
            if (target > 0.0 && target < 0.999) {
                if (share(1.0) >= target) k = 1.0;
                else { for (int it = 0; it < 24; ++it) { k = 0.5 * (lo + hi); if (share(k) >= target) hi = k; else lo = k; } k = hi; }
            }
            for (std::size_t i = 0; i < dst.size(); ++i) dst[i] |= static_cast<std::uint32_t>(std::min(128.0, std::lround(al[i] * k) * 1.0)) << 24;
            if (log) {   // naive box chain of the same texture for the comparison: black colour of transparent texels bleeds in
                std::vector<std::uint32_t> nn(dst.size());
                for (std::uint32_t y = 0; y < nh; ++y) for (std::uint32_t x = 0; x < nw; ++x) {
                    double s[4] = {};
                    for (std::uint32_t dy = 0; dy < 2; ++dy) for (std::uint32_t dx = 0; dx < 2; ++dx) { const std::uint32_t c = naive[static_cast<std::size_t>(std::min(h - 1, y * 2 + dy)) * w + std::min(w - 1, x * 2 + dx)]; for (int q = 0; q < 4; ++q) s[q] += (c >> (8 * q)) & 255; }
                    nn[static_cast<std::size_t>(y) * nw + x] = static_cast<std::uint32_t>(s[0] / 4) | static_cast<std::uint32_t>(s[1] / 4) << 8 | static_cast<std::uint32_t>(s[2] / 4) << 16 | static_cast<std::uint32_t>(s[3] / 4) << 24;
                }
                naive.swap(nn);
                fo_log_level(dst, l, 0, "alpha-correct", false);
                fo_log_level(naive, l, 0, "naive box (old)", false);
            }
            chain.push_back(std::move(dst));
            w = nw, h = nh;
        }
    }

    void fo_upload_step(VkDeviceSize &used) {   // all object textures before anything is drawn (called from far_upload_step)
        if (!fo_ready_ || fo_tex_all_) return;
        const VkDeviceSize start = used;
        while (fo_cur_tex_ < fo_tex_.size()) {
            FoTex &t = fo_tex_[fo_cur_tex_];
            VkDeviceSize bytes = 0;
            if (fo_game_filter_) bytes = static_cast<VkDeviceSize>(t.w) * t.h * 4;
            else for (std::uint32_t w = t.w, h = t.h;; w = std::max(1u, w >> 1), h = std::max(1u, h >> 1)) { bytes += (static_cast<VkDeviceSize>(w) * h * 4 + 255) & ~VkDeviceSize(255); if (w == 1 && h == 1) break; }
            if (!(used + bytes <= kStagingBytes && (used == start || used - start + bytes <= far_budget_))) return;
            PendingTexture pt;
            pt.w = t.w, pt.h = t.h, pt.px.resize(static_cast<std::size_t>(t.w) * t.h);
            std::memcpy(pt.px.data(), fo_data_.data() + t.off, pt.px.size() * 4);
            std::vector<std::vector<std::uint32_t>> chain;
            if (!fo_game_filter_) fo_build_chain(pt.px, t.w, t.h, chain, t.aim == 321);
            else if (t.aim == 321) fo_log_level(pt.px, 0, 0, "game (nearest, no mips)", true);
            if (!upload_texture(pt, used, t.gpu, fo_game_filter_ ? nullptr : &chain, fo_game_filter_)) return;
            tp_.register_index(1, &t.gpu, fo_cur_tex_, t.w, t.h, pt.px, t.aim);   // texture pack, by index
            ++fo_cur_tex_;
        }
        fo_tex_all_ = true;
        std::fprintf(stderr, "[skyo-obj] FAROBJ: all %zu object textures resident, objects drawn from now on\n", fo_tex_.size());
    }

    // ---- animation (SKYO_VR_FAROBJ_ANIM). Angle of a record at vblank v: the last live reading of the game actor (base at t0) advanced by the measured updates per vblank; free-running from 0 / the record's rotation before.
    static void fo_rotmat(const float rot[3], bool flip, double M[3][3]) {   // same formula as create_farobj: M = Rz * Rx * Ry (row vectors)
        const double kD = 3.14159265358979323846 / 180.0, ax = rot[0] * kD, ay = (flip ? -rot[1] : rot[1]) * kD, az = rot[2] * kD;
        const double cx = std::cos(ax), sx = std::sin(ax), cy = std::cos(ay), sy = std::sin(ay), cz = std::cos(az), sz = std::sin(az);
        const double Rz[3][3] = {{cz, sz, 0}, {-sz, cz, 0}, {0, 0, 1}}, Rx[3][3] = {{1, 0, 0}, {0, cx, sx}, {0, -sx, cx}}, Ry[3][3] = {{cy, 0, -sy}, {0, 1, 0}, {sy, 0, cy}};
        double A[3][3] = {};
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k) A[i][j] += Rz[i][k] * Rx[k][j];
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { M[i][j] = 0; for (int k = 0; k < 3; ++k) M[i][j] += A[i][k] * Ry[k][j]; }
    }
    double fo_angle(const FoRec &R, std::uint64_t vbl) const {
        if (fo_phase_) return R.ph;   // B222
        const FoDyn &D = fo_dyn_[R.dyn];
        const double steps = static_cast<double>(fo_upf_) * (static_cast<double>(vbl) - static_cast<double>(R.ang_t0));
        const double a = D.kind == 1 ? R.ang_base - static_cast<double>(R.r8) * steps : R.ang_base + 0.5 * steps;
        return std::fmod(a, 360.0);
    }
    std::uint64_t fo_anim_field_ = ~0ull;   // B230: the blade shadows need the angles before the eye passes
    void fo_anim_once(const Mesh &ms) { if (ms.field != fo_anim_field_) fo_anim_field_ = ms.field, fo_anim_update(ms); }
    void fo_anim_update(const Mesh &ms) {   // once per new field: take the game's live angles, keep phase when its actor appears / goes
        if (!fo_anim_ || fo_dyn_.empty()) return;
        if (fo_phase_) { fo_phase_update(ms); return; }   // B222
        const std::uint64_t vbl = ms.field + 1;
        SkyoFoLive buf[128];
        std::uint64_t fr = 0, sl = 0;
        const std::uint32_t n = skyo_vr_far_anim_get(&fr, &sl, buf, 128);
        std::vector<std::uint32_t> now;
        for (std::uint32_t i = 0; i < n; ++i) {
            const auto it = fo_key_rec_.find((static_cast<std::uint32_t>(buf[i].cz) * 40u + buf[i].cx) * 0x400u + buf[i].idx);
            if (it == fo_key_rec_.end()) continue;
            FoRec &R = fo_recs_[it->second];
            if (R.dyn < 0) continue;
            const FoDyn &D = fo_dyn_[R.dyn];
            const double v = D.kind == 1 ? static_cast<double>(buf[i].inst) : static_cast<double>(D.kind == 2 ? buf[i].a0 : buf[i].a4);
            if (D.kind == 1 && v > 1e29) continue;   // no valid reading
            now.push_back(it->second);
            if (!R.live) {
                const double ours = fo_angle(R, fr), jump = std::fmod(std::fmod(v - ours, 360.0) + 540.0, 360.0) - 180.0;
                if (fo_anim_logs_ < 60) ++fo_anim_logs_, std::fprintf(stderr, "[skyo-obj] ANIM game actor APPEARS vblank %llu chunk (%d,%d) rec %d type %d: game angle %.2f, ours (free-running) %.2f, jump %.2f deg%s\n", static_cast<unsigned long long>(fr), R.cx, R.cz, R.idx, R.typ, v, ours, jump, R.seen_live ? "" : " (first time: ours was never phase-matched)");
                R.live = true, R.seen_live = true, R.anchor_ang = v, R.anchor_fr = fr;
                fo_live_.push_back(it->second);
            } else if (fr >= R.anchor_fr + 60) {   // updates per vblank = angle travelled / rate / vblanks
                const double d = D.kind == 1 ? std::fmod(std::fmod(R.anchor_ang - v, 360.0) + 360.0, 360.0) / std::max(1e-3, static_cast<double>(R.r8)) : std::fmod(std::fmod(v - R.anchor_ang, 360.0) + 360.0, 360.0) / 0.5;
                const double upf = d / static_cast<double>(fr - R.anchor_fr);
                if (upf > 1e-3 && upf < 4.0) {
                    fo_upf_sum_ += upf, ++fo_upf_n_;
                    if (!fo_upf_fixed_) fo_upf_ = static_cast<float>(fo_upf_sum_ / fo_upf_n_);
                    if (fo_upf_n_ <= 8 || fo_upf_n_ % 20 == 0) std::fprintf(stderr, "[skyo-obj] ANIM measured game updates per vblank (chunk (%d,%d) rec %d type %d, %llu vblanks): %.3f | mean of %u samples %.3f -> %s %.3f\n", R.cx, R.cz, R.idx, R.typ, static_cast<unsigned long long>(fr - R.anchor_fr), upf, fo_upf_n_, fo_upf_sum_ / fo_upf_n_, fo_upf_fixed_ ? "FIXED" : "used", static_cast<double>(fo_upf_));
                }
                R.anchor_ang = v, R.anchor_fr = fr;
            }
            R.ang_base = v, R.ang_t0 = fr;
        }
        for (std::size_t i = 0; i < fo_live_.size();) {   // actors that vanished: ours keeps going from the last reading (base / t0 stay)
            if (std::find(now.begin(), now.end(), fo_live_[i]) == now.end()) {
                FoRec &R = fo_recs_[fo_live_[i]];
                R.live = false;
                if (fo_anim_logs_ < 60) ++fo_anim_logs_, std::fprintf(stderr, "[skyo-obj] ANIM game actor GONE chunk (%d,%d) rec %d type %d: ours continues from %.2f deg at %.3f updates per vblank\n", R.cx, R.cz, R.idx, R.typ, fo_angle(R, vbl), static_cast<double>(fo_upf_));
                fo_live_[i] = fo_live_.back(), fo_live_.pop_back();
            } else ++i;
        }
        if (vbl >= fo_anim_next_log_) { fo_anim_next_log_ = vbl + 1200; std::fprintf(stderr, "[skyo-obj] ANIM status vblank %llu: %zu game actors live, updates per vblank %.3f (%u samples), game snapshot vblank %llu\n", static_cast<unsigned long long>(vbl), fo_live_.size(), static_cast<double>(fo_upf_), fo_upf_n_, static_cast<unsigned long long>(fr)); }
    }
    // ---- B222 (SKYO_VR_FAROBJ_PHASE, default 1; 0 = the code above as before). docs\WINDMILLS.md, "Fix (B222)".
    // Our angle of every windmill / waterwheel is kept and advanced by the game's own step count (still in the pause). While the game's actor lives, ours IS its angle. Before the actor exists, ours is eased, turning at
    // 0.5 .. 1.5 x the normal rate (never backwards), so that it matches the game's start angle (mod the model's symmetry) at the predicted spawn: the game creates the actor when |dx| and |dz| to the plane are under 2300 m.
    static double fo_wrap(double a, double p) { a = std::fmod(a, p); return a > 0.5 * p ? a - p : (a <= -0.5 * p ? a + p : a); }
    // the smallest turn that maps the moving part onto itself (deg), from the model's own vertices: the largest n <= 36 for which every vertex turned by 360 / n lies on a vertex of the same texture group (within 4 % of the model's radius: the windmill's blades are hand-made, 2.5 m off each other on a 77 m rotor)
    double fo_symmetry(const FoDyn &D) const {
        std::vector<double> p(3ull * D.nv);
        for (std::uint32_t v = 0; v < D.nv; ++v) { float f[3]; std::memcpy(f, D.v + 28ull * v, 12); for (int j = 0; j < 3; ++j) p[3ull * v + j] = f[j] - (D.kind == 1 ? D.p[j] : 0.0f); }
        double tol = 0.3;
        for (std::uint32_t v = 0; v < D.nv; ++v) tol = std::max(tol, 0.04 * std::sqrt(p[3ull * v] * p[3ull * v] + p[3ull * v + 1] * p[3ull * v + 1] + p[3ull * v + 2] * p[3ull * v + 2]));
        for (int n = 36; n >= 2; --n) {
            const double r = 2.0 * 3.14159265358979323846 / n, c = std::cos(r), s = std::sin(r);
            double Rs[3][3] = {{1, 0, 0}, {0, c, s}, {0, -s, c}};
            if (D.kind == 1) {
                const double Rx[3][3] = {{1, 0, 0}, {0, c, s}, {0, -s, c}};
                double T[3][3] = {};
                for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k) T[i][j] += D.B[k * 3 + i] * Rx[k][j];
                for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { Rs[i][j] = 0; for (int k = 0; k < 3; ++k) Rs[i][j] += T[i][k] * D.B[k * 3 + j]; }
            } else if (D.kind != 2) { const double Ry[3][3] = {{c, 0, -s}, {0, 1, 0}, {s, 0, c}}; std::memcpy(Rs, Ry, sizeof Rs); }
            bool all = D.nv > 0;
            for (std::uint32_t g = 0; g < D.ng && all; ++g) {
                const FoGroup &G = fo_dgroups_[D.g0 + g];
                for (std::uint32_t v = G.first; v < G.first + G.count && all; ++v) {
                    double q[3];
                    for (int j = 0; j < 3; ++j) q[j] = p[3ull * v] * Rs[0][j] + p[3ull * v + 1] * Rs[1][j] + p[3ull * v + 2] * Rs[2][j];
                    bool hit = false;
                    for (std::uint32_t u = G.first; u < G.first + G.count && !hit; ++u) hit = std::fabs(p[3ull * u] - q[0]) < tol && std::fabs(p[3ull * u + 1] - q[1]) < tol && std::fabs(p[3ull * u + 2] - q[2]) < tol;
                    all = hit;
                }
            }
            if (all) return 360.0 / n;
        }
        return 360.0;
    }
    void fo_phase_init() {
        fo_dynrecs_.clear();
        for (std::uint32_t i = 0; i < fo_recs_.size(); ++i) if (fo_recs_[i].dyn >= 0) { fo_recs_[i].ph = fo_recs_[i].ang_base; fo_dynrecs_.push_back(i); }
        std::string sl;
        for (FoDyn &D : fo_dyn_) {
            D.sym = fo_symmetry(D);
            char b[80];
            std::snprintf(b, sizeof b, "%smodel %u (%s): %.1f deg", sl.empty() ? "" : ", ", D.mid, D.kind == 1 ? "windmill" : "waterwheel", D.sym);
            sl += b;
        }
        std::fprintf(stderr, "[skyo-obj] FAROBJ_PHASE ON (SKYO_VR_FAROBJ_PHASE=0 = the old behaviour): %zu windmills / waterwheels advance by the game's step count; destroyed actors ignored; ours is eased to the game's start angle before the game creates its own (2300 m) | symmetry %s\n", fo_dynrecs_.size(), sl.c_str());
    }
    void fo_phase_update(const Mesh &ms) {
        if (!ms.far_step_ok) return;
        std::uint64_t s = ms.far_step;
        if (fo_ph_have_ && s < fo_ph_step_ && fo_ph_step_ - s <= 8) s = fo_ph_step_;   // a field without its own record shows an older one: ours never goes back
        std::uint64_t ds = 0;
        if (fo_ph_have_ && s >= fo_ph_step_ && s - fo_ph_step_ <= 600) ds = s - fo_ph_step_;
        if (!fo_ph_have_ || s != fo_ph_step_) {   // plane velocity, game metres per step (a jump, a retry or a loaded state: forgotten)
            const double vx = ds ? (ms.far_ppos[0] - fo_ph_pos_[0]) / static_cast<double>(ds) : 0.0, vz = ds ? (ms.far_ppos[1] - fo_ph_pos_[1]) / static_cast<double>(ds) : 0.0;
            if (ds && std::fabs(vx) < 20.0 && std::fabs(vz) < 20.0) {
                const double k = fo_ph_vel_ok_ ? std::min(1.0, 0.1 * static_cast<double>(ds)) : 1.0;
                fo_ph_vel_[0] += k * (vx - fo_ph_vel_[0]), fo_ph_vel_[1] += k * (vz - fo_ph_vel_[1]), fo_ph_vel_ok_ = true;
            } else fo_ph_vel_ok_ = false, fo_ph_vel_[0] = fo_ph_vel_[1] = 0.0;
            fo_ph_have_ = true, fo_ph_step_ = s, fo_ph_pos_[0] = ms.far_ppos[0], fo_ph_pos_[1] = ms.far_ppos[1];
        }
        auto rate = [&](const FoRec &R) { return fo_dyn_[R.dyn].kind == 1 ? -static_cast<double>(R.r8) : 0.5; };   // deg per step, in the game's own sense
        if (ds) for (const std::uint32_t i : fo_dynrecs_) { FoRec &R = fo_recs_[i]; R.ph = std::fmod(R.ph + rate(R) * static_cast<double>(ds), 360.0); }
        SkyoFoLive buf[128];
        std::uint64_t fr = 0, sl = 0;
        const std::uint32_t n = skyo_vr_far_anim_get(&fr, &sl, buf, 128);
        ++fo_ph_pass_;
        for (std::uint32_t i = 0; i < n; ++i) {
            const auto it = fo_key_rec_.find((static_cast<std::uint32_t>(buf[i].cz) * 40u + buf[i].cx) * 0x400u + buf[i].idx);
            if (it == fo_key_rec_.end()) continue;
            FoRec &R = fo_recs_[it->second];
            if (R.dyn < 0) continue;
            const FoDyn &D = fo_dyn_[R.dyn];
            const double v = D.kind == 1 ? static_cast<double>(buf[i].inst) : static_cast<double>(D.kind == 2 ? buf[i].a0 : buf[i].a4);
            if (!(std::fabs(v) < 1e6)) continue;   // no valid reading
            const std::int64_t lag = static_cast<std::int64_t>(s - sl);   // the newest reading may be some steps ahead of this picture
            if (lag < -600 || lag > 600) continue;
            const double game = std::fmod(v + rate(R) * static_cast<double>(lag), 360.0);
            if (!R.live) {
                R.live = true;
                const double wx = R.cx * 4000.0 + R.pos[0], wz = R.cz * 4000.0 + R.pos[2], px = ms.far_ppos[0], pz = ms.far_ppos[1];
                const double ex = wx - ms.far_eye[0], ey = R.pos[1] - ms.far_eye[1], ez = wz - ms.far_eye[2];
                const double eased = R.ease_on ? static_cast<double>(s - R.ease_st) / 60.0 : 0.0, early = R.ease_on && R.ease_ok ? static_cast<double>(s - R.ease_ok_st) / 60.0 : 0.0;
                if (fo_ph_logs_ < 400) ++fo_ph_logs_, std::fprintf(stderr, "[skyo-obj] PHASE hand-over step %llu chunk (%d,%d) rec %d type %d: %.0f m away (max |dx|,|dz| of the plane %.0f m), angle difference %.1f deg, game %.1f ours %.1f, eased for %.1f s, matched %.1f s before\n",
                        static_cast<unsigned long long>(s), R.cx, R.cz, R.idx, R.typ, std::sqrt(ex * ex + ey * ey + ez * ez), std::max(std::fabs(wx - px), std::fabs(wz - pz)), fo_wrap(game - R.ph, D.sym), game, R.ph, eased, early);
                R.ease_on = false, R.ease_ok = false;
            }
            R.ph = game, R.seen = fo_ph_pass_;
        }
        for (const std::uint32_t i : fo_dynrecs_) {
            FoRec &R = fo_recs_[i];
            if (R.live && R.seen != fo_ph_pass_) {
                R.live = false;
                if (fo_ph_logs_ < 400) ++fo_ph_logs_, std::fprintf(stderr, "[skyo-obj] PHASE step %llu chunk (%d,%d) rec %d type %d: the game's actor is gone, ours goes on from %.1f deg\n", static_cast<unsigned long long>(s), R.cx, R.cz, R.idx, R.typ, R.ph);
            }
            if (R.live || !ds || !fo_ph_vel_ok_) continue;
            // steps until the plane, going on as now, is inside the 2300 m box of this record (the game's actor starts about 1.5 steps later: measured)
            const double rel[2] = {R.cx * 4000.0 + R.pos[0] - ms.far_ppos[0], R.cz * 4000.0 + R.pos[2] - ms.far_ppos[1]};
            double in = -1e30, out = 1e30;
            for (int k = 0; k < 2; ++k) {
                if (std::fabs(fo_ph_vel_[k]) < 1e-4) { if (std::fabs(rel[k]) >= 2300.0) out = -1e30; continue; }
                const double a = (rel[k] - 2300.0) / fo_ph_vel_[k], b = (rel[k] + 2300.0) / fo_ph_vel_[k];
                in = std::max(in, std::min(a, b)), out = std::min(out, std::max(a, b));
            }
            if (!(in <= out && in > 0.0 && in < 3600.0)) continue;   // not coming, already inside, or more than a minute away
            const FoDyn &D = fo_dyn_[R.dyn];
            const double w = rate(R), T = std::max(in, static_cast<double>(ds)), d = fo_wrap(R.ang_base - (R.ph + w * (in + 1.5)), D.sym), most = 0.5 * std::fabs(w) * static_cast<double>(ds);
            const double turn = std::max(-most, std::min(most, d * static_cast<double>(ds) / T));
            if (!R.ease_on) R.ease_on = true, R.ease_st = s, R.ease_ok = false;
            R.ph = std::fmod(R.ph + turn, 360.0);
            if (std::fabs(d - turn) < 2.0) { if (!R.ease_ok) R.ease_ok = true, R.ease_ok_st = s; } else R.ease_ok = false;
        }
        static const bool plog = [] { const char *v = std::getenv("SKYO_VR_FAROBJ_PHASE_LOG"); return v && v[0] == '1'; }();   // test only: the drawn angle of every windmill / waterwheel within 5 km, each field
        if (plog) for (const std::uint32_t i : fo_dynrecs_) {
            const FoRec &R = fo_recs_[i];
            const double dx = R.cx * 4000.0 + R.pos[0] - ms.far_eye[0], dz = R.cz * 4000.0 + R.pos[2] - ms.far_eye[2];
            if (dx * dx + dz * dz < 25e6) std::fprintf(stderr, "[skyo-phlog] %llu %llu %d %d %d %.3f %d %.0f\n", static_cast<unsigned long long>(ms.field), static_cast<unsigned long long>(s), R.cx, R.cz, R.idx, R.ph, R.live ? 1 : 0, std::sqrt(dx * dx + dz * dz));
        }
    }
    // writes the transformed vertices of the dynamic part of R at angle a (deg) into the mapped buffer copy; same space as the baked static vertices (chunk-local game metres)
    void fo_rebake(const FoRec &R, double a, FarVertex *dst) const {
        const FoDyn &D = fo_dyn_[R.dyn];
        double M[3][3], Rs[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
        if (D.kind == 1) {
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) M[i][j] = R.Mr[i * 3 + j];
            const double r = a * static_cast<double>(fo_anim_dir_) * 3.14159265358979323846 / 180.0, c = std::cos(r), sn = std::sin(r);
            const double Rx[3][3] = {{1, 0, 0}, {0, c, sn}, {0, -sn, c}};
            double T[3][3] = {};   // Rs = B^T * Rx * B (row vectors: v' = (v - p) Rs + p, rotation about the node-local x axis through the pivot)
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) for (int k = 0; k < 3; ++k) T[i][j] += D.B[k * 3 + i] * Rx[k][j];
            for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { Rs[i][j] = 0; for (int k = 0; k < 3; ++k) Rs[i][j] += T[i][k] * D.B[k * 3 + j]; }
        } else {
            float rot[3] = {R.rot[0], R.rot[1], R.rot[2]};
            rot[D.kind == 2 ? 0 : 1] = static_cast<float>(a * fo_anim_dir_);
            fo_rotmat(rot, fo_yawflip_, M);
        }
        for (std::uint32_t v = 0; v < D.nv; ++v) {
            FarVertex fv;
            std::memcpy(&fv, D.v + 28ull * v, 28);
            double p[3] = {fv.x, fv.y, fv.z};
            if (D.kind == 1) { double q[3]; for (int j = 0; j < 3; ++j) q[j] = (p[0] - D.p[0]) * Rs[0][j] + (p[1] - D.p[1]) * Rs[1][j] + (p[2] - D.p[2]) * Rs[2][j] + D.p[j]; for (int j = 0; j < 3; ++j) p[j] = q[j]; }
            double q[3];
            for (int j = 0; j < 3; ++j) q[j] = p[0] * M[0][j] + p[1] * M[1][j] + p[2] * M[2][j] + R.pos[j];
            std::int8_t nb[4];
            std::memcpy(nb, &fv.nrm, 4);
            double n0[3] = {nb[0] / 127.0, nb[1] / 127.0, nb[2] / 127.0};
            if (D.kind == 1) { double t[3]; for (int j = 0; j < 3; ++j) t[j] = n0[0] * Rs[0][j] + n0[1] * Rs[1][j] + n0[2] * Rs[2][j]; for (int j = 0; j < 3; ++j) n0[j] = t[j]; }
            double nq[3];
            for (int j = 0; j < 3; ++j) nq[j] = n0[0] * M[0][j] + n0[1] * M[1][j] + n0[2] * M[2][j];
            const double nl = std::sqrt(nq[0] * nq[0] + nq[1] * nq[1] + nq[2] * nq[2]);
            for (int j = 0; j < 3; ++j) nb[j] = static_cast<std::int8_t>(std::lround(std::max(-127.0, std::min(127.0, nl > 1e-6 ? nq[j] / nl * 127.0 : 0.0))));
            std::memcpy(&fv.nrm, nb, 4);
            fv.x = static_cast<float>(q[0]), fv.y = static_cast<float>(q[1]), fv.z = static_cast<float>(q[2]);
            dst[v] = fv;
        }
    }

    // called from record_farland (both eyes, and the RING overlay pass). pl = frustum planes of the projection, game_draws = chunks the game draws itself this field.
    void record_farobj(const Mat4 &proj, const Mat4 &view, const float (*pl)[4], const bool *game_draws, bool overlay, bool shf = false) {
        (void)proj;
        if (!fo_ready_ || !fo_tex_all_ || !mesh_) return;
        if (overlay && !far_ring_) return;
        const Mesh &ms = *mesh_;
        const float sc = ms.far_scale;
        std::int32_t slot_of_chunk_hint = 0;
        (void)slot_of_chunk_hint;
        const bool new_field = ms.field != fo_last_field_ && !overlay;
        if (new_field) fo_last_field_ = ms.field, fo_anim_once(ms);
        const bool night = fo_night_on_ && ms.far_night;   // B194
        if (new_field && fo_night_on_ && static_cast<int>(night) != fo_night_state_) {
            fo_night_state_ = night ? 1 : 0;
            std::fprintf(stderr, "[skyo-obj] FAROBJ_NIGHT field %llu: %s: %u houses and %u windmills on the whole map draw their %s walls\n", static_cast<unsigned long long>(ms.field), night ? "NIGHT" : "DAY", fo_night_n_[0], fo_night_n_[1], night ? "lit night" : "day");
        }
        const std::uint32_t dcopy = fo_dmap_ ? (fo_dcall_++ % fo_dcopies_) : 0;
        const std::uint64_t vbl_now = ms.field + 1;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &fo_vb_, &zero);
        const std::uint32_t shb = shf ? 1u << 14 : 0u;   // SKYO_VR_SUN_SHADOWS: the far objects receive the shadows too (far_sh shaders, the far shadow layout; its sets 2 and 3 were bound by record_farland)
        const VkPipelineLayout fl = shf ? far_sh_layout_ : far_layout_;
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(8u | 16u | 32u | (1u << 12) | shb));
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        std::uint32_t cur_smp = ~0u;
        VkBuffer cur_vb = fo_vb_;
        const std::uint32_t smp_idx = fo_game_filter_ ? 0u : 4u;
        const std::uint32_t pk_fo = 8u | 16u | 32u | (1u << 12) | shb, pk_fo_a2c = pk_fo | (1u << 13);   // B9: textured groups use the alpha-to-coverage pipeline (far.frag tint.a = 4)
        std::uint32_t fo_pipe = pk_fo;
        struct FarPC { float vp[16]; float q[4]; float tint[4]; float org[4]; float fog[4]; } fpc{};
        const std::uint32_t fpc_size = 128u;   // B75: the fog block follows org (both layouts)
        own_view(ms, fpc.fog);
        fpc.q[0] = srgb_ ? 1.0f : 0.0f;
        std::uint32_t drawn = 0, hidden = 0, overlap = 0, culled = 0, farc = 0, draws = 0, part = 0, part_tris = 0, part_all = 0;
        std::uint64_t tris = 0;
        for (const FoChunk &ch : fo_chunks_) {
            if (far_tunnel_hidden(ms, ch.x, ch.z)) continue;   // B283
            const bool in_ring = ch.x < 40 && ch.z < 70 && game_draws[ch.z * 40 + ch.x];
            if (overlay && !in_ring) continue;
            if (far_ring_ && !overlay && in_ring) continue;   // RING test: those are drawn by the overlay pass
            int slot = -1;
            for (int s = 0; s < 9; ++s) {
                const std::int32_t w = ms.far_wanted[s];
                if (w >= 0 && w == ms.far_resident[s] && (w & 255) == ch.x && ((w >> 8) & 255) == ch.z) slot = s;
            }
            const double tx = ch.x * 4000.0 - ms.far_eye[0], ty = -ms.far_eye[1], tz = ch.z * 4000.0 - ms.far_eye[2];
            Mat4 M = identity();
            for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
            const double t3[3] = {tx, ty, tz};
            for (int k = 0; k < 3; ++k) {
                double a = 0;
                for (int j = 0; j < 3; ++j) a += t3[j] * ms.far_m[j * 3 + k];
                M.m[12 + k] = static_cast<float>((k == 0 ? 1.0 : -1.0) * sc * a);
            }
            const Mat4 vp = mul(proj, mul(view, M));
            std::memcpy(fpc.vp, vp.m, sizeof fpc.vp);
            fpc.org[0] = static_cast<float>(tx), fpc.org[1] = static_cast<float>(ty), fpc.org[2] = static_cast<float>(tz), fpc.org[3] = 0.0f;
            for (std::uint32_t ri = ch.r0; ri < ch.r0 + ch.nr; ++ri) {
                const FoRec &R = fo_recs_[ri];
                bool hid = false;
                if (!overlay && slot >= 0) hid = (ms.far_obj[slot * 0x400 + R.idx] & 3) == 3;
                if (hid && R.typ == 144) {   // O6: type 144 = forest block with a distance LOD on the 3D camera-eye distance; from 2000 m the game draws NO model although the actor lives to 2500 m
                    const double dx = ch.x * 4000.0 + R.pos[0] - ms.far_eye[0], dy = R.pos[1] - ms.far_eye[1], dz = ch.z * 4000.0 + R.pos[2] - ms.far_eye[2];
                    if (std::sqrt(dx * dx + dy * dy + dz * dz) >= fo_t144_) hid = false;
                }
                if (new_field) {
                    const std::uint16_t run = hid ? static_cast<std::uint16_t>(std::min<int>(fo_hid_run_[ri] + 1, 60000)) : 0;
                    if (hid != (fo_hid_prev_[ri] != 0) && fo_events_ < 80) {
                        ++fo_events_;
                        std::fprintf(stderr, "[skyo-obj] HANDOVER field %llu chunk (%d,%d) rec %d type %d model slot %u: game copy %s (flag + nodes); ours %s\n", static_cast<unsigned long long>(ms.field), R.cx, R.cz, R.idx, R.typ, R.model, hid ? "ACTIVE" : "GONE", hid ? "kept for the overlap fields, then hidden" : "drawn again");
                    }
                    fo_hid_run_[ri] = run, fo_hid_prev_[ri] = hid ? 1 : 0;
                }
                bool ours = true, partial = false;
                float bias = 0.0f;
                if (overlay) bias = far_ring_lift_;
                else if (hid) {
                    ++hidden;
                    if (fo_hid_run_[ri] <= fo_overlap_) bias = -fo_bias_, ++overlap;
                    else if (fo_sortcut_ && R.npl > 0) partial = true;   // SKYO_VR_FAROBJ_SORTCUT: only the polygons the game's sorted path drops (>= 2000 m deep along its camera axis)
                    else ours = false;
                }
                if (!ours) continue;
                // cull: bounding sphere vs the four side planes and the distance limit
                float mc[3];
                for (int k = 0; k < 3; ++k) mc[k] = M.m[12 + k] + M.m[0 + k] * R.sph[0] + M.m[4 + k] * R.sph[1] + M.m[8 + k] * R.sph[2];
                float ec[3];
                for (int k = 0; k < 3; ++k) ec[k] = view.m[12 + k] + view.m[0 + k] * mc[0] + view.m[4 + k] * mc[1] + view.m[8 + k] * mc[2];
                const float rad = sc * R.sph[3];
                if (std::sqrt(ec[0] * ec[0] + ec[1] * ec[1] + ec[2] * ec[2]) > (((fpc.fog[2] > 0.0f && fpc.fog[2] < fo_dist_) ? fpc.fog[2] : fo_dist_) + R.sph[3]) * sc) { ++farc; continue; }   // B75: also the PC OPTIONS draw limit
                bool out = false;
                for (int p = 0; p < 4; ++p) if (pl[p][0] * ec[0] + pl[p][1] * ec[1] + pl[p][2] * ec[2] + pl[p][3] < -rad) { out = true; break; }
                if (out) { ++culled; continue; }
                fpc.q[1] = 1e-6f, fpc.q[2] = 0.0f, fpc.q[3] = bias;   // B230: q.y > 0 marks an object for far_sh.frag (no contact darkening on objects); as a height offset it is nothing
                // state of one group (pipeline, textures, push constants); false = nothing to draw
                auto setup_group = [&](const FoGroup &G) -> bool {
                        std::uint32_t tex = G.tex;
                        if (tex == 0xFFFFFFFEu) return false;
                        if (tex != 0xFFFFFFFFu && R.ovr >= 0) tex = static_cast<std::uint32_t>(R.ovr);
                        const bool lit_walls = night && (R.typ == 1 || R.typ == 168);   // B194: every node of these models is a night-wall node in the game, the untextured triangles too
                        if (lit_walls && tex != 0xFFFFFFFFu) tex = static_cast<std::uint32_t>(fo_night_tex_[R.typ == 1 ? 0 : 1]);
                        fpc.q[2] = lit_walls ? -1.0f : 0.0f;   // q.z < 0: unlit (far.vert / far_sh.vert)
                        if (fo_skip_tex_ && tex != 0xFFFFFFFFu && tex < fo_tex_.size() && fo_tex_[tex].aim == fo_skip_tex_) { ++fo_skip_groups_; return false; }   // B136 SKYO_VR_FAROBJ_SKIP_TEX
                        VkDescriptorSet set = white_.set;
                        if (tex != 0xFFFFFFFFu) {
                            set = fo_tex_[tex].gpu.set ? fo_tex_[tex].gpu.set : white_.set;
                            fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = fo_game_filter_ ? 3.0f : (a2c_on_ ? 4.0f : 2.0f);
                            if (fo_tex_[tex].gpu.set) { float tus = 1.0f, tvs = 1.0f; if (tp_.pick(fo_tex_[tex].gpu, set, tus, tvs, fo_game_filter_)) fpc.tint[1] = 128.0f / 255.0f; }   // texture pack: BC7 image, alpha stored x 255 / 128
                        } else fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = 0.0f;
                        const std::uint32_t want_pipe = (tex != 0xFFFFFFFFu && a2c_on_ && !fo_game_filter_) ? pk_fo_a2c : pk_fo;
                        if (want_pipe != fo_pipe) { vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(want_pipe)); fo_pipe = want_pipe; }
                        if (set != cur_set) { vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 0, 1, &set, 0, nullptr); cur_set = set; }
                        if (cur_smp != smp_idx) { vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 1, 1, &smp_sets_[smp_idx], 0, nullptr); cur_smp = smp_idx; }
                        vkCmdPushConstants(cmd_, fl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, fpc_size, &fpc);
                        return true;
                };
                auto draw_groups = [&](const FoGroup *gs, std::uint32_t ng, std::uint32_t vbase, VkBuffer vb) {
                    if (cur_vb != vb) { vkCmdBindVertexBuffers(cmd_, 0, 1, &vb, &zero); cur_vb = vb; }
                    for (std::uint32_t g = 0; g < ng; ++g) {
                        const FoGroup &G = gs[g];
                        if (!setup_group(G)) continue;
                        vkCmdDraw(cmd_, G.count, 1, vbase + G.first, 0);
                        ++draws, tris += G.count / 3;
                    }
                };
                const FoModel &Md = fo_models_[R.model];
                if (partial) {   // the polygons of R that the game does not draw: nearest corner >= limit deep along the game camera's axis (that axis: this field's own camera, the one its VU0 test used)
                    if (cur_vb != fo_vb_) { vkCmdBindVertexBuffers(cmd_, 0, 1, &fo_vb_, &zero); cur_vb = fo_vb_; }
                    const double m0 = ms.far_m[2], m1 = ms.far_m[5], m2 = ms.far_m[8];
                    const double ox = ch.x * 4000.0 - ms.far_eye[0], oy = -ms.far_eye[1], oz = ch.z * 4000.0 - ms.far_eye[2];
                    const double lim = static_cast<double>(fo_cut_m_) - static_cast<double>(fo_cut_margin_);
                    std::uint32_t last_grp = ~0u, run_first = 0, run_cnt = 0, np = 0, nt = 0;
                    double dlo = 1e30, dhi = -1e30;
                    auto flush = [&]() {
                        if (!run_cnt) return;
                        vkCmdDraw(cmd_, run_cnt, 1, run_first, 0);
                        ++draws, tris += run_cnt / 3, nt += run_cnt / 3, run_cnt = 0;
                    };
                    for (std::uint32_t i = 0; i < R.npl; ++i) {
                        const FoPoly &q = fo_polys_[R.pl0 + i];
                        double dm = 1e30;
                        for (int c = 0; c < q.nc; ++c) dm = std::min(dm, (ox + q.p[c][0]) * m0 + (oy + q.p[c][1]) * m1 + (oz + q.p[c][2]) * m2);
                        dlo = std::min(dlo, dm), dhi = std::max(dhi, dm);
                        if (dm < lim) { flush(); continue; }
                        ++np;
                        if (q.grp != last_grp) {
                            flush();
                            last_grp = q.grp;
                            if (!setup_group(fo_groups_[Md.g0 + q.grp])) { last_grp = ~0u; continue; }
                        }
                        if (run_cnt && run_first + run_cnt == q.first) run_cnt += 3u * q.ntri;
                        else flush(), run_first = q.first, run_cnt = 3u * q.ntri;
                    }
                    flush();
                    if (new_field && fo_sortcut_log_ && fo_cut_logs_ < 4000 && fo_cut_np_[ri] != np) {
                        fo_cut_np_[ri] = static_cast<std::uint16_t>(np);
                        ++fo_cut_logs_;
                        std::fprintf(stderr, "[skyo-obj] SORTCUT field %llu chunk (%d,%d) rec %d type %d: %u of %u polygons drawn by ours (%u triangles), nearest-corner depth along the game axis %.1f .. %.1f m\n", static_cast<unsigned long long>(ms.field), R.cx, R.cz, R.idx, R.typ, np, R.npl, nt, dlo, dhi);
                    }
                    ++part, part_tris += nt, part_all += R.npl;
                    continue;
                }
                if (R.dyn < 0 || fo_dyn_[R.dyn].kind == 1) draw_groups(&fo_groups_[Md.g0], Md.ng, R.v0, fo_vb_);
                if (R.dyn >= 0 && fo_dmap_) {   // animated part: rebaked at this field's angle into this call's own buffer copy (the GPU may still read the earlier copies)
                    const FoDyn &D = fo_dyn_[R.dyn];
                    const std::uint32_t base = dcopy * fo_dtotal_ + R.dv0;
                    fo_rebake(R, fo_angle(R, vbl_now), fo_dmap_ + base);
                    draw_groups(&fo_dgroups_[D.g0], D.ng, base, fo_dvb_);
                }
                ++drawn;
            }
        }
        if (!overlay) fo_stat_part_ = part, fo_stat_part_tris_ = part_tris, fo_stat_part_all_ = part_all;
        if (!overlay) fo_stat_drawn_ = drawn, fo_stat_hidden_ = hidden, fo_stat_overlap_ = overlap, fo_stat_culled_ = culled, fo_stat_far_ = farc, fo_stat_draws_ = draws, fo_stat_tris_ = tris;
    }
    void print_farobj_stats() {
        if (!fo_ready_) return;
        if (nf_on_) std::fprintf(stderr, "[skyo-obj] NEARFIX so far: %zu near textures known as object textures, draws given the hill shadows %llu, tree draws with the far copy's texture %llu\n", nf_tex_.size(), static_cast<unsigned long long>(nf_draws_shadow_), static_cast<unsigned long long>(nf_draws_tree_));
        sh_obj_stats();
        std::fprintf(stderr, "[skyo-obj]   far objects per eye (last field): %u records drawn (%llu triangles, %u draw calls), %u game copies active (%u of them still drawn by us during the overlap), %u outside the view, %u beyond %.0f m | textures %s\n",
                     fo_stat_drawn_, static_cast<unsigned long long>(fo_stat_tris_), fo_stat_draws_, fo_stat_hidden_, fo_stat_overlap_, fo_stat_culled_, fo_stat_far_, static_cast<double>(fo_dist_), fo_tex_all_ ? "all resident" : "still uploading (nothing drawn yet)");
        if (fo_sortcut_ && fo_stat_part_) std::fprintf(stderr, "[skyo-obj]   SORTCUT (last field, per eye): %u game-copied see-through records, ours draws %u triangles of their %u polygons\n", fo_stat_part_, fo_stat_part_tris_, fo_stat_part_all_);
    }

    std::unordered_map<std::uint64_t, std::array<float, 3>> tex_mean_;
    VkBuffer sea_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory sea_mem_ = VK_NULL_HANDLE;
    Vertex *sea_v_ = nullptr;
    std::uint32_t sea_rgb_ = 0;
    bool sea_on_ = false, sea_logged_ = false, sea_fallback_ = false;
    // B13: the far sea textured like the game's own sea. The game draws its sea as two translucent layers of one texture (TBP 0x3480) in a square of +-2400 m around the eye; our far sea keeps one flat colour under it
    // everywhere and draws the same two layers (same texture, same vertex colour and alpha, UV maps measured live from the game's own sea vertices, vr_mesh.cpp) OUTSIDE that square, so that the game's patch and ours are one
    // surface (SKYO_VR_FARSEA_TEX=0: flat colour only). The streak layer (TBP 0x1A40) is not reproduced.
    static constexpr int kSeaG = 21;   // grid lines per axis (the cells grow away from the eye, so the UVs stay precise)
    static constexpr int kSeaCells = (kSeaG - 1) * (kSeaG - 1);
    bool sea_tex_on_ = false;
    struct SeaL { bool ok = false; double g[4] = {}, ph[2] = {}, rate[2] = {}; std::uint64_t fit_field = 0, tex = 0; std::uint32_t vc = 0, tbp = 0, blend = 0, tfx = 0, tcc = 0; int nrate = 0; bool cap_logged = false; } sea_l_[3];
    double sea_y_ = 0.0;
    // B14: the game's additive glitter wash (TBP 0x1A40) over its sea: ONE texture on a 12 x 8 lattice (about 4.8 x 2.4 km) anchored to the game camera's yaw (it turns with the camera, about 1.5 km ahead), vertex colour constant per field.
    // We keep its UV map (eye-relative metres) and extend it with the texture clamped to its edge texels, so that the wash goes on to the horizon from the lattice's edge (SKYO_VR_FARSEA_WASH=0: not extended).
    bool wash_on_ = false, wash_log_ = false;
    struct WashFit { bool ok = false; Mesh::SeaLayer m; std::uint64_t field = 0; } wash_;
    std::uint32_t wash_frames_ = 0, wash_miss_ = 0;
    bool wash_ext_ok_ = false;                   // B16: the full lattice's UV extent and UV scales, as last seen
    double wash_ext_[4] = {}, wash_ext_l_[2] = {};
    bool wash_replaced_ = false;                 // B16 (per eye pass): our full wash is drawn this pass, so the game's own wash prims (Mesh::wash_game) are not
    std::uint32_t wash_late_n_ = 0, wash_late_first_ = 0;
    PushConstants wash_late_pc_{};
    bool sea_tex_logged_ = false, sea_cap_logged_ = false;
    std::uint64_t sea_last_logged_ = 0, sea_last_field_ = ~0ull;
    std::uint32_t sea_fit_n_ = 0, sea_rej_ = 0;
#include "vr_ufo.inc"   // B63: the own UFO
#include "vr_briefing.inc"   // B193: the 3D mission briefing (VR only)
#include "vr_sea.inc"   // the new sea (SKYO_VR_SEA=1, docs\NEW_SEA.md)
#include "vr_nightnear.inc"  // B260: near houses and windmills change their walls by the clock (SKYO_VR_NIGHT_NEAR)
#include "vr_nightwin.inc"  // B246: the glow round the lit windows (SKYO_VR_NIGHT_WINDOWS)
#include "vr_contact.inc"  // B230: contact darkening round the placed objects (SKYO_VR_CONTACT)
#include "vr_shadow.inc"   // sun shadows of the land (SKYO_VR_SUN_SHADOWS=1, docs\SHADOWS.md Gate B)
#include "vr_cave.inc"   // B273: the sky and fog colour of a cave hold (SKYO_VR_CAVE_SKY)
#include "vr_forest.inc"   // B232: tree crowns on the forest ground (SKYO_VR_FOREST, docs\FOREST.md)
#include "vr_ground.inc"   // B240: the ground up close
#include "vr_clutter.inc"   // B243: bushes, stones, grass tufts
#include "vr_river.inc"     // B243: the rivers
    void create_sea() {
        sea_on_ = farsea_requested() && far_ready_;
        if (!sea_on_) { std::fprintf(stderr, "[skyo-far] FARSEA off (SKYO_VR_FARSEA=0 or no far land)\n"); return; }
        sea_tex_on_ = farsea_tex() && farsea_fix();
        wash_on_ = sea_tex_on_ && farsea_wash();
        void *p = nullptr;
        make_buffer(static_cast<VkDeviceSize>(6 + 3 * 6 * kSeaCells) * sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, sea_vb_, sea_mem_, &p);
        sea_v_ = static_cast<Vertex *>(p);
        std::fprintf(stderr, "[skyo-far] FARSEA ON (SKYO_VR_FARSEA=0 off): host sea plane at y = 0 (+%.1f m below, SKYO_VR_FARSEA_DROP), 800 km square around the eye | B13 FARSEA_FIX %s (hex TBP 0x3480 test; flat colour = mean of the game's sea texture x its vertex colour, SKYO_VR_FARSEA_FIX=0 = old) | FARSEA_TEX %s (the game's two sea layers outside its +-%.0f m patch, SKYO_VR_FARSEA_TEX=0 = flat colour only; SKYO_VR_FARSEA_HALF = patch half-width) | SKYO_VR_FARSEA_RGB=r,g,b overrides the flat colour\n",
                     env_num("SKYO_VR_FARSEA_DROP", 1.0), farsea_fix() ? "on" : "OFF", sea_tex_on_ ? "on" : "OFF", env_num("SKYO_VR_FARSEA_HALF", 2400.0));
        std::fprintf(stderr, "[skyo-far] FARSEA_WASH %s (B14: the game's additive glitter wash, TBP 0x1A40, continued from the edge of its own lattice to the horizon with the texture clamped to its edge texels; SKYO_VR_FARSEA_WASH=0 = B13 state; SKYO_VR_SEA_WASH=0 hides the game's own wash as well)\n", wash_on_ ? "ON" : "OFF");
    }
    // follows the game's two sea layers: the fit of this mesh when the sea is in view, else the last one run forward with the measured scroll rate
    void sea_track(const Mesh &ms) {
        if (!sea_tex_on_ || ms.field == sea_last_field_) return;
        sea_last_field_ = ms.field;
        bool any = false;
        for (int L = 0; L < 3; ++L) {
            const Mesh::SeaLayer &m = ms.sea[L];
            if (!m.fit) continue;
            if (L == 2) {   // the sun-glitter wash (TBP 0x1A40, additive): one texture on a lattice that follows the game camera's yaw (B14)
                Mesh::SeaLayer mw = m;   // B16: a copy (a partly drawn lattice gets the full lattice's UV extent)
                const double l1 = std::sqrt(m.g[0] * m.g[0] + m.g[1] * m.g[1]), l2 = std::sqrt(m.g[2] * m.g[2] + m.g[3] * m.g[3]);
                const bool scale_ok = wash_on_ && l1 > 1.0 / 20000.0 && l1 < 1.0 / 500.0 && l2 > 1.0 / 20000.0 && l2 < 1.0 / 500.0 && m.uv_rms < 0.004 && std::fabs(m.g[0] * m.g[3] - m.g[1] * m.g[2]) > 1e-12;
                bool sane = scale_ok && m.urng[1] - m.urng[0] > 0.5 && m.vrng[1] - m.vrng[0] > 0.5;
                if (wash_full() && scale_ok) {   // B16: the lattice is the same 12 x 8 grid every field (UV 0..0.9845 x 0..0.992); the game draws only part of it when it looks elsewhere or at the level start: the UV MAP of such a field is as good, the extent is the full lattice's
                    if (m.urng[1] - m.urng[0] > 0.9 && m.vrng[1] - m.vrng[0] > 0.9) { wash_ext_ok_ = true, wash_ext_[0] = m.urng[0], wash_ext_[1] = m.urng[1], wash_ext_[2] = m.vrng[0], wash_ext_[3] = m.vrng[1], wash_ext_l_[0] = l1, wash_ext_l_[1] = l2; sane = true; }
                    else if (wash_ext_ok_ && std::fabs(l1 / wash_ext_l_[0] - 1.0) < 0.05 && std::fabs(l2 / wash_ext_l_[1] - 1.0) < 0.05 && m.inl >= 9) {
                        mw.urng[0] = wash_ext_[0], mw.urng[1] = wash_ext_[1], mw.vrng[0] = wash_ext_[2], mw.vrng[1] = wash_ext_[3];
                        sane = true;
                        static int npart = 0;
                        if (++npart <= 3) std::fprintf(stderr, "[skyo-far] FARSEA WASH partial lattice (field %llu: %u vertices, drawn extent u %.3f..%.3f v %.3f..%.3f) takes the full lattice's extent u %.4f..%.4f v %.4f..%.4f (SKYO_VR_WASH_FULL=0 = rejected as before)\n", static_cast<unsigned long long>(ms.field), m.nv, m.urng[0], m.urng[1], m.vrng[0], m.vrng[1], wash_ext_[0], wash_ext_[1], wash_ext_[2], wash_ext_[3]);
                    }
                }
                if (wash_on_ && !sane) { static int nrej = 0; if (++nrej <= 6) std::fprintf(stderr, "[skyo-far] FARSEA WASH fit REJECTED (field %llu): repeat %.0f x %.0f m, UV rms %.4f over %u of %u vertices, extent u %.3f..%.3f v %.3f..%.3f\n", static_cast<unsigned long long>(ms.field), l1 > 0 ? 1.0 / l1 : 0.0, l2 > 0 ? 1.0 / l2 : 0.0, m.uv_rms, m.inl, m.nv, m.urng[0], m.urng[1], m.vrng[0], m.vrng[1]); }
                if (sane) {
                    wash_.ok = true, wash_.m = mw, wash_.field = ms.field;
                    {   // debug: SKYO_VR_WASH_LOG=<every n fields>: the lattice rectangle in eye-relative world metres
                        static const std::uint64_t ev = static_cast<std::uint64_t>(env_num("SKYO_VR_WASH_LOG", 0.0));
                        if (ev && ms.field % ev == 0) {
                            const double det = m.g[0] * m.g[3] - m.g[1] * m.g[2];
                            double cx[4], cz[4];
                            const double U[4] = {m.urng[0], m.urng[1], m.urng[1], m.urng[0]}, V[4] = {m.vrng[0], m.vrng[0], m.vrng[1], m.vrng[1]};
                            for (int c = 0; c < 4; ++c) cx[c] = (m.g[3] * (U[c] - m.u0) - m.g[1] * (V[c] - m.v0)) / det, cz[c] = (-m.g[2] * (U[c] - m.u0) + m.g[0] * (V[c] - m.v0)) / det;
                            std::fprintf(stderr, "[skyo-far] WASH_LOG field %llu: corners (rx,rz m) (%.0f,%.0f) (%.0f,%.0f) (%.0f,%.0f) (%.0f,%.0f) | eye world %.0f %.0f %.0f | view rows (%.3f %.3f %.3f) (%.3f %.3f %.3f) (%.3f %.3f %.3f) | verts %u inl %u vc %08x | u %.4f..%.4f v %.4f..%.4f\n", static_cast<unsigned long long>(ms.field), cx[0], cz[0], cx[1], cz[1], cx[2], cz[2], cx[3], cz[3], ms.far_eye[0], ms.far_eye[1], ms.far_eye[2],
                                         ms.far_m[0], ms.far_m[1], ms.far_m[2], ms.far_m[3], ms.far_m[4], ms.far_m[5], ms.far_m[6], ms.far_m[7], ms.far_m[8], m.nv, m.inl, m.vc, m.urng[0], m.urng[1], m.vrng[0], m.vrng[1]);
                        }
                    }

                    if (!wash_log_) {
                        wash_log_ = true;
                        const auto st = tex_.find(m.tex);
                        std::fprintf(stderr, "[skyo-far] FARSEA WASH captured: texture hash %016llx %s, %ux%u px, TBP 0x%x, TFX %u TCC %u blend %u (2 = additive), game wrap u/v %u/%u (1 = clamp) filter %u | UV map (eye-relative metres): u = %.7f*rx %+.7f*rz %+.4f, v = %.7f*rx %+.7f*rz %+.4f | repeat u %.0f m v %.0f m, lattice u %.4f..%.4f v %.4f..%.4f = %.0f x %.0f m, plane world y %.2f m, fit %u of %u vertices rms %.5f UV | colour model: ONE vertex colour for all vertices of the field (%08x now, alpha %u/128 changes with the camera's heading): the game's own colour is re-used\n",
                                     static_cast<unsigned long long>(m.tex), st != tex_.end() ? "resident" : "not resident yet", st != tex_.end() ? st->second.w : 0u, st != tex_.end() ? st->second.h : 0u, m.tbp, m.tfx, m.tcc, m.blend, m.wrap_u, m.wrap_v, m.filter,
                                     m.g[0], m.g[1], m.u0, m.g[2], m.g[3], m.v0, 1.0 / l1, 1.0 / l2, m.urng[0], m.urng[1], m.vrng[0], m.vrng[1], (m.urng[1] - m.urng[0]) / l1, (m.vrng[1] - m.vrng[0]) / l2, m.y, m.inl, m.nv, m.uv_rms, m.vc, m.vc >> 24);
                    }
                }
                continue;
            }
            const double l1 = std::sqrt(m.g[0] * m.g[0] + m.g[1] * m.g[1]), l2 = std::sqrt(m.g[2] * m.g[2] + m.g[3] * m.g[3]);
            const bool sane = l1 > 1.0 / 4000.0 && l1 < 1.0 / 30.0 && l2 > 1.0 / 4000.0 && l2 < 1.0 / 30.0 && m.R[0] > 0.25f && m.R[1] > 0.25f && std::fabs(ms.sea_y) < 100.0;
            if (!sane) { if (++sea_rej_ <= 8) std::fprintf(stderr, "[skyo-far] FARSEA TEX layer %d fit REJECTED (field %llu): repeat %.1f / %.1f m, phase concentration %.2f / %.2f, sea y %.2f m, %u triangles\n", L, static_cast<unsigned long long>(ms.field), l1 > 0 ? 1.0 / l1 : 0.0, l2 > 0 ? 1.0 / l2 : 0.0, m.R[0], m.R[1], ms.sea_y, m.tris); continue; }
            SeaL &s = sea_l_[L];
            if (s.ok && ms.field > s.fit_field && ms.field - s.fit_field <= 6 && m.R[0] > 0.95f && m.R[1] > 0.95f) {   // only a clean (affine) layer has a measurable scroll: the wave layer's phase wobbles;  scroll rate: the phase change per field (the phase is at world 0, so the plane's own motion is not in it)
                const double df = static_cast<double>(ms.field - s.fit_field);
                for (int k = 0; k < 2; ++k) {
                    double d = m.ph[k] - s.ph[k];
                    d -= std::floor(d + 0.5);
                    s.rate[k] = s.nrate ? s.rate[k] * 0.98 + (d / df) * 0.02 : d / df;
                }
                ++s.nrate;
            }
            for (int k = 0; k < 4; ++k) s.g[k] = m.g[k];
            for (int k = 0; k < 2; ++k) s.ph[k] = m.ph[k];
            s.vc = m.vc, s.tex = m.tex, s.tbp = m.tbp, s.blend = m.blend, s.tfx = m.tfx, s.tcc = m.tcc, s.fit_field = ms.field, s.ok = true;
            any = true;
        }
        if (any) {
            sea_y_ = ms.sea_y;
            ++sea_fit_n_;
            if (!sea_tex_logged_ || ms.field >= sea_last_logged_ + 1200) {
                sea_tex_logged_ = true, sea_last_logged_ = ms.field;
                for (int L = 0; L < 2; ++L) {
                    const Mesh::SeaLayer &m = ms.sea[L];
                    if (!m.fit) continue;
                    std::fprintf(stderr, "[skyo-far] FARSEA TEX UV map layer %d (TBP 0x%x blend %u tfx %u tcc %u, field %llu, %u triangles, vertex colour %08x): repeat u %.1f m v %.1f m | gradient ux %.5f uz %.5f vx %.5f vz %.5f /m (spread p10-p90 half-range %.3f %.3f %.3f %.3f) | phase at world 0: u %.4f v %.4f (concentration %.3f %.3f) | scroll %.5f %.5f tile/field (%d samples) | sea plane world y %.2f m\n",
                                 L, m.tbp, m.blend, m.tfx, m.tcc, static_cast<unsigned long long>(ms.field), m.tris, m.vc, 1.0 / std::sqrt(m.g[0] * m.g[0] + m.g[1] * m.g[1]), 1.0 / std::sqrt(m.g[2] * m.g[2] + m.g[3] * m.g[3]), m.g[0], m.g[1], m.g[2], m.g[3], m.gsd[0], m.gsd[1], m.gsd[2], m.gsd[3], m.ph[0], m.ph[1], m.R[0], m.R[1], sea_l_[L].rate[0], sea_l_[L].rate[1], sea_l_[L].nrate, ms.sea_y);
                }
            }
        }
    }
    void record_sea(const Mesh &ms, const Mat4 &proj, const Mat4 &view, PushConstants &pc) {
        sea_track(ms);
        float c[3] = {0, 0, 0};
        bool known = false;
        if (const char *o = env("SKYO_VR_FARSEA_RGB")) { known = std::sscanf(o, "%f,%f,%f", &c[0], &c[1], &c[2]) == 3; }
        else {
            auto it = tex_mean_.find(g_sea_hash.load());
            if (it != tex_mean_.end()) {
                const std::uint32_t vc = g_sea_vc.load();
                for (int k = 0; k < 3; ++k) c[k] = it->second[k] * static_cast<float>((vc >> (8 * k)) & 255) / 128.0f;
                known = true;
            }
        }
        if (!known) {   // the game's sea texture has not been seen (yet): a fixed blue, SKYO_VR_FARSEA_FALLBACK=r,g,b
            c[0] = 50, c[1] = 95, c[2] = 140;
            if (const char *o = env("SKYO_VR_FARSEA_FALLBACK")) std::sscanf(o, "%f,%f,%f", &c[0], &c[1], &c[2]);
            sea_fallback_ = true;
        } else sea_fallback_ = false;
        std::uint32_t rgb = 0;
        for (int k = 0; k < 3; ++k) rgb |= static_cast<std::uint32_t>(std::min(255.0f, std::max(0.0f, c[k]))) << (8 * k);
        const std::uint64_t sh = g_sea_hash.load();
        auto tit = tex_find(sh);
        const bool textured = sea_tex_on_ && sh && tit != tex_.end() && (sea_l_[0].ok || sea_l_[1].ok) && !env("SKYO_VR_FARSEA_RGB");
        if (textured && sea_l_[2].ok && !sea_l_[2].cap_logged) { sea_l_[2].cap_logged = true; const auto st = tex_.find(sea_l_[2].tex); std::fprintf(stderr, "[skyo-far] FARSEA TEX streak layer: TBP 0x%x texture hash %016llx %s (%s)\n", sea_l_[2].tbp, static_cast<unsigned long long>(sea_l_[2].tex), st != tex_.end() ? "resident" : "not resident yet", "additive over the sea plane"); }
        if (textured && !sea_cap_logged_) {
            sea_cap_logged_ = true;
            const std::uint64_t t0 = g_sea_tex0.load();
            const auto mi = tex_mean_.find(sh);
            std::fprintf(stderr, "[skyo-far] FARSEA TEX captured: game sea texture hash %016llx, %ux%u px, %u mip levels, TEX0 %016llx = TBP 0x%llx CBP 0x%llx PSM %llu (19 = PSMT8) %llux%llu, decoded through its CLUT, mean colour %.1f,%.1f,%.1f, vertex colour %06x (PS2 scale, 0x80 = 1.0)\n",
                         static_cast<unsigned long long>(sh), tit->second.w, tit->second.h, tit->second.levels, static_cast<unsigned long long>(t0), static_cast<unsigned long long>(t0 & 0x3FFF), static_cast<unsigned long long>((t0 >> 37) & 0x3FFF),
                         static_cast<unsigned long long>((t0 >> 20) & 0x3F), 1ull << ((t0 >> 26) & 15), 1ull << ((t0 >> 30) & 15), mi != tex_mean_.end() ? mi->second[0] : 0.f, mi != tex_mean_.end() ? mi->second[1] : 0.f, mi != tex_mean_.end() ? mi->second[2] : 0.f, g_sea_vc.load());
        }
        if (!sea_logged_) {
            std::fprintf(stderr, "[skyo-far] FARSEA colour %u,%u,%u%s (sea texture hash %016llx)\n", rgb & 255, (rgb >> 8) & 255, (rgb >> 16) & 255, sea_fallback_ ? " = FALLBACK (game sea texture not seen yet)" : "", static_cast<unsigned long long>(sh));
            sea_logged_ = true;
        }
        static int last_state = -1;
        if (static_cast<int>(textured) != last_state) { last_state = textured; std::fprintf(stderr, "[skyo-far] FARSEA now drawn %s (field %llu)\n", textured ? "flat colour + the game's two sea layers outside its patch" : "as one flat colour", static_cast<unsigned long long>(ms.field)); }
        const float R = 400000.0f;
        const float drop = static_cast<float>(env_num("SKYO_VR_FARSEA_DROP", 1.0));
        const float ybase = static_cast<float>(textured ? sea_y_ : 0.0) + drop;   // the flat colour: 1 m under the game's sea plane (measured world y when textured)
        {
            const float q[6][2] = {{-R, -R}, {R, -R}, {R, R}, {-R, -R}, {R, R}, {-R, R}};
            for (int i = 0; i < 6; ++i) sea_v_[i] = Vertex{q[i][0], ybase, q[i][1], 0.0f, 0.0f, rgb | 0x80000000u, 1.0f};
        }
        std::uint32_t nl[3] = {0, 0, 0};
        if (textured) {
            static const float G[kSeaG] = {-400000.f, -100000.f, -30000.f, -10000.f, -4000.f, -2400.f, -1500.f, -800.f, -300.f, -100.f, 0.f, 100.f, 300.f, 800.f, 1500.f, 2400.f, 4000.f, 10000.f, 30000.f, 100000.f, 400000.f};
            const float half = static_cast<float>(env_num("SKYO_VR_FARSEA_HALF", 2400.0)) - 3.0f;   // the game's patch is a square of +-2400 m around the eye; ours starts 3 m inside it (no gap)
            // grid lines: the table above with the +-2400 lines moved to +-half
            float gx[kSeaG];
            for (int i = 0; i < kSeaG; ++i) gx[i] = G[i] == -2400.f ? -half : G[i] == 2400.f ? half : G[i];
            for (int L = 0; L < 2; ++L) {
                const SeaL &s = sea_l_[L];
                if (!s.ok || tex_find(s.tex) == tex_.end()) continue;
                const double fld = static_cast<double>(ms.field > s.fit_field ? ms.field - s.fit_field : 0);
                double cu = s.g[0] * ms.far_eye[0] + s.g[1] * ms.far_eye[2] + s.ph[0] + s.rate[0] * fld;   // u at the eye
                double cv = s.g[2] * ms.far_eye[0] + s.g[3] * ms.far_eye[2] + s.ph[1] + s.rate[1] * fld;
                cu -= std::floor(cu), cv -= std::floor(cv);
                const float yl = static_cast<float>(sea_y_);
                const std::uint32_t vcol = s.vc;   // the game's own vertex colour and alpha (alpha blend: Cs*As + Cd*(1-As))
                std::uint32_t n = 6 + L * 6 * kSeaCells;
                const std::uint32_t first = n;
                auto vtx = [&](int i, int j) { const float x = gx[i], z = gx[j]; return Vertex{x, yl, z, static_cast<float>(s.g[0] * x + s.g[1] * z + cu), static_cast<float>(s.g[2] * x + s.g[3] * z + cv), vcol, 1.0f}; };
                for (int j = 0; j + 1 < kSeaG; ++j)
                    for (int i = 0; i + 1 < kSeaG; ++i) {
                        if (gx[i] >= -half - 0.01f && gx[i + 1] <= half + 0.01f && gx[j] >= -half - 0.01f && gx[j + 1] <= half + 0.01f) continue;   // inside the game's patch
                        const Vertex a = vtx(i, j), b = vtx(i + 1, j), cc = vtx(i + 1, j + 1), d = vtx(i, j + 1);
                        sea_v_[n++] = a, sea_v_[n++] = b, sea_v_[n++] = cc, sea_v_[n++] = a, sea_v_[n++] = cc, sea_v_[n++] = d;
                    }
                nl[L] = n - first;
                (void)first;
            }
        }
        // B14: the glitter wash's extension: the cells around the game's lattice (the lattice itself is the game's), UV = the game's map with the vertices' UV clamped to the lattice's edge (so every cell outside has the edge texels)
        std::uint32_t nwash = 0;
        const std::uint32_t wash_first = 6 + 2 * 6 * kSeaCells;
        const bool wash_fresh = textured && wash_on_ && wash_.ok && ms.field >= wash_.field && ms.field - wash_.field <= 3 && tex_find(wash_.m.tex) != tex_.end();
        const bool wash_all = wash_fresh && wash_full();   // B16: our copy covers the game's own lattice rectangle too (the game's prims are held back: Mesh::wash_game) and is drawn after the world
        wash_replaced_ = wash_all;
        wash_late_n_ = 0;
        if (textured && wash_on_ && !wash_fresh) ++wash_miss_;
        if (wash_fresh) {
            const Mesh::SeaLayer &w = wash_.m;
            const double det = w.g[0] * w.g[3] - w.g[1] * w.g[2];
            const double Ul = w.urng[0], Uh = w.urng[1], Vl = w.vrng[0], Vh = w.vrng[1];
            // The extension's UVs are clamped to the lattice's edge. A repeat sampler at a UV of exactly 0 (or 1) blends the texture's last row with its first (dark with the sun band): the clamped strip would
            // then be about half as bright as the band just inside the edge (a step where the game's wash used to end). So the extension's clamp is moved half a texel inside such an edge (SKYO_VR_WASH_INSET=0: off).
            double Ule = Ul, Uhe = Uh, Vle = Vl, Vhe = Vh;
            if (env_num("SKYO_VR_WASH_INSET", 1.0) != 0.0) {
                const auto tw = tex_find(w.tex);
                const double hu = 0.5 / std::max(1.0, tw != tex_.end() ? double(tw->second.w) : 128.0), hv = 0.5 / std::max(1.0, tw != tex_.end() ? double(tw->second.h) : 128.0);
                auto fr = [](double x) { return x - std::floor(x); };
                if (fr(Ul) < hu * 0.5) Ule = Ul + hu;
                if (fr(Uh) > 1.0 - hu * 0.5 && fr(Uh) != 0.0) Uhe = Uh - hu;
                if (fr(Vl) < hv * 0.5) Vle = Vl + hv;
                if (fr(Vh) > 1.0 - hv * 0.5 && fr(Vh) != 0.0) Vhe = Vh - hv;
            }
            static const double off[12] = {-120.0, -30.0, -8.0, -2.0, -0.5, 0.0, 0.0, 0.5, 2.0, 8.0, 30.0, 120.0};   // lines: low side Ul + off[0..5], high side Uh + off[6..11]
            double LU[12], LV[12];
            for (int i = 0; i < 12; ++i) LU[i] = (i < 6 ? Ul : Uh) + off[i], LV[i] = (i < 6 ? Vl : Vh) + off[i];
            const float yl = static_cast<float>(w.y);
            const std::uint32_t wash_rgba = sun_wash_rgba(w.vc);
            static const bool wash_dbg = env_num("SKYO_VR_WASH_DEBUG", 0.0) != 0.0, wash_dbg3 = env_num("SKYO_VR_WASH_DEBUG", 0.0) == 3.0;   // debug 3: the cells coloured by their clamped UV (R = u, G = v), no texture   // debug: the extension drawn green only (the game's lattice keeps its colour)
            auto vtx = [&](int i, int j, bool inside) {   // inside: a vertex of the lattice rectangle itself: its true UV
                const double U = LU[i], V = LV[j];
                const double rx = (w.g[3] * (U - w.u0) - w.g[1] * (V - w.v0)) / det, rz = (-w.g[2] * (U - w.u0) + w.g[0] * (V - w.v0)) / det;
                return Vertex{static_cast<float>(rx), yl, static_cast<float>(rz), static_cast<float>(inside ? U : std::min(Uhe, std::max(Ule, U))), static_cast<float>(inside ? V : std::min(Vhe, std::max(Vle, V))), wash_dbg3 ? (0x80000000u | std::uint32_t(std::min(Uh, std::max(Ul, U)) * 255.0) | std::uint32_t(std::min(Vh, std::max(Vl, V)) * 255.0) << 8) : wash_dbg ? (w.vc & 0xFF00FF00u) | 0x00000000u : wash_rgba, 1.0f};
            };
            std::uint32_t n = wash_first;
            for (int j = 0; j < 11; ++j)
                for (int i = 0; i < 11; ++i) {
                    if (i == 5 && j == 5 && !wash_all) continue;   // the game's own lattice (B16 WASH_FULL: drawn by us as well)
                    { static const int only = static_cast<int>(env_num("SKYO_VR_WASH_ONLY", 0.0)); if ((only == 1 && !(i == 5 && j == 5)) || (only == 2 && i == 5 && j == 5)) continue; }   // debug: 1 = only the lattice rectangle, 2 = only the extension
                    const bool rect = i == 5 && j == 5;
                    Vertex a = vtx(i, j, rect), b = vtx(i + 1, j, rect), cc = vtx(i + 1, j + 1, rect), d = vtx(i, j + 1, rect);
                    if (wash_dbg && i == 5 && j == 5) a.rgba = b.rgba = cc.rgba = d.rgba = (w.vc & 0xFF0000FFu);   // debug: the game's lattice rectangle red
                    sea_v_[n++] = a, sea_v_[n++] = b, sea_v_[n++] = cc, sea_v_[n++] = a, sea_v_[n++] = cc, sea_v_[n++] = d;
                }
            nwash = n - wash_first;
            static bool once = false;
            if (!once) { once = true; std::fprintf(stderr, "[skyo-far] FARSEA WASH drawn (first, field %llu): %u triangles around the game's lattice, additive, depth test / no depth write, at world y %.2f m (sea plane %.2f m), vertex colour %08x, tex %016llx\n", static_cast<unsigned long long>(ms.field), nwash / 3, w.y, sea_y_, w.vc, static_cast<unsigned long long>(w.tex)); }
        }
        // local frame = world axes at (eye x, 0, eye z)
        const float sc = ms.far_scale;
        Mat4 M = identity();
        for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
        const double t[3] = {0.0, -ms.far_eye[1], 0.0};
        for (int k = 0; k < 3; ++k) {
            double a = 0;
            for (int j = 0; j < 3; ++j) a += t[j] * ms.far_m[j * 3 + k];
            M.m[12 + k] = static_cast<float>((k == 0 ? 1.0 : -1.0) * sc * a);
        }
        const Mat4 vp = mul(proj, mul(view, M));
        std::memcpy(pc.vp, vp.m, sizeof pc.vp);
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &sea_vb_, &zero);
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 6, 1, 0, 0);   // the flat colour (opaque, depth write)
        if (textured) {
            for (int L = 0; L < 3; ++L) {
                if (!nl[L]) continue;
                const SeaL &sl = sea_l_[L];
                vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for((sl.blend ? sl.blend : 1u) | 8u | 32u));   // the game's blend (alpha 1 / additive 2), depth test, no depth write
                const auto lt = tex_find(sl.tex);
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &lt->second.set, 0, nullptr);
                pc.p[0] = 1u | sl.tfx << 1 | sl.tcc << 3;   // TME, the game's TFX / TCC, no fog, no alpha test
                vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                vkCmdDraw(cmd_, nl[L], 1, 6 + L * 6 * kSeaCells, 0);
            }
            if (nwash && wash_all) { wash_late_n_ = nwash, wash_late_first_ = wash_first, wash_late_pc_ = pc; }   // B16: drawn after the world (record_wash_late)
            else if (nwash) {   // B14: after our two sea layers: the game's blend (additive), depth test, no depth write, the game's sampler wrap flags
                const Mesh::SeaLayer &w = wash_.m;
                vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for((w.blend ? w.blend : 2u) | 8u | 32u));
                const auto lt = tex_find(w.tex);
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &lt->second.set, 0, nullptr);
                const std::uint32_t si = std::uint32_t(w.filter) * 4 + std::uint32_t(w.wrap_u) * 2 + w.wrap_v;
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[si], 0, nullptr);
                pc.p[0] = 1u | w.tfx << 1 | w.tcc << 3;
                vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                vkCmdDraw(cmd_, nwash, 1, wash_first, 0);
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[4], 0, nullptr);
            }
            pc.p[0] = 0u;
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(8u | 16u | 32u));
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr);
        }
    }

    // B16: the full glitter wash after the world: the same cells as B14 plus the game's own lattice rectangle, depth tested against the world and the far land, additive, no depth write
    void record_wash_late() {
        if (!wash_late_n_ || !wash_.ok) return;
        const Mesh::SeaLayer &w = wash_.m;
        const auto lt = tex_find(w.tex);
        if (lt == tex_.end()) return;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &sea_vb_, &zero);
        PushConstants pc = wash_late_pc_;
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for((w.blend ? w.blend : 2u) | 8u | 32u));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &lt->second.set, 0, nullptr);
        const std::uint32_t si = std::uint32_t(w.filter) * 4 + std::uint32_t(w.wrap_u) * 2 + w.wrap_v;   // the game's own wrap flags (repeat)
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[si], 0, nullptr);
        pc.p[0] = 1u | w.tfx << 1 | w.tcc << 3 | 1u << 20;   // bit 20: the GS's 8-bit alpha (a < 1 is nothing)
        if (env_num("SKYO_VR_WASH_DEBUG", 0.0) >= 2.0) { pc.p[0] = 0u; vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr); }   // debug 2: no texture (solid cells)
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, wash_late_n_, 1, wash_late_first_, 0);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[4], 0, nullptr);
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
        static bool once = false;
        if (!once) { once = true; std::fprintf(stderr, "[skyo-far] WASH_FULL drawn (first): %u triangles = the whole glitter-wash plane (the game's lattice rectangle + the clamped extension) after the world; the game's own wash prims held back (%zu draws this field); SKYO_VR_WASH_FULL=0 = B14\n", wash_late_n_ / 3, mesh_ ? mesh_->wash_game.size() : size_t(0)); }
    }

    // 350 km at least: the world is 160 x 280 km (farland); else the old rule (docs\FAR_BUILD.md)
    float host_far_plane() const {
        const float sc = std::max(1.0f, world_scale());
        float f = std::max(10000.0f, 2.0f * skyo_far_m()) * sc;
        if (far_ready_) f = std::max(f, 350000.0f * sc);
        return f;
    }

    // lights of this field -> the uniform buffer (docs\FAR_TEX.md). far_light: rows q0..q2 of the light matrix, C0..C2, ambient (float4 each), from the game's RAM at the camera's vblank.
    // SKYO_VR_FARLAND_LIGHT=0 (or words that are all zero: not read) = the one-light fit of CHUNK_DECODE.md.
    void far_write_lights(const Mesh &ms) {
        float u[28] = {};
        bool zero = true;
        for (int i = 12; i < 28; ++i) if (ms.far_light[i] != 0.0f) zero = false;
        if (far_light_on_ && !zero) std::memcpy(u, ms.far_light, sizeof u);
        else {
            u[0] = 0.031f, u[4] = -0.899f, u[8] = -0.437f;
            u[12] = u[13] = u[14] = 0.41f;
            u[24] = u[25] = u[26] = 0.318f;
            if (far_light_on_ && zero && !far_light_zero_logged_) far_light_zero_logged_ = true, std::fprintf(stderr, "[skyo-far] LIGHT: the game's light words read as zero at this field: the one-light fit is used\n");
        }
        std::memcpy(far_ubo_ptr_, u, sizeof u);
        static const int kLogIdx[21] = {0, 4, 8, 1, 5, 9, 2, 6, 10, 12, 13, 14, 16, 17, 18, 20, 21, 22, 24, 25, 26};
        bool changed = false;   // only the printed values count (rounded as printed: 4 decimals for L, 3 for C / A)
        if (far_light_on_ && !zero && far_light_logs_ < 30)
            for (int k = 0; k < 21 && !changed; ++k) {
                const float sc2 = k < 9 ? 10000.0f : 1000.0f;
                if (std::lround(ms.far_light[kLogIdx[k]] * sc2) != std::lround(far_light_last_[kLogIdx[k]] * sc2)) changed = true;
            }
        if (changed) {
            std::memcpy(far_light_last_, ms.far_light, sizeof far_light_last_);
            ++far_light_logs_;
            const float *q = ms.far_light;
            std::fprintf(stderr, "[skyo-far] LIGHT %d (field %llu, read from RAM 0x57A640.. / 0x57A050.. / 0x57A080): L0 (%.4f %.4f %.4f) L1 (%.4f %.4f %.4f) L2 (%.4f %.4f %.4f) | C0 %.3f %.3f %.3f C1 %.3f %.3f %.3f C2 %.3f %.3f %.3f | A %.3f %.3f %.3f%s\n", far_light_logs_,
                         static_cast<unsigned long long>(ms.field), q[0], q[4], q[8], q[1], q[5], q[9], q[2], q[6], q[10], q[12], q[13], q[14], q[16], q[17], q[18], q[20], q[21], q[22], q[24], q[25], q[26],
                         far_light_logs_ == 30 ? " (further changes not logged)" : "");
        }
    }

    // game camera -> chunk: pos_mesh = scale * diag(1, -1, -1) * ((local + origin - eye) * M)
    // overlay = the SKYO_VR_FARLAND_RING=1 test pass (after the game's world list): only the chunks the game draws, depth-tested against the game's own with a small bias towards the eye, so that a picture of ours can be compared with the game's
    void record_farland(const Mat4 &proj, const Mat4 &view, bool overlay = false) {
        if (!far_ready_ || !mesh_ || !mesh_->far_valid || (mesh_->hud && !mesh_->flight)) return;
        if (overlay && !far_ring_) return;
        const auto t0 = Clock::now();
        const Mesh &ms = *mesh_;
        const float sc = ms.far_scale;
        far_write_lights(ms);
        bool game_draws[40 * 70] = {};
        for (int i = 0; i < 9; ++i) {   // 0x1D9370: a slot is drawn when wanted >= 0 and wanted == resident (x = word & 255, z = word >> 8)
            const std::int32_t w = ms.far_wanted[i];
            if (w >= 0 && w == ms.far_resident[i]) {
                const int x = w & 255, z = (w >> 8) & 255;
                if (x < 40 && z < 70) game_draws[z * 40 + x] = true;
            }
        }
        // frustum planes of the projection (left, right, top, bottom), normalised
        float pl[4][4];
        {
            const float *P = proj.m;
            auto row = [&](int r, float *o) { o[0] = P[r], o[1] = P[4 + r], o[2] = P[8 + r], o[3] = P[12 + r]; };
            float r0[4], r1[4], r3[4];
            row(0, r0), row(1, r1), row(3, r3);
            for (int k = 0; k < 4; ++k) pl[0][k] = r3[k] + r0[k], pl[1][k] = r3[k] - r0[k], pl[2][k] = r3[k] - r1[k], pl[3][k] = r3[k] + r1[k];
            for (auto &p : pl) { const float l = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]); for (float &v : p) v /= l; }
        }
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &far_vb_, &zero);
        vkCmdBindIndexBuffer(cmd_, far_ib_, 0, VK_INDEX_TYPE_UINT32);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(8 | 16 | 32));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[4], 0, nullptr);
        PushConstants pc{};
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[1] = 1.0f;
        if (sea2_on_ && ms.sea2_dropped_on && !overlay) { record_sea2(ms, proj, view); vkCmdBindVertexBuffers(cmd_, 0, 1, &far_vb_, &zero); }   // docs\NEW_SEA.md: the new sea replaces the far sea and the wash layers (only for a mesh that was built without the game's sea prims: the live sea switch, docs\NEXT_BUILD.md)
        else if (sea_on_ && !overlay) { record_sea(ms, proj, view, pc); vkCmdBindVertexBuffers(cmd_, 0, 1, &far_vb_, &zero); }   // record_sea binds sea_vb_: put the far vertex buffer back (FAR_INVISIBLE.md)
        // the far land's own pipeline layout (sets 0 / 1 as the world's, set 2 = the lights)
        const bool shf = sh_use_ && !overlay;   // SKYO_VR_SUN_SHADOWS: the far land (and the far objects) with the shadow shaders and layout
        const bool sh_lv = sh_ready_ && sh_live_ && sh_C_valid_ && land_use_own_ && !overlay;   // the land levels from the maps' centre (the maps are drawn with the same levels)
        const VkPipelineLayout fl = shf ? far_sh_layout_ : far_layout_;
        const std::uint32_t pk_alpha = 1u | 8u | 16u | 32u | (1u << 12) | (shf ? 1u << 14 : 0u), pk_opaque = 8u | 16u | 32u | (1u << 12) | (shf ? 1u << 14 : 0u);
        const std::uint32_t dmask = ~0u;
        std::uint32_t cur_pipe = 0;
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        std::uint32_t cur_smp = ~0u;
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 2, 1, &far_ubo_set_, 0, nullptr);
        if (shf) vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 3, 1, &sh_set_, 0, nullptr);
        struct FarPC { float vp[16]; float q[4]; float tint[4]; float org[4]; float fog[4]; } fpc{};   // org: the chunk origin relative to the eye (the shadow variant's, B75: the plain one's too); fog: B75, the PC OPTIONS fog / draw limit
        const std::uint32_t fpc_size = 128u;
        own_view(ms, fpc.fog);
        const float olim = fpc.fog[2];
        fpc.q[0] = srgb_ ? 1.0f : 0.0f;
        std::uint32_t nring_own = 0;
        std::uint32_t nch = 0, ntri = 0, nring = 0, ncull = 0, lodn[3] = {}, ndraw = 0, gtex = 0, gtint = 0, gmap = 0, gflat = 0, miss_tex = 0, miss_alb = 0;
        for (std::size_t ci = 0; ci < far_chunks_.size(); ++ci) {
            const FarChunk &c = far_chunks_[ci];
            if (far_tunnel_hidden(ms, c.x, c.z)) continue;   // B283
            const bool in_ring = game_draws[c.z * 40 + c.x];
            const bool ring_own = in_ring && land_use_own_ && !overlay;   // SKYO_VR_LAND_OWN: our L0 is the land of the game's ring chunks this frame
            if (in_ring && !far_ring_ && !ring_own) { ++nring; continue; }
            if (overlay && !in_ring) continue;
            if (far_ring_ && !overlay && in_ring && !ring_own) continue;   // RING test: the ring chunks are only drawn by the overlay pass
            const double tx = c.x * 4000.0 - ms.far_eye[0], ty = -ms.far_eye[1], tz = c.z * 4000.0 - ms.far_eye[2];
            const double cy = 0.5 * (c.ymin + c.ymax);
            const double cx2 = tx + 2000.0, cz2 = tz + 2000.0, cy2 = ty + cy;
            const double dist = std::sqrt(cx2 * cx2 + cy2 * cy2 + cz2 * cz2);
            if (olim > 0.0f && dist - 3600.0 > static_cast<double>(olim)) continue;   // B75: the chunk lies wholly beyond the draw limit (half diagonal 2830 m + height)
            const double dlv = sh_lv ? sh_dist_c(c) : dist;
            const int lv = ring_own ? 0 : in_ring ? far_ring_lod_ : dlv < far_l0_ ? 0 : dlv < far_l1_ ? 1 : 2;
            const FarLod &Lo = c.lod[lv];
            if (!Lo.nidx) continue;
            // mesh-from-chunk
            Mat4 M = identity();
            for (int j = 0; j < 3; ++j) {
                M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
            }
            const double t[3] = {tx, ty, tz};
            for (int k = 0; k < 3; ++k) {
                double a = 0;
                for (int j = 0; j < 3; ++j) a += t[j] * ms.far_m[j * 3 + k];
                M.m[12 + k] = static_cast<float>((k == 0 ? 1.0 : -1.0) * sc * a);
            }
            // cull: chunk centre in eye space vs the 4 side planes
            {
                const double lc[3] = {2000.0, cy, 2000.0};
                float mc[3];
                for (int k = 0; k < 3; ++k) mc[k] = M.m[12 + k] + M.m[0 + k] * static_cast<float>(lc[0]) + M.m[4 + k] * static_cast<float>(lc[1]) + M.m[8 + k] * static_cast<float>(lc[2]);
                float ec[3];
                for (int k = 0; k < 3; ++k) ec[k] = view.m[12 + k] + view.m[0 + k] * mc[0] + view.m[4 + k] * mc[1] + view.m[8 + k] * mc[2];
                const float rad = sc * (2900.0f + 0.5f * (c.ymax - c.ymin));
                bool out = false;
                for (const auto &p : pl) if (p[0] * ec[0] + p[1] * ec[1] + p[2] * ec[2] + p[3] < -rad) { out = true; break; }
                if (out) { ++ncull; continue; }
            }
            const Mat4 vp = mul(proj, mul(view, M));
            std::memcpy(fpc.vp, vp.m, sizeof fpc.vp);
            fpc.q[1] = 0.0f, fpc.q[3] = overlay ? far_ring_lift_ : 0.0f;
            fpc.org[0] = static_cast<float>(tx), fpc.org[1] = static_cast<float>(ty), fpc.org[2] = static_cast<float>(tz), fpc.org[3] = 0.0f;
            auto bind = [&](std::uint32_t pk, VkDescriptorSet set, std::uint32_t smp) {
                if (pk != cur_pipe) { vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(pk)); cur_pipe = pk; }
                if (set != cur_set) { vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 0, 1, &set, 0, nullptr); cur_set = set; }
                if (smp != cur_smp) { vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 1, 1, &smp_sets_[smp], 0, nullptr); cur_smp = smp; }
            };
            if (lv == 0) {
                fpc.q[2] = 0.0f;
                std::uint32_t drawn_idx = 0;
                bool keep_side[4] = {true, true, true, true};   // SKYO_VR_LAND_OWN: the 12 m flaps on a chunk side that faces another ring chunk are not drawn (the land goes on there); outward sides keep theirs
                if (ring_own) {
                    const int nbx[4] = {c.x - 1, c.x + 1, c.x, c.x}, nbz[4] = {c.z, c.z, c.z - 1, c.z + 1};
                    for (int sd = 0; sd < 4; ++sd) keep_side[sd] = !(nbx[sd] >= 0 && nbx[sd] < 40 && nbz[sd] >= 0 && nbz[sd] < 70 && game_draws[nbz[sd] * 40 + nbx[sd]]);
                }
                for (std::uint32_t gi = 0; gi < c.ngrp; ++gi) {
                    const FarGroup &G = far_groups_[c.grp0 + gi];
                    if (ring_own && far_ver_ == 3 && G.tex == kFarNoTex && G.tint[3] == 1) { land_odd_skipped_ += G.count / 3; continue; }   // I56: texture index >= 328 (rivers, fences, falling water, lava): the game draws them from its see-through list, they stay the game's while the ring is ours
                    VkDescriptorSet set = white_.set;
                    std::uint32_t smp = 4;
                    if (far_tex_on_ && G.tex != kFarNoTex) {
                        FarTex &T = far_tex_[G.tex];
                        if (!T.gpu.set) {   // not streamed in yet: ask for it, skip the group this frame
                            if (!T.queued) T.queued = true, far_need_tex_.push_back(G.tex);
                            ++miss_tex;
                            continue;
                        }
                        set = T.gpu.set, smp = 4 + (G.wrap & 1) * 2 + ((G.wrap >> 1) & 1);
                        fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = 1.0f;
                        { float tus = 1.0f, tvs = 1.0f; if (tp_.pick(T.gpu, set, tus, tvs, false)) fpc.tint[1] = 128.0f / 255.0f; }   // texture pack: BC7 image, alpha stored x 255 / 128
                        fpc.tint[0] = fr_floor_of(G.tex);   // B232: forest ground under near tree crowns is darker (1 = no change)
                        fpc.tint[2] = gr_code_of(G.tex, G.wrap);   // B240
                        ++gtex;
                    } else {
                        for (int k = 0; k < 3; ++k) fpc.tint[k] = static_cast<float>(G.tint[k]) / 128.0f;
                        fpc.tint[3] = 0.0f;
                        if (G.tex == kFarNoTex) ++gtint; else ++gflat;
                    }
                    const FarWaterSq *water = far_water_on_ && far_ver_ == 3 && G.tex == kFarNoTex && G.tint[3] == 1 ? far_water_sq(c.x, c.z) : nullptr;   // B191
                    if (water) far_water_tint(water->lo, fpc.tint, ms.water_light);
                    bind(pk_alpha & dmask, set, smp);
                    if (water && water->split) {   // a mixed square: the part above the split height first (org.w < 0: far.frag keeps one side; -split = above, -(100000 + split) = below)
                        float lo_tint[4];
                        std::memcpy(lo_tint, fpc.tint, sizeof lo_tint);
                        if (water->hi == kWaterNone) { for (int k = 0; k < 3; ++k) fpc.tint[k] = static_cast<float>(G.tint[k]) / 128.0f; fpc.tint[3] = 0.0f; }
                        else far_water_tint(water->hi, fpc.tint, ms.water_light);
                        fpc.org[3] = -static_cast<float>(water->split);
                        vkCmdPushConstants(cmd_, fl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, fpc_size, &fpc);
                        vkCmdDrawIndexed(cmd_, G.count, 1, Lo.first + G.first, Lo.voff, 0);   // ring_own never gets here (its odd groups are skipped above)
                        ++ndraw;
                        std::memcpy(fpc.tint, lo_tint, sizeof lo_tint);
                        fpc.org[3] = -(100000.0f + static_cast<float>(water->split));
                    }
                    vkCmdPushConstants(cmd_, fl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, fpc_size, &fpc);
                    if (water) fpc.org[3] = 0.0f;   // pushed already; the next group starts clean
                    if (!ring_own) {
                        vkCmdDrawIndexed(cmd_, G.count, 1, Lo.first + G.first, Lo.voff, 0);
                        ++ndraw, drawn_idx += G.count;
                    } else {   // the group's index list is [decoded triangles][skirts side 0][1][2][3] (version 3 file): consecutive kept parts are one draw
                        const std::uint32_t len[5] = {G.real, G.side[0], G.side[1], G.side[2], G.side[3]};
                        const bool keep[5] = {true, keep_side[0], keep_side[1], keep_side[2], keep_side[3]};
                        std::uint32_t off = 0, run0 = 0, runn = 0;
                        for (int sg = 0; sg < 5; ++sg) {
                            if (keep[sg]) { if (!runn) run0 = off; runn += len[sg]; }
                            else { land_skirt_dropped_ += len[sg] / 3; if (runn) { vkCmdDrawIndexed(cmd_, runn, 1, Lo.first + G.first + run0, Lo.voff, 0); ++ndraw, drawn_idx += runn; runn = 0; } }
                            off += len[sg];
                        }
                        if (runn) { vkCmdDrawIndexed(cmd_, runn, 1, Lo.first + G.first + run0, Lo.voff, 0); ++ndraw, drawn_idx += runn; }
                    }
                }
                ntri += drawn_idx / 3;
            } else {
                VkDescriptorSet set = white_.set;
                std::uint32_t smp = 7;
                if (far_map_on_) {
                    GpuTex &A = far_alb_[ci];
                    if (!A.set) {
                        if (!far_alb_queued_[ci]) far_alb_queued_[ci] = 1, far_need_alb_.push_back(static_cast<std::uint32_t>(ci));
                        ++miss_alb;
                        continue;
                    }
                    set = A.set;
                    fpc.q[2] = 1.5f, fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = 1.0f;
                    ++gmap;
                } else {
                    fpc.q[2] = 0.0f, fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = 0.0f;
                    ++gflat;
                }
                bind(pk_opaque & dmask, set, smp);
                vkCmdPushConstants(cmd_, fl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, fpc_size, &fpc);
                vkCmdDrawIndexed(cmd_, Lo.nidx, 1, Lo.first, Lo.voff, 0);
                ++ndraw, ntri += Lo.nidx / 3;
            }
            ++nch, ++lodn[lv];
            nring_own += ring_own ? 1u : 0u;
        }
        land_ring_drawn_ = nring_own;
        static const double skirt_min_alt = env_num("SKYO_FAR_SKIRT_ALT", 1500.0);   // B80: below this eye height (m above the sea) the faces are not drawn: from low the cut looks like a natural cliff through the missing face (B80 pictures a1, b0); 0 = always
        static const double skirt_band = env_num("SKYO_FAR_SKIRT_BAND", 500.0);   // B81: the faces fade in over this many metres of eye height above SKYO_FAR_SKIRT_ALT (a hard gate popped a whole slab into view, B81 pictures); 0 = the B80 hard gate
        const double skirt_eye_h = -ms.far_eye[1];
        const float skirt_fade = skirt_band > 0.0 ? static_cast<float>(std::min(1.0, std::max(0.0, (skirt_eye_h - skirt_min_alt) / skirt_band))) : (skirt_eye_h >= skirt_min_alt ? 1.0f : 0.0f);
        if (far_x_ready_ && !overlay && skyo::opt::smart_skirts_on() && skirt_fade > 0.0f) {   // B80: the sea-level skirts (same LOD, culling, textures and passes as the chunk's own triangles)
            const VkDeviceSize zx = 0;
            vkCmdBindVertexBuffers(cmd_, 0, 1, &far_xvb_, &zx);
            vkCmdBindIndexBuffer(cmd_, far_xib_, 0, VK_INDEX_TYPE_UINT32);
            std::uint32_t xtri = 0;
            for (std::size_t ci = 0; ci < far_chunks_.size(); ++ci) {
                const XChunk &X = far_x_[ci];
                if (!X.has) continue;
                const FarChunk &c = far_chunks_[ci];
                if (far_tunnel_hidden(ms, c.x, c.z)) continue;   // B283
                const bool in_ring = game_draws[c.z * 40 + c.x];
                const bool ring_own = in_ring && land_use_own_;
                const double tx = c.x * 4000.0 - ms.far_eye[0], ty = -ms.far_eye[1], tz = c.z * 4000.0 - ms.far_eye[2];
                const double cy = 0.5 * (c.ymin + c.ymax);
                const double cx2 = tx + 2000.0, cz2 = tz + 2000.0, cy2 = ty + cy;
                const double dist = std::sqrt(cx2 * cx2 + cy2 * cy2 + cz2 * cz2);
                if (olim > 0.0f && dist - 3600.0 > static_cast<double>(olim)) continue;
                const double dlv = sh_lv ? sh_dist_c(c) : dist;
                const int lv = ring_own ? 0 : in_ring ? far_ring_lod_ : dlv < far_l0_ ? 0 : dlv < far_l1_ ? 1 : 2;
                const XLod &XL = X.lod[lv];
                if (!XL.nidx) continue;
                Mat4 M = identity();
                for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
                const double t[3] = {tx, ty, tz};
                for (int k = 0; k < 3; ++k) { double a = 0; for (int j = 0; j < 3; ++j) a += t[j] * ms.far_m[j * 3 + k]; M.m[12 + k] = static_cast<float>((k == 0 ? 1.0 : -1.0) * sc * a); }
                {
                    const double lc[3] = {2000.0, cy, 2000.0};
                    float mc[3];
                    for (int k = 0; k < 3; ++k) mc[k] = M.m[12 + k] + M.m[0 + k] * static_cast<float>(lc[0]) + M.m[4 + k] * static_cast<float>(lc[1]) + M.m[8 + k] * static_cast<float>(lc[2]);
                    float ec[3];
                    for (int k = 0; k < 3; ++k) ec[k] = view.m[12 + k] + view.m[0 + k] * mc[0] + view.m[4 + k] * mc[1] + view.m[8 + k] * mc[2];
                    const float rad = sc * (2900.0f + 0.5f * (c.ymax - c.ymin));
                    bool out = false;
                    for (const auto &p : pl) if (p[0] * ec[0] + p[1] * ec[1] + p[2] * ec[2] + p[3] < -rad) { out = true; break; }
                    if (out) continue;
                }
                const Mat4 vp = mul(proj, mul(view, M));
                std::memcpy(fpc.vp, vp.m, sizeof fpc.vp);
                fpc.q[1] = 0.0f, fpc.q[3] = 0.0f;
                fpc.org[0] = static_cast<float>(tx), fpc.org[1] = static_cast<float>(ty), fpc.org[2] = static_cast<float>(tz), fpc.org[3] = skirt_fade < 1.0f ? skirt_fade : 0.0f;   // B81: org.w = the fade (far.frag multiplies the alpha by it; 0 = not faded)
                auto bindx = [&](std::uint32_t pk, VkDescriptorSet set, std::uint32_t smp) {
                    if (pk != cur_pipe) { vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(pk)); cur_pipe = pk; }
                    if (set != cur_set) { vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 0, 1, &set, 0, nullptr); cur_set = set; }
                    if (smp != cur_smp) { vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fl, 1, 1, &smp_sets_[smp], 0, nullptr); cur_smp = smp; }
                };
                if (lv == 0) {
                    fpc.q[2] = 0.0f;
                    for (std::uint32_t k = 0; k < X.ng; ++k) {
                        const XGroup &xg = far_xg_[X.g0 + k];
                        if (xg.grp != 0xFFFFFFFFu && xg.grp >= c.ngrp) continue;
                        const FarGroup &G = xg.grp == 0xFFFFFFFFu ? far_groups_[c.grp0] : far_groups_[c.grp0 + xg.grp];   // 0xFFFFFFFF: the plain face (colours in the vertices): drawn untextured, tint 1
                        VkDescriptorSet set = white_.set;
                        std::uint32_t smp = 4;
                        if (xg.grp == 0xFFFFFFFFu) {
                            fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = 0.0f;
                        } else if (far_tex_on_ && G.tex != kFarNoTex) {
                            FarTex &T = far_tex_[G.tex];
                            if (!T.gpu.set) { if (!T.queued) T.queued = true, far_need_tex_.push_back(G.tex); continue; }
                            set = T.gpu.set, smp = 4 + (G.wrap & 1) * 2 + ((G.wrap >> 1) & 1);
                            fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = 1.0f;
                            { float tus = 1.0f, tvs = 1.0f; if (tp_.pick(T.gpu, set, tus, tvs, false)) fpc.tint[1] = 128.0f / 255.0f; }
                            fpc.tint[2] = gr_code_of(G.tex, G.wrap);   // B240 (side pieces)
                        } else {
                            for (int q = 0; q < 3; ++q) fpc.tint[q] = static_cast<float>(G.tint[q]) / 128.0f;
                            fpc.tint[3] = 0.0f;
                        }
                        bindx(pk_alpha & dmask, set, smp);
                        vkCmdPushConstants(cmd_, fl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, fpc_size, &fpc);
                        vkCmdDrawIndexed(cmd_, xg.count, 1, XL.first + xg.first, XL.voff, 0);
                        xtri += xg.count / 3;
                    }
                } else {
                    VkDescriptorSet set = white_.set;
                    std::uint32_t smp = 7;
                    fpc.q[2] = 0.0f, fpc.tint[0] = fpc.tint[1] = fpc.tint[2] = 1.0f, fpc.tint[3] = 0.0f;   // the plain face: the vertex colours are the mean albedo, no albedo-map streaks
                    bindx((skirt_fade < 1.0f ? pk_alpha : pk_opaque) & dmask, set, smp);   // B81: while fading, the plain face is blended too
                    vkCmdPushConstants(cmd_, fl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, fpc_size, &fpc);
                    vkCmdDrawIndexed(cmd_, XL.nidx, 1, XL.first, XL.voff, 0);
                    xtri += XL.nidx / 3;
                }
            }
            far_x_tris_drawn_ += xtri;
            vkCmdBindVertexBuffers(cmd_, 0, 1, &far_vb_, &zx);
            vkCmdBindIndexBuffer(cmd_, far_ib_, 0, VK_INDEX_TYPE_UINT32);
        }
        record_farobj(proj, view, pl, game_draws, overlay, shf && sh_farobj_on_);   // SKYO_VR_FAROBJ (docs\OBJECT_POPIN.md O6): the host-drawn scenery objects, after the terrain
        if (!overlay) record_forest(ms, proj, view, pl, shf);   // B232 SKYO_VR_FOREST: the tree crowns, after the land and the objects
        if (!overlay) record_clutter(ms, proj, view, pl, shf), record_river(ms, proj, view, pl, shf);   // B243
        if (overlay) { far_stat_ring_drawn_ = nch; return; }
        far_stat_chunks_ = nch, far_stat_tris_ = ntri, far_stat_skipped_ring_ = nring, far_stat_culled_ = ncull;
        far_stat_draws_ = ndraw, far_stat_groups_tex_ = gtex, far_stat_groups_tint_ = gtint, far_stat_map_ = gmap, far_stat_flat_ = gflat, far_stat_miss_tex_ = miss_tex, far_stat_miss_alb_ = miss_alb;
        for (int l = 0; l < 3; ++l) far_stat_lod_[l] = lodn[l];
        far_ms_.add(ms_between(t0, Clock::now()));
    }
    // ------------------------------------------------------------------------------------------------ SKYO_VR_LAND_OWN (docs\SHADOWS.md Gate A)
    // Our L0 (the version 3 file: skirts split off) replaces the game's land in its 3x3 ring chunks. ONE source for the whole ring and both eyes per frame: ours only when every far texture is resident (latched), the file is version 3,
    // the game's camera words are valid, no ring chunk holds triangles we cannot texture (op 0x6f / undecodable index) and the light words were read; otherwise the game's land prims (Mesh::land_game, drawn at their place in the
    // world list). Every change of source is logged with the reason. Nothing here runs with the switch off.
    bool land_req_ = false, land_ever_own_ = false, land_file_ok_ = false, land_tex_latched_ = false, land_tag_seen_ = false, land_use_own_ = false;
    int land_force_ = -1;          // SKYO_VR_LAND_SRC=game / own: test override
    int land_src_ = -1;            // -1 = none yet, 0 = the game's, 1 = ours
    std::uint64_t land_last_field_ = ~0ull;
    std::uint32_t land_changes_ = 0, land_changes_nonmenu_ = 0, land_flight_own_ = 0, land_flight_game_ = 0, land_zero_tag_ = 0, land_tagged_fields_ = 0, land_interleaved_fields_ = 0, land_ring_drawn_ = 0, land_ring_max_ = 0;
    std::uint64_t land_skirt_dropped_ = 0, land_odd_skipped_ = 0;
    std::string land_why_last_; int land_why_n_ = 0;
    void land_init(const std::string &path, std::uint32_t n) {
        land_req_ = land_own_requested();
        if (!land_req_) return;
        const char *f = env("SKYO_VR_LAND_SRC");
        land_force_ = f ? (std::strcmp(f, "game") == 0 ? 0 : std::strcmp(f, "own") == 0 ? 1 : -1) : -1;
        land_file_ok_ = far_ver_ == 3;
        std::uint32_t nodd = 0; std::uint64_t todd = 0;
        for (const FarChunk &c : far_chunks_) if (c.odd) ++nodd, todd += c.odd / 1;
        std::fprintf(stderr, "[skyo-land] SKYO_VR_LAND_OWN ON (default 0): the game's land prims (runtime tag bit 1) are kept in their own list; our L0 is drawn in the game's ring chunks when the source rule allows | farland file %s version %d (%s) | %u of %u chunks hold %llu untextured / undecodable triangles (the ring keeps the game's land while one is in it) | source override SKYO_VR_LAND_SRC=%s\n",
                     path.c_str(), far_ver_, land_file_ok_ ? "ok" : "NOT version 3: our land is never used (build it: python tools\\farland\\build_farland.py --split-skirts --out build\\farland\\farland_ring.bin)", nodd, n, static_cast<unsigned long long>(todd), land_force_ == 0 ? "game" : land_force_ == 1 ? "own" : "-");
    }
    // test aid (SKYO_VR_LAND_BORDER_DUMP=<n>, works with the switch off): when the set of chunks the game draws itself changes (a chunk border was crossed), the next n presented flat pictures are dumped (needs SKYO_FLAT_DUMP), at most SKYO_VR_LAND_BORDER_MAX (4) times
    std::uint64_t land_ring_hash_ = 0, land_ring_field_ = ~0ull;
    int land_border_left_ = 0, land_border_events_ = 0;
    void land_ring_watch(const Mesh &ms) {
        static const int n = static_cast<int>(env_num("SKYO_VR_LAND_BORDER_DUMP", 0.0)), mx = static_cast<int>(env_num("SKYO_VR_LAND_BORDER_MAX", 4.0));
        static const bool lg = env("SKYO_VR_LAND_LOG") != nullptr;
        if ((!n && !lg) || ms.field == land_ring_field_ || !ms.far_valid) return;
        land_ring_field_ = ms.field;
        std::uint64_t h = 1469598103934665603ull;
        int k = 0; char buf[200] = ""; int off = 0;
        for (int i = 0; i < 9; ++i) {
            const std::int32_t w = ms.far_wanted[i];
            if (w >= 0 && w == ms.far_resident[i]) { h = (h ^ static_cast<std::uint32_t>(w)) * 1099511628211ull; ++k; off += std::snprintf(buf + off, sizeof buf - off, "(%d,%d)", w & 255, (w >> 8) & 255); }
        }
        if (h != land_ring_hash_) {
            if (lg) std::fprintf(stderr, "[skyo-land] field %llu: the game's ring now holds %d chunks %s (wanted centre word %d, resident %d)\n", static_cast<unsigned long long>(ms.field), k, buf, ms.far_wanted[4], ms.far_resident[4]);
            if (land_ring_hash_ && n > 0 && land_border_events_ < mx) ++land_border_events_, land_border_left_ = n;
            land_ring_hash_ = h;
        }
    }
    void land_decide(const Mesh &ms) {
        if (!land_req_) { land_use_own_ = false; return; }
        bool own = false;
        char why[200] = "";
        bool menu = false;   // a reason that comes with menus / cuts, not with flight
        const bool flight_field = ms.far_valid && !(ms.hud && !ms.flight);
        std::int32_t ring_cx[9], ring_cz[9]; int nring = 0;
        for (int i = 0; i < 9; ++i) {
            const std::int32_t w = ms.far_wanted[i];
            if (w >= 0 && w == ms.far_resident[i]) { const int x = w & 255, z = (w >> 8) & 255; if (x < 40 && z < 70) ring_cx[nring] = x, ring_cz[nring] = z, ++nring; }
        }
        if (!far_tex_on_) std::snprintf(why, sizeof why, "far land textures are off");
        else if (!far_ready_ || !land_file_ok_) std::snprintf(why, sizeof why, "%s", !far_ready_ ? "no far land" : "the farland file is not version 3");
        else if (land_force_ == 0) std::snprintf(why, sizeof why, "SKYO_VR_LAND_SRC=game");
        else if (!flight_field) std::snprintf(why, sizeof why, "no flight field (menu, hangar, cut: no game camera)"), menu = true;
        else {
            if (!land_tex_latched_ && far_tex_resident_ >= far_tex_.size()) land_tex_latched_ = true;
            bool lz = true;
            for (int i = 12; i < 28; ++i) if (ms.far_light[i] != 0.0f) lz = false;
            if (!land_tex_latched_) std::snprintf(why, sizeof why, "far textures still loading (%u of %zu resident)", far_tex_resident_, far_tex_.size());
            else if (lz) std::snprintf(why, sizeof why, "the game's light words read as zero");
            else own = true, std::snprintf(why, sizeof why, "far textures resident (the odd triangles, texture index >= 328, stay the game's)");
        }
        if (land_force_ == 1 && flight_field && land_file_ok_ && far_ready_ && land_tex_latched_) own = true;
        const int src = own ? 1 : 0;
        if (src == land_src_ && land_why_last_ != why && land_why_n_ < 60) { ++land_why_n_; land_why_last_ = why; std::fprintf(stderr, "[skyo-land] field %llu: source stays %s, reason now: %s\n", static_cast<unsigned long long>(ms.field), src ? "OURS" : "GAME'S", why); }
        if (src != land_src_) {
            const bool first = land_src_ < 0;
            std::fprintf(stderr, "[skyo-land] field %llu: land source %s -> %s: %s%s\n", static_cast<unsigned long long>(ms.field), land_src_ < 0 ? "(start)" : land_src_ ? "OURS" : "GAME'S", src ? "OURS" : "GAME'S", why, first ? "" : (menu ? " [menu / cut]" : ""));
            if (!first) { ++land_changes_; if (land_ever_own_ && !menu) ++land_changes_nonmenu_; }
            land_src_ = src; land_why_last_ = why;
            if (src) land_ever_own_ = true;
        }
        land_use_own_ = own;
        if (ms.field != land_last_field_) {
            land_last_field_ = ms.field;
            if (flight_field) {
                ++(own ? land_flight_own_ : land_flight_game_);
                if (!ms.land_game.empty()) ++land_tagged_fields_, land_tag_seen_ = true;
                else if (nring > 0 && own) { ++land_zero_tag_; if (land_zero_tag_ <= 10) std::fprintf(stderr, "[skyo-land] field %llu: NO tagged land prims while %d ring chunks are resident (source ours)\n", static_cast<unsigned long long>(ms.field), nring); }
                if (ms.st.land_interleaved) ++land_interleaved_fields_;
            }
            land_ring_max_ = std::max<std::uint32_t>(land_ring_max_, static_cast<std::uint32_t>(nring));
        }
    }
    void print_land_stats() {
        if (!land_req_) return;
        std::fprintf(stderr, "[skyo-land]   odd groups (index >= 328) left to the game's own prims: %llu triangles skipped in the ring so far\n", static_cast<unsigned long long>(land_odd_skipped_));
        std::fprintf(stderr, "[skyo-land]   so far: flight fields with our land %u / the game's %u | source changes %u (outside menus and cuts, after our land was first used: %u) | flight fields with tagged land %u, with ring chunks resident but 0 tagged land prims (ours) %u, with land interleaved in the world list %u | ring chunks drawn by us last frame %u (most resident %u) | skirt triangles left out inside the ring (all frames) %llu | source now %s\n",
                     land_flight_own_, land_flight_game_, land_changes_, land_changes_nonmenu_, land_tagged_fields_, land_zero_tag_, land_interleaved_fields_, land_ring_drawn_, land_ring_max_, static_cast<unsigned long long>(land_skirt_dropped_), land_use_own_ ? "OURS" : "the game's");
    }
    void print_far_stats() {
        if (!far_ready_) return;
        print_farobj_stats();
        print_land_stats();
        print_shadow_stats();
        std::fprintf(stderr, "[skyo-far]   far land per eye: %u chunks drawn (L0 %u, L1 %u, L2 %u), %u triangles in %u draw calls; skipped %u in the game's ring (%u ring chunks painted over the game's by the RING test), %u outside the view | record ms mean %.3f max %.3f (both eyes)\n", far_stat_chunks_, far_stat_lod_[0],
                     far_stat_lod_[1], far_stat_lod_[2], far_stat_tris_, far_stat_draws_, far_stat_skipped_ring_, far_stat_ring_drawn_, far_stat_culled_, far_ms_.mean() * 1.0, far_ms_.max());
        std::fprintf(stderr, "[skyo-far]   far land textures: TEX %s: %u groups drawn textured, %u untextured/tinted, %u flat-coloured (TEX off), %u skipped (texture not resident yet); MAP %s: %u chunks with albedo map, %u skipped (map not resident yet); LIGHT %s | resident %u of %zu textures (%.0f MB), %u of %zu albedo maps (%.0f MB), far buffers %.0f MB\n",
                     far_tex_on_ ? "ON" : "OFF", far_stat_groups_tex_, far_stat_groups_tint_, far_stat_flat_, far_stat_miss_tex_, far_map_on_ ? "ON" : "OFF", far_stat_map_, far_stat_miss_alb_, far_light_on_ ? "ON" : "OFF", far_tex_resident_, far_tex_.size(),
                     static_cast<double>(far_tex_bytes_) / 1048576.0, far_alb_resident_, far_alb_.size(), static_cast<double>(far_alb_bytes_) / 1048576.0, static_cast<double>(far_vb_bytes_ + far_ib_bytes_) / 1048576.0);
        if (far_qp_) std::fprintf(stderr, "[skyo-far]   GPU time (timestamp period %.3f ns, both eyes): far land mean %.3f ms p95 %.3f max %.3f | whole eye pass (world, far land, HUD) mean %.3f ms p95 %.3f max %.3f\n", static_cast<double>(far_ts_period_), far_gpu_ms_.mean(), far_gpu_ms_.pct(0.95), far_gpu_ms_.max(), eyes_gpu_ms_.mean(), eyes_gpu_ms_.pct(0.95), eyes_gpu_ms_.max());
        if (!lt_flash_ms_.v.empty()) std::fprintf(stderr, "[skyo-lightning] GPU single eye passes: inside a flash n %zu mean %.3f p95 %.3f max %.3f ms | outside n %zu mean %.3f p95 %.3f ms\n", lt_flash_ms_.v.size(), lt_flash_ms_.mean(), lt_flash_ms_.pct(0.95), lt_flash_ms_.max(), lt_calm_ms_.v.size(), lt_calm_ms_.mean(), lt_calm_ms_.pct(0.95));
        far_gpu_ms_.clear(), eyes_gpu_ms_.clear();
        if (sun_gpu_ms_.v.size() > 0) std::fprintf(stderr, "[skyo-sun]   GPU time of the whole eye passes in the frames with a flare (the timer spans all of record_eyes, so the sun part alone is not isolated): mean %.4f ms p95 %.4f max %.4f (%zu frames)\n", sun_gpu_ms_.mean(), sun_gpu_ms_.pct(0.95), sun_gpu_ms_.max(), sun_gpu_ms_.v.size()), sun_gpu_ms_.clear();
        far_ms_.clear();
    }

    // ------------------------------------------------------------------------------------------------ slice step 4: the placeholder cockpit (docs\COCKPIT_PLACEHOLDER.md)
    // Drawn in the anchor frame (the game camera before our steering hook): it moves with the aircraft, the head moves freely inside it. First person (camera mode 2) in flight only.
    // SKYO_VR_COCKPIT=0 (default): none of this exists (no buffer, no draw, no extra pipeline).
    struct CockCfg {
        bool on = false;
        float y = 0.0f, z = 0.0f, scale = 1.0f;   // SKYO_VR_COCKPIT_Y (+ up) / _Z (+ forward) metres: where the cockpit sits relative to the game's eye point; _SCALE: size
    };
    CockCfg cock_;
    VkBuffer cock_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory cock_mem_ = VK_NULL_HANDLE;
    void *cock_ptr_ = nullptr;
    std::vector<Draw> cock_draws_;
    std::array<Mat4, 2> cock_vp_{};
    bool cock_ready_ = false, cockpit_now_ = false, cock_force_mode2_ = false;   // cock_force_mode2_: SKYO_VR_COCKPIT_TEST_ANYMODE=1, offline test only: any camera mode counts as first person (to test the flight gate)
    int cock_last_state_ = -1;
    std::uint64_t cock_shown_ = 0, cock_frames_ = 0;
    std::uint32_t cock_tris_ = 0;

    void create_cockpit() {
        cock_.on = cockpit_enabled();
        if (!cock_.on) return;
        cock_.y = static_cast<float>(env_num("SKYO_VR_COCKPIT_Y", 0.0));
        cock_.z = static_cast<float>(env_num("SKYO_VR_COCKPIT_Z", 0.0));
        cock_.scale = static_cast<float>(env_num("SKYO_VR_COCKPIT_SCALE", 1.0));
        if (!(cock_.scale > 0.05f && cock_.scale < 20.0f)) cock_.scale = 1.0f;
        cock_force_mode2_ = env_num("SKYO_VR_COCKPIT_TEST_ANYMODE", 0.0) != 0.0;
        const std::vector<Vertex> verts = build_cockpit();
        make_buffer(sizeof(Vertex) * verts.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, cock_vb_, cock_mem_, &cock_ptr_);
        std::memcpy(cock_ptr_, verts.data(), sizeof(Vertex) * verts.size());
        Draw d;
        d.key.depth_test = 1, d.key.depth_write = 1, d.key.color_write = 1, d.key.filter = 1;   // opaque, untextured, depth-tested against the world
        d.first = 0, d.count = static_cast<std::uint32_t>(verts.size());
        cock_draws_.push_back(d);
        cock_tris_ = d.count / 3;
        cock_ready_ = true;
        pipeline_for(8 | 16 | 32);                                              // the cockpit's pipeline (= the world's opaque one)
        pipeline_for(1u << 3 | 1u << 5 | 1u << 10);                              // the HUD panel in the eyes with a depth test (so that it can sit behind the cockpit)
        std::fprintf(stderr, "[skyo-vr] cockpit: ON (SKYO_VR_COCKPIT=0 turns it off) | placeholder, %u triangles, one draw, flat-shaded | first person (camera mode 2) in flight only | anchored to the game camera before the steering hook (moves with the aircraft) | seat offset Y %+.2f m (SKYO_VR_COCKPIT_Y, + up) Z %+.2f m (SKYO_VR_COCKPIT_Z, + forward) | size x%.2f (SKYO_VR_COCKPIT_SCALE) | HUD in the eyes is depth-tested against it%s\n",
                     cock_tris_, cock_.y, cock_.z, cock_.scale, hud_.on && hud_.quad ? " (HUD target quad layer: the panel stays on top)" : "");
    }

    // shown: the placeholder is on, the newest mesh is a first-person flight field (camera mode 2 and the flight-loop gate), and the world is not hidden
    bool cockpit_show_now() const { return cock_ready_ && mesh_ && !stale_ && mesh_->mode_valid && (mesh_->mode == 2 || cock_force_mode2_) && mesh_->fl_known && mesh_->fl && !sc_hide_cockpit(); }
    // the cockpit's model matrix: `base` = the game camera's frame in the eye world (the recentre pose in the headset, identity offscreen). The eye's move along the view direction (the stick in first person) is taken out: the cockpit is fixed to the aircraft.
    Mat4 cockpit_model(const Mat4 &base) const {
        Mat4 sc = identity();
        sc.m[0] = sc.m[5] = sc.m[10] = cock_.scale;
        return mul(base, mul(translation(0.0f, cock_.y, -cock_.z + (mesh_ ? mesh_->eye_fwd_m : 0.0f)), sc));
    }
    // once per display frame, before the eye matrices: decides, logs a change, counts
    void cockpit_frame_begin() {
        if (!cock_.on) return;
        cockpit_now_ = cockpit_show_now();
        ++cock_frames_;
        if (cockpit_now_) ++cock_shown_;
        const int st = cockpit_now_ ? 1 : 0;
        if (st != cock_last_state_ && mesh_) {
            cock_last_state_ = st;
            std::fprintf(stderr, "[skyo-vr] cockpit %s at field %llu (camera mode %u%s, flight gate %s%s)\n", st ? "SHOWN" : "hidden", static_cast<unsigned long long>(mesh_->field), mesh_->mode, mesh_->mode_valid ? "" : " unknown",
                         mesh_->fl_known ? (mesh_->fl ? "flight" : "NOT flight") : "unknown", stale_ ? ", world hidden (stale)" : "");
        }
    }
    void print_cockpit_stats() {
        if (!cock_.on) return;
        std::fprintf(stderr, "[skyo-vr]   cockpit: shown in %llu of %llu display frames this second | newest mesh: field %llu camera mode %u flight %s, eye moved forward by %.3f m (taken out of the cockpit's place) | %u triangles\n", static_cast<unsigned long long>(cock_shown_),
                     static_cast<unsigned long long>(cock_frames_), mesh_ ? static_cast<unsigned long long>(mesh_->field) : 0ull, mesh_ ? mesh_->mode : 0u, mesh_ ? (mesh_->fl_known ? (mesh_->fl ? "yes" : "no") : "?") : "?", mesh_ ? static_cast<double>(mesh_->eye_fwd_m) : 0.0,
                     cock_tris_);
        cock_shown_ = cock_frames_ = 0;
    }

    // ------------------------------------------------------------------------------------------------ slice step 3: the HUD panel (docs\HUD_PANEL_BUILD.md)
    // The flight HUD (or, outside flight, the game's whole flat picture) is drawn from the tap records into a 1280 x 896 premultiplied-alpha target (gamma-space blending as the GS does,
    // coverage in alpha), then shown as an XR quad layer (SKYO_VR_HUD_TARGET=quad) or as a textured quad in each eye (=eyes). SKYO_VR_HUD=0: none of this exists.
    struct HudCfg {
        bool on = false, quad = false, seat = true, premul = true;   // B123: quad = false: the panel is drawn into each eye by default (SKYO_VR_HUD_TARGET=quad = the XR quad layer, the way back)
        float dist = 1.8f, size = 1.8f, y = 0.0f;   // metres: distance in front of the seat, width of the panel (height = width x 448 / 640), height above the head position of the recentre
    };
    HudCfg hud_;
    std::uint32_t kPanelW = 1280, kPanelH = 896;   // HUD2: x SKYO_VR_HUD_PANEL_SCALE (set in read_hud_cfg before any image is made); the picture and the tile UVs are normalised, so nothing moves or resizes in the view
    VkRenderPass panel_rp_ = VK_NULL_HANDLE, quad_rp_ = VK_NULL_HANDLE;
    VkImage panel_img_ = VK_NULL_HANDLE, panel_depth_img_ = VK_NULL_HANDLE;
    VkDeviceMemory panel_mem_ = VK_NULL_HANDLE, panel_depth_mem_ = VK_NULL_HANDLE;
    VkImageView panel_view_ = VK_NULL_HANDLE, panel_depth_view_ = VK_NULL_HANDLE;
    VkFramebuffer panel_fb_ = VK_NULL_HANDLE;
    VkDescriptorSet panel_set_ = VK_NULL_HANDLE;
    // B22 (SKYO_VR_TILE_OWNER): one picture per gauge tile, holding only the prims that belong to that tile's element (Draw::owner); the sphere layout and the dash sample these instead of the shared panel picture
    std::vector<VkImage> tile_img_;
    std::vector<VkDeviceMemory> tile_mem_;
    std::vector<VkImageView> tile_view_, tile_sview_;   // tile_view_: level 0 (the framebuffer); tile_sview_: all levels (sampled by the eyes)
    std::size_t tile_extra_ = 0;                        // B78: tile pictures at the end of the list that the flight's own tile passes do not draw (the menu / pause UI picture)
    std::uint32_t tile_mips_ = 1;                       // HUD2: mip levels of the tile pictures (> 1 at panel scale 2 / 3, SKYO_VR_HUD_PANEL_MIPS=0 = 1)
    std::vector<VkFramebuffer> tile_fb_;
    std::vector<VkDescriptorSet> tile_set_;
    bool tiles_valid_ = false;   // the tile pictures were drawn for the panel that is current now
    // B154 (SKYO_BANNER_WHOLE): the level-start banner's own picture, 2 x kPanelW wide (field x -320..960, the same texels per field px as the tiles); not a gauge (no HUD menu / ini entry), placed with the warning tile
    VkImage banner_img_ = VK_NULL_HANDLE, banner_depth_img_ = VK_NULL_HANDLE;
    VkDeviceMemory banner_mem_ = VK_NULL_HANDLE, banner_depth_mem_ = VK_NULL_HANDLE;
    VkImageView banner_view_ = VK_NULL_HANDLE, banner_sview_ = VK_NULL_HANDLE, banner_depth_view_ = VK_NULL_HANDLE;
    VkFramebuffer banner_fb_ = VK_NULL_HANDLE;
    VkDescriptorSet banner_set_ = VK_NULL_HANDLE;
    bool banner_valid_ = false;   // the banner picture was drawn for the current panel
    static constexpr float kBannerPic[4] = {-480.0f, 0.0f, 1440.0f, 672.0f};   // what it covers, in the 960 x 672 picture's px
    VkBuffer ov_vb_ = VK_NULL_HANDLE, panel_rb_ = VK_NULL_HANDLE;
    VkDeviceMemory ov_mem_ = VK_NULL_HANDLE, panel_rb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *ov_ptr_ = nullptr, *panel_rb_ptr_ = nullptr;
    bool panel_ready_ = false;
    Mat4 panel_world_ = identity();           // panel quad (unit square, scaled to metres) in the world (LOCAL / offscreen eye world) frame
    std::array<Mat4, 2> panel_vp_{};          // eye projection * eye view * panel_world_
    XrSwapchain quad_sc_ = XR_NULL_HANDLE;
    std::vector<VkImage> quad_images_;
    std::vector<VkFramebuffer> quad_fbs_;
    std::uint64_t panels_total_ = 0, panels_this_second_ = 0;
    Percentiles panel_ms_;
    std::uint64_t last_panel_prims_ = 0;
    bool size_logged_ = false;

    // ---- gauges on a sphere (docs\SPHERE_HUD_BUILD.md): the panel image cut into tiles (fixed rectangles of the 960 x 672 picture of docs\hud_panel_images), each drawn as a quad on a sphere around the seat
    // eye point, facing the centre. SKYO_VR_HUD_LAYOUT=panel: none of this is used (the single panel, as before).
    struct Gauge { const char *name; float x0, y0, x1, y1; float yaw, pitch, scale; bool on; float ml = 0, mt = 0, mr = 0, mb = 0; float fx = 0, fy = 0, fs = 1; };   // B116: fx / fy / fs = the flat build's offset (picture px) and size factor of the tile (keys fx fy fscale)   // B22: ml..mb = margins (picture px) added around the rectangle when drawn: the compass's direction pointer swings out past its disc; the tile stays placed by the un-extended rectangle   // rectangle in the 960 x 672 picture of the panel; yaw (+ right) / pitch (+ up) in degrees on the sphere
    static constexpr int kMaxGauges = 16;
    std::vector<Gauge> gauges_;
    skyo::hudcfg::V spd_part_, spd_part_def_;   // B116: the speedrun panel as a HUD part (section [speedrun] of the layout file)
    skyo::hudcfg::V wnd_part_ = wnd_part_default();   // B218: the WIND display as a HUD part (section [wind])
    static skyo::hudcfg::V wnd_part_default() { skyo::hudcfg::V v; v.yaw = -27.0f, v.pitch = -9.0f, v.scale = 0.80f; return v; }   // VR: left, above the speed dial; B223: 20 % smaller (owner)
    std::uint64_t hud_applied_ver_ = 0;
    bool sphere_layout_ = true, sphere_depth_ = false, sphere_logged_state_ = false, fs_logged_state_ = false;
    float sphere_radius_ = 1.2f;
    std::string layout_path_;
    long long layout_mtime_ = -1;
    Clock::time_point layout_poll_ = Clock::now();
    Mat4 panel_base_ = identity();              // the frame the panel / sphere hangs in (the seat, or the head)
    std::array<Mat4, 2> hud_eye_vp_{};          // eye projection * eye view (no model)
    static std::vector<Gauge> default_gauges_base() {
        // name, picture rectangle (x0 y0 x1 y1 of 960 x 672), yaw, pitch, scale, on
        return {
            {"compass", 14, 16, 246, 236, 0.0f, -30.0f, 1.0f, true, tile_owner() ? 14.0f : 0.0f, 0.0f, tile_owner() ? 34.0f : 0.0f, tile_owner() ? 70.0f : 0.0f},      // radar / compass disc: low centre
            {"clock", 570, 30, 814, 112, 26.0f, 16.0f, 1.0f, true},       // TIME and the two timers: upper right
            {"icon", 814, 36, 916, 136, 37.0f, 15.0f, 1.0f, true},        // the aircraft symbol ball next to the clock
            {"altitude", 745, 134, 932, 414, 33.0f, -10.0f, 1.0f, true},  // ALT, feet, the height tape: right, low
            {"speed", 752, 416, 936, 652, -30.0f, -24.0f, 1.0f, true},    // knots and the speed dial with its percentage: left, low
            {"throttle", 14, 402, 104, 656, -46.0f, -16.0f, 1.0f, true, 0.0f, 0.0f, tile_owner() ? 24.0f : 0.0f, tile_owner() ? 16.0f : 0.0f},  // throttle bar and its icon: far left, low
            {"messages", 158, 425, 720, 620, 0.0f, 5.0f, 1.0f, true},     // the purple message box: centre, just above the horizon
            // B16: the tile also carries the level-start banner ("Take Off", about 247..716 x 184..259 of the picture at rest), which the old rectangle cropped; the content scale is unchanged (SKYO_VR_BANNER_TILE=0: the old rectangle)
            banner_tile() ? Gauge{"warning", 235, 170, 730, 310, 0.0f, 17.0f, 1.0f, true} : Gauge{"warning", 270, 195, 695, 285, 0.0f, 17.0f, 1.0f, true},     // WARNING: AREA LIMIT and similar
            // B18: the points / trick pop-ups ("MISS!" and similar) that lie in no other tile: the rectangle is the zone they are caught in; the tile shows the bounding box of the ones present (SKYO_VR_POPUP_TILE=0: no such tile)
            Gauge{"popup", 0, 300, 960, 425, 0.0f, 11.0f, 1.3f, popup_tile()},
            // B18b: the ACROBATIC POINTS counter (label + digits) under the compass, and the vertical bar with its three blocks right of the throttle bar; both lay outside every older tile and were lost. New tiles only: the older ones are not touched. (SKYO_VR_ACRO_TILE=0: no such tiles)
            Gauge{"points", 14, 236, 246, 302, 0.0f, -38.2f, 1.0f, acro_tile()},
            Gauge{"thrbar", 104, 510, 146, 650, -42.2f, -18.9f, 1.0f, acro_tile()},
        };
    }
    // HUD2 (SKYO_VR_HUD_MISSION): the tiles after thrbar (indices kGaugeMission.. in vr_mesh.h); a tile is drawn only in the fields that have prims for it. Rectangles in the 960 x 672 picture.
    static std::vector<Gauge> default_gauges() {
        std::vector<Gauge> g = default_gauges_base();
        if (hud_mission()) {
            g.push_back(Gauge{"mission", 300, 36, 564, 108, 0.0f, 21.0f, 1.2f, true});         // TIME LIMIT + countdown, AUTO PILOT! / REFUELING!, the weight icons: top centre, above the line of sight
            g.push_back(Gauge{"checkpoint", 30, 556, 930, 640, 0.0f, -22.0f, 1.0f, true});    // "Checkpoint! n/ m": the whole line (the strips sweep out to x 30..930), clear of the points counter and the message box
            g.push_back(Gauge{"other", 0, 0, 960, 672, 0.0f, 0.0f, 1.0f, true});              // whatever no other tile owns, where the game drew it, straight ahead
        }
        return g;
    }
    static std::string lower(std::string t) { for (char &c : t) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return t; }
    static std::string trim(const std::string &t) {
        std::size_t a = t.find_first_not_of(" \t\r\n"), b = t.find_last_not_of(" \t\r\n");
        return a == std::string::npos ? std::string() : t.substr(a, b - a + 1);
    }
    static long long file_mtime(const std::string &path) {
        struct stat st;
        return stat(path.c_str(), &st) == 0 ? static_cast<long long>(st.st_mtime) : -1;
    }
    void write_default_layout() {
        std::ofstream f(layout_path_);
        if (!f) { std::fprintf(stderr, "[skyo-vr] HUD layout: cannot write the default file %s\n", layout_path_.c_str()); return; }
        f << "# Sky Odyssey VR: where the HUD gauges hang (SKYO_VR_HUD_LAYOUT=sphere). Edit and save while the game runs: it is re-read about once a second.\n"
             "# Each gauge is a tile of the HUD picture drawn on a sphere around your seat position, turned to face you.\n"
             "# yaw   = degrees left / right (+ = right, 0 = straight ahead of the aircraft's nose)\n"
             "# pitch = degrees up / down (+ = up, 0 = horizon)\n"
             "# scale = size factor (1 = the same angular size as the flat panel at the default 1.8 m / 1.8 m)\n"
             "# on    = 1 shown, 0 hidden\n"
             "# radius = metres from the seat to the gauges (the angular size stays the same: tiles grow with the radius)\n"
             "radius = 1.2\n";
        for (const Gauge &g : default_gauges())
            f << "\n[" << g.name << "]\non = " << (g.on ? 1 : 0) << "\nyaw = " << g.yaw << "\npitch = " << g.pitch << "\nscale = " << g.scale << "\n";
        const skyo::hudcfg::V w = wnd_part_default();   // B218
        f << "\n# the WIND display (PC OPTIONS, FLIGHT AIDS)\n[wind]\non = 1\nyaw = " << w.yaw << "\npitch = " << w.pitch << "\nscale = " << w.scale << "\n";
    }
    void load_layout(bool first) {
        gauges_ = default_gauges();
        spd_part_ = skyo::hudcfg::V();   // B116
        wnd_part_ = wnd_part_default();   // B218
        sphere_radius_ = 1.2f;
        std::ifstream f(layout_path_);
        if (!f) {
            if (first) { write_default_layout(); std::fprintf(stderr, "[skyo-vr] HUD layout: %s did not exist: wrote the default file\n", layout_path_.c_str()); }
        } else {
            std::string line, sect;
            int bad = 0;
            while (std::getline(f, line)) {
                const std::size_t h = line.find_first_of("#;");
                if (h != std::string::npos) line.erase(h);
                line = trim(line);
                if (line.empty()) continue;
                if (line.front() == '[' && line.back() == ']') { sect = lower(trim(line.substr(1, line.size() - 2))); continue; }
                const std::size_t eq = line.find('=');
                if (eq == std::string::npos) { ++bad; continue; }
                const std::string key = lower(trim(line.substr(0, eq))), val = trim(line.substr(eq + 1));
                const float v = static_cast<float>(std::atof(val.c_str()));
                if (sect.empty()) {
                    if (key == "radius" && v >= 0.3f && v <= 20.0f) sphere_radius_ = v; else ++bad;
                    continue;
                }
                bool found = false;
                if (sect == "speedrun") {   // B116: the speedrun panel (flat: on fx fy fscale; VR: on yaw pitch scale = offset and size factor on its board)
                    found = true;
                    if (key == "on") spd_part_.on = v != 0.0f; else if (key == "fx") spd_part_.fx = v; else if (key == "fy") spd_part_.fy = v; else if (key == "fscale") spd_part_.fs = v > 0.05f ? v : spd_part_.fs;
                    else if (key == "yaw") spd_part_.yaw = v; else if (key == "pitch") spd_part_.pitch = v; else if (key == "scale") spd_part_.scale = v > 0.05f ? v : spd_part_.scale; else ++bad;
                }
                if (sect == "wind") {   // B218 (flat: on fx fy fscale; VR: on yaw pitch scale)
                    found = true;
                    if (key == "on") wnd_part_.on = v != 0.0f; else if (key == "fx") wnd_part_.fx = v; else if (key == "fy") wnd_part_.fy = v; else if (key == "fscale") wnd_part_.fs = v > 0.05f ? v : wnd_part_.fs;
                    else if (key == "yaw") wnd_part_.yaw = v; else if (key == "pitch") wnd_part_.pitch = v; else if (key == "scale") wnd_part_.scale = v > 0.05f ? v : wnd_part_.scale; else ++bad;
                }
                for (Gauge &g : gauges_)
                    if (sect == g.name) {
                        found = true;
                        if (key == "on") g.on = v != 0.0f; else if (key == "yaw") g.yaw = v; else if (key == "pitch") g.pitch = v; else if (key == "scale") g.scale = v > 0.05f ? v : g.scale;
                        else if (key == "fx") g.fx = v; else if (key == "fy") g.fy = v; else if (key == "fscale") g.fs = v > 0.05f ? v : g.fs; else ++bad;   // B116
                    }
                if (!found) ++bad;
            }
            if (bad) std::fprintf(stderr, "[skyo-vr] HUD layout: %d line(s) of %s ignored (unknown name / key / value)\n", bad, layout_path_.c_str());
        }
        layout_mtime_ = file_mtime(layout_path_);
        std::fprintf(stderr, "[skyo-vr] HUD layout %s from %s: sphere radius %.2f m (centre = the seat eye point, %.2f m above it)\n", first ? "loaded" : "RELOADED", layout_path_.c_str(), sphere_radius_, hud_.y);
        for (const Gauge &g : gauges_) std::fprintf(stderr, "[skyo-vr]   gauge %-9s %s yaw %+6.1f pitch %+6.1f scale %.2f | flat fx %+6.1f fy %+6.1f fscale %.2f\n", g.name, g.on ? "on " : "OFF", g.yaw, g.pitch, g.scale, g.fx, g.fy, g.fs);
        hud_publish(first);   // B116
    }
    void poll_layout() {
        if (!hud_.on || !sphere_layout_) return;
        const auto now = Clock::now();
        if (ms_between(layout_poll_, now) < 1000.0) return;
        layout_poll_ = now;
        const long long m = file_mtime(layout_path_);
        if (m != layout_mtime_ && m >= 0) {
            if (skyo::hudcfg::menu_on() && m == skyo::hudcfg::tb().skip_mtime.load()) layout_mtime_ = m;   // B116: the file the HUD page just wrote: its values are already in use
            else load_layout(false);
        }
    }
    // B116 SKYO_HUD_MENU: the HUD page's table (vr_hudcfg.h): the parts as the file / the built-in look say; the menu changes the table, hud_shared_apply copies it back
    void hud_publish(bool first) {
        using skyo::hudcfg::V;
        if (!skyo::hudcfg::menu_on()) return;
        skyo::hudcfg::set_path(layout_path_);
        const std::vector<Gauge> dg = default_gauges();
        for (const Gauge &g : gauges_) {
            V d, c;
            for (const Gauge &x : dg) if (!std::strcmp(x.name, g.name)) d.on = x.on, d.yaw = x.yaw, d.pitch = x.pitch, d.scale = x.scale;
            c.on = g.on, c.yaw = g.yaw, c.pitch = g.pitch, c.scale = g.scale, c.fx = g.fx, c.fy = g.fy, c.fs = g.fs;
            skyo::hudcfg::publish(g.name, c, d, first);
        }
        if (skyo::spd::menu_on()) skyo::hudcfg::publish("speedrun", spd_part_, spd_part_def_, first);
        skyo::hudcfg::publish("wind", wnd_part_, wnd_part_default(), first);   // B218
    }
    // once per drawn frame: the menu changed the table (a part moved, resized, hidden) -> the renderer's own layout follows at once
    void hud_shared_apply() {
        skyo::hudcfg::Table &t = skyo::hudcfg::tb();
        const std::uint64_t v = t.ver.load();
        if (v == hud_applied_ver_) return;
        hud_applied_ver_ = v;
        std::lock_guard<std::mutex> l(t.m);
        for (int i = 0; i < t.n; ++i) {
            const skyo::hudcfg::V &c = t.cur[i];
            if (!std::strcmp(t.name[i], "speedrun")) { spd_part_ = c; continue; }
            if (!std::strcmp(t.name[i], "wind")) { wnd_part_ = c; continue; }   // B218
            for (Gauge &g : gauges_)
                if (!std::strcmp(g.name, t.name[i])) { g.on = c.on, g.yaw = c.yaw, g.pitch = c.pitch, g.scale = c.scale, g.fx = c.fx, g.fy = c.fy, g.fs = c.fs; }
        }
    }
    bool hud_edit_now() const { return skyo::hudcfg::menu_on() && skyo::hudcfg::tb().edit.load(); }
    void create_sphere() {
        sphere_layout_ = true;
        if (const char *v = env("SKYO_VR_HUD_LAYOUT")) sphere_layout_ = std::strcmp(v, "panel") != 0;
        sphere_depth_ = env_num("SKYO_VR_HUD_SPHERE_DEPTH", 0.0) != 0.0;
        if (!sphere_layout_) { std::fprintf(stderr, "[skyo-vr] HUD layout: PANEL (SKYO_VR_HUD_LAYOUT=panel): the single flat panel, no gauge tiles\n"); return; }
        const char *pth = env("SKYO_VR_HUD_LAYOUT_FILE");
        layout_path_ = pth ? pth : "skyo_vr_hud.ini";
        load_layout(true);
        std::fprintf(stderr, "[skyo-hud] SKYO_HUD_MENU %s (PC OPTIONS page HUD: each HUD part on / off, move, resize, saved in %s; keys on fx fy fscale for the flat build, on yaw pitch scale for VR; 0 = no page and no flat part transforms, the B115 look)\n", skyo::hudcfg::menu_on() ? "ON" : "off", layout_path_.c_str());
        std::fprintf(stderr, "[skyo-hud] SKYO_HUD_CROSS_BACK %s (B121: CROSS on the SHOWN row goes back to the HUD list, LEFT / RIGHT change ON / OFF; 0 = as B120, CROSS toggles)\n", skyo::hudcfg::cross_back() ? "ON" : "off");
        std::fprintf(stderr, "[skyo-hud] SKYO_HUD_MENU_FIX %s (B120: the HUD part page lights the real ON / OFF of the SHOWN row; 0 = as B119, always ON lit)\n", skyo::hudcfg::menu_fix() ? "ON" : "off");
        // tile vertices after the 9 overlay vertices: 6 per gauge (positions of the unit square, uv = the rectangle in panel coordinates)
        Vertex *ov = reinterpret_cast<Vertex *>(ov_ptr_);
        for (std::size_t i = 0; i < gauges_.size() && i < static_cast<std::size_t>(kMaxGauges); ++i) {
            const Gauge &g = gauges_[i];
            const float u0 = (g.x0 - g.ml) / 960.0f, u1 = (g.x1 + g.mr) / 960.0f, v0 = (g.y0 - g.mt) / 672.0f, v1 = (g.y1 + g.mb) / 672.0f;
            const float q[6][4] = {{-0.5f, 0.5f, u0, v0}, {0.5f, 0.5f, u1, v0}, {-0.5f, -0.5f, u0, v1}, {0.5f, 0.5f, u1, v0}, {0.5f, -0.5f, u1, v1}, {-0.5f, -0.5f, u0, v1}};
            for (int k = 0; k < 6; ++k) {
                Vertex &v = ov[9 + 6 * i + k];
                v = Vertex{};
                v.x = q[k][0], v.y = q[k][1], v.u = q[k][2], v.v = q[k][3], v.rgba = 0xFFFFFFFFu, v.fog = 1.0f;
            }
        }
        pipeline_for(1u << 5 | 1u << 10), pipeline_for(1u << 3 | 1u << 5 | 1u << 10);
        std::fprintf(stderr, "[skyo-vr] HUD layout: SPHERE (SKYO_VR_HUD_LAYOUT=sphere|panel) | %zu gauge tiles on a sphere of %.2f m around the seat eye point, facing it | depth test against the cockpit / world %s (SKYO_VR_HUD_SPHERE_DEPTH) | layout file %s (SKYO_VR_HUD_LAYOUT_FILE), re-read when it changes | menus, pause and non-flight keep the single flat panel\n",
                     gauges_.size(), sphere_radius_, sphere_depth_ ? "ON" : "off (on top)", layout_path_.c_str());
    }
    // gauges are drawn in the eyes when the layout is the sphere, the newest mesh is a flight field and the panel exists
    // B17: a full-screen 2D layer (mission results) is up in a flight field: the whole panel is one flat floating panel, the gauge tiles are off (SKYO_VR_FULLSCREEN_PANEL=0: as before)
    bool fullscreen_now() const { return mesh_ && mesh_->flight && mesh_->st.fullscreen_prims > 0; }
    bool popup_base(const Mesh *m) const { return popup_tile() && m && m->flight && !m->popup.empty() && m->st.popup_prims > 0; }
    // B85 (SKYO_PAUSE_EARLY_POPUP, default 1; 0 = B84): in the fields where the game is already paused but still counts as flight (no camera build in the field's interval), the pause UI would show as the central pop-up tile on the flat panel before our 3D board.
    // Such a field shows no pop-up when the mesh shown before it showed none (so a mission pop-up that is already up stays, and in a split frame a NEW pop-up waits one field). VR only.
    bool popup_hide_ = false;
    static bool early_popup_on() { static const bool on = [] { const char *v = std::getenv("SKYO_PAUSE_EARLY_POPUP"); return !(v && v[0] == '0' && !v[1]); }(); return on; }
    bool popup_now() const { return popup_base(mesh_.get()) && !popup_hide_; }
    std::uint64_t popup_log_field_ = 0;
    bool sphere_now() const { return hud_.on && sphere_layout_ && panel_active() && mesh_->flight && !fullscreen_now(); }
    void sphere_state_log() {
        if (!hud_.on || !sphere_layout_) return;
        if (mesh_ && panel_active()) {
            const bool fs = fullscreen_now();
            static int logged = 0;
            if (fs != fs_logged_state_ && logged < 12) {
                ++logged;
                std::fprintf(stderr, "[skyo-vr] FULLSCREEN_PANEL: field %llu: %s (%u full-field blended prims; SKYO_VR_FULLSCREEN_PANEL=0 = the old tiles)\n", static_cast<unsigned long long>(mesh_->field),
                             fs ? "a full-screen 2D layer (mission results / similar) is up in flight: HUD tiles OFF, the whole panel drawn as one flat panel in front" : "the full-screen 2D layer is gone: gauge tiles back", mesh_->st.fullscreen_prims);
            }
            fs_logged_state_ = fs;
        }
        const bool now = sphere_now();
        if (now != sphere_logged_state_ && mesh_) {
            sphere_logged_state_ = now;
            std::fprintf(stderr, "[skyo-vr] HUD gauges %s at field %llu\n", now ? "SHOWN on the sphere (flight)" : "hidden: the single flat panel (menu / pause / not flight)", static_cast<unsigned long long>(mesh_->field));
        }
    }
    // model matrix of a gauge: centre on the sphere (yaw right, pitch up, straight ahead = -z), +z axis = towards the sphere's centre, x horizontal, no roll
    Mat4 gauge_model(const Gauge &g) const {
        const float d2r = 3.14159265358979f / 180.0f, ya = g.yaw * d2r, pi = g.pitch * d2r;
        const float sy = std::sin(ya), cy = std::cos(ya), sp = std::sin(pi), cp = std::cos(pi);
        const float pos[3] = {sphere_radius_ * sy * cp, sphere_radius_ * sp, -sphere_radius_ * cy * cp};
        const float z[3] = {-sy * cp, -sp, cy * cp}, x[3] = {cy, 0.0f, sy};
        const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
        const float k = sphere_radius_ / hud_.dist * g.scale;   // same angular size as the panel (hud_.size wide at hud_.dist)
        const float wpx = hud_.size * k / 960.0f, hpx = (hud_.size * 448.0f / 640.0f) * k / 672.0f;   // metres per picture px
        const float w = (g.x1 - g.x0 + g.ml + g.mr) * wpx, h = (g.y1 - g.y0 + g.mt + g.mb) * hpx;
        const float shx = (g.mr - g.ml) * 0.5f * wpx, shy = -(g.mb - g.mt) * 0.5f * hpx;   // B22: the extended quad's centre moves so the original rectangle stays where it was
        Mat4 r = identity();
        for (int i = 0; i < 3; ++i) r.m[i] = x[i] * w, r.m[4 + i] = y[i] * h, r.m[8 + i] = z[i], r.m[12 + i] = pos[i] + x[i] * shx + y[i] * shy;
        r.m[13] += hud_.y;
        return r;
    }
    // B154: the banner's quad as an extension of the warning tile's quad (unit square -> the warning quad's frame): the same plane, pixel pitch, position and scale
    Mat4 banner_model(const Gauge &g) const {
        const float rw = g.x1 - g.x0 + g.ml + g.mr, rh = g.y1 - g.y0 + g.mt + g.mb;
        const float rcx = (g.x0 - g.ml + g.x1 + g.mr) * 0.5f, rcy = (g.y0 - g.mt + g.y1 + g.mb) * 0.5f;
        Mat4 r = identity();
        r.m[0] = (kBannerPic[2] - kBannerPic[0]) / rw, r.m[5] = (kBannerPic[3] - kBannerPic[1]) / rh;
        r.m[12] = ((kBannerPic[0] + kBannerPic[2]) * 0.5f - rcx) / rw, r.m[13] = -((kBannerPic[1] + kBannerPic[3]) * 0.5f - rcy) / rh;
        return mul(gauge_model(g), r);
    }
    // B20: first person = the same test as dash_frame (camera mode 2, in flight); logs one line when the state changes
    bool thrbar_fp_hidden() {
        static const bool show_fp = env_num("SKYO_VR_THRBAR_FP", 0.0) != 0.0;
        const bool fp = mesh_ && !stale_ && mesh_->mode_valid && (mesh_->mode == 2 || dash_anymode_) && mesh_->fl_known && mesh_->fl && !sc_hide_cockpit();   // B131: not in the scenes
        const bool hide = fp && !show_fp && !nocock_now_;   // B67: UFOs in first person keep the throttle bar on the HUD
        static int last = -1;
        if (mesh_ && static_cast<int>(hide) != last) {
            last = hide;
            std::fprintf(stderr, "[skyo-vr] THRBAR: bar tile %s at field %llu (camera mode %u, first person %s; SKYO_VR_THRBAR_FP=1 = also shown in first person)\n", hide ? "HIDDEN (first person)" : "SHOWN", static_cast<unsigned long long>(mesh_->field), mesh_->mode, fp ? "yes" : "no");
        }
        return hide;
    }
    void record_sphere_eye(int e) {
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for((sphere_depth_ ? 1u << 3 : 0u) | 1u << 5 | 1u << 10));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &panel_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);   // linear, clamp
        for (std::size_t i = 0; i < gauges_.size() && i < static_cast<std::size_t>(kMaxGauges); ++i) {
            if (!gauges_[i].on || skyo::hudcfg::hide_all()) continue;
            if (tiles_valid_ && i < tile_set_.size()) vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &tile_set_[i], 0, nullptr);   // B22: this tile's own picture
            if (dash_now_ && dash_tile(gauges_[i].name)) continue;   // B10: this tile is on the dashboard now
            if (!std::strcmp(gauges_[i].name, "thrbar") && thrbar_fp_hidden()) continue;   // B20: the bar beside the throttle is hidden in first person (SKYO_VR_THRBAR_FP=1 = shown there too)
            Gauge gm = gauges_[i];
            if (new_tile(gm.name) && !((mesh_->owner_mask >> i) & 1u)) continue;   // HUD2: the mission / checkpoint / catch-all tile draws nothing when the game draws nothing for it
            if (new_tile(gm.name)) {
                static unsigned shown_logged = 0;
                const unsigned bit = 1u << (gm.name[0] == 'm' ? 0 : gm.name[0] == 'c' ? 1 : 2);
                if (!(shown_logged & bit)) { shown_logged |= bit; std::fprintf(stderr, "[skyo-hud] TILE '%s' SHOWN for the first time at field %llu (picture rect %.0f,%.0f-%.0f,%.0f, yaw %+.1f pitch %+.1f scale %.2f); drawn only in fields that have prims for it (SKYO_VR_HUD_MISSION=0 = no such tile)\n", gm.name, static_cast<unsigned long long>(mesh_->field), gm.x0, gm.y0, gm.x1, gm.y1, gm.yaw, gm.pitch, gm.scale); }
            }
            if (!std::strcmp(gm.name, "points") || !std::strcmp(gm.name, "thrbar")) {
                static unsigned acro_logged = 0;
                const unsigned bit = gm.name[0] == 'p' ? 1u : 2u;
                if (!(acro_logged & bit)) { acro_logged |= bit; std::fprintf(stderr, "[skyo-vr] ACRO_TILE: tile '%s' drawn (picture rect %.0f,%.0f-%.0f,%.0f, yaw %+.1f pitch %+.1f) (SKYO_VR_ACRO_TILE=0 = not shown)\n", gm.name, gm.x0, gm.y0, gm.x1, gm.y1, gm.yaw, gm.pitch); }
            }
            if (!std::strcmp(gm.name, "popup")) {   // B18: shown only while the field has pop-up prims; the tile is their bounding box (a little padded), the uv written into this tile's vertices
                if (!popup_now()) continue;
                gm.x0 = std::max(0.0f, mesh_->popup_rect[0] - 2.0f), gm.y0 = std::max(0.0f, mesh_->popup_rect[1] - 2.0f), gm.x1 = std::min(960.0f, mesh_->popup_rect[2] + 2.0f), gm.y1 = std::min(672.0f, mesh_->popup_rect[3] + 2.0f);
                Vertex *ov = reinterpret_cast<Vertex *>(ov_ptr_);
                const float u0 = gm.x0 / 960.0f, u1 = gm.x1 / 960.0f, v0 = gm.y0 / 672.0f, v1 = gm.y1 / 672.0f;
                const float uv[6][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v0}, {u1, v1}, {u0, v1}};
                for (int k = 0; k < 6; ++k) ov[9 + 6 * i + k].u = uv[k][0], ov[9 + 6 * i + k].v = uv[k][1];
                static int logged = 0;
                if (logged < 8 && mesh_->field != popup_log_field_ + 0 && mesh_->field > popup_log_field_ + 120) {
                    ++logged, popup_log_field_ = mesh_->field;
                    std::fprintf(stderr, "[skyo-vr] POPUP_TILE: field %llu: %u pop-up prims in no gauge tile (picture rect %.0f,%.0f-%.0f,%.0f) drawn whole as the central 'popup' tile (yaw %.0f pitch %.0f) (SKYO_VR_POPUP_TILE=0 = lost as before)\n", static_cast<unsigned long long>(mesh_->field), mesh_->st.popup_prims, gm.x0, gm.y0, gm.x1, gm.y1, gm.yaw, gm.pitch);
                }
            }
            PushConstants pc{};
            const Mat4 vp = mul(hud_eye_vp_[e], mul(panel_base_, gauge_model(gm)));
            std::memcpy(pc.vp, vp.m, sizeof pc.vp);
            pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, 6, 1, 9 + 6 * static_cast<std::uint32_t>(i), 0);
            if (banner_valid_ && !std::strcmp(gm.name, "warning")) {   // B154: the banner's own picture, right after the warning tile
                const Mat4 bvp = mul(hud_eye_vp_[e], mul(panel_base_, banner_model(gm)));
                std::memcpy(pc.vp, bvp.m, sizeof pc.vp);
                vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &banner_set_, 0, nullptr);
                vkCmdDraw(cmd_, 6, 1, 3, 0);
            }
        }
    }

    // ---- B10 Dash v1 (docs\COCKPIT_DESIGN.md section 5; docs\DASH_V1.md): the key HUD tiles on a dashboard panel in front of and below the seated eye, and a simple virtual stick / throttle / pedals.
    // SKYO_VR_DASH (default 1; 0 = off): speed, altitude, compass and throttle tiles (the same HUD picture, cut out as for the sphere) hang on the dashboard in first person and are hidden from the HUD sphere then
    // (needs SKYO_VR_HUD_LAYOUT=sphere; with the single panel nothing changes). SKYO_VR_VSTICK (default 1; 0 = off): stick, throttle lever and rudder pedals move with the live game values (read only).
    // The eye is the seat (docs\PILOT_SEAT.md), so every offset is "from the seated eye" and follows the per-aircraft seat table; skyo_vr_dash.ini (hot-reloaded) holds the offsets per aircraft.
    // SKYO_VR_DASH_DEPTH=1: depth-test against the game's world / plane (default 0: the dash and the stick are drawn over the world, sorted among themselves). SKYO_VR_DASH_LOG=1: one line per second with the gauge values.
    struct DashIni {
        std::map<std::string, float> def;
        std::map<int, std::map<std::string, float>> plane;
        std::map<int, unsigned> hide;   // B24: `hide = frame glass ...` per section (-1 = before any section): bit mask from skyo_vr_hide_part_bit
    };
    DashIni dash_ini_;
    std::string dash_path_;
    long long dash_mtime_ = -1;
    Clock::time_point dash_poll_ = Clock::now();
    bool dash_on_ = false, vstick_on_ = false, dash_depth_ = false, dash_anymode_ = false, dash_log_ = false, dash_ready_ = false;
    bool dash_planes_ = true, dash_world_ = true;   // B21: SKYO_VR_DASH_PLANES (default 1; 0 = the [plane N] sections are ignored: one shared layout) / SKYO_VR_DASH_WORLD (default 1; 0 = the dash and controls keep their size at any world size)
    int dash_sec_ = 0;                              // B21: the ini section of the current aircraft: N, or 1000 + N = [plane N oldseat] (old seat, SKYO_VR_SEAT_V2=0)
    bool dash_now_ = false, vstick_now_ = false, pedal_flip_ = false, nocock_now_ = false;   // pedal_flip_: SKYO_VR_PEDAL_FLIP=1 = the old toe-down pedals (B11)
    int dash_last_state_ = -1, dash_plane_logged_ = -2;
    SkyoVrDash dash_val_{};
    VkBuffer ctl_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory ctl_mem_ = VK_NULL_HANDLE;
    void *ctl_ptr_ = nullptr;
    DashPartRange ctl_parts_[kPartCount];
    std::uint64_t dash_shown_ = 0, vstick_shown_ = 0, dash_frames_ = 0;
    struct DashKey { const char *key; float v; const char *what; };
    static const DashKey *dash_keys(std::size_t *n) {
        static const DashKey k[] = {
            {"x", 0.0f, "panel centre, metres right of the eye"}, {"y", -0.30f, "panel centre, metres up from the eye (negative = below)"}, {"z", 0.70f, "panel centre, metres ahead of the eye"},
            {"tilt", 15.0f, "degrees the panel face leans back (top away from you)"}, {"scale", 1.0f, "tile size factor (1 = 0.5 mm per HUD picture pixel: the speed dial is 12 cm high)"},
            {"speed_x", 0.04f, "tile offsets on the panel, metres right of the panel centre"}, {"speed_y", 0.0f, "metres up"},
            {"altitude_x", 0.15f, ""}, {"altitude_y", 0.0f, ""}, {"compass_x", -0.08f, ""}, {"compass_y", 0.0f, ""}, {"throttle_x", -0.17f, ""}, {"throttle_y", 0.0f, ""},
            {"stick_x", 0.0f, "stick pivot: metres right of the eye"}, {"stick_y", -0.95f, "up (negative = below)"}, {"stick_z", 0.45f, "metres ahead"}, {"stick_pitch", 18.0f, "degrees of lean for full deflection (back / forward)"}, {"stick_roll", 15.0f, "degrees of lean for full left / right"},
            {"thr_x", -0.30f, "throttle lever pivot: metres right of the eye (left wall)"}, {"thr_y", -0.62f, ""}, {"thr_z", 0.35f, ""}, {"thr_arc", 30.0f, "lever swings +-this many degrees (back = idle, forward = full)"},
            {"ped_x", 0.15f, "rudder pedals: metres left / right of the centre"}, {"ped_y", -0.90f, ""}, {"ped_z", 0.95f, "metres ahead"}, {"ped_travel", 0.08f, "fore / aft travel at full rudder, metres"},
            {"ctl_scale", 1.0f, "size of the stick, lever and pedals"}, {"ped_on", 1.0f, "1 = draw the rudder pedals, 0 = none (an aircraft with no foot well)"},
        };
        *n = sizeof k / sizeof k[0];
        return k;
    }
    static const char *dash_plane_name(int i) {
        static const char *const n[11] = {"Bf-109", "Swordfish", "Pulse jet", "Shinden", "Shinden-Kai", "Stealth", "Me-262", "F4U", "Autogyro", "UFO silver", "UFO gold"};
        return i >= 0 && i < 11 ? n[i] : "?";
    }
    float dash_get(int plane, const std::string &key) const {
        const auto p = dash_planes_ ? dash_ini_.plane.find(plane) : dash_ini_.plane.end();   // B21 SKYO_VR_DASH_PLANES=0: the [plane N] sections are ignored
        if (p != dash_ini_.plane.end()) { const auto f = p->second.find(key); if (f != p->second.end()) return f->second; }
        const auto d = dash_ini_.def.find(key);
        if (d != dash_ini_.def.end()) return d->second;
        std::size_t n = 0;
        const DashKey *k = dash_keys(&n);
        for (std::size_t i = 0; i < n; ++i) if (key == k[i].key) return k[i].v;
        return 0.0f;
    }
    static bool dash_tile(const char *name) { return !std::strcmp(name, "speed") || !std::strcmp(name, "altitude") || !std::strcmp(name, "compass") || !std::strcmp(name, "throttle"); }
    void write_default_dash_ini() {
        std::ofstream f(dash_path_);
        if (!f) { std::fprintf(stderr, "[skyo-vr] dash ini: cannot write the default file %s\n", dash_path_.c_str()); return; }
        f << "# Sky Odyssey VR: the dashboard and the virtual stick (SKYO_VR_DASH / SKYO_VR_VSTICK). Edit and save while the game runs: re-read about once a second.\n"
             "# Everything is in metres from your SEATED EYE (the seat of the aircraft, docs\\PILOT_SEAT.md), in the aircraft's frame: x right, y up (negative = below), z AHEAD (positive = in front of you).\n"
             "# Keys before any section are the default for every aircraft. A [plane N] section overrides single keys for aircraft N (the game's aircraft index 0-10:\n"
             "# 0 Bf-109, 1 Swordfish, 2 Pulse jet, 3 Shinden, 4 Shinden-Kai, 5 Stealth, 6 Me-262, 7 F4U, 8 Autogyro, 9-10 UFOs).\n"
             "# B21: aircraft 0-8 each have a COMPLETE [plane N] section below (the UFOs use the defaults). The numbers are for world size 1.25; the dash and controls follow the live world size.\n"
             "# [plane 4 oldseat] / [plane 7 oldseat] apply only with SKYO_VR_SEAT_V2=0. SKYO_VR_DASH_PLANES=0 ignores all sections.\n"
             "# B24: hide = frame glass   (per [plane N]; parts hidden in the first-person MODIFIED view: frame glass propeller struts; empty = none; unknown names are ignored). Toggle: short L3 press, key F7. SKYO_VR_HIDE_PARTS=0 turns it off.\n";
        std::size_t n = 0;
        const DashKey *k = dash_keys(&n);
        for (std::size_t i = 0; i < n; ++i) {
            f << k[i].key << " = " << k[i].v;
            if (k[i].what[0]) f << "    # " << k[i].what;
            f << "\n";
        }
        f << "\n";
        f << kDashDefaultPlanes;   // B21: the complete [plane N] sections of aircraft 0-8 (vr_dash_default_planes.h, generated from the shipped ini)
    }
    void load_dash_ini(bool first) {
        dash_ini_ = DashIni();
        std::ifstream f(dash_path_);
        if (!f) {
            if (first) {
                write_default_dash_ini();
                std::fprintf(stderr, "[skyo-vr] dash ini: %s did not exist: wrote the default file\n", dash_path_.c_str());
                if (std::ifstream(dash_path_).good()) { load_dash_ini(false); return; }   // B21: read the file just written (before, the first run used the built-in values until the next edit)
            }
        } else {
            std::string line;
            int sect = -1, bad = 0;   // -1 = default
            while (std::getline(f, line)) {
                const std::size_t h = line.find_first_of("#;");
                if (h != std::string::npos) line.erase(h);
                line = trim(line);
                if (line.empty()) continue;
                if (line.front() == '[' && line.back() == ']') {
                    const std::string t = lower(trim(line.substr(1, line.size() - 2)));
                    if (t == "default") sect = -1;
                    else if (t.compare(0, 5, "plane") == 0) {
                        const std::string r = trim(t.substr(5));
                        sect = std::atoi(r.c_str());
                        if (r.find("oldseat") != std::string::npos) sect += 1000;   // B21: [plane N oldseat]
                    }
                    else { sect = -2; ++bad; }
                    continue;
                }
                const std::size_t eq = line.find('=');
                if (eq == std::string::npos || sect == -2) { ++bad; continue; }
                const std::string key = lower(trim(line.substr(0, eq)));
                if (key == "hide") {   // B24: a list of part names (frame glass propeller struts; space or comma separated; empty = none); unknown names are logged and ignored
                    unsigned m = 0;
                    std::string rest = lower(trim(line.substr(eq + 1))), tok;
                    for (char &ch : rest) if (ch == ',') ch = ' ';
                    std::istringstream ts(rest);
                    while (ts >> tok) {
                        const unsigned b = skyo_vr_hide_part_bit(tok.c_str());
                        if (b) m |= b; else std::fprintf(stderr, "[skyo-vr] dash ini: hide = ... unknown part name \"%s\" ignored (known: frame glass propeller struts)\n", tok.c_str());
                    }
                    if (sect >= 1000) std::fprintf(stderr, "[skyo-vr] dash ini: hide = ... in an [oldseat] section is ignored (use the plain [plane N] section)\n");
                    else if (sect != -2) dash_ini_.hide[sect] = m;
                    continue;
                }
                const float v = static_cast<float>(std::atof(trim(line.substr(eq + 1)).c_str()));
                std::size_t n = 0;
                const DashKey *k = dash_keys(&n);
                bool known = false;
                for (std::size_t i = 0; i < n; ++i) if (key == k[i].key) known = true;
                if (!known || !std::isfinite(v)) { ++bad; continue; }
                if (sect == -1) dash_ini_.def[key] = v; else dash_ini_.plane[sect][key] = v;
            }
            if (bad) std::fprintf(stderr, "[skyo-vr] dash ini: %d line(s) of %s ignored (unknown section / key / value)\n", bad, dash_path_.c_str());
        }
        for (int a = 0; a < 11; ++a) {   // B24: hand each aircraft's hide list to the bridge (the plane section, else the default section, else the built-in frame + glass for aircraft 0-7)
            const auto own = dash_planes_ ? dash_ini_.hide.find(a) : dash_ini_.hide.end();
            const auto def = dash_ini_.hide.find(-1);
            if (own != dash_ini_.hide.end()) skyo_vr_set_hide_parts(a, own->second, 1);
            else if (def != dash_ini_.hide.end()) skyo_vr_set_hide_parts(a, def->second, 1);
            else skyo_vr_set_hide_parts(a, a <= 7 ? 3u : 0u, 0);
        }
        dash_mtime_ = file_mtime(dash_path_);
        std::string pl;
        for (const auto &p : dash_ini_.plane) pl += " " + std::to_string(p.first) + "(" + std::to_string(p.second.size()) + " keys)";
        std::fprintf(stderr, "[skyo-vr] dash ini %s from %s: %zu default key(s) set, aircraft overrides:%s\n", first ? "loaded" : "RELOADED", dash_path_.c_str(), dash_ini_.def.size(), pl.empty() ? " none" : pl.c_str());
        dash_plane_logged_ = -2;   // log the panel numbers again
    }
    void create_dash() {
        dash_on_ = dash_enabled() && hud_.on;
        vstick_on_ = vstick_enabled();
        dash_depth_ = env_num("SKYO_VR_DASH_DEPTH", 0.0) != 0.0;
        dash_anymode_ = env_num("SKYO_VR_DASH_TEST_ANYMODE", 0.0) != 0.0;   // offline test only: any camera mode counts as first person
        dash_log_ = env_num("SKYO_VR_DASH_LOG", 0.0) != 0.0;
        pedal_flip_ = env_num("SKYO_VR_PEDAL_FLIP", 0.0) != 0.0;
        dash_planes_ = env_num("SKYO_VR_DASH_PLANES", 1.0) != 0.0;
        dash_world_ = env_num("SKYO_VR_DASH_WORLD", 1.0) != 0.0;
        std::fprintf(stderr, "[skyo-vr] SKYO_VR_DASH_PLANES=%d: %s | SKYO_VR_DASH_WORLD=%d: dash and controls %s\n", dash_planes_ ? 1 : 0, dash_planes_ ? "per-aircraft [plane N] sections of the dash ini" : "[plane N] sections IGNORED (one shared layout)", dash_world_ ? 1 : 0, dash_world_ ? "follow the live world size (numbers are for 1.25)" : "keep their size (old)");
        if (vstick_on_) std::fprintf(stderr, "[skyo-vr] pedals: %s (SKYO_VR_PEDAL_FLIP=1 = old toe-down)\n", pedal_flip_ ? "OLD toe-down, heel up (reversed)" : "toe up, face leaning back towards the pilot; right rudder = right pedal forward");
        if (!dash_enabled()) std::fprintf(stderr, "[skyo-vr] SKYO_VR_DASH=0: dash OFF, all HUD tiles stay on the HUD as before\n");
        else if (!hud_.on) std::fprintf(stderr, "[skyo-vr] SKYO_VR_DASH: dash OFF because the HUD is off (SKYO_VR_HUD=0)\n");
        if (!vstick_on_) std::fprintf(stderr, "[skyo-vr] SKYO_VR_VSTICK=0: virtual stick, throttle and pedals OFF\n");
        if (!dash_on_ && !vstick_on_) return;
        std::string dir;
        {
            const char *lp = env("SKYO_VR_HUD_LAYOUT_FILE");
            const std::string l = lp ? lp : "";
            const std::size_t sl = l.find_last_of("/\\");
            dir = sl == std::string::npos ? std::string() : l.substr(0, sl + 1);
        }
        const char *dp = env("SKYO_VR_DASH_FILE");
        dash_path_ = dp ? dp : dir + "skyo_vr_dash.ini";
        load_dash_ini(true);
        if (vstick_on_) {
            const std::vector<Vertex> verts = build_dash_controls(ctl_parts_);
            make_buffer(sizeof(Vertex) * verts.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, ctl_vb_, ctl_mem_, &ctl_ptr_);
            std::memcpy(ctl_ptr_, verts.data(), sizeof(Vertex) * verts.size());
            pipeline_for(8 | 16 | 32);
        }
        pipeline_for(1u << 3 | 1u << 5 | 1u << 10);
        dash_ready_ = true;
        if (dash_on_)
            std::fprintf(stderr, "[skyo-vr] SKYO_VR_DASH=1: dash ON | tiles speed, altitude, compass, throttle on a dashboard panel in first person%s | hidden from the HUD sphere then%s | layout file %s (SKYO_VR_DASH_FILE, hot-reloaded) | depth test vs the world %s (SKYO_VR_DASH_DEPTH)\n",
                         dash_anymode_ ? " (SKYO_VR_DASH_TEST_ANYMODE: ANY camera mode, offline test)" : "", sphere_layout_ ? "" : " | WARNING: SKYO_VR_HUD_LAYOUT is not sphere: with the single flat panel the dash does nothing", dash_path_.c_str(), dash_depth_ ? "ON" : "off");
        if (vstick_on_)
            std::fprintf(stderr, "[skyo-vr] SKYO_VR_VSTICK=1: virtual stick, throttle lever and rudder pedals ON | %zu vertices | first person in flight | follow the game's stick LX/LY (0x2843C0/D0), throttle (0x3765C0), rudder (0x3764D4) | read only\n", static_cast<std::size_t>(ctl_parts_[kPartPedal].first + ctl_parts_[kPartPedal].count));
        if (dash_log_) std::fprintf(stderr, "[skyo-vr] SKYO_VR_DASH_LOG=1: one line per second with the values the gauges show\n");
    }
    void poll_dash_ini() {
        const auto now = Clock::now();
        if (ms_between(dash_poll_, now) < 1000.0) return;
        dash_poll_ = now;
        const long long m = file_mtime(dash_path_);
        if (m != dash_mtime_ && m >= 0) load_dash_ini(false);
    }
    // once per display frame: decides what is shown (first person = camera mode 2, flight), refreshes the live values, logs changes
    void dash_frame() {
        dash_now_ = vstick_now_ = false;
        if (!dash_ready_) return;
        ++dash_frames_;
        poll_dash_ini();
        skyo_vr_get_dash(&dash_val_);
        {   // B21: which [plane] section applies: the old seat of the Shinden-Kai / F4U / Autogyro (SKYO_VR_SEAT_V2=0) has its own layout ([plane N oldseat]) or the defaults
            const int ac = dash_val_.aircraft;
            dash_sec_ = (ac == 4 || ac == 7 || ac == 8) && dash_val_.seat_kind != 2 ? 1000 + ac : ac;
        }
        const bool fp = mesh_ && !stale_ && mesh_->mode_valid && (mesh_->mode == 2 || dash_anymode_) && mesh_->fl_known && mesh_->fl && !sc_hide_cockpit();   // B131: no dash / stick in the scenes
        nocock_now_ = fp && dash_val_.valid && dash_val_.nocockpit;   // B67: UFOs: no controls, no dash (the tiles stay on the sphere)
        {   // B67: one line when the UFO rule starts or stops hiding the cockpit controls
            static int nc_last = -1;
            if (mesh_ && static_cast<int>(nocock_now_) != nc_last) { nc_last = nocock_now_; std::fprintf(stderr, "[skyo-vr] UFO first person: virtual stick, throttle, pedals and dash %s at field %llu (SKYO_VR_UFO_NOCOCKPIT=0 = as before); gauges on the HUD sphere\n", nocock_now_ ? "HIDDEN" : "allowed", static_cast<unsigned long long>(mesh_->field)); }
        }
        dash_now_ = dash_on_ && sphere_layout_ && fp && sphere_now() && !nocock_now_;
        vstick_now_ = vstick_on_ && fp && dash_val_.valid && !nocock_now_;
        if (dash_now_) ++dash_shown_;
        if (vstick_now_) ++vstick_shown_;
        const int st = (dash_now_ ? 1 : 0) | (vstick_now_ ? 2 : 0);
        if (st != dash_last_state_ && mesh_) {
            dash_last_state_ = st;
            std::fprintf(stderr, "[skyo-vr] dash %s, virtual stick %s at field %llu (camera mode %u, flight gate %s)\n", dash_now_ ? "SHOWN (tiles speed/altitude/compass/throttle moved off the sphere)" : "hidden (tiles on the sphere as before)",
                         vstick_now_ ? "SHOWN" : "hidden", static_cast<unsigned long long>(mesh_->field), mesh_->mode, mesh_->fl_known ? (mesh_->fl ? "flight" : "NOT flight") : "unknown");
        }
        if ((dash_now_ || vstick_now_) && dash_val_.aircraft != dash_plane_logged_) {
            dash_plane_logged_ = dash_val_.aircraft;
            const int a = dash_val_.aircraft, sec = dash_sec_;
            const auto own = dash_ini_.plane.find(sec);
            char secs[96];
            if (!dash_planes_) std::snprintf(secs, sizeof secs, "defaults (SKYO_VR_DASH_PLANES=0: sections ignored)");
            else if (own == dash_ini_.plane.end()) std::snprintf(secs, sizeof secs, "defaults (no [plane %d%s] section)", a, sec >= 1000 ? " oldseat" : "");
            else std::snprintf(secs, sizeof secs, "[plane %d%s] (%zu keys)", a, sec >= 1000 ? " oldseat" : "", own->second.size());
            std::fprintf(stderr, "[skyo-vr] dash: aircraft %d (%s) | seat %s z %+.2f y %+.2f (aircraft frame, m) | ini section %s | world size %.3f (dash x%.3f) | panel x %+.2f y %+.2f z %+.2f m from the seated eye, tilt %.0f deg, scale %.2f | stick pivot (%+.2f %+.2f %+.2f) throttle pivot (%+.2f %+.2f %+.2f) pedals %s (+-%.2f %+.2f %+.2f) ctl_scale %.2f\n",
                         a, dash_plane_name(a), dash_val_.seat_kind == 2 ? "v2 table" : dash_val_.seat_kind == 1 ? "OLD table (SKYO_VR_SEAT_V2=0)" : "OLD single seat", static_cast<double>(dash_val_.seat_z), static_cast<double>(dash_val_.seat_y), secs, static_cast<double>(world_scale()), static_cast<double>(dash_world_k()),
                         dash_get(sec, "x"), dash_get(sec, "y"), dash_get(sec, "z"), dash_get(sec, "tilt"), dash_get(sec, "scale"), dash_get(sec, "stick_x"), dash_get(sec, "stick_y"), dash_get(sec, "stick_z"), dash_get(sec, "thr_x"), dash_get(sec, "thr_y"), dash_get(sec, "thr_z"),
                         dash_get(sec, "ped_on") != 0.0f ? "ON" : "OFF", dash_get(sec, "ped_x"), dash_get(sec, "ped_y"), dash_get(sec, "ped_z"), dash_get(sec, "ctl_scale"));
        }
    }
    void print_dash_stats() {
        if (!dash_ready_) return;
        if (dash_log_) {
            const SkyoVrDash &d = dash_val_;
            std::fprintf(stderr, "[skyo-vr]   dash values: aircraft %d | speed %.1f km/h = %.1f kt | altitude %.1f m = %.0f ft | throttle %.1f %% | heading %.1f deg (game axes, north not verified) pitch %+.1f | fuel %.1f %% | stick LX %d LY %d | rudder %d | dash shown %llu, stick shown %llu of %llu display frames\n", d.aircraft,
                         static_cast<double>(d.speed_kmh), static_cast<double>(d.speed_kmh) / 1.852, static_cast<double>(d.alt_m), static_cast<double>(d.alt_m) * 3.28084, static_cast<double>(d.throttle), static_cast<double>(d.heading_deg < 0 ? d.heading_deg + 360.0f : d.heading_deg),
                         static_cast<double>(d.pitch_deg), static_cast<double>(d.fuel), d.stick_x, d.stick_y, d.rudder, static_cast<unsigned long long>(dash_shown_), static_cast<unsigned long long>(vstick_shown_), static_cast<unsigned long long>(dash_frames_));
        }
        dash_shown_ = vstick_shown_ = dash_frames_ = 0;
    }
    // the dashboard panel frame (the eye is the seat; the stick's move of the eye along the view direction is taken out, as for the placeholder cockpit)
    // B21: the numbers of the ini are for world size 1.25; the aircraft is drawn world_scale x its model, so the whole dash (panel, tiles, stick, lever, pedals: everything in the seated-eye frame) is scaled about the eye by world_scale / 1.25 (the trim translations are already in real metres)
    float dash_world_k() const { return dash_world_ ? std::fmax(0.2f, std::fmin(8.0f, world_scale() / 1.25f)) : 1.0f; }
    Mat4 dash_base(bool newest_lock = false) const { const float k = dash_world_k(); return mul(panel_base_, mul(newest_lock ? lock4() : lock_shown(), mul(translation(0.0f, mesh_ ? -(mesh_->eye_up_m - mesh_->seat_up_m) : 0.0f, mesh_ ? mesh_->eye_fwd_m - mesh_->seat_fwd_m : 0.0f), scale_xyz(k, k, k)))); }   // B25: the dash and the controls follow the plane (lock4); B12: and the camera trim up/down (eye raised by u: the controls sit u lower in the eye frame)   // B11: the seated eye is the frame (SKYO_VR_CTL_SEAT=0: the old frame, the stock eye)
    Mat4 dash_tile_model(const Gauge &g, int plane) const {
        const float d2r = 3.14159265358979f / 180.0f, px = 0.0005f * dash_get(plane, "scale");
        const std::string n = g.name;
        Mat4 m = mul(dash_base(), translation(dash_get(plane, "x"), dash_get(plane, "y"), -dash_get(plane, "z")));
        m = mul(m, rot_x(-dash_get(plane, "tilt") * d2r));
        m = mul(m, translation(dash_get(plane, n + "_x"), dash_get(plane, n + "_y"), 0.0f));
        m = mul(m, translation((g.mr - g.ml) * 0.5f * px, -(g.mb - g.mt) * 0.5f * px, 0.0f));   // B22: extended rectangle (the compass pointer): the original rectangle stays where it was
        return mul(m, scale_xyz((g.x1 - g.x0 + g.ml + g.mr) * px, (g.y1 - g.y0 + g.mt + g.mb) * px, 1.0f));
    }
    void ctl_draw(int e, int part, const Mat4 &model) {
        const Mat4 vp = mul(hud_eye_vp_[e], mul(dash_base(), model));
        PushConstants pc{};
        std::memcpy(pc.vp, vp.m, sizeof pc.vp);
        pc.q[0] = srgb_ ? 1.0f : 0.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, ctl_parts_[part].count, 1, ctl_parts_[part].first, 0);
    }
    void record_dash_eye(int e) {
        if (!dash_now_ && !vstick_now_) return;
        if (!dash_depth_) {   // the dash and the stick over the world, sorted among themselves: clear the depth (reversed Z: 0 = far)
            VkClearAttachment ca{};
            ca.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT, ca.clearValue.depthStencil = {0.0f, 0};
            const VkClearRect cr{{{0, 0}, {rw_, rh_}}, 0, 1};
            vkCmdClearAttachments(cmd_, 1, &ca, 1, &cr);
        }
        const float d2r = 3.14159265358979f / 180.0f;
        const int a = dash_sec_;   // B21: the ini section (aircraft number, or 1000 + N for the old seat)
        if (vstick_now_) {
            const VkDeviceSize zero = 0;
            vkCmdBindVertexBuffers(cmd_, 0, 1, &ctl_vb_, &zero);
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(8 | 16 | 32));
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
            const float cs = dash_get(a, "ctl_scale");
            const Mat4 s = scale_xyz(cs, cs, cs);
            // stick: LX + = right (top leans right), LY + = back (top leans towards the pilot = +z)
            const Mat4 sp = translation(dash_get(a, "stick_x"), dash_get(a, "stick_y"), -dash_get(a, "stick_z"));
            const Mat4 lean = mul(rot_z(-static_cast<float>(dash_val_.stick_x) / 90.0f * dash_get(a, "stick_roll") * d2r), rot_x(static_cast<float>(dash_val_.stick_y) / 90.0f * dash_get(a, "stick_pitch") * d2r));
            ctl_draw(e, kPartBoot, mul(sp, s));
            ctl_draw(e, kPartStick, mul(sp, mul(lean, s)));
            // throttle: 0 = lever back (+arc), 100 = forward (-arc)
            const Mat4 tp = translation(dash_get(a, "thr_x"), dash_get(a, "thr_y"), -dash_get(a, "thr_z"));
            const float tt = std::fmax(0.0f, std::fmin(100.0f, dash_val_.throttle));
            ctl_draw(e, kPartThrBase, mul(tp, s));
            ctl_draw(e, kPartThrLever, mul(tp, mul(rot_x((0.5f - tt / 100.0f) * 2.0f * dash_get(a, "thr_arc") * d2r), s)));
            // pedals: rudder + (right) pushes the right pedal forward
            const float r = static_cast<float>(dash_val_.rudder) / 90.0f * dash_get(a, "ped_travel");
            const Mat4 tilt = rot_x(pedal_flip_ ? -20.0f * d2r : 20.0f * d2r);   // B11: toe up (the face leans back towards the pilot); SKYO_VR_PEDAL_FLIP=1 = the old toe-down
            for (int side = -1; side <= 1; side += 2)
                if (dash_get(a, "ped_on") != 0.0f) ctl_draw(e, kPartPedal, mul(translation(static_cast<float>(side) * dash_get(a, "ped_x"), dash_get(a, "ped_y"), -dash_get(a, "ped_z") - static_cast<float>(side) * r), mul(tilt, s)));
        }
        if (dash_now_) {
            const VkDeviceSize zero = 0;
            vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 3 | 1u << 5 | 1u << 10));
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &panel_set_, 0, nullptr);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
            for (std::size_t i = 0; i < gauges_.size() && i < static_cast<std::size_t>(kMaxGauges); ++i) {
                if (!gauges_[i].on || skyo::hudcfg::hide_all() || !dash_tile(gauges_[i].name)) continue;
                if (tiles_valid_ && i < tile_set_.size()) vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &tile_set_[i], 0, nullptr);   // B22: this tile's own picture
                PushConstants pc{};
                const Mat4 vp = mul(hud_eye_vp_[e], dash_tile_model(gauges_[i], a));
                std::memcpy(pc.vp, vp.m, sizeof pc.vp);
                pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
                vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                vkCmdDraw(cmd_, 6, 1, 9 + 6 * static_cast<std::uint32_t>(i), 0);
            }
        }
    }

    void read_hud_cfg() {
        hud_.on = hud_enabled();
        kPanelW = 1280u * static_cast<std::uint32_t>(hud_panel_scale()), kPanelH = 896u * static_cast<std::uint32_t>(hud_panel_scale());
        if (const char *v = env("SKYO_VR_HUD_TARGET")) hud_.quad = std::strcmp(v, "eyes") != 0;
        hud_.dist = static_cast<float>(env_num("SKYO_VR_HUD_DIST", 1.8));
        hud_.size = static_cast<float>(env_num("SKYO_VR_HUD_SIZE", 1.8));
        hud_.y = static_cast<float>(env_num("SKYO_VR_HUD_Y", 0.0));
        if (const char *v = env("SKYO_VR_HUD_LOCK")) hud_.seat = std::strcmp(v, "head") != 0;
        if (const char *v = env("SKYO_VR_HUD_ALPHA")) hud_.premul = std::strcmp(v, "straight") != 0;
        if (!(hud_.dist > 0.2f)) hud_.dist = 1.8f;
        if (!(hud_.size > 0.05f)) hud_.size = 1.8f;
    }

    // B22: one colour picture + framebuffer + descriptor set per gauge tile (the depth image of the panel is shared: every pass clears it first)
    void create_tile_images() {
        if (!sphere_layout_ || !tile_owner() || !hud_.on) {
            if (hud_.on) std::fprintf(stderr, "[skyo-vr] TILE_OWNER: OFF (%s): every tile shows whatever of the one shared panel picture lies in its rectangle\n", tile_owner() ? "panel layout" : "SKYO_VR_TILE_OWNER=0");
            return;
        }
        tile_extra_ = flat_ && skyo::opt::pause_ours_on() ? 1 : 0;   // B78 (SKYO_PAUSE_OURS): one more picture, at the end: the menu pictures and the game's pause UI (so that the held flight HUD's remainder picture is not overwritten)
        const std::size_t n = std::min<std::size_t>(gauges_.size(), static_cast<std::size_t>(kMaxGauges)) + (flat_ ? 1 : 0) + tile_extra_;   // flat: one more picture, the "remainder": the prims no tile owns (owner 255)
        tile_img_.assign(n, VK_NULL_HANDLE), tile_mem_.assign(n, VK_NULL_HANDLE), tile_view_.assign(n, VK_NULL_HANDLE), tile_sview_.assign(n, VK_NULL_HANDLE), tile_fb_.assign(n, VK_NULL_HANDLE), tile_set_.assign(n, VK_NULL_HANDLE);
        tile_mips_ = 1;
        if (hud_panel_scale() > 1 && env_num("SKYO_VR_HUD_PANEL_MIPS", 1.0) != 0.0) { std::uint32_t m = 1; while ((std::max(kPanelW, kPanelH) >> m) > 0) ++m; tile_mips_ = m; }   // HUD2: the tile pictures are minified in the eyes: a mip chain (made after each tile's pass) keeps them calm
        for (std::size_t i = 0; i < n; ++i) {
            make_image(kPanelW, kPanelH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (tile_mips_ > 1 ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0u), VK_IMAGE_ASPECT_COLOR_BIT, tile_img_[i], tile_mem_[i], tile_view_[i], tile_mips_);
            tile_sview_[i] = tile_view_[i];
            if (tile_mips_ > 1) {
                VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                vi.image = tile_img_[i], vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = VK_FORMAT_R8G8B8A8_UNORM, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tile_mips_, 0, 1};
                vk_check(vkCreateImageView(dev_, &vi, nullptr, &tile_sview_[i]), "vkCreateImageView(tile mips)");
            }
            const VkImageView at[2] = {tile_view_[i], panel_depth_view_};
            VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fi.renderPass = panel_rp_, fi.attachmentCount = 2, fi.pAttachments = at, fi.width = kPanelW, fi.height = kPanelH, fi.layers = 1;
            vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &tile_fb_[i]), "vkCreateFramebuffer(tile)");
            tile_set_[i] = alloc_tex_set();
            VkDescriptorImageInfo di{VK_NULL_HANDLE, tile_sview_[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = tile_set_[i], w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
            vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        }
        if (banner_whole() && banner_tile()) create_banner_image();
        std::fprintf(stderr, "[skyo-vr] TILE_OWNER: ON: %zu tile pictures of %ux%u, %u mip level(s) (SKYO_VR_TILE_OWNER=0 = the shared panel picture as before B22; SKYO_VR_HUD_PANEL_MIPS=0 = no mips)\n", n, kPanelW, kPanelH, tile_mips_);
    }
    void create_banner_image() {   // B154
        const std::uint32_t w = 2 * kPanelW;
        make_image(w, kPanelH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | (tile_mips_ > 1 ? VK_IMAGE_USAGE_TRANSFER_DST_BIT : 0u), VK_IMAGE_ASPECT_COLOR_BIT, banner_img_, banner_mem_, banner_view_, tile_mips_);
        banner_sview_ = banner_view_;
        if (tile_mips_ > 1) {
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = banner_img_, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = VK_FORMAT_R8G8B8A8_UNORM, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, tile_mips_, 0, 1};
            vk_check(vkCreateImageView(dev_, &vi, nullptr, &banner_sview_), "vkCreateImageView(banner mips)");
        }
        make_image(w, kPanelH, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, banner_depth_img_, banner_depth_mem_, banner_depth_view_);
        const VkImageView at[2] = {banner_view_, banner_depth_view_};
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = panel_rp_, fi.attachmentCount = 2, fi.pAttachments = at, fi.width = w, fi.height = kPanelH, fi.layers = 1;
        vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &banner_fb_), "vkCreateFramebuffer(banner)");
        banner_set_ = alloc_tex_set();
        VkDescriptorImageInfo di{VK_NULL_HANDLE, banner_sview_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet ws{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        ws.dstSet = banner_set_, ws.descriptorCount = 1, ws.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, ws.pImageInfo = &di;
        vkUpdateDescriptorSets(dev_, 1, &ws, 0, nullptr);
    }
    void create_hud() {
        read_hud_cfg();
        if (!hud_.on) {
            std::fprintf(stderr, "[skyo-vr] HUD panel: OFF (SKYO_VR_HUD=0): the all-views behaviour, no panel\n");
            return;
        }
        // panel render pass: colour (UNORM: the GS blends in gamma space) + depth (the flat picture of menus uses the GS depth test)
        {
            VkAttachmentDescription c{};
            c.format = VK_FORMAT_R8G8B8A8_UNORM, c.samples = VK_SAMPLE_COUNT_1_BIT;
            c.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, c.storeOp = VK_ATTACHMENT_STORE_OP_STORE, c.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, c.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            c.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED, c.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            VkAttachmentDescription d = c;
            d.format = VK_FORMAT_D32_SFLOAT, d.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE, d.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            const VkAttachmentDescription att[2] = {c, d};
            const VkAttachmentReference cref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, dref{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
            VkSubpassDescription sub{};
            sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, sub.colorAttachmentCount = 1, sub.pColorAttachments = &cref, sub.pDepthStencilAttachment = &dref;
            VkSubpassDependency dep[2] = {};
            dep[0].srcSubpass = VK_SUBPASS_EXTERNAL, dep[0].dstSubpass = 0;
            dep[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            dep[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            dep[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            dep[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            dep[1].srcSubpass = 0, dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
            dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, dep[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT;
            dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT;
            VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
            ri.attachmentCount = 2, ri.pAttachments = att, ri.subpassCount = 1, ri.pSubpasses = &sub, ri.dependencyCount = 2, ri.pDependencies = dep;
            vk_check(vkCreateRenderPass(dev_, &ri, nullptr, &panel_rp_), "vkCreateRenderPass(panel)");
        }
        make_image(kPanelW, kPanelH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                   panel_img_, panel_mem_, panel_view_);
        make_image(kPanelW, kPanelH, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT, panel_depth_img_, panel_depth_mem_, panel_depth_view_);
        {
            const VkImageView at[2] = {panel_view_, panel_depth_view_};
            VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fi.renderPass = panel_rp_, fi.attachmentCount = 2, fi.pAttachments = at, fi.width = kPanelW, fi.height = kPanelH, fi.layers = 1;
            vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &panel_fb_), "vkCreateFramebuffer(panel)");
        }
        panel_set_ = alloc_tex_set();
        {
            VkDescriptorImageInfo di{VK_NULL_HANDLE, panel_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = panel_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
            vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        }
        // overlay vertices: [0..2] a full-screen NDC triangle, [3..8] the unit quad (x right, y up, facing +z)
        make_buffer(sizeof(Vertex) * 128, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, ov_vb_, ov_mem_, reinterpret_cast<void **>(&ov_ptr_));
        {
            Vertex ov[9] = {};
            const float tri[3][4] = {{-1, -1, 0, 0}, {3, -1, 2, 0}, {-1, 3, 0, 2}};
            for (int i = 0; i < 3; ++i) ov[i].x = tri[i][0], ov[i].y = tri[i][1], ov[i].u = tri[i][2], ov[i].v = tri[i][3];
            const float q[6][4] = {{-0.5f, 0.5f, 0, 0}, {0.5f, 0.5f, 1, 0}, {-0.5f, -0.5f, 0, 1}, {0.5f, 0.5f, 1, 0}, {0.5f, -0.5f, 1, 1}, {-0.5f, -0.5f, 0, 1}};
            for (int i = 0; i < 6; ++i) ov[3 + i].x = q[i][0], ov[3 + i].y = q[i][1], ov[3 + i].u = q[i][2], ov[3 + i].v = q[i][3];
            for (Vertex &v : ov) v.rgba = 0xFFFFFFFFu, v.fog = 1.0f;
            std::memcpy(ov_ptr_, ov, sizeof ov);
        }
        std::fprintf(stderr, "[skyo-hud] HUD2: SKYO_VR_HUD_CLIP %s | SKYO_VR_HUD_MISSION %s (tiles 'mission', 'checkpoint', 'other', the trick-letter group) | SKYO_VR_HUD_PANEL_SCALE %d = panel image and tile pictures %ux%u (1 = 1280x896)\n", hud_clip() ? "ON (prims cut at the game's GS scissor)" : "off", hud_mission() ? "ON" : "off", hud_panel_scale(), kPanelW, kPanelH);
        create_sphere();
        create_tile_images();
        if (banner_fb_) std::fprintf(stderr, "[skyo-vr] SKYO_BANNER_WHOLE=1: ON: the level-start banner has its own picture %ux%u (field x -320..960), %.0f MB with its depth and mips (0 = cut at the warning tile as before)\n", 2 * kPanelW, kPanelH, 2.0 * kPanelW * kPanelH * 4.0 * (tile_mips_ > 1 ? 7.0 / 3.0 : 2.0) / 1048576.0);
        else std::fprintf(stderr, "[skyo-vr] SKYO_BANNER_WHOLE=%d: OFF: %s\n", banner_whole() ? 1 : 0, banner_whole() ? "needs the sphere layout, SKYO_VR_TILE_OWNER and SKYO_VR_BANNER_TILE" : "the banner is cut at the warning tile as before");
        pzv_create();   // B79: the VR pause UI picture
        if (offscreen_) make_buffer(static_cast<VkDeviceSize>(kPanelW) * kPanelH * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, panel_rb_, panel_rb_mem_, reinterpret_cast<void **>(&panel_rb_ptr_));
        if (!offscreen_ && hud_.quad) create_hud_quad();
        for (std::uint32_t blend = 0; blend <= 4; ++blend)   // the likely pipelines now, not as hitches in the first frames
            for (std::uint32_t dt = 0; dt < 2; ++dt)
                for (std::uint32_t dw = 0; dw < 2; ++dw) pipeline_for(blend | dt << 3 | dw << 4 | 1u << 5 | 1u << 8);
        pipeline_for(2 | 1u << 5 | 1u << 9), pipeline_for(3 | 1u << 5 | 1u << 9), pipeline_for(0 | 1u << 8), pipeline_for(1u << 5 | 1u << 10);
        if (!offscreen_ && hud_.quad) pipeline_for(1u << 5 | 1u << 11);
        std::fprintf(stderr, "[skyo-vr] HUD panel: ON (SKYO_VR_HUD=0 turns it off) | target %s (SKYO_VR_HUD_TARGET=eyes (default since B123) | quad (the XR quad layer, as B122))%s | %.2f m wide (SKYO_VR_HUD_SIZE), %.2f m away (SKYO_VR_HUD_DIST), %.2f m above the head (SKYO_VR_HUD_Y), locked to the %s (SKYO_VR_HUD_LOCK=seat|head), alpha %s (SKYO_VR_HUD_ALPHA=premul|straight) | panel image %ux%u\n",
                     hud_.quad ? "XR quad layer" : "drawn into each eye", offscreen_ && hud_.quad ? " (offscreen: the quad layer is not drawn, only dumped as panel_<field>.ppm)" : "", hud_.size, hud_.dist, hud_.y,
                     hud_.seat ? "seat (the recentre pose)" : "head", hud_.premul ? "premultiplied" : "straight", kPanelW, kPanelH);
    }

    void create_hud_quad() {   // the quad layer's own swapchain, same (sRGB) format as the eyes, and a render pass to write the panel image into it
        VkAttachmentDescription c{};
        c.format = format_, c.samples = VK_SAMPLE_COUNT_1_BIT, c.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, c.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        c.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, c.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        c.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED, c.finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        const VkAttachmentReference cref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, sub.colorAttachmentCount = 1, sub.pColorAttachments = &cref;
        VkSubpassDependency dep{};
        dep.srcSubpass = VK_SUBPASS_EXTERNAL, dep.dstSubpass = 0;
        dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, dep.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, dep.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ri.attachmentCount = 1, ri.pAttachments = &c, ri.subpassCount = 1, ri.pSubpasses = &sub, ri.dependencyCount = 1, ri.pDependencies = &dep;
        vk_check(vkCreateRenderPass(dev_, &ri, nullptr, &quad_rp_), "vkCreateRenderPass(quad)");
        XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT, sc.format = format_, sc.sampleCount = 1, sc.width = kPanelW, sc.height = kPanelH, sc.faceCount = 1, sc.arraySize = 1, sc.mipCount = 1;
        if (XR_FAILED(xrCreateSwapchain(session_, &sc, &quad_sc_))) fail("xrCreateSwapchain(HUD quad)");
        std::uint32_t cnt = 0;
        xrEnumerateSwapchainImages(quad_sc_, 0, &cnt, nullptr);
        std::vector<XrSwapchainImageVulkan2KHR> imgs(cnt, {XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR});
        xrEnumerateSwapchainImages(quad_sc_, cnt, &cnt, reinterpret_cast<XrSwapchainImageBaseHeader *>(imgs.data()));
        for (const auto &im : imgs) {
            quad_images_.push_back(im.image);
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = im.image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = format_, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VkImageView v;
            vk_check(vkCreateImageView(dev_, &vi, nullptr, &v), "vkCreateImageView(quad)");
            VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
            fi.renderPass = quad_rp_, fi.attachmentCount = 1, fi.pAttachments = &v, fi.width = kPanelW, fi.height = kPanelH, fi.layers = 1;
            VkFramebuffer fb;
            vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &fb), "vkCreateFramebuffer(quad)");
            quad_fbs_.push_back(fb);
        }
        std::fprintf(stderr, "[skyo-vr] HUD quad layer swapchain: %ux%u, format %d, %zu images\n", kPanelW, kPanelH, int(format_), quad_images_.size());
    }

    bool panel_active() const { return hud_.on && mesh_ && mesh_->hud && panel_ready_ && !stale_ && (!ovl_menu_open() || hud_edit_now()) && !pzv_board_up() && !sc_hide_hud(); }   // B116: HUD page EDIT mode: the menu board is hidden and the HUD shows   // (B69: the PC OPTIONS menu replaces the HUD while it is open)

    void push_draw(const DrawKey &k, std::uint32_t kind_bits, PushConstants &pc, std::uint32_t &cur_pipe, std::uint32_t &cur_smp, VkDescriptorSet &cur_set, bool panel_draw) {
        const std::uint32_t pk = k.blend | (std::uint32_t(k.depth_test) << 3) | (std::uint32_t(k.depth_write) << 4) | (std::uint32_t(k.color_write) << 5) | kind_bits;
        if (pk != cur_pipe) {
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(pk));
            cur_pipe = pk;
        }
        VkDescriptorSet set = white_.set;
        float tus = 1.0f, tvs = 1.0f;
        bool tpk = false;
        if (k.tme) {
            auto it = tex_find(k.tex);
            if (it != tex_.end()) {
                set = it->second.set;
                tpk = tp_.pick(it->second, set, tus, tvs, k.filter == 0);
                if (panel_draw && k.pad && !size_logged_) {   // the FST UVs were divided by 2^TW x 2^TH: the uploaded texture must be that size
                    const GpuTex &t = it->second;
                    if (t.w != (1u << (k.pad & 15)) || t.h != (1u << (k.pad >> 4))) {
                        size_logged_ = true;
                        std::fprintf(stderr, "[skyo-vr] HUD: texture size mismatch (logged once): TEX0 says %ux%u, the uploaded texture is %ux%u\n", 1u << (k.pad & 15), 1u << (k.pad >> 4), t.w, t.h);
                    }
                }
            } else {
                tex_miss_draw(k.tex);
            }
        }
        if (set != cur_set) {
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set, 0, nullptr);
            cur_set = set;
        }
        const std::uint32_t si = std::uint32_t(k.filter) * 4 + std::uint32_t(k.wrap_u) * 2 + k.wrap_v;
        if (si != cur_smp) {
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[si], 0, nullptr);
            cur_smp = si;
        }
        pc.p[0] = std::uint32_t(k.tme) | std::uint32_t(k.tfx) << 1 | std::uint32_t(k.tcc) << 3 | std::uint32_t(k.fge) << 4 | std::uint32_t(k.ate) << 5 | std::uint32_t(k.atst) << 6 |
                  std::uint32_t(k.aref) << 9 | std::uint32_t(k.alpha_mode) << 17 | (panel_draw && !k.blend ? 1u << 18 : 0u) | (tpk ? 1u << 23 : 0u);
        pc.p[1] = k.fogcol;
        pc.p[2] = tus != 1.0f ? texpack::float_bits(tus) : 0u, pc.p[3] = tvs != 1.0f ? texpack::float_bits(tvs) : 0u;
        pc.q[1] = static_cast<float>(k.alpha_fix) / 128.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
    }

    // The game's fade over the world in an eye (additive / subtractive full-screen colour; approximate: added in linear light in an sRGB eye image).
    void record_fade_eye(const std::vector<Draw> *list = nullptr) {   // list: the sun path's copy (vertices in sun_vb_)
        if (!mesh_ || mesh_->fade.empty()) return;
        PushConstants pc{};
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[2] = 2.0f;
        std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        for (const Draw &d : (list ? *list : mesh_->fade)) {
            push_draw(d.key, 0, pc, cur_pipe, cur_smp, cur_set, false);
            vkCmdDraw(cmd_, d.count, 1, d.first, 0);
        }
    }

    // HUD2: the mip chain of a tile picture (level 0 was just drawn by the render pass and is SHADER_READ_ONLY); a linear blit chain, then every level SHADER_READ_ONLY again
    void make_tile_mips(std::size_t i) { make_mips(tile_img_[i], kPanelW, kPanelH); }
    void make_mips(VkImage img, std::uint32_t iw, std::uint32_t ih) {
        const std::uint32_t n = tile_mips_;
        auto bar = [&](std::uint32_t base, std::uint32_t cnt, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.oldLayout = from, b.newLayout = to, b.srcAccessMask = sa, b.dstAccessMask = da, b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, base, cnt, 0, 1};
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        };
        bar(0, 1, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
        bar(1, n - 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        std::int32_t w = static_cast<std::int32_t>(iw), h = static_cast<std::int32_t>(ih);
        for (std::uint32_t l = 1; l < n; ++l) {
            const std::int32_t nw = std::max(1, w / 2), nh = std::max(1, h / 2);
            VkImageBlit bl{};
            bl.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l - 1, 0, 1}, bl.srcOffsets[1] = {w, h, 1};
            bl.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, bl.dstOffsets[1] = {nw, nh, 1};
            vkCmdBlitImage(cmd_, img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bl, VK_FILTER_LINEAR);
            if (l + 1 < n) bar(l, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT);
            w = nw, h = nh;
        }
        bar(0, n - 1, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT);
        bar(n - 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
    }
    // HUD2 (SKYO_VR_HUD_CLIP): one panel draw, cut at the GS scissor of its prims (Draw::sc, field px; the whole field when the switch is off), inside `base` (the pass's own clip, e.g. the banner's tile rectangle)
    void panel_draw(const Draw &d, PushConstants &pc, std::uint32_t &cur_pipe, std::uint32_t &cur_smp, VkDescriptorSet &cur_set, VkRect2D &cur_sc, const VkRect2D &base) {
        VkRect2D r = base;
        if (d.sc[0] != 0 || d.sc[1] != 0 || d.sc[2] != 640 || d.sc[3] != 224) {
            const std::int32_t sx = static_cast<std::int32_t>(kPanelW / 640u), sy = static_cast<std::int32_t>(kPanelH / 224u);
            const std::int32_t x0 = std::max<std::int32_t>(base.offset.x, d.sc[0] * sx), y0 = std::max<std::int32_t>(base.offset.y, d.sc[1] * sy);
            const std::int32_t x1 = std::min<std::int32_t>(base.offset.x + static_cast<std::int32_t>(base.extent.width), d.sc[2] * sx), y1 = std::min<std::int32_t>(base.offset.y + static_cast<std::int32_t>(base.extent.height), d.sc[3] * sy);
            r.offset = {x0, y0};
            r.extent = {static_cast<std::uint32_t>(std::max<std::int32_t>(0, x1 - x0)), static_cast<std::uint32_t>(std::max<std::int32_t>(0, y1 - y0))};
        }
        if (std::memcmp(&r, &cur_sc, sizeof r) != 0) { vkCmdSetScissor(cmd_, 0, 1, &r); cur_sc = r; }
        push_draw(d.key, 1u << 8, pc, cur_pipe, cur_smp, cur_set, true);
        vkCmdDraw(cmd_, d.count, 1, d.first, 0);
    }
    static bool new_tile(const char *n) { return !std::strcmp(n, "mission") || !std::strcmp(n, "checkpoint") || !std::strcmp(n, "other"); }

    // B154: the banner's picture: the remapped copies only, no GS scissor (the field's 0..640 would cut it again), then the game's fade over its coverage as in the tiles
    void record_banner_picture(VkRenderPassBeginInfo bi, VkBuffer vb) {
        const std::uint32_t w = 2 * kPanelW;
        bi.framebuffer = banner_fb_, bi.renderArea.extent = {w, kPanelH};
        vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport vp{0, 0, float(w), float(kPanelH), 0, 1};
        const VkRect2D sc{{0, 0}, {w, kPanelH}};
        vkCmdSetViewport(cmd_, 0, 1, &vp);
        vkCmdSetScissor(cmd_, 0, 1, &sc);
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb, &zero);
        PushConstants pc{};
        pc.q[0] = 0.0f, pc.q[2] = 1.0f;
        std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        for (const Draw &d : mesh_->banner_wide) {
            push_draw(d.key, 1u << 8, pc, cur_pipe, cur_smp, cur_set, true);
            vkCmdDraw(cmd_, d.count, 1, d.first, 0);
        }
        pc = PushConstants{};
        pc.q[0] = 0.0f, pc.q[2] = 2.0f;
        cur_pipe = ~0u, cur_smp = ~0u, cur_set = VK_NULL_HANDLE;
        for (const Draw &d : mesh_->fade) {
            push_draw(d.key, 1u << 9, pc, cur_pipe, cur_smp, cur_set, false);
            vkCmdDraw(cmd_, d.count, 1, d.first, 0);
        }
        vkCmdEndRenderPass(cmd_);
        if (tile_mips_ > 1) make_mips(banner_img_, w, kPanelH);
        banner_valid_ = true;
        static bool once = false;
        if (!once) { once = true; std::fprintf(stderr, "[skyo-vr] BANNER_WHOLE: field %llu: first banner drawn into its own picture (%zu draws), placed with the warning tile (SKYO_BANNER_WHOLE=0 = as before)\n", static_cast<unsigned long long>(mesh_->field), mesh_->banner_wide.size()); }
    }
    // The panel: the HUD prims (or the whole flat picture) into the panel image; with `dump` the image is copied to the read-back buffer.
    void record_panel(bool dump) {
        if (!hud_.on || !mesh_ || !mesh_->hud) return;
        ovl_prepare();   // B69: the hint
        const auto t0 = Clock::now();
        if (panel_qp_) { vkCmdResetQueryPool(cmd_, panel_qp_, 0, 2); vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, panel_qp_, 0); }
        dyn_mark(0, true);   // B178
        VkClearValue cv[2] = {};
        cv[0].color = {{0.0f, 0.0f, 0.0f, 0.0f}};
        cv[1].depthStencil = {0.0f, 0};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = panel_rp_, bi.framebuffer = panel_fb_, bi.renderArea.extent = {kPanelW, kPanelH}, bi.clearValueCount = 2, bi.pClearValues = cv;
        vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport vp{0, 0, float(kPanelW), float(kPanelH), 0, 1};
        const VkRect2D sc{{0, 0}, {kPanelW, kPanelH}};
        vkCmdSetViewport(cmd_, 0, 1, &vp);
        vkCmdSetScissor(cmd_, 0, 1, &sc);
        if (!mesh_->verts.empty()) {
            const VkDeviceSize zero = 0;
            vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
            {
                PushConstants pc{};
                pc.q[0] = 0.0f, pc.q[2] = 1.0f;   // gamma-space output, panel vertex mode
                std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
                VkDescriptorSet cur_set = VK_NULL_HANDLE;
                VkRect2D cur_sc = sc;
                for (const Draw &d : pz_ui_only_ ? mesh_->pause_ui : mesh_->panel) panel_draw(d, pc, cur_pipe, cur_smp, cur_set, cur_sc, sc);   // B78: pz_ui_only_ = the game's pause UI only
                for (const Draw &d : mesh_->popup) panel_draw(d, pc, cur_pipe, cur_smp, cur_set, cur_sc, sc);   // B18: the pop-up prims (kept apart from the gauge prims; they lie in no gauge tile), into the panel image like the rest
                if (!mesh_->banner.empty()) {   // B16: the level-start banner: on the sphere layout only inside the warning tile's rectangle (so its wipe does not show in the other tiles); the flat panel shows it whole
                    VkRect2D bs = sc;
                    if (sphere_layout_ && !fullscreen_now())   // (B17: the flat full-screen layer shows the banner strips whole too)
                        for (const Gauge &g : gauges_)
                            if (!std::strcmp(g.name, "warning")) {
                                bs.offset = {static_cast<std::int32_t>(g.x0 * kPanelW / 960.0f), static_cast<std::int32_t>(g.y0 * kPanelH / 672.0f)};
                                bs.extent = {static_cast<std::uint32_t>((g.x1 - g.x0) * kPanelW / 960.0f), static_cast<std::uint32_t>((g.y1 - g.y0) * kPanelH / 672.0f)};
                            }
                    vkCmdSetScissor(cmd_, 0, 1, &bs);
                    cur_sc = bs;
                    for (const Draw &d : mesh_->banner) panel_draw(d, pc, cur_pipe, cur_smp, cur_set, cur_sc, bs);
                    vkCmdSetScissor(cmd_, 0, 1, &sc);
                    static bool once = false;
                    if (!once) { once = true; std::fprintf(stderr, "[skyo-vr] BANNER_TILE: field %llu: %u banner prims (%zu draws) kept apart from the gauge prims; %s (SKYO_VR_BANNER_TILE=0 = as before B16)\n", static_cast<unsigned long long>(mesh_->field), mesh_->st.banner_prims, mesh_->banner.size(), sphere_layout_ ? "drawn clipped to the warning tile rectangle" : "drawn whole on the flat panel"); }
                }
            }
            {
                vkCmdSetScissor(cmd_, 0, 1, &sc);   // HUD2: the panel draws above may have left a smaller scissor set
                PushConstants pc{};
                pc.q[0] = 0.0f, pc.q[2] = 2.0f;
                std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
                VkDescriptorSet cur_set = VK_NULL_HANDLE;
                for (const Draw &d : mesh_->fade) {
                    push_draw(d.key, 1u << 9, pc, cur_pipe, cur_smp, cur_set, false);
                    vkCmdDraw(cmd_, d.count, 1, d.first, 0);
                }
            }
        }
        vkCmdSetScissor(cmd_, 0, 1, &sc);
        ovl_record_panel_pass();   // B69: the hint "SELECT: PC OPTIONS" in the panel picture
        ovl_panel_hint_ = ovl_have_ && ovl_mode_ == 1;
        vkCmdEndRenderPass(cmd_);
        tiles_valid_ = false;
        banner_valid_ = false;
        if (!tile_img_.empty() && sphere_layout_ && mesh_->flight && !fullscreen_now() && !mesh_->verts.empty()) {   // B22: one picture per tile, only the prims that belong to that tile's element
            const VkDeviceSize zero = 0;
            std::size_t pop_i = ~std::size_t(0), warn_i = ~std::size_t(0);
            for (std::size_t i = 0; i < gauges_.size(); ++i) { if (!std::strcmp(gauges_[i].name, "popup")) pop_i = i; if (!std::strcmp(gauges_[i].name, "warning")) warn_i = i; }
            for (std::size_t i = 0; i + tile_extra_ < tile_fb_.size(); ++i) {
                if (i < gauges_.size() && new_tile(gauges_[i].name) && !((mesh_->owner_mask >> i) & 1u)) continue;   // HUD2: no prims for this new tile in this field: no pass (the tile is not drawn either)
                bi.framebuffer = tile_fb_[i];
                vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
                vkCmdSetViewport(cmd_, 0, 1, &vp);
                vkCmdSetScissor(cmd_, 0, 1, &sc);
                vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
                PushConstants pc{};
                pc.q[0] = 0.0f, pc.q[2] = 1.0f;
                std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
                VkDescriptorSet cur_set = VK_NULL_HANDLE;
                VkRect2D cur_sc = sc;
                const bool nt = i < gauges_.size() && new_tile(gauges_[i].name);
                for (const Draw &d : mesh_->panel)
                    if ((i < gauges_.size() && i < static_cast<std::size_t>(kMaxGauges) ? d.owner == i : d.owner == 255) || (d.owner == 254 && !(nt && d.key.color_write))) panel_draw(d, pc, cur_pipe, cur_smp, cur_set, cur_sc, sc);   // (flat: the last picture holds what no tile owns); HUD2: a full-field colour prim stays out of the new tiles (it would be a floating rectangle)
                if (i == pop_i)
                    for (const Draw &d : mesh_->popup) panel_draw(d, pc, cur_pipe, cur_smp, cur_set, cur_sc, sc);
                if (i == warn_i && !(banner_fb_ && !mesh_->banner_wide.empty()))   // B154: with its own picture the banner is left out of the warning tile's
                    for (const Draw &d : mesh_->banner) panel_draw(d, pc, cur_pipe, cur_smp, cur_set, cur_sc, sc);
                vkCmdSetScissor(cmd_, 0, 1, &sc);
                pc = PushConstants{};
                pc.q[0] = 0.0f, pc.q[2] = 2.0f;
                cur_pipe = ~0u, cur_smp = ~0u, cur_set = VK_NULL_HANDLE;
                if (!nt)   // HUD2: the game's fade is not laid over the new tiles (a catch-all tile as big as the picture would become a floating lit rectangle)
                    for (const Draw &d : mesh_->fade) {
                        push_draw(d.key, 1u << 9, pc, cur_pipe, cur_smp, cur_set, false);
                        vkCmdDraw(cmd_, d.count, 1, d.first, 0);
                    }
                vkCmdEndRenderPass(cmd_);
                if (tile_mips_ > 1) make_tile_mips(i);
            }
            tiles_valid_ = true;
            if (banner_fb_ && !mesh_->banner_wide.empty() && warn_i < gauges_.size()) record_banner_picture(bi, vb_);
            static unsigned logged = 0;
            static std::uint64_t last_log = 0;
            if (logged < 8 && (logged == 0 || mesh_->field > last_log + 1500)) {
                ++logged, last_log = mesh_->field;
                std::fprintf(stderr, "[skyo-vr] TILE_OWNER: field %llu: %u HUD prims each given to ONE tile; %u of them also overlapped another tile's rectangle (that piece no longer shows there); %zu tile pictures drawn (SKYO_VR_TILE_OWNER=0 = the shared picture)\n",
                             static_cast<unsigned long long>(mesh_->field), mesh_->st.owned_prims, mesh_->st.owner_split, tile_fb_.size());
            }
        }
        if (panel_qp_) { vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, panel_qp_, 1); panel_ts_pending_ = true; }
        dyn_mark(0, false);   // B178
        if (dump && panel_rb_) {
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = panel_img_, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            VkBufferImageCopy rg{};
            rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {kPanelW, kPanelH, 1};
            vkCmdCopyImageToBuffer(cmd_, panel_img_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, panel_rb_, 1, &rg);
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        }
        panel_ready_ = true;
        ++panels_total_, ++panels_this_second_;
        panel_ms_.add(ms_between(t0, Clock::now()));
    }

    // the panel image drawn as a quad in an eye (SKYO_VR_HUD_TARGET=eyes); inside the eye's render pass
    void record_present_eye(const Mat4 &vp, bool depth_test = false) {   // depth_test: with the cockpit drawn, the panel is tested against it (and the world), so HUD_DIST decides whether it is in front or behind
        if (!panel_active() || (hud_.quad && !br_on_)) return;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for((depth_test ? 1u << 3 : 0u) | 1u << 5 | 1u << 10));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &panel_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        std::memcpy(pc.vp, vp.m, sizeof pc.vp);
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 6, 1, 3, 0);
    }

    // the panel image into the quad layer's swapchain image (a full-screen triangle; colour converted to linear premultiplied for the compositor)
    void record_quad(std::uint32_t idx) {
        VkClearValue cv{};
        cv.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = quad_rp_, bi.framebuffer = quad_fbs_[idx], bi.renderArea.extent = {kPanelW, kPanelH}, bi.clearValueCount = 1, bi.pClearValues = &cv;
        vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport vp{0, 0, float(kPanelW), float(kPanelH), 0, 1};
        const VkRect2D sc{{0, 0}, {kPanelW, kPanelH}};
        vkCmdSetViewport(cmd_, 0, 1, &vp);
        vkCmdSetScissor(cmd_, 0, 1, &sc);
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u << 11));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &panel_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        pc.q[0] = quad_srgb_ ? 1.0f : 0.0f, pc.q[2] = 2.0f, pc.q[3] = hud_.premul ? 1.0f : 2.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd_);
    }

    // panel_world_ from the seat frame (or the head's frame for SKYO_VR_HUD_LOCK=head): a unit square scaled to the panel's size in metres, `dist` ahead
    void set_panel_world(const Mat4 &base) {
        const float w = hud_.size * sc_panel_k(), h = w * 448.0f / 640.0f;   // B131: x1.6 in the map-piece scene
        Mat4 sc = identity();
        sc.m[0] = w, sc.m[5] = h;
        panel_base_ = base;
        panel_world_ = mul(base, mul(translation(0.0f, hud_.y, -hud_.dist), sc));
    }

    void print_hud_stats() {
        if (!hud_.on) return;
        const std::uint64_t n = panels_this_second_;
        if (mesh_)
            std::fprintf(stderr, "[skyo-vr]   hud: field %llu is %s%s | panel: %u prims in %zu draws (not drawn: unsupported type %u, Z-only %u, other FRAME %u, never %u; full-screen add/sub sprites %u -> fade add %.2f %.2f %.2f sub %.2f %.2f %.2f) | panel renders this second %llu (record %.2f ms mean, %.2f max; GPU %.3f ms mean %.3f max, %ux%u image)%s | target %s\n",
                         static_cast<unsigned long long>(mesh_->field), mesh_->flight ? "FLIGHT" : "NOT flight (flat picture)", mesh_->flight_known ? "" : " (class unknown: counted as flight)", mesh_->st.hud_prims, mesh_->panel.size(),
                         mesh_->st.hud_unsupported, mesh_->st.hud_zonly, mesh_->st.hud_other_fb, mesh_->st.hud_never, mesh_->st.hud_fade_sprites, mesh_->fade_add[0], mesh_->fade_add[1], mesh_->fade_add[2], mesh_->fade_sub[0], mesh_->fade_sub[1],
                         mesh_->fade_sub[2], static_cast<unsigned long long>(n), panel_ms_.mean(), panel_ms_.max(), panel_gpu_ms_.mean(), panel_gpu_ms_.max(), kPanelW, kPanelH, stale_ ? " (stale: panel hidden)" : "", hud_.quad ? (offscreen_ ? "quad (not drawn offscreen)" : "quad layer") : "eyes");
        panels_this_second_ = 0;
        panel_ms_.clear();
        panel_gpu_ms_.clear();
    }

    void write_panel_ppm(std::uint64_t field) {
        if (!panel_rb_ptr_) return;
        for (int pass = 0; pass < 2; ++pass) {
            char name[512];
            std::snprintf(name, sizeof name, "%s/%s_%llu.ppm", dump_dir_.c_str(), pass ? "panelA" : "panel", static_cast<unsigned long long>(field));
            if (std::FILE *f = std::fopen(name, "wb")) {
                std::fprintf(f, "P6\n%u %u\n255\n", kPanelW, kPanelH);
                std::vector<std::uint8_t> row(static_cast<std::size_t>(kPanelW) * 3);
                for (std::uint32_t y = 0; y < kPanelH; ++y) {
                    for (std::uint32_t x = 0; x < kPanelW; ++x) {
                        const std::uint8_t *p = panel_rb_ptr_ + (static_cast<std::size_t>(y) * kPanelW + x) * 4;
                        std::uint8_t *o = &row[static_cast<std::size_t>(x) * 3];
                        if (pass) o[0] = o[1] = o[2] = p[3];
                        else o[0] = p[0], o[1] = p[1], o[2] = p[2];   // premultiplied colour
                    }
                    std::fwrite(row.data(), 1, row.size(), f);
                }
                std::fclose(f);
            }
        }
        std::fprintf(stderr, "[skyo-vr] wrote %s/panel_%llu.ppm (premultiplied colour) and panelA_%llu.ppm (coverage), %ux%u: field is %s, %u panel prims\n", dump_dir_.c_str(), static_cast<unsigned long long>(field),
                     static_cast<unsigned long long>(field), kPanelW, kPanelH, mesh_ && mesh_->flight ? "flight (HUD only)" : "not flight (flat picture)", mesh_ ? mesh_->st.hud_prims : 0u);
    }

    // ------------------------------------------------------------------------------------------------ the headset loop
    void poll_events() {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(xi_, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                const auto &sc = *reinterpret_cast<XrEventDataSessionStateChanged *>(&ev);
                std::fprintf(stderr, "[skyo-vr] session state %d\n", int(sc.state));
                focused_ = sc.state == XR_SESSION_STATE_FOCUSED;
                skyo::brief::g_xr_focused.store(focused_);   // B193
                skyo::probe::note_xr(int(sc.state));   // B150 SKYO_INPUT_PROBE
                if (focused_ && recenter_at_ == Clock::time_point{}) recenter_at_ = Clock::now() + std::chrono::milliseconds(1200);
                if (sc.state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO};
                    bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    if (XR_FAILED(xrBeginSession(session_, &bi))) fail("xrBeginSession");
                    running_ = true;
                    std::fprintf(stderr, "[skyo-vr] headset session running\n");
                } else if (sc.state == XR_SESSION_STATE_STOPPING) {
                    xrEndSession(session_);
                    running_ = false;
                } else if (sc.state == XR_SESSION_STATE_EXITING || sc.state == XR_SESSION_STATE_LOSS_PENDING) {
                    running_ = false;
                    std::fprintf(stderr, "[skyo-vr] headset session ended by the runtime (state %d): VR off, the game keeps running flat\n", int(sc.state));
                    stop_xr_ = true;
                }
            } else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
                std::fprintf(stderr, "[skyo-vr] OpenXR runtime going away: VR off, the game keeps running flat\n");
                running_ = false;
                stop_xr_ = true;
            } else if (ev.type == XR_TYPE_EVENT_DATA_USER_PRESENCE_CHANGED_EXT) {
                recenter_at_ = Clock::now() + std::chrono::milliseconds(1200);
            } else if (ev.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
                // B66 SKYO_VR_RECENTRE_FOLLOW (default 1): SteamVR's own recentre re-zeroes the LOCAL space; our stored yaw (ref_yaw_) would then be stale and the world 180 degrees off (run57, I65)
                const auto &rc = *reinterpret_cast<XrEventDataReferenceSpaceChangePending *>(&ev);
                std::fprintf(stderr, "[skyo-vr] reference space change pending: type %d, change time %lld, pose valid %d%s\n", int(rc.referenceSpaceType), static_cast<long long>(rc.changeTime), int(rc.poseValid),
                             rc.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL && recentre_follow() ? " (LOCAL: will recentre once the change time has passed)" : recentre_follow() ? " (not our space: ignored)" : " (SKYO_VR_RECENTRE_FOLLOW=0: ignored)");
                if (rc.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL && recentre_follow()) follow_time_ = rc.changeTime, follow_pending_ = true;
            }
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
    }
    Clock::time_point recenter_at_{};
    bool f9_down_ = false, recenter_now_ = false, stop_xr_ = false;
    bool follow_pending_ = false;   // B66: a LOCAL space change is announced; follow_time_ = its change time
    XrTime follow_time_ = 0;
    static bool recentre_follow() { static const bool on = [] { const char *v = std::getenv("SKYO_VR_RECENTRE_FOLLOW"); return !(v && v[0] == '0' && !v[1]); }(); return on; }

    void recentre(XrTime time) {
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        if (XR_FAILED(xrLocateSpace(view_space_, local_, time, &loc))) return;
        const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if ((loc.locationFlags & need) != need) return;
        const XrQuaternionf &q = loc.pose.orientation;
        const float fx = -2 * (q.x * q.z + q.y * q.w), fz = -(1 - 2 * (q.x * q.x + q.y * q.y));
        ref_yaw_ = std::atan2(-fx, -fz);
        local_from_mesh_ = mul(translation(loc.pose.position.x, loc.pose.position.y, loc.pose.position.z), rot_y(ref_yaw_));
        sky_from_mesh_ = rot_y(ref_yaw_);
        g.steer_ready = 1;   // the steering angles are measured from this reference
        std::fprintf(stderr, "[skyo-vr] recentred: the game camera is at the head (%.2f, %.2f, %.2f) m, forward yaw %.1f deg\n", loc.pose.position.x, loc.pose.position.y, loc.pose.position.z, ref_yaw_ * 57.29578f);
    }

    bool head_at(XrTime t, Q4 &q) {
        XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
        if (XR_FAILED(xrLocateSpace(view_space_, local_, t, &loc))) return false;
        if (!(loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) return false;
        q = q_norm({loc.pose.orientation.x, loc.pose.orientation.y, loc.pose.orientation.z, loc.pose.orientation.w});
        return true;
    }
    // Once per display frame: tells the game side where to point its camera. The pose is predicted `lead_total_ms()` after the moment the
    // steering words are written (= when the field they steer will be shown, about 2-3 fields later); the runtime's own horizon (the
    // predicted display time of THIS frame) is part of that, so only the difference is asked from xrLocateSpace.
    void publish_steering(const std::array<XrView, 2> &views, const XrFrameState &fs) {
        const auto t0 = Clock::now();
        float hh = 0, hv = 0;
        for (const XrView &v : views) {
            hh = std::max({hh, std::fabs(v.fov.angleLeft), std::fabs(v.fov.angleRight)});
            hv = std::max({hv, std::fabs(v.fov.angleUp), std::fabs(v.fov.angleDown)});
        }
        publish_game_fov(hh * 57.29578f, hv * 57.29578f);
        double dpred = fs.predictedDisplayPeriod > 0 ? static_cast<double>(fs.predictedDisplayPeriod) / 1e6 : 8.33;   // assumed: one display period
#ifdef _WIN32
        if (qpc_to_xr_) {
            LARGE_INTEGER c;
            QueryPerformanceCounter(&c);
            XrTime xn = 0;
            if (XR_SUCCEEDED(qpc_to_xr_(xi_, &c, &xn))) dpred = static_cast<double>(fs.predictedDisplayTime - xn) / 1e6, dpred_measured_ = true;
        }
#endif
        dpred_ema_ms_ = dpred_ema_ms_ == 0 ? dpred : dpred_ema_ms_ * 0.95 + dpred * 0.05;
        dpred_ms_.add(dpred);
        const double extra = std::max(0.0, static_cast<double>(lead_total_ms()) - dpred_ema_ms_);   // beyond the runtime's own prediction horizon
        const XrTime ts = fs.predictedDisplayTime + static_cast<XrTime>(extra * 1e6);
        Q4 q0, q1;
        if (head_at(ts, q0) && head_at(ts + 4000000, q1)) {
            float w[3];
            q_omega(q0, q1, 0.004f, w);
            publish_head(q0, w, ref_yaw_, lead_total_ms());
        } else {   // the runtime would not predict that far: use this frame's own pose (no extra lead)
            const XrQuaternionf &o = views[0].pose.orientation;
            const float zero[3] = {0, 0, 0};
            publish_head(q_norm({o.x, o.y, o.z, o.w}), zero, ref_yaw_, 0.0f);
            if (!fallback_logged_) std::fprintf(stderr, "[skyo-vr] steering: xrLocateSpace could not predict %.1f ms past the display time; using the frame's own pose (logged once)\n", extra), fallback_logged_ = true;
        }
        steer_pub_ms_.add(ms_between(t0, Clock::now()));
    }
    void note_head_for_log(const XrQuaternionf &q) {   // yaw (+ right) / pitch of the head relative to the recentre, for the per-second line
        const Q4 qq{q.x, q.y, q.z, q.w};
        const float fwd[3] = {0, 0, -1};
        float fl[3];
        q_rotate(qq, fwd, fl);
        const float c = std::cos(ref_yaw_), sn = std::sin(ref_yaw_);
        const float fa[3] = {c * fl[0] - sn * fl[2], fl[1], sn * fl[0] + c * fl[2]};
        head_yaw_deg_ = std::atan2(fa[0], -fa[2]) * 57.29578f;
        head_pitch_deg_ = std::asin(std::fmax(-1.0f, std::fmin(1.0f, fa[1]))) * 57.29578f;
    }

    void loop_xr() {
        Clock::time_point last_begin{};
        bool ipd_logged = false;
        while (!g.stop.load() && !stop_xr_) {
            poll_events();
            if (!running_) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                notrunning_ms_ += 10;
                continue;
            }
            const auto t_loop = Clock::now();
            XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
            XrFrameState fs{XR_TYPE_FRAME_STATE};
            if (XR_FAILED(xrWaitFrame(session_, &wi, &fs))) fail("xrWaitFrame");
            const auto t_waited = Clock::now();
            if (!fs.shouldRender) ++noshow_frames_;
            if (!focused_) ++unfocused_frames_;
            XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
            const auto t_b0 = Clock::now();
            if (XR_FAILED(xrBeginFrame(session_, &bi))) fail("xrBeginFrame");
            begin_ms_.add(ms_between(t_b0, Clock::now()));
            if (fs.predictedDisplayPeriod > 0) display_hz_ = static_cast<float>(1e9 / static_cast<double>(fs.predictedDisplayPeriod));
            if (fs.predictedDisplayPeriod > 0) dyn_note_period(static_cast<double>(fs.predictedDisplayPeriod) / 1e6);   // B178
            wait_ms_.add(ms_between(t_loop, t_waited));
            if (last_begin != Clock::time_point{}) frame_ms_.add(ms_between(last_begin, t_loop));
            last_begin = t_loop;

            std::vector<const XrCompositionLayerBaseHeader *> layers;
            XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
            XrCompositionLayerQuad quad_layer{XR_TYPE_COMPOSITION_LAYER_QUAD};
            std::array<XrCompositionLayerProjectionView, 2> pv{};
            if (fs.shouldRender) {
                XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
                li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, li.displayTime = fs.predictedDisplayTime, li.space = local_;
                XrViewState vs{XR_TYPE_VIEW_STATE};
                std::array<XrView, 2> views{};
                for (XrView &v : views) v.type = XR_TYPE_VIEW;
                std::uint32_t cnt = 0;
                const auto t_l0 = Clock::now();
                if (XR_FAILED(xrLocateViews(session_, &li, &vs, 2, &cnt, views.data()))) fail("xrLocateViews");
                locate_ms_.add(ms_between(t_l0, Clock::now()));
                const bool pose_ok = (vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT) && (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT);
                const bool f9 = (GetAsyncKeyState(VK_F9) & 0x8000) != 0 && !(GetAsyncKeyState(VK_SHIFT) & 0x8000);   // Shift+F9 = the runtime's problem report (host\window.cpp)
                if (f9 && !f9_down_) recenter_now_ = true;
                f9_down_ = f9;
                if (g.recentre_req.exchange(0) != 0) { recenter_now_ = true; std::fprintf(stderr, "[skyo-vr] recentre: HOTAS button (same path as F9)\n"); }   // B66
                if (follow_pending_ && pose_ok && fs.predictedDisplayTime >= follow_time_) {   // B66 SKYO_VR_RECENTRE_FOLLOW
                    follow_pending_ = false, recenter_now_ = true;
                    std::fprintf(stderr, "[skyo-vr] recentre: the runtime re-zeroed the LOCAL space (change time reached), our reference follows (same path as F9)\n");
                }
                if (pose_ok && (recenter_now_ || (recenter_at_ != Clock::time_point{} && Clock::now() >= recenter_at_))) {
                    recentre(fs.predictedDisplayTime);
                    recenter_now_ = false;
                    recenter_at_ = Clock::time_point{};
                }
                if (pose_ok && !ipd_logged) {
                    const float dx = views[1].pose.position.x - views[0].pose.position.x, dy = views[1].pose.position.y - views[0].pose.position.y, dz = views[1].pose.position.z - views[0].pose.position.z;
                    std::fprintf(stderr, "[skyo-vr] IPD from OpenXR: %.1f mm; eye fov L %.1f..%.1f x %.1f..%.1f deg\n", std::sqrt(dx * dx + dy * dy + dz * dz) * 1000.0f, views[0].fov.angleLeft * 57.29578f,
                                 views[0].fov.angleRight * 57.29578f, views[0].fov.angleDown * 57.29578f, views[0].fov.angleUp * 57.29578f);
                    ipd_logged = true;
                }
                if (pose_ok && steer_enabled()) publish_steering(views, fs);
                if (smooth::available()) {   // SKYO_VR_SMOOTH: how far ahead of now the predicted display time is (the runtime's own horizon)
                    double dp = fs.predictedDisplayPeriod > 0 ? static_cast<double>(fs.predictedDisplayPeriod) / 1e6 : 8.33;
#ifdef _WIN32
                    if (qpc_to_xr_) {
                        LARGE_INTEGER c;
                        QueryPerformanceCounter(&c);
                        XrTime xn = 0;
                        if (XR_SUCCEEDED(qpc_to_xr_(xi_, &c, &xn))) dp = static_cast<double>(fs.predictedDisplayTime - xn) / 1e6;
                    }
#endif
                    sm_dpred_ms_ = dp > 0 && dp < 100 ? dp : 8.33;
                }
                const auto t_rec = Clock::now();
                begin_cmd();
                bool changed = false;
                feed(changed);
                update_stale(changed);
                scene_update();   // B131
                if (hud_.on && mesh_ && mesh_->hud && (changed || !panel_ready_ || ovl_panel_stale())) record_panel(false);
                pzv_render_ui();   // B79
                std::array<std::uint32_t, 2> img{};
                const auto t_a0 = Clock::now();
                for (int e = 0; e < 2; ++e) {
                    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                    if (XR_FAILED(xrAcquireSwapchainImage(eyes_[e].sc, &ai, &img[e]))) fail("xrAcquireSwapchainImage");
                    XrSwapchainImageWaitInfo wi2{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
                    wi2.timeout = XR_INFINITE_DURATION;
                    if (XR_FAILED(xrWaitSwapchainImage(eyes_[e].sc, &wi2))) fail("xrWaitSwapchainImage");
                }
                acq_ms_.add(ms_between(t_a0, Clock::now()));
                std::array<Mat4, 2> proj, view, sky;
                const float far_z = host_far_plane();   // SKYO_FAR raises it (docs\FAR_BUILD.md)
                { static bool fl = false; if (!fl) { fl = true; std::fprintf(stderr, "[skyo-far] host far plane %.0f (game m x world scale; SKYO_FAR %.0f; far land %s, depth D32F reversed-Z)\n", far_z, skyo_far_m(), far_ready_ ? "ON: at least 350 km" : "off"); } }
                cockpit_frame_begin();
                const Mat4 a4 = anchor4();   // the mesh's vertices are in the STEERED game camera's frame; a4 takes them to the un-steered (anchor) frame
                smooth_frame(static_cast<double>(now_ns()) + sm_dpred_ms_ * 1e6);   // SKYO_VR_SMOOTH: sm_active_ + the correction D for this display frame
                if (ovl_preview_now() || pzv_active_ || (sc_on_ && sc_cv_still_)) sm_active_ = false;   // B69: the frozen preview picture is not predicted (B79: nor the held pause picture); B131: nor the still crash view
                const Mat4 cock_model = cockpit_now_ ? cockpit_model(mul(local_from_mesh_, lock_shown())) : identity();   // B303: after smooth_frame
                std::array<Mat4, 2> view_own, view_sh, view_tr, gpre;
                double hole = 0;
                for (int e = 0; e < 2; ++e) {
                    proj[e] = projection(views[e].fov, 0.05f, far_z);
                    const Mat4 world_from_eye = from_pose(views[e].pose.orientation, views[e].pose.position);
                    const Mat4 eye_from_world = inverse_rigid(world_from_eye);
                    view[e] = mul(eye_from_world, mul(local_from_mesh_, mul(still_t4(), a4)));
                    gpre[e] = mul(eye_from_world, local_from_mesh_);   // B122: the ghost's eye-from-mesh-space prefix (the same chain as the world's)
                    view_own[e] = view_sh[e] = view_tr[e] = view[e];
                    if (sm_active_) view[e] = mul(eye_from_world, mul(local_from_mesh_, mul(sm_D_, a4)));
                    if (sm_lock_now()) view_own[e] = mul(eye_from_world, mul(local_from_mesh_, mul(sm_Dlock_, a4)));   // B303: the cockpit, with the dash (dash_base)
                    if (sm_active_ && sm_own_pose_) view_own[e] = mul(eye_from_world, mul(local_from_mesh_, mul(sm_Down_, a4))), view_sh[e] = mul(eye_from_world, mul(local_from_mesh_, mul(sm_Dsh_, a4))), view_tr[e] = mul(eye_from_world, mul(local_from_mesh_, mul(sm_Dtr_, a4)));
                    if (cockpit_now_) cock_vp_[e] = mul(proj[e], mul(eye_from_world, cock_model));
                    sky[e] = mul(inverse_rigid(rotation_only(world_from_eye)), mul(sky_from_mesh_, sm_active_ ? mul(sm_Drot_, a4) : a4));
                    if (hud_.on) {   // the panel: seat-locked = in front of the recentre pose; head-locked = in front of the head
                        if (e == 0) set_panel_world(hud_.seat ? local_from_mesh_ : from_pose(views[0].pose.orientation, {(views[0].pose.position.x + views[1].pose.position.x) * 0.5f, (views[0].pose.position.y + views[1].pose.position.y) * 0.5f, (views[0].pose.position.z + views[1].pose.position.z) * 0.5f}));
                        panel_vp_[e] = mul(proj[e], mul(eye_from_world, panel_world_));
                        hud_eye_vp_[e] = mul(proj[e], eye_from_world);
                    }
                    hole += uncovered_fraction(view[e], views[e].fov) * 0.5;
                }
                note_hole(hole);
                note_head_for_log(views[0].pose.orientation);
                if (mesh_) age_fields_.add(static_cast<double>(g.newest_field.load() - mesh_->field));
                ghost_prepare(a4, gpre);   // B122 SKYO_GHOST (VR): both eyes draw the ghost from this one pose
                brief_prepare(gpre, {views[0].fov, views[1].fov}, static_cast<double>(fs.predictedDisplayTime) * 1e-9);   // B193
                record_eyes(img, proj, view, sky, false, sm_active_ ? &view_own : nullptr, sm_active_ ? &view_sh : nullptr, sm_active_ ? &view_tr : nullptr);
                std::uint32_t quad_img = 0;
                const bool quad_now = hud_.on && hud_.quad && quad_sc_ && panel_active() && pose_ok && !sphere_now() && !br_on_;
                if (quad_now) {   // the panel image into the quad layer's own swapchain image
                    XrSwapchainImageAcquireInfo qa{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                    XrSwapchainImageWaitInfo qw{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
                    qw.timeout = XR_INFINITE_DURATION;
                    if (XR_FAILED(xrAcquireSwapchainImage(quad_sc_, &qa, &quad_img)) || XR_FAILED(xrWaitSwapchainImage(quad_sc_, &qw))) fail("HUD quad swapchain acquire / wait");
                    record_quad(quad_img);
                }
                end_submit();
                note_mesh_used(dpred_ema_ms_);
                if (quad_now) {
                    XrSwapchainImageReleaseInfo qr{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                    xrReleaseSwapchainImage(quad_sc_, &qr);
                }
                const auto t_r0 = Clock::now();
                for (int e = 0; e < 2; ++e) {
                    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                    xrReleaseSwapchainImage(eyes_[e].sc, &ri);
                    pv[e] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
                    pv[e].pose = views[e].pose, pv[e].fov = views[e].fov;
                    pv[e].subImage.swapchain = eyes_[e].sc;
                    pv[e].subImage.imageRect.extent = {static_cast<int32_t>(rw_), static_cast<int32_t>(rh_)};   // B178: the part that was drawn
                }
                rel_ms_.add(ms_between(t_r0, Clock::now()));
                record_ms_.add(ms_between(t_rec, Clock::now()));
                if (pf_qp_) pf_nowait_.add(ms_between(t_rec, Clock::now()) - pf_last_fence_);   // B175
                if (pose_ok) {
                    layer.space = local_, layer.viewCount = 2, layer.views = pv.data();
                    layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&layer));
                    if (quad_now) {   // the HUD / flat picture as a quad layer on top of the eyes' image (premultiplied alpha unless SKYO_VR_HUD_ALPHA=straight)
                        const float qw = hud_.size * sc_panel_k(), qh = qw * 448.0f / 640.0f;
                        quad_layer = {XR_TYPE_COMPOSITION_LAYER_QUAD};
                        quad_layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT | (hud_.premul ? 0 : XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT);
                        quad_layer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                        quad_layer.subImage.swapchain = quad_sc_;
                        quad_layer.subImage.imageRect.extent = {static_cast<int32_t>(kPanelW), static_cast<int32_t>(kPanelH)};
                        quad_layer.size = {qw, qh};
                        if (hud_.seat) {
                            const Mat4 &b = local_from_mesh_;   // the seat frame: pose = base * (0, y, -dist)
                            quad_layer.space = local_;
                            quad_layer.pose.orientation = {0.0f, std::sin(ref_yaw_ * 0.5f), 0.0f, std::cos(ref_yaw_ * 0.5f)};
                            const float ly = hud_.y, lz = -hud_.dist;
                            quad_layer.pose.position = {b.m[0] * 0 + b.m[4] * ly + b.m[8] * lz + b.m[12], b.m[1] * 0 + b.m[5] * ly + b.m[9] * lz + b.m[13], b.m[2] * 0 + b.m[6] * ly + b.m[10] * lz + b.m[14]};
                        } else {
                            quad_layer.space = view_space_;
                            quad_layer.pose.orientation = {0.0f, 0.0f, 0.0f, 1.0f};
                            quad_layer.pose.position = {0.0f, hud_.y, -hud_.dist};
                        }
                        layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&quad_layer));
                    }
                }
                ++frames_;
            }
            XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
            ei.displayTime = fs.predictedDisplayTime, ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
            ei.layerCount = static_cast<std::uint32_t>(layers.size()), ei.layers = layers.data();
            const auto t_e0 = Clock::now();
            if (XR_FAILED(xrEndFrame(session_, &ei))) fail("xrEndFrame");
            end_ms_.add(ms_between(t_e0, Clock::now()));
            print_stats();
        }
        if (stop_xr_) std::fprintf(stderr, "[skyo-vr] headset loop ended\n");
    }

    // ------------------------------------------------------------------------------------------------ offscreen loop (no headset)
    std::string dump_dir_;
    std::vector<std::uint64_t> dump_fields_;
    std::size_t next_dump_ = 0;

    static std::vector<std::uint64_t> parse_list(const char *s) {
        std::vector<std::uint64_t> v;
        while (s && *s) {
            v.push_back(std::strtoull(s, const_cast<char **>(&s), 10));
            while (*s == ',' || *s == ' ') ++s;
        }
        return v;
    }

    void write_ppm(std::uint64_t field, const char *tag) {
        const std::uint32_t w = rw_, h = rh_;   // B178: the drawn size
        char name[512];
        std::snprintf(name, sizeof name, "%s/%s_%llu.ppm", dump_dir_.c_str(), tag, static_cast<unsigned long long>(field));
        if (std::FILE *f = std::fopen(name, "wb")) {
            std::fprintf(f, "P6\n%u %u\n255\n", w * 2, h);
            std::vector<std::uint8_t> row(static_cast<std::size_t>(w) * 2 * 3);
            for (std::uint32_t y = 0; y < h; ++y) {
                for (std::uint32_t e = 0; e < 2; ++e)
                    for (std::uint32_t x = 0; x < w; ++x) {
                        const std::uint8_t *p = readback_ptr_ + (static_cast<std::size_t>(e) * w * h + static_cast<std::size_t>(y) * w + x) * 4;
                        std::uint8_t *o = &row[(static_cast<std::size_t>(e) * w + x) * 3];
                        o[0] = p[0], o[1] = p[1], o[2] = p[2];
                    }
                std::fwrite(row.data(), 1, row.size(), f);
            }
            std::fclose(f);
            std::fprintf(stderr, "[skyo-vr] wrote %s (left | right eye, %ux%u each)\n", name, w, h);
        }
    }

    // A synthetic head for the offline checks (SKYO_VR_FAKE_HEAD=sweep|snap, offscreen only). Returns the head yaw (+ = LEFT, like rot_y) and pitch (+ = up) in degrees at
    // `t` seconds after the first mesh at or beyond SKYO_VR_FAKE_FROM_FIELD.
    //   sweep: yaw = -A sin(2 pi t / P) (right first), pitch = B sin(2 pi t / (1.37 P));   A = SKYO_VR_FAKE_YAW (90), B = SKYO_VR_FAKE_PITCH (30), P = SKYO_VR_FAKE_PERIOD_S (4)
    //   snap: still for 2 s, a 90 deg (A) turn to the right in 0.3 s, held 1.7 s, back in 0.3 s, still until P (6 s); pitch B (default 0)
    struct FakeHead {
        int kind = 0;   // 0 none, 1 sweep, 2 snap
        double amp_yaw = 90, amp_pitch = 30, period = 4;
        void pose(double t, float &yaw_left, float &pitch_up) const {
            if (kind == 1) {
                const double w = 2 * 3.14159265358979 * t / period;
                yaw_left = static_cast<float>(-amp_yaw * std::sin(w));
                pitch_up = static_cast<float>(amp_pitch * std::sin(w / 1.37));
            } else if (kind == 2) {
                const double u = std::fmod(t, period);
                auto smooth = [](double x) { x = std::fmax(0.0, std::fmin(1.0, x)); return x * x * (3 - 2 * x); };
                const double k = u < 2.0 ? 0.0 : u < 2.3 ? smooth((u - 2.0) / 0.3) : u < 4.0 ? 1.0 : u < 4.3 ? 1.0 - smooth((u - 4.0) / 0.3) : 0.0;
                yaw_left = static_cast<float>(-amp_yaw * k);
                pitch_up = static_cast<float>(amp_pitch * k);
            }
        }
    };
    static Q4 head_quat(float yaw_left_deg, float pitch_up_deg) {
        const float d2r = 3.14159265f / 180.0f;
        const Q4 qy{0, std::sin(yaw_left_deg * d2r * 0.5f), 0, std::cos(yaw_left_deg * d2r * 0.5f)};
        const Q4 qx{std::sin(pitch_up_deg * d2r * 0.5f), 0, 0, std::cos(pitch_up_deg * d2r * 0.5f)};
        return q_mul(qy, qx);
    }

    // fraction of the eye pixels (read back by the dump path) that still have the clear colour (sky or a hole), tolerance 4/255
    double clear_fraction(int eye, std::uint32_t rgba) const {
        const std::uint32_t w = rw_, h = rh_;
        const std::uint8_t cr = rgba & 255, cg = (rgba >> 8) & 255, cb = (rgba >> 16) & 255;
        const std::uint8_t *p = readback_ptr_ + static_cast<std::size_t>(eye) * w * h * 4;
        std::size_t n = 0;
        const std::size_t total = static_cast<std::size_t>(w) * h;
        for (std::size_t i = 0; i < total; ++i, p += 4)
            if (std::abs(int(p[0]) - cr) <= 4 && std::abs(int(p[1]) - cg) <= 4 && std::abs(int(p[2]) - cb) <= 4) ++n;
        return static_cast<double>(n) / static_cast<double>(total);
    }

    void loop_offscreen() {
        float yaw = 0, pitch = 0, px = 0, py = 0, pz = 0, hfov = 100, vfov = 90;
        if (const char *p = env("SKYO_VR_TEST_POSE")) std::sscanf(p, "%f,%f,%f,%f,%f", &yaw, &pitch, &px, &py, &pz);
        if (const char *p = env("SKYO_VR_TEST_FOV")) std::sscanf(p, "%f,%f", &hfov, &vfov);
        const float ipd = static_cast<float>(env_num("SKYO_VR_TEST_IPD", 0.064));
        const char *df = env("SKYO_VR_DUMP_FIELDS");
        dump_fields_ = parse_list(df);
        const std::uint64_t every = static_cast<std::uint64_t>(env_num("SKYO_VR_DUMP_EVERY", df ? 0 : 600));
        const float d2r = 3.14159265f / 180.0f;
        FakeHead fake;
        if (const char *f = env("SKYO_VR_FAKE_HEAD")) fake.kind = !std::strcmp(f, "sweep") ? 1 : !std::strcmp(f, "snap") ? 2 : 0;
        fake.amp_yaw = env_num("SKYO_VR_FAKE_YAW", 90.0);
        fake.amp_pitch = env_num("SKYO_VR_FAKE_PITCH", fake.kind == 2 ? 0.0 : 30.0);
        fake.period = env_num("SKYO_VR_FAKE_PERIOD_S", fake.kind == 2 ? 6.0 : 4.0);
        const std::uint64_t fake_from = static_cast<std::uint64_t>(env_num("SKYO_VR_FAKE_FROM_FIELD", 0));
        const std::uint32_t fake_min_prims = static_cast<std::uint32_t>(env_num("SKYO_VR_FAKE_MIN_PRIMS", 2000));   // the fake head waits for a 3D scene with this many drawn prims
        std::vector<double> dump_at;   // SKYO_VR_DUMP_AT_S=t1,t2,..: fake-head times (s) of extra dumps
        if (const char *e = env("SKYO_VR_DUMP_AT_S")) {
            const char *q = e;
            while (*q) {
                char *end = nullptr;
                const double v = std::strtod(q, &end);
                if (end == q) break;
                dump_at.push_back(v);
                q = end;
                while (*q == ',' || *q == ' ') ++q;
            }
        }
        std::size_t next_at = 0;
        // SKYO_VR_DUMP_BURST=<field>,<count> (test aid, docs\NEW_SEA.md): from the first mesh at or beyond <field>, every NEW mesh (up to <count>) is dumped as a crop of the left eye (SKYO_VR_DUMP_CROP=x0,y0,x1,y1; default all) named burst_<field>.ppm: consecutive fields for a flicker measure
        std::uint64_t burst_start = ~0ull, burst_count = 0, burst_n = 0;
        int burst_box[4] = {0, 0, 1 << 30, 1 << 30};
        if (const char *b = env("SKYO_VR_DUMP_BURST")) { unsigned long long a = 0, c = 0; if (std::sscanf(b, "%llu,%llu", &a, &c) == 2) burst_start = a, burst_count = c; }
        if (const char *b = env("SKYO_VR_DUMP_CROP")) std::sscanf(b, "%d,%d,%d,%d", &burst_box[0], &burst_box[1], &burst_box[2], &burst_box[3]);
        bool burst_now = false;
        const bool burst_freeze = env("SKYO_VR_DUMP_BURST_FREEZE") && std::atoi(env("SKYO_VR_DUMP_BURST_FREEZE")) != 0;   // SKYO_VR_DUMP_BURST_FREEZE=1: after the first burst frame the SAME mesh is drawn again for every further frame, only the new sea's time moves on by one field each (flicker / crawl of the sea with the camera still)
        std::uint64_t burst_t_field = 0;
        float burst_step[3] = {0, 0, 0};   // SKYO_VR_DUMP_BURST_STEP=dx,dy,dz: with the freeze, the head moves by this much (m) per burst frame: a controlled fly-over of a still world
        if (const char *b = env("SKYO_VR_DUMP_BURST_STEP")) std::sscanf(b, "%f,%f,%f", &burst_step[0], &burst_step[1], &burst_step[2]);
        sm_dpred_ms_ = env_num("SKYO_VR_SMOOTH_DPRED_MS", 8.0);
        const double off_hz = env_num("SKYO_VR_OFF_HZ", fake.kind ? 120.0 : 33.0);
        const double min_ms = 1000.0 / std::max(1.0, off_hz);
        dyn_period_ms_ = min_ms;   // B178
        const std::uint64_t cov_every = static_cast<std::uint64_t>(env_num("SKYO_VR_COVERAGE", 0));   // read back every n-th frame and count clear-colour pixels
        std::fprintf(stderr, "[skyo-vr] offscreen eyes: head yaw %.1f pitch %.1f deg at (%.2f, %.2f, %.2f) m, IPD %.0f mm, fov %.0f x %.0f deg, loop %.0f Hz%s\n", yaw, pitch, px, py, pz, ipd * 1000.0f, hfov, vfov, off_hz,
                     fake.kind ? (fake.kind == 1 ? ", FAKE HEAD sweep" : ", FAKE HEAD snap") : "");
        if (fake.kind) std::fprintf(stderr, "[skyo-vr] fake head: yaw amplitude %.0f deg, pitch %.0f deg, period %.1f s, starts at the first mesh with field >= %llu\n", fake.amp_yaw, fake.amp_pitch, fake.period, static_cast<unsigned long long>(fake_from));
        if (steer_enabled()) {
            publish_game_fov(hfov * 0.5f, vfov * 0.5f);
            g.steer_ready = 1;
        }
        Clock::time_point last_frame{}, fake_t0{};
        bool fake_running = false, panel_dump_now = false;
        std::uint64_t last_every = ~0ull, frame_no = 0;
        while (!g.stop.load()) {
            const auto t0 = Clock::now();
            // is a dump due?  the first mesh at or beyond each listed field, and every N fields
            bool want_dump = false, snap_now = false;
            std::uint64_t mesh_field = 0;
            {
                ps2::blk::Lock<std::mutex> l(g.m, "g.m");
                if (g.latest) mesh_field = g.latest->field;
                if (g.latest && g.latest.get() != mesh_.get() && !dump_dir_.empty()) {
                    if (skyo::snap::left.load() > 0) want_dump = true, snap_now = true;   // B80 test only
                    else if (next_dump_ < dump_fields_.size() && mesh_field >= dump_fields_[next_dump_]) want_dump = true;
                    else if (burst_n < burst_count && mesh_field >= burst_start) want_dump = true, burst_now = true;
                    else if (every && mesh_field / every != last_every && mesh_field >= every) want_dump = true;
                }
                if (burst_freeze && burst_n > 0 && burst_n < burst_count && mesh_ && !dump_dir_.empty()) mesh_field = mesh_->field, want_dump = true, burst_now = true;
            }
            if (!want_dump && last_frame != Clock::time_point{} && ms_between(last_frame, t0) < min_ms) {
                std::this_thread::yield();   // (sleep_for rounds up to the 15.6 ms timer tick on Windows)
                continue;
            }
            last_frame = t0;
            // the head: fixed (SKYO_VR_TEST_POSE) or the fake one
            float cur_yaw = yaw, cur_pitch = pitch;   // yaw + = left (rot_y), pitch + = up
            double fake_t = -1;
            if (fake.kind) {
                if (!fake_running && mesh_field >= fake_from && mesh_field > 0 && mesh_ && mesh_->st.prims >= fake_min_prims && mesh_->mode_valid && mesh_->mode != 0) {   // the attract demo's start time varies: wait for a flight camera (mode != 0 = not the title 3D)
                    fake_running = true, fake_t0 = t0;
                    std::fprintf(stderr, "[skyo-vr] fake head starts now: mesh field %llu with %u drawn prims, camera mode %u\n", static_cast<unsigned long long>(mesh_field), mesh_->st.prims, mesh_->mode);
                }
                if (fake_running) {
                    fake_t = ms_between(fake_t0, t0) / 1000.0;
                    fake.pose(fake_t, cur_yaw, cur_pitch);
                } else {
                    cur_yaw = cur_pitch = 0;
                }
            }
            if (steer_enabled()) {   // the sample the EE thread's steering reads: the pose `lead` ahead, with its angular velocity
                const double lead_s = lead_total_ms() / 1000.0;
                float ya = cur_yaw, pa = cur_pitch, yb = cur_yaw, pb = cur_pitch;
                if (fake.kind && fake_running) {
                    fake.pose(fake_t + lead_s, ya, pa);
                    fake.pose(fake_t + lead_s + 0.004, yb, pb);
                }
                const Q4 q0 = head_quat(ya, pa), q1 = head_quat(yb, pb);
                float w[3];
                q_omega(q0, q1, 0.004f, w);
                publish_head(q0, w, 0.0f, lead_total_ms());
            }
            begin_cmd();
            bool changed = false;
            if (!(burst_freeze && burst_n > 0 && burst_n < burst_count)) feed(changed);
            if (burst_freeze && burst_now && mesh_) {
                if (burst_n == 0) burst_t_field = mesh_->field;
                sea2_force_t_ = (static_cast<double>(burst_t_field) + static_cast<double>(burst_n)) / 59.94;
            }
            update_stale(changed);
            scene_update();   // B131
            if (hud_.on && mesh_ && mesh_->hud && (changed || !panel_ready_ || ovl_panel_stale())) {   // (a dump frame is always a changed frame: the panel of the dumped field is read back)
                const bool panel_dump = changed && !dump_dir_.empty() && want_dump && !burst_now;
                record_panel(panel_dump);
                panel_dump_now = panel_dump;
            }
            pzv_render_ui();   // B79
            const bool pzv_dump_now = !dump_dir_.empty() && pzv_dump_due();   // B79 (test only): a picture of a pause UI field
            const bool dump_time = fake_running && next_at < dump_at.size() && fake_t >= dump_at[next_at] && mesh_;
            if (want_dump && mesh_ && mesh_->field >= mesh_field) {
                while (next_dump_ < dump_fields_.size() && mesh_->field >= dump_fields_[next_dump_]) ++next_dump_;
                if (every) last_every = mesh_->field / every;
            } else {
                want_dump = false;
            }
            bool time_dump = false;
            if (dump_time && !dump_dir_.empty()) time_dump = true, ++next_at;
            const bool want_cov = cov_every && mesh_ && mesh_->has_bg && !stale_ && (frame_no % cov_every) == 0;
            const float bk = (burst_freeze && burst_n > 0) ? static_cast<float>(burst_n) : 0.0f;
            const Mat4 head = mul(translation(px + burst_step[0] * bk, py + burst_step[1] * bk, pz + burst_step[2] * bk), mul(rot_y(cur_yaw * d2r), rot_x(cur_pitch * d2r)));
            const Mat4 a4 = anchor4();
            smooth_frame(static_cast<double>(now_ns()) + sm_dpred_ms_ * 1e6);   // SKYO_VR_SMOOTH (offscreen: the display time is now + SKYO_VR_SMOOTH_DPRED_MS)
            if (ovl_preview_now() || pzv_active_ || (sc_on_ && sc_cv_still_)) sm_active_ = false;   // B69 (B79: the held pause picture); B131: the still crash view
            cockpit_frame_begin();
            const Mat4 cock_model = cockpit_now_ ? cockpit_model(lock_shown()) : identity();
            std::array<Mat4, 2> proj, view, sky, view_own, view_sh, view_tr, gpre;
            double hole = 0;
            if (hud_.on) set_panel_world(hud_.seat ? identity() : head);
            for (int e = 0; e < 2; ++e) {
                const float side = (e == 0 ? -0.5f : 0.5f) * ipd;
                const Mat4 world_from_eye = mul(head, translation(side, 0, 0));
                XrFovf fov{-hfov * 0.5f * d2r, hfov * 0.5f * d2r, vfov * 0.5f * d2r, -vfov * 0.5f * d2r};
                proj[e] = projection(fov, 0.05f, host_far_plane());
                view[e] = mul(inverse_rigid(world_from_eye), mul(still_t4(), a4));
                gpre[e] = inverse_rigid(world_from_eye);   // B122
                view_own[e] = view_sh[e] = view_tr[e] = view[e];
                if (sm_active_) view[e] = mul(inverse_rigid(world_from_eye), mul(sm_D_, a4));
                if (sm_lock_now()) view_own[e] = mul(inverse_rigid(world_from_eye), mul(sm_Dlock_, a4));   // B303
                if (sm_active_ && sm_own_pose_) view_own[e] = mul(inverse_rigid(world_from_eye), mul(sm_Down_, a4)), view_sh[e] = mul(inverse_rigid(world_from_eye), mul(sm_Dsh_, a4)), view_tr[e] = mul(inverse_rigid(world_from_eye), mul(sm_Dtr_, a4));
                if (cockpit_now_) cock_vp_[e] = mul(proj[e], mul(inverse_rigid(world_from_eye), cock_model));
                sky[e] = mul(inverse_rigid(rotation_only(world_from_eye)), sm_active_ ? mul(sm_Drot_, a4) : a4);
                if (hud_.on) panel_vp_[e] = mul(proj[e], mul(inverse_rigid(world_from_eye), panel_world_)), hud_eye_vp_[e] = mul(proj[e], inverse_rigid(world_from_eye));
                hole += uncovered_fraction(view[e], fov) * 0.5;
            }
            note_hole(hole);
            if (std::FILE *tf = smooth::trace_file()) {   // B303, SKYO_VR_SMOOTH_TRACE (test): per picture the cockpit's orientation to the seat: C <picture> <ms> <mesh field> <sample> <smoothed> <lock turned> <9: as shown> <9: the newest field's>
                if (mesh_) {
                    std::lock_guard<std::mutex> l(smooth::trace_mutex());
                    const Mat4 shown = lock_shown(), newest = lock4();
                    std::fprintf(tf, "C %llu %.3f %llu %.5f %d %d", static_cast<unsigned long long>(frame_no), static_cast<double>(now_ns()) / 1e6, static_cast<unsigned long long>(mesh_->field), sm_phi_, sm_active_ ? 1 : 0, sm_lock_now() ? 1 : 0);
                    for (const Mat4 *m : {&shown, &newest})
                        for (int i = 0; i < 3; ++i)
                            for (int j = 0; j < 3; ++j) std::fprintf(tf, " %.9g", static_cast<double>(m->m[j * 4 + i]));
                    std::fprintf(tf, "\n");
                }
            }
            head_yaw_deg_ = -cur_yaw, head_pitch_deg_ = cur_pitch;
            if (mesh_) age_fields_.add(static_cast<double>(g.newest_field.load() - mesh_->field));
            const std::uint64_t ovl_dump_ver = skyo::opt::g_version.load();
            const bool ovl_dump_now = !dump_dir_.empty() && skyo::opt::enabled() && std::getenv("SKYO_PC_OPTIONS_DUMP") && skyo::opt::wanted() && ovl_dump_ver != ovl_dump_ver_;   // B69 (test only): a picture of every change of what the PC OPTIONS menu shows
            ghost_prepare(a4, gpre);   // B122 SKYO_GHOST (VR, offscreen)
            {   // B193
                const XrFovf bf{-hfov * 0.5f * d2r, hfov * 0.5f * d2r, vfov * 0.5f * d2r, -vfov * 0.5f * d2r};
                brief_prepare(gpre, {bf, bf}, mesh_ ? static_cast<double>(mesh_->field) * skyo::brief::Timeline::kField : 0.0);   // B208: offscreen, the field is the clock
            }
            record_eyes({0, 0}, proj, view, sky, want_dump || time_dump || want_cov || ovl_dump_now || pzv_dump_now, sm_active_ ? &view_own : nullptr, sm_active_ ? &view_sh : nullptr, sm_active_ ? &view_tr : nullptr);
            end_submit();
            if (pf_qp_) pf_nowait_.add(ms_between(t0, Clock::now()) - pf_last_fence_);   // B175: before the queue wait below (offscreen)
            vk_check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle");
            record_ms_.add(ms_between(t0, Clock::now()));
            note_mesh_used(0.0);
            ++frames_, ++frame_no;
            if (ovl_dump_now) { ovl_dump_ver_ = ovl_dump_ver; write_ppm(ovl_dump_ver, skyo::opt::g_open.load() ? "optmenu" : "opthint"); }
            if (pzv_dump_now) { pzv_dump_field_ = pzv_ui_field_; ++pzv_dump_n_; write_ppm(pzv_ui_field_, "pause"); }
            if (want_cov) {
                const double f = 0.5 * (clear_fraction(0, mesh_->bg_rgba) + clear_fraction(1, mesh_->bg_rgba));
                cov_sum_ += f, cov_max_ = std::max(cov_max_, f), ++cov_n_;
            }
            if (want_dump && burst_now) {
                ++burst_n, burst_now = false;
                if (burst_freeze && burst_n >= burst_count) sea2_force_t_ = -1.0;
                const std::uint32_t w = rw_, h = rh_;
                const std::uint32_t x0 = static_cast<std::uint32_t>(std::max(0, burst_box[0])), y0 = static_cast<std::uint32_t>(std::max(0, burst_box[1])), x1 = std::min<std::uint32_t>(w, static_cast<std::uint32_t>(burst_box[2])), y1 = std::min<std::uint32_t>(h, static_cast<std::uint32_t>(burst_box[3]));
                char name[512];
                std::snprintf(name, sizeof name, "%s/burst_%llu.ppm", dump_dir_.c_str(), static_cast<unsigned long long>(burst_freeze ? burst_t_field + burst_n - 1 : mesh_->field));
                if (x1 > x0 && y1 > y0)
                    if (std::FILE *f = std::fopen(name, "wb")) {
                        std::fprintf(f, "P6\n%u %u\n255\n", x1 - x0, y1 - y0);
                        std::vector<std::uint8_t> row(static_cast<std::size_t>(x1 - x0) * 3);
                        for (std::uint32_t y = y0; y < y1; ++y) {
                            for (std::uint32_t x = x0; x < x1; ++x) { const std::uint8_t *p = readback_ptr_ + (static_cast<std::size_t>(y) * w + x) * 4; std::uint8_t *o = &row[(x - x0) * 3]; o[0] = p[0], o[1] = p[1], o[2] = p[2]; }
                            std::fwrite(row.data(), 1, row.size(), f);
                        }
                        std::fclose(f);
                    }
            } else if (want_dump) { if (snap_now) skyo::snap::left--; write_ppm(mesh_->field, snap_now ? skyo::snap::label : "eyes"); }
            if (panel_dump_now) write_panel_ppm(mesh_->field), panel_dump_now = false;
            if (time_dump) {
                char tag[64];
                std::snprintf(tag, sizeof tag, "fake_t%04d", static_cast<int>(fake_t * 100.0 + 0.5));
                write_ppm(mesh_->field, tag);
                std::fprintf(stderr, "[skyo-vr] dump %s: fake head t=%.2f s yaw %.1f (+ right) pitch %.1f deg | mesh field %llu words yaw %.1f pitch %.1f deg (steered: %d), game clip half-angles %.1f x %.1f deg, not covered %.2f%% (2 eyes, clip frustum)\n", tag,
                             fake_t, -cur_yaw, cur_pitch, static_cast<unsigned long long>(mesh_->field), mesh_->steer_a * 57.29578f, mesh_->steer_b * 57.29578f, mesh_->steer_valid ? 1 : 0,
                             std::atan(mesh_->tan_w) * 57.29578f, std::atan(mesh_->tan_h) * 57.29578f, hole * 100.0);
            }
            smooth_test_step(cur_yaw, cur_pitch, px, py, pz, hfov, vfov, ipd);   // SKYO_VR_SMOOTH_TEST
            print_stats();
        }
    }

#include "vr_flat_render.inc"   // SKYO_FLAT members: window swapchain, flat camera, HUD placement, hand-over, test output
#include "vr_trails.inc"   // B247: our wing-tip trails
#include "vr_landing_render.inc"   // SKYO_LANDING_GUIDE: the landing guide's plates
#include "vr_options_gpu.inc"   // B69: the PC OPTIONS menu: picture, draw calls, live settings (docs\PC_OPTIONS.md)
#include "vr_scene.inc"   // B131 (VR): the map-piece scene and the crash view
#include "vr_speedrun_gpu.inc"   // B112 SKYO_SPEEDRUN_HUD: the speedrun timer on screen (docs\SPEEDRUN.md)
#include "vr_wind_gpu.inc"   // B218 SKYO_WIND: the WIND display
    // ---------------------------------------------------------------------------------------- SKYO_VR_SMOOTH_TEST (offscreen proof 2, docs\SMOOTH_MOTION.md)
    // For each listed field A (meshes A and A + 1 kept by the builder): mesh A drawn normally, mesh A + 1 drawn with D set exactly to the camera of field A, the same head pose; the two pictures
    // are compared (pixel differences, a difference image) and the own-aircraft classifier is scored against the prims that are fixed in the un-steered camera frame between the two fields.
    std::vector<std::uint64_t> sm_test_done_;
    bool sm_only_own_ = false;
    std::vector<std::uint8_t> sm_pic_[2], sm_own_mask_;
    static void cell_key(const double *p, std::int64_t c[3]) { for (int i = 0; i < 3; ++i) c[i] = static_cast<std::int64_t>(std::floor(p[i] / 0.02)); }
    void sm_unsteer(const Mesh &m, const Vertex &v, double out[3]) const {   // vertex (steered frame, mesh metres) -> un-steered frame in game metres
        const R3 an = anchor_from_steered(m.steer_a, m.steer_b);
        const double k = 1.0 / static_cast<double>(m.far_scale > 0 ? m.far_scale : 1.0f);
        for (int i = 0; i < 3; ++i) out[i] = (an.m[i * 3] * v.x + an.m[i * 3 + 1] * v.y + an.m[i * 3 + 2] * v.z) * k;
    }
    void smooth_pair_test(std::uint64_t A, float yaw, float pitch, float px, float py, float pz, float hfov, float vfov, float ipd) {
        std::shared_ptr<const Mesh> ma, mb;
        {
            ps2::blk::Lock<std::mutex> l(g_test_m, "g_test_m");
            auto ia = g_test_meshes.find(A), ib = g_test_meshes.find(A + 1);
            if (ia == g_test_meshes.end() || ib == g_test_meshes.end()) return;
            ma = ia->second, mb = ib->second;
        }
        sm_test_done_.push_back(A);
        struct DynHold { bool &f; explicit DynHold(bool &x) : f(x) { f = true; } ~DynHold() { f = false; } } dyn_hold(dyn_hold_full_);   // B178: the passes are compared pixel by pixel
        const float d2r = 3.14159265f / 180.0f;
        const Mat4 head = mul(translation(px, py, pz), mul(rot_y(yaw * d2r), rot_x(pitch * d2r)));
        const smooth::Config cfg = sm_cfg_;
        std::shared_ptr<const Mesh> keep = mesh_;
        smooth::Result res;
        sea2_force_t_ = static_cast<double>(A) / 59.94;   // the new sea: both passes use the wave time of field A, so that the test shows only the geometry
        for (int pass = 0; pass < 2; ++pass) {
            mesh_ = pass == 0 ? ma : mb;
            stale_ = false;
            begin_cmd();
            upload_mesh_vb();
            if (hud_.on && mesh_->hud) record_panel(false);
            const Mat4 a4 = anchor4();
            Mat4 D = identity(), Drot = identity(), Dwn = identity(), Dsh = identity(), Dtr = identity();
            bool act = false, ownp = false;
            if (pass == 1) {
                res = smooth::solve_at(smooth::history(), 1, mb->field, static_cast<double>(A), cfg);
                if (res.active) D = sm_mat(res.R, res.t), Drot = sm_mat(res.R, nullptr), act = true;
                if (res.active && res.own_pose) Dwn = sm_mat(res.Rown, res.town), Dsh = sm_mat(res.R, res.tsh), Dtr = sm_mat(res.R, res.ttr), ownp = true;
                std::fprintf(stderr, "[skyo-smooth-test] field %llu: mesh %llu drawn with D to the camera of field %llu: %s (reason %u, why %d); |t| = %.3f m, rotation %.4f deg\n", static_cast<unsigned long long>(A),
                             static_cast<unsigned long long>(mb->field), static_cast<unsigned long long>(A), res.active ? "active" : "NOT active", res.reason, res.why, std::sqrt(res.t[0] * res.t[0] + res.t[1] * res.t[1] + res.t[2] * res.t[2]),
                             smooth::m3_angle_deg(smooth::m3_identity(), res.R));
            }
            cockpit_frame_begin();
            std::array<Mat4, 2> proj, view, sky, view_own, view_sh, view_tr;
            for (int e = 0; e < 2; ++e) {
                const float side = (e == 0 ? -0.5f : 0.5f) * ipd;
                const Mat4 world_from_eye = mul(head, translation(side, 0, 0));
                XrFovf fov{-hfov * 0.5f * d2r, hfov * 0.5f * d2r, vfov * 0.5f * d2r, -vfov * 0.5f * d2r};
                proj[e] = projection(fov, 0.05f, host_far_plane());
                view[e] = mul(inverse_rigid(world_from_eye), a4);
                view_own[e] = view_sh[e] = view_tr[e] = view[e];
                if (act) view[e] = mul(inverse_rigid(world_from_eye), mul(D, a4));
                if (ownp) view_own[e] = mul(inverse_rigid(world_from_eye), mul(Dwn, a4)), view_sh[e] = mul(inverse_rigid(world_from_eye), mul(Dsh, a4)), view_tr[e] = mul(inverse_rigid(world_from_eye), mul(Dtr, a4));
                sky[e] = mul(inverse_rigid(rotation_only(world_from_eye)), act ? mul(Drot, a4) : a4);
            }
            record_eyes({0, 0}, proj, view, sky, true, act ? &view_own : nullptr, act ? &view_sh : nullptr, act ? &view_tr : nullptr);
            end_submit();
            vk_check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle");
            const std::size_t n = static_cast<std::size_t>(eyes_[0].w) * eyes_[0].h * 4 * 2;
            sm_pic_[pass].assign(readback_ptr_, readback_ptr_ + n);
            write_ppm(A, pass == 0 ? "smooth_A" : "smooth_B_toA");
        }
        sea2_force_t_ = -1.0;
        {   // the own aircraft alone: A as drawn; B with the classifier (no D: as it is drawn when smoothing); B as if it were NOT separated (D applied)
            std::vector<std::uint8_t> own_pic[3];
            sm_only_own_ = true;
            for (int pass = 0; pass < 3; ++pass) {
                mesh_ = pass == 0 ? ma : mb;
                begin_cmd();
                upload_mesh_vb();
                const Mat4 a4 = anchor4();
                Mat4 D = identity();
                if (pass == 2 && res.active) D = sm_mat(res.R, res.t);
                std::array<Mat4, 2> proj, view, sky;
                for (int e = 0; e < 2; ++e) {
                    const float side = (e == 0 ? -0.5f : 0.5f) * ipd;
                    const Mat4 world_from_eye = mul(head, translation(side, 0, 0));
                    XrFovf fov{-hfov * 0.5f * d2r, hfov * 0.5f * d2r, vfov * 0.5f * d2r, -vfov * 0.5f * d2r};
                    proj[e] = projection(fov, 0.05f, host_far_plane());
                    view[e] = mul(inverse_rigid(world_from_eye), mul(D, a4));
                    sky[e] = view[e];
                }
                record_eyes({0, 0}, proj, view, sky, true, nullptr);
                end_submit();
                vk_check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle");
                own_pic[pass].assign(readback_ptr_, readback_ptr_ + static_cast<std::size_t>(eyes_[0].w) * eyes_[0].h * 4 * 2);
                if (pass == 0) write_ppm(A, "smooth_ownonly_A");
            }
            sm_only_own_ = false;
            const std::uint32_t w = eyes_[0].w, h = eyes_[0].h;
            sm_own_mask_.assign(static_cast<std::size_t>(w) * h * 2, 0);   // the aircraft (and what is attached) in A's own-only picture: pixels that differ from its clear colour
            for (std::size_t i = 0; i < sm_own_mask_.size(); ++i) {
                const std::uint8_t *a = &own_pic[0][i * 4], *g0 = &own_pic[0][0];
                sm_own_mask_[i] = (std::abs(int(a[0]) - g0[0]) > 4 || std::abs(int(a[1]) - g0[1]) > 4 || std::abs(int(a[2]) - g0[2]) > 4) ? 1 : 0;
            }
            std::size_t covered = 0, d_on = 0, d_off = 0, d_off32 = 0;
            for (std::size_t i = 0; i < static_cast<std::size_t>(w) * h * 2; ++i) {
                const std::uint8_t *a = &own_pic[0][i * 4], *b = &own_pic[1][i * 4], *c = &own_pic[2][i * 4];
                const std::uint8_t *g0 = &own_pic[0][0], *g1 = &own_pic[1][0];   // the clear colour = pixel 0 of each picture
                const bool cov = std::abs(int(a[0]) - g0[0]) > 4 || std::abs(int(a[1]) - g0[1]) > 4 || std::abs(int(a[2]) - g0[2]) > 4 || std::abs(int(b[0]) - g1[0]) > 4 || std::abs(int(b[1]) - g1[1]) > 4 || std::abs(int(b[2]) - g1[2]) > 4;
                covered += cov;
                int m1 = 0, m2 = 0;
                for (int k = 0; k < 3; ++k) m1 = std::max(m1, std::abs(int(a[k]) - int(b[k]))), m2 = std::max(m2, std::abs(int(a[k]) - int(c[k])));
                d_on += m1 > 8, d_off += m2 > 8, d_off32 += m2 > 32;
            }
            std::fprintf(stderr, "[skyo-smooth-test] field %llu OWN-ONLY pictures (the aircraft alone, 2 eyes %ux%u): pixels that are not background %zu | A vs B drawn with the classifier (no D): %zu differ by > 8/255 (%.2f%%) = the aircraft's own move between the two fields | A vs B drawn WITHOUT the classifier (D applied): %zu differ by > 8 (%.2f%%), %zu by > 32\n",
                         static_cast<unsigned long long>(A), w, h, covered, d_on, covered ? 100.0 * static_cast<double>(d_on) / static_cast<double>(covered) : 0.0, d_off, covered ? 100.0 * static_cast<double>(d_off) / static_cast<double>(covered) : 0.0, d_off32);
        }
        // pixel comparison
        const std::uint32_t w = eyes_[0].w, h = eyes_[0].h;
        std::vector<std::uint8_t> diff(static_cast<std::size_t>(w) * 2 * h * 3);
        std::size_t tot = 0, gt8 = 0, gt32 = 0, ctot = 0, cgt8 = 0, cgt32 = 0;
        std::size_t mtot[2] = {0, 0}, m8[2] = {0, 0}, m32[2] = {0, 0};   // [0] world (outside the aircraft's mask), [1] the aircraft and what is attached
        double sum = 0, csum = 0, msum[2] = {0, 0};
        for (std::uint32_t e = 0; e < 2; ++e)
            for (std::uint32_t y = 0; y < h; ++y)
                for (std::uint32_t x = 0; x < w; ++x) {
                    const std::size_t i = (static_cast<std::size_t>(e) * w * h + static_cast<std::size_t>(y) * w + x) * 4;
                    int mx = 0;
                    for (int c = 0; c < 3; ++c) mx = std::max(mx, std::abs(int(sm_pic_[0][i + c]) - int(sm_pic_[1][i + c])));
                    const bool centre = x >= w / 10 && x < w - w / 10 && y >= h / 10 && y < h - h / 10;
                    ++tot, sum += mx, gt8 += mx > 8, gt32 += mx > 32;
                    if (sm_own_mask_.size() == static_cast<std::size_t>(w) * h * 2) { const int mk = sm_own_mask_[(static_cast<std::size_t>(e) * w * h + static_cast<std::size_t>(y) * w + x)]; ++mtot[mk], msum[mk] += mx, m8[mk] += mx > 8, m32[mk] += mx > 32; }
                    if (centre) ++ctot, csum += mx, cgt8 += mx > 8, cgt32 += mx > 32;
                    std::uint8_t *o = &diff[(static_cast<std::size_t>(y) * w * 2 + e * w + x) * 3];
                    o[0] = o[1] = o[2] = static_cast<std::uint8_t>(std::min(255, mx * 4));
                }
        char name[512];
        std::snprintf(name, sizeof name, "%s/smooth_diff_%llu.ppm", dump_dir_.c_str(), static_cast<unsigned long long>(A));
        if (std::FILE *f = std::fopen(name, "wb")) { std::fprintf(f, "P6\n%u %u\n255\n", w * 2, h); std::fwrite(diff.data(), 1, diff.size(), f); std::fclose(f); }
        std::fprintf(stderr, "[skyo-smooth-test] field %llu PIXELS (A normal vs B moved to A, both eyes %ux%u): all: mean |d| %.3f, >8/255 %.3f%%, >32/255 %.3f%% | centre 80%%: mean %.3f, >8 %.3f%%, >32 %.3f%% | difference image x4: %s\n",
                     static_cast<unsigned long long>(A), w, h, sum / static_cast<double>(tot), 100.0 * static_cast<double>(gt8) / static_cast<double>(tot), 100.0 * static_cast<double>(gt32) / static_cast<double>(tot),
                     csum / static_cast<double>(ctot), 100.0 * static_cast<double>(cgt8) / static_cast<double>(ctot), 100.0 * static_cast<double>(cgt32) / static_cast<double>(ctot), name);
        std::fprintf(stderr, "[skyo-smooth-test] field %llu SPLIT: aircraft + attached (mask of A's own-only picture) %zu px: mean |d| %.3f, >8/255 %.3f%%, >32/255 %.3f%% | world (the rest) %zu px: mean %.3f, >8 %.3f%%, >32 %.3f%%\n", static_cast<unsigned long long>(A), mtot[1], mtot[1] ? msum[1] / static_cast<double>(mtot[1]) : 0.0,
                     mtot[1] ? 100.0 * static_cast<double>(m8[1]) / static_cast<double>(mtot[1]) : 0.0, mtot[1] ? 100.0 * static_cast<double>(m32[1]) / static_cast<double>(mtot[1]) : 0.0, mtot[0], mtot[0] ? msum[0] / static_cast<double>(mtot[0]) : 0.0,
                     mtot[0] ? 100.0 * static_cast<double>(m8[0]) / static_cast<double>(mtot[0]) : 0.0, mtot[0] ? 100.0 * static_cast<double>(m32[0]) / static_cast<double>(mtot[0]) : 0.0);
        // classifier score: a prim of B is "fixed" when all three vertices coincide (1 cm) with a vertex of A in the un-steered frame
        std::unordered_multimap<std::uint64_t, std::array<double, 3>> cells;
        auto hk = [](const std::int64_t c[3]) { return static_cast<std::uint64_t>(c[0] * 73856093LL ^ c[1] * 19349663LL ^ c[2] * 83492791LL); };
        for (const Draw &d : ma->world)
            for (std::uint32_t i = 0; i < d.count; ++i) { double p[3]; sm_unsteer(*ma, ma->verts[d.first + i], p); std::int64_t c[3]; cell_key(p, c); cells.insert({hk(c), {p[0], p[1], p[2]}}); }
        std::size_t prims = 0, fixed = 0, own = 0, tp = 0;
        double fixed_far = 0;
        struct Mism { std::size_t n = 0; double c[3] = {0, 0, 0}; };
        std::map<std::tuple<int, int, int, unsigned long long>, Mism> mism;
        for (const Draw &d : mb->world)
            for (std::uint32_t i = 0; i + 2 < d.count + 0u; i += 3) {
                ++prims;
                bool all = true;
                for (int k = 0; k < 3 && all; ++k) {
                    double p[3];
                    sm_unsteer(*mb, mb->verts[d.first + i + k], p);
                    std::int64_t c[3];
                    cell_key(p, c);
                    bool hit = false;
                    for (int dx = -1; dx <= 1 && !hit; ++dx)
                        for (int dy = -1; dy <= 1 && !hit; ++dy)
                            for (int dz = -1; dz <= 1 && !hit; ++dz) {
                                const std::int64_t cc[3] = {c[0] + dx, c[1] + dy, c[2] + dz};
                                auto r = cells.equal_range(hk(cc));
                                for (auto it = r.first; it != r.second; ++it)
                                    if (std::fabs(it->second[0] - p[0]) < 0.01 && std::fabs(it->second[1] - p[1]) < 0.01 && std::fabs(it->second[2] - p[2]) < 0.01) { hit = true; break; }
                            }
                    all = hit;
                }
                const bool is_own = d.own != 0;
                fixed += all, own += is_own, tp += all && is_own;
                if (all != is_own) {   // SKYO_VR_OWN_AUDIT: which draws disagree with the camera-fixed test (fixed but not classified / classified but not fixed), by (texture hash, blend, class)
                    double p3[3] = {0, 0, 0};
                    for (int k = 0; k < 3; ++k) { double q[3]; sm_unsteer(*mb, mb->verts[d.first + i + k], q); for (int j = 0; j < 3; ++j) p3[j] += q[j] / 3.0; }
                    auto &m = mism[std::make_tuple(all ? 1 : 0, static_cast<int>(d.own), static_cast<int>(d.key.blend), static_cast<unsigned long long>(d.key.tex))];
                    ++m.n, m.c[0] += p3[0], m.c[1] += p3[1], m.c[2] += p3[2];
                }
                if (all) { double p[3]; sm_unsteer(*mb, mb->verts[d.first + i], p); fixed_far = std::max(fixed_far, std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2])); }
            }
        std::fprintf(stderr, "[skyo-smooth-test] field %llu CLASSIFIER: world prims in mesh B %zu | fixed in the un-steered camera frame between the two fields (= attached to the aircraft) %zu (farthest %.1f m from the eye) | classified own %zu | both %zu | fixed but not classified %zu | classified but not fixed %zu\n",
                     static_cast<unsigned long long>(A), prims, fixed, fixed_far, own, tp, fixed - tp, own - tp);
        for (const auto &kv : mism)
            std::fprintf(stderr, "[skyo-smooth-test] field %llu MISMATCH %s: draw class %d blend %d tex %016llx: %zu prims, mean centre (game metres from the eye, un-steered) %.2f %.2f %.2f\n", static_cast<unsigned long long>(A), std::get<0>(kv.first) ? "FIXED but not classified" : "classified but NOT fixed",
                         std::get<1>(kv.first), std::get<2>(kv.first), std::get<3>(kv.first), kv.second.n, kv.second.c[0] / kv.second.n, kv.second.c[1] / kv.second.n, kv.second.c[2] / kv.second.n);
        mesh_ = keep;
        if (mesh_) { begin_cmd(); upload_mesh_vb(); end_submit(); vk_check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle"); }
    }
    void smooth_test_step(float yaw, float pitch, float px, float py, float pz, float hfov, float vfov, float ipd) {
        if (g_test_fields.empty() || dump_dir_.empty()) return;
        sm_lock_ = false;   // B303: this test builds its own correction: the cockpit and the dash at the newest field
        for (std::uint64_t A : g_test_fields) {
            if (std::find(sm_test_done_.begin(), sm_test_done_.end(), A) != sm_test_done_.end()) continue;
            smooth_pair_test(A, yaw, pitch, px, py, pz, hfov, vfov, ipd);
        }
    }

    // ------------------------------------------------------------------------------------------------ teardown
    void destroy() {
        const auto t_exit = Clock::now();
        std::fprintf(stderr, "[skyo-vr] shutdown: stopping after %.1f s, %llu display frames, %llu meshes shown (display frames per mesh over the run: 1:%u 2:%u 3:%u 4:%u 5+:%u), session %s\n", ms_between(start_time_, t_exit) / 1000.0,
                     static_cast<unsigned long long>(frames_total_), static_cast<unsigned long long>(meshes_total_), uses_total_hist_[1], uses_total_hist_[2], uses_total_hist_[3], uses_total_hist_[4],
                     uses_total_hist_[5] + uses_total_hist_[6] + uses_total_hist_[7] + uses_total_hist_[8], session_ ? (running_ ? "running" : "not running") : "none");
        tp_.log_stats(true);
        tp_.stop();
        forest_stop();   // B232
        clutter_stop();   // B243
        if (dev_) vkDeviceWaitIdle(dev_);
        if (dev_) fl_shutdown();
        skyo::rpt::shutdown();   // B146
        if (dev_ && pcache_) {   // B9: save the pipeline cache (to a temp file, then rename)
            std::size_t n = 0;
            if (vkGetPipelineCacheData(dev_, pcache_, &n, nullptr) == VK_SUCCESS && n) {
                std::string blob(n, '\0');
                if (vkGetPipelineCacheData(dev_, pcache_, &n, blob.data()) != VK_INCOMPLETE) {
                    const std::string tmp = pcache_path_ + ".tmp";
                    { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); f.write(blob.data(), static_cast<std::streamsize>(n)); }
                    std::remove(pcache_path_.c_str());
                    if (std::rename(tmp.c_str(), pcache_path_.c_str()) == 0) std::fprintf(stderr, "[skyo-vis] pipecache saved %zu bytes\n", n);
                }
            }
        }
        if (session_ && running_) {   // ask the runtime to end the session and let it (as xr_display.cpp of VibRibbonVR does)
            std::fprintf(stderr, "[skyo-vr] shutdown: xrRequestExitSession\n");
            xrRequestExitSession(session_);
            for (int i = 0; i < 90 && running_; ++i) {
                poll_events();
                if (!running_) break;
                XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
                XrFrameState fs{XR_TYPE_FRAME_STATE};
                if (XR_FAILED(xrWaitFrame(session_, &wi, &fs))) break;
                XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
                if (XR_FAILED(xrBeginFrame(session_, &bi))) break;
                XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
                ei.displayTime = fs.predictedDisplayTime, ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
                if (XR_FAILED(xrEndFrame(session_, &ei))) break;
            }
        }
        if (session_) {
            xrDestroySession(session_);
            session_ = XR_NULL_HANDLE;
            std::fprintf(stderr, "[skyo-vr] shutdown: session ended and destroyed after %.0f ms (running_=%d)\n", ms_between(t_exit, Clock::now()), int(running_));
        }
        if (flat_) flat_teardown();   // SKYO_FLAT: the swapchain and the window surface go before SDL destroys the window
        // Vulkan objects are left to process exit (the driver frees them); only the OpenXR instance is torn down cleanly.
        if (xi_) {
            xrDestroyInstance(xi_);
            xi_ = XR_NULL_HANDLE;
            std::fprintf(stderr, "[skyo-vr] shutdown: OpenXR instance destroyed; VR shutdown complete (%.0f ms)\n", ms_between(t_exit, Clock::now()));
        } else {
            std::fprintf(stderr, "[skyo-vr] shutdown: complete (%.0f ms, no OpenXR instance)\n", ms_between(t_exit, Clock::now()));
        }
    }
};

}  // namespace

void renderer_main() {
    try {
        Renderer r;
        r.run();
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[skyo-vr] renderer failed: %s. VR is off for the rest of this run; the game keeps running flat.\n", e.what());
    } catch (...) {
        std::fprintf(stderr, "[skyo-vr] renderer failed (unknown error). VR is off for the rest of this run.\n");
    }
    g.state = kFailed;
    std::fprintf(stderr, "[skyo-vr] renderer thread finished\n");
}

}  // namespace skyovr

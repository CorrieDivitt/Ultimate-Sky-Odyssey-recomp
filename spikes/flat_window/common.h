// flat_window spike: options, statistics, the hand-over slots and the wgpu side (stand-in for PNR). See main.cpp.
// wgpu opening code from our own spikes/xr_coexist/main.cpp.
#pragma once
#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#include <vulkan/vulkan.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using Clock = std::chrono::steady_clock;
static const Clock::time_point T0 = Clock::now();
static double now_ms() { return std::chrono::duration<double, std::milli>(Clock::now() - T0).count(); }
[[noreturn]] static void die(const char *w, int r = 0) { std::printf("FAIL %s (%d)\n", w, r); std::fflush(stdout); std::_Exit(1); }
#define VK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) die(#x, r_); } while (0)

struct Stats {
    std::vector<double> v;
    void add(double x) { v.push_back(x); }
    void print(const char *name) {
        if (v.empty()) { std::printf("  %-46s no samples\n", name); return; }
        std::sort(v.begin(), v.end());
        double s = 0, q = 0;
        for (double x : v) s += x;
        s /= double(v.size());
        for (double x : v) q += (x - s) * (x - s);
        auto p = [&](double f) { return v[std::min(v.size() - 1, std::size_t(double(v.size()) * f))]; };
        std::printf("  %-46s n=%-5zu mean %7.3f sd %6.3f p50 %7.3f p95 %7.3f p99 %7.3f max %7.3f ms\n", name, v.size(), s,
                    std::sqrt(q / double(v.size())), p(.5), p(.95), p(.99), v.back());
    }
};

static uint32_t SW = 2560, SH = 1440, WW = 480, WH = 270;
static bool offscreen = false, events = true, pwait = false, validate = false, clash = false, hold = false;
static double hz = 0, secs = 12;
static std::string pm = "fifo";
static HWND g_wnd;
static std::atomic<bool> g_quit{false}, g_stopped{false};
static std::atomic<int> g_source{0};   // 0 flight, 1 pnr
static std::atomic<double> g_blocked_from{0}, g_blocked_to{0};

// hand-over: 5 slots (1 writing, 1 ready, 2 used by GPU frames, 1 spare)
constexpr int SLOTS = 5;
enum { FREE, WRITING, READY, USED };
struct Slot { VkBuffer buf; VkDeviceMemory mem; void *ptr; int state = FREE; uint32_t field = 0; double submitted = 0; };
static Slot g_slot[SLOTS];
static std::mutex g_slot_m;
static std::atomic<bool> g_slots_ready{false};

// ---------------------------------------------------------------- wgpu side (window thread)
static WGPUInstance w_inst;
static WGPUAdapter w_ad;
static WGPUDevice w_dev;
static WGPUQueue w_q;
static void open_wgpu() {
    WGPUInstanceExtras ex = {};
    ex.chain.sType = static_cast<WGPUSType>(WGPUSType_InstanceExtras);
    ex.backends = WGPUInstanceBackend_DX12;
    ex.dx12ShaderCompiler = WGPUDx12Compiler_Fxc;
    WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
    id.nextInChain = &ex.chain;
    w_inst = wgpuCreateInstance(&id);
    if (!w_inst) die("wgpu instance");
    bool done = false;
    WGPURequestAdapterOptions o = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    o.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo a = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    a.mode = WGPUCallbackMode_AllowSpontaneous;
    a.callback = [](WGPURequestAdapterStatus, WGPUAdapter x, WGPUStringView, void *u, void *d) { *static_cast<WGPUAdapter *>(u) = x; *static_cast<bool *>(d) = true; };
    a.userdata1 = &w_ad; a.userdata2 = &done;
    wgpuInstanceRequestAdapter(w_inst, &o, a);
    while (!done) wgpuInstanceProcessEvents(w_inst);
    if (!w_ad) die("wgpu adapter");
    done = false;
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    dd.uncapturedErrorCallbackInfo.callback = [](WGPUDevice const *, WGPUErrorType t, WGPUStringView m, void *, void *) {
        std::printf("[wgpu error %d] %.*s\n", int(t), int(m.length), m.data); std::fflush(stdout); };
    WGPURequestDeviceCallbackInfo c = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    c.mode = WGPUCallbackMode_AllowSpontaneous;
    c.callback = [](WGPURequestDeviceStatus, WGPUDevice x, WGPUStringView, void *u, void *d) { *static_cast<WGPUDevice *>(u) = x; *static_cast<bool *>(d) = true; };
    c.userdata1 = &w_dev; c.userdata2 = &done;
    wgpuAdapterRequestDevice(w_ad, &dd, c);
    while (!done) wgpuInstanceProcessEvents(w_inst);
    if (!w_dev) die("wgpu device");
    w_q = wgpuDeviceGetQueue(w_dev);
}

struct Read { WGPUBuffer buf; bool busy = false, ready = false; uint32_t field = 0; double t = 0; };
static Read g_read[3];
static WGPUTexture w_tex;
static WGPUTextureView w_view;
static Stats s_encode, s_memcpy, s_latency, s_poll;
static uint32_t g_fields = 0, g_no_read = 0, g_no_slot = 0, g_handed = 0;

static void start_source() {
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size = {SW, SH, 1}; td.format = WGPUTextureFormat_RGBA8Unorm;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    w_tex = wgpuDeviceCreateTexture(w_dev, &td);
    w_view = wgpuTextureCreateView(w_tex, nullptr);
    for (Read &r : g_read) {
        WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
        bd.size = uint64_t(SW) * SH * 4; bd.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
        r.buf = wgpuDeviceCreateBuffer(w_dev, &bd);
    }
}
static void clear_pass(WGPUCommandEncoder enc, WGPUTextureView view, WGPUColor colour) {
    WGPURenderPassColorAttachment c = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    c.view = view; c.loadOp = WGPULoadOp_Clear; c.storeOp = WGPUStoreOp_Store; c.clearValue = colour;
    WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rd.colorAttachmentCount = 1; rd.colorAttachments = &c;
    WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);
    wgpuRenderPassEncoderEnd(rp);
    wgpuRenderPassEncoderRelease(rp);
}
static void collect() {   // finished maps -> a Vulkan staging slot (never waits)
    const double p0 = now_ms();
    wgpuDevicePoll(w_dev, false, nullptr);
    s_poll.add(now_ms() - p0);
    for (;;) {
        Read *r = nullptr;
        for (Read &x : g_read) if (x.ready && (!r || x.field < r->field)) r = &x;
        if (!r) return;
        int s = -1;
        {
            std::lock_guard<std::mutex> l(g_slot_m);
            for (int i = 0; i < SLOTS; ++i) if (g_slot[i].state == FREE) { s = i; g_slot[i].state = WRITING; break; }
        }
        if (s >= 0) {
            const double a = now_ms();
            const uint64_t n = uint64_t(SW) * SH * 4;
            std::memcpy(g_slot[s].ptr, wgpuBufferGetConstMappedRange(r->buf, 0, n), n);
            s_memcpy.add(now_ms() - a); s_latency.add(now_ms() - r->t); ++g_handed;
            std::lock_guard<std::mutex> l(g_slot_m);
            for (Slot &o : g_slot) if (o.state == READY) o.state = FREE;   // an older picture nobody took
            g_slot[s].field = r->field; g_slot[s].submitted = r->t; g_slot[s].state = READY;
        } else ++g_no_slot;
        wgpuBufferUnmap(r->buf);
        r->busy = r->ready = false;
    }
}
static void produce() {   // one 59.94 Hz field
    ++g_fields;
    Read *r = nullptr;
    for (Read &x : g_read) if (!x.busy) { r = &x; break; }
    if (!r) { ++g_no_read; return; }
    const double a = now_ms();
    WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(w_dev, nullptr);
    clear_pass(enc, w_view, WGPUColor{20 / 255.0, (40 + g_fields % 64) / 255.0, 200 / 255.0, 1.0});
    WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    src.texture = w_tex;
    WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    dst.buffer = r->buf; dst.layout.bytesPerRow = SW * 4; dst.layout.rowsPerImage = SH;
    const WGPUExtent3D e = {SW, SH, 1};
    wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &e);
    WGPUCommandBuffer cb = wgpuCommandEncoderFinish(enc, nullptr);
    wgpuQueueSubmit(w_q, 1, &cb);
    wgpuCommandBufferRelease(cb);
    wgpuCommandEncoderRelease(enc);
    r->busy = true; r->field = g_fields; r->t = a;
    WGPUBufferMapCallbackInfo m = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    m.mode = WGPUCallbackMode_AllowProcessEvents;
    m.callback = [](WGPUMapAsyncStatus s, WGPUStringView, void *u, void *) { auto &x = *static_cast<Read *>(u); if (s == WGPUMapAsyncStatus_Success) x.ready = true; else x.busy = false; };
    m.userdata1 = r;
    wgpuBufferMapAsync(r->buf, WGPUMapMode_Read, 0, uint64_t(SW) * SH * 4, m);
    s_encode.add(now_ms() - a);
}

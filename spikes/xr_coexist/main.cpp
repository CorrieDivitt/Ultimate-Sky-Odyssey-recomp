// xr_coexist spike (Sky Odyssey VR). One process:
//  - thread "pnr":  a wgpu-native v29 device on Direct3D 12 (as PNR opens it), renders a 1280x896 RGBA8 test picture each "field",
//                   copies it texture -> MapRead buffer, maps it and memcpys it into a host-visible Vulkan staging buffer (the handoff).
//  - thread "xr":   an OpenXR instance (XR_KHR_vulkan_enable2) -> xrGetSystem -> (if a headset answers) Vulkan instance/device through
//                   OpenXR and xrCreateSession; otherwise a plain Vulkan instance/device on the same GPU so the upload can still be timed.
//                   Uploads the staging buffer to a 1280x896 VkImage (vkCmdCopyBufferToImage) and waits on a fence.
// Nothing here is PNR code. The OpenXR/Vulkan init order follows F:\VibRibbonVR\Vib-Ribbon-VR\apps\common\xr_display.cpp (MIT,
// (c) 2026 Vib-Ribbon VR contributors). Spike only: not product code.
#include <windows.h>
#include <unknwn.h>
#include <vulkan/vulkan.h>
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_VULKAN
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
constexpr uint32_t W = 1280, H = 896, BYTES = W * H * 4;  // 4,587,520 bytes; W*4 = 5120 is a multiple of 256 (no row padding)
constexpr int FIELDS = 300;
using Clock = std::chrono::steady_clock;
double ms(Clock::time_point a, Clock::time_point b) { return std::chrono::duration<double, std::milli>(b - a).count(); }

// ---- handoff between the threads: one host-visible Vulkan buffer, a simple two-state flag ----
std::mutex g_m;
std::condition_variable g_cv;
void *g_staging = nullptr;      // mapped Vulkan staging memory (set by the xr thread)
bool g_staging_ready = false;   // xr thread has the staging buffer
bool g_full = false;            // pnr thread wrote a picture, xr thread has not uploaded it yet
bool g_done = false;
uint32_t g_field = 0;

struct Stats {
    std::vector<double> v;
    void add(double x) { v.push_back(x); }
    void print(const char *name) {
        if (v.empty()) { std::printf("  %-34s (no samples)\n", name); return; }
        std::vector<double> s = v;
        std::sort(s.begin(), s.end());
        double sum = 0; for (double x : s) sum += x;
        std::printf("  %-34s n=%zu mean %.3f  median %.3f  p95 %.3f  max %.3f ms\n", name, s.size(), sum / s.size(), s[s.size() / 2],
                    s[std::min(s.size() - 1, s.size() * 95 / 100)], s.back());
    }
};

// ============================== wgpu side ==============================
WGPUInstance g_inst; WGPUDevice g_dev; WGPUQueue g_queue;

bool open_wgpu(const char *backend_name) {
    WGPUInstanceExtras extras = {};
    extras.chain.sType = static_cast<WGPUSType>(WGPUSType_InstanceExtras);
    extras.backends = std::strcmp(backend_name, "vulkan") == 0 ? WGPUInstanceBackend_Vulkan : WGPUInstanceBackend_DX12;
    extras.dx12ShaderCompiler = WGPUDx12Compiler_Fxc;
    WGPUInstanceDescriptor id = WGPU_INSTANCE_DESCRIPTOR_INIT;
    id.nextInChain = &extras.chain;
    g_inst = wgpuCreateInstance(&id);
    if (!g_inst) { std::printf("[pnr] no wgpu instance\n"); return false; }
    WGPUAdapter adapter = nullptr; bool done = false;
    WGPURequestAdapterOptions o = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    o.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo acb = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    acb.mode = WGPUCallbackMode_AllowSpontaneous;
    acb.callback = [](WGPURequestAdapterStatus s, WGPUAdapter a, WGPUStringView, void *out, void *d) {
        if (s == WGPURequestAdapterStatus_Success) *static_cast<WGPUAdapter *>(out) = a;
        *static_cast<bool *>(d) = true; };
    acb.userdata1 = &adapter; acb.userdata2 = &done;
    wgpuInstanceRequestAdapter(g_inst, &o, acb);
    while (!done) wgpuInstanceProcessEvents(g_inst);
    if (!adapter) { std::printf("[pnr] no adapter\n"); return false; }
    WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
    wgpuAdapterGetInfo(adapter, &info);
    std::printf("[pnr] wgpu adapter: %.*s on %s\n", int(info.device.length), info.device.data,
                info.backendType == WGPUBackendType_D3D12 ? "Direct3D 12" : info.backendType == WGPUBackendType_Vulkan ? "Vulkan" : "other");
    wgpuAdapterInfoFreeMembers(info);
    done = false;
    WGPUDeviceDescriptor dd = WGPU_DEVICE_DESCRIPTOR_INIT;
    WGPURequestDeviceCallbackInfo dcb = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    dcb.mode = WGPUCallbackMode_AllowSpontaneous;
    dcb.callback = [](WGPURequestDeviceStatus s, WGPUDevice d, WGPUStringView, void *out, void *f) {
        if (s == WGPURequestDeviceStatus_Success) *static_cast<WGPUDevice *>(out) = d;
        *static_cast<bool *>(f) = true; };
    dcb.userdata1 = &g_dev; dcb.userdata2 = &done;
    wgpuAdapterRequestDevice(adapter, &dd, dcb);
    while (!done) wgpuInstanceProcessEvents(g_inst);
    if (!g_dev) { std::printf("[pnr] no device\n"); return false; }
    g_queue = wgpuDeviceGetQueue(g_dev);
    return true;
}

void pnr_thread(const char *backend) {
    if (!open_wgpu(backend)) { std::lock_guard<std::mutex> l(g_m); g_done = true; g_cv.notify_all(); return; }
    WGPUTextureDescriptor td = WGPU_TEXTURE_DESCRIPTOR_INIT;
    td.size = {W, H, 1};
    td.format = WGPUTextureFormat_RGBA8Unorm;
    td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    WGPUTexture tex = wgpuDeviceCreateTexture(g_dev, &td);
    WGPUTextureView view = wgpuTextureCreateView(tex, nullptr);
    WGPUBufferDescriptor bd = WGPU_BUFFER_DESCRIPTOR_INIT;
    bd.size = BYTES;
    bd.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
    WGPUBuffer read = wgpuDeviceCreateBuffer(g_dev, &bd);
    {   // wait for the xr thread's staging buffer
        std::unique_lock<std::mutex> l(g_m);
        g_cv.wait(l, [] { return g_staging_ready || g_done; });
        if (!g_staging_ready) return;
    }
    Stats submit_to_mapped, memcpy_ms, total, wait_consumer;
    uint32_t bad = 0;
    for (int f = 0; f < FIELDS; ++f) {
        const auto t0 = Clock::now();
        // stand-in for PNR's encode_present into an offscreen target: a clear whose colour encodes the field number
        WGPURenderPassColorAttachment c = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
        c.view = view; c.loadOp = WGPULoadOp_Clear; c.storeOp = WGPUStoreOp_Store;
        c.clearValue = WGPUColor{(f & 255) / 255.0, ((f >> 8) & 255) / 255.0, 0.5, 1.0};
        WGPURenderPassDescriptor rd = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
        rd.colorAttachmentCount = 1; rd.colorAttachments = &c;
        WGPUCommandEncoder enc = wgpuDeviceCreateCommandEncoder(g_dev, nullptr);
        WGPURenderPassEncoder rp = wgpuCommandEncoderBeginRenderPass(enc, &rd);
        wgpuRenderPassEncoderEnd(rp); wgpuRenderPassEncoderRelease(rp);
        WGPUTexelCopyTextureInfo src = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT; src.texture = tex;
        WGPUTexelCopyBufferInfo dst = WGPU_TEXEL_COPY_BUFFER_INFO_INIT; dst.buffer = read;
        dst.layout.bytesPerRow = W * 4; dst.layout.rowsPerImage = H;
        const WGPUExtent3D size = {W, H, 1};
        wgpuCommandEncoderCopyTextureToBuffer(enc, &src, &dst, &size);
        WGPUCommandBuffer cmd = wgpuCommandEncoderFinish(enc, nullptr);
        wgpuQueueSubmit(g_queue, 1, &cmd);
        wgpuCommandBufferRelease(cmd); wgpuCommandEncoderRelease(enc);
        bool mapped = false;
        WGPUBufferMapCallbackInfo cb = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
        cb.mode = WGPUCallbackMode_AllowProcessEvents;
        cb.callback = [](WGPUMapAsyncStatus s, WGPUStringView, void *flag, void *) {
            if (s != WGPUMapAsyncStatus_Success) std::printf("[pnr] map failed %d\n", int(s));
            *static_cast<bool *>(flag) = true; };
        cb.userdata1 = &mapped;
        wgpuBufferMapAsync(read, WGPUMapMode_Read, 0, BYTES, cb);
        while (!mapped) { wgpuDevicePoll(g_dev, true, nullptr); wgpuInstanceProcessEvents(g_inst); }
        const auto t1 = Clock::now();
        const auto *p = static_cast<const uint8_t *>(wgpuBufferGetConstMappedRange(read, 0, BYTES));
        if (!p || p[0] != uint8_t(f & 255)) ++bad;  // check the GPU picture really arrived (R = field & 255)
        {
            std::unique_lock<std::mutex> l(g_m);
            const auto w0 = Clock::now();
            g_cv.wait(l, [] { return !g_full || g_done; });  // single slot: wait for the consumer (spike only; product = triple buffer)
            wait_consumer.add(ms(w0, Clock::now()));
            const auto m0 = Clock::now();
            if (p) std::memcpy(g_staging, p, BYTES);
            memcpy_ms.add(ms(m0, Clock::now()));
            g_full = true; g_field = f;
        }
        g_cv.notify_all();
        wgpuBufferUnmap(read);
        submit_to_mapped.add(ms(t0, t1));
        total.add(ms(t0, Clock::now()));
    }
    { std::lock_guard<std::mutex> l(g_m); g_done = true; }
    g_cv.notify_all();
    std::printf("[pnr] %d fields, %u with a wrong first byte\n", FIELDS, bad);
    submit_to_mapped.print("wgpu render+copy+map wait");
    memcpy_ms.print("memcpy mapped -> VK staging (4.6MB)");
    wait_consumer.print("(wait for xr thread, not cost)");
    total.print("pnr side total per field");
}

// ============================== OpenXR + Vulkan side ==============================
const char *xr_str(XrResult r) {
    switch (r) {
    case XR_SUCCESS: return "XR_SUCCESS";
    case XR_ERROR_FORM_FACTOR_UNAVAILABLE: return "XR_ERROR_FORM_FACTOR_UNAVAILABLE";
    case XR_ERROR_FORM_FACTOR_UNSUPPORTED: return "XR_ERROR_FORM_FACTOR_UNSUPPORTED";
    case XR_ERROR_RUNTIME_UNAVAILABLE: return "XR_ERROR_RUNTIME_UNAVAILABLE";
    case XR_ERROR_RUNTIME_FAILURE: return "XR_ERROR_RUNTIME_FAILURE";
    case XR_ERROR_EXTENSION_NOT_PRESENT: return "XR_ERROR_EXTENSION_NOT_PRESENT";
    case XR_ERROR_INSTANCE_LOST: return "XR_ERROR_INSTANCE_LOST";
    default: return "(other)";
    }
}

struct Vk {
    VkInstance inst = VK_NULL_HANDLE; VkPhysicalDevice gpu = VK_NULL_HANDLE; VkDevice dev = VK_NULL_HANDLE;
    uint32_t family = 0; VkQueue queue = VK_NULL_HANDLE;
};

uint32_t graphics_family(VkPhysicalDevice gpu) {
    uint32_t n = 0; vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
    std::vector<VkQueueFamilyProperties> f(n); vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, f.data());
    for (uint32_t i = 0; i < n; ++i) if (f[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) return i;
    return UINT32_MAX;
}

bool plain_vulkan(Vk &vk) {  // no headset: the same kind of device, made without OpenXR
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ci.pApplicationInfo = &app;
    if (vkCreateInstance(&ci, nullptr, &vk.inst) != VK_SUCCESS) return false;
    uint32_t n = 0; vkEnumeratePhysicalDevices(vk.inst, &n, nullptr);
    std::vector<VkPhysicalDevice> g(n); vkEnumeratePhysicalDevices(vk.inst, &n, g.data());
    for (auto p : g) { VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(p, &pr);
        if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { vk.gpu = p; break; } }
    if (!vk.gpu && n) vk.gpu = g[0];
    if (!vk.gpu) return false;
    vk.family = graphics_family(vk.gpu);
    const float pri = 1.0f;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qi.queueFamilyIndex = vk.family; qi.queueCount = 1; qi.pQueuePriorities = &pri;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi;
    if (vkCreateDevice(vk.gpu, &di, nullptr, &vk.dev) != VK_SUCCESS) return false;
    vkGetDeviceQueue(vk.dev, vk.family, 0, &vk.queue);
    return true;
}

uint32_t mem_type(VkPhysicalDevice gpu, uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(gpu, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}

void xr_thread() {
    std::printf("[xr] thread %lu\n", GetCurrentThreadId());
    XrInstance xi = XR_NULL_HANDLE; XrSystemId sys = XR_NULL_SYSTEM_ID; XrSession session = XR_NULL_HANDLE;
    Vk vk; bool via_xr = false;
    uint32_t n = 0;
    XrResult r = xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr);
    std::printf("[xr] xrEnumerateInstanceExtensionProperties: %d %s, %u extensions\n", int(r), xr_str(r), n);
    std::vector<XrExtensionProperties> ext(n, {XR_TYPE_EXTENSION_PROPERTIES});
    if (n) xrEnumerateInstanceExtensionProperties(nullptr, n, &n, ext.data());
    bool has_vk2 = false, has_d3d12 = false, has_d3d11 = false, has_gl = false, has_vk1 = false;
    for (auto &e : ext) {
        has_vk2 |= !std::strcmp(e.extensionName, XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME);
        has_vk1 |= !std::strcmp(e.extensionName, XR_KHR_VULKAN_ENABLE_EXTENSION_NAME);
        has_d3d12 |= !std::strcmp(e.extensionName, "XR_KHR_D3D12_enable");
        has_d3d11 |= !std::strcmp(e.extensionName, "XR_KHR_D3D11_enable");
        has_gl |= !std::strcmp(e.extensionName, "XR_KHR_opengl_enable");
    }
    std::printf("[xr] graphics bindings offered: vulkan_enable2=%d vulkan_enable=%d D3D12=%d D3D11=%d opengl=%d\n", has_vk2, has_vk1, has_d3d12, has_d3d11, has_gl);
    if (getenv("XR_COEXIST_LIST_EXT")) for (auto &e : ext) std::printf("[xr]   %s v%u\n", e.extensionName, e.extensionVersion);
    if (has_vk2) {
        const char *exts[] = {XR_KHR_VULKAN_ENABLE2_EXTENSION_NAME};
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        std::strcpy(ci.applicationInfo.applicationName, "xr_coexist spike");
        std::strcpy(ci.applicationInfo.engineName, "none");
        ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
        ci.enabledExtensionCount = 1; ci.enabledExtensionNames = exts;
        r = xrCreateInstance(&ci, &xi);
        std::printf("[xr] xrCreateInstance: %d %s\n", int(r), xr_str(r));
        if (XR_SUCCEEDED(r)) {
            XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES}; xrGetInstanceProperties(xi, &ip);
            std::printf("[xr] runtime: %s %u.%u.%u\n", ip.runtimeName, XR_VERSION_MAJOR(ip.runtimeVersion), XR_VERSION_MINOR(ip.runtimeVersion), XR_VERSION_PATCH(ip.runtimeVersion));
            XrSystemGetInfo gi{XR_TYPE_SYSTEM_GET_INFO}; gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
            r = xrGetSystem(xi, &gi, &sys);
            std::printf("[xr] xrGetSystem(HMD): %d %s\n", int(r), xr_str(r));
        }
    }
    if (sys != XR_NULL_SYSTEM_ID) {  // a headset answered: the VibRibbonVR order (xr_display.cpp create_vulkan / create_session)
        PFN_xrGetVulkanGraphicsRequirements2KHR req_f; PFN_xrCreateVulkanInstanceKHR ci_f; PFN_xrGetVulkanGraphicsDevice2KHR gd_f; PFN_xrCreateVulkanDeviceKHR cd_f;
        xrGetInstanceProcAddr(xi, "xrGetVulkanGraphicsRequirements2KHR", (PFN_xrVoidFunction *)&req_f);
        xrGetInstanceProcAddr(xi, "xrCreateVulkanInstanceKHR", (PFN_xrVoidFunction *)&ci_f);
        xrGetInstanceProcAddr(xi, "xrGetVulkanGraphicsDevice2KHR", (PFN_xrVoidFunction *)&gd_f);
        xrGetInstanceProcAddr(xi, "xrCreateVulkanDeviceKHR", (PFN_xrVoidFunction *)&cd_f);
        XrGraphicsRequirementsVulkan2KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR};
        r = req_f(xi, sys, &req);
        std::printf("[xr] requirements: %d, Vulkan %u.%u .. %u.%u\n", int(r), XR_VERSION_MAJOR(req.minApiVersionSupported), XR_VERSION_MINOR(req.minApiVersionSupported),
                    XR_VERSION_MAJOR(req.maxApiVersionSupported), XR_VERSION_MINOR(req.maxApiVersionSupported));
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo vi{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; vi.pApplicationInfo = &app;
        XrVulkanInstanceCreateInfoKHR xci{XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR};
        xci.systemId = sys; xci.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr; xci.vulkanCreateInfo = &vi;
        VkResult vr = VK_SUCCESS;
        r = ci_f(xi, &xci, &vk.inst, &vr);
        std::printf("[xr] xrCreateVulkanInstanceKHR: %d / vk %d\n", int(r), int(vr));
        XrVulkanGraphicsDeviceGetInfoKHR gdi{XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR}; gdi.systemId = sys; gdi.vulkanInstance = vk.inst;
        gd_f(xi, &gdi, &vk.gpu);
        vk.family = graphics_family(vk.gpu);
        const float pri = 1.0f;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO}; qi.queueFamilyIndex = vk.family; qi.queueCount = 1; qi.pQueuePriorities = &pri;
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO}; di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi;
        XrVulkanDeviceCreateInfoKHR xd{XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR};
        xd.systemId = sys; xd.pfnGetInstanceProcAddr = &vkGetInstanceProcAddr; xd.vulkanPhysicalDevice = vk.gpu; xd.vulkanCreateInfo = &di;
        r = cd_f(xi, &xd, &vk.dev, &vr);
        std::printf("[xr] xrCreateVulkanDeviceKHR: %d / vk %d\n", int(r), int(vr));
        vkGetDeviceQueue(vk.dev, vk.family, 0, &vk.queue);
        XrGraphicsBindingVulkan2KHR b{XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR};
        b.instance = vk.inst; b.physicalDevice = vk.gpu; b.device = vk.dev; b.queueFamilyIndex = vk.family; b.queueIndex = 0;
        XrSessionCreateInfo si{XR_TYPE_SESSION_CREATE_INFO}; si.next = &b; si.systemId = sys;
        r = xrCreateSession(xi, &si, &session);
        std::printf("[xr] xrCreateSession: %d %s\n", int(r), xr_str(r));
        via_xr = true;
    } else {
        std::printf("[xr] no headset system: making a plain Vulkan device instead (to time the upload)\n");
        if (!plain_vulkan(vk)) { std::printf("[xr] plain Vulkan failed\n"); std::lock_guard<std::mutex> l(g_m); g_done = true; g_cv.notify_all(); return; }
    }
    VkPhysicalDeviceProperties pr; vkGetPhysicalDeviceProperties(vk.gpu, &pr);
    std::printf("[xr] Vulkan device: %s (%s)\n", pr.deviceName, via_xr ? "made through OpenXR" : "plain");

    // staging buffer (host visible, coherent) + device-local image 1280x896 RGBA8
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size = BYTES; bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VkBuffer buf; vkCreateBuffer(vk.dev, &bi, nullptr, &buf);
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(vk.dev, buf, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(vk.gpu, mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory bmem; vkAllocateMemory(vk.dev, &ai, nullptr, &bmem); vkBindBufferMemory(vk.dev, buf, bmem, 0);
    void *mapped = nullptr; vkMapMemory(vk.dev, bmem, 0, BYTES, 0, &mapped);
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO}; ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_R8G8B8A8_UNORM;
    ii.extent = {W, H, 1}; ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImage img; vkCreateImage(vk.dev, &ii, nullptr, &img);
    vkGetImageMemoryRequirements(vk.dev, img, &mr);
    ai.allocationSize = mr.size; ai.memoryTypeIndex = mem_type(vk.gpu, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkDeviceMemory imem; vkAllocateMemory(vk.dev, &ai, nullptr, &imem); vkBindImageMemory(vk.dev, img, imem, 0);
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pci.queueFamilyIndex = vk.family;
    VkCommandPool pool; vkCreateCommandPool(vk.dev, &pci, nullptr, &pool);
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO}; cai.commandPool = pool; cai.commandBufferCount = 1;
    VkCommandBuffer cmd; vkAllocateCommandBuffers(vk.dev, &cai, &cmd);
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fence; vkCreateFence(vk.dev, &fci, nullptr, &fence);
    { std::lock_guard<std::mutex> l(g_m); g_staging = mapped; g_staging_ready = true; }
    g_cv.notify_all();

    Stats upload; uint32_t uploads = 0; bool first = true;
    for (;;) {
        {
            std::unique_lock<std::mutex> l(g_m);
            g_cv.wait(l, [] { return g_full || g_done; });
            if (!g_full) break;
            const auto t0 = Clock::now();
            VkCommandBufferBeginInfo cbi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; cbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            vkResetCommandBuffer(cmd, 0); vkBeginCommandBuffer(cmd, &cbi);
            VkImageMemoryBarrier ib{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            ib.oldLayout = first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL; ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; ib.image = img;
            ib.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}; ib.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
            VkBufferImageCopy rg{}; rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; rg.imageExtent = {W, H, 1};
            vkCmdCopyBufferToImage(cmd, buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
            ib.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; ib.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            ib.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; ib.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &ib);
            vkEndCommandBuffer(cmd);
            VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO}; s.commandBufferCount = 1; s.pCommandBuffers = &cmd;
            vkQueueSubmit(vk.queue, 1, &s, fence);
            vkWaitForFences(vk.dev, 1, &fence, VK_TRUE, UINT64_MAX); vkResetFences(vk.dev, 1, &fence);
            upload.add(ms(t0, Clock::now()));
            first = false; ++uploads; g_full = false;
        }
        g_cv.notify_all();
    }
    std::printf("[xr] %u uploads\n", uploads);
    upload.print("VK staging -> VkImage upload+fence");
    vkDeviceWaitIdle(vk.dev);
    if (session) xrDestroySession(session);
    if (xi) xrDestroyInstance(xi);
}
}  // namespace

int main(int argc, char **argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    const char *backend = argc > 1 ? argv[1] : "dx12";
    std::printf("xr_coexist spike: wgpu backend %s, %ux%u RGBA8 = %u bytes per field, %d fields\n", backend, W, H, BYTES, FIELDS);
    const auto t0 = Clock::now();
    std::thread xr(xr_thread), pnr(pnr_thread, backend);
    pnr.join(); xr.join();
    std::printf("done in %.0f ms\n", ms(t0, Clock::now()));
    return 0;
}

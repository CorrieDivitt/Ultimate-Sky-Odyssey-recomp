// flat_window spike (Sky Odyssey): option (a) of docs/FLAT_WINDOW.md. One process, one window, ONE swapchain (Vulkan, ours).
//  - window thread = stand-in for PNR's window + drawing thread: pumps messages, and at 59.94 Hz renders a test picture with a wgpu-native
//    Direct3D 12 device that has NO surface, maps it asynchronously and memcpys it into a Vulkan staging slot (common.h).
//  - render thread = stand-in for our renderer: owns the swapchain and always presents; source "flight" is drawn per display frame,
//    source "pnr" is the newest handed-over picture, scaled into a 4:3 box.
// Colours: flight = red, PNR picture = blue with the field number in green. Two pixels of each presented image are read back, and the real
// screen is sampled at the window's centre (on-screen runs), so a black, torn or stale frame is counted.
// Spike only, not product code. The window never takes the focus, makes no sound and closes by itself.
#include "common.h"

static VkInstance vi;
static VkPhysicalDevice vg;
static VkDevice vd;
static VkQueue vq;
static VkSurfaceKHR vs;
static uint32_t vf = 0;
static std::atomic<int> g_val_err{0}, g_val_warn{0};
static float ts_period = 1;
static bool have_pwait = false;
static PFN_vkWaitForPresentKHR p_wait;

static VKAPI_ATTR VkBool32 VKAPI_CALL dbg(VkDebugUtilsMessageSeverityFlagBitsEXT s, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT *d, void *) {
    const bool e = s & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    const int n = e ? ++g_val_err : ++g_val_warn;
    if (n <= 4) { std::printf("[validation %s at %.0f ms] %s\n", e ? "ERROR" : "warning", now_ms(), d->pMessage); std::fflush(stdout); }
    return VK_FALSE;
}
static uint32_t mem_type(uint32_t bits, VkMemoryPropertyFlags w) {
    VkPhysicalDeviceMemoryProperties m;
    vkGetPhysicalDeviceMemoryProperties(vg, &m);
    for (uint32_t i = 0; i < m.memoryTypeCount; ++i) if ((bits >> i & 1) && (m.memoryTypes[i].propertyFlags & w) == w) return i;
    die("memory type");
}
static void make_buffer(VkDeviceSize n, VkBufferUsageFlags u, VkBuffer &b, VkDeviceMemory &m, void **p) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = n; bi.usage = u;
    VK(vkCreateBuffer(vd, &bi, nullptr, &b));
    VkMemoryRequirements q;
    vkGetBufferMemoryRequirements(vd, b, &q);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    a.allocationSize = q.size;
    a.memoryTypeIndex = mem_type(q.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VK(vkAllocateMemory(vd, &a, nullptr, &m));
    VK(vkBindBufferMemory(vd, b, m, 0));
    VK(vkMapMemory(vd, m, 0, n, 0, p));
}
static void open_vulkan() {
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.apiVersion = VK_API_VERSION_1_1;   // as src/vr
    std::vector<const char *> ie = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME};
    const char *layer = "VK_LAYER_KHRONOS_validation";
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &ai;
    if (validate) { ie.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME); ci.enabledLayerCount = 1; ci.ppEnabledLayerNames = &layer; }
    ci.enabledExtensionCount = uint32_t(ie.size()); ci.ppEnabledExtensionNames = ie.data();
    VK(vkCreateInstance(&ci, nullptr, &vi));
    if (validate) {
        VkDebugUtilsMessengerCreateInfoEXT d{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        d.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
        d.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT;
        d.pfnUserCallback = dbg;
        VkDebugUtilsMessengerEXT m;
        VK(reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(vi, "vkCreateDebugUtilsMessengerEXT"))(vi, &d, nullptr, &m));
    }
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(vi, &n, nullptr);
    std::vector<VkPhysicalDevice> g(n);
    vkEnumeratePhysicalDevices(vi, &n, g.data());
    VkPhysicalDeviceProperties pr{};
    for (auto p : g) { vkGetPhysicalDeviceProperties(p, &pr); if (pr.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { vg = p; break; } }
    if (!vg) die("no discrete GPU");
    ts_period = pr.limits.timestampPeriod;
    VkWin32SurfaceCreateInfoKHR si{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
    si.hinstance = GetModuleHandle(nullptr); si.hwnd = g_wnd;
    VK(vkCreateWin32SurfaceKHR(vi, &si, nullptr, &vs));
    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vg, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qf(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(vg, &qn, qf.data());
    for (vf = 0; vf < qn; ++vf) { VkBool32 ok = 0; vkGetPhysicalDeviceSurfaceSupportKHR(vg, vf, vs, &ok); if (ok && (qf[vf].queueFlags & VK_QUEUE_GRAPHICS_BIT)) break; }
    if (vf == qn) die("no presenting queue");
    uint32_t en = 0;
    vkEnumerateDeviceExtensionProperties(vg, nullptr, &en, nullptr);
    std::vector<VkExtensionProperties> ex(en);
    vkEnumerateDeviceExtensionProperties(vg, nullptr, &en, ex.data());
    int f = 0;
    for (auto &e : ex) f += !std::strcmp(e.extensionName, "VK_KHR_present_id") || !std::strcmp(e.extensionName, "VK_KHR_present_wait");
    have_pwait = f == 2 && pwait;
    std::vector<const char *> de = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    if (have_pwait) { de.push_back("VK_KHR_present_id"); de.push_back("VK_KHR_present_wait"); }
    VkPhysicalDevicePresentWaitFeaturesKHR pw{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_WAIT_FEATURES_KHR, nullptr, VK_TRUE};
    VkPhysicalDevicePresentIdFeaturesKHR pi{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PRESENT_ID_FEATURES_KHR, &pw, VK_TRUE};
    const float one = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qi.queueFamilyIndex = vf; qi.queueCount = 1; qi.pQueuePriorities = &one;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    if (have_pwait) di.pNext = &pi;
    di.queueCreateInfoCount = 1; di.pQueueCreateInfos = &qi;
    di.enabledExtensionCount = uint32_t(de.size()); di.ppEnabledExtensionNames = de.data();
    VK(vkCreateDevice(vg, &di, nullptr, &vd));
    vkGetDeviceQueue(vd, vf, 0, &vq);
    if (have_pwait) p_wait = reinterpret_cast<PFN_vkWaitForPresentKHR>(vkGetDeviceProcAddr(vd, "vkWaitForPresentKHR"));
    std::printf("vulkan: %s, present_wait %s\n", pr.deviceName, have_pwait ? "used" : "not used");
}

static VkSwapchainKHR sc = VK_NULL_HANDLE;
static std::vector<VkImage> sc_img;
static std::vector<VkSemaphore> sc_done;   // one per swapchain image
static VkExtent2D sc_ext{};
static uint32_t g_made = 0;
static Stats s_make;
static VkResult make_swapchain() {   // VK_NOT_READY: minimised
    const double a = now_ms();
    VkSurfaceCapabilitiesKHR c;
    VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vg, vs, &c);
    if (r) return r;
    if (!c.currentExtent.width || !c.currentExtent.height) return VK_NOT_READY;
    vkDeviceWaitIdle(vd);
    VkSwapchainCreateInfoKHR i{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
    i.surface = vs;
    i.minImageCount = std::max(3u, c.minImageCount);
    if (c.maxImageCount) i.minImageCount = std::min(i.minImageCount, c.maxImageCount);
    i.imageFormat = VK_FORMAT_B8G8R8A8_UNORM; i.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    i.imageExtent = c.currentExtent; i.imageArrayLayers = 1;
    i.imageUsage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    i.preTransform = c.currentTransform; i.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    i.presentMode = pm == "mailbox" ? VK_PRESENT_MODE_MAILBOX_KHR : pm == "immediate" ? VK_PRESENT_MODE_IMMEDIATE_KHR : VK_PRESENT_MODE_FIFO_KHR;
    i.clipped = VK_TRUE; i.oldSwapchain = sc;
    VkSwapchainKHR n = VK_NULL_HANDLE;
    r = vkCreateSwapchainKHR(vd, &i, nullptr, &n);
    if (r) return r;
    if (sc) vkDestroySwapchainKHR(vd, sc, nullptr);
    sc = n; sc_ext = c.currentExtent;
    uint32_t k = 0;
    vkGetSwapchainImagesKHR(vd, sc, &k, nullptr);
    sc_img.resize(k);
    vkGetSwapchainImagesKHR(vd, sc, &k, sc_img.data());
    for (auto s : sc_done) vkDestroySemaphore(vd, s, nullptr);
    sc_done.resize(k);
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (auto &s : sc_done) VK(vkCreateSemaphore(vd, &si, nullptr, &s));
    ++g_made;
    s_make.add(now_ms() - a);
    return VK_SUCCESS;
}

constexpr VkImageLayout L_UNDEF = VK_IMAGE_LAYOUT_UNDEFINED, L_DST = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, L_SRC = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
constexpr VkAccessFlags A_W = VK_ACCESS_TRANSFER_WRITE_BIT, A_R = VK_ACCESS_TRANSFER_READ_BIT;
constexpr VkImageSubresourceLayers LAYER{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
static void barrier(VkCommandBuffer c, VkImage i, VkImageLayout a, VkImageLayout b, VkAccessFlags sa, VkAccessFlags da) {
    VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    m.oldLayout = a; m.newLayout = b; m.srcAccessMask = sa; m.dstAccessMask = da;
    m.srcQueueFamilyIndex = m.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    m.image = i; m.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
}

static Stats s_loop, s_shown, s_switch, s_gpucopy, s_gpuframe, s_cpu, s_age, s_blocked;
static std::atomic<uint32_t> g_presents{0};
static uint32_t g_wrong = 0, g_torn = 0, g_back = 0, g_switches = 0, g_lost = 0, g_taken = 0;

struct Frame {
    VkCommandBuffer cb; VkFence fence; VkSemaphore acq; VkBuffer rb; VkDeviceMemory rm; uint8_t *rp; VkQueryPool qp;
    int slot = -1, src = 0;
    bool live = false, copied = false;
};

static void render_loop() {
    Frame fr[2];
    VkCommandPool pool;
    VkCommandPoolCreateInfo pc{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pc.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT; pc.queueFamilyIndex = vf;
    VK(vkCreateCommandPool(vd, &pc, nullptr, &pool));
    for (Frame &f : fr) {
        VkCommandBufferAllocateInfo a{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        a.commandPool = pool; a.commandBufferCount = 1;
        VK(vkAllocateCommandBuffers(vd, &a, &f.cb));
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VK(vkCreateFence(vd, &fi, nullptr, &f.fence));
        VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VK(vkCreateSemaphore(vd, &si, nullptr, &f.acq));
        make_buffer(16, VK_BUFFER_USAGE_TRANSFER_DST_BIT, f.rb, f.rm, reinterpret_cast<void **>(&f.rp));
        VkQueryPoolCreateInfo q{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        q.queryType = VK_QUERY_TYPE_TIMESTAMP; q.queryCount = 3;
        VK(vkCreateQueryPool(vd, &q, nullptr, &f.qp));
    }
    VkImage pic;
    {
        VkImageCreateInfo i{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        i.imageType = VK_IMAGE_TYPE_2D; i.format = VK_FORMAT_R8G8B8A8_UNORM; i.extent = {SW, SH, 1}; i.mipLevels = i.arrayLayers = 1;
        i.samples = VK_SAMPLE_COUNT_1_BIT; i.tiling = VK_IMAGE_TILING_OPTIMAL; i.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        VK(vkCreateImage(vd, &i, nullptr, &pic));
        VkMemoryRequirements q;
        vkGetImageMemoryRequirements(vd, pic, &q);
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        a.allocationSize = q.size; a.memoryTypeIndex = mem_type(q.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkDeviceMemory m;
        VK(vkAllocateMemory(vd, &a, nullptr, &m));
        VK(vkBindImageMemory(vd, pic, m, 0));
    }
    for (Slot &s : g_slot) make_buffer(VkDeviceSize(SW) * SH * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, s.buf, s.mem, &s.ptr);
    g_slots_ready = true;
    HANDLE timer = CreateWaitableTimerExW(nullptr, nullptr, 2 /* high resolution */, TIMER_ALL_ACCESS);
    bool pic_valid = false, need = true;
    uint32_t n = 0, shown_field = 0;
    int last_src = -1, since_switch = 99, skip = 0;   // skip: intervals next to a swapchain creation are not jitter
    double last = 0, last_shown = 0, due = 0;
    uint64_t pid = 0;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    while (!g_quit) {
        if (need) {
            const VkResult r = make_swapchain();
            if (r == VK_NOT_READY) { Sleep(10); skip = 3; continue; }
            if (r) die("swapchain", r);
            need = false; pid = 0; skip = 3;
        }
        if (hz > 0) {   // limiter: high-resolution timer, then a short spin
            const double per = 1000 / hz;
            due = std::max(due + per, now_ms() - per);
            const double left = due - now_ms();
            if (left > 1.2) { LARGE_INTEGER t; t.QuadPart = -LONGLONG((left - 1.0) * 10000); SetWaitableTimer(timer, &t, 0, nullptr, nullptr, FALSE); WaitForSingleObject(timer, 100); }
            while (now_ms() < due) YieldProcessor();
        }
        if (have_pwait && pid > 1 && p_wait(vd, sc, pid - 1, 50000000ull) == VK_SUCCESS) {
            const double t = now_ms();
            if (last_shown > 0 && !skip) s_shown.add(t - last_shown);
            last_shown = t;
        } else last_shown = 0;
        Frame &f = fr[n % 2];
        VkResult r = vkWaitForFences(vd, 1, &f.fence, VK_TRUE, 2000000000ull);
        if (r == VK_ERROR_DEVICE_LOST) { ++g_lost; break; }
        VK(r);
        const double c0 = now_ms();
        if (f.live) {   // check what that frame put on the screen
            const uint8_t *a = f.rp, *b = f.rp + 4;
            const bool red = a[2] > 150 && a[0] < 80, blue = a[0] > 150 && a[2] < 80;
            if (f.src ? !blue : !red) ++g_wrong;
            if (std::memcmp(a, b, 4)) ++g_torn;
            uint64_t t[3] = {};
            vkGetQueryPoolResults(vd, f.qp, 0, 3, sizeof t, t, 8, VK_QUERY_RESULT_64_BIT);
            if (f.copied) s_gpucopy.add(double(t[1] - t[0]) * ts_period / 1e6);
            s_gpuframe.add(double(t[2] - t[0]) * ts_period / 1e6);
            f.live = false;
        }
        if (f.slot >= 0) { std::lock_guard<std::mutex> l(g_slot_m); g_slot[f.slot].state = FREE; f.slot = -1; }
        uint32_t ix = 0;
        r = vkAcquireNextImageKHR(vd, sc, 1000000000ull, f.acq, VK_NULL_HANDLE, &ix);
        if (r == VK_ERROR_OUT_OF_DATE_KHR) { need = true; continue; }
        if (r == VK_TIMEOUT) continue;
        if (r == VK_ERROR_DEVICE_LOST) { ++g_lost; break; }
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) die("acquire", r);
        if (r == VK_SUBOPTIMAL_KHR) need = true;
        ++n;
        const double c1 = now_ms();
        {
            std::lock_guard<std::mutex> l(g_slot_m);
            for (int i = 0; i < SLOTS; ++i) if (g_slot[i].state == READY) { f.slot = i; g_slot[i].state = USED; }
        }
        int src = g_source.load();
        if (src && !pic_valid && f.slot < 0) src = 0;   // no picture yet: stay on the old source
        if (last_src >= 0 && src != last_src) { ++g_switches; since_switch = 0; }
        last_src = src;
        VK(vkResetFences(vd, 1, &f.fence));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK(vkBeginCommandBuffer(f.cb, &bi));
        vkCmdResetQueryPool(f.cb, f.qp, 0, 3);
        vkCmdWriteTimestamp(f.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, f.qp, 0);
        f.copied = f.slot >= 0;
        if (f.copied) {   // the newest PNR picture, in the same command buffer: no extra wait
            barrier(f.cb, pic, pic_valid ? L_SRC : L_UNDEF, L_DST, A_R, A_W);
            VkBufferImageCopy c{};
            c.imageSubresource = LAYER; c.imageExtent = {SW, SH, 1};
            vkCmdCopyBufferToImage(f.cb, g_slot[f.slot].buf, pic, L_DST, 1, &c);
            barrier(f.cb, pic, L_DST, L_SRC, A_W, A_R);
            pic_valid = true;
            if (g_slot[f.slot].field <= shown_field) ++g_back;
            shown_field = g_slot[f.slot].field;
            ++g_taken;
            s_age.add(now_ms() - g_slot[f.slot].submitted);
        }
        vkCmdWriteTimestamp(f.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, f.qp, 1);
        const VkImage im = sc_img[ix];
        barrier(f.cb, im, L_UNDEF, L_DST, 0, A_W);
        const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        const VkClearColorValue col = {{src ? 0.f : 200 / 255.f, src ? 0.f : float(40 + n % 64) / 255.f, src ? 0.f : 20 / 255.f, 1}};
        vkCmdClearColorImage(f.cb, im, L_DST, &col, 1, &all);
        const int W = int(sc_ext.width), H = int(sc_ext.height);
        if (src) {
            barrier(f.cb, im, L_DST, L_DST, A_W, A_W);
            const int w = std::max(1, std::min(W, H * 4 / 3)), h = std::max(1, std::min(H, w * 3 / 4));
            VkImageBlit b{};
            b.srcSubresource = b.dstSubresource = LAYER;
            b.srcOffsets[1] = {int(SW), int(SH), 1};
            b.dstOffsets[0] = {(W - w) / 2, (H - h) / 2, 0};
            b.dstOffsets[1] = {(W - w) / 2 + w, (H - h) / 2 + h, 1};
            vkCmdBlitImage(f.cb, pic, L_SRC, im, L_DST, 1, &b, VK_FILTER_LINEAR);
        }
        barrier(f.cb, im, L_DST, L_SRC, A_W, A_R);
        VkBufferImageCopy rc[2]{};
        for (int k = 0; k < 2; ++k) {   // inside the 4:3 box, upper and lower half
            rc[k].bufferOffset = VkDeviceSize(k) * 4; rc[k].imageSubresource = LAYER;
            rc[k].imageOffset = {W / 2, k ? H * 6 / 10 : H * 4 / 10, 0}; rc[k].imageExtent = {1, 1, 1};
        }
        vkCmdCopyImageToBuffer(f.cb, im, L_SRC, f.rb, 2, rc);
        VkMemoryBarrier hb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        hb.srcAccessMask = A_W; hb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(f.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &hb, 0, nullptr, 0, nullptr);
        barrier(f.cb, im, L_SRC, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, A_R, 0);
        vkCmdWriteTimestamp(f.cb, VK_PIPELINE_STAGE_TRANSFER_BIT, f.qp, 2);
        VK(vkEndCommandBuffer(f.cb));
        const VkPipelineStageFlags st = VK_PIPELINE_STAGE_TRANSFER_BIT;
        VkSubmitInfo su{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        su.waitSemaphoreCount = 1; su.pWaitSemaphores = &f.acq; su.pWaitDstStageMask = &st;
        su.commandBufferCount = 1; su.pCommandBuffers = &f.cb; su.signalSemaphoreCount = 1; su.pSignalSemaphores = &sc_done[ix];
        r = vkQueueSubmit(vq, 1, &su, f.fence);
        if (r == VK_ERROR_DEVICE_LOST) { ++g_lost; break; }
        VK(r);
        f.live = true; f.src = src;
        s_cpu.add(now_ms() - c1 + (c1 - c0 < 0.2 ? c1 - c0 : 0));
        VkPresentInfoKHR p{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        p.waitSemaphoreCount = 1; p.pWaitSemaphores = &sc_done[ix]; p.swapchainCount = 1; p.pSwapchains = &sc; p.pImageIndices = &ix;
        ++pid;
        VkPresentIdKHR idk{VK_STRUCTURE_TYPE_PRESENT_ID_KHR};
        idk.swapchainCount = 1; idk.pPresentIds = &pid;
        if (have_pwait) p.pNext = &idk;
        r = vkQueuePresentKHR(vq, &p);
        if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) need = true;
        else if (r == VK_ERROR_DEVICE_LOST) { ++g_lost; break; }
        else if (r) die("present", r);
        const double t = now_ms();
        ++g_presents;
        if (last > 0 && !skip) {
            const double d = t - last;
            s_loop.add(d);
            if (since_switch < 3) s_switch.add(d);
            if (g_blocked_from > 0 && t > g_blocked_from && (g_blocked_to == 0 || t < g_blocked_to)) s_blocked.add(d);
        }
        ++since_switch;
        last = t;
        if (skip) --skip;
    }
    if (!g_lost) vkDeviceWaitIdle(vd);
    g_stopped = true;
}

// ---- the real screen at the window's centre (on-screen runs): red or blue expected, anything else is counted
static std::atomic<uint32_t> g_samp{0}, g_red{0}, g_blue{0}, g_other{0}, g_focus{0};
static void sampler() {
    std::string odd;
    while (!g_quit) {
        if (GetForegroundWindow() == g_wnd) ++g_focus;
        if (!offscreen && !IsIconic(g_wnd) && g_presents > 30) {
            RECT r;
            GetWindowRect(g_wnd, &r);
            const POINT p{(r.left + r.right) / 2, (r.top + r.bottom) / 2};
            HDC d = GetDC(nullptr);
            const COLORREF c = GetPixel(d, p.x, p.y);
            ReleaseDC(nullptr, d);
            if (IsIconic(g_wnd) || WindowFromPoint(p) != g_wnd) { Sleep(1); continue; }
            ++g_samp;
            const int R = GetRValue(c), B = GetBValue(c);
            if (R > 150 && B < 80) ++g_red;
            else if (B > 150 && R < 80) ++g_blue;
            else if (++g_other <= 12) { char t[64]; std::snprintf(t, sizeof t, " %.0fms:%06lx", now_ms(), c); odd += t; }
        }
        Sleep(1);
    }
    if (!odd.empty()) std::printf("  odd screen samples (time: BGR):%s\n", odd.c_str());
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) { ValidateRect(h, nullptr); return 0; }
    return DefWindowProcW(h, m, w, l);
}

static void clash_test() {   // two presenters on one window: what happens?
    WGPUSurfaceSourceWindowsHWND h = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
    h.hinstance = GetModuleHandle(nullptr); h.hwnd = g_wnd;
    WGPUSurfaceDescriptor sd = WGPU_SURFACE_DESCRIPTOR_INIT;
    sd.nextInChain = &h.chain;
    WGPUSurface s = wgpuInstanceCreateSurface(w_inst, &sd);
    WGPUSurfaceConfiguration c = WGPU_SURFACE_CONFIGURATION_INIT;
    c.device = w_dev; c.format = WGPUTextureFormat_BGRA8Unorm; c.usage = WGPUTextureUsage_RenderAttachment;
    c.width = WW; c.height = WH; c.presentMode = WGPUPresentMode_Mailbox; c.alphaMode = WGPUCompositeAlphaMode_Auto;
    auto show = [&](const char *when) {
        int ok = 0;
        for (int i = 0; i < 10; ++i) {
            WGPUSurfaceTexture t = WGPU_SURFACE_TEXTURE_INIT;
            wgpuSurfaceGetCurrentTexture(s, &t);
            if (t.texture) {
                ++ok;
                WGPUTextureView v = wgpuTextureCreateView(t.texture, nullptr);
                WGPUCommandEncoder e = wgpuDeviceCreateCommandEncoder(w_dev, nullptr);
                clear_pass(e, v, WGPUColor{0, 0, 1, 1});
                WGPUCommandBuffer b = wgpuCommandEncoderFinish(e, nullptr);
                wgpuQueueSubmit(w_q, 1, &b);
                wgpuSurfacePresent(s);
                wgpuCommandBufferRelease(b); wgpuCommandEncoderRelease(e); wgpuTextureViewRelease(v); wgpuTextureRelease(t.texture);
            }
            Sleep(10);
        }
        std::printf("clash: wgpu presented %d of 10 %s\n", ok, when); std::fflush(stdout);
    };
    auto ours = [&](const char *when) { const VkResult r = make_swapchain(); std::printf("clash: vkCreateSwapchainKHR %s: %d\n", when, r); std::fflush(stdout); return r; };
    wgpuSurfaceConfigure(s, &c);
    show("with wgpu alone");
    const VkResult r = ours("while wgpu has its swapchain on the same window");
    show("after the Vulkan attempt");
    if (r) {
        wgpuSurfaceUnconfigure(s); wgpuDevicePoll(w_dev, true, nullptr); Sleep(50);
        const VkResult r2 = ours("after wgpuSurfaceUnconfigure");
        wgpuSurfaceRelease(s); wgpuDevicePoll(w_dev, true, nullptr); Sleep(50);
        if (r2) ours("after wgpuSurfaceRelease");
    }
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto val = [&] { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--src") std::sscanf(val(), "%ux%u", &SW, &SH);
        else if (a == "--win") std::sscanf(val(), "%ux%u", &WW, &WH);
        else if (a == "--offscreen") offscreen = true;
        else if (a == "--noevents") events = false;
        else if (a == "--pwait") pwait = true;
        else if (a == "--validate") validate = true;
        else if (a == "--clash") clash = true;
        else if (a == "--hold") hold = true;
        else if (a == "--pm") pm = val();
        else if (a == "--hz") hz = std::atof(val());
        else if (a == "--secs") secs = std::atof(val());
        else die(argv[i]);
    }
    SetProcessDPIAware();
    timeBeginPeriod(1);
    WNDCLASSW wc{};
    wc.lpfnWndProc = proc; wc.hInstance = GetModuleHandle(nullptr); wc.lpszClassName = L"skyo_flat_window_spike";
    RegisterClassW(&wc);
    const DWORD exs = WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | (offscreen ? 0 : WS_EX_TOPMOST);
    const int X = offscreen ? 8000 : 40, Y = offscreen ? 0 : 900;
    RECT rc{0, 0, LONG(WW), LONG(WH)};
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, exs);
    g_wnd = CreateWindowExW(exs, wc.lpszClassName, L"flat_window spike", WS_OVERLAPPEDWINDOW, X, Y, rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_wnd) die("window");
    ShowWindow(g_wnd, SW_SHOWNOACTIVATE);   // twice: a hidden start (STARTUPINFO) swallows the first call
    ShowWindow(g_wnd, SW_SHOWNOACTIVATE);
    std::printf("== src %ux%u win %ux%u %s pm %s limiter %.0f events %d validate %d\n", SW, SH, WW, WH, offscreen ? "OFF-SCREEN" : "on-screen", pm.c_str(), hz, events, validate);
    open_wgpu();
    open_vulkan();
    if (validate) {   // positive control: one wrong call must be reported, then the counters start at 0
        VkBufferCreateInfo bad{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};   // size 0, usage 0
        VkBuffer b = VK_NULL_HANDLE;
        if (vkCreateBuffer(vd, &bad, nullptr, &b) == VK_SUCCESS) vkDestroyBuffer(vd, b, nullptr);
        std::printf("validation control: %d errors reported for a deliberately wrong call\n", g_val_err.load());
        g_val_err = g_val_warn = 0;
    }
    if (clash) { clash_test(); std::fflush(stdout); std::_Exit(0); }
    start_source();
    std::thread rt(render_loop), sm(sampler);
    while (!g_slots_ready) Sleep(1);
    const double start = now_ms(), per = 1001 / 60.0;
    double next = start;
    int step = 0, sec = 0;
    bool blocked = false;
    uint32_t mark = 0;
    auto pump = [] { MSG m; while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); } };
    auto place = [&](bool border, int w, int h) {
        SetWindowLongPtrW(g_wnd, GWL_STYLE, LONG_PTR((border ? DWORD(WS_OVERLAPPEDWINDOW) : DWORD(WS_POPUP)) | WS_VISIBLE));
        RECT r{0, 0, w, h};
        if (border) AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, exs);
        SetWindowPos(g_wnd, nullptr, X, Y, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_NOZORDER | SWP_FRAMECHANGED);
    };
    const int w0 = int(WW), h0 = int(WH), fw = offscreen ? 3440 : 640, fh = offscreen ? 1440 : 360;
    while (now_ms() - start < secs * 1000 && !g_lost) {
        pump();
        const double t = now_ms() - start;
        if (hold) g_source = 1;
        else if (int(t / 1000) != sec) { sec = int(t / 1000); g_source = sec & 1; }
        if (now_ms() >= next) { produce(); next += per; if (now_ms() - next > 100) next = now_ms(); }
        collect();
        if (events && t > 2500 + step * 700) {   // a script of window events
            switch (step++) {
            case 0: place(true, w0 * 4 / 3, h0 * 4 / 3); break;
            case 1: place(true, w0 * 3 / 4, h0); break;
            case 2: case 4: place(false, fw, fh); break;       // borderless
            case 3: case 5: place(true, w0, h0); break;
            case 6: mark = g_presents; ShowWindow(g_wnd, SW_SHOWMINNOACTIVE); break;
            case 7: std::printf("  presents while minimised: %u\n", g_presents.load() - mark); ShowWindow(g_wnd, SW_SHOWNOACTIVATE); break;
            case 8: for (int k = 0; k < 40; ++k) { place(true, w0 + k * 4, h0 + k * 2); pump(); collect(); Sleep(8); } break;   // a dragged edge
            case 9: place(true, w0, h0); break;
            default: break;
            }
        }
        if (!blocked && t > secs * 1000 - 1500) {   // PNR's window thread is busy: do our presents go on?
            blocked = true; g_blocked_from = now_ms(); Sleep(700); g_blocked_to = now_ms();
        }
        Sleep(1);
    }
    g_quit = true;
    while (!g_stopped) { pump(); Sleep(1); }
    rt.join();
    sm.join();
    std::printf("window thread (PNR's place):\n");
    s_encode.print("draw + copy + submit + map call, per field");
    s_poll.print("poll, per loop pass");
    s_memcpy.print("memcpy mapped -> Vulkan staging, per field");
    s_latency.print("submit -> picture in staging (latency)");
    std::printf("  fields %u, handed over %u, no free read buffer %u, no free slot %u\n", g_fields, g_handed, g_no_read, g_no_slot);
    std::printf("render thread:\n");
    s_gpucopy.print("GPU: staging -> image");
    s_gpuframe.print("GPU: whole frame");
    s_cpu.print("CPU per frame, without pacing waits");
    s_age.print("age of a new picture when recorded");
    s_loop.print("present interval (call to call)");
    s_shown.print("present interval (shown, present_wait)");
    s_switch.print("  of these: 3 frames from a switch");
    s_blocked.print("  of these: window thread blocked 700 ms");
    s_make.print("swapchain (re)creation");
    std::printf("  presents %u, pictures taken %u, source switches %u, swapchains made %u, device lost %u\n", g_presents.load(), g_taken, g_switches, g_made, g_lost);
    std::printf("checks: presented image wrong source or black %u, torn %u, field went back %u | screen samples %u: flight %u, pnr %u, OTHER %u | our window had the focus %u\n",
                g_wrong, g_torn, g_back, g_samp.load(), g_red.load(), g_blue.load(), g_other.load(), g_focus.load());
    std::printf("validation: %d errors, %d warnings%s\n", g_val_err.load(), g_val_warn.load(), validate ? "" : " (layer off)");
    std::fflush(stdout);
    std::_Exit(0);
}

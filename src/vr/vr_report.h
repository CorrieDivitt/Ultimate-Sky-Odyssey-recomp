// B146: the picture of an in-game report (F9 flat, Shift+F9 VR) as the player sees it. The runtime (quick_keys.inc) asks, the renderer copies the next
// presented picture into a host buffer (flat: the finished window image; VR: the left eye) inside that frame's own command buffer, marks it ready after the
// frame fence (no extra wait, no stall), and the runtime's file worker reads it from the mapped memory. The buffer is made at the first report only; with no
// report asked nothing is done beyond one atomic load per frame. SKYO_REPORT_PIC=0 = off (the earlier PS2-side picture); SKYO_REPORT_PIC_XR=0 = the
// headset's eye swapchains are created without XR_SWAPCHAIN_USAGE_TRANSFER_SRC_BIT, exactly as before (VR reports then hold the PS2-side picture).
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <mutex>

namespace skyo::rpt {
enum State { kIdle = 0, kWanted = 1, kRecorded = 2, kReady = 3, kDeclined = 4 };
inline bool env_on(const char *n) { const char *v = std::getenv(n); return !v || v[0] != '0'; }   // default on
inline bool pic_on() { static const bool v = env_on("SKYO_REPORT_PIC"); return v; }
inline bool pic_xr_on() { static const bool v = env_on("SKYO_REPORT_PIC_XR"); return v; }
struct Box {
    std::mutex m;                          // guards everything below (state is also read without it, to cost nothing when idle)
    std::atomic<int> state{kIdle};
    std::atomic<bool> alive{false};        // a renderer loop is running
    const std::uint8_t *ptr = nullptr;     // the mapped host buffer, w x h x 4 bytes
    std::uint32_t w = 0, h = 0;
    bool bgr = false;
    std::uint64_t field = 0;               // the newest game field when the picture was copied (what is on screen then: a held or paused picture can show older content)
    const char *text = "";                 // ready: the source; declined: the reason
};
inline Box &box() { static Box b; return b; }
inline bool wanted() { return box().state.load(std::memory_order_relaxed) == kWanted; }
inline void decline(const char *why) {
    Box &b = box();
    std::lock_guard<std::mutex> l(b.m);
    if (b.state.load() == kWanted) b.text = why, b.state.store(kDeclined);
}
inline void frame_done() {   // the fence of the last submitted frame has been waited
    Box &b = box();
    if (b.state.load(std::memory_order_relaxed) != kRecorded) return;
    std::lock_guard<std::mutex> l(b.m);
    if (b.state.load() == kRecorded) b.state.store(kReady);
}
inline void shutdown() {   // before the device goes
    Box &b = box();
    std::lock_guard<std::mutex> l(b.m);
    b.alive.store(false), b.ptr = nullptr;
    const int s = b.state.load();
    if (s != kIdle) b.text = "the renderer closed", b.state.store(kDeclined);
}
}   // namespace skyo::rpt

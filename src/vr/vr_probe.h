// B150 SKYO_INPUT_PROBE (log only, default 0 = nothing): the OpenXR session states the renderer saw, held for the host's probe (host\skyo_input_probe.inc in the runtime).
#pragma once
#include <cstdlib>
#include <deque>
#include <mutex>

namespace skyo {
namespace probe {

inline bool on() { static const bool v = [] { const char *e = std::getenv("SKYO_INPUT_PROBE"); return e && *e && !(e[0] == '0' && e[1] == 0); }(); return v; }
inline std::mutex g_m;
inline std::deque<int> g_xr;
inline void note_xr(int state) {
    if (!on()) return;
    std::lock_guard<std::mutex> l(g_m);
    if (g_xr.size() < 64) g_xr.push_back(state);
}
inline int pop_xr() {   // -1 = nothing
    std::lock_guard<std::mutex> l(g_m);
    if (g_xr.empty()) return -1;
    const int s = g_xr.front();
    g_xr.pop_front();
    return s;
}

}  // namespace probe
}  // namespace skyo

// Stand-ins so that the replay tool links on Linux without the game, the OpenXR loader or a host window (build B179).
// Not part of the game. (The OpenXR functions come from src/vr/vr_xr_none.cpp, as in the Linux game build.)
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "ps2/crash.hpp"
#include "ps2/disc.hpp"
#include "ps2/hitch.hpp"
#include "ps2/system.hpp"

// the host window code (not there): no keys, always focused, no surface
extern "C" int skyo_key_down(int) { return 0; }
extern "C" int skyo_window_focused(void) { return 1; }
extern "C" int skyo_make_surface(void *, void *, void *, void *) { return -1000000000; }   // VK_ERROR_SURFACE_LOST_KHR

// the runtime (not linked)
namespace ps2 {
void flush_memory_card(bool) {}
std::uint8_t g_vu0_code[4096];
void halt(const std::string &s) { std::fprintf(stderr, "halt %s\n", s.c_str()); std::_Exit(3); }
namespace vu { void code_changed(int) {} }
Options g_options;   // vr_wind_disc.h: no disc here, so find() gives nothing
namespace disc { std::optional<Entry> find(const std::string &) { return std::nullopt; } }
}  // namespace ps2
extern "C" const std::uint8_t *skyo_vu0_code_ptr() { return ps2::g_vu0_code; }
ps2::crash::Where ps2::crash::where() { return {}; }
std::uint64_t ps2::frames_run() { return 0; }
double ps2::hitch::thread_cpu_ms() { return 0; }

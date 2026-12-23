// B149 (docs\SPORTS_MODEL.md): the one flag other parts need to know about the Sports Model cheat of Adventure mode. Set and cleared by vr_sports.h; read by vr_ghost.h and vr_speedrun.h
// (no ghost and no speedrun time while it is on). No operating-system declarations.
#pragma once
#include <atomic>

namespace skyo {
namespace cheat {
inline std::atomic<bool> g_sports{false};
}
}

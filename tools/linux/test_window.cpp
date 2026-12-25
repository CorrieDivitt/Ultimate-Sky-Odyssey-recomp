// Linux (B181): the runtime's window code + our flat renderer, without a game: open the window (hidden), hand it over, present a few seconds of a
// test picture, resize, minimise and restore (synthetic events), shut down. Without SKYO_FLAT it only starts the VR renderer (the message test). Exit code 0 = the renderer presented at the end. Run: bash tools/linux/test_window.sh
#define SDL_MAIN_HANDLED
#include "window.hpp"

#include "vr_bridge.h"

#include <SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

extern "C" int skyo_window_focused(void);   // vr_host_sdl.h, inside window.cpp

int main() {
    if (!skyo_flat_enabled()) {   // SKYO_VR=1 without SKYO_FLAT: the VR renderer must say that there is no VR here and end, not crash
        skyo_vr_start();
        std::this_thread::sleep_for(std::chrono::seconds(2));
        skyo_vr_halt("end of test");
        std::fflush(nullptr);
        std::_Exit(0);
    }
    if (!open_window(false)) return 3;
    SDL_Window *w = SDL_GetWindowFromID(1);
    if (!w) return 4;
    std::fprintf(stderr, "[test] video driver %s\n", SDL_GetCurrentVideoDriver());
    skyo_vr_start();
    std::vector<uint32_t> pic(640 * 448);
    for (std::size_t i = 0; i < pic.size(); ++i) pic[i] = 0xFF000000u | static_cast<uint32_t>(i % 640) / 3u | (static_cast<uint32_t>(i / 640) / 2u) << 8;
    const auto window_event = [&](Uint8 what) {
        SDL_Event e{};
        e.type = SDL_WINDOWEVENT, e.window.windowID = SDL_GetWindowID(w), e.window.event = what;
        SDL_PushEvent(&e);
    };
    int alive = 0;
    const auto t0 = std::chrono::steady_clock::now();
    int step = 0;
    for (uint32_t tag = 1;; ++tag) {
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (t > 7.0) break;
        if (step == 0 && t > 1.5) { SDL_SetWindowSize(w, 640, 360); ++step; }
        if (step == 1 && t > 3.0) { window_event(SDL_WINDOWEVENT_MINIMIZED); ++step; std::fprintf(stderr, "[test] minimised\n"); }
        if (step == 2 && t > 4.0) { window_event(SDL_WINDOWEVENT_RESTORED); ++step; std::fprintf(stderr, "[test] restored\n"); }
        poll_input();
        alive = skyo_flat_picture_in(pic.data(), 640, 448, tag);
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    std::fprintf(stderr, "[test] focused %d, renderer alive %d\n", skyo_window_focused(), alive);
    skyo_vr_halt("end of test");
    SDL_Quit();
    std::fflush(nullptr);
    std::_Exit(alive ? 0 : 1);   // as the runtime: no atexit
}

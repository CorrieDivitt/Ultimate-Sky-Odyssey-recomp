// Build B181 (Linux step 5, build\i178\report.md): what our renderer needs from the window on Linux, through SDL.
// Included only by the runtime's host\window.cpp on Linux (tools\pnr_patches\skyo_linux.patch); Windows never compiles it.
// It defines the three functions vr_os.h declares. Keys, focus and size are read on the window thread (SDL's main thread) and handed to the
// emulation and render threads through atomics. The one SDL call made on another thread is SDL_Vulkan_CreateSurface (the render thread owns
// the Vulkan instance); it only reads the window's native handles.
#pragma once
#ifdef __linux__
#include <SDL.h>
#include <SDL_vulkan.h>

#include <atomic>
#include <cstdio>

extern "C" void skyo_flat_window_resized(int w, int h);   // vr_bridge.cpp; 0 x 0 = minimised

namespace skyo_host {

inline std::atomic<bool> g_keys[256];
inline std::atomic<bool> g_focus{false};
inline bool g_minimised = false;   // window thread only

// Windows virtual-key code -> SDL scancode (a physical key, US positions). For Shift / Ctrl / Alt the left key; key_held() takes both.
inline SDL_Scancode scancode(int vk) {
    if (vk >= 'A' && vk <= 'Z') return static_cast<SDL_Scancode>(SDL_SCANCODE_A + (vk - 'A'));
    if (vk >= '1' && vk <= '9') return static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (vk - '1'));
    if (vk >= 0x61 && vk <= 0x69) return static_cast<SDL_Scancode>(SDL_SCANCODE_KP_1 + (vk - 0x61));
    if (vk >= 0x70 && vk <= 0x7B) return static_cast<SDL_Scancode>(SDL_SCANCODE_F1 + (vk - 0x70));     // F1..F12
    if (vk >= 0x7C && vk <= 0x87) return static_cast<SDL_Scancode>(SDL_SCANCODE_F13 + (vk - 0x7C));    // F13..F24
    switch (vk) {
    case '0': return SDL_SCANCODE_0;
    case 0x08: return SDL_SCANCODE_BACKSPACE;
    case 0x09: return SDL_SCANCODE_TAB;
    case 0x0D: return SDL_SCANCODE_RETURN;
    case 0x10: case 0xA0: return SDL_SCANCODE_LSHIFT;
    case 0x11: case 0xA2: return SDL_SCANCODE_LCTRL;
    case 0x12: case 0xA4: return SDL_SCANCODE_LALT;
    case 0xA1: return SDL_SCANCODE_RSHIFT;
    case 0xA3: return SDL_SCANCODE_RCTRL;
    case 0xA5: return SDL_SCANCODE_RALT;
    case 0x13: return SDL_SCANCODE_PAUSE;
    case 0x14: return SDL_SCANCODE_CAPSLOCK;
    case 0x1B: return SDL_SCANCODE_ESCAPE;
    case 0x20: return SDL_SCANCODE_SPACE;
    case 0x21: return SDL_SCANCODE_PAGEUP;
    case 0x22: return SDL_SCANCODE_PAGEDOWN;
    case 0x23: return SDL_SCANCODE_END;
    case 0x24: return SDL_SCANCODE_HOME;
    case 0x25: return SDL_SCANCODE_LEFT;
    case 0x26: return SDL_SCANCODE_UP;
    case 0x27: return SDL_SCANCODE_RIGHT;
    case 0x28: return SDL_SCANCODE_DOWN;
    case 0x2C: return SDL_SCANCODE_PRINTSCREEN;
    case 0x2D: return SDL_SCANCODE_INSERT;
    case 0x2E: return SDL_SCANCODE_DELETE;
    case 0x60: return SDL_SCANCODE_KP_0;
    case 0x6A: return SDL_SCANCODE_KP_MULTIPLY;
    case 0x6B: return SDL_SCANCODE_KP_PLUS;
    case 0x6D: return SDL_SCANCODE_KP_MINUS;
    case 0x6E: return SDL_SCANCODE_KP_PERIOD;
    case 0x6F: return SDL_SCANCODE_KP_DIVIDE;
    case 0x90: return SDL_SCANCODE_NUMLOCKCLEAR;
    case 0x91: return SDL_SCANCODE_SCROLLLOCK;
    case 0xBA: return SDL_SCANCODE_SEMICOLON;
    case 0xBB: return SDL_SCANCODE_EQUALS;
    case 0xBC: return SDL_SCANCODE_COMMA;
    case 0xBD: return SDL_SCANCODE_MINUS;
    case 0xBE: return SDL_SCANCODE_PERIOD;
    case 0xBF: return SDL_SCANCODE_SLASH;
    case 0xC0: return SDL_SCANCODE_GRAVE;
    case 0xDB: return SDL_SCANCODE_LEFTBRACKET;
    case 0xDC: return SDL_SCANCODE_BACKSLASH;
    case 0xDD: return SDL_SCANCODE_RIGHTBRACKET;
    case 0xDE: return SDL_SCANCODE_APOSTROPHE;
    default: return SDL_SCANCODE_UNKNOWN;
    }
}

inline bool key_held(const Uint8 *state, int count, int vk) {
    const auto down = [&](SDL_Scancode s) { return s != SDL_SCANCODE_UNKNOWN && static_cast<int>(s) < count && state[s]; };
    if (vk == 0x10) return down(SDL_SCANCODE_LSHIFT) || down(SDL_SCANCODE_RSHIFT);
    if (vk == 0x11) return down(SDL_SCANCODE_LCTRL) || down(SDL_SCANCODE_RCTRL);
    if (vk == 0x12) return down(SDL_SCANCODE_LALT) || down(SDL_SCANCODE_RALT);
    return down(scancode(vk));
}

// window thread, for every event of our window
inline void window_event(SDL_Window *window, const SDL_Event &e) {
    if (e.type != SDL_WINDOWEVENT || e.window.windowID != SDL_GetWindowID(window)) return;
    switch (e.window.event) {
    case SDL_WINDOWEVENT_MINIMIZED:
        g_minimised = true;
        skyo_flat_window_resized(0, 0);
        return;
    case SDL_WINDOWEVENT_RESTORED:
    case SDL_WINDOWEVENT_SHOWN:
    case SDL_WINDOWEVENT_EXPOSED:
    case SDL_WINDOWEVENT_MAXIMIZED:
        g_minimised = false;
        break;
    case SDL_WINDOWEVENT_SIZE_CHANGED:
        break;
    default: return;
    }
    if (g_minimised) return;
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    if (w > 0 && h > 0) skyo_flat_window_resized(w, h);
}

// window thread, once per pass of its event loop (after the events)
inline void update(SDL_Window *window) {
    const bool focus = window && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    int n = 0;
    const Uint8 *state = SDL_GetKeyboardState(&n);
    for (int vk = 0; vk < 256; ++vk) g_keys[vk].store(focus && key_held(state, n, vk), std::memory_order_relaxed);
    g_focus.store(focus, std::memory_order_relaxed);
}

}  // namespace skyo_host

extern "C" int skyo_key_down(int vk) { return vk > 0 && vk < 256 && skyo_host::g_keys[vk].load(std::memory_order_relaxed) ? 1 : 0; }
extern "C" int skyo_window_focused(void) { return skyo_host::g_focus.load(std::memory_order_relaxed) ? 1 : 0; }

// `window` is the SDL_Window * that host\window.cpp handed over in place of the Windows handle; returns a VkResult.
extern "C" int skyo_make_surface(void *instance, void * /*display*/, void *window, void *surface_out) {
    if (SDL_Vulkan_CreateSurface(static_cast<SDL_Window *>(window), static_cast<VkInstance>(instance), static_cast<VkSurfaceKHR *>(surface_out))) return 0;
    std::fprintf(stderr, "[skyo-flat] SDL_Vulkan_CreateSurface failed (video driver %s): %s\n", SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?", SDL_GetError());
    return -3;   // VK_ERROR_INITIALIZATION_FAILED
}
#endif

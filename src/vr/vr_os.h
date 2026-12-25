// Build B179 (Linux step 1 and 3, build\i178\report.md): the few Windows things the renderer files use, for other systems.
// On Windows this header declares nothing.
#pragma once
#ifndef _WIN32
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <unistd.h>

// Defined by the host window code (vr_host_sdl.h); tools\linux\vr_replay_stubs.cpp has stand-ins for the replay tool.
extern "C" int skyo_key_down(int vk);        // Windows virtual-key code; non-zero = held
extern "C" int skyo_window_focused(void);    // non-zero = our window has the keyboard
extern "C" int skyo_make_surface(void *instance, void *display, void *window, void *surface_out);   // VkInstance, ..., VkSurfaceKHR *; returns a VkResult

typedef unsigned long DWORD;
#define MAX_PATH 4096
#define VK_SHIFT 0x10
#define VK_CONTROL 0x11
#define VK_MENU 0x12   // Alt
#define VK_F9 0x78
inline short GetAsyncKeyState(int vk) { return skyo_key_down(vk) ? static_cast<short>(0x8000) : 0; }
inline int _putenv_s(const char *n, const char *v) { return *v ? setenv(n, v, 1) : unsetenv(n); }   // Windows: an empty value removes the variable
inline unsigned long GetModuleFileNameA(void *, char *b, unsigned long n) {   // the program's own file name
    const ssize_t r = n ? readlink("/proc/self/exe", b, n - 1) : 0;
    if (r <= 0) return 0;
    b[r] = 0;
    return static_cast<unsigned long>(r);
}

namespace skyo_os {
// The folder of our settings files, with a trailing '/'. As on Windows: beside the memory card of the command line (--memcard).
// Without --memcard: $XDG_DATA_HOME/skyodyssey/, else ~/.local/share/skyodyssey/ (made if missing); "" if neither variable is usable.
inline std::string memcard_dir() {
    std::ifstream f("/proc/self/cmdline", std::ios::binary);
    std::string a, card;
    bool next = false;
    while (std::getline(f, a, '\0')) {
        if (next) { card = a; break; }
        if (a == "--memcard") next = true;
        else if (a.rfind("--memcard=", 0) == 0) { card = a.substr(10); break; }
    }
    if (!card.empty()) {
        const std::size_t k = card.find_last_of('/');
        return k == std::string::npos ? std::string("./") : card.substr(0, k + 1);
    }
    std::string base;
    const char *x = std::getenv("XDG_DATA_HOME");
    if (x && x[0] == '/') base = x;   // the XDG rule: a relative value is ignored
    else if (const char *h = std::getenv("HOME")) { if (*h) base = std::string(h) + "/.local/share"; }
    if (base.empty()) return std::string();
    base += "/skyodyssey/";
    std::error_code ec;
    std::filesystem::create_directories(base, ec);
    return ec ? std::string() : base;
}
}  // namespace skyo_os
#endif

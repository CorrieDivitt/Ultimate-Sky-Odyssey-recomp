// Linux (B181): the key table of src/vr/vr_host_sdl.h. Every virtual-key code our source asks GetAsyncKeyState for has an SDL scancode, and a held
// scancode is seen by that code only. No window, no game. Run: bash tools/linux/test_window.sh
#include "vr_host_sdl.h"

#include <cstdio>
#include <cstring>

extern "C" void skyo_flat_window_resized(int, int) {}

int main() {
    // the codes in src/vr (defaults; the SKYO_*_KEY variables may name any other code of the table)
    const int used[] = {0x10, 0x11, 0x12, 0x21, 0x22, 0x23, 0x24, 0x2D, 0x2E, 0x6A, 0x6F, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7B, 0x91};
    int failed = 0;
    Uint8 state[SDL_NUM_SCANCODES];
    for (int vk : used) {
        const SDL_Scancode s = skyo_host::scancode(vk);
        bool ok = s != SDL_SCANCODE_UNKNOWN;
        std::memset(state, 0, sizeof state);
        ok = ok && !skyo_host::key_held(state, SDL_NUM_SCANCODES, vk);
        state[s] = 1;
        for (int other : used) ok = ok && skyo_host::key_held(state, SDL_NUM_SCANCODES, other) == (other == vk);
        std::printf("  [%s] 0x%02X -> %s\n", ok ? "ok" : "FAIL", vk, SDL_GetScancodeName(s));
        failed += !ok;
    }
    // letters and digits (SDL's order of the digits is 1..9, 0)
    const struct { int vk; SDL_Scancode s; } more[] = {{'A', SDL_SCANCODE_A}, {'Z', SDL_SCANCODE_Z}, {'0', SDL_SCANCODE_0}, {'1', SDL_SCANCODE_1}, {'9', SDL_SCANCODE_9},
        {0x60, SDL_SCANCODE_KP_0}, {0x69, SDL_SCANCODE_KP_9}, {0x70, SDL_SCANCODE_F1}, {0x87, SDL_SCANCODE_F24}};
    for (const auto &m : more) if (skyo_host::scancode(m.vk) != m.s) { std::printf("  [FAIL] 0x%02X\n", m.vk); ++failed; }
    std::printf("key test: %d failed\n", failed);
    return failed ? 1 : 0;
}

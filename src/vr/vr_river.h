// SKYO_VR_RIVERS (B243, docs\CLUTTER.md): what the mesh builder needs to leave the game's river triangles out while our own river is drawn. Own code.
#pragma once
#include <atomic>
#include <cstdint>
namespace skyo { namespace river {
inline std::atomic<bool> g_on{false};
// TBP of the two river pictures: land textures 336 (brown) and 337 (blue-green), from the game's static TEX0 table (0x266060, 0x266080; read from memory states, the same in all)
inline bool is_tbp(std::uint32_t tbp) { return tbp == 0x2C54 || tbp == 0x2C64; }
// the 4 km land squares whose rivers we draw (vr_render.cpp kFarWater, kinds 336 / 337 without a height split)
inline bool is_square(double x, double z) {
    static const std::uint8_t S[][2] = {{19, 11}, {19, 12}, {20, 12}, {21, 12}, {22, 12}, {20, 13}, {21, 13}, {22, 13}, {21, 14}, {22, 14}, {28, 16}, {25, 17}, {27, 17}, {28, 17}, {28, 18}, {28, 19},
                                        {26, 34}, {24, 35}, {25, 35}, {26, 35}, {21, 55}, {21, 56}};
    const int cx = static_cast<int>(x / 4000.0), cz = static_cast<int>(z / 4000.0);
    for (const auto &s : S) if (s[0] == cx && s[1] == cz) return true;
    return false;
}
}}

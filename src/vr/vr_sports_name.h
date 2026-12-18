// B65: the name box of the Select Aircraft screen (vr_sports.h). O (build\\sports\\b65 run e2): the screen's two name texts (the big title and the bar underneath) are made from the ASCII name
// at the start of the aircraft's record, 0x3825F0 + index * 0xE4 (a 40-byte field: "PULSE JET \"TEST TYPE\"" for 2), every frame. Record 9 is inside the saved block, so the name is changed only while the
// entry is shown and put back at once (Cross / Triangle, the screen going away, the flag going off, the choice moving, a flight starting). SKYO_SPORTS_NAME=0 leaves the name alone.
#ifndef SKYO_VR_SPORTS_NAME_H
#define SKYO_VR_SPORTS_NAME_H
namespace skyo {
namespace sports {
inline void name_vblank(std::uint8_t *ram, std::uint64_t frame) {
    constexpr std::uint32_t rec = 0x3825F0u + 9u * 0xE4u, len = 40;
    static bool held = false;
    static std::uint8_t orig[len];
    const bool want = g_flag.load() && g_sel_up.load() && !g_name_off.load() && ld32(ram, kPlane) == 9u && (ram[kOwnSilver] & 0x80) != 0;
    if (want && !held) {
        std::memcpy(orig, ram + rec, len);
        held = true;
        std::fprintf(stderr, "[skyo-sports] vblank %llu: name box: record 9 name \"%.40s\" -> \"SPORTS MODEL\" (put back when the entry is left)\n", static_cast<unsigned long long>(frame), reinterpret_cast<const char *>(orig));
    }
    if (want) { std::memset(ram + rec, 0, len); std::memcpy(ram + rec, "SPORTS MODEL", 12); }
    else if (held) {
        std::memcpy(ram + rec, orig, len);
        held = false;
        std::fprintf(stderr, "[skyo-sports] vblank %llu: name box: record 9 name put back (\"%.40s\")\n", static_cast<unsigned long long>(frame), reinterpret_cast<const char *>(orig));
    }
}
}  // namespace sports
}  // namespace skyo
#endif

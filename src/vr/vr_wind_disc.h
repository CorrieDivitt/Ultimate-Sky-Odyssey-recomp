// Sky Odyssey B221: the game's alphabet for the WIND display, read from the player's own disc image when the game has not drawn it yet (Free Flight has no ACROBATIC POINTS, so the texture is never uploaded there).
// One picture of EDAT\SYSIME.AIM, decoded in memory and accepted only if its texture key is the one the game's own upload has (so the texture pack finds its version as usual). Nothing is written to disk, nothing of the
// picture is stored in our files, game memory is not touched. The read runs on its own thread with its own file handle (the runtime's disc::read shares one handle with the game's reads and is not used).
// Own code; the AIM walk is the one of tools\texpack\hudsrc.py.
#pragma once

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ps2/disc.hpp"
#include "ps2/os.hpp"
#include "ps2/system.hpp"
#include "vr_texpack.h"

namespace skyo::wind {

struct DiscPicture {
    std::vector<std::uint32_t> px;   // r | g << 8 | b << 16 | a << 24 (PS2 alpha: 128 = opaque); empty = not found, see why
    std::string why;
    double ms = 0;
    std::uint32_t bytes = 0;
};

// the 128 x 128 picture of an AIM file whose texture key is `want`; false = none
inline bool aim_picture_128(const std::vector<std::uint8_t> &d, std::uint64_t want, std::vector<std::uint32_t> &out) {
    struct Up { unsigned psm, w, h; std::size_t at, n; };
    auto u64 = [&](std::size_t o) { std::uint64_t v; std::memcpy(&v, d.data() + o, 8); return v; };
    std::vector<Up> ups;
    const std::size_t nq = d.size() / 16;
    for (std::size_t h = 0; h < nq; ++h) {   // every IMAGE transfer that follows BITBLTBUF (0x50) and TRXREG (0x52)
        if (u64(h * 16 + 8) != 0x50 || (u64(h * 16) >> 62) != 0) continue;
        const std::uint64_t bb = u64(h * 16);
        std::uint64_t tr = 0;
        bool have_tr = false;
        for (std::size_t k = 1; k < 8 && h + k < nq; ++k) {
            const std::uint64_t lo = u64((h + k) * 16), reg = u64((h + k) * 16 + 8);
            if (reg == 0x52) tr = lo, have_tr = true;
            if (have_tr && reg == 0 && ((lo >> 58) & 3) == 2) {
                const std::size_t at = (h + k + 1) * 16, n = static_cast<std::size_t>(lo & 0x7fff) * 16;
                if (at <= d.size() && n <= d.size() - at) ups.push_back({static_cast<unsigned>((bb >> 56) & 63), static_cast<unsigned>(tr & 0xfff), static_cast<unsigned>((tr >> 32) & 0xfff), at, n});
                break;
            }
        }
    }
    for (std::size_t i = 0; i < ups.size(); ++i) {
        const Up &t = ups[i];
        const bool four = t.psm == 0x14;
        if (t.w != 128 || t.h != 128 || (!four && t.psm != 0x13 && t.psm != 0x1b) || t.n < (four ? 8192u : 16384u)) continue;
        for (const std::size_t j : {i + 1, i + 2, i - 1}) {   // the palette upload next to it
            if (j >= ups.size() || ups[j].psm != 0) continue;
            const std::size_t colours = static_cast<std::size_t>(ups[j].w) * ups[j].h;
            if ((colours != 16 && colours != 256) || ups[j].n < colours * 4) continue;
            std::vector<std::uint32_t> px(128 * 128);
            bool ok = true;
            for (std::size_t p = 0; p < px.size() && ok; ++p) {
                std::size_t ix = four ? (d[t.at + p / 2] >> (4 * (p & 1))) & 15 : d[t.at + p];
                if (ix >= colours) { ok = false; break; }
                if (colours == 256) ix = (ix & 0xe7) | ((ix & 8) << 1) | ((ix & 16) >> 1);   // CSM1 CLUT swizzle
                std::memcpy(&px[p], d.data() + ups[j].at + ix * 4, 4);
            }
            if (ok && skyovr::texpack::skyo_key(reinterpret_cast<const std::uint8_t *>(px.data()), 128, 128) == want) { out = std::move(px); return true; }
        }
    }
    return false;
}

// where SYSIME.AIM lies in the disc image (call on the thread that runs the renderer; the runtime's file index is only read)
struct DiscPlace {
    std::string image;
    std::uint64_t offset = 0;
    std::uint32_t size = 0;
};
inline bool find_sysime(DiscPlace &p) {
    const auto e = ps2::disc::find("EDAT\\SYSIME.AIM");
    if (!e || e->directory || !e->size || e->size > 8u << 20) return false;
    p.image = ps2::g_options.disc_path, p.offset = static_cast<std::uint64_t>(e->sector) * ps2::disc::kSector, p.size = e->size;
    return !p.image.empty();
}

inline DiscPicture read_disc_picture(const DiscPlace &place, std::uint64_t want) {
    DiscPicture r;
    const double t0 = skyovr::texpack::now_ms();
    try {
        std::vector<std::uint8_t> d(place.size);
        std::FILE *f = ps2::os::open(place.image, "rb");
        if (!f) r.why = "the disc image cannot be opened";
        else {
#if defined(_WIN32)
            const bool sought = _fseeki64(f, static_cast<long long>(place.offset), SEEK_SET) == 0;
#else
            const bool sought = fseeko(f, static_cast<off_t>(place.offset), SEEK_SET) == 0;
#endif
            const bool got = sought && std::fread(d.data(), 1, d.size(), f) == d.size();
            std::fclose(f);
            if (!got) r.why = "SYSIME.AIM cannot be read from the disc image";
            else if (!aim_picture_128(d, want, r.px)) r.why = "no picture in SYSIME.AIM has the expected texture key";
            r.bytes = place.size;
        }
    } catch (const std::exception &e) {
        r.why = e.what();
    }
    r.ms = skyovr::texpack::now_ms() - t0;
    return r;
}

}  // namespace skyo::wind

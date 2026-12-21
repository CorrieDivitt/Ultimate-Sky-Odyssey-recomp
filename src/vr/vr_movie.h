// Sky Odyssey B117 (docs\MOVIES.md): the game's movies woven from their fields. Own code.
// During a movie the game draws every field as W x H2 PATH1 points (OP.PSS: 720 x 240) with their own colours; the fields alternate between two halves of a buffer (y 0.. = a frame's EVEN rows,
// y 256.. = its ODD rows). The mesh builder (EE thread) hands each such field to submit(); an even field followed by the next odd one makes a W x 2*H2 frame, which the renderer thread uploads
// into one texture (movie_step in vr_render.cpp) and the menu / panel pass draws as one quad.
// SKYO_MOVIE_WEAVE (default 1; 0 = as B116: VR black panel, flat the GS picture), SKYO_MOVIE_CROP (0 = the full width at 4:3, 1 = the console's centre 640 columns),
// SKYO_MOVIE_FILTER (reserved: 1 = Lanczos + sharpening, not built in B117).
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace skyo {
namespace movie {

constexpr std::uint64_t kTexHash = 0x4D4F5649455F3137ull;   // "MOVIE_17": the key of the one movie texture in the renderer's texture map

inline bool env_flag(const char *n, int def) { const char *e = std::getenv(n); return e && *e ? std::atoi(e) != 0 : def != 0; }
inline bool on() { static const bool v = env_flag("SKYO_MOVIE_WEAVE", 1); return v; }
inline int crop() { static const int v = env_flag("SKYO_MOVIE_CROP", 0) ? 1 : 0; return v; }
inline int filter() { static const int v = env_flag("SKYO_MOVIE_FILTER", 0) ? 1 : 0; return v; }

inline void log_settings() {
    static bool done = false;
    if (done) return;
    done = true;
    std::fprintf(stderr, "[skyo-movie] B117: SKYO_MOVIE_WEAVE %s (1 = the movie fields woven into one 720 x 480 texture on a quad; 0 = as B116: VR black panel, flat the GS picture) | SKYO_MOVIE_CROP %d (0 = full width at 4:3, 1 = the console's centre 640 columns) | SKYO_MOVIE_FILTER %d (reserved: Lanczos + sharpening is not built in B117)\n", on() ? "ON" : "off", crop(), filter());
}

struct State {
    std::mutex m;
    std::vector<std::uint32_t> work, pub;   // work: the frame being put together (even rows, then odd rows); pub: the last complete one
    int w = 0, h = 0;                       // work's size
    int pw = 0, ph = 0;                     // pub's size
    bool have_even = false;
    std::uint64_t even_field = 0;
    std::atomic<std::uint64_t> seq{0};      // complete frames published
    std::uint64_t fields = 0, frames = 0, unpaired = 0, odd_alone = 0, rejected = 0;
    std::uint64_t last_log_frames = 0;
};
inline State &st() { static State s; return s; }

// The mesh builder: one movie field of w x h2 colours (RGBA, row stride 720 in `src`, first row = row min_y), parity 0 = even rows, 1 = odd rows; field = the game's field number.
inline void submit(const std::uint32_t *src, int stride, int w, int h2, int parity, std::uint64_t field) {
    State &s = st();
    std::lock_guard<std::mutex> l(s.m);
    ++s.fields;
    if (s.w != w || s.h != 2 * h2) {   // a new movie (or a new size): start again
        s.w = w, s.h = 2 * h2;
        s.work.assign(static_cast<std::size_t>(s.w) * s.h, 0xFF000000u);
        s.have_even = false;
    }
    if (parity == 1 && !s.have_even) { ++s.odd_alone; return; }
    if (parity == 1 && field != s.even_field + 1) { ++s.unpaired; s.have_even = false; return; }   // the field of a frame's even rows was missed: wait for the next even field
    for (int r = 0; r < h2; ++r) std::memcpy(&s.work[(static_cast<std::size_t>(2 * r + parity)) * w], src + static_cast<std::size_t>(r) * stride, static_cast<std::size_t>(w) * 4);
    if (parity == 0) { s.have_even = true, s.even_field = field; return; }
    s.have_even = false;
    s.pub = s.work, s.pw = s.w, s.ph = s.h;
    ++s.frames;
    s.seq.fetch_add(1);
}

inline bool have_frame() { return st().seq.load() != 0; }

}  // namespace movie
}  // namespace skyo

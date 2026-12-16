// Stand-alone checks of src/vr/vr_flat.h (docs/FLAT_MODE.md): camera angles, letterbox, HUD placement, the hand-over gate with a flickering flight flag, the
// skip history, the picture mailbox. Build and run:
//   clang++ -std=c++20 -O1 -Isrc/vr tools/flat_test.cpp -o build/flat/flat_test.exe -pthread && build/flat/flat_test.exe
#include "vr_flat.h"

#include <cstdio>
#include <thread>

using namespace skyovr::flat;
static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)
static bool near(double a, double b, double e) { return std::fabs(a - b) <= e; }
static const double kDeg = 180.0 / 3.14159265358979;

int main() {
    // vertical angle of the original: 55.8 degrees; wider screens get a wider horizontal angle
    CHECK(near(2 * std::atan(view_half_tan_v(211.5, 1.0)) * kDeg, 55.8, 0.1));
    CHECK(near(2 * std::atan(view_half_tan_h(211.5, 1.0, 4.0 / 3.0)) * kDeg, 70.5, 0.4));    // 4:3 = the original's 70.8 within 0.4 %
    CHECK(near(2 * std::atan(view_half_tan_h(211.5, 1.0, 16.0 / 9.0)) * kDeg, 86.5, 0.3));
    CHECK(near(2 * std::atan(view_half_tan_h(211.5, 1.0, 3440.0 / 1440.0)) * kDeg, 103.3, 0.3));   // 21:9 as FLAT_RENDERER.md measured
    CHECK(near(2 * std::atan(view_half_tan_h(211.5, 1.0, 32.0 / 9.0)) * kDeg, 124.1, 0.3));
    CHECK(near(view_half_tan_v(211.5, 1.5), 1.5 * view_half_tan_v(211.5, 1.0), 1e-9));
    // letterbox
    Rect r = fit_rect(1920, 1080, 4.0 / 3.0);
    CHECK(r.h == 1080 && r.w == 1440 && r.x == 240 && r.y == 0);
    r = fit_rect(800, 800, 4.0 / 3.0);
    CHECK(r.w == 800 && r.h == 600 && r.y == 100);
    r = fit_rect(5120, 1440, 4.0 / 3.0);
    CHECK(r.w == 1920 && r.x == 1600);
    // HUD: a left tile touches the left edge of the safe width, a right tile the right one, a centre tile does not move
    {
        const int W = 3440, H = 1440;
        const double safe = 16.0 / 9.0;
        TilePlace a = place_tile(14, 16, 246, 236, 0, 0, 0, 0, W, H, 1.0, safe);   // compass: left
        TilePlace c = place_tile(158, 425, 720, 620, 0, 0, 0, 0, W, H, 1.0, safe);  // messages: centre
        TilePlace b = place_tile(745, 134, 932, 414, 0, 0, 0, 0, W, H, 1.0, safe);  // altitude: right
        const double hw = H * 4.0 / 3.0, safe_w = H * safe;
        CHECK(near(a.cx - a.w * 0 - (14 + 246) / 2.0 * hw / 960.0, 0.5 * (W - safe_w), 0.01));   // picture x 0 sits on the safe edge
        CHECK(near(c.cx, 0.5 * (W - hw) + (158 + 720) / 2.0 * hw / 960.0, 0.01));
        CHECK(near(b.cx + (960 - (745 + 932) / 2.0) * hw / 960.0, 0.5 * (W + safe_w), 0.01));    // picture x 960 sits on the right safe edge
        CHECK(near(a.w, 232 * hw / 960.0, 1e-6) && near(a.h, 220 * H / 672.0, 1e-6));            // size unchanged (unstretched: 4:3 box)
        TilePlace a0 = place_tile(14, 16, 246, 236, 0, 0, 0, 0, W, H, 1.0, 0.0);                  // safe 0 = the window's edge
        CHECK(near(a0.cx - (14 + 246) / 2.0 * hw / 960.0, 0.0, 0.01));
        TilePlace n = place_tile(14, 16, 246, 236, 0, 0, 0, 0, 1000, 1000, 1.0, safe);          // a narrow window: the HUD box shrinks to fit, nothing leaves the window
        CHECK(n.cx - n.w / 2 >= -0.01);
        TilePlace m = place_tile(14, 16, 246, 236, 14, 0, 34, 70, W, H, 1.0, safe);             // margins grow the tile, its rectangle stays
        CHECK(m.w > a.w && m.h > a.h && near(m.cx - m.w / 2 + 14 * hw / 960.0, a.cx - a.w / 2, 0.01));
        CHECK(tile_group(14, 246) == -1 && tile_group(570, 814) == 1 && tile_group(158, 720) == 0 && tile_group(0, 960) == 0);
    }
    // skyo_flat4: the side gauges at the window's edges at any shape, with the margin of the 4:3 picture; the groups by name
    {
        struct T { const char *n; double x0, y0, x1, y1; int grp; };
        const T tiles[] = {{"compass", 14, 16, 246, 236, -1}, {"points", 14, 236, 246, 302, -1}, {"throttle", 14, 402, 104, 656, -1}, {"thrbar", 104, 510, 146, 650, -1},
                           {"clock", 570, 30, 814, 112, 1}, {"icon", 814, 36, 916, 136, 1}, {"altitude", 745, 134, 932, 414, 1}, {"speed", 752, 416, 936, 652, 1},
                           {"messages", 158, 425, 720, 620, 0}, {"warning", 235, 170, 730, 310, 0}, {"mission", 300, 36, 564, 108, 0}, {"checkpoint", 30, 556, 930, 640, 0}, {"other", 0, 0, 960, 672, 0}};
        const int shapes[][2] = {{1920, 1080}, {3440, 1440}, {3840, 1080}, {5120, 1440}};
        for (const auto &s : shapes)
            for (const T &t : tiles) {
                CHECK(tile_group_named(t.n, t.x0, t.x1) == t.grp);
                const double hw = s[1] * 4.0 / 3.0, sx = hw / 960.0;
                TilePlace p = place_tile(t.x0, t.y0, t.x1, t.y1, 0, 0, 0, 0, s[0], s[1], 1.0, 0.0, true, t.grp);
                if (t.grp < 0) CHECK(near(p.cx - p.w / 2, t.x0 * sx, 0.01));                 // the margin from the window's left edge = the picture's own margin
                if (t.grp > 0) CHECK(near(s[0] - (p.cx + p.w / 2), (960 - t.x1) * sx, 0.01));   // and from the right edge
                if (t.grp == 0) CHECK(near(p.cx - p.w / 2, 0.5 * (s[0] - hw) + t.x0 * sx, 0.01));   // centre items stay on the box
            }
        // a tile that crosses a third's border moves with its group (by name), not by its rectangle
        CHECK(tile_group(250, 400) == 0 && tile_group_named("compass", 250, 400) == -1 && tile_group_named("popup", 0, 100) == -2 && tile_group_named("zzz", 14, 246) == -1);
        // the old placement is unchanged when no group is given
        CHECK(near(place_tile(14, 16, 246, 236, 0, 0, 0, 0, 3440, 1440, 1.0, 16.0 / 9.0).cx, place_tile(14, 16, 246, 236, 0, 0, 0, 0, 3440, 1440, 1.0, 16.0 / 9.0, true, -9).cx, 1e-9));
        // the stick settings: not the feature outside the flat4 build / without SKYO_FLAT
        CHECK(StickCfg::get().mode == 0 || SKYO_FLAT4_BUILD_ON);
    }
    // skip history and picture check
    {
        SkipHist h;
        for (std::uint64_t f = 100; f < 110; ++f) h.note(f, true);
        for (std::uint64_t f = 110; f < 120; ++f) h.note(f, false);
        CHECK(h.state(105) == 2 && h.state(115) == 1 && h.state(500) == 0);
        CHECK(!h.picture_complete(112, 110, 3));    // too soon after the release (needs 3 fields)
        CHECK(h.picture_complete(113, 110, 3));
        CHECK(!h.picture_complete(111, 110, 0));    // field 109 (tag 111 - 2) was skipped
        CHECK(h.picture_complete(112, 110, 0));
    }
    // gate: a long flight with a 3-field flicker and a real pause
    {
        SkipHist h;
        Gate g(6, 4, 3, 3);
        std::uint64_t field = 0, gs = 0;
        std::uint32_t pnr_tag = 0;
        int ours_frames = 0, switches = 0, skip_on_in_pnr = 0, flicker_shown_pnr = 0;
        Gate::Source last = Gate::kPnr;
        for (int step = 0; step < 400; ++step) {
            ++field, gs = field + 2;
            bool flight = step >= 20 && step < 300;
            if (step >= 100 && step < 103) flight = false;            // the 3-field flicker
            g.mesh(field, true, flight);
            const bool ready = true;
            Gate::Out o = g.step(ready, gs, true, pnr_tag, h);
            h.note(gs, o.skip_want);                                  // the GS thread records what it was told
            pnr_tag = static_cast<std::uint32_t>(gs);                  // the newest PNR picture is the present of the field just drawn
            if (o.show != last) ++switches, last = o.show;
            if (o.show == Gate::kOurs) ++ours_frames;
            if (o.show == Gate::kPnr && o.skip_want) ++skip_on_in_pnr;
            if (step >= 100 && step < 106 && o.show == Gate::kPnr) ++flicker_shown_pnr;
        }
        CHECK(switches == 2);                 // PNR -> ours -> PNR, nothing in between
        CHECK(skip_on_in_pnr == 0);           // the skip is never on while PNR's picture is shown
        CHECK(flicker_shown_pnr == 0);        // the 3-field flicker never reached the screen
        CHECK(ours_frames > 270 && ours_frames < 300);
        CHECK(g.source() == Gate::kPnr);
        std::printf("gate: %d frames of ours, %d switches\n", ours_frames, switches);
    }
    // gate: the skip starts only after the warm-up frames, and the first PNR picture shown after a flight was drawn with 3D
    {
        SkipHist h;
        Gate g(2, 2, 3, 3);
        std::uint64_t gs = 1000;
        int first_skip = -1, n_ours = 0;
        for (int i = 0; i < 12; ++i) {
            g.mesh(500 + i, true, true);
            Gate::Out o = g.step(true, gs + i, true, 0, h);
            if (o.show == Gate::kOurs) ++n_ours;
            if (o.skip_want && first_skip < 0) first_skip = n_ours;
        }
        CHECK(first_skip == 4);               // entered on frame 2 (n_ours 1), warm 3 more shown, then the skip: n_ours = 4
        // leave: non-flight fields; no PNR picture yet: stays on ours with the skip released
        std::uint64_t f = 600;
        bool left_start = false, stayed = true;
        for (int i = 0; i < 6; ++i) {
            g.mesh(f + i, true, false);
            Gate::Out o = g.step(true, 2000 + i, true, 1990, h);       // old PNR picture: drawn with the skip on
            for (std::uint64_t k = 1985; k < 1995; ++k) h.note(k, true);
            left_start = left_start || o.left_start;
            if (o.show != Gate::kOurs) stayed = false;
            CHECK(!(o.skip_want && g.leaving()));
        }
        CHECK(left_start && stayed);
        for (std::uint64_t k = 2000; k < 2010; ++k) h.note(k, false);
        Gate::Out o = g.step(true, 2010, true, 2008, h);               // a picture of present 2008 (fields 2006..2008 drawn with 3D)
        CHECK(o.left_done && o.show == Gate::kPnr);
    }
    // mailbox: a writer thread and a reader never wait for each other, the reader always gets a complete picture
    {
        Mailbox mb;
        std::atomic<bool> stop{false};
        std::thread w([&] {
            std::vector<std::uint32_t> px(640 * 448);
            for (std::uint32_t t = 1; !stop.load(); ++t) {
                std::fill(px.begin(), px.end(), t);
                mb.put(px.data(), 640, 448, t);
            }
        });
        std::uint64_t seq = 0, got = 0, bad = 0;
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(400);
        while (std::chrono::steady_clock::now() < end) {
            Mailbox::View v;
            if (mb.take(seq, v)) {
                seq = v.seq, ++got;
                for (std::uint32_t i = 0; i < v.w * v.h; i += 997) if (v.px[i] != v.tag) ++bad;
                mb.release();
            }
        }
        stop = true;
        w.join();
        CHECK(got > 10 && bad == 0);
        std::printf("mailbox: %llu pictures taken, %llu torn, %llu put\n", (unsigned long long)got, (unsigned long long)bad, (unsigned long long)mb.puts());
    }
    std::printf(g_fail ? "FAILED %d\n" : "all checks passed\n", g_fail);
    return g_fail ? 1 : 0;
}

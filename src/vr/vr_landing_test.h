// Sky Odyssey: TEST ONLY helper for the hidden test runs of the landing guide and the open world (docs\LANDING_GUIDE.md, docs\OPEN_WORLD.md). Own code.
// SKYO_LANDING_TEST_SCRIPT=<file> (never set by a launcher; nothing here runs without it): a text file, one command per line, run in order by a thread of the game process,
// that does what the owner's tester's script (build\inv52\fu.py, an outside process) did, from inside, so no process has to be found:
//   ff <frame>            wait for the replay of a recorded flight to reach game frame <frame>, wait until that flight is over (end bit 0x283FBC & 0x04000000), then force Free Flight (game mode 4, stage 4, all areas open,
//                         unlimited fuel) with the words and the 2 ms loop of fu.py's pre() until the game has started the new flight (the flight counter 0x283FA0 restarts)
//   wait <n>              n flight ticks (one per game frame)
//   place <x> <up> <z> <ticks>   hold the aircraft's position (x, height above the sea, z; metres) for <ticks> ticks, every tick (the game then loads the land there and the ground height catches up)
//   fly <heading> <pitch> <thr>  hold the aircraft's attitude (heading degrees, pitch degrees up) and the throttle (percent) every tick, until `unfly`
//   unfly
//   cam <n>               hold the game's camera mode word (1 = chase behind the aircraft); cam -1 = let go
//   key                   the toggle key's action
//   status <n>            print a status line every n ticks (position, height above ground, speed, autopilot word, grid cell, stage, guide state), 0 = stop
//   quit                  end the process
// Lines starting with # are comments.
#pragma once
#include <atomic>
#include <cmath>
#include <cstring>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <thread>

#include "vr_snap.h"   // B80: `snap`
#include "vr_sports.h"   // B65: the `sin` / `sports` / `dump` commands

namespace skyo {
namespace landing {
namespace test {

struct Ctl {
    std::atomic<std::uint64_t> ticks{0}, frame{0};
    std::atomic<bool> hold_pos{false}, hold_att{false};
    std::atomic<std::uint64_t> pos_until{0};
    std::atomic<std::int64_t> px{0}, py{0}, pz{0};
    std::atomic<int> att_pitch{0}, att_yaw{0};
    std::atomic<float> thr{100.0f};
    std::atomic<int> status_every{0};
    std::atomic<std::uint32_t> setf_addr[8] = {};   // B57: `setf <hex address> <float>`: a float word held every tick (the game's clock and weather for the shadow pictures)
    std::atomic<float> setf_val[8] = {};
    std::atomic<int> setf_n{0};
    std::atomic<int> cam{-1};   // the camera mode word 0x283FC0 held every tick (1 = chase, 2 = first person, 3 = front, 0 = lagging chase); -1 = not touched
};
inline Ctl C;
inline std::uint8_t *g_ram = nullptr;

inline std::uint32_t r32(std::uint32_t a) { std::uint32_t v; std::memcpy(&v, g_ram + a, 4); return v; }
inline std::int64_t r64(std::uint32_t a) { std::int64_t v; std::memcpy(&v, g_ram + a, 8); return v; }
inline void w32(std::uint32_t a, std::uint32_t v) { std::memcpy(g_ram + a, &v, 4); }
inline void w64(std::uint32_t a, std::int64_t v) { std::memcpy(g_ram + a, &v, 8); }
inline void sleep_ms(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
inline void wait_ticks(std::uint64_t n) {   // 30 s without a flight tick (the flight ended, a menu): the script ends the process
    const std::uint64_t t0 = C.ticks.load();
    std::uint64_t last = t0;
    auto lt = std::chrono::steady_clock::now();
    while (C.ticks.load() < t0 + n) {
        sleep_ms(2);
        const std::uint64_t now = C.ticks.load();
        if (now != last) last = now, lt = std::chrono::steady_clock::now();
        else if (std::chrono::steady_clock::now() - lt > std::chrono::seconds(30)) { std::fprintf(stderr, "[skyo-test] no flight tick for 30 s (crashed flight or a menu): quit\n"); std::fflush(stderr); std::_Exit(0); }
    }
}

inline void pre() {   // fu.py pre(): Free Flight forced
    w32(0x283f7c, 4), w32(0x282ea4, 4), w32(0x383fb8, 4);
    std::memset(g_ram + 0x383fbc, 1, 20);
    w32(0x3840bc, 7), w32(0x3840c0, 1);
    w64(0x3840b8, r64(0x3840b8) | (static_cast<std::int64_t>(0xe000) << 19));
}
inline void worker(std::string path) {
    std::ifstream f(path);
    if (!f) { std::fprintf(stderr, "[skyo-test] cannot open the script %s\n", path.c_str()); return; }
    std::fprintf(stderr, "[skyo-test] script %s started\n", path.c_str());
    std::string line;
    while (std::getline(f, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream is(line);
        std::string c;
        is >> c;
        std::fprintf(stderr, "[skyo-test] > %s (tick %llu, frame %llu)\n", line.c_str(), static_cast<unsigned long long>(C.ticks.load()), static_cast<unsigned long long>(C.frame.load()));
        if (c == "ff" || c == "ffnow") {   // ffnow (B61): the same, without waiting for the recorded flight to be over (the flight is alive; used to choose another aircraft in the recorded Select Aircraft screen)
            std::uint64_t n = 8400;
            is >> n;
            while (C.frame.load() < n) sleep_ms(20);
            if (c == "ff") while (!(r32(0x283fbc) & 0x04000000u)) sleep_ms(5);
            const std::int64_t q = r64(0x283fa0);
            const auto t0 = std::chrono::steady_clock::now();
            for (;;) {
                const double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                const std::int64_t cnt = r64(0x283fa0);
                if (dt > 25.0 || (dt > 1.0 && cnt > 30 && cnt < q)) break;
                pre();
                sleep_ms(2);
            }
            std::fprintf(stderr, "[skyo-test] Free Flight forced: game mode %u, stage %u, plane at (%.0f, %.0f, %.0f)\n", r32(0x283f7c), r32(0x282ea4), r64(0x375fa0 + 0x550) / 32768.0, -r64(0x375fa0 + 0x558) / 32768.0, r64(0x375fa0 + 0x560) / 32768.0);
        } else if (c == "wait") {
            std::uint64_t n = 60;
            is >> n;
            wait_ticks(n);
        } else if (c == "place") {
            double x = 0, up = 0, z = 0;
            std::uint64_t n = 120;
            is >> x >> up >> z >> n;
            C.px = static_cast<std::int64_t>(x * 32768.0), C.py = -static_cast<std::int64_t>(up * 32768.0), C.pz = static_cast<std::int64_t>(z * 32768.0);
            C.pos_until = C.ticks.load() + n;
            C.hold_pos = true;
            wait_ticks(n + 1);
            C.hold_pos = false;
        } else if (c == "fly") {
            double h = 0, p = 0, t = 100;
            is >> h >> p >> t;
            C.att_pitch = static_cast<int>(p * 65536.0 / 360.0), C.att_yaw = static_cast<int>(h * 65536.0 / 360.0);
            C.thr = static_cast<float>(t);
            C.hold_att = true;
        } else if (c == "setf") {
            std::string a;
            double v = 0;
            is >> a >> v;
            const int n = C.setf_n.load();
            const std::uint32_t av = static_cast<std::uint32_t>(std::strtoul(a.c_str(), nullptr, 16));
            bool reused = false;   // B80: the same address again = the same slot (a script can change the clock more than 8 times)
            for (int k = 0; k < n; ++k) if (C.setf_addr[k].load() == av) { C.setf_val[k] = static_cast<float>(v), reused = true; break; }
            if (!reused && n < 8) { C.setf_addr[n] = static_cast<std::uint32_t>(std::strtoul(a.c_str(), nullptr, 16)), C.setf_val[n] = static_cast<float>(v), C.setf_n = n + 1; }
        } else if (c == "setw") {   // B58: `setw <hex address> <value>`: a 32-bit word written ONCE (a float value when it has a decimal point), at this point of the script (the game's flash word 0x28432C)
            std::string a2, v;
            is >> a2 >> v;
            const std::uint32_t ad = static_cast<std::uint32_t>(std::strtoul(a2.c_str(), nullptr, 16));
            if (v.find('.') != std::string::npos) { const float fv = static_cast<float>(std::atof(v.c_str())); std::uint32_t w; std::memcpy(&w, &fv, 4); w32(ad, w); }
            else w32(ad, static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 0)));
        } else if (c == "sin") {   // B65 TEST: `sin <lx> <ly> <up 0..1> <down 0..1>` = the Sports Model's inputs (stick -1..1, ly > 0 = pulled back); `sin off` = the pad again
            std::string a;
            is >> a;
            if (a == "off") sports::g_test.on = false;
            else {
                const double lx = std::atof(a.c_str());
                double ly = 0, up = 0, dn = 0;
                is >> ly >> up >> dn;
                sports::g_test.lx = static_cast<float>(lx), sports::g_test.ly = static_cast<float>(ly), sports::g_test.up = static_cast<float>(up), sports::g_test.dn = static_cast<float>(dn), sports::g_test.on = true;
            }
        } else if (c == "sports") {   // B65 TEST: `sports 0|1` sets the host flag
            int v = 0;
            is >> v;
            sports::g_flag = v != 0;
        } else if (c == "dump") {   // B65 TEST: `dump <hex address> <length>`: the bytes and their ASCII on stderr
            std::string a;
            std::uint32_t n = 64;
            is >> a >> n;
            const std::uint32_t ad = static_cast<std::uint32_t>(std::strtoul(a.c_str(), nullptr, 16));
            for (std::uint32_t o = 0; o < n; o += 32) {
                char hx[100] = {}, as[40] = {};
                for (std::uint32_t i = 0; i < 32 && o + i < n; ++i) { const unsigned char b = g_ram[ad + o + i]; std::snprintf(hx + i * 3, 4, "%02x ", b); as[i] = (b >= 32 && b < 127) ? static_cast<char>(b) : '.'; }
                std::fprintf(stderr, "[skyo-test] dump %06x: %s |%s|\n", ad + o, hx, as);
            }
        } else if (c == "cam") {
            int n = 1;
            is >> n;
            C.cam = n;
        } else if (c == "unfly") {
            C.hold_att = false;
        } else if (c == "snap") {   // B80 TEST: `snap <n> <label>`: the next n presented pictures are dumped (needs SKYO_FLAT_DUMP / SKYO_VR_DUMP), files named <label>_...
            int n = 1;
            std::string lb = "snap";
            is >> n >> lb;
            skyo::snap::request(n, lb.c_str());
            wait_ticks(static_cast<std::uint64_t>(n) + 3);
        } else if (c == "key") {
            detail::toggle("the scripted key press", C.frame.load());
        } else if (c == "status") {
            int n = 0;
            is >> n;
            C.status_every = n;
        } else if (c == "quit") {
            std::fprintf(stderr, "[skyo-test] quit\n");
            std::fflush(stderr);
            std::_Exit(0);
        } else {
            std::fprintf(stderr, "[skyo-test] unknown command: %s\n", line.c_str());
        }
    }
    std::fprintf(stderr, "[skyo-test] script ended\n");
}

inline void tick(std::uint8_t *ram, std::uint64_t frame) {
    static const char *path = std::getenv("SKYO_LANDING_TEST_SCRIPT");
    if (!path || !*path) return;
    static bool started = false;
    if (!started) { started = true; g_ram = ram; std::thread(worker, std::string(path)).detach(); }
    C.frame = frame;
    const std::uint64_t t = ++C.ticks;
    if (C.hold_pos.load() && t <= C.pos_until.load()) {
        w64(0x375fa0 + 0x550, C.px.load()), w64(0x375fa0 + 0x558, C.py.load()), w64(0x375fa0 + 0x560, C.pz.load());
        w64(0x457240, C.px.load()), w64(0x457248, C.py.load()), w64(0x457250, C.pz.load());   // the aircraft's own actor (fu.py setpos): the block above is a copy of it
    }
    if (C.hold_att.load()) {
        const std::int32_t a[3] = {C.att_pitch.load(), C.att_yaw.load(), 0};
        std::memcpy(ram + 0x375fa0 + 0x4b0, a, 12);
        const float th = C.thr.load();
        std::memcpy(ram + 0x375fa0 + 0x620, &th, 4);
    }
    for (int i = 0; i < C.setf_n.load(); ++i) { const float v = C.setf_val[i].load(); std::memcpy(ram + C.setf_addr[i].load(), &v, 4); }
    if (C.cam.load() >= 0) w32(0x283fc0, static_cast<std::uint32_t>(C.cam.load()));
    const int se = C.status_every.load();
    if (se > 0 && t % static_cast<std::uint64_t>(se) == 0) {
        float hag, kmh, fuel;
        std::memcpy(&hag, ram + 0x375fa0 + 0x5c4, 4), std::memcpy(&kmh, ram + 0x375fa0 + 0x610, 4), std::memcpy(&fuel, ram + 0x375fa0 + 0x618, 4);
        const double x = r64(0x375fa0 + 0x550) / 32768.0, z = r64(0x375fa0 + 0x560) / 32768.0, up = -r64(0x375fa0 + 0x558) / 32768.0;
        const int cx = static_cast<int>(std::floor(x / 1000.0)), cz = static_cast<int>(std::floor(z / 1000.0));
        const int cell = (cx >= 0 && cx < 160 && cz >= 0 && cz < 280) ? static_cast<int>(static_cast<std::int8_t>(ram[0x28BDD0 + cz * 160 + cx])) : -99;
        std::fprintf(stderr, "[skyo-test] status tick %llu frame %llu: pos (%.0f, %.0f up, %.0f) hag %.1f %.0f km/h fuel %.1f | autopilot %u over %u cell(%d,%d)=%d (-99 = off the map) stage %u mode %u | guide plates %d runway 0x%X crashed %u\n", static_cast<unsigned long long>(t), static_cast<unsigned long long>(frame), x, up, z, hag, kmh, fuel,
                     r32(0x283f10), r32(0x284008), cx, cz, cell, r32(0x282ea4), r32(0x283f7c), detail::S.live, detail::A.id, r32(0x375fa0 + 0x730));
    }
}

}  // namespace test
}  // namespace landing
}  // namespace skyo

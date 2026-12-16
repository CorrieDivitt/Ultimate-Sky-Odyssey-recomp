// Offline test harness for the VR renderer (not part of the PNR build): replays the SKYO_TAP dumps of docs\TAP_PROTOTYPE.md
// (prims_<f>.bin, ram_<f+1>.bin, tex_<hash>.bin from a SKYO_TAP=<dir> run) into the bridge, so the offscreen renderer can be checked without
// the game or a headset.  Usage: vr_replay <tapdir> <field> [<field> ...]   (env SKYO_VR=1 SKYO_VR_OFFSCREEN=1 SKYO_VR_DUMP=<outdir> ...)
#include "vr_bridge.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>

static std::vector<std::uint8_t> slurp(const std::string &p) {
    std::vector<std::uint8_t> b;
    if (std::FILE *f = std::fopen(p.c_str(), "rb")) {
        std::fseek(f, 0, SEEK_END);
        b.resize(static_cast<std::size_t>(std::ftell(f)));
        std::fseek(f, 0, SEEK_SET);
        if (!b.empty() && std::fread(b.data(), 1, b.size(), f) != b.size()) b.clear();
        std::fclose(f);
    }
    return b;
}

int main(int argc, char **argv) {
    setvbuf(stderr, nullptr, _IONBF, 0);
    if (argc < 3) { std::fprintf(stderr, "usage: vr_replay <tapdir> <field> ...\n"); return 2; }
    const std::string dir = argv[1];
    skyo_vr_start();
    // all textures of the directory
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\tex_*.bin").c_str(), &fd);
    int nt = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const auto b = slurp(dir + "\\" + fd.cFileName);
            if (b.size() < 8) continue;
            std::uint32_t w, hh;
            std::memcpy(&w, b.data(), 4);
            std::memcpy(&hh, b.data() + 4, 4);
            const std::uint64_t hash = std::strtoull(fd.cFileName + 4, nullptr, 16);
            skyo_vr_texture(hash, w, hh, reinterpret_cast<const std::uint32_t *>(b.data() + 8));
            ++nt;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    std::fprintf(stderr, "[replay] %d textures sent\n", nt);
    for (int i = 2; i < argc; ++i) {
        const std::uint64_t f = std::strtoull(argv[i], nullptr, 10);
        const auto prims = slurp(dir + "\\prims_" + std::to_string(f) + ".bin");
        const auto ram = slurp(dir + "\\ram_" + std::to_string(f + 1) + ".bin");
        SkyoVrCamera cam{};
        cam.field = f;
        if (ram.size() >= 8 + 192 + 12) {
            cam.cam_frame = f + 1;
            std::memcpy(cam.view, ram.data() + 8, 64);
            std::memcpy(cam.proj, ram.data() + 72, 64);
            std::memcpy(cam.k, ram.data() + 200, 12);
            cam.valid = 1;
        }
        skyo_vr_submit_field(prims.data(), static_cast<std::uint32_t>(prims.size() / SKYO_VR_REC_BYTES), &cam);
        std::fprintf(stderr, "[replay] field %llu: %zu records\n", static_cast<unsigned long long>(f), prims.size() / SKYO_VR_REC_BYTES);
        std::this_thread::sleep_for(std::chrono::milliseconds(2500));
    }
    skyo_vr_shutdown();
    return 0;
}

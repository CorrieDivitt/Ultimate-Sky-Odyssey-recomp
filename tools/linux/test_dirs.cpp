// Linux check of the folder lookups (build B179):
//   clang++ -std=gnu++20 -Isrc/vr -I<pnr>/runtime/include tools/linux/test_dirs.cpp -lpthread -o test_dirs
#include <cstdio>

#include "vr_landing.h"
#include "vr_speedrun.h"

int main() {
    char exe[MAX_PATH] = {};
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::printf("exe=%s\nsettings=%s\nspeedrun=%s\n", exe, skyo::landing::cfg::memcard_dir().c_str(), skyo::spd::detail::ini_path().c_str());
}

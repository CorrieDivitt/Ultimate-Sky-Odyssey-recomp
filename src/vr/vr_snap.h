// Sky Odyssey B80: TEST ONLY picture request from the test script (vr_landing_test.h `snap <n> <label>`): the next n presented pictures (flat) or meshes (VR offscreen)
// are dumped to SKYO_FLAT_DUMP / SKYO_VR_DUMP under the label. Nothing happens unless the script uses it. Own code.
#pragma once
#include <atomic>
#include <cstring>
namespace skyo {
namespace snap {
inline std::atomic<int> left{0};
inline char label[96] = "snap";
inline void request(int n, const char *l) { std::strncpy(label, l && *l ? l : "snap", sizeof label - 1); label[sizeof label - 1] = 0; left = n; }
}  // namespace snap
}  // namespace skyo

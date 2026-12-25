// Sky Odyssey texture packs, the renderer half (docs\TEXPACK.md sections 3, 7 and 8). Own code.
// A pack (tools\texpack, format version 1) holds 4x BC7 replacements of game textures, found by the renderer's texture key (near land and objects, HUD) or by index (far land, far objects).
// Everything here is header-only (the runtime's CMake lists the renderer's .cpp files by name): vr_render.cpp includes it after GpuTex.
//  - the pack file is read by a background thread (and CRC-checked there); the render thread only creates the Vulkan image and records the copy, within a per-frame byte budget;
//  - the original texture stays until the replacement is resident, and stays loaded: the live toggle only switches which descriptor set the draw takes;
//  - video memory is bounded (SKYO_VR_TEXPACK_MB), least recently drawn entries are evicted;
//  - a missing, old or damaged pack = one log line and the original textures.
// Switches: SKYO_VR_TEXPACK (land and objects) and SKYO_VR_TEXPACK_HUD (HUD): a pack path or 0; default on only in the skyo_tex build (SKYO_TEX_BUILD).
#pragma once
#include "vr_next.h"
#ifndef SKYO_TEX_BUILD
#define SKYO_TEX_BUILD 0
#endif

#ifdef _WIN32
#include <windows.h>
#else
#include "vr_os.h"
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace skyovr {
namespace texpack {

constexpr std::uint32_t kNone = 0xFFFFFFFFu;

// ---- the key: port of tools\texpack\bc7wrap.cpp skyo_key (itself a port of gs.cpp snapshot(), hash version 1)
namespace hv1 {
constexpr std::uint64_t P1 = 0x9E3779B185EBCA87ull, P2 = 0xC2B2AE3D27D4EB4Full, P3 = 0x165667B19E3779F9ull;
inline std::uint64_t rotl64(std::uint64_t v, int r) { return (v << r) | (v >> (64 - r)); }
inline std::uint64_t fmix64(std::uint64_t h) { h ^= h >> 33; h *= 0xFF51AFD7ED558CCDull; h ^= h >> 33; h *= 0xC4CEB9FE1A85EC53ull; h ^= h >> 33; return h; }
inline std::uint64_t mix64(std::uint64_t h, std::uint64_t v) { return rotl64(h ^ (v * P2), 29) * P1 + P3; }
inline std::uint64_t hash64(const std::uint8_t *p, std::size_t n) {
    std::uint64_t a = P1 + P2, b = P2, c = 0, d = 0 - P1;
    std::size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        std::uint64_t w[4];
        std::memcpy(w, p + i, 32);
        a = rotl64(a + w[0] * P2, 31) * P1, b = rotl64(b + w[1] * P2, 31) * P1, c = rotl64(c + w[2] * P2, 31) * P1, d = rotl64(d + w[3] * P2, 31) * P1;
    }
    std::uint64_t h = rotl64(a, 1) + rotl64(b, 7) + rotl64(c, 12) + rotl64(d, 18) + n;
    for (; i + 8 <= n; i += 8) { std::uint64_t w; std::memcpy(&w, p + i, 8); h = mix64(h, w); }
    for (; i < n; ++i) h = mix64(h, p[i]);
    return fmix64(h);
}
inline std::uint64_t fnv64(std::uint64_t h, const void *p, std::size_t n) { const std::uint8_t *b = static_cast<const std::uint8_t *>(p); for (std::size_t i = 0; i < n; ++i) h = (h ^ b[i]) * 1099511628211ull; return h; }
}  // namespace hv1
inline std::uint64_t skyo_key(const std::uint8_t *rgba, std::uint32_t w, std::uint32_t h) {
    std::uint64_t k = hv1::fnv64(hv1::fnv64(1469598103934665603ull, &w, 4), &h, 4);
    return hv1::mix64(k, hv1::hash64(rgba, static_cast<std::size_t>(w) * h * 4));
}

inline std::uint32_t crc32(const std::uint8_t *p, std::size_t n) {   // zlib's polynomial (the pack's crc32 field)
    static const std::vector<std::uint32_t> tab = [] {
        std::vector<std::uint32_t> t(256 * 4);
        for (std::uint32_t i = 0; i < 256; ++i) { std::uint32_t c = i; for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1; t[i] = c; }
        for (std::uint32_t i = 0; i < 256; ++i) for (int s = 1; s < 4; ++s) t[s * 256 + i] = (t[(s - 1) * 256 + i] >> 8) ^ t[t[(s - 1) * 256 + i] & 255];
        return t;
    }();
    std::uint32_t c = 0xFFFFFFFFu;
    std::size_t i = 0;
    for (; i + 4 <= n; i += 4) {
        std::uint32_t w;
        std::memcpy(&w, p + i, 4);
        c ^= w;
        c = tab[768 + (c & 255)] ^ tab[512 + ((c >> 8) & 255)] ^ tab[256 + ((c >> 16) & 255)] ^ tab[c >> 24];
    }
    for (; i < n; ++i) c = tab[(c ^ p[i]) & 255] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

inline double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
inline std::uint32_t ceil_pow2(std::uint32_t v) { std::uint32_t p = 1; while (p < v) p <<= 1; return p; }
inline std::uint32_t float_bits(float f) { std::uint32_t u; std::memcpy(&u, &f, 4); return u; }

struct KeyRec { std::uint64_t key; std::uint32_t entry; };
struct Entry {
    std::uint16_t w0 = 0, h0 = 0, w = 0, h = 0;
    std::uint8_t nmips = 0, flags = 0;
    std::uint64_t off = 0, size = 0;
    std::uint32_t crc = 0;
    bool bad = false;
};

inline std::uint64_t level_bytes(std::uint32_t w, std::uint32_t h) { return static_cast<std::uint64_t>((w + 3) / 4) * ((h + 3) / 4) * 16; }
inline std::uint64_t chain_bytes(std::uint32_t w, std::uint32_t h, std::uint32_t n) {
    std::uint64_t s = 0;
    for (std::uint32_t l = 0; l < n; ++l) s += level_bytes(std::max(1u, w >> l), std::max(1u, h >> l));
    return s;
}

// ---- one pack file: header, key table, entry table, index tables (all small, read at start); the data is read on demand
struct PackFile {
    std::string path, label, model;
    std::FILE *f = nullptr;
    std::mutex fm;
    std::uint64_t file_size = 0, off_data = 0;
    std::uint32_t builder = 0, n_bad = 0, base = 0;   // base: first global slot of this pack
    std::vector<KeyRec> keys, land, obj, aim;
    std::vector<Entry> ents;
    std::vector<std::pair<std::uint16_t, std::uint16_t>> sizes;   // distinct (w0, h0), for the crop lookup
    bool hud = false;
    ~PackFile() { if (f) std::fclose(f); }

    static std::uint32_t rd32(const std::uint8_t *p) { std::uint32_t v; std::memcpy(&v, p, 4); return v; }
    static std::uint64_t rd64(const std::uint8_t *p) { std::uint64_t v; std::memcpy(&v, p, 8); return v; }
    bool read_at(std::uint64_t off, void *dst, std::size_t n) {
        std::lock_guard<std::mutex> l(fm);
#ifdef _WIN32
        if (_fseeki64(f, static_cast<__int64>(off), SEEK_SET) != 0) return false;
#else
        if (fseeko(f, static_cast<off_t>(off), SEEK_SET) != 0) return false;
#endif
        return std::fread(dst, 1, n, f) == n;
    }
    // false = unusable (err says why); true = usable (damaged single entries are marked bad)
    bool open(const std::string &p, bool is_hud, std::string &err) {
        path = p, hud = is_hud;
        f = std::fopen(p.c_str(), "rb");
        if (!f) { err = "cannot open the file"; return false; }
#ifdef _WIN32
        _fseeki64(f, 0, SEEK_END);
        file_size = static_cast<std::uint64_t>(_ftelli64(f));
#else
        fseeko(f, 0, SEEK_END);
        file_size = static_cast<std::uint64_t>(ftello(f));
#endif
        std::uint8_t h[256];
        if (file_size < 256 || !read_at(0, h, 256)) { err = "shorter than the 256-byte header"; return false; }
        if (std::memcmp(h, "SKTP", 4) != 0) { err = "not a texture pack (magic is not SKTP)"; return false; }
        if (rd32(h + 4) != 1) { err = "format version " + std::to_string(rd32(h + 4)) + " (this renderer reads version 1: old or new pack)"; return false; }
        if (rd32(h + 8) != 1) { err = "hash version " + std::to_string(rd32(h + 8)) + " (this renderer knows hash version 1: the keys would not match)"; return false; }
        if (rd32(h + 164) != 4) { err = "upscale factor " + std::to_string(rd32(h + 164)) + " (expected 4)"; return false; }
        builder = rd32(h + 12);
        const std::uint32_t n_aim = rd32(h + 16), n_ent = rd32(h + 20), n_keys = rd32(h + 24), n_land = rd32(h + 28), n_obj = rd32(h + 32);
        const std::uint64_t off_keys = rd64(h + 36), off_ents = rd64(h + 44), off_land = rd64(h + 52), off_obj = rd64(h + 60), off_aim = rd64(h + 68);
        off_data = rd64(h + 76);
        const std::uint64_t want = rd64(h + 84);
        if (want != file_size) { err = "file size " + std::to_string(file_size) + " bytes, the header says " + std::to_string(want) + " (truncated or damaged)"; return false; }
        char mt[33] = {};
        std::memcpy(mt, h + 128, 32);
        model = mt;
        auto fits = [&](std::uint64_t off, std::uint64_t cnt, std::uint64_t each) { return off <= file_size && cnt <= (file_size - off) / each; };
        if (!fits(off_keys, n_keys, 12) || !fits(off_ents, n_ent, 32) || !fits(off_land, n_land, 12) || !fits(off_obj, n_obj, 12) || !fits(off_aim, n_aim, 12) || n_ent > 1000000u) { err = "a table lies outside the file (damaged header)"; return false; }
        auto read_keys = [&](std::vector<KeyRec> &v, std::uint64_t off, std::uint32_t n) -> bool {
            std::vector<std::uint8_t> b(static_cast<std::size_t>(n) * 12);
            if (n && !read_at(off, b.data(), b.size())) return false;
            v.resize(n);
            for (std::uint32_t i = 0; i < n; ++i) v[i].key = rd64(b.data() + 12 * i), v[i].entry = rd32(b.data() + 12 * i + 8);
            return true;
        };
        if (!read_keys(keys, off_keys, n_keys) || !read_keys(land, off_land, n_land) || !read_keys(obj, off_obj, n_obj) || !read_keys(aim, off_aim, n_aim)) { err = "cannot read the tables"; return false; }
        std::vector<std::uint8_t> eb(static_cast<std::size_t>(n_ent) * 32);
        if (n_ent && !read_at(off_ents, eb.data(), eb.size())) { err = "cannot read the entry table"; return false; }
        ents.resize(n_ent);
        std::map<std::uint32_t, int> sz;
        for (std::uint32_t i = 0; i < n_ent; ++i) {
            const std::uint8_t *e = eb.data() + 32 * i;
            Entry &E = ents[i];
            std::uint16_t v[4];
            std::memcpy(v, e, 8);
            E.w0 = v[0], E.h0 = v[1], E.w = v[2], E.h = v[3], E.nmips = e[8], E.flags = e[9], E.off = rd64(e + 12), E.size = rd64(e + 20), E.crc = rd32(e + 28);
            std::uint32_t want_mips = 1;
            for (std::uint32_t m = std::max<std::uint32_t>(E.w, E.h); m > 1; m >>= 1) ++want_mips;
            if (E.w0 == 0 || E.h0 == 0 || E.w == 0 || E.h == 0 || E.w > 8192 || E.h > 8192 || E.nmips != want_mips || E.size != chain_bytes(E.w, E.h, E.nmips) || E.off < off_data || E.off > file_size || E.size > file_size - E.off) E.bad = true, ++n_bad;
            else if (E.w0 != 0) sz[(std::uint32_t(E.w0) << 16) | E.h0] = 1;
        }
        for (const auto &kv : sz) sizes.push_back({static_cast<std::uint16_t>(kv.first >> 16), static_cast<std::uint16_t>(kv.first & 0xFFFF)});
        for (std::size_t i = 1; i < keys.size(); ++i) if (keys[i - 1].key >= keys[i].key) { err = "the key table is not sorted (damaged)"; return false; }
        return true;
    }
    std::uint32_t find_key(std::uint64_t key) const {
        auto it = std::lower_bound(keys.begin(), keys.end(), key, [](const KeyRec &a, std::uint64_t k) { return a.key < k; });
        if (it == keys.end() || it->key != key || it->entry >= ents.size() || ents[it->entry].bad) return kNone;
        return it->entry;
    }
};

struct Config {
    std::string path_tex, path_hud;
    std::uint64_t budget = 3072ull << 20, frame_bytes = 8ull << 20;
    int key_vk = 0x79;   // F10
    bool start_on = true, crc = true;
    std::uint32_t verify = 0;
    std::string script, report;
    double log_s = 5.0;
    int test_delay_ms = 0;
    long test_corrupt_slot = -1;
    static const char *env(const char *n) { const char *v = std::getenv(n); return v && *v ? v : nullptr; }
    static std::string dirname2(std::string p) {   // <project>\build\farland\farland.bin -> <project>\build
        for (int i = 0; i < 2; ++i) { const std::size_t s = p.find_last_of("\\/"); if (s == std::string::npos) return ""; p.erase(s); }
        return p;
    }
    static Config from_env(std::string &log) {
        Config c;
        std::string base;
        if (const char *ff = env("SKYO_VR_FARLAND_FILE")) base = dirname2(ff);
#ifdef _WIN32
        if (base.empty() && SKYO_TEX_BUILD) {   // skyo_next4 (the launcher sets no SKYO_VR_FARLAND_FILE): <project>\build is found from the exe, <project>\external\ps2-native-recomp\build\native-<name>\ps2run.exe, as the far land file is
            char exe[MAX_PATH] = {};
            if (GetModuleFileNameA(nullptr, exe, MAX_PATH)) {
                std::string e = exe;
                for (int i = 0; i < 5; ++i) { const std::size_t s = e.find_last_of("\\/"); if (s == std::string::npos) { e.clear(); break; } e.erase(s); }
                if (!e.empty()) base = e + "\\build";
            }
        }
#else
        if (base.empty() && SKYO_TEX_BUILD) {   // skyo_next4 (the launcher sets no SKYO_VR_FARLAND_FILE): <project>\build is found from the exe, <project>\external\ps2-native-recomp\build\native-<name>\ps2run.exe, as the far land file is
            char exe[MAX_PATH] = {};
            if (GetModuleFileNameA(nullptr, exe, MAX_PATH)) {
                std::string e = exe;
                for (int i = 0; i < 5; ++i) { const std::size_t s = e.find_last_of('/'); if (s == std::string::npos) { e.clear(); break; } e.erase(s); }
                if (!e.empty()) base = e + "/build";
            }
        }
#endif
        auto pick = [&](const char *name, const char *def_file, std::string &out) {
            const char *v = env(name);
            if (v) { if (v[0] == '0' && !v[1]) { log += std::string(" ") + name + "=0"; return; } out = v; log += std::string(" ") + name + "=" + v + "(env)"; }
#ifdef _WIN32
            else if (SKYO_TEX_BUILD && !base.empty()) { out = base + "\\texpack\\" + def_file; log += std::string(" ") + name + "=" + out + "(default skyo_tex)"; }
#else
            else if (SKYO_TEX_BUILD && !base.empty()) { out = base + "/texpack/" + def_file; log += std::string(" ") + name + "=" + out + "(default skyo_tex)"; }
#endif
            else log += std::string(" ") + name + "=off(default)";
        };
        pick("SKYO_VR_TEXPACK", "skyo_tex_v4_s70.pack", c.path_tex);
        pick("SKYO_VR_TEXPACK_HUD", "skyo_hud_o3.pack", c.path_hud);
        if (const char *v = env("SKYO_VR_TEXPACK_MB")) c.budget = static_cast<std::uint64_t>(std::max(16.0, std::atof(v))) << 20;
        if (const char *v = env("SKYO_VR_TEXPACK_FRAME_MB")) c.frame_bytes = static_cast<std::uint64_t>(std::max(0.25, std::atof(v)) * 1048576.0);
        if (const char *v = env("SKYO_VR_TEXPACK_KEY")) c.key_vk = std::atoi(v);
        if (const char *v = env("SKYO_VR_TEXPACK_START")) c.start_on = !(v[0] == '0' && !v[1]);
        if (const char *v = env("SKYO_VR_TEXPACK_CRC")) c.crc = !(v[0] == '0' && !v[1]);
        if (const char *v = env("SKYO_VR_TEXPACK_TEST_CORRUPT_SLOT")) c.test_corrupt_slot = std::atol(v);   // test only: flip a byte of this slot after reading, so the CRC check must reject it
        if (const char *v = env("SKYO_VR_TEXPACK_TEST_READ_DELAY_MS")) c.test_delay_ms = std::max(0, std::atoi(v));   // test only: the loader thread sleeps this long before each file read
        if (const char *v = env("SKYO_VR_TEXPACK_VERIFY")) c.verify = static_cast<std::uint32_t>(std::atoi(v));
        if (const char *v = env("SKYO_VR_TEXPACK_SCRIPT")) c.script = v;
        if (const char *v = env("SKYO_VR_TEXPACK_REPORT")) c.report = v;
        if (const char *v = env("SKYO_VR_TEXPACK_LOG_S")) c.log_s = std::max(0.2, std::atof(v));
        return c;
    }
};

struct Stats {
    std::uint64_t near_reg = 0, near_exact = 0, near_crop = 0, near_miss_nocand = 0, near_miss_cand = 0, memo_hits = 0;
    std::uint64_t far_reg = 0, far_hit = 0, far_nopack = 0, far_size_bad = 0, far_key_bad = 0, obj_reg = 0, obj_hit = 0, obj_bad = 0;
    std::uint64_t crop_jobs = 0, crop_bytes = 0, crop_copy_bytes = 0;
    std::atomic<std::uint64_t> crop_hash_us{0}, crop_hash_bytes{0};
    std::atomic<std::uint64_t> loads{0}, load_bytes{0}, load_us{0}, load_fail{0}, crc_fail{0};
    std::uint64_t uploads = 0, upload_bytes = 0, evictions = 0, budget_blocked = 0, reloads = 0;
    double upload_cpu_ms = 0, upload_cpu_max_ms = 0, upload_frame_max_bytes = 0;
    std::uint64_t draws_pack = 0, draws_wait = 0, draws_orig = 0, draws_nearest_pack = 0;
    std::uint64_t first_ready_ms = 0;
};

// what the manager needs from the renderer (set at init)
struct Env {
    VkDevice dev = VK_NULL_HANDLE;
    std::function<std::uint32_t(std::uint32_t, VkMemoryPropertyFlags)> mem_type;
    std::function<VkDescriptorSet()> alloc_set;
    std::uint32_t max_allocs = 4096;
};

template <class Tex>   // Tex = GpuTex: needs pent (u32), pset (VkDescriptorSet), pus, pvs (float), pdraws (u32), key, w, h
class Manager {
public:
    enum St : std::uint8_t { Idle, Queued, Loading, Ready, Resident, Bad };
    ~Manager() { stop(); }

    std::atomic<bool> on{false};
    bool active() const { return !packs_.empty(); }
    int key_vk() const { return cfg_.key_vk; }

    // Called once, on the render thread, with the device ready. bc_ok: the device was created with textureCompressionBC and BC7 is sampleable.
    void init(const Env &env, bool bc_ok) {
        env_ = env;
        std::string cl = "[skyo-tex] settings:";
        cfg_ = Config::from_env(cl);
        std::fprintf(stderr, "%s (SKYO_VR_TEXPACK_MB=%llu video memory budget, _FRAME_MB=%.2f upload budget per frame, _KEY=%d, _CRC=%d)\n", cl.c_str(), static_cast<unsigned long long>(cfg_.budget >> 20), static_cast<double>(cfg_.frame_bytes) / 1048576.0, cfg_.key_vk, cfg_.crc ? 1 : 0);
        if (cfg_.path_tex.empty() && cfg_.path_hud.empty()) return;
        if (!bc_ok) { std::fprintf(stderr, "[skyo-tex] the GPU cannot sample BC7 (textureCompressionBC / format features missing): packs off, original textures only\n"); return; }
        const double t0 = now_ms();
        std::uint32_t base = 0;
        for (int k = 0; k < 2; ++k) {
            const std::string &p = k == 0 ? cfg_.path_tex : cfg_.path_hud;
            if (p.empty()) continue;
            auto pf = std::make_unique<PackFile>();
            pf->label = k == 0 ? "land+objects" : "HUD";
            std::string err;
            if (!pf->open(p, k == 1, err)) { std::fprintf(stderr, "[skyo-tex] %s pack %s: UNUSABLE: %s. Original textures are used for it.\n", pf->label.c_str(), p.c_str(), err.c_str()); continue; }
            pf->base = base;
            base += static_cast<std::uint32_t>(pf->ents.size());
            std::fprintf(stderr, "[skyo-tex] %s pack %s: %.1f MB, model '%s', builder %u, %zu entries (%u damaged-entry records skipped), %zu keys, land table %zu, object table %zu, %zu distinct source sizes, opened in %.1f ms\n", pf->label.c_str(), p.c_str(),
                         static_cast<double>(pf->file_size) / 1048576.0, pf->model.c_str(), pf->builder, pf->ents.size(), pf->n_bad, pf->keys.size(), pf->land.size(), pf->obj.size(), pf->sizes.size(), now_ms() - t0);
            packs_.push_back(std::move(pf));
        }
        if (packs_.empty()) return;
        for (auto &pf : packs_) for (std::uint32_t i = 0; i < pf->ents.size(); ++i) { Slot s; s.pack = static_cast<std::uint8_t>(&pf - &packs_[0]); s.idx = i; if (pf->ents[i].bad) s.st = Bad; slots_.push_back(std::move(s)); }
        on = cfg_.start_on;
        brief_ = cfg_.log_s < 2.0;   // SKYO_VR_TEXPACK_LOG_S below 2: only the short per-period line
        parse_script();
        stop_ = false;
        worker_ = std::thread([this] { worker_main(); });
        std::fprintf(stderr, "[skyo-tex] packs %s at start; toggle: key virtual-code %d (F10 = 121; SKYO_VR_TEXPACK_KEY changes it, 0 = no key), all packs together; both texture sets stay loaded, so switching back is instant (a texture evicted meanwhile reloads from disk)\n", on ? "ON" : "OFF", cfg_.key_vk);
    }

    void stop() {
        if (!worker_.joinable()) return;
        { std::lock_guard<std::mutex> l(qm_); stop_ = true; }
        cv_.notify_all();
        worker_.join();
    }

    // ---- registration (render thread)
    // A near texture (key = the runtime's content key). px: the pixels as the runtime handed them (alpha 0..128).
    void register_near(Tex *g, std::uint64_t key, std::uint32_t w, std::uint32_t h, const std::vector<std::uint32_t> &px) {
        if (packs_.empty()) return;
        g->key = key;
        ++st_.near_reg;
        if (cfg_.verify && verified_ < cfg_.verify && px.size() == static_cast<std::size_t>(w) * h) {
            ++verified_;
            const std::uint64_t k2 = skyo_key(reinterpret_cast<const std::uint8_t *>(px.data()), w, h);
            if (k2 != key) { ++verify_bad_; if (verify_bad_ <= 5) std::fprintf(stderr, "[skyo-tex] VERIFY: texture %016llx %ux%u: skyo_key(pixels) = %016llx (the key the runtime gave does not equal the pack's hash of these pixels)\n", static_cast<unsigned long long>(key), w, h, static_cast<unsigned long long>(k2)); }
        }
        // exact key
        for (auto &pf : packs_) {
            const std::uint32_t e = pf->find_key(key);
            if (e == kNone) continue;
            const Entry &E = pf->ents[e];
            if (E.w0 != w || E.h0 != h) continue;   // same hash, other size: cannot happen with the size in the key, so ignore
            ++st_.near_exact;
            attach(g, pf->base + e, 1.0f, 1.0f, true);
            memo_[key] = Memo{g, pf->base + e, 1.0f, 1.0f, 1, 0};
            return;
        }
        // crop lookup candidates by size only (cheap); the hashing is done by the worker thread, once per texture (memoised)
        std::vector<Cand> cands;
        for (auto &pf : packs_)
            for (const auto &s : pf->sizes)
                if ((s.first != w || s.second != h) && s.first <= w && s.second <= h && ceil_pow2(s.first) == w && ceil_pow2(s.second) == h) cands.push_back({static_cast<std::uint8_t>(&pf - &packs_[0]), s.first, s.second});
        if (px.size() < static_cast<std::size_t>(w) * h) cands.clear();
        if (cands.empty()) { ++st_.near_miss_nocand; memo_[key] = Memo{g, kNone, 1.0f, 1.0f, 3, 0}; return; }
        ++st_.crop_jobs;
        memo_[key] = Memo{g, kNone, 1.0f, 1.0f, 0, static_cast<std::uint32_t>(cands.size())};
        HashJob j;   // only the top-left rectangle that the largest candidate covers is copied (the render thread must not copy a whole 1024x1024 texture)
        std::uint32_t mw = 0, mh = 0;
        for (const Cand &c : cands) mw = std::max<std::uint32_t>(mw, c.w0), mh = std::max<std::uint32_t>(mh, c.h0);
        j.key = key, j.w = mw, j.h = mh, j.px.resize(static_cast<std::size_t>(mw) * mh), j.cands = std::move(cands);
        for (std::uint32_t y = 0; y < mh; ++y) std::memcpy(j.px.data() + static_cast<std::size_t>(y) * mw, px.data() + static_cast<std::size_t>(y) * w, static_cast<std::size_t>(mw) * 4);
        j.win_w = w, j.win_h = h;
        st_.crop_copy_bytes += static_cast<std::uint64_t>(j.px.size()) * 4;
        { std::lock_guard<std::mutex> l(qm_); hashq_.push_back(std::move(j)); }
        cv_.notify_one();
    }
    // B127 (SKYO_VR_TEX_EVICT): the renderer frees the entry g (the original texture with this key): it leaves its slot's owner list and its memo, so that nothing keeps a pointer to it (the pack image itself stays as it is)
    void forget(Tex *g, std::uint64_t key) {
        if (packs_.empty()) return;
        if (g->pent != kNone && g->pent < slots_.size()) { auto &o = slots_[g->pent].owners; o.erase(std::remove(o.begin(), o.end(), g), o.end()); }
        const auto it = memo_.find(key);
        if (it != memo_.end() && it->second.owner == g) memo_.erase(it);
    }
    // A far texture: which = 0 land (index in farland.bin, key checked), 1 object (index in farobj.bin, size and the IMAGE.AIM cross-check). Only the land+objects pack.
    void register_index(int which, Tex *g, std::uint32_t idx, std::uint32_t w, std::uint32_t h, const std::vector<std::uint32_t> &px, std::uint32_t aim = kNone) {
        if (packs_.empty() || packs_[0]->hud) return;
        PackFile &pf = *packs_[0];
        (which == 0 ? st_.far_reg : st_.obj_reg)++;
        const std::vector<KeyRec> &tab = which == 0 ? pf.land : pf.obj;
        if (idx >= tab.size() || tab[idx].entry == kNone || tab[idx].entry >= pf.ents.size() || pf.ents[tab[idx].entry].bad) { ++st_.far_nopack; return; }
        const Entry &E = pf.ents[tab[idx].entry];
        if (E.w0 != w || E.h0 != h) { ++(which == 0 ? st_.far_size_bad : st_.obj_bad); return; }
        if (which == 0) {
            const std::uint64_t k = skyo_key(reinterpret_cast<const std::uint8_t *>(px.data()), w, h);   // once per far texture, at its upload
            if (k != tab[idx].key) { ++st_.far_key_bad; if (st_.far_key_bad <= 5) std::fprintf(stderr, "[skyo-tex] far land texture %u: key %016llx differs from the pack's %016llx (another farland.bin?): original kept\n", idx, static_cast<unsigned long long>(k), static_cast<unsigned long long>(tab[idx].key)); return; }
        } else if (aim != kNone && aim < pf.aim.size() && pf.aim[aim].entry != kNone && pf.aim[aim].entry != tab[idx].entry) { ++st_.obj_bad; return; }
        g->key = tab[idx].key;
        ++(which == 0 ? st_.far_hit : st_.obj_hit);
        attach(g, pf.base + tab[idx].entry, 1.0f, 1.0f, which == 1);   // far land: loaded when a draw wants it (pick); object textures: all of them now (45 small ones)
    }

    // ---- draw time (render thread). Returns true when the pack texture is to be used: set / us / vs are then replaced.
    bool pick(Tex &g, VkDescriptorSet &set, float &us, float &vs, bool nearest) {
        ++g.pdraws;
        if (g.pent == kNone) { ++st_.draws_orig; return false; }
        Slot &s = slots_[g.pent];
        s.last_used = frame_;
        if (!on.load(std::memory_order_relaxed)) { ++st_.draws_orig; return false; }
        if (g.pset) { set = g.pset, us = g.pus, vs = g.pvs; ++st_.draws_pack; if (nearest) ++st_.draws_nearest_pack; return true; }
        if (s.st == Idle) request(g.pent, true);   // demanded now: the front of the queue
        ++st_.draws_wait;
        return false;
    }

    // ---- once per frame, before the original uploads are recorded (render thread)
    void begin_frame(std::uint64_t field, bool key_down) {
        ++frame_;
        field_ = field;
        if (packs_.empty()) return;
        if (cfg_.key_vk && key_down && !key_last_) toggle("the key");
        key_last_ = key_down;
        while (script_pos_ < script_.size() && field >= script_[script_pos_]) { toggle("test script"); ++script_pos_; }
        // results of the worker
        std::deque<HashRes> hr;
        std::deque<ReadyItem> ri;
        {
            std::lock_guard<std::mutex> l(qm_);
            hr.swap(hashres_);
            ri.swap(ready_);
        }
        for (HashRes &r : hr) {
            auto it = memo_.find(r.key);
            if (it == memo_.end()) continue;
            Memo &m = it->second;
            if (r.slot == kNone) { m.state = 3; ++st_.near_miss_cand; continue; }
            m.state = 2, m.slot = r.slot, m.us = r.us, m.vs = r.vs;
            ++st_.near_crop;
            attach(m.owner, r.slot, r.us, r.vs, true);
        }
        for (ReadyItem &r : ri) {
            Slot &s = slots_[r.slot];
            ready_bytes_ -= std::min<std::uint64_t>(ready_bytes_, r.data.size());
            if (!r.ok) { s.st = Bad; continue; }   // read error or CRC mismatch: this entry is never used again (original kept); already logged by the worker
            s.host = std::move(r.data), s.st = Ready;
            ready_list_.push_back(r.slot);
        }
        // limbo (evicted images wait 3 frames: the GPU may still read them) -> pool or destroyed
        while (!limbo_.empty() && limbo_.front().frame + 3 <= frame_) {
            Img im = limbo_.front().img;
            limbo_.pop_front();
            limbo_bytes_ -= im.size;
            if (resident_bytes_ + pooled_bytes_ + im.size <= cfg_.budget) { pool_[im.key].push_back(im), pooled_bytes_ += im.size; }
            else destroy_img(im);
        }
    }

    // Records the copies for the Ready entries within the frame budget. used: the renderer's staging counter for this frame.
    void upload(VkCommandBuffer cmd, VkBuffer staging, std::uint8_t *staging_ptr, VkDeviceSize staging_cap, VkDeviceSize &used) {
        if (packs_.empty() || ready_list_.empty()) return;
        const double t0 = now_ms();
        std::uint64_t bytes_frame = 0;
        while (!ready_list_.empty()) {
            const std::uint32_t id = ready_list_.front();
            Slot &s = slots_[id];
            if (s.st != Ready) { ready_list_.pop_front(); continue; }
            if (bytes_frame && bytes_frame + s.host.size() > cfg_.frame_bytes) break;
            used = (used + 255) & ~VkDeviceSize(255);
            if (used + s.host.size() > staging_cap) break;   // staging full: next frame
            PackFile &pf = *packs_[s.pack];
            const Entry &E = pf.ents[s.idx];
            Img im;
            if (!acquire(E.w, E.h, E.nmips, im)) { ++st_.budget_blocked; break; }   // video-memory budget with nothing to evict: wait
            std::memcpy(staging_ptr + used, s.host.data(), s.host.size());
            VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, b.srcAccessMask = 0, b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b.image = im.image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, E.nmips, 0, 1};
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            std::vector<VkBufferImageCopy> rg(E.nmips);
            VkDeviceSize o = used;
            for (std::uint32_t l = 0; l < E.nmips; ++l) {
                const std::uint32_t mw = std::max(1u, std::uint32_t(E.w) >> l), mh = std::max(1u, std::uint32_t(E.h) >> l);
                rg[l] = {};
                rg[l].bufferOffset = o, rg[l].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, rg[l].imageExtent = {mw, mh, 1};
                o += level_bytes(mw, mh);
            }
            vkCmdCopyBufferToImage(cmd, staging, im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, E.nmips, rg.data());
            b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
            used += s.host.size();
            bytes_frame += s.host.size();
            st_.upload_bytes += s.host.size(), ++st_.uploads;
            if (s.uploaded_once) ++st_.reloads;
            s.uploaded_once = true;
            s.img = im, s.st = Resident;
            resident_bytes_ += im.size, ++resident_n_;
            s.host.clear(), s.host.shrink_to_fit();
            ready_list_.pop_front();
            for (Tex *g : s.owners) g->pset = im.set;
            if (!st_.first_ready_ms) st_.first_ready_ms = static_cast<std::uint64_t>(now_ms());
        }
        const double ms = now_ms() - t0;
        st_.upload_cpu_ms += ms, st_.upload_cpu_max_ms = std::max(st_.upload_cpu_max_ms, ms), st_.upload_frame_max_bytes = std::max<double>(st_.upload_frame_max_bytes, static_cast<double>(bytes_frame));
    }

    // ---- statistics: one line every 5 s, and the report file
    void log_stats(bool force = false) {
        if (packs_.empty()) return;
        const double t = now_ms();
        if (!force && t - last_log_ms_ < cfg_.log_s * 1000.0) return;
        last_log_ms_ = t;
        std::size_t qn = 0, hq = 0;
        { std::lock_guard<std::mutex> l(qm_); qn = hiq_.size() + normq_.size(); hq = hashq_.size(); }
        const Period p0 = per_;
        per_.draws_pack = st_.draws_pack, per_.draws_orig = st_.draws_orig, per_.draws_wait = st_.draws_wait, per_.uploads = st_.uploads, per_.upload_bytes = st_.upload_bytes;
        std::fprintf(stderr, "[skyo-tex] last %.1f s: draws pack %llu / original %llu / waiting for the pack %llu, uploaded %llu entries (%.1f MB), at field %llu\n", cfg_.log_s, static_cast<unsigned long long>(per_.draws_pack - p0.draws_pack), static_cast<unsigned long long>(per_.draws_orig - p0.draws_orig),
                     static_cast<unsigned long long>(per_.draws_wait - p0.draws_wait), static_cast<unsigned long long>(per_.uploads - p0.uploads), static_cast<double>(per_.upload_bytes - p0.upload_bytes) / 1048576.0, static_cast<unsigned long long>(field_));
        if (!brief_) std::fprintf(stderr, "[skyo-tex] packs %s | resident %u entries %.1f MB (pool %.1f MB, evicted-waiting %.1f MB, budget %llu MB, %u allocations) | queued %zu, ready %zu, hash jobs %zu | loaded %llu (%.1f MB, read+crc %.0f ms total, %llu failed, %llu crc), uploaded %llu (%.1f MB, %llu reloads, cpu mean %.3f max %.3f ms per frame, max %.1f MB in a frame), evicted %llu, budget-blocked %llu"
                     " | draws since start: pack %llu, original %llu, waiting for the pack %llu (nearest-filter draws on pack textures %llu)"
                     " | near: %llu textures, %llu exact, %llu crop, %llu miss (no candidate size %llu, candidates but no hit %llu) | far land %llu: %llu in pack (%llu size, %llu key, %llu no entry) | far objects %llu: %llu in pack (%llu rejected) | crop hashing: %llu jobs, %.1f MB hashed, %.2f ms total (worker thread), %.1f MB copied (render thread)\n",
                     on.load() ? "ON" : "OFF", resident_n_, static_cast<double>(resident_bytes_) / 1048576.0, static_cast<double>(pooled_bytes_) / 1048576.0, static_cast<double>(limbo_bytes_) / 1048576.0, static_cast<unsigned long long>(cfg_.budget >> 20), allocs_, qn, ready_list_.size(), hq,
                     static_cast<unsigned long long>(st_.loads.load()), static_cast<double>(st_.load_bytes.load()) / 1048576.0, static_cast<double>(st_.load_us.load()) / 1000.0, static_cast<unsigned long long>(st_.load_fail.load()), static_cast<unsigned long long>(st_.crc_fail.load()),
                     static_cast<unsigned long long>(st_.uploads), static_cast<double>(st_.upload_bytes) / 1048576.0, static_cast<unsigned long long>(st_.reloads), st_.upload_cpu_ms / std::max<double>(1.0, double(frame_)), st_.upload_cpu_max_ms, st_.upload_frame_max_bytes / 1048576.0,
                     static_cast<unsigned long long>(st_.evictions), static_cast<unsigned long long>(st_.budget_blocked), static_cast<unsigned long long>(st_.draws_pack), static_cast<unsigned long long>(st_.draws_orig), static_cast<unsigned long long>(st_.draws_wait), static_cast<unsigned long long>(st_.draws_nearest_pack),
                     static_cast<unsigned long long>(st_.near_reg), static_cast<unsigned long long>(st_.near_exact), static_cast<unsigned long long>(st_.near_crop), static_cast<unsigned long long>(st_.near_miss_nocand + st_.near_miss_cand), static_cast<unsigned long long>(st_.near_miss_nocand), static_cast<unsigned long long>(st_.near_miss_cand),
                     static_cast<unsigned long long>(st_.far_reg), static_cast<unsigned long long>(st_.far_hit), static_cast<unsigned long long>(st_.far_size_bad), static_cast<unsigned long long>(st_.far_key_bad), static_cast<unsigned long long>(st_.far_nopack), static_cast<unsigned long long>(st_.obj_reg), static_cast<unsigned long long>(st_.obj_hit), static_cast<unsigned long long>(st_.obj_bad),
                     static_cast<unsigned long long>(st_.crop_jobs), static_cast<double>(st_.crop_hash_bytes.load()) / 1048576.0, static_cast<double>(st_.crop_hash_us.load()) / 1000.0, static_cast<double>(st_.crop_copy_bytes) / 1048576.0);
        if (verified_) std::fprintf(stderr, "[skyo-tex] VERIFY: %u textures re-hashed, %u keys differ from the runtime's\n", verified_, verify_bad_);
        if (!cfg_.report.empty()) write_report();
    }
    const Stats &stats() const { return st_; }
    std::uint32_t resident() const { return resident_n_; }

private:
    struct Cand { std::uint8_t pack; std::uint16_t w0, h0; };
    struct HashJob { std::uint64_t key = 0; std::uint32_t w = 0, h = 0, win_w = 0, win_h = 0;   // w, h: the copied rectangle; win_w, win_h: the game's window
         std::vector<std::uint32_t> px; std::vector<Cand> cands; };
    struct HashRes { std::uint64_t key; std::uint32_t slot; float us, vs; };
    struct ReadyItem { std::uint32_t slot; std::vector<std::uint8_t> data; bool ok; };
    struct Memo { Tex *owner; std::uint32_t slot; float us, vs; int state; std::uint32_t ncand; };   // state 0 = crop job running, 1 exact, 2 crop hit, 3 miss
    struct Img { VkImage image = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkDescriptorSet set = VK_NULL_HANDLE; VkDeviceSize size = 0; std::uint64_t key = 0; };
    struct Slot { std::uint8_t pack = 0; std::uint32_t idx = 0; St st = Idle; std::vector<std::uint8_t> host; Img img; std::uint64_t last_used = 0; bool uploaded_once = false; std::vector<Tex *> owners; };
    struct Limbo { Img img; std::uint64_t frame; };

    Config cfg_;
    Env env_;
    std::vector<std::unique_ptr<PackFile>> packs_;
    std::vector<Slot> slots_;
    std::unordered_map<std::uint64_t, Memo> memo_;
    Stats st_;
    std::uint64_t frame_ = 0, field_ = 0;
    bool key_last_ = false;
    std::vector<std::uint64_t> script_;
    std::size_t script_pos_ = 0;
    std::uint32_t verified_ = 0, verify_bad_ = 0;
    double last_log_ms_ = 0;
    struct Period { std::uint64_t draws_pack = 0, draws_orig = 0, draws_wait = 0, uploads = 0, upload_bytes = 0; };
    Period per_;
    bool brief_ = false;

    // loader thread state
    std::mutex qm_;
    std::condition_variable cv_;
    std::thread worker_;
    bool stop_ = true;
    std::deque<std::uint32_t> hiq_, normq_;
    std::deque<HashJob> hashq_;
    std::deque<HashRes> hashres_;
    std::deque<ReadyItem> ready_;
    std::atomic<std::uint64_t> ready_bytes_{0};
    std::deque<std::uint32_t> ready_list_;   // render thread: slots whose host data is Ready

    // GPU
    std::map<std::uint64_t, std::vector<Img>> pool_;
    std::deque<Limbo> limbo_;
    std::vector<VkDescriptorSet> free_sets_;
    VkDeviceSize resident_bytes_ = 0, pooled_bytes_ = 0, limbo_bytes_ = 0;
    std::uint32_t resident_n_ = 0, allocs_ = 0;

    void parse_script() {   // "<field>:toggle,<field>:toggle" (test only)
        std::string s = cfg_.script;
        std::size_t i = 0;
        while (i < s.size()) {
            const std::size_t c = s.find(',', i);
            const std::string tok = s.substr(i, c == std::string::npos ? std::string::npos : c - i);
            const std::size_t k = tok.find(':');
            if (k != std::string::npos) script_.push_back(static_cast<std::uint64_t>(std::strtoull(tok.c_str(), nullptr, 10)));
            if (c == std::string::npos) break;
            i = c + 1;
        }
        std::sort(script_.begin(), script_.end());
        if (!script_.empty()) std::fprintf(stderr, "[skyo-tex] SKYO_VR_TEXPACK_SCRIPT: %zu scripted toggle(s) (test only)\n", script_.size());
    }
    void toggle(const char *how) {
        const bool n = !on.load();
        on = n;
        std::fprintf(stderr, "[skyo-tex] TOGGLE (%s) at field %llu: packs now %s | %u entries resident (%.1f MB), %llu draws used the pack so far | the other set stays loaded: the next picture shows the change\n", how, static_cast<unsigned long long>(field_), n ? "ON" : "OFF", resident_n_, static_cast<double>(resident_bytes_) / 1048576.0, static_cast<unsigned long long>(st_.draws_pack));
    }

    void attach(Tex *g, std::uint32_t slot, float us, float vs, bool preload) {
        g->pent = slot, g->pus = us, g->pvs = vs;
        Slot &s = slots_[slot];
        s.owners.push_back(g);
        if (s.st == Resident) g->pset = s.img.set;
        else if (preload && s.st == Idle && on.load()) request(slot, false);
    }
    void request(std::uint32_t slot, bool high) {
        Slot &s = slots_[slot];
        if (s.st != Idle) return;
        s.st = Queued;
        { std::lock_guard<std::mutex> l(qm_); (high ? hiq_ : normq_).push_back(slot); }
        cv_.notify_one();
    }

    // ---- GPU images
    static std::uint64_t img_key(std::uint32_t w, std::uint32_t h, std::uint32_t n) { return std::uint64_t(w) | std::uint64_t(h) << 16 | std::uint64_t(n) << 32; }
    void destroy_img(Img &im) {
        // the image goes away; its descriptor set is kept for the next image (sets cannot be freed one by one)
        if (im.view) vkDestroyImageView(env_.dev, im.view, nullptr);
        if (im.image) vkDestroyImage(env_.dev, im.image, nullptr);
        if (im.mem) vkFreeMemory(env_.dev, im.mem, nullptr), --allocs_;
        if (im.set) free_sets_.push_back(im.set);
        im = Img{};
    }
    void evict_to_limbo(std::uint32_t id) {
        Slot &s = slots_[id];
        for (Tex *g : s.owners) g->pset = VK_NULL_HANDLE;
        resident_bytes_ -= s.img.size, --resident_n_, limbo_bytes_ += s.img.size;
        limbo_.push_back({s.img, frame_});
        s.img = Img{}, s.st = Idle;
        ++st_.evictions;
    }
    bool free_one_pooled() {
        for (auto it = pool_.begin(); it != pool_.end(); ++it)
            if (!it->second.empty()) { Img im = it->second.back(); it->second.pop_back(); pooled_bytes_ -= im.size; destroy_img(im); return true; }
        return false;
    }
    bool evict_lru() {
        std::uint32_t best = kNone;
        for (std::uint32_t i = 0; i < slots_.size(); ++i)
            if (slots_[i].st == Resident && slots_[i].last_used + 90 < frame_ && (best == kNone || slots_[i].last_used < slots_[best].last_used)) best = i;
        if (best == kNone) return false;
        evict_to_limbo(best);
        return true;
    }
    bool acquire(std::uint32_t w, std::uint32_t h, std::uint32_t n, Img &out) {
        const std::uint64_t key = img_key(w, h, n);
        auto pit = pool_.find(key);
        if (pit != pool_.end() && !pit->second.empty()) { out = pit->second.back(); pit->second.pop_back(); pooled_bytes_ -= out.size; return true; }
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D, ii.format = VK_FORMAT_BC7_UNORM_BLOCK, ii.extent = {w, h, 1}, ii.mipLevels = n, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL, ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        VkImage image;
        if (vkCreateImage(env_.dev, &ii, nullptr, &image) != VK_SUCCESS) return false;
        VkMemoryRequirements rq;
        vkGetImageMemoryRequirements(env_.dev, image, &rq);
        while (resident_bytes_ + pooled_bytes_ + rq.size > cfg_.budget || allocs_ + 64 > env_.max_allocs) {
            if (free_one_pooled()) continue;
            if (!evict_lru()) break;
        }
        if (resident_bytes_ + pooled_bytes_ + rq.size > cfg_.budget || allocs_ + 64 > env_.max_allocs) { vkDestroyImage(env_.dev, image, nullptr); return false; }
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = rq.size, ai.memoryTypeIndex = env_.mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        VkDeviceMemory mem;
        if (vkAllocateMemory(env_.dev, &ai, nullptr, &mem) != VK_SUCCESS) { vkDestroyImage(env_.dev, image, nullptr); return false; }
        ++allocs_;
        vkBindImageMemory(env_.dev, image, mem, 0);
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = image, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = ii.format, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, n, 0, 1};
        VkImageView view;
        if (vkCreateImageView(env_.dev, &vi, nullptr, &view) != VK_SUCCESS) { vkDestroyImage(env_.dev, image, nullptr); vkFreeMemory(env_.dev, mem, nullptr); --allocs_; return false; }
        VkDescriptorSet set;
        if (!free_sets_.empty()) set = free_sets_.back(), free_sets_.pop_back();
        else set = env_.alloc_set();
        VkDescriptorImageInfo di{VK_NULL_HANDLE, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wr.dstSet = set, wr.descriptorCount = 1, wr.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, wr.pImageInfo = &di;
        vkUpdateDescriptorSets(env_.dev, 1, &wr, 0, nullptr);
        out.image = image, out.view = view, out.mem = mem, out.set = set, out.size = rq.size, out.key = key;
        return true;
    }

    // ---- the loader thread: crop-lookup hashing first, then demanded loads, then the rest
    void worker_main() {
#ifdef _WIN32
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#endif
        std::vector<std::uint8_t> crop;
        for (;;) {
            HashJob hj;
            std::uint32_t slot = kNone;
            bool is_hash = false;
            {
                std::unique_lock<std::mutex> l(qm_);
                cv_.wait(l, [&] { return stop_ || !hashq_.empty() || ((!hiq_.empty() || !normq_.empty()) && ready_bytes_.load() < (96ull << 20)); });
                if (stop_) return;
                if (!hashq_.empty()) { hj = std::move(hashq_.front()); hashq_.pop_front(); is_hash = true; }
                else if (!hiq_.empty()) { slot = hiq_.front(); hiq_.pop_front(); }
                else if (!normq_.empty()) { slot = normq_.front(); normq_.pop_front(); }
                else continue;
            }
            if (is_hash) {
                HashRes res{hj.key, kNone, 1.0f, 1.0f};
                const double t0 = now_ms();
                std::uint64_t hb = 0;
                for (const Cand &c : hj.cands) {
                    const std::uint8_t *src = reinterpret_cast<const std::uint8_t *>(hj.px.data());
                    if (c.w0 != hj.w) {   // rows of the corner are not contiguous in the rectangle: copy them
                        crop.resize(static_cast<std::size_t>(c.w0) * c.h0 * 4);
                        for (std::uint32_t y = 0; y < c.h0; ++y) std::memcpy(crop.data() + static_cast<std::size_t>(y) * c.w0 * 4, src + static_cast<std::size_t>(y) * hj.w * 4, static_cast<std::size_t>(c.w0) * 4);
                        src = crop.data();
                    }
                    const std::uint64_t k = skyo_key(src, c.w0, c.h0);
                    hb += static_cast<std::uint64_t>(c.w0) * c.h0 * 4;
                    PackFile &pf = *packs_[c.pack];
                    const std::uint32_t e = pf.find_key(k);
                    if (e != kNone && pf.ents[e].w0 == c.w0 && pf.ents[e].h0 == c.h0) { res.slot = pf.base + e, res.us = static_cast<float>(hj.win_w) / c.w0, res.vs = static_cast<float>(hj.win_h) / c.h0; break; }
                }
                st_.crop_hash_us += static_cast<std::uint64_t>((now_ms() - t0) * 1000.0), st_.crop_hash_bytes += hb;
                std::lock_guard<std::mutex> l(qm_);
                hashres_.push_back(res);
                continue;
            }
            {   // a load
                PackFile &pf = *packs_[slots_[slot].pack];
                const Entry &E = pf.ents[slots_[slot].idx];
                const double t0 = now_ms();
                ReadyItem r{slot, std::vector<std::uint8_t>(static_cast<std::size_t>(E.size)), true};
                if (cfg_.test_delay_ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(cfg_.test_delay_ms));   // test only: a slow disk
                if (!pf.read_at(E.off, r.data.data(), r.data.size())) { r.ok = false; ++st_.load_fail; std::fprintf(stderr, "[skyo-tex] read error in %s, entry %u: kept the original texture\n", pf.path.c_str(), slots_[slot].idx); }
                if (r.ok && cfg_.test_corrupt_slot == static_cast<long>(slot) && !r.data.empty()) r.data[r.data.size() / 2] ^= 0x5A;
                if (r.ok && cfg_.crc && crc32(r.data.data(), r.data.size()) != E.crc) { r.ok = false; ++st_.crc_fail; if (st_.crc_fail.load() <= 10) std::fprintf(stderr, "[skyo-tex] CRC32 mismatch in %s, entry %u (%ux%u): damaged data, kept the original texture\n", pf.path.c_str(), slots_[slot].idx, E.w0, E.h0); }
                st_.load_us += static_cast<std::uint64_t>((now_ms() - t0) * 1000.0), ++st_.loads, st_.load_bytes += E.size;
                ready_bytes_ += r.data.size();
                std::lock_guard<std::mutex> l(qm_);
                ready_.push_back(std::move(r));
            }
        }
    }

    void write_report() {
        std::FILE *f = std::fopen(cfg_.report.c_str(), "w");
        if (!f) return;
        std::uint64_t d_hit = 0, d_miss = 0, n_hit = 0, n_miss = 0;
        for (const auto &kv : memo_) { const Memo &m = kv.second; (m.state == 3 ? d_miss : d_hit) += m.owner->pdraws, ++(m.state == 3 ? n_miss : n_hit); }
        std::fprintf(f, "# near textures registered %llu: in pack %llu (draws %llu), not in pack %llu (draws %llu)\n", static_cast<unsigned long long>(memo_.size()), static_cast<unsigned long long>(n_hit), static_cast<unsigned long long>(d_hit), static_cast<unsigned long long>(n_miss), static_cast<unsigned long long>(d_miss));
        std::fprintf(f, "# state: exact | crop | miss-nocand (no pack size fits this texture's window) | miss-cand (a pack size fits, the cropped hash is not in the pack) | pending\n# key w h state slot us vs draws\n");
        for (const auto &kv : memo_) {
            const Memo &m = kv.second;
            std::fprintf(f, "%016llx %u %u %s %d %.4f %.4f %u\n", static_cast<unsigned long long>(kv.first), m.owner->w, m.owner->h, m.state == 1 ? "exact" : m.state == 2 ? "crop" : m.state == 3 ? (m.ncand ? "miss-cand" : "miss-nocand") : "pending", m.slot == kNone ? -1 : int(m.slot), m.us, m.vs, m.owner->pdraws);
        }
        std::fclose(f);
    }
};

}  // namespace texpack
}  // namespace skyovr

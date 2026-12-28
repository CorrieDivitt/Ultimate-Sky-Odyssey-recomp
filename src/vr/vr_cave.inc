// B273 (vr_cave.h): the sky colour and the fog colour of a hold. Inside the renderer class. Own code.
struct CaveCol { std::uint64_t field = 0; std::uint32_t bg = 0, fog = 0; };
CaveCol cave_hist_[512];
std::uint32_t cave_hist_n_ = 0, cave_id_ = 0;
bool cave_have_ = false;
CaveCol cave_kept_;

// the live colours of a mesh, while nothing is held
void cave_note(const Mesh &ms) {
    if (!skyo::cave::on() || skyo::cave::g_shared.weight.load() > 0.0f || !ms.has_bg) return;
    if (cave_hist_n_ && cave_hist_[(cave_hist_n_ - 1u) % 512u].field == ms.field) return;
    cave_hist_[cave_hist_n_++ % 512u] = {ms.field, ms.bg_rgba, ov_col_};
}
// the colours kept for the present hold (false: no hold, or nothing from before it)
bool cave_kept(float &k) {
    k = skyo::cave::g_shared.weight.load();
    if (!(k > 0.0f)) return false;
    const std::uint32_t id = skyo::cave::g_shared.id.load();
    if (id != cave_id_) {
        cave_id_ = id, cave_have_ = false;
        const std::uint64_t want = skyo::cave::g_shared.field.load();
        for (std::uint32_t i = 0; i < 512u && i < cave_hist_n_; ++i) {   // newest first
            const CaveCol &c = cave_hist_[(cave_hist_n_ - 1u - i) % 512u];
            cave_kept_ = c, cave_have_ = true;
            if (c.field <= want) break;
        }
        if (cave_have_) std::fprintf(stderr, "[skyo-cave] sky kept from mesh field %llu: %u,%u,%u, fog %u,%u,%u\n", static_cast<unsigned long long>(cave_kept_.field), cave_kept_.bg & 255u, (cave_kept_.bg >> 8) & 255u, (cave_kept_.bg >> 16) & 255u,
                                     cave_kept_.fog & 255u, (cave_kept_.fog >> 8) & 255u, (cave_kept_.fog >> 16) & 255u);
        else std::fprintf(stderr, "[skyo-cave] no sky colour from before the hold: the live one is used\n");
    }
    return cave_have_;
}
// the game's clear colour as it is to be drawn
std::uint32_t cave_bg(const Mesh &ms) {
    float k;
    return cave_kept(k) ? skyo::cave::mix_rgb(ms.bg_rgba, cave_kept_.bg, k) : ms.bg_rgba;
}

// ---- B274: build_cavelight's file, the block and map the shaders read (shaders\cave.glsl), the lamp. Own code.
struct CaveLand { std::uint32_t nv = 0, ni = 0, ng = 0; std::uint64_t vo = 0, io = 0, go = 0; };
std::unordered_map<std::uint32_t, CaveLand> cave_land_;   // ring chunk index -> the split copy of its nearest level
std::string cave_path_;
std::FILE *cave_file_ = nullptr;
VkBuffer cave_ubo_ = VK_NULL_HANDLE, cave_map_ = VK_NULL_HANDLE, cave_stage_ = VK_NULL_HANDLE;
VkDeviceMemory cave_ubo_mem_ = VK_NULL_HANDLE, cave_map_mem_ = VK_NULL_HANDLE, cave_stage_mem_ = VK_NULL_HANDLE;
float *cave_ubo_ptr_ = nullptr;
VkDeviceSize cave_map_bytes_ = 16;
bool cave_upload_ = false;
float cave_plane_S_ = 1.0f;

static void cave_seek(std::FILE *f, std::uint64_t off) {
#ifdef _WIN32
    _fseeki64(f, static_cast<__int64>(off), SEEK_SET);
#else
    fseeko(f, static_cast<off_t>(off), SEEK_SET);
#endif
}
// the header, the list of land squares and the map. Anything wrong = no file (the sky hold alone, as B273)
void cave_read_file() {
    if (!skyo::cave::master() || !farland_requested()) return;
    const std::string ring = far_file_path();
    const char *env = std::getenv("SKYO_VR_CAVE_FILE");
    const std::size_t slash = ring.find_last_of("/\\");
    cave_path_ = env && *env ? std::string(env) : (slash == std::string::npos ? std::string() : ring.substr(0, slash + 1)) + "cavelight.bin";
    std::FILE *f = std::fopen(cave_path_.c_str(), "rb");
    if (!f) { std::fprintf(stderr, "[skyo-cave] no %s: no daylight under rock and no lamp (the sky hold alone)\n", cave_path_.c_str()); return; }
    std::uint64_t ring_bytes = 0;
    if (std::FILE *r = std::fopen(ring.c_str(), "rb")) {
#ifdef _WIN32
        _fseeki64(r, 0, SEEK_END), ring_bytes = static_cast<std::uint64_t>(_ftelli64(r));
#else
        fseeko(r, 0, SEEK_END), ring_bytes = static_cast<std::uint64_t>(ftello(r));
#endif
        std::fclose(r);
    }
    std::uint8_t h[64] = {};
    auto bad = [&](const char *why) { std::fprintf(stderr, "[skyo-cave] %s: %s: not used\n", cave_path_.c_str(), why); std::fclose(f); cave_land_.clear(); };
    if (std::fread(h, 1, 64, f) != 64 || std::memcmp(h, "SKCL", 4) || rd32(h + 4) != 1) return bad("not a version 1 cave light file");
    if (rd64(h + 16) != ring_bytes) return bad("made for another far land file");
    const std::uint32_t entries = rd32(h + 12);
    if (entries > 2800) return bad("too many land squares");   // B284: checked before anything is sized from the file
    std::vector<std::uint8_t> dir(48ull * entries);
    if (std::fread(dir.data(), 1, dir.size(), f) != dir.size()) return bad("truncated");
    for (std::uint32_t i = 0; i < entries; ++i) {
        const std::uint8_t *e = dir.data() + 48ull * i;
        CaveLand L;
        L.nv = rd32(e + 8), L.ni = rd32(e + 12), L.ng = rd32(e + 16), L.vo = rd64(e + 24), L.io = rd64(e + 32), L.go = rd64(e + 40);
        cave_land_[rd32(e + 4)] = L;
    }
    cave_seek(f, rd64(h + 24));
    std::uint8_t mh[32] = {};
    if (std::fread(mh, 1, 32, f) != 32 || std::memcmp(mh, "SKCM", 4) || rd32(mh + 4) != 20 || rd32(mh + 8) != 500 || rd32(mh + 12) != 875 || rd32(mh + 16) != 16 || rd32(mh + 24) != 3) return bad("the map is not the one this build reads");
    const std::uint32_t pages = rd32(mh + 20);
    if (pages > 20000) return bad("too many map pages");
    std::vector<std::uint16_t> page(500u * 875u);
    std::vector<std::uint8_t> tx(static_cast<std::size_t>(pages) * 256u * 3u * 6u);
    if (std::fread(page.data(), 2, page.size(), f) != page.size() || std::fread(tx.data(), 1, tx.size(), f) != tx.size()) return bad("truncated map");
    auto &m = skyo::cave::map();
    m.w.assign(500u * 875u + static_cast<std::size_t>(pages) * 256u * 3u * 2u, 0u);
    for (std::size_t i = 0; i < page.size(); ++i) m.w[i] = page[i] == 0xFFFFu || page[i] >= pages ? 0xFFFFFFFFu : page[i];
    for (std::size_t i = 0; i < tx.size() / 6; ++i) {
        std::uint16_t fl, ce;
        std::memcpy(&fl, &tx[6 * i], 2), std::memcpy(&ce, &tx[6 * i + 2], 2);
        m.w[500u * 875u + 2 * i] = fl | static_cast<std::uint32_t>(ce) << 16;
        m.w[500u * 875u + 2 * i + 1] = tx[6 * i + 4] | static_cast<std::uint32_t>(tx[6 * i + 5]) << 8;
    }
    m.ready.store(true, std::memory_order_release);
    cave_file_ = f;
    std::fprintf(stderr, "[skyo-cave] %s: %u land squares with a split copy, map %u pages (%.1f MB) | land %s, near %s, lamp %s\n", cave_path_.c_str(), entries, pages, m.w.size() * 4.0 / 1048576.0,
                 skyo::cave::land_on() ? "on" : "off", skyo::cave::near_on() ? "on" : "off", skyo::cave::lamp_on() ? "on" : "off");
}
// the block (always, the shaders bind it) and the map; into every set with the samplers
void create_cave() {
    cave_read_file();
    void *mp = nullptr;
    make_buffer(256, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, cave_ubo_, cave_ubo_mem_, &mp);
    cave_ubo_ptr_ = static_cast<float *>(mp);
    std::memset(cave_ubo_ptr_, 0, 256);
    const auto &m = skyo::cave::map();
    if (m.ready.load()) {
        cave_map_bytes_ = m.w.size() * 4;
        void *sp = nullptr;
        make_buffer(cave_map_bytes_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, cave_stage_, cave_stage_mem_, &sp);
        std::memcpy(sp, m.w.data(), cave_map_bytes_);
        cave_upload_ = true;
    }
    make_device_buffer(cave_map_bytes_, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cave_map_, cave_map_mem_);
    for (int i = 0; i < 8; ++i) cave_bind(smp_sets_[i], 9);
}
void cave_bind(VkDescriptorSet set, std::uint32_t at) {
    const VkDescriptorBufferInfo u{cave_ubo_, 0, 128}, s{cave_map_, 0, VK_WHOLE_SIZE};
    VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    w[0].dstSet = set, w[0].dstBinding = at, w[0].descriptorCount = 1, w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[0].pBufferInfo = &u;
    w[1].dstSet = set, w[1].dstBinding = at + 1, w[1].descriptorCount = 1, w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[1].pBufferInfo = &s;
    vkUpdateDescriptorSets(dev_, 2, w, 0, nullptr);
}
// once per frame, outside any render pass, the same for both eyes
void cave_frame() {
    if (!cave_ubo_ptr_) return;
    if (cave_upload_) {
        const VkBufferCopy c{0, 0, cave_map_bytes_};
        vkCmdCopyBuffer(cmd_, cave_stage_, cave_map_, 1, &c);
        VkMemoryBarrier b{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &b, 0, nullptr, 0, nullptr);
        cave_upload_ = false;
    }
    float u[32] = {};
    cave_plane_S_ = 1.0f;
    const bool fly = mesh_ && mesh_->flight && mesh_->far_valid && skyo::cave::map().ready.load();
    if (fly) {
        const Mesh &ms = *mesh_;
        const float *q = ms.far_light;
        float up = 0.0f;
        for (int c = 0; c < 3; ++c) up += (q[24 + c] + q[12 + c] * std::fmax(0.0f, -q[4]) + q[16 + c] * std::fmax(0.0f, -q[5]) + q[20 + c] * std::fmax(0.0f, -q[6])) / 3.0f;
        if (!(up > 0.0f)) up = 0.65f;
        const skyo::cave::Craft cr = skyo::cave::craft(ms.field);
        cave_plane_S_ = cr.ok ? cr.S : 1.0f;
        static const float least = skyo::cave::env_f("SKYO_VR_CAVE_MIN", 0.032f);
        static const bool debug = skyo::cave::env_f("SKYO_VR_CAVE_DEBUG", 0.0f) != 0.0f;
        u[0] = skyo::cave::land_on() ? 1.0f : 0.0f, u[1] = least, u[2] = std::fmin(1.0f, up / 0.65f), u[3] = debug ? 1.0f : 0.0f;
        u[4] = static_cast<float>(ms.far_eye[0]), u[5] = static_cast<float>(-ms.far_eye[1]), u[6] = static_cast<float>(ms.far_eye[2]), u[7] = skyo::cave::near_on() ? cave_plane_S_ : 1.0f;
        u[8] = up, u[9] = skyo::cave::near_on() ? 1.0f : 0.0f, u[10] = skyo::cave::g_shared.sun.load();
        const float sum = cr.low + cr.high;
        if (cr.ok && sum > 0.0f && skyo::cave::lamp_on()) {
            // B275: the two beams: aim below the nose, core full inside / gone outside, the weak light's share and end (degrees), half brightness at / nothing beyond (m), strength.
            // SKYO_VR_CAVE_LOW / _HIGH = eight numbers in that order, comma separated
            static const auto beam = [](const char *n, std::array<float, 8> v) {
                if (const char *q = std::getenv(n))
                    for (int i = 0; i < 8 && *q; ++i) { char *end = nullptr; const float x = std::strtof(q, &end); if (end == q) break; v[i] = x, q = *end == ',' ? end + 1 : end; }
                std::fprintf(stderr, "[skyo-cave] %s: aim %.1f deg, core %.0f/%.0f deg, side light %.2f to %.0f deg, half at %.0f m, end %.0f m, strength %.1f\n", n, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
                return v;
            };
            static const std::array<float, 8> lo = beam("SKYO_VR_CAVE_LOW", {2.5f, 9.0f, 21.0f, 0.08f, 52.0f, 420.0f, 1150.0f, 2.8f});
            static const std::array<float, 8> hi = beam("SKYO_VR_CAVE_HIGH", {1.0f, 5.0f, 14.0f, 0.08f, 45.0f, 800.0f, 2400.0f, 6.5f});
            const float k = cr.high / sum, rad = 0.0174533f;
            auto mix = [k](int i) { return lo[i] + (hi[i] - lo[i]) * k; };
            const float aim = mix(0) * rad;
            float d[3], n2 = 0.0f;
            for (int i = 0; i < 3; ++i) {
                u[12 + i] = static_cast<float>(cr.pos[i] - ms.far_eye[i]) + 14.0f * cr.nose[i] + 1.5f * cr.down[i];
                d[i] = std::cos(aim) * cr.nose[i] + std::sin(aim) * cr.down[i], n2 += d[i] * d[i];
            }
            u[15] = cr.low * lo[7] + cr.high * hi[7];
            for (int i = 0; i < 3; ++i) u[16 + i] = d[i] / std::sqrt(std::fmax(n2, 1e-6f));
            u[19] = mix(6);
            u[20] = mix(1) * rad, u[21] = mix(2) * rad, u[22] = mix(3), u[23] = mix(4) * rad;
            u[28] = skyo::cave::water_on() ? 1.0f : 0.0f, u[29] = static_cast<float>(std::fmod(static_cast<double>(ms.field), 215784.0) / 59.94);   // B285
            u[24] = 1.0f, u[25] = 0.92f, u[26] = 0.78f, u[27] = mix(5);
        }
    }
    std::memcpy(cave_ubo_ptr_, u, sizeof u);
    cave_water_lit_ = u[15] > 0.0f && u[28] > 0.0f && cave_plane_S_ < 1.0f;
}
bool cave_water_lit_ = false;   // B285: the lamp is on under rock: lake sheets that count as the aircraft's own are drawn as water, not with the aircraft's light

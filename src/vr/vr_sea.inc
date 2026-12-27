// New sea, renderer side (docs\NEW_SEA.md; SKYO_VR_SEA=1). Included INSIDE class Renderer in vr_render.cpp, so that vr_render.cpp itself only gets a few hook lines.
// Own resources: shaders (vr_sea_spv.h), a descriptor set (UBO per eye, the wave array texture, the sea bed map), one pipeline, one query pool. Nothing of the world / far pipelines is touched.
// Switches: SKYO_VR_SEA (0 = the game's sea, default; 1 = this), SKYO_VR_SEA_QUALITY (low / high, default high), SKYO_VR_SEA_WAVE (wave strength, 1 = calm, the value the weather can later drive),
// SKYO_VR_SEA_ROOF (1, default: a cave roof or overhang over the sea is not land in the sea bed map; 0 = as before), SKYO_VR_SEA_LAKE (metres, 45 = default, 0 = off, up to 60: a soft turquoise band of this width along the banks of enclosed waters; colour only), SKYO_VR_SEA_LAKE_CELLS (5000: a water of more 40 m cells is open water), SKYO_VR_SEA_SUBFIELD (0 = time from whole fields only), SKYO_VR_SEA_DEEP_GAIN, SKYO_VR_SEA_GLITTER, SKYO_VR_SEA_SUN_MIN_EL / _FADE_LO / _FADE_HI (degrees), SKYO_VR_SEA_BED_CELL (metres), SKYO_VR_SEA_DROP (metres under the game's sea plane).

    bool sea2_on_ = false;
    int sea2_quality_ = 1;
    float sea2_look_ = 0.0f;   // B248 SKYO_VR_SEA_LOOK x SKYO_VR_SEA_LOOK_STRENGTH
    VkShaderModule sea2_vs_ = VK_NULL_HANDLE, sea2_fs_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout sea2_dsl_ = VK_NULL_HANDLE;
    VkPipelineLayout sea2_pl_ = VK_NULL_HANDLE;
    VkPipeline sea2_pipe_ = VK_NULL_HANDLE;
    VkDescriptorPool sea2_dp_ = VK_NULL_HANDLE;
    VkDescriptorSet sea2_set_ = VK_NULL_HANDLE;
    VkImage sea2_wimg_ = VK_NULL_HANDLE, sea2_bimg_ = VK_NULL_HANDLE;
    VkDeviceMemory sea2_wmem_ = VK_NULL_HANDLE, sea2_bmem_ = VK_NULL_HANDLE;
    VkImageView sea2_wview_ = VK_NULL_HANDLE, sea2_bview_ = VK_NULL_HANDLE;
    VkSampler sea2_wsmp_ = VK_NULL_HANDLE, sea2_bsmp_ = VK_NULL_HANDLE;
    VkBuffer sea2_ubo_ = VK_NULL_HANDLE;
    VkDeviceMemory sea2_ubo_mem_ = VK_NULL_HANDLE;
    std::uint8_t *sea2_ubo_ptr_ = nullptr;
    static constexpr VkDeviceSize kSea2Stride = 512;
    double sea2_tsec_ = 0.0;
    double sea2_force_t_ = -1.0;       // >= 0: the time (s) the waves use, whatever the field clock says (the one-field-back smoothing test draws both passes at the time of field A)
    int sea2_eye_ = 0;                 // set by record_eyes before record_farland
    float sea2_wave_ = 1.0f;           // wave strength (1 = calm); one value, so that the weather can drive it later
    double sea2_y_ = 0.0;              // world y of the sea plane (the game's sea prims, median of the fit), y down
    bool sea2_y_known_ = false;
    std::uint32_t sea2_bg_ = 0xFFD2AA96u;
    sea::BedMap sea2_bed_;
    bool sea2_bed_ok_ = false;
    bool sea2_roof_ = true;            // SKYO_VR_SEA_ROOF (B190)
    float sea2_lake_w_ = 0.0f;         // SKYO_VR_SEA_LAKE (B225): width of the lake band in metres, 0 = off
    unsigned sea2_lake_blink_ = 0;     // test aid SKYO_VR_SEA_LAKE_BLINK=N: the band off in every second stretch of N sea frames, GPU time of the sea logged for both
    bool sea2_lake_now_ = true;
    std::vector<double> sea2_lake_ms_[2];
    sea::LakeField sea2_lake_;         // built with the bed map, freed once uploaded
    VkImage sea2_limg_ = VK_NULL_HANDLE;
    VkDeviceMemory sea2_lmem_ = VK_NULL_HANDLE;
    VkImageView sea2_lview_ = VK_NULL_HANDLE;
    int sea2_foam_style_ = 0;          // SKYO_VR_SEA_FOAM_STYLE: 0 = the old foam (exactly as before), 1 = calm shore foam from the open-water map (docs\NEW_SEA.md "Shore foam style")
    std::vector<std::uint8_t> sea2_bed_open_;   // style 1: per bed texel, how much deep water lies within SKYO_VR_SEA_OPEN_RADIUS (1000 m): fraction / 0.5 as 0..255
    std::uint64_t sea2_tf_field_ = ~0ull;   // time: the field of the mesh we last saw, when we first saw it, and the measured field interval (ms)
    Clock::time_point sea2_tf_when_{};
    double sea2_field_ms_ = 1000.0 / 59.94;
    bool sea2_subfield_ = true;
    VkQueryPool sea2_qp_ = VK_NULL_HANDLE;
    bool sea2_ts_pending_ = false;
    Percentiles sea2_gpu_ms_;
    std::uint64_t sea2_draws_ = 0, sea2_log_field_ = 0;
    float sea2_param_log_[8] = {};

    template <class F> void sea2_oneshot(F &&f, const char *what) {
        VkCommandBuffer c = VK_NULL_HANDLE;
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = pool_, cai.commandBufferCount = 1;
        vk_check(vkAllocateCommandBuffers(dev_, &cai, &c), what);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk_check(vkBeginCommandBuffer(c, &bi), what);
        f(c);
        vk_check(vkEndCommandBuffer(c), what);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1, si.pCommandBuffers = &c;
        vk_check(vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE), what);
        vk_check(vkQueueWaitIdle(queue_), what);
        vkFreeCommandBuffers(dev_, pool_, 1, &c);
    }
    void sea2_image(std::uint32_t w, std::uint32_t h, std::uint32_t levels, std::uint32_t layers, VkFormat fmt, VkImage &img, VkDeviceMemory &mem, VkImageView &view) {
        VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ii.imageType = VK_IMAGE_TYPE_2D, ii.format = fmt, ii.extent = {w, h, 1}, ii.mipLevels = levels, ii.arrayLayers = layers, ii.samples = VK_SAMPLE_COUNT_1_BIT, ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        vk_check(vkCreateImage(dev_, &ii, nullptr, &img), "vkCreateImage(sea)");
        VkMemoryRequirements rq;
        vkGetImageMemoryRequirements(dev_, img, &rq);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        vk_check(vkAllocateMemory(dev_, &ai, nullptr, &mem), "vkAllocateMemory(sea image)");
        vkBindImageMemory(dev_, img, mem, 0);
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = img, vi.viewType = layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D, vi.format = fmt, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers};
        vk_check(vkCreateImageView(dev_, &vi, nullptr, &view), "vkCreateImageView(sea)");
    }
    void sea2_barrier(VkCommandBuffer c, VkImage img, std::uint32_t levels, std::uint32_t layers, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from, b.newLayout = to, b.srcAccessMask = sa, b.dstAccessMask = da, b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = img, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, layers};
        vkCmdPipelineBarrier(c, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
    }

    // The sea bed map from the far land file: every chunk that has ground below the sea, its full-detail triangles rasterised top-down (cells of SKYO_VR_SEA_BED_CELL metres, default 40).
    void sea2_build_bed() {
        const auto t0 = Clock::now();
        if (!far_file_ || far_chunks_.empty()) return;
        int x0 = 1 << 30, x1 = -1, z0 = 1 << 30, z1 = -1;
        std::size_t used = 0;
        for (const FarChunk &c : far_chunks_) {
            x0 = std::min(x0, c.x), x1 = std::max(x1, c.x), z0 = std::min(z0, c.z), z1 = std::max(z1, c.z);
            if (c.ymax > 0.0f && c.ni0) ++used;
        }
        float cell = static_cast<float>(env_num("SKYO_VR_SEA_BED_CELL", 40.0));
        const double ex = (x1 - x0 + 1) * 4000.0, ez = (z1 - z0 + 1) * 4000.0;
        while (ex / cell * ez / cell > 56.0e6) cell *= 1.25f;   // the 64 MB staging buffer
        sea2_bed_.init(static_cast<float>(x0 * 4000.0), static_cast<float>(z0 * 4000.0), static_cast<float>(ex), static_cast<float>(ez), cell);
        sea2_roof_ = env_num("SKYO_VR_SEA_ROOF", 1.0) != 0.0;
        if (sea2_roof_) sea2_bed_.track_roofs();
        sea2_lake_w_ = static_cast<float>(std::min(60.0, std::max(0.0, env_num("SKYO_VR_SEA_LAKE", 45.0))));
        const bool lake = sea2_lake_w_ > 0.0f && sea2_quality_;
        const int lnx = x1 - x0 + 1, lnz = z1 - z0 + 1;
        std::vector<std::uint8_t> vb, ib;
        std::uint64_t tris = 0;
        for (const FarChunk &c : far_chunks_) {
            if (!(c.ymax > 0.0f) || !c.ni0 || !c.nv0) continue;
            vb.resize(static_cast<std::size_t>(c.nv0) * 28), ib.resize(static_cast<std::size_t>(c.ni0) * 4);
#ifdef _WIN32
            _fseeki64(far_file_, static_cast<__int64>(c.vo0), SEEK_SET);
#else
            fseeko(far_file_, static_cast<off_t>(c.vo0), SEEK_SET);
#endif
            if (std::fread(vb.data(), 1, vb.size(), far_file_) != vb.size()) continue;
#ifdef _WIN32
            _fseeki64(far_file_, static_cast<__int64>(c.io0), SEEK_SET);
#else
            fseeko(far_file_, static_cast<off_t>(c.io0), SEEK_SET);
#endif
            if (std::fread(ib.data(), 1, ib.size(), far_file_) != ib.size()) continue;
            const float ox = static_cast<float>(c.x * 4000.0), oz = static_cast<float>(c.z * 4000.0);
            auto vert = [&](std::uint32_t i, float *o) {
                float f[3];
                std::memcpy(f, vb.data() + static_cast<std::size_t>(i) * 28, 12);
                o[0] = f[0] + ox, o[1] = f[1], o[2] = f[2] + oz;
            };
            for (std::uint32_t t = 0; t + 2 < c.ni0; t += 3) {
                std::uint32_t id[3];
                std::memcpy(id, ib.data() + static_cast<std::size_t>(t) * 4, 12);
                if (id[0] >= c.nv0 || id[1] >= c.nv0 || id[2] >= c.nv0) continue;
                float a[3], b[3], cc[3];
                vert(id[0], a), vert(id[1], b), vert(id[2], cc);
                sea2_bed_.tri(a, b, cc, 0.0f);
                ++tris;
            }
        }
        const std::vector<std::uint8_t> lake_pre = lake ? sea2_bed_.px : std::vector<std::uint8_t>();
        if (sea2_roof_) {   // before the open-water map, so that it agrees
            std::size_t spread = 0;
            const std::size_t roofs = sea2_bed_.apply_roofs(0.0f, 10.0f, spread);
            std::fprintf(stderr, "[skyo-sea] SKYO_VR_SEA_ROOF=1: %zu roof cells (caves, arches, overhangs: not land, the bed under them or deep), %zu wall cells beside them given the same value (0 = as before)\n", roofs, spread);
        }
        std::size_t land = 0, shallow = 0, open = 0;
        for (std::uint8_t v : sea2_bed_.px) (v == 0 ? land : v == 255 ? open : shallow)++;
        sea2_bed_ok_ = true;
        if (sea2_foam_style_) sea2_build_open();
        if (lake) {
            const auto tl = Clock::now();
            std::vector<std::uint8_t> lv, li;
            auto load = [&](int sx, int sz, std::vector<float> &out) {   // the triangles above the sea of one square, from the far land file
                for (const FarChunk &c : far_chunks_) {
                    if (c.x - x0 != sx || c.z - z0 != sz || !c.ni0 || !c.nv0) continue;
                    lv.resize(static_cast<std::size_t>(c.nv0) * 28), li.resize(static_cast<std::size_t>(c.ni0) * 4);
#ifdef _WIN32
                    _fseeki64(far_file_, static_cast<__int64>(c.vo0), SEEK_SET);
                    if (std::fread(lv.data(), 1, lv.size(), far_file_) != lv.size()) continue;
                    _fseeki64(far_file_, static_cast<__int64>(c.io0), SEEK_SET);
#else
                    fseeko(far_file_, static_cast<off_t>(c.vo0), SEEK_SET);
                    if (std::fread(lv.data(), 1, lv.size(), far_file_) != lv.size()) continue;
                    fseeko(far_file_, static_cast<off_t>(c.io0), SEEK_SET);
#endif
                    if (std::fread(li.data(), 1, li.size(), far_file_) != li.size()) continue;
                    for (std::uint32_t t = 0; t + 2 < c.ni0; t += 3) {
                        float v[3][3];
                        bool ok = true;
                        for (int k = 0; k < 3; ++k) {
                            std::uint32_t id;
                            std::memcpy(&id, li.data() + static_cast<std::size_t>(t + k) * 4, 4);
                            if (id >= c.nv0) { ok = false; break; }
                            std::memcpy(v[k], lv.data() + static_cast<std::size_t>(id) * 28, 12);
                            v[k][0] += static_cast<float>(c.x * 4000.0) - sea2_bed_.x0, v[k][2] += static_cast<float>(c.z * 4000.0) - sea2_bed_.z0;
                        }
                        if (ok && std::min({v[0][1], v[1][1], v[2][1]}) <= 0.0f)
                            for (const auto &q : v) out.insert(out.end(), {q[0], q[1], q[2]});
                    }
                }
            };
            sea2_lake_.build(lake_pre, sea2_bed_.px, sea2_bed_.w, sea2_bed_.h, sea2_bed_.cell, load, lnx, lnz, static_cast<std::size_t>(std::max(0.0, env_num("SKYO_VR_SEA_LAKE_CELLS", 5000.0))));
            std::fprintf(stderr, "[skyo-sea] lake edge (SKYO_VR_SEA_LAKE=%.0f m; 0 = off): %zu water areas, %zu of them enclosed (%zu cells, the biggest %zu), distance to the bank in %d tiles of 4 km, %.1f MB, built in %.0f ms\n",
                         static_cast<double>(sea2_lake_w_), sea2_lake_.comps, sea2_lake_.enclosed, sea2_lake_.enclosed_cells, sea2_lake_.biggest, sea2_lake_.tiles, static_cast<double>(sea2_lake_.atlas.size()) / 1048576.0, ms_between(tl, Clock::now()));
        }
        if (const char *dump = std::getenv("SKYO_VR_SEA_BED_DUMP")) {   // test aid only (docs\NEW_SEA.md): the bed map as a binary PGM, the origin in a comment line
            if (std::FILE *f = std::fopen(dump, "wb")) {
                std::fprintf(f, "P5\n# x0 %.1f z0 %.1f cell %.3f\n%d %d\n255\n", static_cast<double>(sea2_bed_.x0), static_cast<double>(sea2_bed_.z0), static_cast<double>(sea2_bed_.cell), sea2_bed_.w, sea2_bed_.h);
                std::fwrite(sea2_bed_.px.data(), 1, sea2_bed_.px.size(), f);
                std::fclose(f);
                std::fprintf(stderr, "[skyo-sea] bed map written to %s (SKYO_VR_SEA_BED_DUMP, test aid)\n", dump);
            }
        }
        std::fprintf(stderr, "[skyo-sea] sea bed map: %d x %d cells of %.0f m (world x %d..%d, z %d..%d chunks), %zu chunks with ground below the sea, %llu triangles rasterised in %.0f ms; texels: %.1f %% land, %.1f %% water over a bed, %.1f %% deep / no ground (the map is read from the far land file, nothing is stored)\n",
                     sea2_bed_.w, sea2_bed_.h, static_cast<double>(cell), x0, x1, z0, z1, used, static_cast<unsigned long long>(tris), ms_between(t0, Clock::now()),
                     100.0 * land / sea2_bed_.px.size(), 100.0 * shallow / sea2_bed_.px.size(), 100.0 * open / sea2_bed_.px.size());
    }

    // Style 1 of the shore foam: where is the water open? For every bed texel the share of DEEP water (no ground, or ground deeper than 8 m) in a box of +-SKYO_VR_SEA_OPEN_RADIUS metres (default 1000), stored as share / 0.5 in 0..255.
    // An open-sea coast reads about 255, a lagoon of a kilometre 100 .. 150, a pond or a river under 30, wide shallows and caves 0. The shader keeps foam to the first kind. Two running-sum passes, about 100 ms.
    void sea2_build_open() {
        const auto t0 = Clock::now();
        const int w = sea2_bed_.w, h = sea2_bed_.h;
        const int r = std::max(1, static_cast<int>(env_num("SKYO_VR_SEA_OPEN_RADIUS", 1000.0) / sea2_bed_.cell + 0.5));
        const std::vector<std::uint8_t> &px = sea2_bed_.px;
        std::vector<std::uint16_t> hs(static_cast<std::size_t>(w) * h);
        for (int j = 0; j < h; ++j) {   // horizontal: deep texels in [i-r, i+r]
            const std::uint8_t *row = px.data() + static_cast<std::size_t>(j) * w;
            std::uint16_t *o = hs.data() + static_cast<std::size_t>(j) * w;
            int acc = 0;
            auto deep = [&](int i) { return (i >= 0 && i < w) ? (row[i] >= 34 ? 1 : 0) : 1; };   // beyond the map: open sea
            for (int i = -r; i <= r; ++i) acc += deep(i);
            for (int i = 0; i < w; ++i) {
                o[i] = static_cast<std::uint16_t>(acc);
                acc += deep(i + r + 1) - deep(i - r);
            }
        }
        sea2_bed_open_.assign(static_cast<std::size_t>(w) * h, 0);
        std::vector<int> col(static_cast<std::size_t>(w), 0);
        auto hrow = [&](int j) { return j >= 0 && j < h ? hs.data() + static_cast<std::size_t>(j) * w : nullptr; };
        for (int j = -r; j <= r; ++j) { const std::uint16_t *q = hrow(j); for (int i = 0; i < w; ++i) col[i] += q ? q[i] : 2 * r + 1; }
        const float area = static_cast<float>((2 * r + 1) * (2 * r + 1));
        for (int j = 0; j < h; ++j) {
            std::uint8_t *o = sea2_bed_open_.data() + static_cast<std::size_t>(j) * w;
            for (int i = 0; i < w; ++i) o[i] = static_cast<std::uint8_t>(std::min(255.0f, std::floor(255.0f * (col[i] / area) / 0.5f + 0.5f)));
            const std::uint16_t *add = hrow(j + r + 1), *sub = hrow(j - r);
            for (int i = 0; i < w; ++i) col[i] += (add ? add[i] : 2 * r + 1) - (sub ? sub[i] : 2 * r + 1);
        }
        std::size_t hi = 0, mid = 0, lo = 0;
        for (std::size_t k = 0; k < sea2_bed_open_.size(); k += 7) { const std::uint8_t g = sea2_bed_open_[k]; (g >= 128 ? hi : g >= 32 ? mid : lo)++; }
        const double tot = static_cast<double>(hi + mid + lo);
        std::fprintf(stderr, "[skyo-sea] open-water map (SKYO_VR_SEA_FOAM_STYLE=1): box of +-%d cells = %.0f m, built in %.0f ms; texels with open water around: %.1f %% high (open sea), %.1f %% middle (lagoons), %.1f %% low (enclosed, shallow, land)\n", r, static_cast<double>(r * sea2_bed_.cell), ms_between(t0, Clock::now()), 100.0 * hi / tot, 100.0 * mid / tot, 100.0 * lo / tot);
    }

    void create_sea2() {
        if (!sea2_capable()) { std::fprintf(stderr, "[skyo-sea] new sea OFF (SKYO_VR_SEA=1 turns it on): the game's own sea, output unchanged\n"); return; }
        if (!far_ready_) { std::fprintf(stderr, "[skyo-sea] SKYO_VR_SEA=1 needs the far land (SKYO_VR_FARLAND=1 with its file): the new sea is OFF and the game's own sea stays\n"); return; }
        {
            VkFormatProperties fp;
            vkGetPhysicalDeviceFormatProperties(gpu_, VK_FORMAT_R16G16B16A16_SFLOAT, &fp);
            if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) { std::fprintf(stderr, "[skyo-sea] the GPU cannot filter RGBA16F textures: the new sea is OFF\n"); return; }
        }
        const char *q = env("SKYO_VR_SEA_QUALITY");
        sea2_quality_ = (q && (!std::strcmp(q, "low") || !std::strcmp(q, "0"))) ? 0 : 1;
        sea2_wave_ = static_cast<float>(env_num("SKYO_VR_SEA_WAVE", 1.0));
        sea2_foam_style_ = env_num("SKYO_VR_SEA_FOAM_STYLE", 0.0) != 0.0 ? 1 : 0;
        sea2_subfield_ = env_num("SKYO_VR_SEA_SUBFIELD", 1.0) != 0.0;
        sea2_look_ = (env_num("SKYO_VR_SEA_LOOK", 1.0) != 0.0 && sea2_quality_) ? static_cast<float>(std::clamp(env_num("SKYO_VR_SEA_LOOK_STRENGTH", 1.0), 0.0, 1.25)) : 0.0f;
        std::fprintf(stderr, "[skyo-sea] SKYO_VR_SEA_LOOK=%d (B248, strength %.2f, SKYO_VR_SEA_LOOK_STRENGTH): %s\n", sea2_look_ > 0.0f ? 1 : 0, static_cast<double>(sea2_look_), sea2_look_ > 0.0f ? "longer calm waves, fewer ripples far off, sky and golden sun path in the water" : (sea2_quality_ ? "the sea as before" : "off at SKYO_VR_SEA_QUALITY=low"));
        sea2_lake_blink_ = static_cast<unsigned>(std::clamp(env_num("SKYO_VR_SEA_LAKE_BLINK", 0.0), 0.0, 100000.0));
        const auto t0 = Clock::now();
        sea2_vs_ = shader(k_sea_vert_spv, sizeof k_sea_vert_spv);
        sea2_fs_ = shader(k_sea_frag_spv, sizeof k_sea_frag_spv);
        // waves
        sea::WaveTex wt;
        sea::generate_waves(wt);
        const std::uint32_t N = static_cast<std::uint32_t>(wt.n), levels = static_cast<std::uint32_t>(wt.levels);
        sea2_image(N, N, levels, sea::kLayers, VK_FORMAT_R16G16B16A16_SFLOAT, sea2_wimg_, sea2_wmem_, sea2_wview_);
        {
            std::vector<VkBufferImageCopy> rg;
            VkDeviceSize off = 0;
            for (int L = 0; L < sea::kLayers; ++L)
                for (std::uint32_t m = 0; m < levels; ++m) {
                    const auto &v = wt.data[L][m];
                    std::memcpy(staging_ptr_ + off, v.data(), v.size() * 2);
                    VkBufferImageCopy r{};
                    r.bufferOffset = off, r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, m, static_cast<std::uint32_t>(L), 1}, r.imageExtent = {std::max(1u, N >> m), std::max(1u, N >> m), 1};
                    rg.push_back(r);
                    off += (v.size() * 2 + 15) & ~VkDeviceSize(15);
                }
            sea2_oneshot([&](VkCommandBuffer c) {
                sea2_barrier(c, sea2_wimg_, levels, sea::kLayers, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                vkCmdCopyBufferToImage(c, staging_, sea2_wimg_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<std::uint32_t>(rg.size()), rg.data());
                sea2_barrier(c, sea2_wimg_, levels, sea::kLayers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            }, "sea wave upload");
        }
        // sea bed
        sea2_build_bed();
        {
            const std::uint32_t bw = sea2_bed_ok_ ? static_cast<std::uint32_t>(sea2_bed_.w) : 1u, bh = sea2_bed_ok_ ? static_cast<std::uint32_t>(sea2_bed_.h) : 1u;
            const bool two = sea2_bed_ok_ && sea2_foam_style_ && sea2_bed_open_.size() == sea2_bed_.px.size() && sea2_bed_.px.size() * 2 <= 56u * 1000u * 1000u;   // style 1: R = bed depth code, G = open-water share
            if (sea2_foam_style_ && sea2_bed_ok_ && !two) sea2_foam_style_ = 0;   // (too large for the staging buffer: the old foam)
            sea2_image(bw, bh, 1, 1, two ? VK_FORMAT_R8G8_UNORM : VK_FORMAT_R8_UNORM, sea2_bimg_, sea2_bmem_, sea2_bview_);
            if (two) { for (std::size_t k = 0; k < sea2_bed_.px.size(); ++k) staging_ptr_[2 * k] = sea2_bed_.px[k], staging_ptr_[2 * k + 1] = sea2_bed_open_[k]; sea2_bed_open_.clear(); sea2_bed_open_.shrink_to_fit(); }
            else if (sea2_bed_ok_) std::memcpy(staging_ptr_, sea2_bed_.px.data(), sea2_bed_.px.size());
            else staging_ptr_[0] = 255;
            VkBufferImageCopy r{};
            r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, r.imageExtent = {bw, bh, 1};
            sea2_oneshot([&](VkCommandBuffer c) {
                sea2_barrier(c, sea2_bimg_, 1, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                vkCmdCopyBufferToImage(c, staging_, sea2_bimg_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
                sea2_barrier(c, sea2_bimg_, 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            }, "sea bed upload");
            if (sea2_bed_ok_) { sea2_bed_.px.clear(); sea2_bed_.px.shrink_to_fit(); }
        }
        // B225: the lake atlas (a 1 x 1 dummy while SKYO_VR_SEA_LAKE is 0; the shader does not read it then)
        {
            VkPhysicalDeviceProperties pp;
            vkGetPhysicalDeviceProperties(gpu_, &pp);
            if (sea2_lake_.tiles && static_cast<std::uint32_t>(std::max(sea2_lake_.aw, sea2_lake_.ah)) > pp.limits.maxImageDimension2D) { std::fprintf(stderr, "[skyo-sea] lake edge: the atlas (%d x %d) is too large for this GPU: off\n", sea2_lake_.aw, sea2_lake_.ah); sea2_lake_.tiles = 0; }
            if (!sea2_lake_.tiles) sea2_lake_w_ = 0.0f;
            const std::uint32_t lw = sea2_lake_.tiles ? static_cast<std::uint32_t>(sea2_lake_.aw) : 1u, lh = sea2_lake_.tiles ? static_cast<std::uint32_t>(sea2_lake_.ah) : 1u;
            sea2_image(lw, lh, 1, 1, VK_FORMAT_R8_UNORM, sea2_limg_, sea2_lmem_, sea2_lview_);
            sea2_oneshot([&](VkCommandBuffer c) { sea2_barrier(c, sea2_limg_, 1, 1, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT); }, "sea lake begin");
            const std::uint32_t band = std::max<std::uint32_t>(1u, static_cast<std::uint32_t>(std::min<VkDeviceSize>(kStagingBytes, 32u << 20) / lw));   // rows per staging load
            for (std::uint32_t y = 0; y < lh; y += band) {
                const std::uint32_t rows = std::min(band, lh - y);
                if (sea2_lake_.tiles) std::memcpy(staging_ptr_, sea2_lake_.atlas.data() + static_cast<std::size_t>(y) * lw, static_cast<std::size_t>(rows) * lw);
                else staging_ptr_[0] = 255;
                VkBufferImageCopy r{};
                r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, r.imageOffset = {0, static_cast<std::int32_t>(y), 0}, r.imageExtent = {lw, rows, 1};
                sea2_oneshot([&](VkCommandBuffer c) { vkCmdCopyBufferToImage(c, staging_, sea2_limg_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r); }, "sea lake upload");
            }
            sea2_oneshot([&](VkCommandBuffer c) { sea2_barrier(c, sea2_limg_, 1, 1, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT); }, "sea lake end");
            std::vector<std::uint8_t>().swap(sea2_lake_.atlas);
        }
        // samplers
        {
            VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            si.magFilter = si.minFilter = VK_FILTER_LINEAR, si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
            si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            si.maxLod = static_cast<float>(levels);
            si.anisotropyEnable = aniso_used_ > 1.0f ? VK_TRUE : VK_FALSE, si.maxAnisotropy = std::max(1.0f, aniso_used_);
            vk_check(vkCreateSampler(dev_, &si, nullptr, &sea2_wsmp_), "vkCreateSampler(sea waves)");
            VkSamplerCreateInfo bs = si;
            bs.addressModeU = bs.addressModeV = bs.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, bs.maxLod = 0.0f, bs.anisotropyEnable = VK_FALSE, bs.maxAnisotropy = 1.0f;
            vk_check(vkCreateSampler(dev_, &bs, nullptr, &sea2_bsmp_), "vkCreateSampler(sea bed)");
        }
        // descriptors
        {
            const VkDescriptorSetLayoutBinding b[10] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                       {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                       {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                       {3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},   // B80: 3 = the SMART mist map
                                                       {4, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},   // B225: the lake atlas
                                                       {5, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},   // B234: the sky
                                                       {6, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},   // B236: clouds
                                                       {7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                       {8, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},   // B274: caves
                                                       {9, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
            VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
            dl.bindingCount = 10, dl.pBindings = b;
            vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &sea2_dsl_), "vkCreateDescriptorSetLayout(sea)");
            VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            pl.setLayoutCount = 1, pl.pSetLayouts = &sea2_dsl_;
            vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &sea2_pl_), "vkCreatePipelineLayout(sea)");
            const VkDescriptorPoolSize ps[4] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};
            VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            dpi.maxSets = 1, dpi.poolSizeCount = 4, dpi.pPoolSizes = ps;
            vk_check(vkCreateDescriptorPool(dev_, &dpi, nullptr, &sea2_dp_), "vkCreateDescriptorPool(sea)");
            VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            a.descriptorPool = sea2_dp_, a.descriptorSetCount = 1, a.pSetLayouts = &sea2_dsl_;
            vk_check(vkAllocateDescriptorSets(dev_, &a, &sea2_set_), "vkAllocateDescriptorSets(sea)");
            void *mp = nullptr;
            make_buffer(kSea2Stride * 2, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sea2_ubo_, sea2_ubo_mem_, &mp);
            sea2_ubo_ptr_ = static_cast<std::uint8_t *>(mp);
            std::memset(sea2_ubo_ptr_, 0, kSea2Stride * 2);
            const VkDescriptorBufferInfo bi{sea2_ubo_, 0, 416};   // B80: + smart0 / smart1 (floats 88..95)
   // B75: SeaU now ends with fogp (floats 84..87)
            const VkDescriptorImageInfo wi{sea2_wsmp_, sea2_wview_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, di{sea2_bsmp_, sea2_bview_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
            w[0].dstSet = sea2_set_, w[0].dstBinding = 0, w[0].descriptorCount = 1, w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, w[0].pBufferInfo = &bi;
            w[1].dstSet = sea2_set_, w[1].dstBinding = 1, w[1].descriptorCount = 1, w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[1].pImageInfo = &wi;
            w[2].dstSet = sea2_set_, w[2].dstBinding = 2, w[2].descriptorCount = 1, w[2].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[2].pImageInfo = &di;
            vkUpdateDescriptorSets(dev_, 3, w, 0, nullptr);
            const VkDescriptorImageInfo li{sea2_bsmp_, sea2_lview_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet lws{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            lws.dstSet = sea2_set_, lws.dstBinding = 4, lws.descriptorCount = 1, lws.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, lws.pImageInfo = &li;
            vkUpdateDescriptorSets(dev_, 1, &lws, 0, nullptr);   // B225
            smart_bind_sea();   // B80
            const VkDescriptorBufferInfo ski{sky_ubo_, 0, sizeof(skyo::sky::Block)};   // B234
            VkWriteDescriptorSet skw{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            skw.dstSet = sea2_set_, skw.dstBinding = 5, skw.descriptorCount = 1, skw.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, skw.pBufferInfo = &ski;
            vkUpdateDescriptorSets(dev_, 1, &skw, 0, nullptr);
            cloud_bind(sea2_set_, 6);   // B236
            cave_bind(sea2_set_, 8);   // B274
        }
        // pipeline: opaque, depth test + write (reversed Z), no vertex input (the polar grid comes from gl_VertexIndex)
        {
            VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
            st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = sea2_vs_, st[0].pName = "main";
            st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = sea2_fs_, st[1].pName = "main";
            VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            vp.viewportCount = 1, vp.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ms.rasterizationSamples = samples_;
            VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
            VkPipelineColorBlendAttachmentState cb{};
            cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
            VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            bs.attachmentCount = 1, bs.pAttachments = &cb;
            const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
            VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            pi.stageCount = 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
            pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = sea2_pl_, pi.renderPass = rp_;
            skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv_str("sea"), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &sea2_pipe_), "vkCreateGraphicsPipelines(sea)"); return 0; });  // B134
        }
        if (far_qp_) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 4;
            if (vkCreateQueryPool(dev_, &qi, nullptr, &sea2_qp_) != VK_SUCCESS) sea2_qp_ = VK_NULL_HANDLE;
        }
        sea2_on_ = true;
        g_sea2_active.store(true);
        std::fprintf(stderr, "[skyo-sea] NEW SEA ON (SKYO_VR_SEA=0 = the game's own sea): quality %s (SKYO_VR_SEA_QUALITY=low|high), wave strength %.2f (SKYO_VR_SEA_WAVE), time from the field count %s (SKYO_VR_SEA_SUBFIELD=0: whole fields only) | %d wave layers of %ux%u RGBA16F with %u mips (%.1f MB, generated in %.0f ms), bed map %s, roofs over the sea %s | the game's sea prims (TBP 0x3480 in the sea plane, the black sheet, the planar glitter wash) are dropped from the mesh, our far sea / wash layers are not drawn | drawn now: %s (the live sea switch, docs\\NEXT_BUILD.md)\n",
                     sea2_quality_ ? "high" : "low", static_cast<double>(sea2_wave_), sea2_subfield_ ? "+ a smooth sub-field part" : "(whole fields)", sea::kLayers, N, N, levels, static_cast<double>(wt.bytes()) / 1048576.0, ms_between(t0, Clock::now()), sea2_bed_ok_ ? "ON" : "none (flat deep water, no shore)", sea2_roof_ ? "are water (SKYO_VR_SEA_ROOF=1)" : "count as land, as before (SKYO_VR_SEA_ROOF=0)", sea2_requested() ? "YES" : "NO, the game's own sea until it is switched on");
    }

    // timestamps around the new sea (both eyes): reset at the start of the frame, read back after the fence
    void sea2_frame_begin() {
        if (sea2_on_ && sea2_qp_) { vkCmdResetQueryPool(cmd_, sea2_qp_, 0, 4); sea2_ts_pending_ = true; }
    }
    void sea2_poll() {
        if (!sea2_ts_pending_ || !sea2_qp_) return;
        std::uint64_t r[4] = {};
        if (vkGetQueryPoolResults(dev_, sea2_qp_, 0, 4, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
            const double ms_ = static_cast<double>((r[1] - r[0]) + (r[3] - r[2])) * far_ts_period_ * 1e-6;
            sea2_gpu_ms_.add(ms_);
            if (sea2_lake_blink_) sea2_lake_ms_[sea2_lake_now_ ? 1 : 0].push_back(ms_);
        }
        sea2_ts_pending_ = false;
    }

    // The game's field count as time, with a smooth part inside the field: the game's time stops when the field count stops (pause, menus); between two fields the time runs on at the measured field interval, at most one field ahead.
    double sea2_time_s(const Mesh &ms) {
        const auto now = Clock::now();
        if (ms.field != sea2_tf_field_) {
            if (sea2_tf_field_ != ~0ull && ms.field > sea2_tf_field_ && ms.field - sea2_tf_field_ <= 6) {
                const double dt = ms_between(sea2_tf_when_, now) / static_cast<double>(ms.field - sea2_tf_field_);
                if (dt > 4.0 && dt < 60.0) sea2_field_ms_ += 0.1 * (dt - sea2_field_ms_);
            }
            sea2_tf_field_ = ms.field, sea2_tf_when_ = now;
        }
        const double frac = sea2_subfield_ ? std::min(1.0, std::max(0.0, ms_between(sea2_tf_when_, now) / sea2_field_ms_)) : 0.0;
        return (static_cast<double>(ms.field) + frac) / 59.94;
    }

    void record_sea2(const Mesh &ms, const Mat4 &proj, const Mat4 &view) {
        const int e = sea2_eye_ & 1;
        const float sc = ms.far_scale;
        // the sea plane's height: the game's own sea prims (median of the fit), smoothed; the new sea sits a hair under it (SKYO_VR_SEA_DROP, default 0.05 m) so that the game's shadow blob and wash prims on the water win the depth test
        if (ms.sea_y != 0.0 && std::fabs(ms.sea_y) < 5.0) { sea2_y_ = sea2_y_known_ ? sea2_y_ + 0.05 * (ms.sea_y - sea2_y_) : ms.sea_y; sea2_y_known_ = true; }
        const float yl = static_cast<float>(sea2_y_ + env_num("SKYO_VR_SEA_DROP", 0.05));
        // local frame = game world axes at (eye x, 0, eye z), into the mesh frame (as record_sea / record_farland)
        Mat4 M = identity();
        for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
        const double t[3] = {0.0, -ms.far_eye[1], 0.0};
        for (int k = 0; k < 3; ++k) {
            double a = 0;
            for (int j = 0; j < 3; ++j) a += t[j] * ms.far_m[j * 3 + k];
            M.m[12 + k] = static_cast<float>((k == 0 ? 1.0 : -1.0) * sc * a);
        }
        const Mat4 vp = mul(proj, mul(view, M));
        // this eye in the local frame: eye in mesh space = the translation of the inverse view; local = M^-1 * mesh
        const Mat4 iv = inverse_rigid(view);
        double pm[3] = {iv.m[12] - M.m[12], iv.m[13] - M.m[13], iv.m[14] - M.m[14]};
        double A[3][3];
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) A[r][c] = M.m[c * 4 + r];
        const double det = A[0][0] * (A[1][1] * A[2][2] - A[1][2] * A[2][1]) - A[0][1] * (A[1][0] * A[2][2] - A[1][2] * A[2][0]) + A[0][2] * (A[1][0] * A[2][1] - A[1][1] * A[2][0]);
        double eye_l[3] = {0, 0, 0};
        if (std::fabs(det) > 1e-12) {
            const double inv[3][3] = {{(A[1][1] * A[2][2] - A[1][2] * A[2][1]) / det, (A[0][2] * A[2][1] - A[0][1] * A[2][2]) / det, (A[0][1] * A[1][2] - A[0][2] * A[1][1]) / det},
                                      {(A[1][2] * A[2][0] - A[1][0] * A[2][2]) / det, (A[0][0] * A[2][2] - A[0][2] * A[2][0]) / det, (A[0][2] * A[1][0] - A[0][0] * A[1][2]) / det},
                                      {(A[1][0] * A[2][1] - A[1][1] * A[2][0]) / det, (A[0][1] * A[2][0] - A[0][0] * A[2][1]) / det, (A[0][0] * A[1][1] - A[0][1] * A[1][0]) / det}};
            for (int r = 0; r < 3; ++r) eye_l[r] = inv[r][0] * pm[0] + inv[r][1] * pm[1] + inv[r][2] * pm[2];
        }
        // light, sky, colours from the game's own live words
        auto lin = [](float c) { c /= 255.0f; return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); };
        if (ms.has_bg) sea2_bg_ = cave_bg(ms);
        if (env("SKYO_VR_SEA_DEBUG_NOON")) sea2_bg_ = 0xFFFAB4A0u;
        const float bgc[3] = {lin(static_cast<float>(sea2_bg_ & 255)), lin(static_cast<float>((sea2_bg_ >> 8) & 255)), lin(static_cast<float>((sea2_bg_ >> 16) & 255))};
        const float *fl = ms.far_light;
        float Lg[3] = {fl[0], fl[4], fl[8]}, C0[3] = {fl[12], fl[13], fl[14]};
        if (std::fabs(Lg[0]) + std::fabs(Lg[1]) + std::fabs(Lg[2]) < 1e-3f) Lg[0] = 0.031f, Lg[1] = -0.899f, Lg[2] = -0.437f;   // the one-light fit of far_write_lights
        if (C0[0] + C0[1] + C0[2] < 1e-3f) C0[0] = C0[1] = C0[2] = 0.41f;
        std::uint32_t vc = g_sea_vc.load();
        if (env("SKYO_VR_SEA_DEBUG_NOON")) {   // TEST ONLY: noon light, sky and sea colour (values of a noon field of the owner's recording) on any scene, for the before / after pictures
            Lg[0] = 0.0f, Lg[1] = -0.6468f, Lg[2] = -0.7627f, C0[0] = C0[1] = C0[2] = 0.64f, vc = 0x636363u;
            sea2_bg_ = 0xFFFAB4A0u;
        }
        float sun[3] = {Lg[0], -Lg[1], Lg[2]};   // y up
        {
            const float l = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
            for (float &v : sun) v /= l;
        }
        const float rad = 3.14159265f / 180.0f;
        const float el = std::asin(std::min(1.0f, std::max(-1.0f, sun[1])));
        const float min_el = static_cast<float>(env_num("SKYO_VR_SEA_SUN_MIN_EL", 1.5)) * rad, fade_lo = static_cast<float>(env_num("SKYO_VR_SEA_SUN_FADE_LO", -16.0)) * rad, fade_hi = static_cast<float>(env_num("SKYO_VR_SEA_SUN_FADE_HI", -2.0)) * rad;
        float sdir[3] = {sun[0], sun[1], sun[2]};
        const float fade_lo_s = skyo::SunCfg::get().occlude ? -0.5f * rad : fade_lo, fade_hi_s = skyo::SunCfg::get().occlude ? 0.5f * rad : fade_hi;   // SKYO_VR_SUN_OCCLUDE: the glitter ends with the sun at the horizon (ramp -0.5 .. +0.5 deg, like the flare)
        if (el < min_el) {   // the game's sun is below the horizon at dusk and still lights the land: for the glitter it is held just above the horizon, and the glitter fades out with the true height
            float hx = sun[0], hz = sun[2];
            const float hl = std::sqrt(hx * hx + hz * hz);
            if (hl > 1e-4f) hx /= hl, hz /= hl; else hx = 1.0f, hz = 0.0f;
            sdir[0] = hx * std::cos(min_el), sdir[1] = std::sin(min_el), sdir[2] = hz * std::cos(min_el);
        }
        const float x = std::min(1.0f, std::max(0.0f, (el - fade_lo_s) / std::max(1e-4f, fade_hi_s - fade_lo_s)));
        const float fade = x * x * (3.0f - 2.0f * x);
        const float b248_sun[3] = {sdir[0], sdir[1], sdir[2]};   // B248: the SUN direction of the glitter, taken before anything else (the moon) may put another light into sdir
        const float c0max = std::max(C0[0], std::max(C0[1], C0[2])), c0min = std::min(C0[0], std::min(C0[1], C0[2]));
        float scol[3] = {C0[0] / c0max, C0[1] / c0max, C0[2] / c0max};
        if (c0max - c0min < 0.1f) scol[0] *= 1.06f, scol[2] *= 0.9f; else for (float &v : scol) v = std::max(v, 0.12f);
        // B234 (docs\SKY.md): no sun glitter under a grey sky (the game's overcast word); SKYO_VR_STORM_GLITTER=1 = as before
        static const bool storm_glitter = skyo::sky::env_f("SKYO_VR_STORM_GLITTER", 0.0f) > 0.0f;
        const float grey_k = storm_glitter ? 1.0f : 1.0f - skyo::sky::smooth(20.0f, 80.0f, skyo::sky::g_overcast.load());
        float sunk = grey_k * fade * std::min(1.25f, std::max(0.4f, c0max / 0.6f)) * static_cast<float>(env_num("SKYO_VR_SEA_GLITTER", 1.0));
        // ---- B246 moon path on the sea (SKYO_VR_NIGHT_MOON; strength SKYO_VR_MOON_GLITTER): the glitter term takes the moon when there is no sun on the water. Cool, far weaker, gone with the moon or under a grey sky
        if (nm_on_ && nm_k_ > 0.0f && sunk < 0.01f) {
            static const float mg = static_cast<float>(env_num("SKYO_VR_MOON_GLITTER", 1.0));
            const float hl = std::sqrt(nm_dir_[0] * nm_dir_[0] + nm_dir_[2] * nm_dir_[2]), my = std::max(nm_dir_[1], std::sin(min_el));
            const float kk = hl > 1e-4f ? std::sqrt(std::max(0.0f, 1.0f - my * my)) / hl : 0.0f;
            sdir[0] = nm_dir_[0] * kk, sdir[1] = my, sdir[2] = nm_dir_[2] * kk;
            sunk = 0.016f * nm_k_ * (1.0f - 0.45f * nm_warm_) * mg;
            const float cool[3] = {0.60f, 0.72f, 1.0f}, low[3] = {0.95f, 0.74f, 0.55f};
            for (int k = 0; k < 3; ++k) scol[k] = cool[k] + (low[k] - cool[k]) * nm_warm_;
        }
        // ---- end B246
        const float dayl = std::min(1.0f, std::max(0.0f, std::sin(el) * 2.2f + 0.25f));
        // the game's sea colour: its texture's mean colour x its vertex colour (which follows the time of day)
        float mean[3] = {25.5f, 49.6f, 83.0f};
        {
            const auto it = tex_mean_.find(g_sea_hash.load());
            if (it != tex_mean_.end()) mean[0] = it->second[0], mean[1] = it->second[1], mean[2] = it->second[2];
        }
        const float gain = static_cast<float>(env_num("SKYO_VR_SEA_DEEP_GAIN", 3.0));
        float deep[3];
        for (int k = 0; k < 3; ++k) deep[k] = lin(std::min(255.0f, mean[k] * static_cast<float>((vc >> (8 * k)) & 255) / 128.0f)) * gain;
        const float sh_mul[3] = {2.4f, 2.8f, 1.9f};
        if (e == 0) if (const char *pl = std::getenv("SKYO_VR_SEA_POS_LOG")) {   // test aid only: the eye's world position every N fields, for finding places in a replay
            const unsigned long long n = std::strtoull(pl, nullptr, 10);
            if (n && ms.field % n == 0) std::fprintf(stderr, "[sea-pos] field %llu x %.1f y %.1f z %.1f\n", static_cast<unsigned long long>(ms.field), ms.far_eye[0], ms.far_eye[1], ms.far_eye[2]);
        }
        if (e == 0 && sea2_lake_blink_) {
            sea2_lake_now_ = (sea2_draws_ / sea2_lake_blink_) % 2 == 0;
            if (sea2_draws_ % (8u * sea2_lake_blink_) == 8u * sea2_lake_blink_ - 1) {
                double med[2] = {0.0, 0.0};
                for (int k = 0; k < 2; ++k)
                    if (!sea2_lake_ms_[k].empty()) { std::vector<double> v = sea2_lake_ms_[k]; std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(v.size() / 2), v.end()); med[k] = v[v.size() / 2]; }
                std::fprintf(stderr, "[skyo-sea] lake edge GPU test: sea GPU both eyes, median %.4f ms with the band (%zu frames), %.4f ms without (%zu frames)\n", med[1], sea2_lake_ms_[1].size(), med[0], sea2_lake_ms_[0].size());
            }
        }
        if (e == 0) {   // one time for both eyes
            sea2_tsec_ = sea2_time_s(ms);
            if (sm_active_ && sea2_subfield_) sea2_tsec_ = sm_phi_ / 59.94;   // SKYO_VR_SMOOTH: the time of the world that is drawn (the sampled field, fractional, from the smoothing clock): the waves run with the corrected camera
            if (sea2_force_t_ >= 0.0) sea2_tsec_ = sea2_force_t_;
        }
        const double tsec = sea2_tsec_;
        float u[104] = {};
        std::memcpy(u, vp.m, 64);
        u[16] = static_cast<float>(eye_l[0]), u[17] = static_cast<float>(eye_l[1]), u[18] = static_cast<float>(eye_l[2]), u[19] = yl;
        u[20] = sdir[0], u[21] = sdir[1], u[22] = sdir[2], u[23] = sunk;
        u[24] = scol[0], u[25] = scol[1], u[26] = scol[2], u[27] = sea2_wave_;
        {
            const float g = (bgc[0] + bgc[1] + bgc[2]) / 3.0f;
            for (int k = 0; k < 3; ++k) u[28 + k] = (bgc[k] + (g - bgc[k]) * 0.12f) * 1.08f;
            const float zm[3] = {0.5f, 0.58f, 0.8f};
            for (int k = 0; k < 3; ++k) u[32 + k] = bgc[k] * zm[k];
        }
        u[31] = static_cast<float>(sea2_quality_), u[35] = srgb_ ? 1.0f : 0.0f;
        for (int k = 0; k < 3; ++k) u[36 + k] = deep[k], u[40 + k] = std::min(1.0f, deep[k] * sh_mul[k]);
        u[39] = (sea2_quality_ && sea2_bed_ok_) ? static_cast<float>(env_num("SKYO_VR_SEA_FOAM", 1.0)) : 0.0f, u[43] = dayl;
        for (int i = 0; i < sea::kLayers; ++i) {
            const sea::LayerDef &d = sea::kDef[i];
            const double th = static_cast<double>(d.rot_deg) * 3.14159265358979 / 180.0, c = std::cos(th), s = std::sin(th);
            const double q0 = (c * ms.far_eye[0] - s * ms.far_eye[2]) / d.tile + d.speed * tsec / d.tile, q1 = (s * ms.far_eye[0] + c * ms.far_eye[2]) / d.tile + 0.3 * d.speed * tsec / d.tile;
            u[44 + i * 4 + 0] = static_cast<float>(q0 - std::floor(q0)), u[44 + i * 4 + 1] = static_cast<float>(q1 - std::floor(q1)), u[44 + i * 4 + 2] = 1.0f / d.tile;
            float amp = d.amp;
            if (!sea2_quality_) amp = (i == 1 || i == 2) ? amp * 1.35f : 0.0f;   // low: two layers
            u[44 + i * 4 + 3] = amp;
            u[60 + i * 4 + 0] = static_cast<float>(c), u[60 + i * 4 + 1] = static_cast<float>(s);
        }
        if (sea2_look_ > 0.0f) {   // B248: off under a grey sky (storm look unchanged); lay_r[0].z = strength, lay_r[1].zw = the extra tap's phase
            u[62] = sea2_look_ * (1.0f - skyo::sky::smooth(20.0f, 80.0f, skyo::sky::g_overcast.load()));
            u[74] = 1.0f;   // B254: lay_r[3].z = the look is switched on
            const double c = 0.945519, s = 0.325568, q0 = (c * ms.far_eye[0] - s * ms.far_eye[2] + 5.0 * tsec) / 300.0, q1 = (s * ms.far_eye[0] + c * ms.far_eye[2] + 1.5 * tsec) / 300.0;
            u[66] = static_cast<float>(q0 - std::floor(q0)), u[67] = static_cast<float>(q1 - std::floor(q1));
            u[63] = (sdir[0] == b248_sun[0] && sdir[1] == b248_sun[1] && sdir[2] == b248_sun[2]) ? 1.0f : 0.0f;   // lay_r[0].w: the glitter light is the sun
            u[70] = static_cast<float>(ms.far_eye[0] / 1100.0 + tsec * 0.01), u[71] = static_cast<float>(ms.far_eye[2] / 1100.0);   // lay_r[2].zw: the gust noise at the eye (misc.y = 1 / 1100)
        }
        if (sea2_quality_ && sea2_bed_ok_) {
            u[76] = static_cast<float>(sea2_bed_.x0 - ms.far_eye[0]), u[77] = static_cast<float>(sea2_bed_.z0 - ms.far_eye[2]);
            u[78] = 1.0f / (static_cast<float>(sea2_bed_.w) * sea2_bed_.cell), u[79] = 1.0f / (static_cast<float>(sea2_bed_.h) * sea2_bed_.cell);
        }
        u[80] = static_cast<float>(tsec), u[81] = 1.0f / 1100.0f, u[82] = 0.0016f, u[83] = (sea2_quality_ && sea2_bed_ok_ && sea2_foam_style_) ? 1.0f : 0.0f;   // misc.w: foam style 1
        own_view(ms, &u[84]);   // B75: fogp
        u[88] = static_cast<float>(ms.far_eye[0]), u[89] = smart_fog_now_ ? 1.0f : 0.0f, u[90] = static_cast<float>(ms.far_eye[2]), u[91] = smart_inv_texel_;   // B80: smart0 / smart1
        u[92] = smart_x0_, u[93] = smart_z0_, u[94] = static_cast<float>(smart_w_), u[95] = static_cast<float>(smart_h_);
        smart_ray_params(&u[96]);   // B82: smart2
        if (sea2_quality_ && sea2_bed_ok_ && sea2_lake_w_ > 0.0f && sea2_lake_now_) u[100] = sea2_lake_w_, u[101] = static_cast<float>(sea2_lake_.cols), u[102] = static_cast<float>(sea2_lake_.nx), u[103] = static_cast<float>(sea2_lake_.nz);   // B225: lake
        std::memcpy(sea2_ubo_ptr_ + static_cast<std::size_t>(e) * kSea2Stride, u, sizeof u);
        if (sea2_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, sea2_qp_, 2 * e);
        const bool sea_shd = sh_use_ && sh_sea_on_ && sea_sh_pipe_ != VK_NULL_HANDLE;   // SKYO_VR_SUN_SHADOWS: the water receives the land's shadows
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, sea_shd ? sea_sh_pipe_ : sea2_pipe_);
        const std::uint32_t dyn_off = static_cast<std::uint32_t>(e * kSea2Stride);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, sea_shd ? sea_sh_pl_ : sea2_pl_, 0, 1, &sea2_set_, 1, &dyn_off);
        if (sea_shd) vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, sea_sh_pl_, 1, 1, &sh_set_, 0, nullptr);
        vkCmdDraw(cmd_, 46 * 96 * 6, 1, 0, 0);
        if (sea2_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sea2_qp_, 2 * e + 1);
        // the state record_farland expects (what record_sea leaves behind)
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(8u | 16u | 32u));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[4], 0, nullptr);
        if (e == 0) {
            ++sea2_draws_;
            if (sea2_draws_ % 300 == 0 && !sea2_gpu_ms_.v.empty()) std::fprintf(stderr, "[skyo-sea] GPU time of the new sea, both eyes: mean %.3f ms p95 %.3f max %.3f over %zu frames\n", sea2_gpu_ms_.mean(), sea2_gpu_ms_.pct(0.95), sea2_gpu_ms_.max(), sea2_gpu_ms_.v.size());
            if (sea2_draws_ == 1 || ms.field >= sea2_log_field_ + 3600) {
                sea2_log_field_ = ms.field;
                std::fprintf(stderr, "[skyo-sea] field %llu t %.3f s | plane y %.2f m (game's sea %s) | sun el %.1f deg (true %.1f), azimuth %.0f, glitter %.2f, colour %.2f %.2f %.2f | sky horizon %.3f %.3f %.3f | deep %.4f %.4f %.4f (game colour %.1f %.1f %.1f x vc %06x x gain %.1f) | eye local %.2f %.2f %.2f | sea y measured %.2f | GPU both eyes: %s\n",
                             static_cast<unsigned long long>(ms.field), tsec, static_cast<double>(yl), sea2_y_known_ ? "measured" : "NOT measured yet", static_cast<double>(std::asin(sdir[1]) / rad), static_cast<double>(el / rad),
                             static_cast<double>(std::atan2(sun[0], sun[2]) / rad), static_cast<double>(sunk), static_cast<double>(scol[0]), static_cast<double>(scol[1]), static_cast<double>(scol[2]),
                             static_cast<double>(u[28]), static_cast<double>(u[29]), static_cast<double>(u[30]), static_cast<double>(deep[0]), static_cast<double>(deep[1]), static_cast<double>(deep[2]), static_cast<double>(mean[0]), static_cast<double>(mean[1]), static_cast<double>(mean[2]), vc & 0xFFFFFF, static_cast<double>(gain),
                             eye_l[0], eye_l[1], eye_l[2], ms.sea_y, sea2_gpu_ms_.v.empty() ? "n/a yet" : (std::to_string(sea2_gpu_ms_.mean()) + " ms mean, " + std::to_string(sea2_gpu_ms_.pct(0.95)) + " p95, " + std::to_string(sea2_gpu_ms_.max()) + " max over " + std::to_string(sea2_gpu_ms_.v.size()) + " frames").c_str());
            }
        }
    }


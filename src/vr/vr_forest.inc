// ------------------------------------------------------------------------------------------------ SKYO_VR_FOREST (B232, docs\FOREST.md): tree crowns on the forest ground
// Included inside class Renderer (after vr_shadow.inc). forest.bin / ground.bin are built from the owner's disc by tools\farland\build_forest.py. One instance per tree (8 bytes), 250 m squares,
// four detail steps chosen by the distance from the game's eye (the same for both eyes; nothing turns with the head). Switches: SKYO_VR_FOREST (default 1; 0 = as before),
// SKYO_VR_FOREST_LEVEL 3 / 2 / 1 (B284: default 3 = full, as the owner tested; 1 = light), SKYO_VR_FOREST_SWAY (1), SKYO_VR_FOREST_SHADE (0.6 = the floor under near crowns; 1 = none), SKYO_VR_FOREST_SHADOWS (1: trees into the objects' sun map), SKYO_VR_FOREST_FILE.
struct FrCell { float x0, z0, ymin, ymax; std::uint32_t first, count, n0; };
struct FrChunk { float x0, z0, ymin, ymax; std::uint32_t first, count; };
struct FrParams { float pal[256][4]; std::uint32_t mofs[8][4]; float ld[4], thin[4], wind[4], tune[4], farp[4]; };
struct FrPC { float vp[16]; float org[4]; std::uint32_t draw[4]; float fog[4]; };
bool fr_on_ = false, fr_ready_ = false, fr_cast_on_ = false, fr_sway_ = true, fr_far_ = true, fr_tint_ = false;
int fr_level_ = 1;
float fr_floor_ = 0.6f;
std::vector<std::uint8_t> fr_ftex_;          // 1 = a forest ground picture (the far land's texture index)
std::vector<FrCell> fr_cells_;
std::vector<FrChunk> fr_chunks_;
std::uint32_t fr_nvert_[5] = {0, 0, 0, 0, 15};   // the fifth step's shape is made in the shader
std::uint64_t fr_ntree_ = 0, fr_tree_off_ = 0, fr_copied_ = 0;
std::string fr_path_;
std::thread fr_thread_;
std::atomic<int> fr_loaded_{0};              // B242: the staging piece: 0 = free for the reader, 1 = full, 2 = being copied; -1 = the file could not be read
std::atomic<std::uint64_t> fr_piece_{0};     // bytes in the staging piece
static constexpr std::uint64_t kFrPiece = 16u << 20;
std::atomic<bool> fr_cancel_{false};
int fr_free_in_ = -1;
VkBuffer fr_vb_ = VK_NULL_HANDLE, fr_stage_ = VK_NULL_HANDLE, fr_shape_ = VK_NULL_HANDLE, fr_ubo_ = VK_NULL_HANDLE;
VkDeviceMemory fr_vb_mem_ = VK_NULL_HANDLE, fr_stage_mem_ = VK_NULL_HANDLE, fr_shape_mem_ = VK_NULL_HANDLE, fr_ubo_mem_ = VK_NULL_HANDLE, fr_atlas_mem_ = VK_NULL_HANDLE;
std::uint8_t *fr_stage_ptr_ = nullptr;
FrParams *fr_ubo_ptr_ = nullptr;
VkImage fr_atlas_ = VK_NULL_HANDLE;
VkImageView fr_atlas_view_ = VK_NULL_HANDLE;
VkDescriptorSetLayout fr_dsl_ = VK_NULL_HANDLE;
VkDescriptorPool fr_dp_ = VK_NULL_HANDLE;
VkDescriptorSet fr_set_ = VK_NULL_HANDLE;
VkPipelineLayout fr_layout_[2] = {}, fr_cast_layout_ = VK_NULL_HANDLE;
VkPipeline fr_pipe_[2] = {}, fr_cast_pipe_ = VK_NULL_HANDLE;
VkQueryPool fr_qp_ = VK_NULL_HANDLE;
bool fr_ts_pending_[2] = {};
int fr_eye_ = 0;
Percentiles fr_gpu_, fr_cpu_;
std::uint32_t fr_st_cells_ = 0, fr_st_draws_ = 0, fr_frames_ = 0;
std::uint64_t fr_st_trees_ = 0, fr_st_tris_ = 0, fr_vram_ = 0;

static bool fr_read_at(std::FILE *f, std::uint64_t off, void *p, std::size_t n) {
#ifdef _WIN32
    if (_fseeki64(f, static_cast<__int64>(off), SEEK_SET)) return false;
#else
    if (fseeko(f, static_cast<off_t>(off), SEEK_SET)) return false;
#endif
    return std::fread(p, 1, n, f) == n;
}

// B242: a buffer that may be refused (nothing is left allocated); host = mapped, host-visible memory
bool try_buffer(VkDeviceSize size, VkBufferUsageFlags usage, bool host, VkBuffer &buf, VkDeviceMemory &mem, void **map) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size, bi.usage = usage;
    if (vkCreateBuffer(dev_, &bi, nullptr, &buf) != VK_SUCCESS) { buf = VK_NULL_HANDLE; return false; }
    VkMemoryRequirements rq;
    vkGetBufferMemoryRequirements(dev_, buf, &rq);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = rq.size;
    ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, host ? VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    bool ok = vkAllocateMemory(dev_, &ai, nullptr, &mem) == VK_SUCCESS && vkBindBufferMemory(dev_, buf, mem, 0) == VK_SUCCESS;
    if (ok && host) ok = vkMapMemory(dev_, mem, 0, size, 0, map) == VK_SUCCESS;
    if (!ok) free_buffer(buf, mem);
    return ok;
}
void free_buffer(VkBuffer &buf, VkDeviceMemory &mem) {
    if (buf) vkDestroyBuffer(dev_, buf, nullptr);
    if (mem) vkFreeMemory(dev_, mem, nullptr);
    buf = VK_NULL_HANDLE, mem = VK_NULL_HANDLE;
}

// B282 (from B265): a buffer the graphics card reads at every picture and nobody writes again, filled once through a passing buffer into the card's own memory
// (SKYO_VR_GPU_COPY=0 = as before). false = off or refused (nothing is left allocated): the caller keeps its host-visible buffer. The passing buffer uses the Vulkan
// calls directly (::vk..., past vr_flight.inc): nothing else reads it, and the queue is waited for before it is freed, so the data is complete before the first draw.
VkDeviceSize gpu_copy_bytes_ = 0;
bool try_local_buffer(const char *what, const void *data, VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer &buf, VkDeviceMemory &mem) {
    if (const char *v = env("SKYO_VR_GPU_COPY"); v && v[0] == '0' && !v[1]) {
        std::fprintf(stderr, "[skyo-gpucopy] %s: host-visible memory (SKYO_VR_GPU_COPY=0)\n", what);
        return false;
    }
    VkBuffer sb = VK_NULL_HANDLE;
    VkDeviceMemory sm = VK_NULL_HANDLE;
    VkCommandBuffer c = VK_NULL_HANDLE;
    const VkDeviceSize piece = std::min<VkDeviceSize>(size, 16u << 20);
    bool ok = !test_alloc_fail("gpu_copy") && try_buffer(size, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, buf, mem, nullptr);
    void *sp = nullptr;
    if (ok) {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = piece, bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        ok = ::vkCreateBuffer(dev_, &bi, nullptr, &sb) == VK_SUCCESS;
        if (ok) {
            VkMemoryRequirements rq;
            vkGetBufferMemoryRequirements(dev_, sb, &rq);
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = rq.size;
            ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            ok = vkAllocateMemory(dev_, &ai, nullptr, &sm) == VK_SUCCESS && ::vkBindBufferMemory(dev_, sb, sm, 0) == VK_SUCCESS && ::vkMapMemory(dev_, sm, 0, piece, 0, &sp) == VK_SUCCESS;
        }
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = pool_, cai.commandBufferCount = 1;
        ok = ok && vkAllocateCommandBuffers(dev_, &cai, &c) == VK_SUCCESS;
    }
    for (VkDeviceSize at = 0; ok && at < size; at += piece) {
        const VkDeviceSize n = std::min(piece, size - at);
        std::memcpy(sp, static_cast<const std::uint8_t *>(data) + at, static_cast<std::size_t>(n));
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk_check(vkBeginCommandBuffer(c, &bi), "vkBeginCommandBuffer(gpu copy)");
        const VkBufferCopy r{0, at, n};
        vkCmdCopyBuffer(c, sb, buf, 1, &r);
        VkBufferMemoryBarrier br{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER};
        br.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, br.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
        br.srcQueueFamilyIndex = br.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, br.buffer = buf, br.offset = at, br.size = n;
        ::vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, 0, 0, nullptr, 1, &br, 0, nullptr);
        vk_check(vkEndCommandBuffer(c), "vkEndCommandBuffer(gpu copy)");
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1, si.pCommandBuffers = &c;
        vk_check(::vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit(gpu copy)");
        vk_check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle(gpu copy)");
    }
    if (c) vkFreeCommandBuffers(dev_, pool_, 1, &c);
    if (sb) ::vkDestroyBuffer(dev_, sb, nullptr);
    if (sm) ::vkFreeMemory(dev_, sm, nullptr);
    if (!ok) free_buffer(buf, mem);
    else gpu_copy_bytes_ += size;
    std::fprintf(stderr, "[skyo-gpucopy] %s: %.1f MB %s (%.1f MB in all)\n", what, size / 1048576.0, ok ? "in the graphics card's own memory" : "REFUSED, host-visible as before", gpu_copy_bytes_ / 1048576.0);
    return ok;
}

// B242: before any tree is drawn: free what was made; only the forest is off
void fr_give_up(const char *what) {
    free_buffer(fr_vb_, fr_vb_mem_), free_buffer(fr_stage_, fr_stage_mem_), free_buffer(fr_shape_, fr_shape_mem_), free_buffer(fr_ubo_, fr_ubo_mem_);
    if (fr_atlas_view_) vkDestroyImageView(dev_, fr_atlas_view_, nullptr);
    if (fr_atlas_) vkDestroyImage(dev_, fr_atlas_, nullptr);
    if (fr_atlas_mem_) vkFreeMemory(dev_, fr_atlas_mem_, nullptr);
    fr_atlas_view_ = VK_NULL_HANDLE, fr_atlas_ = VK_NULL_HANDLE, fr_atlas_mem_ = VK_NULL_HANDLE, fr_stage_ptr_ = nullptr, fr_ubo_ptr_ = nullptr;
    std::fprintf(stderr, "[skyo-forest] no graphics memory for %s: no tree crowns\n", what);
}

void create_forest() {
    if (const char *v = env("SKYO_VR_FOREST"), *lv = env("SKYO_VR_FOREST_LEVEL"); (v && v[0] == '0' && !v[1]) || (lv && lv[0] == '0' && !lv[1])) { std::fprintf(stderr, "[skyo-forest] SKYO_VR_FOREST=0: no tree crowns\n"); return; }
    if (!far_ready_ || !land_own_requested()) { std::fprintf(stderr, "[skyo-forest] needs the far land and SKYO_VR_LAND_OWN=1: no tree crowns\n"); return; }
    if (const char *p = env("SKYO_VR_FOREST_FILE")) fr_path_ = p;
    else { const std::string fp = far_file_path(); const std::size_t k = fp.find_last_of("/\\"); fr_path_ = (k == std::string::npos ? std::string() : fp.substr(0, k + 1)) + "forest.bin"; }
    std::FILE *f = std::fopen(fr_path_.c_str(), "rb");
    if (!f) { std::fprintf(stderr, "[skyo-forest] file %s not found (SKYO_VR_FOREST_FILE; build it with tools\\farland\\build_forest.py): no tree crowns\n", fr_path_.c_str()); return; }
    std::uint8_t h[80] = {};
    bool ok = fr_read_at(f, 0, h, 80) && !std::memcmp(h, "SKFT", 4) && rd32(h + 4) == 1;
    const std::uint32_t nchunk = rd32(h + 12), ncell = rd32(h + 16), ntree = rd32(h + 20), npal = rd32(h + 24), nkind = rd32(h + 28), nlod = rd32(h + 32), asz = rd32(h + 36), alv = rd32(h + 40), chk = rd32(h + 44);
    const std::uint64_t o_pal = rd64(h + 48), o_mesh = rd64(h + 56), o_chunk = rd64(h + 64), o_cell = rd64(h + 72);
    ok = ok && nchunk && nchunk <= 2800 && ncell && ncell <= 800000 && ntree && ntree <= 60000000u && npal <= 256 && nkind == 8 && nlod == 4 && asz == 512 && alv >= 1 && alv <= 10;
    // the ground list beside it: the forest pictures of the far land, and the check word that ties both files to the far land file they were built from
    std::string gpath = fr_path_;
    { const std::size_t k = gpath.find_last_of("/\\"); gpath = (k == std::string::npos ? std::string() : gpath.substr(0, k + 1)) + "ground.bin"; }
    std::uint32_t ring_chk = 0;
    if (std::FILE *g = std::fopen(gpath.c_str(), "rb")) {
        std::uint8_t gh[32] = {};
        if (fr_read_at(g, 0, gh, 32) && !std::memcmp(gh, "SKGD", 4) && rd32(gh + 12) <= 4096) {
            std::vector<std::uint32_t> ids(rd32(gh + 12));
            ring_chk = rd32(gh + 24);
            if (fr_read_at(g, 32, ids.data(), 4 * ids.size()))
                for (std::uint32_t t : ids) if (t < 65536) { if (t >= fr_ftex_.size()) fr_ftex_.resize(t + 1, 0); fr_ftex_[t] = 1; }
        }
        std::fclose(g);
    }
    // the far land file it was built from: chunk count and texture count (the check word build_forest.py stores)
    ok = ok && (!ring_chk || ring_chk == chk) && chk == fr_ring_check();
    if (!ok) { std::fprintf(stderr, "[skyo-forest] %s is not a forest file of this far land (rebuild it with tools\\farland\\build_forest.py): no tree crowns\n", fr_path_.c_str()); std::fclose(f); return; }
    std::vector<std::uint8_t> pal(4ull * npal), mtab(8ull * nkind * nlod), chunks(12ull * nchunk), cells(16ull * ncell);
    ok = fr_read_at(f, o_pal, pal.data(), pal.size()) && fr_read_at(f, o_mesh, mtab.data(), mtab.size());
    std::uint32_t nv = 0;
    for (std::uint32_t i = 0; ok && i < nkind * nlod; ++i) nv += rd32(mtab.data() + 8 * i + 4);
    std::vector<std::uint8_t> verts(16ull * nv);
    ok = ok && nv && nv < 2000000 && fr_read_at(f, o_mesh + mtab.size(), verts.data(), verts.size()) && fr_read_at(f, o_chunk, chunks.data(), chunks.size()) && fr_read_at(f, o_cell, cells.data(), cells.size());
    fr_tree_off_ = o_cell + 16ull * ncell, fr_ntree_ = ntree;
    std::vector<std::vector<std::uint8_t>> atlas(alv);
    std::uint64_t ao = fr_tree_off_ + 8ull * ntree;
    for (std::uint32_t l = 0; ok && l < alv; ++l) {
        atlas[l].resize(4ull * (asz >> l) * (asz >> l));
        ok = fr_read_at(f, ao, atlas[l].data(), atlas[l].size());
        ao += atlas[l].size();
    }
    std::fclose(f);
    if (!ok) { std::fprintf(stderr, "[skyo-forest] %s is truncated: no tree crowns\n", fr_path_.c_str()); return; }
    fr_cells_.reserve(ncell), fr_chunks_.reserve(nchunk);
    for (std::uint32_t i = 0; i < nchunk; ++i) {
        const std::uint8_t *c = chunks.data() + 12 * i;
        std::uint16_t cx, cz;
        std::memcpy(&cx, c, 2), std::memcpy(&cz, c + 2, 2);
        const std::uint32_t fc = rd32(c + 4), nc = rd32(c + 8);
        if (static_cast<std::uint64_t>(fc) + nc > ncell) return;
        FrChunk C{cx * 4000.0f, cz * 4000.0f, 1e9f, -1e9f, static_cast<std::uint32_t>(fr_cells_.size()), nc};
        for (std::uint32_t k = fc; k < fc + nc; ++k) {
            const std::uint8_t *e = cells.data() + 16 * k;
            std::uint16_t n0, lo, hi;
            std::memcpy(&n0, e + 2, 2), std::memcpy(&lo, e + 12, 2), std::memcpy(&hi, e + 14, 2);
            FrCell c2{C.x0 + e[0] * 250.0f, C.z0 + e[1] * 250.0f, -(hi / 8.0f - 100.0f) - 3.0f, -(lo / 8.0f - 100.0f) + 16.0f, rd32(e + 4), rd32(e + 8), n0};
            if (static_cast<std::uint64_t>(c2.first) + c2.count > ntree) return;
            C.ymin = std::min(C.ymin, c2.ymin), C.ymax = std::max(C.ymax, c2.ymax);
            fr_cells_.push_back(c2);
        }
        fr_chunks_.push_back(C);
    }
    // (SKYO_VR_FOREST_LEVEL=0, the launcher's "Off", has already returned above)
    if (!env("SKYO_VR_FOREST_LEVEL") && !env("SKYO_VR_FOREST")) {   // B284: under about 4 GB of card memory no forest unless the player (or the settings file) asked for it
        VkPhysicalDeviceMemoryProperties pm;
        vkGetPhysicalDeviceMemoryProperties(gpu_, &pm);
        VkDeviceSize own = 0;
        for (std::uint32_t i = 0; i < pm.memoryHeapCount; ++i) if (pm.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) own = std::max(own, pm.memoryHeaps[i].size);
        if (own < 3584ull << 20) { std::fprintf(stderr, "[skyo-forest] the graphics card has %.1f GB of its own memory: no tree crowns (SKYO_VR_FOREST_LEVEL=1..3 turns them on)\n", static_cast<double>(own) / 1073741824.0); return; }
    }
    fr_level_ = std::min(3, std::max(1, static_cast<int>(env_num("SKYO_VR_FOREST_LEVEL", 3))));
    fr_sway_ = env_switch("SKYO_VR_FOREST_SWAY");
    fr_far_ = env_switch("SKYO_VR_FOREST_FAR");                    // B233: 0 = the far distances of B232
    fr_tint_ = env_num("SKYO_VR_FOREST_TINT", 0) != 0;             // TEST: each detail step in its own colour
    fr_floor_ = static_cast<float>(std::min(1.0, std::max(0.2, env_num("SKYO_VR_FOREST_SHADE", 0.6))));
    fr_cast_on_ = env_switch("SKYO_VR_FOREST_SHADOWS") && sh_dsl_ && obj_on_;

    // ---- buffers
    void *mp = nullptr;
    if (test_alloc_fail("forest_video") || !try_buffer(8ull * ntree, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, false, fr_vb_, fr_vb_mem_, nullptr)) {
        std::fprintf(stderr, "[skyo-forest] not enough graphics memory for %llu trees (%.0f MB): no tree crowns\n", static_cast<unsigned long long>(ntree), 8.0 * ntree / 1048576.0);
        return;
    }
    if (test_alloc_fail("forest_stage") || !try_buffer(kFrPiece, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, fr_stage_, fr_stage_mem_, reinterpret_cast<void **>(&fr_stage_ptr_))) {
        free_buffer(fr_vb_, fr_vb_mem_);
        std::fprintf(stderr, "[skyo-forest] no memory for the loading buffer: no tree crowns\n");
        return;
    }
    if (test_alloc_fail("forest_small") || !try_local_buffer("tree shapes", verts.data(), verts.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, fr_shape_, fr_shape_mem_)) {   // B282
        if (test_alloc_fail("forest_small") || !try_buffer(verts.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true, fr_shape_, fr_shape_mem_, &mp)) { fr_give_up("the tree shapes"); return; }   // small (under 1 MB)
        std::memcpy(mp, verts.data(), verts.size());
    }
    if (!try_buffer(sizeof(FrParams), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true, fr_ubo_, fr_ubo_mem_, &mp)) { fr_give_up("the tree settings"); return; }
    fr_ubo_ptr_ = static_cast<FrParams *>(mp);
    std::memset(fr_ubo_ptr_, 0, sizeof(FrParams));
    for (std::uint32_t i = 0; i < npal; ++i) for (int k = 0; k < 3; ++k) fr_ubo_ptr_->pal[i][k] = pal[4 * i + k];
    for (int k = 0; k < 8; ++k) for (int l = 0; l < 4; ++l) fr_ubo_ptr_->mofs[k][l] = rd32(mtab.data() + 8 * (k * 4 + l));
    for (int l = 0; l < 4; ++l) fr_nvert_[l] = rd32(mtab.data() + 8 * l + 4);
    const std::uint64_t atlas_bytes = fr_create_atlas(atlas, asz);
    if (!atlas_bytes) { fr_give_up("the leaf pictures"); return; }
    fr_vram_ = 8ull * ntree + atlas_bytes + verts.size();

    // ---- descriptors and pipelines
    const VkDescriptorSetLayoutBinding b[3] = {{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                               {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
                                               {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.bindingCount = 3, dl.pBindings = b;
    vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &fr_dsl_), "vkCreateDescriptorSetLayout(forest)");
    const VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = 1, dp.poolSizeCount = 3, dp.pPoolSizes = ps;
    vk_check(vkCreateDescriptorPool(dev_, &dp, nullptr, &fr_dp_), "vkCreateDescriptorPool(forest)");
    VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    a.descriptorPool = fr_dp_, a.descriptorSetCount = 1, a.pSetLayouts = &fr_dsl_;
    vk_check(vkAllocateDescriptorSets(dev_, &a, &fr_set_), "vkAllocateDescriptorSets(forest)");
    const VkDescriptorImageInfo ii{VK_NULL_HANDLE, fr_atlas_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const VkDescriptorBufferInfo sbi{fr_shape_, 0, VK_WHOLE_SIZE}, ubi{fr_ubo_, 0, sizeof(FrParams)};
    VkWriteDescriptorSet w[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    for (int i = 0; i < 3; ++i) w[i].dstSet = fr_set_, w[i].dstBinding = i, w[i].descriptorCount = 1;
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w[0].pImageInfo = &ii;
    w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[1].pBufferInfo = &sbi;
    w[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[2].pBufferInfo = &ubi;
    vkUpdateDescriptorSets(dev_, 3, w, 0, nullptr);
    const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(FrPC)};
    const VkDescriptorSetLayout sl[4] = {fr_dsl_, set_smp_, set_far_, sh_dsl_};
    for (int v = 0; v < (sh_ready_ && sh_dsl_ ? 2 : 1); ++v) {
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = v ? 4 : 3, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pcr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &fr_layout_[v]), "vkCreatePipelineLayout(forest)");
        fr_pipe_[v] = fr_make_pipeline(fr_layout_[v], v ? shader(k_forest_sh_vert_spv, sizeof k_forest_sh_vert_spv) : shader(k_forest_vert_spv, sizeof k_forest_vert_spv),
                                       v ? shader(k_forest_sh_frag_spv, sizeof k_forest_sh_frag_spv) : shader(k_forest_frag_spv, sizeof k_forest_frag_spv), false);
    }
    if (fr_cast_on_) {
        const VkPushConstantRange cr{VK_SHADER_STAGE_VERTEX_BIT, 0, 48};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1, pl.pSetLayouts = &fr_dsl_, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &cr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &fr_cast_layout_), "vkCreatePipelineLayout(forest cast)");
        fr_cast_pipe_ = fr_make_pipeline(fr_cast_layout_, shader(k_forest_cast_vert_spv, sizeof k_forest_cast_vert_spv), VK_NULL_HANDLE, true);
    }
    if (far_qp_) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 4;
        if (vkCreateQueryPool(dev_, &qi, nullptr, &fr_qp_) != VK_SUCCESS) fr_qp_ = VK_NULL_HANDLE;
    }
    fr_on_ = true;
    // the trees themselves are read by a thread of their own and go to the graphics memory a piece per picture (fr_frame): no hitch
    fr_thread_ = std::thread([this] {
        std::FILE *f2 = std::fopen(fr_path_.c_str(), "rb");
        bool good = f2 != nullptr && !test_alloc_fail("forest_read");
        const std::uint64_t total = 8ull * fr_ntree_;
        for (std::uint64_t o = 0; good && o < total && !fr_cancel_.load();) {
            if (fr_loaded_.load() != 0) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); continue; }
            const std::uint64_t n = std::min<std::uint64_t>(kFrPiece, total - o);
            good = fr_read_at(f2, fr_tree_off_ + o, fr_stage_ptr_, static_cast<std::size_t>(n));
            if (good) fr_piece_.store(n), fr_loaded_.store(1), o += n;
        }
        if (f2) std::fclose(f2);
        if (!good) fr_loaded_.store(-1);
    });
    std::fprintf(stderr, "[skyo-forest] ON: %llu trees, %zu squares, %.0f MB graphics memory, level %d, sway %d, far %d, floor shade %.2f, cast shadows %d (%s)\n", static_cast<unsigned long long>(fr_ntree_), fr_cells_.size(), fr_vram_ / 1048576.0, fr_level_, fr_sway_ ? 1 : 0, fr_far_ ? 1 : 0, static_cast<double>(fr_floor_), fr_cast_on_ ? 1 : 0, fr_path_.c_str());
}

std::uint32_t fr_ring_check() {   // build_forest.py's Ring.check of the far land file: the sum of its L0 index counts
    std::FILE *f = std::fopen(far_file_path().c_str(), "rb");
    if (!f) return 0;
    std::uint32_t r = 0;
    std::uint8_t h[32] = {};
    if (fr_read_at(f, 0, h, 32)) {
        const std::uint32_t n = rd32(h + 8), ntex = rd32(h + 12);
        if (n && n <= 2800 && ntex <= 65536) {
            std::vector<std::uint8_t> dir(104ull * n);
            if (fr_read_at(f, 32 + 16ull * ntex, dir.data(), dir.size()))
                for (std::uint32_t i = 0; i < n; ++i) r += rd32(dir.data() + 104ull * i + 24);   // the L0 index counts
        }
    }
    std::fclose(f);
    return r;
}

std::uint64_t fr_create_atlas(const std::vector<std::vector<std::uint8_t>> &lv, std::uint32_t size) {
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = VK_FORMAT_R8G8B8A8_UNORM, ci.extent = {size, size, 1}, ci.mipLevels = static_cast<std::uint32_t>(lv.size()), ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.tiling = VK_IMAGE_TILING_OPTIMAL, ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (test_alloc_fail("forest_atlas") || vkCreateImage(dev_, &ci, nullptr, &fr_atlas_) != VK_SUCCESS) { fr_atlas_ = VK_NULL_HANDLE; return 0; }
    VkMemoryRequirements rq;
    vkGetImageMemoryRequirements(dev_, fr_atlas_, &rq);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(dev_, &ai, nullptr, &fr_atlas_mem_) != VK_SUCCESS) { fr_atlas_mem_ = VK_NULL_HANDLE; return 0; }
    if (vkBindImageMemory(dev_, fr_atlas_, fr_atlas_mem_, 0) != VK_SUCCESS) return 0;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = fr_atlas_, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = VK_FORMAT_R8G8B8A8_UNORM, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, ci.mipLevels, 0, 1};
    if (vkCreateImageView(dev_, &vi, nullptr, &fr_atlas_view_) != VK_SUCCESS) { fr_atlas_view_ = VK_NULL_HANDLE; return 0; }
    VkBuffer sb = VK_NULL_HANDLE;
    VkDeviceMemory sm = VK_NULL_HANDLE;
    std::uint8_t *sp = nullptr;
    std::uint64_t total = 0;
    for (const auto &l : lv) total += l.size();
    if (!try_buffer(total, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true, sb, sm, reinterpret_cast<void **>(&sp))) return 0;
    VkCommandBuffer c = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = pool_, cai.commandBufferCount = 1;
    vk_check(vkAllocateCommandBuffers(dev_, &cai, &c), "vkAllocateCommandBuffers(forest)");
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vk_check(vkBeginCommandBuffer(c, &bi), "vkBeginCommandBuffer(forest)");
    VkImageMemoryBarrier br{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    br.image = fr_atlas_, br.subresourceRange = vi.subresourceRange, br.srcQueueFamilyIndex = br.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    br.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, br.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, br.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
    std::uint64_t off = 0;
    for (std::uint32_t l = 0; l < lv.size(); ++l) {
        std::memcpy(sp + off, lv[l].data(), lv[l].size());
        VkBufferImageCopy r{};
        r.bufferOffset = off, r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, 1}, r.imageExtent = {size >> l, size >> l, 1};
        vkCmdCopyBufferToImage(c, sb, fr_atlas_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
        off += lv[l].size();
    }
    br.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, br.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, br.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, br.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
    vk_check(vkEndCommandBuffer(c), "vkEndCommandBuffer(forest)");
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount = 1, si.pCommandBuffers = &c;
    vk_check(vkQueueSubmit(queue_, 1, &si, VK_NULL_HANDLE), "vkQueueSubmit(forest)");
    vk_check(vkQueueWaitIdle(queue_), "vkQueueWaitIdle(forest)");
    vkFreeCommandBuffers(dev_, pool_, 1, &c);
    vkDestroyBuffer(dev_, sb, nullptr);
    vkFreeMemory(dev_, sm, nullptr);
    return rq.size;
}

// cast = the sun map pass (depth only, one sample, LESS); else the picture's pass (reversed Z, alpha to coverage)
VkPipeline fr_make_pipeline(VkPipelineLayout layout, VkShaderModule vs, VkShaderModule fs, bool cast) {
    VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
    const VkVertexInputBindingDescription bind{0, 8, VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription at{0, 0, VK_FORMAT_R16G16B16A16_UINT, 0};
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &bind, vin.vertexAttributeDescriptionCount = 1, vin.pVertexAttributeDescriptions = &at;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1, vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = cast ? VK_SAMPLE_COUNT_1_BIT : samples_;
    ms.alphaToCoverageEnable = (!cast && a2c_on_) ? VK_TRUE : VK_FALSE;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = cast ? VK_COMPARE_OP_LESS : VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState cb{};
    cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    bs.attachmentCount = cast ? 0 : 1, bs.pAttachments = &cb;
    const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.stageCount = cast ? 1 : 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
    pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = layout, pi.renderPass = cast ? sh_rp_ : rp_;
    VkPipeline p = VK_NULL_HANDLE;
    skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv_str(cast ? "forest cast" : "forest"), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &p), "vkCreateGraphicsPipelines(forest)"); return 0; });
    return p;
}

void forest_stop() {
    fr_cancel_.store(true);
    if (fr_thread_.joinable()) fr_thread_.join();
}

// once per picture, outside any render pass: the upload, the parameters (wind, level)
void fr_frame() {
    if (!fr_on_) return;
    if (fr_free_in_ >= 0 && fr_free_in_-- == 0) {
        vkDestroyBuffer(dev_, fr_stage_, nullptr);
        vkFreeMemory(dev_, fr_stage_mem_, nullptr);
        fr_stage_ = VK_NULL_HANDLE, fr_stage_mem_ = VK_NULL_HANDLE, fr_stage_ptr_ = nullptr;
    }
    for (int e = 0; e < 2; ++e) if (fr_qp_ && !fr_ts_pending_[e]) vkCmdResetQueryPool(cmd_, fr_qp_, 2 * e, 2);   // B242: before they are written again
    if (!fr_ready_) {
        int state = fr_loaded_.load();
        if (state == -1) {   // (the frame's fence has been waited: nothing on the GPU uses the buffers)
            if (fr_thread_.joinable()) fr_thread_.join();
            free_buffer(fr_stage_, fr_stage_mem_), free_buffer(fr_vb_, fr_vb_mem_);
            fr_stage_ptr_ = nullptr, fr_on_ = false;
            std::fprintf(stderr, "[skyo-forest] %s could not be read: no tree crowns\n", fr_path_.c_str());
            return;
        }
        if (state == 2) fr_loaded_.store(0), state = 0;   // the last piece's copy is done
        if (state != 1) return;
        const std::uint64_t total = 8ull * fr_ntree_, n = fr_piece_.load();
        const VkBufferCopy r{0, fr_copied_, n};
        vkCmdCopyBuffer(cmd_, fr_stage_, fr_vb_, 1, &r);
        fr_copied_ += n;
        fr_loaded_.store(2);
        if (fr_copied_ < total) return;
        if (fr_thread_.joinable()) fr_thread_.join();
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        fr_ready_ = true, fr_free_in_ = 16;
        obj_valid_ = false;   // the objects' sun map is drawn again, now with the trees
        std::fprintf(stderr, "[skyo-forest] all %llu trees in graphics memory\n", static_cast<unsigned long long>(fr_ntree_));
    }
    for (int e = 0; e < 2; ++e) if (fr_qp_ && fr_ts_pending_[e]) {
        std::uint64_t r[2] = {};
        if (vkGetQueryPoolResults(dev_, fr_qp_, 2 * e, 2, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && r[1] >= r[0]) fr_gpu_.add(static_cast<double>(r[1] - r[0]) * far_ts_period_ * 1e-6), fr_ts_pending_[e] = false;
    }
    if (!mesh_) return;
    FrParams &P = *fr_ubo_ptr_;
    const float ld[3][3] = {{0.001f, 300.0f, 1200.0f}, {150.0f, 500.0f, 1600.0f}, {230.0f, 750.0f, 2400.0f}};
    const float th[3][4] = {{800.0f, 1400.0f, 1900.0f, 2500.0f}, {1400.0f, 2200.0f, 3500.0f, 4500.0f}, {2000.0f, 3200.0f, 5200.0f, 6800.0f}};
    const int L = fr_level_ - 1;
    for (int i = 0; i < 3; ++i) P.ld[i] = ld[L][i];
    // B233: crowns to 9 / 12 / 16 km, the last step a 5-triangle cap, then one tree in four widened; thinning starts later
    const float fth[3][4] = {{1000.0f, 1800.0f, 6500.0f, 9000.0f}, {2000.0f, 3000.0f, 9000.0f, 12000.0f}, {3500.0f, 5000.0f, 12000.0f, 16000.0f}};
    const float fx[3][3] = {{1800.0f, 3500.0f, 4500.0f}, {3000.0f, 6000.0f, 7500.0f}, {4500.0f, 8500.0f, 10500.0f}};
    for (int i = 0; i < 4; ++i) P.thin[i] = fr_far_ ? fth[L][i] : th[L][i];
    for (int i = 0; i < 3; ++i) P.farp[i] = fx[L][i];
    P.farp[3] = fr_far_ ? 1.0f : 0.0f;
    P.tune[3] = fr_tint_ ? 1.0f : 0.0f;
    const float wx = skyo::wind::sway_wx().load(), wz = skyo::wind::sway_wz().load(), sp = std::sqrt(wx * wx + wz * wz);
    P.wind[0] = sp > 0.01f ? wx / sp : 1.0f, P.wind[1] = sp > 0.01f ? wz / sp : 0.0f;
    P.wind[2] = fr_sway_ ? std::min(0.35f, 0.012f * sp) : 0.0f;
    P.wind[3] = static_cast<float>(std::fmod(static_cast<double>(mesh_->field), 216000.0) / 59.94);
    P.tune[0] = 0.95f, P.tune[1] = srgb_ ? 1.0f : 0.0f, P.tune[2] = 0.08f;
}

// the share the far land's forest pictures are darkened by under near crowns (far.frag, pc.tint.r); 1 = not a forest picture, or no trees
float fr_floor_of(std::uint32_t tex) const { return fr_ready_ && tex < fr_ftex_.size() && fr_ftex_[tex] ? fr_floor_ : 1.0f; }

// called from record_farland after the far objects, once per eye
void record_forest(const Mesh &ms, const Mat4 &proj, const Mat4 &view, const float (*pl)[4], bool shf) {
    if (!fr_ready_) return;
    const auto t0 = Clock::now();
    const float sc = ms.far_scale;
    FrPC pc{};
    own_view(ms, pc.fog);
    const float olim = pc.fog[2];
    // mesh from a position relative to the game's eye (the far land's matrix with no translation)
    Mat4 M = identity();
    for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
    const Mat4 vm = mul(view, M), vp = mul(proj, vm);
    std::memcpy(pc.vp, vp.m, sizeof pc.vp);
    const FrParams &P = *fr_ubo_ptr_;
    const float reach = std::min(P.thin[3] + 320.0f, olim > 0.0f ? olim : 1e9f), w = P.tune[2];
    const double E[3] = {ms.far_eye[0], ms.far_eye[1], ms.far_eye[2]};
    auto outside = [&](float cx, float cy, float cz, float rad) {   // sphere (relative to the eye, game metres) against the four side planes
        float ec[3];
        for (int k = 0; k < 3; ++k) ec[k] = vm.m[12 + k] + vm.m[0 + k] * cx + vm.m[4 + k] * cy + vm.m[8 + k] * cz;
        for (int p = 0; p < 4; ++p) if (pl[p][0] * ec[0] + pl[p][1] * ec[1] + pl[p][2] * ec[2] + pl[p][3] < -rad * sc) return true;
        return false;
    };
    struct Vis { float dmin, dmax, ox, oz; std::uint32_t c; };
    static std::vector<Vis> vis;
    vis.clear();
    auto near_far = [&](float x0, float z0, float size, float ymin, float ymax, float &dmin, float &dmax) {
        const double ax = std::max({x0 - E[0], 0.0, E[0] - x0 - size}), az = std::max({z0 - E[2], 0.0, E[2] - z0 - size}), ay = std::max({ymin - E[1], 0.0, E[1] - ymax});
        dmin = static_cast<float>(std::sqrt(ax * ax + ay * ay + az * az));
        const double bx = std::max(std::fabs(x0 - E[0]), std::fabs(x0 + size - E[0])), bz = std::max(std::fabs(z0 - E[2]), std::fabs(z0 + size - E[2])), by = std::max(std::fabs(ymin - E[1]), std::fabs(ymax - E[1]));
        dmax = static_cast<float>(std::sqrt(bx * bx + by * by + bz * bz));
    };
    for (const FrChunk &C : fr_chunks_) {
        float d0, d1;
        near_far(C.x0, C.z0, 4000.0f, C.ymin, C.ymax, d0, d1);
        if (d0 > reach) continue;
        const float hy = 0.5f * (C.ymax - C.ymin);
        if (outside(static_cast<float>(C.x0 + 2000.0 - E[0]), static_cast<float>(C.ymin + hy - E[1]), static_cast<float>(C.z0 + 2000.0 - E[2]), 2850.0f + hy)) continue;
        for (std::uint32_t i = C.first; i < C.first + C.count; ++i) {
            const FrCell &c = fr_cells_[i];
            near_far(c.x0, c.z0, 250.0f, c.ymin, c.ymax, d0, d1);
            if (d0 > reach) continue;
            const float h2 = 0.5f * (c.ymax - c.ymin);
            const float ox = static_cast<float>(c.x0 - E[0]), oz = static_cast<float>(c.z0 - E[2]);
            if (outside(ox + 125.0f, static_cast<float>(c.ymin + h2 - E[1]), oz + 125.0f, 200.0f + h2)) continue;
            vis.push_back({d0, d1, ox, oz, i});
        }
    }
    std::sort(vis.begin(), vis.end(), [](const Vis &a, const Vis &b) { return a.dmin < b.dmin; });   // near first: the depth test saves the far leaves
    const int v = shf && fr_pipe_[1] ? 1 : 0;
    if (fr_qp_ && !fr_ts_pending_[fr_eye_]) { vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, fr_qp_, 2 * fr_eye_); }
    vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fr_pipe_[v]);
    const VkDescriptorSet sets[4] = {fr_set_, smp_sets_[4], far_ubo_set_, sh_set_};
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fr_layout_[v], 0, v ? 4 : 3, sets, 0, nullptr);
    const VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd_, 0, 1, &fr_vb_, &zero);
    std::uint32_t draws = 0;
    std::uint64_t trees = 0, tris = 0;
    for (const Vis &s : vis) {
        const FrCell &c = fr_cells_[s.c];
        const bool fwd = P.farp[3] > 0.0f;
        const std::uint32_t quarter = c.n0 ? std::max<std::uint32_t>(1u, c.n0 / 4u) : 0u;
        const std::uint32_t count = fwd && s.dmin * 1.0f > P.farp[2] + 800.0f ? quarter : s.dmin > P.thin[1] + 260.0f ? c.n0 : c.count;
        if (!count) continue;
        pc.org[0] = s.ox, pc.org[1] = static_cast<float>(-E[1]), pc.org[2] = s.oz;
        for (std::uint32_t l = fr_level_ == 1 ? 1u : 0u; l < (fwd ? 5u : 4u); ++l) {
            const float lo = l == 0 ? 0.0f : l == 4 ? P.farp[0] : P.ld[l - 1], hi = l == 4 ? 1e9f : l == 3 ? (fwd ? P.farp[0] : 1e9f) : P.ld[l];
            if (s.dmax * 1.12f + 4.0f < lo * (1.0f - w) || s.dmin * 0.88f - 4.0f > hi * (1.0f + w)) continue;
            pc.draw[0] = l, pc.draw[1] = fr_nvert_[l], pc.draw[2] = c.first + c.n0, pc.draw[3] = c.first + quarter;
            vkCmdPushConstants(cmd_, fr_layout_[v], VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, fr_nvert_[l], count, 0, c.first);
            ++draws, tris += static_cast<std::uint64_t>(fr_nvert_[l] / 3) * count;
        }
        trees += count;
    }
    if (fr_qp_ && !fr_ts_pending_[fr_eye_]) { vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, fr_qp_, 2 * fr_eye_ + 1); fr_ts_pending_[fr_eye_] = true; }
    fr_st_cells_ = static_cast<std::uint32_t>(vis.size()), fr_st_draws_ = draws, fr_st_trees_ = trees, fr_st_tris_ = tris;
    fr_cpu_.add(ms_between(t0, Clock::now()));
    if (++fr_frames_ % 600 == 1) std::fprintf(stderr, "[skyo-forest] field %llu: %u squares in view, %llu trees, up to %.2f M triangles sent, %u draws | GPU ms mean %.2f max %.2f (%zu), CPU ms mean %.3f max %.3f\n", static_cast<unsigned long long>(ms.field), fr_st_cells_, static_cast<unsigned long long>(fr_st_trees_), fr_st_tris_ * 1e-6, fr_st_draws_, fr_gpu_.mean(), fr_gpu_.max(), fr_gpu_.v.size(), fr_cpu_.mean(), fr_cpu_.max());
}

// sh_obj_frame (the objects' sun map): the height range of the trees round the eye, so that the map's box holds them
void fr_extent(const double E[3], double reach, double &dlo, double &dhi, double &ylo, double &yhi, double &ysum, std::size_t &n) {
    if (!fr_ready_ || !fr_cast_on_) return;
    for (const FrChunk &C : fr_chunks_) {
        if (std::fabs(C.x0 + 2000.0 - E[0]) > reach + 2000.0 || std::fabs(C.z0 + 2000.0 - E[2]) > reach + 2000.0) continue;
        for (std::uint32_t i = C.first; i < C.first + C.count; ++i) {
            const FrCell &c = fr_cells_[i];
            const double hx = c.x0 + 125.0 - E[0], hz = c.z0 + 125.0 - E[2];
            if (hx * hx + hz * hz > reach * reach) continue;
            for (int k = 0; k < 8; ++k) {
                const double p[3] = {c.x0 + (k & 1 ? 250.0 : 0.0), k & 2 ? c.ymax : c.ymin, c.z0 + (k & 4 ? 250.0 : 0.0)};
                const double d = sh_dot(p, sh_fr_.w);
                dlo = std::min(dlo, d), dhi = std::max(dhi, d);
            }
            ylo = std::min<double>(ylo, c.ymin), yhi = std::max<double>(yhi, c.ymax), ysum += c.ymax - 14.0, ++n;
        }
    }
}

// inside sh_obj_frame's render pass: the closed very-far shape of every tree near, the trees that cover (rank 0) further out
void fr_cast(const ShMap &m, const double E[3], double R) {
    if (!fr_ready_ || !fr_cast_on_) return;
    vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fr_cast_pipe_);
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, fr_cast_layout_, 0, 1, &fr_set_, 0, nullptr);
    const VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd_, 0, 1, &fr_vb_, &zero);
    const double iw = 1.0 / (m.dmax - m.dmin);
    for (const FrChunk &C : fr_chunks_) {
        if (std::fabs(C.x0 + 2000.0 - E[0]) > R + 2000.0 || std::fabs(C.z0 + 2000.0 - E[2]) > R + 2000.0) continue;
        for (std::uint32_t i = C.first; i < C.first + C.count; ++i) {
            const FrCell &c = fr_cells_[i];
            const double hx = c.x0 + 125.0 - E[0], hz = c.z0 + 125.0 - E[2], d2 = hx * hx + hz * hz;
            if (d2 > (R + 180.0) * (R + 180.0)) continue;
            const std::uint32_t count = d2 > 1500.0 * 1500.0 ? c.n0 : c.count;
            if (!count) continue;
            const double org[3] = {c.x0, 0.0, c.z0};
            float rows[12];
            for (int k = 0; k < 3; ++k) rows[k] = static_cast<float>(2.0 * sh_fr_.u[k] / m.wu), rows[4 + k] = static_cast<float>(2.0 * sh_fr_.v[k] / m.wb), rows[8 + k] = static_cast<float>(-sh_fr_.w[k] * iw);
            rows[3] = static_cast<float>(2.0 * (sh_dot(org, sh_fr_.u) - m.u0) / m.wu - 1.0), rows[7] = static_cast<float>(2.0 * (sh_dot(org, sh_fr_.v) - m.b0) / m.wb - 1.0), rows[11] = static_cast<float>((m.dmax - sh_dot(org, sh_fr_.w)) * iw);
            vkCmdPushConstants(cmd_, fr_cast_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof rows, rows);
            vkCmdDraw(cmd_, fr_nvert_[3], count, 0, c.first);
        }
    }
}

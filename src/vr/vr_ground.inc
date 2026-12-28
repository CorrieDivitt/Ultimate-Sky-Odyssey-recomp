// B240 (docs\GROUND.md): the renderer's side of the ground up close (included inside class Renderer in vr_render.cpp, after vr_forest.inc).
// Switches: SKYO_VR_GROUND_VARY, SKYO_VR_GROUND_DETAIL, SKYO_VR_VALLEY_SHADE: strength 0..2, default 1, 0 = off. Data (tools\farland\build_ground.py, beside the far land file
// or in SKYO_VR_GROUND_DIR): ground_tex.bin, ground_detail.bin, valley.bin. Without a file its part is off; the bindings are then filled with 1 x 1 pictures.
struct GrU { float k[4], eye[4], sun[4], map[4], cl[4], lt[3][4], org[8][4]; };
float gr_cliff_[3] = {0.0f, 0.0f, 1.0f};   // B277: SKYO_VR_CLIFF_VARY, SKYO_VR_CLIFF_RELIEF, SKYO_VR_CLIFF_STRENGTH (0 off, 1 subtle, 2 strong)
VkBuffer gr_ubo_ = VK_NULL_HANDLE, gr_stage_[2] = {};
VkDeviceMemory gr_ubo_mem_ = VK_NULL_HANDLE, gr_stage_mem_[2] = {}, gr_mem_[2] = {};
VkImage gr_img_[2] = {};   // 0: detail (array, mips), 1: valleys
VkImageView gr_view_[2] = {};
VkSampler gr_samp_[2] = {};
GrU *gr_ptr_ = nullptr;
std::vector<std::uint8_t> gr_tex_code_;
float gr_k_[3] = {0.0f, 0.0f, 0.0f};
std::uint32_t gr_dw_ = 1, gr_dn_ = 1, gr_dmips_ = 1, gr_vw_ = 1, gr_vh_ = 1, gr_vcell_ = 50;
bool gr_uploaded_ = false, gr_logged_ = false;

// pc.tint.b of a textured land group: -(1 + kind + 8 * may_vary); 1 (as before) without the list. wrap: a clamped picture is never sampled irregularly
float gr_code_of(std::uint32_t tex, std::uint32_t wrap) const {
    if (tex >= gr_tex_code_.size() || (gr_k_[0] <= 0.0f && gr_k_[1] <= 0.0f && gr_cliff_[0] <= 0.0f && gr_cliff_[1] <= 0.0f)) return 1.0f;
    int c = gr_tex_code_[tex];
    if (wrap & 3u) c &= ~8;
    const int axis = (c >> 4) & 3;   // B277: never shifted along a clamped side (wrap bit 0 = u, bit 1 = v)
    if ((axis == 1 && (wrap & 1u)) || (axis == 2 && (wrap & 2u))) c &= ~0x30;
    return -static_cast<float>(1 + c);
}

// Nothing here may end the renderer when video memory is short (vk_check throws): these report failure, create_ground then leaves only the ground off.
// Device-local memory first, else any type the object takes (the 1 x 1 pictures of the switched-off ground then still have a place).
bool gr_alloc(const VkMemoryRequirements &rq, VkMemoryPropertyFlags want, bool any, VkDeviceMemory &mem) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(gpu_, &mp);
    for (int pass = 0; pass < (any ? 2 : 1); ++pass)
        for (std::uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            const bool fits = (mp.memoryTypes[i].propertyFlags & want) == want;
            if (!(rq.memoryTypeBits & (1u << i)) || fits != (pass == 0)) continue;
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = rq.size, ai.memoryTypeIndex = i;
            if (vkAllocateMemory(dev_, &ai, nullptr, &mem) == VK_SUCCESS) return true;
            mem = VK_NULL_HANDLE;
        }
    return false;
}

bool gr_make_image(int i, std::uint32_t w, std::uint32_t h, VkFormat fmt, std::uint32_t mips, std::uint32_t layers, VkImageViewType type, bool any) {
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D, ci.format = fmt, ci.extent = {w, h, 1}, ci.mipLevels = mips, ci.arrayLayers = layers;
    ci.samples = VK_SAMPLE_COUNT_1_BIT, ci.tiling = VK_IMAGE_TILING_OPTIMAL, ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (vkCreateImage(dev_, &ci, nullptr, &gr_img_[i]) != VK_SUCCESS) { gr_img_[i] = VK_NULL_HANDLE; return false; }
    VkMemoryRequirements rq;
    vkGetImageMemoryRequirements(dev_, gr_img_[i], &rq);
    if (!gr_alloc(rq, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, any, gr_mem_[i]) || vkBindImageMemory(dev_, gr_img_[i], gr_mem_[i], 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = gr_img_[i], vi.viewType = type, vi.format = fmt, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers};
    if (vkCreateImageView(dev_, &vi, nullptr, &gr_view_[i]) != VK_SUCCESS) { gr_view_[i] = VK_NULL_HANDLE; return false; }
    return true;
}

bool gr_make_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer &buf, VkDeviceMemory &mem, void **map) {
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size, bi.usage = usage;
    if (vkCreateBuffer(dev_, &bi, nullptr, &buf) != VK_SUCCESS) { buf = VK_NULL_HANDLE; return false; }
    VkMemoryRequirements rq;
    vkGetBufferMemoryRequirements(dev_, buf, &rq);
    return gr_alloc(rq, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, false, mem) && vkBindBufferMemory(dev_, buf, mem, 0) == VK_SUCCESS && vkMapMemory(dev_, mem, 0, size, 0, map) == VK_SUCCESS;
}

void gr_free() {   // pictures, staging and samplers (all the calls take a null handle)
    for (int i = 0; i < 2; ++i) {
        vkDestroyImageView(dev_, gr_view_[i], nullptr), vkDestroyImage(dev_, gr_img_[i], nullptr), vkFreeMemory(dev_, gr_mem_[i], nullptr);
        vkDestroyBuffer(dev_, gr_stage_[i], nullptr), vkFreeMemory(dev_, gr_stage_mem_[i], nullptr), vkDestroySampler(dev_, gr_samp_[i], nullptr);
        gr_view_[i] = VK_NULL_HANDLE, gr_img_[i] = VK_NULL_HANDLE, gr_mem_[i] = VK_NULL_HANDLE, gr_stage_[i] = VK_NULL_HANDLE, gr_stage_mem_[i] = VK_NULL_HANDLE, gr_samp_[i] = VK_NULL_HANDLE;
    }
}

// the two pictures, their staging copies and samplers; false = something did not fit (the caller frees)
bool gr_make_all(const std::vector<std::uint8_t> &det, const std::vector<std::uint8_t> &val, bool any) {
    if (!gr_make_image(0, gr_dw_, gr_dw_, VK_FORMAT_R8G8B8A8_UNORM, gr_dmips_, gr_dn_, VK_IMAGE_VIEW_TYPE_2D_ARRAY, any) || !gr_make_image(1, gr_vw_, gr_vh_, VK_FORMAT_R8G8_UNORM, 1, 1, VK_IMAGE_VIEW_TYPE_2D, any)) return false;
    // the mip levels of the detail (box filter), all layers of a level after each other
    std::vector<std::uint8_t> all = det, prev = det;
    for (std::uint32_t l = 1, w = gr_dw_; l < gr_dmips_; ++l, w /= 2) {
        const std::uint32_t nw = w / 2;
        std::vector<std::uint8_t> d(4ull * nw * nw * gr_dn_);
        for (std::uint32_t a = 0; a < gr_dn_; ++a)
            for (std::uint32_t y = 0; y < nw; ++y)
                for (std::uint32_t x = 0; x < nw; ++x)
                    for (int c = 0; c < 4; ++c) {
                        const std::uint8_t *s = prev.data() + 4ull * w * w * a + 4ull * (2 * y * w + 2 * x) + c;
                        d[4ull * nw * nw * a + 4ull * (y * nw + x) + c] = static_cast<std::uint8_t>((s[0] + s[4] + s[4ull * w] + s[4ull * w + 4] + 2) / 4);
                    }
        all.insert(all.end(), d.begin(), d.end());
        prev.swap(d);
    }
    const std::vector<std::uint8_t> *src[2] = {&all, &val};
    for (int i = 0; i < 2; ++i) {
        void *mp = nullptr;
        if (!gr_make_buffer(src[i]->size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, gr_stage_[i], gr_stage_mem_[i], &mp)) return false;
        std::memcpy(mp, src[i]->data(), src[i]->size());
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = si.minFilter = VK_FILTER_LINEAR, si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        si.addressModeU = si.addressModeV = si.addressModeW = i ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
        si.maxLod = i ? 0.0f : 16.0f;
        si.anisotropyEnable = !i && aniso_ && aniso_used_ >= 2.0f ? VK_TRUE : VK_FALSE, si.maxAnisotropy = std::max(1.0f, aniso_used_);
        if (vkCreateSampler(dev_, &si, nullptr, &gr_samp_[i]) != VK_SUCCESS) { gr_samp_[i] = VK_NULL_HANDLE; return false; }
    }
    return true;
}

void create_ground() {   // after create_farland and the sampler sets; ALWAYS writes bindings 6..8 (the shaders declare them)
    std::string dir;
    if (const char *p = env("SKYO_VR_GROUND_DIR")) dir = std::string(p) + "/";
    else { const std::string fp = far_file_path(); const std::size_t k = fp.find_last_of("/\\"); dir = k == std::string::npos ? std::string() : fp.substr(0, k + 1); }
    const char *names[3] = {"SKYO_VR_GROUND_VARY", "SKYO_VR_GROUND_DETAIL", "SKYO_VR_VALLEY_SHADE"};
    for (int i = 0; i < 3; ++i) gr_k_[i] = far_ready_ && land_own_requested() ? static_cast<float>(std::min(2.0, std::max(0.0, env_num(names[i], 1.0)))) : 0.0f;
    const bool cl_ok = far_ready_ && land_own_requested();   // B277
    gr_cliff_[0] = cl_ok && env_num("SKYO_VR_CLIFF_VARY", 1.0) > 0.0 ? 1.0f : 0.0f;
    gr_cliff_[1] = cl_ok ? static_cast<float>(std::min(1.5, std::max(0.0, env_num("SKYO_VR_CLIFF_RELIEF", 1.0)))) : 0.0f;
    gr_cliff_[2] = static_cast<float>(std::min(2.0, std::max(0.0, std::floor(env_num("SKYO_VR_CLIFF_STRENGTH", 2.0) + 0.5))));   // 0 = off: the pictures stay loaded, so the menu can turn it on
    auto load = [&](const char *name, const char *magic, std::uint32_t (&h)[5], std::vector<std::uint8_t> &d, auto size_of) {
        std::FILE *f = std::fopen((dir + name).c_str(), "rb");
        bool ok = f && fr_read_at(f, 0, h, 20) && !std::memcmp(h, magic, 4) && h[1] == 1;
        const std::uint64_t n = ok ? size_of(h) : 0;
        ok = ok && n && n < (64ull << 20);
        if (ok) d.resize(n), ok = fr_read_at(f, 20, d.data(), d.size());
        if (f) std::fclose(f);
        if (!ok) std::fprintf(stderr, "[skyo-ground] %s%s missing or wrong (tools\\farland\\build_ground.py)\n", dir.c_str(), name);
        return ok;
    };
    std::uint32_t h[5] = {};
    std::vector<std::uint8_t> det, val;
    // ground_tex.bin: 'SKGT', u32 1, u32 n, u32 ring check, u32 0, n bytes
    if ((gr_k_[0] > 0.0f || gr_k_[1] > 0.0f || gr_cliff_[0] > 0.0f || gr_cliff_[1] > 0.0f) && load("ground_tex.bin", "SKGT", h, gr_tex_code_, [](const std::uint32_t *x) { return static_cast<std::uint64_t>(x[2]); }) && h[3] != fr_ring_check()) {
        std::fprintf(stderr, "[skyo-ground] ground_tex.bin is of another far land file: no irregular sampling, no detail\n");
        gr_tex_code_.clear();
    }
    if (gr_tex_code_.empty()) gr_k_[0] = gr_k_[1] = gr_cliff_[0] = gr_cliff_[1] = 0.0f;
    // ground_detail.bin: 'SKGM', u32 1, u32 size, u32 layers, u32 0, RGBA8 layers. B277: layers 4 and 5 = the rock wall (an older file has 3: no cliff relief)
    if ((gr_k_[1] > 0.0f || gr_cliff_[1] > 0.0f) && load("ground_detail.bin", "SKGM", h, det, [](const std::uint32_t *x) { return x[2] == 512 && (x[3] == 3 || x[3] == 5) ? 4ull * 512 * 512 * x[3] : 0ull; })) {
        gr_dw_ = 512, gr_dn_ = h[3], gr_dmips_ = 10;
        if (gr_dn_ < 5) gr_cliff_[1] = 0.0f;
    } else gr_k_[1] = gr_cliff_[1] = 0.0f, det.assign(12, 128), gr_dw_ = 1, gr_dn_ = 3, gr_dmips_ = 1;
    // valley.bin: 'SKVL', u32 1, u32 cell, u32 width, u32 height, RG8
    if (gr_k_[2] > 0.0f && load("valley.bin", "SKVL", h, val, [](const std::uint32_t *x) { return x[3] <= 8192 && x[4] <= 8192 ? 2ull * x[3] * x[4] : 0ull; })) gr_vcell_ = h[2], gr_vw_ = h[3], gr_vh_ = h[4];
    else gr_k_[2] = 0.0f, val = {128, 0}, gr_vw_ = gr_vh_ = 1;

    // SKYO_VR_GROUND_TEST_NOMEM=1: test aid, behave as if the pictures did not fit
    if (env_num("SKYO_VR_GROUND_TEST_NOMEM", 0.0) != 0.0 || !gr_make_all(det, val, false)) {
        gr_free();
        std::fprintf(stderr, "[skyo-ground] not enough video memory for the detail pictures and the valley map: the ground up close stays off, the rest of the picture is unchanged\n");
        gr_k_[0] = gr_k_[1] = gr_k_[2] = gr_cliff_[0] = gr_cliff_[1] = 0.0f;
        gr_dw_ = gr_vw_ = gr_vh_ = 1, gr_dn_ = 3, gr_dmips_ = 1;
        vk_check(gr_make_all(std::vector<std::uint8_t>(12, 128), {128, 0}, true) ? VK_SUCCESS : VK_ERROR_OUT_OF_DEVICE_MEMORY, "1 x 1 pictures of the switched-off ground");
    }
    void *mp = nullptr;
    make_buffer(sizeof(GrU), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, gr_ubo_, gr_ubo_mem_, &mp);
    gr_ptr_ = static_cast<GrU *>(mp);
    std::memset(gr_ptr_, 0, sizeof(GrU));
    const VkDescriptorImageInfo di{gr_samp_[0], gr_view_[0], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, vi{gr_samp_[1], gr_view_[1], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const VkDescriptorBufferInfo bi{gr_ubo_, 0, sizeof(GrU)};
    for (int s = 0; s < 8; ++s) {
        VkWriteDescriptorSet w[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        for (int i = 0; i < 3; ++i) w[i].dstSet = smp_sets_[s], w[i].dstBinding = 6 + i, w[i].descriptorCount = 1;
        w[0].descriptorType = w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[0].pImageInfo = &di, w[1].pImageInfo = &vi;
        w[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[2].pBufferInfo = &bi;
        vkUpdateDescriptorSets(dev_, 3, w, 0, nullptr);
    }
    std::fprintf(stderr, "[skyo-cliff] %s: strips %.0f (SKYO_VR_CLIFF_VARY) | relief %.2f (SKYO_VR_CLIFF_RELIEF) | strength %.0f (SKYO_VR_CLIFF_STRENGTH, 0 off 1 subtle 2 strong)\n", (gr_cliff_[0] > 0.0f || gr_cliff_[1] > 0.0f) && gr_cliff_[2] > 0.5f ? "ON" : "off", gr_cliff_[0], gr_cliff_[1], gr_cliff_[2]);
    std::fprintf(stderr, "[skyo-ground] %s: vary %.2f (SKYO_VR_GROUND_VARY) | detail %.2f (SKYO_VR_GROUND_DETAIL) | valleys %.2f (SKYO_VR_VALLEY_SHADE) | %zu textures listed, valley map %u x %u\n",
                 gr_k_[0] > 0.0f || gr_k_[1] > 0.0f || gr_k_[2] > 0.0f ? "ON" : "off", gr_k_[0], gr_k_[1], gr_k_[2], gr_tex_code_.size(), gr_vw_, gr_vh_);
}

// once per frame, outside any render pass: the first time the two uploads, then the parameters (one for both eyes)
void ground_frame() {
    if (!gr_ptr_) return;
    if (!gr_uploaded_) {
        gr_uploaded_ = true;
        for (int i = 0; i < 2; ++i) {
            const std::uint32_t mips = i ? 1u : gr_dmips_, layers = i ? 1u : gr_dn_;
            VkImageMemoryBarrier br{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            br.image = gr_img_[i], br.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, mips, 0, layers}, br.srcQueueFamilyIndex = br.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            br.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, br.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, br.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
            std::uint64_t off = 0;
            for (std::uint32_t l = 0; l < mips; ++l) {
                const std::uint32_t w = i ? gr_vw_ : std::max(1u, gr_dw_ >> l), hh = i ? gr_vh_ : w;
                VkBufferImageCopy r{};
                r.bufferOffset = off, r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, l, 0, layers}, r.imageExtent = {w, hh, 1};
                vkCmdCopyBufferToImage(cmd_, gr_stage_[i], gr_img_[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
                off += static_cast<std::uint64_t>(i ? 2 : 4) * w * hh * layers;
            }
            br.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, br.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, br.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, br.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &br);
        }
    }
    GrU &U = *gr_ptr_;
    const bool world = mesh_ && !stale_ && mesh_->far_valid && !br_on_;   // without the far land's camera frame nothing of this is drawn
    for (int i = 0; i < 3; ++i) U.k[i] = world ? gr_k_[i] : 0.0f;
    const int cl_menu = skyo::cliff::g_level.load();   // B277: PC OPTIONS, applies at once
    const float cl_level = cl_menu < 0 ? gr_cliff_[2] : static_cast<float>(cl_menu);
    const bool cl_on = world && cl_level > 0.5f;
    U.cl[0] = cl_on ? gr_cliff_[0] : 0.0f, U.cl[1] = cl_on ? gr_cliff_[1] : 0.0f, U.cl[2] = cl_level;
    U.map[0] = 1.0f / (static_cast<float>(gr_vcell_) * gr_vw_), U.map[1] = 1.0f / (static_cast<float>(gr_vcell_) * gr_vh_);
    if (!world) return;
    const double *e = mesh_->far_eye;   // game world metres, y down
    for (int i = 0; i < 3; ++i) U.eye[i] = static_cast<float>(e[i]);
    const float *fl = mesh_->far_light;   // light 0 = to the sun
    const float s[3] = {fl[0], fl[4], fl[8]};
    const float len = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
    const float el = len > 1e-3f ? -s[1] / len : 0.0f;
    for (int i = 0; i < 3; ++i) U.sun[i] = len > 1e-3f ? s[i] / len : (i == 1 ? -1.0f : 0.0f);
    U.sun[3] = std::min(1.0f, std::max(0.0f, (el - 0.05f) / 0.2f));
    const double tile[3] = {4.5, 17.0, 4.0}, big[3] = {7.3, 5.3, 5.3};   // the same numbers as gr_detail
    for (int l = 0; l < 3; ++l)
        for (int b = 0; b < 2; ++b) {
            const double t = b ? tile[l] * big[l] : tile[l];
            const double o[3] = {b ? 0.8 * e[0] - 0.6 * e[2] : e[0], e[1], b ? 0.6 * e[0] + 0.8 * e[2] : e[2]};
            for (int i = 0; i < 3; ++i) U.org[l * 2 + b][i] = static_cast<float>(o[i] / t - std::floor(o[i] / t));
        }
    {   // B277: the game's three lights as the land is lit with them (far_light: columns = lights; rows 3..5 colours, 6 ambient)
        auto lum = [&](int at) { return (0.3f * fl[at] + 0.59f * fl[at + 1] + 0.11f * fl[at + 2]); };
        for (int k = 0; k < 3; ++k) {
            const float d[3] = {fl[k], fl[4 + k], fl[8 + k]};
            const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            for (int i = 0; i < 3; ++i) U.lt[k][i] = n > 1e-3f ? d[i] / n : 0.0f;
            U.lt[k][3] = n > 1e-3f ? std::max(0.0f, lum(12 + 4 * k)) * n : 0.0f;
        }
        U.cl[3] = std::max(0.0f, lum(24));
    }
    for (int b = 0; b < 2; ++b) {   // B277: the rock-wall pictures, 163 m and 23 m
        const double t = b ? 23.0 : 163.0;
        for (int i = 0; i < 3; ++i) U.org[6 + b][i] = static_cast<float>(e[i] / t - std::floor(e[i] / t));
    }
    if (!gr_logged_) gr_logged_ = true, std::fprintf(stderr, "[skyo-ground] drawn from field %llu (eye %.0f, %.0f, %.0f; sun bumps %.2f)\n", static_cast<unsigned long long>(mesh_->field), e[0], e[1], e[2], U.sun[3]);
}

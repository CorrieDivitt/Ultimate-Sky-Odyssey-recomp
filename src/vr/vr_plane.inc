// B241 (docs\PLANE.md): the player's plane, the renderer half. Members of the renderer class (vr_render.cpp includes this inside it, beside vr_sky.inc). Own code.
skyo::plane::Painter plane_painter_;
std::unordered_map<std::uint64_t, VkDescriptorSet> plane_tex_;   // the game's texture hash -> the set of its sharp copy, once resident (the copy itself lives in tex_, so that the shutdown frees it)
VkDescriptorSetLayout plane_dsl_ = VK_NULL_HANDLE;
VkDescriptorPool plane_pool_ = VK_NULL_HANDLE;
VkDescriptorSet plane_set_ = VK_NULL_HANDLE;
VkBuffer plane_ubo_ = VK_NULL_HANDLE;
VkDeviceMemory plane_mem_ = VK_NULL_HANDLE;
skyo::plane::Block *plane_ptr_ = nullptr;
VkPipelineLayout plane_layout_ = VK_NULL_HANDLE, plane_sh_layout_ = VK_NULL_HANDLE;
VkShaderModule plane_vs_ = VK_NULL_HANDLE, plane_fs_ = VK_NULL_HANDLE, plane_sh_vs_ = VK_NULL_HANDLE, plane_sh_fs_ = VK_NULL_HANDLE;
bool plane_said_ = false;
// A refused allocation (short video memory) must not end the renderer: only that half of the feature goes off, with one line, and the game's paint / light stay.
bool plane_no_paint_ = false, plane_no_light_ = false;
void plane_fail(bool &off, const char *half, const char *why) {
    if (!off) std::fprintf(stderr, "[skyo-plane] %s OFF for this run, the game's own is kept: %s\n", half, why);
    off = true;
}

VkPipelineLayout plane_make_layout(bool sh) {
    VkDescriptorSetLayout sl[4] = {set_tex_, set_smp_, sh ? sh_dsl_ : plane_dsl_, plane_dsl_};
    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = sh ? 4 : 3, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
    VkPipelineLayout out = VK_NULL_HANDLE;
    vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &out), "vkCreatePipelineLayout(plane)");
    return out;
}
void plane_init() {
    make_buffer(sizeof(skyo::plane::Block), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, plane_ubo_, plane_mem_, reinterpret_cast<void **>(&plane_ptr_));
    const VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 1, li.pBindings = &b;
    vk_check(vkCreateDescriptorSetLayout(dev_, &li, nullptr, &plane_dsl_), "vkCreateDescriptorSetLayout(plane)");
    const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 1, pi.poolSizeCount = 1, pi.pPoolSizes = &ps;
    vk_check(vkCreateDescriptorPool(dev_, &pi, nullptr, &plane_pool_), "vkCreateDescriptorPool(plane)");
    VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    a.descriptorPool = plane_pool_, a.descriptorSetCount = 1, a.pSetLayouts = &plane_dsl_;
    vk_check(vkAllocateDescriptorSets(dev_, &a, &plane_set_), "vkAllocateDescriptorSets(plane)");
    const VkDescriptorBufferInfo bi{plane_ubo_, 0, sizeof(skyo::plane::Block)};
    VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
    w.dstSet = plane_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w.pBufferInfo = &bi;
    vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
    auto mod = [&](const std::uint32_t *code, std::size_t bytes) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = bytes, ci.pCode = code;
        VkShaderModule m = VK_NULL_HANDLE;
        vk_check(vkCreateShaderModule(dev_, &ci, nullptr, &m), "vkCreateShaderModule(plane)");
        return m;
    };
    plane_vs_ = mod(k_plane_vert_spv, sizeof k_plane_vert_spv), plane_fs_ = mod(k_plane_frag_spv, sizeof k_plane_frag_spv);
    plane_sh_vs_ = mod(k_plane_sh_vert_spv, sizeof k_plane_sh_vert_spv), plane_sh_fs_ = mod(k_plane_sh_frag_spv, sizeof k_plane_sh_frag_spv);
    plane_layout_ = plane_make_layout(false);
}
// once per frame, while the commands are recorded (beside movie_step): upload a finished paint; write the light's numbers
void plane_step(VkDeviceSize &used) {
    if (!plane_said_) plane_said_ = true, std::fprintf(stderr, "[skyo-plane] SKYO_VR_PLANE_PAINT %.2f | SKYO_VR_PLANE_LIGHT %.2f\n", static_cast<double>(skyo::plane::paint()), static_cast<double>(skyo::plane::light()));
    skyo::plane::Painter::Done d;
    while (!plane_no_paint_ && plane_painter_.take(d)) {
        PendingTexture t{d.hash ^ 0x504C414E45000000ull, d.w, d.h, std::move(d.px)};
        GpuTex gt;
        bool room = false;
        try {
            room = upload_texture(t, used, gt);
        } catch (const std::exception &e) {   // nothing was recorded yet: the allocations come first
            if (gt.view) vkDestroyImageView(dev_, gt.view, nullptr);
            if (gt.image) vkDestroyImage(dev_, gt.image, nullptr);
            plane_fail(plane_no_paint_, "SKYO_VR_PLANE_PAINT", e.what());
            break;
        }
        if (!room) { d.px = std::move(t.px); plane_painter_.give_back(std::move(d)); break; }
        tex_[t.hash] = gt, plane_tex_[d.hash] = gt.set;
        std::fprintf(stderr, "[skyo-plane] paint %016llx 512x256 enlarged in %.0f ms, in use\n", static_cast<unsigned long long>(d.hash), static_cast<double>(d.ms));
    }
    if (skyo::plane::light() <= 0 || plane_no_light_ || !mesh_) return;
    if (!plane_layout_) {
        try { plane_init(); }
        catch (const std::exception &e) { plane_layout_ = VK_NULL_HANDLE; plane_fail(plane_no_light_, "SKYO_VR_PLANE_LIGHT", e.what()); return; }
    }
    skyo::plane::In in{};
    std::memcpy(in.light, mesh_->far_light, sizeof in.light);
    for (int i = 0; i < 9; ++i) in.far_m[i] = static_cast<float>(mesh_->far_m[i]);
    in.sky_on = sky_ptr_ && sky_ptr_->s0[0] > 0.5f;
    if (in.sky_on) {
        const skyo::sky::Block &s = *sky_ptr_;
        for (int j = 0; j < 3; ++j) {
            in.sky_up[j] = s.lut[(skyo::sky::kEl - 1) * skyo::sky::kAz][j];
            float h = 0; for (int i = 0; i < skyo::sky::kAz; ++i) h += s.lut[i][j];
            in.sky_low[j] = h / skyo::sky::kAz;
        }
        in.sun_y = s.sun[1], in.night = s.old[3], in.overcast = s.s0[2];
    }
    skyo::plane::Block b;
    skyo::plane::fill(in, b);
    std::memcpy(plane_ptr_, &b, sizeof b);
}
// a draw of the player's plane (the game blends it, opaque by its alpha; the shader leaves see-through pixels alone) in an outside view (never first person, menus, hangar, or an aircraft our renderer draws its own way)
bool plane_draw(const Draw &d, bool sky) const {
    return d.own == 1 && !sky && !d.key.sky && d.key.blend <= 1 && d.key.color_write && !d.key.alpha_mode && mesh_ && mesh_->flight && mesh_->mode_valid && mesh_->mode != 2 && !mesh_->ufo.valid && mesh_->far_valid;
}
// rebinds everything for the plane's lit draw (its own layout); the caller then pushes the constants and draws. VK_NULL_HANDLE: not available, nothing was bound, draw as before.
VkPipelineLayout plane_bind(std::uint32_t pk, bool shd, VkDescriptorSet tex, std::uint32_t si) {
    if (plane_no_light_ || !plane_layout_) return VK_NULL_HANDLE;
    VkPipeline pipe = VK_NULL_HANDLE;
    try {
        if (shd && !plane_sh_layout_) plane_sh_layout_ = plane_make_layout(true);
        pipe = pipeline_for(pk | (1u << 15));
    } catch (const std::exception &e) {
        plane_fail(plane_no_light_, "SKYO_VR_PLANE_LIGHT", e.what());
        return VK_NULL_HANDLE;
    }
    const VkPipelineLayout l = shd ? plane_sh_layout_ : plane_layout_;
    vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, l, 0, 1, &tex, 0, nullptr);
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, l, 1, 1, &smp_sets_[si], 0, nullptr);
    if (shd) vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, l, 2, 1, &sh_set_, 0, nullptr);
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, l, shd ? 3 : 2, 1, &plane_set_, 0, nullptr);
    return l;
}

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
bool plane_said_ = false, plane_key_was_ = false;
// A refused allocation (short video memory) must not end the renderer: only that half of the feature goes off, with one line, and the game's paint / light stay.
bool plane_no_paint_ = false, plane_no_light_ = false;
void plane_fail(bool &off, const char *half, const char *why) {
    if (!off) std::fprintf(stderr, "[skyo-plane] %s OFF for this run, the game's own is kept: %s\n", half, why);
    off = true;
}

// B244 self-shadow: the player's plane alone, seen from the sun, in a tight map (about 6 mm per texel; it works with the world's object shadows off)
static constexpr std::uint32_t kPlaneMap = 2048;
VkImage plane_map_ = VK_NULL_HANDLE;
VkDeviceMemory plane_map_mem_ = VK_NULL_HANDLE;
VkImageView plane_map_view_ = VK_NULL_HANDLE;
VkSampler plane_map_smp_ = VK_NULL_HANDLE;
VkRenderPass plane_map_rp_ = VK_NULL_HANDLE;
VkFramebuffer plane_map_fb_ = VK_NULL_HANDLE;
VkPipeline plane_cast_ = VK_NULL_HANDLE;
std::uint32_t plane_map_n_ = 0;   // 0 = no map at all; 16 = the stand-in when the real one could not be had (no self-shadows)
float plane_self_ = 0.0f, plane_relief_ = 1.0f;

// the map's image (n x n), or nothing left behind
bool plane_map_image(std::uint32_t n) {
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D, ii.format = VK_FORMAT_D32_SFLOAT, ii.extent = {n, n, 1}, ii.mipLevels = 1, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT, ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    if (vkCreateImage(dev_, &ii, nullptr, &plane_map_) != VK_SUCCESS) return false;
    VkMemoryRequirements rq;
    vkGetImageMemoryRequirements(dev_, plane_map_, &rq);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = rq.size;
    try {
        ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    } catch (const std::exception &) { ai.memoryTypeIndex = 0; }
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    if (vkAllocateMemory(dev_, &ai, nullptr, &plane_map_mem_) == VK_SUCCESS && vkBindImageMemory(dev_, plane_map_, plane_map_mem_, 0) == VK_SUCCESS) {
        vi.image = plane_map_, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = VK_FORMAT_D32_SFLOAT, vi.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        if (vkCreateImageView(dev_, &vi, nullptr, &plane_map_view_) == VK_SUCCESS) {
            fi.renderPass = plane_map_rp_, fi.attachmentCount = 1, fi.pAttachments = &plane_map_view_, fi.width = n, fi.height = n, fi.layers = 1;
            if (vkCreateFramebuffer(dev_, &fi, nullptr, &plane_map_fb_) == VK_SUCCESS) { plane_map_n_ = n; return true; }
            vkDestroyImageView(dev_, plane_map_view_, nullptr), plane_map_view_ = VK_NULL_HANDLE;
        }
    }
    if (plane_map_mem_) vkFreeMemory(dev_, plane_map_mem_, nullptr), plane_map_mem_ = VK_NULL_HANDLE;
    vkDestroyImage(dev_, plane_map_, nullptr), plane_map_ = VK_NULL_HANDLE;
    return false;
}
// render pass, sampler, map (needed by the light shader even with self-shadows off: then 16 x 16, never drawn)
void plane_map_init() {
    VkAttachmentDescription d{};
    d.format = VK_FORMAT_D32_SFLOAT, d.samples = VK_SAMPLE_COUNT_1_BIT, d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    d.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, d.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    d.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED, d.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    const VkAttachmentReference dref{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, sub.pDepthStencilAttachment = &dref;
    VkSubpassDependency dep[2] = {};
    dep[0].srcSubpass = VK_SUBPASS_EXTERNAL, dep[0].dstSubpass = 0, dep[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, dep[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dep[0].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, dep[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
    dep[1].srcSubpass = 0, dep[1].dstSubpass = VK_SUBPASS_EXTERNAL, dep[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, dep[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dep[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
    ri.attachmentCount = 1, ri.pAttachments = &d, ri.subpassCount = 1, ri.pSubpasses = &sub, ri.dependencyCount = 2, ri.pDependencies = dep;
    vk_check(vkCreateRenderPass(dev_, &ri, nullptr, &plane_map_rp_), "vkCreateRenderPass(plane shadow)");
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    VkFormatProperties fp;
    vkGetPhysicalDeviceFormatProperties(gpu_, VK_FORMAT_D32_SFLOAT, &fp);
    si.magFilter = si.minFilter = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST, si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.compareEnable = VK_TRUE, si.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    vk_check(vkCreateSampler(dev_, &si, nullptr, &plane_map_smp_), "vkCreateSampler(plane shadow)");
    plane_self_ = skyo::plane::strength("SKYO_VR_PLANE_SELFSHADOW"), plane_relief_ = skyo::plane::strength("SKYO_VR_PLANE_RELIEF");
    if (!plane_map_image(plane_self_ > 0 ? kPlaneMap : 16)) {
        if (plane_self_ > 0) std::fprintf(stderr, "[skyo-plane] SKYO_VR_PLANE_SELFSHADOW OFF for this run: no memory for its %u x %u map\n", kPlaneMap, kPlaneMap);
        plane_self_ = 0;
        if (!plane_map_image(16)) throw std::runtime_error("plane shadow map");
    }
    std::fprintf(stderr, "[skyo-plane] SKYO_VR_PLANE_SELFSHADOW %.2f (map %u x %u) | SKYO_VR_PLANE_RELIEF %.2f\n", static_cast<double>(plane_self_), plane_map_n_, plane_map_n_, static_cast<double>(plane_relief_));
}
// the caster: the plane's vertices with their alpha, depth only (the plane's own layout: the texture, the sampler, 112 pushed bytes)
void plane_cast_init() {
    auto mod = [&](const std::uint32_t *code, std::size_t bytes) {
        VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        ci.codeSize = bytes, ci.pCode = code;
        VkShaderModule m = VK_NULL_HANDLE;
        vk_check(vkCreateShaderModule(dev_, &ci, nullptr, &m), "vkCreateShaderModule(plane shadow)");
        return m;
    };
    VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = mod(k_plane_cast_vert_spv, sizeof k_plane_cast_vert_spv), st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = mod(k_plane_cast_frag_spv, sizeof k_plane_cast_frag_spv), st[1].pName = "main";
    const VkVertexInputBindingDescription bind{0, static_cast<std::uint32_t>(sizeof(Vertex)), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription at[3] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vertex, x))}, {1, 0, VK_FORMAT_R32G32_SFLOAT, static_cast<std::uint32_t>(offsetof(Vertex, u))},
                                                     {2, 0, VK_FORMAT_R8G8B8A8_UNORM, static_cast<std::uint32_t>(offsetof(Vertex, rgba))}};
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &bind, vin.vertexAttributeDescriptionCount = 3, vin.pVertexAttributeDescriptions = at;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1, vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
    rs.depthBiasEnable = VK_TRUE, rs.depthBiasSlopeFactor = 1.5f, rs.depthBiasConstantFactor = 2.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.stageCount = 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
    pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = plane_layout_, pi.renderPass = plane_map_rp_;
    vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &plane_cast_), "vkCreateGraphicsPipelines(plane shadow)");
    vkDestroyShaderModule(dev_, st[0].module, nullptr), vkDestroyShaderModule(dev_, st[1].module, nullptr);
}
// once per frame outside any render pass (record_eyes): draws the map for the current mesh and writes its matrix
void plane_shadow() {
    if (plane_no_light_ || !plane_layout_ || !plane_map_n_) return;
    skyo::plane::Block &b = *plane_ptr_;
    b.shp[0] = 0.0f, b.shp[1] = 1.0f / static_cast<float>(plane_map_n_), b.shp[2] = 0.0f, b.shp[3] = plane_relief_;
    if (skyo::plane::light() <= 0 || skyo::plane::look() < 2 || !mesh_) return;
    const bool night = b.par[3] > 0.5f;
    const float *sd = night ? b.l0 : b.sunDir;
    const bool wanted = plane_self_ > 0 && plane_map_n_ == kPlaneMap && (night || b.sunDir[3] > 0.0f);   // the box is also the plane's middle for the highlights
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
        for (const Draw &d : mesh_->world)
            if (plane_draw(d, false))
                for (std::uint32_t i = d.first; i < d.first + d.count && i < mesh_->verts.size(); ++i) {
                    const float p[3] = {mesh_->verts[i].x, mesh_->verts[i].y, mesh_->verts[i].z};
                    for (int k = 0; k < 3; ++k) lo[k] = std::fmin(lo[k], p[k]), hi[k] = std::fmax(hi[k], p[k]);
                }
    if (lo[0] <= hi[0])
        for (int k = 0; k < 3; ++k) b.ctr[k] = (lo[k] + hi[k]) * 0.5f;
    const bool draw = wanted && lo[0] <= hi[0];
    float m[16] = {};
    if (draw) {
        const float c[3] = {(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f};
        const float R = std::fmin(30.0f, 0.5f * std::sqrt((hi[0] - lo[0]) * (hi[0] - lo[0]) + (hi[1] - lo[1]) * (hi[1] - lo[1]) + (hi[2] - lo[2]) * (hi[2] - lo[2])) + 0.1f);
        const float z[3] = {sd[0], sd[1], sd[2]}, a[3] = {std::fabs(z[1]) < 0.9f ? 0.0f : 1.0f, std::fabs(z[1]) < 0.9f ? 1.0f : 0.0f, 0.0f};
        float x[3] = {a[1] * z[2] - a[2] * z[1], a[2] * z[0] - a[0] * z[2], a[0] * z[1] - a[1] * z[0]};
        const float xl = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
        for (float &k : x) k /= std::fmax(1e-6f, xl);
        const float y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2], z[0] * x[1] - z[1] * x[0]};
        for (int k = 0; k < 3; ++k) m[k * 4] = x[k] / R, m[k * 4 + 1] = y[k] / R, m[k * 4 + 2] = -z[k] / (2 * R);
        m[12] = -(x[0] * c[0] + x[1] * c[1] + x[2] * c[2]) / R, m[13] = -(y[0] * c[0] + y[1] * c[1] + y[2] * c[2]) / R;
        m[14] = 0.5f + (z[0] * c[0] + z[1] * c[1] + z[2] * c[2]) / (2 * R), m[15] = 1.0f;
        std::memcpy(b.sm, m, sizeof m);
        b.shp[0] = std::fmin(1.0f, plane_self_), b.shp[2] = 0.03f / (2 * R);
        if (night && b.up[3] > 0.0f) b.shp[0] *= 0.45f * b.up[3];   // B246: the moon's self-shadow is weak
    }
    if (!plane_cast_) {
        try { plane_cast_init(); }
        catch (const std::exception &e) { plane_self_ = 0, b.shp[0] = 0; std::fprintf(stderr, "[skyo-plane] SKYO_VR_PLANE_SELFSHADOW OFF for this run: %s\n", e.what()); return; }
    }
    // always run the pass (also with nothing to draw): it leaves the map in the layout the light shader expects
    VkClearValue cv{};
    cv.depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    bi.renderPass = plane_map_rp_, bi.framebuffer = plane_map_fb_, bi.renderArea.extent = {plane_map_n_, plane_map_n_}, bi.clearValueCount = 1, bi.pClearValues = &cv;
    vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
    if (draw) {
        const float n = static_cast<float>(plane_map_n_);
        const VkViewport vp{0, 0, n, n, 0, 1};
        const VkRect2D sc{{0, 0}, {plane_map_n_, plane_map_n_}};
        vkCmdSetViewport(cmd_, 0, 1, &vp), vkCmdSetScissor(cmd_, 0, 1, &sc);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, plane_cast_);
        const VkDeviceSize off = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &off);
        for (const Draw &d : mesh_->world) {
            if (!plane_draw(d, false)) continue;
            const DrawKey &k = d.key;
            VkDescriptorSet set = white_.set;
            bool tme = false;
            if (k.tme) { auto it = tex_find(k.tex); if (it != tex_.end()) set = it->second.set, tme = true; }
            PushConstants pc{};
            std::memcpy(pc.vp, m, sizeof pc.vp);
            pc.p[0] = std::uint32_t(tme) | std::uint32_t(k.tfx) << 1 | std::uint32_t(k.tcc) << 3;
            const std::uint32_t si = std::uint32_t(k.filter) * 4 + std::uint32_t(k.wrap_u) * 2 + k.wrap_v;
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, plane_layout_, 0, 1, &set, 0, nullptr);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, plane_layout_, 1, 1, &smp_sets_[si], 0, nullptr);
            vkCmdPushConstants(cmd_, plane_layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, d.count, 1, d.first, 0);
        }
    }
    vkCmdEndRenderPass(cmd_);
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
    const VkDescriptorSetLayoutBinding b[2] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}, {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 2, li.pBindings = b;
    vk_check(vkCreateDescriptorSetLayout(dev_, &li, nullptr, &plane_dsl_), "vkCreateDescriptorSetLayout(plane)");
    const VkDescriptorPoolSize ps[2] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1}};
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pi.maxSets = 1, pi.poolSizeCount = 2, pi.pPoolSizes = ps;
    vk_check(vkCreateDescriptorPool(dev_, &pi, nullptr, &plane_pool_), "vkCreateDescriptorPool(plane)");
    VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    a.descriptorPool = plane_pool_, a.descriptorSetCount = 1, a.pSetLayouts = &plane_dsl_;
    vk_check(vkAllocateDescriptorSets(dev_, &a, &plane_set_), "vkAllocateDescriptorSets(plane)");
    plane_map_init();
    const VkDescriptorBufferInfo bi{plane_ubo_, 0, sizeof(skyo::plane::Block)};
    const VkDescriptorImageInfo mi{plane_map_smp_, plane_map_view_, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    w[0].dstSet = plane_set_, w[0].descriptorCount = 1, w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[0].pBufferInfo = &bi;
    w[1].dstSet = plane_set_, w[1].dstBinding = 1, w[1].descriptorCount = 1, w[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[1].pImageInfo = &mi;
    vkUpdateDescriptorSets(dev_, 2, w, 0, nullptr);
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
    if (!plane_said_) plane_said_ = true, std::fprintf(stderr, "[skyo-plane] SKYO_VR_PLANE_PAINT %.2f | SKYO_VR_PLANE_LIGHT %.2f | SKYO_VR_PLANE_LOOK %d | SKYO_VR_PLANE_SHADE %.2f | SKYO_VR_PLANE_SHINE %.2f\n", static_cast<double>(skyo::plane::paint()), static_cast<double>(skyo::plane::light()), skyo::plane::look(), static_cast<double>(skyo::plane::shade()), static_cast<double>(skyo::plane::shine()));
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
    // B249: key N now steps through the cloud looks (vr_clouds.inc); the plane look stays at Natural, SKYO_VR_PLANE_LOOK changes it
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
        in.sun_y = s.sun[1], in.night = s.old[3], in.overcast = s.s0[2], in.storm = s.lite[3];
        for (int j = 0; j < 3; ++j) in.sun[j] = s.sun[j];
    }
    skyo::plane::Block b;
    skyo::plane::fill(in, b);
    if (nm_on_ && b.par[3] > 0.5f) {   // B246: by night the plane is lit from the drawn moon (light 0, used before, is below the horizon); up.w = how much (tiny: no moon, no direction)
        const float r[3] = {nm_dir_[0], -nm_dir_[1], nm_dir_[2]}, sg[3] = {1, -1, -1};
        float v[3], len = 0.0f;
        for (int k = 0; k < 3; ++k) v[k] = sg[k] * (in.far_m[k] * r[0] + in.far_m[3 + k] * r[1] + in.far_m[6 + k] * r[2]), len += v[k] * v[k];
        len = std::sqrt(len);
        if (len > 1e-9f) for (int k = 0; k < 3; ++k) b.l0[k] = v[k] / len;
        b.up[3] = std::max(0.001f, nm_k_);
    }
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

// B63 (docs\UFO_LOOK.md "Built"): the own UFO's rounded hull, balls and halo, renderer side. Included INSIDE class Renderer in vr_render.cpp (like vr_sea.inc).
// Own resources: shaders (vr_ufo_spv.h), a descriptor set (one dynamic uniform block, per eye), two pipelines (opaque hull / balls, additive halo), one vertex buffer, one query pool.
// Switches: SKYO_UFO_LOOK (0 = the game's own draw, 1 / 2 = this), SKYO_UFO_GLOW (0 / 1), SKYO_UFO_CONTRAST (silver / gold contrast exponent, default 1.25),
// SKYO_UFO_HALO (halo strength, 0 = none, default 0.3 since B64), SKYO_UFO_RIM (gold: share of the grazing-angle Fresnel rise, default 0.25, 1 = B63), SKYO_UFO_POOL (strength of the blue pool on land and sea, default 1.0; needs the sun shadow path = SKYO_VR_SUN_SHADOWS),
// SKYO_UFO_HULL_LIGHT (the balls' light on the hull, default 1.0).

    bool ufo_on_ = false;
    VkShaderModule ufo_vs_ = VK_NULL_HANDLE, ufo_fs_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout ufo_dsl_ = VK_NULL_HANDLE;
    VkPipelineLayout ufo_pl_ = VK_NULL_HANDLE;
    VkPipeline ufo_pipe_ = VK_NULL_HANDLE, ufo_halo_pipe_ = VK_NULL_HANDLE;
    VkDescriptorPool ufo_dp_ = VK_NULL_HANDLE;
    VkDescriptorSet ufo_set_ = VK_NULL_HANDLE;
    VkBuffer ufo_ubo_ = VK_NULL_HANDLE, ufo_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory ufo_ubo_mem_ = VK_NULL_HANDLE, ufo_vb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *ufo_ubo_ptr_ = nullptr, *ufo_vb_ptr_ = nullptr;
    VkDeviceSize ufo_vb_cap_ = 0;
    static constexpr VkDeviceSize kUfoStride = 512;
    std::uint32_t ufo_nhull_ = 0, ufo_nballs_v_ = 0;   // vertices of the hull / the balls in ufo_vb_ (balls after the hull)
    bool ufo_has_ = false;                              // the current mesh has a UFO to draw
    bool ufo_glow_ = false;
    float ufo_debug_ = 0.0f;   // B64 SKYO_UFO_DEBUG 0 / 1 / 2: test colours (back faces red; flat white)
    float ufo_size_ = 1.0f;                             // B95: size factor of the ring of light (SKYO_SPORTS_WARP_SIZE; 1 = as built)
    float ufo_warp_ = 0.0f;                             // B67: the Sports Model's warp drive: extra ring-of-light level (0 = none), from the bridge
    float ufo_g_ = 0.06f;                               // the eased glow 0..1
    std::uint64_t ufo_g_field_ = ~0ull;
    bool ufo_g_init_ = false;
    float ufo_rim_ = 0.25f;   // B64 SKYO_UFO_RIM
    float ufo_pool_k_ = 1.0f, ufo_halo_k_ = 0.3f, ufo_hull_k_ = 1.0f, ufo_contrast_ = 1.25f;
    VkQueryPool ufo_qp_ = VK_NULL_HANDLE;
    bool ufo_ts_pending_ = false;
    Percentiles ufo_gpu_ms_;
    std::uint64_t ufo_draws_ = 0;
    // the pool (shadow_common.glsl pool_light): UFO centre relative to the game's eye (game axes, y down), strength, radius, fade height
    bool ufo_pool_on_ = false;
    float ufo_pool_rel_[3] = {}, ufo_pool_k_now_ = 0.0f;

    void create_ufo() {
        const bool want = skyovr::ufo::look() > 0 || (skyo::opt::live_on() && skyo::opt::enabled());   // B79: with the menu the resources exist even when the game started with the UFO look off (the menu may switch it on; nothing is drawn while it is off)
        skyovr::ufo::glow_on();
        if (!want) { std::fprintf(stderr, "[skyo-ufo] UFO look OFF (SKYO_UFO_LOOK=0): the game's own UFO draw, output unchanged\n"); return; }
        ufo_glow_ = skyovr::ufo::glow_on();
        ufo_debug_ = static_cast<float>(env_num("SKYO_UFO_DEBUG", 0.0));
        ufo_rim_ = static_cast<float>(env_num("SKYO_UFO_RIM", 0.25));
        ufo_pool_k_ = static_cast<float>(env_num("SKYO_UFO_POOL", 1.0)), ufo_halo_k_ = static_cast<float>(env_num("SKYO_UFO_HALO", 0.3)), ufo_hull_k_ = static_cast<float>(env_num("SKYO_UFO_HULL_LIGHT", 1.0)), ufo_contrast_ = static_cast<float>(env_num("SKYO_UFO_CONTRAST", 1.5));
        ufo_vs_ = shader(k_ufo_vert_spv, sizeof k_ufo_vert_spv);
        ufo_fs_ = shader(k_ufo_frag_spv, sizeof k_ufo_frag_spv);
        {
            const VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
            VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
            dl.bindingCount = 1, dl.pBindings = &b;
            vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &ufo_dsl_), "vkCreateDescriptorSetLayout(ufo)");
            const VkDescriptorSetLayout sl[3] = {ufo_dsl_, set_tex_, set_smp_};
            const VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16};
            VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
            pl.setLayoutCount = 3, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
            vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &ufo_pl_), "vkCreatePipelineLayout(ufo)");
            const VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1};
            VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
            dpi.maxSets = 1, dpi.poolSizeCount = 1, dpi.pPoolSizes = &ps;
            vk_check(vkCreateDescriptorPool(dev_, &dpi, nullptr, &ufo_dp_), "vkCreateDescriptorPool(ufo)");
            VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
            a.descriptorPool = ufo_dp_, a.descriptorSetCount = 1, a.pSetLayouts = &ufo_dsl_;
            vk_check(vkAllocateDescriptorSets(dev_, &a, &ufo_set_), "vkAllocateDescriptorSets(ufo)");
            void *mp = nullptr;
            make_buffer(kUfoStride * 2, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, ufo_ubo_, ufo_ubo_mem_, &mp);
            ufo_ubo_ptr_ = static_cast<std::uint8_t *>(mp);
            std::memset(ufo_ubo_ptr_, 0, kUfoStride * 2);
            const VkDescriptorBufferInfo bi{ufo_ubo_, 0, 368};   // B95: + ringc
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = ufo_set_, w.dstBinding = 0, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, w.pBufferInfo = &bi;
            vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
            ufo_vb_cap_ = 8ull << 20;
            make_buffer(ufo_vb_cap_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, ufo_vb_, ufo_vb_mem_, reinterpret_cast<void **>(&ufo_vb_ptr_));
        }
        for (int halo = 0; halo < 2; ++halo) {
            VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
            st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = ufo_vs_, st[0].pName = "main";
            st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = ufo_fs_, st[1].pName = "main";
            const VkVertexInputBindingDescription vb{0, sizeof(skyovr::UfoVertex), VK_VERTEX_INPUT_RATE_VERTEX};
            const VkVertexInputAttributeDescription va[3] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12}, {2, 0, VK_FORMAT_R32G32_SFLOAT, 24}};
            VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
            vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &vb, vin.vertexAttributeDescriptionCount = 3, vin.pVertexAttributeDescriptions = va;
            VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
            ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
            VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
            vp.viewportCount = 1, vp.scissorCount = 1;
            VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
            rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
            VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
            ms.rasterizationSamples = samples_;
            VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
            ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = halo ? VK_FALSE : VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
            VkPipelineColorBlendAttachmentState cb{};
            cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
            if (halo) cb.blendEnable = VK_TRUE, cb.srcColorBlendFactor = VK_BLEND_FACTOR_ONE, cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE, cb.colorBlendOp = VK_BLEND_OP_ADD, cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE, cb.alphaBlendOp = VK_BLEND_OP_ADD;
            VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
            bs.attachmentCount = 1, bs.pAttachments = &cb;
            const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
            VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
            dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
            VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
            pi.stageCount = 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
            pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = ufo_pl_, pi.renderPass = rp_;
            skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv_str(halo ? "ufo halo" : "ufo"), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, halo ? &ufo_halo_pipe_ : &ufo_pipe_), "vkCreateGraphicsPipelines(ufo)"); return 0; });  // B134
        }
        if (far_qp_) {
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 4;
            if (vkCreateQueryPool(dev_, &qi, nullptr, &ufo_qp_) != VK_SUCCESS) ufo_qp_ = VK_NULL_HANDLE;
        }
        ufo_on_ = true;
        std::fprintf(stderr, "[skyo-ufo] UFO look ON: rounded hull + per-pixel reflection (silver / gold), balls, glow %s (SKYO_UFO_GLOW), pool %.2f, halo %.2f (SKYO_UFO_HALO), rim %.2f (SKYO_UFO_RIM), hull light %.2f, contrast %.2f; own UFO draws only when the aircraft word is 9 or 10 and the shape checks pass\n",
                     ufo_glow_ ? "ON" : "off", static_cast<double>(ufo_pool_k_), static_cast<double>(ufo_halo_k_), static_cast<double>(ufo_rim_), static_cast<double>(ufo_hull_k_), static_cast<double>(ufo_contrast_));
    }

    // the mesh's UFO into the vertex buffer (called by upload_mesh_vb; the GPU is idle there)
    void ufo_upload() {
        ufo_nhull_ = ufo_nballs_v_ = 0, ufo_has_ = false;
        if (!ufo_on_ || !mesh_ || !mesh_->ufo.valid) return;
        const skyovr::UfoData &u = mesh_->ufo;
        const VkDeviceSize need = (u.hull.size() + u.balls.size()) * sizeof(skyovr::UfoVertex);
        if (need > ufo_vb_cap_) {
            vkDeviceWaitIdle(dev_);
            vkDestroyBuffer(dev_, ufo_vb_, nullptr);
            vkFreeMemory(dev_, ufo_vb_mem_, nullptr);
            ufo_vb_cap_ = need * 2;
            make_buffer(ufo_vb_cap_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, ufo_vb_, ufo_vb_mem_, reinterpret_cast<void **>(&ufo_vb_ptr_));
        }
        if (!u.hull.empty()) std::memcpy(ufo_vb_ptr_, u.hull.data(), u.hull.size() * sizeof(skyovr::UfoVertex));
        if (!u.balls.empty()) std::memcpy(ufo_vb_ptr_ + u.hull.size() * sizeof(skyovr::UfoVertex), u.balls.data(), u.balls.size() * sizeof(skyovr::UfoVertex));
        ufo_nhull_ = static_cast<std::uint32_t>(u.hull.size()), ufo_nballs_v_ = static_cast<std::uint32_t>(u.balls.size());
        ufo_has_ = true;
    }

    // once per picture, before the shadow frame: the eased glow (from the engine rpm, by fields: no flicker, no pulsing) and the pool's place
    void ufo_frame_update() {
        ufo_pool_on_ = false;
        if (skyo::opt::live_on()) ufo_glow_ = skyovr::ufo::glow_on();   // B79: UFO GLOW from the menu applies at once (it was read once at the start)
        ufo_warp_ = skyo_vr_sports_glow();
        ufo_size_ = skyo_vr_sports_size();   // B95
        if (ufo_size_ > 1.0005f) {   // B95 proof line: the size factor the renderer is using, when it moves by 0.25 or more (at most 24 lines)
            static float last_logged = 1.0f;
            static int n_logged = 0;
            if (std::fabs(ufo_size_ - last_logged) >= 0.25f && n_logged < 24) { last_logged = ufo_size_, ++n_logged; std::fprintf(stderr, "[skyo-ufo] ring of light size factor %.2f (SKYO_SPORTS_WARP_SIZE; the ring, its halos and the pool grow about the ring's centre), glow level %.2f\n", static_cast<double>(ufo_size_), static_cast<double>(ufo_warp_)); }
        }
        if (!ufo_on_ || !mesh_ || stale_ || !mesh_->ufo.valid || !ufo_has_) return;
        const Mesh &ms = *mesh_;
        const float p = std::min(1.0f, std::max(0.0f, ms.ufo.rpm / 100.0f));
        const float target = 0.06f + 0.94f * std::pow(p, 1.6f);
        if (!ufo_g_init_ || ms.field + 600 < ufo_g_field_) { ufo_g_ = target, ufo_g_init_ = true, ufo_g_field_ = ms.field; }
        else if (ms.field > ufo_g_field_) {
            const float dt = std::min(0.1f, static_cast<float>(ms.field - ufo_g_field_) / 59.94f);
            float d = (target - ufo_g_) * (1.0f - std::exp(-dt / 0.4f));
            d = std::min(2.0f * dt, std::max(-2.0f * dt, d));
            ufo_g_ += d, ufo_g_field_ = ms.field;
        }
        if (!ufo_glow_ || !ms.far_valid || ufo_pool_k_ <= 0.0f || ms.ufo.nballs <= 0) return;
        const float sc = ms.far_scale;
        const double sg[3] = {1.0, -1.0, -1.0};
        for (int j = 0; j < 3; ++j) {
            double a = 0;
            for (int k = 0; k < 3; ++k) a += ms.far_m[j * 3 + k] * sg[k] / sc * ms.ufo.centre[k];
            ufo_pool_rel_[j] = static_cast<float>(a);
        }
        ufo_pool_k_now_ = (ufo_g_ + ufo_warp_) * ufo_pool_k_ * 1.15f;
        ufo_pool_on_ = ufo_pool_k_now_ > 0.002f;
        if (ufo_pool_on_ && ufo_draws_ % 600 == 0) std::fprintf(stderr, "[skyo-ufo] field %llu: glow %.3f (rpm %.1f, target %.3f), pool strength %.3f at %.1f %.1f %.1f m from the eye\n", static_cast<unsigned long long>(ms.field), static_cast<double>(ufo_g_), static_cast<double>(ms.ufo.rpm), static_cast<double>(target), static_cast<double>(ufo_pool_k_now_), static_cast<double>(ufo_pool_rel_[0]), static_cast<double>(ufo_pool_rel_[1]), static_cast<double>(ufo_pool_rel_[2]));
    }
    void ufo_frame_begin() {
        if (ufo_on_ && ufo_qp_) { vkCmdResetQueryPool(cmd_, ufo_qp_, 0, 4); ufo_ts_pending_ = true; }
    }
    void ufo_poll() {
        if (!ufo_ts_pending_ || !ufo_qp_) return;
        std::uint64_t r[4] = {};
        if (vkGetQueryPoolResults(dev_, ufo_qp_, 0, 4, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS && r[1] > r[0]) ufo_gpu_ms_.add(static_cast<double>((r[1] - r[0]) + (r[3] > r[2] ? r[3] - r[2] : 0)) * far_ts_period_ * 1e-6);
        ufo_ts_pending_ = false;
    }

    // the draws of one eye: hull, balls (opaque, depth written), then the halos (additive, depth tested). view = eye-from-mesh for the own aircraft's class.
    void record_ufo(int e, const Mat4 &proj, const Mat4 &view) {
        if (!ufo_on_ || !mesh_ || stale_ || !mesh_->ufo.valid || !ufo_has_) return;
        const Mesh &ms = *mesh_;
        const skyovr::UfoData &ud = ms.ufo;
        auto lin = [](float c) { c /= 255.0f; return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f); };
        // this eye, the world's up and the sun in the mesh's space (the game's view rows turn game axes y down into the mesh's x right, y up, -z forward)
        const Mat4 iv = inverse_rigid(view);
        const Mat4 vp = mul(proj, view);
        auto to_mesh = [&](const double w[3], float o[3]) {
            double vg[3];
            for (int k = 0; k < 3; ++k) vg[k] = w[0] * ms.far_m[0 * 3 + k] + w[1] * ms.far_m[1 * 3 + k] + w[2] * ms.far_m[2 * 3 + k];
            o[0] = static_cast<float>(vg[0]), o[1] = static_cast<float>(-vg[1]), o[2] = static_cast<float>(-vg[2]);
        };
        float up[3] = {0, 1, 0}, sun[3] = {0, 1, 0};
        float dayl = 1.0f, sunk = 1.0f, scol[3] = {1, 1, 1};
        if (ms.far_valid) {
            const double wu[3] = {0.0, -1.0, 0.0};
            to_mesh(wu, up);
            const float *fl = ms.far_light;
            double Lg[3] = {fl[0], fl[4], fl[8]};
            if (std::fabs(Lg[0]) + std::fabs(Lg[1]) + std::fabs(Lg[2]) < 1e-3) Lg[0] = 0.031, Lg[1] = -0.899, Lg[2] = -0.437;
            double l = std::sqrt(Lg[0] * Lg[0] + Lg[1] * Lg[1] + Lg[2] * Lg[2]);
            for (double &x : Lg) x /= l;
            to_mesh(Lg, sun);   // direction to the sun, game axes y down = (L0, L4, L8)
            const float el = std::asin(std::min(1.0f, std::max(-1.0f, -static_cast<float>(Lg[1]))));
            float C0[3] = {fl[12], fl[13], fl[14]};
            if (C0[0] + C0[1] + C0[2] < 1e-3f) C0[0] = C0[1] = C0[2] = 0.41f;
            const float c0max = std::max(C0[0], std::max(C0[1], C0[2])), c0min = std::min(C0[0], std::min(C0[1], C0[2]));
            for (int k = 0; k < 3; ++k) scol[k] = C0[k] / c0max;
            if (c0max - c0min < 0.1f) scol[0] *= 1.06f, scol[2] *= 0.9f; else for (float &v : scol) v = std::max(v, 0.12f);
            const float rad = 3.14159265f / 180.0f, x = std::min(1.0f, std::max(0.0f, (el + 2.0f * rad) / (6.0f * rad)));   // the sun's strength fades from -2 to +4 degrees
            sunk = x * x * (3.0f - 2.0f * x) * std::min(1.25f, std::max(0.4f, c0max / 0.6f));
            dayl = std::min(1.0f, std::max(0.0f, std::sin(el) * 2.2f + 0.25f));
        }
        float ul = std::sqrt(up[0] * up[0] + up[1] * up[1] + up[2] * up[2]);
        if (ul > 1e-4f) for (float &x : up) x /= ul;
        float sl = std::sqrt(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
        if (sl > 1e-4f) for (float &x : sun) x /= sl;
        const std::uint32_t bg = sky_now_ ? 0xFF000000u | static_cast<std::uint32_t>(sky_horizon_[0] * 255.0f) | static_cast<std::uint32_t>(sky_horizon_[1] * 255.0f) << 8 | static_cast<std::uint32_t>(sky_horizon_[2] * 255.0f) << 16 : ms.has_bg ? ms.bg_rgba : 0xFFD2AA96u;   // B234
        const float bgc[3] = {lin(static_cast<float>(bg & 255)), lin(static_cast<float>((bg >> 8) & 255)), lin(static_cast<float>((bg >> 16) & 255))};
        float u[92] = {};
        std::memcpy(u, vp.m, 64);
        u[16] = iv.m[12], u[17] = iv.m[13], u[18] = iv.m[14], u[19] = srgb_ ? 1.0f : 0.0f;
        u[20] = up[0], u[21] = up[1], u[22] = up[2], u[23] = ufo_contrast_;
        u[24] = sun[0], u[25] = sun[1], u[26] = sun[2], u[27] = sunk;
        u[28] = scol[0], u[29] = scol[1], u[30] = scol[2], u[31] = dayl;
        {
            const float g = (bgc[0] + bgc[1] + bgc[2]) / 3.0f;
            for (int k = 0; k < 3; ++k) u[32 + k] = (bgc[k] + (g - bgc[k]) * 0.12f) * 0.95f;
            u[35] = 1.0f;   // cloud strength
            const float zm[3] = {0.30f, 0.42f, 0.74f};   // a deeper zenith than the sea's: the chrome needs the contrast
            for (int k = 0; k < 3; ++k) u[36 + k] = bgc[k] * zm[k];
            u[39] = ufo_rim_;
        }
        {   // the ground in the reflection: land (a made-up soil and grass tone, by daylight) mixed with the sea's colour when the field has a sea
            const float land[3] = {0.09f, 0.10f, 0.05f}, sea[3] = {0.01f, 0.04f, 0.10f};
            const bool has_sea = ms.sea_y != 0.0;
            const float dl = 0.10f + 0.90f * dayl;
            for (int k = 0; k < 3; ++k) u[40 + k] = (has_sea ? 0.5f * land[k] + 0.5f * sea[k] : land[k]) * dl;
            u[43] = 0.55f;
        }
        u[44] = ufo_glow_ ? ufo_g_ + ufo_warp_ : 0.0f, u[45] = ufo_glow_ ? ufo_halo_k_ : 0.0f, u[46] = ufo_glow_ ? ufo_hull_k_ : 0.0f; u[47] = ufo_debug_;   // B64: SKYO_UFO_DEBUG (test only)
        for (int i = 0; i < ud.nballs && i < 8; ++i) for (int k = 0; k < 4; ++k) u[48 + i * 4 + k] = ud.ball[i][k];
        u[91] = 1.0f;
        if (ud.kind == 3 && ufo_size_ > 1.0005f && ufo_size_ < 16.0f) {   // B95 SKYO_SPORTS_WARP_SIZE: the ring of light, its halos and its light on the hull grow about the ring's centre (ud.centre); the tube is grown in the vertex shader
            const float s = ufo_size_;
            for (int i = 0; i < ud.nballs && i < 8; ++i) { for (int k = 0; k < 3; ++k) u[48 + i * 4 + k] = ud.centre[k] + (ud.ball[i][k] - ud.centre[k]) * s; u[48 + i * 4 + 3] = ud.ball[i][3] * s; }
            u[88] = ud.centre[0], u[89] = ud.centre[1], u[90] = ud.centre[2], u[91] = s;
        }
        u[80] = static_cast<float>(ud.nballs), u[81] = 3.2f, u[82] = 0.0f, u[83] = ud.kind == 3 ? 3.0f : ud.kind == 2 ? 2.0f : 1.0f;   // B65: 3 = the Sports Model
        std::uint64_t ctex = ud.cloud_tex;
        VkDescriptorSet tset = white_.set;
        auto it = ctex ? tex_find(ctex) : tex_.end();
        if (it != tex_.end()) tset = it->second.set, u[82] = 1.0f;
        std::memcpy(ufo_ubo_ptr_ + static_cast<std::size_t>(e) * kUfoStride, u, sizeof u);
        if (ufo_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, ufo_qp_, 2 * e);
        const std::uint32_t dyn_off = static_cast<std::uint32_t>(e * kUfoStride);
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ufo_vb_, &zero);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, ufo_pl_, 0, 1, &ufo_set_, 1, &dyn_off);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, ufo_pl_, 1, 1, &tset, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, ufo_pl_, 2, 1, &smp_sets_[4], 0, nullptr);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, ufo_pipe_);
        std::int32_t mode[4] = {0, 0, 0, 0};
        if (ufo_nhull_) {
            vkCmdPushConstants(cmd_, ufo_pl_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, mode);
            vkCmdDraw(cmd_, ufo_nhull_, 1, 0, 0);
        }
        if (ufo_nballs_v_) {
            mode[0] = 1;
            vkCmdPushConstants(cmd_, ufo_pl_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, mode);
            vkCmdDraw(cmd_, ufo_nballs_v_, 1, ufo_nhull_, 0);
        }
        if (ufo_glow_ && ufo_halo_k_ > 0.0f && ud.nballs > 0) {
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, ufo_halo_pipe_);
            mode[0] = 2;
            vkCmdPushConstants(cmd_, ufo_pl_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16, mode);
            vkCmdDraw(cmd_, static_cast<std::uint32_t>(ud.nballs) * 6u, 1, 0, 0);
        }
        if (ufo_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, ufo_qp_, 2 * e + 1);
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
        if (e == 0) {
            ++ufo_draws_;
            if (ufo_draws_ % 600 == 0 && !ufo_gpu_ms_.v.empty()) std::fprintf(stderr, "[skyo-ufo] GPU time of the UFO draws, both eyes (flat: one): mean %.3f ms p95 %.3f max %.3f over %zu frames (hull %u, balls %u vertices)\n", ufo_gpu_ms_.mean(), ufo_gpu_ms_.pct(0.95), ufo_gpu_ms_.max(), ufo_gpu_ms_.v.size(), ufo_nhull_, ufo_nballs_v_);
        }
    }

// B234 (docs\SKY.md): the renderer's side of the new sky (included inside the renderer class in vr_render.cpp). Switches: SKYO_VR_SKY (default 1), SKYO_VR_SKY_HAZE (share 0..1, default 0.12),
// SKYO_VR_LAND_LIFT (0..1, default 0.2 since B264; 0 = off), SKYO_VR_SKY_EXPOSURE (default 1).
    VkBuffer sky_ubo_ = VK_NULL_HANDLE;
    VkDeviceMemory sky_mem_ = VK_NULL_HANDLE;
    skyo::sky::Block *sky_ptr_ = nullptr;
    VkShaderModule sky_vs_ = VK_NULL_HANDLE, sky_fs_ = VK_NULL_HANDLE;
    VkPipeline sky_pipe_ = VK_NULL_HANDLE;
    bool sky_on_ = false, sky_now_ = false;
    float sky_haze_ = 0.12f, sky_lift_ = 0.4f;
    float sky_horizon_[3] = {0.6f, 0.7f, 0.9f};
    double sky_ray_[9] = {};     // mesh frame -> world axes (y down), rows, unscaled
    float sky_key_[10] = {-1e9f};
    float sky_haze_held_ = 0.0f;
    skyo::sky::Out sky_out_{};
    std::uint32_t sky_builds_ = 0;
    int sky_log_state_ = -1;

#include "vr_clouds.inc"

    void create_sky_buffer() {   // before the sampler sets are written
        void *mp = nullptr;
        make_buffer(sizeof(skyo::sky::Block), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sky_ubo_, sky_mem_, &mp);
        sky_ptr_ = static_cast<skyo::sky::Block *>(mp);
        std::memset(sky_ptr_, 0, sizeof(skyo::sky::Block));
        sky_on_ = skyo::sky::env_on("SKYO_VR_SKY");
        sky_haze_ = std::min(1.0f, std::max(0.0f, skyo::sky::env_f("SKYO_VR_SKY_HAZE", 0.12f)));
        sky_lift_ = std::min(1.0f, std::max(0.0f, skyo::sky::env_f("SKYO_VR_LAND_LIFT", 0.2f)));
        cloud_create();
        const VkDescriptorBufferInfo bi{sky_ubo_, 0, sizeof(skyo::sky::Block)};
        for (int i = 0; i < 8; ++i) {
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = smp_sets_[i], w.dstBinding = 3, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w.pBufferInfo = &bi;
            vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
            cloud_bind(smp_sets_[i], 4);
        }
        if (cloud_on_) cloud_pipeline();   // B242: made here, not during the first flight picture
        std::fprintf(stderr, "[skyo-sky] SKYO_VR_SKY %s | haze %.2f (SKYO_VR_SKY_HAZE) | land lift %.2f (SKYO_VR_LAND_LIFT) | glitter under a grey sky %s (SKYO_VR_STORM_GLITTER=1 = as before)\n",
                     sky_on_ ? "ON" : "off", sky_haze_, sky_lift_, skyo::sky::env_f("SKYO_VR_STORM_GLITTER", 0.0f) > 0.0f ? "kept" : "off");
    }
    void create_sky_pipeline() {
        if (sky_pipe_ != VK_NULL_HANDLE || !sky_on_) return;
        sky_vs_ = shader(k_sky_vert_spv, sizeof k_sky_vert_spv);
        sky_fs_ = shader(k_sky_frag_spv, sizeof k_sky_frag_spv);
        VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = sky_vs_, st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = sky_fs_, st[1].pName = "main";
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1, vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = samples_;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};   // no depth test, no write
        VkPipelineColorBlendAttachmentState cb{};
        cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
        VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        bs.attachmentCount = 1, bs.pAttachments = &cb;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount = 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = layout_, pi.renderPass = rp_;
        vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &sky_pipe_), "vkCreateGraphicsPipelines(sky)");
    }

    // B246 (docs\SKY.md, docs\NIGHT.md; SKYO_VR_NIGHT_MOON, 0 = as B245): one moon. It stands where the game's moonlight (light 1) comes from: up in the east at
    // 18:00, highest at midnight, down in the west at 06:00; the path is tilted to the south (SKYO_VR_MOON_TILT degrees). The sky, clouds, sea and plane use this direction;
    // the light on the land stays the game's.
    bool nm_on_ = false, nm_light_ = false;          // the new moon is in force for this frame | light 1 is moonlight now
    float nm_dir_[3] = {1.0f, 0.0f, 0.0f};           // to the drawn moon, world axes, y UP
    float nm_k_ = 0.0f, nm_warm_ = 1.0f;             // how much of it there is (height, overcast) 0..1 | how near the horizon 0..1
    std::uint64_t nm_log_field_ = 0;
    void night_moon_frame(float sun_el, float overcast) {
        static const bool sw = skyo::sky::env_on("SKYO_VR_NIGHT_MOON");
        static const float tilt = std::min(60.0f, std::max(0.0f, skyo::sky::env_f("SKYO_VR_MOON_TILT", 30.0f))) / 57.29578f;
        nm_on_ = sw && sky_now_, nm_light_ = false, nm_k_ = 0.0f;
        if (!nm_on_) return;
        float g1[3];                                 // B256: the game's own light 1, not the one mixed near 18:00 and 06:00
        skyo::nightblend::game_dir(mesh_->far_light, g1);
        const float x = g1[0], y = -g1[1], z = g1[2];
        const float l = std::sqrt(x * x + y * y + z * z);
        // the moonlight runs in the east-up plane exactly (z = 0); the game's fill light by day does not, and the sun is high then
        if (l < 1e-3f || std::fabs(z) > 0.003f * l || sun_el > 10.0f / 57.29578f) return;
        nm_light_ = true;
        const float c = x / l, s = y / l;            // the game's height angle: 0 = eastern horizon, 90 = overhead, 180 = western
        nm_dir_[0] = c, nm_dir_[1] = s * std::cos(tilt), nm_dir_[2] = -s * std::sin(tilt);
        const float el = std::asin(std::min(1.0f, std::max(-1.0f, nm_dir_[1]))) * 57.29578f;
        nm_warm_ = 1.0f - skyo::sky::smooth(2.0f, 22.0f, el);
        const bool wanted = skyo::sky::env_on("SKYO_VR_SKY_MOON") || moon_known_;   // SKY_MOON=0: only where the game draws a moon of its own
        nm_k_ = wanted ? skyo::sky::smooth(-0.6f, 4.0f, el) * (1.0f - skyo::sky::smooth(0.25f, 0.7f, overcast)) : 0.0f;
        if (!nm_log_field_ || mesh_->field < nm_log_field_ || mesh_->field >= nm_log_field_ + 1800) {
            nm_log_field_ = mesh_->field ? mesh_->field : 1;
            std::fprintf(stderr, "[skyo-night] moon at field %llu: elevation %.1f deg, azimuth %.0f, strength %.2f (game light 1 %.3f %.3f %.3f, sun %.1f deg)\n", static_cast<unsigned long long>(mesh_->field), el,
                         std::atan2(nm_dir_[0], nm_dir_[2]) * 57.29578f, nm_k_, x / l, y / l, z / l, sun_el * 57.29578f);
        }
    }

    // once per frame, before any pass: the table and the parameters for this mesh. Off (the old single colour) outside flight, in the briefing and without the far land's camera frame.
    void sky_frame() {
        if (!sky_ptr_) return;
        skyo::sky::Block &B = *sky_ptr_;
        cloud_images_ready();
        const bool flight = mesh_ && !stale_ && !br_on_ && mesh_->far_valid && !(mesh_->hud && !mesh_->flight);
        float bg[3] = {};
        if (flight && mesh_->has_bg)
            for (int k = 0; k < 3; ++k) bg[k] = static_cast<float>((mesh_->bg_rgba >> (8 * k)) & 255u) / 255.0f;
        // B273: in a cave the sky is drawn with the colour from before the game dimmed it. bg stays the game's live colour: world.frag compares the game's fog colour with it
        float sbg[3] = {bg[0], bg[1], bg[2]};
        if (flight && mesh_->has_bg) {
            const std::uint32_t c = cave_bg(*mesh_);
            for (int k = 0; k < 3; ++k) sbg[k] = static_cast<float>((c >> (8 * k)) & 255u) / 255.0f;
        }
        // (a black clear colour is a scene that wants black)
        sky_now_ = sky_on_ && flight && mesh_->has_bg && sbg[0] + sbg[1] + sbg[2] > 0.03f && !env("SKYO_VR_BG_DARK");
        const float overcast = skyo::sky::g_overcast.load() / 100.0f, dim = skyo::sky::g_dim.load() / 100.0f, haze = skyo::sky::g_haze.load() / 100.0f;
        // the sun: the game's light 0 (to the sun, y down in the game)
        float sun[3] = {0.0f, 0.64f, -0.768f};
        if (flight) {
            const float *fl = mesh_->far_light;
            const float s[3] = {fl[0], -fl[4], fl[8]};
            const float l = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
            if (l > 1e-3f)
                for (int k = 0; k < 3; ++k) sun[k] = s[k] / l;
        }
        const float el = std::asin(std::min(1.0f, std::max(-1.0f, sun[1])));
        // the lift: by day only (fades out between 14 and 3 degrees of sun). Under a fully grey sky at most 0.2 (B264: what 0.4 gave there before; 0.4 gives the old curve)
        const float lift = flight ? skyo::sky::smooth(0.05f, 0.24f, el) * (sky_lift_ + (std::min(0.2f, sky_lift_) - sky_lift_) * overcast) : 0.0f;
        B.s0[0] = sky_now_ ? 1.0f : 0.0f, B.s0[1] = sky_haze_, B.s0[2] = sky_now_ ? skyo::sky::smooth(0.12f, 0.92f, overcast) : 0.0f, B.s0[3] = lift;
        if (flight) {   // mesh = sc * S * far_m^T * (world - eye) with S = (+1, -1, -1): back again, in game metres
            const float sc = mesh_->far_scale > 0.0f ? mesh_->far_scale : 1.0f;
            float *rows[3] = {B.w0, B.w1, B.w2};
            for (int j = 0; j < 3; ++j) {
                const float r[3] = {mesh_->far_m[j * 3 + 0] / sc, -mesh_->far_m[j * 3 + 1] / sc, -mesh_->far_m[j * 3 + 2] / sc};
                for (int k = 0; k < 3; ++k) rows[j][k] = r[k], sky_ray_[j * 3 + k] = r[k] * sc;
                rows[j][3] = 0.0f;
            }
        }
        night_moon_frame(el, overcast);
        if (!sky_now_) {
            cloud_off(B, stale_ && mesh_ && !br_on_ && mesh_->far_valid && !(mesh_->hud && !mesh_->flight));
            return;
        }
        if (std::fabs(haze - sky_haze_held_) >= 0.05f || haze == 0.0f) sky_haze_held_ = haze;   // the game's haze counter flickers: only a real change counts
        const float key[10] = {std::round(el * 600.0f), sbg[0], sbg[1], sbg[2], std::round(overcast * 100.0f), std::round(dim * 100.0f), std::round(sky_haze_held_ * 100.0f), 0, 0, 0};
        if (std::memcmp(key, sky_key_, sizeof key)) {
            std::memcpy(sky_key_, key, sizeof key);
            const auto t0 = Clock::now();
            const skyo::sky::In in{el, {sbg[0], sbg[1], sbg[2]}, overcast, dim, sky_haze_held_};
            sky_out_ = skyo::sky::build(in, B.lut);
            for (int k = 0; k < 3; ++k) sky_horizon_[k] = sky_out_.horizon[k];
            if (sky_builds_++ < 12 || sky_builds_ % 500 == 0)
                std::fprintf(stderr, "[skyo-sky] table %u at field %llu: sun elevation %.1f deg, game sky %.0f,%.0f,%.0f, overcast %.0f, dim %.0f, haze %.0f -> horizon %.0f,%.0f,%.0f, night %.2f, glow %.2f, disc %.2f (%.1f ms)\n", sky_builds_,
                             static_cast<unsigned long long>(mesh_->field), el * 57.29578f, sbg[0] * 255.0f, sbg[1] * 255.0f, sbg[2] * 255.0f, overcast * 100.0f, dim * 100.0f, haze * 100.0f, sky_horizon_[0] * 255.0f, sky_horizon_[1] * 255.0f, sky_horizon_[2] * 255.0f,
                             sky_out_.night, sky_out_.glow, sky_out_.disc, ms_between(t0, Clock::now()));
        }
        B.sun[0] = sun[0], B.sun[1] = sun[1], B.sun[2] = sun[2], B.sun[3] = sky_out_.glow;
        for (int k = 0; k < 3; ++k) B.sunc[k] = sky_out_.sunc[k], B.old[k] = bg[k];
        B.sunc[3] = sky_out_.disc, B.old[3] = sky_out_.night;
        cloud_frame(B, sun, el, overcast, lift);
        if (nm_on_) {   // w0.w > 0: the shaders draw the new moon (0 = as B245); w1.w: warm near the horizon
            B.moon[0] = nm_dir_[0], B.moon[1] = nm_dir_[1], B.moon[2] = nm_dir_[2], B.moon[3] = nm_k_ > 0.001f ? 1.0f : 0.0f;
            B.w0[3] = nm_k_ > 0.001f ? nm_k_ : 0.0f, B.w1[3] = nm_warm_;
        }
        if (sky_log_state_ != 1) sky_log_state_ = 1, std::fprintf(stderr, "[skyo-sky] new sky drawn from field %llu\n", static_cast<unsigned long long>(mesh_->field));
    }

    // the game's own sky list: its faint cloud triangles are the textured part and are left out while our clouds are on; the untextured part is its moon, left out while ours is drawn
    void record_game_sky(const Mat4 &vp) {
        const bool hide_moon = sky_now_ && (sky_ptr_->moon[3] > 0.0f || (nm_on_ && (nm_light_ || sky_ptr_->old[3] > 0.0f)));   // B246: no second moon, also while ours is below the horizon or behind overcast
        if (!cloud_now_ && !hide_moon) {
            record_list(mesh_->sky, true, vp);
            return;
        }
        for (std::size_t i = 0; i < mesh_->sky.size(); ++i) {
            const Draw &d = mesh_->sky[i];
            if (d.key.tme ? cloud_now_ : hide_moon) continue;
            record_list(mesh_->sky, true, vp, nullptr, nullptr, nullptr, i, i + 1);
        }
    }

    // first thing in an eye's pass: the sky in every direction this eye can see
    void record_sky(const Mat4 &proj, const Mat4 &sky_view) {
        if (!sky_now_) return;
        create_sky_pipeline();
        // clip (x, y, w) = M * direction in the eye frame; M is the rows x, y, w of the projection
        const float *P = proj.m;
        const double M[3][3] = {{P[0], P[4], P[8]}, {P[1], P[5], P[9]}, {P[3], P[7], P[11]}};
        const double det = M[0][0] * (M[1][1] * M[2][2] - M[1][2] * M[2][1]) - M[0][1] * (M[1][0] * M[2][2] - M[1][2] * M[2][0]) + M[0][2] * (M[1][0] * M[2][1] - M[1][1] * M[2][0]);
        if (std::fabs(det) < 1e-12) return;
        const double inv[3][3] = {{(M[1][1] * M[2][2] - M[1][2] * M[2][1]) / det, (M[0][2] * M[2][1] - M[0][1] * M[2][2]) / det, (M[0][1] * M[1][2] - M[0][2] * M[1][1]) / det},
                                  {(M[1][2] * M[2][0] - M[1][0] * M[2][2]) / det, (M[0][0] * M[2][2] - M[0][2] * M[2][0]) / det, (M[0][2] * M[1][0] - M[0][0] * M[1][2]) / det},
                                  {(M[1][0] * M[2][1] - M[1][1] * M[2][0]) / det, (M[0][1] * M[2][0] - M[0][0] * M[2][1]) / det, (M[0][0] * M[1][1] - M[0][1] * M[1][0]) / det}};
        float pc[12] = {};
        for (int col = 0; col < 3; ++col) {   // columns: what ndc.x, ndc.y and 1 give
            double mesh[3], world[3];
            for (int k = 0; k < 3; ++k) mesh[k] = sky_view.m[k * 4 + 0] * inv[0][col] + sky_view.m[k * 4 + 1] * inv[1][col] + sky_view.m[k * 4 + 2] * inv[2][col];   // R^T
            for (int j = 0; j < 3; ++j) world[j] = sky_ray_[j * 3 + 0] * mesh[0] + sky_ray_[j * 3 + 1] * mesh[1] + sky_ray_[j * 3 + 2] * mesh[2];
            for (int k = 0; k < 3; ++k) pc[col * 4 + k] = static_cast<float>(world[k]);
        }
        pc[3] = srgb_ ? 1.0f : 0.0f;
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, sky_pipe_);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[4], 0, nullptr);
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, pc);
        vkCmdDraw(cmd_, 3, 1, 0, 0);
    }

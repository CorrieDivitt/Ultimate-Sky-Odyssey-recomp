// docs\SKY.md: the renderer's side of the clouds (included inside the renderer class, from vr_sky.inc). The player's option: SKYO_VR_CLOUD_AMOUNT 0 none, 1 few, 2 normal (default), 3 many.
// Off switches: SKYO_VR_CLOUDS=0, SKYO_VR_CLOUD_SHADOWS=0. Trial only: SKYO_VR_CLOUD_VARIANT (0 as first chosen, 1 polished = default, 2 with high streaks).
// B237: the pictures are only ever made a few strips at a time (also after a load or a warp: then faster, and the clouds fade in); each picture is lit by a copy of the sky values taken when it was begun.
// The clouds are ray marched into pictures by direction (the same for both eyes and for the sea's reflection), one strip per frame; a finished picture fades in over the next round.
    static constexpr std::uint32_t kCloudW = 6144, kCloudH = 1536, kCloudStrips = 32, kCloudMap = 1024, kCloudNoise = 128, kCloudField = 2048, kFieldSlices = 8;
    bool cloud_on_ = false, cloud_now_ = false, cloud_shadows_ = true, cloud_fresh_ = false, cloud_noise_done_ = false, cloud_full_ = true;
    bool cloud_have_ = false, cloud_burst_ = true, cloud_begun_ = false;   // a picture can be shown; catching up after a jump; the one being made has its light and place
    int cloud_amount_ = 2, cloud_hurry_ = 0;
    int cloud_variant_ = 1;
    // B249: 1 = loose groups (B239), 2 = large joined groups (default since B262, owner's choice), 3 = medium groups; SKYO_VR_CLOUD_LOOK sets the start, key N steps through them
    int cloud_look_ = 2, cloud_look_field_ = 1, cloud_look_bake_ = 1;
    bool cloud_key_was_ = false;
    static float cloud_base_off(int look) { return look > 1 ? -300.0f : 0.0f; }   // as LOOK2_BASE / LOOK3_BASE in cloud.comp
    bool cloud_storm_ = false, cloud_paused_ = false;
    bool cloud_full_img_ = false, cloud_want_full_ = false;   // B242: the large pictures exist (else 8 x 8 stand-ins); a grey sky asks for them
    VkPipeline cloud_storm_pipe_ = VK_NULL_HANDLE;
    float cloud_fade_ = 0.0f, cloud_field_cover_ = -1.0f, cloud_bake_cover_ = 0.0f;
    std::uint32_t cloud_bake_ = 0, cloud_bursts_ = 0, cloud_pictures_ = 0;
    double cloud_prev_eye_[3] = {};
    VkBuffer cloud_ubo_ = VK_NULL_HANDLE;
    VkDeviceMemory cloud_ubo_mem_ = VK_NULL_HANDLE;
    float cloud_cover_ = 0.30f;
    VkImage cloud_img_[4] = {};   // 0 the direction pictures (3 layers), 1 the shadow map, 2 the noise, 3 the cloud field
    VkDeviceMemory cloud_mem_[4] = {};
    VkImageView cloud_view_[4] = {};
    VkSampler cloud_smp_[2] = {};   // 0: wraps round, stops at top and bottom; 1: repeats
    VkDescriptorSetLayout cloud_dsl_ = VK_NULL_HANDLE;
    VkDescriptorPool cloud_dp_ = VK_NULL_HANDLE;
    VkDescriptorSet cloud_set_ = VK_NULL_HANDLE;
    VkPipelineLayout cloud_pl_ = VK_NULL_HANDLE;
    VkPipeline cloud_pipe_ = VK_NULL_HANDLE;
    struct CloudShot { double p[3]; float wind[2]; } cloud_shot_[3] = {};
    int cloud_cur_ = 0, cloud_old_ = 1, cloud_back_ = 2;
    std::uint32_t cloud_strip_ = 0, cloud_fulls_ = 0;
    float cloud_wind_[2] = {}, cloud_cover_now_ = 0.0f, cloud_map_lite_[3] = {}, cloud_map_cover_ = -1.0f, cloud_lite_at_[3] = {};
    bool cloud_no_old_ = true;
    std::uint64_t cloud_field_ = 0;
    double cloud_t_ = 0.0;   // B264: the time of the drift, in fields (between two fields while the camera smoothing is on)
    float cloud_time_ = 0.0f;
    float cloud_speed_ = 1.0f;   // B262: how much faster than 1x the drift runs just now
    float moon_dir_[3] = {};   // game world, y UP
    bool moon_known_ = false;

    // B242: the four images, large or 8 x 8 stand-ins; false = refused (nothing is left allocated)
    bool cloud_images(bool full) {
        if (full && test_alloc_fail("clouds")) return false;
        const std::uint32_t w = full ? kCloudW : 8, h = full ? kCloudH : 8, m = full ? kCloudMap : 8, n = full ? kCloudNoise : 8, fw = full ? kCloudField : 8;
        const VkFormat fmt[4] = {VK_FORMAT_R16G16B16A16_SFLOAT, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
        for (int k = 0; k < 4; ++k) {
            VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ii.imageType = k == 2 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D, ii.format = fmt[k], ii.mipLevels = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT, ii.tiling = VK_IMAGE_TILING_OPTIMAL;
            ii.extent = k == 0 ? VkExtent3D{w, h, 1} : k == 1 ? VkExtent3D{m, m, 1} : k == 2 ? VkExtent3D{n, n, n} : VkExtent3D{fw, fw, 1};
            ii.arrayLayers = k == 0 ? 3 : 1;
            ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
            bool ok = vkCreateImage(dev_, &ii, nullptr, &cloud_img_[k]) == VK_SUCCESS;
            if (ok) {
                VkMemoryRequirements rq;
                vkGetImageMemoryRequirements(dev_, cloud_img_[k], &rq);
                VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
                ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
                ok = vkAllocateMemory(dev_, &ai, nullptr, &cloud_mem_[k]) == VK_SUCCESS && vkBindImageMemory(dev_, cloud_img_[k], cloud_mem_[k], 0) == VK_SUCCESS;
            }
            if (ok) {
                VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
                vi.image = cloud_img_[k], vi.viewType = k == 0 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : k == 2 ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D, vi.format = fmt[k];
                vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, k == 0 ? 3u : 1u};
                ok = vkCreateImageView(dev_, &vi, nullptr, &cloud_view_[k]) == VK_SUCCESS;
            }
            if (!ok) { cloud_images_free(); return false; }
        }
        return true;
    }
    void cloud_images_free() {
        for (int k = 0; k < 4; ++k) {
            if (cloud_view_[k]) vkDestroyImageView(dev_, cloud_view_[k], nullptr);
            if (cloud_img_[k]) vkDestroyImage(dev_, cloud_img_[k], nullptr);
            if (cloud_mem_[k]) vkFreeMemory(dev_, cloud_mem_[k], nullptr);
            cloud_view_[k] = VK_NULL_HANDLE, cloud_img_[k] = VK_NULL_HANDLE, cloud_mem_[k] = VK_NULL_HANDLE;
        }
    }
    void cloud_no_memory() {
        cloud_on_ = false;
        std::fprintf(stderr, "[skyo-cloud] not enough graphics memory for the cloud pictures: the new clouds are OFF (the game's own are drawn)\n");
    }
    // after the frame's fence, before the command buffer is begun: a grey sky with "Clouds: None" needs the large pictures now
    void cloud_poll() {
        if (!cloud_want_full_ || cloud_full_img_ || !cloud_on_) return;
        vkDeviceWaitIdle(dev_);
        cloud_images_free();
        cloud_full_img_ = cloud_images(true);
        if (!cloud_full_img_) {
            cloud_no_memory();
            if (!cloud_images(false)) fail("vkAllocateMemory(cloud stand-ins) failed");
        }
        for (int i = 0; i < 8; ++i) cloud_bind(smp_sets_[i], 4);
        if (sea2_set_) cloud_bind(sea2_set_, 6);
        if (cloud_set_) cloud_write_set();
        cloud_want_full_ = false, cloud_fresh_ = false, cloud_noise_done_ = false, cloud_full_ = true, cloud_field_cover_ = -1.0f, cloud_bake_ = 0, cloud_map_cover_ = -1.0f;
        if (cloud_full_img_) std::fprintf(stderr, "[skyo-cloud] the cloud pictures are made now (grey sky)\n");
    }
    void cloud_create() {
        cloud_on_ = sky_on_ && skyo::sky::env_on("SKYO_VR_CLOUDS");
        cloud_shadows_ = skyo::sky::env_on("SKYO_VR_CLOUD_SHADOWS");
        // the player's "Clouds" option: fair weather only
        static const float kAmount[4] = {0.0f, 0.19f, 0.40f, 0.62f};
        cloud_amount_ = std::min(3, std::max(0, static_cast<int>(skyo::sky::env_f("SKYO_VR_CLOUD_AMOUNT", 2.0f) + 0.5f)));
        cloud_cover_ = kAmount[cloud_amount_];
        cloud_variant_ = std::min(2, std::max(0, static_cast<int>(skyo::sky::env_f("SKYO_VR_CLOUD_VARIANT", 1.0f) + 0.5f)));
        cloud_look_ = std::min(3, std::max(1, static_cast<int>(skyo::sky::env_f("SKYO_VR_CLOUD_LOOK", 2.0f) + 0.5f)));
        cloud_look_field_ = cloud_look_bake_ = cloud_look_;
        std::fprintf(stderr, "[skyo-cloud] SKYO_VR_CLOUD_LOOK %d (key N: 1 loose groups, 2 large groups, 3 medium groups)\n", cloud_look_);
        // B242: with "Clouds: None" the large pictures are only made when a grey sky first needs them (cloud_poll)
        cloud_full_img_ = cloud_on_ && cloud_amount_ > 0 && cloud_images(true);
        if (cloud_on_ && cloud_amount_ > 0 && !cloud_full_img_) cloud_no_memory();
        if (!cloud_full_img_ && !cloud_images(false)) fail("vkAllocateMemory(cloud stand-ins) failed");
        for (int k = 0; k < 2; ++k) {
            VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
            si.magFilter = si.minFilter = VK_FILTER_LINEAR;
            si.addressModeU = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
            si.addressModeV = k == 0 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
            vk_check(vkCreateSampler(dev_, &si, nullptr, &cloud_smp_[k]), "vkCreateSampler(clouds)");
        }
        std::fprintf(stderr, "[skyo-cloud] SKYO_VR_CLOUDS %s | cloud shadows %s | amount %d (SKYO_VR_CLOUD_AMOUNT), cover on a clear day %.2f | version %d | pictures %s (%u x %u)\n", cloud_on_ ? "ON" : "off", cloud_on_ && cloud_shadows_ ? "ON" : "off", cloud_amount_, cloud_cover_, cloud_variant_, cloud_full_img_ ? "made" : "not made", kCloudW, kCloudH);
    }
    // the pictures and the map as bindings first, first + 1 of a set that reads the sky (layout: GENERAL throughout)
    void cloud_bind(VkDescriptorSet set, std::uint32_t first) {
        const VkDescriptorImageInfo ii[2] = {{cloud_smp_[0], cloud_view_[0], VK_IMAGE_LAYOUT_GENERAL}, {cloud_smp_[1], cloud_view_[1], VK_IMAGE_LAYOUT_GENERAL}};
        VkWriteDescriptorSet w[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        for (int k = 0; k < 2; ++k) w[k].dstSet = set, w[k].dstBinding = first + k, w[k].descriptorCount = 1, w[k].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, w[k].pImageInfo = &ii[k];
        vkUpdateDescriptorSets(dev_, 2, w, 0, nullptr);
    }
    void cloud_images_ready() {   // once, in the first frame's command buffer
        if (cloud_fresh_) return;
        cloud_fresh_ = true;
        VkImageMemoryBarrier b[4];
        for (int k = 0; k < 4; ++k) {
            b[k] = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
            b[k].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b[k].newLayout = VK_IMAGE_LAYOUT_GENERAL, b[k].image = cloud_img_[k];
            b[k].srcQueueFamilyIndex = b[k].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[k].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            b[k].subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, k == 0 ? 3u : 1u};
        }
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 4, b);
    }
    void cloud_pipeline() {
        if (cloud_pipe_ != VK_NULL_HANDLE) return;
        const VkShaderStageFlags cs = VK_SHADER_STAGE_COMPUTE_BIT;
        const VkDescriptorSetLayoutBinding b[7] = {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, cs, nullptr}, {1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, cs, nullptr}, {2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, cs, nullptr},
                                                   {3, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, cs, nullptr}, {4, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, cs, nullptr},
                                                   {5, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, cs, nullptr}, {6, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, cs, nullptr}};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 7, dl.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &cloud_dsl_), "vkCreateDescriptorSetLayout(clouds)");
        const VkPushConstantRange pr{cs, 0, 48};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 1, pl.pSetLayouts = &cloud_dsl_, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &cloud_pl_), "vkCreatePipelineLayout(clouds)");
        VkComputePipelineCreateInfo pi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        pi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT, pi.stage.module = shader(k_cloud_comp_spv, sizeof k_cloud_comp_spv), pi.stage.pName = "main";
        pi.layout = cloud_pl_;
        vk_check(vkCreateComputePipelines(dev_, pcache_, 1, &pi, nullptr, &cloud_pipe_), "vkCreateComputePipelines(clouds)");
        pi.stage.module = shader(k_cloud_storm_comp_spv, sizeof k_cloud_storm_comp_spv);
        vk_check(vkCreateComputePipelines(dev_, pcache_, 1, &pi, nullptr, &cloud_storm_pipe_), "vkCreateComputePipelines(storm clouds)");
        const VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 1, dpi.poolSizeCount = 3, dpi.pPoolSizes = ps;
        vk_check(vkCreateDescriptorPool(dev_, &dpi, nullptr, &cloud_dp_), "vkCreateDescriptorPool(clouds)");
        VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        a.descriptorPool = cloud_dp_, a.descriptorSetCount = 1, a.pSetLayouts = &cloud_dsl_;
        vk_check(vkAllocateDescriptorSets(dev_, &a, &cloud_set_), "vkAllocateDescriptorSets(clouds)");
        {   // the copy of the sky values that a picture is lit by
            VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            bc.size = sizeof(skyo::sky::Block), bc.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            vk_check(vkCreateBuffer(dev_, &bc, nullptr, &cloud_ubo_), "vkCreateBuffer(clouds)");
            VkMemoryRequirements rq;
            vkGetBufferMemoryRequirements(dev_, cloud_ubo_, &rq);
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            vk_check(vkAllocateMemory(dev_, &ai, nullptr, &cloud_ubo_mem_), "vkAllocateMemory(clouds)");
            vkBindBufferMemory(dev_, cloud_ubo_, cloud_ubo_mem_, 0);
        }
        cloud_write_set();
    }
    void cloud_write_set() {
        const VkDescriptorImageInfo smp{cloud_smp_[1], cloud_view_[2], VK_IMAGE_LAYOUT_GENERAL}, no{VK_NULL_HANDLE, cloud_view_[2], VK_IMAGE_LAYOUT_GENERAL}, pic{VK_NULL_HANDLE, cloud_view_[0], VK_IMAGE_LAYOUT_GENERAL}, map{VK_NULL_HANDLE, cloud_view_[1], VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorImageInfo fs{cloud_smp_[1], cloud_view_[3], VK_IMAGE_LAYOUT_GENERAL}, fi{VK_NULL_HANDLE, cloud_view_[3], VK_IMAGE_LAYOUT_GENERAL};
        const VkDescriptorBufferInfo ub{cloud_ubo_, 0, sizeof(skyo::sky::Block)};
        const VkDescriptorImageInfo *img[7] = {&smp, &no, &pic, nullptr, &map, &fs, &fi};
        const VkDescriptorType type[7] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE};
        VkWriteDescriptorSet w[7];
        for (int k = 0; k < 7; ++k) {
            w[k] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w[k].dstSet = cloud_set_, w[k].dstBinding = k, w[k].descriptorCount = 1, w[k].descriptorType = type[k];
            if (k == 3) w[k].pBufferInfo = &ub;
            else w[k].pImageInfo = img[k];
        }
        vkUpdateDescriptorSets(dev_, 7, w, 0, nullptr);
    }
    void cloud_barrier() {
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        m.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, m.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    }
    void cloud_dispatch(float mode, int layer, const CloudShot &s, float cover, int x0, int y0, int sw, int sh, std::uint32_t gx, std::uint32_t gy, std::uint32_t gz) {
        struct { float eye[4], wind[4]; std::int32_t rect[4]; } pc{{static_cast<float>(s.p[0]), static_cast<float>(s.p[1]), static_cast<float>(s.p[2]), cover}, {s.wind[0], s.wind[1], static_cast<float>(layer), mode + (cloud_storm_ ? 0.0f : 8.0f * static_cast<float>(cloud_variant_) + 64.0f * static_cast<float>(cloud_look_field_))}, {x0, y0, sw, sh}};
        vkCmdPushConstants(cmd_, cloud_pl_, VK_SHADER_STAGE_COMPUTE_BIT, 0, 48, &pc);
        vkCmdDispatch(cmd_, gx, gy, gz);
    }
    void cloud_render_strip(int layer, std::uint32_t strip, float cover) {
        const std::uint32_t sw = kCloudW / kCloudStrips;
        cloud_dispatch(1.0f, layer, cloud_shot_[layer], cover, static_cast<int>(strip * sw), 0, kCloudW, kCloudH, sw / 8, kCloudH / 8, 1);
    }

    // where the game draws its moon (an untextured fan in the sky list): kept in world axes, so that ours stays when the game's window has moved on
    void cloud_find_moon() {
        double s[3] = {};
        std::uint32_t n = 0;
        for (const Draw &d : mesh_->sky) {
            if (d.key.tme) continue;
            for (std::uint32_t i = d.first; i < d.first + d.count && i < mesh_->verts.size(); ++i, ++n) {
                const Vertex &v = mesh_->verts[i];
                const double l = std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z);
                if (l > 1e-6) s[0] += v.x / l, s[1] += v.y / l, s[2] += v.z / l;
            }
        }
        if (n < 24) return;
        double w[3];
        for (int j = 0; j < 3; ++j) w[j] = sky_ray_[j * 3 + 0] * s[0] + sky_ray_[j * 3 + 1] * s[1] + sky_ray_[j * 3 + 2] * s[2];
        const double l = std::sqrt(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
        if (l < 1e-9) return;
        moon_dir_[0] = static_cast<float>(w[0] / l), moon_dir_[1] = static_cast<float>(-w[1] / l), moon_dir_[2] = static_cast<float>(w[2] / l);
        if (!moon_known_) std::fprintf(stderr, "[skyo-cloud] the game's moon at field %llu: azimuth %.0f, elevation %.1f deg\n", static_cast<unsigned long long>(mesh_->field), std::atan2(moon_dir_[0], moon_dir_[2]) * 57.29578f, std::asin(std::min(1.0f, std::max(-1.0f, moon_dir_[1]))) * 57.29578f);
        moon_known_ = true;
    }

    // paused = only no new picture from the game (pause menu): the clouds are kept as they are (B242)
    void cloud_off(skyo::sky::Block &B, bool paused) {
        cloud_now_ = false, cloud_paused_ = paused;
        if (!paused) cloud_full_ = true;
        B.cl[0] = B.cl[1] = 0.0f, B.wnd[3] = 0.0f, B.moon[3] = 0.0f;
    }

    // the values the pictures being made are lit by: B as it is now
    void cloud_take_light(const skyo::sky::Block &B) {
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        m.srcAccessMask = VK_ACCESS_UNIFORM_READ_BIT, m.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
        static_assert(sizeof(skyo::sky::Block) <= 65536 && sizeof(skyo::sky::Block) % 4 == 0, "vkCmdUpdateBuffer");
        vkCmdUpdateBuffer(cmd_, cloud_ubo_, 0, sizeof(skyo::sky::Block), &B);
        m.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, m.dstAccessMask = VK_ACCESS_UNIFORM_READ_BIT;
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
    }

    // once per frame after the sky table: stars, moon, the light on the clouds, the next strip of the next picture
    void cloud_frame(skyo::sky::Block &B, const float *sun, float el, float overcast, float lift) {
        (void)lift;
        const float deg = 57.29578f, eld = skyo::sky::dusk_el(el) * deg;
        const float night = skyo::sky::smooth(-2.0f, -7.0f, eld), ov = skyo::sky::smooth(0.1f, 0.7f, overcast);
        // stars: ours at night, unless the game's stars are switched off
        const bool stars_wanted = !(env("SKYO_VR_STARS") && std::atoi(env("SKYO_VR_STARS")) == 0);
        B.wnd[3] = stars_wanted ? night * (1.0f - ov) : 0.0f;
        if (cloud_paused_) cloud_paused_ = false, cloud_field_ = mesh_->field, cloud_t_ = static_cast<double>(mesh_->field);
        // (our pause holds a picture a few fields older than the last one drawn: a short step back is not a new place)
        if (mesh_->field + 60 < cloud_field_ || mesh_->field > cloud_field_ + 600) cloud_no_old_ = true, moon_known_ = false, cloud_full_ = true;
        if (night > 0.0f) cloud_find_moon();
        // most stages have no moon of the game's (none in Free Flight): then ours hangs low in the north-north-east (SKYO_VR_SKY_MOON=0: only where the game has one)
        if (!moon_known_ && skyo::sky::env_on("SKYO_VR_SKY_MOON")) moon_dir_[0] = 0.4781f, moon_dir_[1] = 0.2924f, moon_dir_[2] = 0.8282f;
        const bool moon = (moon_known_ || skyo::sky::env_on("SKYO_VR_SKY_MOON")) && night > 0.5f && moon_dir_[1] > -0.02f;
        B.moon[0] = moon_dir_[0], B.moon[1] = moon_dir_[1], B.moon[2] = moon_dir_[2], B.moon[3] = moon && overcast < 0.6f ? 1.0f : 0.0f;
        // the light on the clouds: the sun, or the moon (or a fixed high light) at night. The cloud layer is high and keeps the sun a little longer than the ground
        float lite[3] = {sun[0], std::max(sun[1], 0.06f), sun[2]}, col[3];
        const float sunk = skyo::sky::smooth(-5.0f, 3.0f, eld);
        const float day = skyo::sky::smooth(4.0f, 24.0f, eld);
        const float warm[3] = {1.15f, 0.62f, 0.28f}, white[3] = {1.02f, 0.97f, 0.90f};
        for (int k = 0; k < 3; ++k) col[k] = (warm[k] + (white[k] - warm[k]) * day) * sunk;
        if (night > 0.0f) {
            const float m[3] = {0.030f, 0.043f, 0.075f};
            for (int k = 0; k < 3; ++k) col[k] += (m[k] - col[k]) * night;
            const float md[3] = {moon ? moon_dir_[0] : 0.4f, moon ? std::max(moon_dir_[1], 0.25f) : 0.6f, moon ? moon_dir_[2] : -0.6f};
            float m2[3] = {md[0], md[1], md[2]};
            if (nm_on_) {   // B246: lit from the drawn moon's side; before it has risen and after it has set, from the side away from the sun (where it rises and sets)
                const float h = std::max(1e-6f, std::sqrt(sun[0] * sun[0] + sun[2] * sun[2]));
                const float away[3] = {-sun[0] / h, 0.25f, -sun[2] / h};
                const float up[3] = {nm_dir_[0], std::max(nm_dir_[1], 0.25f), nm_dir_[2]};
                for (int k = 0; k < 3; ++k) m2[k] = away[k] + (up[k] - away[k]) * nm_k_;
            }
            for (int k = 0; k < 3; ++k) lite[k] += (m2[k] - lite[k]) * night;
        }
        const float l = std::max(1e-6f, std::sqrt(lite[0] * lite[0] + lite[1] * lite[1] + lite[2] * lite[2]));
        for (int k = 0; k < 3; ++k) lite[k] /= l, col[k] *= 1.0f - 0.82f * ov;
        B.lite[0] = lite[0], B.lite[1] = lite[1], B.lite[2] = lite[2], B.lite[3] = ov;
        B.litec[0] = col[0], B.litec[1] = col[1], B.litec[2] = col[2], B.litec[3] = 0.0f;

        cloud_now_ = cloud_on_;
        if (cloud_on_ && !cloud_full_img_ && ov > 0.0f) cloud_want_full_ = true;   // made before the next picture
        if (!cloud_on_ || !cloud_full_img_) {
            B.cl[0] = B.cl[1] = 0.0f, B.wnd[2] = 0.0f;
            cloud_field_ = mesh_->field, cloud_t_ = static_cast<double>(mesh_->field);
            return;
        }
        // drift: the game's wind, plus a gentle breeze so that calm missions move too; by the game's field count, so a replay shows the same sky
        // B264: while the camera smoothing is on (SKYO_VR_SMOOTH), the drift is taken at the same sample time, so it moves at every displayed frame and not only
        // at every game field (SKYO_VR_CLOUD_SMOOTH=0: by fields). A small step back (smoothing going on or off) holds the clouds until the time has caught up.
        static const bool smooth_drift = skyo::sky::env_on("SKYO_VR_CLOUD_SMOOTH");
        double t = static_cast<double>(mesh_->field);
        if (smooth_drift && sm_active_ && std::fabs(sm_phi_ - t) < 30.0) t = sm_phi_;
        double df = 0.0;
        if (t > cloud_t_ && t < cloud_t_ + 600.0) df = t - cloud_t_, cloud_t_ = t;
        else if (t >= cloud_t_ + 600.0 || t < cloud_t_ - 30.0) cloud_t_ = t;
        cloud_field_ = mesh_->field;
        const float dt = static_cast<float>(df / 59.94);
        cloud_time_ += dt;
        // B262: the drift runs with the clock control (Page Up / Page Down, PC OPTIONS), up to SKYO_VR_CLOUD_DRIFT_MAX times (0 = as before): faster and the
        // pictures, made over several frames, would smear. "stop" and the mission's own clock drift as 1x. A change of speed is taken over about two seconds.
        // Only the drift (which the cloud shadows share) is faster; the slow change of the clouds' shape (cloud_time_) is not.
        static const float drift_max = std::min(60.0f, std::max(0.0f, skyo::sky::env_f("SKYO_VR_CLOUD_DRIFT_MAX", 20.0f)));
        float want = 1.0f;
        if (drift_max > 1.0f && skyo::opt::g_clk_on.load() && skyo::opt::g_clk_active.load()) {
            const int i = skyo::opt::g_clk_idx.load();
            want = std::min(drift_max, i >= 4 ? 3600.0f : i == 3 ? 600.0f : i == 2 ? 60.0f : 1.0f);
        }
        const float was = cloud_speed_;
        cloud_speed_ += (want - cloud_speed_) * std::min(1.0f, dt / 0.7f);
        if (std::fabs(want - cloud_speed_) < 0.02f) cloud_speed_ = want;
        if (was == 1.0f && cloud_speed_ != 1.0f) std::fprintf(stderr, "[skyo-cloud] drift follows the clock at field %llu: up to %.0fx (SKYO_VR_CLOUD_DRIFT_MAX=%.0f, 0 = off)\n", static_cast<unsigned long long>(mesh_->field), want, drift_max);
        const float ddt = dt * cloud_speed_;
        cloud_wind_[0] += (skyo::wind::sway_wx().load(std::memory_order_relaxed) + 6.0f) * ddt;
        cloud_wind_[1] += (skyo::wind::sway_wz().load(std::memory_order_relaxed) + 3.0f) * ddt;
        const double eye[3] = {mesh_->far_eye[0], -mesh_->far_eye[1], mesh_->far_eye[2]};
        // under a grey sky the game's weather says how much cloud there is, whatever the player chose
        const float cover = std::max(cloud_cover_, ov);
        // after a jump (load, warp) the old pictures are of another place: catch up with several strips a frame and fade the clouds in
        const bool jumped = std::fabs(cloud_prev_eye_[0] - eye[0]) > 700.0 || std::fabs(cloud_prev_eye_[1] - eye[1]) > 500.0 || std::fabs(cloud_prev_eye_[2] - eye[2]) > 700.0;
        const bool far_jump = std::fabs(cloud_prev_eye_[0] - eye[0]) > 4000.0 || std::fabs(cloud_prev_eye_[2] - eye[2]) > 4000.0;   // nearer jumps (camera cuts) keep the old picture until the new one is there
        for (int k = 0; k < 3; ++k) cloud_prev_eye_[k] = eye[k];
        if (cloud_full_ || jumped) {
            if (cloud_full_ || far_jump) cloud_have_ = false, cloud_fade_ = 0.0f;
            cloud_burst_ = true, cloud_full_ = false, cloud_begun_ = false, cloud_strip_ = 0;
            if (++cloud_bursts_ <= 40 || cloud_bursts_ % 20 == 0)
                std::fprintf(stderr, "[skyo-cloud] new place, clouds caught up (%u) at field %llu: eye %.0f %.0f %.0f, cover %.2f\n", cloud_bursts_, static_cast<unsigned long long>(mesh_->field), eye[0], eye[1], eye[2], cover);
        }
        // cl.x 2 = B262, at night thick cloud hides the moon and the stars (cloud.comp, sky.frag); 1 = as before (SKYO_VR_CLOUD_NIGHT=0)
        static const bool night_opaque = skyo::sky::env_on("SKYO_VR_CLOUD_NIGHT");
        B.cl[0] = night_opaque ? 2.0f : 1.0f, B.cl[3] = cover;
        B.cam[0] = static_cast<float>(eye[0]), B.cam[1] = static_cast<float>(eye[1]), B.cam[2] = static_cast<float>(eye[2]), B.cam[3] = cloud_time_;
        B.wnd[0] = cloud_wind_[0], B.wnd[1] = cloud_wind_[1];
        {   // TEST ONLY: SKYO_VR_CLOUD_TRACE=<file> = one line for each picture drawn: time ms, field, drift time, smoothing on, drift x, drift z
            static const char *const path = std::getenv("SKYO_VR_CLOUD_TRACE");
            static std::FILE *const tf = path && *path ? std::fopen(path, "w") : nullptr;
            if (tf) std::fprintf(tf, "%.3f %llu %.4f %d %.4f %.4f\n", static_cast<double>(now_ns()) / 1e6, static_cast<unsigned long long>(mesh_->field), cloud_t_, sm_active_ ? 1 : 0, cloud_wind_[0], cloud_wind_[1]);
        }
#ifdef _WIN32
        {   // B249: key N = the next cloud look, its name over the picture (only when our window is in front)
            DWORD front = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &front);
            const bool k = front == GetCurrentProcessId() && (GetAsyncKeyState('N') & 0x8000) != 0;
            if (k && !cloud_key_was_) {
                static const char *const kName[3] = {"1: LOOSE GROUPS", "2: LARGE GROUPS", "3: MEDIUM GROUPS"};
                cloud_look_ = cloud_look_ % 3 + 1;
                skyo::opt::toast(std::string("CLOUDS ") + kName[cloud_look_ - 1], 9, 3000);
                std::fprintf(stderr, "[skyo-cloud] key N: look %d at field %llu\n", cloud_look_, static_cast<unsigned long long>(mesh_->field));
            }
            cloud_key_was_ = k;
        }
#endif
        {   // TEST ONLY (hidden runs cannot press keys): SKYO_VR_CLOUD_LOOK_CYCLE=<fields> steps the look as key N does; never set by a launcher
            static const int cyc = static_cast<int>(skyo::sky::env_f("SKYO_VR_CLOUD_LOOK_CYCLE", 0.0f));
            static std::uint64_t at = 0;
            if (cyc > 0 && mesh_->flight) {
                if (!at) at = mesh_->field;
                else if (mesh_->field - at >= static_cast<std::uint64_t>(cyc)) at = mesh_->field, cloud_look_ = cloud_look_ % 3 + 1, std::fprintf(stderr, "[skyo-cloud] test cycle: look %d at field %llu\n", cloud_look_, static_cast<unsigned long long>(mesh_->field));
            }
        }
        B.w2[3] = cover > 0.82f ? 0.0f : cloud_base_off(cloud_look_field_);
        const float base_off = B.w2[3];
        const float share = 1.0f - skyo::sky::smooth(2950.0f + base_off, 3280.0f + base_off, static_cast<float>(eye[1]));   // near the layer the clouds thin away: nothing is ever hidden from a climbing plane
        const float by_day = skyo::sky::smooth(2.0f, 14.0f, eld) * (1.0f - skyo::sky::smooth(0.3f, 0.8f, overcast));
        B.litec[3] = skyo::sky::smooth(6.0f, 22.0f, eld);

        // under a closed grey sky the storm deck (its own shader): the field and the shadow map are made again on the change
        const bool storm = cover > 0.82f;
        if (storm != cloud_storm_) {
            cloud_storm_ = storm;
            cloud_field_cover_ = -1.0f, cloud_bake_ = 0, cloud_begun_ = false, cloud_strip_ = 0, cloud_burst_ = true, cloud_map_cover_ = -1.0f;
        }

        cloud_pipeline();
        cloud_barrier();
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_COMPUTE, cloud_storm_ ? cloud_storm_pipe_ : cloud_pipe_);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_COMPUTE, cloud_pl_, 0, 1, &cloud_set_, 0, nullptr);
        if (!cloud_noise_done_) {
            cloud_noise_done_ = true;
            cloud_dispatch(0.0f, 0, cloud_shot_[0], 0.0f, 0, 0, 0, 0, kCloudNoise / 8, kCloudNoise / 8, kCloudNoise);
            cloud_barrier();
        }
        // the next picture. When the amount of cloud has changed, first the field of clouds again, a slice a frame (nothing reads it meanwhile)
        std::uint32_t todo = cloud_burst_ ? 4u : 1u;
        const bool light_fast = lite[0] * cloud_lite_at_[0] + lite[1] * cloud_lite_at_[1] + lite[2] * cloud_lite_at_[2] < 0.9990f;   // over 2.5 degrees since this picture was begun
        if (light_fast) todo = std::max(todo, 2u);
        // the light has turned right round (the clock was set): begin again and make the next two pictures fast, so that the old light is soon gone; still no long frame
        if (cloud_begun_ && lite[0] * cloud_lite_at_[0] + lite[1] * cloud_lite_at_[1] + lite[2] * cloud_lite_at_[2] < 0.94f) cloud_hurry_ = 2, cloud_begun_ = false, cloud_strip_ = 0;
        if (cloud_hurry_ > 0) todo = std::max(todo, 4u);
        bool baking = false;
        {
            const int want_look = cover > 0.82f || ov > 0.05f ? 1 : cloud_look_;   // B249: overcast and storm skies stay as they were
            if (cloud_bake_ == 0 && !cloud_begun_ && (std::fabs(cover - cloud_field_cover_) > 0.015f || want_look != cloud_look_field_)) cloud_bake_ = 1, cloud_bake_cover_ = cover, cloud_look_bake_ = want_look;
            if (cloud_bake_ > 0) {
                baking = true;
                const int shown = cloud_look_field_;
                cloud_look_field_ = cloud_look_bake_;   // the field's dispatches carry the look being made
                for (std::uint32_t n = 0; n < (cloud_burst_ ? 4u : 1u) && cloud_bake_ <= kFieldSlices; ++n, ++cloud_bake_) {
                    CloudShot o{};
                    o.p[0] = 1.0f;   // cloud size
                    const std::uint32_t rows = kCloudField / kFieldSlices;
                    cloud_dispatch(3.0f, 0, o, cloud_bake_cover_, 0, static_cast<int>((cloud_bake_ - 1) * rows), kCloudField, kCloudField, kCloudField / 8, rows / 8, 1);
                }
                if (cloud_bake_ > kFieldSlices) cloud_bake_ = 0, cloud_field_cover_ = cloud_bake_cover_, cloud_map_cover_ = -1.0f;
                else cloud_look_field_ = shown;
                cloud_barrier();
            }
        }
        B.cl[2] = cloud_no_old_ ? 1.0f : static_cast<float>(cloud_strip_) / kCloudStrips;
        if (!baking) {
            if (!cloud_begun_) {
                cloud_begun_ = true;
                for (int k = 0; k < 3; ++k) cloud_shot_[cloud_back_].p[k] = eye[k], cloud_lite_at_[k] = lite[k];
                cloud_shot_[cloud_back_].wind[0] = cloud_wind_[0], cloud_shot_[cloud_back_].wind[1] = cloud_wind_[1];
                cloud_cover_now_ = cloud_field_cover_;
                cloud_take_light(B);
            }
            for (std::uint32_t n = 0; n < todo && cloud_strip_ < kCloudStrips; ++n, ++cloud_strip_) cloud_render_strip(cloud_back_, cloud_strip_, cloud_cover_now_);
            B.cl[2] = cloud_no_old_ ? 1.0f : static_cast<float>(cloud_strip_) / kCloudStrips;
            if (cloud_strip_ >= kCloudStrips) {   // the new one is ready: it fades in while the next is made
                const int done = cloud_back_;
                cloud_back_ = cloud_old_, cloud_old_ = cloud_cur_, cloud_cur_ = done;
                cloud_strip_ = 0, cloud_begun_ = false;
                cloud_no_old_ = !cloud_have_;
                B.cl[2] = cloud_no_old_ ? 1.0f : 0.0f;
                cloud_have_ = true, cloud_burst_ = false;
                if (cloud_hurry_ > 0) --cloud_hurry_;
                if (cloud_pictures_++ == 0) std::fprintf(stderr, "[skyo-cloud] first picture ready at field %llu: light elevation %.1f deg, azimuth %.0f\n", static_cast<unsigned long long>(mesh_->field), std::asin(lite[1]) * deg, std::atan2(lite[0], lite[2]) * deg);
            }
        }
        cloud_fade_ = cloud_have_ ? std::min(1.0f, cloud_fade_ + 1.0f / 30.0f) : 0.0f;
        B.wnd[2] = share * cloud_fade_;
        B.cl[1] = cloud_shadows_ && cloud_have_ ? 0.42f * by_day * B.wnd[2] : 0.0f;
        // the shadow map: only when the light or the amount of cloud has changed
        if (!baking && cloud_have_ && by_day > 0.0f && (std::fabs(cloud_cover_now_ - cloud_map_cover_) > 0.015f || lite[0] * cloud_map_lite_[0] + lite[1] * cloud_map_lite_[1] + lite[2] * cloud_map_lite_[2] < 0.99996f)) {
            cloud_map_cover_ = cloud_cover_now_;
            for (int k = 0; k < 3; ++k) cloud_map_lite_[k] = lite[k];
            CloudShot l{};
            for (int k = 0; k < 3; ++k) l.p[k] = lite[k];
            cloud_dispatch(2.0f, 0, l, cloud_cover_now_, 0, 0, kCloudMap, kCloudMap, kCloudMap / 8, kCloudMap / 8, 1);
        }
        cloud_barrier();
        // what the shaders need to read the pictures from where the camera is now
        auto shift = [&](int layer, float *out) {
            const CloudShot &s = cloud_shot_[layer];
            out[0] = static_cast<float>(eye[0] - s.p[0]) - (cloud_wind_[0] - s.wind[0]);
            out[1] = static_cast<float>(eye[1] - s.p[1]);
            out[2] = static_cast<float>(eye[2] - s.p[2]) - (cloud_wind_[1] - s.wind[1]);
            out[3] = static_cast<float>(layer);
        };
        shift(cloud_cur_, B.ra), shift(cloud_old_, B.rb);
    }

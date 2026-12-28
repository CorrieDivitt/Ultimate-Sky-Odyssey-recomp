// ------------------------------------------------------------------------------------------------ SKYO_VR_CLUTTER (B243, docs\CLUTTER.md): bushes, stones and grass tufts
// Included inside class Renderer after vr_forest.inc (uses try_buffer / free_buffer / fr_read_at / test_alloc_fail). Switch: SKYO_VR_CLUTTER 0..2 (default 1 = amount; 0 = off, nothing made).
// A worker thread reads the far land file round the eye and places the items (vr_clutter_gen.h, the code of the offline pictures); the render thread copies them into the next of three buffers.
// Any failed allocation or read switches off only this.
struct ClParams { std::uint32_t first[3][4]; float end[4], lod[4], wind[4], tune[4]; };
struct ClPC { float vp[16]; float org[4]; std::uint32_t draw[4]; float fog[4]; };
struct ClInst { float x, y, z, h, w, turn, seed; std::uint8_t r, g, b, var; float ux, uz; };
struct ClCell { float x0, z0, ymin, ymax; std::uint32_t first[3], count[3]; };
struct ClBatch { std::vector<ClInst> inst; std::vector<ClCell> cells; };
static constexpr std::uint32_t kClMax = 180000;   // items in one buffer (87,000 is the most seen offline)
bool cl_on_ = false;
float cl_amount_ = 1.0f;
VkBuffer cl_vb_[3] = {}, cl_shape_ = VK_NULL_HANDLE, cl_ubo_ = VK_NULL_HANDLE;
VkDeviceMemory cl_vb_mem_[3] = {}, cl_shape_mem_ = VK_NULL_HANDLE, cl_ubo_mem_ = VK_NULL_HANDLE, cl_atlas_mem_ = VK_NULL_HANDLE;
ClInst *cl_vb_ptr_[3] = {};
ClParams *cl_ubo_ptr_ = nullptr;
VkImage cl_atlas_ = VK_NULL_HANDLE;
VkImageView cl_atlas_view_ = VK_NULL_HANDLE;
VkDescriptorSetLayout cl_dsl_ = VK_NULL_HANDLE;
VkDescriptorPool cl_dp_ = VK_NULL_HANDLE;
VkDescriptorSet cl_set_ = VK_NULL_HANDLE;
VkPipelineLayout cl_layout_[2] = {};
VkPipeline cl_pipe_[2] = {}, cl_spot_[2] = {};
std::vector<ClCell> cl_cells_;
int cl_cur_ = 0, cl_wait_ = 0;
std::uint32_t cl_items_ = 0, cl_frames_ = 0;
std::thread cl_thread_;
std::mutex cl_m_;
std::condition_variable cl_cv_;
std::unique_ptr<ClBatch> cl_ready_batch_;
double cl_eye_[2] = {0, 0};
bool cl_want_ = false, cl_quit_ = false;
std::atomic<bool> cl_dead_{false};

void cl_free() {
    for (int i = 0; i < 3; ++i) free_buffer(cl_vb_[i], cl_vb_mem_[i]), cl_vb_ptr_[i] = nullptr;
    free_buffer(cl_shape_, cl_shape_mem_), free_buffer(cl_ubo_, cl_ubo_mem_);
    if (cl_atlas_view_) vkDestroyImageView(dev_, cl_atlas_view_, nullptr);
    if (cl_atlas_) vkDestroyImage(dev_, cl_atlas_, nullptr);
    if (cl_atlas_mem_) vkFreeMemory(dev_, cl_atlas_mem_, nullptr);
    cl_atlas_view_ = VK_NULL_HANDLE, cl_atlas_ = VK_NULL_HANDLE, cl_atlas_mem_ = VK_NULL_HANDLE;
}

// the leaf picture: the same staging as fr_create_atlas, into our own image
bool cl_create_atlas(const std::vector<std::vector<std::uint8_t>> &lv) {
    const VkImage keep_i = fr_atlas_;
    const VkImageView keep_v = fr_atlas_view_;
    const VkDeviceMemory keep_m = fr_atlas_mem_;
    fr_atlas_ = VK_NULL_HANDLE, fr_atlas_view_ = VK_NULL_HANDLE, fr_atlas_mem_ = VK_NULL_HANDLE;
    const bool ok = fr_create_atlas(lv, static_cast<std::uint32_t>(skyclutter::AW)) != 0;
    cl_atlas_ = fr_atlas_, cl_atlas_view_ = fr_atlas_view_, cl_atlas_mem_ = fr_atlas_mem_;
    fr_atlas_ = keep_i, fr_atlas_view_ = keep_v, fr_atlas_mem_ = keep_m;
    return ok;
}

void create_clutter() {
    const char *v = env("SKYO_VR_CLUTTER");
    cl_amount_ = static_cast<float>(std::min(2.0, std::max(0.0, env_num("SKYO_VR_CLUTTER", 1.0))));
    if ((v && v[0] == '0' && !v[1]) || cl_amount_ <= 0.0f) { std::fprintf(stderr, "[skyo-clutter] OFF: SKYO_VR_CLUTTER=0\n"); return; }
    if (!far_ready_ || !land_own_requested()) { std::fprintf(stderr, "[skyo-clutter] OFF: needs the far land and SKYO_VR_LAND_OWN=1\n"); return; }
    const std::string land = far_file_path();
    auto dir_of = [](const std::string &p) { const std::size_t k = p.find_last_of("/\\"); return k == std::string::npos ? std::string() : p.substr(0, k + 1); };
    // the same places as the forest, the ground and the far objects look in
    const std::string dir = env("SKYO_VR_FOREST_FILE") ? dir_of(env("SKYO_VR_FOREST_FILE")) : dir_of(land);
    const std::string gdir = env("SKYO_VR_GROUND_DIR") ? std::string(env("SKYO_VR_GROUND_DIR")) + "/" : dir_of(land);
    const std::string obj = env("SKYO_VR_FAROBJ_FILE") ? std::string(env("SKYO_VR_FAROBJ_FILE")) : dir_of(land) + "farobj.bin";
    const std::uint32_t chk = fr_ring_check();
    // ground_tex.bin (B240): kind | may_vary << 3 per land texture; ground.bin: the disc's ground code per triangle
    std::vector<std::uint8_t> gt;
    if (std::FILE *f = std::fopen((gdir + "ground_tex.bin").c_str(), "rb")) {
        std::uint8_t h[20] = {};
        if (fr_read_at(f, 0, h, 20) && !std::memcmp(h, "SKGT", 4) && rd32(h + 8) && rd32(h + 8) <= 65536 && rd32(h + 12) == chk) { gt.resize(rd32(h + 8)); if (!fr_read_at(f, 20, gt.data(), gt.size())) gt.clear(); }
        std::fclose(f);
    }
    if (gt.empty()) { std::fprintf(stderr, "[skyo-clutter] OFF: ground_tex.bin of this far land not found (SKYO_VR_GROUND_DIR; tools\\farland\\build_ground.py)\n"); return; }
    // the pictures: the forest's two leaf tiles when forest.bin is there, our own grass and thorns
    std::vector<std::uint8_t> forest;
    if (std::FILE *f = std::fopen((dir + "forest.bin").c_str(), "rb")) {
        std::uint8_t h[80] = {};
        if (fr_read_at(f, 0, h, 80) && !std::memcmp(h, "SKFT", 4) && rd32(h + 36) == 512) {
            forest.resize(512 * 512 * 4);
            if (!fr_read_at(f, rd64(h + 72) + 16ull * rd32(h + 16) + 8ull * rd32(h + 20), forest.data(), forest.size())) forest.clear();
        }
        std::fclose(f);
    }
    std::vector<std::vector<std::uint8_t>> atlas{skyclutter::make_atlas(forest.empty() ? nullptr : forest.data())};
    for (int w = skyclutter::AW; w > 8; w /= 2) atlas.push_back(skyclutter::half_atlas(atlas[0], atlas.back(), w));
    // the shapes, every variant padded to one length
    const skyclutter::Shapes S = skyclutter::make_shapes();
    std::vector<float> sv;
    ClParams P{};
    std::uint32_t at = 0;
    for (int kd = 0; kd < 3; ++kd)
        for (int l = 0; l < 2; ++l) {
            std::size_t n = 0;
            for (int var = 0; var < skyclutter::NVAR; ++var) n = std::max(n, S.m[kd][var % (kd == 0 ? skyclutter::NVAR : 3)][l].size());
            P.first[kd][l] = at, P.first[kd][2 + l] = static_cast<std::uint32_t>(n);
            for (int var = 0; var < skyclutter::NVAR; ++var) {
                const auto &m = S.m[kd][var % (kd == 0 ? skyclutter::NVAR : 3)][l];
                for (std::size_t i = 0; i < n; ++i) {
                    skyclutter::Vtx x{};
                    if (i < m.size()) x = m[i];
                    sv.insert(sv.end(), {x.p[0], x.p[1], x.p[2], x.shade, x.n[0], x.n[1], x.n[2], 0.0f, x.uv[0], x.uv[1], 0.0f, 0.0f});
                }
                at += static_cast<std::uint32_t>(n);
            }
        }
    void *mp = nullptr;
    bool ok = !test_alloc_fail("clutter");
    if (ok && !try_local_buffer("clutter shapes", sv.data(), sv.size() * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, cl_shape_, cl_shape_mem_)) {   // B282
        ok = try_buffer(sv.size() * 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true, cl_shape_, cl_shape_mem_, &mp);
        if (ok) std::memcpy(mp, sv.data(), sv.size() * 4);
    }
    ok = ok && try_buffer(sizeof(ClParams), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true, cl_ubo_, cl_ubo_mem_, &mp);
    if (ok) cl_ubo_ptr_ = static_cast<ClParams *>(mp), *cl_ubo_ptr_ = P;
    for (int i = 0; ok && i < 3; ++i) ok = try_buffer(sizeof(ClInst) * kClMax, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true, cl_vb_[i], cl_vb_mem_[i], reinterpret_cast<void **>(&cl_vb_ptr_[i]));
    ok = ok && cl_create_atlas(atlas);
    if (!ok) { cl_free(); std::fprintf(stderr, "[skyo-clutter] OFF: no graphics memory\n"); return; }

    const VkDescriptorSetLayoutBinding b[3] = {{0, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                               {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT, nullptr},
                                               {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.bindingCount = 3, dl.pBindings = b;
    vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &cl_dsl_), "vkCreateDescriptorSetLayout(clutter)");
    const VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1}, {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = 1, dp.poolSizeCount = 3, dp.pPoolSizes = ps;
    vk_check(vkCreateDescriptorPool(dev_, &dp, nullptr, &cl_dp_), "vkCreateDescriptorPool(clutter)");
    VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    a.descriptorPool = cl_dp_, a.descriptorSetCount = 1, a.pSetLayouts = &cl_dsl_;
    vk_check(vkAllocateDescriptorSets(dev_, &a, &cl_set_), "vkAllocateDescriptorSets(clutter)");
    const VkDescriptorImageInfo ii{VK_NULL_HANDLE, cl_atlas_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const VkDescriptorBufferInfo sbi{cl_shape_, 0, VK_WHOLE_SIZE}, ubi{cl_ubo_, 0, sizeof(ClParams)};
    VkWriteDescriptorSet w[3] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
    for (int i = 0; i < 3; ++i) w[i].dstSet = cl_set_, w[i].dstBinding = i, w[i].descriptorCount = 1;
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w[0].pImageInfo = &ii;
    w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[1].pBufferInfo = &sbi;
    w[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[2].pBufferInfo = &ubi;
    vkUpdateDescriptorSets(dev_, 3, w, 0, nullptr);
    const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(ClPC)};
    const VkDescriptorSetLayout sl[4] = {cl_dsl_, set_smp_, set_far_, sh_dsl_};
    for (int s = 0; s < (sh_ready_ && sh_dsl_ ? 2 : 1); ++s) {
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = s ? 4 : 3, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pcr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &cl_layout_[s]), "vkCreatePipelineLayout(clutter)");
        const VkShaderModule vs = s ? shader(k_clutter_sh_vert_spv, sizeof k_clutter_sh_vert_spv) : shader(k_clutter_vert_spv, sizeof k_clutter_vert_spv);
        const VkShaderModule fs = s ? shader(k_clutter_sh_frag_spv, sizeof k_clutter_sh_frag_spv) : shader(k_clutter_frag_spv, sizeof k_clutter_frag_spv);
        cl_pipe_[s] = cl_make_pipeline(cl_layout_[s], vs, fs, false);
        cl_spot_[s] = cl_make_pipeline(cl_layout_[s], vs, fs, true);
    }
    cl_on_ = true;
    cl_thread_ = std::thread([this, land, dir, obj, gt, chk] { cl_worker(land, dir, obj, gt, chk); });
    std::fprintf(stderr, "[skyo-clutter] ON: amount %.2f, leaf tiles %s (SKYO_VR_CLUTTER=0 off)\n", static_cast<double>(cl_amount_), forest.empty() ? "our own" : "the forest's");
}

VkPipeline cl_make_pipeline(VkPipelineLayout layout, VkShaderModule vs, VkShaderModule fs, bool spot) {
    VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
    const VkVertexInputBindingDescription bind{0, sizeof(ClInst), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription at[4] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 16}, {2, 0, VK_FORMAT_R8G8B8A8_UINT, 28}, {3, 0, VK_FORMAT_R32G32_SFLOAT, 32}};
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &bind, vin.vertexAttributeDescriptionCount = 4, vin.pVertexAttributeDescriptions = at;
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = 1, vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = samples_;
    ms.alphaToCoverageEnable = (!spot && a2c_on_) ? VK_TRUE : VK_FALSE;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = spot ? VK_FALSE : VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState cb{};
    cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    if (spot) cb.blendEnable = VK_TRUE, cb.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR, cb.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO, cb.colorBlendOp = VK_BLEND_OP_ADD,
              cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE, cb.alphaBlendOp = VK_BLEND_OP_ADD;
    VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    bs.attachmentCount = 1, bs.pAttachments = &cb;
    const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.stageCount = 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
    pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = layout, pi.renderPass = rp_;
    VkPipeline p = VK_NULL_HANDLE;
    skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv_str(spot ? "clutter spot" : "clutter"), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &p), "vkCreateGraphicsPipelines(clutter)"); return 0; });
    return p;
}

// ---------------------------------------------------------------- the worker: its own file handles, no Vulkan
struct ClChunk { std::uint16_t x, z; std::uint32_t nv, ni, ng; std::uint64_t vo, io, go; };
void cl_worker(const std::string &land, const std::string &dir, const std::string &obj, const std::vector<std::uint8_t> &gt, std::uint32_t chk) {
    namespace sc = skyclutter;
    try {
        std::FILE *f = std::fopen(land.c_str(), "rb");
        std::FILE *g = std::fopen((dir + "ground.bin").c_str(), "rb");
        std::uint8_t h[32] = {}, gh[32] = {};
        if (!f || !g || !fr_read_at(f, 0, h, 32) || std::memcmp(h, "SKFL", 4) || rd32(h + 4) != 3 || !fr_read_at(g, 0, gh, 32) || std::memcmp(gh, "SKGD", 4) || rd32(gh + 24) != chk) throw 1;
        const std::uint32_t nc = rd32(h + 8), nt = rd32(h + 12);
        std::vector<std::uint8_t> td(16ull * nt), cd(104ull * nc), gd(16ull * rd32(gh + 8));
        if (nt > 65536 || nc > 2800 || !fr_read_at(f, 32, td.data(), td.size()) || !fr_read_at(f, 32 + td.size(), cd.data(), cd.size()) || !fr_read_at(g, 32 + 4ull * rd32(gh + 12), gd.data(), gd.size())) throw 2;
        std::map<std::uint32_t, std::uint64_t> codes;   // chunk -> offset in ground.bin
        for (std::size_t i = 0; i < gd.size() / 16; ++i) codes[rd32(gd.data() + 16 * i)] = rd64(gd.data() + 16 * i + 8);
        std::vector<ClChunk> ch(nc);
        for (std::uint32_t i = 0; i < nc; ++i) {
            const std::uint8_t *p = cd.data() + 104ull * i;
            std::memcpy(&ch[i].x, p, 2), std::memcpy(&ch[i].z, p + 2, 2);
            ch[i].nv = rd32(p + 20), ch[i].ni = rd32(p + 24), ch[i].vo = rd64(p + 28), ch[i].io = rd64(p + 36), ch[i].ng = rd32(p + 92), ch[i].go = rd64(p + 96);
        }
        // what may grow on each land texture, and its colours (read when first met)
        std::vector<sc::Tex> tex(nt + 1);   // the last one: water, never eligible; it keeps what lies under a river free
        std::vector<char> have(nt, 0);
        static const int kScrub[] = {854, 941, 964, 968}, kField[] = {298, 300, 371, 128};
        static const int kCanopy[] = {1, 14, 17, 18, 19, 45, 46, 48, 49, 103, 104, 147, 212, 257, 302, 472, 474, 475, 476, 496, 591, 598, 685, 689, 730, 1398, 1399, 1485};   // build_forest.py CANOPY: the trees are there
        auto tex_of = [&](std::uint32_t t) {
            if (have[t]) return;
            have[t] = 1;
            sc::Tex &T = tex[t];
            const int kind = t < gt.size() ? gt[t] & 7 : 0, vary = t < gt.size() ? (gt[t] >> 3) & 1 : 0;
            T.ground = vary && kind >= 1 && kind <= 3 ? kind : 0;
            for (int i : kScrub) if (i == static_cast<int>(t)) T.ground = 6;
            for (int i : kField) if (i == static_cast<int>(t)) T.ground = 7;
            for (int i : kCanopy) if (i == static_cast<int>(t)) T.ground = 0;
            T.eligible = T.ground != 0;
            std::uint16_t w, hh;
            std::memcpy(&w, td.data() + 16ull * t, 2), std::memcpy(&hh, td.data() + 16ull * t + 2, 2);
            std::vector<std::uint8_t> px(4ull * w * hh);
            std::memset(T.thumb, 0, sizeof T.thumb);
            if (!w || !hh || !fr_read_at(f, rd64(td.data() + 16ull * t + 8), px.data(), px.size())) { T.eligible = 0; return; }
            for (int y = 0; y < 16; ++y)
                for (int x = 0; x < 16; ++x) {
                    const int x0 = x * w / 16, x1 = std::max(x0 + 1, (x + 1) * w / 16), y0 = y * hh / 16, y1 = std::max(y0 + 1, (y + 1) * hh / 16);
                    float s[3] = {0, 0, 0};
                    for (int j = y0; j < y1; ++j) for (int i = x0; i < x1; ++i) for (int c = 0; c < 3; ++c) s[c] += px[4ull * (static_cast<std::size_t>(j) * w + i) + c];
                    for (int c = 0; c < 3; ++c) T.thumb[y][x][c] = s[c] / ((x1 - x0) * (y1 - y0));
                }
        };
        sc::Keep keep;
        sc::add_runways(keep);
        // placed objects (farobj.bin): their ground stays free, more round a town
        if (std::FILE *o = std::fopen(obj.c_str(), "rb")) {
            std::uint8_t oh[48] = {};
            if (fr_read_at(o, 0, oh, 48)) {
                const std::uint32_t ont = rd32(oh + 8), onm = rd32(oh + 12), onr = rd32(oh + 16);
                std::map<std::uint32_t, float> rad;
                const std::uint64_t mo = 48 + 16ull * ont;
                for (std::uint32_t i = 0; i < onm && onm < 4096; ++i) {
                    std::uint8_t m[40];
                    if (!fr_read_at(o, mo + 40ull * i, m, 40)) break;
                    const std::uint32_t nv = rd32(m + 4);
                    std::vector<std::uint8_t> vb(28ull * std::min(nv, 200000u));
                    float r = 0;
                    if (fr_read_at(o, rd64(m + 16), vb.data(), vb.size()))
                        for (std::size_t q = 0; q + 28 <= vb.size(); q += 28) { float p[3]; std::memcpy(p, vb.data() + q, 12); r = std::max(r, std::sqrt(p[0] * p[0] + p[2] * p[2])); }
                    rad[rd32(m)] = r;
                }
                for (std::uint32_t i = 0; i < onr && onr < 100000; ++i) {
                    std::uint8_t m[40];
                    if (!fr_read_at(o, mo + 40ull * onm + 40ull * i, m, 40)) break;
                    std::uint16_t r[5]; float fl[7];
                    std::memcpy(r, m, 10), std::memcpy(fl, m + 12, 28);
                    if (r[4] == 328 || r[4] == 337) continue;
                    keep.objects.push_back({r[0] * 4000.0f + fl[0], r[1] * 4000.0f + fl[2], std::min(rad.count(r[4]) ? rad[r[4]] : 5.0f, 120.0f)});
                }
                std::vector<int> dense(keep.objects.size(), 0);
                for (std::size_t i = 0; i < keep.objects.size(); ++i) for (const auto &q : keep.objects) if (std::hypot(q.x - keep.objects[i].x, q.z - keep.objects[i].z) < 200.0f) ++dense[i];
                for (std::size_t i = 0; i < keep.objects.size(); ++i) keep.objects[i].r += 25.0f + (dense[i] >= 5 ? 60.0f : 0.0f);
            }
            std::fclose(o);
        } else std::fprintf(stderr, "[skyo-clutter] no farobj.bin: placed objects are not kept free\n");
        std::map<std::uint32_t, std::vector<sc::Tri>> loaded;                       // chunk index -> its triangles
        std::map<std::uint64_t, std::pair<unsigned, std::vector<sc::Item>>> made;   // 64 m cell -> kinds made, items
        for (;;) {
            double E[2];
            {
                std::unique_lock<std::mutex> l(cl_m_);
                cl_cv_.wait(l, [this] { return cl_want_ || cl_quit_; });
                if (cl_quit_) break;
                cl_want_ = false, E[0] = cl_eye_[0], E[1] = cl_eye_[1];
            }
            const float R = sc::END[0] + 2 * sc::CELL;
            for (std::uint32_t i = 0; i < nc; ++i) {
                const double dx = std::max({ch[i].x * 4000.0 - E[0], 0.0, E[0] - ch[i].x * 4000.0 - 4000.0}), dz = std::max({ch[i].z * 4000.0 - E[1], 0.0, E[1] - ch[i].z * 4000.0 - 4000.0});
                const bool in = dx * dx + dz * dz < static_cast<double>(R) * R;
                if (!in) { if (dx * dx + dz * dz > 4.0 * R * R) loaded.erase(i); continue; }
                if (loaded.count(i)) continue;
                const ClChunk &C = ch[i];
                std::vector<std::uint8_t> V(28ull * C.nv), I(4ull * C.ni), G(40ull * C.ng), code(C.ni / 3, 0xFF);
                if (C.nv > 4000000 || C.ni > 12000000 || C.ng > 65536 || !fr_read_at(f, C.vo, V.data(), V.size()) || !fr_read_at(f, C.io, I.data(), I.size()) || !fr_read_at(f, C.go, G.data(), G.size())) throw 3;
                const auto it = codes.find(C.x | (static_cast<std::uint32_t>(C.z) << 16));
                if (it != codes.end() && !fr_read_at(g, it->second, code.data(), code.size())) throw 4;
                auto &out = loaded[i];
                for (std::uint32_t q = 0; q < C.ng; ++q) {
                    const std::uint8_t *p = G.data() + 40ull * q;
                    std::uint32_t t = rd32(p); const std::uint32_t first = rd32(p + 8), real = rd32(p + 20);
                    const bool water = t == 0xFFFFFFFFu && p[19] == 1 && skyo::river::is_square(C.x * 4000.0 + 1, C.z * 4000.0 + 1);
                    if (!water && (t == 0xFFFFFFFFu || t >= nt)) continue;
                    if (water) t = nt;
                    else tex_of(t);
                    for (std::uint32_t k = first / 3; k < (first + real) / 3 && 3 * k + 2 < C.ni; ++k) {
                        sc::Tri tr{};
                        tr.tex = static_cast<int>(t), tr.code = code[k] >= 0xFE ? -1 : code[k] >> 4;
                        for (int e = 0; e < 3; ++e) {
                            const std::uint32_t vi = rd32(I.data() + 4ull * (3 * k + e));
                            if (vi >= C.nv) throw 5;
                            const std::uint8_t *v = V.data() + 28ull * vi;
                            std::memcpy(tr.p[e], v, 12), std::memcpy(tr.uv[e], v + 12, 8);
                            tr.p[e][0] += C.x * 4000.0f, tr.p[e][2] += C.z * 4000.0f;
                            for (int c = 0; c < 3; ++c) tr.c[e][c] = v[20 + c];
                        }
                        out.push_back(tr);
                    }
                }
            }
            // the cells still to make, and the batch of everything in reach
            std::vector<sc::Tri> close_by;
            sc::Ground ground;
            bool built = false;
            auto batch = std::make_unique<ClBatch>();
            const int ccx = static_cast<int>(std::floor(E[0] / sc::CELL)), ccz = static_cast<int>(std::floor(E[1] / sc::CELL)), N = static_cast<int>(sc::END[0] / sc::CELL) + 1;
            for (int z = ccz - N; z <= ccz + N; ++z)
                for (int x = ccx - N; x <= ccx + N; ++x) {
                    const double ex = std::max({x * sc::CELL - E[0], 0.0, E[0] - (x + 1) * sc::CELL}), ez = std::max({z * sc::CELL - E[1], 0.0, E[1] - (z + 1) * sc::CELL}), d = std::sqrt(ex * ex + ez * ez);
                    unsigned kinds = 0;
                    for (int k = 0; k < 3; ++k) if (d < sc::END[k] + sc::CELL) kinds |= 1u << k;
                    if (!kinds || batch->inst.size() >= kClMax) continue;
                    auto &m = made[(static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(z)];
                    if (kinds & ~m.first) {
                        if (!built) {
                            for (const auto &c : loaded) for (const auto &t : c.second)
                                if (std::fabs(t.p[0][0] - E[0]) < R + 400 && std::fabs(t.p[0][2] - E[1]) < R + 400) close_by.push_back(t);
                            ground.build(close_by, static_cast<float>(E[0]), static_cast<float>(E[1]), R + 100);
                            built = true;
                        }
                        sc::place_cell(ground, tex, x, z, keep, m.second, cl_amount_, kinds & ~m.first);
                        m.first |= kinds;
                    }
                    if (m.second.empty()) continue;
                    ClCell c{x * sc::CELL, z * sc::CELL, 1e9f, -1e9f, {0, 0, 0}, {0, 0, 0}};
                    for (int k = 0; k < 3; ++k) {
                        c.first[k] = static_cast<std::uint32_t>(batch->inst.size());
                        if (d >= sc::END[k]) continue;
                        for (const sc::Item &it : m.second) {
                            if (it.kind != k || batch->inst.size() >= kClMax) continue;
                            auto u8 = [](float v) { return static_cast<std::uint8_t>(std::min(255.0f, std::max(0.0f, v + 0.5f))); };
                            batch->inst.push_back({it.x, it.y, it.z, it.h, it.w, it.turn, it.seed, u8(it.r), u8(it.g), u8(it.b), static_cast<std::uint8_t>(it.variant), it.ux, it.uz});
                            c.ymin = std::min(c.ymin, it.y - it.h - 1), c.ymax = std::max(c.ymax, it.y + 1);
                        }
                        c.count[k] = static_cast<std::uint32_t>(batch->inst.size()) - c.first[k];
                    }
                    if (c.count[0] + c.count[1] + c.count[2]) batch->cells.push_back(c);
                }
            if (made.size() > 12000) made.clear();
            std::sort(batch->cells.begin(), batch->cells.end(), [&](const ClCell &a, const ClCell &b) { return std::hypot(a.x0 - E[0], a.z0 - E[1]) < std::hypot(b.x0 - E[0], b.z0 - E[1]); });
            std::lock_guard<std::mutex> l(cl_m_);
            cl_ready_batch_ = std::move(batch);
        }
        std::fclose(f), std::fclose(g);
    } catch (...) { cl_dead_.store(true); }   // out of memory or a bad file: only the clutter goes
}

void clutter_stop() {
    { std::lock_guard<std::mutex> l(cl_m_); cl_quit_ = true; }
    cl_cv_.notify_all();
    if (cl_thread_.joinable()) cl_thread_.join();
}

// once per picture, outside any render pass
void clutter_frame() {
    if (!cl_on_) return;
    if (cl_dead_.load()) { cl_on_ = false; std::fprintf(stderr, "[skyo-clutter] OFF: the land could not be read\n"); return; }
    if (!mesh_ || !mesh_->far_valid) return;
    const double x = mesh_->far_eye[0], z = mesh_->far_eye[2];
    {
        std::lock_guard<std::mutex> l(cl_m_);
        if (cl_wait_ > 0) --cl_wait_;   // a buffer is written again only after the pictures that used it are done
        if (cl_ready_batch_ && !cl_wait_) {
            cl_cur_ = (cl_cur_ + 1) % 3;
            std::memcpy(cl_vb_ptr_[cl_cur_], cl_ready_batch_->inst.data(), cl_ready_batch_->inst.size() * sizeof(ClInst));
            cl_cells_ = std::move(cl_ready_batch_->cells);
            cl_items_ = static_cast<std::uint32_t>(cl_ready_batch_->inst.size());
            cl_ready_batch_.reset();
            cl_wait_ = 8;
        }
        if (std::hypot(x - cl_eye_[0], z - cl_eye_[1]) > 48.0) cl_eye_[0] = x, cl_eye_[1] = z, cl_want_ = true;
    }
    if (cl_want_) cl_cv_.notify_one();
    ClParams &P = *cl_ubo_ptr_;
    for (int k = 0; k < 3; ++k) P.end[k] = skyclutter::END[k];
    P.lod[0] = 220.0f, P.lod[1] = 130.0f, P.lod[2] = 70.0f;
    const float wx = skyo::wind::sway_wx().load(), wz = skyo::wind::sway_wz().load(), sp = std::sqrt(wx * wx + wz * wz);
    P.wind[0] = sp > 0.01f ? wx / sp : 1.0f, P.wind[1] = sp > 0.01f ? wz / sp : 0.0f;
    P.wind[2] = env_switch("SKYO_VR_FOREST_SWAY") ? std::min(0.12f, 0.006f * sp) : 0.0f;
    P.wind[3] = static_cast<float>(std::fmod(static_cast<double>(mesh_->field), 216000.0) / 59.94);
    P.tune[0] = 1.0f, P.tune[1] = srgb_ ? 1.0f : 0.0f;
}

// called from record_farland beside record_forest, once per eye
void record_clutter(const Mesh &ms, const Mat4 &proj, const Mat4 &view, const float (*pl)[4], bool shf) {
    if (!cl_on_ || cl_cells_.empty()) return;
    const float sc = ms.far_scale;
    ClPC pc{};
    own_view(ms, pc.fog);
    Mat4 M = identity();
    for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
    // positions from the eye with y DOWN, as record_forest's
    const Mat4 vm = mul(view, M), vp = mul(proj, vm);
    std::memcpy(pc.vp, vp.m, sizeof pc.vp);
    const double E[3] = {ms.far_eye[0], ms.far_eye[1], ms.far_eye[2]};
    for (int k = 0; k < 3; ++k) pc.org[k] = static_cast<float>(E[k]);
    static std::vector<const ClCell *> vis;
    vis.clear();
    for (const ClCell &c : cl_cells_) {
        const float cx = static_cast<float>(c.x0 + 32.0 - E[0]), cy = static_cast<float>(0.5 * (c.ymin + c.ymax) - E[1]), cz = static_cast<float>(c.z0 + 32.0 - E[2]), rad = 52.0f + 0.5f * (c.ymax - c.ymin);
        float ec[3];
        for (int k = 0; k < 3; ++k) ec[k] = vm.m[12 + k] + vm.m[0 + k] * cx + vm.m[4 + k] * cy + vm.m[8 + k] * cz;
        bool out = false;
        for (int p = 0; p < 4; ++p) out = out || pl[p][0] * ec[0] + pl[p][1] * ec[1] + pl[p][2] * ec[2] + pl[p][3] < -rad * sc;
        if (!out) vis.push_back(&c);
    }
    const int s = shf && cl_pipe_[1] ? 1 : 0;
    const VkDescriptorSet sets[4] = {cl_set_, smp_sets_[4], far_ubo_set_, sh_set_};
    const VkDeviceSize zero = 0;
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, cl_layout_[s], 0, s ? 4 : 3, sets, 0, nullptr);
    vkCmdBindVertexBuffers(cmd_, 0, 1, &cl_vb_[cl_cur_], &zero);
    std::uint64_t tris = 0;
    for (int pass = 0; pass < 2; ++pass) {   // the contact patches on the ground first, then the things themselves
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pass ? cl_pipe_[s] : cl_spot_[s]);
        for (const ClCell *c : vis) {
            const double nx = std::max({c->x0 - E[0], 0.0, E[0] - c->x0 - 64.0}), nz = std::max({c->z0 - E[2], 0.0, E[2] - c->z0 - 64.0}), ny = std::max({c->ymin - E[1], 0.0, E[1] - c->ymax});
            const double fx = std::max(std::fabs(c->x0 - E[0]), std::fabs(c->x0 + 64.0 - E[0])), fz = std::max(std::fabs(c->z0 - E[2]), std::fabs(c->z0 + 64.0 - E[2])), fy = std::max(std::fabs(c->ymin - E[1]), std::fabs(c->ymax - E[1]));
            const double d0 = std::sqrt(nx * nx + ny * ny + nz * nz), d1 = std::sqrt(fx * fx + fy * fy + fz * fz);
            for (std::uint32_t k = 0; k < 3; ++k) {
                if (!c->count[k] || d0 > skyclutter::END[k] || (!pass && (k == 2 || d0 > 300.0))) continue;
                const float cut = cl_ubo_ptr_->lod[k];
                for (std::uint32_t l = 0; l < 2; ++l) {
                    if (pass ? (l == 0 ? d0 > cut * 1.12 : d1 <= cut * 0.88) : l == 1) continue;
                    pc.draw[0] = k, pc.draw[1] = pass ? l : 2u;
                    const std::uint32_t nv = pass ? cl_ubo_ptr_->first[k][2 + l] : 24u;
                    vkCmdPushConstants(cmd_, cl_layout_[s], VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                    vkCmdDraw(cmd_, nv, c->count[k], 0, c->first[k]);
                    tris += static_cast<std::uint64_t>(nv / 3) * c->count[k];
                }
            }
        }
    }
    if (++cl_frames_ % 3600 == 1) std::fprintf(stderr, "[skyo-clutter] field %llu: %u items held, %zu of %zu cells in view, up to %.2f M triangles sent\n", static_cast<unsigned long long>(ms.field), cl_items_, vis.size(), cl_cells_.size(), tris * 1e-6);
}

// ------------------------------------------------------------------------------------------------ SKYO_VR_SUN_SHADOWS (docs\SHADOWS.md Gate B): sun shadows of the land
// Included inside class Renderer (after vr_sea.inc). Three cached, world-fixed orthographic sun-depth maps of the land (near: 20 km wide, 0-10 km from the maps' centre; middle: 80 km, 10-40 km; world: the whole map, beyond),
// 8192 x 8192 D32, both sides drawn, no raster bias. The land the maps are drawn from has the SAME levels as the picture: the levels are chosen from the maps' centre C, and C moves (levels and maps change in the same frame)
// only after 2 km of travel or 0.05 degrees of sun. Receivers (our land, the far objects, the new sea, the game's own prims by a ratio) read the maps in the fragment shaders (shaders\shadow_common.glsl).
// Nothing in this file runs, and no pipeline of the switch-off path changes, unless SKYO_VR_SUN_SHADOWS=1 and SKYO_VR_LAND_OWN=1.
struct ShCfg {
    bool req = false;                       // SKYO_VR_SUN_SHADOWS=1 and SKYO_VR_LAND_OWN=1
    float strength = 0.7f, roof = 0.4f, soft = 1.0f, min_el = 4.0f, full_el = 5.0f, offs = 2.0f, roof_lo = 8.0f, roof_hi = 40.0f;
    int maps = 3, near_n = 8192, mid_n = 8192, world_n = 8192, dbg = 0;
    double redraw_m = 2000.0, redraw_deg = 0.05, z0 = 8000.0, z1 = 9900.0, z2 = 35000.0, z3 = 39900.0, bias[3] = {0.15, 5.0, 15.0}, y_up_lo = -400.0, y_up_hi = 2900.0;
    bool obj = true, sea = true, farobj = true, own = true, test_sun = false;
    double test_az = 0.0, test_el = 30.0;
    int edge = 1, alt = 0, slices = 6;   // SKYO_VR_SHADOW_EDGE (I57, B57: default 1), SKYO_VR_SHADOW_ALT (test), SKYO_VR_SHADOW_SLICES (B57: draws per map of the first drawing)
    float edge_band = 0.1f, edge_gpu = 0.0f;   // SKYO_VR_SHADOW_EDGE_BAND
    int key = 0x79, force_every = 0;        // F10 (with Shift)
};
ShCfg sh_;
struct ShMap {
    VkImage img = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; VkFramebuffer fb = VK_NULL_HANDLE;
    std::uint32_t n = 0;
    bool drawn = false;
    double u0 = 0, b0 = 0, wu = 1, wb = 1, dmin = 0, dmax = 1, tu = 1, tb = 1;   // the box in the light frame (absolute game metres)
    std::uint32_t chunks = 0, draws = 0; std::uint64_t tris = 0;
};
ShMap sh_map_[3];
struct ShFrame { double w[3] = {0, -1, 0}, u[3] = {1, 0, 0}, v[3] = {0, 0, 1}, ah[3] = {1, 0, 0}, el = 1.0; };
ShFrame sh_fr_;                              // the light frame the maps were drawn with
bool sh_fade_t0_valid_ = false;
Clock::time_point sh_fade_t0_{};
// B57: the first drawing of the maps is cut into slices of about the same number of triangles, one slice per picture (each at most about 2 ms of GPU time); no shadows until all maps are complete, then the 1 s fade
struct ShDraw { std::uint32_t ci; std::int32_t lv; std::uint64_t tris; };
std::vector<ShDraw> sh_list_[3];
std::size_t sh_pos_[3] = {0, 0, 0};
int sh_msl_[3] = {0, 0, 0};
std::uint64_t sh_tris_tot_[3] = {0, 0, 0};
int sh_stage_ = -1;      // -1 = not started; else the map being drawn (0..2)
int sh_stage_slices_ = 0;
double sh_stage_sun_[3] = {0, -1, 0}, sh_stage_C_[3] = {0, 0, 0};
VkRenderPass sh_rp_load_ = VK_NULL_HANDLE;   // the same pass but loading the depth (a map drawn in several slices)
bool sh_ready_ = false, sh_live_ = true, sh_use_ = false, sh_world_on_ = false, sh_sea_on_ = false, sh_farobj_on_ = false, sh_force_ = false, sh_maps_valid_ = false, sh_C_valid_ = false, sh_active_logged_ = false;
double sh_C_[3] = {0, 0, 0}, sh_maps_C_[3] = {1e30, 0, 0};
double sh_maps_sun_[3] = {0, -1, 0};         // the (clamped) sun direction of the last map draw
VkRenderPass sh_rp_ = VK_NULL_HANDLE;
VkPipeline sh_cast_pipe_ = VK_NULL_HANDLE, sea_sh_pipe_ = VK_NULL_HANDLE;
VkPipelineLayout sh_cast_pl_ = VK_NULL_HANDLE, far_sh_layout_ = VK_NULL_HANDLE, world_sh_layout_ = VK_NULL_HANDLE, sea_sh_pl_ = VK_NULL_HANDLE;
VkShaderModule sh_cast_vs_ = VK_NULL_HANDLE, sh_far_vs_ = VK_NULL_HANDLE, sh_far_fs_ = VK_NULL_HANDLE, sh_world_vs_ = VK_NULL_HANDLE, sh_world_fs_ = VK_NULL_HANDLE, sh_sea_fs_ = VK_NULL_HANDLE;
VkDescriptorSetLayout sh_dsl_ = VK_NULL_HANDLE;
VkDescriptorPool sh_dp_ = VK_NULL_HANDLE;
VkDescriptorSet sh_set_ = VK_NULL_HANDLE;
VkBuffer sh_ubo_ = VK_NULL_HANDLE; VkDeviceMemory sh_ubo_mem_ = VK_NULL_HANDLE; float *sh_ubo_ptr_ = nullptr;
VkSampler sh_cmp_smp_ = VK_NULL_HANDLE, sh_raw_smp_ = VK_NULL_HANDLE;
VkQueryPool sh_qp_ = VK_NULL_HANDLE; bool sh_ts_pending_ = false;
Percentiles sh_redraw_gpu_, sh_redraw_cpu_;
std::uint32_t sh_redraws_ = 0, sh_frames_on_ = 0, sh_frames_off_ = 0, sh_dbg_ = 0;
std::uint64_t sh_last_field_ = ~0ull, sh_toggle_last_ = ~0ull;
std::vector<std::uint64_t> sh_toggle_at_;
bool sh_key_last_ = false;
const char *sh_reason_ = "";
VkDeviceSize sh_bytes_ = 0;
bool sh_freed_ = false;   // B94 SKYO_VR_SHADOW_FREE: the shadows were off at start-up, so the three depth maps are 16 x 16 stand-ins (the shadow set needs valid views); turning them ON needs a restart
static constexpr int kShUboFloats = 136;   // B63: + pl0, pl1 (the UFO's pool, shaders\shadow_common.glsl)
// B58 lightning (docs\LIGHTNING.md): rides on the shadow pipelines (their shaders carry the eye-relative position); with the sun shadows off or faded out it runs them with strength 0 and no maps, only while a flash is on
bool sh_lt_cfg_ = false, sh_lt_frame_ = false, sh_lay_done_ = false, sh_lt_logged_ = false;
float sh_lt_R_ = 900.0f, sh_lt_gain_ = 1.3f;
std::uint32_t sh_lt_frames_ = 0;
bool sh_lt_active(const Mesh &ms) const { return sh_lt_cfg_ && ms.far_valid && ms.far_lt[0] > 0.0f; }
void sh_fill_lt(float *u, const Mesh &ms) {
    u[120] = static_cast<float>(ms.far_lt[1] - ms.far_eye[0]), u[121] = static_cast<float>(ms.far_lt[2] - ms.far_eye[2]), u[122] = ms.far_lt[3], u[123] = ms.far_lt[4];
    u[124] = ms.far_lt[0], u[125] = sh_lt_R_, u[126] = sh_lt_gain_, u[127] = ms.far_lt[5];
}
void sh_fill_pool(float *u) {   // B63 (docs\UFO_LOOK.md): the UFO's blue pool on land and sea: place relative to the eye, strength, radius at the UFO, the height it is gone at
    if (!ufo_pool_on_) return;
    u[128] = ufo_pool_rel_[0], u[129] = ufo_pool_rel_[1], u[130] = ufo_pool_rel_[2], u[131] = 0.0f;
    u[132] = ufo_pool_k_now_, u[133] = 3.0f * std::max(1.0f, ufo_size_),   // B95: the pool grows with the ring
    u[134] = 25.0f, u[135] = 0.0f;
}
void sh_fill_game(float *u, const Mesh &ms) {   // the game's prims: mesh -> eye-relative world (columns), and the game's lights (the same as the main path)
    const float sc = ms.far_scale;
    const double sg[3] = {1.0, -1.0, -1.0};
    for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) u[76 + 4 * k + j] = static_cast<float>(ms.far_m[j * 3 + k] * sg[k] / sc);
    for (int k = 0; k < 3; ++k) {
        u[88 + 4 * k + 0] = ms.far_light[k], u[88 + 4 * k + 1] = ms.far_light[4 + k], u[88 + 4 * k + 2] = ms.far_light[8 + k];
        for (int j = 0; j < 3; ++j) u[100 + 4 * k + j] = ms.far_light[12 + 4 * k + j];
    }
    for (int j = 0; j < 3; ++j) u[112 + j] = ms.far_light[24 + j];
}
void sh_lt_only(const Mesh &ms) {   // a flash while the sun shadows give nothing this picture: the shadow pipelines with strength 0 and no map read
    if (!sh_lt_active(ms) && !ufo_pool_on_) return;   // B63: also while the UFO's pool needs the shadow pipelines' light
    float *u = sh_ubo_ptr_;
    std::memset(u, 0, kShUboFloats * 4);
    sh_fill_game(u, ms);
    u[56 + 1] = -1.0f, u[59] = 0.5f, u[75] = static_cast<float>(ms.far_eye[1]);   // sun (up), never read with no maps
    u[72] = 0.0f;                                                                   // map mask 0: nothing is sampled
    if (sh_lt_active(ms)) sh_fill_lt(u, ms);
    sh_fill_pool(u);
    sh_use_ = true, sh_lt_frame_ = sh_lt_active(ms);
    sh_world_on_ = sh_.obj, sh_sea_on_ = sh_.sea && sea_sh_pipe_ != VK_NULL_HANDLE, sh_farobj_on_ = sh_.farobj;
    ++sh_lt_frames_;
}
void sh_init_layouts() {   // once: the three depth images start in the layout the descriptors say (their content is never read before a map is drawn)
    sh_lay_done_ = true;
    VkImageMemoryBarrier b[3] = {};
    for (int k = 0; k < 3; ++k) {
        b[k].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, b[k].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, b[k].newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        b[k].srcQueueFamilyIndex = b[k].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, b[k].image = sh_map_[k].img, b[k].subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        b[k].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    }
    vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 3, b);
}
bool sh_map_used(int k) const { return k < (sh_.maps >= 2 ? 3 : 1) && !(sh_.maps == 2 && k == 1); }

static double sh_dot(const double *a, const double *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// the light frame for a unit direction to the sun s (game axes, y down): w = s, u horizontal across the sun's azimuth, v in the vertical plane through the sun, pointing up
static ShFrame sh_make_frame(const double s[3]) {
    ShFrame f;
    for (int i = 0; i < 3; ++i) f.w[i] = s[i];
    double hl = std::sqrt(s[0] * s[0] + s[2] * s[2]);
    if (hl < 1e-6) f.ah[0] = 1.0, f.ah[1] = f.ah[2] = 0.0; else f.ah[0] = s[0] / hl, f.ah[1] = 0.0, f.ah[2] = s[2] / hl;
    f.u[0] = f.ah[2], f.u[1] = 0.0, f.u[2] = -f.ah[0];
    f.v[0] = f.w[1] * f.u[2] - f.w[2] * f.u[1], f.v[1] = f.w[2] * f.u[0] - f.w[0] * f.u[2], f.v[2] = f.w[0] * f.u[1] - f.w[1] * f.u[0];
    const double vl = std::sqrt(sh_dot(f.v, f.v));
    for (double &x : f.v) x /= vl;
    if (f.v[1] > 0.0) for (double &x : f.v) x = -x;
    f.el = std::asin(std::min(1.0, std::max(-1.0, -s[1])));
    return f;
}

bool sh_light_known(const Mesh &ms) const {
    for (int i = 12; i < 28; ++i) if (ms.far_light[i] != 0.0f) return true;
    return false;
}

// the sun the maps use: the game's first light, its height clamped from below (never lower than min_el), or the test override
void sh_sun_dir(const Mesh &ms, double out[3], double *true_el_deg) const {
    double s[3] = {ms.far_light[0], ms.far_light[4], ms.far_light[8]};
    if (sh_.test_sun) {
        const double r = 3.14159265358979 / 180.0, e = sh_.test_el * r, a = sh_.test_az * r;
        s[0] = std::cos(e) * std::cos(a), s[1] = -std::sin(e), s[2] = std::cos(e) * std::sin(a);
    }
    double l = std::sqrt(sh_dot(s, s));
    if (l < 1e-4) { s[0] = 0.031, s[1] = -0.899, s[2] = -0.437, l = std::sqrt(sh_dot(s, s)); }
    for (double &x : s) x /= l;
    const double r2d = 180.0 / 3.14159265358979;
    const double el = std::asin(std::min(1.0, std::max(-1.0, -s[1]))) * r2d;
    if (true_el_deg) *true_el_deg = el;
    if (el < sh_.min_el) {   // keep the azimuth, lift the sun to the clamp
        double hx = s[0], hz = s[2];
        const double hl = std::sqrt(hx * hx + hz * hz);
        if (hl > 1e-6) hx /= hl, hz /= hl; else hx = 1.0, hz = 0.0;
        const double e = sh_.min_el / r2d;
        s[0] = hx * std::cos(e), s[1] = -std::sin(e), s[2] = hz * std::cos(e);
    }
    for (int i = 0; i < 3; ++i) out[i] = s[i];
}

void sh_geometry(int k, const ShFrame &F, ShMap &m) {
    const double Hs[3] = {10000.0, 40000.0, 0.0};
    const double ylo = -sh_.y_up_hi, yhi = -sh_.y_up_lo;   // world y (down is positive): the land's height range
    const std::uint32_t N = m.n;
    double bl = 1e30, bh = -1e30, ul = 1e30, uh = -1e30, dl = 1e30, dh = -1e30;
    if (k < 2) {
        const double H = Hs[k];
        const double G[3] = {sh_C_[0], 0.0, sh_C_[2]};
        const double Cu = sh_dot(G, F.u);
        for (int s = -1; s <= 1; s += 2)
            for (int yy = 0; yy < 2; ++yy) {
                const double p[3] = {G[0] + s * H * F.ah[0], yy ? yhi : ylo, G[2] + s * H * F.ah[2]};
                const double b = sh_dot(p, F.v), d = sh_dot(p, F.w);
                bl = std::min(bl, b), bh = std::max(bh, b), dl = std::min(dl, d), dh = std::max(dh, d);
            }
        ul = Cu - H, uh = Cu + H;
        m.dmin = dl - 3000.0 - H, m.dmax = dh + 50000.0;
    } else {   // the whole map: 40 x 70 chunks of 4 km
        for (int xi = 0; xi < 2; ++xi)
            for (int zi = 0; zi < 2; ++zi)
                for (int yy = 0; yy < 2; ++yy) {
                    const double p[3] = {xi ? 160000.0 : 0.0, yy ? yhi : ylo, zi ? 280000.0 : 0.0};
                    const double b = sh_dot(p, F.v), d = sh_dot(p, F.w), uu = sh_dot(p, F.u);
                    bl = std::min(bl, b), bh = std::max(bh, b), dl = std::min(dl, d), dh = std::max(dh, d), ul = std::min(ul, uu), uh = std::max(uh, uu);
                }
        m.dmin = dl - 1000.0, m.dmax = dh + 5000.0;
    }
    m.tu = (uh - ul) / static_cast<double>(N - 2), m.tb = (bh - bl) / static_cast<double>(N - 2);
    m.u0 = std::floor(ul / m.tu) * m.tu, m.b0 = std::floor(bl / m.tb) * m.tb;   // snapped to whole texels of the world-fixed grid
    m.wu = m.tu * N, m.wb = m.tb * N;
}


// the new sea's pipeline with another layout and fragment shader (the shadow variant): the same state as create_sea2's
void sea2_make_pipeline(VkPipelineLayout layout, VkShaderModule fs, VkPipeline &out) {
    VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = sea2_vs_, st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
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
    pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = layout, pi.renderPass = rp_;
    skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv_str("sea shadow"), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &out), "vkCreateGraphicsPipelines(sea shadow)"); return 0; });  // B134
}

// ---- resources
void sh_make_depth_image(std::uint32_t n, ShMap &m) {
    VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ii.imageType = VK_IMAGE_TYPE_2D, ii.format = VK_FORMAT_D32_SFLOAT, ii.extent = {n, n, 1}, ii.mipLevels = 1, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT, ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    vk_check(vkCreateImage(dev_, &ii, nullptr, &m.img), "vkCreateImage(shadow map)");
    VkMemoryRequirements rq;
    vkGetImageMemoryRequirements(dev_, m.img, &rq);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vk_check(vkAllocateMemory(dev_, &ai, nullptr, &m.mem), "vkAllocateMemory(shadow map)");
    vkBindImageMemory(dev_, m.img, m.mem, 0);
    sh_bytes_ += rq.size;
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = m.img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = VK_FORMAT_D32_SFLOAT, vi.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    vk_check(vkCreateImageView(dev_, &vi, nullptr, &m.view), "vkCreateImageView(shadow map)");
    VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
    fi.renderPass = sh_rp_, fi.attachmentCount = 1, fi.pAttachments = &m.view, fi.width = n, fi.height = n, fi.layers = 1;
    vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &m.fb), "vkCreateFramebuffer(shadow map)");
    m.n = n;
}

void create_shadow() {
    sh_.req = env("SKYO_VR_SUN_SHADOWS") && std::strcmp(env("SKYO_VR_SUN_SHADOWS"), "1") == 0;
    sh_lt_cfg_ = env("SKYO_LIGHTNING") && std::strcmp(env("SKYO_LIGHTNING"), "0") != 0;   // B58: the lightning light needs these pipelines too (SKYO_LIGHTNING 0 = off, nothing below changes)
    sh_lt_R_ = static_cast<float>(env_num("SKYO_LIGHTNING_RADIUS", 900.0)), sh_lt_gain_ = static_cast<float>(env_num("SKYO_LIGHTNING_GAIN", 1.3));
    if (!sh_.req && !sh_lt_cfg_) return;
    if (!sh_.req) {   // lightning without sun shadows: the shadow machinery starts with the shadows turned off (sh_live_ false), as with SKYO_VR_SHADOW_START=0
        sh_.req = true;
        std::fprintf(stderr, "[skyo-lightning] SKYO_VR_SUN_SHADOWS is not 1: the lightning light runs on the shadow pipelines with the shadows OFF\n");
    }
    if (!land_own_requested() || !far_ready_ || far_ver_ != 3) {
        std::fprintf(stderr, "[skyo-shadow] SKYO_VR_SUN_SHADOWS=1 but %s: shadows OFF\n", !land_own_requested() ? "SKYO_VR_LAND_OWN is not 1 (the shadows need our own land)" : !far_ready_ ? "there is no far land" : "the farland file is not version 3 (the ring file)");
        sh_.req = false;
        return;
    }
    sh_.strength = static_cast<float>(env_num("SKYO_VR_SHADOW_STRENGTH", 0.8));
    sh_.roof = static_cast<float>(env_num("SKYO_VR_SHADOW_ROOF", 0.4));
    sh_.soft = static_cast<float>(env_num("SKYO_VR_SHADOW_SOFT", 1.0));
    sh_.min_el = static_cast<float>(env_num("SKYO_VR_SHADOW_MIN_EL", 4.0));
    sh_.full_el = static_cast<float>(env_num("SKYO_VR_SHADOW_FULL_EL", 5.0));
    sh_.offs = static_cast<float>(env_num("SKYO_VR_SHADOW_OFFSET", 2.0));
    sh_.maps = std::min(3, std::max(1, static_cast<int>(env_num("SKYO_VR_SHADOW_MAPS", 3))));
    sh_.near_n = static_cast<int>(env_num("SKYO_VR_SHADOW_NEAR_SIZE", 8192)), sh_.mid_n = static_cast<int>(env_num("SKYO_VR_SHADOW_MID_SIZE", 8192)), sh_.world_n = static_cast<int>(env_num("SKYO_VR_SHADOW_WORLD_SIZE", 8192));
    sh_.redraw_m = env_num("SKYO_VR_SHADOW_REDRAW_M", 2000.0), sh_.redraw_deg = env_num("SKYO_VR_SHADOW_REDRAW_DEG", 0.05);
    sh_.dbg = static_cast<int>(env_num("SKYO_VR_SHADOW_DEBUG", 0)), sh_dbg_ = static_cast<std::uint32_t>(sh_.dbg);
    sh_.obj = env_num("SKYO_VR_SHADOW_OBJ", 1) != 0, sh_.sea = env_num("SKYO_VR_SHADOW_SEA", 1) != 0, sh_.farobj = env_num("SKYO_VR_SHADOW_FAROBJ", 1) != 0, sh_.own = env_num("SKYO_VR_SHADOW_OWN", 1) != 0;
    sh_.key = static_cast<int>(env_num("SKYO_VR_SHADOW_KEY", 0x79)), sh_.force_every = static_cast<int>(env_num("SKYO_VR_SHADOW_FORCE_EVERY", 0));
    if (const char *t = env("SKYO_VR_SHADOW_SUN")) { double a = 0, e = 30; if (std::sscanf(t, "%lf,%lf", &a, &e) == 2) sh_.test_sun = true, sh_.test_az = a, sh_.test_el = e; }
    sh_.roof_lo = static_cast<float>(env_num("SKYO_VR_SHADOW_ROOF_LO", 8.0)), sh_.roof_hi = static_cast<float>(env_num("SKYO_VR_SHADOW_ROOF_HI", 40.0));
    sh_live_ = env_num("SKYO_VR_SHADOW_START", 1) != 0;
    if (!(env("SKYO_VR_SUN_SHADOWS") && std::strcmp(env("SKYO_VR_SUN_SHADOWS"), "1") == 0)) sh_live_ = false;
    if (const char *t = env("SKYO_VR_SHADOW_KEY_TEST")) { for (const char *q = t; *q;) { char *e = nullptr; const unsigned long long v = std::strtoull(q, &e, 10); if (e == q) break; sh_toggle_at_.push_back(v); q = *e ? e + 1 : e; } std::fprintf(stderr, "[skyo-shadow] SKYO_VR_SHADOW_KEY_TEST: %zu scripted toggles (TEST ONLY)\n", sh_toggle_at_.size()); }
    sh_.edge = static_cast<int>(env_num("SKYO_VR_SHADOW_EDGE", 1)), sh_.alt = static_cast<int>(env_num("SKYO_VR_SHADOW_ALT", 0));
    sh_.edge_band = static_cast<float>(env_num("SKYO_VR_SHADOW_EDGE_BAND", 0.1)), sh_.slices = std::max(1, static_cast<int>(env_num("SKYO_VR_SHADOW_SLICES", 6)));
    std::fprintf(stderr, "[skyo-shadow] SKYO_VR_SHADOW_EDGE %d (default 1; 0 = the old single-texel strength; 1 = the strength from the blocked taps, only where the filter says partly shadowed, blended in over lit 0..%.2f = SKYO_VR_SHADOW_EDGE_BAND, 0 = everywhere) | first drawing in about %d slices per map (SKYO_VR_SHADOW_SLICES)\n", sh_.edge, static_cast<double>(sh_.edge_band), sh_.slices);
    if (sh_.alt) std::fprintf(stderr, "[skyo-shadow] SKYO_VR_SHADOW_ALT %d (test, default 0; 1 = by frame count, logged: bit 0 EDGE on, bit 1 debug view 2 else 0, bit 2 roof strength = strength)\n", sh_.alt);
    std::uint32_t nn[3] = {static_cast<std::uint32_t>(sh_.near_n), static_cast<std::uint32_t>(sh_.mid_n), static_cast<std::uint32_t>(sh_.world_n)};
    {   // B94 SKYO_VR_SHADOW_FREE (B95: default 0 = as before B94: the full maps are allocated even with the shadows off, ON needs no restart; 1 = the B94 behaviour: not allocated, ON needs a restart)
        const std::uint64_t full = static_cast<std::uint64_t>(nn[0]) * nn[0] * 4u * (sh_.maps >= 1 ? 1u : 0u) + static_cast<std::uint64_t>(nn[1]) * nn[1] * 4u * (sh_.maps >= 2 ? 1u : 0u) + static_cast<std::uint64_t>(nn[2]) * nn[2] * 4u * (sh_.maps >= 3 ? 1u : 0u);
        if (!sh_live_ && env_num("SKYO_VR_SHADOW_FREE", 0) != 0) {
            sh_freed_ = true, nn[0] = nn[1] = nn[2] = 16;
            skyo::opt::g_shadow_freed = true;
            std::fprintf(stderr, "[skyo-shadow] SKYO_VR_SHADOW_FREE: the shadows are OFF at start-up: the three depth maps are NOT allocated (skipped about %.0f MB of D32 images, 3 x 16 x 16 texel stand-ins instead); turning SHADOWS on later needs a restart\n", static_cast<double>(full) / 1048576.0);
        }
    }
    { VkFormatProperties fp; vkGetPhysicalDeviceFormatProperties(gpu_, VK_FORMAT_D32_SFLOAT, &fp); if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) std::fprintf(stderr, "[skyo-shadow] WARNING: D32 has no linear filtering with depth compare on this device: the shadow edges will be hard\n"); }
    // shaders
    sh_cast_vs_ = shader(k_shcast_vert_spv, sizeof k_shcast_vert_spv);
    sh_far_vs_ = shader(k_far_sh_vert_spv, sizeof k_far_sh_vert_spv), sh_far_fs_ = shader(k_far_sh_frag_spv, sizeof k_far_sh_frag_spv);
    sh_world_vs_ = shader(k_world_sh_vert_spv, sizeof k_world_sh_vert_spv), sh_world_fs_ = shader(k_world_sh_frag_spv, sizeof k_world_sh_frag_spv);
    sh_sea_fs_ = shader(k_sea_sh_frag_spv, sizeof k_sea_sh_frag_spv);
    // the depth-only render pass of the maps: clear, store, leave as a read-only depth image
    {
        VkAttachmentDescription d{};
        d.format = VK_FORMAT_D32_SFLOAT, d.samples = VK_SAMPLE_COUNT_1_BIT, d.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, d.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        d.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, d.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        d.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED, d.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        const VkAttachmentReference dref{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, sub.pDepthStencilAttachment = &dref;
        VkSubpassDependency dep[2] = {};
        dep[0].srcSubpass = VK_SUBPASS_EXTERNAL, dep[0].dstSubpass = 0, dep[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, dep[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dep[0].srcAccessMask = 0, dep[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dep[1].srcSubpass = 0, dep[1].dstSubpass = VK_SUBPASS_EXTERNAL, dep[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, dep[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        // B62: both passes get the SAME dependencies: the maps' framebuffers are made with sh_rp_ and begun with sh_rp_load_, and the validation layer rejects two passes whose dependencies differ as not compatible (20 messages at the first flight field); the extra source stage and access are harmless on a pass that starts UNDEFINED
        dep[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, dep[0].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dep[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        VkRenderPassCreateInfo ri{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
        ri.attachmentCount = 1, ri.pAttachments = &d, ri.subpassCount = 1, ri.pSubpasses = &sub, ri.dependencyCount = 2, ri.pDependencies = dep;
        vk_check(vkCreateRenderPass(dev_, &ri, nullptr, &sh_rp_), "vkCreateRenderPass(shadow)");
        // B57: the continuation of a map drawn in slices: loads the depth (it is in the read-only layout between slices)
        d.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD, d.initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        vk_check(vkCreateRenderPass(dev_, &ri, nullptr, &sh_rp_load_), "vkCreateRenderPass(shadow load)");
    }
    for (int k = 0; k < 3; ++k) sh_make_depth_image(nn[k], sh_map_[k]);
    // samplers: bilinear depth compare (a smooth step per tap) and a raw nearest read for the blocker's height; the border is white = the sun's side of everything (outside a map: lit)
    {
        VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        si.magFilter = si.minFilter = VK_FILTER_LINEAR, si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, si.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
        si.compareEnable = VK_TRUE, si.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        vk_check(vkCreateSampler(dev_, &si, nullptr, &sh_cmp_smp_), "vkCreateSampler(shadow compare)");
        si.magFilter = si.minFilter = VK_FILTER_NEAREST, si.compareEnable = VK_FALSE;
        vk_check(vkCreateSampler(dev_, &si, nullptr, &sh_raw_smp_), "vkCreateSampler(shadow raw)");
    }
    // descriptors: one set (UBO, three depth images, the two samplers), used as set 3 by the far land, 2 by the game's prims, 1 by the sea
    {
        const VkDescriptorSetLayoutBinding b[6] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                   {1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                   {2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                   {3, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                   {4, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
                                                   {5, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
        VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        dl.bindingCount = 6, dl.pBindings = b;
        vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &sh_dsl_), "vkCreateDescriptorSetLayout(shadow)");
        const VkDescriptorPoolSize ps[3] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1}, {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 3}, {VK_DESCRIPTOR_TYPE_SAMPLER, 2}};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 1, dpi.poolSizeCount = 3, dpi.pPoolSizes = ps;
        vk_check(vkCreateDescriptorPool(dev_, &dpi, nullptr, &sh_dp_), "vkCreateDescriptorPool(shadow)");
        VkDescriptorSetAllocateInfo a{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        a.descriptorPool = sh_dp_, a.descriptorSetCount = 1, a.pSetLayouts = &sh_dsl_;
        vk_check(vkAllocateDescriptorSets(dev_, &a, &sh_set_), "vkAllocateDescriptorSets(shadow)");
        void *mp = nullptr;
        make_buffer(640, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, sh_ubo_, sh_ubo_mem_, &mp);
        sh_ubo_ptr_ = static_cast<float *>(mp);
        std::memset(sh_ubo_ptr_, 0, 512);
        const VkDescriptorBufferInfo bi{sh_ubo_, 0, kShUboFloats * 4};
        const VkDescriptorImageInfo ii[3] = {{VK_NULL_HANDLE, sh_map_[0].view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}, {VK_NULL_HANDLE, sh_map_[1].view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}, {VK_NULL_HANDLE, sh_map_[2].view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}};
        const VkDescriptorImageInfo si1{sh_cmp_smp_, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED}, si2{sh_raw_smp_, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        VkWriteDescriptorSet w[6] = {};
        for (int i = 0; i < 6; ++i) w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, w[i].dstSet = sh_set_, w[i].dstBinding = static_cast<std::uint32_t>(i), w[i].descriptorCount = 1;
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[0].pBufferInfo = &bi;
        for (int i = 0; i < 3; ++i) w[1 + i].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w[1 + i].pImageInfo = &ii[i];
        w[4].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[4].pImageInfo = &si1;
        w[5].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[5].pImageInfo = &si2;
        vkUpdateDescriptorSets(dev_, 6, w, 0, nullptr);
    }
    // pipeline layouts: far land (tex, sampler, lights, shadow; push 112), the game's prims (tex, sampler, shadow; push 96), the sea (its set, shadow), the caster pass (48 bytes of rows)
    {
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        const VkDescriptorSetLayout fl[4] = {set_tex_, set_smp_, set_far_, sh_dsl_};
        VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, 128};   // B75: + fog
        pl.setLayoutCount = 4, pl.pSetLayouts = fl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &far_sh_layout_), "vkCreatePipelineLayout(far shadow)");
        const VkDescriptorSetLayout wl[3] = {set_tex_, set_smp_, sh_dsl_};
        VkPushConstantRange pw{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PushConstants)};
        pl.setLayoutCount = 3, pl.pSetLayouts = wl, pl.pPushConstantRanges = &pw;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &world_sh_layout_), "vkCreatePipelineLayout(world shadow)");
        const VkDescriptorSetLayout cl[1] = {set_tex_};
        VkPushConstantRange pc{VK_SHADER_STAGE_VERTEX_BIT, 0, 48};
        pl.setLayoutCount = 0, pl.pSetLayouts = nullptr, pl.pPushConstantRanges = &pc;
        (void)cl;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &sh_cast_pl_), "vkCreatePipelineLayout(shadow cast)");
    }
    // the caster pipeline: positions only, depth test LESS (0 = nearest the sun), both sides, no bias, no colour
    {
        VkPipelineShaderStageCreateInfo st{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        st.stage = VK_SHADER_STAGE_VERTEX_BIT, st.module = sh_cast_vs_, st.pName = "main";
        const VkVertexInputBindingDescription bind{0, static_cast<std::uint32_t>(sizeof(FarVertex)), VK_VERTEX_INPUT_RATE_VERTEX};
        const VkVertexInputAttributeDescription at{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0};
        VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &bind, vin.vertexAttributeDescriptionCount = 1, vin.pVertexAttributeDescriptions = &at;
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = 1, vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL, rs.cullMode = VK_CULL_MODE_NONE, rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, rs.lineWidth = 1.0f;
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_TRUE, ds.depthCompareOp = VK_COMPARE_OP_LESS;
        VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount = 1, pi.pStages = &st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = sh_cast_pl_, pi.renderPass = sh_rp_;
        skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv_str("shadow cast"), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &sh_cast_pipe_), "vkCreateGraphicsPipelines(shadow cast)"); return 0; });  // B134
    }
    if (sea2_on_ && sea2_dsl_) {   // the new sea with shadows: its own set 0, the shadow set as set 1
        const VkDescriptorSetLayout sl[2] = {sea2_dsl_, sh_dsl_};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = 2, pl.pSetLayouts = sl;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &sea_sh_pl_), "vkCreatePipelineLayout(sea shadow)");
        sea2_make_pipeline(sea_sh_pl_, sh_sea_fs_, sea_sh_pipe_);
    }
    if (far_qp_) {
        VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 2;
        if (vkCreateQueryPool(dev_, &qi, nullptr, &sh_qp_) != VK_SUCCESS) sh_qp_ = VK_NULL_HANDLE;
    }
    // the receiver pipelines now, so that the first shadow frame does not compile them
    pipeline_for(1u | 8u | 16u | 32u | (1u << 12) | (1u << 14)), pipeline_for(8u | 16u | 32u | (1u << 12) | (1u << 14));
    if (a2c_on_) pipeline_for(8u | 16u | 32u | (1u << 12) | (1u << 13) | (1u << 14));
    for (std::uint32_t dt = 0; dt < 2; ++dt)
        for (std::uint32_t dw = 0; dw < 2; ++dw) {
            if (sh_lt_cfg_) pipeline_for(1u | dt << 3 | dw << 4 | 1u << 5 | 1u << 14);   // B58: translucent prims (clouds, rain) get the lightning too
            pipeline_for(dt << 3 | dw << 4 | 1u << 5 | 1u << 14);
            if (a2c_on_) pipeline_for(dt << 3 | dw << 4 | 1u << 5 | 1u << 13 | 1u << 14);
        }
    sh_ready_ = true;
    std::fprintf(stderr, "[skyo-shadow] SKYO_VR_SUN_SHADOWS ON (default 0): maps %d (SKYO_VR_SHADOW_MAPS) of %u / %u / %u texels, %.0f MB of depth images | strength %.2f (SKYO_VR_SHADOW_STRENGTH), under a roof %.2f (_ROOF; roof = blocker %.0f..%.0f m above), filter spacing %.2f texels (_SOFT), receiver offset %.1f texels (_OFFSET) + %.2f / %.0f / %.0f m\n",
                 sh_.maps, nn[0], nn[1], nn[2], static_cast<double>(sh_bytes_) / 1048576.0, static_cast<double>(sh_.strength), static_cast<double>(sh_.roof), static_cast<double>(sh_.roof_lo), static_cast<double>(sh_.roof_hi), static_cast<double>(sh_.soft), static_cast<double>(sh_.offs), sh_.bias[0], sh_.bias[1], sh_.bias[2]);
    std::fprintf(stderr, "[skyo-shadow]   sun clamped to at least %.1f deg, strength fades from full at %.1f deg to 0 at the horizon | redraw after %.0f m or %.3f deg | the game's prims %s (_OBJ), far objects %s (_FAROBJ), the new sea %s (_SEA), own aircraft %s (_OWN) | debug view %d (_DEBUG: 1 maps, 2 factor, 3 roof)%s\n",
                 static_cast<double>(sh_.min_el), static_cast<double>(sh_.full_el), sh_.redraw_m, sh_.redraw_deg, sh_.obj ? "ON" : "off", sh_.farobj ? "ON" : "off", sh_.sea && sea_sh_pipe_ ? "ON" : "off", sh_.own ? "ON" : "off", sh_.dbg, sh_.test_sun ? " | TEST sun override (SKYO_VR_SHADOW_SUN)" : "");
    std::fprintf(stderr, "[skyo-shadow]   keys: Shift+F10 shadows on / off (now %s), Ctrl+Shift+F10 debug view cycle, Ctrl+Alt+Shift+F10 force a redraw (SKYO_VR_SHADOW_KEY = virtual-key code, 0 = none); every press is logged\n", sh_live_ ? "ON" : "OFF");
}

// the Shift+F10 action (also called by the test switch SKYO_VR_SHADOW_KEY_TEST)
void sh_toggle(const Mesh &ms, const char *who) {
    if (sh_freed_) { std::fprintf(stderr, "[skyo-shadow] %s: ignored: the shadow memory was freed at start-up (SKYO_VR_SHADOW_FREE); restart with SHADOWS on\n", who); return; }
    sh_live_ = !sh_live_, sh_fade_t0_ = Clock::now(), sh_fade_t0_valid_ = true;
    std::fprintf(stderr, "[skyo-shadow] %s: sun shadows %s at field %llu\n", who, sh_live_ ? "ON" : "OFF", static_cast<unsigned long long>(ms.field));
}
bool sh_key_down(int mask) const {   // mask 1 = Shift, 2 = Ctrl, 4 = Alt must be down and no others
#if defined(_WIN32)
    const bool s = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0, c = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0, a = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
    return ((mask & 1) != 0) == s && ((mask & 2) != 0) == c && ((mask & 4) != 0) == a && (GetAsyncKeyState(sh_.key) & 0x8000) != 0;
#else
    (void)mask; return false;
#endif
}

void sh_poll() {   // after the frame fence: the redraw's GPU time
    if (!sh_ts_pending_ || !sh_qp_) return;
    std::uint64_t r[2] = {};
    if (vkGetQueryPoolResults(dev_, sh_qp_, 0, 2, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) {
        const double ms = static_cast<double>(r[1] - r[0]) * far_ts_period_ * 1e-6;
        sh_redraw_gpu_.add(ms);
        std::fprintf(stderr, "[skyo-shadow] redraw GPU time (the three maps, clear + draw): %.3f ms\n", ms);
    }
    sh_ts_pending_ = false;
}

double sh_dist_c(const FarChunk &c) const {   // the picture's distance rule with the maps' centre in place of the eye
    const double tx = c.x * 4000.0 - sh_C_[0], ty = -sh_C_[1], tz = c.z * 4000.0 - sh_C_[2];
    const double cy = 0.5 * (c.ymin + c.ymax);
    const double cx2 = tx + 2000.0, cz2 = tz + 2000.0, cy2 = ty + cy;
    return std::sqrt(cx2 * cx2 + cy2 * cy2 + cz2 * cz2);
}
int sh_level_c(const FarChunk &c) const { const double d = sh_dist_c(c); return d < far_l0_ ? 0 : d < far_l1_ ? 1 : 2; }

// the chunk's box in the light frame against the map's rectangle
bool sh_cull(const ShMap &m, const FarChunk &c) const {
    const double X0 = c.x * 4000.0, Z0 = c.z * 4000.0, Y0 = std::min(c.ymin, c.ymax), Y1 = std::max(c.ymin, c.ymax);
    double ul = 1e30, uh = -1e30, bl = 1e30, bh = -1e30;
    for (int i = 0; i < 8; ++i) {
        const double p[3] = {X0 + ((i & 1) ? 4000.0 : 0.0), (i & 2) ? Y1 : Y0, Z0 + ((i & 4) ? 4000.0 : 0.0)};
        const double a = sh_dot(p, sh_fr_.u), b = sh_dot(p, sh_fr_.v);
        ul = std::min(ul, a), uh = std::max(uh, a), bl = std::min(bl, b), bh = std::max(bh, b);
    }
    return !(uh < m.u0 || ul > m.u0 + m.wu || bh < m.b0 || bl > m.b0 + m.wb);
}
std::uint64_t sh_chunk_tris(const FarChunk &c, int lv) const {
    const FarLod &Lo = c.lod[lv];
    if (lv != 0) return Lo.nidx / 3;
    std::uint64_t t = 0;
    for (std::uint32_t gi = 0; gi < c.ngrp; ++gi) { const FarGroup &G = far_groups_[c.grp0 + gi]; if (G.tex == kFarNoTex && G.tint[3] == 1) continue; t += (G.real ? G.real : G.count) / 3; }
    return t;
}
// records the draws of one chunk into the open map pass; returns its triangles
std::uint64_t sh_draw_chunk(const ShMap &m, const FarChunk &c, int lv, std::uint32_t &draws) {
    const double iw = 1.0 / (m.dmax - m.dmin);
    const FarLod &Lo = c.lod[lv];
    const double org[3] = {c.x * 4000.0, 0.0, c.z * 4000.0};
    float rows[12];
    for (int i = 0; i < 3; ++i) rows[i] = static_cast<float>(2.0 * sh_fr_.u[i] / m.wu), rows[4 + i] = static_cast<float>(2.0 * sh_fr_.v[i] / m.wb), rows[8 + i] = static_cast<float>(-sh_fr_.w[i] * iw);
    rows[3] = static_cast<float>(2.0 * (sh_dot(org, sh_fr_.u) - m.u0) / m.wu - 1.0), rows[7] = static_cast<float>(2.0 * (sh_dot(org, sh_fr_.v) - m.b0) / m.wb - 1.0), rows[11] = static_cast<float>((m.dmax - sh_dot(org, sh_fr_.w)) * iw);
    vkCmdPushConstants(cmd_, sh_cast_pl_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof rows, rows);
    std::uint64_t tris = 0;
    if (lv == 0) {
        for (std::uint32_t gi = 0; gi < c.ngrp; ++gi) {
            const FarGroup &G = far_groups_[c.grp0 + gi];
            if (G.tex == kFarNoTex && G.tint[3] == 1) continue;   // the see-through pieces (rivers, falling water, fences) cast nothing
            const std::uint32_t cnt = G.real ? G.real : G.count;
            if (!cnt) continue;
            vkCmdDrawIndexed(cmd_, cnt, 1, Lo.first + G.first, Lo.voff, 0);
            ++draws, tris += cnt / 3;
        }
    } else {
        vkCmdDrawIndexed(cmd_, Lo.nidx, 1, Lo.first, Lo.voff, 0);
        ++draws, tris += Lo.nidx / 3;
    }
    return tris;
}
void sh_pass_begin(ShMap &m, bool load) {
    VkClearValue cv{};
    cv.depthStencil = {1.0f, 0};
    VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
    bi.renderPass = load ? sh_rp_load_ : sh_rp_, bi.framebuffer = m.fb, bi.renderArea.extent = {m.n, m.n}, bi.clearValueCount = 1, bi.pClearValues = &cv;
    vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport vp{0, 0, float(m.n), float(m.n), 0, 1};
    const VkRect2D sc{{0, 0}, {m.n, m.n}};
    vkCmdSetViewport(cmd_, 0, 1, &vp);
    vkCmdSetScissor(cmd_, 0, 1, &sc);
    const VkDeviceSize zero = 0;
    vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, sh_cast_pipe_);
    vkCmdBindVertexBuffers(cmd_, 0, 1, &far_vb_, &zero);
    vkCmdBindIndexBuffer(cmd_, far_ib_, 0, VK_INDEX_TYPE_UINT32);
}

// B57: the first drawing, one slice per picture. The first call fixes the sun, the centre, each map's box and the list of its chunks (so a centre that moves meanwhile changes nothing); every call then draws about
// 1 / slices of one map's triangles (the first slice also clears it). Returns true when the last slice of the last map has been recorded.
bool sh_stage_slice(const Mesh &ms, const double sun[3], const char *why) {
    const auto t0 = Clock::now();
    if (sh_stage_ < 0) {
        for (int i = 0; i < 3; ++i) sh_stage_sun_[i] = sun[i], sh_stage_C_[i] = sh_C_[i];
        sh_fr_ = sh_make_frame(sun);
        std::uint64_t all = 0;
        for (int k = 0; k < 3; ++k) {
            sh_list_[k].clear(), sh_pos_[k] = 0, sh_msl_[k] = 0, sh_tris_tot_[k] = 0;
            ShMap &m = sh_map_[k];
            m.chunks = m.draws = 0, m.tris = 0, m.drawn = false;
            if (!sh_map_used(k)) continue;
            sh_geometry(k, sh_fr_, m);
            for (std::size_t ci = 0; ci < far_chunks_.size(); ++ci) {
                const FarChunk &c = far_chunks_[ci];
                if (!sh_cull(m, c)) continue;
                const int lv = sh_level_c(c);
                if (!c.lod[lv].nidx) continue;
                const std::uint64_t t = sh_chunk_tris(c, lv);
                sh_list_[k].push_back({static_cast<std::uint32_t>(ci), lv, t});
                sh_tris_tot_[k] += t, ++m.chunks;
            }
            all += sh_tris_tot_[k];
        }
        sh_stage_ = 0;
        while (sh_stage_ < 3 && !sh_map_used(sh_stage_)) ++sh_stage_;
        sh_stage_slices_ = 0;
        std::fprintf(stderr, "[skyo-shadow] field %llu: first drawing starts (%s): %llu triangles in all (near %llu, middle %llu, world %llu), about %d slices per map, no shadows until all maps are complete\n", static_cast<unsigned long long>(ms.field), why,
                     static_cast<unsigned long long>(all), static_cast<unsigned long long>(sh_tris_tot_[0]), static_cast<unsigned long long>(sh_tris_tot_[1]), static_cast<unsigned long long>(sh_tris_tot_[2]), sh_.slices);
    }
    const int k = sh_stage_;
    ShMap &m = sh_map_[k];
    const int nsl = std::max(1, k == 2 ? sh_.slices * 2 / 3 : sh_.slices);
    const std::uint64_t budget = (sh_tris_tot_[k] + static_cast<std::uint64_t>(nsl) - 1) / static_cast<std::uint64_t>(nsl);
    if (sh_qp_) { vkCmdResetQueryPool(cmd_, sh_qp_, 0, 2); vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, sh_qp_, 0); }
    sh_pass_begin(m, sh_msl_[k] != 0);
    std::uint64_t got = 0;
    while (sh_pos_[k] < sh_list_[k].size() && got < budget) {
        const ShDraw &d = sh_list_[k][sh_pos_[k]++];
        got += sh_draw_chunk(m, far_chunks_[d.ci], d.lv, m.draws);
    }
    m.tris += got;
    vkCmdEndRenderPass(cmd_);
    if (sh_qp_) { vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sh_qp_, 1); sh_ts_pending_ = true; }
    ++sh_stage_slices_, ++sh_msl_[k];
    bool done = false;
    if (sh_pos_[k] >= sh_list_[k].size()) {
        m.drawn = true;
        do ++sh_stage_; while (sh_stage_ < 3 && !sh_map_used(sh_stage_));
        if (sh_stage_ >= 3) done = true;
    }
    if (done) {
        sh_stage_ = -1;
        sh_maps_valid_ = true, sh_fade_t0_ = Clock::now(), sh_fade_t0_valid_ = true;   // the 1 s fade in starts with the FIRST complete set only
        for (int i = 0; i < 3; ++i) sh_maps_C_[i] = sh_stage_C_[i], sh_maps_sun_[i] = sh_stage_sun_[i];
        ++sh_redraws_;
        std::fprintf(stderr, "[skyo-shadow] field %llu: first drawing complete after %d slices: near %u chunks %u draws %llu tris, middle %u / %u / %llu, world %u / %u / %llu\n", static_cast<unsigned long long>(ms.field), sh_stage_slices_,
                     sh_map_[0].chunks, sh_map_[0].draws, static_cast<unsigned long long>(sh_map_[0].tris), sh_map_[1].chunks, sh_map_[1].draws, static_cast<unsigned long long>(sh_map_[1].tris), sh_map_[2].chunks, sh_map_[2].draws, static_cast<unsigned long long>(sh_map_[2].tris));
    }
    sh_redraw_cpu_.add(ms_between(t0, Clock::now()));
    return done;
}

// draws the three maps from the land at the levels of the centre C
void sh_redraw(const Mesh &ms, const double sun[3], const char *why, int kmask = 7) {
    const auto t0 = Clock::now();
    sh_fr_ = sh_make_frame(sun);
    if (sh_qp_) { vkCmdResetQueryPool(cmd_, sh_qp_, 0, 2); vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, sh_qp_, 0); }
    std::uint32_t tot_draws = 0; std::uint64_t tot_tris = 0;
    const int nmaps = sh_.maps >= 3 ? 3 : sh_.maps == 2 ? 3 : 1;   // 2 = near + world: the middle map is skipped
    for (int k = 0; k < nmaps; ++k) {
        ShMap &m = sh_map_[k];
        if (sh_.maps == 2 && k == 1) continue;
        if (!(kmask >> k & 1)) continue;
        sh_geometry(k, sh_fr_, m);
        m.chunks = 0, m.draws = 0, m.tris = 0;
        sh_pass_begin(m, false);
        for (std::size_t ci = 0; ci < far_chunks_.size(); ++ci) {
            const FarChunk &c = far_chunks_[ci];
            if (!sh_cull(m, c)) continue;
            const int lv = sh_level_c(c);
            if (!c.lod[lv].nidx) continue;
            ++m.chunks;
            m.tris += sh_draw_chunk(m, c, lv, m.draws);
        }
        vkCmdEndRenderPass(cmd_);
        m.drawn = true;
        tot_draws += m.draws, tot_tris += m.tris;
    }
    if (sh_qp_) { vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, sh_qp_, 1); sh_ts_pending_ = true; }
    if (kmask != 7 && kmask != 4) { /* partial draw of the first staging: not valid yet */ }
    else { if (!sh_maps_valid_) sh_fade_t0_ = Clock::now(), sh_fade_t0_valid_ = true; sh_maps_valid_ = true; }   // the 1 s fade in starts with the FIRST complete set only, never at a later redraw
    for (int i = 0; i < 3; ++i) sh_maps_C_[i] = sh_C_[i], sh_maps_sun_[i] = sun[i];
    ++sh_redraws_;
    const double cpu = ms_between(t0, Clock::now());
    sh_redraw_cpu_.add(cpu);
    if (sh_redraws_ <= 400)
        std::fprintf(stderr, "[skyo-shadow] field %llu: REDRAW %u (%s): centre (%.0f, %.0f, %.0f), sun el %.2f az %.1f deg | near %u chunks %u draws %llu tris, middle %u / %u / %llu, world %u / %u / %llu | record CPU %.3f ms\n",
                     static_cast<unsigned long long>(ms.field), sh_redraws_, why, sh_C_[0], sh_C_[1], sh_C_[2], sh_fr_.el * 57.29578, std::atan2(sun[2], sun[0]) * 57.29578,
                     sh_map_[0].chunks, sh_map_[0].draws, static_cast<unsigned long long>(sh_map_[0].tris), sh_map_[1].chunks, sh_map_[1].draws, static_cast<unsigned long long>(sh_map_[1].tris), sh_map_[2].chunks, sh_map_[2].draws, static_cast<unsigned long long>(sh_map_[2].tris), cpu);
    (void)tot_draws; (void)tot_tris;
}

// per picture (both eyes), before the eye passes: the keys, the sun, the centre and the maps, and the frame's uniform data
void shadow_frame() {
    sh_use_ = sh_world_on_ = sh_sea_on_ = sh_farobj_on_ = sh_lt_frame_ = false;
    if (!sh_ready_ || !mesh_ || stale_) return;
    const Mesh &ms = *mesh_;
    if (sh_lt_cfg_ && !sh_lay_done_) sh_init_layouts();
    if (!sh_toggle_at_.empty() && ms.field != sh_toggle_last_) {   // TEST ONLY (SKYO_VR_SHADOW_KEY_TEST="field,field,..."): the same toggle as the key, at the first picture at or after each field
        sh_toggle_last_ = ms.field;
        while (!sh_toggle_at_.empty() && ms.field >= sh_toggle_at_.front()) { sh_toggle_at_.erase(sh_toggle_at_.begin()); sh_toggle(ms, "SKYO_VR_SHADOW_KEY_TEST (the key's action)"); }
    }
    if (sh_.key) {   // Shift + F10 / Ctrl + Shift + F10 / Ctrl + Alt + Shift + F10, edge triggered
        const int which = sh_key_down(1) ? 1 : sh_key_down(3) ? 2 : sh_key_down(7) ? 3 : 0;
        if (which && !sh_key_last_) {
            if (which == 1) sh_toggle(ms, "key Shift+F10");
            else if (which == 2) { sh_dbg_ = (sh_dbg_ + 1) % 4; std::fprintf(stderr, "[skyo-shadow] key Ctrl+Shift+F10: debug view %u (0 off, 1 maps tinted, 2 shadow factor, 3 roof) at field %llu\n", sh_dbg_, static_cast<unsigned long long>(ms.field)); }
            else { sh_force_ = true; std::fprintf(stderr, "[skyo-shadow] key Ctrl+Alt+Shift+F10: forced redraw at field %llu\n", static_cast<unsigned long long>(ms.field)); }
        }
        sh_key_last_ = which != 0;
    }
    if (ms.field == sh_last_field_ && !sh_force_) { /* same field again (display frame between fields): the same state, but the uniform data is rewritten below */ }
    const bool flight = ms.far_valid && !(ms.hud && !ms.flight);
    if (sh_lt_cfg_ && ms.far_lt[0] > 0.0f) {   // B58: one line per picture of a flash (the first 60)
        static int n = 0;
        if (n < 60) { ++n; std::fprintf(stderr, "[skyo-lightning] render field %llu: intensity %.3f age %.0f fields, bolt at dx %.0f dz %.0f, y %.0f..%.0f, far_valid %d flight %d land own %d shadows live %d\n", static_cast<unsigned long long>(ms.field), static_cast<double>(ms.far_lt[0]), static_cast<double>(ms.far_lt[6]), ms.far_lt[1] - ms.far_eye[0], ms.far_lt[2] - ms.far_eye[2], static_cast<double>(ms.far_lt[3]), static_cast<double>(ms.far_lt[4]), ms.far_valid ? 1 : 0, flight ? 1 : 0, land_use_own_ ? 1 : 0, sh_live_ ? 1 : 0); }
    }
    if (!flight || !land_use_own_) { sh_stage_ = -1; return; }   // (no lightning light here either: it needs our land)   // (a first drawing in slices starts again after a menu)   // menus, hangar, cuts, or the game's land as the source: the game's picture
    // the centre of the maps (and so the picture's land levels): moves after redraw_m of travel
    const double E[3] = {ms.far_eye[0], ms.far_eye[1], ms.far_eye[2]};
    bool c_moved = false;
    if (!sh_C_valid_) { for (int i = 0; i < 3; ++i) sh_C_[i] = E[i]; sh_C_valid_ = true, c_moved = true; }
    else {
        const double dx = E[0] - sh_C_[0], dz = E[2] - sh_C_[2];
        if (std::sqrt(dx * dx + dz * dz) >= sh_.redraw_m) { for (int i = 0; i < 3; ++i) sh_C_[i] = E[i]; c_moved = true; }
    }
    if (sh_.test_sun && sh_light_known(ms)) {   // TEST ONLY (SKYO_VR_SHADOW_SUN): the game's first light itself is turned to the test sun, so the picture's lighting and the shadow agree (also with the shadows off)
        const double r = 3.14159265358979 / 180.0, e = sh_.test_el * r, a = sh_.test_az * r;
        float *fl = const_cast<float *>(ms.far_light);
        fl[0] = static_cast<float>(std::cos(e) * std::cos(a)), fl[4] = static_cast<float>(-std::sin(e)), fl[8] = static_cast<float>(std::cos(e) * std::sin(a));
    }
    if (!sh_live_) { sh_fade_t0_valid_ = false; sh_lt_only(ms); return; }
    if (!sh_light_known(ms)) { sh_lt_only(ms); return; }   // the light words read as zero: night / not yet known: the game's picture
    double sun[3], el_true = 0.0;
    sh_sun_dir(ms, sun, &el_true);
    const double fade = std::min(1.0, std::max(0.0, el_true / std::max(0.1, static_cast<double>(sh_.full_el))));
    double fade_s = fade * fade * (3.0 - 2.0 * fade);
    if (fade_s <= 0.002) { sh_lt_only(ms); return; }       // sun at or under the horizon: no shadow strength left
    if (sh_maps_valid_ && sh_fade_t0_valid_) { const double ft = std::min(1.0, ms_between(sh_fade_t0_, Clock::now()) / 1000.0); fade_s *= ft * ft * (3.0 - 2.0 * ft); }   // fade in over about 1 s after the first drawing or a toggle on
    // redraw?
    const char *why = nullptr;
    char wb[96];
    if (!sh_maps_valid_) why = "first (staged: one map per frame)";
    else if (sh_force_) why = "forced";
    else if (sh_maps_C_[0] != sh_C_[0] || sh_maps_C_[1] != sh_C_[1] || sh_maps_C_[2] != sh_C_[2]) { std::snprintf(wb, sizeof wb, "centre moved %.0f m", std::sqrt((sh_C_[0] - sh_maps_C_[0]) * (sh_C_[0] - sh_maps_C_[0]) + (sh_C_[2] - sh_maps_C_[2]) * (sh_C_[2] - sh_maps_C_[2]))); why = wb; }
    else {
        const double cs = sh_dot(sun, sh_maps_sun_);
        const double ang = std::acos(std::min(1.0, std::max(-1.0, cs))) * 57.29578;
        if (ang >= sh_.redraw_deg) { std::snprintf(wb, sizeof wb, "sun moved %.3f deg", ang); why = wb; }
        else if (sh_.force_every > 0 && ms.field != sh_last_field_ && ms.field % static_cast<std::uint64_t>(sh_.force_every) == 0) why = "test cadence";
    }
    (void)c_moved;
    if (why && !sh_maps_valid_ && !sh_force_) {   // the first drawing: sliced over many pictures; no shadows until all maps are there, then a fade in over about 1 s
        const bool done = sh_stage_slice(ms, sun, why);
        sh_last_field_ = ms.field;
        (void)done;   // the picture of the last slice has no shadow data yet either: the fade starts from the next one
        sh_lt_only(ms);
        return;
    }
    if (why) { sh_redraw(ms, sun, why); sh_force_ = false; }
    sh_last_field_ = ms.field;
    // this frame's uniform data
    float *u = sh_ubo_ptr_;
    std::memset(u, 0, kShUboFloats * 4);
    for (int k = 0; k < 3; ++k) {
        const ShMap &m = sh_map_[k];
        const double iw = 1.0 / (m.dmax - m.dmin);
        for (int i = 0; i < 3; ++i) u[0 + 4 * k + i] = static_cast<float>(2.0 * sh_fr_.u[i] / m.wu), u[12 + 4 * k + i] = static_cast<float>(2.0 * sh_fr_.v[i] / m.wb), u[24 + 4 * k + i] = static_cast<float>(-sh_fr_.w[i] * iw);
        u[0 + 4 * k + 3] = static_cast<float>(2.0 * (sh_dot(E, sh_fr_.u) - m.u0) / m.wu - 1.0);
        u[12 + 4 * k + 3] = static_cast<float>(2.0 * (sh_dot(E, sh_fr_.v) - m.b0) / m.wb - 1.0);
        u[24 + 4 * k + 3] = static_cast<float>((m.dmax - sh_dot(E, sh_fr_.w)) * iw);
        u[36 + 4 * k + 0] = static_cast<float>(m.tu), u[36 + 4 * k + 1] = static_cast<float>(m.tb), u[36 + 4 * k + 2] = 1.0f / static_cast<float>(m.n), u[36 + 4 * k + 3] = static_cast<float>(sh_.bias[k]);
    }
    for (int i = 0; i < 3; ++i) u[48 + i] = static_cast<float>(sh_fr_.u[i]), u[52 + i] = static_cast<float>(sh_fr_.v[i]), u[56 + i] = static_cast<float>(sun[i]);
    u[59] = static_cast<float>(std::sin(sh_fr_.el));
    u[60] = sh_.strength * static_cast<float>(fade_s), u[61] = sh_.roof * static_cast<float>(fade_s), u[62] = sh_.soft, u[63] = sh_.offs;
    const double z2 = sh_.maps == 2 ? sh_.z0 : sh_.z2, z3 = sh_.maps == 2 ? sh_.z1 : sh_.z3;
    u[64] = static_cast<float>(sh_.z0), u[65] = static_cast<float>(sh_.z1), u[66] = static_cast<float>(z2), u[67] = static_cast<float>(z3);
    u[68] = static_cast<float>(sh_C_[0] - E[0]), u[69] = static_cast<float>(sh_C_[1] - E[1]), u[70] = static_cast<float>(sh_C_[2] - E[2]), u[71] = static_cast<float>(sh_dbg_);
    u[72] = sh_.maps == 1 ? 1.0f : sh_.maps == 2 ? 5.0f : 7.0f, u[73] = sh_.roof_lo, u[74] = sh_.roof_hi, u[75] = static_cast<float>(E[1]);
    {   // game prims: mesh -> eye-relative world (columns), and the game's lights
        const float sc = ms.far_scale;
        const double sg[3] = {1.0, -1.0, -1.0};
        for (int k = 0; k < 3; ++k) for (int j = 0; j < 3; ++j) u[76 + 4 * k + j] = static_cast<float>(ms.far_m[j * 3 + k] * sg[k] / sc);
        for (int k = 0; k < 3; ++k) {
            u[88 + 4 * k + 0] = ms.far_light[k], u[88 + 4 * k + 1] = ms.far_light[4 + k], u[88 + 4 * k + 2] = ms.far_light[8 + k];
            for (int j = 0; j < 3; ++j) u[100 + 4 * k + j] = ms.far_light[12 + 4 * k + j];
        }
        for (int j = 0; j < 3; ++j) u[112 + j] = ms.far_light[24 + j];
        const auto lum = [](const float *c) { return (c[0] + c[1] + c[2]) / 3.0f; };
        const float s0 = lum(ms.far_light + 12) * std::max(0.0f, -ms.far_light[4]);
        const float tot = s0 + lum(ms.far_light + 16) * std::max(0.0f, -ms.far_light[5]) + lum(ms.far_light + 20) * std::max(0.0f, -ms.far_light[6]) + lum(ms.far_light + 24);
        u[116] = tot > 1e-4f ? s0 / tot : 0.0f;
    }
    u[117] = sh_.edge ? 1.0f : 0.0f, u[119] = sh_.edge_band;
    if (sh_.alt) {
        const std::uint32_t b = sh_frames_on_ & 7u;
        u[117] = (b & 1) ? 1.0f : 0.0f, u[71] = (b & 2) ? 2.0f : 0.0f, u[61] = (b & 4) ? u[60] : u[61];
        std::fprintf(stderr, "[skyo-shadow] alt field %llu bits %u | previous frame GPU ms: far land %.3f eye pass %.3f\n", static_cast<unsigned long long>(ms.field), b, far_gpu_ms_.v.empty() ? -1.0 : far_gpu_ms_.v.back(), eyes_gpu_ms_.v.empty() ? -1.0 : eyes_gpu_ms_.v.back());
    }
    if (sh_lt_active(ms)) { sh_fill_lt(u, ms); sh_lt_frame_ = true; ++sh_lt_frames_; }
    sh_fill_pool(u);   // B63
    sh_use_ = true;
    sh_world_on_ = sh_.obj, sh_sea_on_ = sh_.sea && sea_sh_pipe_ != VK_NULL_HANDLE, sh_farobj_on_ = sh_.farobj;
    ++sh_frames_on_;
    if (!sh_active_logged_) { sh_active_logged_ = true; std::fprintf(stderr, "[skyo-shadow] field %llu: shadows active (true sun el %.2f deg, strength factor %.2f, shadow sun el %.2f deg)\n", static_cast<unsigned long long>(ms.field), el_true, fade_s, sh_fr_.el * 57.29578); }
}

void print_shadow_stats() {
    if (!sh_ready_) return;
    std::fprintf(stderr, "[skyo-shadow]   so far: %u redraws, frames with shadows %u | redraw GPU ms mean %.3f max %.3f (%zu), record CPU ms mean %.3f max %.3f | maps drawn: near %u chunks, middle %u, world %u | centre (%.0f, %.0f)\n",
                 sh_redraws_, sh_frames_on_, sh_redraw_gpu_.mean(), sh_redraw_gpu_.max(), sh_redraw_gpu_.v.size(), sh_redraw_cpu_.mean(), sh_redraw_cpu_.max(), sh_map_[0].chunks, sh_map_[1].chunks, sh_map_[2].chunks, sh_C_[0], sh_C_[2]);
}

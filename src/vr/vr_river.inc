// ------------------------------------------------------------------------------------------------ SKYO_VR_RIVERS (B243, docs\CLUTTER.md): the brown and blue-green rivers, drawn by us near and far
// Included inside class Renderer after vr_clutter.inc. Switch: SKYO_VR_RIVERS 0..1 (default 1 = strength of ripples / reflection; 0 = off: the game's river and our old flat far colour).
// Geometry from the far land file (the untextured "odd" triangles of the squares in vr_river.h). The file carries no picture coordinates for them, so the game's own scroll direction is not known here:
// the flow runs along the channel (from the banks' direction), one way along a whole connected river, downhill where the water has a slope (on a flat river the sense is a guess).
struct RvV { float x, y, z, fx, fz, speed, bank, kind; };
struct RvPC { float vp[16]; float org[4]; float light[4]; float fog[4]; };
bool rv_on_ = false;
float rv_amount_ = 1.0f;
VkBuffer rv_vb_ = VK_NULL_HANDLE;
VkDeviceMemory rv_vb_mem_ = VK_NULL_HANDLE;
std::uint32_t rv_nv_ = 0, rv_frames_ = 0;
struct RvSq { float x, y, z; std::uint32_t first, count; };
std::vector<RvSq> rv_sq_;
VkPipelineLayout rv_layout_[2] = {};
VkPipeline rv_pipe_[2] = {};

void create_river() {
    rv_amount_ = static_cast<float>(std::min(1.0, std::max(0.0, env_num("SKYO_VR_RIVERS", 1.0))));
    if (rv_amount_ <= 0.0f) { std::fprintf(stderr, "[skyo-river] OFF: SKYO_VR_RIVERS=0\n"); return; }
    if (!far_ready_ || !land_own_requested()) { std::fprintf(stderr, "[skyo-river] OFF: needs the far land and SKYO_VR_LAND_OWN=1\n"); return; }
    std::vector<RvV> out;
    try {
        std::FILE *f = std::fopen(far_file_path().c_str(), "rb");
        std::uint8_t h[32] = {};
        if (!f || !fr_read_at(f, 0, h, 32) || std::memcmp(h, "SKFL", 4) || rd32(h + 4) != 3 || rd32(h + 8) > 2800 || rd32(h + 12) > 65536) { if (f) std::fclose(f); std::fprintf(stderr, "[skyo-river] OFF: far land file not readable\n"); return; }
        const std::uint32_t nc = rd32(h + 8), nt = rd32(h + 12);
        std::vector<std::uint8_t> cd(104ull * nc);
        bool ok = fr_read_at(f, 32 + 16ull * nt, cd.data(), cd.size());
        struct T { float p[3][3]; int kind, sq; };
        struct Shore { float x0, z0; std::vector<float> d, over; };
        std::vector<Shore> shore;
        std::vector<T> tris;
        for (std::uint32_t i = 0; ok && i < nc; ++i) {
            const std::uint8_t *p = cd.data() + 104ull * i;
            std::uint16_t cx, cz;
            std::memcpy(&cx, p, 2), std::memcpy(&cz, p + 2, 2);
            const FarWaterSq *w = far_water_sq(cx, cz);
            if (!w || w->split || w->lo > kWater337 || !skyo::river::is_square(cx * 4000.0 + 1, cz * 4000.0 + 1)) continue;
            const std::uint32_t nv = rd32(p + 20), ni = rd32(p + 24), ng = rd32(p + 92);
            if (nv > 4000000 || ni > 12000000 || ng > 65536) { ok = false; break; }
            std::vector<std::uint8_t> V(28ull * nv), I(4ull * ni), G(40ull * ng);
            ok = fr_read_at(f, rd64(p + 28), V.data(), V.size()) && fr_read_at(f, rd64(p + 36), I.data(), I.size()) && fr_read_at(f, rd64(p + 96), G.data(), G.size());
            // the shore: where the land reaches the water, on a 4 m grid (the water plane itself goes on under the land, so its own outline is not the bank)
            constexpr int G4 = 1001;
            std::vector<float> wat(G4 * G4, -1e9f), lnd(G4 * G4, -1e9f);   // heights above the sea
            auto raster = [&](const float (*tp)[3], std::vector<float> &h) {
                const float ax = tp[0][0] / 4, az = tp[0][2] / 4, bx = tp[1][0] / 4, bz = tp[1][2] / 4, x2 = tp[2][0] / 4, z2 = tp[2][2] / 4;
                const float det = (bz - z2) * (ax - x2) + (x2 - bx) * (az - z2);
                if (std::fabs(det) < 1e-6f) return;
                const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, x2})))), x1 = std::min(G4 - 1, static_cast<int>(std::ceil(std::max({ax, bx, x2}))));
                const int z0 = std::max(0, static_cast<int>(std::floor(std::min({az, bz, z2})))), z1 = std::min(G4 - 1, static_cast<int>(std::ceil(std::max({az, bz, z2}))));
                for (int z = z0; z <= z1; ++z)
                    for (int x = x0; x <= x1; ++x) {
                        const float l0 = ((bz - z2) * (x - x2) + (x2 - bx) * (z - z2)) / det, l1 = ((z2 - az) * (x - x2) + (ax - x2) * (z - z2)) / det, l2 = 1 - l0 - l1;
                        if (l0 < -0.01f || l1 < -0.01f || l2 < -0.01f) continue;
                        float &o = h[static_cast<std::size_t>(z) * G4 + x];
                        o = std::max(o, -(l0 * tp[0][1] + l1 * tp[1][1] + l2 * tp[2][1]));
                    }
            };
            for (std::uint32_t q = 0; ok && q < ng; ++q) {
                const std::uint8_t *g = G.data() + 40ull * q;
                const bool odd = rd32(g) == 0xFFFFFFFFu && g[19] == 1;
                const std::uint32_t first = rd32(g + 8), real = rd32(g + 20);
                for (std::uint32_t k = first; k + 2 < first + real && k + 2 < ni; k += 3) {
                    T t{};
                    t.kind = w->lo == kWater337 ? 1 : 0, t.sq = static_cast<int>(shore.size());
                    for (int e = 0; e < 3; ++e) {
                        const std::uint32_t vi = rd32(I.data() + 4ull * (k + e));
                        if (vi >= nv) { ok = false; break; }
                        std::memcpy(t.p[e], V.data() + 28ull * vi, 12);
                    }
                    if (!ok) break;
                    if (!odd) { raster(t.p, lnd); continue; }
                    const float ax = t.p[1][0] - t.p[0][0], ay = t.p[1][1] - t.p[0][1], az = t.p[1][2] - t.p[0][2], bx = t.p[2][0] - t.p[0][0], by = t.p[2][1] - t.p[0][1], bz = t.p[2][2] - t.p[0][2];
                    const float nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
                    if (std::fabs(ny) <= 0.7f * std::sqrt(nx * nx + ny * ny + nz * nz)) continue;   // flat water only; steep sheets are left
                    raster(t.p, wat);
                    for (int e = 0; e < 3; ++e) t.p[e][0] += cx * 4000.0f, t.p[e][2] += cz * 4000.0f;
                    tris.push_back(t);
                }
            }
            // distance to the nearest dry cell (chamfer, metres, up to 120); outside the square nothing is assumed
            Shore S;
            S.x0 = cx * 4000.0f, S.z0 = cz * 4000.0f, S.d.assign(G4 * G4, 120.0f), S.over.assign(G4 * G4, 0.0f);
            for (std::size_t i = 0; i < S.d.size(); ++i) {
                if (wat[i] < -1e8f || lnd[i] > wat[i] - 0.15f) S.d[i] = 0.0f;
                S.over[i] = wat[i] < -1e8f ? -1.0f : lnd[i] - wat[i];
            }
            for (int pass = 0; pass < 2; ++pass)
                for (int zz = 0; zz < G4; ++zz)
                    for (int xx = 0; xx < G4; ++xx) {
                        const int z = pass ? G4 - 1 - zz : zz, x = pass ? G4 - 1 - xx : xx, o = pass ? 1 : -1;
                        float &v = S.d[static_cast<std::size_t>(z) * G4 + x];
                        auto at = [&](int i, int j, float step) { if (i >= 0 && j >= 0 && i < G4 && j < G4) v = std::min(v, S.d[static_cast<std::size_t>(j) * G4 + i] + step); };
                        at(x + o, z, 4.0f), at(x, z + o, 4.0f), at(x + o, z + o, 5.66f), at(x - o, z + o, 5.66f);
                    }
            shore.push_back(std::move(S));
        }
        std::fclose(f);
        if (!ok || tris.empty()) { std::fprintf(stderr, "[skyo-river] OFF: no river triangles read\n"); return; }
        auto sample = [](const std::vector<float> &g, const Shore &S, float x, float z) {
            const float fx = std::min(999.0f, std::max(0.0f, (x - S.x0) / 4)), fz = std::min(999.0f, std::max(0.0f, (z - S.z0) / 4));
            const int i = static_cast<int>(fx), j = static_cast<int>(fz);
            const float u = fx - i, v = fz - j;
            const std::size_t o = static_cast<std::size_t>(j) * 1001 + i;
            return (g[o] * (1 - u) + g[o + 1] * u) * (1 - v) + (g[o + 1001] * (1 - u) + g[o + 1002] * u) * v;
        };
        // the banks' direction: across the slope of the shore distance, averaged (doubled angle) over a ring of points
        auto axis = [&](const Shore &S, float x, float z, float *out2) {
            float c2 = 0, s2 = 0;
            for (int k = 0; k < 9; ++k) {
                const float a = k * 0.785398f, r = k == 8 ? 0.0f : 28.0f, px = x + r * std::cos(a), pz = z + r * std::sin(a);
                const float gx = sample(S.d, S, px + 8, pz) - sample(S.d, S, px - 8, pz), gz = sample(S.d, S, px, pz + 8) - sample(S.d, S, px, pz - 8);
                c2 += gz * gz - gx * gx, s2 -= 2 * gx * gz;
            }
            const float an = 0.5f * std::atan2(s2, c2);
            out2[0] = std::cos(an), out2[1] = std::sin(an);
        };
        auto key = [](const float *p) { return (static_cast<std::uint64_t>(std::llround(p[0] * 2)) << 24) ^ static_cast<std::uint64_t>(std::llround(p[2] * 2)); };
        // the vertices, shared ones once: position key -> node
        std::unordered_map<std::uint64_t, int> node_of;
        struct Node { float x, y, z, fx, fz, bank, kind; bool done; std::vector<int> nb; };
        std::vector<Node> nodes;
        std::vector<int> corners;
        struct Sub { float a[3], b[3], c[3]; };
        std::vector<Sub> todo;
        int cur_sq = -1;
        for (const T &t : tris) {
            const Shore &S = shore[static_cast<std::size_t>(t.sq)];
            if (t.sq != cur_sq) cur_sq = t.sq, rv_sq_.push_back({S.x0 + 2000.0f, -t.p[0][1], S.z0 + 2000.0f, static_cast<std::uint32_t>(corners.size()), 0});
            todo.assign(1, Sub{});
            std::memcpy(&todo[0], t.p, sizeof(Sub));
            while (!todo.empty()) {
                const Sub u = todo.back();
                todo.pop_back();
                const float edge = std::max({std::hypot(u.a[0] - u.b[0], u.a[2] - u.b[2]), std::hypot(u.b[0] - u.c[0], u.b[2] - u.c[2]), std::hypot(u.a[0] - u.c[0], u.a[2] - u.c[2])});
                float m[7][3];
                for (int i = 0; i < 3; ++i) {
                    m[0][i] = u.a[i], m[1][i] = u.b[i], m[2][i] = u.c[i];
                    m[3][i] = 0.5f * (u.a[i] + u.b[i]), m[4][i] = 0.5f * (u.b[i] + u.c[i]), m[5][i] = 0.5f * (u.c[i] + u.a[i]), m[6][i] = (u.a[i] + u.b[i] + u.c[i]) / 3;
                }
                float dmin = 120.0f, lowest = 1e9f, dmax = 0.0f;
                for (int i = 0; i < 7; ++i) {
                    const float d = sample(S.d, S, m[i][0], m[i][2]);
                    dmin = std::min(dmin, d), dmax = std::max(dmax, d), lowest = std::min(lowest, sample(S.over, S, m[i][0], m[i][2]));
                }
                const bool shore_near = dmin < edge * 0.6f && !(dmax <= 0.0f && lowest > 3.0f);
                if (edge > 96.0f || (shore_near && edge > 11.0f)) {
                    Sub q[4];
                    for (int i = 0; i < 3; ++i) {
                        q[0].a[i] = m[0][i], q[0].b[i] = m[3][i], q[0].c[i] = m[5][i];
                        q[1].a[i] = m[3][i], q[1].b[i] = m[1][i], q[1].c[i] = m[4][i];
                        q[2].a[i] = m[5][i], q[2].b[i] = m[4][i], q[2].c[i] = m[2][i];
                        q[3].a[i] = m[3][i], q[3].b[i] = m[4][i], q[3].c[i] = m[5][i];
                    }
                    todo.insert(todo.end(), q, q + 4);
                    continue;
                }
                if (dmax <= 0.0f && lowest > 2.0f) continue;   // wholly under the land
                int n[3];
                for (int e = 0; e < 3; ++e) {
                    const float *p = m[e];
                    auto r = node_of.emplace(key(p), static_cast<int>(nodes.size()));
                    if (r.second) {
                        float a[2];
                        axis(S, p[0], p[2], a);
                        nodes.push_back({p[0], p[1], p[2], a[0], a[1], std::min(40.0f, sample(S.d, S, p[0], p[2])), static_cast<float>(t.kind), false, {}});
                    }
                    n[e] = r.first->second;
                }
                corners.insert(corners.end(), {n[0], n[1], n[2]});
                for (int e = 0; e < 3; ++e) nodes[n[e]].nb.push_back(n[(e + 1) % 3]), nodes[n[e]].nb.push_back(n[(e + 2) % 3]);
            }
        }
        for (std::size_t i = 0; i < rv_sq_.size(); ++i) rv_sq_[i].count = (i + 1 < rv_sq_.size() ? rv_sq_[i + 1].first : static_cast<std::uint32_t>(corners.size())) - rv_sq_[i].first;
        // one sense along each connected river: spread it from vertex to vertex, then turn the whole river downhill
        std::vector<float> speed(nodes.size(), 1.4f);
        std::vector<int> comp;
        for (std::size_t first = 0; first < nodes.size(); ++first) {
            if (nodes[first].done) continue;
            comp.assign(1, static_cast<int>(first)), nodes[first].done = true;
            for (std::size_t q = 0; q < comp.size(); ++q) {
                const Node &a = nodes[comp[q]];
                for (int i : a.nb) {
                    Node &b = nodes[i];
                    if (b.done) continue;
                    if (a.fx * b.fx + a.fz * b.fz < 0) b.fx = -b.fx, b.fz = -b.fz;
                    b.done = true, comp.push_back(i);
                }
            }
            double down = 0;   // y is DOWN: water runs towards larger y
            for (int i : comp)
                for (int j : nodes[i].nb) down += (nodes[j].y - nodes[i].y) * ((nodes[j].x - nodes[i].x) * nodes[i].fx + (nodes[j].z - nodes[i].z) * nodes[i].fz > 0 ? 1.0 : -1.0);
            if (down < 0) for (int i : comp) nodes[i].fx = -nodes[i].fx, nodes[i].fz = -nodes[i].fz;
        }
        for (int i : corners) {
            const Node &n = nodes[i];
            out.push_back({n.x, n.y, n.z, n.fx, n.fz, speed[i], n.bank, n.kind});
        }
    } catch (...) { std::fprintf(stderr, "[skyo-river] OFF: out of memory\n"); return; }
    void *mp = nullptr;
    if (out.empty() || test_alloc_fail("river") || !try_local_buffer("river shapes", out.data(), sizeof(RvV) * out.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, rv_vb_, rv_vb_mem_)) {   // B282
        if (out.empty() || test_alloc_fail("river") || !try_buffer(sizeof(RvV) * out.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, true, rv_vb_, rv_vb_mem_, &mp)) { std::fprintf(stderr, "[skyo-river] OFF: no graphics memory\n"); return; }
        std::memcpy(mp, out.data(), sizeof(RvV) * out.size());
    }
    rv_nv_ = static_cast<std::uint32_t>(out.size());
    const VkPushConstantRange pcr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(RvPC)};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    VkDescriptorSetLayout none = VK_NULL_HANDLE;
    vk_check(vkCreateDescriptorSetLayout(dev_, &dl, nullptr, &none), "vkCreateDescriptorSetLayout(river)");   // set 0 is unused
    const VkDescriptorSetLayout sl[4] = {none, set_smp_, set_far_, sh_dsl_};
    for (int s = 0; s < (sh_ready_ && sh_dsl_ ? 2 : 1); ++s) {
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount = s ? 4 : 3, pl.pSetLayouts = sl, pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pcr;
        vk_check(vkCreatePipelineLayout(dev_, &pl, nullptr, &rv_layout_[s]), "vkCreatePipelineLayout(river)");
        rv_pipe_[s] = rv_make_pipeline(rv_layout_[s], s ? shader(k_river_sh_vert_spv, sizeof k_river_sh_vert_spv) : shader(k_river_vert_spv, sizeof k_river_vert_spv),
                                       s ? shader(k_river_sh_frag_spv, sizeof k_river_sh_frag_spv) : shader(k_river_frag_spv, sizeof k_river_frag_spv));
    }
    rv_on_ = true;
    skyo::river::g_on.store(true);
    std::fprintf(stderr, "[skyo-river] ON: strength %.2f, %u vertices (SKYO_VR_RIVERS=0 off)\n", static_cast<double>(rv_amount_), rv_nv_);
}

VkPipeline rv_make_pipeline(VkPipelineLayout layout, VkShaderModule vs, VkShaderModule fs) {
    VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
    st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
    st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
    const VkVertexInputBindingDescription bind{0, sizeof(RvV), VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription at[3] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 12}, {2, 0, VK_FORMAT_R32_SFLOAT, 28}};
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    vin.vertexBindingDescriptionCount = 1, vin.pVertexBindingDescriptions = &bind, vin.vertexAttributeDescriptionCount = 3, vin.pVertexAttributeDescriptions = at;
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
    VkPipeline p = VK_NULL_HANDLE;
    skyo_diag::timed("vulkan", "pipeline", skyo_diag::fnv_str("river"), [&] { vk_check(vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &p), "vkCreateGraphicsPipelines(river)"); return 0; });
    return p;
}

void record_river(const Mesh &ms, const Mat4 &proj, const Mat4 &view, const float (*pl)[4], bool shf) {
    if (!rv_on_) return;
    const float sc = ms.far_scale;
    RvPC pc{};
    own_view(ms, pc.fog);
    Mat4 M = identity();
    for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
    const Mat4 vm = mul(view, M), vp = mul(proj, vm);
    std::memcpy(pc.vp, vp.m, sizeof pc.vp);
    for (int k = 0; k < 3; ++k) pc.org[k] = static_cast<float>(ms.far_eye[k]);
    const float t = static_cast<float>(std::fmod(static_cast<double>(ms.field), 215784.0) / 59.94);   // game time: stops in the pause, equal in both eyes
    pc.org[3] = srgb_ ? -1.0f - t : t;
    for (int k = 0; k < 3; ++k) pc.light[k] = ms.water_light[k];
    pc.light[3] = rv_amount_;
    const int s = shf && rv_pipe_[1] ? 1 : 0;
    vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, rv_pipe_[s]);
    const VkDescriptorSet sets[3] = {smp_sets_[4], far_ubo_set_, sh_set_};
    vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, rv_layout_[s], 1, s ? 3 : 2, sets, 0, nullptr);
    const VkDeviceSize zero = 0;
    vkCmdBindVertexBuffers(cmd_, 0, 1, &rv_vb_, &zero);
    vkCmdPushConstants(cmd_, rv_layout_[s], VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
    for (const RvSq &q : rv_sq_) {   // a square: centre and half diagonal (heights differ by up to 1.3 km in one river)
        const float cx = q.x - pc.org[0], cy = -q.y - pc.org[1], cz = q.z - pc.org[2], rad = 3200.0f * sc;
        float ec[3];
        for (int k = 0; k < 3; ++k) ec[k] = vm.m[12 + k] + vm.m[0 + k] * cx + vm.m[4 + k] * cy + vm.m[8 + k] * cz;
        bool out = false;
        for (int p = 0; p < 4; ++p) out = out || pl[p][0] * ec[0] + pl[p][1] * ec[1] + pl[p][2] * ec[2] + pl[p][3] < -rad;
        if (!out && q.count) vkCmdDraw(cmd_, q.count, 1, q.first, 0);
    }
    if (++rv_frames_ % 3600 == 1) std::fprintf(stderr, "[skyo-river] field %llu: drawing %u triangles\n", static_cast<unsigned long long>(ms.field), rv_nv_ / 3);
}

// ------------------------------------------------------------------------------------------------ B246 window glow (docs\NIGHT.md section 8; SKYO_VR_NIGHT_WINDOWS, default 1; 0 = off)
// Included inside class Renderer. At start: the bright warm panes are found in the game's own night wall texture of the stone houses (AIM 336, in farobj.bin, made from the player's disc) and
// mapped onto every placed stone house (type 1); each gives one small glow at its place in the world. Nothing is shipped. Drawn after the game's world with the depth test, so hills, trees
// and houses hide it. It does not depend on whether the house is our far copy or the game's own object, so nothing changes at the hand-over. No light falls on anything.
struct NwInst { float pos[3], rad, nrm[3], pad, col[3], pad2; };
struct NwChunk { int x = 0, z = 0; std::uint32_t first = 0, n = 0; };
struct NwPC { float vp[16], org[4], scr[4], fog[4]; };   // fog: as own_view() gives it to far.frag (B254)
static_assert(sizeof(NwPC) <= 128, "push constants");
std::vector<NwInst> nw_inst_;
std::vector<NwChunk> nw_chunks_;
bool nw_on_ = false;
float nw_k_ = 0.0f;
std::uint64_t nw_field_ = 0;
bool nw_field_seen_ = false, nw_logged_on_ = false;
VkShaderModule nw_vs_ = VK_NULL_HANDLE, nw_fs_ = VK_NULL_HANDLE;
VkPipelineLayout nw_pl_ = VK_NULL_HANDLE;
VkPipeline nw_pipe_ = VK_NULL_HANDLE;
VkBuffer nw_vb_ = VK_NULL_HANDLE;
VkDeviceMemory nw_mem_ = VK_NULL_HANDLE;

static bool nw_wanted() { const char *v = env("SKYO_VR_NIGHT_WINDOWS"); return !v || v[0] != '0'; }

void nw_build(const std::vector<FarVertex> &baked) {   // B254: a failure here (memory) only leaves the glow out
    try { nw_build_list(baked); }
    catch (const std::exception &e) { nw_inst_.clear(), nw_chunks_.clear(); std::fprintf(stderr, "[skyo-night] WINDOWS off: the list failed (%s) (only the window glow is off)\n", e.what()); }
}
void nw_build_list(const std::vector<FarVertex> &baked) {   // from create_farobj, while the baked (rotated, square-local) vertices are at hand
    if (!nw_wanted()) { std::fprintf(stderr, "[skyo-night] WINDOWS off (SKYO_VR_NIGHT_WINDOWS=0)\n"); return; }
    const FoTex *T = nullptr;
    for (const FoTex &t : fo_tex_) if (t.aim == 336) T = &t;
    if (!T || T->off + 4ull * T->w * T->h > fo_data_.size()) { std::fprintf(stderr, "[skyo-night] WINDOWS off: this farobj.bin has no night wall texture (AIM 336)\n"); return; }
    const int W = T->w, H = T->h;
    const std::uint8_t *px = fo_data_.data() + T->off;
    struct Pane { float u, v, w, h, col[3]; };   // texels
    std::vector<Pane> panes;
    auto lit = [&](int x, int y) { const std::uint8_t *p = px + 4 * (y * W + x); return std::max({p[0], p[1], p[2]}) > 130 && p[0] > 1.25f * p[2]; };   // bright and warm
    std::vector<std::uint8_t> done(static_cast<std::size_t>(W) * H, 0);
    for (int y0 = 0; y0 < H; ++y0) for (int x0 = 0; x0 < W; ++x0) {
        if (done[y0 * W + x0] || !lit(x0, y0)) continue;
        std::vector<int> st{y0 * W + x0};
        done[st[0]] = 1;
        int n = 0, xl = x0, xh = x0, yl = y0, yh = y0;
        double c[3] = {};
        while (!st.empty()) {
            const int k = st.back(); st.pop_back();
            const int x = k % W, y = k / W;
            ++n, xl = std::min(xl, x), xh = std::max(xh, x), yl = std::min(yl, y), yh = std::max(yh, y);
            for (int i = 0; i < 3; ++i) c[i] += px[4 * k + i];
            const int nx[4] = {x + 1, x - 1, x, x}, ny[4] = {y, y, y + 1, y - 1};
            for (int d = 0; d < 4; ++d) {
                if (nx[d] < 0 || ny[d] < 0 || nx[d] >= W || ny[d] >= H) continue;
                const int m = ny[d] * W + nx[d];
                if (!done[m] && lit(nx[d], ny[d])) done[m] = 1, st.push_back(m);
            }
        }
        if (n < 8) continue;
        Pane P{0.5f * (xl + xh + 1), 0.5f * (yl + yh + 1), static_cast<float>(xh - xl + 1), static_cast<float>(yh - yl + 1), {}};
        const double top = std::max({c[0], c[1], c[2], 1.0});
        for (int i = 0; i < 3; ++i) P.col[i] = static_cast<float>(0.95 * c[i] / top);   // the painted hue, at nearly full strength (the shader sets the amount)
        const int parts = std::max(1, static_cast<int>(P.w / std::max(1.0f, P.h) + 0.5f));   // a row of windows: one glow each
        const float x0f = P.u - 0.5f * P.w, part = P.w / parts;
        for (int i = 0; i < parts; ++i) { Pane Q = P; Q.u = x0f + (i + 0.5f) * part, Q.w = part, panes.push_back(Q); }
    }
    std::uint32_t houses = 0, lit_houses = 0;
    std::vector<float> radii;
    for (const FoChunk &ch : fo_chunks_) {
        const std::uint32_t first = static_cast<std::uint32_t>(nw_inst_.size());
        for (std::uint32_t ri = ch.r0; ri < ch.r0 + ch.nr; ++ri) {
            const FoRec &R = fo_recs_[ri];
            if (R.typ != 1) continue;
            ++houses;
            const std::size_t mine = nw_inst_.size();
            const FoModel &Md = fo_models_[R.model];
            for (std::uint32_t g = 0; g < Md.ng; ++g) {
                const FoGroup &G = fo_groups_[Md.g0 + g];
                if (G.tex >= 0xFFFFFFFEu) continue;   // at night every textured node of these models takes AIM 336
                for (std::uint32_t t = 0; t + 2 < G.count; t += 3) {
                    const FarVertex *a = &baked[R.v0 + G.first + t], *b = a + 1, *c = a + 2;
                    const double u0 = a->u * W, v0 = a->v * H, du1 = b->u * W - u0, dv1 = b->v * H - v0, du2 = c->u * W - u0, dv2 = c->v * H - v0, det = du1 * dv2 - du2 * dv1;
                    if (std::fabs(det) < 1e-6) continue;
                    const double e1[3] = {b->x - a->x, b->y - a->y, b->z - a->z}, e2[3] = {c->x - a->x, c->y - a->y, c->z - a->z};
                    double n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
                    const double nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                    if (nl < 1e-6) continue;
                    std::int8_t nb[4];
                    std::memcpy(nb, &a->nrm, 4);
                    double side = n[0] * nb[0] + n[1] * nb[1] + n[2] * nb[2];   // outward = the side the file's vertex normal is on
                    if (std::fabs(side) < 0.2 * 127.0 * nl) side = n[0] * (a->x - R.sph[0]) + n[2] * (a->z - R.sph[2]);
                    for (double &x : n) x *= (side < 0 ? -1.0 : 1.0) / nl;
                    double m0 = 0, m1 = 0;   // metres per texel along u and v
                    for (int k = 0; k < 3; ++k) {
                        const double pu = (e1[k] * dv2 - e2[k] * dv1) / det, pv = (e2[k] * du1 - e1[k] * du2) / det;
                        m0 += pu * pu, m1 += pv * pv;
                    }
                    m0 = std::sqrt(m0), m1 = std::sqrt(m1);
                    const double umin = std::min({a->u, b->u, c->u}) * W, umax = std::max({a->u, b->u, c->u}) * W, vmin = std::min({a->v, b->v, c->v}) * H, vmax = std::max({a->v, b->v, c->v}) * H;
                    for (const Pane &P : panes)
                        for (int i = static_cast<int>(std::floor(umin / W)); i <= static_cast<int>(std::floor(umax / W)); ++i)
                            for (int j = static_cast<int>(std::floor(vmin / H)); j <= static_cast<int>(std::floor(vmax / H)); ++j) {
                                const double du = P.u + i * W - u0, dv = P.v + j * H - v0;
                                const double s = (du * dv2 - du2 * dv) / det, q = (du1 * dv - du * dv1) / det;
                                if (s < -1e-6 || q < -1e-6 || s + q > 1.0 + 1e-6) continue;
                                NwInst I{};
                                I.pos[0] = static_cast<float>(a->x + s * e1[0] + q * e2[0]), I.pos[1] = static_cast<float>(a->y + s * e1[1] + q * e2[1]), I.pos[2] = static_cast<float>(a->z + s * e1[2] + q * e2[2]);
                                bool twin = false;
                                for (std::size_t k = mine; k < nw_inst_.size() && !twin; ++k) {
                                    const float *o = nw_inst_[k].pos;
                                    twin = (o[0] - I.pos[0]) * (o[0] - I.pos[0]) + (o[1] - I.pos[1]) * (o[1] - I.pos[1]) + (o[2] - I.pos[2]) * (o[2] - I.pos[2]) < 0.36f;
                                }
                                if (twin) continue;
                                I.rad = static_cast<float>(std::min(8.0, std::max(2.0, 1.5 * std::max(P.w * m0, P.h * m1))));
                                for (int k = 0; k < 3; ++k) I.nrm[k] = static_cast<float>(n[k]), I.col[k] = P.col[k];
                                nw_inst_.push_back(I), radii.push_back(I.rad);
                            }
                }
            }
            lit_houses += nw_inst_.size() > mine;
        }
        if (nw_inst_.size() > first) nw_chunks_.push_back(NwChunk{ch.x, ch.z, first, static_cast<std::uint32_t>(nw_inst_.size()) - first});
    }
    std::sort(radii.begin(), radii.end());
    std::fprintf(stderr, "[skyo-night] WINDOWS list: %zu lit panes in AIM 336 (%dx%d) -> %zu glows on %u of %u stone houses in %zu squares, glow radius median %.1f m\n", panes.size(), W, H, nw_inst_.size(), lit_houses, houses, nw_chunks_.size(),
                 radii.empty() ? 0.0 : static_cast<double>(radii[radii.size() / 2]));
    for (const NwChunk &c : nw_chunks_) {
        double m[3] = {};
        for (std::uint32_t k = c.first; k < c.first + c.n; ++k) for (int i = 0; i < 3; ++i) m[i] += nw_inst_[k].pos[i];
        std::fprintf(stderr, "[skyo-night] WINDOWS square (%d,%d): %u glows round x %.0f z %.0f, height %.0f m\n", c.x, c.z, c.n, c.x * 4000.0 + m[0] / c.n, c.z * 4000.0 + m[2] / c.n, -m[1] / c.n);
    }
}

// Own Vulkan objects. Any failure here (memory included) switches off only the glow. SKYO_VR_NIGHT_WINDOWS_FAILTEST=1 (test): behave as if the allocation failed.
void create_nightwin() {
    try { create_nightwin_objects(); }
    catch (const std::exception &e) { nw_on_ = false; std::fprintf(stderr, "[skyo-night] WINDOWS off: %s (only the window glow is off)\n", e.what()); }
}
void create_nightwin_objects() {
    if (!nw_wanted() || !fo_ready_ || nw_inst_.empty()) return;
    const char *why = nullptr;
    do {
        VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bi.size = nw_inst_.size() * sizeof(NwInst), bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        if (vkCreateBuffer(dev_, &bi, nullptr, &nw_vb_) != VK_SUCCESS) { why = "buffer"; break; }
        VkMemoryRequirements rq;
        vkGetBufferMemoryRequirements(dev_, nw_vb_, &rq);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        void *mp = nullptr;
        const char *ft = env("SKYO_VR_NIGHT_WINDOWS_FAILTEST");
        if ((ft && ft[0] == '1') || vkAllocateMemory(dev_, &ai, nullptr, &nw_mem_) != VK_SUCCESS) { why = "memory"; break; }
        if (vkBindBufferMemory(dev_, nw_vb_, nw_mem_, 0) != VK_SUCCESS || vkMapMemory(dev_, nw_mem_, 0, VK_WHOLE_SIZE, 0, &mp) != VK_SUCCESS) { why = "memory map"; break; }
        std::memcpy(mp, nw_inst_.data(), nw_inst_.size() * sizeof(NwInst));
        nw_vs_ = shader(k_nightwin_vert_spv, sizeof k_nightwin_vert_spv);
        nw_fs_ = shader(k_nightwin_frag_spv, sizeof k_nightwin_frag_spv);
        const VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(NwPC)};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.pushConstantRangeCount = 1, pl.pPushConstantRanges = &pr;
        if (vkCreatePipelineLayout(dev_, &pl, nullptr, &nw_pl_) != VK_SUCCESS) { why = "pipeline layout"; break; }
        VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = nw_vs_, st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = nw_fs_, st[1].pName = "main";
        const VkVertexInputBindingDescription vb{0, sizeof(NwInst), VK_VERTEX_INPUT_RATE_INSTANCE};
        const VkVertexInputAttributeDescription va[3] = {{0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 16}, {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, 32}};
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
        ds.depthTestEnable = VK_TRUE, ds.depthWriteEnable = VK_FALSE, ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
        VkPipelineColorBlendAttachmentState cb{};   // mixed towards the window's own colour: overlaps end at that colour, never white
        cb.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
        cb.blendEnable = VK_TRUE, cb.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA, cb.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, cb.colorBlendOp = VK_BLEND_OP_ADD;
        cb.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO, cb.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE, cb.alphaBlendOp = VK_BLEND_OP_ADD;
        VkPipelineColorBlendStateCreateInfo bs{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        bs.attachmentCount = 1, bs.pAttachments = &cb;
        const VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2, dy.pDynamicStates = dyn;
        VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        pi.stageCount = 2, pi.pStages = st, pi.pVertexInputState = &vin, pi.pInputAssemblyState = &ia, pi.pViewportState = &vp, pi.pRasterizationState = &rs;
        pi.pMultisampleState = &ms, pi.pDepthStencilState = &ds, pi.pColorBlendState = &bs, pi.pDynamicState = &dy, pi.layout = nw_pl_, pi.renderPass = rp_;
        if (vkCreateGraphicsPipelines(dev_, pcache_, 1, &pi, nullptr, &nw_pipe_) != VK_SUCCESS) { why = "pipeline"; break; }
        nw_on_ = true;
    } while (false);
    if (why) std::fprintf(stderr, "[skyo-night] WINDOWS off: %s failed (only the window glow is off)\n", why);
    else std::fprintf(stderr, "[skyo-night] WINDOWS ON (SKYO_VR_NIGHT_WINDOWS=0 off): %zu glows, %zu bytes; fades in 18:00-18:20 and out 06:00-06:20 of the game clock\n", nw_inst_.size(), nw_inst_.size() * sizeof(NwInst));
}

// after the game's world, inside the eye's render pass
void record_nightwin(const Mat4 &proj, const Mat4 &view) {
    if (!nw_on_ || !mesh_ || !mesh_->far_valid || (mesh_->hud && !mesh_->flight)) return;
    const Mesh &ms = *mesh_;
    if (!nw_field_seen_ || ms.field != nw_field_) {   // once per field: fade in / out over 3 s at 18:00 and 06:00; a flight that begins in the night (or a jump) starts at once
        const float want = night_glow_k();   // B254: a ramp by the game clock, not the on/off of far_night
        if (!nw_field_seen_ || ms.field < nw_field_ || ms.field - nw_field_ > 600) nw_k_ = want;
        else {
            const float step = static_cast<float>(ms.field - nw_field_) / 180.0f;
            nw_k_ = want > nw_k_ ? std::min(want, nw_k_ + step) : std::max(want, nw_k_ - step);
        }
        nw_field_ = ms.field, nw_field_seen_ = true;
        if ((nw_k_ > 0.0f) != nw_logged_on_) {
            nw_logged_on_ = nw_k_ > 0.0f;
            std::fprintf(stderr, "[skyo-night] WINDOWS glow %s at field %llu\n", nw_logged_on_ ? "on" : "off", static_cast<unsigned long long>(ms.field));
        }
    }
    if (nw_k_ <= 0.0f) return;
    float fog[4] = {};
    own_view(ms, fog);
    const double lim = fog[2] > 0.0f && fog[2] < 18000.0f ? fog[2] : 18000.0;   // also the PC OPTIONS draw limit
    const float sc = ms.far_scale;
    NwPC pc{};
    std::memcpy(pc.fog, fog, sizeof pc.fog);   // B254: the same fog and draw limit as the far objects
    pc.scr[0] = 2.0f / static_cast<float>(rw_), pc.scr[1] = 2.0f / static_cast<float>(rh_), pc.scr[2] = 0.5f * static_cast<float>(rh_) * std::fabs(proj.m[5]), pc.scr[3] = srgb_ ? 1.0f : 0.0f;
    bool bound = false;
    for (const NwChunk &ch : nw_chunks_) {
        if (far_tunnel_hidden(ms, ch.x, ch.z)) continue;   // B283
        const double t[3] = {ch.x * 4000.0 - ms.far_eye[0], -ms.far_eye[1], ch.z * 4000.0 - ms.far_eye[2]};
        const double cx = t[0] + 2000.0, cz = t[2] + 2000.0;
        if (std::sqrt(cx * cx + cz * cz) - 2900.0 > lim) continue;
        Mat4 M = identity();
        for (int j = 0; j < 3; ++j) M.m[j * 4 + 0] = sc * ms.far_m[j * 3 + 0], M.m[j * 4 + 1] = -sc * ms.far_m[j * 3 + 1], M.m[j * 4 + 2] = -sc * ms.far_m[j * 3 + 2];
        for (int k = 0; k < 3; ++k) {
            double a = 0;
            for (int j = 0; j < 3; ++j) a += t[j] * ms.far_m[j * 3 + k];
            M.m[12 + k] = static_cast<float>((k == 0 ? 1.0 : -1.0) * sc * a);
        }
        const Mat4 vp = mul(proj, mul(view, M));
        std::memcpy(pc.vp, vp.m, sizeof pc.vp);
        for (int k = 0; k < 3; ++k) pc.org[k] = static_cast<float>(t[k]);
        pc.org[3] = nw_k_;
        if (!bound) {
            const VkDeviceSize zero = 0;
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, nw_pipe_);
            vkCmdBindVertexBuffers(cmd_, 0, 1, &nw_vb_, &zero);
            bound = true;
        }
        vkCmdPushConstants(cmd_, nw_pl_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(NwPC), &pc);
        vkCmdDraw(cmd_, 6, ch.n, 0, ch.first);
    }
    if (bound) { const VkDeviceSize zero = 0; vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero); }
}

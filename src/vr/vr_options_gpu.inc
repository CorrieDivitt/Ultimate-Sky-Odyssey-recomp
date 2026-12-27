// Sky Odyssey: the PC OPTIONS menu's picture and its live settings, on the renderer's side (B69, docs\PC_OPTIONS.md). This file is #included INSIDE class Renderer (vr_render.cpp).
// The menu itself (pages, values, input, the settings file) is src\vr\vr_options.h; here: one 1280 x 960 RGBA bitmap composed on the CPU (skyo::opt::compose, only when something changed),
// uploaded to one texture and drawn as ONE alpha-blended quad inside a render pass that is already open (the eye pass, the panel pass, the flat menu target pass: they are CLEAR-only
// passes with MSAA resolve, so a LOAD pass on top is not possible). The colour path is the GS path (MODULATE, vertex colour 128), so the alpha byte is on the PS2 scale (128 = opaque).
// SKYO_PC_OPTIONS=0: nothing here runs (the callers test skyo::opt::enabled()).
    VkImage ovl_img_ = VK_NULL_HANDLE;
    VkDeviceMemory ovl_mem_ = VK_NULL_HANDLE, ovl_stage_mem_ = VK_NULL_HANDLE, ovl_vb_mem_ = VK_NULL_HANDLE;
    VkImageView ovl_view_ = VK_NULL_HANDLE;
    VkDescriptorSet ovl_set_ = VK_NULL_HANDLE;
    VkBuffer ovl_stage_ = VK_NULL_HANDLE, ovl_vb_ = VK_NULL_HANDLE;
    std::uint8_t *ovl_stage_ptr_ = nullptr, *ovl_vb_ptr_ = nullptr;
    bool ovl_layout_ready_ = false, ovl_have_ = false, ovl_failed_ = false;
    std::uint64_t ovl_ver_ = 0, ovl_composed_ = 0;
    int ovl_mode_ = -1;                       // 1 hint, 2 menu over the flight picture, 3 menu on black
    std::unique_ptr<skyo::opt::Canvas> ovl_cv_;
    bool ovl_preview_picked_ = false;         // the preview's flight mesh is chosen (flat: one before the pause's first fields)
    std::uint64_t ovl_menu_field_ = ~0ull;
    std::shared_ptr<const Mesh> ovl_last_flight_;   // the newest flight mesh the VR renderer took (the VR preview's picture)
    Mat4 ovl_world_ = identity();
    std::deque<std::shared_ptr<const Mesh>> ovl_ring_;   // VR: the last flight meshes (the preview shows one from before the pause's first fields)
    bool ovl_prev_flight_ = false, ovl_panel_hint_ = false;
    bool rpt_over_hint_ = false, rpt_panel_dirty_ = false;   // B146: REPORT SAVED stood where the pause / menu hint is: the panel picture is recorded again afterwards, or the hint would stay away
    std::uint64_t ovl_dump_ver_ = 0;
    std::uint64_t ovl_first_nf_ = 0;
    bool ovl_preview_now() const { return skyo::opt::enabled() && skyo::opt::g_open.load() && skyo::opt::g_preview.load() != 0; }
    bool ovl_panel_stale() const { return skyo::opt::enabled() && ovl_panel_hint_ != skyo::opt::hint_wanted(); }
    // ---- B79 (SKYO_OPT_LIVE): the live pause mesh. `latest` = the newest pause mesh; its Mesh::live is the same pause field built as a flight picture (vr_bridge.cpp live_pause_build). Returns the live mesh to hold as the background now, or null.
    // Taken once per change (skyo::opt::g_live_since): the first pause mesh built from a field 3 or more after the change. Also publishes g_live_ok (a sane live mesh exists: the help lines of the rows then say "Shown at once").
    std::uint64_t live_done_since_ = 0, live_adopted_ = 0, live_rejected_ = 0;
    std::shared_ptr<const Mesh> live_due(const std::shared_ptr<const Mesh> &latest, const Mesh *held) {
        if (!skyo::opt::live_on()) return nullptr;
        if (!latest || !latest->live) { if (skyo::opt::g_ctx.load() != skyo::opt::kCtxPause) skyo::opt::g_live_ok.store(false); return nullptr; }
        const Mesh &lm = *latest->live;
        bool ok = lm.flight && lm.verts.size() > 1000 && !lm.world.empty() && lm.far_valid;
        const char *why = ok ? "" : "no world / no far data in it";
        if (ok && held && held->far_valid) {
            const double dx = lm.far_eye[0] - held->far_eye[0], dy = lm.far_eye[1] - held->far_eye[1], dz = lm.far_eye[2] - held->far_eye[2];
            if (std::sqrt(dx * dx + dy * dy + dz * dz) > 400.0) ok = false, why = "its camera is more than 400 m from the held picture's";
            else if (lm.st.prims * 2u < held->st.prims) ok = false, why = "it has less than half the held picture's prims";
        }
        skyo::opt::g_live_ok.store(ok);
        const std::uint64_t since = skyo::opt::g_live_since.load();
        if (!since || since == live_done_since_ || latest->field < since + 3) return nullptr;
        live_done_since_ = since;
        if (!ok) {
            ++live_rejected_;
            std::fprintf(stderr, "[skyo-live] REJECTED the live pause mesh of field %llu (change at game field %llu): %s; the held picture stays\n", static_cast<unsigned long long>(latest->field), static_cast<unsigned long long>(since), why);
            return nullptr;
        }
        ++live_adopted_;
        std::fprintf(stderr, "[skyo-live] ADOPTED the live pause mesh of pause field %llu (change at game field %llu): %u world prims, %zu world draws, %zu HUD draws; held picture before it: field %llu, %u prims (adopted %llu so far)\n", static_cast<unsigned long long>(latest->field), static_cast<unsigned long long>(since),
                     lm.st.prims, lm.world.size(), lm.panel.size(), static_cast<unsigned long long>(held ? held->field : 0), held ? held->st.prims : 0u, static_cast<unsigned long long>(live_adopted_));
        return latest->live;
    }
    // VR feed(): keeps the flight meshes and, while the menu is open over a flight picture, freezes the picture to one of them (and keeps it from going stale)
    // returns true = do not adopt g.latest this frame
    bool ovl_vr_hold(bool &changed) {
        if (!skyo::opt::enabled()) return false;
        if (!ovl_preview_now()) { ovl_preview_picked_ = false; return false; }
        if (!ovl_preview_picked_) {
            std::shared_ptr<const Mesh> pick;
            for (auto it = ovl_ring_.rbegin(); it != ovl_ring_.rend(); ++it) if (ovl_first_nf_ == 0 || (*it)->field + 4 <= ovl_first_nf_) { pick = *it; break; }
            if (!pick && !ovl_ring_.empty()) pick = ovl_ring_.back();
            if (pzv_active_ && pzv_held_) pick = pzv_held_;   // B79: the pause already holds a picture (maybe a live one): the menu keeps it
            if (!pick) return false;   // no flight picture seen (the menu was opened from a pause with nothing before it): the game's own latest mesh stays
            ovl_preview_picked_ = true;
            if (pick.get() != mesh_.get()) { note_mesh_retired(); mesh_ = pick; mesh_uses_ = 0; changed = true; }
            std::fprintf(stderr, "[skyo-options] preview: the flight picture of field %llu is held behind the menu (first non-flight field %llu)\n", static_cast<unsigned long long>(mesh_->field), static_cast<unsigned long long>(ovl_first_nf_));
        }
        if (skyo::opt::live_on() && !pzv_active_) {   // B79: a row changed: the live pause mesh becomes the background (with the pause held by pzv_step this is done there)
            std::shared_ptr<const Mesh> latest;
            { ps2::blk::Lock<std::mutex> l(g.m, "g.m"); latest = g.latest; }
            if (auto lv = live_due(latest, mesh_.get())) { note_mesh_retired(); mesh_ = lv; mesh_uses_ = 0; changed = true; }
        }
        mesh_time_ = Clock::now();   // not stale while the menu is open
        return true;
    }
    void ovl_vr_note(const std::shared_ptr<const Mesh> &m) {   // after feed() took a new mesh
        if (!m) return;
        ovl_note_mesh(*m);
        const bool fl = m->flight_known && m->flight && !m->verts.empty();
        if (fl) { ovl_prev_flight_ = true; ovl_ring_.push_back(m); if (ovl_ring_.size() > 16) ovl_ring_.pop_front(); }
        else if (m->flight_known && ovl_prev_flight_) { ovl_prev_flight_ = false; ovl_first_nf_ = m->field; }
    }

    // TEST ONLY (SKYO_PC_OPTIONS_LOG): the texture hashes of the panel prims of each new non-flight mesh, to find the ones that mark the game's Options page
    std::string ovl_tex_last_;
    void ovl_note_mesh(const Mesh &m) {
        if (skyo::spd::on() && m.flight_known) {   // B114 SKYO_SPEEDRUN_LOAD_MS: is the newest picture a loading screen (the engine counts the run's loads by it); independent of PC OPTIONS
            bool ld = false;
            if (!m.flight) for (const Draw &d : m.panel) if (d.key.tme && (d.key.tex == skyo::opt::kLoadingTexA || d.key.tex == skyo::opt::kLoadingTexB)) { ld = true; break; }
            skyo::spd::g_loading.store(ld);
        }
        if (!skyo::opt::enabled()) return;
        if (m.flight_known && m.flight) { skyo::opt::g_options_page = false; skyo::opt::g_menu_screen = false; skyo::opt::g_sr_screen = 1; return; }
        std::set<std::uint64_t> h;
        for (const Draw &d : m.panel) if (d.key.tme && d.key.tex) h.insert(d.key.tex);
        {   // B150: a picture made of boot-logo textures only
            std::size_t logos = 0;
            for (std::uint64_t t : skyo::opt::kLogoTex) logos += h.count(t);
            skyo::opt::g_logo_screen = !h.empty() && logos == h.size();
        }
        skyo::opt::g_options_page = h.count(skyo::opt::kOptionsBannerTex) != 0;   // the game's Options page draws its OPTIONS banner texture (a fingerprint, found by the log below)
        // B108: a menu screen (SKYO_OPT_ANYMENU): not the title screens (the legal screen, Press START, the logo at full strength: the mode select shows the same logo only ghosted, vertex colour 0x10), not a loading screen,
        // not a movie, not a fade (no textured prim)
        bool title = false;
        for (std::uint64_t t : skyo::opt::kTitleTex) if (h.count(t)) title = true;
        if (!title && h.count(skyo::opt::kTitleLogoTex))
            for (const Draw &d : m.panel) if (d.key.tex == skyo::opt::kTitleLogoTex && d.count && d.first < m.verts.size() && (m.verts[d.first].rgba & 0xffu) > 0x18u) title = true;
        skyo::opt::g_menu_screen = skyo::opt::anymenu_on() && m.flight_known && !m.flight && m.hud && !h.empty() && !title && !h.count(skyo::opt::kLoadingTexA) && !h.count(skyo::opt::kLoadingTexB) && m.st.hud_points <= 4000;
        if (skyo::opt::sr_on()) skyo::opt::g_sr_screen = !m.flight_known ? 0 : skyo::opt::g_menu_screen.load() ? 5 : title ? 3 : (h.count(skyo::opt::kLoadingTexA) || h.count(skyo::opt::kLoadingTexB)) ? 2 : m.st.hud_points > 4000 ? 4 : 6;   // B110 SKYO_SR_LOG
        if (!skyo::opt::log_on()) return;
        std::string s;
        char b[40];
        for (std::uint64_t x : h) { std::snprintf(b, sizeof b, " %016llx", static_cast<unsigned long long>(x)); s += b; }
        if (s != ovl_tex_last_) { ovl_tex_last_ = s; std::fprintf(stderr, "[skyo-options] menu field %llu: %zu panel textures:%s\n", static_cast<unsigned long long>(m.field), h.size(), s.c_str()); }
    }
    // the menu or the hint is wanted this frame (the bitmap exists / is built when this returns true after ovl_prepare)
    bool ovl_wanted() const { return skyo::opt::enabled() && !ovl_failed_ && skyo::opt::wanted(); }
    bool ovl_menu_open() const { return skyo::opt::enabled() && skyo::opt::g_open.load(); }

    void ovl_create() {
        make_image(skyo::opt::kW, skyo::opt::kH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, ovl_img_, ovl_mem_, ovl_view_);
        make_buffer(static_cast<VkDeviceSize>(skyo::opt::kW) * skyo::opt::kH * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, ovl_stage_, ovl_stage_mem_, reinterpret_cast<void **>(&ovl_stage_ptr_));
        make_buffer(sizeof(Vertex) * 16, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, ovl_vb_, ovl_vb_mem_, reinterpret_cast<void **>(&ovl_vb_ptr_));
        ovl_set_ = alloc_tex_set();
        VkDescriptorImageInfo di{VK_NULL_HANDLE, ovl_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = ovl_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
        vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        Vertex ov[9] = {};   // [3..8] the unit quad (x right, y up), vertex colour 128 (the GS's neutral modulate)
        const float q[6][4] = {{-0.5f, 0.5f, 0, 0}, {0.5f, 0.5f, 1, 0}, {-0.5f, -0.5f, 0, 1}, {0.5f, 0.5f, 1, 0}, {0.5f, -0.5f, 1, 1}, {-0.5f, -0.5f, 0, 1}};
        for (int i = 0; i < 6; ++i) ov[3 + i].x = q[i][0], ov[3 + i].y = q[i][1], ov[3 + i].u = q[i][2], ov[3 + i].v = q[i][3];
        for (Vertex &v : ov) v.rgba = 0x80808080u, v.fog = 1.0f;
        std::memcpy(ovl_vb_ptr_, ov, sizeof ov);
        ovl_cv_ = std::make_unique<skyo::opt::Canvas>();
        std::fprintf(stderr, "[skyo-options] picture: %dx%d RGBA, one quad per frame (SKYO_PC_OPTIONS=0 = none)\n", skyo::opt::kW, skyo::opt::kH);
    }

    // OUTSIDE any render pass (the command buffer is recording): builds the bitmap when what the menu shows changed, and uploads it
    void ovl_prepare() {
        ovl_have_ = false;
        if (!ovl_wanted()) return;
        const bool open = skyo::opt::g_open.load();
        const int mode = open ? (skyo::opt::g_preview.load() ? 2 : 3) : (skyo::opt::hint_wanted() && !skyo::opt::toast_over_hint() ? 1 : 4);   // 4: B101 the quick save / load message (no menu, no pause hint)
        const std::uint64_t ver = skyo::opt::g_version.load();
        const bool over = mode == 4 && skyo::opt::toast_over_hint();
        if (over != rpt_over_hint_) rpt_over_hint_ = over, rpt_panel_dirty_ = true;
        try {
            if (!ovl_img_) ovl_create();
            if (ver != ovl_ver_ || mode != ovl_mode_ || !ovl_layout_ready_) {
                const auto t0 = Clock::now();
                const bool any = skyo::opt::compose(*ovl_cv_, mode == 3);
                ovl_ver_ = ver, ovl_mode_ = mode;
                if (!any) return;
                const std::uint8_t *s = ovl_cv_->px.data();
                std::uint8_t *d = ovl_stage_ptr_;
                const std::size_t n = static_cast<std::size_t>(skyo::opt::kW) * skyo::opt::kH;
                for (std::size_t i = 0; i < n; ++i, s += 4, d += 4) {
                    d[0] = s[0], d[1] = s[1], d[2] = s[2];
                    d[3] = static_cast<std::uint8_t>((static_cast<unsigned>(s[3]) * 128u + 127u) / 255u);   // the PS2 alpha scale: 128 = opaque
                }
                flat_barrier(ovl_img_, ovl_layout_ready_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, ovl_layout_ready_ ? VK_ACCESS_SHADER_READ_BIT : 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                             ovl_layout_ready_ ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                VkBufferImageCopy rg{};
                rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {static_cast<std::uint32_t>(skyo::opt::kW), static_cast<std::uint32_t>(skyo::opt::kH), 1};
                vkCmdCopyBufferToImage(cmd_, ovl_stage_, ovl_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
                flat_barrier(ovl_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                ovl_layout_ready_ = true;
                ++ovl_composed_;
                if (skyo::opt::log_on() || ovl_composed_ <= 3)
                    std::fprintf(stderr, "[skyo-options] picture %llu composed: %s, %.1f ms\n", static_cast<unsigned long long>(ovl_composed_), mode == 1 ? "hint" : mode == 4 ? "quick message" : mode == 2 ? "menu over the flight picture" : "menu on black", ms_between(t0, Clock::now()));
            }
            ovl_have_ = ovl_layout_ready_;
        } catch (const std::exception &e) {
            ovl_failed_ = true;
            std::fprintf(stderr, "[skyo-options] picture failed (%s): the menu is drawn no more\n", e.what());
        }
    }

    // inside a pass: the bitmap as one quad. vp maps the unit quad (+-0.5, y up) to clip space; panel = the panel pass (premultiplied target, gamma space), else an eye / the flat target
    void ovl_record(const float *vp16, bool panel_pass) {
        if (!ovl_have_) return;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ovl_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(panel_pass ? (1u << 5 | 1u | 1u << 8) : (1u << 5 | 1u)));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &ovl_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        std::memcpy(pc.vp, vp16, sizeof pc.vp);
        pc.p[0] = 1u | (1u << 3) | (1u << 27);   // TME, MODULATE, TCC; bit 27: a screen overlay, no cave shade and no sky haze (B275)
        pc.q[0] = (!panel_pass && srgb_) ? 1.0f : 0.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 6, 1, 3, 0);
    }
    // the panel pass (HUD picture): the hint (menus: the bitmap's top rows) over the panel image, pixel for pixel from the top left
    void ovl_record_panel_pass() {
        if (!ovl_have_ || ovl_mode_ != 1) return;
        float m[16] = {};
        const float W = static_cast<float>(kPanelW), H = static_cast<float>(kPanelH), k = W / static_cast<float>(skyo::opt::kW), bh = skyo::opt::kH * k;
        m[0] = 2.0f, m[12] = 0.0f;
        m[5] = -2.0f * bh / H, m[13] = bh / H - 1.0f;
        m[14] = 0.5f, m[15] = 1.0f;
        ovl_record(m, true);
    }
    // an eye (VR) or the flat target: the menu as a 4:3 board. Flat: the 4:3 box of the render target; VR: seat-locked at the HUD's distance, 1.15 x its width
    void ovl_record_eye(int e) {
        if (!ovl_have_ || ovl_mode_ == 1) return;
        float m[16];
        if (flat_) {
            const int W = static_cast<int>(eyes_[0].w), H = static_cast<int>(eyes_[0].h);
            const flat::Rect box = flat::fit_rect(W, H, 4.0 / 3.0);
            flat_quad_vp(static_cast<float>(box.x) + 0.5f * static_cast<float>(box.w), static_cast<float>(box.y) + 0.5f * static_cast<float>(box.h), static_cast<float>(box.w), static_cast<float>(box.h), m);
        } else {
            if (!hud_.on) return;
            const float w = hud_.size * 1.15f;
            Mat4 sc = identity();
            sc.m[0] = w, sc.m[5] = w * 0.75f;
            const Mat4 world = mul(panel_base_, mul(translation(0.0f, hud_.y, -hud_.dist * 0.92f), sc));
            const Mat4 vp = mul(hud_eye_vp_[e], world);
            std::memcpy(m, vp.m, sizeof m);
        }
        ovl_record(m, false);
    }
    // the flat menu target pass: the bitmap in the 4:3 box (the menu picture is in it)
    void ovl_record_box(const flat::Rect &box) {
        if (!ovl_have_ || ovl_mode_ == 1) return;
        float m[16];
        flat_quad_vp(static_cast<float>(box.x) + 0.5f * static_cast<float>(box.w), static_cast<float>(box.y) + 0.5f * static_cast<float>(box.h), static_cast<float>(box.w), static_cast<float>(box.h), m);
        ovl_record(m, false);
    }

    // flat, menu open: over a flight pause the frozen flight picture (the "ours" path, drawn full width), else our own menu picture of the newest menu field (black behind the menu board)
    void ovl_flat_force(bool &ours, bool &menu_show) {
        if (skyo::opt::g_preview.load() && !flat_ring_m_.empty()) {
            if (!ovl_preview_picked_) {
                ovl_preview_picked_ = true;
                std::shared_ptr<const Mesh> pick;
                for (auto it = flat_ring_m_.rbegin(); it != flat_ring_m_.rend(); ++it) if (flat_first_nf_ == 0 || (*it)->field + 4 <= flat_first_nf_) { pick = *it; break; }
                if (!pick) pick = flat_ring_m_.back();
                if (pz_active_ && pz_held_) pick = pz_held_;   // B79: the pause already holds a picture (maybe a live one)
                if (pick.get() != mesh_.get()) { mesh_ = pick; upload_mesh_vb(); }
                std::fprintf(stderr, "[skyo-options] preview: the flight picture of field %llu is held behind the menu (first non-flight field %llu)\n", static_cast<unsigned long long>(mesh_->field), static_cast<unsigned long long>(flat_first_nf_));
            }
            if (!pz_active_ && skyo::opt::live_on() && menu_cand_) { if (auto lv = live_due(menu_cand_, mesh_.get())) { mesh_ = lv; upload_mesh_vb(); flat_panel_field_ = ~0ull; } }   // B79: a row changed (the pause is not held by pz_step: SKYO_PAUSE_OURS=0)
            if (mesh_ && !mesh_->verts.empty()) { ours = true, menu_show = false; return; }
        }
        if (menu3d_ && menu_cand_) {
            if (menu_cand_->field != ovl_menu_field_ || !menu_have_pic_) { if (flat_menu_render()) ovl_menu_field_ = menu_cand_->field; }
            if (menu_have_pic_) { ours = false, menu_show = true; }
        }
    }

    // ---- B78 (SKYO_PAUSE_OURS, default 1; 0 = the game's pause as before), flat: the game's pause screen in our look.
    // While the game's pause is up (context PAUSE, the newest non-flight mesh carries a valid pause rule, vr_mesh.cpp "pause rule") and PC OPTIONS is closed, the held flight picture (the one PC OPTIONS shows behind its menu: the flight mesh 4 fields before the first
    // non-flight one) is presented in our look, full width, with our own HUD tiles; on top only the pause's own 2D prims (Mesh::pause_ui, taken live from the newest pause field, drawn into the menu picture and shown in the centred 4:3 box)
    // and, in a mission pause, the dim sprite stretched over the whole window. It is kept after the unpause until the gate shows flight again (no 4:3 picture on either edge), and dropped at once when the game goes to another screen.
    bool pz_active_ = false, pz_ui_ready_ = false, pz_ui_only_ = false, pz_fb_logged_ = false;
    std::shared_ptr<const Mesh> pz_held_;
    std::uint64_t pz_ui_field_ = ~0ull, pz_noctx_ = 0, pz_enter_present_ = 0, pz_ui_renders_ = 0, pz_shown_ = 0;
    VkBuffer pz_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory pz_vb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *pz_vb_ptr_ = nullptr;
    bool pz_hold_feed() const { return flat_ && pz_active_; }   // feed() keeps the held mesh while the pause is ours
    bool pz_render_ui() {   // the pause UI of menu_cand_ into the last tile picture (the one extra picture); false = not possible now (a texture is not uploaded yet)
        const Mesh &m = *menu_cand_;
        for (const Draw &d : m.pause_ui) if (d.key.tme && !tex_have(d.key.tex)) return false;
        const auto t0 = Clock::now();
        const VkDeviceSize need = std::max<VkDeviceSize>(m.verts.size() * sizeof(Vertex), 4096);
        if (need > menu_vb_cap_) {
            vkDeviceWaitIdle(dev_);
            if (menu_vb_) vkDestroyBuffer(dev_, menu_vb_, nullptr), vkFreeMemory(dev_, menu_vb_mem_, nullptr);
            menu_vb_cap_ = std::max<VkDeviceSize>(need * 2, 1u << 20);
            make_buffer(menu_vb_cap_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, menu_vb_, menu_vb_mem_, reinterpret_cast<void **>(&menu_vb_ptr_));
        }
        std::memcpy(menu_vb_ptr_, m.verts.data(), m.verts.size() * sizeof(Vertex));
        std::shared_ptr<const Mesh> saved_mesh = mesh_;
        VkBuffer saved_vb = vb_;
        VkFramebuffer saved_fb = panel_fb_;
        const bool saved_tiles = tiles_valid_;
        const std::size_t k = tile_img_.size() - 1;
        mesh_ = menu_cand_, vb_ = menu_vb_, panel_fb_ = tile_fb_[k];
        pz_ui_only_ = true;
        record_panel(false);
        pz_ui_only_ = false;
        mesh_ = saved_mesh, vb_ = saved_vb, panel_fb_ = saved_fb;
        if (tile_mips_ > 1) make_tile_mips(k);
        tiles_valid_ = saved_tiles;
        ++pz_ui_renders_;
        menu_rec_ms_.add(ms_between(t0, Clock::now()));
        return true;
    }
    // once per present, after the gate decided (gate_ours_now: the gate shows flight). true = the pause is ours: present mesh_ (the held flight mesh) as flight.
    bool pz_step(bool gate_ours_now) {
        if (!flat_ || !skyo::opt::pause_ours_on() || tile_extra_ == 0 || !pz_vb_ptr_) return false;
        const bool ctx_pause = skyo::opt::g_ctx.load() == skyo::opt::kCtxPause;
        const bool cand_ok = menu_cand_ && menu_newest_menu_ && menu_cand_->pause_valid;
        const std::uint64_t gf = g_flat.asked_field.load();
        if (!pz_active_) {
            if (!ctx_pause) { pz_fb_logged_ = false; return false; }
            if (!cand_ok || flat_ring_m_.empty()) {
                if (!pz_fb_logged_ && menu_cand_ && menu_newest_menu_) {
                    pz_fb_logged_ = true;
                    std::fprintf(stderr, "[skyo-pause] FALLBACK at GS field %llu (present %llu): the game's pause is up (context PAUSE) but %s: the game's own picture as before (SKYO_PAUSE_OURS=0 = always)\n", static_cast<unsigned long long>(gf), static_cast<unsigned long long>(flat_presents_),
                                 flat_ring_m_.empty() ? "no flight picture was seen before it" : "the newest non-flight mesh has no pause rule (2D prims after the 3D scene: none or not matching the flight HUD / no dim sprite)");
                }
                return false;
            }
            std::shared_ptr<const Mesh> pick;
            for (auto it = flat_ring_m_.rbegin(); it != flat_ring_m_.rend(); ++it) if (flat_first_nf_ == 0 || (*it)->field + 4 <= flat_first_nf_) { pick = *it; break; }
            if (!pick) pick = flat_ring_m_.back();
            if (!pick || pick->verts.empty()) return false;
            pz_held_ = pick;
            if (pick.get() != mesh_.get()) { mesh_ = pick; upload_mesh_vb(); }
            pz_active_ = true, pz_noctx_ = 0, pz_ui_field_ = ~0ull, pz_ui_ready_ = false, pz_enter_present_ = flat_presents_, pz_shown_ = 0, pz_fb_logged_ = false;
            menu_ours_ = false, menu_have_pic_ = false;
            std::fprintf(stderr, "[skyo-pause] ENTER pause-ours: present %llu, GS field %llu; pause mesh field %llu: rule %s, %u prims after the 3D scene = %u of the flight HUD + %u pause UI, dim sprite %s; held flight mesh field %llu (first non-flight mesh %llu)\n", static_cast<unsigned long long>(flat_presents_), static_cast<unsigned long long>(gf),
                         static_cast<unsigned long long>(menu_cand_->field), menu_cand_->pause_dim_found ? "A (after the dim sprite)" : "B (beyond the flight HUD's structure)", menu_cand_->pause_n2d, menu_cand_->pause_hud_n, menu_cand_->pause_nui, menu_cand_->pause_dim_found ? "FOUND" : "none", static_cast<unsigned long long>(pick->field), static_cast<unsigned long long>(flat_first_nf_));
        } else {
            if (ctx_pause) pz_noctx_ = 0; else ++pz_noctx_;
            const char *why = nullptr;
            if (!ctx_pause && gate_ours_now) why = "flight is back (the gate shows flight)";
            else if (!ctx_pause && menu_newest_menu_ && !(menu_cand_ && menu_cand_->pause_valid)) why = "the game went to another screen";
            else if (!ctx_pause && pz_noctx_ > 240) why = "240 presents without the pause context";
            if (why) {
                std::fprintf(stderr, "[skyo-pause] LEAVE pause-ours: present %llu, GS field %llu: %s; presented %llu pictures of it (%llu UI pictures drawn); held flight mesh field %llu\n", static_cast<unsigned long long>(flat_presents_), static_cast<unsigned long long>(gf), why, static_cast<unsigned long long>(flat_presents_ - pz_enter_present_),
                             static_cast<unsigned long long>(pz_ui_renders_), static_cast<unsigned long long>(pz_held_ ? pz_held_->field : 0));
                pz_active_ = false, pz_ui_ready_ = false, pz_held_.reset(), pz_ui_field_ = ~0ull;
                menu_ours_ = false, menu_have_pic_ = false, ovl_preview_picked_ = false;
                return false;
            }
        }
        if (auto lv = live_due(menu_cand_, pz_held_.get())) { pz_held_ = lv; mesh_ = lv; upload_mesh_vb(); flat_panel_field_ = ~0ull; }   // B79: a row changed: the live pause mesh becomes the held picture
        if (!skyo::opt::g_open.load() && pz_held_ && mesh_.get() != pz_held_.get()) { mesh_ = pz_held_; upload_mesh_vb(); flat_panel_field_ = ~0ull; }   // PC OPTIONS just closed (its own pick can differ): back to the held frame
        if (ctx_pause && !skyo::opt::g_open.load() && cand_ok && menu_cand_->field != pz_ui_field_ && pz_render_ui()) pz_ui_field_ = menu_cand_->field;   // live from the newest pause field: the cursor moves
        pz_ui_ready_ = ctx_pause && !skyo::opt::g_open.load() && pz_ui_field_ != ~0ull;
        return mesh_ && !mesh_->verts.empty();
    }
    // inside the eye pass, after the HUD tiles: the dim sprite over the whole window (mission pause), then the pause UI picture in the centred 4:3 box
    void record_pause_ui() {
        if (!flat_ || !pz_active_ || !pz_ui_ready_ || !menu_cand_ || skyo::opt::g_open.load() || tile_extra_ == 0) return;
        ++pz_shown_;
        const int W = static_cast<int>(eyes_[0].w), H = static_cast<int>(eyes_[0].h);
        const flat::Rect box = flat::fit_rect(W, H, 4.0 / 3.0);
        const VkDeviceSize zero = 0;
        if (menu_cand_->pause_dim_found && pz_vb_ptr_) {   // the game's dim sprite: black, alpha as sent (0x40 = 50 %), over the whole picture (the HUD under it too, as in the game); in a linear-light target the same darkening needs a larger alpha
            float a = static_cast<float>(menu_cand_->pause_dim_a) / 128.0f;
            if (srgb_) a = 1.0f - std::pow(std::max(0.0f, 1.0f - a), 2.2f);
            const std::uint32_t col = static_cast<std::uint32_t>(std::min(128.0f, std::max(0.0f, a * 128.0f + 0.5f))) << 24;
            const float xy[6][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 1}};
            Vertex *ov = reinterpret_cast<Vertex *>(pz_vb_ptr_);
            for (int i = 0; i < 6; ++i) ov[i] = Vertex{xy[i][0], xy[i][1], 0.0f, 0.0f, 0.0f, col, 1.0f};
            vkCmdBindVertexBuffers(cmd_, 0, 1, &pz_vb_, &zero);
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u));
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
            PushConstants pc{};
            pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[2] = 2.0f;
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, 6, 1, 0, 0);
        }
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u << 10));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &tile_set_.back(), 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
        flat_quad_vp(static_cast<float>(box.x) + 0.5f * static_cast<float>(box.w), static_cast<float>(box.y) + 0.5f * static_cast<float>(box.h), static_cast<float>(box.w), static_cast<float>(box.h), pc.vp);
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 6, 1, 3, 0);
    }

    // ---- B79 (SKYO_PAUSE_OURS, default 1; 0 = the VR pause as before B79): the game's pause screen in our look, VR.
    // While the game's pause is up and PC OPTIONS is closed, the held flight picture (the one PC OPTIONS holds behind its board: the flight mesh 4 fields before the first pause mesh) stays in the world, head-tracked, both eyes
    // (the same hold as ovl_vr_hold); the game's pause UI (menu, mission map; Mesh::pause_ui, found by B78's rule in vr_mesh.cpp) is drawn live from the newest pause mesh into a picture of its own and shown on a 4:3 board in front of the
    // player (where the PC OPTIONS board is); a mission pause's dim sprite is laid over both eyes. The flight HUD gauges are hidden while the board is up (as behind PC OPTIONS: an XR quad layer would cover the board).
    // The pause meshes themselves are never adopted (no flat picture of the game's pause on either edge); the hold ends when the game's next flight mesh arrives, or when the game goes to another screen.
    bool pzv_ready_ = false, pzv_active_ = false, pzv_ui_ready_ = false, pzv_seen_ctx_ = false, pzv_fb_logged_ = false;
    VkImage pzv_img_ = VK_NULL_HANDLE;
    VkDeviceMemory pzv_mem_ = VK_NULL_HANDLE;
    VkImageView pzv_view_ = VK_NULL_HANDLE;
    VkFramebuffer pzv_fb_ = VK_NULL_HANDLE;
    VkDescriptorSet pzv_set_ = VK_NULL_HANDLE;
    std::shared_ptr<const Mesh> pzv_held_, pzv_cand_;
    std::uint64_t pzv_ui_field_ = ~0ull, pzv_enter_frame_ = 0, pzv_frames_ = 0, pzv_noctx_ = 0, pzv_other_ = 0, pzv_ui_renders_ = 0, pzv_shown_ = 0, pzv_dump_field_ = ~0ull;
    unsigned pzv_dump_n_ = 0;
    bool pzv_board_up() const { return !flat_ && pzv_active_ && pzv_ui_ready_; }
    void pzv_create() {   // once, after the panel's render pass and depth image exist (create_hud)
        if (flat_ || !skyo::opt::pause_ours_on() || !hud_.on || !panel_rp_) return;
        make_image(kPanelW, kPanelH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT, pzv_img_, pzv_mem_, pzv_view_);
        const VkImageView at[2] = {pzv_view_, panel_depth_view_};
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = panel_rp_, fi.attachmentCount = 2, fi.pAttachments = at, fi.width = kPanelW, fi.height = kPanelH, fi.layers = 1;
        vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &pzv_fb_), "vkCreateFramebuffer(pause ui)");
        pzv_set_ = alloc_tex_set();
        VkDescriptorImageInfo di{VK_NULL_HANDLE, pzv_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = pzv_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
        vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        if (!pz_vb_) make_buffer(sizeof(Vertex) * 6, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, pz_vb_, pz_vb_mem_, reinterpret_cast<void **>(&pz_vb_ptr_));   // the dim sprite's quad
        pzv_ready_ = true;
        std::fprintf(stderr, "[skyo-pause] SKYO_PAUSE_UI_MAX_VR=%zu (VR: most pause UI prims the pause rule accepts; 64 = as in B143)\n", skyo::opt::pause_ui_max());
        std::fprintf(stderr, "[skyo-pause] SKYO_PAUSE_OURS ON (VR): the game's pause in our look: the held flight picture in the world, the pause UI on a 4:3 board (%ux%u picture; 0 = the VR pause as before B79)\n", kPanelW, kPanelH);
    }
    // feed(): the pause state machine. true = do not adopt g.latest this frame (the held mesh stays)
    bool pzv_step(bool &changed) {
        if (flat_ || !pzv_ready_) return false;
        std::shared_ptr<const Mesh> latest;
        { ps2::blk::Lock<std::mutex> l(g.m, "g.m"); latest = g.latest; }
        const bool ctx_pause = skyo::opt::g_ctx.load() == skyo::opt::kCtxPause;
        const bool cand_pause = latest && latest->flight_known && !latest->flight && latest->pause_valid;
        const bool latest_flight = latest && latest->flight_known && latest->flight && !latest->verts.empty();
        ++pzv_frames_;
        if (!pzv_active_) {
            pzv_ui_ready_ = false;
            if (!cand_pause) { pzv_fb_logged_ = false; return false; }
            if (ovl_ring_.empty() || !(ctx_pause || ovl_prev_flight_)) {
                if (!pzv_fb_logged_) {
                    pzv_fb_logged_ = true;
                    std::fprintf(stderr, "[skyo-pause] VR FALLBACK at mesh field %llu: a pause picture has a rule but %s: the game's own picture as before (SKYO_PAUSE_OURS=0 = always)\n", static_cast<unsigned long long>(latest->field), ovl_ring_.empty() ? "no flight picture was seen before it" : "the game is not in the pause context and did not just leave flight");
                }
                return false;
            }
            ovl_first_nf_ = latest->field;   // the same pick as PC OPTIONS makes (ovl_vr_hold): the flight mesh 4 fields before the first pause mesh
            std::shared_ptr<const Mesh> pick;
            for (auto it = ovl_ring_.rbegin(); it != ovl_ring_.rend(); ++it) if ((*it)->field + 4 <= ovl_first_nf_) { pick = *it; break; }
            if (!pick) pick = ovl_ring_.back();
            if (!pick || pick->verts.empty()) return false;
            pzv_held_ = pick;
            if (pick.get() != mesh_.get()) { note_mesh_retired(); mesh_ = pick; mesh_uses_ = 0; changed = true; }
            pzv_active_ = true, pzv_ui_field_ = ~0ull, pzv_noctx_ = 0, pzv_other_ = 0, pzv_seen_ctx_ = ctx_pause, pzv_enter_frame_ = pzv_frames_, pzv_shown_ = 0, pzv_fb_logged_ = false;
            std::fprintf(stderr, "[skyo-pause] VR ENTER pause-ours: renderer frame %llu, pause mesh field %llu (rule %s, %u prims after the 3D scene = %u of the flight HUD + %u pause UI, dim sprite %s), context %s; held flight mesh field %llu\n", static_cast<unsigned long long>(pzv_frames_),
                         static_cast<unsigned long long>(latest->field), latest->pause_dim_found ? "A" : "B", latest->pause_n2d, latest->pause_hud_n, latest->pause_nui, latest->pause_dim_found ? "FOUND" : "none", ctx_pause ? "PAUSE" : "not yet (entered on the flight-to-pause edge)", static_cast<unsigned long long>(pick->field));
        } else {
            if (ctx_pause) pzv_seen_ctx_ = true, pzv_noctx_ = 0; else ++pzv_noctx_;
            const char *why = nullptr;
            if (latest_flight) why = "the game's flight picture is back";
            else if (!cand_pause && !ctx_pause) { if (++pzv_other_ > 3) why = "the game went to another screen"; }
            else pzv_other_ = 0;
            if (!why && !pzv_seen_ctx_ && pzv_noctx_ > 12) why = "the pause context never came (not a pause)";
            if (!why && pzv_noctx_ > 240) why = "240 frames without the pause context";
            if (why) {
                std::fprintf(stderr, "[skyo-pause] VR LEAVE pause-ours: renderer frame %llu: %s; %llu frames held, %llu UI pictures drawn, %llu frames with the board; held flight mesh field %llu\n", static_cast<unsigned long long>(pzv_frames_), why, static_cast<unsigned long long>(pzv_frames_ - pzv_enter_frame_),
                             static_cast<unsigned long long>(pzv_ui_renders_), static_cast<unsigned long long>(pzv_shown_), static_cast<unsigned long long>(pzv_held_ ? pzv_held_->field : 0));
                pzv_active_ = false, pzv_ui_ready_ = false, pzv_held_.reset(), pzv_cand_.reset(), pzv_ui_field_ = ~0ull;
                mesh_time_ = Clock::now();
                return false;
            }
        }
        pzv_cand_ = cand_pause ? latest : pzv_cand_;
        if (auto lv = live_due(latest, pzv_held_.get())) pzv_held_ = lv;   // B79: a row changed: the live pause mesh becomes the held picture
        if (pzv_held_ && mesh_.get() != pzv_held_.get()) { note_mesh_retired(); mesh_ = pzv_held_; mesh_uses_ = 0; changed = true; }
        mesh_time_ = Clock::now();   // not stale while the pause is held
        pzv_ui_ready_ = ctx_pause && !skyo::opt::g_open.load() && pzv_ui_field_ != ~0ull;
        return true;
    }
    // after feed(), outside any render pass: the newest pause mesh's UI prims into the pause picture (once per new pause field)
    void pzv_render_ui() {
        if (flat_ || !pzv_ready_ || !pzv_active_ || !pzv_cand_ || skyo::opt::g_open.load()) return;
        if (skyo::opt::g_ctx.load() != skyo::opt::kCtxPause || pzv_cand_->field == pzv_ui_field_) return;
        const Mesh &m = *pzv_cand_;
        for (const Draw &d : m.pause_ui) if (d.key.tme && !tex_have(d.key.tex)) return;   // a texture is not uploaded yet: next frame
        const auto t0 = Clock::now();
        const VkDeviceSize need = std::max<VkDeviceSize>(m.verts.size() * sizeof(Vertex), 4096);
        if (need > menu_vb_cap_) {
            vkDeviceWaitIdle(dev_);
            if (menu_vb_) vkDestroyBuffer(dev_, menu_vb_, nullptr), vkFreeMemory(dev_, menu_vb_mem_, nullptr);
            menu_vb_cap_ = std::max<VkDeviceSize>(need * 2, 1u << 20);
            make_buffer(menu_vb_cap_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, menu_vb_, menu_vb_mem_, reinterpret_cast<void **>(&menu_vb_ptr_));
        }
        std::memcpy(menu_vb_ptr_, m.verts.data(), m.verts.size() * sizeof(Vertex));
        std::shared_ptr<const Mesh> saved_mesh = mesh_;
        VkBuffer saved_vb = vb_;
        VkFramebuffer saved_fb = panel_fb_;
        const bool saved_tiles = tiles_valid_;
        mesh_ = pzv_cand_, vb_ = menu_vb_, panel_fb_ = pzv_fb_;
        pz_ui_only_ = true;
        record_panel(false);
        pz_ui_only_ = false;
        mesh_ = saved_mesh, vb_ = saved_vb, panel_fb_ = saved_fb;
        tiles_valid_ = saved_tiles;
        panel_ready_ = true;
        pzv_ui_field_ = m.field;
        ++pzv_ui_renders_;
        pzv_ui_ready_ = true;
        if (pzv_ui_renders_ <= 3 || (pzv_ui_renders_ % 300) == 0) std::fprintf(stderr, "[skyo-pause] VR pause UI picture %llu from pause mesh field %llu (%u UI prims, dim %s), %.2f ms\n", static_cast<unsigned long long>(pzv_ui_renders_), static_cast<unsigned long long>(m.field), m.pause_nui, m.pause_dim_found ? "yes" : "no", ms_between(t0, Clock::now()));
    }
    // inside an eye pass, before the PC OPTIONS board: the dim sprite over the eye, then the pause UI on the 4:3 board
    void pzv_record_eye(int e) {
        if (!pzv_board_up() || !pzv_cand_ || skyo::opt::g_open.load()) return;
        if (e == 0) ++pzv_shown_;
        const VkDeviceSize zero = 0;
        if (pzv_cand_->pause_dim_found && pz_vb_ptr_) {   // the game's dim sprite: black, alpha as sent, over the whole eye (the world under it, as in the game)
            float a = static_cast<float>(pzv_cand_->pause_dim_a) / 128.0f;
            if (srgb_) a = 1.0f - std::pow(std::max(0.0f, 1.0f - a), 2.2f);
            const std::uint32_t col = static_cast<std::uint32_t>(std::min(128.0f, std::max(0.0f, a * 128.0f + 0.5f))) << 24;
            const float xy[6][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, -1}, {1, 1}, {-1, 1}};
            Vertex *ov = reinterpret_cast<Vertex *>(pz_vb_ptr_);
            for (int i = 0; i < 6; ++i) ov[i] = Vertex{xy[i][0], xy[i][1], 0.0f, 0.0f, 0.0f, col, 1.0f};
            vkCmdBindVertexBuffers(cmd_, 0, 1, &pz_vb_, &zero);
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u));
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
            PushConstants pc{};
            pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[2] = 2.0f;
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, 6, 1, 0, 0);
        }
        const float w = hud_.size * 1.15f;
        Mat4 sc = identity();
        sc.m[0] = w, sc.m[5] = w * 0.75f;
        const Mat4 world = mul(panel_base_, mul(translation(0.0f, hud_.y, -hud_.dist * 0.92f), sc));
        const Mat4 vp = mul(hud_eye_vp_[e], world);
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u << 10));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &pzv_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        std::memcpy(pc.vp, vp.m, sizeof pc.vp);
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 6, 1, 3, 0);
    }
    // TEST ONLY (offscreen, SKYO_PAUSE_DUMP=<n>, default off): a picture of the first n pause UI fields
    bool pzv_dump_due() {
        static const unsigned lim = [] { const char *v = std::getenv("SKYO_PAUSE_DUMP"); return v && *v ? static_cast<unsigned>(std::atoi(v)) : 0u; }();
        if (!lim || !pzv_board_up() || pzv_ui_field_ == pzv_dump_field_ || pzv_dump_n_ >= lim) return false;
        if (pzv_dump_n_ > 0 && pzv_ui_field_ < pzv_dump_field_ + 6) return false;   // a few fields apart (the cursor moves)
        return true;
    }

    // ---- live settings: the menu's changes (key = the environment's name) that belong to the renderer, applied at the start of a frame, before anything is drawn
    void ovl_apply_changes() {
        if (!skyo::opt::enabled()) return;
        for (const std::string &k : skyo::opt::take_changes()) {
            const std::string v = skyo::opt::value_of(k.c_str());
            const double d = std::atof(v.c_str());
            if (skyo::opt::log_on()) std::fprintf(stderr, "[skyo-options] renderer: %s = %s\n", k.c_str(), v.c_str());
            auto is = [&](const char *n) { return k == n; };
            if (is("SKYO_VR_SHADOW_START")) {
                if (sh_freed_ && d != 0) std::fprintf(stderr, "[skyo-options] SKYO_VR_SHADOW_START = 1 ignored until a restart: the shadow memory was freed at start-up (SKYO_VR_SHADOW_FREE)\n");
                else if (sh_ready_ && sh_live_ != (d != 0)) { sh_live_ = d != 0, sh_fade_t0_ = Clock::now(), sh_fade_t0_valid_ = true; obj_note_skipped(); }
            } else if (is("SKYO_VR_TEXPACK_START")) {
                if (tp_.active() && tp_.on.load() != (d != 0)) tp_.on = d != 0;
            } else if (is("SKYO_FLAT_FOV")) { fset_.fov = std::clamp(d, 0.25, 3.0);
            } else if (is("SKYO_FLAT_SCALE")) { fset_.scale = std::clamp(d, 0.25, 4.0);
            } else if (is("SKYO_FLAT_HUD_SCALE")) { fset_.hud_scale = std::clamp(d, 0.2, 2.0);
            } else if (is("SKYO_FLAT_HUD_SAFE")) { fset_.hud_safe = v == "16:9" ? 16.0 / 9.0 : v == "21:9" ? 21.0 / 9.0 : 0.0;
            } else if (is("SKYO_FLAT_VSYNC")) { if (fset_.vsync != (d != 0)) fset_.vsync = d != 0, sc_dirty_ = true;
            } else if (is("SKYO_FLAT_SIDES")) { sides_ = v == "black" ? 0 : v == "edge" ? 1 : v == "blur" ? 2 : 3; side_blur_dirty_ = true;
            } else if (is("SKYO_VR_HUD_DIST")) { if (d >= 0.3 && d <= 10.0) hud_.dist = static_cast<float>(d);
            } else if (is("SKYO_VR_HUD_SIZE")) { if (d >= 0.2 && d <= 10.0) hud_.size = static_cast<float>(d);
            }
        }
    }

// Sky Odyssey B112: the speedrun timer on screen (SKYO_SPEEDRUN_HUD=1, needs SKYO_SPEEDRUN=1; docs\SPEEDRUN.md). This file is #included INSIDE class Renderer (vr_render.cpp), after vr_options_gpu.inc.
// The PC OPTIONS bitmap (1280 x 960, composed on the CPU) is too big to redo ten times a second, so the timer has a picture of its own: 448 x 160 RGBA, composed with the PC OPTIONS menu's canvas
// and font code (skyo::opt::Canvas, kFontBold / kFontLight) only when its text changed (the text has tenths of a second: at most 10 times a second), uploaded to its own small texture and drawn as ONE
// alpha-blended quad in the eye pass (flat: the one window pass; VR: both eyes, on the HUD board like the quick save message of B101) and, flat, over our menu picture. It reuses the draw path of
// vr_options_gpu.inc (same pipeline, MODULATE, PS2 alpha scale 128 = opaque). Nothing here runs unless skyo::spd::hud_on().
//   content: line 1 the run's real time (RTA, mm:ss.t), the tag PRACTICE once a quick load marked the run; line 2 the current mission's game time (0x283F00, the results screen's clock);
//   line 3 the last split: S<n>, its RTA, and the delta to the PB (green = faster, red = slower) and a GOLD tag for a best segment.
// Position: SKYO_SPEEDRUN_HUD_POS (default ml = left edge, between the compass disc / points counter and the throttle bar: the free place of the flight HUD; docs\HUD_LAYOUT.md), size SKYO_SPEEDRUN_HUD_SCALE.
    VkImage spd_img_ = VK_NULL_HANDLE;
    VkDeviceMemory spd_mem_ = VK_NULL_HANDLE, spd_stage_mem_ = VK_NULL_HANDLE, spd_vb_mem_ = VK_NULL_HANDLE;
    VkImageView spd_view_ = VK_NULL_HANDLE;
    VkDescriptorSet spd_set_ = VK_NULL_HANDLE;
    VkBuffer spd_stage_ = VK_NULL_HANDLE, spd_vb_ = VK_NULL_HANDLE;
    std::uint8_t *spd_stage_ptr_ = nullptr, *spd_vb_ptr_ = nullptr;
    bool spd_layout_ready_ = false, spd_have_ = false, spd_failed_ = false, spd_flat_logged_ = false, spd_vr_logged_ = false;
    std::string spd_key_;
    std::uint64_t spd_composed_ = 0;
    std::unique_ptr<skyo::opt::Canvas> spd_cv_;
    static constexpr int kSpdW = 448, kSpdH = 160;

    static std::string spd_fmt_t(long long ms) {   // m:ss.t or h:mm:ss.t (tenths, cut)
        if (ms < 0) ms = 0;
        const long long t = ms / 100, h = t / 36000, m = t / 600 % 60, s = t / 10 % 60, d = t % 10;
        char b[40];
        if (h) std::snprintf(b, sizeof b, "%lld:%02lld:%02lld.%lld", h, m, s, d);
        else std::snprintf(b, sizeof b, "%lld:%02lld.%lld", m, s, d);
        return b;
    }
    static std::string spd_fmt_delta(long long ms) {   // +3.2 / -0.4 / +1:02.4
        const char sg = ms < 0 ? '-' : '+';
        const long long a = ms < 0 ? -ms : ms;
        char b[40];
        if (a < 60000) std::snprintf(b, sizeof b, "%c%lld.%lld", sg, a / 1000, a / 100 % 10);
        else std::snprintf(b, sizeof b, "%c%lld:%02lld.%lld", sg, a / 60000, a / 1000 % 60, a / 100 % 10);
        return b;
    }
    void spd_create() {
        make_image(kSpdW, kSpdH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, spd_img_, spd_mem_, spd_view_);
        make_buffer(static_cast<VkDeviceSize>(kSpdW) * kSpdH * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, spd_stage_, spd_stage_mem_, reinterpret_cast<void **>(&spd_stage_ptr_));
        make_buffer(sizeof(Vertex) * 16, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, spd_vb_, spd_vb_mem_, reinterpret_cast<void **>(&spd_vb_ptr_));
        spd_set_ = alloc_tex_set();
        VkDescriptorImageInfo di{VK_NULL_HANDLE, spd_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = spd_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
        vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        Vertex ov[9] = {};   // [3..8] the unit quad (x right, y up), vertex colour 128 (the GS's neutral modulate), as the PC OPTIONS picture
        const float q[6][4] = {{-0.5f, 0.5f, 0, 0}, {0.5f, 0.5f, 1, 0}, {-0.5f, -0.5f, 0, 1}, {0.5f, 0.5f, 1, 0}, {0.5f, -0.5f, 1, 1}, {-0.5f, -0.5f, 0, 1}};
        for (int i = 0; i < 6; ++i) ov[3 + i].x = q[i][0], ov[3 + i].y = q[i][1], ov[3 + i].u = q[i][2], ov[3 + i].v = q[i][3];
        for (Vertex &v : ov) v.rgba = 0x80808080u, v.fog = 1.0f;
        std::memcpy(spd_vb_ptr_, ov, sizeof ov);
        spd_cv_ = std::make_unique<skyo::opt::Canvas>(kSpdW, kSpdH);
        std::fprintf(stderr, "[skyo-speedrun] HUD picture: %dx%d RGBA, one quad per frame, redrawn when its text changes (at most 10 times a second); position %s, size %d %%\n", kSpdW, kSpdH, skyo::spd::hud_pos_text(), skyo::spd::hud_scale_pct());
    }
    // OUTSIDE any render pass (the command buffer is recording): composes and uploads when the text changed; spd_have_ = a quad is to be drawn this frame
    void spd_prepare() {
        spd_have_ = false;
        const bool prev_edit = skyo::spd::in_edit() && skyo::spd::menu_on() && hud_edit_now();   // B133 (SKYO_SR_PANEL_IN_EDIT): the HUD page's EDIT is on: the panel shows (a preview time when no run is on) so it can be moved
        if (spd_failed_ || !(skyo::spd::hud_on() || prev_edit)) return;
        if (skyo::opt::enabled() && skyo::opt::g_open.load() && !prev_edit) return;   // the PC OPTIONS menu is up: not over the menu (B133: but its HUD edit shows the HUD)
        skyo::spd::State s = skyo::spd::state();
        const bool early = s.early && !s.running;   // B124 SKYO_SPEEDRUN_EARLY_PANEL: a pending LEVELS run shows 0:00.00 (the previous run's stopped state is not shown)
        if (early) s.ended = false, s.hidden = false, s.practice = false, s.full_kind = false, s.in_flight = true, s.il_frames = 0, s.splits = 0, s.category = skyo::spd::kLevels, s.new_record = false, s.beat_chosen = false;
        bool preview = false;
        if (!s.running && !early && (!s.ended || s.hidden)) { if (!prev_edit) return; preview = true; }   // no run: nothing on the title screen, in movies, in the menus (B114: a run that stopped at its mission's end stays until the next start)
        const long long now_ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        long long shown_ms;
        if (s.ended) shown_ms = s.final_ms;
        else {   // B114: the run's time with the loading screens at their fixed allowance (SKYO_SPEEDRUN_LOAD_MS): real time minus the closed loads' surplus, minus what a load now on has run beyond the allowance
            shown_ms = now_ms - s.t0_steady_ms - s.load_adj_ms;
            if (s.load_active) { const long long el = now_ms - s.load_start_steady_ms; if (el > s.load_allow_ms) shown_ms -= el - s.load_allow_ms; }
        }
        // B114 (owner design): a mission run (individual level) is timed by the game's mission timer 0x283F00 (m:ss.ff, starts after the briefing and the loading); the real time from Begin Mission is the small second line
        const bool mrun = !s.full_kind;
        std::string l1, l2;
        if (mrun) {
            const std::uint32_t il = s.ended ? s.final_il : (s.in_flight ? s.il_frames : 0u);
            l1 = skyo::spd::fmt_il(il);
            l2 = "RTA " + spd_fmt_t(early ? 0 : s.ended ? s.final_ms : now_ms - s.t0_steady_ms);
        } else {
            l1 = spd_fmt_t(shown_ms);
            if (s.ended) l2 = s.final_il ? "MISSION " + skyo::spd::fmt_il(s.final_il) : std::string("MISSION --");
            else l2 = s.in_flight ? "MISSION " + spd_fmt_t(static_cast<long long>(s.il_frames) * 1000 / 60) : std::string("MISSION --");
        }
        std::string l3, l3d, gl;
        // B114: the ghost's clear time (SKYO_GHOST on, SKYO_SPEEDRUN_GHOST_TIME)
        if (skyo::ghost::on() && skyo::spd::ghost_time_on()) gl = skyo::ghost::g_info_loaded.load() ? "GHOST " + skyo::spd::fmt_il(skyo::ghost::g_info_clear.load()) + (skyo::ghost::g_info_other.load() ? " (chosen)" : "") : std::string((s.in_flight || s.ended) && !early ? "GHOST: none yet" : "GHOST --");  // the ghost is loaded at the flight start
        const bool rec1 = s.ended && s.new_record, rec2 = s.ended && !s.new_record && s.beat_chosen;   // B115: rec2 = beat the ghost that was chosen, not the fastest
        const bool rec = rec1 || rec2;
        if (rec) { l3 = rec1 ? "NEW RECORD" : "BEAT CHOSEN GHOST"; char b[40]; std::snprintf(b, sizeof b, "-%.2f s", (static_cast<double>(s.rec_prev_frames) - s.final_il) / 60.0); l3d = b; }
        else if (!mrun && s.splits > 0 && (s.ended || gl.empty())) { l3 = "S" + std::to_string(s.splits) + "  " + spd_fmt_t(s.last_split_rta_ms); if (s.last_has_delta) l3d = spd_fmt_delta(s.last_delta_ms); else l3d = "no PB"; }
        else if (!gl.empty()) l3 = gl;
        else if (!mrun && s.splits > 0) l3 = "S" + std::to_string(s.splits) + "  " + spd_fmt_t(s.last_split_rta_ms);
        else l3 = s.full_kind ? "no split yet" : "";   // (a mission run has no split until its end)
        if (preview) l1 = "1:23.4", l2 = "RTA 1:25.0", l3 = "PREVIEW", l3d.clear();   // B133: HUD edit with no run
        const char *tag = s.ended ? (s.end_kind == 1 ? "CLEARED" : s.end_kind == 2 ? "FAILED" : "QUIT") : s.practice ? "PRACTICE" : "";
        const int tr = !s.ended ? 255 : s.end_kind == 1 ? 120 : s.end_kind == 2 ? 245 : 190, tg = !s.ended ? 172 : s.end_kind == 1 ? 235 : s.end_kind == 2 ? 96 : 190, tb = !s.ended ? 60 : s.end_kind == 1 ? 140 : s.end_kind == 2 ? 84 : 190;   // tag colour
        const std::string key = l1 + "|" + l2 + "|" + l3 + "|" + l3d + "|" + gl + "|" + tag + (s.practice ? "|P" : "|-") + (s.last_gold ? "G" : "-") + (s.splits > 0 && s.last_has_delta ? (s.last_delta_ms < 0 ? "<" : ">") : "=") + (rec1 ? "R" : rec2 ? "B" : "-") + std::to_string(s.category);
        try {
            if (!spd_img_) spd_create();
            if (key != spd_key_ || !spd_layout_ready_) {
                spd_key_ = key;
                skyo::opt::Canvas &cv = *spd_cv_;
                cv.clear();
                cv.rrect(0, 0, kSpdW, kSpdH, 16, 0, 0, 0, 0.58f);
                const skyo::opt::OptFont &fb = skyo::opt::kFontBold, &fl = skyo::opt::kFontLight;
                float k1 = 1.25f;
                while (cv.width(fb, l1.c_str(), k1) > 300 && k1 > 0.5f) k1 -= 0.05f;
                // running: white. stopped (B114): the colour of the result (gold = cleared, red = failed, grey = quit) and a tag, so a frozen time is not taken for a running one
                const int c1r = !s.ended ? 244 : s.end_kind == 1 ? 255 : s.end_kind == 2 ? 255 : 200, c1g = !s.ended ? 244 : s.end_kind == 1 ? 214 : s.end_kind == 2 ? 130 : 200, c1b = !s.ended ? 244 : s.end_kind == 1 ? 90 : s.end_kind == 2 ? 120 : 200;
                cv.text(fb, l1.c_str(), 18, 66, k1, k1 * 1.04f, 0, 0, 0, 0.75f);
                cv.text(fb, l1.c_str(), 16, 64, k1, k1 * 1.04f, c1r, c1g, c1b, 1.0f);
                if (tag[0]) {
                    const int w = cv.width(fb, tag, 0.5f);
                    if (s.ended) cv.rrect(kSpdW - 14 - w - 10, 8, kSpdW - 4, 40, 8, tr, tg, tb, 0.95f);
                    cv.text(fb, tag, kSpdW - 14 - w, 34, 0.5f, 0.52f, s.ended ? 20 : tr, s.ended ? 20 : tg, s.ended ? 20 : tb, 1.0f);
                }
                {   // B114: the category, small, under the tag
                    const char *cn = skyo::spd::category_name(s.category);
                    const int w = cv.width(fl, cn, 0.5f, 0.4f);
                    cv.text(fl, cn, kSpdW - 14 - w, 66, 0.5f, 0.5f, 150, 165, 170, 1.0f, 0.4f);
                }
                cv.text(fl, l2.c_str(), 18, 108, 0.82f, 0.82f, s.in_flight || s.ended ? 196 : 120, s.in_flight || s.ended ? 214 : 130, s.in_flight || s.ended ? 214 : 130, 1.0f, 0.4f);
                if (rec) {   // B114: NEW RECORD, prominent: a gold bar with the time gained
                    if (rec1) cv.rrect(10, 116, kSpdW - 10, 154, 10, 255, 208, 64, 0.97f);
                    else cv.rrect(10, 116, kSpdW - 10, 154, 10, 176, 208, 240, 0.97f);   // B115: silver-blue: beat the chosen ghost only
                    float kb = 0.66f;
                    while (cv.width(fb, l3.c_str(), kb) + cv.width(fb, l3d.c_str(), 0.5f) + 70 > kSpdW && kb > 0.4f) kb -= 0.04f;
                    cv.text(fb, l3.c_str(), 22, 146, kb, kb * 1.03f, 40, 28, 0, 1.0f);
                    const int w = cv.width(fb, l3d.c_str(), 0.5f);
                    cv.text(fb, l3d.c_str(), kSpdW - 24 - w, 144, 0.5f, 0.52f, 40, 28, 0, 1.0f);
                } else if (!l3.empty()) {
                    float k3 = 0.82f;
                    while (cv.width(fl, (l3 + "  " + l3d).c_str(), k3, 0.4f) > 330 && k3 > 0.45f) k3 -= 0.04f;
                    const bool is_gl = l3 == gl;
                    const int x3 = 18;
                    const int xe = cv.text(fl, l3.c_str(), x3, 146, k3, k3, is_gl ? 140 : 176, is_gl ? 200 : 190, is_gl ? 255 : 190, 1.0f, 0.4f);
                    if (!l3d.empty()) {
                        const bool has = s.last_has_delta;
                        const int r = !has ? 150 : s.last_delta_ms < 0 ? 90 : 245, g = !has ? 160 : s.last_delta_ms < 0 ? 235 : 96, b = !has ? 160 : s.last_delta_ms < 0 ? 120 : 84;   // green = faster than the PB, red = slower
                        cv.text(fl, l3d.c_str(), xe + 16, 146, k3, k3, r, g, b, 1.0f, 0.4f);
                    }
                    if (s.last_gold && s.splits > 0 && !is_gl) {   // a gold segment
                        const char *gt = "GOLD";
                        const int w = cv.width(fb, gt, 0.5f);
                        cv.rrect(kSpdW - 14 - w - 10, 124, kSpdW - 4, 152, 8, 255, 208, 64, 0.95f);
                        cv.text(fb, gt, kSpdW - 14 - w, 148, 0.5f, 0.52f, 40, 28, 0, 1.0f);
                    }
                }
                const std::uint8_t *sp = cv.px.data();
                std::uint8_t *d = spd_stage_ptr_;
                const std::size_t n = static_cast<std::size_t>(kSpdW) * kSpdH;
                for (std::size_t i = 0; i < n; ++i, sp += 4, d += 4) {
                    d[0] = sp[0], d[1] = sp[1], d[2] = sp[2];
                    d[3] = static_cast<std::uint8_t>((static_cast<unsigned>(sp[3]) * 128u + 127u) / 255u);   // the PS2 alpha scale: 128 = opaque
                }
                flat_barrier(spd_img_, spd_layout_ready_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, spd_layout_ready_ ? VK_ACCESS_SHADER_READ_BIT : 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                             spd_layout_ready_ ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                VkBufferImageCopy rg{};
                rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {static_cast<std::uint32_t>(kSpdW), static_cast<std::uint32_t>(kSpdH), 1};
                vkCmdCopyBufferToImage(cmd_, spd_stage_, spd_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
                flat_barrier(spd_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                spd_layout_ready_ = true;
                ++spd_composed_;
                if (spd_composed_ <= 2 || s.ended) std::fprintf(stderr, "[skyo-speedrun] HUD picture %llu composed: \"%s\" / \"%s\" / \"%s %s\"%s%s%s%s%s\n", static_cast<unsigned long long>(spd_composed_), l1.c_str(), l2.c_str(), l3.c_str(), l3d.c_str(), s.practice ? " PRACTICE" : "", s.last_gold ? " GOLD" : "", s.ended ? " [stopped: " : "", s.ended ? tag : "", s.ended ? "]" : "");
            }
            spd_have_ = spd_layout_ready_;
        } catch (const std::exception &e) {
            spd_failed_ = true;
            std::fprintf(stderr, "[skyo-speedrun] HUD picture failed (%s): the timer is drawn no more\n", e.what());
        }
    }
    // the timer's top left in the HUD picture's pixels (960 x 672) for a size of qw x qh picture pixels
    void spd_anchor(float qw, float qh, float &x0, float &y0) const {
        const char *p = skyo::spd::hud_pos_text();
        const float mx = 14.0f, my = 14.0f, W = 960.0f, H = 672.0f;
        float x = mx, y = 316.0f;   // ml: between the game's points counter under the compass disc (down to y ~300, some missions) and the throttle bar (from y 402)
        if (!std::strcmp(p, "tl")) x = mx, y = my;
        else if (!std::strcmp(p, "tc")) x = (W - qw) * 0.5f, y = 6.0f;
        else if (!std::strcmp(p, "tr")) x = W - mx - qw, y = 6.0f;
        else if (!std::strcmp(p, "mr")) x = W - mx - qw, y = 316.0f;
        else if (!std::strcmp(p, "bl")) x = mx, y = H - my - qh;
        else if (!std::strcmp(p, "bc")) x = (W - qw) * 0.5f, y = H - my - qh;
        else if (!std::strcmp(p, "br")) x = W - mx - qw, y = H - my - qh;
        else if (std::strcmp(p, "ml")) { float a, b; if (std::sscanf(p, "%f,%f", &a, &b) == 2) x = a, y = b; }
        if (!std::strcmp(p, "ml") || !std::strcmp(p, "tl") || !std::strcmp(p, "bl")) x += skyo::spd::panel_x();   // B131: SKYO_SR_PANEL_X (default -14 picture px), the left places only
        x0 = x, y0 = y;
    }
    // inside a pass: the quad. vp maps the unit quad (+-0.5, y up) to clip space
    void spd_draw(const float *vp16) {
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &spd_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &spd_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        std::memcpy(pc.vp, vp16, sizeof pc.vp);
        pc.p[0] = 1u | (1u << 3) | (1u << 27);   // TME, MODULATE, TCC; bit 27: a screen overlay, no cave shade and no sky haze (B275)
        pc.q[0] = srgb_ ? 1.0f : 0.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 6, 1, 3, 0);
    }
    // flat: in the window, anchored like the game's own HUD tiles (left / right edge, scaled by the window height: 672 HUD picture rows = the window height)
    void spd_record_flat() {
        if (!spd_have_ || !flat_) return;
        const float W = static_cast<float>(eyes_[0].w), H = static_cast<float>(eyes_[0].h), k = H / 672.0f;
        const bool hm = skyo::hudcfg::menu_on();   // B116: the HUD page's part "speedrun": on / offset (picture px) / size factor about its centre
        if ((hm && !spd_part_.on) || skyo::hudcfg::hide_all()) return;
        const float qw0 = 200.0f * skyo::spd::hud_scale_pct() / 100.0f, qh0 = qw0 * kSpdH / kSpdW;
        const float qw = hm ? qw0 * spd_part_.fs : qw0, qh = hm ? qh0 * spd_part_.fs : qh0;
        float x0, y0;
        spd_anchor(qw0, qh0, x0, y0);
        const float cxp0 = x0 + qw0 * 0.5f;   // the edge group is decided by the place without the offset (it never jumps while it is moved)
        const float cxp = cxp0 + (hm ? spd_part_.fx : 0.0f), cyp = y0 + qh0 * 0.5f + (hm ? spd_part_.fy : 0.0f);
        const float cpx = cxp0 < 479.0f ? cxp * k : cxp0 > 481.0f ? W - (960.0f - cxp) * k : W * 0.5f + (cxp - 480.0f) * k;   // left-anchored, right-anchored or centred (centre of the quad)
        if (pz_active_ && pz_ui_ready_ && menu_cand_ && !skyo::opt::g_open.load() && tile_extra_ != 0 && skyo::spd::hide_in_pause()) {   // B133: the game's pause screen (the 4:3 box) is up: the panel is not drawn over it where they meet (a 16:9 window's side margin is narrower than the panel)
            const flat::Rect pb = flat::fit_rect(static_cast<int>(W), static_cast<int>(H), 4.0 / 3.0);
            const float px0 = cpx - qw * k * 0.5f, px1 = cpx + qw * k * 0.5f, py0 = (cyp - qh * 0.5f) * k, py1 = (cyp + qh * 0.5f) * k;
            if (px1 > static_cast<float>(pb.x) && px0 < static_cast<float>(pb.x + pb.w) && py1 > static_cast<float>(pb.y) && py0 < static_cast<float>(pb.y + pb.h)) {
                static bool logged = false;
                if (!logged) { logged = true; std::fprintf(stderr, "[skyo-speedrun] flat pause screen up: the panel (x %.0f-%.0f of %.0f) would overlap the pause box (x %d-%d): hidden while the pause screen shows (SKYO_SR_PANEL_HIDE_IN_PAUSE=0 = drawn over it as B132)\n", static_cast<double>(px0), static_cast<double>(px1), static_cast<double>(W), pb.x, pb.x + pb.w); }
                return;
            }
        }
        float m[16];
        flat_quad_vp(cpx, cyp * k, qw * k, qh * k, m);
        if (!spd_flat_logged_) { spd_flat_logged_ = true; std::fprintf(stderr, "[skyo-speedrun] HUD drawn (flat): window %.0fx%.0f, quad %.0fx%.0f px, position %s\n", W, H, qw * k, qh * k, skyo::spd::hud_pos_text()); }
        spd_draw(m);
    }
    // the eye pass: flat = the window, VR = both eyes, on the HUD board (the picture's pixels placed on the HUD panel, a little in front of it as the quick save message)
    void spd_record_eye(int e) {
        if (!spd_have_) return;
        if (flat_) { spd_record_flat(); return; }
        if (!hud_.on) return;
        const float f = 0.92f;   // the board is at 0.92 of the panel's distance (as the PC OPTIONS board): sizes and offsets scale with it so the picture keeps its angular place
        const bool hm = skyo::hudcfg::menu_on();   // B116: the HUD page's part "speedrun": on / yaw, pitch = offset from its place (degrees at the board's distance) / size factor
        if ((hm && !spd_part_.on) || skyo::hudcfg::hide_all()) return;
        const float qw0 = 200.0f * skyo::spd::hud_scale_pct() / 100.0f, qh0 = qw0 * kSpdH / kSpdW;
        const float qw = hm ? qw0 * spd_part_.scale : qw0, qh = hm ? qh0 * spd_part_.scale : qh0;
        float x0, y0;
        spd_anchor(qw0, qh0, x0, y0);
        const float pw = hud_.size * f, ph = hud_.size * 448.0f / 640.0f * f;   // the HUD picture (960 x 672) in metres at the board's distance
        const float d2r = 3.14159265358979f / 180.0f, boardd = hud_.dist * f;
        const char *spl = skyo::spd::hud_pos_text();
        const bool left_place = !std::strcmp(spl, "ml") || !std::strcmp(spl, "tl") || !std::strcmp(spl, "bl");
        const float vr_yaw_m = left_place ? std::tan(skyo::spd::vr_panel_yaw() * d2r) * boardd : 0.0f;   // B133: the left places are turned left on the board (SKYO_VR_SR_PANEL_YAW)
        const float cx = ((x0 + qw0 * 0.5f) / 960.0f - 0.5f) * pw + vr_yaw_m + (hm ? std::tan(spd_part_.yaw * d2r) * boardd : 0.0f), cy = (0.5f - (y0 + qh0 * 0.5f) / 672.0f) * ph + (hm ? std::tan(spd_part_.pitch * d2r) * boardd : 0.0f);
        Mat4 sc = identity();
        sc.m[0] = qw / 960.0f * pw, sc.m[5] = qh / 672.0f * ph;
        if (pzv_board_up() && !skyo::opt::g_open.load() && skyo::spd::hide_in_pause()) {   // B133: the game's pause board (1.15 x the HUD width, same plane, centred) is up: the panel is not drawn over it
            const float hw = qw / 960.0f * pw * 0.5f, half_board = hud_.size * 1.15f * 0.5f;
            if (cx + hw > -half_board && cx - hw < half_board) {
                static bool logged = false;
                if (!logged) { logged = true; std::fprintf(stderr, "[skyo-speedrun] VR pause board up: the panel (centre %.2f m, half width %.2f m on the plane) would overlap the board (half width %.2f m): hidden while it shows (SKYO_SR_PANEL_HIDE_IN_PAUSE=0 = drawn over it)\n", static_cast<double>(cx), static_cast<double>(hw), static_cast<double>(half_board)); }
                return;
            }
        }
        const Mat4 world = mul(panel_base_, mul(translation(cx, hud_.y + cy, -hud_.dist * f), sc));
        const Mat4 vp = mul(hud_eye_vp_[e], world);
        float m[16];
        std::memcpy(m, vp.m, sizeof m);
        if (!spd_vr_logged_) { spd_vr_logged_ = true; std::fprintf(stderr, "[skyo-speedrun] HUD drawn (VR): board %.2f m wide at %.2f m, picture %.0f,%.0f size %.0fx%.0f, position %s\n", pw, hud_.dist * f, x0, y0, qw, qh, skyo::spd::hud_pos_text()); }
        spd_draw(m);
    }

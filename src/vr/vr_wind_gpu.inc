// Sky Odyssey B218: the WIND display on screen (SKYO_WIND=1; vr_wind.h). Arrow and number = horizontal wind; faint chevrons beside the number = rising / sinking air. This file is #included INSIDE class Renderer (vr_render.cpp), after vr_speedrun_gpu.inc.
// A small picture of its own (192 x 272, the PC OPTIONS canvas and fonts), composed only when the number, the unit or the arrow (3 degree steps) changed, drawn as one alpha-blended
// quad of 112 x 159 HUD picture pixels. VR: on the HUD sphere like the other gauges (part "wind" of the layout file: on / yaw / pitch / scale), first person and outside views.
// Flat: just above the speed gauge, moving to the screen's edge with it (on / fx / fy / fscale). Shown only in flight, while the game draws its own speed readout.
// B219 / B220: the words and the number are drawn in the game's own HUD lettering, as extra quads that sample the textures the game itself has loaded (and the texture pack's version of them when that is active). Nothing of that art is
// stored here: only the two texture identities and rectangles in texels. While a texture is not loaded, the word (or the whole number) is written with our own font into the picture, as before.
    VkImage wnd_img_ = VK_NULL_HANDLE;
    VkDeviceMemory wnd_mem_ = VK_NULL_HANDLE, wnd_stage_mem_ = VK_NULL_HANDLE, wnd_vb_mem_ = VK_NULL_HANDLE;
    VkImageView wnd_view_ = VK_NULL_HANDLE;
    VkDescriptorSet wnd_set_ = VK_NULL_HANDLE;
    VkBuffer wnd_stage_ = VK_NULL_HANDLE, wnd_vb_ = VK_NULL_HANDLE;
    std::uint8_t *wnd_stage_ptr_ = nullptr, *wnd_vb_ptr_ = nullptr;
    bool wnd_layout_ready_ = false, wnd_have_ = false, wnd_failed_ = false, wnd_logged_ = false;
    int wnd_key_ = -1, wnd_words_ = -1;
    std::unique_ptr<skyo::opt::Canvas> wnd_cv_;
    static constexpr int kWndW = 192, kWndH = 272;
    static constexpr std::uint64_t kWndTexHud = 0xd274d73519297269ull;    // 256 x 64 (SYSIME.AIM): the gauge sheet: digits, KNT, km/h, ALT, TIME
    static constexpr std::uint64_t kWndTexAbc = 0xb894d5672df31e88ull;    // 128 x 128 (SYSIME.AIM): the alphabet (ACROBATIC POINTS, the pop-ups)
    static constexpr int kWndMaxVerts = 6 + 6 * 20;                       // the picture + up to 20 quads: (shadow + glyph) x (W, I, N, D, unit, 4 digits)
    struct WndQuad { std::uint64_t tex; std::uint32_t first; };
    std::array<WndQuad, 20> wnd_quads_{};
    int wnd_nquads_ = 0;
    static constexpr std::uint32_t kWndPeach = 0x80406080u, kWndWhite = 0x80808080u, kWndBlack = 0x80000000u;   // the game's vertex colours: word labels, readout digits, shadow
    // B221: the alphabet the game has not uploaded yet (Free Flight): read once from the player's disc on a worker thread, then queued like a texture of the game's own (same key, so the texture pack applies)
    std::future<skyo::wind::DiscPicture> wnd_disc_;
    bool wnd_disc_asked_ = false;
    void wnd_alphabet_fetch() {
        if (!wnd_disc_asked_) {
            wnd_disc_asked_ = true;
            if (tex_.count(kWndTexAbc) || host_tex_.count(kWndTexAbc)) return;
            skyo::wind::DiscPlace place;
            if (!skyo::wind::find_sysime(place)) { std::fprintf(stderr, "[skyo-wind] alphabet: SYSIME.AIM not found on the disc: WIND stays in our font until the game loads it\n"); return; }
            try {
                wnd_disc_ = std::async(std::launch::async, skyo::wind::read_disc_picture, place, kWndTexAbc);
            } catch (const std::exception &e) {
                std::fprintf(stderr, "[skyo-wind] alphabet: no thread for the read (%s): WIND stays in our font until the game loads it\n", e.what());
            }
            return;
        }
        if (!wnd_disc_.valid() || wnd_disc_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        skyo::wind::DiscPicture p = wnd_disc_.get();
        if (p.px.empty()) { std::fprintf(stderr, "[skyo-wind] alphabet: %s (%.1f ms): WIND stays in our font until the game loads it\n", p.why.c_str(), p.ms); return; }
        std::fprintf(stderr, "[skyo-wind] alphabet read from the disc image: SYSIME.AIM, %u KB, %.1f ms on a worker thread, texture key matches the game's\n", p.bytes / 1024u, p.ms);
        if (tex_.count(kWndTexAbc) || host_tex_.count(kWndTexAbc)) return;   // the game has loaded it meanwhile
        PendingTexture t;
        t.hash = kWndTexAbc, t.w = 128, t.h = 128, t.px = std::move(p.px);
        todo_.push_back(std::move(t));
    }
    // one piece of a game texture at canvas (x, y) with size (w, h), in the vertex colour `rgba`
    void wnd_quad(std::uint64_t tex, float tw, float th, float u0, float v0, float u1, float v1, float x, float y, float w, float h, std::uint32_t rgba) {
        if (wnd_nquads_ >= static_cast<int>(wnd_quads_.size())) return;
        Vertex *vb = reinterpret_cast<Vertex *>(wnd_vb_ptr_);
        const float xa = x / kWndW - 0.5f, xb = (x + w) / kWndW - 0.5f, ya = 0.5f - y / kWndH, yb = 0.5f - (y + h) / kWndH;
        const float q[6][4] = {{xa, ya, u0, v0}, {xb, ya, u1, v0}, {xa, yb, u0, v1}, {xb, ya, u1, v0}, {xb, yb, u1, v1}, {xa, yb, u0, v1}};
        const std::uint32_t first = static_cast<std::uint32_t>(6 + wnd_nquads_ * 6);
        for (int i = 0; i < 6; ++i) {
            Vertex v{};
            v.x = q[i][0], v.y = q[i][1], v.u = q[i][2] / tw, v.v = q[i][3] / th, v.rgba = rgba, v.fog = 1.0f;
            vb[first + i] = v;
        }
        wnd_quads_[wnd_nquads_++] = {tex, first};
    }
    // a word piece: first a black copy moved by (dx, dy), then the piece in the game's peach: exactly how the game draws its HUD words
    void wnd_piece(std::uint64_t tex, float tw, float th, float u0, float v0, float u1, float v1, float x, float y, float w, float h, float dx, float dy) {
        wnd_quad(tex, tw, th, u0, v0, u1, v1, x + dx, y + dy, w, h, kWndBlack);
        wnd_quad(tex, tw, th, u0, v0, u1, v1, x, y, w, h, kWndPeach);
    }
    // B220: the number in the game's airspeed digits (cells of 16 x 32 texels, digit d at u = 16 d; the game's fixed advance of one cell, its shadow of 2 texels right and 4 down, all shadows first),
    // centred under the ring, ink 42 canvas px high as the number was before (1.555 canvas px per texel), ink bottom at y 237
    void wnd_number(const char *digits) {
        const float k = 1.555f, w = 16 * k, h = 32 * k, y = 237.0f - 29 * k;
        const int n = static_cast<int>(std::strlen(digits));
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < n; ++i) {
                const float u = 16.0f * (digits[i] - '0'), x = 96.0f - n * w * 0.5f + i * w;
                wnd_quad(kWndTexHud, 256, 64, u, 0, u + 16, 32, x + (pass ? 0.0f : 2 * k), y + (pass ? 0.0f : 4 * k), w, h, pass ? kWndWhite : kWndBlack);
            }
    }
    // "WIND", put together from the game's alphabet at the size of its TIME / ALT labels (1.96 canvas px per texel row, 2.07 per column), 1.5 texels between letters, ink bottom at y 37
    void wnd_word_wind() {
        static const float g[4][3] = {{97, 118, 81}, {2, 8, 65}, {73, 87, 65}, {50, 63, 49}};   // W I N D: ink left, right, top row (all 13 rows high)
        const float kx = 2.07f, ky = 1.96f, gap = 1.5f, m = 0.75f;   // m: margin of texels around the ink, for the filtering
        float total = 3.0f * gap;
        for (const auto &c : g) total += c[1] - c[0];
        float x = 96.0f - total * kx * 0.5f;
        for (const auto &c : g) {
            wnd_piece(kWndTexAbc, 128, 128, c[0] - m, c[2] - m, c[1] + m, c[2] + 13 + m, x - m * kx, 37.0f - (13 + m) * ky, (c[1] - c[0] + 2 * m) * kx, (13 + 2 * m) * ky, 3.1f, 3.1f);
            x += (c[1] - c[0] + gap) * kx;
        }
    }
    // KNT / KM/H: the game's own piece (32 x 16 texels) at the size it has beside the airspeed, with its shadow
    void wnd_word_unit(bool imperial) {
        const float kx = 2.571f, ky = 2.406f, v0 = imperial ? 0.0f : 16.0f;
        const float ink_mid = imperial ? 16.5f : 16.25f, ink_base = imperial ? 14.0f : 15.0f;   // inside the piece
        wnd_piece(kWndTexHud, 256, 64, 160, v0, 192, v0 + 16, 96.0f - ink_mid * kx, 271.0f - ink_base * ky, 32 * kx, 16 * ky, 2.6f, 4.6f);
    }
    static constexpr float kWndX0 = 632.0f, kWndY0 = 264.0f, kWndX1 = 744.0f, kWndY1 = 423.0f;   // flat: its place in the 960 x 672 HUD picture (between the banner and the message box, left of the height tape)

    void wnd_create() {
        make_image(kWndW, kWndH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, wnd_img_, wnd_mem_, wnd_view_);
        make_buffer(static_cast<VkDeviceSize>(kWndW) * kWndH * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, wnd_stage_, wnd_stage_mem_, reinterpret_cast<void **>(&wnd_stage_ptr_));
        make_buffer(sizeof(Vertex) * kWndMaxVerts, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, wnd_vb_, wnd_vb_mem_, reinterpret_cast<void **>(&wnd_vb_ptr_));
        wnd_set_ = alloc_tex_set();
        VkDescriptorImageInfo di{VK_NULL_HANDLE, wnd_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet = wnd_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
        vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        Vertex ov[6] = {};   // the unit quad (x right, y up), vertex colour 128 (the GS's neutral modulate)
        const float q[6][4] = {{-0.5f, 0.5f, 0, 0}, {0.5f, 0.5f, 1, 0}, {-0.5f, -0.5f, 0, 1}, {0.5f, 0.5f, 1, 0}, {0.5f, -0.5f, 1, 1}, {-0.5f, -0.5f, 0, 1}};
        for (int i = 0; i < 6; ++i) ov[i].x = q[i][0], ov[i].y = q[i][1], ov[i].u = q[i][2], ov[i].v = q[i][3], ov[i].rgba = 0x80808080u, ov[i].fog = 1.0f;
        std::memcpy(wnd_vb_ptr_, ov, sizeof ov);
        wnd_cv_ = std::make_unique<skyo::opt::Canvas>(kWndW, kWndH);
    }
    // text with a dark edge, centred on x (the game's readouts: light characters with a dark outline)
    static void wnd_text(skyo::opt::Canvas &cv, const char *s, int x, int base, float k, int r, int g, int b) {
        const skyo::opt::OptFont &f = skyo::opt::kFontBold;
        const int x0 = x - cv.width(f, s, k) / 2;
        for (int dy = -3; dy <= 3; dy += 3)
            for (int dx = -3; dx <= 3; dx += 3)
                if (dx || dy) cv.text(f, s, x0 + dx, base + dy, k, k, 0, 0, 0, 0.6f);
        cv.text(f, s, x0, base, k, k, r, g, b, 1.0f);
    }
    // the arrow, turned `deg` clockwise from up, centred on (cx, cy): white with a dark edge
    static void wnd_arrow(skyo::opt::Canvas &cv, float cx, float cy, float deg) {
        static const float p[7][2] = {{0, -56}, {34, -12}, {13, -12}, {13, 52}, {-13, 52}, {-13, -12}, {-34, -12}};   // y down, tip up
        const float a = deg * 0.0174532925f, c = std::cos(a), s = std::sin(a);
        float q[7][2];
        for (int i = 0; i < 7; ++i) q[i][0] = cx + p[i][0] * c - p[i][1] * s, q[i][1] = cy + p[i][0] * s + p[i][1] * c;
        for (int y = static_cast<int>(cy) - 68; y <= static_cast<int>(cy) + 68; ++y)
            for (int x = static_cast<int>(cx) - 68; x <= static_cast<int>(cx) + 68; ++x) {
                const float px = x + 0.5f, py = y + 0.5f;
                bool in = false;
                float d2 = 1e9f;
                for (int i = 0, j = 6; i < 7; j = i++) {
                    if ((q[i][1] > py) != (q[j][1] > py) && px < (q[j][0] - q[i][0]) * (py - q[i][1]) / (q[j][1] - q[i][1]) + q[i][0]) in = !in;
                    const float ex = q[j][0] - q[i][0], ey = q[j][1] - q[i][1];
                    const float t = std::max(0.0f, std::min(1.0f, ((px - q[i][0]) * ex + (py - q[i][1]) * ey) / (ex * ex + ey * ey)));
                    const float dx = px - q[i][0] - ex * t, dy = py - q[i][1] - ey * t;
                    d2 = std::min(d2, dx * dx + dy * dy);
                }
                const float d = in ? -std::sqrt(d2) : std::sqrt(d2);
                cv.blend(x, y, 0, 0, 0, std::max(0.0f, std::min(1.0f, 5.5f - d)) * 0.85f);
                cv.blend(x, y, 244, 244, 244, std::max(0.0f, std::min(1.0f, 0.5f - d)));
            }
    }
    // one faint chevron, tip at (cx, cy), pointing up (dir +1) or down (dir -1)
    static void wnd_chevron(skyo::opt::Canvas &cv, float cx, float cy, int dir) {
        for (int y = static_cast<int>(cy) - 18; y <= static_cast<int>(cy) + 18; ++y)
            for (int x = static_cast<int>(cx) - 18; x <= static_cast<int>(cx) + 18; ++x) {
                const float px = std::fabs(x + 0.5f - cx), py = (y + 0.5f - cy) * static_cast<float>(dir);   // the mirrored half; y grows away from the tip
                const float ex = 12.0f, ey = 10.0f, t = std::max(0.0f, std::min(1.0f, (px * ex + py * ey) / (ex * ex + ey * ey)));
                const float d = std::sqrt((px - ex * t) * (px - ex * t) + (py - ey * t) * (py - ey * t));
                cv.blend(x, y, 0, 0, 0, std::max(0.0f, std::min(1.0f, 5.5f - d)) * 0.5f);
                cv.blend(x, y, 205, 228, 255, std::max(0.0f, std::min(1.0f, 3.2f - d)) * 0.8f);
            }
    }
    // outside a pass: compose when something changed
    void wnd_prepare() {
        wnd_have_ = false;
        if (wnd_failed_ || !skyo::wind::on()) return;
        wnd_alphabet_fetch();
        const bool edit = hud_edit_now();
        if (skyo::opt::enabled() && skyo::opt::g_open.load() && !edit) return;
        skyo::wind::State s = skyo::wind::state();
        if (!edit) {
            if (!s.have || !s.live || !panel_active() || !mesh_->flight || fullscreen_now() || br_on_) return;
            // "the HUD is shown": the game drew its speed readout (gauge tile 4) in this field
            if (!flat_ && tile_owner() && mesh_->owner_mask && !((mesh_->owner_mask >> 4) & 1u)) return;
        } else if (!s.have) s.number = 25, s.angle = 45.0f, s.vert = 1;   // the HUD page's EDIT without a value yet: a sample to move
        const int turn = s.number ? (static_cast<int>(std::lround(s.angle / 3.0f)) + 120) % 120 : 0;
        // the game's lettering textures: loaded (tex_find also keeps them from being freed while we draw from them)
        const bool abc = tex_find(kWndTexAbc) != tex_.end(), hud = tex_find(kWndTexHud) != tex_.end();
        const int key = (((s.number * 240 + turn * 2 + (s.imperial ? 1 : 0)) * 5 + (s.vert + 2)) * 2 + (abc ? 1 : 0)) * 2 + (hud ? 1 : 0);
        try {
            if (!wnd_img_) wnd_create();
            if (key != wnd_key_ || !wnd_layout_ready_) {
                wnd_key_ = key;
                skyo::opt::Canvas &cv = *wnd_cv_;
                cv.clear();
                wnd_nquads_ = 0;
                if (abc) wnd_word_wind();
                else wnd_text(cv, "WIND", 96, 36, 0.82f, 255, 186, 116);   // the peach of the game's ALT / KNT labels
                cv.rrect(24, 44, 168, 188, 72, 190, 205, 230, 0.55f);   // a ring like the speed dial's
                cv.rrect(28, 48, 164, 184, 68, 8, 14, 52, 0.55f);
                if (s.number) wnd_arrow(cv, 96.0f, 116.0f, turn * 3.0f);
                else cv.rrect(86, 106, 106, 126, 10, 244, 244, 244, 1.0f);
                char b[16];
                std::snprintf(b, sizeof b, "%d", s.number);
                if (hud) wnd_number(b);
                else wnd_text(cv, b, 96, 237, 1.32f, 244, 244, 244);
                if (s.vert) {   // rising / sinking air: one or two chevrons right of the number
                    const int dir = s.vert > 0 ? 1 : -1;
                    for (int i = 0, n = std::abs(s.vert); i < n; ++i) wnd_chevron(cv, 173.0f, 217.0f + (i - (n - 1) * 0.5f) * 15.0f - dir * 5.0f, dir);
                }
                if (hud) wnd_word_unit(s.imperial);
                else wnd_text(cv, s.imperial ? "KNT" : "KM/H", 96, 267, 0.68f, 255, 186, 116);
                if (abc + hud * 2 != wnd_words_) {
                    wnd_words_ = abc + hud * 2;
                    std::fprintf(stderr, "[skyo-wind] words: WIND %s, unit and number %s\n", abc ? "from the game's alphabet" : "in our font (the game's alphabet is not loaded)", hud ? "from the game's gauge sheet" : "in our font (the game's gauge sheet is not loaded)");
                }
                const std::uint8_t *sp = cv.px.data();
                std::uint8_t *d = wnd_stage_ptr_;
                for (std::size_t i = 0, n = static_cast<std::size_t>(kWndW) * kWndH; i < n; ++i, sp += 4, d += 4) {
                    d[0] = sp[0], d[1] = sp[1], d[2] = sp[2];
                    d[3] = static_cast<std::uint8_t>((static_cast<unsigned>(sp[3]) * 128u + 127u) / 255u);   // the PS2 alpha scale: 128 = opaque
                }
                flat_barrier(wnd_img_, wnd_layout_ready_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, wnd_layout_ready_ ? VK_ACCESS_SHADER_READ_BIT : 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                             wnd_layout_ready_ ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                VkBufferImageCopy rg{};
                rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {static_cast<std::uint32_t>(kWndW), static_cast<std::uint32_t>(kWndH), 1};
                vkCmdCopyBufferToImage(cmd_, wnd_stage_, wnd_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
                flat_barrier(wnd_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
                wnd_layout_ready_ = true;
            }
            wnd_have_ = true;
        } catch (const std::exception &e) {
            wnd_failed_ = true;
            std::fprintf(stderr, "[skyo-wind] picture failed (%s): the WIND display is drawn no more\n", e.what());
        }
    }
    void wnd_draw(const float *vp16) {
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &wnd_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &wnd_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        std::memcpy(pc.vp, vp16, sizeof pc.vp);
        pc.p[0] = 1u | (1u << 3) | (1u << 27);   // TME, MODULATE, TCC; bit 27: a screen overlay, no cave shade and no sky haze (B275)
        pc.q[0] = srgb_ ? 1.0f : 0.0f;
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, 6, 1, 0, 0);
        std::uint64_t cur = 0;
        for (int i = 0; i < wnd_nquads_; ++i) {   // B219 / B220: the words and digits from the game's textures
            if (wnd_quads_[i].tex != cur) {
                const auto it = tex_find(wnd_quads_[i].tex);
                if (it == tex_.end()) continue;
                cur = wnd_quads_[i].tex;
                VkDescriptorSet set = it->second.set;
                float tus = 1.0f, tvs = 1.0f;
                const bool tpk = tp_.pick(it->second, set, tus, tvs, false);   // the texture pack's picture, when the game's own words use it
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &set, 0, nullptr);
                pc.p[0] = 1u | (1u << 3) | (1u << 27) | (tpk ? 1u << 23 : 0u);
                pc.p[2] = tus != 1.0f ? texpack::float_bits(tus) : 0u, pc.p[3] = tvs != 1.0f ? texpack::float_bits(tvs) : 0u;
                vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            }
            vkCmdDraw(cmd_, 6, 1, wnd_quads_[i].first, 0);
        }
    }
    void wnd_record_eye(int e) {
        if (!wnd_have_ || !wnd_part_.on || skyo::hudcfg::hide_all()) return;
        const bool hm = skyo::hudcfg::menu_on();
        float m[16];
        if (flat_) {
            const float W = static_cast<float>(eyes_[0].w), H = static_cast<float>(eyes_[0].h);
            const flat::TilePlace t = flat::place_tile(kWndX0, kWndY0, kWndX1, kWndY1, 0, 0, 0, 0, static_cast<int>(W), static_cast<int>(H), fset_.hud_scale, fset_.hud_safe, true, fset_.hud_edge ? 1 : -9,
                                                       hm ? wnd_part_.fx : 0.0, hm ? wnd_part_.fy : 0.0, hm ? wnd_part_.fs : 1.0);
            flat_quad_vp(static_cast<float>(t.cx), static_cast<float>(t.cy), static_cast<float>(t.w), static_cast<float>(t.h), m);
            if (!wnd_logged_) { wnd_logged_ = true; std::fprintf(stderr, "[skyo-wind] drawn (flat): window %.0fx%.0f, centre %.0f,%.0f size %.0fx%.0f px\n", W, H, t.cx, t.cy, t.w, t.h); }
        } else {
            if (!hud_.on) return;
            const Gauge g{"wind", kWndX0, kWndY0, kWndX1, kWndY1, wnd_part_.yaw, wnd_part_.pitch, wnd_part_.scale, true};
            const Mat4 vp = mul(hud_eye_vp_[e], mul(panel_base_, gauge_model(g)));
            std::memcpy(m, vp.m, sizeof m);
            if (!wnd_logged_) { wnd_logged_ = true; std::fprintf(stderr, "[skyo-wind] drawn (VR): HUD sphere yaw %+.1f pitch %+.1f scale %.2f\n", g.yaw, g.pitch, g.scale); }
        }
        wnd_draw(m);
    }

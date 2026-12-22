// Sky Odyssey flat mode: sharp menus and side areas (docs\MENUS.md, B60). This file is #included INSIDE class Renderer, from vr_flat_render.inc.
//  1. SKYO_FLAT_MENU3D (default 1; 0 = every non-flight screen is the GS picture as before): the newest non-flight mesh is drawn by our own panel pass into the last tile picture
//     (2560 x 1792 with mips), shown in the 4:3 box through the trilinear quad (the mips are the anti-aliasing). The GS keeps drawing everything outside flight, so the GS picture is always there to fall back to.
//  2. Per field: the GS picture when the mesh has previous-frame prims, unsupported prims, prims on another buffer, over 4000 points (a movie, unless B117 weaves it: SKYO_MOVIE_WEAVE) or textures not uploaded yet.
//     SKYO_FLAT_MENU_GOOD (default 3) good fields in a row before our picture is shown, back at once on a bad one, an empty field keeps the last picture. Every switch is logged with its reason.
//  4. SKYO_FLAT_SIDES = black | edge | blur | auto (default auto); key Scroll Lock (SKYO_FLAT_SIDES_KEY=<virtual-key>, 0 = no key) cycles them. Only outside flight, only left / right of the 4:3 box.

    // ------------------------------------------------------------------------------------------------ menu: settings and state
    static constexpr int kTW = 80, kTH = 56, kBands = 14;
    bool menu3d_ = false;                 // resolved in flat_menu_init
    int menu_good_n_ = 3;
    int menu_otherfb_max_ = 64;           // SKYO_FLAT_MENU_OTHERFB_MAX: up to this many prims on another buffer (nothing reads them in a field with no previous-frame prims: their result is never on screen) are ignored; 0 = every one sends the field to the GS picture
    bool menu_verbose_ = false;           // SKYO_FLAT_MENU_LOG=1 (test): a line whenever the verdict, its reason or the counts behind it change
    double menu_dx_ = 0.5;                // our picture moved right by this many game pixels (of 640): the GS picture sits half a game pixel to the right (MENUS.md)
    std::shared_ptr<const Mesh> menu_cand_;   // the newest non-flight mesh
    bool menu_newest_menu_ = false;           // the newest mesh of all is that one
    std::uint64_t menu_judged_ = ~0ull, menu_movie_seq_ = ~0ull;   // B117: menu_movie_seq_ = the movie frame (movie_seq_) the menu picture was drawn with
    int menu_verdict_ = 1;                    // 0 good, 1 bad, 2 empty
    char menu_reason_[160] = "no mesh yet";
    int menu_run_ = 0;
    bool menu_ours_ = false, menu_have_pic_ = false;
    std::uint64_t menu_pic_field_ = 0, menu_switches_ = 0, menu_pics_ = 0, menu_shown_ = 0, menu_gs_shown_ = 0;
    Percentiles menu_rec_ms_;
    VkBuffer menu_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory menu_vb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *menu_vb_ptr_ = nullptr;
    VkDeviceSize menu_vb_cap_ = 0;
    // sides
    int sides_ = 1;                       // 0 black, 1 edge, 2 blur, 3 auto
    int sides_vk_ = 0x91;                 // Scroll Lock
    bool sides_key_down_ = false;
    double sides_busy_thr_ = 6.0, sides_dark_thr_ = 25.0;
    int sides_latch_n_ = 30;
    std::uint8_t side_thumb_[kTW * kTH * 4] = {};
    bool side_thumb_valid_ = false, side_blur_dirty_ = false;
    float side_col_[2][kBands][3] = {};
    bool side_init_ = false;
    int side_mode_ = 1, side_cand_ = 1, side_cand_n_ = 0;   // the latched resolved style for auto: 1 edge, 2 blur
    float side_busy_ = 0, side_max_ = 0;
    std::uint64_t side_updates_ = 0;
    VkImage blur_img_ = VK_NULL_HANDLE;
    VkDeviceMemory blur_mem_ = VK_NULL_HANDLE;
    VkImageView blur_view_ = VK_NULL_HANDLE;
    VkDescriptorSet blur_set_ = VK_NULL_HANDLE;
    VkBuffer blur_stage_ = VK_NULL_HANDLE, sides_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory blur_stage_mem_ = VK_NULL_HANDLE, sides_vb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *blur_stage_ptr_ = nullptr, *sides_vb_ptr_ = nullptr;
    bool blur_layout_ready_ = false;
    std::uint32_t sides_nv_edge_ = 0, sides_nv_blur_ = 0;
    std::vector<std::uint64_t> sides_cycle_at_;
    static const char *sides_name(int s) { return s == 0 ? "black" : s == 1 ? "edge" : s == 2 ? "blur" : "auto"; }

    void flat_menu_init() {
        const char *e = std::getenv("SKYO_FLAT_MENU3D");
        const bool want = !e || !(e[0] == '0' && !e[1]);
        if (flat_ && skyo::opt::pause_ours_on() && tile_extra_ && !pz_vb_) make_buffer(sizeof(Vertex) * 6, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, pz_vb_, pz_vb_mem_, reinterpret_cast<void **>(&pz_vb_ptr_));   // B78 (SKYO_PAUSE_OURS): the dim sprite's quad
        skyo::opt::g_menu_pic_required.store(flat_);   // B108: in flat the pad is taken on a menu screen only while our own menu picture (which carries the board) is shown
        menu3d_ = want && flat_ && hud_.on && !tile_img_.empty() && tile_fb_.size() == tile_img_.size() && tile_set_.size() == tile_img_.size();
        menu_good_n_ = std::max(1, static_cast<int>(env_num("SKYO_FLAT_MENU_GOOD", 3)));
        menu_otherfb_max_ = std::max(0, static_cast<int>(env_num("SKYO_FLAT_MENU_OTHERFB_MAX", 64)));
        menu_verbose_ = std::getenv("SKYO_FLAT_MENU_LOG") != nullptr;
        menu_dx_ = env_num("SKYO_FLAT_MENU_DX", 0.5);
        if (const char *s = env("SKYO_FLAT_SIDES")) {
            if (!std::strcmp(s, "black") || !std::strcmp(s, "0")) sides_ = 0;
            else if (!std::strcmp(s, "edge") || !std::strcmp(s, "1")) sides_ = 1;
            else if (!std::strcmp(s, "blur") || !std::strcmp(s, "2")) sides_ = 2;
            else sides_ = 3;   // (B63: unset = edge, the owner's pick; "auto" still gives 3)
        }
        sides_vk_ = static_cast<int>(env_num("SKYO_FLAT_SIDES_KEY", 0x91));
        sides_busy_thr_ = env_num("SKYO_FLAT_SIDES_BUSY", 6.0);
        sides_dark_thr_ = env_num("SKYO_FLAT_SIDES_DARK", 25.0);
        sides_latch_n_ = std::max(1, static_cast<int>(env_num("SKYO_FLAT_SIDES_LATCH", 30)));
        if (const char *c = env("SKYO_FLAT_SIDES_CYCLE_AT")) for (const char *q = c; *q;) { char *end = nullptr; const unsigned long long v = std::strtoull(q, &end, 10); if (end == q) break; sides_cycle_at_.push_back(v); q = end; while (*q == ',') ++q; }   // test only: the same function as the key, at these presents
        std::fprintf(stderr, "[skyo-pause] SKYO_PAUSE_UI_MAX=%zu (flat: most pause UI prims the pause rule accepts; 64 = as before B142; VR has its own SKYO_PAUSE_UI_MAX_VR)\n", skyo::opt::pause_ui_max());
        std::fprintf(stderr, "[skyo-pause] SKYO_PAUSE_OURS %s (flat: the game's pause in our look: the held flight frame, the pause UI on top; 0 = the game's boxed picture as before); extra tile picture %s\n", skyo::opt::pause_ours_on() ? "ON" : "off", tile_extra_ ? "yes" : "no");
        std::fprintf(stderr, "[skyo-flat] menus: SKYO_FLAT_MENU3D %s (%s), %d good fields before ours, shift %.2f game px | sides %s (key %s; SKYO_FLAT_SIDES=black|edge|blur|auto), auto thresholds busy %.1f dark %.0f latch %d\n",
                     menu3d_ ? "ON" : "off", want ? (menu3d_ ? "our menu picture, GS fallback per field" : "wanted but no tile pictures: off") : "SKYO_FLAT_MENU3D=0: the GS picture as before", menu_good_n_, menu_dx_, sides_name(sides_), sides_vk_ ? "Scroll Lock cycles" : "none",
                     sides_busy_thr_, sides_dark_thr_, sides_latch_n_);
    }

    void flat_sides_cycle(const char *how) {
        const int from = sides_;
        sides_ = (sides_ + 1) % 4;
        std::fprintf(stderr, "[skyo-flat] sides: %s: %s -> %s (present %llu)\n", how, sides_name(from), sides_name(sides_), static_cast<unsigned long long>(flat_presents_));
    }
    void flat_sides_poll() {
        if (sides_vk_) {
            const bool d = (GetAsyncKeyState(sides_vk_) & 0x8000) != 0;
            if (d && !sides_key_down_) flat_sides_cycle("key");
            sides_key_down_ = d;
        }
        if (!sides_cycle_at_.empty() && std::find(sides_cycle_at_.begin(), sides_cycle_at_.end(), flat_presents_) != sides_cycle_at_.end()) flat_sides_cycle("test switch SKYO_FLAT_SIDES_CYCLE_AT");
    }

    // ------------------------------------------------------------------------------------------------ menu: which source
    void flat_menu_log(const char *what, const char *why) {
        ++menu_switches_;
        std::fprintf(stderr, "[skyo-flat] menu source: %s (%s) | menu mesh field %llu, GS picture field %u, present %llu\n", what, why, static_cast<unsigned long long>(menu_cand_ ? menu_cand_->field : 0), pnr_tag_, static_cast<unsigned long long>(flat_presents_));
    }

    // the verdict on the newest menu mesh: 0 good, 1 bad (the GS picture), 2 empty (nothing to draw: the picture stays as it is)
    void flat_menu_judge() {
        const Mesh &m = *menu_cand_;
        int v = 0;
        char *r = menu_reason_;
        std::snprintf(r, sizeof menu_reason_, "good");
        if (m.st.hud_points > 4000 && !m.movie) v = 1, std::snprintf(r, sizeof menu_reason_, "movie: %u points in the field (limit 4000)", m.st.hud_points);
        else if (m.st.feedback) v = 1, std::snprintf(r, sizeof menu_reason_, "%u previous-frame prims", m.st.feedback);
        else if (m.st.hud_unsupported) v = 1, std::snprintf(r, sizeof menu_reason_, "%u unsupported prims", m.st.hud_unsupported);
        else if (m.st.hud_never) v = 1, std::snprintf(r, sizeof menu_reason_, "%u prims with a state we cannot draw", m.st.hud_never);
        else if (m.st.hud_other_fb > menu_otherfb_max_) v = 1, std::snprintf(r, sizeof menu_reason_, "%u prims on another buffer (limit %d)", m.st.hud_other_fb, menu_otherfb_max_);
        else if (!todo_.empty()) v = 1, std::snprintf(r, sizeof menu_reason_, "%zu textures still uploading", todo_.size());
        else {
            for (const auto *list : {&m.panel, &m.popup})
                for (const Draw &d : *list)
                    if (d.key.tme && !tex_have(d.key.tex)) { v = 1, std::snprintf(r, sizeof menu_reason_, "a texture of the picture is not uploaded"); break; }
        }
        if (v == 0 && (m.verts.empty() || (m.panel.empty() && m.popup.empty()))) v = 2, std::snprintf(r, sizeof menu_reason_, "empty field (no prims)");
        menu_verdict_ = v;
        menu_judged_ = m.field;
        if (menu_verbose_) {
            static char last[200] = "";
            char now[200];
            std::snprintf(now, sizeof now, "%d|%s|otherfb %u fb %u unsup %u never %u pts %u prims %u", v, r, m.st.hud_other_fb, m.st.feedback, m.st.hud_unsupported, m.st.hud_never, m.st.hud_points, m.st.hud_prims);
            if (std::strcmp(now, last)) { std::snprintf(last, sizeof last, "%s", now); std::fprintf(stderr, "[skyo-flat] menu verdict: field %llu: %d (%s) | other-buffer prims %u, previous-frame %u, unsupported %u, no-state %u, points %u, prims %u\n", static_cast<unsigned long long>(m.field), v, r, m.st.hud_other_fb, m.st.feedback, m.st.hud_unsupported, m.st.hud_never, m.st.hud_points, m.st.hud_prims); }
        }
        if (v == 1) menu_run_ = 0;
        else if (v == 0) ++menu_run_;
    }

    bool flat_menu_render() {   // our picture of menu_cand_ into the last tile picture; false = could not
        const auto t0 = Clock::now();
        const Mesh &m = *menu_cand_;
        const VkDeviceSize need = std::max<VkDeviceSize>(m.verts.size() * sizeof(Vertex), 4096);
        if (need > menu_vb_cap_) {
            vkDeviceWaitIdle(dev_);
            if (menu_vb_) vkDestroyBuffer(dev_, menu_vb_, nullptr), vkFreeMemory(dev_, menu_vb_mem_, nullptr);
            menu_vb_cap_ = std::max<VkDeviceSize>(need * 2, 1u << 20);
            make_buffer(menu_vb_cap_, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, menu_vb_, menu_vb_mem_, reinterpret_cast<void **>(&menu_vb_ptr_));
        }
        std::memcpy(menu_vb_ptr_, m.verts.data(), m.verts.size() * sizeof(Vertex));
        // record_panel draws mesh_ from vb_ into panel_fb_: swapped for the call, put back after (the flight's own mesh and buffer are untouched)
        std::shared_ptr<const Mesh> saved_mesh = mesh_;
        VkBuffer saved_vb = vb_;
        VkFramebuffer saved_fb = panel_fb_;
        const std::size_t k = tile_img_.size() - 1;
        mesh_ = menu_cand_, vb_ = menu_vb_, panel_fb_ = tile_fb_[k];
        const std::uint32_t miss0 = static_cast<std::uint32_t>(missing_tex_draws_);
        record_panel(false);
        mesh_ = saved_mesh, vb_ = saved_vb, panel_fb_ = saved_fb;
        if (tile_mips_ > 1) make_tile_mips(k);
        tiles_valid_ = false;
        flat_panel_field_ = ~0ull;   // the flight's own panel is drawn again when flight returns
        menu_have_pic_ = true, menu_pic_field_ = m.field, menu_movie_seq_ = m.movie ? movie_seq_ : ~0ull;
        ++menu_pics_;
        menu_rec_ms_.add(ms_between(t0, Clock::now()));
        if (static_cast<std::uint32_t>(missing_tex_draws_) != miss0) std::fprintf(stderr, "[skyo-flat] menu: field %llu drew %u prims with a missing texture (white)\n", static_cast<unsigned long long>(m.field), static_cast<std::uint32_t>(missing_tex_draws_) - miss0);
        return true;
    }

    // called once per present, after the gate decided. true = our menu picture is the one to show. gate_ours = the flight picture (or the held last flight picture) is shown: nothing to do then.
    bool flat_menu_step(bool gate_ours) {
        if (!menu3d_) return false;
        bool newfield = false;
        if (menu_cand_ && menu_newest_menu_) {
            if (menu_cand_->field != menu_judged_) { flat_menu_judge(); newfield = true; }
        } else {
            menu_verdict_ = 1, menu_run_ = 0, std::snprintf(menu_reason_, sizeof menu_reason_, "the newest mesh is not a menu field");
        }
        if (gate_ours) {
            if (menu_ours_) menu_ours_ = false, flat_menu_log("OURS -> flight picture", "flight is shown");
            return false;
        }
        if (menu_ours_) {
            if (menu_verdict_ == 1) { menu_ours_ = false; flat_menu_log("OURS -> GS picture", menu_reason_); return false; }
            if (menu_verdict_ == 0 && newfield && (!menu_cand_->movie || movie_seq_ != menu_movie_seq_)) flat_menu_render();   // B117: a movie picture is drawn again only when the movie texture has a new frame
            return menu_have_pic_;
        }
        if (menu_verdict_ == 0 && menu_run_ >= menu_good_n_ && flat_menu_render()) {
            char why[80];
            std::snprintf(why, sizeof why, "%d good fields in a row", menu_run_);
            menu_ours_ = true;
            flat_menu_log("GS -> OURS picture", why);
            return true;
        }
        return false;
    }

    // ------------------------------------------------------------------------------------------------ sides: the picture's own edge (from the GS picture: a 80 x 56 thumbnail, 4 x 4 samples per cell)
    void flat_sides_feed(const std::uint8_t *th) {   // th: kTW x kTH RGBA bytes (gamma coded)
        float raw[2][kBands][3] = {};
        float lum[2][kTH];
        float mx = 0;
        for (int s = 0; s < 2; ++s)
            for (int r = 0; r < kTH; ++r) {
                float c[3] = {};
                for (int x = 0; x < 2; ++x) {
                    const std::uint8_t *p = th + (static_cast<std::size_t>(r) * kTW + (s ? kTW - 2 + x : x)) * 4;
                    for (int ch = 0; ch < 3; ++ch) c[ch] += p[ch] * 0.5f;
                }
                lum[s][r] = 0.299f * c[0] + 0.587f * c[1] + 0.114f * c[2];
                const int b = r * kBands / kTH;
                for (int ch = 0; ch < 3; ++ch) raw[s][b][ch] += c[ch] * static_cast<float>(kBands) / kTH;
            }
        float grain = 0;
        for (int s = 0; s < 2; ++s) {
            float g = 0;
            for (int r = 0; r + 1 < kTH; ++r) g += std::fabs(lum[s][r + 1] - lum[s][r]);
            grain = std::max(grain, g / (kTH - 1));
            for (int b = 0; b < kBands; ++b) mx += (0.299f * raw[s][b][0] + 0.587f * raw[s][b][1] + 0.114f * raw[s][b][2]) / (2 * kBands);   // mx = the mean brightness of the edge bands (one bright title bar does not make a bright edge)
        }
        float jump = 0;
        if (side_init_) {
            for (int s = 0; s < 2; ++s) for (int b = 0; b < kBands; ++b) for (int ch = 0; ch < 3; ++ch) jump += std::fabs(raw[s][b][ch] - side_col_[s][b][ch]);
            jump /= 2 * kBands * 3;
        }
        const bool snap = !side_init_ || jump > 35.0f;   // a new screen: take its edge at once, otherwise smooth over time (no flicker, no streak that follows every frame)
        for (int s = 0; s < 2; ++s) for (int b = 0; b < kBands; ++b) for (int ch = 0; ch < 3; ++ch) side_col_[s][b][ch] = snap ? raw[s][b][ch] : side_col_[s][b][ch] + (raw[s][b][ch] - side_col_[s][b][ch]) * 0.18f;
        side_init_ = true;
        side_busy_ += (grain - side_busy_) * (snap ? 1.0f : 0.15f), side_max_ += (mx - side_max_) * (snap ? 1.0f : 0.15f);
        // auto: the edge style where the edge is dark (black stays black) or calm; the blur where the edge is busy like a photograph. Latched: it changes only after sides_latch_n_ updates in a row, or at a new screen.
        const int want = (side_max_ < sides_dark_thr_ || side_busy_ < sides_busy_thr_) ? 1 : 2;
        if (snap) { if (want != side_mode_) std::fprintf(stderr, "[skyo-flat] sides auto: new screen, %s (edge busy %.1f, mean edge brightness %.0f, present %llu)\n", want == 2 ? "blur" : "edge", side_busy_, side_max_, static_cast<unsigned long long>(flat_presents_)); side_mode_ = want, side_cand_n_ = 0; }
        else if (want != side_mode_) {
            if (want != side_cand_) side_cand_ = want, side_cand_n_ = 0;
            if (++side_cand_n_ >= sides_latch_n_) { side_mode_ = want, side_cand_n_ = 0; std::fprintf(stderr, "[skyo-flat] sides auto: %s after %d updates (edge busy %.1f, mean edge brightness %.0f, present %llu)\n", want == 2 ? "blur" : "edge", sides_latch_n_, side_busy_, side_max_, static_cast<unsigned long long>(flat_presents_)); }
        } else side_cand_n_ = 0;
        std::memcpy(side_thumb_, th, sizeof side_thumb_);
        side_thumb_valid_ = true, side_blur_dirty_ = true;
        ++side_updates_;
        if (side_updates_ % 300 == 1 && std::getenv("SKYO_FLAT_SIDES_LOG")) std::fprintf(stderr, "[skyo-flat] sides metrics: busy %.2f mean edge %.0f grain-now %.2f jump %.1f mode %s present %llu\n", side_busy_, side_max_, grain, jump, side_mode_ == 2 ? "blur" : "edge", static_cast<unsigned long long>(flat_presents_));
    }

    void flat_sides_from_pnr(const flat::Mailbox::View &v) {   // a new GS picture arrived
        if (sides_ == 0 || !v.w || !v.h) return;
        static std::uint8_t th[kTW * kTH * 4];
        const std::uint8_t *p = reinterpret_cast<const std::uint8_t *>(v.px);
        for (int cy = 0; cy < kTH; ++cy)
            for (int cx = 0; cx < kTW; ++cx) {
                const std::uint32_t x0 = static_cast<std::uint32_t>(static_cast<std::uint64_t>(cx) * v.w / kTW), x1 = std::max(x0 + 1, static_cast<std::uint32_t>(static_cast<std::uint64_t>(cx + 1) * v.w / kTW));
                const std::uint32_t y0 = static_cast<std::uint32_t>(static_cast<std::uint64_t>(cy) * v.h / kTH), y1 = std::max(y0 + 1, static_cast<std::uint32_t>(static_cast<std::uint64_t>(cy + 1) * v.h / kTH));
                const std::uint32_t sx = std::max(1u, (x1 - x0) / 4), sy = std::max(1u, (y1 - y0) / 4);
                std::uint32_t acc[3] = {}, n = 0;
                for (std::uint32_t y = y0; y < y1; y += sy)
                    for (std::uint32_t x = x0; x < x1; x += sx) {
                        const std::uint8_t *q = p + (static_cast<std::size_t>(y) * v.w + x) * 4;
                        acc[0] += q[0], acc[1] += q[1], acc[2] += q[2], ++n;
                    }
                std::uint8_t *o = th + (static_cast<std::size_t>(cy) * kTW + cx) * 4;
                o[0] = static_cast<std::uint8_t>(acc[0] / n), o[1] = static_cast<std::uint8_t>(acc[1] / n), o[2] = static_cast<std::uint8_t>(acc[2] / n), o[3] = 255;
            }
        flat_sides_feed(th);
    }

    // ------------------------------------------------------------------------------------------------ sides: drawing (left and right of the 4:3 box)
    int flat_sides_style() const { return sides_ == 3 ? side_mode_ : sides_; }   // 1 edge, 2 blur, 0 black
    bool flat_sides_on(const flat::Rect &box, int W) const { return sides_ != 0 && side_init_ && side_thumb_valid_ && box.x > 2 && box.x + box.w < W - 1; }

    // B61: the picture for the blur style: the 80 x 56 thumbnail blurred hard (3 box passes, radius 7 cells across, 3 rows down: letters and boxes of the menus are gone), except right at the picture's own
    // edge (the first cells of each side), where it takes the picture's edge column (lightly smoothed down the rows) so that the picture and its sides meet without a step.
    void flat_sides_blur(std::uint8_t *dst) const {
        static float a[kTH][kTW][3], b[kTH][kTW][3];
        for (int y = 0; y < kTH; ++y) for (int x = 0; x < kTW; ++x) for (int c = 0; c < 3; ++c) a[y][x][c] = side_thumb_[(static_cast<std::size_t>(y) * kTW + x) * 4 + c];
        auto pass = [&](bool horiz, int r) {
            const int n = horiz ? kTW : kTH, m = horiz ? kTH : kTW;
            for (int l = 0; l < m; ++l)
                for (int c = 0; c < 3; ++c) {
                    auto at = [&](int i) -> float & { i = std::max(0, std::min(n - 1, i)); return horiz ? a[l][i][c] : a[i][l][c]; };
                    float acc = 0;
                    for (int i = -r; i <= r; ++i) acc += at(i);
                    for (int i = 0; i < n; ++i) {
                        (horiz ? b[l][i][c] : b[i][l][c]) = acc / (2 * r + 1);
                        acc += at(i + r + 1) - at(i - r);
                    }
                }
            std::memcpy(a, b, sizeof a);
        };
        float edge[kTH][kTW][3];   // the sharp-ish edge: the thumbnail itself, smoothed 1 row each way
        for (int y = 0; y < kTH; ++y) for (int x = 0; x < kTW; ++x) for (int c = 0; c < 3; ++c) {
            const float v0 = side_thumb_[(static_cast<std::size_t>(std::max(0, y - 1)) * kTW + x) * 4 + c], v1 = side_thumb_[(static_cast<std::size_t>(y) * kTW + x) * 4 + c], v2 = side_thumb_[(static_cast<std::size_t>(std::min(kTH - 1, y + 1)) * kTW + x) * 4 + c];
            edge[y][x][c] = 0.25f * v0 + 0.5f * v1 + 0.25f * v2;
        }
        for (int k = 0; k < 3; ++k) pass(true, 7), pass(false, 3);
        for (int y = 0; y < kTH; ++y)
            for (int x = 0; x < kTW; ++x) {
                const float d = static_cast<float>(std::min(x, kTW - 1 - x)), t = std::min(1.0f, d / 5.0f), w = t * t * (3.0f - 2.0f * t);
                for (int c = 0; c < 3; ++c) dst[(static_cast<std::size_t>(y) * kTW + x) * 4 + c] = static_cast<std::uint8_t>(std::clamp(edge[y][x][c] * (1.0f - w) + a[y][x][c] * w + 0.5f, 0.0f, 255.0f));
                dst[(static_cast<std::size_t>(y) * kTW + x) * 4 + 3] = 255;
            }
    }

    void flat_sides_prepare() {   // outside any render pass: the buffers, the blur picture's upload
        if (!sides_vb_) make_buffer(sizeof(Vertex) * 1024, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, sides_vb_, sides_vb_mem_, reinterpret_cast<void **>(&sides_vb_ptr_));
        if (!blur_img_) {
            make_image(kTW, kTH, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT, blur_img_, blur_mem_, blur_view_);
            make_buffer(kTW * kTH * 4, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, blur_stage_, blur_stage_mem_, reinterpret_cast<void **>(&blur_stage_ptr_));
            blur_set_ = alloc_tex_set();
            VkDescriptorImageInfo di{VK_NULL_HANDLE, blur_view_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = blur_set_, w.descriptorCount = 1, w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, w.pImageInfo = &di;
            vkUpdateDescriptorSets(dev_, 1, &w, 0, nullptr);
        }
        if (side_blur_dirty_ && flat_sides_style() == 2) {
            flat_sides_blur(blur_stage_ptr_);
            flat_barrier(blur_img_, blur_layout_ready_ ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, blur_layout_ready_ ? VK_ACCESS_SHADER_READ_BIT : 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                         blur_layout_ready_ ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
            VkBufferImageCopy rg{};
            rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {kTW, kTH, 1};
            vkCmdCopyBufferToImage(cmd_, blur_stage_, blur_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
            flat_barrier(blur_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
            blur_layout_ready_ = true, side_blur_dirty_ = false;
        }
    }

    // vertices of the side areas (NDC), edge style: bands of the edge colour, fading to black outwards; blur style: the mirrored thumbnail (bilinear = soft), dark, brighter at the picture's edge.
    // Returns the vertex counts in sides_nv_edge_ / sides_nv_blur_ (edge first, then blur, in sides_vb_).
    void flat_sides_build(const flat::Rect &box, int W, int H) {
        Vertex *o = reinterpret_cast<Vertex *>(sides_vb_ptr_);
        std::uint32_t n = 0;
        auto ndc_x = [&](float x) { return 2.0f * x / static_cast<float>(W) - 1.0f; };
        auto ndc_y = [&](float y) { return 2.0f * y / static_cast<float>(H) - 1.0f; };
        auto quad = [&](float xa, float ya, std::uint32_t ca, float ua, float va, float xb, float yb, std::uint32_t cb, float ub, float vb, float xc, float yc, std::uint32_t cc, float uc, float vc, float xd, float yd, std::uint32_t cd, float ud, float vd) {
            const Vertex a{ndc_x(xa), ndc_y(ya), 0, ua, va, ca, 1.0f}, b{ndc_x(xb), ndc_y(yb), 0, ub, vb, cb, 1.0f}, c{ndc_x(xc), ndc_y(yc), 0, uc, vc, cc, 1.0f}, d{ndc_x(xd), ndc_y(yd), 0, ud, vd, cd, 1.0f};
            const Vertex t[6] = {a, b, c, b, d, c};
            for (const Vertex &v : t) if (n < 1024) o[n++] = v;
        };
        auto pack = [](float r, float g, float b) { auto cl = [](float x) { return static_cast<std::uint32_t>(std::clamp(x + 0.5f, 0.0f, 255.0f)); }; return cl(r) | cl(g) << 8 | cl(b) << 16 | 128u << 24; };
        const float bx0 = static_cast<float>(box.x), bx1 = static_cast<float>(box.x + box.w), Wf = static_cast<float>(W), Hf = static_cast<float>(H), top = static_cast<float>(box.y), bh = static_cast<float>(box.h);
        const float fade[3] = {1.0f, 0.55f, 0.0f};
        for (int s = 0; s < 2; ++s) {
            const float xin = s ? bx1 - 2.0f : bx0 + 2.0f, xout = s ? Wf : 0.0f;   // B61: 2 px under the picture's edge (the half-pixel shift of our picture left a dark seam column)
            const float xs[3] = {xin, xin + (xout - xin) * 0.5f, xout};
            for (int j = 0; j < kBands; ++j) {   // edge: band j between the rows j and j+1; the colours sit on the rows (the mean of the two bands around) so that the bands blend into each other
                float c0[3], c1[3];
                for (int ch = 0; ch < 3; ++ch) {
                    c0[ch] = j == 0 ? side_col_[s][0][ch] : 0.5f * (side_col_[s][j - 1][ch] + side_col_[s][j][ch]);
                    c1[ch] = j == kBands - 1 ? side_col_[s][kBands - 1][ch] : 0.5f * (side_col_[s][j][ch] + side_col_[s][j + 1][ch]);
                }
                const float y0 = top + bh * static_cast<float>(j) / kBands, y1 = top + bh * static_cast<float>(j + 1) / kBands;
                for (int k = 0; k < 2; ++k)
                    quad(xs[k], y0, pack(c0[0] * fade[k], c0[1] * fade[k], c0[2] * fade[k]), 0, 0, xs[k + 1], y0, pack(c0[0] * fade[k + 1], c0[1] * fade[k + 1], c0[2] * fade[k + 1]), 0, 0,
                         xs[k], y1, pack(c1[0] * fade[k], c1[1] * fade[k], c1[2] * fade[k]), 0, 0, xs[k + 1], y1, pack(c1[0] * fade[k + 1], c1[1] * fade[k + 1], c1[2] * fade[k + 1]), 0, 0);
            }
        }
        sides_nv_edge_ = n;
        const float kb[3] = {1.0f, 0.55f, 0.32f};
        for (int s = 0; s < 2; ++s) {
            const float xin = s ? bx1 - 2.0f : bx0 + 2.0f, xout = s ? Wf : 0.0f;   // B61: 2 px under the picture's edge (the half-pixel shift of our picture left a dark seam column)
            const float xs[3] = {xin, xin + (xout - xin) * 0.25f, xout};
            float us[3];
            for (int i = 0; i < 3; ++i) us[i] = s ? 1.0f - (xs[i] - bx1) / static_cast<float>(box.w) : (bx0 - xs[i]) / static_cast<float>(box.w);   // mirrored: u runs back into the picture
            for (int k = 0; k < 2; ++k) {
                const std::uint32_t ca = pack(128 * kb[k], 128 * kb[k], 128 * kb[k]), cb = pack(128 * kb[k + 1], 128 * kb[k + 1], 128 * kb[k + 1]);
                quad(xs[k], top, ca, us[k], 0.0f, xs[k + 1], top, cb, us[k + 1], 0.0f, xs[k], top + bh, ca, us[k], 1.0f, xs[k + 1], top + bh, cb, us[k + 1], 1.0f);
            }
        }
        sides_nv_blur_ = n - sides_nv_edge_;
    }

    // inside the render pass of the flat target (cleared black): the side areas
    void flat_sides_record(const flat::Rect &box, int W, int H) {
        const int st = flat_sides_style();
        if (!flat_sides_on(box, W) || st == 0) return;
        flat_sides_build(box, W, H);
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &sides_vb_, &zero);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        PushConstants pc{};
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[2] = 2.0f;
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5));
        if (st == 1) {
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &white_.set, 0, nullptr);
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, sides_nv_edge_, 1, 0, 0);
        } else if (blur_layout_ready_) {
            pc.p[0] = 1u;   // TME, modulate: vertex colour 128 = the texture as it is
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &blur_set_, 0, nullptr);
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, sides_nv_blur_, 1, sides_nv_edge_, 0);
        }
    }

    // the target pass of a non-flight present: the sides, and our menu picture in the box when menu_show. Ends with the target in TRANSFER_SRC layout, blitted to the swapchain image.
    void flat_record_menu_target(bool menu_show, std::uint32_t sw_idx) {
        const int W = static_cast<int>(eyes_[0].w), H = static_cast<int>(eyes_[0].h);
        const flat::Rect box = flat::fit_rect(W, H, 4.0 / 3.0);
        flat_sides_prepare();
        ovl_prepare();   // B69: the PC OPTIONS bitmap
        spd_prepare();   // B112 SKYO_SPEEDRUN_HUD
        VkClearValue cv[2] = {};
        cv[0].color = {{0.0f, 0.0f, 0.0f, 1.0f}};
        cv[1].depthStencil = {0.0f, 0};
        VkRenderPassBeginInfo bi{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
        bi.renderPass = rp_, bi.framebuffer = eyes_[0].fbs[0], bi.renderArea.extent = {eyes_[0].w, eyes_[0].h}, bi.clearValueCount = 2, bi.pClearValues = cv;
        vkCmdBeginRenderPass(cmd_, &bi, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport vp{0, 0, float(eyes_[0].w), float(eyes_[0].h), 0, 1};
        const VkRect2D sc{{0, 0}, {eyes_[0].w, eyes_[0].h}};
        vkCmdSetViewport(cmd_, 0, 1, &vp);
        vkCmdSetScissor(cmd_, 0, 1, &sc);
        flat_sides_record(box, W, H);
        if (menu_show) {
            const VkDeviceSize zero = 0;
            vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
            vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u << 10));
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &tile_set_.back(), 0, nullptr);
            vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
            PushConstants pc{};
            pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
            const float cx = static_cast<float>(box.x) + 0.5f * static_cast<float>(box.w) + static_cast<float>(menu_dx_ / 640.0 * box.w);
            flat_quad_vp(cx, static_cast<float>(box.y) + 0.5f * static_cast<float>(box.h), static_cast<float>(box.w), static_cast<float>(box.h), pc.vp);
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, 6, 1, 3, 0);
            ovl_record_box(box);   // B69: the PC OPTIONS menu board (the hint is in the menu picture itself)
            spd_record_flat();   // B112 SKYO_SPEEDRUN_HUD: the timer over our menu picture (the game's own picture, blitted after this pass, has none)
        }
        vkCmdEndRenderPass(cmd_);
        flat_barrier(eyes_[0].images[0], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                     VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        flat_barrier(sc_img_[sw_idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
        const flat::Rect full{0, 0, static_cast<int>(sc_ext_.width), static_cast<int>(sc_ext_.height)};
        flat_blit(eyes_[0].images[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, eyes_[0].w, eyes_[0].h, sc_img_[sw_idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, full);
        if (!menu_show && pnr_have_ && pnr_layout_ready_) {   // the GS picture over the (black) box
            VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
            mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
            flat_blit(pnr_img_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pnr_w_, pnr_h_, sc_img_[sw_idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, flat::fit_rect(full.w, full.h, 4.0 / 3.0));
        }
    }

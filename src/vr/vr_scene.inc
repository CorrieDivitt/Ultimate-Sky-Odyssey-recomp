// Sky Odyssey B131 (VR only): two scenes where the game's own camera moves in a way that is uncomfortable in a headset. This file is #included INSIDE class Renderer (vr_render.cpp).
//
// 1. SKYO_VR_MAPPIECE_VIEW (default 1; 0 = B130): the Labyrinth map-piece scene (B133, owner decision 2026-12-22: the scene is a mid-mission event, NOT a stage clear: no fade on a plain clear any more). Signal: the stage's piece
//    state word 0x284104 == 4 together with the scene object pointer 0x2833F0 != 0 (start) until the pointer is 0 or the state is 5 (end). During the scene: whenever the game camera moves fast (eye position or orientation change per
//    field above SKYO_VR_MAPPIECE_DPOS m / SKYO_VR_MAPPIECE_DANG deg) the eyes fade to black (0.2 s) and fade back in (0.4 s) once the camera has been slow for SC_STABLE_FIELDS fields; black never lasts longer than
//    SKYO_VR_MAPPIECE_CAP_S (5) seconds at a time (then it fades in and does not go black again until the camera has been slow once). HUD / dash hidden while (fading to) black, cockpit hidden for the whole scene;
//    the head steering is not added to the game's camera in the scene (SKYO_VR_MAPPIECE_NOSTEER, default 1); a full-screen layer (the parchment) is the x1.6 seat-locked quad. SKYO_VR_MAPPIECE_LOG (default 1: a line per 6 fields, 2 = every field).
// 2. SKYO_VR_CRASH_VIEW (default 2; 0 = B130, 1 = fade, 2 = still view): the aircraft is down (word 0x3766D0 != 0, in flight). The game's crash camera snaps and then rises and orbits the wreck (docs\VR_SCENES.md).
//    Both modes hide the cockpit, dash and virtual stick. Mode 1: fade to black in 0.3 s, back in at the fail screen. Mode 2: the camera's whole POSE is frozen at the crash moment (B133: rotation as in B131, and the eye position too):
//    the world is turned by D = the rotation from this field's un-steered game camera to the frozen one and moved by the eye's displacement (in the frozen camera's frame), and the head steering is turned by D^T so that the game
//    keeps drawing what we look at (SKYO_VR_CRASH_FREEZE_POS=0 = the B131 behaviour: only the rotation frozen). At the end (fail screen / flight ends / crash word cleared) a short fade hides the change back to the game's own camera.
// Both only in VR (not the flat build). All state is read at the display frame (scene_update) from the newest mesh and the bridge's state words (skyo::opt::g_state_*).
    static bool sc_env_on(const char *n, bool def) { const char *v = std::getenv(n); return v && *v ? !(v[0] == '0' && !v[1]) : def; }
    static int sc_env_int(const char *n, int def) { const char *v = std::getenv(n); return v && *v ? std::atoi(v) : def; }
    static double sc_env_num(const char *n, double def) { const char *v = std::getenv(n); return v && *v ? std::atof(v) : def; }
    bool sc_on_ = false, sc_cfg_ = false, sc_mp_on_ = false, sc_mp_log_ = true, sc_cv_log_ = true;
    int sc_cv_mode_ = 0;
    static constexpr int SC_STABLE_FIELDS = 10;
    // map-piece scene (B133)
    int sc_mp_state_ = 0;                 // 0 idle, 1 the scene runs
    double sc_mp_level_ = 0.0;            // 0 = clear, 1 = black
    bool sc_mp_black_ = false, sc_mp_capped_ = false, sc_mp_nosteer_ = true, sc_mp_fclock_ = false, sc_cv_freeze_pos_ = true;
    int sc_mp_logv_ = 1, sc_mp_slow_ = 0, sc_mp_log_n_ = 0, sc_mp_fadeouts_ = 0;
    double sc_mp_dpos_th_ = 6.0, sc_mp_dang_th_ = 2.0, sc_mp_cap_s_ = 5.0, sc_mp_black_s_ = 0.0, sc_mp_black_total_s_ = 0.0, sc_mp_t_ = 0.0;
    Clock::time_point sc_mp_t0_{};
    std::uint64_t sc_mp_start_field_ = 0, sc_mp_dt_field_ = ~0ull;
    // crash view
    int sc_cv_state_ = 0;                 // 0 idle, 1 crashed (black in mode 1 / still in mode 2), 2 closing (mode 2: fading out before the game's camera comes back), 3 fading in
    double sc_cv_level_ = 0.0;
    bool sc_cv_still_ = false, sc_cv_m0_ok_ = false;
    float sc_cv_m0_[9] = {};
    double sc_cv_e0_[3] = {};   // B133: the eye of the frozen frame (far_eye, game units)
    float sc_still_t_[3] = {};  // B133: the eye displacement since the frozen frame, in the anchor axes, metres (0 when not frozen)
    std::uint64_t sc_cv_start_field_ = 0, sc_cv_crash_field_ = 0;
    Clock::time_point sc_cv_t0_{};
    float sc_still_d_[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, sc_still_dt_[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // D and D^T (anchor axes, row-major); identity when not frozen
    // camera motion between two consecutive fields
    std::uint64_t sc_cam_field_ = ~0ull;
    double sc_cam_eye_[3] = {};
    float sc_cam_m_[9] = {};
    bool sc_cam_ok_ = false;
    double sc_cam_dpos_ = 0.0, sc_cam_dang_ = 0.0;   // metres, degrees between the last two fields
    Clock::time_point sc_tp_{};
    bool sc_have_tp_ = false;
    VkBuffer sc_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory sc_vb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *sc_vb_ptr_ = nullptr;

    void sc_config() {
        if (sc_cfg_) return;
        sc_cfg_ = true;
        sc_on_ = !flat_;
        sc_mp_on_ = sc_env_on("SKYO_VR_MAPPIECE_VIEW", true);
        sc_mp_logv_ = sc_env_int("SKYO_VR_MAPPIECE_LOG", 1), sc_mp_log_ = sc_mp_logv_ != 0;
        sc_cv_log_ = sc_env_on("SKYO_VR_CRASH_LOG", true);
        sc_mp_dpos_th_ = sc_env_num("SKYO_VR_MAPPIECE_DPOS", 6.0), sc_mp_dang_th_ = sc_env_num("SKYO_VR_MAPPIECE_DANG", 2.0), sc_mp_cap_s_ = std::fmax(1.0, sc_env_num("SKYO_VR_MAPPIECE_CAP_S", 5.0));
        sc_mp_nosteer_ = sc_env_on("SKYO_VR_MAPPIECE_NOSTEER", true), sc_mp_fclock_ = sc_env_on("SKYO_VR_MAPPIECE_FIELD_CLOCK", false), sc_cv_freeze_pos_ = sc_env_on("SKYO_VR_CRASH_FREEZE_POS", true);
        const int m = sc_env_int("SKYO_VR_CRASH_VIEW", 2);
        sc_cv_mode_ = m < 0 ? 0 : m > 2 ? 2 : m;
        std::fprintf(stderr, "[skyo-scene] SKYO_VR_MAPPIECE_VIEW=%d (VR only: the map-piece scene, state word 0x284104 == 4 and object 0x2833F0 != 0: black (0.2 s out, 0.4 s in after %d slow fields) while the game camera moves faster than %.2f m or %.2f deg per field (SKYO_VR_MAPPIECE_DPOS / _DANG), at most %.1f s at a time (SKYO_VR_MAPPIECE_CAP_S); HUD hidden while black, cockpit for the scene; head steering %s (SKYO_VR_MAPPIECE_NOSTEER); the layer as a x1.6 seat-locked quad; 0 = B130) | SKYO_VR_CRASH_VIEW=%d (%s; 0 = B130, 1 = fade, 2 = still view) SKYO_VR_CRASH_FREEZE_POS=%d | logs SKYO_VR_MAPPIECE_LOG=%d SKYO_VR_CRASH_LOG=%d%s\n",
                     sc_mp_on_ ? 1 : 0, SC_STABLE_FIELDS, sc_mp_dpos_th_, sc_mp_dang_th_, sc_mp_cap_s_, sc_mp_nosteer_ ? "not added" : "added as always", sc_cv_mode_, sc_cv_mode_ == 2 ? "still view: the camera's pose frozen at the crash, cockpit hidden" : sc_cv_mode_ == 1 ? "fade to black at the crash, cockpit hidden" : "off", sc_cv_freeze_pos_ ? 1 : 0, sc_mp_logv_, sc_cv_log_ ? 1 : 0, sc_on_ ? "" : " | flat build: both off");
    }
    static void sc_ramp(double &v, double target, double rate, double dt) {
        if (v < target) v = std::fmin(target, v + rate * dt);
        else if (v > target) v = std::fmax(target, v - rate * dt);
    }
    bool sc_mp_hide_hud() const { return sc_mp_state_ != 0 && (sc_mp_black_ || sc_mp_level_ > 0.01); }   // B133: only while (fading to) black: the subtitle and the parchment are HUD prims
    bool sc_mp_big() const { return sc_mp_state_ != 0 && fullscreen_now(); }
    bool sc_hide_hud() const { return sc_on_ && (sc_mp_hide_hud() || (sc_cv_mode_ == 1 && sc_cv_state_ == 1)); }
    bool sc_hide_cockpit() const { return sc_on_ && (sc_mp_state_ != 0 || sc_cv_state_ == 1 || sc_cv_state_ == 2); }
    float sc_panel_k() const { return sc_on_ && sc_mp_big() ? 1.6f : 1.0f; }
    double sc_fade() const { return sc_on_ ? std::fmax(sc_mp_level_, sc_cv_level_) : 0.0; }
    // the game's own camera orientation (un-steered view, row vectors) of the mesh; false when the mesh has none
    static bool sc_mesh_m3(const Mesh &m, float *o) {
        if (!m.steer_valid) return false;
        for (int r = 0; r < 3; ++r) for (int k = 0; k < 3; ++k) o[r * 3 + k] = m.view_pre[r * 4 + k];
        for (int i = 0; i < 9; ++i) if (!std::isfinite(o[i])) return false;
        return true;
    }
    void sc_cam_track() {
        sc_cam_dpos_ = sc_cam_dang_ = 1e9;
        float m[9];
        if (!mesh_ || !mesh_->far_valid || !sc_mesh_m3(*mesh_, m)) { sc_cam_ok_ = false; return; }
        if (sc_cam_ok_) {
            double d2 = 0;
            for (int i = 0; i < 3; ++i) d2 += (mesh_->far_eye[i] - sc_cam_eye_[i]) * (mesh_->far_eye[i] - sc_cam_eye_[i]);
            double tr = 0;
            for (int i = 0; i < 9; ++i) tr += static_cast<double>(m[i]) * sc_cam_m_[i];
            const double c = std::fmax(-1.0, std::fmin(1.0, (tr - 1.0) * 0.5));
            sc_cam_dpos_ = std::sqrt(d2), sc_cam_dang_ = std::acos(c) * 57.29578;
        }
        for (int i = 0; i < 3; ++i) sc_cam_eye_[i] = mesh_->far_eye[i];
        std::memcpy(sc_cam_m_, m, sizeof m);
        sc_cam_ok_ = true;
    }
    // D for the frozen crash view: D = P * (M0^T * Mn) * P (P = diag(1, -1, -1)): the rotation from the un-steered camera frame of the shown field to the frozen one (anchor axes = OpenXR axes, column vectors)
    void sc_still_update() {
        float mn[9];
        const bool ok = sc_cv_still_ && sc_cv_m0_ok_ && mesh_ && !stale_ && sc_mesh_m3(*mesh_, mn);
        if (!ok) {
            if (!sc_cv_still_) { static const float id[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}; std::memcpy(sc_still_d_, id, sizeof id), std::memcpy(sc_still_dt_, id, sizeof id); sc_still_t_[0] = sc_still_t_[1] = sc_still_t_[2] = 0.0f; }
            return;   // (frozen but this mesh has no camera: the last D stays)
        }
        R3 a{}, b{};
        std::memcpy(a.m, sc_cv_m0_, sizeof a.m), std::memcpy(b.m, mn, sizeof b.m);
        R3 d = r3_mul(r3_transpose(a), b);
        const float p[3] = {1, -1, -1};
        for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) d.m[i * 3 + j] *= p[i] * p[j];
        std::memcpy(sc_still_d_, d.m, sizeof d.m);
        const R3 dt = r3_transpose(d);
        std::memcpy(sc_still_dt_, dt.m, sizeof dt.m);
        sc_still_t_[0] = sc_still_t_[1] = sc_still_t_[2] = 0.0f;
        if (sc_cv_freeze_pos_ && mesh_->far_valid) {   // B133: the eye's displacement since the frozen frame, as the game camera 0 sees it: t = P * M0^T * (eye_n - eye_0), game units -> metres
            double diff[3];
            for (int i = 0; i < 3; ++i) diff[i] = mesh_->far_eye[i] - sc_cv_e0_[i];
            const double sc = std::fmax(1.0, static_cast<double>(world_scale()));
            double tg[3];
            for (int i = 0; i < 3; ++i) tg[i] = static_cast<double>(sc_cv_m0_[0 * 3 + i]) * diff[0] + static_cast<double>(sc_cv_m0_[1 * 3 + i]) * diff[1] + static_cast<double>(sc_cv_m0_[2 * 3 + i]) * diff[2];
            sc_still_t_[0] = static_cast<float>(tg[0] * sc), sc_still_t_[1] = static_cast<float>(-tg[1] * sc), sc_still_t_[2] = static_cast<float>(-tg[2] * sc);
            bool fin = true;
            for (int i = 0; i < 3; ++i) fin = fin && std::isfinite(sc_still_t_[i]);
            if (!fin) sc_still_t_[0] = sc_still_t_[1] = sc_still_t_[2] = 0.0f;
        }
    }
    // once per display frame, after update_stale
    void scene_update() {
        sc_config();
        const auto now = Clock::now();
        double dt = sc_have_tp_ ? ms_between(sc_tp_, now) / 1000.0 : 0.0;
        sc_tp_ = now, sc_have_tp_ = true;
        dt = std::fmax(0.0, std::fmin(0.1, dt));
        if (!sc_on_ || !(sc_mp_on_ || sc_cv_mode_ > 0)) return;
        const bool flight = mesh_ && mesh_->flight && !stale_;
        const std::uint32_t clr = skyo::opt::g_state_clr.load(std::memory_order_relaxed), crash = skyo::opt::g_state_crash.load(std::memory_order_relaxed), gm = skyo::opt::g_gmode.load(std::memory_order_relaxed);
        const std::uint64_t clr_f = skyo::opt::g_state_clear_field.load(std::memory_order_relaxed), crash_f = skyo::opt::g_state_crash_field.load(std::memory_order_relaxed);
        const bool new_field = mesh_ && mesh_->field != sc_cam_field_;
        if (new_field) sc_cam_track(), sc_cam_field_ = mesh_->field;
        // ---- the map-piece scene (B133)
        if (sc_mp_on_) {
            const std::uint32_t mpw = skyo::opt::g_state_mp.load(std::memory_order_relaxed), mpo = skyo::opt::g_state_mpobj.load(std::memory_order_relaxed);
            double sdt = dt;
            if (sc_mp_fclock_) {   // test only: the ramps and the cap run on the game's fields (60 per second), so a faster-than-real-time offscreen replay shows the same fades
                sdt = (mesh_ && sc_mp_dt_field_ != ~0ull && mesh_->field > sc_mp_dt_field_) ? std::fmin(0.1, static_cast<double>(mesh_->field - sc_mp_dt_field_) / 60.0) : 0.0;
                if (mesh_) sc_mp_dt_field_ = mesh_->field;
            }
            if (sc_mp_state_ == 0) {
                if (flight && mpw == 4 && mpo != 0 && sc_cv_state_ == 0) {
                    sc_mp_state_ = 1, sc_mp_t0_ = now, sc_mp_t_ = 0.0, sc_mp_slow_ = SC_STABLE_FIELDS, sc_mp_black_ = false, sc_mp_capped_ = false, sc_mp_black_s_ = sc_mp_black_total_s_ = 0.0, sc_mp_fadeouts_ = 0, sc_mp_start_field_ = mesh_->field;
                    std::fprintf(stderr, "[skyo-scene] MAPPIECE start: field %llu, piece state %u, scene object 0x%08X: HUD / cockpit hidden while black, cockpit hidden for the scene, head steering %s (SKYO_VR_MAPPIECE_VIEW=0 = off)\n", static_cast<unsigned long long>(mesh_->field), mpw, mpo, sc_mp_nosteer_ ? "not added" : "added");
                }
            } else {
                sc_mp_t_ += sdt;
                const char *why = nullptr;
                if (!flight) why = "flight ended";
                else if (mpo == 0) why = "scene object gone";
                else if (mpw != 4) why = "piece state changed";
                else if (sc_mp_t_ > 120.0) why = "120 s limit";
                if (why) {
                    std::fprintf(stderr, "[skyo-scene] MAPPIECE end: %s at field %llu (%.1f s, %d fade-outs, %.1f s black): normal view back\n", why, mesh_ ? static_cast<unsigned long long>(mesh_->field) : 0ull, sc_mp_t_, sc_mp_fadeouts_, sc_mp_black_total_s_);
                    sc_mp_state_ = 0, sc_mp_black_ = false;
                } else {
                    bool fast = false, measured = false;
                    if (new_field && sc_cam_dpos_ < 1e8) {
                        measured = true;
                        fast = sc_cam_dpos_ > sc_mp_dpos_th_ || sc_cam_dang_ > sc_mp_dang_th_;
                        if (fast) sc_mp_slow_ = 0; else ++sc_mp_slow_;
                    }
                    if (measured && sc_mp_slow_ >= SC_STABLE_FIELDS) sc_mp_capped_ = false;
                    if (!sc_mp_black_) {
                        if (measured && fast && !sc_mp_capped_) {
                            sc_mp_black_ = true, sc_mp_black_s_ = 0.0, ++sc_mp_fadeouts_;
                            std::fprintf(stderr, "[skyo-scene] MAPPIECE fade out: field %llu, %.1f s into the scene: the game camera moves fast (%.3f m, %.3f deg per field; limits %.2f / %.2f)\n", static_cast<unsigned long long>(mesh_->field), sc_mp_t_, sc_cam_dpos_, sc_cam_dang_, sc_mp_dpos_th_, sc_mp_dang_th_);
                        }
                    } else {
                        sc_mp_black_s_ += sdt, sc_mp_black_total_s_ += sdt;
                        const char *why_in = nullptr;
                        if (sc_mp_slow_ >= SC_STABLE_FIELDS) why_in = "the game camera has been slow for 10 fields";
                        else if (sc_mp_black_s_ >= sc_mp_cap_s_) why_in = "the black reached its cap", sc_mp_capped_ = true;
                        if (why_in) {
                            sc_mp_black_ = false;
                            std::fprintf(stderr, "[skyo-scene] MAPPIECE fade in: field %llu, %.1f s into the scene, black for %.1f s: %s (full-screen prims %u)\n", mesh_ ? static_cast<unsigned long long>(mesh_->field) : 0ull, sc_mp_t_, sc_mp_black_s_, why_in, mesh_ ? mesh_->st.fullscreen_prims : 0u);
                        }
                    }
                    if (sc_mp_log_ && new_field && (sc_mp_logv_ >= 2 || mesh_->field % 6 == 0))
                        std::fprintf(stderr, "[skyo-scene] map f%llu eye %.2f %.2f %.2f dpos %.3f dang %.3f slow %d black %d%s fade %.2f fs %u mode %u\n", static_cast<unsigned long long>(mesh_->field), mesh_->far_eye[0], mesh_->far_eye[1], mesh_->far_eye[2],
                                     sc_cam_dpos_ > 1e8 ? -1.0 : sc_cam_dpos_, sc_cam_dang_ > 1e8 ? -1.0 : sc_cam_dang_, sc_mp_slow_, sc_mp_black_ ? 1 : 0, sc_mp_capped_ ? " capped" : "", sc_mp_level_, mesh_->st.fullscreen_prims, mesh_->mode_valid ? mesh_->mode : 99u);
                }
            }
            if (sc_mp_state_ != 0) sc_ramp(sc_mp_level_, sc_mp_black_ ? 1.0 : 0.0, sc_mp_black_ ? 5.0 : 2.5, sdt);
            else sc_ramp(sc_mp_level_, 0.0, 8.0, sdt > 0.0 ? sdt : dt);
            skyo::opt::g_scene_nosteer.store(sc_mp_nosteer_ && sc_mp_state_ != 0, std::memory_order_relaxed);
        }
        // ---- the crash view
        if (sc_cv_mode_ > 0) {
            const bool down = flight && crash != 0;
            const bool failed = (clr & 0x20000000u) != 0;
            if (sc_cv_state_ == 0 || sc_cv_state_ == 3) {
                if (down && !failed && sc_mp_state_ == 0) {
                    sc_cv_state_ = 1, sc_cv_t0_ = now, sc_cv_start_field_ = mesh_->field, sc_cv_crash_field_ = crash_f, sc_cv_m0_ok_ = false, sc_cv_still_ = sc_cv_mode_ == 2;
                    std::fprintf(stderr, "[skyo-scene] CRASH start: field %llu (crash word 0x%X set at game field %llu), mode %d (%s): cockpit / dash / stick hidden\n", static_cast<unsigned long long>(mesh_->field), crash, static_cast<unsigned long long>(crash_f), sc_cv_mode_, sc_cv_mode_ == 2 ? "still view" : "fade");
                }
            }
            if (sc_cv_state_ == 1) {
                if (sc_cv_mode_ == 2 && sc_cv_still_ && !sc_cv_m0_ok_ && flight && mesh_->field >= sc_cv_crash_field_ + 2) {   // the first camera after the game's snap to the crash camera
                    sc_cv_m0_ok_ = sc_mesh_m3(*mesh_, sc_cv_m0_) && (mesh_->far_valid || !sc_cv_freeze_pos_);
                    if (sc_cv_m0_ok_) for (int i = 0; i < 3; ++i) sc_cv_e0_[i] = mesh_->far_eye[i];
                    if (sc_cv_m0_ok_) std::fprintf(stderr, "[skyo-scene] CRASH still view: pose frozen at field %llu (the game's crash camera at the crash + 2 fields), eye %.2f %.2f %.2f, position %s\n", static_cast<unsigned long long>(mesh_->field), mesh_->far_eye[0], mesh_->far_eye[1], mesh_->far_eye[2], sc_cv_freeze_pos_ ? "frozen too (SKYO_VR_CRASH_FREEZE_POS=0 = rotation only)" : "follows the game camera");
                }
                if (sc_cv_mode_ == 1) sc_ramp(sc_cv_level_, 1.0, 1.0 / 0.3, dt);
                else if (!sc_cv_m0_ok_) {   // mode 2: black for the few fields until the frozen frame is known (the game's snap to the crash camera is not shown), then a quick fade in; no frame after 1 s: no freeze, back to the game's camera
                    sc_cv_level_ = 1.0;
                    if (ms_between(sc_cv_t0_, now) > 1000.0) { sc_cv_still_ = false; sc_cv_level_ = 0.0; std::fprintf(stderr, "[skyo-scene] CRASH still view: no camera frame within 1 s: not frozen (the game's camera)\n"); }
                } else sc_ramp(sc_cv_level_, 0.0, 1.0 / 0.25, dt);
                const char *why = !flight ? "flight ended" : failed ? "fail screen" : crash == 0 ? "crash word cleared" : nullptr;
                if (why) {
                    std::fprintf(stderr, "[skyo-scene] CRASH end: %s at field %llu (%.1f s since the crash): %s\n", why, mesh_ ? static_cast<unsigned long long>(mesh_->field) : 0ull, mesh_ ? static_cast<double>(mesh_->field - sc_cv_start_field_) / 60.0 : 0.0, sc_cv_mode_ == 2 ? "fade out, then the game's camera again" : "fade back in");
                    sc_cv_state_ = sc_cv_mode_ == 2 ? 2 : 3;
                }
            } else if (sc_cv_state_ == 2) {   // mode 2 closing: black first, then the freeze is dropped, then the fade in
                sc_ramp(sc_cv_level_, 1.0, 1.0 / 0.2, dt);
                if (sc_cv_level_ >= 1.0) sc_cv_still_ = false, sc_cv_state_ = 3;
            } else if (sc_cv_state_ == 3) {
                sc_ramp(sc_cv_level_, 0.0, 1.0 / 0.3, dt);
                if (sc_cv_level_ <= 0.0) sc_cv_state_ = 0;
            }
            if (sc_cv_log_ && sc_cv_state_ && new_field && mesh_->field % 6 == 0)
                std::fprintf(stderr, "[skyo-scene] crash f%llu st %d mode %d crash 0x%X clr %08X eye %.2f %.2f %.2f dang %.3f still %d D %.3f %.3f %.3f t %.2f %.2f %.2f fade %.2f\n", static_cast<unsigned long long>(mesh_->field), sc_cv_state_, sc_cv_mode_, crash, clr, mesh_->far_eye[0], mesh_->far_eye[1], mesh_->far_eye[2],
                             sc_cam_dang_ > 1e8 ? -1.0 : sc_cam_dang_, sc_cv_still_ ? 1 : 0, static_cast<double>(sc_still_d_[0]), static_cast<double>(sc_still_d_[4]), static_cast<double>(sc_still_d_[8]), static_cast<double>(sc_still_t_[0]), static_cast<double>(sc_still_t_[1]), static_cast<double>(sc_still_t_[2]), sc_cv_level_);
        }
        sc_still_update();
    }
    // the black overlay of the scenes: one full-screen triangle, subtractive, in the eye pass after the world (and the game's own fade)
    void record_scene_fade() {
        const double lv = sc_fade();
        if (lv <= 0.001) return;
        if (!sc_vb_) {
            make_buffer(sizeof(Vertex) * 3, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, sc_vb_, sc_vb_mem_, reinterpret_cast<void **>(&sc_vb_ptr_));
            if (!sc_vb_) return;
        }
        Vertex t[3] = {};
        const std::uint32_t b = static_cast<std::uint32_t>(std::fmin(255.0, lv * 255.0 + 0.5));
        const std::uint32_t col = b | b << 8 | b << 16 | 0x80u << 24;
        const float xy[3][2] = {{-1, -1}, {3, -1}, {-1, 3}};
        for (int i = 0; i < 3; ++i) t[i].x = xy[i][0], t[i].y = xy[i][1], t[i].rgba = col, t[i].fog = 1.0f;
        std::memcpy(sc_vb_ptr_, t, sizeof t);
        DrawKey k;
        k.blend = 3, k.alpha_mode = 1, k.alpha_fix = 128, k.depth_test = k.depth_write = 0;
        PushConstants pc{};
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[2] = 2.0f;
        std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &sc_vb_, &zero);
        push_draw(k, 0, pc, cur_pipe, cur_smp, cur_set, false);
        vkCmdDraw(cmd_, 3, 1, 0, 0);
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
    }

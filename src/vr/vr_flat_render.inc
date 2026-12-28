// Sky Odyssey flat-screen mode, the renderer's part (docs\FLAT_MODE.md). This file is #included INSIDE class Renderer (vr_render.cpp), so it adds members to it.
// SKYO_FLAT=1: no OpenXR. A Vulkan swapchain on the SDL window's HWND is the only thing that presents. Flight is drawn with ONE camera into an image of the window's
// size (times SKYO_FLAT_SCALE, MSAA) and blitted to the swapchain; every other screen is PNR's own picture (the asynchronous copy, vr_bridge.cpp skyo_flat_picture_in),
// letterboxed at 4:3. Which of the two is shown is decided by flat::Gate (vr_flat.h) by field number; the GS emulation skips its own 3D only while ours is shown.
// Spike this follows: spikes\flat_window (docs\FLAT_WINDOW.md).

    // ------------------------------------------------------------------------------------------------ flat: state
    bool flat_ = false;
    int eye_n_ = 2;                       // eyes drawn by record_eyes: 2 in VR / offscreen, 1 in flat
    flat::Settings fset_;
    VkSurfaceKHR surf_ = VK_NULL_HANDLE;
    VkSwapchainKHR sc_ = VK_NULL_HANDLE;
    std::vector<VkImage> sc_img_;
    std::vector<VkSemaphore> sc_done_;
    VkSemaphore acq_sem_ = VK_NULL_HANDLE;
    VkExtent2D sc_ext_{};
    VkFormat sc_fmt_ = VK_FORMAT_UNDEFINED;
    VkPresentModeKHR sc_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    bool sc_dirty_ = false, blit_linear_ok_ = true;
    VkDeviceMemory eye_mem_ = VK_NULL_HANDLE;        // the one flat render target (eyes_[0].images[0])
    VkImage pnr_img_ = VK_NULL_HANDLE;               // PNR's picture (R8G8B8A8_SRGB: the bytes are gamma coded, read back as sRGB and written to the sRGB swapchain unchanged)
    VkDeviceMemory pnr_mem_ = VK_NULL_HANDLE;
    std::uint32_t pnr_w_ = 0, pnr_h_ = 0;
    VkBuffer pnr_buf_ = VK_NULL_HANDLE;
    VkDeviceMemory pnr_buf_mem_ = VK_NULL_HANDLE;
    std::uint8_t *pnr_ptr_ = nullptr;
    VkDeviceSize pnr_buf_cap_ = 0;
    std::uint64_t pnr_seq_ = 0;                      // the Mailbox picture last taken
    std::uint32_t pnr_tag_ = 0;                      // its emulation frame (present number)
    bool pnr_have_ = false, pnr_layout_ready_ = false;
    std::shared_ptr<flat::Gate> gate_;
    std::uint64_t flat_last_gate_field_ = ~0ull, flat_panel_field_ = ~0ull;
    // pacing and log
    Clock::time_point flat_next_{}, flat_last_present_{}, flat_stat_t_{};
    Percentiles flat_dt_, flat_cpu_ms_, flat_fence_ms_, flat_acq_ms_, flat_pres_ms_, flat_feed_ms_, flat_rec_ms_, flat_sub_ms_, flat_coll_ms_;
    // B279 SKYO_FLAT_EVEN_CLOCK (default 1; 0 = the sample time is the loop's own now + lead, as before): under vsync the flat camera smoothing samples on an even clock (vr_evenclock.h). Key M (SKYO_FLAT_EVEN_CLOCK_KEY) switches it in flight.
    skyo::EvenClock ec_;                 // SKYO_FLAT_EVEN_CLOCK=2: b280's clock (estimates the refresh length from the loop)
    skyo::ScreenClock sck_;              // B281, =1 (default): refresh length from the screen
    int ec_mode_ = 1, ec_shown_[3] = {};
    void *ec_monitor_ = nullptr;
    std::uint64_t ec_hz_resizes_ = ~0ull;
    double ec_behind_max_ = 0.0;
    Percentiles ec_behind_;
    std::FILE *ec_trace_ = nullptr;      // SKYO_FLAT_EVEN_TRACE=<file>: one line per picture (for replaying the clock offline)
    int ec_on_ = -1, ec_vk_ = 0;
    bool ec_key_was_ = false;
    std::vector<std::uint64_t> ec_key_test_;
    std::uint64_t ec_last_present_ = ~0ull, ec_resizes_ = 0;
    int ec_speed_ = -1;
    Percentiles ec_step_, ec_lag_ms_, ec_vs_ms_;
    double ec_prev_phi_ = 0.0;
    std::uint64_t ec_prev_phi_present_ = ~0ull, ec_extra_said_ = 0;
    // B279: one line for a present interval over 12 ms (at most 3 per second), written one picture later, when its GPU time is known
    VkQueryPool ec_qp_ = VK_NULL_HANDLE;
    bool ec_qp_tried_ = false, ec_gpu_pending_ = false, ec_iv_pending_ = false, ec_iv_new_ = false;
    double ec_ts_period_ = 0.0, ec_gpu_ms_ = -1.0, ec_iv_ms_ = 0.0, ec_iv_fence_ = 0.0, ec_iv_acq_ = 0.0, ec_iv_gpu_before_ = -1.0;
    std::uint64_t ec_iv_present_ = 0;
    Clock::time_point ec_iv_window_{};
    int ec_iv_count_ = 0, ec_iv_skipped_ = 0;

    static std::string ec_wall() {
        const auto n = std::chrono::system_clock::now();
        const std::time_t s = std::chrono::system_clock::to_time_t(n);
        const int ms = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(n.time_since_epoch()).count() % 1000);
        char b[32] = "", out[40];
        if (const std::tm *tm = std::localtime(&s)) std::strftime(b, sizeof b, "%H:%M:%S", tm);
        std::snprintf(out, sizeof out, "%s.%03d", b, ms);
        return out;
    }
    void ec_keys() {
        if (ec_on_ < 0) {
            const char *e = std::getenv("SKYO_FLAT_EVEN_CLOCK");
            ec_on_ = e && e[0] == '0' ? 0 : 1;
            ec_mode_ = e && e[0] == '2' ? 2 : 1;
            sck_.whole = e && e[0] == '3';
            if (const char *p = std::getenv("SKYO_FLAT_EVEN_TRACE")) {
                ec_trace_ = std::fopen(p, "w");
                if (ec_trace_) std::fprintf(ec_trace_, "present target_ms sample_ms fence_wait_ms refresh_ms\n");
            }
            const char *k = std::getenv("SKYO_FLAT_EVEN_CLOCK_KEY");
            ec_vk_ = k ? std::atoi(k) : 'M';
            if (const char *t = std::getenv("SKYO_FLAT_EVEN_CLOCK_KEY_TEST"))   // TEST ONLY (hidden runs cannot press keys): present numbers at which the key is taken as pressed
                for (const char *c = t; *c;) { char *e2 = nullptr; const unsigned long long v = std::strtoull(c, &e2, 10); if (e2 == c) break; ec_key_test_.push_back(v); c = e2; while (*c == ',') ++c; }
            std::fprintf(stderr, "[skyo-even] even motion %s at start (SKYO_FLAT_EVEN_CLOCK; 0 = the sample time is the loop's now; 1 = refresh from the screen; 2 = the b280 clock; 3 = as 1 with whole refreshes also under load); key with virtual-key code %d switches it (SKYO_FLAT_EVEN_CLOCK_KEY, 0 = none); used only with FIFO vsync and camera smoothing on\n", ec_on_ ? "ON" : "OFF", ec_vk_);
        }
        bool press = std::find(ec_key_test_.begin(), ec_key_test_.end(), flat_presents_) != ec_key_test_.end();
        if (press) ec_key_test_.erase(std::find(ec_key_test_.begin(), ec_key_test_.end(), flat_presents_));
#ifdef _WIN32
        if (ec_vk_) {   // only when our window is in front
            DWORD front = 0;
            GetWindowThreadProcessId(GetForegroundWindow(), &front);
            const bool k = front == GetCurrentProcessId() && (GetAsyncKeyState(ec_vk_) & 0x8000) != 0;
            if (k && !ec_key_was_) press = true;
            ec_key_was_ = k;
        }
#endif
        if (!press) return;
        ec_print();   // the numbers of the state that ends here
        ec_on_ = ec_on_ ? 0 : 1;
        ec_.reset(), sck_.reset();
        skyo::opt::toast(ec_on_ ? "EVEN MOTION: ON" : "EVEN MOTION: OFF", skyo::opt::kToastCave, 2500);
        std::fprintf(stderr, "[skyo-even] %s even motion %s (key), present %llu, mesh field %llu\n", ec_wall().c_str(), ec_on_ ? "ON" : "OFF", static_cast<unsigned long long>(flat_presents_), static_cast<unsigned long long>(mesh_ ? mesh_->field : 0));
    }
    // B281: the refresh length of the monitor the window is on, from its current display mode (never from the frame rate). Asked again when the window changes monitor or the swapchain is rebuilt.
    void ec_screen_refresh() {
#ifdef _WIN32
        const HMONITOR mon = MonitorFromWindow(static_cast<HWND>(g_flat.hwnd.load()), MONITOR_DEFAULTTONEAREST);
        if (mon == ec_monitor_ && ec_hz_resizes_ == flat_resizes_) return;
        ec_monitor_ = mon, ec_hz_resizes_ = flat_resizes_;
        double hz = 0.0;
        MONITORINFOEXW mi{};
        mi.cbSize = sizeof mi;
        UINT32 np = 0, nm = 0;
        if (GetMonitorInfoW(mon, &mi) && GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) == ERROR_SUCCESS) {
            std::vector<DISPLAYCONFIG_PATH_INFO> paths(np);
            std::vector<DISPLAYCONFIG_MODE_INFO> modes(nm);
            if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr) == ERROR_SUCCESS)
                for (UINT32 i = 0; i < np && hz <= 0.0; ++i) {
                    DISPLAYCONFIG_SOURCE_DEVICE_NAME sn{};
                    sn.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sn.header.size = sizeof sn;
                    sn.header.adapterId = paths[i].sourceInfo.adapterId, sn.header.id = paths[i].sourceInfo.id;
                    const DISPLAYCONFIG_RATIONAL r = paths[i].targetInfo.refreshRate;
                    if (DisplayConfigGetDeviceInfo(&sn.header) == ERROR_SUCCESS && !wcscmp(sn.viewGdiDeviceName, mi.szDevice) && r.Numerator && r.Denominator)
                        hz = static_cast<double>(r.Numerator) / r.Denominator;
                }
        }
        const double t = hz > 20.0 && hz < 1000.0 ? 1e9 / hz : 0.0;
        if (std::fabs(t - sck_.period_ns) > 1e3) {
            sck_.period_ns = t, sck_.reset();
            if (t > 0.0) std::fprintf(stderr, "[skyo-even] screen refresh %.3f Hz = %.3f ms (from the display mode)\n", hz, t / 1e6);
            else std::fprintf(stderr, "[skyo-even] the screen's refresh rate could not be read: using the b280 clock\n");
        }
#endif
    }
    // the sample time for this picture
    double ec_time(double target_ns) {
        const int speed = skyo::opt::g_clk_on.load() && skyo::opt::g_clk_active.load() ? skyo::opt::g_clk_idx.load() : -1;
        if (flat_resizes_ != ec_resizes_) ec_resizes_ = flat_resizes_, ec_.forget(), sck_.reset();
        if (speed != ec_speed_ || flat_presents_ != ec_last_present_ + 1) ec_.reset(), sck_.reset();   // another clock speed; pictures that were not ours in between (loading, menu, held)
        ec_speed_ = speed, ec_last_present_ = flat_presents_;
        if (!ec_on_ || sc_mode_ != VK_PRESENT_MODE_FIFO_KHR) { ec_.reset(), sck_.reset(); return target_ns; }
        if (ec_mode_ == 1) {
            ec_screen_refresh();
            if (sck_.period_ns > 0.0) {
                const double t = sck_.step(target_ns);
                ++ec_shown_[std::min(sck_.refreshes, 3) - 1];
                const double behind = (target_ns - t) / 1e6;
                ec_behind_.add(behind), ec_behind_max_ = std::max(ec_behind_max_, behind);
                return t;
            }
        }
        return ec_.step(target_ns);
    }
    void ec_note(double target_ns, double t_ns, double fence_ms) {
        if (!sm_active_) return;
        if (ec_trace_) std::fprintf(ec_trace_, "%llu %.4f %.4f %.3f %.4f\n", static_cast<unsigned long long>(flat_presents_), target_ns / 1e6, t_ns / 1e6, fence_ms, sck_.period_ns / 1e6);
        if (ec_prev_phi_present_ + 1 == flat_presents_) {
            const double step = (sm_phi_ - ec_prev_phi_) * smooth::kFieldNs / 1e6;
            if (step > -100.0 && step < 100.0) ec_step_.add(step);
        }
        ec_prev_phi_ = sm_phi_, ec_prev_phi_present_ = flat_presents_;
        ec_lag_ms_.add((sm_newest_ - sm_phi_) * smooth::kFieldNs / 1e6);
        ec_vs_ms_.add((t_ns - target_ns) / 1e6);
    }
    void ec_print() {
        if (!ec_step_.v.empty()) {
            const double m = ec_step_.mean();
            double s2 = 0, mx = 0;
            for (double v : ec_step_.v) s2 += (v - m) * (v - m), mx = std::max(mx, std::fabs(v - m));
            std::fprintf(stderr, "[skyo-even] %s even motion %s | sample step per picture ms: mean %.2f, spread rms %.3f max %.2f (n %zu) | sample %.2f ms behind the newest field | sample time minus today's (now + lead) %+.3f ms (plus = newer, less delay) | refresh %.3f ms, refreshes counted as missed %llu\n", ec_wall().c_str(),
                         ec_on_ ? "ON" : "OFF", m, std::sqrt(s2 / static_cast<double>(ec_step_.v.size())), mx, ec_step_.v.size(), ec_lag_ms_.mean(), ec_vs_ms_.mean(), (ec_mode_ == 1 && sck_.period_ns > 0.0 ? sck_.period_ns : ec_.period_ns) / 1e6, static_cast<unsigned long long>(ec_mode_ == 1 && sck_.period_ns > 0.0 ? static_cast<std::uint64_t>(ec_shown_[1] + 2 * ec_shown_[2]) : ec_.extra_total - ec_extra_said_));
        }
        const int shown = ec_shown_[0] + ec_shown_[1] + ec_shown_[2];
        if (shown) std::fprintf(stderr, "[skyo-even] pictures by refreshes (MODELLED from the loop's intervals, not measured): 1 %.1f %%, 2 %.1f %%, 3+ %.1f %% | sample older than today's mean %+.2f max %+.2f ms | %s\n",
                                100.0 * ec_shown_[0] / shown, 100.0 * ec_shown_[1] / shown, 100.0 * ec_shown_[2] / shown, ec_behind_.mean(), ec_behind_max_, sck_.over ? "not keeping up" : "keeping up");
        ec_shown_[0] = ec_shown_[1] = ec_shown_[2] = 0, ec_behind_max_ = 0.0, ec_behind_.clear();
        if (ec_trace_) std::fflush(ec_trace_);
        ec_extra_said_ = ec_.extra_total;
        ec_step_.clear(), ec_lag_ms_.clear(), ec_vs_ms_.clear();
    }
    // GPU time of a whole submission: a time stamp at the start and one at the end of the command buffer
    void ec_gpu_read() {
        ec_gpu_ms_ = -1.0;
        if (!ec_gpu_pending_) return;
        std::uint64_t r[2] = {};
        if (vkGetQueryPoolResults(dev_, ec_qp_, 0, 2, sizeof r, r, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) ec_gpu_ms_ = static_cast<double>(r[1] - r[0]) * ec_ts_period_ * 1e-6;
        ec_gpu_pending_ = false;
    }
    void ec_gpu_begin() {
        if (!ec_qp_tried_) {
            ec_qp_tried_ = true;
            VkPhysicalDeviceProperties pr{};
            vkGetPhysicalDeviceProperties(gpu_, &pr);
            ec_ts_period_ = pr.limits.timestampPeriod;
            VkQueryPoolCreateInfo qi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            qi.queryType = VK_QUERY_TYPE_TIMESTAMP, qi.queryCount = 2;
            if (!pr.limits.timestampComputeAndGraphics || !(ec_ts_period_ > 0.0) || vkCreateQueryPool(dev_, &qi, nullptr, &ec_qp_) != VK_SUCCESS) ec_qp_ = VK_NULL_HANDLE;
        }
        if (!ec_qp_) return;
        vkCmdResetQueryPool(cmd_, ec_qp_, 0, 2);
        vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, ec_qp_, 0);
    }
    void ec_interval_print() {
        if (!ec_iv_pending_) return;
        ec_iv_pending_ = false;
        std::fprintf(stderr, "[skyo-flat] long interval: present %llu, %.2f ms | fence wait %.2f, acquire %.2f ms | GPU time of its submission %.2f ms (the one before %.2f) | new game field: %s | even motion %s%s\n", static_cast<unsigned long long>(ec_iv_present_), ec_iv_ms_, ec_iv_fence_, ec_iv_acq_,
                     ec_gpu_ms_, ec_iv_gpu_before_, ec_iv_new_ ? "yes" : "no", ec_on_ ? "ON" : "OFF", ec_iv_skipped_ ? " (more long intervals not listed)" : "");
        ec_iv_skipped_ = 0;
    }
    std::uint64_t flat_presents_ = 0, flat_ours_ = 0, flat_pnr_ = 0, flat_new_mesh_ = 0, flat_new_pnr_ = 0, flat_resizes_ = 0, flat_last_mesh_field_ = ~0ull;
    std::uint64_t flat_dbg_errors_ = 0;
    bool flat_val_layer_ = false;   // B62: the validation layer really is in this instance (the shutdown line says so: 0 messages mean nothing with the layer off)
    // B62 (docs\MENUS.md): hold the last good picture (it is still in eyes_[0].images[0]) when a present would show a flight field without its world (a flight mesh with no sky / world / land draws),
    // or PNR's picture of a flight that has begun but whose picture of ours is not ready yet (the GS picture has its 3D skipped in flat: HUD on black). At most SKYO_FLAT_HOLD_MAX presents in a row.
    int flat_hold_max_ = -1, flat_hold_ms_ = 300, flat_hold_n_ = 0, flat_hold_cat_ = -1, flat_hold_events_ = 0;
    std::uint64_t flat_hold_total_ = 0, flat_hold_start_ = 0, flat_hold_longest_ = 0;
    bool flat_hold_ok_ = false;   // the last present was drawn through eyes_[0].images[0] (our flight or menu picture), so it can be shown again
    int flat_prescat_ = -1;
    Clock::time_point flat_hold_t0_{};
    double flat_hold_longest_ms_ = 0;
    bool flat_hold_block_ = false;   // a hold ran into its limit: no new hold until the picture is fine again
    int flat_src_prev_ = -1;
    void *flat_timer_ = nullptr;
    // test output (SKYO_FLAT_DUMP, SKYO_FLAT_TRACE): a small thumbnail of every presented picture, and full pictures around each hand-over
    struct FlatMeta { std::uint64_t present = 0, field = 0; int src = 0; std::uint32_t tag = 0; };
    VkImage thumb_img_ = VK_NULL_HANDLE;
    VkDeviceMemory thumb_mem_ = VK_NULL_HANDLE;
    VkBuffer thumb_buf_ = VK_NULL_HANDLE, flat_rb_ = VK_NULL_HANDLE;
    VkDeviceMemory thumb_buf_mem_ = VK_NULL_HANDLE, flat_rb_mem_ = VK_NULL_HANDLE;
    std::uint8_t *thumb_ptr_ = nullptr, *flat_rb_ptr_ = nullptr;
    std::FILE *flat_trace_ = nullptr;
    bool flat_trace_prims_ = std::getenv("SKYO_FLAT_TRACE_PRIMS") != nullptr;
    // SKYO_FLAT_HOLD_EMPTY (default 1; 0 = off): a flight field whose draw list has no 3D at all (no world, no sky prims; the game itself drew only a few HUD records, e.g. 57 and 23 records
    // against about 5000: seen at fields 6065 / 6067 of the 15:09 recording with the stick camera low over the sea, a black picture with only the compass) is not shown: the previous
    // complete mesh stays up (at most 3 such fields in a row, then the empty one is shown: a real fade or cut). The game's mission time and flight are not touched.
    bool flat_hold_empty_ = !std::getenv("SKYO_FLAT_HOLD_EMPTY") || std::getenv("SKYO_FLAT_HOLD_EMPTY")[0] != '0';
    std::uint64_t flat_empty_last_ = 0, flat_empty_held_ = 0;
    int flat_empty_run_ = 0;
    bool flat_skip_empty_mesh(const Mesh &m) {
        if (!flat_ || !flat_hold_empty_ || !mesh_) return false;
        if (m.st.prims != 0 || m.st.sky_prims != 0) { flat_empty_run_ = 0; return false; }
        if (mesh_->st.prims < 500 || m.field > mesh_->field + 8) return false;
        if (m.field != flat_empty_last_) { flat_empty_last_ = m.field; ++flat_empty_run_; }
        if (flat_empty_run_ > 3) return false;
        if (++flat_empty_held_ <= 12 || flat_empty_held_ % 100 == 0)
            std::fprintf(stderr, "[skyo-flat] hold-empty: flight field %llu has no 3D (%u HUD records): keeping the picture of field %llu (%llu held so far; SKYO_FLAT_HOLD_EMPTY=0 = show it)\n", static_cast<unsigned long long>(m.field), m.st.recs,
                         static_cast<unsigned long long>(mesh_->field), static_cast<unsigned long long>(flat_empty_held_));
        return true;
    }
    bool flat_dump_pending_ = false, flat_thumb_pending_ = false;
    FlatMeta flat_meta_{};
    std::vector<std::uint8_t> flat_ring_[3];   // the last 3 presented pictures (BGRA), for the "before" side of a hand-over
    FlatMeta flat_ring_meta_[3];
    std::uint32_t flat_ring_w_ = 0, flat_ring_h_ = 0;
    int flat_ring_n_ = 0, flat_post_left_ = 0, flat_dump_seq_ = 0;
    std::vector<std::uint64_t> flat_dump_fields_;
    std::size_t flat_next_dump_field_ = 0;
    std::deque<std::shared_ptr<const Mesh>> flat_ring_m_;   // recent flight meshes
    std::uint64_t flat_first_nf_ = 0;                       // field of the first non-flight mesh after the last flight mesh
    bool flat_prev_flight_ = false, flat_rolled_ = false;
    bool flat_want_full_ = false, flat_margin_user_ = false;
    std::string flat_snap_what_;   // B80 test only
    float flat_margin_now_ = -1.0f, flat_margin_v_now_ = -1.0f;
    // B280 SKYO_FLAT_FRAMES=2: what each of the two frames has of its own (the live members hold the current frame's; the other's wait here)
    struct FlFrame {
        VkFence fence = VK_NULL_HANDLE;
        VkCommandBuffer cmd = VK_NULL_HANDLE;
        VkSemaphore acq = VK_NULL_HANDLE;
        VkBuffer rb = VK_NULL_HANDLE, thumb = VK_NULL_HANDLE;
        VkDeviceMemory rb_mem = VK_NULL_HANDLE, thumb_mem = VK_NULL_HANDLE;
        std::uint8_t *rb_ptr = nullptr, *thumb_ptr = nullptr;
        VkDeviceSize rb_cap = 0;
        bool thumb_pending = false, dump_pending = false, qp_tried = false, gpu_pending = false;
        FlatMeta meta{};
        std::uint32_t w = 0, h = 0;
        VkQueryPool qp = VK_NULL_HANDLE;
        Clock::time_point started{};
    } fl_o_;
    Clock::time_point fl_started_{};
    Percentiles fl_age_ms_;
    void fl_swap_frame() {
        if (!fl_two()) return;
        if (!fl_o_.fence) {
            VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            vk_check(vkCreateFence(dev_, &fci, nullptr, &fl_o_.fence), "vkCreateFence");
            VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            cai.commandPool = pool_, cai.commandBufferCount = 1;
            vk_check(vkAllocateCommandBuffers(dev_, &cai, &fl_o_.cmd), "vkAllocateCommandBuffers");
        }
        if (!fl_o_.acq) {
            VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            vk_check(vkCreateSemaphore(dev_, &sci, nullptr, &fl_o_.acq), "vkCreateSemaphore");
        }
        std::swap(fence_, fl_o_.fence), std::swap(cmd_, fl_o_.cmd), std::swap(acq_sem_, fl_o_.acq);
        std::swap(flat_rb_, fl_o_.rb), std::swap(flat_rb_mem_, fl_o_.rb_mem), std::swap(flat_rb_ptr_, fl_o_.rb_ptr), std::swap(flat_rb_cap_, fl_o_.rb_cap);
        std::swap(thumb_buf_, fl_o_.thumb), std::swap(thumb_buf_mem_, fl_o_.thumb_mem), std::swap(thumb_ptr_, fl_o_.thumb_ptr);
        std::swap(flat_thumb_pending_, fl_o_.thumb_pending), std::swap(flat_dump_pending_, fl_o_.dump_pending), std::swap(flat_meta_, fl_o_.meta), std::swap(flat_ring_w_, fl_o_.w), std::swap(flat_ring_h_, fl_o_.h);
        std::swap(ec_qp_, fl_o_.qp), std::swap(ec_qp_tried_, fl_o_.qp_tried), std::swap(ec_gpu_pending_, fl_o_.gpu_pending), std::swap(fl_started_, fl_o_.started);
        fl_other_fence_ = fl_o_.fence;
        // test output only: each frame needs its own copy targets (the other's were made with the swapchain)
        if ((fset_.dump_dir || flat_trace_) && sc_ext_.width && (!thumb_buf_ || flat_rb_cap_ < static_cast<VkDeviceSize>(sc_ext_.width) * sc_ext_.height * 4)) flat_make_readback(static_cast<VkDeviceSize>(sc_ext_.width) * sc_ext_.height * 4);
    }
    void fl_free_frame() {   // the device is idle
        if (!fl_o_.fence) return;
        fl_other_fence_ = VK_NULL_HANDLE;
        vkDestroyFence(dev_, fl_o_.fence, nullptr);
        if (fl_o_.acq) vkDestroySemaphore(dev_, fl_o_.acq, nullptr);
        if (fl_o_.rb) vkDestroyBuffer(dev_, fl_o_.rb, nullptr), vkFreeMemory(dev_, fl_o_.rb_mem, nullptr);
        if (fl_o_.thumb) vkDestroyBuffer(dev_, fl_o_.thumb, nullptr), vkFreeMemory(dev_, fl_o_.thumb_mem, nullptr);
        if (fl_o_.qp) vkDestroyQueryPool(dev_, fl_o_.qp, nullptr);
        fl_o_ = FlFrame{};
    }
    bool flat_ring_on_ = !std::getenv("SKYO_FLAT_DUMP_RING") || std::getenv("SKYO_FLAT_DUMP_RING")[0] != '0';   // SKYO_FLAT_DUMP_RING=0: no copy of every frame (no pictures around the hand-overs), only the asked fields: much faster
    VkDebugUtilsMessengerEXT flat_dbg_ = VK_NULL_HANDLE;
#include "vr_flat_menu.inc"   // docs\MENUS.md (B60): sharp menus (SKYO_FLAT_MENU3D) and the side areas (SKYO_FLAT_SIDES)

    static VKAPI_ATTR VkBool32 VKAPI_CALL flat_debug_cb(VkDebugUtilsMessageSeverityFlagBitsEXT sev, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT *d, void *user) {
        Renderer *r = static_cast<Renderer *>(user);
        if (sev & (VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)) {
            ++r->flat_dbg_errors_;
            if (r->flat_dbg_errors_ <= 20) std::fprintf(stderr, "[skyo-flat] VALIDATION %s: %s\n", (sev & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) ? "ERROR" : "warning", d && d->pMessage ? d->pMessage : "?");
        }
        return VK_FALSE;
    }

    // ------------------------------------------------------------------------------------------------ flat: start
    // Called instead of init_xr: instance with the surface extensions (and the validation layer on request), the window's surface, a device that can present to it.
    void init_vk_flat() {
        void *hwnd = nullptr;
        for (int i = 0; i < 400 && !g.stop.load(); ++i) {   // the host sends the window handle right after it creates the window: normally already there
            hwnd = g_flat.hwnd.load();
            if (hwnd) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        if (!hwnd) fail("the flat renderer got no window handle from the host in 20 s");
#ifdef _WIN32
        std::vector<const char *> exts = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME}, layers;
#else
        std::vector<const char *> exts = {VK_KHR_SURFACE_EXTENSION_NAME}, layers;
        {   // whichever of the two window systems this machine's Vulkan offers
            std::uint32_t n = 0;
            vkEnumerateInstanceExtensionProperties(nullptr, &n, nullptr);
            std::vector<VkExtensionProperties> xp(n);
            if (n) vkEnumerateInstanceExtensionProperties(nullptr, &n, xp.data());
            for (const char *want : {"VK_KHR_xlib_surface", "VK_KHR_wayland_surface"})
                for (const auto &e : xp) if (!std::strcmp(e.extensionName, want)) { exts.push_back(want); break; }
        }
#endif
        bool dbg = false;
        {
            std::uint32_t n = 0;
            vkEnumerateInstanceLayerProperties(&n, nullptr);
            std::vector<VkLayerProperties> lp(n);
            if (n) vkEnumerateInstanceLayerProperties(&n, lp.data());
            if (fset_.validate) {
                for (const auto &l : lp) if (!std::strcmp(l.layerName, "VK_LAYER_KHRONOS_validation")) layers.push_back("VK_LAYER_KHRONOS_validation");
                std::uint32_t ne = 0;
                vkEnumerateInstanceExtensionProperties(nullptr, &ne, nullptr);
                std::vector<VkExtensionProperties> ep(ne);
                if (ne) vkEnumerateInstanceExtensionProperties(nullptr, &ne, ep.data());
                for (const auto &e : ep) if (!std::strcmp(e.extensionName, VK_EXT_DEBUG_UTILS_EXTENSION_NAME)) dbg = true;
                if (dbg) exts.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
                flat_val_layer_ = !layers.empty();
                std::fprintf(stderr, "[skyo-flat] validation requested (SKYO_FLAT_VALIDATE=1): layer %s, debug messenger %s\n", layers.empty() ? "NOT AVAILABLE" : "on", dbg ? "on" : "NOT AVAILABLE");
            }
        }
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
        app.apiVersion = VK_API_VERSION_1_1;
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        ci.pApplicationInfo = &app;
        ci.enabledExtensionCount = static_cast<std::uint32_t>(exts.size()), ci.ppEnabledExtensionNames = exts.data();
        ci.enabledLayerCount = static_cast<std::uint32_t>(layers.size()), ci.ppEnabledLayerNames = layers.data();
        vk_check(vkCreateInstance(&ci, nullptr, &inst_), "vkCreateInstance(flat)");
        if (dbg && !layers.empty()) {
            auto mk = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(inst_, "vkCreateDebugUtilsMessengerEXT"));
            VkDebugUtilsMessengerCreateInfoEXT mi{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
            mi.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
            mi.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
            mi.pfnUserCallback = flat_debug_cb, mi.pUserData = this;
            if (mk) mk(inst_, &mi, nullptr, &flat_dbg_);
        }
        create_surface(hwnd);
        std::uint32_t n = 0;
        vkEnumeratePhysicalDevices(inst_, &n, nullptr);
        std::vector<VkPhysicalDevice> devs(n);
        vkEnumeratePhysicalDevices(inst_, &n, devs.data());
        VkPhysicalDevice best = VK_NULL_HANDLE;
        std::uint32_t best_family = 0;
        for (int pass = 0; pass < 2 && !best; ++pass)
            for (auto p : devs) {
                VkPhysicalDeviceProperties pr;
                vkGetPhysicalDeviceProperties(p, &pr);
                if (pass == 0 && pr.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) continue;
                std::uint32_t nf = 0;
                vkGetPhysicalDeviceQueueFamilyProperties(p, &nf, nullptr);
                std::vector<VkQueueFamilyProperties> qf(nf);
                vkGetPhysicalDeviceQueueFamilyProperties(p, &nf, qf.data());
                for (std::uint32_t i = 0; i < nf; ++i) {
                    VkBool32 pres = VK_FALSE;
                    vkGetPhysicalDeviceSurfaceSupportKHR(p, i, surf_, &pres);
                    if ((qf[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && pres) { best = p, best_family = i; break; }
                }
                if (best) break;
            }
        if (!best) fail("no Vulkan device that can draw and present to the window");
        gpu_ = best, family_ = best_family;
        VkPhysicalDeviceFeatures supported{};
        vkGetPhysicalDeviceFeatures(gpu_, &supported);
        VkPhysicalDeviceFeatures enabled{};
        enabled.samplerAnisotropy = supported.samplerAnisotropy;
        enabled.textureCompressionBC = supported.textureCompressionBC, bc_ok_ = supported.textureCompressionBC != 0;   // texture packs (BC7)
        aniso_ = supported.samplerAnisotropy != 0;
        const float pri = 1.0f;
        VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        qi.queueFamilyIndex = family_, qi.queueCount = 1, qi.pQueuePriorities = &pri;
        const char *dext[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
        di.queueCreateInfoCount = 1, di.pQueueCreateInfos = &qi, di.pEnabledFeatures = &enabled, di.enabledExtensionCount = 1, di.ppEnabledExtensionNames = dext;
        vk_check(vkCreateDevice(gpu_, &di, nullptr, &dev_), "vkCreateDevice(flat)");
        vkGetDeviceQueue(dev_, family_, 0, &queue_);
        VkPhysicalDeviceProperties pr;
        vkGetPhysicalDeviceProperties(gpu_, &pr);
        std::fprintf(stderr, "[skyo-flat] Vulkan device %s, queue family %u (draws and presents), no OpenXR\n", pr.deviceName, family_);
    }

    void create_surface(void *hwnd) {
#ifdef _WIN32
        VkWin32SurfaceCreateInfoKHR si{VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR};
        si.hinstance = static_cast<HINSTANCE>(g_flat.hinst.load()), si.hwnd = static_cast<HWND>(hwnd);
        vk_check(vkCreateWin32SurfaceKHR(inst_, &si, nullptr, &surf_), "vkCreateWin32SurfaceKHR");
#else
        vk_check(static_cast<VkResult>(skyo_make_surface(inst_, g_flat.hinst.load(), hwnd, &surf_)), "skyo_make_surface");
#endif
    }

    // ------------------------------------------------------------------------------------------------ flat: swapchain and targets
    void flat_make_sync() {
        VkSemaphoreCreateInfo sci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (!acq_sem_) vk_check(vkCreateSemaphore(dev_, &sci, nullptr, &acq_sem_), "vkCreateSemaphore");
        for (VkSemaphore s : sc_done_) vkDestroySemaphore(dev_, s, nullptr);
        sc_done_.assign(sc_img_.size(), VK_NULL_HANDLE);
        for (auto &s : sc_done_) vk_check(vkCreateSemaphore(dev_, &sci, nullptr, &s), "vkCreateSemaphore");
    }

    // false = the window has no area (minimised): nothing to present to
    bool create_swapchain() {
        vkDeviceWaitIdle(dev_);   // presents of the old swapchain and its semaphores must have finished before they are destroyed (the validation layer caught this on a live resize)
        VkSurfaceCapabilitiesKHR caps{};
        vk_check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_, surf_, &caps), "vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
        VkExtent2D ext = caps.currentExtent;
        if (ext.width == 0xFFFFFFFFu) ext = {static_cast<std::uint32_t>(std::max(1, g_flat.win_w.load())), static_cast<std::uint32_t>(std::max(1, g_flat.win_h.load()))};
        if (ext.width == 0 || ext.height == 0) return false;
        ext.width = std::clamp(ext.width, caps.minImageExtent.width, caps.maxImageExtent.width), ext.height = std::clamp(ext.height, caps.minImageExtent.height, caps.maxImageExtent.height);
        std::uint32_t nf = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu_, surf_, &nf, nullptr);
        std::vector<VkSurfaceFormatKHR> fm(nf);
        vkGetPhysicalDeviceSurfaceFormatsKHR(gpu_, surf_, &nf, fm.data());
        VkSurfaceFormatKHR pick{VK_FORMAT_UNDEFINED, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR};
        for (VkFormat want : {VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB})
            for (const auto &f : fm) if (f.format == want && f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR && pick.format == VK_FORMAT_UNDEFINED) pick = f;
        if (pick.format == VK_FORMAT_UNDEFINED) fail("the window surface offers no sRGB format");
        std::uint32_t nm = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu_, surf_, &nm, nullptr);
        std::vector<VkPresentModeKHR> pm(nm);
        vkGetPhysicalDeviceSurfacePresentModesKHR(gpu_, surf_, &nm, pm.data());
        auto has = [&](VkPresentModeKHR m) { return std::find(pm.begin(), pm.end(), m) != pm.end(); };
        VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
        if (!fset_.vsync) mode = has(VK_PRESENT_MODE_MAILBOX_KHR) ? VK_PRESENT_MODE_MAILBOX_KHR : has(VK_PRESENT_MODE_IMMEDIATE_KHR) ? VK_PRESENT_MODE_IMMEDIATE_KHR : VK_PRESENT_MODE_FIFO_KHR;
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surf_;
        ci.minImageCount = std::max(caps.minImageCount + 1, 3u);
        if (caps.maxImageCount) ci.minImageCount = std::min(ci.minImageCount, caps.maxImageCount);
        ci.imageFormat = pick.format, ci.imageColorSpace = pick.colorSpace, ci.imageExtent = ext, ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        ci.preTransform = caps.currentTransform, ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR, ci.presentMode = mode, ci.clipped = VK_TRUE, ci.oldSwapchain = sc_;
        VkSwapchainKHR nsc = VK_NULL_HANDLE;
        const VkResult r = vkCreateSwapchainKHR(dev_, &ci, nullptr, &nsc);
        if (r != VK_SUCCESS) fail("vkCreateSwapchainKHR failed: VkResult " + std::to_string(int(r)));
        if (sc_) vkDestroySwapchainKHR(dev_, sc_, nullptr);
        sc_ = nsc, sc_ext_ = ext, sc_fmt_ = pick.format, sc_mode_ = mode;
        std::uint32_t ni = 0;
        vkGetSwapchainImagesKHR(dev_, sc_, &ni, nullptr);
        sc_img_.resize(ni);
        vkGetSwapchainImagesKHR(dev_, sc_, &ni, sc_img_.data());
        flat_make_sync();
        VkFormatProperties fp{};
        vkGetPhysicalDeviceFormatProperties(gpu_, pick.format, &fp);
        blit_linear_ok_ = (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_DST_BIT) != 0;
        if (!blit_linear_ok_) fail("the swapchain format cannot be blitted to");
        ++flat_resizes_;
        const char *mn = mode == VK_PRESENT_MODE_FIFO_KHR ? "FIFO (vsync)" : mode == VK_PRESENT_MODE_MAILBOX_KHR ? "MAILBOX" : mode == VK_PRESENT_MODE_IMMEDIATE_KHR ? "IMMEDIATE" : "other";
        std::fprintf(stderr, "[skyo-flat] swapchain %ux%u, %u images, format %d, present mode %s%s, limiter %.0f Hz (#%llu)\n", ext.width, ext.height, ni, int(pick.format), mn,
                     (fset_.vsync && mode != VK_PRESENT_MODE_FIFO_KHR) ? " (vsync asked, not offered)" : "", fset_.limit_hz, static_cast<unsigned long long>(flat_resizes_));
        sc_dirty_ = false;
        if (fset_.dump_dir || flat_trace_) flat_make_readback(static_cast<VkDeviceSize>(ext.width) * ext.height * 4);
        return true;
    }

    void flat_destroy_targets() {
        vkDeviceWaitIdle(dev_);
        Eye &e = eyes_[0];
        for (VkFramebuffer f : e.fbs) vkDestroyFramebuffer(dev_, f, nullptr);
        for (VkImageView v : e.views) vkDestroyImageView(dev_, v, nullptr);
        for (VkImage i : e.images) vkDestroyImage(dev_, i, nullptr);
        e.fbs.clear(), e.views.clear(), e.images.clear();
        if (eye_mem_) vkFreeMemory(dev_, eye_mem_, nullptr), eye_mem_ = VK_NULL_HANDLE;
        if (msaa_view_) vkDestroyImageView(dev_, msaa_view_, nullptr), msaa_view_ = VK_NULL_HANDLE;
        if (msaa_img_) vkDestroyImage(dev_, msaa_img_, nullptr), msaa_img_ = VK_NULL_HANDLE;
        if (msaa_mem_) vkFreeMemory(dev_, msaa_mem_, nullptr), msaa_mem_ = VK_NULL_HANDLE;
        if (depth_view_) vkDestroyImageView(dev_, depth_view_, nullptr), depth_view_ = VK_NULL_HANDLE;
        if (depth_img_) vkDestroyImage(dev_, depth_img_, nullptr), depth_img_ = VK_NULL_HANDLE;
        if (depth_mem_) vkFreeMemory(dev_, depth_mem_, nullptr), depth_mem_ = VK_NULL_HANDLE;
    }

    // the render target: window size x SKYO_FLAT_SCALE (even), one resolved sRGB image + the shared MSAA colour and depth images
    void create_flat_targets(std::uint32_t win_w, std::uint32_t win_h) {
        flat_destroy_targets();
        std::uint32_t w = static_cast<std::uint32_t>(std::lround(win_w * fset_.scale)), h = static_cast<std::uint32_t>(std::lround(win_h * fset_.scale));
        w = std::clamp((w + 1) & ~1u, 64u, 16384u), h = std::clamp((h + 1) & ~1u, 64u, 16384u);
        eyes_[0].w = eyes_[1].w = w, eyes_[0].h = eyes_[1].h = h;
        VkImage img;
        VkImageView view;
        if (gamma_path_ == 1) {   // SKYO_VR_GAMMA_BLEND: the image is sRGB (the blit reads it so) and may be viewed as UNORM (the render target view)
            VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ii.flags = VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT, ii.imageType = VK_IMAGE_TYPE_2D, ii.format = format_, ii.extent = {w, h, 1}, ii.mipLevels = 1, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT;
            ii.tiling = VK_IMAGE_TILING_OPTIMAL, ii.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            vk_check(vkCreateImage(dev_, &ii, nullptr, &img), "vkCreateImage(flat target)");
            VkMemoryRequirements rq;
            vkGetImageMemoryRequirements(dev_, img, &rq);
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            vk_check(vkAllocateMemory(dev_, &ai, nullptr, &eye_mem_), "vkAllocateMemory(flat target)");
            vkBindImageMemory(dev_, img, eye_mem_, 0);
            VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            vi.image = img, vi.viewType = VK_IMAGE_VIEW_TYPE_2D, vi.format = rt_format_, vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vk_check(vkCreateImageView(dev_, &vi, nullptr, &view), "vkCreateImageView(flat target)");
        } else
        make_image(w, h, format_, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT, img, eye_mem_, view);
        eyes_[0].images.push_back(img), eyes_[0].views.push_back(view);
        create_msaa_depth();
        std::vector<VkImageView> at;
        if (samples_ != VK_SAMPLE_COUNT_1_BIT) at = {msaa_view_, depth_view_, view};
        else at = {view, depth_view_};
        VkFramebufferCreateInfo fi{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        fi.renderPass = rp_, fi.attachmentCount = static_cast<std::uint32_t>(at.size()), fi.pAttachments = at.data(), fi.width = w, fi.height = h, fi.layers = 1;
        VkFramebuffer fb;
        vk_check(vkCreateFramebuffer(dev_, &fi, nullptr, &fb), "vkCreateFramebuffer(flat)");
        eyes_[0].fbs.push_back(fb);
        std::fprintf(stderr, "[skyo-flat] render target %ux%u for a %ux%u window (SKYO_FLAT_SCALE %.2f), MSAA %ux\n", w, h, win_w, win_h, fset_.scale, unsigned(samples_));
    }

    // PNR's picture: a host-visible buffer and a device image of its size (recreated when the size changes; the GPU is idle then because the frame fence has been waited)
    void flat_pnr_upload(const flat::Mailbox::View &v) {
        const VkDeviceSize bytes = static_cast<VkDeviceSize>(v.w) * v.h * 4;
        if (bytes > pnr_buf_cap_) {
            vkDeviceWaitIdle(dev_);
            if (pnr_buf_) vkDestroyBuffer(dev_, pnr_buf_, nullptr), vkFreeMemory(dev_, pnr_buf_mem_, nullptr);
            pnr_buf_cap_ = std::max<VkDeviceSize>(bytes, 4ull << 20);
            make_buffer(pnr_buf_cap_, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, pnr_buf_, pnr_buf_mem_, reinterpret_cast<void **>(&pnr_ptr_));
        }
        if (v.w != pnr_w_ || v.h != pnr_h_ || !pnr_img_) {
            vkDeviceWaitIdle(dev_);
            if (pnr_img_) vkDestroyImage(dev_, pnr_img_, nullptr), vkFreeMemory(dev_, pnr_mem_, nullptr);
            VkImageCreateInfo ii{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            ii.imageType = VK_IMAGE_TYPE_2D, ii.format = VK_FORMAT_R8G8B8A8_SRGB, ii.extent = {v.w, v.h, 1}, ii.mipLevels = 1, ii.arrayLayers = 1, ii.samples = VK_SAMPLE_COUNT_1_BIT;
            ii.tiling = VK_IMAGE_TILING_OPTIMAL, ii.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
            vk_check(vkCreateImage(dev_, &ii, nullptr, &pnr_img_), "vkCreateImage(pnr)");
            VkMemoryRequirements rq;
            vkGetImageMemoryRequirements(dev_, pnr_img_, &rq);
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = rq.size, ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            vk_check(vkAllocateMemory(dev_, &ai, nullptr, &pnr_mem_), "vkAllocateMemory(pnr)");
            vkBindImageMemory(dev_, pnr_img_, pnr_mem_, 0);
            pnr_w_ = v.w, pnr_h_ = v.h, pnr_layout_ready_ = false;
            std::fprintf(stderr, "[skyo-flat] PNR picture size %ux%u\n", v.w, v.h);
        }
        std::memcpy(pnr_ptr_, v.px, bytes);
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = pnr_layout_ready_ ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED, b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.srcAccessMask = pnr_layout_ready_ ? VK_ACCESS_TRANSFER_READ_BIT : 0, b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = pnr_img_, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        VkBufferImageCopy rg{};
        rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {v.w, v.h, 1};
        vkCmdCopyBufferToImage(cmd_, pnr_buf_, pnr_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &rg);
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        pnr_layout_ready_ = true;
    }

    void flat_barrier(VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags sa, VkAccessFlags da, VkPipelineStageFlags ss, VkPipelineStageFlags ds) {
        VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        b.oldLayout = from, b.newLayout = to, b.srcAccessMask = sa, b.dstAccessMask = da;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image, b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdPipelineBarrier(cmd_, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    void flat_blit(VkImage src, VkImageLayout sl, std::uint32_t sw, std::uint32_t sh, VkImage dst, VkImageLayout dl, const flat::Rect &r) {
        VkImageBlit b{};
        b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        b.srcOffsets[1] = {static_cast<std::int32_t>(sw), static_cast<std::int32_t>(sh), 1};
        b.dstOffsets[0] = {r.x, r.y, 0}, b.dstOffsets[1] = {r.x + r.w, r.y + r.h, 1};
        vkCmdBlitImage(cmd_, src, sl, dst, dl, 1, &b, VK_FILTER_LINEAR);
    }

    // ------------------------------------------------------------------------------------------------ flat: the HUD
    // Gauge tiles as screen-space rectangles (flat::place_tile): left group to the left edge of the safe width, right group to the right, centre items stay on the 4:3 box.
    // A full-screen 2D layer in flight (mission results) is the whole panel in one 4:3 box. Inside the render pass, after the world.
    void flat_quad_vp(float cx, float cy, float w, float h, float *m) const {   // unit quad (+-0.5, y up) -> a rectangle of the render target, centre and size in pixels, y down
        const float W = static_cast<float>(eyes_[0].w), H = static_cast<float>(eyes_[0].h);
        std::memset(m, 0, 16 * sizeof(float));
        m[0] = 2.0f * w / W, m[12] = 2.0f * cx / W - 1.0f;
        m[5] = -2.0f * h / H, m[13] = 2.0f * cy / H - 1.0f;
        m[14] = 0.5f, m[15] = 1.0f;
    }
    int flat_pop_grp_ = 0;                  // skyo_flat4: the pop-up's group (-1 left, 0 centre, 1 right), set when it appears
    Clock::time_point flat_pop_seen_{};     // the last present that drew the pop-up
    void record_flat_hud() {
        if (!panel_active()) return;
        const float W = static_cast<float>(eyes_[0].w), H = static_cast<float>(eyes_[0].h);
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &ov_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u << 10));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &panel_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);   // linear, clamp
        PushConstants pc{};
        pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
        if (!sphere_layout_ || fullscreen_now() || !tiles_valid_) {   // one panel in the 4:3 box (also the panel layout without tiles)
            if (sphere_layout_ && !fullscreen_now()) return;           // tiles not drawn yet: nothing rather than the wrong picture
            if (skyo::hudcfg::hide_all() && mesh_->flight && !fullscreen_now()) return;   // HIDE ALL in the panel layout
            const flat::Rect r = flat::fit_rect(static_cast<int>(W), static_cast<int>(H), 4.0 / 3.0);
            const double sc = fset_.hud_scale;
            const float w = static_cast<float>(r.w * sc), h = static_cast<float>(r.h * sc);
            flat_quad_vp(W * 0.5f, H * 0.5f, w, h, pc.vp);
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, 6, 1, 3, 0);
            return;
        }
        static const bool hm = skyo::hudcfg::menu_on();   // B116 SKYO_HUD_MENU
        for (std::size_t i = 0; i < gauges_.size() && i < static_cast<std::size_t>(kMaxGauges); ++i) {
            if (!gauges_[i].on || skyo::hudcfg::hide_all()) continue;
            if (new_tile(gauges_[i].name) && !((mesh_->owner_mask >> i) & 1u)) continue;   // HUD2: the mission / checkpoint / catch-all tile has no pass (and no picture) in a field where the game draws nothing for it
            if (i < tile_set_.size()) vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &tile_set_[i], 0, nullptr);
            Gauge gm = gauges_[i];
            if (new_tile(gm.name)) {
                static unsigned shown_logged = 0;
                const unsigned bit = 1u << (gm.name[0] == 'm' ? 0 : gm.name[0] == 'c' ? 1 : 2);
                if (!(shown_logged & bit)) { shown_logged |= bit; std::fprintf(stderr, "[skyo-flat] HUD2 tile '%s' shown for the first time at field %llu (picture rect %.0f,%.0f-%.0f,%.0f; placed on the 4:3 box, SKYO_VR_HUD_MISSION=0 = no such tile)\n", gm.name, static_cast<unsigned long long>(mesh_->field), gm.x0, gm.y0, gm.x1, gm.y1); }
            }
            if (!std::strcmp(gm.name, "popup")) {   // shown only while the field has pop-up prims; the tile is their bounding box
                if (!popup_now()) continue;
                gm.x0 = std::max(0.0f, mesh_->popup_rect[0] - 2.0f), gm.y0 = std::max(0.0f, mesh_->popup_rect[1] - 2.0f), gm.x1 = std::min(960.0f, mesh_->popup_rect[2] + 2.0f), gm.y1 = std::min(672.0f, mesh_->popup_rect[3] + 2.0f);
                Vertex *ov = reinterpret_cast<Vertex *>(ov_ptr_);
                const float u0 = gm.x0 / 960.0f, u1 = gm.x1 / 960.0f, v0 = gm.y0 / 672.0f, v1 = gm.y1 / 672.0f;
                const float uv[6][2] = {{u0, v0}, {u1, v0}, {u0, v1}, {u1, v0}, {u1, v1}, {u0, v1}};
                for (int k = 0; k < 6; ++k) ov[9 + 6 * i + k].u = uv[k][0], ov[9 + 6 * i + k].v = uv[k][1];
            }
            // the trick-letter group (HUD2) flies over the whole picture: it stays on the 4:3 box where the game drew it (no edge pinning, which would move the letters sideways)
            const bool pin = !(!std::strcmp(gm.name, "popup") && mesh_->trick_group);
            int grp = -9;   // by the rectangle (the skyo_flat3 rule)
            if (fset_.hud_edge) {   // skyo_flat4: the group by the tile's name; the pop-up's group is decided when it appears (by its bounding box) and kept while it shows, so a growing or fading pop-up never jumps between the edge and the box
                grp = flat::tile_group_named(gm.name, gm.x0, gm.x1);
                if (grp == -2) {
                    const auto now_t = Clock::now();
                    if (ms_between(flat_pop_seen_, now_t) > 500.0) {
                        flat_pop_grp_ = flat::tile_group(gm.x0, gm.x1);
                        static unsigned pop_logged = 0;
                        if (pop_logged++ < 60) std::fprintf(stderr, "[skyo-flat] HUD pop-up appears at field %llu (picture rect %.0f,%.0f-%.0f,%.0f): group %s for as long as it shows (SKYO_FLAT_HUD_EDGE=0 = by the rectangle)\n", static_cast<unsigned long long>(mesh_->field), gm.x0, gm.y0, gm.x1, gm.y1, mesh_->trick_group ? "none: trick letters fly over the whole picture and stay on the box" : flat_pop_grp_ < 0 ? "LEFT edge" : flat_pop_grp_ > 0 ? "RIGHT edge" : "CENTRE (box)");
                    }
                    flat_pop_seen_ = now_t;
                    grp = flat_pop_grp_;
                }
            }
            const flat::TilePlace t = flat::place_tile(gm.x0, gm.y0, gm.x1, gm.y1, gm.ml, gm.mt, gm.mr, gm.mb, static_cast<int>(W), static_cast<int>(H), fset_.hud_scale, fset_.hud_safe, pin, grp, hm ? gm.fx : 0.0, hm ? gm.fy : 0.0, hm ? gm.fs : 1.0);   // B116: the HUD page's offset and size (SKYO_HUD_MENU=0: none)
            flat_quad_vp(static_cast<float>(t.cx), static_cast<float>(t.cy), static_cast<float>(t.w), static_cast<float>(t.h), pc.vp);
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            vkCmdDraw(cmd_, 6, 1, 9 + 6 * static_cast<std::uint32_t>(i), 0);
            if (banner_valid_ && !std::strcmp(gm.name, "warning")) {   // B154: the banner's own picture: the warning tile's px-per-picture-px (hud scale and the user's size about the tile's centre included), extended
                const double kx = t.w / (gm.x1 - gm.x0 + gm.ml + gm.mr), ky = t.h / (gm.y1 - gm.y0 + gm.mt + gm.mb);
                const double rcx = (gm.x0 - gm.ml + gm.x1 + gm.mr) * 0.5, rcy = (gm.y0 - gm.mt + gm.y1 + gm.mb) * 0.5;
                flat_quad_vp(static_cast<float>(t.cx + ((kBannerPic[0] + kBannerPic[2]) * 0.5 - rcx) * kx), static_cast<float>(t.cy + ((kBannerPic[1] + kBannerPic[3]) * 0.5 - rcy) * ky),
                             static_cast<float>((kBannerPic[2] - kBannerPic[0]) * kx), static_cast<float>((kBannerPic[3] - kBannerPic[1]) * ky), pc.vp);
                vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
                vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &banner_set_, 0, nullptr);
                vkCmdDraw(cmd_, 6, 1, 3, 0);
            }
        }
        flat_remainder(pc);
    }

    // The "remainder" (docs\HUD_LAYOUT.md): every 2D prim of the flight HUD that no gauge tile owns (target markers, arrows, mission text, new warnings): its own picture (the last of the tile
    // pictures: the prims with owner 255), drawn as one panel in the 4:3 box, so each item sits at its original place relative to the 3D picture, unstretched, and no gauge is drawn twice.
    // SKYO_FLAT_REMAINDER=0 = off.
    void flat_remainder(PushConstants pc) {
        static const bool on = !std::getenv("SKYO_FLAT_REMAINDER") || std::getenv("SKYO_FLAT_REMAINDER")[0] != '0';
        const std::size_t ng = std::min<std::size_t>(gauges_.size(), static_cast<std::size_t>(kMaxGauges));
        if (!on || tile_set_.size() <= ng || skyo::hudcfg::hide_all()) return;
        const float W = static_cast<float>(eyes_[0].w), H = static_cast<float>(eyes_[0].h);
        const flat::Rect r = flat::fit_rect(static_cast<int>(W), static_cast<int>(H), 4.0 / 3.0);
        flat_quad_vp(W * 0.5f, H * 0.5f, static_cast<float>(r.w * fset_.hud_scale), static_cast<float>(r.h * fset_.hud_scale), pc.vp);
        vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &tile_set_[ng], 0, nullptr);
        vkCmdDraw(cmd_, 6, 1, 3, 0);
    }

    // ------------------------------------------------------------------------------------------------ flat: test output
    void flat_make_readback(VkDeviceSize bytes) {   // test output only: a host-visible copy target for the whole presented picture, and the 64 x 36 thumbnail
        if (bytes > flat_rb_cap_) {
            if (flat_rb_) vkDestroyBuffer(dev_, flat_rb_, nullptr), vkFreeMemory(dev_, flat_rb_mem_, nullptr);
            flat_rb_cap_ = bytes;
            make_buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, flat_rb_, flat_rb_mem_, reinterpret_cast<void **>(&flat_rb_ptr_));
        }
        if (!thumb_buf_) {
            make_buffer(64 * 36 * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT, thumb_buf_, thumb_buf_mem_, reinterpret_cast<void **>(&thumb_ptr_));
            make_image(64, 36, VK_FORMAT_R8G8B8A8_SRGB, VK_SAMPLE_COUNT_1_BIT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT, thumb_img_, thumb_mem_, thumb_view_);
        }
    }
    VkDeviceSize flat_rb_cap_ = 0;
    VkImageView thumb_view_ = VK_NULL_HANDLE;

    void flat_write_ppm(const std::vector<std::uint8_t> &bgra, std::uint32_t w, std::uint32_t h, const char *what, const FlatMeta &m) {
        char name[600];
        std::snprintf(name, sizeof name, "%s/%s_p%06llu_%s_f%llu_t%u.ppm", fset_.dump_dir, what, static_cast<unsigned long long>(m.present), m.src == 2 ? "menu" : m.src ? "ours" : "pnr", static_cast<unsigned long long>(m.field), m.tag);
        if (std::FILE *f = std::fopen(name, "wb")) {
            std::fprintf(f, "P6\n%u %u\n255\n", w, h);
            std::vector<std::uint8_t> row(static_cast<std::size_t>(w) * 3);
            const bool bgr = sc_fmt_ == VK_FORMAT_B8G8R8A8_SRGB;
            for (std::uint32_t y = 0; y < h; ++y) {
                const std::uint8_t *s = bgra.data() + static_cast<std::size_t>(y) * w * 4;
                for (std::uint32_t x = 0; x < w; ++x) row[x * 3] = s[x * 4 + (bgr ? 2 : 0)], row[x * 3 + 1] = s[x * 4 + 1], row[x * 3 + 2] = s[x * 4 + (bgr ? 0 : 2)];
                std::fwrite(row.data(), 1, row.size(), f);
            }
            std::fclose(f);
        }
    }

    // after the frame fence: read what the last present copied out (thumbnail every frame; the full picture when asked), log it, and handle the hand-over pictures
    void flat_collect() {
        if (!flat_thumb_pending_ && !flat_dump_pending_) return;
        const FlatMeta m = flat_meta_;
        double r = 0, g2 = 0, b = 0;
        if (flat_thumb_pending_) {
            const bool bgr = false;   // the thumbnail is R8G8B8A8
            (void)bgr;
            for (int i = 0; i < 64 * 36; ++i) r += thumb_ptr_[i * 4], g2 += thumb_ptr_[i * 4 + 1], b += thumb_ptr_[i * 4 + 2];
            r /= 64 * 36, g2 /= 64 * 36, b /= 64 * 36;
            if (flat_trace_) {
                std::fprintf(flat_trace_, "%llu %.3f %d %llu %u %d %llu %.1f %.1f %.1f\n", static_cast<unsigned long long>(m.present), ms_between(start_time_, Clock::now()), m.src, static_cast<unsigned long long>(m.field), m.tag,
                             g_flat.skip_want.load() ? 1 : 0, static_cast<unsigned long long>(g_flat.asked_field.load()), r, g2, b);
                if (flat_trace_prims_ && mesh_ && mesh_->field == m.field) std::fprintf(flat_trace_, "#mesh field %llu records %u drawn %u sky %u\n", static_cast<unsigned long long>(mesh_->field), mesh_->st.recs, mesh_->st.prims, mesh_->st.sky_prims);   // SKYO_FLAT_TRACE_PRIMS=1 (test only)
            }
            flat_thumb_pending_ = false;
        }
        if (flat_dump_pending_ && fset_.dump_dir) {
            const std::size_t bytes = static_cast<std::size_t>(flat_ring_w_) * flat_ring_h_ * 4;
            std::vector<std::uint8_t> cur(flat_rb_ptr_, flat_rb_ptr_ + bytes);
            const bool change = flat_ring_on_ && flat_src_prev_ >= 0 && flat_src_prev_ != m.src;
            if (change) {   // the three pictures before the hand-over, then the next three after it
                const int seq = ++flat_dump_seq_;
                for (int k = 0; k < flat_ring_n_ && k < 3; ++k) {
                    const int idx = (flat_ring_n_ - 1 - k + 3 * 1000) % 3;
                    char what[32];
                    std::snprintf(what, sizeof what, "hand%02d_before%d", seq, k + 1);
                    flat_write_ppm(flat_ring_[idx], flat_ring_w_, flat_ring_h_, what, flat_ring_meta_[idx]);
                }
                flat_post_left_ = 3;
                flat_dump_seq_ = seq;
            }
            if (flat_post_left_ > 0) {
                char what[32];
                std::snprintf(what, sizeof what, "hand%02d_after%d", flat_dump_seq_, 4 - flat_post_left_);
                flat_write_ppm(cur, flat_ring_w_, flat_ring_h_, what, m);
                --flat_post_left_;
            }
            if (flat_want_full_) {
                flat_write_ppm(cur, flat_ring_w_, flat_ring_h_, flat_snap_what_.empty() ? "pic" : flat_snap_what_.c_str(), m);
                flat_snap_what_.clear();
                flat_want_full_ = false;
            }
            const int slot = flat_ring_n_ % 3;
            flat_ring_[slot].swap(cur);
            flat_ring_meta_[slot] = m;
            ++flat_ring_n_;
            flat_dump_pending_ = false;
        }
        flat_src_prev_ = m.src;
    }

    // ------------------------------------------------------------------------------------------------ flat: pacing
    void flat_sleep_until(Clock::time_point t) {
        for (;;) {
            const double left = ms_between(Clock::now(), t);
            if (left <= 0.0 || g.stop.load()) return;
            if (left > 2.0) {
#ifdef _WIN32
                if (!flat_timer_) flat_timer_ = CreateWaitableTimerExW(nullptr, nullptr, 0x2 /*CREATE_WAITABLE_TIMER_HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
                if (flat_timer_) {
                    LARGE_INTEGER due;
                    due.QuadPart = -static_cast<LONGLONG>((left - 1.5) * 10000.0);
                    SetWaitableTimer(flat_timer_, &due, 0, nullptr, nullptr, FALSE);
                    WaitForSingleObject(flat_timer_, 50);
                } else {
                    Sleep(1);
                }
#else
                std::this_thread::sleep_for(std::chrono::duration<double, std::milli>(left - 1.5));
#endif
            } else {
                std::this_thread::yield();
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ flat: the loop
    void flat_pump_mesh_for_gate() {   // newest builder mesh -> the gate (also the ones feed() will not take)
        std::shared_ptr<const Mesh> m;
        {
            std::lock_guard<std::mutex> l(g.m);
            m = g.latest;
        }
        if (m && m->field != flat_last_gate_field_) {
            flat_last_gate_field_ = m->field;
            gate_->mesh(m->field, m->flight_known, m->flight);
            ovl_note_mesh(*m);   // B69 (log only)
            menu_newest_menu_ = m->flight_known && !m->flight && m->hud;   // B60: the newest non-flight mesh is the menu picture's candidate
            if (menu_newest_menu_) menu_cand_ = m;
            const bool fl = m->flight_known && m->flight;
            if (flat_prev_flight_ && m->flight_known && !fl) flat_first_nf_ = m->field;   // the pause or the end begins here (the flag is known late: see the roll-back below)
            if (fl) flat_prev_flight_ = true, flat_rolled_ = false;
            else if (m->flight_known) flat_prev_flight_ = false;
        }
    }

    // surface lost (or SKYO_FLAT_TEST_SURFACELOSS=<present>[,<present>...]: the same steps on purpose, for the test): everything that hangs on the surface goes, a new surface and swapchain follow
    void flat_remake_surface(const char *why) {
        vkDeviceWaitIdle(dev_);
        for (VkSemaphore s : sc_done_) vkDestroySemaphore(dev_, s, nullptr);
        sc_done_.clear();
        if (acq_sem_) vkDestroySemaphore(dev_, acq_sem_, nullptr), acq_sem_ = VK_NULL_HANDLE;
        if (sc_) vkDestroySwapchainKHR(dev_, sc_, nullptr), sc_ = VK_NULL_HANDLE;
        vkDestroySurfaceKHR(inst_, surf_, nullptr), surf_ = VK_NULL_HANDLE;
        std::fprintf(stderr, "[skyo-flat] %s: making a new surface and swapchain (present %llu)\n", why, static_cast<unsigned long long>(flat_presents_));
        create_surface(g_flat.hwnd.load());
        sc_dirty_ = true;
    }

    void loop_flat() {
        gate_ = std::make_shared<flat::Gate>(fset_.enter_n, fset_.leave_n, fset_.warm, fset_.margin);
        if (const char *t = env("SKYO_FLAT_TRACE")) {
            flat_trace_ = std::fopen(t, "w");
            if (flat_trace_) std::fprintf(flat_trace_, "# present ms src(0=pnr,1=ours) mesh_field pnr_tag skip_want gs_field mean_r mean_g mean_b (64x36 thumbnail of the presented picture)\n");
        }
        if ((fset_.dump_dir || flat_trace_) && sc_ext_.width) flat_make_readback(static_cast<VkDeviceSize>(sc_ext_.width) * sc_ext_.height * 4);
        if (fset_.dump_fields) {
            const char *q = fset_.dump_fields;
            while (*q) {
                char *end = nullptr;
                const unsigned long long v = std::strtoull(q, &end, 10);
                if (end == q) break;
                flat_dump_fields_.push_back(v);
                q = end;
                while (*q == ',' || *q == ' ') ++q;
            }
        }
        // the original camera everywhere: the game's own culling is widened to the window's aspect (published each frame from the window size and the newest mesh's focal length)
        flat_margin_user_ = std::getenv("SKYO_VR_GAMEFOV_MARGIN_DEG") != nullptr;
        g.steer_ready = 1;
        std::fprintf(stderr, "[skyo-flat] loop start: FOV x%.2f, scale %.2f, MSAA %ux, HUD scale %.2f safe %.3f (x window height), gate enter %d leave %d warm %d margin %d, vsync %d limit %.0f\n", fset_.fov, fset_.scale, unsigned(samples_), fset_.hud_scale, fset_.hud_safe,
                     fset_.enter_n, fset_.leave_n, fset_.warm, fset_.margin, fset_.vsync ? 1 : 0, fset_.limit_hz);
        flat_stat_t_ = Clock::now();
        flat_next_ = Clock::now();
        std::uint64_t last_fovlog = 0;
        flat_menu_init();
        while (!g.stop.load()) {
            const auto t_loop = Clock::now();
            if (!fset_.vsync && fset_.limit_hz > 1.0) {
                flat_next_ += std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1.0 / fset_.limit_hz));
                if (flat_next_ < t_loop - std::chrono::milliseconds(100)) flat_next_ = t_loop;   // we fell far behind: do not burst
                flat_sleep_until(flat_next_);
            }
            if (const char *tl = std::getenv("SKYO_FLAT_TEST_SURFACELOSS")) {
                static std::vector<std::uint64_t> at;
                static bool parsed = false;
                if (!parsed) { parsed = true; for (const char *c = tl; *c;) { char *e2 = nullptr; const unsigned long long v = std::strtoull(c, &e2, 10); if (e2 == c) break; at.push_back(v); c = e2; while (*c == ',') ++c; } }
                if (std::find(at.begin(), at.end(), flat_presents_) != at.end()) flat_remake_surface("TEST: surface loss simulated");
            }
#ifndef _WIN32
            if (g_flat.win_w.load() <= 0 || g_flat.win_h.load() <= 0) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }   // minimised (B181: a Wayland surface does not say so)
#endif
            // the swapchain follows the window (minimised = nothing to do; a resize makes a new one; the picture of the last frame stays on the screen meanwhile)
            if (!sc_ || sc_dirty_) {
                if (!create_swapchain()) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }
            } else {
                VkSurfaceCapabilitiesKHR caps{};
                if (vkGetPhysicalDeviceSurfaceCapabilitiesKHR(gpu_, surf_, &caps) == VK_SUCCESS) {
#ifndef _WIN32
                    if (caps.currentExtent.width == 0xFFFFFFFFu) {   // Wayland: the size is the window's own, so a resize is seen here (B181)
                        const std::uint32_t ww = static_cast<std::uint32_t>(std::max(0, g_flat.win_w.load())), wh = static_cast<std::uint32_t>(std::max(0, g_flat.win_h.load()));
                        if (ww && wh && (std::clamp(ww, caps.minImageExtent.width, caps.maxImageExtent.width) != sc_ext_.width || std::clamp(wh, caps.minImageExtent.height, caps.maxImageExtent.height) != sc_ext_.height)) sc_dirty_ = true;
                    }
#endif
                    if (caps.currentExtent.width == 0 || caps.currentExtent.height == 0) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; }
                    if (caps.currentExtent.width != 0xFFFFFFFFu && (caps.currentExtent.width != sc_ext_.width || caps.currentExtent.height != sc_ext_.height)) sc_dirty_ = true;
                }
                if (sc_dirty_) { vkDeviceWaitIdle(dev_); if (!create_swapchain()) { std::this_thread::sleep_for(std::chrono::milliseconds(20)); continue; } }
            }
            const std::uint32_t tw = static_cast<std::uint32_t>(std::lround(sc_ext_.width * fset_.scale)), th = static_cast<std::uint32_t>(std::lround(sc_ext_.height * fset_.scale));
            if (eyes_[0].images.empty() || ((tw + 1) & ~1u) != eyes_[0].w || ((th + 1) & ~1u) != eyes_[0].h) create_flat_targets(sc_ext_.width, sc_ext_.height);

            // the frame that used this command buffer, semaphore and read-back last must be finished: the previous one (SKYO_FLAT_FRAMES=1) or the one before it (2)
            fl_swap_frame();   // B280
            ec_keys();   // B279
            const auto t_f0 = Clock::now();
            vk_check(vkWaitForFences(dev_, 1, &fence_, VK_TRUE, UINT64_MAX), "vkWaitForFences");
            const double ec_fence_now = ms_between(t_f0, Clock::now());
            flat_fence_ms_.add(ec_fence_now);
            if (fl_started_ != Clock::time_point{}) fl_age_ms_.add(ms_between(fl_started_, Clock::now())), fl_started_ = {};   // B280: from a picture's sample to its GPU work being seen finished
            if (skyo::rpt::box().state.load(std::memory_order_relaxed) == skyo::rpt::kRecorded) fl_drain();   // B280: a report picture is read by the next begin_cmd
            if (ec_gpu_pending_) {   // the last submission is finished: its GPU time, and the line that waited for it
                ec_gpu_read();
                ec_interval_print();
            }
            const auto t_c0 = Clock::now();
            flat_collect();
            cloud_poll();   // B242
            flat_coll_ms_.add(ms_between(t_c0, Clock::now()));
            std::uint32_t idx = 0;
            const auto t_a0 = Clock::now();
            {
                const VkResult ar = vkAcquireNextImageKHR(dev_, sc_, 250ull * 1000 * 1000, acq_sem_, VK_NULL_HANDLE, &idx);
                if (ar == VK_ERROR_OUT_OF_DATE_KHR) { sc_dirty_ = true; continue; }
                if (ar == VK_TIMEOUT || ar == VK_NOT_READY) continue;
                if (ar == VK_ERROR_SURFACE_LOST_KHR) { flat_remake_surface("the window surface was lost"); continue; }
                if (ar != VK_SUCCESS && ar != VK_SUBOPTIMAL_KHR) fail("vkAcquireNextImageKHR failed: VkResult " + std::to_string(int(ar)));
                if (ar == VK_SUBOPTIMAL_KHR) sc_dirty_ = true;   // drawn this frame, the next one makes a new swapchain
            }
            const double ec_acq_now = ms_between(t_a0, Clock::now());
            flat_acq_ms_.add(ec_acq_now);
            begin_cmd();   // (waits the fence again: signalled already) resets it and starts the command buffer
            ec_gpu_begin();   // B279
            const std::uint64_t ec_mesh0 = flat_new_mesh_;
            bool changed = false;
            const auto t_feed0 = Clock::now();
            flat_pump_mesh_for_gate();
            feed(changed);
            stale_ = !mesh_;
            if (mesh_ && changed && mesh_->field != flat_last_mesh_field_) ++flat_new_mesh_, flat_last_mesh_field_ = mesh_->field;
            // PNR's newest picture
            {
                flat::Mailbox::View v;
                if (g_flat.pic.take(pnr_seq_, v)) {
                    pnr_seq_ = v.seq, pnr_tag_ = v.tag, pnr_have_ = true;
                    flat_pnr_upload(v);
                    flat_sides_from_pnr(v);   // B60: the picture's own edge, for the side areas
                    g_flat.pic.release();
                    ++flat_new_pnr_;
                }
            }
            flat_feed_ms_.add(ms_between(t_feed0, Clock::now()));
            const bool ours_ready = mesh_ && mesh_->hud && mesh_->flight && mesh_->flight_known && !mesh_->verts.empty() && todo_.empty();
            const flat::Gate::Out go = gate_->step(ours_ready, g_flat.asked_field.load(), pnr_have_, pnr_tag_, g_flat.hist);
            g_flat.skip_want.store(go.skip_want, std::memory_order_release);
            if (fset_.gate_log && (go.entered || go.left_start || go.left_done)) {
                std::fprintf(stderr, "[skyo-flat] hand-over %s: present %llu, mesh field %llu, GS field %llu, PNR picture tag %u, skip3d %d, missing-texture draws so far %llu\n",
                             go.entered ? "PNR -> OURS (flight)" : go.left_start ? "leaving flight: skip released, our last picture held" : "OURS -> PNR (a complete PNR picture arrived)", static_cast<unsigned long long>(flat_presents_),
                             static_cast<unsigned long long>(mesh_ ? mesh_->field : 0), static_cast<unsigned long long>(g_flat.asked_field.load()), pnr_tag_, go.skip_want ? 1 : 0, static_cast<unsigned long long>(missing_tex_draws_));
            }
            // flight ends (pause, game over, results): the last flight meshes already carry the start of the game's overlay (the flight flag is known about 2 fields late), so the picture held
            // until PNR's own picture is complete is an older one, 4 fields before the first non-flight mesh (SKYO_FLAT_ROLLBACK=0 = hold the newest)
            // SKYO_FLAT_HOLD_FIX (default 1; 0 = the old behaviour, the roll-back below). Cause of the flicker at the pause and before the results menu (proved with consecutive pictures, docs\FLAT_MODE.md): the flight flag
            // is known 2 fields late, so the last 2 flight meshes already carry the first (faint) fields of the game's overlay and are shown (the overlay appears); at the gate's decision to leave, the roll-back swapped them for
            // an older mesh without the overlay for 4 to 9 pictures (the overlay disappears); then PNR's own picture arrived with the overlay (it returns). With the fix the newest flight mesh stays up until PNR's picture
            // is complete, so the overlay appears once and stays (SKYO_FLAT_ROLLBACK is only looked at when the fix is off).
            static const bool hold_fix = !std::getenv("SKYO_FLAT_HOLD_FIX") || std::getenv("SKYO_FLAT_HOLD_FIX")[0] != '0';
            if (go.left_start && !flat_rolled_) {
                static const bool rb = !std::getenv("SKYO_FLAT_ROLLBACK") || std::getenv("SKYO_FLAT_ROLLBACK")[0] != '0';
                flat_rolled_ = true;
                if (hold_fix) std::fprintf(stderr, "[skyo-flat] flight ended: holding the newest flight mesh, field %llu (first non-flight mesh %llu), until PNR's picture is complete (SKYO_FLAT_HOLD_FIX=0 = the old roll-back)\n", static_cast<unsigned long long>(mesh_ ? mesh_->field : 0), static_cast<unsigned long long>(flat_first_nf_));
                else if (rb) {
                    for (auto it = flat_ring_m_.rbegin(); it != flat_ring_m_.rend(); ++it)
                        if ((*it)->field + 4 <= flat_first_nf_) {
                            if ((*it).get() != mesh_.get()) { mesh_ = *it; upload_mesh_vb(); }
                            std::fprintf(stderr, "[skyo-flat] flight ended: holding the mesh of field %llu (4 fields before the first non-flight one, %llu)\n", static_cast<unsigned long long>(mesh_->field), static_cast<unsigned long long>(flat_first_nf_));
                            break;
                        }
                }
            }
            bool ours = go.show == flat::Gate::kOurs && mesh_;
            flat_sides_poll();
            const bool pz_force = pz_step(go.show == flat::Gate::kOurs);   // B78 (SKYO_PAUSE_OURS): the game's pause in our look: the held flight frame, the pause UI on top
            if (pz_force) ours = true;
            bool menu_show = pz_force ? false : flat_menu_step(go.show == flat::Gate::kOurs);   // B60: ours = our own menu picture (SKYO_FLAT_MENU3D)
            if (skyo::opt::enabled()) { if (skyo::opt::g_open.load()) ovl_flat_force(ours, menu_show); else ovl_preview_picked_ = false; skyo::opt::g_flat_menu_pic.store(menu_show && !pz_force); }   // B69: the PC OPTIONS menu is open: the frozen flight picture behind it, or our menu picture on black

            // ---- the picture
            const flat::Rect full{0, 0, static_cast<int>(sc_ext_.width), static_cast<int>(sc_ext_.height)};
            if (flat_hold_max_ < 0) { const char *e = std::getenv("SKYO_FLAT_HOLD_MAX"); flat_hold_max_ = e ? std::max(0, std::atoi(e)) : 60; if (const char *m = std::getenv("SKYO_FLAT_HOLD_MS")) flat_hold_ms_ = std::max(0, std::atoi(m)); std::fprintf(stderr, "[skyo-flat] hold of the last good picture (B62): at most %d ms and %d presents in a row (SKYO_FLAT_HOLD_MS, SKYO_FLAT_HOLD_MAX; 0 = off)\n", flat_hold_ms_, flat_hold_max_); }
            bool hold = false;
            {
                static const bool hold_sky = !skyo::opt::env_is0("SKYO_FLAT_HOLD_SKY");   // B77 (FAULT 38b): SKYO_FLAT_HOLD_SKY=0 = as B76. A valid own craft (Sports / UFO hull, drawn by us, not in `world`) is content: a climb with sky only is a real picture, not a field for the hold
                const bool has3d = mesh_ && (!mesh_->world.empty() || !mesh_->sky.empty() || !mesh_->land_game.empty() || (hold_sky && mesh_->ufo.valid));
                const bool bare_ours = ours && !has3d;   // our picture of a flight mesh the game drew without any world: HUD on black
                const bool early_pnr = !pz_force && go.show == flat::Gate::kPnr && !menu_show && gate_->flight_run() > 0 && mesh_ && mesh_->flight && mesh_->flight_known;   // the game is in flight, ours not ready: PNR's picture has no 3D here
                const int cat = bare_ours ? 1 : early_pnr ? 2 : 0;
                const double held_ms = flat_hold_n_ > 0 ? ms_between(flat_hold_t0_, Clock::now()) : 0.0;
                const bool over = flat_hold_n_ >= flat_hold_max_ || held_ms >= flat_hold_ms_;
                if (!cat) flat_hold_block_ = false;
                if (cat && flat_hold_ok_ && !over && !flat_hold_block_) {
                    hold = true;
                    if (flat_hold_n_ == 0) flat_hold_start_ = flat_presents_, flat_hold_t0_ = Clock::now();
                    ++flat_hold_n_, ++flat_hold_total_, flat_hold_cat_ = cat;
                } else if (flat_hold_n_ > 0) {
                    flat_hold_longest_ = std::max<std::uint64_t>(flat_hold_longest_, static_cast<std::uint64_t>(flat_hold_n_)), flat_hold_longest_ms_ = std::max(flat_hold_longest_ms_, held_ms);
                    if (++flat_hold_events_ <= 60)
                        std::fprintf(stderr, "[skyo-flat] hold ended: %d presents, %.0f ms (%s), presents %llu..%llu, now %s | mesh field %llu GS field %llu, ours ready %d, 3D in mesh %d%s\n", flat_hold_n_, held_ms, flat_hold_cat_ == 1 ? "flight field without a world" : "flight begun, our picture not ready",
                                     static_cast<unsigned long long>(flat_hold_start_), static_cast<unsigned long long>(flat_presents_ - 1), ours ? "ours" : menu_show ? "menu" : "PNR", static_cast<unsigned long long>(mesh_ ? mesh_->field : 0), static_cast<unsigned long long>(g_flat.asked_field.load()), ours_ready ? 1 : 0, has3d ? 1 : 0,
                                     cat ? " | STOPPED BY THE LIMIT" : "");
                    if (cat) flat_hold_block_ = true;
                    flat_hold_n_ = 0;
                }
                if (std::getenv("SKYO_FLAT_PRES_LOG")) {   // test: one line each time the kind of picture changes
                    const int pc = hold ? 10 + cat : ours ? (has3d ? 20 : 21) : menu_show ? 30 : 40;
                    if (pc != flat_prescat_) {
                        flat_prescat_ = pc;
                        std::fprintf(stderr, "[skyo-flat] present %llu: %s | mesh field %llu flight %d known %d hud %d verts %zu world %zu sky %zu land %zu todo %zu fade %zu | gate %s skyskip %d | GS field %llu PNR tag %u\n", static_cast<unsigned long long>(flat_presents_),
                                     hold ? (cat == 1 ? "HELD (no world)" : "HELD (ours not ready)") : ours ? (has3d ? "ours" : "ours WITHOUT WORLD") : menu_show ? "menu" : "PNR picture",
                                     static_cast<unsigned long long>(mesh_ ? mesh_->field : 0), mesh_ ? mesh_->flight : 0, mesh_ ? mesh_->flight_known : 0, mesh_ ? mesh_->hud : 0, mesh_ ? mesh_->verts.size() : 0, mesh_ ? mesh_->world.size() : 0, mesh_ ? mesh_->sky.size() : 0,
                                     mesh_ ? mesh_->land_game.size() : 0, todo_.size(), mesh_ ? mesh_->fade.size() : 0, go.show == flat::Gate::kOurs ? "ours" : "PNR", go.skip_want ? 1 : 0, static_cast<unsigned long long>(g_flat.asked_field.load()), pnr_tag_);
                    }
                }
            }
            if (hold) {
                flat_barrier(sc_img_[idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                flat_blit(eyes_[0].images[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, eyes_[0].w, eyes_[0].h, sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, full);
                ++flat_pnr_;
            } else if (ours) {
                if (hud_.on && mesh_->hud && (flat_panel_field_ != mesh_->field || !panel_ready_ || rpt_panel_dirty_)) {
                    record_panel(false);
                    rpt_panel_dirty_ = false;
                    flat_panel_field_ = mesh_->field;
                }
                cockpit_frame_begin();
                const double aspect = static_cast<double>(sc_ext_.width) / static_cast<double>(sc_ext_.height);
                const double tv = flat::view_half_tan_v(mesh_->fy, fset_.fov), thh = tv * aspect;
                XrFovf fov{-static_cast<float>(std::atan(thh)), static_cast<float>(std::atan(thh)), static_cast<float>(std::atan(tv)), -static_cast<float>(std::atan(tv))};
                std::array<Mat4, 2> proj, view, sky, view_own, view_sh, view_tr;
                proj[0] = projection(fov, 0.05f, host_far_plane());
                const Mat4 a4 = anchor4();
                fl_started_ = Clock::now();   // B280
                const double ec_target = static_cast<double>(now_ns()) + sm_dpred_ms_ * 1e6;
                const double ec_t = ec_time(ec_target);   // B279 SKYO_FLAT_EVEN_CLOCK: an even sample time under vsync
                smooth_frame(ec_t);   // SKYO_VR_SMOOTH (flat3): the world at the present's time; sm_active_ / sm_D_ / the own aircraft's and the shadow's matrices
                if (ovl_preview_now() || pz_force) sm_active_ = false;   // B69: the frozen preview picture is not predicted (B78: nor the held pause picture)
                ec_note(ec_target, ec_t, ec_fence_now);
                view[0] = a4, sky[0] = view[0], view_own[0] = view_sh[0] = view_tr[0] = a4;
                if (sm_active_) {
                    view[0] = mul(sm_D_, a4), sky[0] = mul(sm_Drot_, a4);
                    if (sm_own_pose_) view_own[0] = mul(sm_Down_, a4), view_sh[0] = mul(sm_Dsh_, a4), view_tr[0] = mul(sm_Dtr_, a4);
                }
                proj[1] = proj[0], view[1] = view[0], sky[1] = sky[0], view_own[1] = view_own[0], view_sh[1] = view_sh[0], view_tr[1] = view_tr[0];
                {   // the game's own culling is widened by SKYO_FLAT_CULL_MARGIN beyond the view, but kept under the GS coordinate range (half angle <= ~77 deg): objects at the edge never pop
                    const float half_h = static_cast<float>(std::atan(thh) * 57.29578);
                    const float m = std::max(0.0f, std::min(static_cast<float>(fset_.cull_margin_deg), 76.0f - half_h));
                    if (!flat_margin_user_ && std::fabs(m - flat_margin_now_) > 0.01f) { char b[32]; std::snprintf(b, sizeof b, "%.3f", m); _putenv_s("SKYO_VR_GAMEFOV_MARGIN_DEG", b); flat_margin_now_ = m; }
                    if (!flat_margin_user_ && fset_.cull_margin_v_deg >= 0.0) {   // skyo_flat4b: its own (larger) margin for the top and bottom
                        const float half_v = static_cast<float>(std::atan(tv) * 57.29578), mv = std::max(0.0f, std::min(static_cast<float>(fset_.cull_margin_v_deg), 76.0f - half_v));
                        if (std::fabs(mv - flat_margin_v_now_) > 0.01f) { char b[32]; std::snprintf(b, sizeof b, "%.3f", mv); _putenv_s("SKYO_VR_GAMEFOV_MARGIN_V_DEG", b); flat_margin_v_now_ = mv; }
                    }
                }
                if (std::fabs(static_cast<float>(std::atan(thh) * 57.29578)) > 0.0f) publish_game_fov(static_cast<float>(std::atan(thh) * 57.29578), static_cast<float>(std::atan(tv) * 57.29578));
                if (last_fovlog == 0) {
                    last_fovlog = 1;
                    std::fprintf(stderr, "[skyo-flat] camera: vertical half angle %.2f deg (focal fy %.1f, FOV x%.2f), horizontal half angle %.2f deg for the %ux%u window\n", std::atan(tv) * 57.29578, static_cast<double>(mesh_->fy), fset_.fov,
                                 std::atan(thh) * 57.29578, sc_ext_.width, sc_ext_.height);
                }
                if (mesh_) age_fields_.add(static_cast<double>(g.newest_field.load() - mesh_->field));
                if (std::FILE *tf = smooth::trace_file()) {   // SKYO_VR_SMOOTH_TRACE (test): this present's mesh and sample
                    std::lock_guard<std::mutex> tl(smooth::trace_mutex());
                    std::fprintf(tf, "F %llu %.3f %llu %.5f %d %d %u %.0f\n", static_cast<unsigned long long>(flat_presents_), static_cast<double>(now_ns()) / 1e6, static_cast<unsigned long long>(mesh_->field), sm_phi_, sm_active_ ? 1 : 0, sm_own_pose_ ? 1 : 0, mesh_->mode, sm_newest_);
                }
                ghost_prepare(a4, {identity(), identity()});   // B113 SKYO_GHOST: nothing unless the switch is on and a ghost pose exists for this field
                const auto t_rec0 = Clock::now();
                record_eyes({0, 0}, proj, view, sky, false, sm_active_ ? &view_own : nullptr, sm_active_ ? &view_sh : nullptr, sm_active_ ? &view_tr : nullptr);
                flat_rec_ms_.add(ms_between(t_rec0, Clock::now()));
                flat_barrier(eyes_[0].images[0], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                             VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                flat_barrier(sc_img_[idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                flat_blit(eyes_[0].images[0], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, eyes_[0].w, eyes_[0].h, sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, full);
                ++flat_ours_;
                flat_hold_ok_ = true;
            } else if (menu_show || flat_sides_on(flat::fit_rect(static_cast<int>(eyes_[0].w), static_cast<int>(eyes_[0].h), 4.0 / 3.0), static_cast<int>(eyes_[0].w))) {   // B60: our menu picture and / or the side areas
                flat_record_menu_target(menu_show, idx);
                if (menu_show) ++menu_shown_; else ++menu_gs_shown_;
                ++flat_pnr_;
                flat_hold_ok_ = true;
            } else {
                flat_barrier(sc_img_[idx], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                VkClearColorValue black{};
                const VkImageSubresourceRange rng{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(cmd_, sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &rng);
                if (pnr_have_ && pnr_layout_ready_) {
                    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
                    mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
                    vkCmdPipelineBarrier(cmd_, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
                    flat_blit(pnr_img_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, pnr_w_, pnr_h_, sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, flat::fit_rect(full.w, full.h, 4.0 / 3.0));
                }
                ++flat_pnr_;
                flat_hold_ok_ = false;
            }
            // ---- test output: a thumbnail of what is presented, a full copy when a dump is wanted
            const std::uint64_t present_no = flat_presents_;
            flat_meta_ = FlatMeta{present_no, menu_show ? menu_pic_field_ : (mesh_ ? mesh_->field : 0), hold ? 4 : ours ? 1 : menu_show ? 2 : 0, pnr_tag_};
            if (skyo::rpt::wanted())   // B146: an in-game report: the finished window picture, whatever path drew it
                rpt_copy(sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, sc_ext_.width, sc_ext_.height, sc_fmt_,
                         skyo::opt::g_field.load(), "window");
            if (flat_rb_ptr_) {
                const bool ring_on = flat_ring_on_;
                bool full_copy = false;
                if (fset_.dump_dir && mesh_ && ours) {
                    while (flat_next_dump_field_ < flat_dump_fields_.size() && mesh_->field >= flat_dump_fields_[flat_next_dump_field_]) ++flat_next_dump_field_, flat_want_full_ = true;
                }
                if (fset_.dump_dir && mesh_ && ours && skyo::snap::left.load() > 0) { skyo::snap::left--; flat_want_full_ = true; flat_snap_what_ = skyo::snap::label; }   // B80 test only
                if (fset_.dump_dir && land_border_left_ > 0 && mesh_ && ours) --land_border_left_, flat_want_full_ = true;   // SKYO_VR_LAND_BORDER_DUMP
                if (fset_.dump_dir && fset_.dump_every > 0 && present_no % static_cast<std::uint64_t>(fset_.dump_every) == 0) flat_want_full_ = true;
                {   // SKYO_FLAT_DUMP_GS=a-b (test only): a full picture of EVERY present while the GS field is in a..b (the consecutive pictures around a hand-over); repeatable: a-b,c-d
                    static std::vector<std::pair<std::uint64_t, std::uint64_t>> rg2;
                    static bool parsed = false;
                    if (!parsed) { parsed = true; if (const char *e = std::getenv("SKYO_FLAT_DUMP_GS")) for (const char *c = e; *c;) { char *e1 = nullptr, *e2 = nullptr; const unsigned long long a = std::strtoull(c, &e1, 10); if (e1 == c) break; const unsigned long long b = *e1 == '-' ? std::strtoull(e1 + 1, &e2, 10) : a; rg2.push_back({a, b}); c = e2 ? e2 : e1; while (*c == ',') ++c; } }
                    const std::uint64_t gf = g_flat.asked_field.load();
                    if (fset_.dump_dir) for (const auto &r2 : rg2) if (gf >= r2.first && gf <= r2.second) flat_want_full_ = true;
                }
                full_copy = fset_.dump_dir && (ring_on || flat_want_full_);
                flat_barrier(sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                if (full_copy) {
                    VkBufferImageCopy rg{};
                    rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {sc_ext_.width, sc_ext_.height, 1};
                    vkCmdCopyImageToBuffer(cmd_, sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, flat_rb_, 1, &rg);
                    flat_ring_w_ = sc_ext_.width, flat_ring_h_ = sc_ext_.height;
                    flat_dump_pending_ = true;
                }
                {   // 64 x 36 thumbnail: blit (filtered) into a small image, then copy it out
                    flat_barrier(thumb_img_, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                    VkImageBlit b{};
                    b.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, b.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                    b.srcOffsets[1] = {static_cast<std::int32_t>(sc_ext_.width), static_cast<std::int32_t>(sc_ext_.height), 1}, b.dstOffsets[1] = {64, 36, 1};
                    vkCmdBlitImage(cmd_, sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, thumb_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &b, VK_FILTER_LINEAR);
                    flat_barrier(thumb_img_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
                    VkBufferImageCopy rg{};
                    rg.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, rg.imageExtent = {64, 36, 1};
                    vkCmdCopyImageToBuffer(cmd_, thumb_img_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, thumb_buf_, 1, &rg);
                    flat_thumb_pending_ = true;
                }
                flat_barrier(sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_READ_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
            } else {
                flat_barrier(sc_img_[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_TRANSFER_WRITE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
            }
            // ---- submit and present
            if (ec_qp_) vkCmdWriteTimestamp(cmd_, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, ec_qp_, 1);
            vk_check(vkEndCommandBuffer(cmd_), "vkEndCommandBuffer");
            const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
            si.waitSemaphoreCount = 1, si.pWaitSemaphores = &acq_sem_, si.pWaitDstStageMask = &wait_stage, si.commandBufferCount = 1, si.pCommandBuffers = &cmd_, si.signalSemaphoreCount = 1, si.pSignalSemaphores = &sc_done_[idx];
            const auto t_sub0 = Clock::now();
            vk_check(vkQueueSubmit(queue_, 1, &si, fence_), "vkQueueSubmit");
            flat_sub_ms_.add(ms_between(t_sub0, Clock::now()));
            ec_gpu_pending_ = ec_qp_ != VK_NULL_HANDLE;
            VkPresentInfoKHR pi{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
            pi.waitSemaphoreCount = 1, pi.pWaitSemaphores = &sc_done_[idx], pi.swapchainCount = 1, pi.pSwapchains = &sc_, pi.pImageIndices = &idx;
            const auto t_p0 = Clock::now();
            const VkResult pr = vkQueuePresentKHR(queue_, &pi);
            flat_pres_ms_.add(ms_between(t_p0, Clock::now()));
            if (pr == VK_ERROR_OUT_OF_DATE_KHR || pr == VK_SUBOPTIMAL_KHR) sc_dirty_ = true;
            else if (pr == VK_ERROR_DEVICE_LOST) fail("the Vulkan device was lost");
            else if (pr != VK_SUCCESS && pr != VK_ERROR_SURFACE_LOST_KHR) fail("vkQueuePresentKHR failed: VkResult " + std::to_string(int(pr)));
            const auto t_after = Clock::now();
            if (flat_last_present_ != Clock::time_point{}) {
                const double iv = ms_between(flat_last_present_, t_after);
                flat_dt_.add(iv);
                if (iv > 12.0) {   // B279
                    if (ms_between(ec_iv_window_, t_after) >= 1000.0) ec_iv_window_ = t_after, ec_iv_count_ = 0;
                    if (ec_iv_count_ < 3) {
                        ++ec_iv_count_;
                        ec_iv_pending_ = true, ec_iv_present_ = flat_presents_, ec_iv_ms_ = iv, ec_iv_fence_ = ec_fence_now, ec_iv_acq_ = ec_acq_now, ec_iv_new_ = flat_new_mesh_ != ec_mesh0, ec_iv_gpu_before_ = ec_gpu_ms_;
                        if (!ec_gpu_pending_) ec_gpu_ms_ = -1.0, ec_interval_print();
                    } else ++ec_iv_skipped_;
                }
            }
            flat_last_present_ = t_after;
            flat_cpu_ms_.add(ms_between(t_loop, t_after));
            ++flat_presents_, ++frames_, ++frames_total_;
            note_mesh_used(0.0);
            flat_stats();
        }
        vkDeviceWaitIdle(dev_);
        fl_free_frame();   // B280
        if (ec_qp_) vkDestroyQueryPool(dev_, ec_qp_, nullptr), ec_qp_ = VK_NULL_HANDLE, ec_gpu_pending_ = false;
        if (flat_trace_) std::fclose(flat_trace_), flat_trace_ = nullptr;
    }

    void flat_stats() {
        const auto now = Clock::now();
        if (ms_between(flat_stat_t_, now) < 5000.0) return;
        const double s = ms_between(flat_stat_t_, now) / 1000.0;
        flat_stat_t_ = now;
        std::fprintf(stderr, "[skyo-flat] pacing: %.1f presents/s, interval ms mean %.2f p50 %.2f p99 %.2f max %.2f, loop cpu ms mean %.2f max %.2f (fence wait mean %.2f max %.2f, acquire %.2f max %.2f, present %.2f max %.2f, feed+mesh upload %.2f max %.2f, record world+HUD %.2f max %.2f, submit %.2f, test readback %.2f) | shown: ours %llu pnr %llu | new meshes %.1f/s, new PNR pictures %.1f/s | skip3d fields %llu, drawn fields %llu | window %ux%u, target %ux%u%s\n",
                     static_cast<double>(flat_dt_.v.size()) / s, flat_dt_.mean(), flat_dt_.pct(0.5), flat_dt_.pct(0.99), flat_dt_.max(), flat_cpu_ms_.mean(), flat_cpu_ms_.max(), flat_fence_ms_.mean(), flat_fence_ms_.max(), flat_acq_ms_.mean(), flat_acq_ms_.max(), flat_pres_ms_.mean(), flat_pres_ms_.max(), flat_feed_ms_.mean(), flat_feed_ms_.max(), flat_rec_ms_.mean(), flat_rec_ms_.max(), flat_sub_ms_.mean(), flat_coll_ms_.mean(), static_cast<unsigned long long>(flat_ours_), static_cast<unsigned long long>(flat_pnr_),
                     static_cast<double>(flat_new_mesh_) / s, static_cast<double>(flat_new_pnr_) / s, static_cast<unsigned long long>(g_flat.skip_fields.load()), static_cast<unsigned long long>(g_flat.draw_fields.load()), sc_ext_.width, sc_ext_.height,
                     eyes_[0].w, eyes_[0].h, fset_.validate ? (flat_dbg_errors_ ? " | VALIDATION MESSAGES SEEN" : " | validation clean") : "");
        if (menu3d_ || sides_ != 0) std::fprintf(stderr, "[skyo-flat] menus: our picture shown %llu presents, GS picture %llu | %llu menu pictures drawn (CPU record ms mean %.2f max %.2f, panel GPU ms mean %.3f max %.3f, 2560x1792 + mips) | source switches so far %llu | now %s, verdict %d (%s), good run %d | sides %s (auto: %s)\n",
                     static_cast<unsigned long long>(menu_shown_), static_cast<unsigned long long>(menu_gs_shown_), static_cast<unsigned long long>(menu_pics_), menu_rec_ms_.mean(), menu_rec_ms_.max(), panel_gpu_ms_.mean(), panel_gpu_ms_.max(), static_cast<unsigned long long>(menu_switches_), menu_ours_ ? "ours" : "GS", menu_verdict_, menu_reason_, menu_run_, sides_name(sides_), side_mode_ == 2 ? "blur" : "edge");
        menu_rec_ms_.clear(), panel_gpu_ms_.clear(), menu_shown_ = menu_gs_shown_ = menu_pics_ = 0;
        print_smooth_stats();   // SKYO_VR_SMOOTH: per-interval line (frames, corrected, snaps and why)
        if (!fl_age_ms_.v.empty())   // B280
            std::fprintf(stderr, "[skyo-flat] frames in flight %d: sample to GPU done mean %.2f p99 %.2f ms | waits for the frames in flight (objects changed) %llu, %.1f ms | copied to the GPU %.1f MB\n", fl_two() ? 2 : 1, fl_age_ms_.mean(), fl_age_ms_.pct(0.99),
                         static_cast<unsigned long long>(fl_drains_), fl_drain_ms_, static_cast<double>(fl_bytes_) / 1048576.0);
        fl_age_ms_.clear(), fl_drains_ = 0, fl_drain_ms_ = 0, fl_bytes_ = 0;
        ec_print();   // B279
        print_far_stats();      // far land / far objects / SKYO_VR_LAND_OWN: counts, GPU timestamps (far land, whole eye pass), CPU record ms (stderr only)
        flat_dt_.clear(), flat_cpu_ms_.clear(), flat_fence_ms_.clear(), flat_acq_ms_.clear(), flat_pres_ms_.clear(), flat_feed_ms_.clear(), flat_rec_ms_.clear(), flat_sub_ms_.clear(), flat_coll_ms_.clear();
        flat_ours_ = flat_pnr_ = flat_new_mesh_ = flat_new_pnr_ = 0;
    }

    void flat_teardown() {
        if (!dev_) return;
        vkDeviceWaitIdle(dev_);
        for (VkSemaphore s : sc_done_) vkDestroySemaphore(dev_, s, nullptr);
        sc_done_.clear();
        if (acq_sem_) vkDestroySemaphore(dev_, acq_sem_, nullptr), acq_sem_ = VK_NULL_HANDLE;
        if (sc_) vkDestroySwapchainKHR(dev_, sc_, nullptr), sc_ = VK_NULL_HANDLE;
        if (surf_) vkDestroySurfaceKHR(inst_, surf_, nullptr), surf_ = VK_NULL_HANDLE;
        std::fprintf(stderr, "[skyo-flat] holds (B62): %llu presents held in %d events, longest %llu presents / %.0f ms (limits %d ms, %d presents)\n", static_cast<unsigned long long>(flat_hold_total_), flat_hold_events_, static_cast<unsigned long long>(flat_hold_longest_), flat_hold_longest_ms_, flat_hold_ms_, flat_hold_max_);
        std::fprintf(stderr, "[skyo-flat] shutdown: swapchain and surface destroyed, %llu presents, validation layer %s, validation messages %llu%s\n", static_cast<unsigned long long>(flat_presents_), flat_val_layer_ ? "ON" : "OFF", static_cast<unsigned long long>(flat_dbg_errors_), flat_val_layer_ ? "" : " (not counted: the layer was off)");
    }

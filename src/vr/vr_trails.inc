// B247 (docs\TRAILS.md): the renderer half of our wing-tip trails. Included inside class Renderer (vr_render.cpp), like vr_landing_render.inc. Own code.
// A soft ribbon per tip: untextured triangles, plain alpha blending, the edges soft by the corners' alpha, turned to EACH eye, depth-tested against the picture and not written.
// Placed like the landing guide's plates (game world metres -> the mesh's view space), so it takes the same smoothing as the world.
    VkBuffer trail_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory trail_mem_ = VK_NULL_HANDLE;
    Vertex *trail_ptr_ = nullptr;
    static constexpr std::uint32_t kTrailVerts = 10 * 140 * 4 * 6;   // per eye
    std::vector<Draw> trail_draws_;
    bool trail_logged_ = false;
    std::uint32_t trail_log_n_ = 0;

    void trail_build_(int e, const Mat4 &view) {
        trail_draws_.clear();
        if (!skyo::trails::on().load(std::memory_order_relaxed) || !mesh_ || stale_ || sm_only_own_ || !mesh_->flight || !mesh_->far_valid || !mesh_->trail) return;
        const Mesh &ms = *mesh_;
        const skyo::trails::Frame &f = *ms.trail;
        static const float life_s = std::fmin(1.0f, std::fmax(0.1f, skyo::trails::envf("SKYO_VR_TRAILS_LIFE", 0.8f)));
        static const float peak = std::fmin(1.0f, std::fmax(0.0f, skyo::trails::envf("SKYO_VR_TRAILS_STRENGTH", 0.95f)));
        static const float phase = skyo::trails::envf("SKYO_VR_TRAILS_PHASE", 0.0f);
        // how far (in game steps) the drawn plane is behind the newest recorded point: the ribbon's head starts there, so that it stays on the wing tip between steps.
        // The newest point belongs to the mesh's own field (the pose smooth::solve_at calls B), so the distance is field - sample.
        float lag = sm_active_ ? static_cast<float>(static_cast<double>(ms.field) - sm_phi_) : 0.0f;
        lag = std::fmin(3.0f, std::fmax(-2.0f, lag + phase));
        if (!trail_vb_) {
            try { if (skyo::trails::envf("SKYO_VR_TRAILS_FAIL", 0.0f) != 0.0f) throw std::runtime_error("test switch SKYO_VR_TRAILS_FAIL: buffer refused");
                  make_buffer(sizeof(Vertex) * kTrailVerts * 2, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, trail_vb_, trail_mem_, reinterpret_cast<void **>(&trail_ptr_)); }
            catch (const std::exception &x) { trail_vb_ = VK_NULL_HANDLE; skyo::trails::fail(x.what()); return; }
        }
        // light: what lights the clouds (the sun's colour of this hour, warm in the evening; litec is linear) with a little of the sky overhead, mixed as the thin clouds mix them.
        // At night a floor of pale moonlit grey, so that the game's trail is not lost. Sky off: the game's own light. Alpha blended: nothing glows.
        float col[3], dim = 1.0f;
        for (int j = 0; j < 3; ++j) col[j] = std::fmin(1.0f, 1.25f * (ms.far_light[24 + j] + ms.far_light[12 + j]));
        if (col[0] + col[1] + col[2] < 0.05f) col[0] = col[1] = col[2] = 0.9f;   // not read
        if (sky_ptr_ && sky_ptr_->s0[0] > 0.5f) {
            const skyo::sky::Block &s = *sky_ptr_;
            const float *top = s.lut[(skyo::sky::kEl - 1) * skyo::sky::kAz];
            static const float night_floor[3] = {0.60f, 0.66f, 0.78f};
            const float night = std::fmin(1.0f, std::fmax(0.0f, s.old[3]));
            for (int j = 0; j < 3; ++j) {
                const float lin = std::pow(std::fmax(0.0f, top[j]), 2.2f);
                col[j] = std::pow(std::fmin(1.0f, std::fmax(0.0f, 0.82f * s.litec[j] + 0.30f * lin)), 1.0f / 2.2f);
                col[j] = std::fmax(col[j], night_floor[j] * night);
            }
            {   // B255: a warm evening light made the trails oranger than the lit clouds: half way back to white at the same brightness (noon and night are not warm: unchanged)
                const float lum = 0.3f * col[0] + 0.6f * col[1] + 0.1f * col[2], w = 0.5f * std::fmin(1.0f, std::fmax(0.0f, (col[0] - col[2] - 0.08f) / 0.15f));
                for (int j = 0; j < 3; ++j) col[j] += (lum - col[j]) * w;
            }
            dim = 1.0f - 0.30f * std::fmin(1.0f, std::fmax(s.s0[2], s.lite[3]));
        }
        if (skyo::cave::near_on() && cave_plane_S_ < 1.0f) for (int j = 0; j < 3; ++j) col[j] *= std::fmax(cave_plane_S_, 0.25f);   // B274: under rock
        const Mat4 iv = inverse_rigid(view);
        const float eye[3] = {iv.m[12], iv.m[13], iv.m[14]};
        const double sc = ms.far_scale, sg[3] = {1.0, -1.0, -1.0};
        auto to_mesh = [&](const float *rel, float *out) {
            double d[3];
            for (int j = 0; j < 3; ++j) d[j] = f.base[j] + rel[j] - ms.far_eye[j];
            for (int k = 0; k < 3; ++k) out[k] = static_cast<float>(sg[k] * sc * (d[0] * ms.far_m[0 * 3 + k] + d[1] * ms.far_m[1 * 3 + k] + d[2] * ms.far_m[2 * 3 + k]));
        };
        const float life = life_s * 60.0f;
        Vertex *out = trail_ptr_ + static_cast<std::size_t>(e) * kTrailVerts;
        std::uint32_t n = 0;
        for (int r = 0; r < skyo::trails::kRib; ++r) {
            if (!(f.mask >> r & 1u)) continue;
            const float (*p)[3] = f.p[r];
            // the newest point must be at the plane (old points stay in the game's buffer after a respawn), and the line breaks at the first jump
            { const double dx = f.base[0] + p[0][0] - ms.far_ppos[0], dz = f.base[2] + p[0][2] - ms.far_ppos[1]; if (dx * dx + dz * dz > 30.0 * 30.0) continue; }
            int last = 0;
            while (last + 1 < skyo::trails::kN) {
                float d2 = 0;
                for (int k = 0; k < 3; ++k) { const float t = p[last + 1][k] - p[last][k]; d2 += t * t; }
                if (d2 > 12.0f * 12.0f) break;
                ++last;
            }
            if (last < 1) continue;   // only one point since a jump: nothing to draw (and at() needs two)
            const float end = std::fmin(static_cast<float>(last), lag + life);
            if (end - lag < 0.5f) continue;
            auto at = [&](float k, float *q) {   // Catmull-Rom through the recorded points; before the newest: straight on
                if (k <= 0.0f) { for (int c = 0; c < 3; ++c) q[c] = p[0][c] + (p[0][c] - p[1][c]) * -k; return; }
                const int i = std::min(static_cast<int>(k), last - 1);
                const float t = k - static_cast<float>(i), t2 = t * t, t3 = t2 * t;
                const float *a = p[i > 0 ? i - 1 : 0], *b = p[i], *c2 = p[i + 1], *d = p[std::min(i + 2, last)];
                for (int c = 0; c < 3; ++c) q[c] = 0.5f * (2 * b[c] + (c2[c] - a[c]) * t + (2 * a[c] - 5 * b[c] + 4 * c2[c] - d[c]) * t2 + (3 * b[c] - a[c] - 3 * c2[c] + d[c]) * t3);
            };
            Vertex prev[5] = {};
            float prev_a = 0.0f;
            bool have_prev = false;
            for (int step = 0; step < 139; ++step) {
                const float k = std::fmin(end, lag + 0.5f * static_cast<float>(step));
                const float age = k - lag + f.stall;
                const float fk = std::fmax(0.0f, k);
                const int i0 = std::min(static_cast<int>(fk), skyo::trails::kN - 1), i1 = std::min(i0 + 1, skyo::trails::kN - 1);
                const float born = (f.s[i0] + (f.s[i1] - f.s[i0]) * (fk - static_cast<float>(i0))) / 128.0f;
                const float own_life = life * (0.55f + 0.45f * born);   // a weak trail is also shorter, as in the game
                const float u = std::fmin(1.0f, age / std::fmax(1.0f, own_life));
                float wq[3], wr[3], c[3], c1[3];
                at(k, wq), at(k + 0.5f, wr);
                to_mesh(wq, c), to_mesh(wr, c1);
                const float t[3] = {c1[0] - c[0], c1[1] - c[1], c1[2] - c[2]}, v[3] = {c[0] - eye[0], c[1] - eye[1], c[2] - eye[2]};
                float s[3] = {t[1] * v[2] - t[2] * v[1], t[2] * v[0] - t[0] * v[2], t[0] * v[1] - t[1] * v[0]};
                const float sl = std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]), dist = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                const float hw = static_cast<float>(sc) * (0.06f + 0.11f * std::fmin(1.0f, std::fmax(0.0f, age) / 6.0f) - 0.09f * u);   // half width: slim at the tip, widens over the first metres, tapers away
                for (float &x : s) x = sl > 1e-9f ? x / sl * hw : 0.0f;
                const float nearf = std::fmin(1.0f, std::fmax(0.0f, (dist / static_cast<float>(sc) - 1.0f) / 9.0f));   // the game's near fade, 10 m .. 1 m
                const float a = peak * dim * born * std::pow(1.0f - u, 1.3f) * nearf;
                Vertex now[5];
                static const float kOff[5] = {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}, kA[5] = {0.0f, 0.6f, 1.0f, 0.6f, 0.0f};
                for (int q = 0; q < 5; ++q) {
                    const std::uint32_t al = static_cast<std::uint32_t>(a * kA[q] * 128.0f + 0.5f);
                    const std::uint32_t rgba = static_cast<std::uint32_t>(col[0] * 255.0f) | static_cast<std::uint32_t>(col[1] * 255.0f) << 8 | static_cast<std::uint32_t>(col[2] * 255.0f) << 16 | al << 24;
                    now[q] = Vertex{c[0] + s[0] * kOff[q], c[1] + s[1] * kOff[q], c[2] + s[2] * kOff[q], 0.0f, 0.0f, rgba, 1.0f};
                }
                if (have_prev && (a > 0.004f || prev_a > 0.004f) && n + 24 <= kTrailVerts)
                    for (int q = 0; q < 4; ++q) {
                        out[n++] = prev[q], out[n++] = prev[q + 1], out[n++] = now[q + 1];
                        out[n++] = prev[q], out[n++] = now[q + 1], out[n++] = now[q];
                    }
                for (int q = 0; q < 5; ++q) prev[q] = now[q];
                prev_a = a, have_prev = true;
                if (k >= end) break;
            }
        }
        if (!n) return;
        Draw d;
        d.key.blend = 1, d.key.depth_test = 1, d.key.depth_write = 0, d.key.color_write = 1, d.key.filter = 1;
        d.first = static_cast<std::uint32_t>(e) * kTrailVerts, d.count = n;
        trail_draws_.push_back(d);
        static const bool vlog = skyo::trails::envf("SKYO_VR_TRAILS_LOG", 0.0f) != 0.0f;
        if (vlog && e == 0 && trail_log_n_++ % 20u == 0) std::fprintf(stderr, "[skyo-trails] drawn: field %llu smooth %d own-pose %d newest %.0f phi %.2f lag %.2f\n", static_cast<unsigned long long>(ms.field), sm_active_ ? 1 : 0, sm_own_pose_ ? 1 : 0, sm_newest_, sm_phi_, static_cast<double>(lag));
        if (!trail_logged_) trail_logged_ = true, std::fprintf(stderr, "[skyo-trails] own ribbon drawn: field %llu, ribbons %03x, %u corners, head %.2f steps behind the newest point, life %.2f s, strength %.2f (SKYO_VR_TRAILS=0 = the game's own)\n",
                                                               static_cast<unsigned long long>(ms.field), f.mask, n, static_cast<double>(lag), static_cast<double>(life_s), static_cast<double>(peak));
    }
    void record_trails(int e, const Mat4 &proj, const Mat4 &view) {
        trail_build_(e, view);
        if (trail_draws_.empty() || !trail_vb_) return;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &trail_vb_, &zero);
        record_list(trail_draws_, false, mul(proj, view));
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
    }

// B193 (docs\BRIEFING_VR.md): the drawing of the 3D mission briefing. Included INSIDE class Renderer (vr_render.cpp). The data is Mesh::brief (vr_briefing.h); the mesh's panel then holds the game's 2D only.
// Uses the game-mesh pipelines (untextured vertex colours, and the game's textures for the plane): no shader of its own. Model space = game metres (x, y down, z); stage = (x, -y, -z).
    static constexpr std::uint32_t kBrMax = 220000;
    VkBuffer br_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory br_mem_ = VK_NULL_HANDLE;
    std::uint8_t *br_ptr_ = nullptr;
    bool br_on_ = false, br_logged_ = false;
    struct BrDraw { Draw d; int part; };
    std::vector<BrDraw> br_list_;
    std::array<std::array<Mat4, 7>, 2> br_vp_{};
    std::array<std::array<Mat4, 3>, 2> br_pvp_{};   // the game's 2D, per eye: text box, minimap, info table
    std::uint32_t br_panel_first_ = 0;
    float br_edge_[2] = {-0.4f, -2.0f};   // TABLE: the highest the land reaches as seen from the eye (y / -z), and its far edge (z)
    std::uint64_t br_edge_key_ = 0;   // the land (its serial number) the edge was measured for
    // per eye and part: 0 land, 1 sea beyond the model, 2 slot 2, 3 plane, 4 trail, 5 the fade in front of the eye, 6 slot 3
    const void *br_key_[5] = {};
    int br_key_mission_ = -2;
    struct BrPart { int matrix; std::uint32_t first, count; skyo::brief::Learned how; bool white; std::vector<float> tri; };   // B203: the parts drawn as the game draws them (tri: the corners, white parts only)
    std::vector<BrPart> br_parts_;
    std::uint32_t br_parts_rev_ = 0;
    std::shared_ptr<const skyo::brief::Model> br_land_;   // the land on show: a new one is taken while the scene is black
    bool br_swap_ = false;
    std::shared_ptr<const skyo::brief::Model> br_hold_[4];   // keeps the uploaded models alive, so that their addresses name them
    std::uint32_t br_static_ = 0, br_nland_ = 0, br_nsea_ = 0, br_nobj_[2] = {}, br_nplane_ = 0;
    float br_plane_bottom_ = 0, br_obj_bottom_[2] = {};
    std::shared_ptr<const skyo::brief::PlaneTex> br_tex_;
    // smooth motion between game fields, and the INSIDE viewpoint
    struct BrPoses { float plane[16], obj[2][16]; };
    BrPoses br_from_{}, br_to_{}, br_shown_{};
    std::uint64_t br_serial_ = 0, br_field_ = 0, br_cut_ = 0;
    int br_mode_ = 0, br_phase_ = 0, br_look_ = -1;
    float br_eye_[3] = {}, br_goal_[3] = {}, br_want_[3] = {}, br_cam_last_[3] = {}, br_plane_last_[3] = {}, br_obj_last_[2][3] = {}, br_head_ = 0, br_fade_ = 0;
    Clock::time_point br_t_field_{}, br_t_last_{};
    float br_dur_ = 1.0f / 60.0f;
    bool br_apply_ = false, br_game_black_ = false;
    skyo::brief::Timeline br_tl_;   // B208
    struct BrTurn {   // B214: the table as the player holds it, for one briefing
        std::uint64_t serial = 0, land = 0;
        float yaw = 0, tilt = 0, zoom = 1, x = 0, y = 0, z = 0, used = 0, fit = 3.0f, fit_yaw = 0, fit_tilt = 0;
        double t = 0;
        bool told = false, fit_set = false;
        std::uint32_t resets = 0;   // B216: short L3 presses seen; back = time into the way back (under 0: none), from = where it started
        float back = -1, from[3] = {};
    } br_turn_;
    double br_disp_last_ = 0;
    int br_source_ = -1;
    std::uint64_t br_source_serial_ = 0;

    void brief_vertex(std::vector<Vertex> &out, const float *p, std::uint32_t rgba) {
        Vertex v{};
        v.x = p[0], v.y = p[1], v.z = p[2], v.rgba = rgba, v.fog = 1.0f;
        out.push_back(v);
    }
    static std::uint32_t brief_rgba(float r, float g, float b) {
        auto c = [](float x) { return static_cast<std::uint32_t>(std::max(0.0f, std::min(255.0f, x))); };
        return c(r) | c(g) << 8 | c(b) << 16 | 0x80000000u;
    }
    void brief_model(std::vector<Vertex> &out, const skyo::brief::Model &m, float dim = 1.0f, bool rings = false) {   // the game's vertex colours with a simple light baked in; dim: for models whose texture is not used (their colours are the texture's tint, white)
        std::size_t nrings = 0;   // B223: rings = mission 8's land: its drop rings are the untextured faces of colour 204
        for (std::size_t t = 0; t < m.tris(); ++t) {
            if (m.part[t] >= 0 && br_known_.count(m.parts[m.part[t]].key)) continue;   // B203: drawn by brief_parts
            const float *p = &m.p[t * 9], *c = &m.c[t * 9];
            const float a[3] = {p[3] - p[0], p[4] - p[1], p[5] - p[2]}, b[3] = {p[6] - p[0], p[7] - p[1], p[8] - p[2]};
            const float n[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
            const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            const float s = dim * (len > 1e-6f ? 0.55f + 0.45f * std::fabs(n[0] * 0.35f - n[1] * 0.8f + n[2] * 0.48f) / len : 1.0f);
            float gain = 1.75f;
            if (rings && m.part[t] < 0 && std::all_of(c, c + 9, [](float v) { return std::fabs(v - 204.0f) < 0.5f; })) gain = 0.75f, ++nrings;   // B223: at 1.75 they clip to white; the game shows them grey
            for (int k = 0; k < 3; ++k) brief_vertex(out, p + 3 * k, brief_rgba(c[3 * k] * s * gain, c[3 * k + 1] * s * gain, c[3 * k + 2] * s * gain));
        }
        if (nrings) std::fprintf(stderr, "[skyo-brief] drop rings (mission 8): %zu triangles drawn grey (SKYO_VR_BRIEFING_RINGS=0 = white as before)\n", nrings);
    }
    std::map<std::uint64_t, skyo::brief::Learned> br_known_;   // B203: a copy of the learned parts, taken at an upload
    void brief_parts(std::vector<Vertex> &out, const skyo::brief::Model &m, int matrix) {   // B203: with the game's texture, colour and alpha
        for (int i = 0; i < static_cast<int>(m.parts.size()); ++i) {
            const auto it = br_known_.find(m.parts[i].key);
            if (it == br_known_.end()) continue;
            const skyo::brief::Learned &h = it->second;
            const std::size_t first = out.size();
            for (std::size_t t = 0; t < m.tris(); ++t) {
                if (m.part[t] != i) continue;
                const float *p = &m.p[t * 9];
                const float a[3] = {p[3] - p[0], p[4] - p[1], p[5] - p[2]}, b[3] = {p[6] - p[0], p[7] - p[1], p[8] - p[2]};
                const float n[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
                const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                const float s = len > 1e-6f ? 0.7f + 0.3f * std::fabs(n[0] * 0.35f - n[1] * 0.8f + n[2] * 0.48f) / len : 1.0f;
                for (int k = 0; k < 3; ++k) {
                    // our brightness, as for the land (1.75 x the colour the game lights it with). The white untextured parts too: the game draws the air current grey (about 94), not white
                    const std::uint32_t rgba = brief_rgba(h.rgb[0] * 1.75f * s, h.rgb[1] * 1.75f * s, h.rgb[2] * 1.75f * s);
                    brief_vertex(out, p + 3 * k, rgba);
                    out.back().u = m.uv[t * 6 + 2 * k], out.back().v = m.uv[t * 6 + 2 * k + 1];
                }
            }
            BrPart bp{matrix, static_cast<std::uint32_t>(first), static_cast<std::uint32_t>(out.size() - first), h, !m.parts[i].textured, {}};
            if (bp.white)
                for (std::size_t q = first; q < out.size(); ++q) bp.tri.push_back(out[q].x), bp.tri.push_back(out[q].y), bp.tri.push_back(out[q].z);
            if (bp.count) br_parts_.push_back(std::move(bp));
        }
    }
    static float brief_tri_dist2(const float *p, const float *t) {   // squared distance from a point to a triangle (9 floats)
        auto sub3 = [](const float *a, const float *b, float *o) { for (int i = 0; i < 3; ++i) o[i] = a[i] - b[i]; };
        auto dot = [](const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
        auto seg = [&](const float *a, const float *b) {
            float ab[3], ap[3];
            sub3(b, a, ab), sub3(p, a, ap);
            const float u = std::max(0.0f, std::min(1.0f, dot(ap, ab) / std::max(1e-9f, dot(ab, ab))));
            for (int i = 0; i < 3; ++i) ap[i] -= ab[i] * u;
            return dot(ap, ap);
        };
        float e0[3], e1[3], v[3];
        sub3(t + 3, t, e0), sub3(t + 6, t, e1), sub3(p, t, v);
        const float a = dot(e0, e0), b = dot(e0, e1), c = dot(e1, e1), d = dot(v, e0), e = dot(v, e1), det = a * c - b * b;
        if (det > 1e-9f) {
            const float u = (c * d - b * e) / det, w = (a * e - b * d) / det;
            if (u >= 0 && w >= 0 && u + w <= 1) {
                for (int i = 0; i < 3; ++i) v[i] -= e0[i] * u + e1[i] * w;
                return dot(v, v);
            }
        }
        return std::min({seg(t, t + 3), seg(t + 3, t + 6), seg(t + 6, t)});
    }
    void brief_quad(std::vector<Vertex> &out, const float *a, const float *b, const float *c, const float *d, std::uint32_t rgba) {
        brief_vertex(out, a, rgba), brief_vertex(out, b, rgba), brief_vertex(out, c, rgba);
        brief_vertex(out, a, rgba), brief_vertex(out, c, rgba), brief_vertex(out, d, rgba);
    }
    void brief_sea(std::vector<Vertex> &out, const skyo::brief::Model &m) {   // round the model (never under it), to the horizon; the colour of the model's own sea when it has one
        std::map<std::uint32_t, int> n;
        for (std::size_t t = 0; t < m.tris(); ++t) {
            const float *p = &m.p[t * 9], *c = &m.c[t * 9];
            if (std::fabs(p[1]) < 0.5f && std::fabs(p[4]) < 0.5f && std::fabs(p[7]) < 0.5f && c[2] > c[0] * 1.2f) ++n[brief_rgba(c[0] * 0.91f * 1.75f, c[1] * 0.91f * 1.75f, c[2] * 0.91f * 1.75f)];
        }
        std::uint32_t col = brief_rgba(68, 90, 134);
        int best = 0;
        for (const auto &kv : n)
            if (kv.second > best) best = kv.second, col = kv.first;
        const float R = 40000.0f, y = 0.5f, x0 = m.lo[0] + 4.0f, x1 = m.hi[0] - 4.0f, z0 = m.lo[2] + 4.0f, z1 = m.hi[2] - 4.0f;   // 4 m under the model's edge: no slit between them
        const float q[4][4] = {{-R, -R, R, z0}, {-R, z1, R, R}, {-R, z0, x0, z1}, {x1, z0, R, z1}};
        for (const auto &r : q) {
            const float a[3] = {r[0], y, r[1]}, b[3] = {r[2], y, r[1]}, c[3] = {r[2], y, r[3]}, d[3] = {r[0], y, r[3]};
            brief_quad(out, a, b, c, d, col);
        }
    }
    void brief_put(std::uint32_t at, const std::vector<Vertex> &v) {
        if (!v.empty() && at + v.size() <= kBrMax) std::memcpy(br_ptr_ + sizeof(Vertex) * at, v.data(), sizeof(Vertex) * v.size());
    }
    void brief_static(const skyo::brief::Snap &s) {   // uploaded only when a model changes (the last frame's commands are done: the fence was waited)
        std::uint32_t rev = 0;
        {
            auto &ps = skyo::brief::plane_store();
            std::lock_guard<std::mutex> l(ps.m);
            br_tex_ = ps.tex;
            rev = ps.parts_rev;
            if (rev != br_parts_rev_) br_known_ = ps.parts;
        }
        const void *key[5] = {br_land_.get(), s.obj[0].get(), s.plane.get(), br_tex_.get(), s.obj[1].get()};
        if (std::memcmp(key, br_key_, sizeof key) == 0 && rev == br_parts_rev_ && s.mission == br_key_mission_) return;   // B231: the mission too (mission 8's grey rings, when its number comes after the land)
        std::memcpy(br_key_, key, sizeof key);
        br_key_mission_ = s.mission;
        br_parts_rev_ = rev;
        br_parts_.clear();
        br_hold_[0] = br_land_, br_hold_[1] = s.obj[0], br_hold_[2] = s.plane, br_hold_[3] = s.obj[1];
        std::vector<Vertex> v;
        static const bool rings_on = [] { const char *e = std::getenv("SKYO_VR_BRIEFING_RINGS"); return !(e && e[0] == '0' && !e[1]); }();
        brief_model(v, *br_land_, 1.0f, rings_on && s.mission == 8);
        br_nland_ = static_cast<std::uint32_t>(v.size());
        brief_sea(v, *br_land_);
        br_nsea_ = static_cast<std::uint32_t>(v.size()) - br_nland_;
        std::size_t at = v.size();
        for (int i = 0; i < 2; ++i) {
            at = v.size();
            if (s.obj[i]) brief_model(v, *s.obj[i], 0.55f);
            br_nobj_[i] = static_cast<std::uint32_t>(v.size() - at);
            br_obj_bottom_[i] = s.obj[i] ? s.obj[i]->hi[1] : 0.0f;
        }
        at = v.size();
        br_plane_bottom_ = 0;
        if (br_tex_ && !br_tex_->verts.empty()) v.insert(v.end(), br_tex_->verts.begin(), br_tex_->verts.end());
        br_nplane_ = static_cast<std::uint32_t>(v.size() - at);
        for (std::size_t i = at; i < v.size(); ++i) br_plane_bottom_ = std::max(br_plane_bottom_, v[i].y);
        brief_parts(v, *br_land_, 0);
        if (s.obj[0]) brief_parts(v, *s.obj[0], 2);
        if (s.obj[1]) brief_parts(v, *s.obj[1], 6);
        if (v.size() + 8100 > kBrMax) v.resize(kBrMax - 8100), br_nplane_ = 0, br_nobj_[1] = 0, br_parts_.clear();
        br_static_ = static_cast<std::uint32_t>(v.size());
        brief_put(0, v);
    }

    static Mat4 brief_pose(const float *m, float k, float lift) {   // the game's row-vector matrix = our column-major one
        Mat4 r = identity();
        for (int j = 0; j < 3; ++j)
            for (int i = 0; i < 3; ++i) r.m[j * 4 + i] = m[j * 4 + i] * k;
        r.m[12] = m[12], r.m[13] = m[13] - lift, r.m[14] = m[14];
        return r;
    }
    void brief_new_shot(const skyo::brief::Snap &s) {   // INSIDE: the viewpoint and the heading of the shot that is on now
        for (int i = 0; i < 3; ++i) br_eye_[i] = br_goal_[i] = br_want_[i] = s.eye[i];
        br_eye_[1] = br_goal_[1] = std::min(br_want_[1], br_land_->ground(br_want_[0], br_want_[2], br_want_[1]) - 2.0f);
        float dx = s.target[0] - s.eye[0], dz = s.target[2] - s.eye[2];
        if (dx * dx + dz * dz < 1.0f && s.plane) dx = s.plane_pose.m[12] - s.eye[0], dz = s.plane_pose.m[14] - s.eye[2];
        if (dx * dx + dz * dz >= 1.0f) br_head_ = std::atan2(dx, dz);
    }
    static bool brief_smooth() {   // B208 (default 1; 0 = the B206 motion)
        static const bool on = [] { const char *e = std::getenv("SKYO_VR_BRIEFING_SMOOTH"); return !(e && e[0] == '0' && !e[1]); }();
        return on;
    }
    void brief_advance(const skyo::brief::Snap &s, double disp) {   // disp: the predicted display time of this frame, s
        const bool smooth = brief_smooth();
        const auto now = Clock::now();
        float dt = std::min(0.1f, std::max(0.0f, std::chrono::duration<float>(now - br_t_last_).count()));
        br_t_last_ = now;
        const float dt_disp = static_cast<float>(std::min(0.1, std::max(0.0, disp - br_disp_last_)));
        br_disp_last_ = disp;
        if (smooth) dt = dt_disp;
        const bool first = s.serial != br_serial_ || s.look != br_look_;
        if (first) br_serial_ = s.serial, br_look_ = s.look, br_field_ = s.field + 1000, br_logged_ = false, br_swap_ = false, br_land_ = s.land, br_tl_.reset();
        else if (s.land != br_land_ && !br_swap_) br_swap_ = true, br_phase_ = 1;   // a new land (a mission's next part): fade out, change, fade in
        if (s.field != br_field_) {
            BrPoses p{};
            std::memcpy(p.plane, s.plane_pose.m, sizeof p.plane);
            for (int i = 0; i < 2; ++i) std::memcpy(p.obj[i], s.obj_pose[i].m, sizeof p.obj[i]);
            const float ex = s.eye[0] - br_cam_last_[0], ey = s.eye[1] - br_cam_last_[1], ez = s.eye[2] - br_cam_last_[2];
            const bool jump = !first && (ex * ex + ey * ey + ez * ez > 25.0f * 25.0f || s.mode != br_mode_ || s.cut != br_cut_);
            const float px = p.plane[12] - br_shown_.plane[12], pz = p.plane[14] - br_shown_.plane[14];
            br_from_ = first || px * px + pz * pz > 30.0f * 30.0f ? p : br_shown_;
            br_to_ = p;
            br_dur_ = std::min(1.0f / 20.0f, std::max(1.0f / 60.0f, std::chrono::duration<float>(now - br_t_field_).count()));
            br_t_field_ = now;
            if (first) brief_new_shot(s), br_phase_ = 2, br_fade_ = 1.0f;
            else if (jump) br_phase_ = 1;
            else if (br_phase_ != 1 && !skyo::brief::cfg().still) {   // the viewpoint moves with the game's camera only while what it looks at moves (the opening orbit: a standing point)
                auto moved = [](const float *m, const float *last) { const float x = m[12] - last[0], y = m[13] - last[1], z = m[14] - last[2]; return x * x + y * y + z * z > 0.02f * 0.02f; };
                auto from_target = [&](const float *m) { const float x = m[12] - s.target[0], y = m[13] - s.target[1], z = m[14] - s.target[2]; return x * x + y * y + z * z; };
                bool follow = s.plane && moved(p.plane, br_plane_last_);
                for (int i = 0; i < 2; ++i)   // a shot aimed at the carrier / ship / target (nearer the camera's target than the plane) follows that
                    follow = follow || (s.obj[i] && moved(p.obj[i], br_obj_last_[i]) && (!s.plane || from_target(p.obj[i]) < from_target(p.plane)));
                if (follow) br_want_[0] += ex, br_want_[1] += ey, br_want_[2] += ez;
            }
            {
                skyo::brief::Poses q{};
                std::memcpy(q.plane, p.plane, sizeof q.plane), std::memcpy(q.obj, p.obj, sizeof q.obj), std::memcpy(q.want, br_want_, sizeof q.want);
                br_tl_.push(s.field, q, disp, jump || px * px + pz * pz > 30.0f * 30.0f);
            }
            br_field_ = s.field, br_cut_ = s.cut, br_mode_ = s.mode;
            for (int i = 0; i < 3; ++i) br_cam_last_[i] = s.eye[i], br_plane_last_[i] = p.plane[12 + i], br_obj_last_[0][i] = p.obj[0][12 + i], br_obj_last_[1][i] = p.obj[1][12 + i];
        }
        const float a = std::min(1.0f, std::max(0.0f, std::chrono::duration<float>(now - br_t_field_).count() / br_dur_));
        if (!smooth) for (int i = 0; i < 16; ++i) br_shown_.plane[i] = br_from_.plane[i] + (br_to_.plane[i] - br_from_.plane[i]) * a, br_shown_.obj[0][i] = br_from_.obj[0][i] + (br_to_.obj[0][i] - br_from_.obj[0][i]) * a, br_shown_.obj[1][i] = br_from_.obj[1][i] + (br_to_.obj[1][i] - br_from_.obj[1][i]) * a;
        if (br_phase_ == 1) {   // a cut: black (0.15 s), the new shot, back in (0.15 s); the player's head is never turned in view
            br_fade_ = std::min(1.0f, br_fade_ + dt / 0.15f);
            if (br_fade_ >= 1.0f) br_land_ = s.land, br_swap_ = false, brief_new_shot(s), br_tl_.set_want(br_want_), br_phase_ = 2;
        } else if (br_phase_ == 2) {
            br_fade_ = std::max(0.0f, br_fade_ - dt / 0.15f);
            if (br_fade_ <= 0.0f) br_phase_ = 0;
        }
        float want[3] = {br_want_[0], br_want_[1], br_want_[2]}, de = dt;
        if (smooth) {   // B208: plane, objects and the follow target at one point of the game's time; the eye's filter steps by the same time
            de = static_cast<float>(br_tl_.advance(disp, dt_disp));
            skyo::brief::Poses q{};
            if (br_tl_.sample(q)) std::memcpy(br_shown_.plane, q.plane, sizeof q.plane), std::memcpy(br_shown_.obj, q.obj, sizeof q.obj), std::memcpy(want, q.want, sizeof want);
        }
        const float k = 1.0f - std::exp(-std::max(0.0f, de) / 0.15f);
        br_goal_[0] = want[0], br_goal_[2] = want[2];
        br_goal_[1] = std::min(want[1], br_land_->ground(br_goal_[0], br_goal_[2], want[1]) - 2.0f);   // the height limit on the goal, before the smoothing
        for (int i = 0; i < 3; ++i) br_eye_[i] += (br_goal_[i] - br_eye_[i]) * k;
        const float under = br_land_->ground(br_eye_[0], br_eye_[2], br_want_[1]) - 0.2f;   // a hard limit only when the eye is really under the surface
        if (br_eye_[1] > under) br_eye_[1] = under;
    }

    // B214: TABLE turned, tilted and zoomed about the table's centre (table space = the stage of the seat: the eye's rest place is the origin). Returns the transform to put before `scene`.
    Mat4 brief_turn(const skyo::brief::Snap &s, const Mat4 &scene, double disp) {
        constexpr float kC[3] = {0.0f, -0.9f, -1.2f}, kRad = 0.0174532925f, kNear = 0.25f;
        constexpr float kTiltLo = -25.0f, kTiltHi = 55.0f, kZoomLo = 0.5f, kZoomHi = 3.0f;   // the eye looks down 37 degrees: at -37 it would see the underside, at +53 straight onto the land
        BrTurn &t = br_turn_;
        if (t.serial != s.serial) t = BrTurn{}, t.serial = s.serial, t.t = disp, t.resets = skyo::brief::g_turn_reset.load();
        const float dt = static_cast<float>(std::min(0.1, std::max(0.0, disp - t.t)));
        t.t = disp;
        const float ease = 1.0f - std::exp(-dt / 0.1f);
        auto follow = [&](float &v, float to) { v += (to - v) * ease; if (std::fabs(v - to) < 0.002f) v = to; };
        const bool live = skyo::brief::g_table.load();
        follow(t.x, live ? skyo::brief::g_turn_x.load() : 0.0f);
        follow(t.y, live ? skyo::brief::g_turn_y.load() : 0.0f);
        follow(t.z, live ? skyo::brief::g_turn_z.load() : 0.0f);
        t.yaw = std::remainder(t.yaw + t.x * 90.0f * dt, 360.0f);
        t.tilt = std::max(kTiltLo, std::min(kTiltHi, t.tilt + t.y * 45.0f * dt));
        t.zoom *= std::exp(0.6931472f * t.z * dt);   // full: twice as large (or half) in a second
        if (const std::uint32_t n = skyo::brief::g_turn_reset.load(); n != t.resets) {   // B216: a short L3 press: turn, tilt and zoom back to normal in 0.25 s
            t.resets = n, t.back = 0, t.from[0] = t.yaw, t.from[1] = t.tilt, t.from[2] = t.zoom;
            std::fprintf(stderr, "[skyo-brief] table back to normal: short L3 press (briefing %llu, field %llu), from turn %.0f deg, tilt %.0f deg, zoom %.2f\n", static_cast<unsigned long long>(s.serial), static_cast<unsigned long long>(s.field), static_cast<double>(t.yaw), static_cast<double>(t.tilt), static_cast<double>(t.zoom));
        }
        if (t.back >= 0) {
            if (live && (skyo::brief::g_turn_x.load() != 0.0f || skyo::brief::g_turn_y.load() != 0.0f || skyo::brief::g_turn_z.load() != 0.0f)) t.back = -1;   // the player moves it again: that wins
            else {
                t.back += dt, t.x = t.y = t.z = 0;
                const float u = std::min(1.0f, t.back / 0.25f), left = 1.0f - u * u * (3.0f - 2.0f * u);
                t.yaw = t.from[0] * left, t.tilt = t.from[1] * left, t.zoom = std::pow(t.from[2], left);
                if (u >= 1.0f) t.back = -1;
            }
        }
        const skyo::brief::TurnStep *step = nullptr;
        for (const auto &q : skyo::brief::turn_test())
            if (s.field >= q.field) step = &q;
        if (step) t.yaw = step->turn, t.tilt = std::max(kTiltLo, std::min(kTiltHi, step->tilt)), t.zoom = step->zoom;
        const Mat4 rot = mul(rot_x(t.tilt * kRad), rot_y(t.yaw * kRad));
        t.zoom = std::max(kZoomLo, std::min(kZoomHi, t.zoom));
        if (t.zoom > 1.0f) {   // zoomed in: nothing closer than 25 cm to the eye's rest place
            constexpr float c = kC[0] * kC[0] + kC[1] * kC[1] + kC[2] * kC[2] - kNear * kNear;
            auto limit = [&](const float *p, float so_far) {   // p: model space; the largest zoom at which this point stays outside
                float q[3], w[3];
                for (int i = 0; i < 3; ++i) q[i] = scene.m[i] * p[0] + scene.m[4 + i] * p[1] + scene.m[8 + i] * p[2] + scene.m[12 + i] - kC[i];
                for (int i = 0; i < 3; ++i) w[i] = rot.m[i] * q[0] + rot.m[4 + i] * q[1] + rot.m[8 + i] * q[2];
                const float a = w[0] * w[0] + w[1] * w[1] + w[2] * w[2], b = kC[0] * w[0] + kC[1] * w[1] + kC[2] * w[2], d = b * b - a * c;
                return a > 1e-9f && b < 0.0f && d > 0.0f ? std::min(so_far, (-b - std::sqrt(d)) / a) : so_far;
            };
            if (!t.fit_set || t.land != br_land_->id || std::fabs(t.fit_yaw - t.yaw) > 0.25f || std::fabs(t.fit_tilt - t.tilt) > 0.25f) {
                t.fit_set = true, t.land = br_land_->id, t.fit_yaw = t.yaw, t.fit_tilt = t.tilt, t.fit = kZoomHi;
                for (std::size_t q = 0; q + 2 < br_land_->p.size(); q += 3) t.fit = limit(&br_land_->p[q], t.fit);
            }
            float fit = t.fit;
            if (s.plane) fit = limit(&br_shown_.plane[12], fit);
            for (int i = 0; i < 2; ++i)
                if (s.obj[i]) fit = limit(&br_shown_.obj[i][12], fit);
            t.zoom = std::max(1.0f, std::min(t.zoom, fit));
        }
        if (!t.told) {
            const bool moving = t.x != 0.0f || t.y != 0.0f || t.z != 0.0f;
            if (moving) t.used += dt;
            if (t.used >= 1.0f || (t.used > 0.0f && !moving) || (step && (step->turn != 0.0f || step->tilt != 0.0f || step->zoom != 1.0f))) {
                t.told = true;
                std::fprintf(stderr, "[skyo-brief] table turned by the player (briefing %llu, field %llu%s): turn %.0f deg, tilt %.0f deg, zoom %.2f\n", static_cast<unsigned long long>(s.serial), static_cast<unsigned long long>(s.field), step ? ", test script" : "",
                             static_cast<double>(t.yaw), static_cast<double>(t.tilt), static_cast<double>(t.zoom));
            }
        }
        Mat4 z = identity();
        z.m[0] = z.m[5] = z.m[10] = t.zoom;
        return mul(translation(kC[0], kC[1], kC[2]), mul(rot, mul(z, translation(-kC[0], -kC[1], -kC[2]))));
    }

    // after the loop has made the eye matrices: pre = eye from the seat frame, fov = the eyes'. Sets the briefing's matrices and puts the panel where this look wants it.
    void brief_prepare(const std::array<Mat4, 2> &pre, std::array<XrFovf, 2> fov, double disp) {
        br_on_ = false;
        if (flat_ || !mesh_ || !mesh_->brief || stale_ || !br_vb_) return;
        const skyo::brief::Snap &s = *mesh_->brief;
        if (s.look < 1 || s.look > 3 || !s.land) return;
        brief_advance(s, disp);
        brief_static(s);
        const auto &c = skyo::brief::cfg();
        const bool table = s.look == 2, gamecam = s.look == 3;
        Mat4 flip = identity();
        flip.m[5] = flip.m[10] = -1.0f;
        Mat4 scene;
        float sc = 1.0f;
        if (table) {   // the model 1.5 m on its long side, sea level 0.9 m below the eyes, centre 1.2 m ahead
            const skyo::brief::Model &l = *br_land_;
            sc = 1.5f / std::max(1.0f, std::max(l.hi[0] - l.lo[0], l.hi[2] - l.lo[2]));
            Mat4 k = identity();
            k.m[0] = k.m[5] = k.m[10] = sc;
            scene = mul(translation(0.0f, -0.9f, -1.2f), mul(rot_y(3.14159265f), mul(k, mul(flip, translation(-(l.lo[0] + l.hi[0]) * 0.5f, 0.0f, -(l.lo[2] + l.hi[2]) * 0.5f)))));
        } else if (gamecam) {
            Mat4 v = identity();
            for (int a = 0; a < 3; ++a)
                for (int b = 0; b < 3; ++b) v.m[a * 4 + b] = s.view[a * 4 + b];
            scene = mul(flip, mul(v, translation(-s.eye[0], -s.eye[1], -s.eye[2])));
            if (s.yaw != 0.0f && s.plane)   // test only: the same camera moved round the plane by `yaw` degrees
                scene = mul(scene, mul(translation(s.plane_pose.m[12], s.plane_pose.m[13], s.plane_pose.m[14]), mul(rot_y(s.yaw * 0.0174532925f), translation(-s.plane_pose.m[12], -s.plane_pose.m[13], -s.plane_pose.m[14]))));
            const float ax = std::atan(320.0f / 450.0f), ay = std::atan(112.0f / 211.5f);
            fov[0] = fov[1] = XrFovf{-ax, ax, ay, -ay};
        } else scene = mul(rot_y(br_head_), mul(flip, translation(-br_eye_[0], -br_eye_[1], -br_eye_[2])));
        const Mat4 test = gamecam ? identity() : mul(rot_x(s.pitch * 0.0174532925f), rot_y(s.yaw * 0.0174532925f));   // test only: a turned head
        float k = 1.0f;
        if (table && s.plane) {   // B206, B217: the plane shown 2.5 cm across (5.5 before) whatever the land's scale (never under true size); SKYO_VR_BRIEFING_PLANE = other cm or a fixed factor
            float size = std::max(s.plane->hi[0] - s.plane->lo[0], s.plane->hi[2] - s.plane->lo[2]);
            if (br_tex_ && !br_tex_->verts.empty()) {
                float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
                for (const Vertex &v : br_tex_->verts) lo[0] = std::min(lo[0], v.x), hi[0] = std::max(hi[0], v.x), lo[1] = std::min(lo[1], v.z), hi[1] = std::max(hi[1], v.z);
                size = std::max(hi[0] - lo[0], hi[1] - lo[1]);
            }
            const float span = std::max(0.001f, size * sc);
            k = c.plane_set ? c.plane : std::max(1.0f, c.plane_cm * 0.01f / span);
            if (!br_logged_) std::fprintf(stderr, "[skyo-brief] table plane: enlarged %.1f times, %.1f cm across\n", static_cast<double>(k), static_cast<double>(span * k * 100.0f));
        }
        float ko[2] = {1.0f, 1.0f};   // TABLE: a small object (under 40 m) that would be under 4 cm is shown 4 cm; a big one (carrier, ship) keeps its true scale
        for (int i = 0; table && i < 2; ++i) {
            if (!s.obj[i]) continue;
            const float size = std::max({0.001f, s.obj[i]->hi[0] - s.obj[i]->lo[0], s.obj[i]->hi[2] - s.obj[i]->lo[2]});
            if (size < 40.0f && size * sc < 0.04f) ko[i] = 0.04f / (size * sc);   // B206: in proportion to the plane
            if (!br_logged_) std::fprintf(stderr, "[skyo-brief] table slot %d: %.1f m, shown %.1f cm (%.1f times)\n", 2 + i, static_cast<double>(size), static_cast<double>(size * sc * ko[i] * 100.0f), static_cast<double>(ko[i]));
        }
        if (table && br_edge_key_ != br_land_->id) {   // where the panel's parts must stand so that they cover no land
            br_edge_key_ = br_land_->id;
            float amax = -10.0f, zmin = 0.0f;
            const std::vector<float> &p = br_land_->p;
            for (std::size_t q = 0; q + 2 < p.size(); q += 3) {
                const float x = scene.m[0] * p[q] + scene.m[4] * p[q + 1] + scene.m[8] * p[q + 2] + scene.m[12];
                const float y = scene.m[1] * p[q] + scene.m[5] * p[q + 1] + scene.m[9] * p[q + 2] + scene.m[13];
                const float zz = scene.m[2] * p[q] + scene.m[6] * p[q + 1] + scene.m[10] * p[q + 2] + scene.m[14];
                (void)x;
                if (zz < -0.1f) amax = std::max(amax, y / -zz), zmin = std::min(zmin, zz);
            }
            br_edge_[0] = amax, br_edge_[1] = zmin;
        }
        Mat4 shown_scene = scene;
        if (table && skyo::brief::turn_enabled()) {   // B214 (after the panel's edge: the text stays where it is)
            shown_scene = mul(brief_turn(s, scene, disp), scene);
            const float zoom = std::max(0.01f, br_turn_.zoom);   // B217: an enlarged plane or object keeps its shown size at every zoom, until the land's own scale is larger
            if (s.plane && !c.plane_set && k > 1.0f) k = std::max(1.0f, k / zoom);
            for (int i = 0; i < 2; ++i)
                if (ko[i] > 1.0f) ko[i] = std::max(1.0f, ko[i] / zoom);
        }
        const float lift = (k - 1.0f) * br_plane_bottom_;   // enlarged: the wheels stay where they were
        // the game's 2D: text box, minimap, info table (field pixels; the rest of the frame is empty). Their size = the whole field W wide at distance d, W / d = 0.775 (the flat panel: 1.0)
        static const float rect[3][4] = {{24, 640, 150, 218}, {24, 172, 12, 88}, {300, 640, 0, 90}};   // x0 x1 y0 y1
        std::vector<Vertex> quads;
        Mat4 place[3];
        for (int n = 0; n < 3; ++n) {
            float W = 1.55f;
            if (table) {
                const float zp = br_edge_[1] - 0.03f, bottom = br_edge_[0] * -zp + 0.02f;
                W = 0.775f * std::sqrt(zp * zp + (bottom + 0.2f) * (bottom + 0.2f));
                const float th = (rect[0][3] - rect[0][2]) * W / 320.0f, w = (rect[n][1] - rect[n][0]) * W / 640.0f, h = (rect[n][3] - rect[n][2]) * W / 320.0f;
                const float x = n == 0 ? 0.0f : (n == 1 ? -1.0f : 1.0f) * (0.15f + w * 0.5f);   // left and right of the straight-ahead view
                place[n] = translation(x, n == 0 ? bottom + th * 0.5f : bottom + th + 0.03f + h * 0.5f, zp);
            } else {   // text box 27 degrees below eye level; minimap 35 degrees to the left, table 38 to the right, a little low
                const float yaw = n == 0 ? 0.0f : n == 1 ? 35.0f : -38.0f, pitch = n == 0 ? -27.0f : -12.0f;
                place[n] = mul(rot_y(yaw * 0.0174532925f), mul(rot_x(pitch * 0.0174532925f), translation(0.0f, 0.0f, -2.0f)));
            }
            const float w = (rect[n][1] - rect[n][0]) * W / 640.0f * 0.5f, h = (rect[n][3] - rect[n][2]) * W / 320.0f * 0.5f;
            const float u0 = rect[n][0] / 640.0f, u1 = rect[n][1] / 640.0f, v0 = rect[n][2] / 224.0f, v1 = rect[n][3] / 224.0f;
            const float q[6][4] = {{-w, h, u0, v0}, {w, h, u1, v0}, {-w, -h, u0, v1}, {w, h, u1, v0}, {w, -h, u1, v1}, {-w, -h, u0, v1}};
            for (const auto &p : q) {
                Vertex v{};
                v.x = p[0], v.y = p[1], v.u = p[2], v.v = p[3], v.rgba = 0x80808080u, v.fog = 1.0f;
                quads.push_back(v);
            }
        }
        for (int e = 0; e < 2; ++e) {
            const Mat4 proj = projection(fov[e], 0.05f, 100000.0f);
            const Mat4 eye = gamecam ? proj : mul(proj, mul(pre[e], test));
            const Mat4 vp = mul(eye, shown_scene);
            br_vp_[e][0] = br_vp_[e][1] = br_vp_[e][4] = vp;
            br_vp_[e][2] = mul(vp, brief_pose(br_shown_.obj[0], ko[0], (ko[0] - 1.0f) * br_obj_bottom_[0]));
            br_vp_[e][6] = mul(vp, brief_pose(br_shown_.obj[1], ko[1], (ko[1] - 1.0f) * br_obj_bottom_[1]));
            br_vp_[e][3] = mul(vp, brief_pose(br_shown_.plane, k, lift));
            br_vp_[e][5] = proj;
            for (int n = 0; n < 3; ++n) br_pvp_[e][n] = mul(eye, place[n]);   // body-fixed
        }
        // the list, and the parts that move: the trail and the fade
        br_list_.clear();
        auto add = [&](int part, std::uint32_t first, std::uint32_t count) {
            if (!count) return;
            BrDraw b;
            b.part = part;
            b.d.key.depth_test = 1, b.d.key.depth_write = 1, b.d.key.color_write = 1, b.d.key.filter = 1;
            b.d.first = first, b.d.count = count;
            br_list_.push_back(b);
        };
        add(0, 0, br_nland_);
        if (!table) add(1, br_nland_, br_nsea_);
        if (s.obj[0]) add(2, br_nland_ + br_nsea_, br_nobj_[0]);
        if (s.obj[1]) add(6, br_nland_ + br_nsea_ + br_nobj_[0], br_nobj_[1]);
        const std::uint32_t plane0 = br_nland_ + br_nsea_ + br_nobj_[0] + br_nobj_[1];
        std::vector<Vertex> dyn;
        std::vector<float> tr = s.trail;
        if (brief_smooth() && s.plane) {   // B208: the plane is shown a little behind: trail points it has not reached yet are left out
            const float fw[3] = {s.plane_pose.m[12] - br_shown_.plane[12], s.plane_pose.m[13] - br_shown_.plane[13], s.plane_pose.m[14] - br_shown_.plane[14]};
            const float f2 = fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2];
            while (f2 > 1e-4f && f2 < 30.0f * 30.0f && tr.size() >= 6) {
                const float x = tr[3] - br_shown_.plane[12], y = tr[4] - br_shown_.plane[13], z = tr[5] - br_shown_.plane[14];
                if (x * fw[0] + y * fw[1] + z * fw[2] <= 0.0f || x * x + y * y + z * z > 4.0f * f2 + 25.0f) break;
                tr.erase(tr.begin() + 3, tr.begin() + 6);
            }
        }
        if (tr.size() >= 3 && s.plane) {   // the newest point follows the smoothed plane
            const float dx = tr[0] - br_shown_.plane[12], dy = tr[1] - br_shown_.plane[13], dz = tr[2] - br_shown_.plane[14];
            if (dx * dx + dy * dy + dz * dz < 30.0f * 30.0f) tr[0] = br_shown_.plane[12], tr[1] = br_shown_.plane[13], tr[2] = br_shown_.plane[14];
        }
        const float tw = table ? 0.0025f / sc : 0.25f;   // half width, model metres
        const std::uint32_t red = brief_rgba(255, 28, 16);
        for (std::size_t i = 0; i + 5 < tr.size() && dyn.size() < 6000; i += 3) {
            const float *p = &tr[i], *q = &tr[i + 3];
            float sx = -(q[2] - p[2]), sz = q[0] - p[0];
            const float n = std::sqrt(sx * sx + sz * sz);
            sx = n > 1e-4f ? sx / n * tw : tw, sz = n > 1e-4f ? sz / n * tw : 0.0f;
            const float a[3] = {p[0] + sx, p[1], p[2] + sz}, b[3] = {p[0] - sx, p[1], p[2] - sz}, cc[3] = {q[0] - sx, q[1], q[2] - sz}, d[3] = {q[0] + sx, q[1], q[2] + sz};
            brief_quad(dyn, a, b, cc, d, red);
            const float e[3] = {p[0], p[1] - tw, p[2]}, f[3] = {p[0], p[1] + tw, p[2]}, g2[3] = {q[0], q[1] + tw, q[2]}, hh[3] = {q[0], q[1] - tw, q[2]};
            brief_quad(dyn, e, f, g2, hh, red);
        }
        const std::uint32_t ntrail = static_cast<std::uint32_t>(dyn.size());
        const float fade = std::max(br_fade_, mesh_->brief_fade);   // ours (cuts, a new land, the start) or the game's (start, end, between parts)
        const bool fading = s.look != 3 && fade > 0.004f;
        if (mesh_->brief_fade > 0.5f && !br_game_black_) std::fprintf(stderr, "[skyo-brief] the game's fade is on (%.2f, field %llu): the scene follows it\n", static_cast<double>(mesh_->brief_fade), static_cast<unsigned long long>(s.field));
        br_game_black_ = mesh_->brief_fade > 0.5f;
        if (fading) {
            const float a[3] = {-3, -3, -0.2f}, b[3] = {3, -3, -0.2f}, cc[3] = {3, 3, -0.2f}, d[3] = {-3, 3, -0.2f};
            brief_quad(dyn, a, b, cc, d, 0x80000000u);
        }
        br_panel_first_ = br_static_ + static_cast<std::uint32_t>(dyn.size());
        dyn.insert(dyn.end(), quads.begin(), quads.end());
        brief_put(br_static_, dyn);
        add(4, br_static_, ntrail);
        // B203: the parts the game textures or blends. Opaque ones here; translucent ones after everything solid, without depth write. INSIDE: a translucent part fades out as the eye comes near or into it.
        auto part_draw = [&](const BrPart &bp) {
            add(bp.matrix, bp.first, bp.count);
            DrawKey &k = br_list_.back().d.key;
            k = bp.how.key;
            k.fge = 0, k.sky = 0, k.depth_test = 1, k.depth_write = 1, k.color_write = 1;
            if (!bp.how.translucent && k.blend && !k.ate) k.ate = 1, k.atst = 6, k.aref = 0;
            if (!bp.how.translucent) k.blend = 0;
        };
        // how much of a part shows: a white one (the air current of Blows Away) fades out as the INSIDE eye comes near, gone within 20 m of its surface (the tube is about 19 m in radius), whole from 45 m on. The game
        // draws it solid, but from inside it would fill the view.
        std::vector<float> shown(br_parts_.size(), 1.0f);
        for (std::size_t n = 0; s.look == 1 && n < br_parts_.size(); ++n) {
            const BrPart &bp = br_parts_[n];
            if (!bp.white || bp.matrix != 0) continue;
            float best = 1e18f;
            for (std::size_t q = 0; q + 8 < bp.tri.size(); q += 9) best = std::min(best, brief_tri_dist2(br_eye_, &bp.tri[q]));
            shown[n] = std::min(1.0f, std::max(0.0f, (std::sqrt(best) - 20.0f) / 25.0f));
        }
        for (std::size_t n = 0; n < br_parts_.size(); ++n)
            if (!br_parts_[n].how.translucent && shown[n] >= 1.0f) part_draw(br_parts_[n]);
        auto parts_see_through = [&] {
            for (std::size_t n = 0; n < br_parts_.size(); ++n) {
                const BrPart &bp = br_parts_[n];
                if (!bp.how.translucent && shown[n] >= 1.0f) continue;
                const int alpha = static_cast<int>((bp.how.translucent ? bp.how.alpha : 128.0f) * shown[n] + 0.5f);
                if (alpha < 2) continue;
                part_draw(bp);
                DrawKey &k = br_list_.back().d.key;
                k.blend = bp.how.translucent ? bp.how.key.blend : 1;
                k.alpha_mode = 1, k.alpha_fix = static_cast<std::uint8_t>(alpha), k.depth_write = 0, k.ate = 0;
            }
        };
        if (br_tex_ && !br_tex_->verts.empty() && br_nplane_ == br_tex_->verts.size())   // textured, the glass after everything opaque
            for (const Draw &d : br_tex_->draws) {
                BrDraw b;
                b.part = 3, b.d = d, b.d.first += plane0;
                br_list_.push_back(b);
            }
        parts_see_through();
        if (fading) {
            add(5, br_static_ + ntrail, 6);
            DrawKey &k5 = br_list_.back().d.key;
            k5.blend = 1, k5.alpha_mode = 1, k5.alpha_fix = static_cast<std::uint8_t>(fade * 128.0f), k5.depth_test = 0, k5.depth_write = 0;
        }
        br_on_ = true;
        const int source = !br_tex_ || br_tex_->verts.empty() ? 0 : br_tex_->serial == s.serial ? 2 : 1;
        if (source != br_source_ || s.serial != br_source_serial_) {
            br_source_ = source, br_source_serial_ = s.serial;
            std::fprintf(stderr, "[skyo-brief] plane drawn (briefing %llu, field %llu): %s (%zu triangles)\n", static_cast<unsigned long long>(s.serial), static_cast<unsigned long long>(s.field),
                         source == 2 ? "captured in this briefing" : source == 1 ? "kept capture of this aircraft" : "HIDDEN until captured", br_tex_ ? br_tex_->verts.size() / 3 : std::size_t(0));
        }
        if (!br_logged_) {
            br_logged_ = true;
            std::fprintf(stderr, "[skyo-brief] drawing %s: field %llu, per eye %u triangles in %zu draws (land %u, sea ring %u, slot 2+3 %u, plane %u %s, trail %u), static upload on a model change only\n", skyo::brief::look_name(s.look), static_cast<unsigned long long>(s.field),
                         (br_nland_ + (table ? 0 : br_nsea_) + br_nobj_[0] + br_nobj_[1] + br_nplane_ + ntrail) / 3, br_list_.size(), br_nland_ / 3, table ? 0 : br_nsea_ / 3, (br_nobj_[0] + br_nobj_[1]) / 3, br_nplane_ / 3, br_tex_ ? "textured" : "hidden", ntrail / 3);
        }
    }
    void brief_clear_colour(float *rgb) const {
        const bool table = mesh_->brief->look == 2;
        rgb[0] = table ? 0.055f : 0.43f, rgb[1] = table ? 0.055f : 0.67f, rgb[2] = table ? 0.07f : 0.92f;
    }
    void brief_panel(int e) {   // the game's 2D (its panel image) cut into its parts; INSIDE: 3 times, so that the boxes cover the bright ground (the text itself is opaque)
        if (!panel_active()) return;
        if (br_swap_ && br_fade_ > 0.5f && mesh_->brief->look == 2) return;   // the parts change place with the new land: not while they are seen
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &br_vb_, &zero);
        vkCmdBindPipeline(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(1u << 5 | 1u << 10));
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &panel_set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 1, 1, &smp_sets_[7], 0, nullptr);
        for (int n = 0; n < 3; ++n) {
            PushConstants pc{};
            std::memcpy(pc.vp, br_pvp_[e][n].m, sizeof pc.vp);
            pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[3] = 1.0f;
            vkCmdPushConstants(cmd_, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
            for (int t = mesh_->brief->look == 1 ? 3 : 1; t > 0; --t) vkCmdDraw(cmd_, 6, 1, br_panel_first_ + 6 * n, 0);
        }
    }
    void brief_record(int e) {   // inside the eye's render pass
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &br_vb_, &zero);
        std::uint32_t cur_pipe = ~0u, cur_smp = ~0u;
        VkDescriptorSet cur_set = VK_NULL_HANDLE;
        for (const BrDraw &b : br_list_) {
            PushConstants pc{};
            std::memcpy(pc.vp, br_vp_[e][b.part].m, sizeof pc.vp);
            pc.q[0] = srgb_ ? 1.0f : 0.0f, pc.q[2] = 0.5f;   // 0.5: world vertices, no SMART mist
            pc.fm[0] = 1.0f, pc.fm[1] = 0.0f, pc.fm[2] = 0.0f, pc.fm[3] = 1.0f;
            push_draw(b.d.key, 0, pc, cur_pipe, cur_smp, cur_set, false);
            vkCmdDraw(cmd_, b.d.count, 1, b.d.first, 0);
        }
    }
    void create_brief() {
        if (flat_) return;   // B210: always made in VR, the menu can turn the scene on at any time
        void *map = nullptr;
        make_buffer(static_cast<VkDeviceSize>(sizeof(Vertex)) * kBrMax, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, br_vb_, br_mem_, &map);
        br_ptr_ = static_cast<std::uint8_t *>(map);
    }

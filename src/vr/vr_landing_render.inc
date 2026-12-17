// Sky Odyssey: drawing of the landing guide's plates (vr_landing.h; docs\LANDING_GUIDE.md "Recreated"). Included inside class Renderer (vr_render.cpp), like vr_sea.inc. Own code.
// The plates are flat, untextured quads of 40 by 30 game metres in the game's world, normal alpha blending (the GS ALPHA 0x44: Cs * As + Cd * (1 - As), As / 128),
// depth-tested against the picture (the land, the far land) and not written, drawn far to near. They are placed like the far objects: game world metres -> the mesh's
// view space with the field's own eye and view words (Mesh::far_eye / far_m / far_scale), so they sit still in the world in flat and in VR, with smoothing.
// SKYO_LANDING_GUIDE unset / 0: land_build_() returns at once and nothing is created.
    VkBuffer land_vb_ = VK_NULL_HANDLE;
    VkDeviceMemory land_mem_ = VK_NULL_HANDLE;
    Vertex *land_ptr_ = nullptr;
    static constexpr std::uint32_t kLandVerts = 25 * 6;
    std::vector<Draw> land_draws_;
    std::uint64_t land_frames_ = 0, land_shown_ = 0;
    bool land_logged_ = false, land_nofar_logged_ = false, land_had_ = false;
    int land_why_logged_ = 0;
    std::uint64_t land_far_skip_ = 0;
    std::uint64_t land_why_count_ = 0;

    // once per display frame (before the first eye): the plates of the newest snapshot as triangles in this mesh's view space
    void land_build_() {
        land_draws_.clear();
        if (skyo::landing::mode() == skyo::landing::Mode::Off) return;
        skyo::landing::Snapshot snap;
        if (!skyo::landing::snapshot(snap)) { land_had_ = false; return; }
        if (!land_had_) land_had_ = true, land_logged_ = false, land_why_logged_ = 0;   // a guide has just appeared: the first picture with it is logged again
        if (!mesh_ || stale_ || sm_only_own_ || mesh_->verts.empty() || !mesh_->flight) {
            if (land_why_logged_ < 3 && ++land_why_count_ % 120 == 1) ++land_why_logged_, std::fprintf(stderr, "[skyo-landing] the guide has %u plates but this picture is not drawn with them: mesh %s, stale %d, own-only %d, verts %zu, flight %d\n", snap.n, mesh_ ? "yes" : "no", stale_ ? 1 : 0, sm_only_own_ ? 1 : 0, mesh_ ? mesh_->verts.size() : 0, mesh_ && mesh_->flight ? 1 : 0);
            return;
        }
        const Mesh &ms = *mesh_;
        if (!ms.far_valid) {
            if (!land_nofar_logged_) land_nofar_logged_ = true, std::fprintf(stderr, "[skyo-landing] the guide has plates but this picture has no eye / view words (SKYO_VR_FARLAND off?): not drawn\n");
            return;
        }
        if (!land_vb_) make_buffer(sizeof(Vertex) * kLandVerts, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, land_vb_, land_mem_, reinterpret_cast<void **>(&land_ptr_));
        ++land_frames_;
        struct Item { float depth; std::uint32_t i; Vertex v[4]; };
        Item items[25];
        std::uint32_t ni = 0;
        const double sc = ms.far_scale;
        const double sg[3] = {1.0, -1.0, -1.0};
        for (std::uint32_t i = 0; i < snap.n && i < 25; ++i) {
            const skyo::landing::PlateOut &p = snap.p[i];
            Item it{};
            it.i = i;
            for (int c = 0; c < 4; ++c) {
                double d[3];
                for (int j = 0; j < 3; ++j) d[j] = p.c[c][j] - ms.far_eye[j];
                double m[3];
                for (int k = 0; k < 3; ++k) m[k] = sg[k] * sc * (d[0] * ms.far_m[0 * 3 + k] + d[1] * ms.far_m[1 * 3 + k] + d[2] * ms.far_m[2 * 3 + k]);
                if (c == 0) it.depth = static_cast<float>(d[0] * ms.far_m[2] + d[1] * ms.far_m[5] + d[2] * ms.far_m[8]);   // the first corner's depth along the game camera's axis
                it.v[c] = Vertex{static_cast<float>(m[0]), static_cast<float>(m[1]), static_cast<float>(m[2]), 0.0f, 0.0f,
                                 static_cast<std::uint32_t>(p.rgba[0]) | static_cast<std::uint32_t>(p.rgba[1]) << 8 | static_cast<std::uint32_t>(p.rgba[2]) << 16 | static_cast<std::uint32_t>(p.rgba[3]) << 24, 1.0f};
            }
            if (it.depth >= 2000.0f) { ++land_far_skip_; continue; }   // the trial's plates are not drawn from 2000 m or more
            items[ni++] = it;
        }
        if (ni == 0) return;
        for (std::uint32_t a = 1; a < ni; ++a)   // far to near (the game's sorted effect list draws the far ones first)
            for (std::uint32_t b = a; b > 0 && items[b].depth > items[b - 1].depth; --b) std::swap(items[b], items[b - 1]);
        std::uint32_t n = 0;
        for (std::uint32_t a = 0; a < ni; ++a) {   // a fan of four corners = two triangles
            const Vertex *q = items[a].v;
            land_ptr_[n++] = q[0], land_ptr_[n++] = q[1], land_ptr_[n++] = q[2];
            land_ptr_[n++] = q[0], land_ptr_[n++] = q[2], land_ptr_[n++] = q[3];
        }
        Draw d;
        d.key.blend = 1, d.key.depth_test = 1, d.key.depth_write = 0, d.key.color_write = 1, d.key.filter = 1;
        d.first = 0, d.count = n;
        land_draws_.push_back(d);
        ++land_shown_;
        if (!land_logged_) {
            land_logged_ = true;
            std::fprintf(stderr, "[skyo-landing] first picture with the guide: %u of %u plates in range, field %llu, nearest plate %.0f m deep, drawn blended, depth-tested, not depth-written\n", ni, snap.n, static_cast<unsigned long long>(ms.field), static_cast<double>(items[ni ? ni - 1 : 0].depth));
        }
    }
    void record_landing(int e, const Mat4 &proj, const Mat4 &view) {
        if (e == 0) land_build_();
        if (land_draws_.empty() || !land_vb_) return;
        const VkDeviceSize zero = 0;
        vkCmdBindVertexBuffers(cmd_, 0, 1, &land_vb_, &zero);
        record_list(land_draws_, false, mul(proj, view));
        vkCmdBindVertexBuffers(cmd_, 0, 1, &vb_, &zero);
    }

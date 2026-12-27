// ------------------------------------------------------------------------------------------------ B260 near houses and windmills change their walls by the clock (docs\NIGHT.md; SKYO_VR_NIGHT_NEAR, default 1; 0 = as the game draws them)
// Included inside class Renderer. The game picks the wall texture of a stone house (AIM 309 by day, 336 with lit windows at night) and of a windmill (298 / 337) once, when the object
// appears. So houses that stood there before 18:00 keep day walls. Here the game's own near draws take the walls the clock asks for: the same rule and the same field (Mesh::far_night)
// as our far copies, so near and far change together. Only OUR vertex copy (colour) and the texture bound for the draw change; the game's memory, its draws and their places do not.
//   night: night texture, vertex colour as in the model (houses 179, windmills 255, parts without texture 178): the game draws night walls unlit (0x1B9A48)
//   day:   day texture, that colour x the game's three lights
// AIM 309 / 336 / 337 are used by these objects only; 298 also by two other types, all more than 900 m from any windmill (checked in farobj.bin), so there the place decides.
struct NnRun { std::uint32_t first, count; int tex; };          // part of a draw; tex: object texture to bind, -1 = leave it
struct NnRec { std::uint32_t rec; double c[3], r; std::vector<FarVertex> v; std::size_t ntex = 0; };   // c: middle, world; r: reach; v: square-local vertices, the textured ones first
std::vector<NnRec> nn_recs_;
std::unordered_map<std::uint32_t, std::vector<NnRun>> nn_runs_; // by Draw::first of the mesh in the vertex buffer
bool nn_on_ = false;
int nn_day_tex_[2] = {-1, -1}, nn_state_ = -1;                  // object textures AIM 309 / 298; last logged state
std::uint32_t nn_logs_ = 0;

void nn_build(const std::vector<FarVertex> &baked) {   // from create_farobj, while the baked vertices are at hand
    const char *e = env("SKYO_VR_NIGHT_NEAR");
    nn_on_ = !(e && e[0] == '0') && env_num("SKYO_VR_FAROBJ_NIGHT", 1.0) != 0.0;
    int night[2] = {-1, -1};
    for (std::size_t i = 0; i < fo_tex_.size(); ++i) {
        const std::uint32_t a = fo_tex_[i].aim;
        if (a == 309) nn_day_tex_[0] = static_cast<int>(i); else if (a == 298) nn_day_tex_[1] = static_cast<int>(i); else if (a == 336) night[0] = static_cast<int>(i); else if (a == 337) night[1] = static_cast<int>(i);
    }
    if (nn_day_tex_[0] < 0 || nn_day_tex_[1] < 0 || night[0] < 0 || night[1] < 0) nn_on_ = false;
    for (int k = 0; k < 2 && nn_on_; ++k) nn_on_ = fo_tex_[nn_day_tex_[k]].w == fo_tex_[night[k]].w && fo_tex_[nn_day_tex_[k]].h == fo_tex_[night[k]].h;
    if (nn_on_) for (std::size_t ri = 0; ri < fo_recs_.size(); ++ri) {
        const FoRec &R = fo_recs_[ri];
        if (R.typ != 1 && R.typ != 168) continue;
        NnRec N;
        N.rec = static_cast<std::uint32_t>(ri);
        float mid[3] = {R.sph[0], R.sph[1], R.sph[2]};
        N.r = R.sph[3] + 2.0;
        if (R.typ == 168 && R.dyn >= 0) {   // the hub; the sails reach 83 m
            const FoDyn &D = fo_dyn_[R.dyn];
            for (int j = 0; j < 3; ++j) mid[j] = static_cast<float>(D.p[0] * R.Mr[j] + D.p[1] * R.Mr[3 + j] + D.p[2] * R.Mr[6 + j] + R.pos[j]);
            double r2 = 88.0 * 88.0;
            for (std::uint32_t v = R.v0; v < R.v0 + R.nv; ++v) r2 = std::max(r2, std::pow(double(baked[v].x) - mid[0], 2.0) + std::pow(double(baked[v].y) - mid[1], 2.0) + std::pow(double(baked[v].z) - mid[2], 2.0));   // and the tower's foot
            N.r = std::sqrt(r2) + 2.0;
        }
        N.c[0] = R.cx * 4000.0 + mid[0], N.c[1] = mid[1], N.c[2] = R.cz * 4000.0 + mid[2];
        const FoModel &Md = fo_models_[R.model];
        for (int pass = 0; pass < 2; ++pass) {
            for (std::uint32_t g = 0; g < Md.ng; ++g) {
                const FoGroup &G = fo_groups_[Md.g0 + g];
                if (G.tex == 0xFFFFFFFEu || (G.tex == 0xFFFFFFFFu) != (pass == 1)) continue;
                N.v.insert(N.v.end(), baked.begin() + R.v0 + G.first, baked.begin() + R.v0 + G.first + G.count / 3 * 3);
            }
            if (pass == 0) N.ntex = N.v.size();
        }
        nn_recs_.push_back(std::move(N));
    }
    std::fprintf(stderr, "[skyo-night] NEAR WALLS %s (SKYO_VR_NIGHT_NEAR=0 off): %zu houses and windmills; the game's own near copies change their walls at 18:00 and 06:00 like the far ones (our picture only)\n", nn_on_ ? "ON" : "off", nn_recs_.size());
}

// after every copy of a mesh into the vertex buffer
void nn_mesh() {
    nn_runs_.clear();
    if (!nn_on_ || !fo_ready_ || !fo_tex_all_ || nf_tex_.empty() || !mesh_ || !mesh_->far_valid || !mesh_->flight || !(mesh_->far_scale > 0.0f)) return;
    const Mesh &ms = *mesh_;
    const bool night = ms.far_night;
    const int from[2] = {night ? nn_day_tex_[0] : fo_night_tex_[0], night ? nn_day_tex_[1] : fo_night_tex_[1]};
    const int to[2] = {night ? fo_night_tex_[0] : nn_day_tex_[0], night ? fo_night_tex_[1] : nn_day_tex_[1]};
    if (from[0] < 0 || from[1] < 0 || to[0] < 0 || to[1] < 0 || !fo_tex_[to[0]].gpu.set || !fo_tex_[to[1]].gpu.set) return;
    auto world_draw = [](const Draw &d) { const DrawKey &k = d.key; return !d.own && !k.sky && k.color_write && k.depth_write && !k.alpha_mode && k.blend <= 1; };
    auto wrong = [&](const Draw &d) { if (!d.key.tme || !world_draw(d)) return -1; const auto it = nf_tex_.find(d.key.tex); return it == nf_tex_.end() ? -1 : static_cast<int>(it->second) == from[0] ? 0 : static_cast<int>(it->second) == from[1] ? 1 : -1; };
    bool any = false;
    for (const Draw &d : ms.world) if (wrong(d) >= 0) { any = true; break; }
    std::uint32_t n_tri = 0, n_plain = 0, n_face = 0;
    if (any) {
        const double sc = ms.far_scale;
        auto rel = [&](const Vertex &v, double *p) { for (int j = 0; j < 3; ++j) p[j] = (ms.far_m[j * 3] * v.x - ms.far_m[j * 3 + 1] * v.y - ms.far_m[j * 3 + 2] * v.z) / sc; };   // the inverse of record_farobj's matrix: to the eye-relative world, game metres
        struct Near { const NnRec *n; double c[3], o[3]; int typ; };   // middle and square origin, eye-relative
        std::vector<Near> near_recs;
        for (const NnRec &N : nn_recs_) {
            const FoRec &R = fo_recs_[N.rec];
            Near q{&N, {N.c[0] - ms.far_eye[0], N.c[1] - ms.far_eye[1], N.c[2] - ms.far_eye[2]}, {R.cx * 4000.0 - ms.far_eye[0], -ms.far_eye[1], R.cz * 4000.0 - ms.far_eye[2]}, R.typ == 1 ? 0 : 1};
            if (std::fabs(q.c[0]) < 2800.0 && std::fabs(q.c[2]) < 2800.0) near_recs.push_back(q);   // the game's objects live to 2500 m
        }
        auto owner = [&](const double (*p)[3], int typ) -> const Near * {   // the object this triangle belongs to: the nearest one that holds all its corners
            const Near *best = nullptr;
            double bd = 1e30;
            for (const Near &q : near_recs) {
                if (typ >= 0 && q.typ != typ) continue;
                double far2 = 0, sum = 0;
                for (int c = 0; c < 3; ++c) { double d2 = 0; for (int j = 0; j < 3; ++j) d2 += (p[c][j] - q.c[j]) * (p[c][j] - q.c[j]); far2 = std::max(far2, d2), sum += d2; }
                const double dist = std::sqrt(q.c[0] * q.c[0] + q.c[1] * q.c[1] + q.c[2] * q.c[2]), rr = q.n->r + 0.003 * dist;
                if (far2 <= rr * rr && sum < bd) bd = sum, best = &q;
            }
            return best;
        };
        auto face = [](const double (*p)[3], double *n) {   // of length 1, towards the eye
            const double a[3] = {p[1][0] - p[0][0], p[1][1] - p[0][1], p[1][2] - p[0][2]}, b[3] = {p[2][0] - p[0][0], p[2][1] - p[0][1], p[2][2] - p[0][2]};
            n[0] = a[1] * b[2] - a[2] * b[1], n[1] = a[2] * b[0] - a[0] * b[2], n[2] = a[0] * b[1] - a[1] * b[0];
            double l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (l < 1e-9) { n[0] = n[2] = 0.0, n[1] = -1.0; return; }
            if (n[0] * p[0][0] + n[1] * p[0][1] + n[2] * p[0][2] > 0.0) l = -l;
            for (int j = 0; j < 3; ++j) n[j] /= l;
        };
        auto match = [&](const Near &q, const double (*p)[3], bool textured) -> long {   // which of the object's own (still) triangles this one is, or a cut-off part of; -1 = none
            const double tol = 0.4 + 0.003 * std::sqrt(p[0][0] * p[0][0] + p[0][1] * p[0][1] + p[0][2] * p[0][2]);
            const std::vector<FarVertex> &v = q.n->v;
            long best = -1;
            double bd = 1e30;
            for (std::size_t t = textured ? 0 : q.n->ntex, e = textured ? q.n->ntex : v.size(); t + 2 < e; t += 3) {
                double w[3][3], n[3], sum = 0;
                bool in = true;
                for (int c = 0; c < 3; ++c) w[c][0] = v[t + c].x + q.o[0], w[c][1] = v[t + c].y + q.o[1], w[c][2] = v[t + c].z + q.o[2];
                for (int j = 0; j < 3 && in; ++j) {
                    const double lo = std::min({w[0][j], w[1][j], w[2][j]}) - tol, hi = std::max({w[0][j], w[1][j], w[2][j]}) + tol;
                    for (int c = 0; c < 3; ++c) in = in && p[c][j] >= lo && p[c][j] <= hi;
                }
                if (!in) continue;
                face(w, n);
                for (int c = 0; c < 3 && in; ++c) {
                    double d = 0, m = 1e30;
                    for (int j = 0; j < 3; ++j) d += (p[c][j] - w[0][j]) * n[j];
                    for (int k = 0; k < 3; ++k) m = std::min(m, (p[c][0] - w[k][0]) * (p[c][0] - w[k][0]) + (p[c][1] - w[k][1]) * (p[c][1] - w[k][1]) + (p[c][2] - w[k][2]) * (p[c][2] - w[k][2]));
                    in = std::fabs(d) <= tol, sum += m;
                }
                if (in && sum < bd) bd = sum, best = static_cast<long>(t);
            }
            return best;
        };
        const float *L = ms.far_light;
        std::uint8_t *out = vb_ptr_;
        auto colour = [&](std::uint32_t vi, const double *n, double base) {   // write only: the buffer is mapped GPU memory
            std::uint32_t c = ms.verts[vi].rgba & 0xFF000000u;
            for (int k = 0; k < 3; ++k) {
                double lit = 1.0;
                if (!night) { lit = L[24 + k]; for (int i = 0; i < 3; ++i) lit += L[12 + 4 * i + k] * std::max(0.0, n[0] * L[i] + n[1] * L[4 + i] + n[2] * L[8 + i]); }
                c |= static_cast<std::uint32_t>(std::min(255.0, std::max(0.0, std::floor(base * lit)))) << (8 * k);
            }
            std::memcpy(out + vi * sizeof(Vertex) + offsetof(Vertex, rgba), &c, 4);
        };
        auto paint = [&](std::uint32_t t, const double (*p)[3], const Near *q, long own, double base) {   // own: the object's triangle (its corner normals light it by day), -1: a turning sail, the face's normal
            double n[3] = {0, -1, 0};
            if (!night && (own < 0 || !q)) face(p, n), n_face += 3;
            for (std::uint32_t c = 0; c < 3; ++c) {
                if (!night && own >= 0 && q) {
                    double bd = 1e30;
                    for (long i = own; i < own + 3; ++i) {
                        const FarVertex &v = q->n->v[static_cast<std::size_t>(i)];
                        const double d[3] = {v.x + q->o[0] - p[c][0], v.y + q->o[1] - p[c][1], v.z + q->o[2] - p[c][2]}, d2 = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
                        if (d2 >= bd) continue;
                        std::int8_t b[4];
                        std::memcpy(b, &v.nrm, 4);
                        const double l = std::max(1.0, std::sqrt(double(b[0]) * b[0] + double(b[1]) * b[1] + double(b[2]) * b[2]));
                        bd = d2;
                        for (int j = 0; j < 3; ++j) n[j] = b[j] / l;
                    }
                }
                colour(t + c, n, base);
            }
        };
        for (const Draw &d : ms.world) {
            const int typ = wrong(d);
            if (typ < 0 && (d.key.tme || !world_draw(d))) continue;
            std::vector<NnRun> runs;
            bool some = false;
            for (std::uint32_t t = d.first; t + 2 < d.first + d.count && t + 2 < ms.verts.size(); t += 3) {
                double p[3][3];
                for (std::uint32_t c = 0; c < 3; ++c) rel(ms.verts[t + c], p[c]);
                const Near *q = nullptr;
                if (typ != 0 || !night) q = owner(p, typ);
                if (typ < 0) {   // a part without texture
                    if (!q) continue;
                    const long own = match(*q, p, false);
                    if (own >= 0 || q->typ == 1) paint(t, p, q, own, 178.0), ++n_plain;   // near a windmill nothing else is without texture (I)
                    continue;
                }
                const bool swap = typ == 0 || q;   // 298 may belong to something else, 309 / 336 not; 337 neither, but it is near its windmill anyway
                if (swap) paint(t, p, q, night || !q ? -1 : match(*q, p, true), typ == 0 ? 179.0 : 255.0), ++n_tri, some = true;
                const int tex = swap ? to[typ] : -1;
                if (!runs.empty() && runs.back().tex == tex) runs.back().count += 3; else runs.push_back(NnRun{t, 3, tex});
            }
            if (some) nn_runs_[d.first] = std::move(runs);
        }
    }
    const int state = any ? (night ? 1 : 0) : 2;
    if (state != nn_state_ && nn_logs_ < 60) {
        nn_state_ = state, ++nn_logs_;
        if (any) std::fprintf(stderr, "[skyo-night] NEAR WALLS field %llu: near copies with %s walls are drawn with %s walls: %u triangles in %zu draws, %u without texture, %u corners by face normal\n", static_cast<unsigned long long>(ms.field),
                              night ? "day" : "night", night ? "night" : "day", n_tri, nn_runs_.size(), n_plain, n_face);
        else std::fprintf(stderr, "[skyo-night] NEAR WALLS field %llu: every near copy in the picture has the right walls\n", static_cast<unsigned long long>(ms.field));
    }
}

// in record_list, everything but the texture is set: true = this draw was drawn here (set 0 is then unknown)
bool nn_draw(const Draw &d, VkPipelineLayout pl, VkDescriptorSet set, const PushConstants &pc0, bool nearest) {
    if (nn_runs_.empty()) return false;
    const auto it = nn_runs_.find(d.first);
    if (it == nn_runs_.end()) return false;
    for (const NnRun &r : it->second) {
        PushConstants pc = pc0;
        VkDescriptorSet s = set;
        if (r.tex >= 0) {
            float us = 1.0f, vs = 1.0f;
            s = fo_tex_[r.tex].gpu.set;
            const bool pack = tp_.pick(fo_tex_[r.tex].gpu, s, us, vs, nearest);
            pc.p[0] = (pc.p[0] & ~(1u << 23)) | (pack ? 1u << 23 : 0u);
            pc.p[2] = us != 1.0f ? texpack::float_bits(us) : 0u, pc.p[3] = vs != 1.0f ? texpack::float_bits(vs) : 0u;
        }
        vkCmdBindDescriptorSets(cmd_, VK_PIPELINE_BIND_POINT_GRAPHICS, pl, 0, 1, &s, 0, nullptr);
        vkCmdPushConstants(cmd_, pl, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof pc, &pc);
        vkCmdDraw(cmd_, r.count, 1, r.first, 0);
    }
    return true;
}

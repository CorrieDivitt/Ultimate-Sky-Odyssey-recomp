// ------------------------------------------------------------------------------------------------ B230 contact darkening (docs\SHADOWS.md, last section; SKYO_VR_CONTACT, default 1; 0 = off)
// Included inside class Renderer (before vr_shadow.inc). For every placed object a small top-down darkness picture is worked out ONCE at start, on the player's PC, from the object's own triangles
// (farobj.bin, made from the player's disc): darkest at the wall, gone at a distance that suits the object's height. Each texel also keeps how high above the object's lowest point its nearest wall
// starts and ends, so the land shader (shaders\far_sh.frag) darkens only ground the object touches or nearly touches (slopes, sunk and floating objects, bridge decks). The pictures are fixed to the
// world; the land looks them up through a grid per 4 km chunk. No screen-space work; nothing is drawn.
bool co_on_ = false;
float co_strength_ = 0.45f;
std::vector<std::uint32_t> co_data_;   // the storage buffer: [0] unused, [1] unused, [2 .. 2801] chunk table, cell blocks, record lists, records (8 words), texels
VkBuffer co_buf_ = VK_NULL_HANDLE;
VkDeviceMemory co_mem_ = VK_NULL_HANDLE;
static std::uint32_t co_bits(float f) { std::uint32_t u; std::memcpy(&u, &f, 4); return u; }

void co_build(const std::vector<FarVertex> &baked) {   // from create_farobj, while the baked (rotated, chunk-local) vertices are at hand
    const char *sw = env("SKYO_VR_CONTACT");
    if (sw && sw[0] == '0') { std::fprintf(stderr, "[skyo-contact] CONTACT off (SKYO_VR_CONTACT=0)\n"); return; }
    co_strength_ = static_cast<float>(std::min(1.0, std::max(0.0, env_num("SKYO_VR_CONTACT_STRENGTH", 0.45))));
    const auto t0 = Clock::now();
    struct Pic { float x0, z0, cell, base; int w, h; std::uint32_t off; };
    std::vector<Pic> pics;
    std::vector<std::uint32_t> texels;
    std::vector<float> lo, hi;
    std::vector<int> seed;
    for (const FoChunk &ch : fo_chunks_) for (std::uint32_t ri = ch.r0; ri < ch.r0 + ch.nr; ++ri) {
        const FoRec &R = fo_recs_[ri];
        if (!sh_obj_type_casts(R.typ)) continue;
        const FoModel &Md = fo_models_[R.model];
        float xmin = 1e30f, xmax = -1e30f, zmin = 1e30f, zmax = -1e30f, ylow = -1e30f, ytop = 1e30f;   // world y is down: the lowest point has the largest y
        for (std::uint32_t g = 0; g < Md.ng; ++g) {
            const FoGroup &G = fo_groups_[Md.g0 + g];
            if (G.tex == 0xFFFFFFFEu) continue;
            for (std::uint32_t v = 0; v < G.count; ++v) {
                const FarVertex &p = baked[R.v0 + G.first + v];
                xmin = std::min(xmin, p.x), xmax = std::max(xmax, p.x), zmin = std::min(zmin, p.z), zmax = std::max(zmax, p.z), ylow = std::max(ylow, p.y), ytop = std::min(ytop, p.y);
            }
        }
        if (xmax < xmin) continue;
        const float H = ylow - ytop, ext = std::max(xmax - xmin, zmax - zmin);
        const bool big = ext > 200.0f;                                             // forest blocks: they follow the terrain, so no height rule here
        const float Rad = R.typ == 144 ? 10.0f : std::min(22.0f, std::max(5.0f, 4.0f + 0.3f * H));
        const float allow = big ? 1e30f : std::max(6.0f, 0.35f * H);               // roofs, blades, tree crowns and decks higher than this over the lowest point do not darken
        const float cell = std::max({std::min(2.75f, std::max(0.9f, Rad / 8.0f)), ext / 200.0f, big ? 4.0f : 0.0f});
        Pic P;
        P.cell = cell, P.base = ylow;
        P.w = static_cast<int>(std::ceil((xmax - xmin + 2.0f * Rad) / cell)) + 3, P.h = static_cast<int>(std::ceil((zmax - zmin + 2.0f * Rad) / cell)) + 3;
        if (P.w > 1024 || P.h > 1024) continue;
        const float lx0 = xmin - Rad - cell, lz0 = zmin - Rad - cell;              // chunk-local position of texel (0, 0)
        P.x0 = static_cast<float>(ch.x * 4000.0 + lx0), P.z0 = static_cast<float>(ch.z * 4000.0 + lz0);
        const std::size_t n = static_cast<std::size_t>(P.w) * P.h;
        lo.assign(n, 1e30f), hi.assign(n, -1e30f), seed.assign(n, -1);
        for (std::uint32_t g = 0; g < Md.ng; ++g) {                                // every triangle sampled at half a cell: walls seen from above are lines
            const FoGroup &G = fo_groups_[Md.g0 + g];
            if (G.tex == 0xFFFFFFFEu) continue;
            for (std::uint32_t t = 0; t + 2 < G.count; t += 3) {
                const FarVertex *a = &baked[R.v0 + G.first + t], *b = a + 1, *c = a + 2;
                const auto len = [](const FarVertex *p, const FarVertex *q) { return std::sqrt((p->x - q->x) * (p->x - q->x) + (p->y - q->y) * (p->y - q->y) + (p->z - q->z) * (p->z - q->z)); };
                const int m = std::max(1, std::min(400, static_cast<int>(std::ceil(std::max({len(a, b), len(b, c), len(c, a)}) / (0.5f * cell)))));
                for (int i = 0; i <= m; ++i) for (int j = 0; j <= m - i; ++j) {
                    const float u = static_cast<float>(i) / m, v = static_cast<float>(j) / m, w = 1.0f - u - v;
                    const int cx = static_cast<int>(std::floor((w * a->x + u * b->x + v * c->x - lx0) / cell + 0.5f)), cz = static_cast<int>(std::floor((w * a->z + u * b->z + v * c->z - lz0) / cell + 0.5f));
                    if (cx < 0 || cz < 0 || cx >= P.w || cz >= P.h) continue;
                    const float hh = ylow - (w * a->y + u * b->y + v * c->y);      // height above the object's lowest point
                    const std::size_t k = static_cast<std::size_t>(cz) * P.w + cx;
                    lo[k] = std::min(lo[k], hh), hi[k] = std::max(hi[k], hh);
                }
            }
        }
        for (std::size_t k = 0; k < n; ++k) if (lo[k] <= allow) seed[k] = static_cast<int>(k);
        // nearest wall cell for every cell: two sweeps that pass the nearest seed on
        const auto d2 = [&](int s, int x, int z) { const int dx = s % P.w - x, dz = s / P.w - z; return dx * dx + dz * dz; };
        const auto take = [&](int x, int z, int ox, int oz) {
            if (ox < 0 || oz < 0 || ox >= P.w || oz >= P.h) return;
            const int s = seed[static_cast<std::size_t>(oz) * P.w + ox];
            if (s < 0) return;
            int &me = seed[static_cast<std::size_t>(z) * P.w + x];
            if (me < 0 || d2(s, x, z) < d2(me, x, z)) me = s;
        };
        for (int z = 0; z < P.h; ++z) { for (int x = 0; x < P.w; ++x) take(x, z, x - 1, z), take(x, z, x, z - 1), take(x, z, x - 1, z - 1), take(x, z, x + 1, z - 1); for (int x = P.w - 1; x >= 0; --x) take(x, z, x + 1, z); }
        for (int z = P.h - 1; z >= 0; --z) { for (int x = P.w - 1; x >= 0; --x) take(x, z, x + 1, z), take(x, z, x, z + 1), take(x, z, x + 1, z + 1), take(x, z, x - 1, z + 1); for (int x = 0; x < P.w; ++x) take(x, z, x - 1, z); }
        P.off = static_cast<std::uint32_t>(texels.size());
        texels.resize(texels.size() + n, 0u);
        for (int z = 0; z < P.h; ++z) for (int x = 0; x < P.w; ++x) {
            const std::size_t k = static_cast<std::size_t>(z) * P.w + x;
            const int s = seed[k];
            if (s < 0 || x == 0 || z == 0 || x == P.w - 1 || z == P.h - 1) continue;
            const float d = std::max(0.0f, std::sqrt(static_cast<float>(d2(s, x, z))) * cell - 0.5f * cell);
            if (d >= Rad) continue;
            const float f = (1.0f - d / Rad) * (1.0f - d / Rad);
            const auto q = [](float m) { return static_cast<std::uint32_t>(std::min(4095.0f, std::max(0.0f, m * 4.0f + 0.5f))); };
            texels[P.off + k] = static_cast<std::uint32_t>(f * 255.0f + 0.5f) | q(lo[s]) << 8 | q(hi[s]) << 20;
        }
        pics.push_back(P);
    }
    if (pics.empty()) return;
    // the grid: per 4 km chunk 64 x 64 cells of 62.5 m, each a list of the pictures that reach it
    std::map<int, std::vector<std::vector<std::uint32_t>>> blocks;
    for (std::uint32_t i = 0; i < pics.size(); ++i) {
        const Pic &P = pics[i];
        const int gx0 = static_cast<int>(std::floor(P.x0 / 62.5f)), gx1 = static_cast<int>(std::floor((P.x0 + P.cell * (P.w - 1)) / 62.5f));
        const int gz0 = static_cast<int>(std::floor(P.z0 / 62.5f)), gz1 = static_cast<int>(std::floor((P.z0 + P.cell * (P.h - 1)) / 62.5f));
        for (int gz = std::max(0, gz0); gz <= std::min(70 * 64 - 1, gz1); ++gz)
            for (int gx = std::max(0, gx0); gx <= std::min(40 * 64 - 1, gx1); ++gx) {
                auto &b = blocks[(gz / 64) * 40 + gx / 64];
                if (b.empty()) b.resize(4096);
                b[static_cast<std::size_t>(gz % 64) * 64 + gx % 64].push_back(i);
            }
    }
    co_data_.assign(2802, 0u);
    for (const auto &kv : blocks) co_data_[2 + kv.first] = static_cast<std::uint32_t>(co_data_.size()), co_data_.resize(co_data_.size() + 4096, 0u);
    std::size_t entries = 0;
    for (const auto &kv : blocks) for (const auto &l : kv.second) entries += std::min<std::size_t>(l.size(), 12);
    const std::uint32_t list0 = static_cast<std::uint32_t>(co_data_.size()), rec0 = list0 + static_cast<std::uint32_t>(entries), tex0 = rec0 + 8u * static_cast<std::uint32_t>(pics.size());
    std::uint32_t at = list0, over = 0;
    co_data_.resize(tex0, 0u);
    for (const auto &kv : blocks) for (std::size_t c = 0; c < 4096; ++c) {
        const auto &l = kv.second[c];
        if (l.empty()) continue;
        const std::uint32_t n = static_cast<std::uint32_t>(std::min<std::size_t>(l.size(), 12));
        over += l.size() > 12;
        co_data_[co_data_[2 + kv.first] + c] = at << 4 | n;
        for (std::uint32_t k = 0; k < n; ++k) co_data_[at++] = rec0 + 8u * l[k];
    }
    for (std::size_t i = 0; i < pics.size(); ++i) {
        const Pic &P = pics[i];
        std::uint32_t *r = &co_data_[rec0 + 8 * i];
        r[0] = co_bits(P.x0), r[1] = co_bits(P.z0), r[2] = co_bits(1.0f / P.cell), r[3] = co_bits(P.base), r[4] = static_cast<std::uint32_t>(P.w), r[5] = static_cast<std::uint32_t>(P.h), r[6] = tex0 + P.off, r[7] = 0;
    }
    co_data_.insert(co_data_.end(), texels.begin(), texels.end());
    co_on_ = true;
    std::fprintf(stderr, "[skyo-contact] CONTACT built: %zu object pictures, %zu texels, %zu grid chunks, %u cells over 12 pictures, %.1f MB, %.0f ms (strength %.2f = SKYO_VR_CONTACT_STRENGTH)\n", pics.size(), texels.size(), blocks.size(), over,
                 co_data_.size() * 4.0 / 1048576.0, ms_between(t0, Clock::now()), static_cast<double>(co_strength_));
}

void co_create_buffer() {   // from create_shadow (a 4-word stand-in when off: the descriptor needs a buffer)
    const VkDeviceSize size = std::max<std::size_t>(co_data_.size(), 4) * 4;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = size, bi.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    vk_check(vkCreateBuffer(dev_, &bi, nullptr, &co_buf_), "vkCreateBuffer(contact)");
    VkMemoryRequirements rq;
    vkGetBufferMemoryRequirements(dev_, co_buf_, &rq);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = rq.size;
    // written once; the fragment shader reads it, so GPU memory the CPU can write is preferred (resizable BAR), else system memory
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(gpu_, &mp);
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool got = false;
    for (std::uint32_t i = 0; i < mp.memoryTypeCount && !got; ++i)
        if ((rq.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & (host | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) == (host | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            ai.memoryTypeIndex = i;
            got = vkAllocateMemory(dev_, &ai, nullptr, &co_mem_) == VK_SUCCESS;
        }
    if (!got) {
        ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, host);
        vk_check(vkAllocateMemory(dev_, &ai, nullptr, &co_mem_), "vkAllocateMemory(contact)");
    }
    vk_check(vkBindBufferMemory(dev_, co_buf_, co_mem_, 0), "vkBindBufferMemory(contact)");
    void *p = nullptr;
    vk_check(vkMapMemory(dev_, co_mem_, 0, size, 0, &p), "vkMapMemory(contact)");
    std::memset(p, 0, static_cast<std::size_t>(size));
    if (!co_data_.empty()) std::memcpy(p, co_data_.data(), co_data_.size() * 4);
    co_data_.clear(), co_data_.shrink_to_fit();
}

void sh_fill_co(float *u, const Mesh &ms) {   // uniform words ct, ct2 (shaders\shadow_common.glsl)
    if (!co_on_) return;
    u[176] = co_strength_, u[177] = static_cast<float>(ms.far_eye[0]), u[178] = static_cast<float>(ms.far_eye[2]);
    u[180] = 1500.0f, u[181] = 2500.0f;   // fades out between these distances from the eye
}

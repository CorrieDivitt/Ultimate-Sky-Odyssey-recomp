// B280 SKYO_FLAT_FRAMES (flat only; default 2; 1 = one frame in flight, as before): the CPU records a picture while the GPU still draws the one before. Included inside Renderer.
//
// Rule: the CPU never writes memory that the GPU may still read, and nothing is freed or rewritten under a frame in flight. Done in one place, so no write site had to change:
//  - every mapped buffer (uniforms, vertices, staging): the pointer handed out is ordinary memory (a "shadow"). Before every queue submission the pages written since the last one
//    (Windows write watch) are copied to a per-submission staging arena and, on the GPU, from there into the real buffer, behind a full barrier: the real buffers change in queue
//    order, after the frame before has finished with them. Buffers made only as copy targets (read-backs) are left mapped.
//  - that barrier also keeps the GPU's work in order (frame N starts when N-1 is done), so images and device buffers shared by both frames are as safe as before.
//  - destroying an object or rewriting a descriptor set first waits for the frames in flight (the guarantee the one fence used to give).
//  - command buffer, fence, acquire semaphore, read-back buffers and the GPU-time query: one of each per frame (swapped at the start of the loop, vr_flat_render.inc).
// The member functions below have the names of the Vulkan calls, so every call inside Renderer goes through them; with 1 frame (and in VR) they pass straight on.
    int fl_state_ = -1;
    bool fl_dead_ = false;
    bool fl_two() {
        if (fl_state_ < 0) {
#ifdef _WIN32
            const char *e = std::getenv("SKYO_FLAT_FRAMES");
            fl_state_ = flat_ && !(e && e[0] == '1') ? 1 : 0;
            if (flat_) std::fprintf(stderr, "[skyo-flat] frames in flight: %d (SKYO_FLAT_FRAMES; 1 = as before)\n", fl_state_ ? 2 : 1);
#else
            fl_state_ = 0;
#endif
        }
        return fl_state_ == 1;
    }
    struct FlBuf { VkDeviceSize size = 0; bool readback = false; VkDeviceMemory mem = VK_NULL_HANDLE; std::uint8_t *shadow = nullptr; };
    std::unordered_map<VkBuffer, FlBuf> fl_bufs_;
    std::unordered_map<VkDeviceMemory, VkBuffer> fl_mems_;
    struct FlCtx { VkCommandBuffer cmd = VK_NULL_HANDLE; VkFence fence = VK_NULL_HANDLE; VkBuffer buf = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; std::uint8_t *ptr = nullptr; VkDeviceSize cap = 0; };
    static constexpr int kFlCtx = 4;
    FlCtx fl_ctx_[kFlCtx];
    int fl_ctx_i_ = 0;
    std::vector<void *> fl_pages_;
    VkFence fl_other_fence_ = VK_NULL_HANDLE, fl_open_fence_ = VK_NULL_HANDLE;   // the other frame's fence; a fence that is reset and not yet submitted (never waited for)
    std::uint64_t fl_drains_ = 0, fl_bytes_ = 0;
    double fl_drain_ms_ = 0;

    // wait until no frame in flight is still running
    void fl_drain() {
        if (fl_dead_ || !fl_other_fence_) return;
        const VkFence f[2] = {fence_, fl_other_fence_};
        for (VkFence x : f)
            if (x && x != fl_open_fence_ && vkGetFenceStatus(dev_, x) == VK_NOT_READY) {
                const auto t0 = Clock::now();
                vk_check(::vkWaitForFences(dev_, 1, &x, VK_TRUE, UINT64_MAX), "vkWaitForFences(drain)");
                ++fl_drains_, fl_drain_ms_ += ms_between(t0, Clock::now());
            }
    }
    void fl_flush() {
#ifdef _WIN32
        struct Part { VkBuffer buf; const std::uint8_t *src; VkDeviceSize off, len; };
        std::vector<Part> parts;
        VkDeviceSize total = 0;
        for (auto &kv : fl_bufs_) {
            FlBuf &b = kv.second;
            if (!b.shadow) continue;
            fl_pages_.resize(static_cast<std::size_t>((b.size + 4095) / 4096));
            ULONG_PTR n = fl_pages_.size();
            DWORD gran = 0;
            if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, b.shadow, static_cast<SIZE_T>(b.size), fl_pages_.data(), &n, &gran) != 0) fail("GetWriteWatch failed");
            for (ULONG_PTR i = 0; i < n;) {
                ULONG_PTR j = i + 1;
                while (j < n && static_cast<std::uint8_t *>(fl_pages_[j]) == static_cast<std::uint8_t *>(fl_pages_[j - 1]) + gran) ++j;
                const VkDeviceSize off = static_cast<VkDeviceSize>(static_cast<std::uint8_t *>(fl_pages_[i]) - b.shadow);
                const VkDeviceSize len = std::min<VkDeviceSize>((j - i) * gran, b.size - off);
                parts.push_back({kv.first, b.shadow + off, off, len});
                total += (len + 15) & ~VkDeviceSize(15);
                i = j;
            }
        }
        FlCtx &c = fl_ctx_[fl_ctx_i_];
        fl_ctx_i_ = (fl_ctx_i_ + 1) % kFlCtx;
        if (!c.cmd) {
            VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
            cai.commandPool = pool_, cai.commandBufferCount = 1;
            vk_check(vkAllocateCommandBuffers(dev_, &cai, &c.cmd), "vkAllocateCommandBuffers(flush)");
            VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
            vk_check(vkCreateFence(dev_, &fci, nullptr, &c.fence), "vkCreateFence(flush)");
        }
        vk_check(::vkWaitForFences(dev_, 1, &c.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences(flush)");
        ::vkResetFences(dev_, 1, &c.fence);
        if (total > c.cap || (c.cap > (32u << 20) && total < c.cap / 8)) {
            if (c.buf) ::vkDestroyBuffer(dev_, c.buf, nullptr), ::vkFreeMemory(dev_, c.mem, nullptr);
            c.cap = std::max<VkDeviceSize>(total + total / 4, 8u << 20);
            VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            bi.size = c.cap, bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            vk_check(::vkCreateBuffer(dev_, &bi, nullptr, &c.buf), "vkCreateBuffer(flush)");
            VkMemoryRequirements rq;
            vkGetBufferMemoryRequirements(dev_, c.buf, &rq);
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
            ai.allocationSize = rq.size;
            ai.memoryTypeIndex = mem_type(rq.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            vk_check(vkAllocateMemory(dev_, &ai, nullptr, &c.mem), "vkAllocateMemory(flush)");
            vk_check(::vkBindBufferMemory(dev_, c.buf, c.mem, 0), "vkBindBufferMemory(flush)");
            void *p = nullptr;
            vk_check(::vkMapMemory(dev_, c.mem, 0, c.cap, 0, &p), "vkMapMemory(flush)");
            c.ptr = static_cast<std::uint8_t *>(p);
        }
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        ::vkResetCommandBuffer(c.cmd, 0);
        vk_check(vkBeginCommandBuffer(c.cmd, &bi), "vkBeginCommandBuffer(flush)");
        VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
        mb.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        ::vkCmdPipelineBarrier(c.cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        VkDeviceSize at = 0;
        for (const Part &p : parts) {
            std::memcpy(c.ptr + at, p.src, static_cast<std::size_t>(p.len));
            const VkBufferCopy rg{at, p.off, p.len};
            vkCmdCopyBuffer(c.cmd, c.buf, p.buf, 1, &rg);
            at += (p.len + 15) & ~VkDeviceSize(15);
        }
        fl_bytes_ += total;
        mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_MEMORY_WRITE_BIT, mb.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
        ::vkCmdPipelineBarrier(c.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        vk_check(vkEndCommandBuffer(c.cmd), "vkEndCommandBuffer(flush)");
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1, si.pCommandBuffers = &c.cmd;
        vk_check(::vkQueueSubmit(queue_, 1, &si, c.fence), "vkQueueSubmit(flush)");
#endif
    }
    void fl_forget(VkBuffer b) {
        const auto it = fl_bufs_.find(b);
        if (it == fl_bufs_.end()) return;
#ifdef _WIN32
        if (it->second.shadow) VirtualFree(it->second.shadow, 0, MEM_RELEASE);
#endif
        if (it->second.mem) fl_mems_.erase(it->second.mem);
        fl_bufs_.erase(it);
    }
    void fl_shutdown() {   // the device is idle
        fl_dead_ = true;
        for (FlCtx &c : fl_ctx_) {
            if (c.buf) ::vkDestroyBuffer(dev_, c.buf, nullptr), ::vkFreeMemory(dev_, c.mem, nullptr);
            if (c.fence) vkDestroyFence(dev_, c.fence, nullptr);
            c = FlCtx{};
        }
    }

    VkResult vkCreateBuffer(VkDevice d, const VkBufferCreateInfo *ci, const VkAllocationCallbacks *a, VkBuffer *out) {
        if (!fl_two()) return ::vkCreateBuffer(d, ci, a, out);
        VkBufferCreateInfo c = *ci;
        const bool readback = c.usage == VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        c.usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        const VkResult r = ::vkCreateBuffer(d, &c, a, out);
        if (r == VK_SUCCESS) fl_bufs_[*out] = FlBuf{ci->size, readback, VK_NULL_HANDLE, nullptr};
        return r;
    }
    VkResult vkBindBufferMemory(VkDevice d, VkBuffer b, VkDeviceMemory m, VkDeviceSize off) {
        const VkResult r = ::vkBindBufferMemory(d, b, m, off);
        if (r == VK_SUCCESS && fl_two()) {
            const auto it = fl_bufs_.find(b);
            if (it != fl_bufs_.end()) it->second.mem = m, fl_mems_[m] = b;
        }
        return r;
    }
    VkResult vkMapMemory(VkDevice d, VkDeviceMemory m, VkDeviceSize off, VkDeviceSize size, VkMemoryMapFlags flags, void **map) {
#ifdef _WIN32
        if (fl_two()) {
            const auto it = fl_mems_.find(m);
            if (it != fl_mems_.end()) {
                FlBuf &b = fl_bufs_[it->second];
                if (!b.readback && off == 0) {
                    if (!b.shadow) b.shadow = static_cast<std::uint8_t *>(VirtualAlloc(nullptr, static_cast<SIZE_T>(b.size), MEM_RESERVE | MEM_COMMIT | MEM_WRITE_WATCH, PAGE_READWRITE));
                    if (!b.shadow) return VK_ERROR_OUT_OF_HOST_MEMORY;
                    *map = b.shadow;
                    return VK_SUCCESS;
                }
            }
        }
#endif
        return ::vkMapMemory(d, m, off, size, flags, map);
    }
    void vkUnmapMemory(VkDevice d, VkDeviceMemory m) {
        if (fl_two()) {
            const auto it = fl_mems_.find(m);
            if (it != fl_mems_.end() && fl_bufs_[it->second].shadow) { fl_flush(); return; }   // the last writes go over now; the shadow lives as long as the buffer
        }
        ::vkUnmapMemory(d, m);
    }
    VkResult vkQueueSubmit(VkQueue q, std::uint32_t n, const VkSubmitInfo *si, VkFence f) {
        if (fl_two() && !fl_dead_) fl_flush();
        const VkResult r = ::vkQueueSubmit(q, n, si, f);
        if (f && f == fl_open_fence_) fl_open_fence_ = VK_NULL_HANDLE;
        return r;
    }
    VkResult vkResetFences(VkDevice d, std::uint32_t n, const VkFence *f) {
        if (n == 1) fl_open_fence_ = *f;
        return ::vkResetFences(d, n, f);
    }
    void vkCmdPipelineBarrier(VkCommandBuffer c, VkPipelineStageFlags src, VkPipelineStageFlags dst, VkDependencyFlags dep, std::uint32_t nm, const VkMemoryBarrier *m, std::uint32_t nb, const VkBufferMemoryBarrier *b, std::uint32_t ni, const VkImageMemoryBarrier *i) {
        if (fl_two() && src == VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT) src = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;   // a layout change must wait for the frame before, which may still use the image
        ::vkCmdPipelineBarrier(c, src, dst, dep, nm, m, nb, b, ni, i);
    }
    void vkUpdateDescriptorSets(VkDevice d, std::uint32_t nw, const VkWriteDescriptorSet *w, std::uint32_t nc, const VkCopyDescriptorSet *c) {
        if (fl_two()) fl_drain();
        ::vkUpdateDescriptorSets(d, nw, w, nc, c);
    }
    void vkDestroyBuffer(VkDevice d, VkBuffer h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(), fl_forget(h); ::vkDestroyBuffer(d, h, a); }
    void vkDestroyImage(VkDevice d, VkImage h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(); ::vkDestroyImage(d, h, a); }
    void vkDestroyImageView(VkDevice d, VkImageView h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(); ::vkDestroyImageView(d, h, a); }
    void vkDestroyFramebuffer(VkDevice d, VkFramebuffer h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(); ::vkDestroyFramebuffer(d, h, a); }
    void vkDestroyPipeline(VkDevice d, VkPipeline h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(); ::vkDestroyPipeline(d, h, a); }
    void vkDestroySampler(VkDevice d, VkSampler h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(); ::vkDestroySampler(d, h, a); }
    void vkDestroyDescriptorPool(VkDevice d, VkDescriptorPool h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(); ::vkDestroyDescriptorPool(d, h, a); }
    void vkFreeMemory(VkDevice d, VkDeviceMemory h, const VkAllocationCallbacks *a) { if (h && fl_two()) fl_drain(); ::vkFreeMemory(d, h, a); }

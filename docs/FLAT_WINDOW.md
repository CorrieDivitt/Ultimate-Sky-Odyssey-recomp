# One desktop window for two renderers (investigator, 2026-12-16)

O = observed (run, log, file:line), I = inferred, G = guess. Clone = `external\ps2-native-recomp`.
Nothing in src, tools or the clone was changed. Line numbers are from this day; a builder was working in src\vr.

## Verdict
**Option (a): our Vulkan renderer owns the window's only swapchain and always presents. PNR gets no window surface and hands over its
finished picture through a CPU copy.** Proven in a stand-alone spike (O). Not yet proven in the game, in true full screen, or by eye.

| option | result |
|---|---|
| (a) ours presents, PNR's picture copied in | Works: 0 wrong, 0 torn, 0 black, 0 device losses, 0 validation errors in every run (O) |
| (a) with an external-memory handle | Not possible without a wgpu fork: no texture export in its C API (`XR_COEXIST.md`, not re-checked). Not needed at the measured copy cost |
| (b) PNR presents, we hand it our picture | Not built. Our picture would need a read-back at full window size on every display frame, and PNR presents once per vblank on the thread that also runs its GS, so at most 59.94 per second (I) |
| (c) two child windows | Not built. Two swapchains, two pacing loops, and a hand-over made by the window manager that we can't check per frame (I) |
| both on the SAME window | Fails (O): `vkCreateSwapchainKHR` = -1000000001 (window in use) while wgpu has its swapchain, also after `wgpuSurfaceUnconfigure`; it works only after `wgpuSurfaceRelease`. So PNR must never attach its surface, or must release it |

## The spike (`spikes\flat_window\`, build with `build.sh`, output `build\inv_win\`)
- Window thread = PNR's place: messages, plus a 59.94 Hz picture from a wgpu Direct3D 12 device without a surface, mapped asynchronously (3 buffers) and copied into one of 5 Vulkan staging slots.
- Render thread = ours: takes the newest slot and uploads it in the same command buffer as the frame. It never waits for the window thread.
- Source switched every second. Events: resizes, a 40-step edge drag, borderless on and off, minimise and restore, and the window thread blocked for 700 ms.
- Checks: two pixels of every presented image read back; on-screen runs also sample the real screen at the window's centre.
- RTX 4090, 144 Hz screen, Vulkan 1.1. Windows: 480x270 on screen, or 2560x1440 (3440x1440 borderless) off-screen.

### Copy cost (O, mean / p99 ms, runs without events)
| PNR picture | draw + submit, CPU | memcpy, CPU | staging -> image, GPU | ready after submit |
|---|---|---|---|---|
| 1280x896 (validation on, events on) | 0.15 / 0.30 | 0.21 / 0.37 | 0.18 / 0.23 | 2.9 / 6.5 |
| 2560x1440 | 0.14 / 0.20 | 0.63 / 0.94 | 0.55 / 0.55 | 2.9 / 6.6 |
| 3840x2160 | 0.17 / 0.40 | 1.46 / 2.21 | 1.26 / 1.55 | 3.9 / 6.1 |
The 2160 row is the mailbox run; the fifo run was disturbed (memcpy 1.66, one 62 ms submit). PNR's largest picture is 2560x1792 (4x): memcpy 1.13, GPU 0.69 in a run with events.

### Present interval (O, ms, source switched every second, no window events)
| mode | mean | sd | p99 | max |
|---|---|---|---|---|
| mailbox + 144 limiter | 6.944 | 0.066 | 7.14 | 7.47 |
| immediate + 120 limiter | 8.333 | 0.139 | 8.74 | 9.09 |
| fifo + present_wait (1440) | 6.945 | 0.989 | 8.31 | 8.50 |
| fifo alone | 6.947 | 6.9 | 17.8 | 23.9 |
- Fifo alone has the right average but returns in bursts, so it can't serve as the clock. Use a limiter (high-resolution timer plus a short spin) or `VK_KHR_present_wait`.
- Frames next to a source switch are no slower: max 7.31 ms with the 144 limiter.
- With the window thread blocked for 700 ms our loop kept 6.94 ms (max 7.13).
- These are times at which calls return, not scan-out times. The window was composed by the desktop, so variable refresh and true full screen are NOT covered.

### Window events (O)
- 26 to 48 swapchain creations per run, typically 4 to 22 ms each (worst 59 ms). The picture holds during one; these gaps are left out of the jitter numbers.
- 0 validation errors and warnings in 6 runs with events. In the last two the layer was shown to be active by a deliberately wrong call (2 errors reported).
- About 1,300 to 1,850 screen samples per run with events, none black or of another colour. The window never had the focus.
- The sampler runs at about 140 Hz at one point. It can't prove that a single bad frame never shows, and it does not look at the edges during a drag.

## PNR without a window surface (O, the game itself)
`PS2_SDL_RENDERER=1` already does this: `attach_gpu()` returns false (`host\window.cpp:201`) and each picture arrives as CPU pixels.
Copy of the exe, hidden window, muted, recorded pads, 3600 fields (logos, movie, menus):
| run | window thread per field | fields over 20 ms |
|---|---|---|
| WebGPU present, 4x | 3.68 ms | 355 of 3300 |
| CPU picture + SDL, 4x | 10.10 ms | 238 of 3300 |
- Both ended with the same cycle count and the same 3427 new pictures: the game's own timing doesn't depend on the surface.
- The extra 6.4 ms holds the read-back, a per-pixel field blend on the CPU (`gs.cpp:3048`) and SDL's own upload and present. We need only the first; the blend can be done on our GPU. The share of each was not measured.
- Other helpers were using the GPU, so treat these as indicative only.

### Two ways to read the picture out
1. **Existing, simplest:** the `copy` callback of `ps2::render_pending(false, copy, ...)`: `host\window.cpp:2554` and `:2561` -> `system.cpp:1475` -> `gs::copy_frame` (`gs.cpp:3022`) -> `gpu::display_async` (`gpu.cpp:6900`): 3 buffers, never waits, about one field late. Replace `show_pixels` (`window.cpp:1761`) by our hand-over. Lost: F2 looks and the sharp-2D filter (blit shader) and the F1 menu picture.
2. **Full picture:** `encode_present` (`gpu.cpp:3700`) into an own texture, then copy and map, as `blit_check` (`:3735`) does. Keeps looks and the F1 menu, but `present()` (`:6600`), `set_overlay` (`:6805`) and `present_again` (`:6843`) all stop when `g_surface` is null and need an offscreen branch.

### What breaks without a surface (from code unless marked)
| part | effect |
|---|---|
| Game speed | Clock-paced in `pace()` (`window.cpp:1831`), not by presenting. O: runs correctly |
| Back-pressure | `post_present` waits when the window thread is 2 pictures behind (`gs.cpp:3087`). Unchanged: our render thread must never block that thread |
| Pads, keyboard | Read in `poll()` on the window thread; need the SDL window, not a surface. Not tested live (runs used recorded pads) |
| Sound | Own SDL device thread. Not tested (runs were muted) |
| F1 menu and notes | Invisible: `menu_paint` (`window.cpp:1264`) returns when there is neither a surface nor an SDL renderer. The pixels are ready in `g_menu_picture`, so we can draw them as a second small texture |
| Start | `run_window` ends the program if `create_renderer()` fails (`window.cpp:2488`). Skip it in the new mode: an SDL renderer would put a second presenter on our window |
| Resize, full screen | SDL keeps both (`window.cpp:1252`, `:1721`); we follow the surface size |

## Integration points (not started)
1. `host\window.cpp:2486`: with a new switch (off by default) skip `attach_gpu` and `create_renderer`, and give the HWND (as in `attach_gpu`, `:199`) to our renderer.
2. `host\window.cpp:2550`: pass our hand-over as `copy`. `skyo_vr_submit_2d` (`vr_bridge.h:94`, empty at `vr_bridge.cpp:2104`) already has the right arguments; add the field number.
3. `vr_render.cpp:188`: a third loop beside `loop_offscreen` and `loop_xr`. `init_vk_plain` (`:485`) needs the surface and swapchain extensions and a queue that can present.
4. Switch signal: `skyo_flight_state()` (`system.cpp:1574`) -> `g_fl_state` (`vr_bridge.cpp:737`, a plain int set by the builder thread; make it atomic).
5. **Switch by field number, not at once (I).** In flight PNR's picture has no 3D world (`SKYO_VR_SKIP_GS3D=1`) and its copy is about a field late. On leaving flight, keep our last picture until a PNR picture from a non-flight field has arrived. On entering, keep PNR's until our first mesh is ready.
6. In flight the read-out can be skipped, so it costs nothing there (I).
7. Shutdown: stop our render thread before SDL destroys the window (`vr_bridge.cpp:2046`).

## Surprise: long stalls in the game runs
At 2x, three runs had pictures that blocked the window thread for seconds with no CPU use: worst 9.6 s and 6.1 s (SDL on the GPU) and 8.6 s (**today's WebGPU present**, run cut off by its time limit). A run with SDL's software renderer had none (worst 44 ms in 1480 fields).
So the read-out is not needed for the stall to happen. Four other helpers' `ps2run.exe` were running at the end, so a shared GPU is likely (I); the cause was not localised. The spike had no such stall in its own runs.

## Not checked
- Real full screen, variable refresh, a window in front, HDR, moving between screens with different rates.
- The game with our renderer presenting: GPU load of both renderers together, live pads, sound, the F1 menu.
- Other graphics cards and drivers. Remote desktop or a locked screen (the surface can be lost; the spike doesn't handle that).
- Whether the menus look right without the F2 looks.

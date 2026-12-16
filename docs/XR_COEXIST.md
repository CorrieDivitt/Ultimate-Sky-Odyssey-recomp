# XR coexistence: our VR renderer next to PNR's wgpu (2026-12-12)

Question: the cheapest robust way for our VR renderer to live in one process with PNR's wgpu-native (D3D12) and submit to OpenXR,
and does a minimal spike prove the pieces on this PC (no headset)?

## Options compared (static evidence)
| Option | What it needs | Evidence | Verdict |
|---|---|---|---|
| A. Own Vulkan device + `XR_KHR_vulkan_enable2`, own thread; PNR picture handed over by CPU copy | nothing new: OpenXR loader + Vulkan SDK already on disk | spike below works end to end up to `xrGetSystem` | **works; cheapest** |
| B. wgpu on Vulkan sharing its `VkDevice`/`VkImage` with us | a wgpu-native C entry point that exposes the Vulkan device or imports/exports a texture | v29.0.1.1 `wgpu.h`/`webgpu.h` have none; `nm libwgpu_native.a` exports only `wgpuDeviceGetNativeMetalDevice`, `wgpuQueueGetNativeMetalCommandQueue`, `wgpuTextureGetNativeMetalTexture` (all one stub address 0x21e50); `WGPUNativeFeature_VulkanExternalMemoryWin32` and `_ExternalTexture` are commented out (`wgpu.h:590,625`) | needs a fork/rebuild of wgpu-native (Rust): not cheap |
| C. Shared D3D12/NT handle from wgpu to our Vulkan (external memory) | wgpu texture export | same as B: no export in the C API | blocked without a fork |
| D. `XR_KHR_D3D12_enable` on PNR's own D3D12 device | PNR's `ID3D12Device`/queue | not exposed by wgpu-native v29 | blocked; and D3D12 is not portable to Quest |
| E. Own D3D11 or D3D12 device + XR binding, CPU copy | works like A | VDXR offers both | possible on PC only; Quest needs Vulkan, so a second renderer |
| F. OpenGL 4.6 (VP2 route) | own GL context | VDXR offers `XR_KHR_opengl_enable` | possible on PC; Quest would need GLES or Vulkan: second renderer |

## Where PNR's picture can be taken (static)
- `external\ps2-native-recomp\runtime\src\gs\gpu\gpu.cpp:3699` `encode_present(enc, view, ...)` draws the picture (+ overlay) into any
  texture view; `blit_check()` (`gpu.cpp:3733-3767`) already does exactly "encode_present into an offscreen texture -> `CopyTextureToBuffer`
  -> `wgpuBufferMapAsync`". That is the pattern for our tap (in our fork, behind a switch): an offscreen 1280x896 target in the same submit.
- `host\window.cpp:2112-2114`: `on_vblank` -> `ps2::post_present()` on the emulation thread; our XR thread must only *read* the latest copy.
- PNR already supports wgpu on Vulkan (`gpu.cpp:5103-5117`, `PS2_GPU_BACKEND=vulkan`); Windows default is D3D12 first.

## Environment (OBSERVED)
- Active runtime: `HKLM\SOFTWARE\Khronos\OpenXR\1\ActiveRuntime` = `C:\Program Files\Virtual Desktop Streamer\OpenXR\virtualdesktop-openxr.json`.
  Also registered: Oculus (`H:\Oculus\Support\oculus-runtime\oculus_openxr_64.json`), SteamVR (`steamxr_win64.json`). No HKCU override.
- Vulkan SDK 1.4.363.1 at `C:\VulkanSDK\1.4.363.1` (`VULKAN_SDK` set), `vulkan-1.lib` used directly by lld.
- OpenXR: copied (no download) from `F:\Pepsiman\pepsiman-vr\build-vr\_deps\psx_openxr_sdk-src\include\openxr` (headers 1.1.54) and
  `...\psx_openxr_sdk-build\src\loader\libopenxr_loader.a` (static, built by Pepsiman with llvm-mingw clang 22.1.8 = our toolchain) into
  `external\openxr\` (+ `LICENSE`, Apache-2.0 OR MIT per `openxr.pc`). Note `external/` is git-ignored.

## Spike (`spikes\xr_coexist\main.cpp`, `build.sh`)
Toolchain: llvm-mingw clang 22.1.8 (same as PNR, `docs\PNR_TRIAL.md`), `-static`; built first try. Output `build\spikes\xr_coexist\`.
Thread "pnr": wgpu-native v29 device on D3D12 (as PNR opens it), per field: clear a 1280x896 RGBA8 texture -> CopyTextureToBuffer ->
map (blocking poll) -> memcpy into a host-visible Vulkan staging buffer. Thread "xr": OpenXR (vulkan_enable2) -> xrGetSystem; on failure a
plain Vulkan device on the same GPU -> vkCmdCopyBufferToImage + fence. Init order from `F:\VibRibbonVR\Vib-Ribbon-VR\apps\common\xr_display.cpp` (MIT).

Results (OBSERVED, `build\spikes\xr_coexist\run_dx12.log`, `run_dx12_b.log`, `run_vulkan.log`; 300 fields each, 0 wrong pixels):
- `xrCreateInstance: XR_SUCCESS`, runtime `VirtualDesktopXR 1.1.0`, 34 extensions incl. vulkan_enable2, D3D11/12, opengl,
  `composition_layer_cylinder`, `XR_MND_headless`, `FB_display_refresh_rate`.
- `xrGetSystem(HMD): -35 XR_ERROR_FORM_FACTOR_UNAVAILABLE` (no headset). XR Vulkan device / session NOT reached.
- wgpu D3D12 + plain Vulkan device on the RTX 4090 coexist in one process, two threads, no errors.

| per field, 4,587,520 bytes (D3D12 run, two runs agree) | mean | p95 | max |
|---|---|---|---|
| wgpu render + copy + map wait (idle GPU) | 0.67 ms | 0.84 | 2.07 |
| memcpy mapped -> Vulkan staging | 0.17 ms | 0.18-0.21 | 0.27 |
| Vulkan staging -> VkImage + fence wait | 0.35 ms | 0.37-0.39 | 0.72 |
wgpu on Vulkan backend: similar (map 0.39 mean, one 22.6 ms outlier at start; upload 0.55 mean).

## Recommendation (RECOMMENDATION, not a finding)
Option A: own Vulkan device via `XR_KHR_vulkan_enable2` on its own thread (VibRibbonVR's code as the base, which already runs on Quest),
PNR's picture by a per-field GPU->CPU->GPU copy into a ring of 2-3 staging slots. Do NOT block PNR's submit thread on the map: use
`wgpuBufferMapAsync` with a callback and 2 readback buffers (one field of latency for the 2D panel). Consider showing the panel as an
`XrCompositionLayerQuad` (core) or cylinder layer with its own swapchain instead of drawing it into the eye images.

## Not proven (needs a headset)
xrGetSystem/xrCreateVulkanInstanceKHR/DeviceKHR/xrCreateSession with VDXR; swapchain formats; that the copy costs stay small when PNR's GPU
queue is busy (here the GPU was idle); Quest-side cost of the copy (unmeasured).

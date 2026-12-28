#version 450
// Sky Odyssey far land (docs\FAR_TEX.md): the terrain chunks drawn by our renderer. Positions are chunk-local game metres (y negative = up) taken to the eye by vp.
// Lighting = the game's own (docs\CHUNK_DECODE.md "Colours, exact"): rgb = floor(B * (sum_k C_k max(0, n.L_k) + A)), L_k = (q0[k], q1[k], q2[k]); the 7 float4 come from the game's RAM at the same
// vblank as the camera. q.z > 0: albedo-map mode (L1 / L2): the vertex colour is 128 * light (B x texture is in the map).
layout(push_constant) uniform PC {
    mat4 vp;
    vec4 q;      // x: 1 = output linear (sRGB swapchain), y: added to the local y (unused, 0), z: albedo-map scale (> 0 = map mode), w: depth bias (the RING test overlay: z *= 1 + w, nearer)
    vec4 tint;   // rgb: multiplier of the lit colour when no texture is sampled (mean texture colour / 128), a: 1 = sample the texture
    vec4 org;    // xyz: the chunk's origin relative to the game's eye (game metres), w unused (the shadow variant, docs\SHADOWS.md Gate B)
    vec4 fog;    // B75: see far.frag
} pc;
layout(set = 2, binding = 0) uniform Lights {
    vec4 q0, q1, q2, c0, c1, c2, amb;
} L;
#define CAVE_NOMAP
#include "cave.glsl"
layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_base;
layout(location = 3) in vec4 in_nrm;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 col;
layout(location = 2) out vec3 col0;   // the first light's part of the colour (same scale as col)
layout(location = 3) out vec3 rel;    // position relative to the game's eye
layout(location = 4) out float caveS;   // B274: daylight at the vertex
layout(location = 6) out vec3 vnrm;   // B277: the smooth normal, for the cliffs
layout(location = 5) out vec3 camb;     // B275: the colour in the cave's own light (the same scale as col)
void main() {
    vec3 p = in_pos;
    p.y += pc.q.y;
    gl_Position = pc.vp * vec4(p, 1.0);
    gl_Position.z *= 1.0 + pc.q.w;   // reversed Z: larger = nearer (only the SKYO_VR_FARLAND_RING test pass uses it)
    vec3 n = in_nrm.xyz;
    const float nl = length(n);
    n = nl > 1e-4 ? n / nl : vec3(0.0, -1.0, 0.0);
    vnrm = n;
    const float d0 = max(0.0, dot(n, vec3(L.q0.x, L.q1.x, L.q2.x)));
    const float d1 = max(0.0, dot(n, vec3(L.q0.y, L.q1.y, L.q2.y)));
    const float d2 = max(0.0, dot(n, vec3(L.q0.z, L.q1.z, L.q2.z)));
    const vec3 lit = L.c0.rgb * d0 + L.c1.rgb * d1 + L.c2.rgb * d2 + L.amb.rgb;
    caveS = cave.c0.x > 0.5 && pc.q.z >= 0.0 ? 1.0 - clamp(in_nrm.w, 0.0, 1.0) : 1.0;   // the byte build_cavelight writes: darkness, 0 = open
    camb = (pc.q.z > 0.0 ? vec3(128.0) : in_base.rgb * 255.0) * cave_light(caveS) / 255.0;
    vec3 vc;
    if (pc.q.z > 0.0) vc = 128.0 * lit;
    else if (pc.q.z < 0.0) vc = floor(in_base.rgb * 255.0 + 0.5);   // B194 (SKYO_VR_FAROBJ_NIGHT): unlit, the vertex colour as the game draws its night walls
    else vc = floor(in_base.rgb * 255.0 * lit);   // the VU1 truncates (FTOI0)
    col = vec4(vc / 255.0, in_base.a);
    uv = in_uv;
    rel = pc.org.xyz + in_pos;
    {
        const vec3 v0 = pc.q.z > 0.0 ? vec3(128.0) * L.c0.rgb * d0 : in_base.rgb * 255.0 * L.c0.rgb * d0;
        col0 = v0 / 255.0;
        if (pc.q.z < 0.0) {   // B194: unlit, yet the game's near copy still takes received shadows (world_sh.frag: by the first light's share of the grey light): the same share here
            const vec3 g = vec3(1.0 / 3.0);
            const float s0 = dot(L.c0.rgb, g) * d0;
            const float tot = s0 + dot(L.c1.rgb, g) * d1 + dot(L.c2.rgb, g) * d2 + dot(L.amb.rgb, g);
            col0 = vc / 255.0 * (s0 / max(tot, 1e-4));
        }
    }
}

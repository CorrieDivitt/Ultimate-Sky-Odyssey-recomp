#version 450
// Sky Odyssey VR step 1: the rebuilt world, one triangle per 3 vertices. Positions are metres in the game camera's frame; vp = eye projection * eye view.
layout(push_constant) uniform PC {
    mat4 vp;
    uvec4 p;   // x: flags (see world.frag), y: fog colour rgb, z, w: texture pack UV scale (float bits, 0 = 1.0)
    vec4 q;    // x: 1 = convert to linear (sRGB swapchain), y: fixed alpha, z: vertex mode (0 world, 1 HUD panel, 2 NDC pass-through), w: fragment mode (see world.frag)
    vec4 fm;   // B76 (SKYO_FOG_MODEL): the fog function of the distance, see world.frag
} pc;
layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_col;
layout(location = 3) in float in_fog;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 col;
layout(location = 2) out float fog;
layout(location = 3) out vec3 mpos;   // B76: the position in the game camera's frame (the fog function needs the straight-line distance)
void main() {
    if (pc.q.z > 1.5) {          // slice step 3: NDC pass-through (full-screen fade, panel -> quad-layer image)
        gl_Position = vec4(in_pos.xy, 0.0, 1.0);
        fog = 1.0;
    } else if (pc.q.z > 0.5) {   // slice step 3: the HUD panel / flat picture: x, y in game field pixels (640 x 224), z = GS depth 0..1, in_fog = clip w = 1/Q so that S, T, Q interpolate as in the GS
        const float w = in_fog;
        gl_Position = vec4((in_pos.x / 320.0 - 1.0) * w, (in_pos.y / 112.0 - 1.0) * w, in_pos.z * w, w);
        fog = float(floatBitsToUint(in_fog) & 255u) / 255.0;   // docs\MENUS.md (B60): the GS fog F of a menu-field prim (only prims with FGE set it; the fragment shader ignores it otherwise)
    } else {
        gl_Position = pc.vp * vec4(in_pos, 1.0);
        fog = in_fog;
    }
    // texture pack (vr_texpack.h): a texture that lives in the top-left corner of the game's power-of-two window is replaced by one that holds only that corner, so the UVs are scaled (p.z, p.w = float bits; 0 = 1.0)
    uv = in_uv * vec2(pc.p.z != 0u ? uintBitsToFloat(pc.p.z) : 1.0, pc.p.w != 0u ? uintBitsToFloat(pc.p.w) : 1.0);
    col = in_col;
    mpos = in_pos;
}

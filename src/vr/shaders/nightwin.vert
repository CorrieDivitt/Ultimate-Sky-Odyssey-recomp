#version 450
// B246: soft glow round the lit windows of the stone houses (docs\NIGHT.md section 8). One screen-facing quad per window; the list is made from the player's own data (vr_nightwin.inc).
layout(location = 0) in vec4 pos;   // square-local game metres (y down), w = glow radius in metres
layout(location = 1) in vec4 nrm;   // the wall's outward normal (game axes)
layout(location = 2) in vec4 col;   // the window's own painted colour
layout(push_constant) uniform PC { mat4 vp; vec4 org; vec4 scr; vec4 fog; } pc;   // org.xyz = square origin - game eye, org.w = strength 0..1; scr = 2 / width, 2 / height, focal length in pixels, 1 = sRGB target
layout(location = 0) out vec2 uv;
layout(location = 1) flat out vec4 glow;   // rgb = colour, a = strength

void main() {
    const vec2 q = vec2((gl_VertexIndex == 1 || gl_VertexIndex == 4 || gl_VertexIndex == 5) ? 1.0 : -1.0, (gl_VertexIndex == 2 || gl_VertexIndex == 3 || gl_VertexIndex == 5) ? 1.0 : -1.0);
    const vec3 e = pc.org.xyz + pos.xyz;
    const float d = max(length(e), 0.01);
    const vec3 dir = e / d;
    // pulled toward the eye along the line of sight, so that the window's own wall does not cut the glow; hills, trees and nearer walls still hide it
    const vec4 clip = pc.vp * vec4(pos.xyz - dir * min(clamp(1.5 * pos.w, 1.5, 3.0), 0.5 * d), 1.0);
    const float r = pos.w * pc.scr.z / d;           // radius in pixels
    const float rmin = 1.6;
    float a = mix(0.68, 0.22, smoothstep(2.5, 11.0, r));   // close by about a third of the strength of the first version              // subtle close by
    a *= clamp(pow(r / rmin, 0.7), 0.3, 1.0);                          // never smaller than about a pixel, dimmed to match
    a *= smoothstep(0.02, 0.35, dot(nrm.xyz, -dir));                   // the wall seen from in front
    a *= 1.0 - smoothstep(10000.0, 18000.0, d);
    a *= pc.org.w;
    // B254: fades with the objects (far.frag own_fog): the clear share, the soft end over the last fifth of the draw limit, nothing beyond it
    float clear_ = clamp(pc.fog.x + pc.fog.y / max(d, 1.0), 0.0, 1.0);
    if (pc.fog.z > 0.0) {
        if (d >= pc.fog.z) clear_ = 0.0;
        else if ((floatBitsToUint(pc.fog.w) >> 24) == 0u) clear_ *= clamp((pc.fog.z - d) / (0.2 * pc.fog.z), 0.0, 1.0);
    }
    a *= clear_;
    glow = vec4(col.rgb, a);
    uv = q;
    gl_Position = a > 0.0 ? vec4(clip.xy + q * max(r, rmin) * mix(1.0, 1.35, smoothstep(2.5, 11.0, r)) * pc.scr.xy * clip.w, clip.z, clip.w) : vec4(0.0, 0.0, -1.0, 1.0);
}

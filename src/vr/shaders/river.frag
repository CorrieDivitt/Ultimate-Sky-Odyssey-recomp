#version 450
#extension GL_GOOGLE_include_directive : require
// B243: moving water: ripples carried by the flow, the sky (with its clouds) reflected, a lighter shallow edge with thin foam, the game's own river colour as the body.
#include "river_common.glsl"
layout(set = 1, binding = 0) uniform sampler smp;
#ifdef FOREST_SH
#define SH_SET 3
#include "shadow_common.glsl"
#endif
#include "smartfog.glsl"
#define SKY_SET 1
#define SKY_BIND 3
#include "sky_common.glsl"
#define CAVE_NOMAP
#define CAVE_FRAGMENT
#include "cave.glsl"   // B274
layout(location = 5) in float caveS;
layout(location = 0) in vec3 rel;
layout(location = 1) in vec4 flow;
layout(location = 2) in float kind;
layout(location = 3) flat in vec3 sun_dir;
layout(location = 4) flat in vec3 sun_col;
layout(location = 0) out vec4 outc;

vec3 to_linear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045))); }
float hsh(vec2 p) { uvec2 u = uvec2(ivec2(p)); uint h = u.x * 0x8da6b343u ^ u.y * 0xd8163841u; h ^= h >> 13; h *= 0x7feb352du; h ^= h >> 16; return float(h & 0xffffffu) / 16777216.0; }
float vn(vec2 p) {
    const vec2 i = floor(p), f = p - i, u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hsh(i), hsh(i + vec2(1, 0)), u.x), mix(hsh(i + vec2(0, 1)), hsh(i + vec2(1, 1)), u.x), u.y) - 0.5;
}
vec3 own_fog(vec3 c, float d, vec3 fcol) {
    float f = clamp(pc.fog.x + pc.fog.y / max(d, 1.0), 0.0, 1.0);
    const float lim = pc.fog.z;
    if (lim > 0.0) {
        if (d >= lim) discard;
        if ((floatBitsToUint(pc.fog.w) >> 24) == 0u) f *= clamp((lim - d) / (0.2 * lim), 0.0, 1.0);
    }
    return mix(fcol, c, f);
}
// height of the ripples at a world point; two copies half a period apart carry it along without stretching
float ripples(vec2 w, float fine) {
    return fine * (vn(w / vec2(1.9, 2.3)) * 0.14 + vn(vec2(0.8 * w.x + 0.6 * w.y, 0.8 * w.y - 0.6 * w.x) / 5.5) * 0.30) + vn(w / 21.0) * 0.55;
}
void main() {
    const float d = length(rel), strength = pc.light.w;
    const vec2 w = mod(pc.org.xz + rel.xz, 4096.0);
    const vec2 v2 = flow.xy * flow.z;
    const float t = (pc.org.w < 0.0 ? -1.0 - pc.org.w : pc.org.w) / 6.0, pa = fract(t), pb = fract(t + 0.5), wa = 1.0 - abs(2.0 * pa - 1.0);
    const vec2 oa = v2 * (pa - 0.5) * 6.0, ob = v2 * (pb - 0.5) * 6.0 + vec2(37.0, 11.0);
    const float fine = 1.0 / (1.0 + d / 150.0), e = max(0.25, d * 0.002);
    vec2 g;
    for (int k = 0; k < 2; ++k) {
        const vec2 s = k == 0 ? vec2(e, 0.0) : vec2(0.0, e);
        const float a = ripples(w + s - oa, fine) - ripples(w - s - oa, fine), b = ripples(w + s - ob, fine) - ripples(w - s - ob, fine);
        g[k] = mix(b, a, wa) / (2.0 * e);
    }
    g *= strength;
    const vec3 n = normalize(vec3(-g.x, -1.0, -g.y));           // y down: up is -y
    const vec3 v = -rel / max(d, 0.001);
    const float c_nv = clamp(dot(n, v), 0.02, 1.0), F = (0.03 + 0.97 * pow(1.0 - c_nv, 5.0)) * strength;
    vec3 r = reflect(-v, n);
    const vec3 sky = sky_full(vec3(r.x, max(-r.y, 0.03), r.z)) * 255.0;
    const vec3 body = (kind < 0.5 ? vec3(117.0, 101.0, 84.4) : vec3(89.2, 134.5, 152.2)) * pc.light.rgb;
    const float bd = flow.w + vn((w - oa * 0.3) / 9.0) * 7.0;
    const float s = smoothstep(0.0, 14.0, bd);
    // the game's own water is bright: the body keeps that brightness, a little lighter in the shallows; the ripples shade it, so that it moves even where the sky is hardly reflected
    vec3 col = body * mix(vec3(1.0), mix(vec3(1.30, 1.28, 1.20), vec3(1.10), s), strength);
    col *= 1.0 + clamp(dot(g, vec2(0.8, 0.6)) * 2.2, -0.16, 0.16);
    const float Fr = F * (kind < 0.5 ? 0.6 : 0.85);   // brown water stays brown at flat angles too
    col = col * (1.0 - Fr) + sky * Fr * (0.75 + 0.25 * s);
    float sun = 1.0;
#ifdef FOREST_SH
    if (SH.p0.x > 0.0 || SH.op.z > 0.0) {
        float lit, kk; vec3 dbg;
        sh_eval(rel, vec3(0.0, -1.0, 0.0), lit, kk, dbg);
        col *= 1.0 - 0.7 * kk * (1.0 - lit);
        sun = lit;
    }
#endif
    col += sun_col * vec3(1.0, 0.94, 0.82) * 190.0 * pow(max(dot(normalize(v + sun_dir), n), 0.0), 220.0) * sun * strength;
    const float foam = smoothstep(2.6, 0.3, flow.w) * smoothstep(0.02, 0.25, vn((w - oa) / 2.3) * wa + vn((w - ob) / 2.3) * (1.0 - wa)) * strength;
    col = mix(col, vec3(205.0, 214.0, 214.0) * pc.light.rgb, foam * 0.6);
#ifdef FOREST_SH
    col += body * lt_light(rel);
#endif
    col = min(col, vec3(255.0));
    if (caveS < 1.0) col *= cave_factor(caveS);   // B274
    if (cave.lp.w > 0.0) col += cave_lamp(rel, vec3(0.0, -1.0, 0.0)) * vec3(36.0, 46.0, 46.0);
    col = min(col, vec3(255.0));
    cave_hz = cave_haze(caveS);
    vec3 fcl;
    if (skyu.s0.x > 0.5) fcl = sky_behind(rel) * 255.0 * cave_hz;
    else { const uint fc = floatBitsToUint(pc.fog.w); fcl = vec3(float(fc & 255u), float((fc >> 8) & 255u), float((fc >> 16) & 255u)); }
    col = sky_haze(col, rel);   // haze and the clouds' shadows, as the land
    if (pc.fog.x < 1.0 || pc.fog.y > 0.0 || pc.fog.z > 0.0) col = own_fog(col, d, fcl);
    col = smart_fog_apply(col, rel, fcl);
    vec3 o = clamp(col / 255.0, 0.0, 1.0);
    if (kind > -1.0 && pc.org.w < 0.0) o = to_linear(o);   // w < 0: an sRGB swapchain (the time is -1 - seconds)
    outc = vec4(o, 1.0);
}

// B240 (docs\GROUND.md): the ground up close, for far.frag and far_sh.frag. Include after pc, tex, smp and sky_common.glsl.
// Switches: SKYO_VR_GROUND_VARY, SKYO_VR_GROUND_DETAIL, SKYO_VR_VALLEY_SHADE (vr_ground.inc). The textured land groups carry pc.tint.b = -(1 + kind + 8 * may_vary).
layout(set = 1, binding = 6) uniform sampler2DArray gr_det_pic;   // 3 layers: grass, rock, sand
layout(set = 1, binding = 7) uniform sampler2D gr_map;            // valleys: r = 128 + 500 * (factor - 1), g = surface height / 12 m
layout(set = 1, binding = 8, std140) uniform GroundU {
    vec4 k;        // x: vary strength, y: detail strength, z: valley strength, w: 1 / share of the sun bumps (0..1)
    vec4 eye;      // the eye in game world metres (y down)
    vec4 sun;      // to the sun (game axes, y down), w: share of the sun-lit bumps (0 at night)
    vec4 map;      // x, y: 1 / the valley map's size in metres
    vec4 org[6];   // gr_org: layer * 2 + big
} gru;
vec3 gr_tex(vec2 uv, vec2 dx, vec2 dy) { return textureGrad(sampler2D(tex, smp), uv, dx, dy).rgb * 255.0; }
vec3 gr_mean() { return textureLod(sampler2D(tex, smp), vec2(0.5), 16.0).rgb * 255.0; }
vec3 gr_det(int layer, vec2 uv, vec2 dx, vec2 dy) { return textureGrad(gr_det_pic, vec3(uv, float(layer)), dx, dy).rgb - vec3(0.5 / 255.0); }
vec3 gr_org(int layer, int big) { return gru.org[layer * 2 + big].xyz; }
#include "ground_common.glsl"

int ground_code() { return (pc.tint.a > 0.5 && pc.tint.a < 1.5 && pc.tint.b < 0.0 && pc.q.z <= 0.0 && pc.q.y <= 0.0) ? int(-pc.tint.b + 0.5) - 1 : -1; }
// the texel of a textured land group: irregular sampling where the texture allows it. t: the plain texel, 0..255
vec3 ground_texel(vec3 rel, vec2 uv, vec3 t) {
    if (gru.k.x <= 0.0 || ground_code() < 8) return t;
    return gr_vary(rel + gru.eye.xyz, uv, dFdx(uv), dFdy(uv));
}
// soft patches and fine detail: a multiplier. sunlit: 1 in the sun, less in a sun shadow. The coarse albedo-map land (q.z > 0) takes the patches only.
vec3 ground_mul(vec3 rel, vec3 texel, float sunlit) {
    int code = ground_code();
    if (code < 0) return (pc.q.z > 0.0 && pc.q.y <= 0.0 && gru.k.x > 0.0) ? gr_large(rel + gru.eye.xyz, 2, gru.k.x) : vec3(1.0);
    int kind = code & 7;
    vec3 m = gru.k.x > 0.0 ? gr_large(rel + gru.eye.xyz, kind, gru.k.x) : vec3(1.0);
    if (gru.k.y > 0.0) {
        const vec3 dpx = dFdx(rel), dpy = dFdy(rel);
        vec3 n = normalize(cross(dpx, dpy));
        if (dot(n, rel) > 0.0) n = -n;   // towards the eye
        m *= gr_detail(rel, dpx, dpy, n, gru.sun.xyz, length(rel), kind, texel, gru.k.y, gru.sun.w * sunlit);
    }
    return m;
}
// the valley factor at this pixel (1 = none). Land only: the caller keeps objects and water out
float ground_valley(vec3 rel) {
    if (gru.k.z <= 0.0) return 1.0;
    const vec3 w = rel + gru.eye.xyz;
    if (w.y > -0.6) return 1.0;   // sea level and below
    const vec2 s = textureLod(gr_map, w.xz * gru.map.xy, 0.0).rg;
    return gr_valley((s.x * 255.0 - 128.0) / 500.0, -w.y, s.y * 255.0 * 12.0, gru.k.z);
}

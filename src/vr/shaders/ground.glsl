// B240 (docs\GROUND.md): the ground up close, for far.frag and far_sh.frag. Include after pc, tex, smp and sky_common.glsl.
// Switches: SKYO_VR_GROUND_VARY, SKYO_VR_GROUND_DETAIL, SKYO_VR_VALLEY_SHADE (vr_ground.inc). The textured land groups carry pc.tint.b = -(1 + kind + 8 * may_vary).
layout(set = 1, binding = 6) uniform sampler2DArray gr_det_pic;   // 3 layers: grass, rock, sand
layout(set = 1, binding = 7) uniform sampler2D gr_map;            // valleys: r = 128 + 500 * (factor - 1), g = surface height / 12 m
layout(set = 1, binding = 8, std140) uniform GroundU {
    vec4 k;        // x: vary strength, y: detail strength, z: valley strength, w: 1 / share of the sun bumps (0..1)
    vec4 eye;      // the eye in game world metres (y down)
    vec4 sun;      // to the sun (game axes, y down), w: share of the sun-lit bumps (0 at night)
    vec4 map;      // x, y: 1 / the valley map's size in metres
    vec4 cl;       // B277 cliffs. x: strips shifted (0 / 1), y: relief amount, z: level (1 subtle, 2 strong), w: the game's ambient light (brightness)
    vec4 lt[3];    // the game's three lights: to the light (world axes, y down), w: brightness
    vec4 org[8];   // gr_org: layer * 2 + big (layer 3: the two rock-wall pictures)
} gru;
vec3 gr_tex(vec2 uv, vec2 dx, vec2 dy) { return textureGrad(sampler2D(tex, smp), uv, dx, dy).rgb * 255.0; }
vec3 gr_mean() { return textureLod(sampler2D(tex, smp), vec2(0.5), 16.0).rgb * 255.0; }
vec3 gr_det(int layer, vec2 uv, vec2 dx, vec2 dy) { return textureGrad(gr_det_pic, vec3(uv, float(layer)), dx, dy).rgb - vec3(0.5 / 255.0); }
vec3 gr_org(int layer, int big) { return gru.org[layer * 2 + big].xyz; }
#include "ground_common.glsl"

int ground_code() { return (pc.tint.a > 0.5 && pc.tint.a < 1.5 && pc.tint.b < 0.0 && pc.q.z <= 0.0 && pc.q.y <= 0.0) ? int(-pc.tint.b + 0.5) - 1 : -1; }
// the texel of a textured land group: irregular sampling where the texture allows it. t: the plain texel, 0..255
vec3 ground_texel(vec3 rel, vec2 uv, vec3 t) {
    const int code = ground_code();
    if (code < 0) return t;
    if ((code & 8) != 0) return gru.k.x > 0.0 ? gr_vary(rel + gru.eye.xyz, uv, dFdx(uv), dFdy(uv)) : t;
    const int axis = (code >> 4) & 3;   // B277: a strip picture, shifted along the strip only
    if (axis == 0 || gru.cl.x <= 0.0) return t;
    return gr_strip(rel + gru.eye.xyz, uv, dFdx(uv), dFdy(uv), axis);
}
// B277: relief on walls. vn: the smooth vertex normal (any length, any side). Returns the colour's multiplier; keeps the new face and the hollows for the lamp. sunlit: 0..1, how much of the sun gets here
vec3 gr_nr = vec3(0.0);
float gr_has_nr = 0.0, gr_hollow = 1.0;
vec3 ground_face(vec3 other) { return gr_has_nr > 0.5 ? gr_nr : other; }
float ground_cliff(vec3 rel, vec3 vn, vec3 texel, float sunlit) {
    if (gru.cl.y <= 0.0) return 1.0;
    const int code = ground_code();
    const bool coarse = pc.q.z > 0.0 && pc.q.y <= 0.0;   // the far albedo-map land has no picture to ask: any steep face there
    if (!coarse && (code < 0 || (code & 64) == 0)) return 1.0;
    const vec3 dpx = dFdx(rel), dpy = dFdy(rel);
    vec3 fn = cross(dpx, dpy);
    const float fl = length(fn);
    if (fl < 1.0e-12) return 1.0;
    fn /= fl;
    if (dot(fn, rel) > 0.0) fn = -fn;   // towards the eye
    const float vl = length(vn);
    vec3 n = vl > 1.0e-4 ? vn / vl : fn;
    if (dot(n, fn) < 0.0) n = -n;
    if (dot(n, fn) < 0.5) n = fn;
    const float wall = gr_wall(n) * (1.0 - smoothstep(0.55, 0.75, abs(fn.y)));   // the face itself too: the smoothed normal carries the wall onto the slope at its foot
    const vec3 W = rel + gru.eye.xyz;
    if (wall <= 0.0 || W.y > -0.6) return 1.0;   // level ground; sea level and below
    const float amount = gru.cl.y * wall * (coarse ? 0.6 : mix(1.0, 0.5, gr_green(texel)))   // green walls (jungle): half
        * (skyu.s0.x > 0.5 ? 1.0 - 0.3 * skyu.s0.z : 1.0);   // B278: a little weaker under an overcast sky
    const vec4 c = gr_cliff(rel, W, dpx, dpy, n);
    gr_nr = gr_cliff_normal(n, c, amount, gru.cl.z);
    gr_has_nr = 1.0;
    gr_hollow = clamp(1.0 + 0.4 * amount * c.x, 0.7, 1.2) * (1.0 + (gru.cl.z > 1.5 ? 0.15 : 0.11) * amount);   // (lamp) a bumpy face gets less of it on average: given back, the cave stays as dark as before
    float share = gru.sun.w * sunlit;
    if (skyu.s0.x > 0.5) share *= (1.0 - skyu.s0.z) * smoothstep(0.55, 0.95, cloud_shade(rel));   // overcast, rain, under a cloud: no sun on the relief
    return gr_cliff_mul(n, gr_nr, c.x, gru.lt[0], gru.lt[1], gru.lt[2], gru.cl.w, share, amount, gru.cl.z);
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

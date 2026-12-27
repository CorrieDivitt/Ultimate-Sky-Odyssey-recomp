// B234 (docs\SKY.md, vr_sky.h): THE one place that gives the colour of the sky in a direction (clouds, step 2, belong here). The includer defines SKY_SET and SKY_BIND.
// skyu.s0.x = 0 (SKYO_VR_SKY=0, menus, briefing): every caller keeps the old single colour. s0.w (land lift) works on its own.
layout(set = SKY_SET, binding = SKY_BIND, std140) uniform SkyU {
    vec4 s0;     // x: sky on, y: haze share, z: overcast 0..1, w: land lift
    vec4 sun;    // xyz: direction to the sun (y up), w: glow strength
    vec4 sunc;   // rgb: the sun's colour, w: disc visibility
    vec4 old;    // rgb: the game's clear colour, w: night
    vec4 w0;     // rows: mesh frame -> game world axes (y down), game metres. B246: w > 0 = the moon that follows the game's moonlight, its strength
    vec4 w1;     // B246: w = how near the horizon that moon is, 0..1
    vec4 w2;     // w: B249, how much lower the cloud base of the chosen look is, metres (0 or negative)
    vec4 cl;     // B236 clouds. x: on, y: shadow strength, z: cross-fade old -> current picture, w: coverage 0..1
    vec4 cam;    // xyz: camera, game world metres, y UP; w: seconds
    vec4 ra;     // xyz: parallax shift of the current cloud picture; w: its layer
    vec4 rb;     // the same for the older one
    vec4 wnd;    // xy: cloud drift in metres; z: clouds' share at this height of the camera; w: stars 0..1
    vec4 moon;   // xyz: direction to the moon (y up); w: 1 = drawn by us
    vec4 lite;   // xyz: the light on the clouds (sun, or moon at night); w: storm 0..1
    vec4 litec;  // rgb: its colour, linear
    vec4 lut[24 * 48];   // column: angle from the sun's azimuth 0..180 deg, row: elevation (j / 47)^2 * 90 deg
} skyu;

// d: direction, y UP, any length; returns gamma colour 0..1 (below the horizon = the horizon)
vec3 sky_colour(vec3 d) {
    d = normalize(d);
    const float el = clamp(d.y, 0.0, 1.0);
    const float v = sqrt(asin(el) / 1.5707963) * 47.0;
    const float hl = length(d.xz), sl = length(skyu.sun.xz);
    const float ca = (hl > 1e-5 && sl > 1e-5) ? clamp(dot(d.xz, skyu.sun.xz) / (hl * sl), -1.0, 1.0) : 0.0;
    const float u = acos(ca) / 3.14159265 * 23.0;
    const int i = min(int(u), 22), j = min(int(v), 46);
    const float fu = u - float(i), fv = v - float(j);
    vec3 c = mix(mix(skyu.lut[j * 24 + i].rgb, skyu.lut[j * 24 + i + 1].rgb, fu), mix(skyu.lut[(j + 1) * 24 + i].rgb, skyu.lut[(j + 1) * 24 + i + 1].rgb, fu), fv);
    if (skyu.sun.w > 0.0) {   // the glow round the sun
        const float s = max(dot(d, skyu.sun.xyz), 0.0);
        const float g = skyu.sun.w * (0.07 * pow(s, 8.0) + 0.17 * pow(s, 60.0) + 0.34 * pow(s, 900.0));
        c += (vec3(1.0) - c) * skyu.sunc.rgb * min(g, 1.0);
    }
    if (skyu.w0.w > 0.0) {   // B246: the glow round the moon (here, so that the sea mirrors it); warmer and dimmer at the horizon
        const float a = acos(clamp(dot(d, skyu.moon.xyz), -1.0, 1.0));
        c += mix(vec3(0.30, 0.36, 0.50), vec3(0.42, 0.30, 0.24), skyu.w1.w) * ((0.5 * exp(-a / 0.05) + 0.18 * exp(-a / 0.28)) * skyu.w0.w * (1.0 - 0.25 * skyu.w1.w));
    }
    return c;
}
// B236: the cloud layer, metres above the sea. The highest land is 2828 m and the game's own ceiling 3000 m, so missions stay under it
const float CLOUD_BASE = 3300.0, CLOUD_TOP = 5200.0, CLOUD_MID = 3900.0, CLOUD_PERIOD = 48000.0;
#ifndef SKY_NO_CLOUD_SAMPLERS
layout(set = SKY_SET, binding = SKY_BIND + 1) uniform sampler2DArray cloud_pic;   // direction pictures of the clouds (cloud.comp): rgb premultiplied, a = what gets through
layout(set = SKY_SET, binding = SKY_BIND + 2) uniform sampler2D cloud_map;       // what gets through the layer towards the light, over one period of ground
vec4 cloud_tap(vec3 d, vec4 r) {
    const vec3 q = d * ((CLOUD_MID + skyu.w2.w - skyu.cam.y) / max(d.y, 0.02)) + r.xyz;   // the point of the layer seen now, as seen from where the picture was made
    const vec3 p = normalize(q);
    const vec2 uv = vec2(atan(p.z, p.x) / 6.2831853, sqrt(asin(clamp(p.y, 0.0, 1.0)) / 1.5707963));
    const vec2 h = 0.45 / vec2(textureSize(cloud_pic, 0).xy);   // four taps a little apart take the march's grain out
    return 0.25 * (textureLod(cloud_pic, vec3(uv + h, r.w), 0.0) + textureLod(cloud_pic, vec3(uv - h, r.w), 0.0) +
                   textureLod(cloud_pic, vec3(uv + vec2(h.x, -h.y), r.w), 0.0) + textureLod(cloud_pic, vec3(uv + vec2(-h.x, h.y), r.w), 0.0));
}
// d: unit, y up. rgb to add, a = share of what is behind that shows
vec4 clouds_at(vec3 d) {
    if (skyu.cl.x < 0.5) return vec4(0.0, 0.0, 0.0, 1.0);
    const float k = skyu.wnd.z * smoothstep(0.004, 0.03, d.y);
    if (k <= 0.0) return vec4(0.0, 0.0, 0.0, 1.0);
    vec4 c = cloud_tap(d, skyu.ra);
    if (skyu.cl.z < 1.0) c = mix(cloud_tap(d, skyu.rb), c, skyu.cl.z);
    return vec4(c.rgb * k, mix(1.0, c.a, k));
}
// the sky with its clouds, in direction d (y up)
vec3 sky_full(vec3 d) {
    d = normalize(d);
    const vec4 c = clouds_at(d);
    return sky_colour(d) * c.a + c.rgb;
}
// cloud shadow at a point; rel: from the eye, world axes, y DOWN, metres. 1 = in the sun
float cloud_shade(vec3 rel) {
    if (skyu.cl.x < 0.5 || skyu.cl.y <= 0.0) return 1.0;
    const vec3 p = skyu.cam.xyz + vec3(rel.x, -rel.y, rel.z);
    const vec2 q = p.xz + skyu.lite.xz * (max(CLOUD_BASE + skyu.w2.w - p.y, 0.0) / max(skyu.lite.y, 0.12)) - skyu.wnd.xy;
    return 1.0 - skyu.cl.y * (1.0 - textureLod(cloud_map, q / CLOUD_PERIOD, 0.0).r);
}
#endif

// B274 (cave.glsl): at a place under rock, 0 = no cloud shadow and no bright haze
float cave_cw = 1.0, cave_hz = 1.0;
// the colour distant things fade into: the sky behind them. rel: from the eye, world axes, y DOWN
vec3 sky_behind(vec3 rel) {
    return sky_colour(vec3(rel.x, max(-rel.y, 0.0), rel.z));
}
// the thin haze (SKYO_VR_SKY_HAZE): c and the result 0..255; rel as above, in game metres
vec3 sky_haze(vec3 c, vec3 rel) {
#ifndef SKY_NO_CLOUD_SAMPLERS
    c *= mix(1.0, cloud_shade(rel), cave_cw);
#endif
    if (skyu.s0.x < 0.5 || skyu.s0.y <= 0.0) return c;
    const float a = cave_hz * skyu.s0.y * (1.0 - exp(-max(length(rel) - 800.0, 0.0) / 14000.0));
    return a > 0.0 ? mix(c, sky_behind(vec3(rel.x, 0.0, rel.z)) * 255.0, a) : c;
}
// SKYO_VR_LAND_LIFT: the dark tones of land and objects a little brighter by day (s0.w is already 0 at dusk and night). c 0..255
vec3 land_lift(vec3 c) {
    if (skyu.s0.w <= 0.0) return c;
    const float l = clamp(dot(c, vec3(0.3, 0.59, 0.11)) / 255.0, 0.0, 1.0);
    const float k = 1.0 - l;
    return min(c * (1.0 + skyu.s0.w * k * k), vec3(255.0));
}

#version 450
#extension GL_GOOGLE_include_directive : require
#define SH_SET 1
// New sea (docs\NEW_SEA.md, SKYO_VR_SEA=1). Opaque surface fixed in the WORLD: a sum of scrolling wave layers (a tiling array texture of slope MOMENTS: mean slope and mean squared slope per texel,
// averaged by the mip chain, so a pixel far away gets a smoother normal AND a rougher surface: LEAN mapping, no shimmer), Fresnel reflection of the game's sky colours,
// a GGX sun glitter from the game's live light L0, deep / shallow water colour (the game's own sea colour, the sea bed depth from the disc land data) and a soft shore foam.
// Everything is computed from the world position and this eye's position (both eyes see the same waves).
layout(set = 0, binding = 0, std140) uniform SeaU {
    mat4 vp;
    vec4 eye;
    vec4 sun;
    vec4 sunc;
    vec4 skyh;
    vec4 skyz;
    vec4 deep;
    vec4 shal;
    vec4 lay_a[4];
    vec4 lay_r[4];
    vec4 bed;
    vec4 misc;
    vec4 fogp;   // B75: x, y: fog clear share a + b / dist (1, 0 = none), z: draw limit (m, 0 = none), w: fog colour bits r | g << 8 | b << 16
    vec4 smart0;   // B80: see sea.vert
    vec4 smart1;
    vec4 smart2;   // B82: x: most ray steps (0 = lookup at the surface), y: K, z: profile start, w: highest top
    vec4 lake;     // B225: x: lake band width (m, 0 = off), y: tiles per atlas row, z, w: the map in 4 km squares
} u;
layout(set = 0, binding = 1) uniform sampler2DArray waves;   // 4 layers: (mean sx, mean sz, mean sx^2, mean sz^2), RGBA16F with mips, repeat
layout(set = 0, binding = 2) uniform sampler2D bedmap;       // R: 0 = land, else 1 + 254 * sqrt(depth / 500 m); G (foam style 1 only, else 0): how open the water is (share of deep water within 1 km, 255 = half or more)
layout(set = 0, binding = 3) uniform sampler2D smartmap;   // B80: the SMART mist map (R amount, G top / 20 m), texelFetch only
#define SMART_FETCH(ij) texelFetch(smartmap, ij, 0)
#include "smartray.glsl"
// B80 (smartfog.glsl, the same function for every ground pass): the sea is at the sea plane, so the height is 0
float smart_sea_amount(vec2 wxz) {
    if (u.smart0.y < 0.5) return 0.0;
    if (u.smart2.x >= 1.0) {   // B82: along the view ray from the water point to the eye (the sea plane is height 0)
        const float he = u.eye.w - u.eye.y;
        return 1.0 - exp(-smart_tau(u.smart0.xz + u.eye.xz, he, wxz, 0.0, u.smart1.xy, u.smart0.w, u.smart1.zw, u.smart2, gl_FragCoord.xy));
    }
    const vec2 q = (wxz - u.smart1.xy) * u.smart0.w - 0.5;
    const vec2 sz = u.smart1.zw;
    if (q.x < -1.0 || q.y < -1.0 || q.x > sz.x || q.y > sz.y) return 0.0;
    const ivec2 i0 = ivec2(floor(q));
    const vec2 f = q - vec2(i0);
    const ivec2 mx = ivec2(sz) - 1;
    const vec4 a = texelFetch(smartmap, clamp(i0, ivec2(0), mx), 0), b = texelFetch(smartmap, clamp(i0 + ivec2(1, 0), ivec2(0), mx), 0);
    const vec4 c = texelFetch(smartmap, clamp(i0 + ivec2(0, 1), ivec2(0), mx), 0), d = texelFetch(smartmap, clamp(i0 + ivec2(1, 1), ivec2(0), mx), 0);
    return mix(mix(a.r, b.r, f.x), mix(c.r, d.r, f.x), f.y);
}
layout(location = 0) in vec3 lp;
#include "shadow_common.glsl"
layout(location = 0) out vec4 outc;

const float PI = 3.14159265;

vec3 to_linear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045)));
}
vec3 to_srgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, greaterThan(c, vec3(0.0031308)));
}
float hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}
float vnoise(vec2 p) {
    const vec2 i = floor(p), f = fract(p), s = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(i), hash21(i + vec2(1, 0)), s.x), mix(hash21(i + vec2(0, 1)), hash21(i + vec2(1, 1)), s.x), s.y);
}
#define SKY_SET 0
#define SKY_BIND 5
#include "sky_common.glsl"
#define CAVE_SET 0
#define CAVE_BIND 8
#define CAVE_WATER   // B285
#define CAVE_FRAGMENT
#include "cave.glsl"   // B274
// the sky as seen in direction d (y up): the game's clear colour at the horizon, darker and bluer overhead, plus a soft glow round the sun
vec3 sky(vec3 d, vec3 sundir, vec3 sunc, float sunk) {
    if (skyu.s0.x > 0.5) return to_linear(sky_full(d));   // B234: the one sky function
    const float el = max(d.y, 0.0);
    vec3 c = mix(u.skyh.rgb, u.skyz.rgb, 1.0 - exp(-3.2 * el));
    const float s = max(dot(d, sundir), 0.0);
    c += sunc * sunk * (0.35 * pow(s, 10.0) + 0.9 * pow(s, 250.0));
    return c;
}
// the sea bed here: x = metres of water over it (500 = deep / no data), y = how open the water is (0..1), z = the raw bed code (0 = land: under a roof if the plane is seen there)
vec3 bed_info(vec2 p) {
    if (u.bed.z <= 0.0) return vec3(500.0, 1.0, 255.0);
    const vec2 uv = (p - u.bed.xy) * u.bed.zw;
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return vec3(500.0, 1.0, 255.0);
    const vec2 t = texture(bedmap, uv).rg;
    const float b = t.r * 255.0;
    const float q = max(b - 1.0, 0.0) / 254.0;
    return vec3(b < 0.5 ? 0.0 : 500.0 * q * q, t.g, b);
}

layout(set = 0, binding = 4) uniform sampler2D lakemap;   // B225 (vr_sea.h LakeField): rows 0..nz-1 the square index, then 402 x 402 tiles of the distance to the nearest bank (10 m texels)
float lake_hash(ivec2 i) {   // integers in, the same everywhere on the map
    uint h = uint(i.x) * 1597334677u ^ uint(i.y) * 3812015801u;
    h = (h ^ (h >> 16)) * 2246822519u;
    return float(h >> 8) / 16777216.0;
}
float lake_noise(vec2 p) {
    const ivec2 i = ivec2(floor(p));
    const vec2 f = p - floor(p), s = f * f * (3.0 - 2.0 * f);
    return mix(mix(lake_hash(i), lake_hash(i + ivec2(1, 0)), s.x), mix(lake_hash(i + ivec2(0, 1)), lake_hash(i + ivec2(1, 1)), s.x), s.y);
}
// B225 (SKYO_VR_SEA_LAKE): how much of the shallow colour this point of an enclosed water takes (1 at the bank, 0 one width out). World fixed: nothing moves with the camera.
float lake_tint(vec2 p) {
    const vec2 q = p - u.bed.xy;   // metres from the map's corner
    const ivec2 c = ivec2(floor(q / 4000.0));
    if (any(lessThan(c, ivec2(0))) || any(greaterThanEqual(c, ivec2(u.lake.zw)))) return 0.0;
    const int n = int(texelFetch(lakemap, ivec2(2 * c.x, c.y), 0).r * 255.0 + 0.5) + 256 * int(texelFetch(lakemap, ivec2(2 * c.x + 1, c.y), 0).r * 255.0 + 0.5);
    if (n == 0) return 0.0;
    const int cols = int(u.lake.y);
    const vec2 org = vec2(float(((n - 1) % cols) * 402), u.lake.w + float(((n - 1) / cols) * 402));
    const float d = textureLod(lakemap, (org + (q - vec2(c) * 4000.0) * 0.1 + 1.0) / vec2(textureSize(lakemap, 0)), 0.0).r * 102.0;
    const float irr = 0.65 * lake_noise(q / 35.0) + 0.35 * lake_noise(q / 17.5);   // the outer edge wanders: 0.7 .. 1.3 of the width
    return 1.0 - smoothstep(0.0, u.lake.x * (0.7 + 0.6 * irr), d);
}

void main() {
    const bool hi = u.skyh.w > 0.5;
    const vec2 p = lp.xz;
    const vec3 pup = vec3(lp.x, -lp.y, lp.z);          // y up
    const vec3 eup = vec3(u.eye.x, -u.eye.y, u.eye.z);
    const vec3 dv = eup - pup;
    const float dist = length(dv);
    const vec3 V = dv / dist;
    const float wave = u.sunc.w;
    const float cv_fp = max(length(dFdx(p)), length(dFdy(p)));   // B285
    const bool st1 = u.misc.w > 0.5;   // foam style 1 (SKYO_VR_SEA_FOAM_STYLE): calm shore foam, and calmer water in shallow and enclosed places
    vec3 bi = vec3(500.0, 1.0, 255.0);
    if (hi) bi = bed_info(p);
    float wd = bi.x;
    const float enc = st1 ? 1.0 - smoothstep(0.0, 3.0, bi.z) : 0.0;   // the plane seen where the map says land all round: a cave, under a roof
    const float shal_calm = st1 ? mix(0.55, 1.0, smoothstep(0.3, 4.0, wd)) : 1.0;
    // B248 (SKYO_VR_SEA_LOOK; u.lay_r[0].z = strength, 0 = exactly as before): calmer close up, long waves further out, sky in the water
    const float b248on = u.lay_r[0].z;
    float b248lk = 0.0, b248q = 0.0, b248bias = 0.0;
    vec2 b248dx = vec2(0.0), b248dy = vec2(0.0), b248a = vec2(0.0), b248b = vec2(0.0);
    vec4 b248k = vec4(1.0);
    float b248extra = 0.0, b248nr = 0.0;
    if (b248on > 0.0) {   // uniform branch: the derivatives below are defined
        b248dx = dFdx(p), b248dy = dFdy(p);
        const float pa = max(length(dFdx(V)), length(dFdy(V)));   // angle per pixel
        b248lk = b248on * (1.0 - enc);
        if (st1 && hi) b248lk *= smoothstep(0.03, 0.22, bi.y);                    // open water only: lakes and ponds as before
        if (hi && u.lake.x > 0.0) b248lk *= 1.0 - lake_tint(p);                   // the lake edge band as before
        const float eh = u.eye.w - u.eye.y;                                       // camera height over the sea
        const float hf = smoothstep(250.0, 900.0, eh), lo = 1.0 - smoothstep(20.0, 150.0, eh), nr = 1.0 - smoothstep(60.0, 400.0, dist);
        b248k = vec4(mix(mix(2.2, 1.15, hf), 1.7, lo), mix(mix(0.6, 0.9, hf), 0.85, nr), mix(0.25, 0.7, nr), mix(0.12, 0.6, nr));
        b248extra = b248lk * mix(mix(2.4, 0.45, hf), 1.3, lo);
        // less anisotropy far off (no grain): a filter footprint that is at least this share as wide as it is long
        b248q = 0.4 * min(b248lk, 1.0) * (1.0 - 0.5 * hf) * (1.0 - nr);
        b248bias = b248lk * (1.0 - nr);
        b248nr = nr;
        const vec2 along = normalize(p - u.eye.xz + vec2(1e-4, 0.0));
        const float la = dist * pa / max(V.y, 0.02);
        b248a = along * la, b248b = vec2(-along.y, along.x) * max(dist * pa, la * b248q);
    }
    // wave layers: world position -> layer space (rotated, scaled), the moments, summed over the layers
    float gust = 1.0;
    if (hi) gust = 0.7 + 0.6 * vnoise(p * u.misc.y + (u.lay_r[3].z > 0.5 ? u.lay_r[2].zw : vec2(u.misc.x * 0.01, 0.0)));   // slow patches of rougher / calmer water: hides repeats of the big layers
    vec2 mean = vec2(0.0);
    float var = 0.0;
    for (int i = 0; i < 4; ++i) {
        float amp = u.lay_a[i].w * wave * gust * shal_calm * (1.0 - 0.3 * enc);
        if (b248lk > 0.0) amp *= max(mix(1.0, b248k[i], b248lk), 0.0);   // B248
        if (amp <= 0.0) continue;
        const float c = u.lay_r[i].x, s = u.lay_r[i].y;
        const vec2 uv = vec2(c * p.x - s * p.y, s * p.x + c * p.y) * u.lay_a[i].z + u.lay_a[i].xy;
        vec4 t;
        if (b248on > 0.0) {   // B248
            const mat2 rm = mat2(c, s, -s, c) * (u.lay_a[i].z * exp2(b248bias * (i > 0 ? 0.4 : 0.12)));
            const bool iso = b248q > 0.001;
            t = textureGrad(waves, vec3(uv, float(i)), rm * (iso ? b248a : b248dx), rm * (iso ? b248b : b248dy));
        } else t = texture(waves, vec3(uv, float(i)));
        const vec2 m = vec2(c * t.x + s * t.y, -s * t.x + c * t.y);   // slope back to world axes
        mean += amp * m;
        var += amp * amp * max(0.5 * (t.z + t.w) - dot(t.xy, t.xy) * 0.5, 0.0);
    }
    if (b248lk > 0.0) {   // B248: one more tap of the swell layer (tile 300 m, turned 19 degrees): long calm waves, and the 640 m repeat is broken up
        const float c = 0.945519, s = 0.325568;
        const float amp = u.lay_a[0].w * wave * gust * shal_calm * (1.0 - 0.3 * enc) * b248extra;
        const vec2 uv = vec2(c * p.x - s * p.y, s * p.x + c * p.y) / 300.0 + u.lay_r[1].zw;
        const mat2 rm = mat2(c, s, -s, c) * (1.0 / 300.0);
        const bool iso = b248q > 0.001;
        const vec4 t = textureGrad(waves, vec3(uv, 0.0), rm * (iso ? b248a : b248dx), rm * (iso ? b248b : b248dy));
        mean += amp * vec2(c * t.x + s * t.y, -s * t.x + c * t.y);
        var += amp * amp * max(0.5 * (t.z + t.w) - dot(t.xy, t.xy) * 0.5, 0.0);
    }
    const vec3 n = normalize(vec3(-mean.x, 1.0, -mean.y));
    const float ca = clamp(dot(n, V), 0.02, 1.0);
    const float a2 = u.misc.z + 2.0 * var + 0.0006 * b248lk;               // GGX alpha^2: base + twice the slope variance that the mips averaged away
    const float rg = var;
    const vec3 sundir = normalize(u.sun.xyz);
    const float sunk = u.sun.w;
    const vec3 L = sundir;
    // reflection of the sky (kept above the horizon)
    vec3 r = reflect(-V, n);
    if (r.y < 0.03) r.y = 0.03 + (0.03 - r.y) * 0.25;
    r = normalize(r);
    const float F0 = 0.02;
    const float fr = (F0 + (1.0 - F0) * pow(1.0 - ca, 5.0)) / (1.0 + 6.0 * rg) * (1.0 - 0.3 * enc);
    vec3 sk = sky(r, sundir, u.sunc.rgb, sunk);
    // B274: water under rock: the map's daylight at sea level
    const vec3 crel = vec3(-V.x, V.y, -V.z) * dist;
    // B275: also 40 m nearer the eye: under the foot of a wall the map has no value and the water there would mirror the open sky
    const float caveS = min(cave_day(crel, 0.0), cave_day(crel - vec3(crel.x, 0.0, crel.z) * min(40.0 / max(length(crel.xz), 1.0), 0.5), 0.0)), c2 = caveS < 1.0 ? pow(caveS, 6.0) : 1.0;
    if (caveS < 1.0) sk = mix(to_linear(cave_light(caveS) * vec3(0.80, 0.62, 0.46)), sk, c2);   // the dim rock it mirrors instead of the sky
    // water body: deep colour, turquoise over a shallow bed
    float shallow = exp(-wd / 9.0);
    if (hi && u.lake.x > 0.0) shallow += (1.0 - shallow) * lake_tint(p) * (1.0 - enc);   // B225: colour only; depth, foam, waves and glitter are untouched
    const vec3 body = mix(u.deep.rgb, u.shal.rgb, shallow) * (1.0 - 0.2 * enc) * (caveS < 1.0 ? 0.012 + 0.988 * caveS * caveS * caveS : 1.0);
    // sun glitter: GGX of the microfacet normal, Fresnel at the half vector, no glitter without sun
    const vec3 H = normalize(L + V);
    const float nh = max(dot(n, H), 0.0);
    const float D = a2 / (PI * pow(nh * nh * (a2 - 1.0) + 1.0, 2.0));
    const float vh = max(dot(V, H), 0.0);
    const float Fh = F0 + (1.0 - F0) * pow(1.0 - vh, 5.0);
    const float spec = min(30.0, D * Fh * 0.25 / max(0.15, ca)) * step(0.0, dot(n, L)) * smoothstep(0.0, 0.04, L.y) * (1.0 - 0.85 * enc) * c2;
    // sun shadows of the land on the water (docs\SHADOWS.md Gate B): the sun's part of the body light and the glitter go where the sun is blocked
    float shl, shk; vec3 shw;
    sh_eval(vec3(lp.x, lp.y - SH.p3.w, lp.z), vec3(0.0, -1.0, 0.0), shl, shk, shw);
    const float shf = shk * (1.0 - shl);
    vec3 col = mix(body * (1.0 - shf * SH.p4.x), sk, fr) + u.sunc.rgb * (spec * (1.0 - shf) * sunk * 2.2);
    if (b248lk > 0.0) {   // B248: warmer reflected sky, darker water body, peach sun path. Additions only; nothing here at night.
        const bool sk_on = skyu.s0.x > 0.5;
        const float gold = sk_on ? clamp((1.0 - skyu.sunc.b) * 1.6, 0.0, 1.0) * (1.0 - skyu.old.w) * (1.0 - skyu.s0.z) : 0.0;
        vec3 sk2 = sk;   // rough water far off averages the clouds with the sky round them (less speckle)
        if (sk_on) sk2 = mix(sk2, to_linear(sky_colour(r)), min(0.5 * b248lk * (1.0 - b248nr), 1.0));
        sk2 *= mix(vec3(1.0), vec3(1.18, 1.05, 0.86), gold * b248lk);
        col += (sk2 - sk) * fr * c2;   // B274
        const float dk = min(b248lk * (0.1 * u.shal.w + 0.65 * gold), 0.9) * (1.0 - min(shallow, 1.0));
        col -= body * (dk * (1.0 - fr) * (1.0 - shf * SH.p4.x));
        // the sun path: only when the glitter light IS the sun (u.lay_r[0].w, set by the program; the moon keeps its own path) and the sun is warm (noon: as before)
        const float w = sk_on && caveS >= 1.0 ? clamp((0.88 - skyu.sunc.b) / 0.08, 0.0, 1.0) * u.lay_r[0].w * min(b248lk, 1.0) : 0.0;
        if (w > 0.0) {
            // soft at dot(n, L) = 0: a hard cut there drew dark slits across the path
            const float gs = min(30.0, D * Fh * 0.25 / max(0.15, ca)) * smoothstep(-0.1, 0.04, dot(n, L)) * smoothstep(0.0, 0.04, L.y) * (1.0 - 0.85 * enc) * (1.0 - shf) * sunk * 2.2;
            vec3 low = to_linear(sky_colour(vec3(skyu.sun.x, length(skyu.sun.xz) * 0.05, skyu.sun.z)));   // the sky low under the sun
            low /= max(max(low.r, low.g), max(low.b, 0.001));
            const vec3 core = mix(mix(to_linear(skyu.sunc.rgb), low, 0.3), vec3(1.0), 0.25) * vec3(1.0, 0.70, 0.80);
            const float cov = gs / (0.28 + gs);
            const vec3 bright = mix(core * vec3(1.0, 0.85, 0.75), core, cov) * 1.65;   // never pure white
            const vec3 tgt = mix(low * 1.1, bright, smoothstep(0.5, 0.85, cov));          // the dim glints: the colour of the sky under the sun
            const vec3 was = u.sunc.rgb * (spec * (1.0 - shf) * sunk * 2.2);
            const vec3 water = col - was;
            col = water + mix(was, max(tgt - water, vec3(0.0)) * cov, w);
        }
    }
    if (hi && u.deep.w > 0.0 && !st1) {   // shore foam, style 0 (the old one): a band where the sea bed comes up, broken by noise, with slow rolling stripes
        const float t = u.misc.x;
        const float n1 = vnoise(p * 0.35 + vec2(t * 0.15, 0.0)), n2 = vnoise(p * 0.9 - vec2(0.0, t * 0.25));
        const float band = smoothstep(1.6, 0.0, wd) * smoothstep(0.15, 0.7, 0.35 + 0.8 * n1 + 0.5 * n2 - 0.4);
        const float stripe = smoothstep(7.0, 0.5, wd) * smoothstep(0.55, 0.95, 0.5 + 0.5 * sin(wd * 1.7 - t * 1.3 + n1 * 4.0)) * n2 * 0.45;
        const float fo = clamp((band + stripe) * u.deep.w, 0.0, 1.0);
        col = mix(col, vec3(0.75, 0.78, 0.8) * (0.3 + 0.7 * u.shal.w) * (0.5 + 0.5 * dot(u.sunc.rgb, vec3(0.33))) , fo * 0.75 * c2);
    }
    if (hi && u.deep.w > 0.0 && st1) {   // shore foam, style 1: a narrow soft line that laps slowly, only on open water; detail only where the pixel is small and the water far
        const float t = u.misc.x;
        const float fopen = smoothstep(0.03, 0.22, bi.y);                  // 0: enclosed, wide shallows, ponds, caves; 1: open sea
        const float fp = max(length(dFdx(p)), length(dFdy(p)));            // metres of water per pixel
        const float lam = 14.0;                                            // the one noise: 14 m wavelength, moving 0.15 m/s
        const float kd = (1.0 - smoothstep(lam * 0.08, lam * 0.25, fp)) * smoothstep(20.0, 90.0, dist);
        const float n1 = vnoise(p / lam + vec2(t * 0.011, t * 0.004));
        const float lap = 0.5 + 0.5 * sin(t * 0.7 + vnoise(p / 45.0) * 6.2832);   // each stretch of shore laps in its own phase, a 9 s period
        const float reach = 0.25 + 0.45 * lap;                             // metres of water depth the foam reaches
        float line = 1.0 - smoothstep(0.0, reach + 0.35, wd);
        line *= mix(1.0, 0.45 + 0.9 * n1, kd * 0.8);
        const float phs = wd * 0.9 - t * 0.5 + n1 * 2.5;
        const float stripe = smoothstep(6.0, 0.5, wd) * smoothstep(0.55, 0.95, 0.5 + 0.5 * sin(phs)) * (1.0 - smoothstep(0.4, 1.2, fwidth(phs))) * (0.25 + 0.75 * kd) * 0.35;
        const float fo = clamp((line * mix(0.3, 1.0, fopen) + stripe * fopen) * (1.0 - enc) * u.deep.w, 0.0, 1.0);
        col = mix(col, vec3(0.75, 0.78, 0.8) * (0.3 + 0.7 * u.shal.w) * (0.5 + 0.5 * dot(u.sunc.rgb, vec3(0.33))), fo * 0.7 * c2);
    }
    if (SH.lt1.x > 0.0) {   // B58 lightning: the water body lit by the bolt, and the bolt's reflection as a streak towards it (the reflected ray against the bolt's direction and top)
        const vec3 rel = vec3(lp.x, lp.y - SH.p3.w, lp.z);
        const vec3 Lt = lt_light(rel);
        col += body * Lt * 2.0 * caveS;
        const vec2 hs = vec2(SH.lt0.x - rel.x, SH.lt0.y - rel.z);
        const float hd = max(length(hs), 1.0);
        const float rl = max(length(r.xz), 1e-4);
        const float al = clamp(dot(r.xz / rl, hs / hd), -1.0, 1.0);
        const float ang = acos(al);
        const float wdt0 = 0.03 + 3.0 * sqrt(var);
        const float tanr = r.y / rl, tant = max(-SH.lt0.z, 1.0) / hd;
        float streak;
        if (SH.lt1.w < 1.5) {   // B59: a bolt that reaches the sea: a streak from its foot, which starts soft (the foot has a width of its own, about 50 m, so no hard apex) and runs towards the viewer
            const float wdt = sqrt(wdt0 * wdt0 + (50.0 / hd) * (50.0 / hd));
            streak = exp(-(ang * ang) / (wdt * wdt)) * (1.0 - smoothstep(0.6 * tant, tant, tanr)) * (0.25 + fr) * (SH.lt1.x * SH.lt1.z / (1.0 + (hd / 1500.0) * (hd / 1500.0)));
            streak *= smoothstep(0.0, 120.0, hd);
            streak *= 1.0 - smoothstep(2.0, 20.0, -SH.lt0.w);   // the bolt ends on land well above the sea: no reflection streak
        } else {                // B59: a bolt in the clouds does not strike the water: only a broad, faint sheen (the 800 m wide cloud lit from inside), no point and no edge
            const float wdt = 0.9 + 0.5 * sqrt(var);
            streak = exp(-(ang * ang) / (wdt * wdt)) * (1.0 - smoothstep(0.15 * tant, 1.8 * tant, tanr)) * (0.25 + fr) * (SH.lt1.x * SH.lt1.z / (1.0 + (hd / 2500.0) * (hd / 2500.0))) * 0.22;
        }
        col += vec3(0.3137, 0.3922, 0.7843) * streak * 1.5;
    }
    if (SH.pl1.x > 0.0) col += body * pool_light(vec3(lp.x, lp.y - SH.p3.w, lp.z)) * 2.0;   // B63: the UFO's blue pool on the water
    if (cave.lp.w > 0.0) {   // B274: the lamp on the water: a soft body light and its narrow reflection
        const vec3 ll = cave_lamp(crel, vec3(0.0, -1.0, 0.0));
        const float ck = cave.wt.x * (1.0 - cave_w(caveS));
        vec3 was = vec3(0.0);
        if (ck < 1.0 && ll.r > 0.0) {
            const vec3 tl = normalize(cave.lp.xyz - crel);
            const float sp = pow(max(dot(r, vec3(tl.x, -tl.y, tl.z)), 0.0), 60.0);
            was = to_linear(min(vec3(0.15, 0.19, 0.20) * ll, vec3(0.6))) + to_linear(min(vec3(1.0, 0.93, 0.8) * (sp * ll.r * 1.2), vec3(0.9)));
        }
        if (ck > 0.0) {   // B285
            const vec2 cwp = mod(cave.eye.xz + crel.xz, 4096.0);
            was = mix(was, to_linear(cave_water(crel, vec3(V.x, -V.y, V.z), mean + 0.7 * cv_ripple(cwp, cv_fp))), ck);
        }
        col += was;
    }
    col = max(col, vec3(0.0));
    col = mix(col, vec3(0.8) + 0.2 * (1.0 - exp(-(col - 0.8) / 0.2)), greaterThan(col, vec3(0.8)));   // soft knee above 0.8
    if (SH.p2.w > 0.5) col = sh_debug(col * 255.0, shl, shk, shw) / 255.0;
    // B234: the far sea goes over into the sky behind it (no line and no ring at the horizon), and the thin haze
    col *= pow(cloud_shade(vec3(-V.x, V.y, -V.z) * dist), 2.2);   // B236
    const vec3 behind = skyu.s0.x > 0.5 ? sky_colour(vec3(-V.x, 0.0, -V.z)) : vec3(0.0);
    if (skyu.s0.x > 0.5) {
        const float hz = cave_haze(caveS) * skyu.s0.y * (1.0 - exp(-max(dist - 800.0, 0.0) / 14000.0));
        const float far_t = smoothstep(9000.0, 60000.0, dist);
        col = mix(col, to_linear(behind), 1.0 - (1.0 - hz) * (1.0 - far_t));
    }
    if (u.fogp.x < 1.0 || u.fogp.y > 0.0 || u.fogp.z > 0.0) {   // B75: the PC OPTIONS fog and draw limit (game metres from the eye; colour = the game's fog colour, converted to linear light)
        float f = clamp(u.fogp.x + u.fogp.y / max(dist, 1.0), 0.0, 1.0);
        if (u.fogp.z > 0.0) {
            if (dist >= u.fogp.z) discard;
            if ((floatBitsToUint(u.fogp.w) >> 24) == 0u) f *= clamp((u.fogp.z - dist) / (0.2 * u.fogp.z), 0.0, 1.0);   // B76: bit 24 = the fog function's own end: no extra fade
        }
        const uint fc = floatBitsToUint(u.fogp.w);
        const vec3 fcl = skyu.s0.x > 0.5 ? behind : vec3(float(fc & 255u), float((fc >> 8) & 255u), float((fc >> 16) & 255u)) / 255.0;
        if ((fc >> 24) != 0u) col = to_linear(mix(fcl, to_srgb(clamp(col, 0.0, 1.0)), f));   // B76: the fog function blends in gamma space like the GS and the game's meshes (world.frag), so land and sea fog match
        else col = mix(to_linear(fcl), col, f);
    }
    {   // B80: SMART mist, in gamma space like the land (smartfog.glsl)
        const float sa = smart_sea_amount(lp.xz + u.smart0.xz);
        if (sa > 0.0) {
            const uint fc3 = floatBitsToUint(u.fogp.w);
            const vec3 fcl3 = skyu.s0.x > 0.5 ? behind : vec3(float(fc3 & 255u), float((fc3 >> 8) & 255u), float((fc3 >> 16) & 255u)) / 255.0;
            col = to_linear(mix(to_srgb(clamp(col, 0.0, 1.0)), fcl3, sa));
        }
    }
    outc = vec4(u.skyz.w > 0.5 ? col : to_srgb(clamp(col, 0.0, 1.0)), 1.0);
}

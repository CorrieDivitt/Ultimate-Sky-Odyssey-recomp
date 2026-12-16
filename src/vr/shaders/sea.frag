#version 450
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
} u;
layout(set = 0, binding = 1) uniform sampler2DArray waves;   // 4 layers: (mean sx, mean sz, mean sx^2, mean sz^2), RGBA16F with mips, repeat
layout(set = 0, binding = 2) uniform sampler2D bedmap;       // R8: 0 = land, else 1 + 254 * sqrt(depth / 500 m)
layout(location = 0) in vec3 lp;
layout(location = 0) out vec4 outc;

const float PI = 3.14159265;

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
// the sky as seen in direction d (y up): the game's clear colour at the horizon, darker and bluer overhead, plus a soft glow round the sun
vec3 sky(vec3 d, vec3 sundir, vec3 sunc, float sunk) {
    const float el = max(d.y, 0.0);
    vec3 c = mix(u.skyh.rgb, u.skyz.rgb, 1.0 - exp(-3.2 * el));
    const float s = max(dot(d, sundir), 0.0);
    c += sunc * sunk * (0.35 * pow(s, 10.0) + 0.9 * pow(s, 250.0));
    return c;
}
float bed_depth(vec2 p) {   // metres of water over the sea bed here; 500 = deep / no data
    if (u.bed.z <= 0.0) return 500.0;
    const vec2 uv = (p - u.bed.xy) * u.bed.zw;
    if (uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) return 500.0;
    const float b = texture(bedmap, uv).r * 255.0;
    const float q = max(b - 1.0, 0.0) / 254.0;
    return b < 0.5 ? 0.0 : 500.0 * q * q;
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
    // wave layers: world position -> layer space (rotated, scaled), the moments, summed over the layers
    float gust = 1.0;
    if (hi) gust = 0.7 + 0.6 * vnoise(p * u.misc.y + vec2(u.misc.x * 0.01, 0.0));   // slow patches of rougher / calmer water: hides repeats of the big layers
    vec2 mean = vec2(0.0);
    float var = 0.0;
    for (int i = 0; i < 4; ++i) {
        const float amp = u.lay_a[i].w * wave * gust;
        if (amp <= 0.0) continue;
        const float c = u.lay_r[i].x, s = u.lay_r[i].y;
        const vec2 uv = vec2(c * p.x - s * p.y, s * p.x + c * p.y) * u.lay_a[i].z + u.lay_a[i].xy;
        const vec4 t = texture(waves, vec3(uv, float(i)));
        const vec2 m = vec2(c * t.x + s * t.y, -s * t.x + c * t.y);   // slope back to world axes
        mean += amp * m;
        var += amp * amp * max(0.5 * (t.z + t.w) - dot(t.xy, t.xy) * 0.5, 0.0);
    }
    const vec3 n = normalize(vec3(-mean.x, 1.0, -mean.y));
    const float ca = clamp(dot(n, V), 0.02, 1.0);
    const float a2 = u.misc.z + 2.0 * var;               // GGX alpha^2: base + twice the slope variance that the mips averaged away
    const float rg = var;
    const vec3 sundir = normalize(u.sun.xyz);
    const float sunk = u.sun.w;
    const vec3 L = sundir;
    // reflection of the sky (kept above the horizon)
    vec3 r = reflect(-V, n);
    if (r.y < 0.03) r.y = 0.03 + (0.03 - r.y) * 0.25;
    r = normalize(r);
    const float F0 = 0.02;
    const float fr = (F0 + (1.0 - F0) * pow(1.0 - ca, 5.0)) / (1.0 + 6.0 * rg);
    const vec3 sk = sky(r, sundir, u.sunc.rgb, sunk);
    // water body: deep colour, turquoise over a shallow bed
    float wd = 500.0;
    if (hi) wd = bed_depth(p);
    const vec3 body = mix(u.deep.rgb, u.shal.rgb, exp(-wd / 9.0));
    // sun glitter: GGX of the microfacet normal, Fresnel at the half vector, no glitter without sun
    const vec3 H = normalize(L + V);
    const float nh = max(dot(n, H), 0.0);
    const float D = a2 / (PI * pow(nh * nh * (a2 - 1.0) + 1.0, 2.0));
    const float vh = max(dot(V, H), 0.0);
    const float Fh = F0 + (1.0 - F0) * pow(1.0 - vh, 5.0);
    const float spec = min(30.0, D * Fh * 0.25 / max(0.15, ca)) * step(0.0, dot(n, L)) * smoothstep(0.0, 0.04, L.y);
    vec3 col = mix(body, sk, fr) + u.sunc.rgb * (spec * sunk * 2.2);
    if (hi && u.deep.w > 0.0) {   // shore foam: a band where the sea bed comes up, broken by noise, with slow rolling stripes
        const float t = u.misc.x;
        const float n1 = vnoise(p * 0.35 + vec2(t * 0.15, 0.0)), n2 = vnoise(p * 0.9 - vec2(0.0, t * 0.25));
        const float band = smoothstep(1.6, 0.0, wd) * smoothstep(0.15, 0.7, 0.35 + 0.8 * n1 + 0.5 * n2 - 0.4);
        const float stripe = smoothstep(7.0, 0.5, wd) * smoothstep(0.55, 0.95, 0.5 + 0.5 * sin(wd * 1.7 - t * 1.3 + n1 * 4.0)) * n2 * 0.45;
        const float fo = clamp((band + stripe) * u.deep.w, 0.0, 1.0);
        col = mix(col, vec3(0.75, 0.78, 0.8) * (0.3 + 0.7 * u.shal.w) * (0.5 + 0.5 * dot(u.sunc.rgb, vec3(0.33))) , fo * 0.75);
    }
    col = max(col, vec3(0.0));
    col = mix(col, vec3(0.8) + 0.2 * (1.0 - exp(-(col - 0.8) / 0.2)), greaterThan(col, vec3(0.8)));   // soft knee above 0.8
    outc = vec4(u.skyz.w > 0.5 ? col : to_srgb(clamp(col, 0.0, 1.0)), 1.0);
}

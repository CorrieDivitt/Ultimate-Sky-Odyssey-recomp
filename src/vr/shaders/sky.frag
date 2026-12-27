#version 450
#extension GL_GOOGLE_include_directive : require
// B234 / B236 (docs\SKY.md): the sky behind everything, in place of the single clear colour: gradient, stars, Milky Way, moon, sun, clouds.
#define SKY_SET 1
#define SKY_BIND 3
#include "sky_common.glsl"
layout(push_constant) uniform PC {
    vec4 cx;   // w: 1 = the swapchain is sRGB (write linear)
    vec4 cy;
    vec4 c0;
} pc;
layout(location = 0) in vec3 dir;
layout(location = 0) out vec4 outc;

float hash31(vec3 p) {
    p = fract(p * vec3(0.1031, 0.1030, 0.0973));
    p += dot(p, p.yxz + 33.33);
    return fract((p.x + p.y) * p.z);
}
float vnoise3(vec3 p) {
    const vec3 i = floor(p), f = fract(p), s = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash31(i), hash31(i + vec3(1, 0, 0)), s.x), mix(hash31(i + vec3(0, 1, 0)), hash31(i + vec3(1, 1, 0)), s.x), s.y),
               mix(mix(hash31(i + vec3(0, 0, 1)), hash31(i + vec3(1, 0, 1)), s.x), mix(hash31(i + vec3(0, 1, 1)), hash31(i + vec3(1, 1, 1)), s.x), s.y), s.z);
}
// one set of stars: at most one per cell of a cube-face grid; pix = one pixel in radians. A star is never smaller than about a pixel, so it does not flicker
float stars(vec3 d, float cells, float share, float pix) {
    const vec3 a = abs(d);
    vec2 uv;
    float face;
    if (a.x >= a.y && a.x >= a.z) uv = d.yz / a.x, face = d.x > 0.0 ? 0.0 : 1.0;
    else if (a.y >= a.z) uv = d.xz / a.y, face = d.y > 0.0 ? 2.0 : 3.0;
    else uv = d.xy / a.z, face = d.z > 0.0 ? 4.0 : 5.0;
    const vec2 g = uv * cells, i = floor(g);
    const vec3 key = vec3(i, face * 17.0 + cells);
    if (hash31(key) > share) return 0.0;
    const vec2 at = vec2(hash31(key + 3.1), hash31(key + 7.7)) * 0.7 + 0.15;
    const float dist = length((g - i - at) / cells) / (1.0 + dot(uv, uv) * 0.6);   // radians, about
    const float b = hash31(key + 11.3);
    const float r = max(0.0006, 0.8 * pix) * (0.8 + 0.7 * b * b);
    return (0.16 + 0.84 * pow(b, 5.0)) * exp(-dist * dist / (r * r));
}

void main() {
    const vec3 d = normalize(vec3(dir.x, -dir.y, dir.z));   // y up
    const float pix = max(length(fwidth(d)), 1e-4) * 0.7;
    vec3 c = sky_colour(d);
    vec3 st = vec3(0.0);   // the stars and the Milky Way
    if (skyu.wnd.w > 0.0 && d.y > 0.0) {   // the night: Milky Way and stars (ours replace the game's points)
        const float up = smoothstep(0.0, 0.14, d.y) * skyu.wnd.w;
        const vec3 n = normalize(vec3(0.55, 0.42, 0.72));
        const float h = dot(d, n);
        const float cloudy = vnoise3(d * 9.0) * 0.55 + vnoise3(d * 23.0) * 0.3 + vnoise3(d * 57.0) * 0.15;
        const float band = exp(-h * h / 0.035);
        const float lane = 1.0 - 0.6 * exp(-h * h / 0.0022) * smoothstep(0.35, 0.65, vnoise3(d * 14.0 + 7.0));
        st += vec3(0.16, 0.17, 0.25) * (band * smoothstep(0.25, 0.85, cloudy) * lane * up);
        float s = stars(d, 38.0, 0.32, pix) + 0.55 * stars(d, 90.0, 0.30, pix) + band * 0.45 * stars(d, 210.0, 0.45, pix);
        const float tint = hash31(floor(d * 300.0));
        st += mix(vec3(0.8, 0.87, 1.0), vec3(1.0, 0.92, 0.8), tint) * min(s, 1.0) * up;
    }
    float mdisc = 0.0, ma = 4.0;
    vec3 mcol = vec3(0.0);
    if (skyu.moon.w > 0.5) {   // the game's moon, where the game has it: ours, with a glow
        const float ca = clamp(dot(d, normalize(skyu.moon.xyz)), -1.0, 1.0), a = acos(ca);
        ma = a;
        mdisc = 1.0 - smoothstep(0.0165, 0.0165 + 2.0 * pix, a);
        mcol = vec3(1.0, 0.98, 0.90) * (0.80 + 0.28 * vnoise3((d - skyu.moon.xyz) * 210.0 + 3.0));
        if (skyu.w0.w > 0.0) {   // B246: rises out of the sea (cut just below eye level, so that it comes up from behind the water and the hills); low: warmer, dimmer
            mcol *= mix(vec3(1.0), vec3(0.95, 0.68, 0.44), skyu.w1.w);
            mdisc *= smoothstep(-0.022, -0.018, d.y) * skyu.w0.w;
        } else {
            c += vec3(0.30, 0.36, 0.50) * (0.5 * exp(-a / 0.05) + 0.18 * exp(-a / 0.28));
        }
        c = mix(c, mcol, mdisc);
    }
    float sdisc = 0.0;
    if (skyu.sunc.w > 0.0) {   // the sun's disc (about 1.3 degrees), cut off at the horizon
        const float a = acos(clamp(dot(d, skyu.sun.xyz), -1.0, 1.0));
        const float disc = (1.0 - smoothstep(0.0125, 0.0125 + 2.0 * pix, a)) * smoothstep(-0.002, 0.002, d.y) * skyu.sunc.w;
        sdisc = disc;
    }
    const vec4 cl = clouds_at(d);
    // B262 (cl.x 2, by the night value: days are as before): stars glimmer through thin cloud only, thick cloud hides them and the moon's disc
    const float nc = skyu.cl.x > 1.5 ? clamp(skyu.old.w, 0.0, 1.0) : 0.0;
    c += st * mix(1.0, smoothstep(0.03, 0.55, cl.a), nc);
    c = c * cl.a + cl.rgb;
    c = mix(c, mcol, mdisc * max(smoothstep(0.02, 0.6, cl.a), 0.4 * (1.0 - nc)));   // the moon shows through thin cloud
    if (nc > 0.0 && skyu.moon.w > 0.5) {   // a soft glow in the cloud that stands before the moon
        const float up = skyu.w0.w > 0.0 ? skyu.w0.w * smoothstep(-0.022, -0.018, d.y) : 1.0;
        c += (vec3(1.0) - clamp(c, 0.0, 1.0)) * mcol * vec3(0.85, 0.92, 1.0) * ((0.16 * exp(-ma / 0.035) + 0.06 * exp(-ma / 0.14)) * (1.0 - cl.a) * nc * up);
    }
    // the sun burns through thin cloud
    c = mix(c, min(skyu.sunc.rgb * 0.16 + vec3(0.90), vec3(1.0)), sdisc * max(smoothstep(0.02, 0.6, cl.a), 0.3));
    if (skyu.sun.w > 0.0) {   // a little light spilling round the sun over clouds and land edge
        const float s = max(dot(d, skyu.sun.xyz), 0.0);
        c += (vec3(1.0) - clamp(c, 0.0, 1.0)) * skyu.sunc.rgb * skyu.sun.w * (0.10 * pow(s, 40.0) + 0.10 * pow(s, 500.0)) * (0.35 + 0.65 * cl.a);
    }
    // dither against banding: a fixed pattern of one step (the same every frame and for both eyes, so nothing crawls)
    c += (fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) - 0.5) / 255.0;
    c = clamp(c, 0.0, 1.0);
    if (pc.cx.w > 0.5) c = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045)));
    outc = vec4(c, 1.0);
}

#version 450
// B63 (docs\UFO_LOOK.md): the own UFO, per pixel and per eye. Hull: a metal that mirrors the game's sky colours (horizon and zenith from the game's clear colour), the game's own cloud picture
// (TBP 0x2710: its alpha is the cloud cover), our sun, and the land / sea below the horizon with haze; silver darker and more contrasty than the first mock-up, gold warmer. Balls: lit from inside,
// blue, whiter in the middle at full power. Halo: the light of one ball scattered along the view ray, a closed formula of the ray's distance to the ball's centre.
layout(set = 0, binding = 0, std140) uniform UfoU {
    mat4 vp;
    vec4 eye;
    vec4 up;
    vec4 sun;
    vec4 sunc;
    vec4 skyh;
    vec4 skyz;
    vec4 gnd;
    vec4 glow;
    vec4 ball[8];
    vec4 misc;
    vec4 ringc;
} u;
layout(set = 1, binding = 0) uniform texture2D tex;
layout(set = 2, binding = 0) uniform sampler smp;
layout(push_constant) uniform PC { int mode; } pc;
layout(location = 0) in vec3 wp;
layout(location = 1) in vec3 wn;
layout(location = 2) in vec2 uv;
layout(location = 3) flat in int bidx;
layout(location = 4) in vec2 quv;
layout(location = 0) out vec4 outc;

vec3 to_srgb(vec3 c) {
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, greaterThan(c, vec3(0.0031308)));
}
vec3 enc(vec3 c) { return u.eye.w > 0.5 ? c : to_srgb(clamp(c, 0.0, 1.0)); }
float lum(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
const vec3 kBlue = vec3(0.12, 0.42, 1.0);
const vec3 kWhite = vec3(0.78, 0.92, 1.0);

void main() {
    const float g = u.glow.x;
    const int nb = int(u.misc.x + 0.5);
    if (pc.mode == 2) {   // halo: the ray from this eye through this pixel; b = its distance from the ball's centre; the light along the ray up to the plane of the centre falls as 1 / (b^2 + R0^2)
        const vec4 B = u.ball[bidx];
        const vec3 d = normalize(wp - u.eye.xyz);
        const vec3 ec = B.xyz - u.eye.xyz;
        const float b = length(ec - d * dot(ec, d));
        const float R0 = B.w * 0.75;   // B64: 0.9 -> 0.75 (a tighter core)
        const float k = R0 * R0 / (b * b + R0 * R0);
        const float win = 1.0 - smoothstep(0.55, 1.0, length(quv));
        const vec3 col = mix(kBlue, kWhite, clamp(g * g * 0.12 * k, 0.0, 1.0)) * (u.glow.y * g * k * k * win);   // B64: blue (white share 0.65 -> 0.12); the strength u.glow.y = SKYO_UFO_HALO (default 0.3)
        outc = vec4(u.eye.w > 0.5 ? col : pow(max(col, vec3(0.0)), vec3(1.0 / 2.2)), 1.0);
        return;
    }
    const vec3 V = normalize(u.eye.xyz - wp);
    vec3 N = normalize(wn);
    if (dot(N, V) < 0.0 && pc.mode == 1) N = -N;
    const float ndv = clamp(dot(N, V), 0.0, 1.0);
    if (pc.mode == 1 && u.misc.w > 2.5) {   // B65 the Sports Model's ring of light: a tube of cyan-white light, whiter and stronger with the engine's power
        const float core = 0.55 + 0.45 * pow(ndv, 1.2);
        const vec3 em = mix(vec3(0.28, 0.82, 1.0), vec3(0.92, 1.0, 1.0), clamp(g * 0.7, 0.0, 1.0)) * ((0.45 + 2.2 * g) * core);
        outc = vec4(enc(vec3(0.02, 0.03, 0.04) + em), 1.0);
        return;
    }
    if (pc.mode == 1) {   // a ball: a dark shell lit from inside (the middle of the disc brighter and whiter at full power)
        const float core = pow(ndv, 1.5);
        const vec3 em = mix(kBlue, kWhite, clamp(g * g * 0.75 * core, 0.0, 1.0)) * ((0.10 + 2.4 * g) * (0.30 + 0.70 * core) * u.glow.y);
        const vec3 shell = vec3(0.018, 0.022, 0.03) + vec3(0.05) * u.sunc.w * max(dot(N, u.sun.xyz), 0.0);
        outc = vec4(enc(shell + em), 1.0);
        return;
    }
    if (u.glow.w > 0.5) {   // B64 SKYO_UFO_DEBUG (test only): 1 = front faces green, back faces red (towards the eye = N.V > 0), 2 = flat white
        const float f = dot(normalize(wn), V);
        outc = vec4(enc(u.glow.w > 1.5 ? vec3(1.0) : f >= 0.0 ? vec3(0.0, 0.2 + 0.6 * f, 0.0) : vec3(0.8, 0.0, 0.0)), 1.0);
        return;
    }
    // ---- the hull
    const vec3 R = reflect(-V, N);
    const float upd = dot(R, u.up.xyz);
    float cov = 0.0;
    if (u.misc.z > 0.5) {
        cov = clamp(texture(sampler2D(tex, smp), uv).a * (255.0 / 128.0), 0.0, 1.0);
        cov = smoothstep(0.30, 0.95, cov) * (1.0 - smoothstep(0.6, 3.0, length(fwidth(uv)) * 128.0));   // soft with distance: no shimmer
    }
    const float el = max(upd, 0.0);
    vec3 sk = mix(u.skyh.rgb, u.skyz.rgb, 1.0 - exp(-3.2 * el));
    const float sd = max(dot(R, u.sun.xyz), 0.0);
    sk += u.sunc.rgb * u.sun.w * (0.35 * pow(sd, 10.0) + 1.6 * pow(sd, 200.0));
    const vec3 cloudc = mix(vec3(0.95, 0.96, 1.0) * (0.22 + 0.78 * u.sunc.w), u.skyh.rgb * 1.25, 0.3);
    sk = mix(sk, cloudc, cov * u.skyh.w * smoothstep(-0.02, 0.25, upd));
    const vec3 gr = mix(u.gnd.rgb, u.skyh.rgb, u.gnd.w * pow(1.0 - clamp(-upd, 0.0, 1.0), 5.0));
    vec3 env = mix(gr, sk, smoothstep(-0.05, 0.07, upd));
    const bool sports = u.misc.w > 2.5;   // B65: the Sports Model: pale satin metal, softer and brighter than the silver
    const bool gold = u.misc.w > 1.5 && !sports;
    const vec3 F0 = gold ? vec3(1.0, 0.60, 0.10) : (sports ? vec3(0.66, 0.72, 0.82) : vec3(0.52, 0.54, 0.59));
    if (gold) env = mix(env, vec3(lum(env)) * vec3(1.0, 0.93, 0.80), 0.55);   // true gold under a blue sky would turn grey: it mirrors the brightness more than the colour
    const float rimk = gold ? u.skyz.w : 1.0;   // B64 SKYO_UFO_RIM (gold only, default 0.25): how much of the grazing-angle Fresnel rise the gold keeps. At 1.0 the rim turns into the mirrored sky and the hull's edge melts into the background (FAULT 38)
    const vec3 F = F0 + (1.0 - F0) * (pow(1.0 - ndv, 5.0) * rimk);
    vec3 col = F * env;
    col = pow(max(col, vec3(0.0)), vec3(sports ? 1.0 + 0.45 * (u.up.w - 1.0) : u.up.w)) * (gold ? 1.45 : (sports ? 1.35 : 1.25));   // contrast (the satin: less of it)
    const float nl = max(dot(N, u.sun.xyz), 0.0);
    col += F0 * ((sports ? 0.30 : 0.07) * (u.sunc.rgb * u.sun.w * nl) + (sports ? 0.12 : 0.05) * u.skyh.rgb);   // the satin takes more diffuse light
    const vec3 H = normalize(V + u.sun.xyz);
    col += u.sunc.rgb * u.sun.w * F * (sports ? 0.30 * pow(max(dot(N, H), 0.0), 70.0) : 0.55 * pow(max(dot(N, H), 0.0), 220.0));
    if (g > 0.0 && u.glow.z > 0.0) {   // the balls' light on the hull and their mirror images
        for (int i = 0; i < 8; ++i) {
            if (i >= nb) break;
            const vec3 Lv = u.ball[i].xyz - wp;
            const float d2 = dot(Lv, Lv);
            const vec3 Ld = Lv * inversesqrt(max(d2, 1e-6));
            const float at = 1.0 / (1.0 + d2 / (u.ball[i].w * u.ball[i].w * 5.0));
            const vec3 lc = mix(kBlue, kWhite, clamp(g * g * 0.5, 0.0, 1.0));
            col += lc * (g * u.glow.z) * at * (0.9 * max(dot(N, Ld), 0.0) + 2.0 * pow(max(dot(R, Ld), 0.0), 40.0));
        }
    }
    outc = vec4(enc(col), 1.0);
}

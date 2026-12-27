// B241 (docs\PLANE.md, SKYO_VR_PLANE_LIGHT): the added light on the player's plane. The same arithmetic as build\b241\src\plane_light.h, which made the test pictures. Own code.
// Included into the plane variants of world.frag / world_sh.frag (build_plane_shaders.py). Needs sky_common.glsl before it.
layout(set = PL_SET, binding = 0, std140) uniform PlaneU {
    vec4 l0, l1, l2, c0, c1, c2, amb, skyAmb, gndAmb, sunCol, up, sunDir, par;
    mat4 sm; vec4 shp; vec4 ctr;   // the plane's own shadow map: mesh -> map; x: strength (0 = none), y: one texel, z: depth bias, w: relief strength
} PL;
layout(set = PL_SET, binding = 1) uniform sampler2DShadow pl_map;
float pl_lum(vec3 a) { return dot(a, vec3(0.3, 0.59, 0.11)); }
// the camera in the vertices' own frame (it can be far from the frame's origin: an orbited view, a VR eye): the point the projection sends to x = y = w = 0
vec3 pl_eye() {
    const mat4 t = transpose(pc.vp);
    const vec3 a = t[0].xyz, b = t[1].xyz, w = t[3].xyz;
    return -(t[0].w * cross(b, w) + t[1].w * cross(w, a) + t[3].w * cross(a, b)) / dot(a, cross(b, w));
}
// 1 = the sun reaches this point of the plane, 0 = another part of the plane is in the way (12 taps on a disc: a soft edge)
float pl_shadow(vec3 mpos, vec3 n) {
    if (PL.shp.x <= 0.0) return 1.0;
    const vec4 p = PL.sm * vec4(mpos + n * 0.05, 1.0);
    const vec2 q = p.xy * 0.5 + 0.5;
    if (q != clamp(q, vec2(0.0), vec2(1.0))) return 1.0;
    float s = 0.0;
    for (int i = 0; i < 12; ++i) {
        const float r = sqrt((float(i) + 0.5) / 12.0) * 4.0, a = float(i) * 2.39996;
        s += texture(pl_map, vec3(q + vec2(cos(a), sin(a)) * r * PL.shp.y, p.z - PL.shp.z));
    }
    return s / 12.0;
}
// B244 looks 2 and 3 (B245: look 2 keeps light paint's colour in full sun: the lit paint has a soft shoulder, highlights and mirror fade on it; look 3 is B244's natural look, for one round of comparison).
// The level and colour stay the game's own (its baked light is light only: the models' vertex colours are one grey, so it follows time of day, night and the hill shadows);
// on top, per pixel with smooth normals: a gradient from the sky (above) to the ground (below), the sun the sky shows, the plane's own shadows, highlights and the sky's mirror.
vec3 plane_form(vec3 c, bool textured, vec3 alb0, vec3 n, vec3 v, vec3 mpos, float tvis) {
    const float s = PL.skyAmb.w, strong = 0.0, night = PL.par.w;
    const bool soft = PL.par.x < 2.5;
    const vec3 game = soft ? c / 255.0 : min(c / 255.0, vec3(1.0));   // unclipped: a channel over 1 would shift the hue; the shoulder below brings it down in one piece
    const vec3 alb = textured ? alb0 : game;
    const vec3 U = PL.up.xyz;
    const float up = 0.5 + 0.5 * dot(n, U);
    float sunny = tvis;
    if (PL.gndAmb.w > 0.5) sunny *= smoothstep(0.55, 0.95, cloud_shade(vec3(dot(skyu.w0.xyz, mpos), dot(skyu.w1.xyz, mpos), dot(skyu.w2.xyz, mpos))));
    if (cave.c1.y > 0.5) sunny *= cave.eye.w;   // B274
    const vec3 sd = night > 0.5 ? PL.l0.xyz : PL.sunDir.xyz;   // at night the game's own light is the moon
    const float moon = PL.up.w;   // B246: > 0 by night with the new moon (l0 is then the moon)
    const float direct = (night > 0.5 ? (moon > 0.0 ? 0.36 * moon : 0.5) : PL.sunDir.w) * sunny;
    const float nl = dot(n, sd);
    const float own = direct > 0.0 ? mix(1.0, pl_shadow(mpos, n), PL.shp.x) : 1.0;
    const float d = smoothstep(-0.10, 0.90, nl) * own;
    const float amb = mix(mix(0.46, 0.28, strong), 1.0, up) * mix(0.64, 0.56, strong) * mix(0.84, 1.0, own);
    float form = mix(0.92 + mix(0.30, 0.42, strong) * (up - 0.6), min(amb + d * mix(0.47, 0.60, strong), mix(0.96, 0.99, strong)), direct);
    const float dim = 1.0 - smoothstep(0.12, 0.42, pl_lum(game));   // evening: the game's own colour is already dark, do not take much more
    form = mix(form, max(form, mix(0.76, 0.68, strong)), dim * (1.0 - d * direct) * (1.0 - night));
    const vec3 skyT = PL.skyAmb.rgb / max(pl_lum(PL.skyAmb.rgb), 0.02), gndT = PL.gndAmb.rgb / max(pl_lum(PL.gndAmb.rgb), 0.02);
    const vec3 shadeT = mix(gndT, skyT, smoothstep(0.2, 0.8, up));
    const float cool = soft ? 1.0 - 0.6 * smoothstep(0.47, 0.62, pl_lum(alb)) : 1.0;   // the sky's blue on light paint reads as a grey film: less of it there
    vec3 o = game * form * mix(vec3(1.0), shadeT, (1.0 - d * direct) * mix(0.30, 0.45, strong) * (1.0 - night) * cool);
    o += alb * shadeT * (0.035 * (1.0 - night) * (1.0 - d * direct) * cool);   // light from the sky and the ground
    o = max(o, alb * shadeT * ((1.0 - night) * mix(0.20, 0.16, strong) * (0.6 + 0.6 * up)) + vec3(0.012));
    const float amax = max(alb.r, max(alb.g, alb.b)), amin = min(alb.r, min(alb.g, alb.b));
    const float vivid = smoothstep(0.55, 0.85, (amax - amin) / max(amax, 0.05)), white = smoothstep(0.65, 0.85, amin);   // strong colours and white may be brighter than the rest
    if (soft) o *= 1.0 - 0.08 * smoothstep(0.45, 0.85, pl_lum(min(game, vec3(1.0)))) * (1.0 - vivid);   // light paint: the game's own sunlit level is close to white already
    o = mix(min(game, soft ? vec3(2.0) : vec3(1.0)), o, PL.par.y * s);
    // how much light the lit paint can still take: all of it on dark paint, little on light matte paint
    const float room = soft ? 1.0 - smoothstep(0.47, 0.62, max(pl_lum(o), pl_lum(alb) - 0.02)) : 1.0;
    const float wide = mix(0.08, 1.0, room), tight = mix(0.12, 1.0, room);
    // highlights. Painted metal and fabric; more on light colourless paint (bare metal)
    const float mx = max(alb.r, max(alb.g, alb.b)), mn = min(alb.r, min(alb.g, alb.b));
    const float metal = (1.0 - smoothstep(0.08, 0.30, (mx - mn) / max(mx, 0.05))) * smoothstep(0.30, 0.65, pl_lum(alb));
    const float shine = PL.par.z * s;
    const float sunSpec = (night > 0.5 && moon > 0.0 ? 0.16 * moon : (1.0 - night) * PL.sunDir.w) * sunny * own * smoothstep(-0.25, 0.15, nl);
    vec3 spec = vec3(0.0);
    if (sunSpec > 0.0) {
        // a chase camera behind the plane never stands in the true mirror direction when the sun is behind it too, so the highlight is placed, not computed exactly:
        // the half vector is kept across the flight line (the streak lies along the fuselage and follows the sun's side), the sun's sideways part moves the sheen over the wing
        vec3 f = PL.ctr.xyz - pl_eye();   // from the camera to the plane, level: the same for every pixel, so the sheen sits on one part of the wing
        f -= U * dot(f, U);
        f = dot(f, f) > 1e-6 ? normalize(f) : vec3(0.0, 0.0, 1.0);
        const vec3 rt = normalize(cross(f, U));
        const float ahead = dot(sd, f);
        const vec3 kd = normalize(U * max(dot(sd, U), 0.3) + rt * (dot(sd, rt) * 0.4) + f * (abs(ahead) * 0.3));
        // the point's own view direction counted three times over: on a flat wing the sheen is then a patch with a middle and edges, not one even glow
        vec3 h = normalize(normalize(pl_eye() - PL.ctr.xyz - (mpos - PL.ctr.xyz) * 3.0) + kd);
        h = normalize(h - f * (dot(h, f) * 0.8));
        const float nh = max(0.0, dot(n, h)), th = max(0.0, dot(n, normalize(v + sd)));
        float sp = pow(nh, mix(30.0, 60.0, metal) * mix(1.0, 1.3, strong)) * mix(0.47, 0.82, strong) * tight + pow(nh, 7.0) * mix(0.06, 0.13, strong) * wide * wide;
        sp *= mix(0.75, 1.0, smoothstep(-0.4, 0.4, ahead));
        sp += pow(th, 120.0) * mix(0.35, 0.60, strong) * (0.4 + 0.6 * metal) * mix(0.25, 1.0, room);   // on a flat wing this term is a sheen too   // small glints: spinner, blades, frames, edges
        const vec3 sc = PL.c0.rgb / max(pl_lum(PL.c0.rgb), 0.05);
        spec = min(sc * (sp * sunSpec * shine), vec3(0.85));
        spec *= mix(vec3(1.0), clamp(o / max(max(o.r, max(o.g, o.b)), 0.05), 0.0, 1.0), 1.0 - room);   // on light paint the highlight takes the paint's hue
    }
    const vec3 r = n * (2.0 * dot(n, v)) - v;
    vec3 env = PL.gndAmb.rgb * 1.3;
    if (PL.gndAmb.w > 0.5) {
        const vec3 rw = vec3(dot(skyu.w0.xyz, r), -dot(skyu.w1.xyz, r), dot(skyu.w2.xyz, r));
        env = mix(sky_colour(rw), env, smoothstep(-0.12, 0.25, -dot(r, U)));
        if (PL.sunCol.w > 0.0) {   // evening: warm on the sunlit side
            vec3 t = sky_colour(vec3(skyu.sun.x, 0.105 * length(skyu.sun.xz), skyu.sun.z));
            t = clamp(t / max(pl_lum(t), 0.02), vec3(0.6), vec3(1.5));
            o *= mix(vec3(1.0), t, 0.55 * s * PL.sunCol.w * smoothstep(0.0, 0.5, nl) * sunny * own);
        }
    }
    if (cave.c1.y > 0.5) env *= cave.eye.w;   // B274: the mirrored sky
    const float g = 1.0 - min(1.0, abs(dot(n, v)));
    const float fr = (0.02 + 0.98 * g * g * g) * mix(0.20, 0.32, metal) * mix(1.0, 1.6, strong);
    const vec3 refl = env * min(fr * shine * mix(0.35, 1.0, tvis), 0.6) * wide;
    // dark paint: added as light (screen), the paint does not dim it, it cannot clip; light paint: added in the paint's own proportions, so no grey-white film
    o += mix(soft ? min(o, vec3(1.0)) * 0.35 : vec3(1.0) - min(o, vec3(1.0)), vec3(1.0) - min(o, vec3(1.0)), room) * min(spec + refl, vec3(0.9));   // added as light (screen): the paint does not dim it, and it cannot clip
    if (soft) {   // the soft shoulder, on the brightest channel, so hue and saturation stay: nothing but white paint goes over 0.86
        const float cap = mix(0.87, 0.94, max(white, vivid)), knee = 0.68;
        o = mix(o, vec3(pl_lum(o)), 0.35 * white);   // white paint under the game's tinted light stays white
        const float m = max(o.r, max(o.g, o.b));
        if (m > knee) o *= (knee + (cap - knee) * (1.0 - exp(-(m - knee) / (cap - knee)))) / m;
    }
    return clamp(o, 0.0, 1.0) * 255.0;
}
// c: the game's finished colour 0..255; alb0: the paint itself (textured: texture x 178/128), used when textured; vn: the rebuilt normal; mpos: mesh frame
vec3 plane_apply(vec3 c, bool textured, vec3 alb0, vec3 vn, vec3 mpos, float tvis, vec3 flash) {
    if (PL.skyAmb.w <= 0.0 || PL.par.x < 1.5) return c;   // look 1: the game's own light
    const vec3 eye = pl_eye();
    const vec3 v = normalize(eye - mpos);
    const vec3 px = dFdx(mpos), py = dFdy(mpos);
    vec3 g = cross(px, py);
    g = dot(g, g) > 1e-20 ? normalize(g) : PL.up.xyz;
    if (dot(g, v) < 0.0) g = -g;
    vec3 n = dot(vn, vn) > 0.01 ? normalize(vn) : g;
    if (dot(n, g) < 0.0) n = -n;
    // weak relief from the paint: its panel lines and rivets taken as shallow grooves
    const float H = (textured ? pl_lum(alb0) : 0.0) * 0.018 * PL.shp.w, hx = clamp(dFdx(H), -0.006, 0.006), hy = clamp(dFdy(H), -0.006, 0.006);
    const vec3 r1 = cross(py, n), r2 = cross(n, px);
    const float det = dot(px, r1);
    if (abs(det) > 1e-12) n = normalize(abs(det) * n - sign(det) * (hx * r1 + hy * r2));
    return plane_form(c, textured, alb0, n, v, mpos, tvis);
}

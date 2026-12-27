// Sun shadows of the land (docs\SHADOWS.md, Gate B). Included by far_sh.frag (SH_SET 3), world_sh.frag (SH_SET 2) and sea_sh.frag (SH_SET 1).
// Three cached, world-fixed orthographic sun-depth maps of the land (near 20 km, middle 80 km, whole world); every position here is relative to the game's eye (game axes, y down),
// the same for both eyes. The parameters are written once per frame by the renderer (vr_shadow.inc).
layout(set = SH_SET, binding = 0, std140) uniform ShU {
    vec4 rx[3];    // per map: ndc.x = dot(rx.xyz, rel) + rx.w
    vec4 ry[3];
    vec4 rz[3];    // depth 0..1 (0 = nearest the sun); |rz.xyz| = 1 / depth range in metres
    vec4 tx[3];    // x: texel width u (m), y: texel height v (m), z: 1 / size, w: receiver bias (m)
    vec4 ax;       // xyz: the light frame's u axis in game axes (unit)
    vec4 ay;       // xyz: its v axis
    vec4 sun;      // xyz: direction to the sun (unit, game axes, y down: up is negative y), w: sin(elevation)
    vec4 p0;       // x: strength (after the sun's height fade), y: strength under a roof (same fade), z: filter spacing in texels, w: receiver offset factor (texels)
    vec4 p1;       // blend zone edges z0 z1 (near -> next) and z2 z3 (middle -> world), metres from the maps' centre
    vec4 p2;       // xyz: the maps' centre relative to the eye; w: debug view (0 off, 1 maps tinted, 2 shadow factor, 3 roof)
    vec4 p3;       // x: map mask (1 near, 2 middle, 4 world), y: roof rise lo (m), z: roof rise hi (m), w: the eye's world y
    vec4 m0;       // columns of mesh -> eye-relative world (xyz), for the game's own prims
    vec4 m1;
    vec4 m2;
    vec4 ld0;      // the game's three light directions (game axes)
    vec4 ld1;
    vec4 ld2;
    vec4 lc0;      // their colours (rgb), ambient in lam
    vec4 lc1;
    vec4 lc2;
    vec4 lam;
    vec4 p4;       // x: share of the sun in the light of a horizontal surface (sea body), y: 1 = the strength from the blocked taps of the disc (SKYO_VR_SHADOW_EDGE), z: 1 = light per pixel, w: edge band (B57, SKYO_VR_SHADOW_EDGE_BAND)
    vec4 lt0;      // B58 lightning: x, y: the strike's x and z relative to the eye (m), z: the bolt's top y, w: its bottom y (absolute game y, down positive)
    vec4 lt1;      // x: intensity 0..1 (0 = no light), y: falloff radius (m), z: gain, w: 1 = vertical bolt (a line), 2 = horizontal (a point at the top)
    vec4 pl0;      // B63 (docs\UFO_LOOK.md): the UFO's propulsion pool: xyz: the UFO relative to the eye (game axes, y down)
    vec4 pl1;      // x: strength (0 = none), y: radius at the UFO (m), z: height (m) at which the pool is gone, w: unused
    vec4 ox;       // B229 (SKYO_VR_OBJSHADOW): the object map, as rx / ry / rz
    vec4 oy;
    vec4 oz;
    vec4 op;       // x, y: the fade out starts / ends at this distance from the eye (m), z: strength (0 = no object map), w: receiver bias (m)
    vec4 ot;       // x: texel width (m), y: texel height (m), z: 1 / size, w: receiver offset factor (texels)
    vec4 mx;       // B230: the map of the turning parts (windmill blades, waterwheels), as ox / oy / oz / op / ot
    vec4 my;
    vec4 mz;
    vec4 mp;
    vec4 mt;
    vec4 ct;       // B230 contact darkening: x: strength (0 = none), y, z: the eye's world x and z
    vec4 ct2;      // x, y: its fade out starts / ends at this distance from the eye (m)
} SH;
layout(set = SH_SET, binding = 1) uniform texture2D shm0;
layout(set = SH_SET, binding = 2) uniform texture2D shm1;
layout(set = SH_SET, binding = 3) uniform texture2D shm2;
layout(set = SH_SET, binding = 4) uniform samplerShadow shcmp;
layout(set = SH_SET, binding = 5) uniform sampler shraw;
layout(set = SH_SET, binding = 6) uniform texture2D shmo;   // B229: the sun depth map of the placed objects
layout(set = SH_SET, binding = 7) uniform texture2D shmm;   // B230: the sun depth map of the turning parts

vec3 sh_ndc(int k, vec3 rel) {
    const vec4 r = vec4(rel, 1.0);
    return vec3(dot(SH.rx[k], r), dot(SH.ry[k], r), dot(SH.rz[k], r));
}
// receiver bias: the receiver is moved towards the sun along the light ray by the depth a plane like its own changes over factor texels of the map (slope scaled), plus a few metres.
// (A move along the normal by the same length gave only sin(elevation) of it in depth: at 9 degrees the open ground shadowed itself.)
#define SH_STRETCH_MAX 5.0
#define SH_RADIUS 1.6
float sh_bias(int k, vec3 n) {
    const float slope = (abs(dot(n, SH.ax.xyz)) * SH.tx[k].x + abs(dot(n, SH.ay.xyz)) * SH.tx[k].y) / max(dot(n, SH.sun.xyz), 0.05);
    return SH.p0.w * slope + SH.tx[k].w;
}
float sh_cmp(int k, vec3 uvz) {
    if (k == 0) return texture(sampler2DShadow(shm0, shcmp), uvz);
    if (k == 1) return texture(sampler2DShadow(shm1, shcmp), uvz);
    return texture(sampler2DShadow(shm2, shcmp), uvz);
}
float sh_raw(int k, vec2 uv) {
    if (k == 0) return textureLod(sampler2D(shm0, shraw), uv, 0.0).r;
    if (k == 1) return textureLod(sampler2D(shm1, shraw), uv, 0.0).r;
    return textureLod(sampler2D(shm2, shraw), uv, 0.0).r;
}
// lit share of map k at rel, the receiver moved towards the sun by the slope bias. 16 taps of the bilinear compare on a Vogel disc that is stretched along the light frame's v axis
// by 1 / (n . sun) (clamped): at a low sun one map texel covers many metres of ground along that axis, which gave a saw-tooth edge. The disc is turned smoothly by the map position,
// so the pattern is fixed to the world (the same for both eyes, no swimming).
float sh_lit_map(int k, vec3 rel, vec3 n) {
    const float off = sh_bias(k, n);
    vec3 q = sh_ndc(k, rel + SH.sun.xyz * off);
    q.z = min(q.z, 1.0);
    const vec2 uv = q.xy * 0.5 + 0.5;
    const float stretch = clamp(1.0 / max(dot(n, SH.sun.xyz), 0.001), 1.0, SH_STRETCH_MAX);
    const vec2 t = vec2(SH.tx[k].z) * SH.p0.z * vec2(1.0, stretch) * SH_RADIUS;
    const vec2 tex = uv / SH.tx[k].z;   // map texels
    const float rot = 6.2831853 * fract(dot(tex, vec2(0.137, 0.211)));   // the turn of the disc changes smoothly with the map position (a whole turn is the same pattern): no tiles
    // receiver-plane depth: a tap moved across the map by (du, dv) metres lands on the receiver's plane, whose depth changes by (n.u du + n.v dv) / (n.w range)
    const float rng = 1.0 / length(SH.rz[k].xyz);
    const float nw = max(dot(n, SH.sun.xyz), 0.05);
    const vec2 gz = vec2(dot(n, SH.ax.xyz), dot(n, SH.ay.xyz)) * (SH.tx[k].xy * (1.0 / SH.tx[k].z)) / (nw * rng);
    float a = 0.0;
    for (int i = 0; i < 16; ++i) {
        const float r = sqrt((float(i) + 0.5) * (1.0 / 16.0)), ang = float(i) * 2.399963 + rot;
        const vec2 o = vec2(cos(ang), sin(ang)) * r * t;
        a += sh_cmp(k, vec3(uv + o, q.z + dot(gz, o)));
    }
    return a * (1.0 / 16.0);
}
// blocker's height above the receiver along the vertical (m) from the nearest raw depth of map k: small = a roof or an overhang, large = a far mountain
float sh_rise(int k, vec3 rel, vec3 n) {
    const float off = sh_bias(k, n);
    vec3 q = sh_ndc(k, rel + SH.sun.xyz * off);
    q.z = min(q.z, 1.0);
    const float d = sh_raw(k, q.xy * 0.5 + 0.5);
    return max(q.z - d, 0.0) / length(SH.rz[k].xyz) * SH.sun.w;
}
// I57 (SKYO_VR_SHADOW_EDGE=1): the strength from the mean over the taps of sh_lit_map's disc that are blocked, each with its own blocker height. sh_rise reads ONE nearest texel: outside the outline of a far mountain
// it finds no blocker (rise 0 = "roof", the weaker strength) while the disc still sees the mountain, so the strength jumped along the texel outline in the middle of the soft edge: the saw-teeth.
float sh_strength_disc(int k, vec3 rel, vec3 n) {
    vec3 q = sh_ndc(k, rel + SH.sun.xyz * sh_bias(k, n));
    q.z = min(q.z, 1.0);
    const vec2 uv = q.xy * 0.5 + 0.5;
    const float nw = max(dot(n, SH.sun.xyz), 0.05), rng = 1.0 / length(SH.rz[k].xyz);
    const float stretch = clamp(1.0 / max(dot(n, SH.sun.xyz), 0.001), 1.0, SH_STRETCH_MAX);
    const vec2 t = vec2(SH.tx[k].z) * SH.p0.z * vec2(1.0, stretch) * SH_RADIUS;
    const float rot = 6.2831853 * fract(dot(uv / SH.tx[k].z, vec2(0.137, 0.211)));
    const vec2 gz = vec2(dot(n, SH.ax.xyz), dot(n, SH.ay.xyz)) * (SH.tx[k].xy * (1.0 / SH.tx[k].z)) / (nw * rng);
    float a = 0.0, w = 0.0;
    for (int i = 0; i < 16; ++i) {
        const float r = sqrt((float(i) + 0.5) * (1.0 / 16.0)), ang = float(i) * 2.399963 + rot;
        const vec2 o = vec2(cos(ang), sin(ang)) * r * t;
        const float dz = q.z + dot(gz, o) - sh_raw(k, uv + o);
        if (dz > 0.0) { a += smoothstep(SH.p3.y, SH.p3.z, dz * rng * SH.sun.w); w += 1.0; }
    }
    return mix(SH.p0.y, SH.p0.x, w > 0.0 ? a / w : 1.0);
}
// B229 (docs\SCENERY_LOOK.md): lit share from the object map (1 = no object in the way). Five probe taps first: most points are wholly lit or wholly shadowed.
float sh_obj_cmp(vec2 uv, float z) { return textureLod(sampler2DShadow(shmo, shcmp), vec3(uv, z), 0.0); }
float sh_obj_lit(vec3 rel, vec3 n) {
    if (SH.op.z <= 0.0) return 1.0;
    const float fade = 1.0 - smoothstep(SH.op.x, SH.op.y, length(rel.xz));
    if (fade <= 0.0) return 1.0;
    const float nw = max(dot(n, SH.sun.xyz), 0.05);
    const float off = SH.ot.w * (abs(dot(n, SH.ax.xyz)) * SH.ot.x + abs(dot(n, SH.ay.xyz)) * SH.ot.y) / max(nw, 0.15) + SH.op.w;
    const vec4 r = vec4(rel + SH.sun.xyz * off, 1.0);
    vec3 q = vec3(dot(SH.ox, r), dot(SH.oy, r), dot(SH.oz, r));
    if (max(abs(q.x), abs(q.y)) >= 1.0) return 1.0;
    q.z = min(q.z, 1.0);
    const vec2 uv = q.xy * 0.5 + 0.5;
    const vec2 t = vec2(SH.ot.z) * SH.p0.z * 1.5;
    const float rng = 1.0 / length(SH.oz.xyz);
    const vec2 gz = vec2(dot(n, SH.ax.xyz), dot(n, SH.ay.xyz)) * (SH.ot.xy * (1.0 / SH.ot.z)) / (nw * rng);
    float a = sh_obj_cmp(uv, q.z);
    for (int i = 0; i < 4; ++i) {
        const vec2 o = vec2((i & 1) != 0 ? 0.75 : -0.75, (i & 2) != 0 ? 0.75 : -0.75) * t;
        a += sh_obj_cmp(uv + o, q.z + dot(gz, o));
    }
    a *= 0.2;
    if (a > 0.001 && a < 0.999) {
        float b = 0.0;
        for (int i = 0; i < 12; ++i) {
            const float rr = sqrt((float(i) + 0.5) * (1.0 / 12.0)), ang = float(i) * 2.399963;
            const vec2 o = vec2(cos(ang), sin(ang)) * rr * t;
            b += sh_obj_cmp(uv + o, q.z + dot(gz, o));
        }
        a = b * (1.0 / 12.0);
    }
    return mix(1.0, a, fade);
}
// B230: the same for the turning parts, from their own small map (redrawn as they turn)
float sh_mov_lit(vec3 rel, vec3 n) {
    if (SH.mp.z <= 0.0) return 1.0;
    const float fade = 1.0 - smoothstep(SH.op.x, SH.op.y, length(rel.xz));
    if (fade <= 0.0) return 1.0;
    const float nw = max(dot(n, SH.sun.xyz), 0.05);
    const float off = SH.ot.w * (abs(dot(n, SH.ax.xyz)) * SH.mt.x + abs(dot(n, SH.ay.xyz)) * SH.mt.y) / max(nw, 0.15) + SH.mp.w;
    const vec4 r = vec4(rel + SH.sun.xyz * off, 1.0);
    vec3 q = vec3(dot(SH.mx, r), dot(SH.my, r), dot(SH.mz, r));
    if (max(abs(q.x), abs(q.y)) >= 1.0) return 1.0;
    q.z = min(q.z, 1.0);
    const vec2 uv = q.xy * 0.5 + 0.5;
    const vec2 t = vec2(SH.mt.z) * SH.p0.z * max(1.0, 0.7 / max(SH.mt.x, 0.01));   // at least about 0.7 m of softness
    float a = textureLod(sampler2DShadow(shmm, shcmp), vec3(uv, q.z), 0.0);
    for (int i = 0; i < 8; ++i) {
        const float rr = sqrt((float(i) + 0.5) * (1.0 / 8.0)), ang = float(i) * 2.399963;
        a += textureLod(sampler2DShadow(shmm, shcmp), vec3(uv + vec2(cos(ang), sin(ang)) * rr * t, q.z), 0.0);
    }
    return mix(1.0, a * (1.0 / 9.0), fade);
}
// lit fraction (1 = full sun) over the three maps with the blend zones; kk = the strength to apply (roof strength where the blocker is close above); dbg = tint for the debug views
void sh_eval(vec3 rel, vec3 nsun, out float lit, out float kk, out vec3 dbg) {
    const int mask = int(SH.p3.x + 0.5);
    const float r = length(rel.xz - SH.p2.xz);
    const float wn = (mask & 1) != 0 ? 1.0 - smoothstep(SH.p1.x, SH.p1.y, r) : 0.0;
    const float ww = (mask & 4) != 0 ? smoothstep(SH.p1.z, SH.p1.w, r) : 0.0;
    const float wm = (mask & 2) != 0 ? max(0.0, 1.0 - wn - ww) : 0.0;
    float acc = 0.0, wsum = 0.0;
    if (wn > 0.0) { acc += wn * sh_lit_map(0, rel, nsun); wsum += wn; }
    if (wm > 0.0) { acc += wm * sh_lit_map(1, rel, nsun); wsum += wm; }
    if (ww > 0.0) { acc += ww * sh_lit_map(2, rel, nsun); wsum += ww; }
    lit = acc + (1.0 - min(wsum, 1.0));
    kk = SH.p0.x;
    if (lit < 0.999) {
        const int kp = wn >= 0.5 ? 0 : (ww >= 0.5 ? 2 : 1);
        // B57: the average over the blocked taps (16 more raw reads) only where the filter says partly shadowed; fully shadowed (lit = 0) keeps the single lookup. In between the two are blended
        // by smoothstep(0, band, lit), so no jump where the cases meet. band <= 0: the disc everywhere (the I57 way).
        const float wd = SH.p4.y > 0.5 ? (SH.p4.w > 0.0 ? smoothstep(0.0, SH.p4.w, lit) : 1.0) : 0.0;
        float ks = 0.0, kd = 0.0;
        if (wd < 1.0) {
            const float rise = sh_rise(kp, rel, nsun);
            ks = mix(SH.p0.y, SH.p0.x, smoothstep(SH.p3.y, SH.p3.z, rise));
        }
        if (wd > 0.0) kd = sh_strength_disc(kp, rel, nsun);
        kk = mix(ks, kd, wd);
    }
    dbg = vec3(wn, wm, ww);
    // B229: the objects' shadows: their own map, always at full strength (no roof rule); the darker of the two wins
    if (SH.op.z > 0.0 && kk * (1.0 - lit) < SH.op.z) {
        const float lo = min(sh_obj_lit(rel, nsun), sh_mov_lit(rel, nsun));
        if (SH.op.z * (1.0 - lo) > kk * (1.0 - lit)) { kk = SH.op.z; lit = lo; }
    }
}
// the debug views: 1 = the maps tinted (near red, middle green, world blue, none = grey), 2 = the shadow factor alone (white = sun, black = shadow), 3 = the strength used (red = roof strength)
vec3 sh_debug(vec3 c, float lit, float kk, vec3 w) {
    const int m = int(SH.p2.w + 0.5);
    if (m == 1) return mix(c, vec3(w.x, w.y, w.z) * 255.0 + (1.0 - min(w.x + w.y + w.z, 1.0)) * vec3(120.0), 0.4);
    if (m == 2) return vec3(255.0 * (1.0 - kk * (1.0 - lit) / max(SH.p0.x, 0.01)));
    if (m == 3) return mix(c, vec3(255.0, 0.0, 0.0) * (1.0 - clamp(kk / max(SH.p0.x, 0.01), 0.0, 1.0)) + vec3(0.0, 255.0, 0.0) * clamp(kk / max(SH.p0.x, 0.01), 0.0, 1.0), 0.5);
    return c;
}
// a flat facet normal from the screen derivatives of the eye-relative position, turned towards the sun
#ifndef SH_NO_DERIV
vec3 sh_facet_sun(vec3 rel) {
    vec3 n = cross(dFdx(rel), dFdy(rel));
    const float l = length(n);
    n = l > 1e-12 ? n / l : vec3(0.0, -1.0, 0.0);
    return dot(n, SH.sun.xyz) < 0.0 ? -n : n;
}
#endif

// B58 (docs\LIGHTNING.md): the light of the lightning at an eye-relative point: the bolt's colour (80, 100, 200) / 255 times intensity, gain and a fall-off with the distance to the bolt (vertical: the nearest point of the line)
vec3 pool_light(vec3 rel) {   // B63: the blue light of the UFO's balls on what lies under it: gone by pl1.z metres of height, wider the higher it is
    if (SH.pl1.x <= 0.0) return vec3(0.0);
    const vec3 d = rel - SH.pl0.xyz;   // y down: d.y > 0 = this point is below the UFO
    const float h = d.y;
    const float fh = smoothstep(0.5, 2.5, h) * (1.0 - smoothstep(0.35 * SH.pl1.z, SH.pl1.z, h));
    const float q = length(d.xz) / (SH.pl1.y + 0.45 * max(h, 0.0));
    return vec3(0.16, 0.42, 1.0) * (SH.pl1.x * fh * (1.0 - smoothstep(1.0, 2.2, q)) / (1.0 + 2.0 * q * q));
}
vec3 lt_light(vec3 rel) {
    vec3 pool = pool_light(rel);
    if (SH.lt1.x <= 0.0) return pool;
    const float ay = rel.y + SH.p3.w;
    const float qy = SH.lt1.w < 1.5 ? clamp(ay, SH.lt0.z, SH.lt0.w) : SH.lt0.z;
    const vec3 d = vec3(rel.x - SH.lt0.x, ay - qy, rel.z - SH.lt0.y);
    const float q = length(d) / SH.lt1.y;
    return pool + vec3(0.3137, 0.3922, 0.7843) * (SH.lt1.x * SH.lt1.z / (1.0 + q * q));
}

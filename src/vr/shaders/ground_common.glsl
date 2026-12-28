// B240 ground up close (docs\GROUND.md): the maths, written so that glslc and a C++ compiler (cxx_glsl.h) both take it: only .x .y .z, no in/out.
// The includer first defines:
//   vec3 gr_tex(vec2 uv, vec2 dx, vec2 dy);            the land texture, 0..255, filtered with these gradients
//   vec3 gr_mean();                                    its mean colour, 0..255 (the smallest mip)
//   vec3 gr_det(int layer, vec2 uv, vec2 dx, vec2 dy); a layer of the generated detail pictures, 0..1: x = tone, y, z = slope
//   vec3 gr_org(int layer, int big);                   where gr_detail's w starts, in tiles of that layer and size, fraction only (0 when w is the world position): the game passes eye-relative w, so that far from the map's corner the detail keeps its precision
// World positions are game-world metres, y DOWN. kind: 0 none (man-made, unknown), 1 grass, 2 rock, 3 sand / earth, 4 snow, 5 wood.
#define GR_CELL 47.0

uint gr_hash(int a, int b, int s) {
    uint h = uint(a) * 374761393u + uint(b) * 668265263u + uint(s) * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
float gr_rand(int a, int b, int s) { return float(gr_hash(a, b, s) & 0xffffffu) / 16777216.0; }
// value noise, -1..1
float gr_noise(float x, float y, int s) {
    float ix = floor(x), iy = floor(y), fx = x - ix, fy = y - iy;
    int a = int(ix), b = int(iy);
    float ux = fx * fx * (3.0 - 2.0 * fx), uy = fy * fy * (3.0 - 2.0 * fy);
    return 2.0 * mix(mix(gr_rand(a, b, s), gr_rand(a + 1, b, s), ux), mix(gr_rand(a, b + 1, s), gr_rand(a + 1, b + 1, s), ux), uy) - 1.0;
}
// two coordinates that change on level ground AND on walls
vec2 gr_flat(vec3 w) { return vec2(w.x + 0.62 * w.y, w.z + 0.78 * w.y); }

// 1. the repeat: three copies of the texture at irregular offsets (a triangle grid fixed to the world), blended so that mean and contrast stay
vec3 gr_vary(vec3 w, vec2 uv, vec2 dx, vec2 dy) {
    vec2 q = gr_flat(w);
    float qx = q.x / GR_CELL, qy = q.y / GR_CELL;
    float sx = qx - 0.57735027 * qy, sy = 1.15470054 * qy;
    float bx = floor(sx), by = floor(sy), fx = sx - bx, fy = sy - by;
    int i = int(bx), j = int(by);
    int ax, ay, cx, cy, ex, ey;
    float wa, wc, we;
    if (fx + fy < 1.0) { ax = i; ay = j; cx = i + 1; cy = j; ex = i; ey = j + 1; wa = 1.0 - fx - fy; wc = fx; we = fy; }
    else { ax = i + 1; ay = j + 1; cx = i; cy = j + 1; ex = i + 1; ey = j; wa = fx + fy - 1.0; wc = 1.0 - fx; we = 1.0 - fy; }
    wa = wa * wa * wa * wa; wc = wc * wc * wc * wc; we = we * we * we * we;
    float s = wa + wc + we;
    wa = wa / s; wc = wc / s; we = we / s;
    vec3 m = gr_mean();
    vec3 acc = vec3(0.0, 0.0, 0.0);
    if (wa > 0.01) acc = acc + (gr_tex(uv + vec2(gr_rand(ax, ay, 1), gr_rand(ax, ay, 2)), dx, dy) - m) * wa;
    if (wc > 0.01) acc = acc + (gr_tex(uv + vec2(gr_rand(cx, cy, 1), gr_rand(cx, cy, 2)), dx, dy) - m) * wc;
    if (we > 0.01) acc = acc + (gr_tex(uv + vec2(gr_rand(ex, ey, 1), gr_rand(ex, ey, 2)), dx, dy) - m) * we;
    return clamp(m + acc / sqrt(wa * wa + wc * wc + we * we), vec3(0.0, 0.0, 0.0), vec3(255.0, 255.0, 255.0));
}
// 1b. soft large patches: nearly only brightness; a very slight move to yellow-green or to brown, never to blue (blue only ever goes down)
vec3 gr_large(vec3 w, int kind, float strength) {
    if (kind == 0 || strength <= 0.0) return vec3(1.0, 1.0, 1.0);
    vec2 q = gr_flat(w);
    float a = gr_noise(q.x / 1270.0, q.y / 1270.0, 11), b = gr_noise(q.x / 340.0 + 0.37 * a, q.y / 340.0, 12), c = gr_noise(q.x / 97.0, q.y / 97.0 + 0.5 * b, 13);
    float t = gr_noise(q.x / 610.0, q.y / 610.0 - 0.4 * a, 14);
    float k = strength * (kind == 4 ? 0.3 : 1.0);
    float l = 1.0 + k * (0.035 * a + 0.055 * b + 0.045 * c);
    float brown = k * 0.018 * max(t, 0.0), olive = k * 0.018 * max(-t, 0.0);
    return vec3(l * (1.0 + 0.4 * olive + 0.5 * brown), l * (1.0 + 0.6 * olive), l * (1.0 - olive - brown));
}
// how much grass is at this texel (mixed textures): 0 bare .. 1 green
float gr_green(vec3 t) { return smoothstep(0.98, 1.08, t.y / max(max(t.x, t.z), 1.0)); }

// one detail layer on the three planes: returns (tone, gradient x, y, z) with the gradient in world axes
vec4 gr_layer(int layer, float tile, vec3 w, vec3 o, vec3 dpx, vec3 dpy, vec3 pw) {
    vec4 r = vec4(0.0, 0.0, 0.0, 0.0);
    float k = 1.0 / tile;
    if (pw.y > 0.02) {   // level ground
        vec3 s = gr_det(layer, vec2(w.x * k + o.x, w.z * k + o.z), vec2(dpx.x * k, dpx.z * k), vec2(dpy.x * k, dpy.z * k));
        r = r + vec4(s.x * 2.0 - 1.0, s.y * 2.0 - 1.0, 0.0, s.z * 2.0 - 1.0) * pw.y;
    }
    if (pw.x > 0.02) {   // a wall facing x
        vec3 s = gr_det(layer, vec2(w.z * k + o.z, w.y * k + o.y), vec2(dpx.z * k, dpx.y * k), vec2(dpy.z * k, dpy.y * k));
        r = r + vec4(s.x * 2.0 - 1.0, 0.0, s.z * 2.0 - 1.0, s.y * 2.0 - 1.0) * pw.x;
    }
    if (pw.z > 0.02) {   // a wall facing z
        vec3 s = gr_det(layer, vec2(w.x * k + o.x, w.y * k + o.y), vec2(dpx.x * k, dpx.y * k), vec2(dpy.x * k, dpy.y * k));
        r = r + vec4(s.x * 2.0 - 1.0, s.y * 2.0 - 1.0, s.z * 2.0 - 1.0, 0.0) * pw.z;
    }
    return r;
}
// 2. fine detail: a multiplier for the colour. tex: the texel (decides grass or rock on mixed ground); n: face normal; sun: to the sun (both world axes, y down)
float gr_detail(vec3 w, vec3 dpx, vec3 dpy, vec3 n, vec3 sun, float dist, int kind, vec3 tex, float strength, float lightk) {
    if (kind == 0 || kind == 4 || strength <= 0.0) return 1.0;   // snow: left as it is
    float fade = 1.0 - smoothstep(250.0, 1100.0, dist);
    if (fade <= 0.0) return 1.0;
    float grass = (kind == 1 || kind == 2 || kind == 5) ? gr_green(tex) : 0.0;
    vec3 pw = vec3(n.x * n.x, n.y * n.y, n.z * n.z);
    pw = vec3(pw.x * pw.x, pw.y * pw.y, pw.z * pw.z);
    pw = pw / max(pw.x + pw.y + pw.z, 0.0001);
    float nl = max(dot(n, sun), 0.35);
    float tone = 0.0, lit = 0.0;
    int layer0 = kind == 3 ? 2 : 1;
    // grass (layer 0) and the other ground (rock 1, sand 2) by the greenness of the texel
    for (int pass = 0; pass < 2; ++pass) {
        float share = pass == 0 ? grass : 1.0 - grass;
        if (share <= 0.02) continue;
        int layer = pass == 0 ? 0 : layer0;
        float tile = layer == 0 ? 4.5 : (layer == 1 ? 17.0 : 4.0);
        float at = layer == 0 ? 0.45 : (layer == 1 ? 0.25 : 0.32);   // tone
        float ab = layer == 0 ? 0.42 : (layer == 1 ? 0.32 : 0.40);    // bumps lit by the sun
        vec4 a = gr_layer(layer, tile, w, gr_org(layer, 0), dpx, dpy, pw);
        // the same picture much larger and turned a little, so that no repeat of the small one is left
        vec3 wb = vec3(0.8 * w.x - 0.6 * w.z, w.y, 0.6 * w.x + 0.8 * w.z);
        vec3 bx = vec3(0.8 * dpx.x - 0.6 * dpx.z, dpx.y, 0.6 * dpx.x + 0.8 * dpx.z), by = vec3(0.8 * dpy.x - 0.6 * dpy.z, dpy.y, 0.6 * dpy.x + 0.8 * dpy.z);
        vec4 b = gr_layer(layer, tile * (layer == 0 ? 7.3 : 5.3), wb, gr_org(layer, 1), bx, by, pw);
        float tn = a.x + 0.65 * b.x;
        vec3 g = vec3(a.y + 0.65 * (0.8 * b.y + 0.6 * b.w), a.z + 0.65 * b.z, a.w + 0.65 * (-0.6 * b.y + 0.8 * b.w));
        float gn = dot(g, n);
        float l = -(dot(g, sun) - gn * dot(n, sun)) / nl;
        float tl = at * tn, ll = ab * lightk * l;
        if (layer == 1 && tl + ll > 0.0) { tl *= 0.6; ll *= 0.6; }   // rock: softer bright edges, the texture's own brown stays
        tone += share * tl;
        lit += share * ll;
    }
    return 1.0 + fade * strength * clamp(tone + lit, -0.6, 0.6);
}
// 3. valleys darker, ridges lighter. v: the stored value (factor - 1); up: height of the point, top: the map's surface height (both metres up)
float gr_valley(float v, float up, float top, float strength) {
    float under = smoothstep(18.0, 40.0, top - up);   // in a cave or under an overhang the map says nothing
    return 1.0 + strength * v * (1.0 - under);
}

// ---- B277 cliffs (docs\CLIFFS.md). Same rules as above: no swizzles, so that the offline renderer compiles it too.
#define GR_STRIP 43.0
// G1: a strip picture (cliff face, bank) in shifted copies, ONLY along the picture axis that lies level on the wall (axis 1 = u, 2 = v), so that rock bands and edges keep their height.
// The copies change over a triangle grid in x, z (not y): the change-over runs up the wall like a crack does. Sharp weights: nearly everywhere ONE copy, so painted cracks stay sharp.
// The picture's own ends stay as they are (k = 0 at a whole u or v): there the game joins it to OTHER pictures, and a shifted copy would leave a hard step.
vec3 gr_strip(vec3 w, vec2 uv, vec2 dx, vec2 dy, int axis) {
    float t = axis == 1 ? uv.x : uv.y, e = t - floor(t + 0.5);
    e = (e < 0.0 ? -e : e) + 0.04 * gr_noise(w.y / 23.0, (w.x + w.z) / 41.0, 46);
    float k = smoothstep(0.07, 0.12, e);
    if (k <= 0.0) return gr_tex(uv, dx, dy);
    float qx = (w.x + 9.0 * gr_noise(w.z / 31.0, w.y / 67.0, 41)) / GR_STRIP, qy = (w.z + 9.0 * gr_noise(w.x / 31.0, w.y / 67.0, 42)) / GR_STRIP;
    float sx = qx - 0.57735027 * qy, sy = 1.15470054 * qy;
    float bx = floor(sx), by = floor(sy), fx = sx - bx, fy = sy - by;
    int i = int(bx), j = int(by), ax, ay, cx, cy, ex, ey;
    float wa, wc, we;
    if (fx + fy < 1.0) { ax = i; ay = j; cx = i + 1; cy = j; ex = i; ey = j + 1; wa = 1.0 - fx - fy; wc = fx; we = fy; }
    else { ax = i + 1; ay = j + 1; cx = i; cy = j + 1; ex = i + 1; ey = j; wa = fx + fy - 1.0; wc = 1.0 - fx; we = 1.0 - fy; }
    wa = wa * wa; wc = wc * wc; we = we * we; wa = wa * wa; wc = wc * wc; we = we * we; wa = wa * wa; wc = wc * wc; we = we * we; wa = wa * wa; wc = wc * wc; we = we * we;
    float s = wa + wc + we;
    wa = wa / s; wc = wc / s; we = we / s;
    float u = axis == 1 ? 1.0 : 0.0, v = axis == 2 ? 1.0 : 0.0, r;
    vec3 acc = vec3(0.0, 0.0, 0.0);
    if (wa > 0.01) { r = gr_rand(ax, ay, 5); acc = acc + gr_tex(uv + vec2(r * u, r * v), dx, dy) * wa; }
    if (wc > 0.01) { r = gr_rand(cx, cy, 5); acc = acc + gr_tex(uv + vec2(r * u, r * v), dx, dy) * wc; }
    if (we > 0.01) { r = gr_rand(ex, ey, 5); acc = acc + gr_tex(uv + vec2(r * u, r * v), dx, dy) * we; }
    acc = acc / (wa * float(wa > 0.01) + wc * float(wc > 0.01) + we * float(we > 0.01));
    if (k < 1.0) acc = gr_tex(uv, dx, dy) * (1.0 - k) + acc * k;
    return acc;
}

// G2: our own rock shape, two stored pictures (detail layers 3 and 4; x = hollow / ledge tone, y, z = slope along u and v, half scale), laid on the two upright planes.
#define GR_CLIFF_BIG 163.0
#define GR_CLIFF_SMALL 23.0
// how much of a wall this face is: 0 on level and gentle ground
float gr_wall(vec3 n) { return 1.0 - smoothstep(0.38, 0.60, n.y < 0.0 ? -n.y : n.y); }   // full from 68 deg, gone below 53: scree is not a cliff
// one layer on the two upright planes: (tone, gradient x, y, z) in world axes (y down); the pictures' v runs up
vec4 gr_cliff_layer(int layer, float tile, vec3 w, vec3 o, vec3 dpx, vec3 dpy, float px, float pz, float wu, float wv) {
    vec4 r = vec4(0.0, 0.0, 0.0, 0.0);
    float k = 1.0 / tile;
    if (px > 0.02) {   // a wall facing x
        vec3 s = gr_det(layer, vec2(w.z * k + o.z + wu, -(w.y * k + o.y) + wv), vec2(dpx.z * k, -dpx.y * k), vec2(dpy.z * k, -dpy.y * k));
        r = r + vec4(s.x * 2.0 - 1.0, 0.0, -(s.z * 2.0 - 1.0) * 2.0, (s.y * 2.0 - 1.0) * 2.0) * px;
    }
    if (pz > 0.02) {   // a wall facing z
        vec3 s = gr_det(layer, vec2(w.x * k + o.x + wu, -(w.y * k + o.y) + wv), vec2(dpx.x * k, -dpx.y * k), vec2(dpy.x * k, -dpy.y * k));
        r = r + vec4(s.x * 2.0 - 1.0, (s.y * 2.0 - 1.0) * 2.0, -(s.z * 2.0 - 1.0) * 2.0, 0.0) * pz;
    }
    return r;
}
// B278: the large picture must not come back along a wall. Along each plane it is laid in pieces of about 113 m, each shifted sideways by its own amount (never up or down: ledges stay
// level), neighbours blended where their own hollows and ledges say so. plane: 0 = facing x (runs along z), 1 = facing z (runs along x)
vec4 gr_cliff_pieces(int plane, vec3 w, vec3 W, vec3 dpx, vec3 dpy, float weight, float wu, float wv) {
    if (weight <= 0.02) return vec4(0.0);
    float s = ((plane == 0 ? W.z : W.x) + 45.0 * gr_noise(W.x / 170.0, W.z / 170.0, 46)) / 113.0;
    float i = floor(s), f = s - i;
    float px = plane == 0 ? weight : 0.0, pz = plane == 0 ? 0.0 : weight;
    float t = smoothstep(0.2, 0.8, f);
    vec4 a = vec4(0.0), b = vec4(0.0);
    if (t < 1.0) a = gr_cliff_layer(3, GR_CLIFF_BIG, w, gr_org(3, 0), dpx, dpy, px, pz, wu + gr_rand(int(i), plane, 47), wv);
    if (t > 0.0) b = gr_cliff_layer(3, GR_CLIFF_BIG, w, gr_org(3, 0), dpx, dpy, px, pz, wu + gr_rand(int(i) + 1, plane, 47), wv);
    t = smoothstep(0.3, 0.7, t + 0.8 * t * (1.0 - t) * (b.x - a.x) / weight);
    return mix(a, b, t);
}
// w: eye-relative (game) or world (offline) place; W: world place; returns (tone, gradient)
vec4 gr_cliff(vec3 w, vec3 W, vec3 dpx, vec3 dpy, vec3 n) {
    float px = n.x * n.x, pz = n.z * n.z;
    px = px * px; pz = pz * pz; px = px * px; pz = pz * pz;
    float s = max(px + pz, 1.0e-12);
    px = px / s; pz = pz / s;
    // a slow warp of where the pictures lie, so that the large one does not come back every 163 m
    float wu = 0.23 * gr_noise(W.x / 71.0, W.z / 71.0, 43) + 0.09 * gr_noise(W.x / 29.0, W.z / 29.0, 44);
    float wv = 0.06 * gr_noise(W.x / 113.0, W.z / 113.0, 45);
    vec4 a = gr_cliff_pieces(0, w, W, dpx, dpy, px, wu, wv) + gr_cliff_pieces(1, w, W, dpx, dpy, pz, wu, wv);
    // a second copy at an unrelated size (397 m), and the strength of both changing over some hundreds of metres along the wall
    a = 0.95 * a + 0.35 * gr_cliff_layer(3, 397.0, W, vec3(0.0), dpx, dpy, px, pz, wu * 0.4 + 0.37, 0.21);
    a = a * clamp(1.1 + 0.5 * gr_noise(W.x / 610.0, W.z / 610.0, 48) + 0.3 * gr_noise(W.x / 190.0, W.z / 190.0, 49), 0.65, 1.5);
    vec4 b = gr_cliff_layer(4, GR_CLIFF_SMALL, w, gr_org(3, 1), dpx, dpy, px, pz, wu * 3.0, wv * 3.0);
    return vec4(a.x + 0.7 * b.x, a.y + b.y, a.z + b.z, a.w + b.w);
}
// level 1 subtle, 2 strong
vec3 gr_cliff_normal(vec3 n, vec4 c, float amount, float level) {
    float k = amount * (level > 1.5 ? 1.3 : 0.85);
    vec3 g = vec3(c.y, c.z, c.w);
    g = g - n * dot(g, n);
    float l = sqrt(dot(g, g));
    if (l > 1.6) g = g * (1.6 / l);
    vec3 b = n - g * k;
    return b / sqrt(dot(b, b));
}
// one light's change from the new face, its mean taken out (a bumpy face gets less light on average): (change, what the old face gets)
vec2 gr_cliff_light(vec3 n, vec3 nr, vec3 to, float weight) {
    float a = max(dot(n, to), 0.0);
    return vec2(weight * (max(dot(nr, to), 0.0) - a * dot(n, nr)), weight * a);
}
// the colour's multiplier. l0 l1 l2: the game's three lights (to the light, world axes, y down; w: brightness), amb: its ambient; l0 is the sun, only where it gets (sunShare).
// Plus sky light from above and the hollows. The average stays near 1.
float gr_cliff_mul(vec3 n, vec3 nr, float tone, vec4 l0, vec4 l1, vec4 l2, float amb, float sunShare, float amount, float level) {
    float k = amount * (level > 1.5 ? 1.12 : 0.75);
    vec2 a = gr_cliff_light(n, nr, vec3(l0.x, l0.y, l0.z), l0.w), b = gr_cliff_light(n, nr, vec3(l1.x, l1.y, l1.z), l1.w), c = gr_cliff_light(n, nr, vec3(l2.x, l2.y, l2.z), l2.w);
    float lit = (sunShare * a.x + b.x + c.x) / max(a.y + b.y + c.y + amb, 0.5 * (l0.w + amb) + 0.02);
    float sky = -0.22 * (nr.y - n.y);
    float m = 1.0 + k * (lit + sky + 0.5 * tone);
    return level > 1.5 ? clamp(m, 0.52, 1.38) : clamp(m, 0.70, 1.22);
}

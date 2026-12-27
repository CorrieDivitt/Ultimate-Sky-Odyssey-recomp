// one tree of the instance stream and one vertex of its shape (forest.vert, forest_cast.vert)
struct Tree { vec2 xz; float ytop; uint pal, size, kind; vec4 u; };
uint forest_hash(uint x) { x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16; return x; }
Tree forest_tree(uvec4 t) {
    Tree r;
    r.xz = vec2(t.xy) * (250.0 / 65535.0);
    r.ytop = -(float(t.z) / 8.0 - 100.0);
    r.pal = t.w & 255u, r.size = (t.w >> 8) & 31u, r.kind = t.w >> 13;
    const uint h = forest_hash(t.x | (t.y << 16)) ^ forest_hash(t.z + 0x9e3779b9u);
    const uint h2 = forest_hash(h + 0x6c8e9cf5u);
    r.u = vec4(float(h & 0xffffu), float(h >> 16), float(h2 & 0xffffu), float(h2 >> 16)) / 65536.0;
    return r;
}
layout(set = 0, binding = 1, std430) readonly buffer Shapes { uvec4 sv[]; };
struct Vert { vec3 p; float shade; vec3 n; float bark; vec2 uv; };
Vert forest_vert(uint i) {
    const uvec4 d = sv[i];
    Vert v;
    v.p = vec3(float(bitfieldExtract(int(d.x), 0, 16)), float(bitfieldExtract(int(d.x), 16, 16)), float(bitfieldExtract(int(d.y), 0, 16))) / 8192.0;
    v.shade = float(d.y >> 16) / 32768.0;
    const vec4 n = unpackSnorm4x8(d.z);
    v.n = n.xyz, v.bark = n.w > 0.5 ? 1.0 : 0.0;
    v.uv = unpackUnorm2x16(d.w);
    return v;
}

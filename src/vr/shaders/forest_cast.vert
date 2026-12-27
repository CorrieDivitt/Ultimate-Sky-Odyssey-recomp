#version 450
#extension GL_GOOGLE_include_directive : require
// B232: the trees into the placed objects' sun depth map (vr_shadow.inc sh_obj_frame): the closed very-far shape, depth only, no fragment shader.
#include "forest_common.glsl"
#include "forest_tree.glsl"
layout(push_constant) uniform PC {
    vec4 rx; vec4 ry; vec4 rz;   // as shcast.vert, positions relative to the eye the map was drawn from; the square's corner is in the rows
} pc;
layout(location = 0) in uvec4 in_tree;
void main() {
    const Tree t = forest_tree(in_tree);
    const bool wall = t.kind >= 5u;
    const float R = (wall ? 3.0 + 1.6 * t.u.y : 2.6 + 0.1 * float(t.size)) * 0.92;
    const float sy = wall ? 4.0 + float(t.size) : R;
    const Vert v = forest_vert(F.mofs[t.kind][3] + uint(gl_VertexIndex));
    const float yaw = t.u.x * 6.2832, cs = cos(yaw), sn = sin(yaw);
    const vec4 p = vec4(vec3(t.xz.x, t.ytop, t.xz.y) + vec3((v.p.x * cs - v.p.z * sn) * R, -v.p.y * sy, (v.p.x * sn + v.p.z * cs) * R), 1.0);
    gl_Position = vec4(dot(pc.rx, p), dot(pc.ry, p), dot(pc.rz, p), 1.0);
}

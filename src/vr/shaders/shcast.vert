#version 450
// Sun depth map caster pass (docs\SHADOWS.md Gate B): the land's chunk-local vertices into the light frame, nothing else. rows: ndc.x = dot(rx, (p, 1)) etc. with the chunk's origin folded in.
layout(push_constant) uniform PC { vec4 rx; vec4 ry; vec4 rz; } pc;
layout(location = 0) in vec3 in_pos;
void main() {
    const vec4 p = vec4(in_pos, 1.0);
    gl_Position = vec4(dot(pc.rx, p), dot(pc.ry, p), dot(pc.rz, p), 1.0);
}

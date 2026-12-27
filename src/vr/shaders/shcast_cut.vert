#version 450
// B229 (docs\SCENERY_LOOK.md): sun depth caster of the placed objects with cut-out textures (trees, fences): shcast.vert plus the texture coordinates.
layout(push_constant) uniform PC { vec4 rx; vec4 ry; vec4 rz; } pc;
layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 0) out vec2 uv;
void main() {
    const vec4 p = vec4(in_pos, 1.0);
    gl_Position = vec4(dot(pc.rx, p), dot(pc.ry, p), dot(pc.rz, p), 1.0);
    uv = in_uv;
}

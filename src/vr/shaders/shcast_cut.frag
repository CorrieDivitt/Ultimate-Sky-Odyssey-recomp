#version 450
// B229: nothing is drawn where the texel is under half opacity (64 of 128 in the PS2's alpha, as the far copies; OBJECT_POPIN.md O5).
layout(set = 0, binding = 0) uniform texture2D tex;
layout(set = 1, binding = 0) uniform sampler smp;
layout(location = 0) in vec2 uv;
void main() {
    if (texture(sampler2D(tex, smp), uv).a * 255.0 < 64.0) discard;
}

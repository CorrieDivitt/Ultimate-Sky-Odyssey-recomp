// B243: our own river surface (vr_river.inc). Positions: game metres from the game's eye, y DOWN.
layout(push_constant) uniform PC {
    mat4 vp;
    vec4 org;     // xyz: the game's eye, world; w: time (s)
    vec4 light;   // rgb: the scene's light on the game's unlit water (1 = day); w: strength (SKYO_VR_RIVERS)
    vec4 fog;     // see far.frag
} pc;

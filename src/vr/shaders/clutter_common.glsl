// B243 (docs\CLUTTER.md): bushes, stones, grass tufts. Shared by clutter.vert / clutter.frag (vr_clutter.inc). Positions: game metres from the game's eye, y DOWN.
layout(set = 0, binding = 2, std140) uniform Clutter {
    uvec4 first[3];     // per kind (bush, stone, tuft): x, y = first shape vertex of the near / far shape, z, w = vertices per variant of each
    vec4 end;           // x, y, z: where bushes / stones / tufts are gone (m)
    vec4 lod;           // x, y, z: where their near shape gives way to the far one (m)
    vec4 wind;          // x, y: direction (game x, z); z: sway (m); w: time (s)
    vec4 tune;          // x: brightness, y: 1 = output linear
} C;
layout(push_constant) uniform PC {
    mat4 vp;
    vec4 org;           // xyz: the game's eye, world
    uvec4 draw;         // x: kind, y: 0 near shape, 1 far shape, 2 contact patch
    vec4 fog;           // see far.frag
} pc;

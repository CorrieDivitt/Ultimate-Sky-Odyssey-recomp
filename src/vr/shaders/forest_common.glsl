// B232 (docs\FOREST.md): tree crowns on the forest ground. Shared by forest.vert, forest.frag and forest_cast.vert (vr_forest.inc).
// Positions: game metres relative to the game's eye (y down), the same for both eyes.
layout(set = 0, binding = 2, std140) uniform Forest {
    vec4 pal[256];      // the trees' own colours (the painted ground's), 0..255
    uvec4 mofs[8];      // per kind: the first vertex of its four detail steps in the shape buffer
    vec4 ld;            // x, y, z: the distances where the detail steps change (m)
    vec4 thin;          // x, y: thinning starts / ends; z, w: the trees melt into the painted ground between these (m)
    vec4 wind;          // x, y: where the wind blows (unit, game x and z); z: sway (m); w: time (s)
    vec4 tune;          // x: brightness, y: 1 = the output is linear (sRGB swapchain), z: cross-fade half width (share of the step distance)
    vec4 far;           // B233: x: the distance where the 16-triangle cap gives way to the 5-triangle one (m); y, z: beyond, three in four of the covering trees go and the rest widen (m); w: 1 = far crowns on (0 = as B232)
} F;

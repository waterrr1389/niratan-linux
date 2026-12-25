// SPDX-License-Identifier: GPL-3.0-or-later
#version 440

layout(location = 0) in vec4 vertex;
layout(location = 0) out vec2 position;

layout(std140, binding = 0) uniform Block {
    mat4 matrix;
    vec4 tint;         // rgb and how much of it covers the picture
    vec4 press;        // centre, reach and strength of the bulge under a press
    vec2 size;
    vec2 limit;        // the local mean light and dark glass is held to, see tone()
    vec2 peak;         // the least luma from which details are rolled off (likewise)
    vec2 reach;        // how far a corner curves along each edge
    vec2 exponent;     // of its superellipse, across and down
    float opacity;
    float dark;        // 1 dark glass under light controls, 0 the reverse
    float pixelRatio;
    float band;        // the width of the curved edge
    float shift;       // how far the outline itself is displaced
    float zoom;        // how much the whole body magnifies
    float dispersion;  // the share of the shift red and blue part by
    float softness;    // how much of the blurred picture the flat middle shows
    float saturation;
    float rimFrost;    // how much of it the curved edge shows, and how wide it is
    float glint;
    float shade;       // the inner shadow's strength
    float shadow;      // the cast shadow's strength
} block;

void main() {
    position = vertex.xy;
    gl_Position = block.matrix * vertex;
}

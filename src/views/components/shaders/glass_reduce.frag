// SPDX-License-Identifier: GPL-3.0-or-later
//
// Averages the strip of the picture beneath the glass into a small texture:
// four bilinear reads over twice the area each texel stands for, so that the
// curved edge can stretch the result without showing its texels.
#version 440

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;

layout(std140, binding = 0) uniform Block {
    vec4 strip;  // origin and size in the picture, 0..1
    vec2 pace;   // one target texel, 0..1
} block;

layout(binding = 1) uniform sampler2D picture;

void main() {
    vec3 sum = vec3(0.0);
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 2; ++x) {
            vec2 offset = (vec2(float(x), float(y)) - 0.5) * block.pace;
            sum += texture(picture, block.strip.xy + (uv + offset) * block.strip.zw).rgb;
        }
    }
    color = vec4(sum / 4.0, 1.0);
}

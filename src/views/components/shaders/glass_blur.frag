// SPDX-License-Identifier: GPL-3.0-or-later
//
// A Gaussian of 7 x 7 reads. At one target texel apart, over an image of twice
// the target's size, each read falls between four texels and averages them, so
// the filter misses none it spans.
#version 440

layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 color;

layout(std140, binding = 0) uniform Block {
    vec4 unused;
    vec2 pace;    // from one read to the next, 0..1
    float sigma;  // in reads
} block;

layout(binding = 1) uniform sampler2D image;

void main() {
    vec3 sum = vec3(0.0);
    float total = 0.0;
    for (int y = -3; y <= 3; ++y) {
        for (int x = -3; x <= 3; ++x) {
            vec2 offset = vec2(float(x), float(y));
            float weight = exp(-dot(offset, offset) / (2.0 * block.sigma * block.sigma));
            sum += texture(image, uv + offset * block.pace).rgb * weight;
            total += weight;
        }
    }
    color = vec4(sum / total, 1.0);
}

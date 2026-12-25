// SPDX-License-Identifier: GPL-3.0-or-later
#version 440

layout(location = 0) in vec2 corner;
layout(location = 0) out vec2 uv;

void main() {
    // Texture rows and clip space rise together, so the image keeps the
    // orientation of its source on every backend.
    uv = corner;
    gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
}

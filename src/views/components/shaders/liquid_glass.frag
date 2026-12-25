// SPDX-License-Identifier: GPL-3.0-or-later
//
// The lens profile (circleMap) and the inward displacement along a normal
// that turns more slowly than the outline are adapted from AndroidLiquidGlass,
// backdrop/src/commonMain/kotlin/com/kyant/backdrop/internal/Shaders.kt:
//
//   Copyright 2025 Kyant
//   Licensed under the Apache License, Version 2.0;
//   http://www.apache.org/licenses/LICENSE-2.0
//
// Changed: GLSL, the outline of ContinuousRectangle instead of circular
// corners, and everything after the displaced read.
#version 440

layout(location = 0) in vec2 position;
layout(location = 0) out vec4 color;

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

layout(binding = 1) uniform sampler2D clear;
layout(binding = 2) uniform sampler2D soft;
layout(binding = 3) uniform sampler2D wide;

const vec3 kLuma = vec3(0.2126, 0.7152, 0.0722);
// Toward the light: above, a little to the left.
const vec2 kLight = vec2(-0.30, -0.954);

// The outline's outward normal and the signed distance to it, for corners
// that curve over `reach` along the edges.
vec3 outline(vec2 centred, vec2 reach) {
    vec2 corner = abs(centred) - (block.size * 0.5 - reach);
    vec2 normal;
    float outside;
    if (corner.x > 0.0 && corner.y > 0.0) {
        // `level` is how much larger than the corner a like curve through the
        // point is. Unequal exponents have no closed form: a few Newton steps
        // settle it.
        vec2 unit = corner / reach;
        vec2 parts = pow(unit, block.exponent);
        float level = pow(parts.x + parts.y, 1.0 / block.exponent.x);
        if (block.exponent.x != block.exponent.y) {
            level = max(length(unit), 0.001);
            for (int i = 0; i < 4; ++i) {
                parts = pow(unit / level, block.exponent);
                level *= 1.0 + (parts.x + parts.y - 1.0) / dot(parts, block.exponent);
            }
        }
        normal = normalize(block.exponent * pow(unit / level, block.exponent - 1.0) / reach);
        outside = (level - 1.0) * dot(corner / level, normal);
    } else {
        vec2 edges = corner - reach;
        normal = edges.x > edges.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
        outside = max(edges.x, edges.y);
    }
    return vec3(normal * vec2(centred.x < 0.0 ? -1.0 : 1.0, centred.y < 0.0 ? -1.0 : 1.0),
                outside);
}

float circleMap(float x) {
    return 1.0 - sqrt(max(0.0, 1.0 - x * x));
}

// Dims the picture until light controls read on it; light glass is the same on
// the inverted picture. It answers to the brightness around each point, not to
// the point itself, so the picture keeps its contrast; only what still stands
// out behind the controls is rolled off.
vec3 tone(vec3 base, float mean, float limit, float peak, float zone) {
    float gain = limit / max(limit, mean);
    base *= mix(mix(1.0, gain, 0.8), gain, zone);
    float over = dot(base, kLuma) / max(peak, 1.1 * mean * gain);
    return base / mix(1.0, pow(max(1.0, over), 0.75), zone);
}

void main() {
    vec2 centred = position - block.size * 0.5;
    vec3 edge = outline(centred, block.reach);
    float coverage = clamp(0.5 - edge.z * block.pixelRatio, 0.0, 1.0);

    float shadow = 0.0;
    if (coverage < 1.0) {
        float below = max(0.0, outline(centred - vec2(0.0, 3.0), block.reach).z);
        shadow = block.shadow * exp(-below * below / 98.0);
    }
    if (coverage <= 0.0) {
        color = vec4(0.0, 0.0, 0.0, shadow * block.opacity);
        return;
    }

    float depth = max(0.0, -edge.z);
    float half_minor = 0.5 * min(block.size.x, block.size.y);
    float bend = 0.0;
    vec2 lens = vec2(0.0);
    if (depth < block.band) {
        bend = circleMap(1.0 - depth / block.band);
        lens = -outline(centred, min(block.reach * 1.5, max(block.reach, vec2(half_minor)))).xy * bend * block.shift;
    }
    vec2 moved = lens - centred * vec2(0.3, 1.0) * block.zoom;

    // A press raises the glass under the pointer into a small magnifier.
    vec2 away = position - block.press.xy;
    float bulge = block.press.w * exp(-dot(away, away) / (2.0 * block.press.z * block.press.z));
    moved -= away * 0.45 * bulge;

    vec2 at = (position + moved) / block.size;
    float flat_share = 1.0 - smoothstep(0.02, 0.30, bend);
    float frosted = block.softness * mix(block.rimFrost, 1.0, flat_share);
    vec3 broad = texture(wide, at).rgb;
    vec3 seen = mix(texture(soft, at).rgb, broad, 0.55 * block.rimFrost);
    if (frosted < 1.0) {
        vec2 parting = lens * block.dispersion / block.size;
        vec3 sharp = vec3(texture(clear, at + parting).r, texture(clear, at).g,
                          texture(clear, at - parting).b);
        seen = mix(sharp, seen, frosted);
    }

    float luma = dot(seen, kLuma);
    seen = clamp(mix(vec3(luma), seen, block.saturation), 0.0, 1.0);

    // The curved edge, which holds no controls, keeps more of the light.
    float around = dot(broad, kLuma);
    float zone = smoothstep(2.0, 18.0, depth);
    vec3 glass = vec3(0.0);
    if (block.dark > 0.0)
        glass += block.dark * tone(seen, around, block.limit.y, block.peak.y, zone);
    if (block.dark < 1.0)
        glass += (1.0 - block.dark)
            * (1.0 - tone(1.0 - seen, 1.0 - around, block.limit.x, block.peak.x, zone));
    glass = mix(glass, block.tint.rgb, block.tint.a * mix(0.4, 1.0, zone));

    // Thickness: the wall toward the light lies in its own shadow.
    float facing = dot(edge.xy, kLight);
    float wall = 1.0 - smoothstep(0.0, 13.0, depth);
    glass *= 1.0 - block.shade * wall * wall * (0.45 + 0.55 * facing);

    // The light runs along the top and, weaker, the bottom; it is strongest at
    // the upper left and lower right and takes on the colour behind it. The
    // sides, which face neither, are drawn by a dark line instead.
    float line = clamp((1.2 - depth) * block.pixelRatio + 0.5, 0.0, 1.0);
    float drift = 0.5 + 0.5 * dot(centred / block.size, vec2(1.0, 1.0)) * (facing > 0.0 ? -2.0 : 2.0);
    float lit = pow(abs(facing), 1.6) * (facing > 0.0 ? 1.0 : 0.75) * mix(0.45, 1.0, drift);
    vec3 glow = mix(vec3(1.0), seen / max(0.25, max(seen.r, max(seen.g, seen.b))), 0.4);
    float hairline = clamp((0.8 - depth) * block.pixelRatio + 0.5, 0.0, 1.0);
    glass *= 1.0 - hairline * mix(0.10, 0.50, 1.0 - abs(facing));
    glass += glow * block.glint * lit * (line + 0.16 * bend * (1.0 - line));
    glass += 0.10 * bulge;

    // Hides the steps an 8-bit gradient shows over a large smooth area.
    float noise = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    glass = clamp(glass + (noise - 0.5) / 255.0, 0.0, 1.0);

    color = vec4(glass * coverage, coverage + shadow * (1.0 - coverage)) * block.opacity;
}

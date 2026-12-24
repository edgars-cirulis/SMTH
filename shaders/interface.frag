#version 460
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"

layout(location = 0) in vec4 vColor;
layout(location = 1) in vec2 vCoord;
layout(location = 2) flat in vec4 vShape;

layout(set = 0, binding = 0) uniform sampler2D uLetters;
layout(set = 0, binding = 1) uniform sampler2DArray uSurfaces;

layout(push_constant) uniform OverlayPush {
    vec2 viewport;
    uint manualSrgb;
} pc;

layout(location = 0) out vec4 outColor;

const float GRAINS_PER_BLOCK = 16.0;
const float SURFACE_GRAINS = 128.0;
const int LETTERS = 1;
const int PANEL = 2;
const int GLOW = 3;
const int SURFACE = 4;

float roundedBox(vec2 point, vec2 halfSize, float radius) {
    vec2 away = abs(point) - halfSize + radius;
    return length(max(away, 0.0)) + min(max(away.x, away.y), 0.0) - radius;
}

void main() {
    int kind = int(vShape.x);
    vec4 color = vColor;
    vec2 grain = vCoord * GRAINS_PER_BLOCK;
    float footprint = clamp(max(length(dFdx(grain)), length(dFdy(grain))), 1e-4, 1.0);
    vec2 seam = floor(grain + 0.5);
    vec2 crisp = seam + clamp((grain - seam) / footprint, -0.5, 0.5);
    vec4 surface = texture(uSurfaces, vec3(crisp / SURFACE_GRAINS, vShape.y));
    float letters = texture(uLetters, vCoord).r;
    if (kind == LETTERS) {
        float inside = (letters * 2.0 - 1.0) * vShape.y;
        color.a *= clamp(inside + 0.5, 0.0, 1.0);
    } else if (kind == PANEL) {
        float outside = roundedBox(vCoord, vShape.yz, vShape.w);
        float thickness = fract(vShape.x) * 1000.0;
        color.a *= clamp(0.5 - outside, 0.0, 1.0);
        if (thickness > 0.5)
            color.a *= clamp(outside + thickness + 0.5, 0.0, 1.0);
    } else if (kind == GLOW) {
        float outside = roundedBox(vCoord, vShape.yz, min(vShape.w, min(vShape.y, vShape.z)));
        float fade = clamp(1.0 - outside / vShape.w, 0.0, 1.0);
        color.a *= fade * fade * (3.0 - 2.0 * fade);
    } else if (kind == SURFACE) {
        uint packed = uint(vShape.z);
        vec3 tint = vec3(packed & 255u, (packed >> 8u) & 255u, (packed >> 16u) & 255u) / 255.0;
        color.rgb *= mix(surface.rgb, tint * tint, vShape.w);
    }
    outColor = vec4(pc.manualSrgb != 0u ? linearToSrgb(color.rgb) : color.rgb, color.a);
}

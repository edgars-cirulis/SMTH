#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "fog.glsl"
#include "rain_light.glsl"

layout(location = 0) in vec2 vShape;
layout(location = 1) flat in vec3 vDrop;
layout(location = 2) flat in float vDistance;

layout(location = 0) out vec4 outColor;

const int BEADS = 5;

void main() {
    float age = vDrop.x;
    float water = 0.0;
    for (int i = 0; i < BEADS; ++i) {
        float spread = float(i) / float(BEADS - 1) * 2.0 - 1.0;
        float lift = 0.55 + 0.45 * fract(vDrop.y * 13.0 + float(i) * 0.618);
        vec2 bead = vec2(spread * (0.25 + 0.70 * age), 4.0 * age * (1.0 - age) * lift * (1.0 - 0.35 * abs(spread)));
        vec2 d = (vShape - bead) * vec2(1.0, 1.15);
        water += exp(-dot(d, d) * 210.0);
    }
    float pool = exp(-vShape.y * vShape.y * 260.0) * (1.0 - smoothstep(0.55, 1.0, abs(vShape.x) / (0.35 + 0.65 * age)));
    float alpha = clamp(water + pool * 0.45, 0.0, 1.0) * (1.0 - age * age) * vDrop.z * 0.42;
    if (alpha <= 0.004)
        discard;
    vec3 color = applyFogDistance(rainLight() * 1.25, vDistance) * max(uFrame.sunColor.w, 0.0001);
    outColor = vec4(toScene(color), alpha);
}

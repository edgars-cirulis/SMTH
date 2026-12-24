#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "fog.glsl"
#include "rain_light.glsl"

layout(location = 0) in vec2 vShape;
layout(location = 1) flat in vec4 vDrop;
layout(location = 2) in float vAlpha;
layout(location = 3) in float vDistance;

layout(location = 0) out vec4 outColor;

const float CEILING_COLUMNS = 64.0;
const float CEILING_RANGE = 320.0;
const float CEILING_FLOOR = -64.0;

void main() {
    if (vAlpha <= 0.002)
        discard;
    float covered = texture(tCeiling, (floor(vDrop.xz) + 0.5) / CEILING_COLUMNS).r * CEILING_RANGE + CEILING_FLOOR;
    if (vDrop.y < covered - 0.02)
        discard;

    bool flake = vDrop.w > 0.5;
    float shape = flake ? 1.0 - smoothstep(0.45, 1.0, length(vShape)) : (1.0 - vShape.x * vShape.x) * (1.0 - pow(abs(vShape.y), 3.0));
    float alpha = vAlpha * shape;

    vec3 color = rainLight() * (flake ? vec3(1.15) : vec3(0.92, 0.98, 1.06));
    color = applyFogDistance(color, vDistance);
    color *= max(uFrame.sunColor.w, 0.0001);
    outColor = vec4(toScene(color), alpha);
}

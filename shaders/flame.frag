#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "clouds.glsl"
#include "camera_ray.glsl"

layout(set = 2, binding = 1) uniform sampler2D tSolidDepth;

layout(location = 0) in vec2 vShape;
layout(location = 1) flat in vec4 vLook;
layout(location = 2) flat in int vPart;
layout(location = 3) flat in float vStrength;
layout(location = 4) in float vDistance;

layout(location = 0) out vec4 outColor;

const int PART_HALO = 0;
const int PART_FLAME = 1;
const float TRACE_FAR = 0.99999;
const vec3 HALO_COLOR = vec3(1.0, 0.42, 0.13);
const vec3 EMBER_COLOR = vec3(1.0, 0.33, 0.06);

vec4 flame(vec2 shape, float seed, float time) {
    float height = shape.y * 0.5 + 0.5;
    float x = shape.x;
    float rising = time * 1.9 + seed * 37.0;
    float sway = cloudNoise(vec3(seed * 91.0, height * 1.7 - rising, 3.0)) - 0.5;
    float curl = cloudNoise(vec3(x * 1.4 + seed * 53.0, height * 3.6 - rising * 1.55, 9.0)) - 0.5;
    float lick = cloudNoise(vec3(x * 3.2 + seed * 29.0, height * 5.5 - rising * 2.3, 21.0)) - 0.5;
    x += (sway * 1.15 + curl * 0.75) * height * (0.35 + 0.65 * height);

    float width = 0.80 * pow(height + 0.02, 0.42) * pow(max(1.0 - height, 0.0), 0.72);
    float inside = 1.0 - abs(x) / max(width * (1.0 + lick * 0.55), 0.02);
    float body = smoothstep(0.0, 0.42, inside) * smoothstep(0.0, 0.07, height);
    float tip = 1.0 - smoothstep(0.52 + 0.42 * (curl + 0.5), 1.0, height + lick * 0.18);
    body *= tip;
    float heat = clamp(inside * 1.15 - height * 0.55 + 0.22, 0.0, 1.0) * body;

    vec3 color = mix(vec3(0.85, 0.12, 0.010), vec3(1.0, 0.36, 0.045), smoothstep(0.05, 0.40, heat));
    color = mix(color, vec3(1.0, 0.72, 0.30), smoothstep(0.35, 0.75, heat));
    color *= body * mix(1.1, 6.5, smoothstep(0.05, 0.85, heat));
    float blue = (1.0 - smoothstep(0.04, 0.20, height)) * smoothstep(0.0, 0.3, inside);
    color += vec3(0.04, 0.12, 0.55) * blue * 0.6;
    return vec4(color, clamp(body * 0.55, 0.0, 1.0));
}

void main() {
    vec2 uv = gl_FragCoord.xy / vec2(textureSize(tSolidDepth, 0));
    float depth = textureLod(tSolidDepth, uv, 0.0).r;
    float room = depth >= TRACE_FAR ? 1.0 : clamp((viewDistance(depth) - vDistance) / 0.35, 0.0, 1.0);
    float exposure = clamp(uFrame.sunColor.w, 0.6, 1.6);
    vec4 light;
    if (vPart == PART_HALO) {
        float r = length(vShape);
        float falloff = pow(max(1.0 - r, 0.0), 2.6);
        light = vec4(HALO_COLOR * (falloff * 0.34 * room * vStrength), 0.0);
    } else if (vPart == PART_FLAME) {
        light = flame(vShape, vLook.x, uFrame.fogRange.w) * vec4(vec3(vStrength), 1.0);
    } else {
        light = vec4(EMBER_COLOR * (smoothstep(1.0, 0.2, length(vShape)) * 7.0 * vStrength), 0.0);
    }
    outColor = vec4(toScene(light.rgb * exposure), light.a);
}

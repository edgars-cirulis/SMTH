#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "noise.glsl"

layout(location = 0) in vec4 inSpot;
layout(location = 1) in vec4 inLook;

layout(location = 0) out vec2 vShape;
layout(location = 1) flat out vec4 vLook;
layout(location = 2) flat out int vPart;
layout(location = 3) flat out float vStrength;
layout(location = 4) out float vDistance;

const int PART_HALO = 0;
const int PART_FLAME = 1;
const float HALO_SIZE = 0.62;
const vec2 FLAME_SIZE = vec2(0.150, 0.46);

void main() {
    const vec2 corners[6] = vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
    vec2 corner = corners[gl_VertexIndex % 6];
    int part = gl_VertexIndex / 6;
    float seed = inLook.x;
    float flicker = inLook.y;
    float burning = inLook.z;
    float time = uFrame.fogRange.w;
    float scale = inSpot.w;

    vec3 right = vec3(uFrame.view[0][0], uFrame.view[1][0], uFrame.view[2][0]);
    vec3 up = vec3(uFrame.view[0][1], uFrame.view[1][1], uFrame.view[2][1]);
    vec3 toCamera = normalize(uFrame.cameraPosition.xyz - inSpot.xyz);
    vec3 position = inSpot.xyz;
    vStrength = flicker * inLook.w;

    if (part == PART_HALO) {
        float size = HALO_SIZE * scale * (burning > 0.5 ? 1.0 : 0.85);
        position += vec3(0.0, burning * 0.12 * scale, 0.0) + (right * corner.x + up * corner.y) * size + toCamera * (0.12 * scale);
    } else if (part == PART_FLAME) {
        vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), toCamera));
        vec3 rise = normalize(mix(vec3(0.0, 1.0, 0.0), up, 0.55 * abs(toCamera.y)));
        vec2 size = FLAME_SIZE * (burning * scale) * (0.92 + 0.16 * flicker);
        position += side * (corner.x * size.x) + rise * ((corner.y * 0.5 + 0.5) * size.y - 0.055 * scale) + toCamera * (0.02 * scale);
    } else {
        float index = float(part);
        float life = time * (0.55 + 0.25 * fract(seed * 7.3 + index * 0.37)) + fract(seed * 3.1 + index * 0.618);
        float turn = floor(life);
        float age = life - turn;
        float luck = fract(seed * 17.0 + turn * 0.7548 + index * 0.273);
        float angle = 6.2831853 * fract(luck * 9.7);
        vec2 drift = vec2(cos(angle), sin(angle)) * (0.03 + 0.10 * age) + uFrame.wind.xz * (uFrame.wind.w * 0.35 * age * age);
        position += vec3(drift.x, 0.10 + age * (0.45 + 0.35 * luck), drift.y) * scale;
        position += (right * corner.x + up * corner.y) * (0.011 * burning * scale * step(0.45, luck));
        vStrength = (1.0 - age) * (1.0 - age) * inLook.w;
    }
    vShape = corner;
    vLook = inLook;
    vPart = part;
    vec4 seen = uFrame.view * vec4(position, 1.0);
    vDistance = -seen.z;
    gl_Position = uFrame.proj * seen;
}

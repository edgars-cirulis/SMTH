#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "clouds.glsl"

layout(location = 0) out vec2 vShape;
layout(location = 1) flat out vec4 vDrop;
layout(location = 2) out float vAlpha;
layout(location = 3) out float vDistance;

const float SPAN_XZ = 48.0;
const float SPAN_Y = 40.0;
const float RAIN_SPEED = 26.0;
const float SNOW_SPEED = 1.7;
const float RAIN_DRIFT = 1.2;

vec4 hash4(uint n) {
    uvec4 v = uvec4(n, n * 747796405u + 2891336453u, n ^ 0x9e3779b9u, n + 0x85ebca6bu);
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    v ^= v >> 16u;
    v.x += v.y * v.w;
    v.y += v.z * v.x;
    v.z += v.x * v.y;
    v.w += v.y * v.z;
    return vec4(v >> 8u) * (1.0 / 16777216.0);
}

void main() {
    const vec2 corners[6] = vec2[6](vec2(-1.0, -1.0), vec2(1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, -1.0), vec2(1.0, 1.0), vec2(-1.0, 1.0));
    vec2 corner = corners[gl_VertexIndex];

    float rain = uFrame.weather.x;
    float snow = uFrame.weather.y;
    uint n = uint(gl_InstanceIndex);
    vec4 r = hash4(n);
    vec4 q = hash4(n + 0x51ed27u);
    bool flake = r.w < snow / max(rain + snow, 0.0001);

    float speed = flake ? SNOW_SPEED * (0.75 + 0.5 * q.x) : RAIN_SPEED * (0.85 + 0.3 * q.x);
    float time = uFrame.fogRange.w;
    vec3 camera = uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz;
    vec3 span = vec3(SPAN_XZ, SPAN_Y, SPAN_XZ);

    vec2 drift = flake ? uFrame.windDrift.zw * 0.5 : uFrame.windDrift.zw;
    vec3 fall = vec3(drift.x, -speed * time, drift.y);
    vec3 lattice = vec3(r.x, r.y, r.z) * span + fall;
    vec3 lower = vec3(SPAN_XZ * 0.5, SPAN_Y * 0.62, SPAN_XZ * 0.5);
    vec3 offset = lattice - camera + lower;
    offset -= span * floor(offset / span);
    vec3 drop = camera + offset - lower;

    float dist = length(drop - camera);
    vec3 position = drop - uFrame.worldOrigin.xyz;
    vec3 toCamera = normalize(uFrame.cameraPosition.xyz - position);

    vec3 center = position;
    float alpha;
    if (flake) {
        center.x += sin(time * 1.3 + q.y * 6.2831) * 0.35;
        center.z += cos(time * 1.1 + q.z * 6.2831) * 0.35;
        vec3 right = vec3(uFrame.view[0][0], uFrame.view[1][0], uFrame.view[2][0]);
        vec3 up = vec3(uFrame.view[0][1], uFrame.view[1][1], uFrame.view[2][1]);
        float size = max(0.045 * (0.7 + 0.8 * q.w), dist * 0.0016);
        center += (right * corner.x + up * corner.y) * size;
        alpha = 0.85;
    } else {
        vec2 slant = uFrame.wind.xz * (uFrame.wind.y * RAIN_DRIFT / RAIN_SPEED);
        vec3 axis = normalize(vec3(slant.x, -1.0, slant.y));
        vec3 side = normalize(cross(axis, toCamera));
        float streak = 0.80 * (0.6 + 0.8 * q.w);
        float width = max(0.011, dist * 0.00115);
        center += axis * (corner.y * 0.5 * streak) + side * (corner.x * 0.5 * width);
        float sheet = cloudNoise(vec3((drop.xz - uFrame.wind.xz * (uFrame.wind.y * time * 1.6)) * 0.075, time * 0.35));
        alpha = 0.34 * mix(0.25, 1.35, smoothstep(0.25, 0.75, sheet)) * mix(0.6, 1.2, r.w);
    }
    alpha *= smoothstep(0.8, 3.5, dist) * (1.0 - smoothstep(SPAN_XZ * 0.30, SPAN_XZ * 0.48, dist));
    alpha *= 1.0 - uFrame.fogColor.w;

    vShape = corner;
    vDrop = vec4(drop, flake ? 1.0 : 0.0);
    vAlpha = alpha;
    vDistance = dist;
    gl_Position = uFrame.proj * (uFrame.view * vec4(center, 1.0));
}

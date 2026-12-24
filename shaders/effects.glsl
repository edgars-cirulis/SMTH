#ifndef EFFECTS_GLSL
#define EFFECTS_GLSL

#include "noise.glsl"

layout(push_constant) uniform EffectPush {
    mat4 reproject;
    vec4 projection;
    vec4 depthTerms;
    vec2 texelSize;
    float historyWeight;
    uint flags;
    vec4 reflection;
} pc;

layout(set = 0, binding = 2) uniform sampler2D tDepth;

const uint FLAG_HISTORY = 1u;
const uint FLAG_VERTICAL = 4u;
const float SKY_DEPTH = 0.99999;

ivec2 fullSize() {
    return textureSize(tDepth, 0);
}

float sceneDepth(ivec2 p) {
    return texelFetch(tDepth, clamp(p, ivec2(0), fullSize() - 1), 0).r;
}

float viewZ(float depth) {
    return -pc.depthTerms.y / (depth + pc.depthTerms.x);
}

vec3 viewPosition(vec2 uv, float depth) {
    float z = viewZ(depth);
    vec2 ndc = uv * 2.0 - 1.0;
    return vec3(-(ndc.x + pc.projection.z) * z / pc.projection.x, -(ndc.y + pc.projection.w) * z / pc.projection.y, z);
}

vec3 viewPositionAt(ivec2 p) {
    ivec2 q = clamp(p, ivec2(0), fullSize() - 1);
    return viewPosition((vec2(q) + 0.5) * pc.texelSize, sceneDepth(q));
}

vec3 reconstructNormal(ivec2 p, vec3 center) {
    vec3 left = viewPositionAt(p + ivec2(-1, 0));
    vec3 right = viewPositionAt(p + ivec2(1, 0));
    vec3 above = viewPositionAt(p + ivec2(0, -1));
    vec3 below = viewPositionAt(p + ivec2(0, 1));
    vec3 across = abs(right.z - center.z) < abs(center.z - left.z) ? right - center : center - left;
    vec3 down = abs(below.z - center.z) < abs(center.z - above.z) ? below - center : center - above;
    vec3 n = cross(down, across);
    float length2 = dot(n, n);
    return length2 > 1e-14 ? n * inversesqrt(length2) : vec3(0.0, 0.0, 1.0);
}

const mat2 GOLDEN_TURN = mat2(-0.73736888, 0.67549029, -0.67549029, -0.73736888);

float luma(vec3 c) {
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

#endif

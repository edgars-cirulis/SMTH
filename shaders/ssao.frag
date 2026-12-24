#version 450
#extension GL_GOOGLE_include_directive : require

#include "effects.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outOcclusion;

const int SAMPLES = 14;
const float HORIZON_BIAS = 0.18;
const float INTENSITY = 4.6;
const float FADE_START = 36.0;
const float FADE_END = 72.0;

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy) * 2;
    float depth = sceneDepth(p);
    if (depth >= SKY_DEPTH) {
        outOcclusion = vec4(1.0);
        return;
    }

    vec3 center = viewPositionAt(p);
    float distanceToCamera = -center.z;
    float fade = 1.0 - smoothstep(FADE_START, FADE_END, distanceToCamera);
    if (fade <= 0.0) {
        outOcclusion = vec4(1.0);
        return;
    }

    vec3 normal = reconstructNormal(p, center);
    float radius = pc.depthTerms.z;
    float pixelRadius = clamp(radius * abs(pc.projection.y) * 0.5 / (pc.texelSize.y * distanceToCamera), 3.0, 96.0);
    float turn = 6.2831853 * interleavedGradientNoise(gl_FragCoord.xy + (pc.reflection.z * 5.588238));
    float radiusSquared = radius * radius;
    ivec2 size = fullSize();

    vec2 spoke = vec2(cos(turn), sin(turn));
    float occlusion = 0.0;
    for (int i = 0; i < SAMPLES; ++i) {
        float t = (float(i) + 0.5) / float(SAMPLES);
        ivec2 q = p + ivec2(round(spoke * (pixelRadius * (0.12 + 0.88 * t))));
        spoke = GOLDEN_TURN * spoke;
        if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size)))
            continue;
        float sampleDepth = sceneDepth(q);
        if (sampleDepth >= SKY_DEPTH)
            continue;
        vec3 offset = viewPosition((vec2(q) + 0.5) * pc.texelSize, sampleDepth) - center;
        float distanceSquared = dot(offset, offset);
        float horizon = dot(normal, offset) * inversesqrt(max(distanceSquared, 1e-6));
        float weight = clamp(1.0 - distanceSquared / radiusSquared, 0.0, 1.0);
        occlusion += max(horizon - HORIZON_BIAS, 0.0) * weight;
    }
    occlusion = occlusion / float(SAMPLES) * INTENSITY;
    outOcclusion = vec4(mix(1.0, 1.0 - clamp(occlusion, 0.0, 1.0), fade));
}

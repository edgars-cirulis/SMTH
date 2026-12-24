#version 450
#extension GL_GOOGLE_include_directive : require

#include "effects.glsl"

layout(set = 1, binding = 3) uniform sampler2D tOcclusion;

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outOcclusion;

const int RADIUS = 3;
const float TAP_WEIGHT[4] = float[4](1.0, 0.88, 0.61, 0.32);

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    ivec2 size = textureSize(tOcclusion, 0);
    ivec2 axis = (pc.flags & FLAG_VERTICAL) != 0u ? ivec2(0, 1) : ivec2(1, 0);
    float centerDistance = -viewZ(sceneDepth(p * 2));
    float tolerance = 0.06 * centerDistance + 0.08;

    float total = 0.0;
    float weights = 0.0;
    for (int i = -RADIUS; i <= RADIUS; ++i) {
        ivec2 q = clamp(p + axis * i, ivec2(0), size - 1);
        float sampleDistance = -viewZ(sceneDepth(q * 2));
        float weight = TAP_WEIGHT[abs(i)] * exp(-abs(sampleDistance - centerDistance) / tolerance);
        total += texelFetch(tOcclusion, q, 0).r * weight;
        weights += weight;
    }
    outOcclusion = vec4(total / max(weights, 1e-4));
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "effects.glsl"

layout(set = 0, binding = 0) uniform sampler2D tColor;
layout(set = 0, binding = 1) uniform sampler2D tData;
layout(set = 0, binding = 3) uniform sampler2D tOcclusion;

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

const int STEPS = 40;
const int REFINES = 5;
const float SMALLEST_MIRROR = 1.0 / 255.0;

float occlusionAt(ivec2 p, float distanceToCamera) {
    ivec2 half_ = textureSize(tOcclusion, 0);
    vec2 position = (vec2(p) + 0.5) * 0.5 - 0.5;
    ivec2 base = ivec2(floor(position));
    vec2 fraction = position - vec2(base);
    float tolerance = 0.05 * distanceToCamera + 0.08;
    float total = 0.0;
    float weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        ivec2 offset = ivec2(i & 1, i >> 1);
        ivec2 q = clamp(base + offset, ivec2(0), half_ - 1);
        float linearWeight = (offset.x == 1 ? fraction.x : 1.0 - fraction.x) * (offset.y == 1 ? fraction.y : 1.0 - fraction.y);
        float sampleDistance = -viewZ(sceneDepth(q * 2));
        float weight = (linearWeight + 0.001) * exp(-abs(sampleDistance - distanceToCamera) / tolerance);
        total += texelFetch(tOcclusion, q, 0).r * weight;
        weights += weight;
    }
    return total / max(weights, 1e-5);
}

vec2 project(vec3 q) {
    float w = -q.z;
    return vec2((pc.projection.x * q.x + pc.projection.z * q.z) / w, (pc.projection.y * q.y + pc.projection.w * q.z) / w) * 0.5 + 0.5;
}

bool onScreen(vec2 uv) {
    return all(greaterThanEqual(uv, vec2(0.0))) && all(lessThan(uv, vec2(1.0)));
}

float gapBehindSurface(vec3 q, vec2 uv) {
    float depth = sceneDepth(ivec2(uv / pc.texelSize));
    return depth >= SKY_DEPTH ? -1.0 : viewZ(depth) - q.z;
}

float traceReflection(vec3 origin, vec3 direction, float noise, out vec2 hitUv) {
    float towardsCamera = 1.0 - smoothstep(0.1, 0.5, direction.z);
    if (towardsCamera <= 0.0)
        return 0.0;
    float distanceToCamera = -origin.z;
    float stepLength = max(0.14, 0.010 * distanceToCamera);
    float travelled = stepLength * (0.35 + 0.65 * noise);
    float previous = 0.0;
    float maxDistance = pc.reflection.y;
    for (int i = 0; i < STEPS; ++i) {
        vec3 q = origin + direction * travelled;
        if (q.z > -0.12 || travelled > maxDistance)
            break;
        vec2 uv = project(q);
        if (!onScreen(uv))
            break;
        float gap = gapBehindSurface(q, uv);
        if (gap > 0.0 && gap < (travelled - previous) * 1.6 + 0.12) {
            float low = previous;
            float high = travelled;
            for (int k = 0; k < REFINES; ++k) {
                float middle = 0.5 * (low + high);
                vec3 between = origin + direction * middle;
                vec2 at = project(between);
                if (onScreen(at) && gapBehindSurface(between, at) > 0.0)
                    high = middle;
                else
                    low = middle;
            }
            hitUv = project(origin + direction * high);
            float edge = min(min(hitUv.x, 1.0 - hitUv.x), min(hitUv.y, 1.0 - hitUv.y));
            float reach = 1.0 - smoothstep(0.55 * maxDistance, maxDistance, high);
            return smoothstep(0.0, 0.08, edge) * reach * towardsCamera;
        }
        previous = travelled;
        travelled += stepLength;
        stepLength *= 1.10;
    }
    return 0.0;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec3 color = texelFetch(tColor, p, 0).rgb;
    float depth = sceneDepth(p);
    if (depth >= SKY_DEPTH) {
        outColor = vec4(color, 1.0);
        return;
    }
    vec4 info = texelFetch(tData, p, 0);
    float distanceToCamera = -viewZ(depth);

    if (pc.depthTerms.w > 0.0 && info.r > 0.004) {
        float weight = info.r + (info.r > 0.03 ? 0.30 * (1.0 - info.r) : 0.0);
        color *= mix(1.0, occlusionAt(p, distanceToCamera), clamp(weight * pc.depthTerms.w, 0.0, 1.0));
    }

    float mirror = info.g * (1.0 - smoothstep(0.35, 0.8, info.b));
    if (pc.reflection.x > 0.5 && info.g > 0.03 && mirror > SMALLEST_MIRROR) {
        vec3 position = viewPosition((vec2(p) + 0.5) * pc.texelSize, depth);
        vec3 normal = reconstructNormal(p, position);
        vec3 incoming = normalize(position);
        if (dot(normal, incoming) > 0.0)
            normal = -normal;
        vec3 direction = reflect(incoming, normal);
        vec2 hitUv;
        float confidence = traceReflection(position + normal * (0.015 + 0.002 * distanceToCamera), direction,
                                           interleavedGradientNoise(gl_FragCoord.xy + pc.reflection.z * 3.17), hitUv);
        if (confidence > 0.0) {
            vec3 hit = min(texture(tColor, hitUv).rgb, vec3(12.0));
            color = mix(color, hit, clamp(mirror * confidence, 0.0, 1.0));
        }
    }
    outColor = vec4(color, 1.0);
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "effects.glsl"
#include "shared.glsl"
#include "screen_trace.glsl"
#include "sky_common.glsl"
#include "surface_data.glsl"
#include "ripples.glsl"
#include "lamps.glsl"

layout(set = 1, binding = 0) uniform sampler2D tColor;
layout(set = 1, binding = 1) uniform sampler2D tData;
layout(set = 1, binding = 3) uniform sampler2D tOcclusion;
layout(set = 1, binding = 4) uniform sampler2D tAir;

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

const int TRACE_STEPS = 40;
const float FAINTEST_REFLECTION = 0.012;

void gatherHalfSize(ivec2 p, float distanceToCamera, out float occlusion, out vec4 air) {
    ivec2 last = textureSize(tAir, 0) - 1;
    vec2 position = (vec2(p) + 0.5) * 0.5 - 0.5;
    ivec2 base = ivec2(floor(position));
    vec2 fraction = position - vec2(base);
    float tolerance = 0.05 * distanceToCamera + 0.08;
    occlusion = 0.0;
    air = vec4(0.0);
    float weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        ivec2 offset = ivec2(i & 1, i >> 1);
        ivec2 q = clamp(base + offset, ivec2(0), last);
        float share = (offset.x == 1 ? fraction.x : 1.0 - fraction.x) * (offset.y == 1 ? fraction.y : 1.0 - fraction.y);
        float gap = abs(-viewZ(sceneDepth(q * 2)) - distanceToCamera) / tolerance;
        float weight = (share + 0.001) * exp(-min(gap, 14.0));
        occlusion += texelFetch(tOcclusion, q, 0).r * weight;
        air += texelFetch(tAir, q, 0) * weight;
        weights += weight;
    }
    occlusion /= weights;
    air /= weights;
}

vec3 reflectedLight(ivec2 p, float depth, vec4 info, vec3 surfaceColor, float openness) {
    vec3 position = viewPosition((vec2(p) + 0.5) * pc.texelSize, depth);
    float distanceToCamera = -position.z;
    vec3 normal = reconstructNormal(p, position);
    vec3 incoming = normalize(position);
    if (dot(normal, incoming) > 0.0)
        normal = -normal;
    vec3 worldNormal = viewToWorld(normal);
    float roughness = info.b;

    if (uFrame.weather.x > 0.01 && worldNormal.y > 0.9 && roughness < 0.2) {
        vec3 world = viewToWorld(position) + uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz;
        float footprint = distanceToCamera * pc.texelSize.y * 2.0 / abs(uFrame.proj[1][1]);
        vec2 slope = rainRipples(world.xz, uFrame.fogRange.w, footprint, uFrame.weather.x * openness);
        worldNormal = normalize(worldNormal + vec3(-slope.x, 0.0, -slope.y) * 0.35);
        normal = worldToView(worldNormal);
    }

    vec3 direction = reflect(incoming, normal);
    vec3 reflected = reflectedSky(viewToWorld(direction), roughness) * (openness * openness * max(uFrame.sunColor.w, 0.0001));
    float sharpness = 1.0 - smoothstep(0.35, 0.8, roughness);
    if (pc.reflection.x > 0.5 && sharpness > 0.0 && info.g > 0.03) {
        vec2 hitUv;
        float hitDistance;
        float confidence = traceScreen(tDepth, position + normal * (0.015 + 0.002 * distanceToCamera), direction,
                                       interleavedGradientNoise(gl_FragCoord.xy + pc.reflection.z * 3.17), TRACE_STEPS, pc.reflection.y, hitUv,
                                       hitDistance);
        if (confidence > 0.0)
            reflected = mix(reflected, min(textureLod(tColor, hitUv, 0.0).rgb, vec3(12.0)), confidence * sharpness);
        reflected += mirroredLamps(viewToWorld(position) + uFrame.cameraPosition.xyz, viewToWorld(direction), roughness, hitDistance) *
                     (sharpness * max(uFrame.sunColor.w, 0.0001));
    }
    float metal = smoothstep(0.18, 0.50, info.g);
    vec3 tint = surfaceColor / max(max(surfaceColor.r, surfaceColor.g), max(surfaceColor.b, 1e-4));
    return mix(reflected, vec3(luma(reflected)), 0.55 * metal) * mix(vec3(1.0), tint, metal * 0.85);
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec3 color = texelFetch(tColor, p, 0).rgb;
    if ((pc.flags & FLAG_PLAIN) != 0u) {
        outColor = vec4(color, 1.0);
        return;
    }
    float depth = sceneDepth(p);
    float occlusion;
    vec4 air;
    gatherHalfSize(p, -viewZ(depth), occlusion, air);

    if (depth < SKY_DEPTH) {
        vec4 info = texelFetch(tData, p, 0);
        float ambient = 1.0;
        if (pc.depthTerms.w > 0.0) {
            float weight = info.r + (info.r > 0.03 ? 0.30 * (1.0 - info.r) : 0.0);
            ambient = mix(1.0, occlusion, clamp(weight * pc.depthTerms.w, 0.0, 1.0));
        }
        color *= ambient;
        float mirror = info.g * (1.0 - 0.75 * smoothstep(0.3, 1.0, info.b));
        if (mirror > FAINTEST_REFLECTION)
            color = mix(color, reflectedLight(p, depth, info, color, surfaceOpenness(info)) * ambient, mirror);
    }
    outColor = vec4(color * air.a + air.rgb, 1.0);
}

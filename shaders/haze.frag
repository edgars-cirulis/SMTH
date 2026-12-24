#version 450
#extension GL_GOOGLE_include_directive : require

#include "effects.glsl"
#include "shared.glsl"
#include "camera_ray.glsl"
#include "clouds.glsl"
#include "shadow_sampling.glsl"
#include "volumetric.glsl"
#include "surface_data.glsl"

layout(set = 1, binding = 1) uniform sampler2D tData;

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outAir;

void main() {
    ivec2 p = min(ivec2(gl_FragCoord.xy) * 2, fullSize() - 1);
    float depth = sceneDepth(p);
    vec3 ray = viewRay((vec2(p) + 0.5) * pc.texelSize);
    float stretch = length(ray);
    bool sky = depth >= SKY_DEPTH;
    float distance = sky ? uFrame.fogRange.y : viewDistance(depth) * stretch;
    float openness = sky ? uFrame.weatherSky.y : mix(0.10, 1.0, surfaceOpenness(texelFetch(tData, p, 0)));
    float noise = interleavedGradientNoise(gl_FragCoord.xy + 5.588238 * uFrame.ambientSky.w);
    vec4 air = airBetween(viewToWorld(ray / stretch), distance, openness, noise);
    outAir = vec4(air.rgb * max(uFrame.sunColor.w, 0.0001), air.a);
}

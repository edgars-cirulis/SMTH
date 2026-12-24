#version 450
#extension GL_GOOGLE_include_directive : require

#include "color.glsl"
#include "shared.glsl"
#include "noise.glsl"
#include "sky_common.glsl"
#include "clouds.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

void main() {
    vec3 dir = hemisphereDirection(vUv);
    vec3 sunDirection = normalize(uFrame.airDirection.xyz);
    vec3 from = uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz;
    vec4 clouds = cloudLayer(from, dir, uFrame.fogRange.w, 8, true, interleavedGradientNoise(gl_FragCoord.xy));
    vec4 wisps = cirrusLayer(from, dir, uFrame.fogRange.w);
    vec3 sky = skyBaseColor(dir, sunDirection) + sunGlow(dir, sunDirection);
    outColor = vec4(toScene((sky * wisps.a + wisps.rgb) * clouds.a + clouds.rgb), 1.0);
}

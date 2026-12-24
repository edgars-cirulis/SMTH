#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "clouds.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outShade;

void main() {
    outShade = vec4(cloudShade(cloudMapCenter() + (vUv - 0.5) * CLOUD_MAP_SPAN, uFrame.fogRange.w));
}

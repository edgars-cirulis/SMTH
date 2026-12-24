#version 450
#extension GL_GOOGLE_include_directive : require

#include "effects.glsl"
#include "shared.glsl"
#include "camera_ray.glsl"
#include "clouds.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 0) out vec4 outColor;

bool seesSky(ivec2 p) {
    for (int y = -1; y <= 1; ++y)
        for (int x = -1; x <= 1; ++x)
            if (sceneDepth(p + 2 * ivec2(x, y)) >= SKY_DEPTH)
                return true;
    return false;
}

void main() {
    ivec2 p = ivec2(gl_FragCoord.xy) * 2;
    outColor = vec4(0.0, 0.0, 0.0, 1.0);
    vec3 dir = normalize(viewToWorld(viewRay((vec2(p) + 1.0) * pc.texelSize)));
    if (uFrame.fogColor.w > 0.5 || dir.y <= 0.0 || !seesSky(p))
        return;
    float noise = interleavedGradientNoise(gl_FragCoord.xy + 5.588238 * uFrame.ambientSky.w);
    outColor = cloudLayer(uFrame.cameraPosition.xyz + uFrame.worldOrigin.xyz, dir, uFrame.fogRange.w, 12, true, noise);
}

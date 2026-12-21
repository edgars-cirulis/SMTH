#ifndef FOG_GLSL
#define FOG_GLSL

#include "color.glsl"
#include "sky_common.glsl"

const float UNDERWATER_FOG_END = 30.0;

float fogAmount(float distanceFromCamera) {
    float underwater = uFrame.fogColor.w;
    float fogStart = mix(uFrame.fogRange.x, 0.0, underwater);
    float fogEnd = mix(uFrame.fogRange.y, UNDERWATER_FOG_END, underwater);
    return clamp((distanceFromCamera - fogStart) / max(fogEnd - fogStart, 1e-3), 0.0, 1.0);
}

vec3 applyFog(vec3 color, vec3 toFragment) {
    float underwater = uFrame.fogColor.w;
    float spherical = length(toFragment);
    float amount = fogAmount(mix(max(length(toFragment.xz), abs(toFragment.y)), spherical, underwater));
    if (amount <= 0.0)
        return color;
    vec3 sky = skyBaseColor(toFragment / max(spherical, 1e-4), normalize(uFrame.airDirection.xyz));
    return mix(color, mix(sky, underwaterFogColor(uFrame.fogRange.z), underwater), amount);
}

vec3 applyFogDistance(vec3 color, float distanceFromCamera) {
    float underwater = uFrame.fogColor.w;
    vec3 fogColor = mix(uFrame.fogColor.rgb, underwaterFogColor(uFrame.fogRange.z), underwater);
    return mix(color, fogColor, fogAmount(distanceFromCamera));
}

#endif

// Distance fog and underwater tint, shared by the opaque and water passes.
// Needs shared.glsl and color.glsl.
#ifndef FOG_GLSL
#define FOG_GLSL

const float UNDERWATER_FOG_END = 30.0;

vec3 applyFog(vec3 color, float distanceFromCamera) {
    float underwater = uFrame.fogColor.w;
    float dayAmount = uFrame.fogRange.z;
    vec3 fogColor = mix(uFrame.fogColor.rgb, underwaterFogColor(dayAmount), underwater);
    float fogStart = mix(uFrame.fogRange.x, 0.0, underwater);
    float fogEnd = mix(uFrame.fogRange.y, UNDERWATER_FOG_END, underwater);
    return mix(color, fogColor, smoothstep(fogStart, fogEnd, distanceFromCamera));
}

#endif

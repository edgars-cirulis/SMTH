#ifndef SURFACE_DATA_GLSL
#define SURFACE_DATA_GLSL

const float STILL_SURFACE = 0.25;

vec4 packSurface(float ambientShare, float reflectivity, float roughness, float openness) {
    return vec4(clamp(ambientShare, 0.0, 1.0), clamp(reflectivity, 0.0, 1.0), roughness, mix(STILL_SURFACE, 1.0, openness));
}

float surfaceOpenness(vec4 info) {
    return info.a < 0.5 * STILL_SURFACE ? 1.0 : clamp((info.a - STILL_SURFACE) / (1.0 - STILL_SURFACE), 0.0, 1.0);
}

#endif

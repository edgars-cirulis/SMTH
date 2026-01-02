#ifndef LIGHT_GLSL
#define LIGHT_GLSL

float lightCurve(float level) {
    return level / (4.0 - 3.0 * level);
}

float sunExposure(float skyLevel) {
    return smoothstep(0.55, 0.93, skyLevel);
}

const vec3 CAVE_AMBIENT = vec3(0.016, 0.018, 0.028);

const vec3 BLOCK_LIGHT_COLOR = vec3(1.00, 0.72, 0.42);
const float BLOCK_LIGHT_INTENSITY = 1.35;

#endif

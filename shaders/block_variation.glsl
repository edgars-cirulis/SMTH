#ifndef BLOCK_VARIATION_GLSL
#define BLOCK_VARIATION_GLSL

#include "noise.glsl"

vec3 blockColorVariation(uint blockHash, vec2 world, bool patchy) {
    float cell = hashToUnit(blockHash) - 0.5;
    if (!patchy)
        return vec3(1.0 + 0.04 * cell);
    float shift = (valueNoise2(world * 0.045) - 0.5) * 0.55 + (valueNoise2(world * 0.35) - 0.5) * 0.20;
    return (1.0 + 0.10 * cell) * vec3(1.0 + shift * 0.55, 1.0 + shift * 0.10, 1.0 - shift * 0.60);
}

#endif

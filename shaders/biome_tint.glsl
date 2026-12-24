#ifndef BIOME_TINT_GLSL
#define BIOME_TINT_GLSL

const float TINT_MAP_BLOCKS = 1024.0;
const float TINT_SCALE = 2.5;
const float TINT_PLANTS = 0.0;
const float TINT_WATER = 1.0;

vec3 biomeFactor(vec2 blockXZ, float layer) {
    return textureLod(tBiomeTint, vec3(blockXZ / TINT_MAP_BLOCKS, layer), 0.0).rgb * TINT_SCALE;
}

#endif

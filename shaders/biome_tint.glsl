#ifndef BIOME_TINT_GLSL
#define BIOME_TINT_GLSL

const float TINT_MAP_BLOCKS = 1024.0;
const float TINT_SCALE = 2.5;

vec3 biomeFactor(vec2 blockXZ, float layer) {
    return texture(tBiomeTint, vec3(blockXZ / TINT_MAP_BLOCKS, layer)).rgb * TINT_SCALE;
}

bool isVegetationTile(uint tileIndex) {
    return tileIndex == 0u || tileIndex == 1u || tileIndex == 7u || tileIndex == 9u || tileIndex == 60u || isPlantTile(tileIndex);
}

float plantGreen(vec3 albedo) {
    return smoothstep(0.015, 0.09, albedo.g - max(albedo.r, albedo.b));
}

vec3 tintVegetation(vec3 albedo, vec2 blockXZ) {
    return albedo * mix(vec3(1.0), biomeFactor(blockXZ, 0.0), plantGreen(albedo));
}

#endif

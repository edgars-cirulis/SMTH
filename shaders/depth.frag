#version 450
#include "shared.glsl"
layout(location = 0) in vec2 vUv;
layout(location = 5) flat in uint vTextureTile;

vec2 voxelAtlasUv(vec2 repeatingTileUv, uint tileIndex) {
    const float grid = 4.0;
    const float tileSize = 16.0;
    vec2 tile = vec2(float(tileIndex % 4u), float(tileIndex / 4u));
    vec2 local = fract(repeatingTileUv);
    local = (local * (tileSize - 2.0) + 1.0) / tileSize;
    return (tile + local) / grid;
}

bool isFoliageTile(uint tileIndex) {
    return tileIndex == 7u || tileIndex == 13u || tileIndex == 14u;
}

void main() {
    if (isFoliageTile(vTextureTile)) {
        float alpha = texture(tBaseColor, voxelAtlasUv(vUv, vTextureTile)).a;
        if (alpha < 0.5) discard;
    } else if (uMaterial.surfaceParams.w > 0.5 && uMaterial.surfaceParams.w < 1.5) {
        float alpha = uMaterial.baseColorFactor.a * texture(tBaseColor, vUv).a;
        if (alpha < uMaterial.surfaceParams.x) discard;
    }
}

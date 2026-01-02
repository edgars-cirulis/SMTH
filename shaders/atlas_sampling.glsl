#ifndef ATLAS_SAMPLING_GLSL
#define ATLAS_SAMPLING_GLSL

#include "shared.glsl"

vec4 sampleVoxelAtlas(sampler2D atlas, vec2 gradientUv, vec2 lookupUv, uint tileIndex)
{
    const vec2 tileScale = vec2(atlasTileSpan()) / ATLAS_SIZE;
    const vec2 dx = dFdx(gradientUv) * tileScale;
    const vec2 dy = dFdy(gradientUv) * tileScale;
    return textureGrad(atlas, voxelAtlasUv(lookupUv, tileIndex), dx, dy);
}

vec4 sampleVoxelAtlas(sampler2D atlas, vec2 repeatingUv, uint tileIndex)
{
    return sampleVoxelAtlas(atlas, repeatingUv, repeatingUv, tileIndex);
}

#endif

// Atlas sampling with gradients derived before fract().
// Using texture() after fract(repeatingUv) makes the implicit derivatives spike
// at every block repeat boundary and can select an overly coarse mip, visible
// as one-pixel seams between otherwise identical block faces.
#ifndef ATLAS_SAMPLING_GLSL
#define ATLAS_SAMPLING_GLSL

#include "shared.glsl"

vec4 sampleVoxelAtlas(sampler2D atlas, vec2 repeatingUv, uint tileIndex)
{
    const vec2 tileScale = vec2(ATLAS_TILE_SIZE - 1.0) / ATLAS_SIZE;
    const vec2 dx = dFdx(repeatingUv) * tileScale;
    const vec2 dy = dFdy(repeatingUv) * tileScale;
    return textureGrad(atlas, voxelAtlasUv(repeatingUv, tileIndex), dx, dy);
}

#endif

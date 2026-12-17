#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "atlas_sampling.glsl"

layout(location = 0) in vec2 vUv;
layout(location = 1) flat in uint vTextureTile;

// Depth only; this just cuts the holes out of leaves.
void main() {
    if (isCutoutTile(vTextureTile) && sampleVoxelAtlas(tBaseColor, vUv, vTextureTile).a < 0.5)
        discard;
}

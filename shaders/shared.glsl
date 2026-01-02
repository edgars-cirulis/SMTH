#ifndef SHARED_GLSL
#define SHARED_GLSL

#include "plant_tile.glsl"

layout(std140, set = 0, binding = 0) uniform FrameUniforms {
    mat4 view;
    mat4 proj;
    mat4 cascadeViewProj[4];
    vec4 cameraPosition;
    vec4 sunDirection;
    vec4 sunColor;
    vec4 cascadeSplits;
    float cameraNear;
    float cascadeBlendFraction;
    float shadowDepthRange;
    uint debugView;
    vec4 skyZenith;
    vec4 skyHorizon;
    vec4 fogColor;
    vec4 fogRange;
    vec4 ambientSky;
    vec4 ambientGround;
    vec4 worldOrigin;
    vec4 weather;
    vec4 weatherSky;
    vec4 airLight;
    vec4 airDirection;
} uFrame;

layout(set = 0, binding = 1) uniform sampler2DArrayShadow tShadowMaps;
layout(set = 0, binding = 2) uniform sampler3D tNoise;
layout(set = 0, binding = 3) uniform sampler2DArray tBiomeTint;
layout(set = 0, binding = 4) uniform sampler2D tCeiling;

layout(set = 1, binding = 0) uniform sampler2D tBaseColor;
layout(set = 1, binding = 1) uniform sampler2D tNormal;
layout(set = 1, binding = 2) uniform sampler2D tMetalRough;
layout(set = 1, binding = 3) uniform sampler2D tOcclusion;

const uint ATLAS_COLUMNS = 8u;
const float ATLAS_CELL_SIZE = 96.0;
const float ATLAS_GUTTER = 16.0;
const float ATLAS_TILE_SIZE = 64.0;
const vec2 ATLAS_SIZE = vec2(768.0, 1056.0);

layout(constant_id = 0) const bool PIXELATED_TEXTURES = false;

float atlasTileSpan() {
    return PIXELATED_TEXTURES ? ATLAS_TILE_SIZE : ATLAS_TILE_SIZE - 1.0;
}

vec2 voxelAtlasUv(vec2 repeatingUv, uint tileIndex) {
    vec2 cell = vec2(float(tileIndex % ATLAS_COLUMNS), float(tileIndex / ATLAS_COLUMNS));
    float inset = PIXELATED_TEXTURES ? 0.0 : 0.5;
    vec2 texel = cell * ATLAS_CELL_SIZE + ATLAS_GUTTER + inset + fract(repeatingUv) * atlasTileSpan();
    return texel / ATLAS_SIZE;
}

bool isEmissiveTile(uint tileIndex) {
    return tileIndex == 20u || tileIndex == 68u;
}

bool isCutoutTile(uint tileIndex) {
    return tileIndex == 7u || tileIndex == 13u || tileIndex == 14u || tileIndex == 39u || tileIndex == 60u || isPlantTile(tileIndex);
}

#endif

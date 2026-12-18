// Bindings and atlas helpers shared by the voxel shaders.
#ifndef SHARED_GLSL
#define SHARED_GLSL

// Mirrors Engine::Render::FrameUniforms (src/engine/render/ShaderInterface.hpp).
layout(std140, set = 0, binding = 0) uniform FrameUniforms {
    mat4 view;
    mat4 proj;
    mat4 cascadeViewProj[4];
    vec4 cameraPosition;
    vec4 sunDirection;  // xyz towards the sun, w intensity
    vec4 sunColor;      // rgb, w exposure
    vec4 cascadeSplits;
    float cameraNear;
    float cascadeBlendFraction;
    float shadowDepthRange;
    uint debugView;
    vec4 skyZenith;      // rgb, w star visibility
    vec4 skyHorizon;     // rgb, w twilight
    vec4 fogColor;       // rgb, w 1 while the camera is underwater
    vec4 fogRange;       // x start, y end, z day amount, w time in seconds
    vec4 ambientSky;     // rgb irradiance from above
    vec4 ambientGround;  // rgb irradiance from below
    vec4 worldOrigin;    // xyz block the render origin sits at
} uFrame;

layout(set = 0, binding = 1) uniform sampler2DArrayShadow tShadowMaps;  // One layer per cascade.

layout(set = 1, binding = 0) uniform sampler2D tBaseColor;
layout(set = 1, binding = 1) uniform sampler2D tNormal;
layout(set = 1, binding = 2) uniform sampler2D tMetalRough;
layout(set = 1, binding = 3) uniform sampler2D tOcclusion;

// Keep in sync with src/engine/voxel/Blocks.hpp. Each 64px tile sits in a 96px
// cell with 16px edge-extruded gutters for mip filtering.
const uint ATLAS_COLUMNS = 8u;
const float ATLAS_CELL_SIZE = 96.0;
const float ATLAS_GUTTER = 16.0;
const float ATLAS_TILE_SIZE = 64.0;
const vec2 ATLAS_SIZE = vec2(768.0, 864.0);

// Set when the texture filter is "pixelated" (settings.ini). The sampler then picks the nearest
// texel up close, which needs every texel to be the same size on the block.
layout(constant_id = 0) const bool PIXELATED_TEXTURES = false;

// How far across a tile the texture coordinate moves: from texel centre to texel
// centre for smooth filtering, over whole texels for nearest filtering.
float atlasTileSpan() {
    return PIXELATED_TEXTURES ? ATLAS_TILE_SIZE : ATLAS_TILE_SIZE - 1.0;
}

// repeatingUv counts blocks, so a greedy quad repeats its tile across itself.
vec2 voxelAtlasUv(vec2 repeatingUv, uint tileIndex) {
    vec2 cell = vec2(float(tileIndex % ATLAS_COLUMNS), float(tileIndex / ATLAS_COLUMNS));
    float inset = PIXELATED_TEXTURES ? 0.0 : 0.5;
    vec2 texel = cell * ATLAS_CELL_SIZE + ATLAS_GUTTER + inset + fract(repeatingUv) * atlasTileSpan();
    return texel / ATLAS_SIZE;
}

// Glowstone and ARKVION Aether Crystal Ore glow and are drawn without ordinary shading.
bool isEmissiveTile(uint tileIndex) {
    return tileIndex == 20u || tileIndex == 68u;
}

// Leaves have alpha holes: oak (7), autumn (13), pine (14), cherry (39) and dark oak (60).
// Keep in sync with kCutoutTiles in src/engine/voxel/Blocks.hpp.
bool isCutoutTile(uint tileIndex) {
    return tileIndex == 7u || tileIndex == 13u || tileIndex == 14u || tileIndex == 39u || tileIndex == 60u;
}

#endif

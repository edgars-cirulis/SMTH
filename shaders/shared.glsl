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
    uint manualSrgb;
    vec4 skyZenith;      // rgb, w star visibility
    vec4 skyHorizon;     // rgb, w twilight
    vec4 fogColor;       // rgb, w 1 while the camera is underwater
    vec4 fogRange;       // x start, y end, z day amount, w time in seconds
    vec4 ambientSky;     // rgb irradiance from above
    vec4 ambientGround;  // rgb irradiance from below
    vec4 worldOrigin;    // xyz block the render origin sits at
} uFrame;

layout(set = 0, binding = 1) uniform sampler2DArray tShadowMaps;  // One layer per cascade.

layout(set = 1, binding = 0) uniform sampler2D tBaseColor;
layout(set = 1, binding = 1) uniform sampler2D tNormal;
layout(set = 1, binding = 2) uniform sampler2D tMetalRough;
layout(set = 1, binding = 3) uniform sampler2D tOcclusion;

// Keep in sync with src/engine/voxel/Blocks.hpp. Each 32px tile sits in a 64px
// cell with 16px edge-extruded gutters for mip filtering.
const uint ATLAS_COLUMNS = 5u;
const float ATLAS_CELL_SIZE = 64.0;
const float ATLAS_GUTTER = 16.0;
const float ATLAS_TILE_SIZE = 32.0;
const vec2 ATLAS_SIZE = vec2(320.0, 320.0);

// repeatingUv counts blocks, so a greedy quad repeats its tile across itself.
vec2 voxelAtlasUv(vec2 repeatingUv, uint tileIndex) {
    vec2 cell = vec2(float(tileIndex % ATLAS_COLUMNS), float(tileIndex / ATLAS_COLUMNS));
    vec2 texel = cell * ATLAS_CELL_SIZE + ATLAS_GUTTER + 0.5 + fract(repeatingUv) * (ATLAS_TILE_SIZE - 1.0);
    return texel / ATLAS_SIZE;
}

// Glowstone gives off its own light and is drawn without shading.
bool isEmissiveTile(uint tileIndex) {
    return tileIndex == 20u;
}

// Leaves, autumn leaves and pine leaves have alpha holes.
bool isCutoutTile(uint tileIndex) {
    return tileIndex == 7u || tileIndex == 13u || tileIndex == 14u;
}

#endif

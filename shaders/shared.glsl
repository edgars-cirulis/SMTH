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

#endif

#ifndef SHARED_GLSL
#define SHARED_GLSL

#define SET_FRAME 0
#define SET_MATERIAL 1

#define BIND_CAMERA 0
#define BIND_LIGHT 1
#define BIND_TRANSFORMS 2
#define BIND_SHADOW_MAP 3
#define BIND_GTAO 4

#define BIND_BASE_COLOR 0
#define BIND_NORMAL 1
#define BIND_METAL_ROUGH 2
#define BIND_OCCLUSION 3
#define BIND_EMISSIVE 4
#define BIND_MATERIAL 5

layout(std140, set = SET_FRAME, binding = BIND_CAMERA) uniform CameraUBO {
    mat4 view;
    mat4 proj;
    vec3 camPos;
    float _pad0;
} uCamera;

layout(std140, set = SET_FRAME, binding = BIND_LIGHT) uniform LightUBO {
    vec3 lightDir;
    float lightIntensity;
    vec3 lightColor;
    float exposure;
    mat4 lightViewProj;
    mat4 cascadeViewProj[4];
    vec4 cascadeSplits;
    vec4 cascadeDepthRanges;
    vec4 cascadeTexelWorldSizes;
    vec4 cascadeBlendParams;
    vec4 fogColor;
    vec4 fogParams;
} uLight;

// Four independently addressable 2D depth views, one descriptor per cascade.
layout(set = SET_FRAME, binding = BIND_SHADOW_MAP) uniform sampler2D tShadowMaps[4];
// Full-resolution screen-space ambient occlusion, produced by the GTAO compute chain.
layout(set = SET_FRAME, binding = BIND_GTAO) uniform sampler2D tGtao;

layout(std430, set = SET_FRAME, binding = BIND_TRANSFORMS) readonly buffer Transforms {
    mat4 models[];
} uTransforms;

layout(std140, set = SET_MATERIAL, binding = BIND_MATERIAL) uniform MaterialUBO {
    vec4 baseColorFactor;
    vec2 metallicRoughnessFactor;
    vec2 _pad0;
    vec4 emissiveFactor;
    vec4 occlusionParams;
    vec4 surfaceParams;
    vec4 normalParams;
} uMaterial;

layout(set = SET_MATERIAL, binding = BIND_BASE_COLOR) uniform sampler2D tBaseColor;
layout(set = SET_MATERIAL, binding = BIND_NORMAL) uniform sampler2D tNormal;
layout(set = SET_MATERIAL, binding = BIND_METAL_ROUGH) uniform sampler2D tMetalRough;
layout(set = SET_MATERIAL, binding = BIND_OCCLUSION) uniform sampler2D tOcclusion;
layout(set = SET_MATERIAL, binding = BIND_EMISSIVE) uniform sampler2D tEmissive;

#endif

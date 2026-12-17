#version 450
#extension GL_GOOGLE_include_directive : require

#include "voxel_push.glsl"

layout(location = 0) in vec3 inPosition;  // Chunk-local.
layout(location = 2) in vec2 inUv;
layout(location = 3) in uint inTextureTile;

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out uint vTextureTile;

void main() {
    vUv = inUv;
    vTextureTile = inTextureTile;
    gl_Position = pc.shadowViewProj * vec4(inPosition + pc.chunkOffset.xyz, 1.0);
}

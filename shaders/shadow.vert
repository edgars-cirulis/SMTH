#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"
#include "voxel_vertex.glsl"

layout(location = 0) in uvec2 inVertex;
layout(location = 1) in vec4 inChunkOffset;

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out uint vTextureTile;
layout(location = 2) out vec3 vWorld;
layout(location = 3) flat out vec3 vNormal;

void main() {
    VoxelVertex v = unpackVoxelVertex(inVertex);
    vec3 position = sealedPosition(v, QUAD_SEAL_SHADOW) + inChunkOffset.xyz;
    vUv = v.uv;
    vTextureTile = v.tile;
    vWorld = position + uFrame.worldOrigin.xyz;
    vNormal = v.normal;
    gl_Position = pc.shadowViewProj * vec4(position, 1.0);
}

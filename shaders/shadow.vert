#version 450
#extension GL_GOOGLE_include_directive : require

#include "voxel_push.glsl"
#include "voxel_vertex.glsl"

layout(location = 0) in uvec2 inVertex;      // Packed, see voxel_vertex.glsl.
layout(location = 1) in vec4 inChunkOffset;  // Per draw, relative to the render origin.

layout(location = 0) out vec2 vUv;
layout(location = 1) flat out uint vTextureTile;

void main() {
    VoxelVertex v = unpackVoxelVertex(inVertex);
    vUv = v.uv;
    vTextureTile = v.tile;
    gl_Position = pc.shadowViewProj * vec4(sealedPosition(v) + inChunkOffset.xyz, 1.0);
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "voxel_push.glsl"
#include "voxel_vertex.glsl"

layout(location = 0) in uvec2 inVertex;
layout(location = 1) in vec4 inChunkOffset;

void main() {
    gl_Position = pc.shadowViewProj * vec4(sealedPosition(unpackVoxelVertex(inVertex), QUAD_SEAL_SHADOW) + inChunkOffset.xyz, 1.0);
}

#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"
#include "voxel_vertex.glsl"

layout(location = 0) in uvec2 inVertex;      // Packed, see voxel_vertex.glsl.
layout(location = 1) in vec4 inChunkOffset;  // Per draw, relative to the render origin.

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vPosition;
layout(location = 2) out vec2 vLight;
layout(location = 3) out float vDepth;

void main() {
    VoxelVertex v = unpackVoxelVertex(inVertex);
    vPosition = v.position + inChunkOffset.xyz;
    vNormal = v.normal;
    vLight = v.light;
    vDepth = v.waterDepth;
    gl_Position = uFrame.proj * uFrame.view * vec4(vPosition, 1.0);
}

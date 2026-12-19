#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"
#include "voxel_vertex.glsl"

layout(location = 0) in uvec2 inVertex;      // Packed, see voxel_vertex.glsl.
layout(location = 1) in vec4 inChunkOffset;  // Per draw, relative to the render origin.

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec3 vPosition;
layout(location = 3) out vec3 vTangent;
layout(location = 4) flat out uint vTextureTile;
layout(location = 5) out float vVoxelAo;
layout(location = 6) out vec2 vLight;
layout(location = 7) flat out float vSubmerged;  // 0, or 1 + the blocks of water over the face.

void main() {
    VoxelVertex v = unpackVoxelVertex(inVertex);
    vPosition = sealedPosition(v) + inChunkOffset.xyz;
    vNormal = v.normal;
    // Faces are axis aligned, so the tangent follows from the normal alone.
    vec3 helper = abs(v.normal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vTangent = normalize(cross(helper, v.normal));
    vUv = v.uv;
    vTextureTile = v.tile;
    vVoxelAo = v.occlusion;
    vLight = v.light;
    vSubmerged = v.waterDepth;
    gl_Position = uFrame.proj * uFrame.view * vec4(vPosition, 1.0);
}

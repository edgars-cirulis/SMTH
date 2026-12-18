#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"

layout(location = 0) in vec3 inPosition;  // Chunk-local.
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUv;
layout(location = 3) in uint inTextureTile;
layout(location = 4) in float inVoxelAo;
layout(location = 5) in vec2 inLight;  // Sky and block light.

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec2 vUv;
layout(location = 2) out vec3 vPosition;
layout(location = 3) out vec3 vTangent;
layout(location = 4) flat out uint vTextureTile;
layout(location = 5) out float vVoxelAo;
layout(location = 6) out vec2 vLight;

void main() {
    vPosition = inPosition + pc.chunkOffset.xyz;
    vNormal = inNormal;
    // Faces are axis aligned, so the tangent follows from the normal alone.
    vec3 helper = abs(inNormal.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
    vTangent = normalize(cross(helper, inNormal));
    vUv = inUv;
    vTextureTile = inTextureTile;
    vVoxelAo = inVoxelAo;
    vLight = inLight;
    gl_Position = uFrame.proj * uFrame.view * vec4(vPosition, 1.0);
}

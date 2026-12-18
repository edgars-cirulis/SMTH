#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"
#include "voxel_push.glsl"

// Water needs the position, the face normal and the light.
layout(location = 0) in vec3 inPosition;  // Chunk-local.
layout(location = 1) in vec3 inNormal;
layout(location = 5) in vec2 inLight;  // Sky and block light.

layout(location = 0) out vec3 vNormal;
layout(location = 1) out vec3 vPosition;
layout(location = 2) out vec2 vLight;

void main() {
    vPosition = inPosition + pc.chunkOffset.xyz;
    vNormal = inNormal;
    vLight = inLight;
    gl_Position = uFrame.proj * uFrame.view * vec4(vPosition, 1.0);
}

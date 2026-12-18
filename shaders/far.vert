#version 450
#extension GL_GOOGLE_include_directive : require

#include "shared.glsl"

// Mirrors Engine::Render::FarPush.
layout(push_constant) uniform FarPush {
    vec4 loadedRect;
    vec2 tileOffset;
    vec2 padding;
} pc;

layout(location = 0) in vec3 inPosition;  // Blocks from the tile corner; y is absolute.
layout(location = 1) in vec4 inColor;     // sRGB albedo; alpha is 0 for water.
layout(location = 2) in vec2 inNormalXZ;

layout(location = 0) out vec3 vPosition;
layout(location = 1) out vec4 vColor;
layout(location = 2) out vec2 vNormalXZ;

void main() {
    vPosition = vec3(pc.tileOffset.x + inPosition.x, inPosition.y, pc.tileOffset.y + inPosition.z);
    vColor = inColor;
    vNormalXZ = inNormalXZ;
    gl_Position = uFrame.proj * uFrame.view * vec4(vPosition, 1.0);
}

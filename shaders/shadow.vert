#version 450
#include "shared.glsl"
layout(location = 0) in vec3 inPos;
layout(location = 2) in vec2 inUv;
layout(location = 5) in uint inTextureTile;
layout(location = 0) out vec2 vShadowUv;
layout(location = 5) flat out uint vShadowTextureTile;
layout(push_constant) uniform ShadowPush { mat4 lightViewProj; } pc;
void main() {
    uint transformIndex = uint(gl_InstanceIndex);
    vShadowUv = inUv;
    vShadowTextureTile = inTextureTile;
    gl_Position = pc.lightViewProj * uTransforms.models[transformIndex] * vec4(inPos, 1.0);
}
